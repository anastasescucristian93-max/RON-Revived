/*
 * Scenario Editor: a PLAY button at the top of the screen, in the middle (the user, 2026-11-30:
 * "I want to play what I made, right away"). It runs the game's own Test Scenario
 * (ScenarioEditor::run_test 0x0099F600: asks to save if there are changes, saves, then plays the
 * scenario in place), which the editor never had a button for. While the test runs the button
 * reads STOP, with a pulsing mark, "PLAYING" and the time since it started; STOP runs
 * ScenarioEditor::end_test 0x0099C200 (reloads the saved scenario into the editor). A horn
 * sounds when the test starts.
 *
 * Game flags (Game +0x821): bit 3 while the editor edits, bit 6 while a test runs (run_test sets
 * 0x40 and clears 8, end_test the other way round). The button is drawn from rankfx.c's
 * Console::on_redraw hook, which also runs in the editor; the click is taken in Console's
 * on_left_down (its vtable slot), so a click on the button never reaches the map. Menus and
 * drawing only: the editor and its test are single player.
 */
#include "ron.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define VA_GAME_PTR       0x00C061ECu /* Game * */
#define VA_SCEN_EDITOR    0x00E7F8DCu /* ScenarioEditor * (MiscAccess::scenario_editor) */
#define VA_IFACE_EDITOR   0x00E3991Cu /* IFaceEditorMain * (MiscAccess::iface_editor) */
#define VA_IFACE_CURRENT  0x00E39964u /* IFaceMainBase * shown (the editor's own while editing) */
#define VA_CONSOLE        0x00C06210u /* Console * (the map window) */
#define VA_RUN_TEST       0x0099F600u /* ScenarioEditor::run_test(), thiscall */
#define VA_END_TEST       0x0099C200u /* ScenarioEditor::end_test(), thiscall */
#define VA_SLOT_LDOWN     0x00B25430u /* Console vtable +0xDC: on_left_down(x, y) */
#define VA_SLOT_LUP       0x00B25434u /* Console vtable +0xE0: on_left_up(x, y) */
#define VA_CON_LDOWN      0x00439A30u /* Console::on_left_down, the slot's value */
#define VA_CON_LUP        0x007CDE90u /* Console::on_left_up */
#define VA_SOUND_PLAY     0x0097F770u /* SoundGlobal::play(cat), ret 4 (ecx unused) */
#define VA_IFACE_RM       0x00EBD1C0u
#define VA_RM_ADD_RECT    0x0051F3D0u /* IFaceRenderManager::add(IFaceTex *, const short rect[4], color, type) */
#define VA_GET_MOUSE_POS  0x00A54170u /* Window::get_mouse_pos(int *x, int *y) */
#define VA_WRITE_CENT     0x0050F850u /* Buffer::write_cent_l(const String &, const Rect *, len) */
#define VA_SET_TEXT_COLOR 0x0050DAF0u
#define VA_FONTS          0x00ED8160u
#define VA_FONT_GET       0x00522810u /* FontFamily::get(size, style) const */
#define VA_STRING_CLOSE   0x00A1CF40u
#define VA_WHITE          0x00C8D26Cu
#define VA_BLACK          0x00C8D260u

#define GAME_STATE   0x821 /* byte: 0x08 editing, 0x40 testing */
#define ST_EDITING   0x08
#define ST_TESTING   0x40
#define WIN_RECT     0x126 /* short left, right, top, bottom */
#define WIN_BUFFER   0x154
#define BUF_FONT     0x7C
#define BUF_COLORS   0x90
#define BUF_COLORS_N 0x80
#define RENDER_SOLID 5

#define SND_START    0x31  /* GENERAL_RALLY: the horn */
#define SND_STOP     0x111 /* the check box click */

/* layout, console pixels */
#define BTN_W        180
#define BTN_H        40
#define TOP_EDIT     6   /* the editor has nothing at the top */
#define TOP_TEST     62  /* in the test, under the game's nation and age plate */

typedef void(__attribute__((thiscall)) *fn_v)(void *self);
typedef void(__attribute__((thiscall)) *fn1_t)(void *self, int a);
typedef void(__attribute__((thiscall)) *mouse_fn)(void *self, int x, int y);
typedef void(__attribute__((thiscall)) *get_mouse_t)(void *self, int *x, int *y);
typedef void(__attribute__((thiscall)) *add_rect_t)(void *self, const void *tex, const short *rect, unsigned color,
                                                     int type);
typedef int(__attribute__((thiscall)) *write_t)(void *self, const void *str, const short *rect, int len);
typedef void(__attribute__((thiscall)) *text_color_t)(void *self, const void *c1, const void *c2, int a, int b);
typedef void *(__attribute__((thiscall)) *font_get_t)(void *family, int size, int style);

int g_editorplay_on = 1;
static int g_reveal = 1; /* [qol] editor_test_reveal: the whole map visible while the test runs */

static mouse_fn g_orig_ldown, g_orig_lup;
static short g_btn[4] = { 0, -1, 0, -1 }; /* console coordinates of the button last drawn: l, r, t, b */
static short g_city[4] = { 0, -1, 0, -1 }; /* citybuild.c's CITY button, left of PLAY ([debug] city_builder) */
static int g_btn_mode;                    /* 0 none, 1 PLAY (editing), 2 STOP (testing) */
static int g_eat_up;                      /* the release of a click the button took */
static DWORD g_t0;                        /* when the running test started */
static int g_was_testing;

static void use_worldmap(int testing);
static void back_to_editor(void);

void editorplay_load_config(const char *ini_path)
{
    g_editorplay_on = GetPrivateProfileIntA("qol", "editor_play_button", 1, ini_path);
    g_reveal = GetPrivateProfileIntA("qol", "editor_test_reveal", 1, ini_path);
}

int editorplay_wanted(void) { return g_editorplay_on; }

static int state(void)
{
    const char *game = *(const char **)VA(VA_GAME_PTR);
    if (!game || !*(void **)VA(VA_SCEN_EDITOR))
        return 0;
    unsigned char s = (unsigned char)game[GAME_STATE];
    if (s & ST_TESTING)
        return 2;
    if ((s & ST_EDITING) && *(void **)VA(VA_IFACE_CURRENT) == *(void **)VA(VA_IFACE_EDITOR))
        return 1;
    return 0;
}

/* ---- drawing -------------------------------------------------------------------------- */

static void fill(int l, int t, int r, int b, unsigned abgr)
{
    float fl = (float)l, ft = (float)t, fr = (float)r, fb = (float)b;
    rankfx_console_to_rm(&fl, &ft);
    rankfx_console_to_rm(&fr, &fb);
    short rect[4] = { (short)fl, (short)fr, (short)ft, (short)fb };
    if (rect[1] > rect[0] && rect[3] > rect[2])
        ((add_rect_t)VA(VA_RM_ADD_RECT))((void *)VA(VA_IFACE_RM), NULL, rect, abgr, RENDER_SOLID);
}

#define ABGR(r, g, b, a) (((unsigned)(a) << 24) | ((unsigned)(b) << 16) | ((unsigned)(g) << 8) | (unsigned)(r))

static void text(char *buf, int l, int t, int r, int b, const char *s, int size, unsigned rgb)
{
    void *font = ((font_get_t)VA(VA_FONT_GET))((void *)VA(VA_FONTS), size, 1);
    if (!font && !*(void **)(buf + BUF_FONT))
        return;
    unsigned char saved[12], saved_colors[BUF_COLORS_N];
    memcpy(saved, buf + BUF_FONT, 12);
    memcpy(saved_colors, buf + BUF_COLORS, BUF_COLORS_N);
    if (font) {
        *(void **)(buf + BUF_FONT) = font;
        *(int *)(buf + BUF_FONT + 4) = 0;
        *(int *)(buf + BUF_FONT + 8) = 0;
    }
    _Alignas(4) unsigned char color[12], shade[12];
    memcpy(color, (void *)VA(VA_WHITE), 12);
    color[0] = (unsigned char)(rgb >> 16);
    color[1] = (unsigned char)(rgb >> 8);
    color[2] = (unsigned char)rgb;
    color[3] = 255;
    memcpy(shade, (void *)VA(VA_BLACK), 12);
    ((text_color_t)VA(VA_SET_TEXT_COLOR))(buf, color, shade, -1, 0);
    unsigned char str[64] __attribute__((aligned(4))) = { 0 };
    lang_string(str, s);
    short rect[4] = { (short)l, (short)r, (short)t, (short)b };
    int len = *(unsigned short *)(str + 8);
    if (len)
        ((write_t)VA(VA_WRITE_CENT))(buf, str, rect, len);
    ((fn_v)VA(VA_STRING_CLOSE))(str);
    memcpy(buf + BUF_FONT, saved, 12);
    memcpy(buf + BUF_COLORS, saved_colors, BUF_COLORS_N);
}

/* a right-pointing triangle of horizontal strips, centred on (cx, cy) */
static void triangle(int cx, int cy, int h, unsigned abgr)
{
    int w = h * 7 / 8, l = cx - w / 2;
    for (int y = 0; y < h; y++) {
        int d = y < h / 2 ? y : h - 1 - y;
        fill(l, cy - h / 2 + y, l + 1 + d * 2 * w / h, cy - h / 2 + y + 1, abgr);
    }
}

void editorplay_draw(void)
{
    int st = g_editorplay_on ? state() : 0;
    if (st == 2 && !g_was_testing)
        g_t0 = GetTickCount(); /* the test started (from our button or another way) */
    if (st != 2 && g_was_testing) { /* ended another way (the game's end-test key) */
        use_worldmap(0);
        back_to_editor();
        st = state();
    }
    g_was_testing = st == 2;
    g_btn_mode = st;
    if (!st)
        return;
    char *con = *(char **)VA(VA_CONSOLE);
    if (!con)
        return;
    short *cr = (short *)(con + WIN_RECT);
    int cx = (cr[0] + cr[1]) / 2, t = cr[2] + (st == 2 ? TOP_TEST : TOP_EDIT);
    int l = cx - BTN_W / 2, r = l + BTN_W, b = t + BTN_H;
    g_btn[0] = (short)l, g_btn[1] = (short)r, g_btn[2] = (short)t, g_btn[3] = (short)b;

    int mx = -1, my = -1;
    ((get_mouse_t)VA(VA_GET_MOUSE_POS))(con, &mx, &my);
    int hover = mx >= l && mx < r && my >= t && my < b;
    double s = GetTickCount() / 1000.0;

    /* the plate: dark steel, a bright rim, a coloured band at the bottom (green to play, red to stop) */
    unsigned band = st == 1 ? ABGR(70, 190, 70, 255) : ABGR(210, 50, 40, 255);
    fill(l - 2, t - 2, r + 2, b + 2, ABGR(0, 0, 0, 170));
    fill(l, t, r, b, hover ? ABGR(92, 96, 104, 245) : ABGR(58, 61, 68, 240));
    fill(l, t, r, t + 2, ABGR(190, 194, 200, 255));
    fill(l, b - 2, r, b, ABGR(20, 20, 24, 255));
    fill(l, t, l + 2, b, ABGR(150, 154, 160, 255));
    fill(r - 2, t, r, b, ABGR(30, 30, 34, 255));
    fill(l + 2, b - 6, r - 2, b - 2, band);

    char *buf = con + WIN_BUFFER;
    if (st == 1 && citybuild_wanted()) { /* a plain plate, a tool for making scenarios */
        int cl = l - 140, cr2 = l - 12;
        g_city[0] = (short)cl, g_city[1] = (short)cr2, g_city[2] = (short)t, g_city[3] = (short)b;
        int ch = mx >= cl && mx < cr2 && my >= t && my < b;
        fill(cl - 2, t - 2, cr2 + 2, b + 2, ABGR(0, 0, 0, 170));
        fill(cl, t, cr2, b, ch ? ABGR(92, 96, 104, 245) : ABGR(58, 61, 68, 240));
        fill(cl + 2, b - 6, cr2 - 2, b - 2, ABGR(200, 160, 60, 255));
        text(buf, cl, t, cr2, b - 4, "CITY", 18, ch ? 0xFFE08Cu : 0xF0F0F0u);
    } else
        g_city[1] = -1;
    if (st == 1) {
        triangle(l + 30, t + (BTN_H - 4) / 2, 20, ABGR(90, 220, 90, 255));
        text(buf, l + 44, t, r - 8, b - 4, lang_text("PLAY"), 20, hover ? 0xFFE08Cu : 0xF0F0F0u);
        return;
    }
    /* testing: a red square to stop, and under the button a pulsing dot, PLAYING and the time */
    int q = 16, qy = t + (BTN_H - 4) / 2 - q / 2;
    fill(l + 22, qy, l + 22 + q, qy + q, ABGR(225, 60, 50, 255));
    text(buf, l + 44, t, r - 8, b - 4, lang_text("STOP"), 20, hover ? 0xFFE08Cu : 0xF0F0F0u);

    unsigned secs = (GetTickCount() - g_t0) / 1000u;
    char line[64];
    snprintf(line, sizeof line, "%s  %u:%02u", lang_text("PLAYING"), secs / 60u, secs % 60u);
    int lt = b + 6, lb = lt + 26;
    fill(l - 30, lt, r + 30, lb, ABGR(0, 0, 0, 150));
    float pulse = 0.5f + 0.5f * (float)sin(s * 4.0);
    int dot = 10, dy = lt + 13 - dot / 2;
    fill(l - 18, dy, l - 18 + dot, dy + dot, ABGR(235, 50, 40, (unsigned)(110 + 145 * pulse)));
    text(buf, l - 4, lt, r + 30, lb, line, 16, 0xF0F0F0u);
}

/* ---- the match's interface ------------------------------------------------------------- */

/* Game::init_console 0x00590820 makes the match's interface (IFaceMain) only outside the editor
   (Game +0x821 bit 3 jumps over it at 0x005908E4), but run_test shows it and crashed on its NULL
   (0x0099F99A). It is made here as init_console makes it: the exe's own malloc (Game::close_console
   frees it with the exe's free), a count of 1 before the object, the constructor, then init with
   the console as parent (vtable +0x4EC). Its minimap's init sets the one global WorldMap, which
   the editor's minimap uses too: the editor's stays in while editing, the match's while testing. */
#define VA_IFACE_MAIN      0x00E37B9Cu /* IFaceMain * (MiscAccess::iface_main) */
#define VA_IFACE_MAIN_CTOR 0x0080A110u /* IFaceMain::IFaceMain(int most_derived), ret 4 */
#define VA_MALLOC_IMP      0x00AC54F0u /* the exe's import of malloc */
#define VA_WORLDMAP        0x00E399ACu /* WorldMap * (MiscAccess::worldmap) */
#define VA_WINDOW_HIDE     0x00A54780u /* Window::hide() */
#define VA_ANALYZE_MAP     0x006B58B0u /* World::analyze_map() (reads the global world itself) */
#define VA_WORLD           0x00C06188u /* World * */
#define WORLD_STYLE        0x30        /* int: the map style's index */
#define MAP_STYLES         23          /* map_styles: 0x7E8 / 0x58 entries */
#define IFACE_MAIN_SIZE    0xB03C
#define VT_IFACE_INIT      0x4EC       /* IFaceMainBase::init(Window *parent) */
#define IFACE_SHOWN        0x468       /* run_test sets it to 1, end_test to 0 */

typedef void(__attribute__((thiscall)) *init_t)(void *self, void *parent);
typedef void *(__cdecl *malloc_t)(unsigned);

static void *g_wm_editor, *g_wm_game;

static int make_iface_main(void)
{
    if (*(void **)VA(VA_IFACE_MAIN))
        return 1;
    void *con = *(void **)VA(VA_CONSOLE), *editor_iface = *(void **)VA(VA_IFACE_EDITOR);
    char *blk = ((malloc_t) * (void **)VA(VA_MALLOC_IMP))(IFACE_MAIN_SIZE + 4);
    if (!con || !editor_iface || !blk)
        return 0;
    *(int *)blk = 1;
    char *im = blk + 4;
    /* virtual bases: MSVC's constructor takes "construct them" (1) on the stack, ret 4 */
    ((fn1_t)VA(VA_IFACE_MAIN_CTOR))(im, 1);
    *(void **)VA(VA_IFACE_MAIN) = im;
    void *wm = *(void **)VA(VA_WORLDMAP);
    ((init_t)(*(void ***)im)[VT_IFACE_INIT / 4])(im, con);
    /* back to the editor as it was, until run_test shows it */
    *(void **)VA(VA_WORLDMAP) = wm;
    *(int *)(im + IFACE_SHOWN) = 0;
    ((fn_v)VA(VA_WINDOW_HIDE))(im);
    *(void **)VA(VA_IFACE_CURRENT) = editor_iface;
    logf_("editor play: the match interface made");
    return 1;
}

/* The editor's windows stay up during the test (run_test leaves them): its interface, and its
   button bar and nation list, which are children of the map window. Hidden for the test, shown
   again after it. */
#define VA_WINDOW_SHOW     0x00A55B30u /* Window::show(int) */
#define VA_WINDOW_VISIBLE  0x00A54740u /* Window::is_visible() */
#define ED_MODES           0x2710      /* IFaceEditorMain: IFaceEditorModes, the button bar */
#define ED_NATION_SELECT   0x39B8      /* IFaceEditorMain: IFaceEditorNationSelect, the nation list */

typedef int(__attribute__((thiscall)) *fn_i_t)(void *self);

static int g_ed_was_shown[3];

static void editor_windows(int show)
{
    char *ed = *(char **)VA(VA_IFACE_EDITOR);
    if (!ed)
        return;
    char *w[3] = { ed, ed + ED_MODES, ed + ED_NATION_SELECT };
    for (int i = 0; i < 3; i++) {
        if (!show) {
            g_ed_was_shown[i] = ((fn_i_t)VA(VA_WINDOW_VISIBLE))(w[i]) != 0;
            if (g_ed_was_shown[i])
                ((fn_v)VA(VA_WINDOW_HIDE))(w[i]);
        } else if (g_ed_was_shown[i]) {
            ((fn1_t)VA(VA_WINDOW_SHOW))(w[i], 1);
            g_ed_was_shown[i] = 0;
        }
    }
}

/* Back in the editor (STOP, or the test ended another way): the editor's windows and its
   interface as the current one, the match's round buttons away. */
static void back_to_editor(void)
{
    editor_windows(1);
    void *ed = *(void **)VA(VA_IFACE_EDITOR);
    if (ed)
        *(void **)VA(VA_IFACE_CURRENT) = ed;
    qol_hide_buttons();
}

static void use_worldmap(int testing)
{
    void *wm = testing ? g_wm_game : g_wm_editor;
    if (wm)
        *(void **)VA(VA_WORLDMAP) = wm;
}

/* ---- ending the test ------------------------------------------------------------------- */

static void stop_test(const char *why)
{
    void *se = *(void **)VA(VA_SCEN_EDITOR);
    if (!se)
        return;
    logf_("editor play: %s, back to the editor after %u s", why, (GetTickCount() - g_t0) / 1000u);
    ((fn1_t)VA(VA_SOUND_PLAY))(NULL, SND_STOP);
    /* the editor's WorldMap in before end_test, whose reload rebuilds the global one */
    g_wm_game = *(void **)VA(VA_WORLDMAP);
    use_worldmap(0);
    ((fn_v)VA(VA_END_TEST))(se);
    g_was_testing = 0;
    back_to_editor();
}

/* The in-game menu's Resign (Popup::on_modal_end calls CommandManager::issue_resign at
   0x007C14DF): during the editor's test it ends the test as STOP does, back to the editor with
   the scenario, instead of a lost game. */
#define AT_ISSUE_RESIGN  0x007C14DFu
#define VA_ISSUE_RESIGN  0x00941170u /* CommandManager::issue_resign(int player), thiscall, ret 4 */
typedef void(__attribute__((thiscall)) *resign_t)(void *cm, int player);

static void __attribute__((thiscall)) ep_resign(void *cm, int player)
{
    if (g_editorplay_on && state() == 2) {
        stop_test("Resign");
        return;
    }
    ((resign_t)VA(VA_ISSUE_RESIGN))(cm, player);
}

/* Game::action_cheat_view_all(int) 0x00592CD0 toggles Game +0x820 bit 2 (everything seen, for
   every player: the editor's own view; run_test clears it) and redraws the fog */
#define VA_VIEW_ALL      0x00592CD0u
#define GAME_FLAGS0      0x820

static void reveal_map(void)
{
    char *game = *(char **)VA(VA_GAME_PTR);
    if (game && g_reveal && !(game[GAME_FLAGS0] & 2)) {
        ((fn1_t)VA(VA_VIEW_ALL))(game, 1);
        logf_("editor play: the whole map visible");
    }
}

/* ---- the click ------------------------------------------------------------------------ */

static int on_button(int x, int y)
{
    return g_btn_mode && x >= g_btn[0] && x < g_btn[1] && y >= g_btn[2] && y < g_btn[3];
}

static void __attribute__((thiscall)) ep_left_down(void *con, int x, int y)
{
    int st = g_editorplay_on ? state() : 0;
    if (st == 1 && g_btn_mode == 1 && x >= g_city[0] && x < g_city[1] && y >= g_city[2] && y < g_city[3]) {
        g_eat_up = 1;
        citybuild_run();
        return;
    }
    if (!st || st != g_btn_mode || !on_button(x, y)) {
        g_orig_ldown(con, x, y);
        return;
    }
    g_eat_up = 1;
    void *se = *(void **)VA(VA_SCEN_EDITOR);
    if (st == 1) {
        logf_("editor play: Test Scenario");
        if (!make_iface_main()) {
            logf_("editor play: no match interface, no test");
            return;
        }
        /* the match's minimap makes its own WorldMap the first time it is shown */
        g_wm_editor = *(void **)VA(VA_WORLDMAP);
        use_worldmap(1);
        /* a scenario made from scratch in the editor has no map style (World +0x30), and the
           computer players' script asks for its name (ScenarioFuncSet::get_mapstyle 0x009E4CC0:
           map_styles' 23 entries of 0x58 at [0x00E7FC18], the name String at +0x14): a bad index
           crashed the first AI pass (String::String at 0x00A1D64D, 2026-11-30) */
        char *world = *(char **)VA(VA_WORLD);
        int style = world ? *(int *)(world + WORLD_STYLE) : 0;
        if (world && (style < 0 || style >= MAP_STYLES)) {
            logf_("editor play: the scenario has no map style (%d), the first one used", style);
            *(int *)(world + WORLD_STYLE) = 0;
        }
        ((fn_v)VA(VA_RUN_TEST))(se);
        if (state() == 2) {
            g_wm_game = *(void **)VA(VA_WORLDMAP);
            /* Setup::build_game runs World::analyze_map for a match (the world's land total
               +0x78, by which Leader::compute_score divides); the editor never does */
            ((fn_v)VA(VA_ANALYZE_MAP))(*(void **)VA(VA_WORLD));
            reveal_map();
            editor_windows(0);
            g_t0 = GetTickCount();
            g_was_testing = 1;
            ((fn1_t)VA(VA_SOUND_PLAY))(NULL, SND_START);
            logf_("editor play: the test runs");
        } else {
            use_worldmap(0);
            logf_("editor play: no test (the save was cancelled or failed)");
        }
    } else
        stop_test("Stop");
}

static void __attribute__((thiscall)) ep_left_up(void *con, int x, int y)
{
    if (g_eat_up) {
        g_eat_up = 0;
        return;
    }
    g_orig_lup(con, x, y);
}

static int patch_slot(UINT_PTR slot, UINT_PTR expect, void *to, mouse_fn *orig)
{
    void **p = (void **)VA(slot);
    if ((UINT_PTR)*p != VA(expect))
        return 0;
    *orig = (mouse_fn)*p;
    DWORD old;
    VirtualProtect(p, 4, PAGE_READWRITE, &old);
    *p = to;
    VirtualProtect(p, 4, old, &old);
    return 1;
}

void editorplay_install(void)
{
    if (!g_editorplay_on)
        return;
    if (*(void **)VA(VA_SLOT_LDOWN) != (void *)VA(VA_CON_LDOWN) || *(void **)VA(VA_SLOT_LUP) != (void *)VA(VA_CON_LUP)) {
        logf_("editor play: signature mismatch at the Console vtable, no PLAY button in the editor");
        g_editorplay_on = 0;
        return;
    }
    patch_slot(VA_SLOT_LDOWN, VA_CON_LDOWN, (void *)ep_left_down, &g_orig_ldown);
    patch_slot(VA_SLOT_LUP, VA_CON_LUP, (void *)ep_left_up, &g_orig_lup);
    /* the menu's Resign: a call E8 to issue_resign, retargeted */
    unsigned char *at = (unsigned char *)VA(AT_ISSUE_RESIGN);
    if (at[0] == 0xE8 && (UINT_PTR)(at + 5 + *(INT32 *)(at + 1)) == VA(VA_ISSUE_RESIGN)) {
        DWORD old;
        if (VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) {
            *(INT32 *)(at + 1) = (INT32)((UINT_PTR)ep_resign - (UINT_PTR)(at + 5));
            VirtualProtect(at, 5, old, &old);
            FlushInstructionCache(GetCurrentProcess(), at, 5);
        }
    } else
        logf_("editor play: signature mismatch at the menu's Resign, it does not end the test");
    logf_("editor play: PLAY button in the scenario editor on");
}
