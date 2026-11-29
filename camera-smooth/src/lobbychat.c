/*
 * The game setup screen's chat (the "Staging" tab of an online game and the LAN setup): a larger
 * font, the sender bold and gold, what they wrote in white, the game's own notices ("X will host
 * the game.", joins, leaves, countdown) in grey, so the players' lines stand out. The game writes
 * all of it in one small font and one colour.
 *
 * The chat is the StringBox "chat_receive" of the SetupWin's players panel (SetupWin+0x25D4).
 * SetupWin::setup_chat (0x005C13F0, called at 0x005C73BA from SetupWin::exec) gives its Buffer
 * (box+0x154) the font FontFamily::get("setup_chat", 12, -1, 1) (call 0x005C1492; the line you
 * type, "chat_send", the same at 0x005C156B), white text, no shade. Both calls return the
 * [ui] chat_font Arial here. After setup_chat the Buffer is switched to the game's multi-font
 * text (Buffer+0x53 = 1, the markup the help texts use): "{...}" is drawn in font / colour slot 1,
 * "[...]" in slot 2, doubled brackets are literal ones. Slot 1 is Arial bold in gold, slot 2 the
 * same Arial in grey.
 *
 * Every line goes through SetupWin::add_chat (0x005C8C40), which ends with StringList::add on the
 * box's list (call 0x005C9145). That call is rewritten here: a player's line becomes
 * "{Name:} text", a notice "[notice]"; any bracket in what people typed is doubled so it stays
 * plain text. Who is a player: an online (crossplay) line comes with the sender in the second
 * String (add_chat's 2nd argument: [Xbox glyph] name ": ", the text is only the message); a LAN
 * line comes with the NetPlayer, and add_chat asks its name (call 0x005C9027, NetPlayer::get_name)
 * just before it builds "Name: text" / "Name (description): text". Lines without either are the
 * game's notices; their own "[[" "]]" wrapping is dropped.
 * Display only, client-only.
 */
#include <string.h>
#include "ron.h"

#define SITE_SETUP_CHAT   0x005C73BAu /* SetupWin::exec: call setup_chat */
#define VA_SETUP_CHAT     0x005C13F0u
#define SITE_FONT_RECV    0x005C1492u /* setup_chat: FontFamily::get("setup_chat", 12, -1, 1) for chat_receive */
#define SITE_FONT_SEND    0x005C156Bu /* the same for chat_send */
#define VA_FONT_BY_TAG    0x00522050u /* FontFamily::get(const String &, int, int, int) const, ret 0x10 */
#define SITE_GET_NAME     0x005C9027u /* add_chat: NetPlayer::get_name before "Name: text" */
#define VA_GET_NAME       0x00460C70u /* NetPlayer::get_name() const -> String (hidden return), ret 4 */
#define SITE_LIST_ADD     0x005C9145u /* add_chat: StringList::add(text, data, 0, 1, 0) */
#define VA_LIST_ADD       0x00A29420u /* ret 0x14 */
#define VA_INT_STRS       0x00C06378u /* StringTable *int_str_array; +0x10 the Strings */
#define INT_CHAT_RECEIVE  0x1D8A8     /* "chat_receive" */
#define SW_PLAYERS        0x25D4      /* SetupWin: the players panel (GraphicWinXML) */
#define VT_FIND_STRINGBOX 0x440       /* find_stringbox(const String &name, int *) */
#define BOX_LIST          0xBC8       /* StringBox: StringList * */
#define WIN_BUFFER        0x154
#define BUF_MULTI_FONT    0x53
#define BUF_FONTS         0x7C        /* Font * slots 0..2 */
#define BUF_COLORS        0x90        /* Color slots, 12 bytes each */
#define VA_STR_STR        0x00A1F0A0u
#define VA_STR_COPY       0x00A1F0D0u /* String::String(wchar_t *, int): copies, ret 8 */
#define VA_STRING_CLOSE   0x00A1CF40u
#define VA_EMPTY_STRING   0x00EB437Cu
#define VA_FONTS          0x00ED8160u
#define VA_FONT_GET       0x00522810u /* FontFamily::get(size, style) const */
#define VA_WHITE          0x00C8D26Cu

#define TEXT_MAX 600

typedef void(__attribute__((thiscall)) *fn_v)(void *self);
typedef void *(__attribute__((thiscall)) *font_tag_t)(void *family, const void *tag, int size, int a, int b);
typedef void *(__attribute__((thiscall)) *font_get_t)(void *family, int size, int style);
typedef void *(__attribute__((thiscall)) *get_name_t)(void *player, void *out);
typedef int(__attribute__((thiscall)) *list_add_t)(void *list, const void *text, const void *data, int a, int b,
                                                   int c);
typedef void *(__attribute__((thiscall)) *find_box_t)(void *win, const void *name, int *out);
typedef const wchar_t *(__attribute__((thiscall)) *str_t)(const void *s);
typedef void(__attribute__((thiscall)) *str_copy_t)(void *s, const wchar_t *w, int unused);

static int g_on = 1;
static int g_font_size = 16;
static int g_ready;
static void *g_font, *g_font_bold;
static void *g_list;         /* the configured chat_receive's StringList */
static wchar_t g_name[128];  /* the LAN sender add_chat just asked for, "" = none */
static int g_name_len;

void lobbychat_load_config(const char *ini_path)
{
    g_on = GetPrivateProfileIntA("ui", "lobby_chat", 1, ini_path) != 0;
    g_font_size = GetPrivateProfileIntA("ui", "chat_font", 16, ini_path);
    if (g_font_size < 10 || g_font_size > 22)
        g_font_size = 16;
}

static void get_fonts(void)
{
    if (!g_font)
        g_font = ((font_get_t)VA(VA_FONT_GET))((void *)VA(VA_FONTS), g_font_size, 0);
    if (!g_font_bold)
        g_font_bold = ((font_get_t)VA(VA_FONT_GET))((void *)VA(VA_FONTS), g_font_size - 1, 1);
}

static int str_len(const void *s)
{
    return s ? *(const unsigned short *)((const char *)s + 8) : 0;
}

static const wchar_t *str_text(const void *s)
{
    return str_len(s) > 0 ? ((str_t)VA(VA_STR_STR))(s) : NULL;
}

static void set_color(char *slot, int r, int g, int b)
{
    memcpy(slot, (void *)VA(VA_WHITE), 12);
    slot[0] = (char)r;
    slot[1] = (char)g;
    slot[2] = (char)b;
    slot[3] = (char)255;
    *(unsigned short *)(slot + 4) = (unsigned short)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
    *(unsigned short *)(slot + 6) = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

/* ---- the fonts ------------------------------------------------------------------------------ */

__attribute__((used, thiscall)) void *c_lc_font(void *family, const void *tag, int size, int a, int b)
{
    if (g_ready) {
        get_fonts();
        if (g_font && g_font_bold)
            return g_font;
    }
    return ((font_tag_t)VA(VA_FONT_BY_TAG))(family, tag, size, a, b);
}

/* after setup_chat: the chat's Buffer gets the bold and grey slots and the markup */
__attribute__((used, thiscall)) void c_lc_setup_chat(char *sw)
{
    ((fn_v)VA(VA_SETUP_CHAT))(sw);
    g_list = NULL;
    if (!g_ready || !sw || !g_font || !g_font_bold)
        return;
    char *panel = sw + SW_PLAYERS;
    void **vt = *(void ***)panel;
    char *strs = *(char **)(*(char **)VA(VA_INT_STRS) + 0x10);
    char *box = (char *)((find_box_t)vt[VT_FIND_STRINGBOX / 4])(panel, strs + INT_CHAT_RECEIVE, NULL);
    if (!box)
        return;
    char *buf = box + WIN_BUFFER;
    if (*(void **)(buf + BUF_FONTS) != g_font) /* the game took another font (another code page) */
        return;
    *(void **)(buf + BUF_FONTS + 4) = g_font_bold;
    *(void **)(buf + BUF_FONTS + 8) = g_font;
    set_color(buf + BUF_COLORS, 236, 236, 236);
    set_color(buf + BUF_COLORS + 12, 250, 204, 96);
    set_color(buf + BUF_COLORS + 24, 140, 140, 140);
    buf[BUF_MULTI_FONT] = 1;
    g_list = *(void **)(box + BOX_LIST);
}

/* ---- the lines ------------------------------------------------------------------------------ */

__attribute__((used, thiscall)) void *c_lc_get_name(void *player, void *out)
{
    void *r = ((get_name_t)VA(VA_GET_NAME))(player, out);
    int n = str_len(r);
    const wchar_t *w = str_text(r);
    g_name_len = 0;
    if (w && n < (int)(sizeof g_name / sizeof g_name[0])) {
        memcpy(g_name, w, (size_t)n * sizeof(wchar_t));
        g_name_len = n;
    }
    return r;
}

typedef struct {
    wchar_t t[TEXT_MAX];
    int n;
} out_t;

static void put(out_t *o, wchar_t c)
{
    if (o->n < TEXT_MAX - 1)
        o->t[o->n++] = c;
}

/* text as plain characters: brackets doubled */
static void put_plain(out_t *o, const wchar_t *w, int n)
{
    for (int i = 0; i < n; i++) {
        wchar_t c = w[i];
        if (c == L'{' || c == L'}' || c == L'[' || c == L']')
            put(o, c);
        put(o, c);
    }
}

static int is_space(wchar_t c)
{
    return c == L' ' || c == L'\t';
}

static void player_line(out_t *o, const wchar_t *name, int nn, const wchar_t *msg, int mn)
{
    while (nn > 0 && (is_space(name[nn - 1]) || name[nn - 1] == L':'))
        nn--;
    while (mn > 0 && is_space(*msg))
        msg++, mn--;
    put(o, L'{');
    put_plain(o, name, nn);
    put(o, L':');
    put(o, L'}');
    put(o, L' ');
    put_plain(o, msg, mn);
}

__attribute__((used, thiscall)) int c_lc_add(void *list, const void *text, const void *data, int a, int b, int c)
{
    list_add_t orig = (list_add_t)VA(VA_LIST_ADD);
    int name_len = g_name_len;
    g_name_len = 0;
    if (!g_ready || !list || list != g_list)
        return orig(list, text, data, a, b, c);
    int n = str_len(text), dn = str_len(data);
    const wchar_t *w = str_text(text), *d = str_text(data);
    static out_t o;
    o.n = 0;
    int k = n; /* LAN: "Name: text", "Name (description): text"; k = the ": " after the name */
    if (w && name_len > 0 && n > name_len && !memcmp(w, g_name, (size_t)name_len * sizeof(wchar_t))) {
        k = name_len;
        while (k + 1 < n && !(w[k] == L':' && w[k + 1] == L' '))
            k++;
    }
    if (d && dn > 0) { /* online: the sender comes apart */
        player_line(&o, d, dn, w ? w : L"", w ? n : 0);
    } else if (w && k + 1 < n) {
        player_line(&o, w, k, w + k + 2, n - k - 2);
    } else if (w && n > 0) { /* a notice */
        const wchar_t *s = w;
        int sn = n;
        if (sn >= 4 && s[0] == L'[' && s[1] == L'[' && s[sn - 1] == L']' && s[sn - 2] == L']')
            s += 2, sn -= 4;
        put(&o, L'[');
        put_plain(&o, s, sn);
        put(&o, L']');
    } else {
        return orig(list, text, data, a, b, c);
    }
    o.t[o.n] = 0;
    unsigned char s[0x14] __attribute__((aligned(4))) = { 0 };
    ((str_copy_t)VA(VA_STR_COPY))(s, o.t, 0);
    int r = orig(list, s, (void *)VA(VA_EMPTY_STRING), a, b, c);
    ((fn_v)VA(VA_STRING_CLOSE))(s);
    return r;
}

/* ---- install -------------------------------------------------------------------------------- */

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

void lobbychat_install(void)
{
    if (!g_on)
        return;
    if (!call_to(SITE_SETUP_CHAT, VA_SETUP_CHAT) || !call_to(SITE_FONT_RECV, VA_FONT_BY_TAG) ||
        !call_to(SITE_FONT_SEND, VA_FONT_BY_TAG) || !call_to(SITE_GET_NAME, VA_GET_NAME) ||
        !call_to(SITE_LIST_ADD, VA_LIST_ADD)) {
        logf_("lobby chat: signature mismatch, the setup chat left as it is");
        return;
    }
    set_call(SITE_FONT_RECV, (void *)c_lc_font);
    set_call(SITE_FONT_SEND, (void *)c_lc_font);
    set_call(SITE_GET_NAME, (void *)c_lc_get_name);
    set_call(SITE_LIST_ADD, (void *)c_lc_add);
    set_call(SITE_SETUP_CHAT, (void *)c_lc_setup_chat);
    g_ready = 1;
    logf_("lobby chat: on (font %d)", g_font_size);
}
