/*
 * The game setup's layout (the user, 2026-11-28).
 *
 *  - The rules panel: the major rules (Map Style ... Game Mods) left-aligned behind their labels,
 *    with a square picture of the chosen Map Style right of them (the button "rr_mappic",
 *    ui-theme's build_map_styles.py art, IFACETEX "rr_map_<style>"); the minor rules (Start
 *    With ...) in two columns instead of one.
 *  - Single player: no Other Nations count. A "+" button on the first free player row adds a
 *    computer player, an "X" in the (empty) Colour column of each computer row removes that one,
 *    the rows under it moving up with their nation and team.
 *  - Multiplayer, on the host's screen (2026-11-29): the "+" right of the first Closed row's name
 *    field (the first Open one when none is Closed) makes that row a computer player, an "X" left
 *    of each computer row's name field closes that row again. Both go through
 *    SetupWin::request_combo_change(slot, item, false), as picking in the row's own list does, so
 *    the other players get the change. Name combo items: 0 a player, 1 Computer, 2 / 3 the Rush
 *    and Raid / Boom and Build computers, 4 Closed, 5 Open.
 *
 * SetupWin::update_interface lays the shown rule combos out one under another (major ones from
 * the rules panel's first_major_rule / second_major_rule, minor ones from CUSTOMWIN's
 * first_minor_rule / second_minor_rule, the loop at 0x005B69E0); right after that loop
 * (0x005B6AB7, test byte [esi+0x1F24], 2) the hook here moves them again. Combo ids
 * (setup_combos): player 0..7, nation 8..15, colour 0x10..0x17, team 0x28..0x2F, rules 0x30 on
 * (0x31 Map Style, 0x33 Other Nations, whose item id is the count). The buttons are drawn and
 * clicked through the SetupWin vtable slots on_button_redraw / on_button_clicked, chained after
 * unitbans.c's and survival.c's hooks. Interface only: the setup travels as before.
 * Engine notes: ui-theme/ENGINE_NOTES.md, "Game setup screen".
 */
#include "ron.h"
#include <string.h>

#define VA_LAYOUT_END     0x005B6AB7u /* update_interface: test byte [esi+0x1F24], 2 (7 bytes) */
#define VA_LAYOUT_BACK    0x005B6ABEu
#define VA_PROCESS_CHANGE 0x005B94A0u /* SetupWin::process_combo_change(id, item, 0, 0): a pick in single player */
#define VA_REQUEST_CHANGE 0x005BA970u /* SetupWin::request_combo_change(id, item, bool): a pick in multiplayer, ret 0xC */
#define VA_NETSYS         0x00E335C8u /* NetSys *: vtable +0x10 is the host */
#define VA_UPDATE_IFACE   0x005B44B0u /* SetupWin::update_interface(0, 0): after it, as on_combobox_select does */
#define VA_IS_VISIBLE     0x00A54740u /* Window::is_visible() */
#define VA_WIN_MOVE       0x00A54080u /* Window::move(int x, int y): the rect's left / top (screen) */
#define VA_WIN_HIDE       0x00A54780u /* Window::hide() */
#define VA_STR_CTOR       0x00A1D660u
#define VA_STRING_CLOSE   0x00A1CF40u
#define VA_STR_STR        0x00A1F0A0u /* String::str(): the characters (wchar_t), the length at +8 */
#define VA_TEXT_WIDTH     0x0050EF40u /* Buffer::text_width(const String &) */
#define VA_RM_ADD_RECT    0x0051F3D0u /* IFaceRenderManager::add(IFaceTex *, const short rect[4], 0xAABBGGRR, type) */
#define VA_IFACE_RM       0x00EBD1C0u
#define VT_BUTTON_REDRAW  0x00B3ACBCu /* SetupWin vtable slot: on_button_redraw(Button *, int) */
#define VT_BUTTON_CLICKED 0x00B3ADF0u /* SetupWin vtable slot: on_button_clicked(String const &) */
#define SW_MODE           0x1F24      /* & 2: single player */
#define SW_COMBOS         0x20BC      /* ComboBox * by combo id */
#define SW_PLAYERS        0x25D4      /* the players panel (inside SetupWin) */
#define SW_RULES          0x2A6C      /* the rules panel */
#define SW_CUSTOM         0x2F04      /* CUSTOMWIN, the minor rules */
#define VT_SHOW           0x18
#define VT_RESIZE         0x20        /* Window: (w, h, 0, 0), as the game's layout calls it */
#define VT_FIND_BUTTON    0x424       /* Window: button by name (String const &, int) */
#define VT_FIND_TEX       0xA4        /* SetupWin: IFACETEX by name (String const &, int, int *) */
#define WIN_PARENT        0x74
#define WIN_RECT          0x126       /* short left, right, top, bottom, in the parent's coordinates */
#define WIN_BUFFER        0x154       /* its Buffer, the font at +0x7C (Window +0x1D0) */
#define COMBO_TITLE       0x550       /* String: the label, written right-aligned left of the field */
#define COMBO_ITEM        0x568
#define ID_STYLE          0x31        /* Map Style */
#define ID_OTHERS         0x33        /* Other Nations: item id = the count */
#define SLOT_COMPUTER     1           /* name combo items (0..7): 1..3 computers, 4 Closed, 5 Open */
#define SLOT_CLOSED       4
#define SLOT_OPEN         5
#define N_COMBOS          0x4E
#define N_STYLES          23          /* rules.xml "mapstyles"; picture 23 = any other (a map file) */
#define RENDER_SOLID      5
#define ABGR(r, g, b, a)  (((unsigned)(a) << 24) | ((unsigned)(b) << 16) | ((unsigned)(g) << 8) | (unsigned)(r))

typedef int(__attribute__((thiscall)) *fn0_t)(void *self);
typedef int(__attribute__((thiscall)) *move_t)(void *self, int x, int y);
typedef void(__attribute__((thiscall)) *resize_t)(void *self, int w, int h, int a, int b);
typedef void(__attribute__((thiscall)) *show_t)(void *self, int a);
typedef int(__attribute__((thiscall)) *text_width_t)(void *self, const void *str);
typedef void(__attribute__((thiscall)) *process_change_t)(void *sw, int id, int item, int a, int b);
typedef void(__attribute__((thiscall)) *update_iface_t)(void *sw, int a, int b);
typedef void(__attribute__((thiscall)) *request_change_t)(void *sw, int id, int item, int b);
typedef unsigned char(__attribute__((thiscall)) *is_host_t)(void *self);
typedef void(__attribute__((thiscall)) *ctor_t)(void *s, const char *text);
typedef void(__attribute__((thiscall)) *close_t)(void *s);
typedef const wchar_t *(__attribute__((thiscall)) *str_t)(void *s);
typedef void(__attribute__((thiscall)) *add_rect_t)(void *self, const void *tex, const short *rect, unsigned color,
                                                    int type);
typedef int(__attribute__((thiscall)) *button_redraw_t)(void *sw, void *button, int id);
typedef void(__attribute__((thiscall)) *button_clicked_t)(void *sw, void *name);

static int g_enabled;
UINT_PTR g_layout_back;
static void *g_orig_redraw, *g_orig_clicked;
static char *g_mappic;

void setup_layout_load_config(const char *ini_path)
{
    g_enabled = GetPrivateProfileIntA("ui", "setup_layout", 1, ini_path);
}

static char *combo(char *sw, int id) { return *(char **)(sw + SW_COMBOS + 4 * id); }
static short *rect(char *w) { return (short *)(w + WIN_RECT); }
static int visible(char *w) { return w && ((fn0_t)VA(VA_IS_VISIBLE))(w); }
static void hide(char *w)
{
    if (visible(w))
        ((fn0_t)VA(VA_WIN_HIDE))(w);
}
static void show(char *w)
{
    if (w && !visible(w))
        ((show_t)(*(void ***)w)[VT_SHOW / 4])(w, 0);
}

static void place(char *w, int x, int y, int width, int height)
{
    short *r = rect(w);
    if (r[0] == x && r[2] == y && r[1] - r[0] == width && r[3] - r[2] == height)
        return;
    ((move_t)VA(VA_WIN_MOVE))(w, x, y);
    ((resize_t)(*(void ***)w)[VT_RESIZE / 4])(w, width, height, 0, 0);
}

static int label_width(char *c)
{
    return ((text_width_t)VA(VA_TEXT_WIDTH))(c + WIN_BUFFER, c + COMBO_TITLE);
}

/* A child found by name: find_button takes two arguments, find_tex three (thiscall, callee-pop). */
static void *find_named(char *win, int vt, const char *name)
{
    unsigned char str[0x14] __attribute__((aligned(4))) = { 0 };
    ((ctor_t)VA(VA_STR_CTOR))(str, name);
    void *r;
    if (vt == VT_FIND_TEX)
        r = ((void *(__attribute__((thiscall)) *)(void *, void *, int, void *))(*(void ***)win)[vt / 4])(win, str, -1,
                                                                                                       NULL);
    else
        r = ((void *(__attribute__((thiscall)) *)(void *, void *, int))(*(void ***)win)[vt / 4])(win, str, 0);
    ((close_t)VA(VA_STRING_CLOSE))(str);
    return r == (void *)-1 ? NULL : r;
}

/* the shown rule combos of one panel, top to bottom */
static int shown_rules(char *sw, char *panel, char **out)
{
    int n = 0;
    for (int id = 0x30; id < N_COMBOS; id++) {
        char *c = combo(sw, id);
        if (c && *(char **)(c + WIN_PARENT) == panel && visible(c))
            out[n++] = c;
    }
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && rect(out[j])[2] < rect(out[j - 1])[2]; j--) {
            char *t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
    return n;
}

/* The major rules behind the widest label, the map square in the space right of them. */
static void layout_major(char *sw)
{
    char *panel = sw + SW_RULES, *list[N_COMBOS];
    int n = shown_rules(sw, panel, list);
    /* looked up every time: a later SetupWin can be built at the address of a closed one, and the
       button kept from that one was freed memory (crash in a match, 2026-11-29) */
    g_mappic = find_named(panel, VT_FIND_BUTTON, "rr_mappic");
    if (n == 0) {
        hide(g_mappic);
        return;
    }
    short *pr = rect(panel);
    int lw = 0;
    for (int i = 0; i < n; i++) {
        int w = label_width(list[i]);
        lw = w > lw ? w : lw;
    }
    int pw = pr[1] - pr[0], fw = rect(list[0])[1] - rect(list[0])[0];
    if (lw > pw * 2 / 5)
        lw = pw * 2 / 5;
    if (fw > pw * 2 / 5 || fw < 40)
        fw = pw * 3 / 10;
    int x = 16 + lw + 8; /* the combos' rects are in the panel's coordinates */
    static int logged[6];
    int now[6] = { n, pr[0], pr[1], lw, x, fw };
    if (memcmp(now, logged, sizeof now)) {
        memcpy(logged, now, sizeof now);
        logf_("setup layout: %d major rules, panel x %d..%d, labels %d, fields at %d, %d wide (first %d..%d, %d..%d)",
              n, pr[0], pr[1], lw, x, fw, rect(list[0])[0], rect(list[0])[1], rect(list[0])[2], rect(list[0])[3]);
    }
    for (int i = 0; i < n; i++) {
        short *r = rect(list[i]);
        place(list[i], x, r[2], fw, r[3] - r[2]);
    }
    if (!g_mappic)
        return;
    int top = rect(list[0])[2], bottom = rect(list[n - 1])[3];
    int left = x + fw + 16, right = pw - 18;
    int size = right - left < bottom - top ? right - left : bottom - top;
    if (size < 48) {
        hide(g_mappic);
        return;
    }
    place(g_mappic, left + (right - left - size) / 2, top + (bottom - top - size) / 2, size, size);
    show(g_mappic);
}

/* The minor rules in two columns, the first one the longer, each column's fields behind its
   widest label; the rows as far apart as the game put them. */
static void layout_minor(char *sw)
{
    char *panel = sw + SW_CUSTOM, *list[N_COMBOS];
    int n = shown_rules(sw, panel, list);
    if (n < 2)
        return;
    short *cr = rect(panel);
    int top = rect(list[0])[2], step = rect(list[1])[2] - rect(list[0])[2];
    if (step <= 0)
        return;
    int rows = (n + 1) / 2, gap = 24, l = 16, colw = (cr[1] - cr[0] - 16 - l - gap) / 2; /* CUSTOMWIN's coordinates */
    for (int col = 0; col < 2; col++) {
        int first = col * rows, last = col ? n : rows, lw = 0;
        for (int i = first; i < last; i++) {
            int w = label_width(list[i]);
            lw = w > lw ? w : lw;
        }
        int cl = l + col * (colw + gap), x = cl + lw + 8, fw = cl + colw - x;
        if (fw < 60)
            fw = 60;
        for (int i = first; i < last; i++) {
            short *r = rect(list[i]);
            place(list[i], x, top + (i - first) * step, fw, r[3] - r[2]);
        }
    }
}

static char *slot_button(char *sw, int k)
{
    char name[16] = "rr_add";
    if (k > 0) {
        strcpy(name, "rr_del0");
        name[6] = (char)('0' + k);
    }
    return find_named(sw + SW_PLAYERS, VT_FIND_BUTTON, name);
}

static int is_host(void)
{
    char *net = *(char **)VA(VA_NETSYS);
    return net && ((is_host_t)(*(void ***)net)[0x10 / 4])(net);
}

static int slot_item(char *sw, int k)
{
    char *c = combo(sw, k);
    return c ? *(int *)(c + COMBO_ITEM) : -1;
}

/* Multiplayer: the row "+" fills, the first Closed one, else the first Open one (0 = none). */
static int mp_free_slot(char *sw)
{
    for (int want = SLOT_CLOSED; want <= SLOT_OPEN; want++)
        for (int k = 1; k <= 7; k++)
            if (slot_item(sw, k) == want && visible(combo(sw, k)))
                return k;
    return 0;
}

static int mp_computer(char *sw, int k)
{
    int v = slot_item(sw, k);
    return v >= SLOT_COMPUTER && v < SLOT_CLOSED && visible(combo(sw, k));
}

/* Multiplayer, the host: "+" right of the free row's name field, "X" left of each computer's. */
static void layout_slots_mp(char *sw)
{
    int on = is_host();
    for (int k = 0; k <= 7; k++) {
        char *b = slot_button(sw, k);
        if (!b)
            continue;
        int row = k ? k : mp_free_slot(sw);
        char *at = row ? combo(sw, row) : NULL;
        if (!on || !at || (k && !mp_computer(sw, k))) {
            hide(b);
            continue;
        }
        short *r = rect(at);
        int h = r[3] - r[2];
        if (k)
            place(b, r[0] - h - 6, r[2], h, h);
        else
            place(b, r[1] + 8, r[2], 3 * h, h);
        show(b);
    }
}

/* Single player: Other Nations hidden, "+" on the first free row, "X" on each computer row. */
static void layout_slots(char *sw)
{
    int solo = (*(unsigned *)(sw + SW_MODE) & 2) != 0;
    if (!solo) {
        layout_slots_mp(sw);
        return;
    }
    char *others = combo(sw, ID_OTHERS);
    int count = others ? *(int *)(others + COMBO_ITEM) : 0;
    int on = solo && others && (!survival_setup_active() || survival_coop_test());
    if (solo && others)
        hide(others);
    for (int k = 0; k <= 7; k++) {
        char *b = slot_button(sw, k);
        if (!b)
            continue;
        char *at = k ? combo(sw, 0x10 + k) : (count < 7 ? combo(sw, count + 1) : NULL); /* colour / player */
        if (!on || !at || (k && k > count)) {
            hide(b);
            continue;
        }
        short *r = rect(at);
        int h = r[3] - r[2];
        place(b, r[0], r[2], k ? r[1] - r[0] : 3 * h, h);
        show(b);
    }
}

__attribute__((used)) void c_setup_layout(char *sw)
{
    if (!sw)
        return;
    layout_major(sw);
    layout_minor(sw);
    layout_slots(sw);
}

void hk_setup_layout(void);
__asm__(".intel_syntax noprefix\n"
        ".globl _hk_setup_layout\n_hk_setup_layout:\n" HOOK_ENTER
        "    sub esp, 12\n"
        "    push esi\n" /* the SetupWin (update_interface's this) */
        "    call _c_setup_layout\n"
        "    add esp, 16\n" HOOK_LEAVE
        "    test byte ptr [esi+0x1F24], 2\n" /* the bytes the jmp replaced */
        "    jmp dword ptr [_g_layout_back]\n"
        ".att_syntax prefix\n");

/* A pick as SetupWin::on_combobox_select makes it in single player: process_combo_change(id,
   item, 0, 0), then update_interface(0, 0), which shows / hides the rows (make_combo_change only
   sets the item, the screen stayed as it was). */
static void pick(char *sw, int id, int item)
{
    ((process_change_t)VA(VA_PROCESS_CHANGE))(sw, id, item, 0, 0);
}

static void refresh(char *sw) { ((update_iface_t)VA(VA_UPDATE_IFACE))(sw, 0, 0); }

/* Removes computer row k (1..count): the rows under it move up with their nation and team. */
static void remove_row(char *sw, int k)
{
    char *others = combo(sw, ID_OTHERS);
    int count = others ? *(int *)(others + COMBO_ITEM) : 0;
    if (k < 1 || k > count)
        return;
    for (int j = k; j < count; j++) {
        static const int bases[2] = { 8, 0x28 }; /* nation, team */
        for (int b = 0; b < 2; b++) {
            char *from = combo(sw, bases[b] + j + 1), *to = combo(sw, bases[b] + j);
            if (from && to && *(int *)(to + COMBO_ITEM) != *(int *)(from + COMBO_ITEM))
                pick(sw, bases[b] + j, *(int *)(from + COMBO_ITEM));
        }
    }
    pick(sw, ID_OTHERS, count - 1);
    refresh(sw);
    logf_("setup layout: computer player %d removed, %d left", k, count - 1);
}

__attribute__((used, thiscall)) static void c_sl_clicked(char *sw, void *name)
{
    char a[16] = { 0 };
    if (name && *(void **)name) {
        const wchar_t *w = ((str_t)VA(VA_STR_STR))(name);
        int len = *(unsigned short *)((char *)name + 8);
        for (int i = 0; w && i < len && i < (int)sizeof a - 1; i++)
            a[i] = w[i] < 128 ? (char)w[i] : '?';
    }
    if (!strcmp(a, "rr_mappic"))
        return;
    int add = !strcmp(a, "rr_add"), del = !strncmp(a, "rr_del", 6) && a[6] >= '1' && a[6] <= '7' && !a[7];
    if (!(*(unsigned *)(sw + SW_MODE) & 2) && (add || del)) { /* multiplayer */
        int k = add ? mp_free_slot(sw) : a[6] - '0';
        if (is_host() && k >= 1 && (add || mp_computer(sw, k))) {
            ((request_change_t)VA(VA_REQUEST_CHANGE))(sw, k, add ? SLOT_COMPUTER : SLOT_CLOSED, 0);
            logf_("setup layout: multiplayer row %d %s", k, add ? "made a computer player" : "closed");
        }
        return;
    }
    if (!strcmp(a, "rr_add")) {
        char *others = combo(sw, ID_OTHERS);
        int count = others ? *(int *)(others + COMBO_ITEM) : 7;
        if (count < 7) {
            pick(sw, ID_OTHERS, count + 1);
            refresh(sw);
            logf_("setup layout: computer player added, %d now", count + 1);
        }
        return;
    }
    if (!strncmp(a, "rr_del", 6) && a[6] >= '1' && a[6] <= '7' && !a[7]) {
        remove_row(sw, a[6] - '0');
        return;
    }
    ((button_clicked_t)g_orig_clicked)(sw, name);
}

static void fill(void *rm, int l, int t, int r, int b, unsigned color)
{
    short q[4] = { (short)l, (short)r, (short)t, (short)b };
    ((add_rect_t)VA(VA_RM_ADD_RECT))(rm, NULL, q, color, RENDER_SOLID);
}

/* the map square: the style's picture in a dark steel frame */
static void draw_mappic(char *sw, char *button)
{
    short *r = rect(button);
    int w = r[1] - r[0], h = r[3] - r[2];
    char *style = combo(sw, ID_STYLE);
    int item = style ? *(int *)(style + COMBO_ITEM) : 0;
    char name[16] = "rr_map_";
    int i = item >= 0 && item < N_STYLES ? item : N_STYLES;
    name[7] = (char)(i >= 10 ? '0' + i / 10 : '0' + i);
    name[8] = (char)(i >= 10 ? '0' + i % 10 : 0);
    void *tex = find_named(sw, VT_FIND_TEX, name);
    static int logged_item = -1;
    if (item != logged_item) {
        logged_item = item;
        logf_("setup layout: map style %d, picture %s %s, square %dx%d", item, name, tex ? "found" : "NOT found", w, h);
    }
    void *rm = (void *)VA(VA_IFACE_RM);
    /* the frame as strips around the picture, none under it: the render manager may draw the
       untextured quads after the textured ones, and a dark plate under the picture covered it */
    unsigned rim = ABGR(150, 152, 156, 255), dark = ABGR(20, 22, 26, 255);
    fill(rm, 0, 0, w, 1, rim);
    fill(rm, 0, h - 1, w, h, rim);
    fill(rm, 0, 1, 1, h - 1, rim);
    fill(rm, w - 1, 1, w, h - 1, rim);
    fill(rm, 1, 1, w - 1, 3, dark);
    fill(rm, 1, h - 3, w - 1, h - 1, dark);
    fill(rm, 1, 3, 3, h - 3, dark);
    fill(rm, w - 3, 3, w - 1, h - 3, dark);
    if (tex) {
        short q[4] = { 3, (short)(w - 3), 3, (short)(h - 3) };
        ((add_rect_t)VA(VA_RM_ADD_RECT))(rm, tex, q, ABGR(255, 255, 255, 255), 1);
    }
}

__attribute__((used, thiscall)) static int c_sl_button_redraw(char *sw, char *button, int id)
{
    if (button && button == g_mappic) {
        draw_mappic(sw, button);
        return 1;
    }
    return ((button_redraw_t)g_orig_redraw)(sw, button, id);
}

static void swap_slot(void **slot, void *to, void **orig)
{
    DWORD old;
    *orig = *slot;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    *slot = to;
    VirtualProtect(slot, 4, old, &old);
}

void setup_layout_install(void)
{
    if (!g_enabled)
        return;
    static const unsigned char sig[7] = { 0xF6, 0x86, 0x24, 0x1F, 0x00, 0x00, 0x02 };
    unsigned char *at = (unsigned char *)VA(VA_LAYOUT_END);
    if (memcmp(at, sig, sizeof sig) != 0) {
        logf_("setup layout: signature mismatch at SetupWin::update_interface, the game's layout");
        g_enabled = 0;
        return;
    }
    g_layout_back = VA(VA_LAYOUT_BACK);
    hook_jmp5(at, hk_setup_layout); /* jmp + 2 nops */
    DWORD old;
    VirtualProtect(at + 5, 2, PAGE_EXECUTE_READWRITE, &old);
    memset(at + 5, 0x90, 2);
    VirtualProtect(at + 5, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    /* after unitbans.c and survival.c: whatever is in the slots now is called for the rest */
    swap_slot((void **)VA(VT_BUTTON_REDRAW), (void *)c_sl_button_redraw, &g_orig_redraw);
    swap_slot((void **)VA(VT_BUTTON_CLICKED), (void *)c_sl_clicked, &g_orig_clicked);
    logf_("setup layout: on (rules in place, map picture, + / X for computer players)");
}
