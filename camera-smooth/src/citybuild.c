/*
 * Scenario Editor: place a whole plan of buildings and units at once (a tool for making
 * scenarios, [debug] city_builder=1; the user, 2026-11-30: a metropolis to bomb for a trailer).
 * A CITY button left of editorplay.c's PLAY button reads city_plan.txt beside ron_camera.ini and
 * places every line through the editor's own placing, as a click with the mouse would:
 *
 *   T <player> <tech name>                research a technology (an age) if not yet researched
 *   B <player> <x> <y> <building name>    ScenarioEditor::add_build (x, y in tiles)
 *   U <player> <x> <y> <n> <unit name>    ScenarioEditor::add_unit, n times
 *   D <player> <type name>                ScenarioEditor::delete_object on every one of the player's
 *   Z <player> <x> <y> <r>                deletes the player's units within r tiles of x, y
 *   # comment
 *
 * Players are the game's indices (the editor's selected one is Console +0x298). Names are the
 * TYPENAMEs (ScenarioFuncSet::get_type_index, as scripts name types). Before placing it logs the
 * map's size and where each player's buildings stand, which is what the plan is made from.
 * Editor only; the result is saved with the scenario like anything placed by hand.
 */
#include "ron.h"
#include <stdio.h>
#include <string.h>

#define VA_SCEN_EDITOR   0x00E7F8DCu
#define VA_CONSOLE       0x00C06210u
#define VA_WORLD         0x00C06188u
#define VA_OBJECTS       0x00C0618Cu
#define VA_TYPES         0x00E85DDCu /* TypeData *[] */
#define VA_GET_TYPE      0x00A03480u /* ScenarioFuncSet::get_type_index(const String &, int): ecx, edx */
#define VA_TYPES_REF     0x00AD067Cu /* Types & (GameAccess::types) */
#define VA_TYPES_BY_NAME 0x00668F30u /* Types::get_type_index(const String &, int): by TYPENAME (+0xB0), thiscall */
#define VA_ADD_BUILD     0x0099CFD0u /* ScenarioEditor::add_build(player, x, y, type), thiscall, ret 0x10 */
#define VA_ADD_UNIT      0x0099C750u /* ScenarioEditor::add_unit: ecx player, edx type, stack x, y, 1, 1,
                                        Group * 0, has facing, facing, -1; caller pops 0x20 */
#define VA_DELETE        0x0099EBB0u /* ScenarioEditor::delete_object(player, id), thiscall, ret 8 */
#define VA_RESEARCH      0x0099E9D0u /* ScenarioEditor::research_tech(player, type, library), thiscall */
#define VA_TECH_BITS     0x00E40FA8u /* + player * 0x6EEC: a bit per type the player has */
#define VA_STRING_CTOR   0x00A1D660u
#define VA_STRING_CLOSE  0x00A1CF40u

#define CON_PLAYER   0x298
#define WORLD_W      0x18 /* tiles (add_build's bounds check) */
#define WORLD_H      0x1C
#define LEADER_SIZE  0x6EEC
#define OBJS_UNITS_N 0x15C
#define OBJS_BUILD_N 0x184
#define FIRST_BUILD  2000
#define OBJ_FLAGS    0x08
#define OBJ_X        0x10
#define OBJ_Y        0x14
#define COORD_KEY    0x63637
#define TILE         192

typedef void(__attribute__((thiscall)) *fn_v)(void *self);
typedef void(__attribute__((thiscall)) *str_ctor_t)(void *self, const char *s);
typedef int(__attribute__((thiscall)) *add_build_t)(void *self, int player, int x, int y, int type);
typedef int(__attribute__((thiscall)) *by_typename_t)(void *self, const void *name, int a);
typedef void(__attribute__((thiscall)) *delete_t)(void *self, int player, int id);
typedef void(__attribute__((thiscall)) *research_t)(void *self, int player, int type, int library);

static int g_on;
static char g_plan[MAX_PATH];

void citybuild_load_config(const char *ini_path)
{
    g_on = GetPrivateProfileIntA("debug", "city_builder", 0, ini_path);
    snprintf(g_plan, sizeof g_plan, "%s", ini_path);
    char *slash = strrchr(g_plan, '\\');
    snprintf(slash ? slash + 1 : g_plan, sizeof g_plan - (size_t)(slash ? slash + 1 - g_plan : 0), "city_plan.txt");
}

int citybuild_wanted(void) { return g_on; }

static int type_index(const char *name)
{
    _Alignas(4) unsigned char str[64] = { 0 };
    ((str_ctor_t)VA(VA_STRING_CTOR))(str, name);
    int r;
    void *fn = (void *)VA(VA_GET_TYPE);
    int c = (int)(UINT_PTR)str, d = 0;
    __asm__ volatile("call *%[fn]" : "=a"(r), "+c"(c), "+d"(d) : [fn] "r"(fn) : "memory", "cc");
    if (r < 0) /* the scenario editor's own buildings (House B2, Office A1 ...) share their NAMEs */
        r = ((by_typename_t)VA(VA_TYPES_BY_NAME))(*(void **)VA(VA_TYPES_REF), str, 0);
    ((fn_v)VA(VA_STRING_CLOSE))(str);
    return r;
}

static int add_unit(int player, int type, int x, int y)
{
    int r;
    void *fn = (void *)VA(VA_ADD_UNIT);
    int c = player, d = type;
    __asm__ volatile("pushl $-1\n\t"
                     "pushl $0\n\t"
                     "pushl $0\n\t"
                     "pushl $0\n\t"
                     "pushl $1\n\t"
                     "pushl $1\n\t"
                     "pushl %[y]\n\t"
                     "pushl %[x]\n\t"
                     "call *%[fn]\n\t"
                     "addl $0x20, %%esp"
                     : "=a"(r), "+c"(c), "+d"(d)
                     : [fn] "r"(fn), [x] "r"(x), [y] "r"(y)
                     : "memory", "cc");
    return r;
}

static char *object(int p, int id)
{
    char *objs = *(char **)VA(VA_OBJECTS);
    char **arr = objs ? *(char ***)(objs + 0x14 + 0x1C * p) : NULL;
    char *o = arr ? arr[id] : NULL;
    return o && (o[OBJ_FLAGS] & 1) ? o : NULL;
}

static void dump(void)
{
    char *w = *(char **)VA(VA_WORLD), *con = *(char **)VA(VA_CONSOLE), *objs = *(char **)VA(VA_OBJECTS);
    if (!w || !con || !objs)
        return;
    logf_("city builder: map %d x %d tiles, the editor's player %d", *(int *)(w + WORLD_W), *(int *)(w + WORLD_H),
          *(int *)(con + CON_PLAYER));
    for (int p = 0; p < 8; p++) {
        int nu = *(int *)(objs + OBJS_UNITS_N + 4 * p), nb = *(int *)(objs + OBJS_BUILD_N + 4 * p);
        int k = 0, x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
        for (int id = FIRST_BUILD; id < nb; id++) {
            char *o = object(p, id);
            if (!o)
                continue;
            int x = (*(int *)(o + OBJ_X) ^ COORD_KEY) / TILE, y = (*(int *)(o + OBJ_Y) ^ COORD_KEY) / TILE;
            k++;
            x0 = x < x0 ? x : x0, y0 = y < y0 ? y : y0, x1 = x > x1 ? x : x1, y1 = y > y1 ? y : y1;
        }
        if (nu > 0 || k > 0)
            logf_("city builder: player %d, unit slots %d, %d buildings in tiles x %d..%d, y %d..%d", p, nu, k, x0, x1,
                  y0, y1);
    }
}

void citybuild_run(void)
{
    char *se = *(char **)VA(VA_SCEN_EDITOR), *con = *(char **)VA(VA_CONSOLE);
    if (!se || !con)
        return;
    dump();
    FILE *f = fopen(g_plan, "r");
    if (!f) {
        logf_("city builder: no %s, only the map above", g_plan);
        return;
    }
    int saved = *(int *)(con + CON_PLAYER);
    int built = 0, units = 0, techs = 0, failed = 0, line_no = 0, zapped = 0;
    char line[256], last_bad[64] = "";
    static struct {
        char name[48];
        int type;
    } cache[96];
    int cached = 0;
    while (fgets(line, sizeof line, f)) {
        line_no++;
        char *nl = strpbrk(line, "\r\n");
        if (nl)
            *nl = 0;
        if (!line[0] || line[0] == '#')
            continue;
        char kind = 0;
        int p = -1, x = 0, y = 0, n = 1, used = 0;
        if (line[0] == 'Z') {
            int r = 0;
            if (sscanf(line, "Z %d %d %d %d", &p, &x, &y, &r) == 4 && p >= 0 && p < 8) {
                char *objs = *(char **)VA(VA_OBJECTS);
                int nu = *(int *)(objs + OBJS_UNITS_N + 4 * p), gone = 0;
                long long rr = (long long)r * TILE, cx = x * TILE + TILE / 2, cy = y * TILE + TILE / 2;
                for (int id = 0; id < nu; id++) {
                    char *o = object(p, id);
                    if (!o)
                        continue;
                    long long dx = (*(int *)(o + OBJ_X) ^ COORD_KEY) - cx, dy = (*(int *)(o + OBJ_Y) ^ COORD_KEY) - cy;
                    if (dx * dx + dy * dy <= rr * rr) {
                        ((delete_t)VA(VA_DELETE))(se, p, id);
                        gone++;
                    }
                }
                zapped += gone;
            }
            continue;
        }
        if (line[0] == 'T' || line[0] == 'D')
            sscanf(line, "%c %d %n", &kind, &p, &used);
        else if (line[0] == 'B')
            sscanf(line, "%c %d %d %d %n", &kind, &p, &x, &y, &used);
        else if (line[0] == 'U')
            sscanf(line, "%c %d %d %d %d %n", &kind, &p, &x, &y, &n, &used);
        const char *name = line + used;
        if (!kind || p < 0 || p > 7 || !used || !*name) {
            logf_("city builder: line %d not understood: %s", line_no, line);
            continue;
        }
        int type = -1, i;
        for (i = 0; i < cached; i++)
            if (!strcmp(cache[i].name, name)) {
                type = cache[i].type;
                break;
            }
        if (i == cached) {
            type = type_index(name);
            if (cached < 96) {
                snprintf(cache[cached].name, sizeof cache[cached].name, "%s", name);
                cache[cached++].type = type;
            }
            logf_("city builder: \"%s\" is type %d", name, type);
        }
        if (type < 0) {
            failed++;
            continue;
        }
        *(int *)(con + CON_PLAYER) = p;
        int wx = x * TILE + TILE / 2, wy = y * TILE + TILE / 2;
        if (kind == 'D') {
            char *objs = *(char **)VA(VA_OBJECTS);
            int gone = 0, nu = *(int *)(objs + OBJS_UNITS_N + 4 * p), nb = *(int *)(objs + OBJS_BUILD_N + 4 * p);
            for (int pass = 0; pass < 2; pass++)
                for (int id = pass ? FIRST_BUILD : 0; id < (pass ? nb : nu); id++) {
                    char *o = object(p, id);
                    if (o && *(int *)(*(char **)(o + 0x18) + 4) == type) {
                        ((delete_t)VA(VA_DELETE))(se, p, id);
                        gone++;
                    }
                }
            logf_("city builder: %d of player %d's %s removed", gone, p, name);
        } else if (kind == 'T') {
            const unsigned char *bits = (const unsigned char *)VA(VA_TECH_BITS) + p * LEADER_SIZE;
            if (!(bits[type >> 3] & (1 << (type & 7)))) {
                ((research_t)VA(VA_RESEARCH))(se, p, type, 1);
                techs++;
            }
        } else if (kind == 'B') {
            int r = ((add_build_t)VA(VA_ADD_BUILD))(se, p, wx, wy, type);
            if (built + failed < 3)
                logf_("city builder: add_build %s at %d,%d gave %d", name, x, y, r);
            if (r >= 0)
                built++;
            else {
                failed++;
                snprintf(last_bad, sizeof last_bad, "%s at %d,%d", name, x, y);
            }
        } else {
            for (int k = 0; k < n; k++) {
                /* a small spread so a group does not stand on one point */
                int dx = (k % 4) * 48 - 72, dy = (k / 4 % 4) * 48 - 72;
                /* refused (a building or rough ground there): the nearest spots around, a tile apart */
                static const signed char k_try[][2] = { { 0, 0 },  { 1, 0 },  { 0, 1 },  { -1, 0 }, { 0, -1 },
                                                        { 1, 1 },  { -1, 1 }, { 1, -1 }, { -1, -1 }, { 2, 0 },
                                                        { 0, 2 },  { -2, 0 }, { 0, -2 }, { 2, 2 },  { -2, -2 },
                                                        { 3, 0 },  { 0, 3 },  { -3, 0 }, { 0, -3 } };
                int ok = 0;
                for (unsigned t = 0; t < sizeof k_try / sizeof k_try[0] && !ok; t++)
                    ok = add_unit(p, type, wx + dx + k_try[t][0] * TILE, wy + dy + k_try[t][1] * TILE) >= 0;
                if (ok)
                    units++;
                else
                    failed++;
            }
        }
    }
    fclose(f);
    *(int *)(con + CON_PLAYER) = saved;
    logf_("city builder: %d units removed; %d buildings, %d units, %d technologies placed, %d refused; last refused "
          "building: %s",
          zapped, built, units, techs, failed, last_bad[0] ? last_bad : "none");
}
