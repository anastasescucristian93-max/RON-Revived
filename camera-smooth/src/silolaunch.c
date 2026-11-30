/*
 * Launching from several Missile Silos (the user, 2026-11-30: with several silos selected the
 * launch did nothing; each click should fire one missile, from the next silo in turn).
 *
 * The launch button (option 0x22) runs Options::do_attack_ground 0x0071C1B0: cursor 5 and the
 * attack-ground mode. The click (Options::picked_spot) sends the selection's attack-ground order,
 * or with the cursor over a unit or building (the cursor then turns into the missile) an attack on
 * it. With one silo selected that fires its missile; with several it fired none.
 *
 * Here, interface only (the orders sent are the game's own, for one silo; nothing in the
 * simulation changes, so it is safe in multiplayer with any version):
 *  - do_attack_ground with only Missile Silos selected, at least two: the selection is kept, and
 *    the next silo (in turn) that holds a missile not yet ordered out is selected alone, then the
 *    game's own launch mode starts.
 *  - After the click (placement.c's picked_spot hook calls silolaunch_after_pick): that silo is
 *    remembered as fired, the whole selection comes back, and the launch mode starts again with
 *    the next silo that has a missile. When none has one left, the selection simply stays.
 *  - Options::reset (Esc, a right click, anything that ends the mode) brings the whole selection
 *    back, as long as the one silo is still what is selected.
 * [qol] multi_silo_launch.
 */
#include "ron.h"
#include <string.h>

#define VA_OBJECTS       0x00C0618Cu /* Objects *: +0x14 + 0x1C * p = object pointers by id */
#define VA_CONSOLE       0x00C06210u /* Console *: +0x298 local player, +0x2A0 its selection */
#define VA_SELECTIONS    0x00E8D444u /* SelectGroup[], 0x9F0 each */
#define VA_GAME_PTR      0x00C061ECu /* Game *: +0x550 game time */
#define VA_ATTACK_GROUND 0x0071C1B0u /* Options::do_attack_ground(int), ret 4 */
#define VA_RESET         0x0072C040u /* Options::reset() */
#define VA_SEL_CLEAR     0x00717270u /* SelectGroup::clear(int), ret 4 */
#define VA_SEL_ADD       0x00716C10u /* SelectGroup::add(id, player, int), virtual, ret 0xC */
#define VA_NUM_INSIDE    0x00646D50u /* ObjectData::num_inside(int) const, ret 4 */
#define TYPE_SILO        0x208
#define G_N              0x0C
#define G_PLAYER         0x4A
#define G_IDS            0x8CC
#define G_MAX            0x80
#define FIRED_FRAMES     30          /* a silo just ordered out counts as empty this long (2 s) */

typedef int(__attribute__((thiscall)) *fn0_t)(void *self);
typedef int(__attribute__((thiscall)) *fn1_t)(void *self, int a);
typedef int(__attribute__((thiscall)) *fn3_t)(void *self, int a, int b, int c);

static int g_enabled = 1;
static void *g_orig_attack_ground, *g_orig_reset;

static struct {
    int on, player, n, cur, next;
    short ids[G_MAX];
    int fired[G_MAX];
} g;
static int g_busy, g_in_pick;

void silolaunch_load_config(const char *ini_path)
{
    g_enabled = GetPrivateProfileIntA("qol", "multi_silo_launch", 1, ini_path) != 0;
}

int silolaunch_wanted(void) { return g_enabled; }

static int now(void)
{
    char *game = *(char **)VA(VA_GAME_PTR);
    return game ? *(int *)(game + 0x550) : 0;
}

static char *selection(void)
{
    char *console = *(char **)VA(VA_CONSOLE), *sels = *(char **)VA(VA_SELECTIONS);
    return console && sels ? sels + *(int *)(console + 0x2A0) * 0x9F0 : NULL;
}

static char *object(int p, int id)
{
    if (p < 0 || p > 7 || id < 0)
        return NULL;
    char **arr = *(char ***)(*(char **)VA(VA_OBJECTS) + 0x14 + 0x1C * p);
    char *o = arr ? arr[id] : NULL;
    return o && (o[8] & 1) ? o : NULL;
}

static int is_silo(char *o)
{
    char *td = o ? *(char **)(o + 0x18) : NULL;
    return td && *(int *)(td + 4) == TYPE_SILO;
}

/* missiles in the silo not yet ordered out: inside, less those in its launch queue (the object's
   vtable +0xAC part, +0x44 the queue, +4 its count, as Group::action_air_attack_ground reads it) */
static int ready(int k)
{
    char *o = object(g.player, g.ids[k]);
    if (!is_silo(o) || (g.fired[k] && now() - g.fired[k] < FIRED_FRAMES && now() >= g.fired[k]))
        return 0;
    int inside = ((fn1_t)VA(VA_NUM_INSIDE))(o, 1);
    char *bd = ((char *(__attribute__((thiscall)) *)(void *))(*(void ***)o)[0xAC / 4])(o);
    char *q = bd ? *(char **)(bd + 0x44) : NULL;
    return inside - (q ? *(int *)(q + 4) : 0) > 0;
}

static void select_ids(const short *ids, int n)
{
    char *sel = selection();
    if (!sel)
        return;
    g_busy++;
    ((fn1_t)VA(VA_SEL_CLEAR))(sel, -1);
    for (int i = 0; i < n; i++)
        if (object(g.player, ids[i]))
            ((fn3_t)VA(VA_SEL_ADD))(sel, ids[i], g.player, 0);
    g_busy--;
}

/* the selection is still the one silo this put there */
static int still_ours(void)
{
    char *sel = selection();
    return sel && *(int *)(sel + G_N) == 1 && *(short *)(sel + G_IDS) == g.ids[g.cur];
}

static void restore(void)
{
    if (still_ours())
        select_ids(g.ids, g.n);
    g.on = 0;
}

/* Only Missile Silos of the local player selected, at least two: keep them. */
static int take_selection(void)
{
    char *sel = selection(), *console = *(char **)VA(VA_CONSOLE);
    int n = sel ? *(int *)(sel + G_N) : 0, p = sel ? (unsigned char)sel[G_PLAYER] : -1;
    if (n < 2 || n > G_MAX || !console || p != *(int *)(console + 0x298))
        return 0;
    for (int i = 0; i < n; i++)
        if (!is_silo(object(p, *(short *)(sel + G_IDS + 2 * i))))
            return 0;
    memcpy(g.ids, sel + G_IDS, 2 * n);
    memset(g.fired, 0, sizeof g.fired);
    g.n = n, g.player = p, g.next = 0, g.on = 1;
    return 1;
}

/* the next silo in turn with a missile, selected alone; 0 when none has one */
static int arm_next(void)
{
    for (int i = 0; i < g.n; i++) {
        int k = (g.next + i) % g.n;
        if (ready(k)) {
            g.cur = k, g.next = (k + 1) % g.n;
            select_ids(&g.ids[k], 1);
            return 1;
        }
    }
    return 0;
}

__attribute__((used)) int c_sl_attack_ground(void *self, int *a)
{
    if (g_enabled && !g_busy) {
        if (g.on && !still_ours())
            g.on = 0; /* the player selected something else meanwhile */
        if (!g.on)
            take_selection();
        if (g.on && !arm_next())
            g.on = 0; /* none has a missile: the game's own (nothing to launch) */
    }
    g_busy++;
    int r = ((fn1_t)g_orig_attack_ground)(self, a[0]);
    g_busy--;
    return r;
}

__attribute__((used)) int c_sl_reset(void *self, int *a)
{
    (void)a;
    int r = ((fn0_t)g_orig_reset)(self);
    if (g.on && !g_busy && !g_in_pick)
        restore();
    return r;
}

/* placement.c's picked_spot hook, around the game's picked_spot */
void silolaunch_before_pick(void) { g_in_pick++; }

void silolaunch_after_pick(void *options)
{
    g_in_pick--;
    if (!g.on || g_in_pick)
        return;
    if (!still_ours() || !options) { /* the click did something else */
        g.on = 0;
        return;
    }
    g.fired[g.cur] = now() ? now() : 1;
    select_ids(g.ids, g.n);
    g_busy++;
    if (arm_next())
        ((fn1_t)g_orig_attack_ground)(options, 0);
    else
        g.on = 0; /* no missile left: the whole selection stays */
    g_busy--;
}

#define SL_STUB(name, cfn, ret)                                                              \
    ".globl _" name "\n_" name ":\n" HOOK_ENTER "    sub esp, 8\n"                          \
    "    lea eax, [ebx+36]\n"                                                               \
    "    push eax\n"                                                                        \
    "    push ecx\n"                                                                        \
    "    call _" cfn "\n"                                                                   \
    "    add esp, 16\n"                                                                     \
    "    mov [ebx+28], eax\n" HOOK_LEAVE "    " ret "\n"

void hk_sl_attack_ground(void);
void hk_sl_reset(void);
__asm__(".intel_syntax noprefix\n"
        SL_STUB("hk_sl_attack_ground", "c_sl_attack_ground", "ret 4")
        SL_STUB("hk_sl_reset", "c_sl_reset", "ret")
        ".att_syntax prefix\n");

void silolaunch_install(void)
{
    if (!g_enabled)
        return;
    /* push ebp / mov ebp,esp / mov eax,fs:[0] */
    static const unsigned char ag_sig[9] = { 0x55, 0x8B, 0xEC, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
    /* push ebp / mov ebp,esp / and esp,-8 */
    static const unsigned char rs_sig[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 };
    unsigned char *ag = (unsigned char *)VA(VA_ATTACK_GROUND), *rs = (unsigned char *)VA(VA_RESET);
    if (memcmp(ag, ag_sig, sizeof ag_sig) != 0 || memcmp(rs, rs_sig, sizeof rs_sig) != 0) {
        logf_("silolaunch: signature mismatch, launching from several silos turned off");
        g_enabled = 0;
        return;
    }
    unsigned char *mem = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!mem) {
        g_enabled = 0;
        return;
    }
    g_orig_attack_ground = hook_trampoline(ag, 9, mem);
    g_orig_reset = hook_trampoline(rs, 6, mem + 32);
    hook_jmp5(ag, hk_sl_attack_ground);
    hook_jmp5(rs, hk_sl_reset);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    logf_("silolaunch: several silos fire one missile per click, in turn");
}
