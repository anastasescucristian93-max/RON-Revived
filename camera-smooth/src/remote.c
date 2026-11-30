/*
 * Remote control for development ([debug] remote_control=1): drive the game while it runs in a
 * window behind other windows, without the real mouse or the focus (the user, 2026-11-30: tests
 * took the whole screen).
 *
 * A file %TEMP%\RON Revived\remote.txt holds commands, one a line; the game runs them on its next
 * frame, deletes the file and writes remote_done.txt (the command file's first line, "id N", so a
 * script knows its commands ran):
 *   shot <path.bmp>        the frame as it is about to be shown, interface included
 *   camera <x> <y>         the camera to that tile
 *   move <x> <y>           the mouse moves there (no button)
 *   click <x> <y>          left click, game coordinates (rclick: right; dbl: double click)
 *   key <vk>               a key press (a Windows virtual-key code)
 *   wheel <x> <y> <delta>  the mouse wheel (120 a notch, negative zooms out)
 *   clusterdemo            the Cluster Missile's effects at the camera's point (cluster.c)
 *   playbutton             presses play_button.c's PLAY on the loading screen (it reads the mouse
 *                          itself, only while the game is in front)
 * Clicks and keys are window messages to the game's own window; while one is being delivered the
 * game's GetCursorPos / GetAsyncKeyState / GetKeyState answer with the injected position and
 * button, as the game reads the mouse that way too.
 *
 * The commands run at the end of every drawn frame (d3dgl's D3D11GLSys vtable +0x120), the picture
 * is d3dgl's screen target. Development only, off by default.
 */
#define COBJMACROS
#include "ron.h"
#include <d3d11.h>
#include <stdio.h>
#include <string.h>

#define VA_GRAPHSYS          0x00E335A0u /* GraphSys *: d3dgl's D3D11GLSys */
#define SYS_SCREEN_RT        0xCF4       /* D3D11GLBuffer of the screen target: +0x30 its RTV */
#define D3DGL_TIMESTAMP      0x667485A4u
#define D3DGL_PREF_BASE      0x10000000u
#define D3DGL_SLOT_FRAME_END 0x100E51A4u /* D3D11GLSys vtable (0x100E5084) +0x120 */
#define D3DGL_FRAME_END      0x10021360u /* its value: ends the frame (int, no arguments), calls GraphicCard::frame_ended */

#define D3DGL_SET_ACTIVE     0x10012679u /* the WM_ACTIVATE handler (0x10012650): xor eax,eax / test edi,edi /
                                           setne al, then [0x100FB36C] = eax; 0 skips drawing (GraphSys
                                           vtable +0x48) and suspends the card (vtable +0x20) */

typedef int(__attribute__((thiscall)) *frame_end_t)(void *self);
static HWND g_hwnd;
typedef BOOL(WINAPI *clip_t)(const RECT *);
static clip_t g_real_clip;
static int g_clipped;

/* d3dgl clips the cursor to the window on a left press (0x10012810) and frees it only when the
   window is deactivated, which no longer happens here: clipping only while the game is in front,
   so an injected click never traps the real mouse */
static BOOL WINAPI my_clip(const RECT *r)
{
    if (r && g_hwnd && GetForegroundWindow() != g_hwnd)
        r = NULL;
    g_clipped = r != NULL;
    return g_real_clip(r);
}
static frame_end_t g_real_frame_end;

static int g_on;
static char g_cmd[MAX_PATH], g_done[MAX_PATH];

/* the injected mouse while a message is delivered */
static volatile int g_fake, g_fx, g_fy, g_fbtn;
typedef BOOL(WINAPI *cursor_t)(POINT *);
typedef SHORT(WINAPI *keystate_t)(int);
static cursor_t g_real_cursor;
static keystate_t g_real_async, g_real_keystate;

void remote_load_config(const char *ini_path)
{
    g_on = GetPrivateProfileIntA("debug", "remote_control", 0, ini_path);
    char dir[MAX_PATH];
    GetTempPathA(sizeof dir, dir);
    strncat(dir, "RON Revived\\", sizeof dir - strlen(dir) - 1);
    CreateDirectoryA(dir, NULL);
    snprintf(g_cmd, sizeof g_cmd, "%sremote.txt", dir);
    snprintf(g_done, sizeof g_done, "%sremote_done.txt", dir);
}

/* While the game is not in front, the real mouse is somewhere else: the game sees the last
   injected position (the window's middle before any), so it never scrolls at an edge by itself. */
static int g_have_pos;
static BOOL WINAPI my_cursor(POINT *p)
{
    if (g_hwnd && p && (g_fake || GetForegroundWindow() != g_hwnd)) {
        if (g_fake || g_have_pos)
            p->x = g_fx, p->y = g_fy;
        else {
            RECT r;
            GetClientRect(g_hwnd, &r);
            p->x = r.right / 2, p->y = r.bottom / 2;
        }
        if (g_fake)
            g_have_pos = 1;
        ClientToScreen(g_hwnd, p);
        return TRUE;
    }
    return g_real_cursor(p);
}

static SHORT pressed(int vk)
{
    if (!g_fake)
        return 0;
    if ((vk == VK_LBUTTON && g_fbtn == 1) || (vk == VK_RBUTTON && g_fbtn == 2))
        return (SHORT)0x8000;
    return -1;
}
static SHORT WINAPI my_async(int vk)
{
    SHORT s = pressed(vk);
    return s != -1 && g_fake ? s : g_real_async(vk);
}
static SHORT WINAPI my_keystate(int vk)
{
    SHORT s = pressed(vk);
    return s != -1 && g_fake ? s : g_real_keystate(vk);
}

/* ---- the picture -------------------------------------------------------------------------- */

/* the frame from d3dgl's screen target (D3D11GLSys +0xCF4, its render target view at +0x30),
   complete with the interface at the end of the frame */
static int save_bmp(const char *path)
{
    ID3D11Texture2D *tex = NULL, *stage = NULL;
    ID3D11Device *dev = NULL;
    ID3D11DeviceContext *dc = NULL;
    int ok = 0;
    char *sys = *(char **)VA(VA_GRAPHSYS);
    ID3D11RenderTargetView *rtv = sys ? *(ID3D11RenderTargetView **)(sys + SYS_SCREEN_RT + 0x30) : NULL;
    if (!rtv)
        return 0;
    ID3D11RenderTargetView_GetResource(rtv, (ID3D11Resource **)&tex);
    if (!tex)
        return 0;
    ID3D11Texture2D_GetDevice(tex, &dev);
    if (dev)
        ID3D11Device_GetImmediateContext(dev, &dc);
    D3D11_TEXTURE2D_DESC d;
    ID3D11Texture2D_GetDesc(tex, &d);
    UINT w = d.Width, h = d.Height, fmt = d.Format;
    d.MipLevels = d.ArraySize = 1;
    d.SampleDesc.Count = 1, d.SampleDesc.Quality = 0;
    d.Usage = D3D11_USAGE_STAGING, d.BindFlags = 0, d.CPUAccessFlags = D3D11_CPU_ACCESS_READ, d.MiscFlags = 0;
    if (dc && SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &d, NULL, &stage)) && stage) {
        ID3D11DeviceContext_CopyResource(dc, (ID3D11Resource *)stage, (ID3D11Resource *)tex);
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ID3D11DeviceContext_Map(dc, (ID3D11Resource *)stage, 0, D3D11_MAP_READ, 0, &m))) {
            FILE *f = fopen(path, "wb");
            if (f) {
                UINT row = (w * 3 + 3) & ~3u;
                unsigned char hd[54] = { 'B', 'M' };
                *(UINT *)(hd + 2) = 54 + row * h, *(UINT *)(hd + 10) = 54, *(UINT *)(hd + 14) = 40;
                *(INT32 *)(hd + 18) = (INT32)w, *(INT32 *)(hd + 22) = (INT32)h;
                *(unsigned short *)(hd + 26) = 1, *(unsigned short *)(hd + 28) = 24;
                *(UINT *)(hd + 34) = row * h;
                fwrite(hd, 1, 54, f);
                unsigned char *line = calloc(row, 1);
                for (UINT y = h; y-- > 0;) {
                    const unsigned char *p = (const unsigned char *)m.pData + (size_t)y * m.RowPitch;
                    for (UINT x = 0; x < w; x++, p += 4) {
                        unsigned r, g, b;
                        if (fmt == 24) {
                            UINT v = *(const UINT *)p;
                            r = (v & 1023) >> 2, g = ((v >> 10) & 1023) >> 2, b = ((v >> 20) & 1023) >> 2;
                        } else if (fmt == 87 || fmt == 91)
                            b = p[0], g = p[1], r = p[2];
                        else
                            r = p[0], g = p[1], b = p[2];
                        line[x * 3] = (unsigned char)b, line[x * 3 + 1] = (unsigned char)g, line[x * 3 + 2] = (unsigned char)r;
                    }
                    fwrite(line, 1, row, f);
                }
                free(line);
                ok = fclose(f) == 0;
            }
            ID3D11DeviceContext_Unmap(dc, (ID3D11Resource *)stage, 0);
        }
        ID3D11Texture2D_Release(stage);
    }
    if (dc)
        ID3D11DeviceContext_Release(dc);
    if (dev)
        ID3D11Device_Release(dev);
    ID3D11Texture2D_Release(tex);
    logf_("remote: shot %ux%u format %u %s -> %s", w, h, fmt, ok ? "saved" : "FAILED", path);
    return ok;
}

/* ---- the commands ------------------------------------------------------------------------- */

static void deliver(UINT msg, WPARAM wp, int x, int y, int btn)
{
    g_fake = 1, g_fx = x, g_fy = y, g_fbtn = btn;
    SendMessageA(g_hwnd, msg, wp, MAKELPARAM(x, y));
    g_fake = 0;
}

static void click(int x, int y, int right, int twice)
{
    deliver(WM_MOUSEMOVE, 0, x, y, 0);
    for (int k = 0; k < (twice ? 2 : 1); k++) {
        if (right) {
            deliver(WM_RBUTTONDOWN, MK_RBUTTON, x, y, 2);
            deliver(WM_RBUTTONUP, 0, x, y, 0);
        } else {
            deliver(k ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN, MK_LBUTTON, x, y, 1);
            deliver(WM_LBUTTONUP, 0, x, y, 0);
        }
    }
}

static volatile int g_play;

int remote_play_pressed(void)
{
    if (!g_play)
        return 0;
    g_play = 0;
    return 1;
}

static void mark_done(const char *id)
{
    FILE *d = fopen(g_done, "w");
    if (d) {
        fprintf(d, "%s\n", id);
        fclose(d);
    }
}

/* The file is read whole and deleted first: a click can open a modal window (Load, Save ...),
   whose own loop draws frames and comes back here before the click returns. So the commands
   after it are a new file, and the file is marked done before its first input is delivered (a
   file of shots only is marked when they are saved). */
static void run_commands(void)
{
    static DWORD next;
    DWORD now = GetTickCount();
    if ((int)(now - next) < 0)
        return;
    next = now + 100;
    FILE *f = fopen(g_cmd, "r");
    if (!f)
        return;
    static char text[4096];
    size_t len = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    if (!DeleteFileA(g_cmd))
        return; /* still being written: next time */
    text[len] = 0;
    char id[64] = "", lines[32][256];
    int n = 0, inputs = 0;
    for (char *t = strtok(text, "\r\n"); t && n < 32; t = strtok(NULL, "\r\n")) {
        if (!n && !id[0] && !strncmp(t, "id ", 3)) {
            snprintf(id, sizeof id, "%s", t);
            continue;
        }
        snprintf(lines[n], sizeof lines[n], "%s", t);
        inputs += strncmp(lines[n], "shot ", 5) != 0;
        n++;
    }
    int marked = 0;
    for (int i = 0; i < n; i++) {
        const char *line = lines[i];
        int x, y, v;
        char path[MAX_PATH];
        if (sscanf(line, "shot %259[^\n]", path) == 1) {
            save_bmp(path);
            continue;
        }
        if (!marked) {
            marked = 1;
            mark_done(id);
        }
        if (!strcmp(line, "playbutton"))
            g_play = 1;
        else if (!strncmp(line, "clusterdemo", 11)) {
            int tx = -1, ty = -1;
            sscanf(line + 11, "%d %d", &tx, &ty);
            cluster_demo(tx, ty);
        }
        else if (sscanf(line, "camera %d %d", &x, &y) == 2)
            camera_set_loc((float)(x * 192 + 96), (float)(y * 192 + 96));
        else if (sscanf(line, "move %d %d", &x, &y) == 2)
            deliver(WM_MOUSEMOVE, 0, x, y, 0);
        else if (sscanf(line, "click %d %d", &x, &y) == 2)
            click(x, y, 0, 0);
        else if (sscanf(line, "rclick %d %d", &x, &y) == 2)
            click(x, y, 1, 0);
        else if (sscanf(line, "dbl %d %d", &x, &y) == 2)
            click(x, y, 0, 1);
        else if (sscanf(line, "key %d", &v) == 1) {
            SendMessageA(g_hwnd, WM_KEYDOWN, (WPARAM)v, 1);
            SendMessageA(g_hwnd, WM_KEYUP, (WPARAM)v, 0xC0000001);
        } else if (sscanf(line, "wheel %d %d %d", &x, &y, &v) == 3) {
            POINT p = { x, y };
            ClientToScreen(g_hwnd, &p);
            g_fake = 1, g_fx = x, g_fy = y, g_fbtn = 0;
            SendMessageA(g_hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, (short)v), MAKELPARAM(p.x, p.y));
            g_fake = 0;
        }
    }
    if (!marked)
        mark_done(id);
    (void)inputs;
}

static BOOL CALLBACK find_game(HWND h, LPARAM l)
{
    (void)l;
    DWORD pid = 0;
    char cls[32] = "";
    GetWindowThreadProcessId(h, &pid);
    GetClassNameA(h, cls, sizeof cls);
    if (pid == GetCurrentProcessId() && !strcmp(cls, "BigHugeClass")) {
        g_hwnd = h;
        return FALSE;
    }
    return TRUE;
}

/* D3D11GLSys vtable +0x120 (0x10021360): the end of every drawn frame, on the drawing thread */
static int __attribute__((thiscall)) my_frame_end(void *self)
{
    if (!g_hwnd)
        EnumWindows(find_game, 0);
    if (g_clipped && g_hwnd && GetForegroundWindow() != g_hwnd) {
        g_clipped = 0;
        g_real_clip(NULL);
    }
    if (g_hwnd)
        run_commands();
    return g_real_frame_end(self);
}

/* ---- setting up ---------------------------------------------------------------------------- */

/* Replaces the import `func` of `module`; returns the original, or NULL if not imported. */
static void *patch_import(HMODULE module, const char *func, void *repl)
{
    unsigned char *base = (unsigned char *)module;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return NULL;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *addrs = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))
                continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (strcmp((const char *)ibn->Name, func) != 0)
                continue;
            void *orig = (void *)addrs->u1.Function;
            DWORD old;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            addrs->u1.Function = (UINT_PTR)repl;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
            return orig;
        }
    }
    return NULL;
}

static DWORD WINAPI setup(void *arg)
{
    (void)arg;
    unsigned char *dll = NULL;
    for (int i = 0; i < 600 && !dll; i++, Sleep(100))
        dll = (unsigned char *)GetModuleHandleA("d3dgl.dll");
    if (!dll) {
        logf_("remote: no d3dgl.dll, remote control off");
        return 0;
    }
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(dll + ((IMAGE_DOS_HEADER *)dll)->e_lfanew);
    UINT_PTR delta = (UINT_PTR)dll - D3DGL_PREF_BASE;
    void **slot = (void **)(D3DGL_SLOT_FRAME_END + delta);
    if (nt->FileHeader.TimeDateStamp != D3DGL_TIMESTAMP || (UINT_PTR)*slot != D3DGL_FRAME_END + delta) {
        logf_("remote: unknown d3dgl.dll, remote control off");
        return 0;
    }
    DWORD old;
    /* the game stays "active" when another window is in front */
    unsigned char *act = (unsigned char *)(D3DGL_SET_ACTIVE + delta);
    static const unsigned char k_act_old[7] = { 0x33, 0xC0, 0x85, 0xFF, 0x0F, 0x95, 0xC0 };
    static const unsigned char k_act_new[7] = { 0xB8, 0x01, 0x00, 0x00, 0x00, 0x90, 0x90 }; /* mov eax, 1 */
    if (memcmp(act, k_act_old, 7) || !VirtualProtect(act, 7, PAGE_EXECUTE_READWRITE, &old)) {
        logf_("remote: unknown d3dgl activation code, remote control off");
        return 0;
    }
    memcpy(act, k_act_new, 7);
    VirtualProtect(act, 7, old, &old);
    FlushInstructionCache(GetCurrentProcess(), act, 7);
    g_real_clip = (clip_t)patch_import((HMODULE)dll, "ClipCursor", (void *)my_clip);
    if (!g_real_clip)
        g_real_clip = ClipCursor;
    if (VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) {
        g_real_frame_end = (frame_end_t)*slot;
        *slot = (void *)my_frame_end;
        VirtualProtect(slot, sizeof *slot, old, &old);
    }
    g_real_cursor = (cursor_t)patch_import(GetModuleHandleA(NULL), "GetCursorPos", (void *)my_cursor);
    g_real_async = (keystate_t)patch_import(GetModuleHandleA(NULL), "GetAsyncKeyState", (void *)my_async);
    g_real_keystate = (keystate_t)patch_import(GetModuleHandleA(NULL), "GetKeyState", (void *)my_keystate);
    if (!g_real_cursor)
        g_real_cursor = GetCursorPos;
    if (!g_real_async)
        g_real_async = GetAsyncKeyState;
    if (!g_real_keystate)
        g_real_keystate = GetKeyState;
    /* started behind another window: the game took itself for inactive before the patch */
    for (int i = 0; i < 600 && !g_hwnd; i++, Sleep(100))
        EnumWindows(find_game, 0);
    if (g_hwnd)
        PostMessageA(g_hwnd, WM_ACTIVATE, WA_ACTIVE, 0);
    logf_("remote: on, commands from %s, window %p", g_cmd, (void *)g_hwnd);
    return 0;
}

void remote_install(void)
{
    if (!g_on)
        return;
    HANDLE t = CreateThread(NULL, 0, setup, NULL, 0, NULL);
    if (t)
        CloseHandle(t);
}
