/*
 * Chat history in the chat box. Enter opens the game's chat box (ChatBox, a modal 800 x 80
 * window centred on the screen: the "Chat to ..." title and the line you type in). Here the box
 * grows upwards and shows the match's conversation above that line, newest at the bottom, in a
 * larger font: the sender in their team colour, bold, the text in white, long lines wrapped. The
 * wheel and PageUp / PageDown scroll back. The game's own log of messages (top left) only shows
 * the last few lines for a few seconds and then drops them.
 *
 * Where the lines come from: every chat line goes through LeaderOut::display_chat (0x006D3320,
 * from Leader::receive_chat and the scenario functions chat / chat_all), which builds
 * "Name: text" or "Name (Nation): text", sets the team's text colour on the MessageWin (+0x580)
 * and hands the line to MessageWin::add_simple_message (call 0x006D34E7). The three calls of
 * display_chat note the length of the message itself (the sender part is what comes before it);
 * the add_simple_message call keeps a copy of the line and its colour. System messages (age
 * reached, attrition, defeats) do not go through display_chat and stay out of the history.
 * The corner log's copy of the line is drawn in white (MessageWin+0x580 set to WHITE just before
 * add_simple_message; [ui] chat_white=0 keeps the team colour there).
 * Display only: nothing here touches the simulation, so it is client-only.
 *
 * The box: ChatBox::exec calls set_rects (call 0x0093CFA7), which writes the window's rect
 * (0x00EB0B78, l r t b shorts: 0 800 0 80), the title's (0x00EB0B88: 10..35 high) and the edit
 * box's (0x00EB0B80: 45..70); then GraphicWin::init and Window::center. After set_rects the
 * window is made taller by the history's height and the title and edit box move down by it.
 * With no chat line yet in this match the box keeps its size. ChatBox vtable 0x00B3B54C:
 * on_redraw +0xB8 (draw_scroll over the whole window, then the title), on_mouse_wheel +0x114
 * (delta, x, y; ret 0xC), on_key_click +0x118 (flags, key; Enter / Esc / F10 close it, other keys
 * go to the edit box).
 */
#include <string.h>
#include "ron.h"

#define VA_DISPLAY_CHAT  0x006D3320u /* LeaderOut::display_chat(const String &msg, int, int, int) const, ret 0x10 */
#define VA_ADD_SIMPLE    0x007E9A50u /* MessageWin::add_simple_message(const String &, int, int), ret 0xC */
#define VA_SET_RECTS     0x0093CED0u /* ChatBox::set_rects() */
#define SITE_ADD         0x006D34E7u /* display_chat: call add_simple_message */
#define SITE_RECTS       0x0093CFA7u /* ChatBox::exec: call set_rects */
#define VT_CHATBOX       0x00B3B54Cu
#define VT_REDRAW        (VT_CHATBOX + 0xB8)
#define VT_WHEEL         (VT_CHATBOX + 0x114)
#define VT_KEY           (VT_CHATBOX + 0x118)
#define VA_BOX_RECT      0x00EB0B78u /* the chat box: l, r, t, b (short) */
#define VA_EDIT_RECT     0x00EB0B80u
#define VA_TITLE_RECT    0x00EB0B88u
#define VA_EDIT_FONT     0x00EB0D60u /* the edit box's (0x00EB0B90) Buffer font, + 2 words */
#define VA_REDRAW_GAME   0x0093D7C0u /* ChatBox::on_redraw */
#define VA_KEY_GAME      0x0093D760u /* ChatBox::on_key_click */
#define VA_STR_STR       0x00A1F0A0u /* String::str() const: the wide text */
#define VA_STR_WCTOR     0x00A1EDD0u /* String::String(const wchar_t *): keeps the pointer */
#define VA_STRING_CLOSE  0x00A1CF40u
#define VA_TEXT_WIDTH    0x0050EF70u /* Buffer::text_width(const String &, int len), ret 8 */
#define VA_WRITE_L       0x0050F6E0u /* Buffer::write_l(const String &, const Rect *, len) */
#define VA_SET_TEXT_COLOR 0x0050DAF0u
#define VA_FONTS         0x00ED8160u
#define VA_FONT_GET      0x00522810u /* FontFamily::get(size, style) const */
#define VA_WHITE         0x00C8D26Cu
#define VA_BLACK         0x00C8D260u
#define VA_IFACE_RM      0x00EBD1C0u
#define VA_RM_ADD_RECT   0x0051F3D0u /* IFaceRenderManager::add(IFaceTex *, const short rect[4], color, type) */
#define MW_COLOR         0x580       /* MessageWin: the colour of the next message (12 bytes) */
#define WIN_BUFFER       0x154
#define BUF_FONT         0x7C
#define BUF_COLORS       0x90
#define BUF_COLORS_N     0x80
#define RENDER_SOLID     5

static const UINT_PTR k_display_sites[3] = { 0x006B8B5Fu, 0x009E3DE1u, 0x009E3E52u };

#define KEEP     200 /* lines kept per match */
#define TEXT_MAX 320
#define VMAX     (KEEP * 6)
#define PAD_X    14
#define PAD_TOP  10
#define GAP      8   /* between the history and the title */
#define INDENT   16  /* the second and later rows of a wrapped line */
#define BAR_W    4

typedef struct {
    wchar_t text[TEXT_MAX];
    short len, name_len;
    unsigned char color[12];
} entry_t;

typedef struct {
    short e, start, len, x; /* entry (0 = oldest), first character, characters, left */
    short first;            /* the row with the sender */
} vline_t;

typedef struct {
    unsigned char r, g, b, a;
    unsigned short c555, c565;
    unsigned flags;
} color_t;

typedef void(__attribute__((thiscall)) *display_t)(void *leader, const void *msg, int a, int b, int c);
typedef void(__attribute__((thiscall)) *add_simple_t)(void *mw, const void *str, int a, int b);
typedef void(__attribute__((thiscall)) *fn_v)(void *self);
typedef void(__attribute__((thiscall)) *wheel_t)(void *self, int d, int x, int y);
typedef int(__attribute__((thiscall)) *key_t_)(void *self, int flags, int key);
typedef const wchar_t *(__attribute__((thiscall)) *str_t)(const void *s);
typedef void(__attribute__((thiscall)) *wctor_t)(void *s, const wchar_t *w);
typedef int(__attribute__((thiscall)) *width_t)(void *buf, const void *str, int len);
typedef int(__attribute__((thiscall)) *write_t)(void *buf, const void *str, const short *rect, int len);
typedef void(__attribute__((thiscall)) *text_color_t)(void *buf, const void *c1, const void *c2, int a, int b);
typedef void *(__attribute__((thiscall)) *font_get_t)(void *family, int size, int style);
typedef void(__attribute__((thiscall)) *add_rect_t)(void *rm, const void *tex, const short *rect, unsigned color,
                                                     int type);

static int g_on = 1;
static int g_white = 1;    /* the corner log's chat lines in white */
static int g_rows = 10;     /* rows of history in the box */
static int g_font_size = 16;
static int g_row_h = 21;
static int g_ready;

static entry_t g_e[KEEP];
static int g_head, g_count; /* ring: g_e[(g_head - g_count + i) % KEEP], i = 0 the oldest */
static int g_msg_len = -1;  /* the message's own length while display_chat runs */
static vline_t g_v[VMAX];
static int g_vn, g_dirty = 1;
static int g_open_h;        /* the history's height in the open box, 0 = none */
static int g_scroll;        /* rows scrolled back from the newest */
static int g_wheel_logged;
static void *g_font, *g_font_bold;

static void *g_orig_redraw, *g_orig_wheel, *g_orig_key;

void chatlog_load_config(const char *ini_path)
{
    g_on = GetPrivateProfileIntA("ui", "chat_history", 1, ini_path) != 0;
    g_white = GetPrivateProfileIntA("ui", "chat_white", 1, ini_path) != 0;
    g_rows = GetPrivateProfileIntA("ui", "chat_history_rows", 10, ini_path);
    g_font_size = GetPrivateProfileIntA("ui", "chat_font", 16, ini_path);
    if (g_rows < 3)
        g_rows = 3;
    if (g_rows > 30)
        g_rows = 30;
    if (g_font_size < 10 || g_font_size > 22)
        g_font_size = 16;
    g_row_h = g_font_size + 5;
}

void chatlog_new_game(void)
{
    g_head = g_count = 0;
    g_vn = 0;
    g_dirty = 1;
    g_scroll = 0;
}

static entry_t *entry(int i)
{
    return &g_e[((g_head - g_count + i) % KEEP + KEEP) % KEEP];
}

/* ---- the lines ---------------------------------------------------------------------------- */

__attribute__((used, thiscall)) void c_cl_display(void *leader, const void *msg, int a, int b, int c)
{
    g_msg_len = msg ? *(const unsigned short *)((const char *)msg + 8) : -1;
    ((display_t)VA(VA_DISPLAY_CHAT))(leader, msg, a, b, c);
    g_msg_len = -1;
}

__attribute__((used, thiscall)) void c_cl_add(char *mw, const void *str, int a, int b)
{
    if (g_ready && mw && str) {
        int n = *(const unsigned short *)((const char *)str + 8);
        const wchar_t *w = n > 0 ? ((str_t)VA(VA_STR_STR))(str) : NULL;
        if (w) {
            if (n > TEXT_MAX - 1)
                n = TEXT_MAX - 1;
            entry_t *e = &g_e[g_head];
            memcpy(e->text, w, (size_t)n * sizeof(wchar_t));
            e->text[n] = 0;
            e->len = (short)n;
            int name = g_msg_len >= 0 && g_msg_len <= n ? n - g_msg_len : 0;
            e->name_len = (short)name;
            memcpy(e->color, mw + MW_COLOR, 12);
            g_head = (g_head + 1) % KEEP;
            if (g_count < KEEP)
                g_count++;
            g_dirty = 1;
        }
    }
    /* the corner log draws the line in this colour: white instead of the team's, which was dark on
       the dark map for blue, purple or black players (the history keeps the team colour above) */
    if (g_ready && g_white && mw)
        memcpy(mw + MW_COLOR, (void *)VA(VA_WHITE), 12);
    ((add_simple_t)VA(VA_ADD_SIMPLE))(mw, str, a, b);
}

/* ---- measuring and writing ---------------------------------------------------------------- */

static void use_font(char *buf, void *font)
{
    *(void **)(buf + BUF_FONT) = font;
    *(int *)(buf + BUF_FONT + 4) = 0;
    *(int *)(buf + BUF_FONT + 8) = 0;
}

static int width_of(char *buf, const wchar_t *w, int n)
{
    if (n <= 0)
        return 0;
    unsigned char s[0x14] __attribute__((aligned(4))) = { 0 };
    ((wctor_t)VA(VA_STR_WCTOR))(s, w);
    int r = ((width_t)VA(VA_TEXT_WIDTH))(buf, s, n);
    ((fn_v)VA(VA_STRING_CLOSE))(s);
    return r;
}

static void write_at(char *buf, const wchar_t *w, int n, int l, int r, int t, int b, const void *color)
{
    if (n <= 0)
        return;
    ((text_color_t)VA(VA_SET_TEXT_COLOR))(buf, color, (void *)VA(VA_BLACK), -1, 0);
    unsigned char s[0x14] __attribute__((aligned(4))) = { 0 };
    ((wctor_t)VA(VA_STR_WCTOR))(s, w);
    short rect[4] = { (short)l, (short)r, (short)t, (short)b };
    ((write_t)VA(VA_WRITE_L))(buf, s, rect, n);
    ((fn_v)VA(VA_STRING_CLOSE))(s);
}

static void make_color(color_t *c, int r, int g, int b)
{
    memcpy(c, (void *)VA(VA_WHITE), sizeof *c);
    c->r = (unsigned char)r;
    c->g = (unsigned char)g;
    c->b = (unsigned char)b;
    c->a = 255;
    c->c555 = (unsigned short)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
    c->c565 = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

/* the sender's colour, lifted toward white when it is too dark to read on the black box */
static void name_color(color_t *c, const unsigned char *team)
{
    int r = team[0], g = team[1], b = team[2];
    int lum = (r * 3 + g * 6 + b) / 10;
    if (lum < 120) {
        int k = (120 - lum) * 100 / 120; /* 0..100 */
        if (k > 60)
            k = 60;
        r += (255 - r) * k / 100;
        g += (255 - g) * k / 100;
        b += (255 - b) * k / 100;
    }
    make_color(c, r, g, b);
}

static void add_row(int e, int start, int len, int x, int first)
{
    if (g_vn >= VMAX) { /* drop the oldest rows */
        memmove(g_v, g_v + VMAX / 4, sizeof(vline_t) * (VMAX - VMAX / 4));
        g_vn -= VMAX / 4;
    }
    vline_t *v = &g_v[g_vn++];
    v->e = (short)e;
    v->start = (short)start;
    v->len = (short)len;
    v->x = (short)x;
    v->first = (short)first;
}

/* every line broken into rows of the history's width, at spaces (inside a word only when the
   word alone is wider than a row) */
static void layout(char *buf, int width)
{
    g_vn = 0;
    for (int i = 0; i < g_count; i++) {
        entry_t *e = entry(i);
        int pos = e->name_len, end = e->len, x = 0, first = 1;
        if (pos > 0) {
            use_font(buf, g_font_bold);
            x = width_of(buf, e->text, pos);
        }
        use_font(buf, g_font);
        while (pos < end || first) {
            int avail = width - x;
            int fit = pos; /* the end of what fits */
            int k = pos;
            while (k < end) {
                int next = k;
                while (next < end && e->text[next] == L' ')
                    next++;
                while (next < end && e->text[next] != L' ')
                    next++;
                if (width_of(buf, e->text + pos, next - pos) > avail)
                    break;
                fit = k = next;
            }
            if (fit == pos && pos < end) { /* one word wider than the row: as many characters as fit */
                fit = pos + 1;
                while (fit < end && width_of(buf, e->text + pos, fit + 1 - pos) <= avail)
                    fit++;
                if (x > INDENT && first && width_of(buf, e->text + pos, 1) > avail)
                    fit = pos; /* not even one character after the name: start on the next row */
            }
            add_row(i, pos, fit - pos, x, first);
            pos = fit;
            while (pos < end && e->text[pos] == L' ')
                pos++;
            first = 0;
            x = INDENT;
            if (fit == pos && pos >= end)
                break;
        }
    }
    g_dirty = 0;
}

static void solid(int l, int t, int r, int b, unsigned abgr)
{
    short rect[4] = { (short)l, (short)r, (short)t, (short)b };
    ((add_rect_t)VA(VA_RM_ADD_RECT))((void *)VA(VA_IFACE_RM), NULL, rect, abgr, RENDER_SOLID);
}

static void draw_history(char *box)
{
    char *buf = box + WIN_BUFFER;
    short *wr = (short *)VA(VA_BOX_RECT);
    int box_w = wr[1] - wr[0];
    int l = PAD_X, r = box_w - PAD_X - BAR_W - 6;
    int top = PAD_TOP, rows = g_rows;
    unsigned char saved_font[12], saved_colors[BUF_COLORS_N];
    memcpy(saved_font, buf + BUF_FONT, 12);
    memcpy(saved_colors, buf + BUF_COLORS, BUF_COLORS_N);
    if (g_dirty)
        layout(buf, r - l);
    int max_scroll = g_vn > rows ? g_vn - rows : 0;
    if (g_scroll > max_scroll)
        g_scroll = max_scroll;
    if (g_scroll < 0)
        g_scroll = 0;
    int last = g_vn - g_scroll;              /* one past the newest row shown */
    int firstv = last - rows < 0 ? 0 : last - rows;
    int y = top + (rows - (last - firstv)) * g_row_h; /* few rows: they sit at the bottom */
    color_t white, name;
    make_color(&white, 238, 238, 238);
    for (int v = firstv; v < last; v++, y += g_row_h) {
        vline_t *row = &g_v[v];
        entry_t *e = entry(row->e);
        if (row->first && e->name_len > 0) {
            name_color(&name, e->color);
            use_font(buf, g_font_bold);
            write_at(buf, e->text, e->name_len, l, r, y, y + g_row_h, &name);
        }
        use_font(buf, g_font);
        if (e->name_len > 0) {
            write_at(buf, e->text + row->start, row->len, l + row->x, r, y, y + g_row_h, &white);
        } else {
            name_color(&name, e->color);
            write_at(buf, e->text + row->start, row->len, l + row->x, r, y, y + g_row_h, &name);
        }
    }
    /* a thin scroll bar when there is more than fits */
    if (max_scroll > 0) {
        int bt = top, bb = top + rows * g_row_h, bl = box_w - PAD_X - BAR_W, br = box_w - PAD_X;
        solid(bl, bt, br, bb, 0x50FFFFFFu);
        int h = (bb - bt) * rows / g_vn;
        if (h < 12)
            h = 12;
        int span = (bb - bt) - h;
        int tt = bt + span * (max_scroll - g_scroll) / max_scroll;
        solid(bl, tt, br, tt + h, 0xC0E8E8E8u);
    }
    /* a line between the history and the title */
    int sy = top + rows * g_row_h + GAP / 2;
    solid(PAD_X, sy, box_w - PAD_X, sy + 1, 0x60B0B0B0u);
    memcpy(buf + BUF_FONT, saved_font, 12);
    memcpy(buf + BUF_COLORS, saved_colors, BUF_COLORS_N);
}

/* ---- the box ------------------------------------------------------------------------------ */

static void get_fonts(void)
{
    if (!g_font)
        g_font = ((font_get_t)VA(VA_FONT_GET))((void *)VA(VA_FONTS), g_font_size, 0);
    if (!g_font_bold)
        g_font_bold = ((font_get_t)VA(VA_FONT_GET))((void *)VA(VA_FONTS), g_font_size - 1, 1);
}

__attribute__((used, thiscall)) void c_cl_set_rects(void *self)
{
    ((fn_v)VA(VA_SET_RECTS))(self);
    g_scroll = 0;
    g_open_h = 0;
    if (!g_ready || g_count == 0)
        return;
    get_fonts();
    if (!g_font || !g_font_bold)
        return;
    int h = g_rows * g_row_h + GAP;
    short *box = (short *)VA(VA_BOX_RECT), *edit = (short *)VA(VA_EDIT_RECT), *title = (short *)VA(VA_TITLE_RECT);
    box[3] = (short)(box[3] + h);
    title[2] = (short)(title[2] + h);
    title[3] = (short)(title[3] + h);
    edit[2] = (short)(edit[2] + h);
    edit[3] = (short)(edit[3] + h);
    g_open_h = h;
}

__attribute__((used, thiscall)) void c_cl_redraw(char *self)
{
    if (g_ready) {
        get_fonts();
        if (g_font) /* what you type, in the same font as the history */
            use_font((char *)VA(VA_EDIT_FONT) - BUF_FONT, g_font);
    }
    ((fn_v)g_orig_redraw)(self);
    if (g_ready && g_open_h && g_count > 0)
        draw_history(self);
}

__attribute__((used, thiscall)) void c_cl_wheel(void *self, int d, int x, int y)
{
    if (g_ready && g_open_h) {
        if (!g_wheel_logged) {
            g_wheel_logged = 1;
            logf_("chat history: the wheel reaches the chat box (delta %d)", d);
        }
        g_scroll += d > 0 ? 3 : d < 0 ? -3 : 0;
        return;
    }
    ((wheel_t)g_orig_wheel)(self, d, x, y);
}

__attribute__((used, thiscall)) int c_cl_key(void *self, int flags, int key)
{
    if (g_ready && g_open_h && (key == VK_PRIOR || key == VK_NEXT)) {
        int page = g_rows - 1;
        g_scroll += key == VK_PRIOR ? page : -page;
        return 1;
    }
    return ((key_t_)g_orig_key)(self, flags, key);
}

/* ---- install ------------------------------------------------------------------------------ */

static int call_to(UINT_PTR at, UINT_PTR target)
{
    unsigned char *p = (unsigned char *)VA(at);
    return p[0] == 0xE8 && (UINT_PTR)(p + 5 + *(INT32 *)(p + 1)) == VA(target);
}

static int set_call(UINT_PTR at, const void *to)
{
#ifdef RON_PLUGIN_H
    return rr_patch_rel((void *)VA(at), 0xE8, to, 5);
#else
    unsigned char *p = (unsigned char *)VA(at);
    DWORD old;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    p[0] = 0xE8;
    *(INT32 *)(p + 1) = (INT32)((UINT_PTR)to - (UINT_PTR)(p + 5));
    VirtualProtect(p, 5, old, &old);
    return 1;
#endif
}

static int set_slot(UINT_PTR at, const void *to, void **orig)
{
    void **slot = (void **)VA(at);
#ifdef RON_PLUGIN_H
    return rr_hook_ptr(slot, to, orig);
#else
    DWORD old;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        return 0;
    *orig = *slot;
    *slot = (void *)to;
    VirtualProtect(slot, 4, old, &old);
    return 1;
#endif
}

void chatlog_install(void)
{
    if (!g_on)
        return;
    int ok = call_to(SITE_ADD, VA_ADD_SIMPLE) && call_to(SITE_RECTS, VA_SET_RECTS) &&
             *(void **)VA(VT_REDRAW) == (void *)VA(VA_REDRAW_GAME) &&
             *(void **)VA(VT_KEY) == (void *)VA(VA_KEY_GAME);
    for (int i = 0; i < 3; i++)
        ok = ok && call_to(k_display_sites[i], VA_DISPLAY_CHAT);
    if (!ok) {
        logf_("chat history: signature mismatch, the chat box left as it is");
        return;
    }
    if (!set_slot(VT_REDRAW, (void *)c_cl_redraw, &g_orig_redraw) ||
        !set_slot(VT_KEY, (void *)c_cl_key, &g_orig_key) ||
        !set_slot(VT_WHEEL, (void *)c_cl_wheel, &g_orig_wheel))
        return;
    for (int i = 0; i < 3; i++)
        set_call(k_display_sites[i], (void *)c_cl_display);
    set_call(SITE_ADD, (void *)c_cl_add);
    set_call(SITE_RECTS, (void *)c_cl_set_rects);
    g_ready = 1;
    logf_("chat history: on (%d rows, font %d)", g_rows, g_font_size);
}
