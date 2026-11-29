/*
 * Radar Truck (paradrop data mod: unit 344, type 0x18A): a Modern / Information Age vehicle from
 * the Factory that sees what moves in the fog.
 *
 *  - Its range is drawn as a circle on the ground in its owner's colour, for every player, also
 *    through the fog of war: everybody can see where a radar is looking.
 *  - Inside the range of the local player's radars (and their allies'), every enemy unit the
 *    local player cannot see gets a red ring on the ground and every enemy building a red
 *    rectangle around its plot.
 *
 * Where: ObjectsOut::draw_underlays draws the ground rings of all visible objects and ends by
 * flushing circle batch 5 (call GraphicPieces::flush_batch at 0x006550E7). That call is pointed at
 * hk_radar_flush, which adds the radar's rings with draw_circle / draw_thick_rectangle first and
 * then jumps on to flush_batch with the caller's arguments.
 *
 * Drawing only: nothing in the simulation changes, so it cannot desync. The unit itself is data
 * (unitrules.xml), which every player of a multiplayer game must have alike.
 */
#include "ron.h"
#include <string.h>

#define VA_CALL_SITE     0x006550E7u /* ObjectsOut::draw_underlays: call GraphicPieces::flush_batch(5, ...) */
#define VA_FLUSH_BATCH   0x00905F50u /* GraphicPieces::flush_batch(RenderBatchType, int), thiscall, ret 8 */
#define VA_DRAW_CIRCLE   0x008C6040u /* draw_circle (airdrop.c's wrapper) */
#define VA_DRAW_RECT     0x008C6180u /* draw_thick_rectangle(Coord x, y, z, int w (ecx), int h (edx), Color) */
#define VA_CONSOLE_PTR   0x00C06210u /* Console *: +0x298 local player */
#define VA_LEADERS       0x00E3A390u /* Leader[8], 0x6EEC each */
#define VA_IS_ALLY       0x006EDB50u /* LeaderData::is_ally(int player) const, ret 4 */
#define VA_IS_ENEMY      0x006EBAA0u /* LeaderData::is_enemy(int player) const, ret 4 */
#define VA_OBJECTS       0x00C0618Cu /* Objects *: + 0x14 + 0x1C * p = object pointers by id */
#define VA_TEAM_COLORS   0x00E39CE0u /* TeamColor[], 0x64 each, by [leader + 0x6928] */
#define VA_TC_GET_UNIT   0x008C2DB0u /* TeamColor::get_unit(Color *out), ret 4 */
#define VA_RED           0x00C8CF18u /* TEAM_COLOR_IFACE_RED, a 12-byte Color */
#define VA_GAMEC         0x00C061E8u /* Game *: +0x820 & 0x42 = the whole map is shown */

#define RADAR_TYPE       0x18A       /* unitrules.xml unit 344 (was the campaign's Greek Mercenaries) */
#define RADAR_TILES      90          /* the range, in tiles */
#define TILE             192
#define LEADER_SIZE      0x6EEC
#define OBJ_FLAGS        0x08
#define OBJ_OWNER        0x09
#define OBJ_Z            0x0C
#define OBJ_X            0x10
#define OBJ_Y            0x14
#define OBJ_TYPE         0x18
#define COORD_KEY        0x63637
#define OBJS_UNITS_N     0x15C
#define OBJS_BUILD_N     0x184
#define FIRST_BUILD      2000
#define VT_IS_SEEN       0x48        /* (player, 0): seen by that player; units and buildings */
#define TD_W             0x234       /* building plot, tiles */
#define TD_H             0x238
#define MAX_RADARS       64

typedef int(__attribute__((thiscall)) *fn_i_i)(void *self, int a);
typedef int(__attribute__((thiscall)) *fn_i_ii)(void *self, int a, int b);

int g_radar_enabled;
UINT_PTR g_va_flush_batch;
extern UINT_PTR g_va_draw_circle;                                       /* airdrop.c */
void ad_draw_circle(int x, int y, int z, int radius, const void *color); /* airdrop.c */
void circle_batch_room(void);                                            /* rally.c */

void radar_load_config(const char *ini_path)
{
    g_radar_enabled = GetPrivateProfileIntA("gameplay", "radar_truck", 1, ini_path);
}

static char *leader(int p) { return (char *)VA(VA_LEADERS) + (size_t)p * LEADER_SIZE; }
static int local_player(void)
{
    char *c = *(char **)VA(VA_CONSOLE_PTR);
    int p = c ? *(int *)(c + 0x298) : -1;
    return p >= 0 && p < 8 ? p : -1;
}
static char *object(char *objs, int p, int id)
{
    char **arr = *(char ***)(objs + 0x14 + 0x1C * p);
    char *o = arr ? arr[id] : NULL;
    return o && (o[OBJ_FLAGS] & 1) ? o : NULL;
}
static int type_of(char *o)
{
    char *td = *(char **)(o + OBJ_TYPE);
    return td ? *(int *)(td + 4) : -1;
}
static int ox(char *o) { return *(int *)(o + OBJ_X) ^ COORD_KEY; }
static int oy(char *o) { return *(int *)(o + OBJ_Y) ^ COORD_KEY; }
static int oz(char *o) { return *(int *)(o + OBJ_Z) ^ COORD_KEY; }

/* draw_thick_rectangle: x, y, z and the 12-byte Color on the stack (caller cleans 0x18), the plot's
   width in ecx and height in edx, in tiles */
void radar_rect(int x, int y, int z, int w, int h, const void *color);
__asm__(".intel_syntax noprefix\n"
        ".globl _radar_rect\n"
        "_radar_rect:\n"
        "    push ebp\n"
        "    mov ebp, esp\n"
        "    push esi\n"
        "    push edi\n"
        "    push ebx\n"
        "    call _circle_batch_room\n"
        "    mov esi, [ebp+28]\n"
        "    push dword ptr [esi+8]\n"
        "    push dword ptr [esi+4]\n"
        "    push dword ptr [esi]\n"
        "    push dword ptr [ebp+16]\n" /* z */
        "    push dword ptr [ebp+12]\n" /* y */
        "    push dword ptr [ebp+8]\n"  /* x */
        "    mov ecx, [ebp+20]\n"       /* w */
        "    mov edx, [ebp+24]\n"       /* h */
        "    mov eax, [_g_va_draw_rect]\n"
        "    call eax\n"
        "    add esp, 24\n"
        "    pop ebx\n"
        "    pop edi\n"
        "    pop esi\n"
        "    pop ebp\n"
        "    ret\n"
        ".att_syntax prefix\n");
UINT_PTR g_va_draw_rect;

/* The filled marks: the shapes (world points round the edge) are kept while the map is drawn and
   filled in Console::on_redraw (rankfx.c), over the map and under every window, as rows of flat
   rectangles 2 pixels high between the shape's projected edges. The game has no filled ground shape:
   draw_diamond 0x008C4CA0 draws a tile's terrain mesh as lines only, and draw_circle under 0xC0 is a
   ring quad. */
#define VA_IFACE_RM   0x00EBD1C0u
#define VA_RM_ADD     0x0051F3D0u /* IFaceRenderManager::add(IFaceTex *, const short rect[4], color, type) */
#define RENDER_SOLID  5
#define FILL_COLOR    0x601818D0u /* 0xAABBGGRR: red, see-through */
#define MAX_SHAPES    800
#define SHAPE_PTS     16
typedef void(__attribute__((thiscall)) *rm_add_t)(void *self, const void *tex, const short *rect, unsigned color, int type);
typedef struct { short n; int z; int x[SHAPE_PTS], y[SHAPE_PTS]; } shape_t;
static shape_t g_shapes[MAX_SHAPES];
static int g_nshapes;
static DWORD g_shapes_tick;

static void shape_rect(int x, int y, int z, int w, int h)
{
    if (g_nshapes >= MAX_SHAPES)
        return;
    shape_t *s = &g_shapes[g_nshapes++];
    int hw = w * TILE / 2, hh = h * TILE / 2;
    s->n = 4, s->z = z;
    s->x[0] = x - hw, s->y[0] = y - hh;
    s->x[1] = x + hw, s->y[1] = y - hh;
    s->x[2] = x + hw, s->y[2] = y + hh;
    s->x[3] = x - hw, s->y[3] = y + hh;
}

static void shape_disc(int x, int y, int z, int r)
{
    if (g_nshapes >= MAX_SHAPES)
        return;
    /* cos / sin of 22.5-degree steps, x 1000 */
    static const short k[SHAPE_PTS][2] = { { 1000, 0 },     { 924, 383 },   { 707, 707 },   { 383, 924 },
                                           { 0, 1000 },     { -383, 924 },  { -707, 707 },  { -924, 383 },
                                           { -1000, 0 },    { -924, -383 }, { -707, -707 }, { -383, -924 },
                                           { 0, -1000 },    { 383, -924 },  { 707, -707 },  { 924, -383 } };
    shape_t *s = &g_shapes[g_nshapes++];
    s->n = SHAPE_PTS, s->z = z;
    for (int i = 0; i < SHAPE_PTS; i++)
        s->x[i] = x + r * k[i][0] / 1000, s->y[i] = y + r * k[i][1] / 1000;
}

/* rankfx.c's Console::on_redraw: the shapes of the last map frame, filled */
void radar_draw_screen(void)
{
    if (!g_nshapes || GetTickCount() - g_shapes_tick > 250)
        return;
    char *con = *(char **)VA(VA_CONSOLE_PTR);
    if (!con)
        return;
    short *cr = (short *)(con + 0x126);
    float top = 0.0f, bottom = (float)(cr[3] - cr[2]) + 200.0f, right = (float)(cr[1] - cr[0]);
    for (int i = 0; i < g_nshapes; i++) {
        shape_t *s = &g_shapes[i];
        float px[SHAPE_PTS], py[SHAPE_PTS], y0 = 1e9f, y1 = -1e9f;
        int ok = 1;
        for (int k = 0; k < s->n && ok; k++) {
            ok = rankfx_project((float)s->x[k], (float)s->y[k], (float)s->z, &px[k], &py[k]);
            rankfx_console_to_rm(&px[k], &py[k]);
            y0 = py[k] < y0 ? py[k] : y0;
            y1 = py[k] > y1 ? py[k] : y1;
        }
        if (!ok || y1 < top || y0 > bottom || y1 - y0 > 2000.0f)
            continue;
        for (int row = (int)y0; row < (int)y1 + 1; row += 2) {
            float yc = (float)row + 1.0f, xl = 1e9f, xr = -1e9f;
            for (int k = 0; k < s->n; k++) {
                int k2 = (k + 1) % s->n;
                float ya = py[k], yb = py[k2];
                if ((yc < ya) == (yc < yb))
                    continue; /* the row does not cross this edge */
                float xc = px[k] + (yc - ya) * (px[k2] - px[k]) / (yb - ya);
                xl = xc < xl ? xc : xl;
                xr = xc > xr ? xc : xr;
            }
            if (xr <= xl || xr < 0.0f || xl > right + 200.0f)
                continue;
            short rect[4] = { (short)(xl + 0.5f), (short)(xr + 0.5f), (short)row, (short)(row + 2) };
            ((rm_add_t)VA(VA_RM_ADD))((void *)VA(VA_IFACE_RM), NULL, rect, FILL_COLOR, RENDER_SOLID);
        }
    }
}

static void team_color(int p, unsigned char *c, unsigned alpha)
{
    void *tc = (char *)VA(VA_TEAM_COLORS) + 0x64 * *(unsigned char *)(leader(p) + 0x6928);
    ((fn_i_i)VA(VA_TC_GET_UNIT))(tc, (int)c);
    *(unsigned *)c = (*(unsigned *)c & 0xFFFFFF) | (alpha << 24);
}

typedef struct { int x, y, z, p; } radar_t;

/* every frame, from the end of ObjectsOut::draw_underlays */
__attribute__((used)) void c_radar_draw(void)
{
    g_nshapes = 0;
    if (!g_radar_enabled || !g_va_draw_circle)
        return;
    char *objs = *(char **)VA(VA_OBJECTS);
    if (!objs)
        return;
    int me = local_player();
    radar_t r[MAX_RADARS];
    int n = 0, mine = 0;
    for (int p = 0; p < 8; p++) {
        int un = *(int *)(objs + OBJS_UNITS_N + 4 * p);
        for (int id = 0; id < un && n < MAX_RADARS; id++) {
            char *o = object(objs, p, id);
            if (!o || type_of(o) != RADAR_TYPE)
                continue;
            r[n].x = ox(o), r[n].y = oy(o), r[n].z = oz(o), r[n].p = p;
            if (me >= 0 && (p == me || ((fn_i_i)VA(VA_IS_ALLY))(leader(me), p)))
                mine++;
            n++;
        }
    }
    if (!n)
        return;
    /* the range: every player sees it, fog or not */
    for (int i = 0; i < n; i++) {
        unsigned char c[12];
        team_color(r[i].p, c, 0xA0);
        ad_draw_circle(r[i].x, r[i].y, r[i].z, RADAR_TILES * TILE, c);
        team_color(r[i].p, c, 0x50);
        ad_draw_circle(r[i].x, r[i].y, r[i].z, RADAR_TILES * TILE - 24, c);
    }
    if (!mine)
        return;
    const char *game = *(const char **)VA(VA_GAMEC);
    if (game && (*(const unsigned char *)(game + 0x820) & 0x42))
        return; /* everything is shown anyway */
    unsigned char red[12];
    memcpy(red, (const void *)VA(VA_RED), 12);
    *(unsigned *)red = (*(unsigned *)red & 0xFFFFFF) | 0xE0000000u;
    g_shapes_tick = GetTickCount();
    long long reach = (long long)RADAR_TILES * TILE;
    reach *= reach;
    for (int e = 0; e < 8; e++) {
        if (e == me || !((fn_i_i)VA(VA_IS_ENEMY))(leader(me), e))
            continue;
        int un = *(int *)(objs + OBJS_UNITS_N + 4 * e), bn = *(int *)(objs + OBJS_BUILD_N + 4 * e);
        for (int pass = 0; pass < 2; pass++) {
            int from = pass ? FIRST_BUILD : 0, to = pass ? bn : un;
            for (int id = from; id < to; id++) {
                char *o = object(objs, e, id);
                if (!o)
                    continue;
                int x = ox(o), y = oy(o), seen_by_radar = 0;
                for (int i = 0; i < n && !seen_by_radar; i++) {
                    if (r[i].p != me && !((fn_i_i)VA(VA_IS_ALLY))(leader(me), r[i].p))
                        continue;
                    long long dx = x - r[i].x, dy = y - r[i].y;
                    seen_by_radar = dx * dx + dy * dy <= reach;
                }
                if (!seen_by_radar || ((fn_i_ii)(*(void ***)o)[VT_IS_SEEN / 4])(o, me, 0))
                    continue;
                if (pass) {
                    /* the plot filled (radar_draw_screen), the red frame round it */
                    char *td = *(char **)(o + OBJ_TYPE);
                    int w = td ? *(int *)(td + TD_W) : 1, h = td ? *(int *)(td + TD_H) : 1;
                    w = w > 0 ? w : 1, h = h > 0 ? h : 1;
                    shape_rect(x, y, oz(o), w, h);
                    radar_rect(x, y, oz(o), w, h, red);
                } else {
                    shape_disc(x, y, oz(o), TILE * 2 / 5);
                    ad_draw_circle(x, y, oz(o), TILE * 2 / 5, red);
                }
            }
        }
    }
}

/* the call to flush_batch(5, ...) lands here: the radar's rings first, then flush_batch itself
   with the caller's ecx and stack arguments */
void hk_radar_flush(void);
__asm__(".intel_syntax noprefix\n"
        ".globl _hk_radar_flush\n"
        "_hk_radar_flush:\n"
        "    pushad\n"
        "    pushfd\n"
        "    call _c_radar_draw\n"
        "    popfd\n"
        "    popad\n"
        "    jmp dword ptr [_g_va_flush_batch]\n"
        ".att_syntax prefix\n");

void radar_install(void)
{
    if (!g_radar_enabled)
        return;
    unsigned char *at = (unsigned char *)VA(VA_CALL_SITE);
    if (at[0] != 0xE8 || (UINT_PTR)(at + 5 + *(INT32 *)(at + 1)) != VA(VA_FLUSH_BATCH)) {
        logf_("radar: call site mismatch, radar truck rings turned off");
        g_radar_enabled = 0;
        return;
    }
    g_va_flush_batch = VA(VA_FLUSH_BATCH);
    g_va_draw_rect = VA(VA_DRAW_RECT);
    if (!g_va_draw_circle)
        g_va_draw_circle = VA(VA_DRAW_CIRCLE);
    DWORD old;
    VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old);
    *(INT32 *)(at + 1) = (INT32)((UINT_PTR)hk_radar_flush - (UINT_PTR)(at + 5));
    VirtualProtect(at, 5, old, &old);
    logf_("radar truck rings installed");
}
