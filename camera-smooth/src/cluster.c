/*
 * Cluster Missile (nuke-fx data, 2026-11-30): a Missile Silo missile against massed units. The
 * nuke-fx data makes unit 312 (type 0x16A, the campaign hero Ptolemy) a Cruise Missile with
 * ATTACK 80, SPLASH 2 and OBJ_MASK X32. It flies like a Cruise Missile; here, a few frames before
 * it lands, it opens in the air and drops BOMBLETS bomblets over a circle of cluster_radius_tiles.
 *
 * Simulation (every machine, the same in multiplayer; every player needs this version and the
 * same [nuke] cluster values). Once a frame (airdrop.c's Objects::process_all hook, before
 * Objects::inc_time moves the ammo):
 *  - Every Ammo whose shooter (the launched missile, dead, its slot kept) is of type 0x16A loses
 *    its homing target (+0x48 / +0x4C = -1), so it flies to the point it was aimed at and never
 *    ends early on a moving target.
 *  - Its drawn flight (the Ammo's spline, drawing only) is rewritten: a short climb to CRUISE_Z,
 *    then level like an aircraft (shape_flight).
 *  - When it is over the edge of the circle (after the first third of its flight), at the latest
 *    OPEN_FRAMES from landing (and only a missile whose flight is longer than two circle radii
 *    and a tile: a bomblet's flight is at most two radii, so it never opens again, however long
 *    it falls, saved game or not), a
 *    short-lived Cluster Missile unit is made under the burst point (Objects::init_unit), one
 *    Ammo per bomblet is fired from it (Objects::add_ammo, as nukefx.c's visible Interceptor), the
 *    missile's own Ammo is closed (Ammo::close: no damage) and the helper dies at once, its slot
 *    kept while its bomblets fly. Each bomblet's Ammo is rewritten: from the burst point to its
 *    spot on the ground in BOMBLET_FALL.. frames (the farther, the longer, plus a stagger of its
 *    own so they land out of step over about two seconds), drawn as a piece
 *    thrown forward that falls at a slant, no homing, damage on. It lands through the
 *    game's own Ammo::do_damage: ATTACK with SPLASH tiles of splash around its spot, armor, the
 *    damage table, no harm to the owner's or allies' units, the kills to the owner.
 *  - The spots: a sunflower pattern (k_spot, the whole circle evenly), turned and mirrored by the
 *    missile's id (8 ways), in integers only.
 *  - A Missile Shield: Ammo::do_damage stops any missile (OBJ_MASK 2) whose end point is in the
 *    territory of another player who has it. A missile aimed into such territory is left to the
 *    game (it is stopped there with the game's message); a bomblet whose spot is in one is left out.
 * Drawing only: a fireball and burning pieces (the tank's debris) where it opens; each bomblet
 * looks like a small Cruise Missile and ends in the game's own explosion and sound, a large fire,
 * burning pieces and a scorch mark (the nuke's, SCORCH_TILES across) that lasts as a nuke's.
 *
 * Engine notes: camera-smooth\ENGINE_NOTES.md, "Cluster Missile (cluster.c)".
 */
#include "ron.h"
#include <string.h>
#include <wchar.h>

#define VA_OBJECTS        0x00C0618Cu /* Objects * */
#define VA_TERRAIN        0x00C06218u
#define VA_LEADERS        0x00E3A390u
#define VA_WORLD          0x00C06188u /* World *: [0], [1] = size in 4 x 4 tile cells, +0x134 the cells */
#define VA_DIV3           0x00CAE5FCu /* int *div_3_table */
#define VA_GAME_PTR       0x00C061ECu /* Game *: +0x550 game time */
#define VA_GPIECES        0x00C06214u /* GraphicPieces * */
#define VA_AMMO_CLOSE     0x006791A0u /* Ammo::close() */
#define VA_INIT_UNIT      0x0065E0C0u /* Objects::init_unit(player, type, x, y, -1, -1, -1): id, ret 0x1C */
#define VA_ADD_AMMO       0x00658B10u /* Objects::add_ammo(GameDataPackage &): slot, ret 4 */
#define VA_BUILD_NORMALS  0x00911F60u /* Spline::build_normals() */
#define VA_FIND_Z         0x00866560u /* TerrainOut::find_data_z(Coord *out, x, y, 1), ret 0x10 */
#define VA_HAS_PREQ       0x006DB810u /* LeaderData::has_preq(TypeIndex), ret 4 */
#define VA_DEAD_HOLD      0x00C0A888u /* int: the frames Object::die keeps a missile's slot after its ammo lands */
#define VT_DIE            0x158       /* die(0, -1, 0.0f), ret 0xC */
#define TD_TYPE           0x04
#define TD_AMMO_PIECE     0x2CC
#define OBJ_FLAGS         0x08
#define OBJ_ID            0x0A
#define OBJ_TYPE          0x18
#define OBJS_AMMO_N       0x120
#define OBJS_AMMO         0x12C
#define OBJS_BUILD_N      0x184
#define FIRST_BUILD       2000
#define LEADER_SIZE       0x6EEC
#define AM_FLAGS          0x04        /* & 3: in use; 0x10: no damage */
#define AM_SX             0x0C        /* start x, y, z */
#define AM_SY             0x10
#define AM_SZ             0x14
#define AM_EX             0x18        /* end x, y, z */
#define AM_EY             0x1C
#define AM_EZ             0x20
#define AM_CUR            0x24
#define AM_TOTAL          0x28
#define AM_WHO            0x3C
#define AM_O              0x40
#define AM_TARGET_P       0x48
#define AM_TARGET_ID      0x4C
#define AM_SPLINE         0x68
#define CELL              768         /* a World cell: 4 x 4 tiles of 192 */
#define TILE              192

#define CLUSTER           0x16A       /* unit 312 */
#define SHIELD            0x2B5       /* the Missile Shield's type, as Ammo::do_damage tests it */
#define BOMBLETS          12
#define OPEN_FRAMES       6           /* at the latest, it opens this many frames before it would land */
#define BOMBLET_FALL      7           /* frames: a bomblet falls in 7 .. 13 by its distance, */
#define BOMBLET_SPREAD    6
static const unsigned char k_stagger[BOMBLETS] = { 0, 14, 5, 21, 9, 2, 17, 11, 6, 23, 3, 13 }; /* + these */
#define CRUISE_Z          550         /* it flies level this high above the higher of its start and end */
#define CLIMB_MAX         20          /* frames to climb to that height (at most a quarter of the flight) */
#define SCORCH_TILES      1.6f        /* radius of a bomblet's scorch mark (the nuke's scorch, smaller) */

typedef int(__attribute__((thiscall)) *fn0_t)(void *self);
typedef int(__attribute__((thiscall)) *fn1_t)(void *self, int a);
typedef int(__attribute__((thiscall)) *fn4_t)(void *self, int a, int b, int c, int d);

/* Spots on a circle of radius 1000: a 12-point sunflower (r = sqrt((i + 0.5) / 12), the golden
   angle between them), nearest first, at least 447 apart. */
static const short k_spot[BOMBLETS][2] = {
    { 204, 0 },     { -261, 239 }, { 40, -455 },  { 329, 429 },  { -603, -107 }, { 571, -363 },
    { -191, 711 },  { -364, -702 }, { 791, 289 }, { -822, 339 }, { 396, -847 },  { 293, 934 },
};

static int g_enabled = 1, g_radius_tiles = 5;

void cluster_load_config(const char *ini_path)
{
    g_enabled = GetPrivateProfileIntA("nuke", "cluster_missile", 1, ini_path) != 0;
    g_radius_tiles = GetPrivateProfileIntA("nuke", "cluster_radius_tiles", 5, ini_path);
    if (g_radius_tiles < 1)
        g_radius_tiles = 1;
    if (g_radius_tiles > 12)
        g_radius_tiles = 12;
}

int cluster_wanted(void) { return g_enabled; }

/* The game's AI would buy them like Cruise Missiles; it is not taught to aim them yet
   (assistant.c's make_me hook drops the offers). */
int cluster_drops_offer(int type) { return g_enabled && type == CLUSTER; }

static int now(void) { return *(int *)(*(char **)VA(VA_GAME_PTR) + 0x550); }
static char *leader(int p) { return (char *)VA(VA_LEADERS) + p * LEADER_SIZE; }

static char *slot(int p, int id)
{
    if (p < 0 || p > 7 || id < 0)
        return NULL;
    char **arr = *(char ***)(*(char **)VA(VA_OBJECTS) + 0x14 + 0x1C * p);
    return arr ? arr[id] : NULL;
}

static char *object(int p, int id)
{
    char *o = slot(p, id);
    return o && (o[OBJ_FLAGS] & 1) ? o : NULL;
}

static int type_of(char *o)
{
    char *td = o ? *(char **)(o + OBJ_TYPE) : NULL;
    return td ? *(int *)(td + TD_TYPE) : -1;
}

/* The cluster missile an ammo record carries: its shooter, dead once it fired, keeps its type. */
static int is_cluster(char *a)
{
    return a && (a[AM_FLAGS] & 3) && type_of(slot(*(int *)(a + AM_WHO), *(int *)(a + AM_O))) == CLUSTER;
}

/* Whose territory a point is in (-1: nobody, or off the map), as Ammo::do_damage reads it. */
static int territory_owner(int x, int y)
{
    char *world = *(char **)VA(VA_WORLD);
    const int *div3 = *(const int **)VA(VA_DIV3);
    if (!world || !div3 || x < 0 || y < 0)
        return -1;
    int wx = div3[x >> 8], wy = div3[y >> 8], w = *(int *)world, h = *(int *)(world + 4);
    if (wx >= w || wy >= h)
        return -1;
    return *(signed char *)(*(char **)(world + 0x134) + (wy * w + wx) * 0x1C + 0xF);
}

/* Ammo::do_damage's Missile Shield test: the point is in the territory of another player who has it. */
static int shielded(int x, int y, int p)
{
    int q = territory_owner(x, y);
    return q >= 0 && q < 8 && q != p && ((fn1_t)VA(VA_HAS_PREQ))(leader(q), SHIELD);
}

static int ground_z(int x, int y)
{
    int gz = 0;
    void *terrain = *(void **)VA(VA_TERRAIN);
    if (terrain)
        ((fn4_t)VA(VA_FIND_Z))(terrain, (int)(INT_PTR)&gz, x, y, 1);
    return gz;
}


/* ---- lasting effects ---------------------------------------------------------------------
   The game's explosion (a model and 10 texture frames, plus EXPLOSION_DIRT_CLOUD) is gone in
   under a second. nuke-fx adds particle systems of its own to effects_graphics.xml (CLUSTER FLASH,
   FIRE, DIRT, DUST, SMOKE); they are started here as GraphicPieces::draw_explosions starts a
   particle explosion: GraphicPieces::ensure_emitter(ParticleSourceDesc &, 1) 0x00904E60 (thiscall,
   ret 8), the desc's words +0x1C / +0x1E / +0x22 the emitter's key, +0x22 the particle system.
   Particle systems are GraphicPieces +0xB30 (count +0xB34, ParticleSystem * at +0xB40), named by a
   String at +0x3C. Drawing only (the internal random, not the game's). */
#define VA_ENSURE_EMITTER 0x00904E60u
#define VA_EXPLOSION_ID   0x00EE1274u /* add_explosion's id counter: the emitters' keys stay unique */
#define VA_STRING_STR     0x00A1F0A0u /* String::str() const: wchar_t * */
#define GP_PS_N           0xB34
#define GP_PS             0xB40
#define PS_NAME           0x3C

enum { FX_FLASH, FX_FIRE, FX_DIRT, FX_DUST, FX_SMOKE, FX_N };
static const wchar_t *const k_fx_name[FX_N] = { L"CLUSTER FLASH", L"CLUSTER FIRE", L"CLUSTER DIRT", L"CLUSTER DUST",
                                                L"CLUSTER SMOKE" };
static int g_fx_index[FX_N];
static void *g_fx_gp;

typedef const wchar_t *(__attribute__((thiscall)) *str_t)(const void *s);
typedef int(__attribute__((thiscall)) *ensure_t)(void *gp, void *desc, int make);

static int fx_index(char *gp, int what)
{
    if (gp != g_fx_gp) { /* a new GraphicPieces (after a resolution change): look the names up again */
        g_fx_gp = gp;
        int n = *(int *)(gp + GP_PS_N);
        char **ps = *(char ***)(gp + GP_PS);
        for (int k = 0; k < FX_N; k++) {
            g_fx_index[k] = -1;
            for (int i = 0; ps && i < n; i++) {
                const wchar_t *s = ps[i] ? ((str_t)VA(VA_STRING_STR))(ps[i] + PS_NAME) : NULL;
                if (s && !wcscmp(s, k_fx_name[k])) {
                    g_fx_index[k] = i;
                    break;
                }
            }
        }
        logf_("cluster: particle systems flash %d, fire %d, dirt %d, dust %d, smoke %d (of %d)", g_fx_index[0],
              g_fx_index[1], g_fx_index[2], g_fx_index[3], g_fx_index[4], n);
    }
    return g_fx_index[what];
}

static void emit(int what, float x, float y, float z)
{
    char *gp = *(char **)VA(VA_GPIECES);
    int idx = gp ? fx_index(gp, what) : -1;
    if (idx < 0)
        return;
    unsigned char desc[0x40];
    memset(desc, 0, sizeof desc);
    float *f = (float *)desc;
    f[0] = x, f[1] = y, f[2] = z, f[5] = 1.0f;
    *(int *)(desc + 0x18) = -1;
    *(short *)(desc + 0x1C) = -1;
    *(short *)(desc + 0x1E) = (short)(*(int *)VA(VA_EXPLOSION_ID))++;
    *(short *)(desc + 0x22) = (short)idx;
    desc[0x24] = 1;
    ((ensure_t)VA(VA_ENSURE_EMITTER))(gp, desc, 1);
}

/* effects waiting for their frame: a bomblet's when it lands */
typedef struct {
    int frame;
    float x, y, z;
} fx_t;
static fx_t g_fx[96];
static int g_fx_n;

static void land_later(int frame, float x, float y, float z)
{
    if (g_fx_n < (int)(sizeof g_fx / sizeof g_fx[0]))
        g_fx[g_fx_n++] = (fx_t){ frame, x, y, z };
}

/* Burning pieces thrown out, as from a tank that blows up: GraphicPieces::add_debris 0x008E5A00
   (thiscall, x y z in xmm1..xmm3, then an unused int and a float, 1.8 as add_explosion passes it;
   ret 8) throws 3 "Debris 1" pieces (effects_graphics.xml <DEBRIS>: debris.bh3 with EXP_DEBRIS_FLAME,
   _SMOKE and _HIGHLIGHT trailing). Its random is internal_random: drawing only. */
#define VA_ADD_DEBRIS 0x008E5A00u
static void debris(float x, float y, float z, int times)
{
    void *gp = *(void **)VA(VA_GPIECES), *fn = (void *)VA(VA_ADD_DEBRIS);
    float speed = 1.8f;
    int sbits;
    memcpy(&sbits, &speed, 4);
    for (int i = 0; gp && i < times; i++)
        __asm__ volatile("movss %0, %%xmm1\n\t"
                         "movss %1, %%xmm2\n\t"
                         "movss %2, %%xmm3\n\t"
                         "push %4\n\t"
                         "push $0\n\t"
                         "mov %3, %%ecx\n\t"
                         "call *%5"
                         :
                         : "m"(x), "m"(y), "m"(z), "r"(gp), "r"(sbits), "r"(fn)
                         : "eax", "ecx", "edx", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "memory",
                           "cc");
}

/* Scorch marks where bomblets landed (drawn from nukefx.c's draw_underlays hook, drawing only). */
typedef struct {
    int start;
    float x, y;
} scorch_t;
static scorch_t g_scorch[96];
static int g_scorch_next, g_last_frame;

static void add_scorch(int start, float x, float y)
{
    g_scorch[g_scorch_next] = (scorch_t){ start, x, y };
    g_scorch_next = (g_scorch_next + 1) % (int)(sizeof g_scorch / sizeof g_scorch[0]);
}

void cluster_draw_ground(void)
{
    if (!g_enabled)
        return;
    int t = now(), life = nukefx_scorch_frames();
    for (int i = 0; i < (int)(sizeof g_scorch / sizeof g_scorch[0]); i++) {
        scorch_t *s = &g_scorch[i];
        int age = t - s->start;
        if (!s->start)
            continue;
        if (age < 0 || age >= life) {
            s->start = 0;
            continue;
        }
        nukefx_small_scorch(s->x, s->y, age, SCORCH_TILES);
    }
}

static void run_effects(void)
{
    int t = now();
    if (t < g_last_frame) /* a new game, or a saved game loaded: nothing of before is drawn on */
        memset(g_scorch, 0, sizeof g_scorch);
    g_last_frame = t;
    for (int i = 0; i < g_fx_n;) {
        fx_t *e = &g_fx[i];
        if (e->frame > t && e->frame - t < 600) {
            i++;
            continue;
        }
        if (e->frame <= t && t - e->frame < 30) { /* not after a load long after */
            emit(FX_FLASH, e->x, e->y, e->z + 40.0f);
            emit(FX_FIRE, e->x, e->y, e->z);
            emit(FX_DIRT, e->x, e->y, e->z);
            emit(FX_DUST, e->x, e->y, e->z);
            emit(FX_SMOKE, e->x, e->y, e->z + 30.0f);
            debris(e->x, e->y, e->z + 20.0f, 2);
            add_scorch(e->frame ? e->frame : 1, e->x, e->y);
        }
        g_fx[i] = g_fx[--g_fx_n];
    }
}

/* Where it opens: a fireball in the air, burning pieces thrown out, a little smoke (no explosion
   model: the game's is a mesh of sharp shards, gone in under a second). */
static void burst(float x, float y, float z)
{
    emit(FX_FLASH, x, y, z);
    emit(FX_FIRE, x, y, z);
    emit(FX_SMOKE, x, y, z);
    debris(x, y, z, 3);
}

/* remote.c's "clusterdemo" (development): the whole show at the camera's point, with nothing hit */
void cluster_demo(int tx, int ty)
{
    /* a tile, or the ground under the cursor (Console +0x310 / +0x314, kept by on_mouse_move) */
    float cx = (float)(tx * TILE + TILE / 2), cy = (float)(ty * TILE + TILE / 2);
    char *con = *(char **)VA(0x00C06210u);
    if (tx < 0) {
        if (!con)
            return;
        cx = (float)*(int *)(con + 0x310), cy = (float)*(int *)(con + 0x314);
    }
    int gz = ground_z((int)cx, (int)cy), r = g_radius_tiles * TILE;
    float h = (float)gz + 1400.0f;
    burst(cx, cy, h);
    for (int i = 0; i < BOMBLETS; i++) {
        int x = (int)cx + k_spot[i][0] * r / 1000, y = (int)cy + k_spot[i][1] * r / 1000;
        land_later(now() + BOMBLET_FALL + (i * 3) % 7 + k_stagger[i], (float)x, (float)y, (float)ground_z(x, y));
    }
    logf_("cluster: demo at (%d, %d)", (int)cx, (int)cy);
}

/* A living object of player p other than `not`, for Ammo::init (it makes no Ammo without a living
   target); the bomblet's target is cleared afterwards. */
static int some_object(int p, int not_id)
{
    char *objs = *(char **)VA(VA_OBJECTS);
    int n = *(int *)(objs + OBJS_BUILD_N + 4 * p);
    for (int id = FIRST_BUILD; id < n; id++)
        if (object(p, id))
            return id;
    return not_id;
}

/* Room for n points in an Ammo's Spline (count +0xD8, capacity +0xDC, float3 data +0xE4, the
   array's increase_size at vtable 0 of +0xD4); NULL when it cannot grow. */
static float *spline_room(char *s, int n)
{
    if (!s || n < 2)
        return NULL;
    char *arr = s + 0xD4;
    for (int tries = 0; tries < 4 && *(int *)(s + 0xDC) < n; tries++)
        ((fn1_t)(*(void ***)arr)[0])(arr, n - *(int *)(s + 0xDC) + 16);
    return *(int *)(s + 0xDC) >= n ? *(float **)(s + 0xE4) : NULL;
}

static void spline_done(char *s, int n)
{
    *(int *)(s + 0xD8) = n;
    ((fn0_t)VA(VA_BUILD_NORMALS))(s);
}

/* The height it cruises at, and where it is at frame f: the game moves an Ammo in a straight line
   from start to end by cur / total (the spline is only drawn), so x and y follow that line. */
static int cruise_z(const char *a)
{
    int sz = *(const int *)(a + AM_SZ), ez = *(const int *)(a + AM_EZ);
    return (sz > ez ? sz : ez) + CRUISE_Z;
}

static void flight_xy(const char *a, int f, int *x, int *y)
{
    int total = *(const int *)(a + AM_TOTAL);
    int sx = *(const int *)(a + AM_SX), sy = *(const int *)(a + AM_SY);
    *x = sx + (int)((long long)(*(const int *)(a + AM_EX) - sx) * f / total);
    *y = sy + (int)((long long)(*(const int *)(a + AM_EY) - sy) * f / total);
}

/* A missile that opens (a bomblet never does): a flight longer than two radii and a tile, which a
   bomblet's never is (it starts at most a radius from the missile's end point, and its spot is at
   most a radius from that), and more than 2 x OPEN_FRAMES frames long. */
static int opens(const char *a)
{
    int total = *(const int *)(a + AM_TOTAL), lim = 2 * g_radius_tiles * TILE + TILE;
    long long dx = *(const int *)(a + AM_EX) - *(const int *)(a + AM_SX);
    long long dy = *(const int *)(a + AM_EY) - *(const int *)(a + AM_SY);
    return total > 2 * OPEN_FRAMES && dx * dx + dy * dy > (long long)lim * lim;
}

/* The drawn flight: a short climb to cruise_z, level like an aircraft, and only in its last
   OPEN_FRAMES (seen when the Missile Shield stops it and it does not open) a dive to its end.
   One point per frame; rewritten once (a load rebuilds the game's arc, and it is redone). */
static void shape_flight(char *a)
{
    char *s = *(char **)(a + AM_SPLINE);
    int total = *(int *)(a + AM_TOTAL), h = cruise_z(a);
    int sz = *(int *)(a + AM_SZ), ez = *(int *)(a + AM_EZ), mid = total / 2;
    if (!s)
        return;
    if (*(int *)(s + 0xD8) == total + 1 && (*(float **)(s + 0xE4))[3 * mid + 2] == (float)h)
        return; /* done already */
    float *pt = spline_room(s, total + 1);
    if (!pt)
        return;
    int climb = total / 4 < CLIMB_MAX ? total / 4 : CLIMB_MAX, dive = total - OPEN_FRAMES;
    for (int j = 0; j <= total; j++) {
        int x, y;
        flight_xy(a, j, &x, &y);
        float z = (float)h;
        if (j < climb) {
            float u = (float)j / (float)climb;
            z = (float)sz + (float)(h - sz) * u * (2.0f - u);
        } else if (j > dive) {
            float u = (float)(j - dive) / (float)OPEN_FRAMES;
            z = (float)h + (float)(ez - h) * u * u;
        }
        pt[3 * j] = (float)x, pt[3 * j + 1] = (float)y, pt[3 * j + 2] = z;
    }
    spline_done(s, total + 1);
}

static int isqrt64(long long v)
{
    long long r = 0, bit = 1LL << 62;
    while (bit > v)
        bit >>= 2;
    while (bit) {
        if (v >= r + bit)
            v -= r + bit, r = (r >> 1) + bit;
        else
            r >>= 1;
        bit >>= 2;
    }
    return (int)r;
}

/* One bomblet: an Ammo of the helper's from the burst point b to the ground spot (x, y) in k frames,
   thrown forward and falling at a slant. */
static int drop_bomblet(char *helper, int hid, int p, int target, const float b[3], int x, int y, int k)
{
    char *objs = *(char **)VA(VA_OBJECTS);
    char pkg[0x50];
    memset(pkg, 0, sizeof pkg);
    *(int *)pkg = *(int *)(*(char **)(helper + OBJ_TYPE) + TD_AMMO_PIECE);
    *(short *)(pkg + 0x32) = (short)hid; /* shooter */
    pkg[0x36] = (char)p;
    *(short *)(pkg + 0x34) = (short)target;
    pkg[0x37] = (char)p;
    int i = ((fn1_t)VA(VA_ADD_AMMO))(objs, (int)(INT_PTR)pkg);
    char **am = *(char ***)(objs + OBJS_AMMO);
    char *a = am && i >= 0 && i < *(int *)(objs + OBJS_AMMO_N) ? am[i] : NULL;
    char *s = a ? *(char **)(a + AM_SPLINE) : NULL;
    if (!a || !(a[AM_FLAGS] & 3) || *(int *)(a + AM_WHO) != p || *(int *)(a + AM_O) != hid)
        return 0;
    int gz = ground_z(x, y);
    *(int *)(a + AM_SX) = (int)b[0], *(int *)(a + AM_SX + 4) = (int)b[1], *(int *)(a + AM_SX + 8) = (int)b[2];
    *(int *)(a + AM_EX) = x, *(int *)(a + AM_EX + 4) = y, *(int *)(a + AM_EX + 8) = gz;
    *(int *)(a + AM_CUR) = 0;
    *(int *)(a + AM_TOTAL) = k;
    a[AM_FLAGS] &= ~0x10;
    *(int *)(a + AM_TARGET_P) = *(int *)(a + AM_TARGET_ID) = -1;
    float *pt = spline_room(s, k + 1);
    if (pt) { /* the drawing: a piece thrown forward that falls, a half parabola (level at b) */
        float e[3] = { (float)x, (float)y, (float)gz };
        float c[3] = { b[0] + (e[0] - b[0]) * 0.5f, b[1] + (e[1] - b[1]) * 0.5f, b[2] };
        for (int j = 0; j <= k; j++) {
            float t = (float)j / (float)k, u0 = (1 - t) * (1 - t), u1 = 2 * t * (1 - t), u2 = t * t;
            for (int d = 0; d < 3; d++)
                pt[3 * j + d] = u0 * b[d] + u1 * c[d] + u2 * e[d];
        }
        spline_done(s, k + 1);
    }
    return 1;
}

/* Bomblet i's spot around (ex, ey) for the missile with id mid: k_spot at radius r, laid one of 8
   ways by the id (swap x / y, mirror x, mirror y). */
static void spot_of(int i, int mid, int ex, int ey, int r, int *x, int *y)
{
    int v = mid & 7, dx = k_spot[i][0], dy = k_spot[i][1];
    if (v & 1) {
        int t = dx;
        dx = dy, dy = t;
    }
    if (v & 2)
        dx = -dx;
    if (v & 4)
        dy = -dy;
    *x = ex + dx * r / 1000, *y = ey + dy * r / 1000;
}

/* The missile in ammo slot a opens: bomblets out, the missile's own Ammo closed. */
static void open_cluster(char *a)
{
    char *objs = *(char **)VA(VA_OBJECTS);
    char *world = *(char **)VA(VA_WORLD);
    int p = *(int *)(a + AM_WHO), mid = *(int *)(a + AM_O);
    int ex = *(int *)(a + AM_EX), ey = *(int *)(a + AM_EY);
    if (!world || shielded(ex, ey, p))
        return; /* the game stops it, with its own message */
    int bx, by, r = g_radius_tiles * TILE;
    flight_xy(a, *(int *)(a + AM_CUR), &bx, &by);
    { /* never more than a radius from its end point (opens() relies on it) */
        long long dx = bx - ex, dy = by - ey;
        int dist = isqrt64(dx * dx + dy * dy);
        if (dist > r)
            bx = ex + (int)(dx * r / dist), by = ey + (int)(dy * r / dist);
    }
    float b[3] = { (float)bx, (float)by, (float)cruise_z(a) };
    int maxx = *(int *)world * CELL - TILE / 2, maxy = *(int *)(world + 4) * CELL - TILE / 2;
    if (bx < TILE / 2 || by < TILE / 2 || bx > maxx || by > maxy)
        bx = ex, by = ey;
    int hid = ((int(__attribute__((thiscall)) *)(void *, int, int, int, int, int, int, int))VA(VA_INIT_UNIT))(
        objs, p, CLUSTER, bx, by, -1, -1, -1);
    char *helper = object(p, hid);
    if (!helper) {
        logf_("cluster: no unit could be made for player %d's bomblets, the missile lands whole", p);
        return;
    }
    static int logged;
    if (logged < 3)
        logf_("cluster: missile %d of player %d, flight %d frames, splash %d, fields 0x34 %d 0x38 %d 0x44 %d", mid, p,
              *(int *)(a + AM_TOTAL), *(int *)(a + 0x30), *(int *)(a + 0x34), *(int *)(a + 0x38), *(int *)(a + 0x44));
    ((fn0_t)VA(VA_AMMO_CLOSE))(a); /* a: no longer valid below */

    int target = some_object(p, hid), made = 0, kmax = 0;
    for (int i = 0; i < BOMBLETS; i++) {
        int x, y;
        spot_of(i, mid, ex, ey, r, &x, &y);
        if (x < TILE / 2 || y < TILE / 2 || x > maxx || y > maxy || shielded(x, y, p))
            continue;
        /* the farther from where it opens, the longer the fall (7 .. 13 frames), plus a stagger
           (0 .. 23, turned by the missile's id): they land out of step over about two seconds */
        long long ddx = x - bx, ddy = y - by, reach2 = (long long)(ex - bx) * (ex - bx) + (long long)(ey - by) * (ey - by);
        int dmax = isqrt64(reach2) + r, d = isqrt64(ddx * ddx + ddy * ddy);
        int k = BOMBLET_FALL + (dmax > 0 ? BOMBLET_SPREAD * (d < dmax ? d : dmax) / dmax : 0) +
                k_stagger[(i + mid) % BOMBLETS];
        if (drop_bomblet(helper, hid, p, target, b, x, y, k)) {
            made++;
            land_later(now() + k, (float)x, (float)y, (float)ground_z(x, y));
            if (k > kmax)
                kmax = k;
        }
    }
    ((int(__attribute__((thiscall)) *)(void *, int, int, float))(*(void ***)helper)[VT_DIE / 4])(helper, 0, -1, 0.0f);
    int hold = kmax + *(int *)VA(VA_DEAD_HOLD) + 1;
    if (*(unsigned short *)(helper + 0x32) < hold)
        *(unsigned short *)(helper + 0x32) = (unsigned short)hold;
    burst(b[0], b[1], b[2]);
    if (logged++ < 3)
        logf_("cluster: opened at (%d, %d, %d) over (%d, %d) tiles, %d bomblets (helper %d, frame %d)", bx, by,
              (int)b[2], ex / TILE, ey / TILE, made, hid, now());
}

/* For nukefx.c's ground signs (drawing only): every Cluster Missile in the air that will open,
   with its end point, radius, how far it has flown (0..1) and its bomblets' spots. */
void cluster_each_target(void (*fn)(float x, float y, float r, float f, const int (*spots)[2], int n))
{
    char *objs = g_enabled ? *(char **)VA(VA_OBJECTS) : NULL;
    if (!objs)
        return;
    int n = *(int *)(objs + OBJS_AMMO_N), r = g_radius_tiles * TILE;
    char **am = *(char ***)(objs + OBJS_AMMO);
    for (int i = 0; am && i < n; i++) {
        char *a = am[i];
        if (!is_cluster(a) || (a[AM_FLAGS] & 0x10) || !opens(a))
            continue;
        int ex = *(int *)(a + AM_EX), ey = *(int *)(a + AM_EY), total = *(int *)(a + AM_TOTAL), spots[BOMBLETS][2];
        for (int k = 0; k < BOMBLETS; k++)
            spot_of(k, *(int *)(a + AM_O), ex, ey, r, &spots[k][0], &spots[k][1]);
        float f = total > 0 ? (float)*(int *)(a + AM_CUR) / (float)total : 1.0f;
        fn((float)ex, (float)ey, (float)r, f > 1.0f ? 1.0f : f, (const int (*)[2])spots, BOMBLETS);
    }
}

/* For nukefx.c's camera shake (drawing only): the bomblets that landed in the last SHAKE_FRAMES,
   each 1 when it lands, fading to 0, times weight(x, y) (how near the screen centre it is). */
#define SHAKE_FRAMES 9.0f
float cluster_shake_amount(float (*weight)(float x, float y), float now_f)
{
    float sum = 0.0f;
    if (!g_enabled)
        return 0.0f;
    for (int i = 0; i < (int)(sizeof g_scorch / sizeof g_scorch[0]); i++) {
        const scorch_t *s = &g_scorch[i];
        float age = now_f - (float)s->start;
        if (s->start && age >= 0.0f && age < SHAKE_FRAMES)
            sum += (1.0f - age / SHAKE_FRAMES) * weight(s->x, s->y);
    }
    return sum;
}

/* Once per simulation frame (airdrop.c's Objects::process_all), on every machine. */
void cluster_frame(void)
{
    if (!g_enabled)
        return;
    char *objs = *(char **)VA(VA_OBJECTS);
    if (!objs)
        return;
    run_effects();
    /* the list grows while bomblets go in: they are new slots or reuse closed ones, and never
       open (see opens()), so one pass over the slots there at the start */
    int n = *(int *)(objs + OBJS_AMMO_N);
    for (int i = 0; i < n; i++) {
        char **am = *(char ***)(objs + OBJS_AMMO);
        char *a = am ? am[i] : NULL;
        if (!is_cluster(a) || (a[AM_FLAGS] & 0x10))
            continue;
        int cur = *(int *)(a + AM_CUR), total = *(int *)(a + AM_TOTAL);
        if (!opens(a))
            continue; /* a bomblet, or a missile fired at something near its silo: it lands as one */
        *(int *)(a + AM_TARGET_P) = *(int *)(a + AM_TARGET_ID) = -1; /* no homing: it flies to its point */
        shape_flight(a);
        /* it opens when it is over the edge of the circle (after its climb), at the latest
           OPEN_FRAMES before it would land: the bomblets fly on forward and fall at a slant */
        int x, y, r = g_radius_tiles * TILE;
        flight_xy(a, cur, &x, &y);
        long long dx = *(int *)(a + AM_EX) - x, dy = *(int *)(a + AM_EY) - y;
        if (total - cur <= OPEN_FRAMES || (cur >= total / 3 && dx * dx + dy * dy <= (long long)r * r))
            open_cluster(a);
    }
}
