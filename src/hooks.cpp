// Engine side: resolution list, logical (interface) size, cursor, options slider. For DSLOA.exe 1.50 and DungeonSiege.exe 1.11.
#include "common.h"
bool g_hooked;
const Mode g_modes[] = {
    { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1152, 864 }, { 1280, 720 }, { 1280, 800 }, { 1280, 960 }, { 1280, 1024 }, { 1366, 768 }, { 1400, 1050 }, { 1440, 900 }, { 1440, 1080 },
    { 1600, 900 }, { 1600, 1200 }, { 1680, 1050 }, { 1856, 1392 }, { 1920, 1080 }, { 1920, 1200 }, { 1920, 1440 }, { 2048, 1536 }, { 2560, 1080 }, { 2560, 1440 }, { 2560, 1600 }, { 2560, 1920 },
    { 2880, 2160 }, { 3440, 1440 }, { 3200, 1800 }, { 3840, 1600 }, { 3840, 2160 } };
const int g_nmodes = sizeof g_modes / sizeof *g_modes;

#define FC __fastcall
typedef unsigned char u8;
// Every address below is the one in DSLOA.exe 1.50. The same code sits elsewhere in the other builds, this table translates:
// Legends of Aranna 1.50 | Dungeon Siege 1.11 retail (2003) | Dungeon Siege 1.11 Steam and GOG (the same version, but compiled again in 2011)
static int build;
static const uint32_t addr[][3] = {
    { 0x402fd9, 0x402437, 0x402cb6 }, { 0x404150, 0x403b00, 0x403b80 }, { 0x412930, 0x412354, 0x4123f4 }, { 0x414109, 0x413b1a, 0x413be9 },
    { 0x414b2a, 0x41453b, 0x414642 }, { 0x4168c0, 0x416343, 0x41649f }, { 0x419d43, 0x4197e0, 0x419a6d }, { 0x419e80, 0x41991d, 0x419baa }, { 0x41a6a5, 0x41a197, 0x41a3f4 },
    { 0x42ca89, 0x42c726, 0x42d20a }, { 0x475c7a, 0x475698, 0x478637 }, { 0x47b491, 0x47b101, 0x47df6c }, { 0x47b528, 0x47f528, 0x47e022 },
    { 0x4b371b, 0x4b0639, 0x4b49b7 }, { 0x4b3c8c, 0x4b0baa, 0x4b4f58 }, { 0x4b6a65, 0x4b3810, 0x4b7fc6 }, { 0x4b7a3d, 0x4b462b, 0x4b8f1b },
    { 0x4c64c5, 0x4c2ed4, 0x4c79f5 }, { 0x52245e, 0x51a76d, 0x52091e }, { 0x548ebd, 0x537c04, 0x53e6ba }, { 0x65d0fd, 0x644638, 0x65139d },
    { 0x65d101, 0x64463c, 0x6513a1 }, { 0x65d17b, 0x6446b6, 0x65141b }, { 0x65d207, 0x644742, 0x6514a7 }, { 0x6629ba, 0x649fdd, 0x656e02 },
    { 0x663289, 0x64a8ac, 0x6576ea }, { 0x6633ae, 0x64a9d1, 0x65780f }, { 0x66d42b, 0x654b07, 0x66192a }, { 0x66e451, 0x655ba4, 0x662a18 },
    { 0x6ea5a4, 0x6d0f98, 0x6e06d3 }, { 0x6f19f1, 0x6d83d4, 0x6e7de0 }, { 0x700220, 0x6e69c4, 0x6f6a71 }, { 0x702919, 0x6e907b, 0x6f9203 },
    { 0x70294c, 0x6e90ae, 0x6f923a }, { 0x7029b5, 0x6e9117, 0x6f92a7 }, { 0x711de8, 0x6f791d, 0x707f14 }, { 0x7293dc, 0x70f410, 0x720418 },
    { 0x7293e4, 0x70f418, 0x720420 }, { 0x76bf80, 0x74fee0, 0x760eb0 }, { 0x76bf88, 0x74fee8, 0x760eb8 }, { 0x7293cc, 0x70f400, 0x720408 }, { 0x76bf90, 0x74fef8, 0x760ec8 }, { 0x7a9e04, 0x78c55c, 0x79d3c4 },
    { 0x7a9e54, 0x78c5ac, 0x79d414 }, { 0x7acf44, 0x78f6ac, 0x7a05c0 }, { 0x7acf4c, 0x78f6b4, 0x7a05c8 }, { 0x7acf80, 0x78f6e8, 0x7a05fc },
    { 0x7acfc8, 0x78f730, 0x7a0644 }, { 0x7acfe4, 0x78f748, 0x7a065c },
};
static uint32_t XA(uint32_t a) { for (auto &p : addr) if (p[0] == a) return p[build]; return a; }
static u8 *P(uint32_t a) { return (u8 *)a; }
static u8 *X(uint32_t a) { return P(XA(a)); }
#define D32(a) (*(int *)(a))

static void Patch(uint32_t a, const void *d, int n) { DWORD o; VirtualProtect(P(a), n, PAGE_EXECUTE_READWRITE, &o); memcpy(P(a), d, n); VirtualProtect(P(a), n, o, &o); FlushInstructionCache(GetCurrentProcess(), P(a), n); }
static void *Hook(uint32_t a, void *fn, int len) { // len = whole instructions, at least 5 bytes
    if (*(uint32_t *)P(a) == 0x81ec8b55) len = 9; // push ebp / mov ebp,esp / sub esp,imm32
    u8 *t = (u8 *)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); memcpy(t, P(a), len); t[len] = 0xe9; D32(t + len + 1) = (int)(a + len) - (int)(t + len + 5);
    u8 j[16]; memset(j, 0x90, sizeof j); j[0] = 0xe9; D32(j + 1) = (int)fn - (int)(a + 5); Patch(a, j, len); return t;
}
static void *Iat(uint32_t a, void *fn) { void *o = *(void **)P(a); Patch(a, &fn, 4); return o; }

// engine functions
static void *Cfg() { u8 *c = *(u8 **)X(0x7a9e54); return c ? c + 4 : 0; }
static bool CfgGet(const char *n, int *v) { void *c = Cfg(); if (!c) return false; return (((u8(FC *)(void *, int, const char *, int *))X(0x41a6a5))(c, 0, n, v)) != 0; }
static void CfgSet(const char *n, int v) { void *c = Cfg(); if (c) ((u8(FC *)(void *, int, const char *, int *, int))X(0x419d43))(c, 0, n, &v, 0); }
static u8 *FindWin(const char *n, const char *itf) { void *s = *(void **)X(0x7acfe4); return s ? ((u8 * (FC *)(void *, int, const char *, const char *))X(0x6ea5a4))(s, 0, n, itf) : 0; }
static const char *WIDTH, *HEIGHT;

static void ReadWanted() {
    int w = 0, h = 0; if (!CfgGet(WIDTH, &w) || !CfgGet(HEIGHT, &h) || w < 640 || h < 480 || w > 8192 || h > 8192) { GetDesktopSize(w, h); if (*(void **)X(0x7a9e54)) { CfgSet(WIDTH, w); CfgSet(HEIGHT, h); } Log("no resolution chosen yet, using the desktop: %dx%d", w, h); }
    g_wantW = w; g_wantH = h;
}
static float MaxScale(int w, int h) { return std::max(1.0f, std::min(w / 640.0f, h / 480.0f)); }
static float AutoScale(int w, int h) { return std::max(1.0f, std::min(floorf(std::min(h / 768.0f, w / 1024.0f) * 20.0f + .5f) / 20.0f, MaxScale(w, h))); } // looks like 1024x768
static float ScaleFor(int w, int h) {
    float s = cfg.uiScale > 0 ? cfg.uiScale / 100.0f : AutoScale(w, h);
    return std::max(1.0f, std::min(s, MaxScale(w, h)));
}
static void Logical(int w, int h, int *o) { float s = ScaleFor(w, h); o[0] = std::max(640, (int)Rnd(w / s)); o[1] = std::max(480, (int)Rnd(h / s)); if (s <= 1.0f) { o[0] = w; o[1] = h; } }

// AppModule::SetGameSize(size) - {0,0} means "the size from the options"
static void(FC *oSetSize)(u8 *, int, int *);
static int lastPW, lastPH;
static void FC hSetSize(u8 *app, int e, int *sz) {
    if (!app[0x74]) { oSetSize(app, e, sz); return; }
    int s[2] = { sz[0], sz[1] }; ReadWanted();
    if (!s[0] && !s[1]) Logical(g_wantW, g_wantH, s);
    bool same = D32(app + 0xc8) - D32(app + 0xc0) == s[0] && D32(app + 0xcc) - D32(app + 0xc4) == s[1];
    Log("set size %dx%d -> %dx%d (render %dx%d)", sz[0], sz[1], s[0], s[1], g_wantW, g_wantH);
    if (same && (lastPW != g_wantW || lastPH != g_wantH)) { dx7::IDirectDraw7 *dd; if (CreateDDraw7((void **)&dd) == 0) { dd->SetDisplayMode(s[0], s[1], 32, 0, 0); dd->Release(); } }
    lastPW = g_wantW; lastPH = g_wantH; oSetSize(app, e, s);
}
// AppModule::CreateMainWindow - menus are built for 800x600
static u8(FC *oCreateWnd)(u8 *, int); static u8 *g_app; enum { FULLSCREEN = 0x74 };
static u8 FC hCreateWnd(u8 *app, int e) {
    ReadWanted(); g_app = app; bool set = false; void *c = Cfg(); u8 b = 1, fs = 1; if (c && ((u8(FC *)(void *, int, const char *, u8 *))X(0x419e80))(c, 0, (const char *)X(0x76bf90), &b)) fs = b; if (build == 2 && *P(0x41653d) == 0x90) fs = 1; // the GOG version does not read this setting
    if (!fs) { cfg.mode = WINDOWED; Log("fullscreen=false: windowed"); }
    if (!D32(app + 0x38) && !D32(app + 0x3c) && !D32(app + 0x40) && !D32(app + 0x44)) { D32(app + 0x40) = 800; D32(app + 0x44) = 600; set = true; }
    // The engine always believes it is full screen, the window of every display mode is arranged by the renderer. 0x10a = do not read "fullscreen", bit 4 = the value to use instead
    u8 keep = app[0x10a]; app[0x10a] = 1; D32(app + 0x48) |= 0x10;
    lastPW = g_wantW; lastPH = g_wantH; u8 r = oCreateWnd(app, e); app[0x10a] = keep; if (set) { D32(app + 0x40) = 0; D32(app + 0x44) = 0; } return r;
}
// The engine's own window procedure for a full screen window minimizes on Alt+Tab, forces its size and has no title bar. Correct that for the other modes.
static WNDPROC engineProc;
int g_focusMsg;
int EngineActive() { return g_app ? D32(g_app + 0x78) : -1; }
static LRESULT CALLBACK hWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    g_beat++;
    struct Focus { bool on; Focus(bool b) : on(b) { g_focusMsg += on; } ~Focus() { g_focusMsg -= on; } } focus(m == WM_ACTIVATEAPP || m == WM_ACTIVATE || m == WM_SIZE || m == WM_SETFOCUS || m == WM_KILLFOCUS);
    int mode = DisplayMode(); bool win = mode == WINDOWED; if (!g_app) return CallWindowProcA(engineProc, h, m, w, l);
    if (g_reset && (m == WM_ACTIVATEAPP || m == WM_ACTIVATE || m == WM_SIZE || m == WM_SETFOCUS || m == WM_KILLFOCUS)) { // the engine saves the game, pauses, waits for other threads... not in the middle of rebuilding the device
        if (m == WM_ACTIVATEAPP) PostMessageA(h, m, w, l); return DefWindowProcA(h, m, w, l);
    }
    if (m == WM_ACTIVATEAPP && mode == EXCLUSIVE) Log(w ? "focus: back in the game" : "focus: another program");
    if (m == WM_ACTIVATEAPP && OwnExclusive()) {
        if (w) { if (IsIconic(h)) ShowWindow(h, SW_RESTORE); RequestLayout(); } else { SwitchMonitor(false); ShowWindow(h, SW_SHOWMINNOACTIVE); }
    }
    if (m == WM_DESTROY) SwitchMonitor(false);
    switch (m) {
    case WM_GETMINMAXINFO: { LRESULT r = DefWindowProcA(h, m, w, l); ((MINMAXINFO *)l)->ptMaxTrackSize = { 16384, 16384 }; return r; }
    case WM_NCHITTEST: case WM_MOVING: case WM_SIZING: if (win) return DefWindowProcA(h, m, w, l); break;
    case WM_SYSCOMMAND: if (win && (w & 0xfff0) == SC_KEYMENU) return 0; break; // Alt is a key of the game, not the window menu
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: if (win) SetCapture(h); break; // a button released outside must not stay pressed
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: if (win && !(w & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON))) ReleaseCapture(); break;
    case WM_ACTIVATE: case WM_ACTIVATEAPP: if ((mode != EXCLUSIVE || OwnExclusive()) && (win || m == WM_ACTIVATEAPP)) { u8 f = g_app[FULLSCREEN]; g_app[FULLSCREEN] = 0; LRESULT r = CallWindowProcA(engineProc, h, m, w, l); g_app[FULLSCREEN] = f; return r; } break;
    }
    return CallWindowProcA(engineProc, h, m, w, l);
}
void WatchWindow(HWND h) { static HWND done; if (!g_hooked || !h || h == done) return; done = h; engineProc = (WNDPROC)SetWindowLongA(h, GWL_WNDPROC, (LONG)hWndProc); }
// Rapi::GetAvailableModes(vector<Mode>*)
struct Vec { int alloc; int *b, *e, *c; };
static Vec *FC hGetModes(u8 *, int, Vec *v) {
    int n = 0, dw, dh; GetDesktopSize(dw, dh); bool haveDesk = false; for (int i = 0; i < g_nmodes; i++) if (g_modes[i].w == dw && g_modes[i].h == dh) haveDesk = true;
    int cap = g_nmodes + 2; int *p = (int *)((void *(__cdecl *)(int))X(0x404150))(cap * 12);
    auto add = [&](int w, int h) { p[n * 3] = w; p[n * 3 + 1] = h; p[n * 3 + 2] = 32; n++; };
    for (int i = 0; i < g_nmodes; i++) { if (!haveDesk && (g_modes[i].w > dw || (g_modes[i].w == dw && g_modes[i].h > dh))) { add(dw, dh); haveDesk = true; } add(g_modes[i].w, g_modes[i].h); }
    if (!haveDesk) add(dw, dh);
    v->alloc = 0; v->b = p; v->e = p + n * 3; v->c = p + cap * 3; return v;
}
// Rapi::FindClosestMode - any size is fine for us
static void FC hClosest(u8 *r, int, int w, int h, int, int *ow, int *oh, int *ob) {
    *ow = w; *oh = h; *ob = 32; D32(r + 0x6ac) = D32(r + 0x6a8); // no "unsupported mode" warning
    r[0x6d8] = 0; r[0x61f] = 1;                                   // no cursor thread, shadows straight into a render target
}
// Rapi::SelectDetailLevel - the last word on the shadow size (it runs at the very end of the video setup)
static int shadowOrig = 64, shadowBuilt; static int ShadowSize() { if (cfg.shadowTex < 32) return shadowOrig; int s = 32; while (s < cfg.shadowTex && s < 2048) s *= 2; return s; }
static void(FC *oDetail)(u8 *, int);
static void FC hDetail(u8 *r, int e) {
    oDetail(r, e); shadowOrig = D32(r + 0x690);
    D32(r + 0x690) = ShadowSize(); if (!shadowBuilt) shadowBuilt = ShadowSize();
}
// SiegeEngine::Init plots the round "simple" shadow with a fixed number of points: keep that one at its original size
static void(FC *oBlob)(u8 *, int, u8 *);
static void FC hBlob(u8 *eng, int e, u8 *r) { int s = D32(r + 0x690); D32(r + 0x690) = shadowOrig; oBlob(eng, e, r); D32(r + 0x690) = s; }

// software cursor -> textured quad in the final picture
static void(FC *oMouse)(u8 *, int, int); static int *cursorImg; static float fracX, fracY;
static void FC hMouse(u8 *m, int e, int async) {
    if (async & 0xff) return; cursorImg = 0; oMouse(m, e, async);
    if (cursorImg) { g_cursor.valid = true; g_cursor.w = cursorImg[0]; g_cursor.h = cursorImg[1]; g_cursor.pix = (const DWORD *)cursorImg[3]; g_cursor.x = D32(m + 0x114) - D32(m + 0x11c) + fracX; g_cursor.y = D32(m + 0x118) - D32(m + 0x120) + fracY; }
}
static void FC hMouseBlt(u8 *, int, void *, void *, void *, void *) {}
static void __stdcall hMouseDraw(void *, int *, int *img, int *) { cursorImg = img; }

// mouse: the engine works in interface pixels, keep the hand speed the same as at 1:1
static BOOL(WINAPI *oGetPos)(POINT *); static BOOL(WINAPI *oSetPos)(int, int); static POINT realP, virtP; static bool haveP;
static POINT lastP; // windowed: what the engine was told last
static POINT Origin() { POINT o = { 0, 0 }; if (disp.hwnd) ClientToScreen(disp.hwnd, &o); return o; }
static void WindowsCursor() { // hidden in full screen, visible in the title bar and outside the window in windowed mode
    static int n; if (n++ & 31) return; int want = DisplayMode() == WINDOWED ? 0 : -1, c = ShowCursor(want == 0); for (int i = 0; i < 50 && c != want; i++) c = ShowCursor(c < want);
}
static BOOL WINAPI hGetPos(POINT *p) { // positions are kept relative to the window
    g_beat++;
    BOOL r = oGetPos(p); if (!r || !disp.fullscreen || !disp.logW || !disp.winW) return r; WindowsCursor();
    RECT d; DestRect(d); float kx = (float)disp.logW / std::max<LONG>(1, d.right - d.left), ky = (float)disp.logH / std::max<LONG>(1, d.bottom - d.top); POINT o = Origin();
    if (DisplayMode() == WINDOWED) { // the pointer is free: where it really is, except right after the engine placed it (rounding would make it creep)
        POINT q = { p->x - o.x, p->y - o.y }; bool in = q.x >= 0 && q.y >= 0 && q.x < disp.winW && q.y < disp.winH; POINT v = { (int)floorf((q.x - d.left) * kx), (int)floorf((q.y - d.top) * ky) };
        if (haveP) { float x = fracX + (p->x - realP.x) * kx, y = fracY + (p->y - realP.y) * ky; int ix = (int)floorf(x), iy = (int)floorf(y); fracX = x - ix; fracY = y - iy; v.x = virtP.x + ix; v.y = virtP.y + iy; haveP = p->x == realP.x && p->y == realP.y; }
        else fracX = fracY = 0;
        if (!in && GetCapture() != disp.hwnd) { v.x = std::max<LONG>(16, std::min<LONG>(lastP.x, disp.logW - 17)); v.y = std::max<LONG>(16, std::min<LONG>(lastP.y, disp.logH - 17)); } // outside: not at the edge, that would turn the camera
        lastP = v; p->x = v.x + o.x; p->y = v.y + o.y; return r;
    }
    if (!haveP) { realP = *p; virtP.x = p->x - o.x; virtP.y = p->y - o.y; haveP = true; fracX = fracY = 0; return r; }
    float x = fracX + (p->x - realP.x) * kx, y = fracY + (p->y - realP.y) * ky; realP = *p; int ix = (int)floorf(x), iy = (int)floorf(y); fracX = x - ix; fracY = y - iy; virtP.x += ix; virtP.y += iy; p->x = virtP.x + o.x; p->y = virtP.y + o.y; return r;
}
// AppModule: reads the mouse. With the full screen flag it parks the pointer in the middle after every frame, in a window it may leave
static u8(FC *oReadMouse)(u8 *, int, int *, int *, int);
static BOOL WINAPI hSetPos(int x, int y);
static u8 FC hReadMouse(u8 *app, int e, int *x, int *y, int park) {
    static bool was; static POINT saved; if (DisplayMode() != WINDOWED) { was = false; return oReadMouse(app, e, x, y, park); }
    bool turning = (*(WORD *)(app + 0x10c) & 0xf80) != 0; if (turning && !was) saved = lastP; if (!turning && was) hSetPos(saved.x, saved.y); was = turning; // the camera was turned: put the pointer back
    u8 f = app[FULLSCREEN]; app[FULLSCREEN] = 0; u8 r = oReadMouse(app, e, x, y, park); app[FULLSCREEN] = f; return r;
}
// The engine parks the pointer at half of its own screen size and reads how far it moved from there. With a picture larger than the monitor that point
// is on or past the edge, Windows clamps it and the difference looks like a steady push to the left/up. So park the real pointer in the middle of the window.
static BOOL WINAPI hSetPos(int x, int y) {
    int tx = x, ty = y; RECT c;
    if (DisplayMode() == WINDOWED) { RECT d; DestRect(d); POINT o = Origin(); tx = o.x + d.left + Rnd((x + .5f) * (d.right - d.left) / disp.logW - .5f); ty = o.y + d.top + Rnd((y + .5f) * (d.bottom - d.top) / disp.logH - .5f); }
    else if (disp.fullscreen && disp.hwnd && GetClientRect(disp.hwnd, &c) && c.right > 0) { POINT m = { c.right / 2, c.bottom / 2 }; ClientToScreen(disp.hwnd, &m); tx = m.x; ty = m.y; }
    BOOL r = oSetPos(tx, ty); POINT p; if (!oGetPos(&p)) { p.x = tx; p.y = ty; } realP = p; virtP.x = x; virtP.y = y; haveP = true; return r;
}

// WorldState transition; the ones that load a map run entirely inside this call
extern volatile bool g_loading; static void(FC *oState)(u8 *, int, int, int);
static void FC hState(u8 *w, int e, int from, int to) { bool l = to == 7 || to == 8 || to == 12; if (l) g_loading = true; oState(w, e, from, to); if (l) g_loading = false; }
// TattooGame::SaveGame draws its progress window for every object written (thousands), with VSync or a frame limit that took most of a minute
static u8(FC *oSave)(void *, int, int, int, int);
static u8 FC hSave(void *g, int e, int a, int b, int c) { bool old = g_loading; g_loading = true; u8 r = oSave(g, e, a, b, c); g_loading = old; return r; }
// UIDockbar::Update(true, x, y) - only used to restore the bottom bar from a saved game, in pixels of the screen size the game was saved with. The bar docks to
// the nearer edge, so after a change of resolution or interface size it could jump to the top. y = 0 means it really was docked at the top.
static void(FC *oDock)(u8 *, int, int, int, int);
static void FC hDock(u8 *bar, int e, int restore, int x, int y) { if ((restore & 0xff) && y > 100 && disp.logH) y = disp.logH - (D32(bar + 0x6c) - D32(bar + 0x64)); oDock(bar, e, restore, x, y); }

// SiegeCamera::Update - the engine keeps the horizontal field of view, so wide screens lose the top and bottom. Widen it instead.
static void(FC *oCamera)(u8 *, int);
static void FC hCamera(u8 *cam, int e) {
    static float setTo, base; float &f = *(float *)(cam + 0x124); if (f != setTo) base = f; float a = disp.logH ? (float)disp.logW / disp.logH : 1.333f;
    f = cfg.wideFov && a > 1.34f ? 2 * atanf(tanf(base * .5f) * a * .75f) : base; setTo = f; oCamera(cam, e);
}

// Options > Video: interface size slider
static int shownVal = -1, startVal; enum { SMIN = 0x1dc, SMAX = 0x1e0, SVAL = 0x1e8 }; // slider unit = 5 %
static u8 *Slider() { return FindWin("slider_uiscale", "options_video"); }
static void PickedRes(int &w, int &h) { // resolution currently picked in the combo box
    w = g_wantW; h = g_wantH; u8 *c = FindWin("combo_screen_res", 0); if (!c) return; const wchar_t *t = *(const wchar_t **)(c + 0x1a4); int a, b; if (t && swscanf(t, L"%dx%d", &a, &b) == 2 && a >= 640 && b >= 480) { w = a; h = b; }
}
static void SetText(const char *win, const wchar_t *fmt, int v, const char *msg = 0) { // msg = text from the game's own translation table
    u8 *t = FindWin(win, "options_video"); if (!t) return; void *str[2] = { 0, 0 };
    if (msg) ((void *(__cdecl *)(void *, const char *))X(0x42ca89))(str, msg); else ((void *(__cdecl *)(void *, const wchar_t *, ...))X(0x412930))(str, fmt, v);
    ((void(FC *)(void *, int, void *, int))X(0x6f19f1))(t, 0, str, 0); ((void(FC *)(void *, int))X(0x402fd9))(str, 0);
}
// the language of the game itself: the id from its LANGUAGE.DLL, 0 when there is none (then the game is English)
struct Lang { int id; const char *ini; const wchar_t *shadow, *aa, *vsync, *size, *fps, *fpsMenu, *off, *aniso, *mode, *modes[3]; };
static const Lang langs[] = {
    { 0x09, "en", L"Shadow Texture", L"Anti-Aliasing", L"Vertical Sync", L"Interface Size", L"FPS Limit", L"Menu FPS Limit", L"off", L"Aniso", L"Display Mode", { L"Borderless Window", L"Exclusive Full Screen", L"Window" } },
    { 0x15, "pl", L"Tekstura cieni", L"Antyaliasing", L"Synchronizacja pionowa", L"Rozmiar interfejsu", L"Limit FPS", L"Limit FPS w menu", L"brak", L"Anizo", L"Tryb wy\u015bwietlania", { L"Okno bez ramki", L"Pe\u0142ny ekran (wy\u0142\u0105czny)", L"Okno" } },
    { 0x07, "de", L"Schattentextur", L"Kantengl\u00e4ttung", L"Vertikale Synchronisation", L"Interface-Gr\u00f6\u00dfe", L"FPS-Limit", L"FPS-Limit im Men\u00fc", L"aus", L"Aniso", L"Anzeigemodus", { L"Randloses Fenster", L"Exklusives Vollbild", L"Fenster" } },
    { 0x0c, "fr", L"Texture des ombres", L"Anticr\u00e9nelage", L"Synchro verticale", L"Taille de l'interface", L"Limite FPS", L"Limite FPS menus", L"aucune", L"Aniso", L"Mode d'affichage", { L"Fen\u00eatre sans bord", L"Plein \u00e9cran exclusif", L"Fen\u00eatre" } },
    { 0x0a, "es", L"Textura de sombras", L"Antialiasing", L"Sincronizaci\u00f3n vertical", L"Tama\u00f1o de interfaz", L"L\u00edmite de FPS", L"L\u00edmite de FPS (men\u00fa)", L"no", L"Aniso", L"Modo de pantalla", { L"Ventana sin bordes", L"Pantalla completa excl.", L"Ventana" } },
    { 0x10, "it", L"Texture delle ombre", L"Antialiasing", L"Sincronia verticale", L"Dimensione interfaccia", L"Limite FPS", L"Limite FPS nei menu", L"no", L"Aniso", L"Modalit\u00e0 schermo", { L"Finestra senza bordi", L"Schermo intero esclusivo", L"Finestra" } },
    { 0x05, "cs", L"Textura st\u00edn\u016f", L"Vyhlazov\u00e1n\u00ed hran", L"Vertik\u00e1ln\u00ed synchronizace", L"Velikost rozhran\u00ed", L"Limit FPS", L"Limit FPS v menu", L"bez", L"Aniso", L"Zobrazen\u00ed", { L"Okno bez okraj\u016f", L"V\u00fdhradn\u00ed cel\u00e1 obrazovka", L"Okno" } },
    { 0x19, "ru", L"\u0422\u0435\u043a\u0441\u0442\u0443\u0440\u0430 \u0442\u0435\u043d\u0435\u0439", L"\u0421\u0433\u043b\u0430\u0436\u0438\u0432\u0430\u043d\u0438\u0435", L"\u0412\u0435\u0440\u0442. \u0441\u0438\u043d\u0445\u0440\u043e\u043d\u0438\u0437\u0430\u0446\u0438\u044f", L"\u0420\u0430\u0437\u043c\u0435\u0440 \u0438\u043d\u0442\u0435\u0440\u0444\u0435\u0439\u0441\u0430", L"\u041b\u0438\u043c\u0438\u0442 FPS", L"\u041b\u0438\u043c\u0438\u0442 FPS \u0432 \u043c\u0435\u043d\u044e", L"\u043d\u0435\u0442", L"\u0410\u043d\u0438\u0437\u043e", L"\u0420\u0435\u0436\u0438\u043c \u044d\u043a\u0440\u0430\u043d\u0430", { L"\u041e\u043a\u043d\u043e \u0431\u0435\u0437 \u0440\u0430\u043c\u043a\u0438", L"\u042d\u043a\u0441\u043a\u043b\u044e\u0437\u0438\u0432\u043d\u044b\u0439 \u044d\u043a\u0440\u0430\u043d", L"\u041e\u043a\u043d\u043e" } } };
static const Lang *lang = langs;
static void PickLanguage() {
    int id = *(WORD *)X(0x7a9e04); lang = langs; if (id) { // a language file without translated texts leaves the game in English
        void *str[2] = { 0, 0 }; ((void *(__cdecl *)(void *, const char *))X(0x42ca89))(str, "$MSG$None"); if (str[0] && !lstrcmpiW((const wchar_t *)str[0], L"None")) id = 0; ((void(FC *)(void *, int))X(0x402fd9))(str, 0);
    }
    for (auto &l : langs) if (id && (id & 0x3ff) == l.id) lang = &l;
    for (auto &l : langs) if (!lstrcmpiA(cfg.language, l.ini)) lang = &l;
    static const Lang *said; if (said != lang) { said = lang; Log("game language %04x, option names: %s", *(WORD *)X(0x7a9e04), lang->ini); }
}
static void SetNamed(const char *win, const wchar_t *name, const wchar_t *fmt, int v) { wchar_t b[96]; wcscpy(b, name); int n = wcslen(b); _snwprintf(b + n, 95 - n, fmt, v); b[95] = 0; SetText(win, b, 0); }
static void SetLabel(int pct) { wchar_t b[96]; wcscpy(b, lang->size); wcscat(b, L": %d%%"); SetText("text_uiscale", b, pct); }
static void SetNames() { SetText("text_shadowtex", lang->shadow, 0); SetText("text_aa", lang->aa, 0); SetText("text_vsync", lang->vsync, 0); SetText("text_dispmode", lang->mode, 0); }

// filtering / anti-aliasing / shadow texture / vsync: shown values, applied with OK
static struct { int filter, aa, shadow; bool vsync; int fps[2], mode; } pend; // filter: 0 bilinear, 1 trilinear, 2.. anisotropic 2x 4x 8x 16x
// frame rate limits: [0] in the game, [1] in the menus; the right end of the slider means "none"
static const int fpsList[] = { 30, 40, 50, 60, 72, 75, 90, 100, 120, 144, 165, 180, 200, 240, 300, 360, 0 }; enum { NFPS = sizeof fpsList / sizeof *fpsList };
static const char *fpsSlider[2] = { "slider_fps", "slider_fpsmenu" }, *fpsText[2] = { "text_fps", "text_fpsmenu" }; static int fpsShown[2] = { -1, -1 }, fpsStart[2];
static int FpsIndex(int v) { if (v <= 0) return NFPS - 1; int b = 0; for (int i = 0; i < NFPS - 1; i++) if (abs(fpsList[i] - v) < abs(fpsList[b] - v)) b = i; return b; }
static void SetSlider(u8 *s, int mn, int mx, int v) { ((void(FC *)(void *, int, int))X(0x702919))(s, 0, mn); ((void(FC *)(void *, int, int))X(0x70294c))(s, 0, mx); ((void(FC *)(void *, int, int))X(0x7029b5))(s, 0, v); }
static void ShowFps() { for (int i = 0; i < 2; i++) { u8 *s = FindWin(fpsSlider[i], "options_video"); if (s) SetSlider(s, 0, NFPS - 1, FpsIndex(pend.fps[i])); fpsStart[i] = FpsIndex(pend.fps[i]); fpsShown[i] = -1; } }
static void FpsLabels() {
    for (int i = 0; i < 2; i++) {
        u8 *s = FindWin(fpsSlider[i], "options_video"); if (!s) continue; int v = std::max(0, std::min((int)NFPS - 1, D32(s + 0x1e8))); if (v == fpsShown[i]) continue; fpsShown[i] = v; if (v != fpsStart[i]) { pend.fps[i] = fpsList[v]; fpsStart[i] = -1; }
        int n = pend.fps[i]; const wchar_t *nm = i ? lang->fpsMenu : lang->fps; if (n) SetNamed(fpsText[i], nm, L": %d", n); else { wchar_t b[96]; wcscpy(b, nm); wcscat(b, L": "); wcscat(b, lang->off); SetText(fpsText[i], b, 0); }
    }
}
static void ShowPend() {
    if (pend.filter < 2) SetText("button_texture_filtering_text", 0, 0, pend.filter ? "$MSG$Trilinear" : "$MSG$Bilinear"); else SetNamed("button_texture_filtering_text", lang->aniso, L" %dx", 1 << (pend.filter - 1));
    if (pend.aa) SetText("button_aa_text", L"%dx", pend.aa); else SetText("button_aa_text", 0, 0, "$MSG$None");
    SetText("button_shadowtex_text", L"%d", pend.shadow); SetText("button_dispmode_text", lang->modes[pend.mode], 0);
}
static void ShowVsync() { u8 *c = FindWin("check_vsync", "options_video"); if (c) ((void(FC *)(void *, int, int))X(0x47b491))(c, 0, pend.vsync); }
static void InitPend() {
    PickLanguage(); SetNames();
    u8 *app = *(u8 **)X(0x7acfc8), *r = app ? *(u8 **)(app + 0x1e0) : 0; pend.filter = r && D32(r + 0x6c8) == 2 ? 0 : 1; for (int i = 2, a = 2; a <= 16; i++, a *= 2) if (cfg.aniso >= a) pend.filter = i;
    pend.aa = cfg.aa >= 8 ? 8 : cfg.aa >= 4 ? 4 : cfg.aa >= 2 ? 2 : 0; pend.shadow = ShadowSize(); pend.vsync = cfg.vsync != 0; pend.fps[0] = std::max(0, cfg.fps); pend.fps[1] = std::max(0, cfg.fpsMenu); pend.mode = cfg.mode; ShowPend(); ShowVsync(); ShowFps();
}
static void ApplyPend() { // before the engine reads the page
    u8 *c = FindWin("check_vsync", "options_video"); if (!c) return; pend.vsync = ((u8(FC *)(void *, int))X(0x47b528))(c, 0) != 0;
    int an = pend.filter < 2 ? 0 : 1 << (pend.filter - 1), sh = pend.shadow == shadowOrig ? 0 : pend.shadow;
    FpsLabels(); if (pend.fps[0] != cfg.fps) SaveIniInt("FpsLimit", cfg.fps = pend.fps[0]); if (pend.fps[1] != cfg.fpsMenu) SaveIniInt("MenuFpsLimit", cfg.fpsMenu = pend.fps[1]);
    if (an != cfg.aniso) SaveIniInt("Anisotropy", cfg.aniso = an);
    if (pend.aa != cfg.aa) { SaveIniInt("AntiAliasing", cfg.aa = pend.aa); RequestSceneResize(); }
    if (pend.vsync != (cfg.vsync != 0)) { SaveIniInt("VSync", cfg.vsync = pend.vsync); RequestDeviceReset(); }
    if (pend.mode != cfg.mode) { SaveIniInt("DisplayMode", cfg.mode = pend.mode); haveP = false; RequestLayout(); }
    if (sh != cfg.shadowTex) SaveIniInt("ShadowTextureSize", cfg.shadowTex = sh);
}
static void ApplyShadows() { // after the engine applied the page: rebuild existing shadow textures if the size changed
    u8 *app = *(u8 **)X(0x7acfc8), *r = app ? *(u8 **)(app + 0x1e0) : 0, *eng = *(u8 **)X(0x7acf80), *db = *(u8 **)X(0x7acf4c); if (!r) return;
    int want = ShadowSize(); if (D32(r + 0x690) == want && shadowBuilt == want) return;
    u8 *o = eng ? *(u8 **)(eng + 0xa8) : 0; void(FC * refresh)(u8 *, int) = (void(FC *)(u8 *, int))X(0x548ebd);
    if (o && db) { u8 a = o[0x13], b = o[0x14]; o[0x13] = o[0x14] = 0; refresh(db, 0); D32(r + 0x690) = want; o[0x13] = a; o[0x14] = b; refresh(db, 0); } else D32(r + 0x690) = want;
    shadowBuilt = want; Log("shadow size %d", want);
}
static bool(FC *oMessage)(u8 *, int, char **, u8 *);
static bool FC hMessage(u8 *o, int e, char **msg, u8 *win) {
    const char *m = msg ? *msg : 0; if (o[0] && m) {
        if (!lstrcmpiA(m, "toggle_option_texture_filtering")) { pend.filter = (pend.filter + 1) % 6; ShowPend(); return 0; }
        if (!lstrcmpiA(m, "dx9_aa")) { pend.aa = pend.aa == 0 ? 2 : pend.aa == 8 ? 0 : pend.aa * 2; ShowPend(); return 0; }
        if (!lstrcmpiA(m, "dx9_dispmode")) { pend.mode = (pend.mode + 1) % 3; ShowPend(); return 0; }
        if (!lstrcmpiA(m, "dx9_shadowtex")) { pend.shadow = pend.shadow >= 1024 ? 64 : pend.shadow * 2; ShowPend(); return 0; }
    }
    return oMessage(o, e, msg, win);
}
static void Range(u8 *s, int w, int h, int v) { int mx = std::max(21, (int)floorf(MaxScale(w, h) * 20 + .01f)); ((void(FC *)(void *, int, int))X(0x702919))(s, 0, 20); ((void(FC *)(void *, int, int))X(0x70294c))(s, 0, mx); ((void(FC *)(void *, int, int))X(0x7029b5))(s, 0, std::min(v, mx)); }
static void(FC *oOptInit)(u8 *, int); static int rangeW, rangeH;
static void FC hOptInit(u8 *o, int e) {
    oOptInit(o, e); ReadWanted(); u8 *s = Slider(); if (!s) return; startVal = (int)Rnd(ScaleFor(g_wantW, g_wantH) * 20); Range(s, g_wantW, g_wantH, startVal); startVal = D32(s + SVAL); rangeW = g_wantW; rangeH = g_wantH; shownVal = -1; InitPend(); HooksPerFrame();
}
static void(FC *oOptApply)(u8 *, int);
static void FC hOptApply(u8 *o, int e) {
    int w, h; PickedRes(w, h); u8 *s = Slider();
    if (s && D32(s + SVAL) != startVal) { int v = D32(s + SVAL); cfg.uiScale = v == Rnd(AutoScale(w, h) * 20) ? 0 : std::max(100, v * 5); SaveIniInt("InterfaceScale", cfg.uiScale); startVal = v; Log("interface size %d%%%s", v * 5, cfg.uiScale ? "" : " (automatic)"); }
    ApplyPend(); oOptApply(o, e); ApplyShadows(); int ow = g_wantW, oh = g_wantH; ReadWanted();
    if (ow != g_wantW || oh != g_wantH) { dx7::IDirectDraw7 *dd; if (CreateDDraw7((void **)&dd) == 0) { dd->SetDisplayMode(disp.logW, disp.logH, 32, 0, 0); dd->Release(); } lastPW = g_wantW; lastPH = g_wantH; } // in the menus: only the picture changes
}
// "Defaults" button: the original falls back to 640x480; use the desktop resolution and the automatic interface size
static void(FC *oOptDefaults)(u8 *, int);
static void FC hOptDefaults(u8 *o, int e) {
    oOptDefaults(o, e); int w, h; GetDesktopSize(w, h); u8 *c = FindWin("combo_screen_res", 0), *s = Slider(); if (!c || !s) return;
    int str[2] = { 0, 0 }; ((void *(__cdecl *)(void *, const wchar_t *, ...))X(0x412930))(str, L"%dx%dx%d", w, h, 32); ((void(FC *)(void *, int, int, int))X(0x700220))(c, 0, str[0], str[1]);
    rangeW = w; rangeH = h; Range(s, w, h, Rnd(AutoScale(w, h) * 20)); startVal = -1; shownVal = -1;
    pend = { 0, 0, shadowOrig, true, { 0, 0 }, BORDERLESS }; ShowPend(); ShowVsync(); ShowFps();
}
void HooksPerFrame() {
    if (!g_hooked) return; static int n; if (n++ & 3) return; u8 *s = Slider(); if (!s) { shownVal = -1; return; }
    int w, h; PickedRes(w, h); if (w != rangeW || h != rangeH) { rangeW = w; rangeH = h; bool moved = D32(s + SVAL) != startVal; int v = moved ? D32(s + SVAL) : (int)Rnd(ScaleFor(w, h) * 20); Range(s, w, h, v); if (!moved) startVal = D32(s + SVAL); }
    int v = D32(s + SVAL); if (v != shownVal) { shownVal = v; SetLabel(v <= 20 ? 100 : v * 5); } FpsLabels();
}

// true in the main menu and while the in-game menu or the options are open
bool InMenu() {
    if (!g_hooked) return false; u8 *w = *(u8 **)X(0x7acf44); if (!w || !((u8(__cdecl *)(int))X(0x52245e))(D32(w + 0x20))) return true;
    u8 *s = *(u8 **)X(0x7acfe4); if (!s) return false; static const char *const names[] = { "in_game_menu", "options_video", "options_audio", "options_input", "options_game", "options_bindings", "loadsave_game" };
    for (u8 **i = *(u8 ***)(s + 4), **e = *(u8 ***)(s + 8); i != e; i++) if (*i && (*i)[2]) { const char *n = *(const char **)(*i + 4); if (n) for (auto *k : names) if (!lstrcmpiA(n, k)) return true; }
    return false;
}

// ---------------------------------------------------------------- the 2011 build sold on Steam and GOG
// Its multiplayer button only answers "Disabled"; everything behind it is still there, so do what the button did in the 2003 build.
#include <objbase.h>
static bool HaveDirectPlay() { // an optional part of Windows since Windows 8; the game would crash without it
    static const GUID client = { 0x743f1dc6, 0x5aba, 0x429f, { 0x8b, 0xdf, 0xc5, 0x4d, 0x03, 0x25, 0x3d, 0xc2 } }, iclient = { 0x5102dacd, 0x241b, 0x11d3, { 0xae, 0xa7, 0x00, 0x60, 0x97, 0xb0, 0x14, 0x11 } };
    auto ole = GetModuleHandleA("ole32.dll"); auto init = (HRESULT(WINAPI *)(void *))GetProcAddress(ole, "CoInitialize"); auto create = (HRESULT(WINAPI *)(REFGUID, void *, DWORD, REFGUID, void **))GetProcAddress(ole, "CoCreateInstance");
    if (!init || !create) return true; init(0); IUnknown *u = 0; HRESULT hr = create(client, 0, CLSCTX_INPROC_SERVER, iclient, (void **)&u); if (u) u->Release(); if (FAILED(hr)) Log("DirectPlay is missing (%08lx)", hr); return SUCCEEDED(hr);
}
static void FC hMultiplayer(u8 *fe, int) {
    PickLanguage();
    void *str[2] = { 0, 0 }; if (!HaveDirectPlay()) {
        ((void *(__cdecl *)(void *, const wchar_t *, ...))X(0x412930))(str, lang->id == 0x15 ? L"Gra sieciowa wymaga DirectPlay. W\u0142\u0105cz go w Windows: Funkcje systemu Windows > Starsze sk\u0142adniki > DirectPlay." : L"Multiplayer needs DirectPlay. Turn it on in Windows: Windows Features > Legacy Components > DirectPlay.");
        ((void(FC *)(void *, int, void *))0x4c25ad)(fe, 0, str); ((void(FC *)(void *, int))X(0x402fd9))(str, 0); return;
    }
    char c; ((void(FC *)(void *, int, const char *, char *))0x422931)(str, 0, "main_menu", &c); ((void(FC *)(void *, int, void *))0x6ded5a)(*(void **)X(0x7acfe4), 0, str); // UIShell::HideInterface
    ((void(FC *)(void *, int))0x402cb6)(str, 0); ((int(FC *)(void *, int, int, double))0x520cd0)(*(void **)X(0x7acf44), 0, 0x1f, 0.0); ((void(FC *)(u8 *, int))0x4c04e7)(fe, 0); Log("multiplayer menu");
}
static void Fix2011() {
    static const u8 gog[] = { 0xc7, 0x07, 0x00, 0x00, 0x70, 0x42, 0x90, 0x90 }, was[] = { 0x57, 0x68, 0x3c, 0x11, 0x76, 0x00, 0x8d, 0x48, 0x04, 0xe8, 0xcf, 0x39, 0x00, 0x00, 0x84, 0xc0, 0x74, 0x42 };
    if (!memcmp(P(0x41617d), gog, sizeof gog)) { Patch(0x41617d, was, sizeof was); Log("removed the fixed 60 fps of the GOG version"); } // read "maxfps" again like every other build
    static const u8 off[] = { 0x8d, 0x45, 0xf0, 0x68, 0x08, 0x74, 0x77, 0x00, 0x50, 0xe8, 0x2d, 0x1a, 0xf7, 0xff };
    if (!memcmp(P(0x4bb7cf), off, sizeof off)) { u8 c[] = { 0x8b, 0xce, 0xe8, 0, 0, 0, 0, 0xeb, 0x17 }; *(int *)(c + 3) = (int)((u8 *)hMultiplayer - (P(0x4bb7cf) + 7)); Patch(0x4bb7cf, c, sizeof c); }
}

// ---------------------------------------------------------------- the engine's read/write lock
// Every look-up of an object takes it, tens of thousands of times per frame, almost always just to read. The original needs four locked instructions for that, this one two.
// state: -1 = free, 0.. = number of readers - 1, WRITER + n = one thread writes (and holds n read locks of its own); waiting: -1 = no writer around
struct RwLock { volatile LONG state, waiting; CRITICAL_SECTION cs; }; static const LONG WRITER = (LONG)0x80000000;
static bool AddReader(RwLock *l) { for (LONG s = l->state; s >= -1;) { LONG o = InterlockedCompareExchange(&l->state, s + 1, s); if (o == s) return true; s = o; } return false; }
static void __attribute__((noinline)) FC ReadSlow(RwLock *l) { // a writer waits or writes
    if (l->state >= 0 && AddReader(l)) return; // others are reading already (perhaps this very thread): waiting for the writer could wait forever
    EnterCriticalSection(&l->cs); if (!AddReader(l)) InterlockedIncrement(&l->state); LeaveCriticalSection(&l->cs); // inside the section only the writer itself can meet its own mark
}
static void FC hReadLock(RwLock *l) { if (l->waiting != -1 || !AddReader(l)) ReadSlow(l); }
static void FC hWriteLock(RwLock *l) { InterlockedIncrement(&l->waiting); EnterCriticalSection(&l->cs); if (l->state <= WRITER + 0xffffff) return; while (InterlockedCompareExchange(&l->state, WRITER, -1) != -1) Sleep(0); }
static void FC hWriteUnlock(RwLock *l) { if (l->cs.RecursionCount == 1) InterlockedExchange(&l->state, (l->state & 0x7fffffff) - 1); InterlockedDecrement(&l->waiting); LeaveCriticalSection(&l->cs); }

// ---------------------------------------------------------------- blending of two rotations, once per bone, animated thing and frame
// The original uses fpatan and three fsin (several hundred cycles). Same result to about 7 digits with polynomials, three angles at a time.
#include <xmmintrin.h>
static void __cdecl hSlerp(float *a, const float *b, float t) {
    __m128 qa = _mm_loadu_ps(a), qb = _mm_loadu_ps(b), m = _mm_mul_ps(qa, qb), one = _mm_set_ss(1), tt = _mm_load_ss(&t), signs = _mm_set1_ps(-0.0f);
    m = _mm_add_ps(m, _mm_movehl_ps(m, m)); m = _mm_add_ss(m, _mm_shuffle_ps(m, m, 1)); // cosine of the angle between them
    __m128 neg = _mm_and_ps(_mm_shuffle_ps(m, m, 0), signs), c = _mm_andnot_ps(signs, m), d = _mm_sub_ss(one, c), wa = _mm_sub_ss(one, tt), wb = tt; qb = _mm_xor_ps(qb, neg); // the shorter way round
    if (_mm_comige_ss(d, _mm_set_ss(.001f))) {
        __m128 x = _mm_shuffle_ps(c, c, 0), c2 = _mm_mul_ss(c, c), c4 = _mm_mul_ss(c2, c2), c6 = _mm_mul_ss(c4, c2); // acos(c) = sqrt(1 - c) * P(c)
        __m128 p = _mm_add_ps(_mm_setr_ps(1.5707963f, .08903147f, .032611384f, .01112696f), _mm_mul_ps(x, _mm_setr_ps(-.21460123f, -.050604004f, -.02081215f, -.0040345894f)));
        p = _mm_mul_ps(p, _mm_movelh_ps(_mm_unpacklo_ps(one, c2), _mm_unpacklo_ps(c4, c6))); p = _mm_add_ps(p, _mm_movehl_ps(p, p)); p = _mm_add_ss(_mm_add_ss(p, _mm_shuffle_ps(p, p, 1)), _mm_mul_ss(_mm_mul_ss(c4, c4), _mm_set_ss(.00069939613f)));
        __m128 th = _mm_mul_ss(_mm_sqrt_ss(d), p); th = _mm_shuffle_ps(th, th, 0);
        x = _mm_mul_ps(th, _mm_movelh_ps(_mm_unpacklo_ps(wa, wb), one)); __m128 y = _mm_mul_ps(x, x), y2 = _mm_mul_ps(y, y); // the sines of (1-t)*angle, t*angle and angle
        auto K = [](float k) { return _mm_set1_ps(k); };
        __m128 s = _mm_add_ps(_mm_add_ps(K(1), _mm_mul_ps(y, K(-.16666667f))), _mm_mul_ps(y2, _mm_add_ps(_mm_add_ps(K(8.3333304e-3f), _mm_mul_ps(y, K(-1.9840793e-4f))), _mm_mul_ps(y2, _mm_add_ps(K(2.7521808e-6f), _mm_mul_ps(y, K(-2.3828476e-8f)))))));
        s = _mm_mul_ps(s, x); s = _mm_div_ps(s, _mm_shuffle_ps(s, s, 0xaa)); wa = s; wb = _mm_shuffle_ps(s, s, 1);
    }
    _mm_storeu_ps(a, _mm_add_ps(_mm_mul_ps(qa, _mm_shuffle_ps(wa, wa, 0)), _mm_mul_ps(qb, _mm_shuffle_ps(wb, wb, 0))));
}
static void FasterEngine() {
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(0x400000 + ((IMAGE_DOS_HEADER *)0x400000)->e_lfanew); uint32_t end = 0x400000 + IMAGE_FIRST_SECTION(nt)->VirtualAddress + IMAGE_FIRST_SECTION(nt)->Misc.VirtualSize;
    auto jump = [](u8 *a, void *fn) { u8 j[5] = { 0xe9 }; D32(j + 1) = (int)fn - (int)(a + 5); Patch((uint32_t)a, j, 5); };
    static const u8 sl[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0x75, 0x08, 0xd9, 0x06, 0x57, 0x8b, 0x7d, 0x0c, 0xd8, 0x0f, 0xd9, 0x47, 0x0c, 0xd8, 0x4e, 0x0c, 0xde, 0xc1, 0xd9, 0x47, 0x08, 0xd8, 0x4e, 0x08, 0xde, 0xc1, 0xd9, 0x47, 0x04, 0xd8, 0x4e, 0x04, 0xde, 0xc1, 0xd8, 0x15 };
    bool found = false; for (u8 *p = P(0x401000), *e = P(end) - 128; p < e && (p = (u8 *)memchr(p, 0x55, e - p)); p++) if (!memcmp(p, sl, sizeof sl)) { jump(p, (void *)hSlerp); found = true; break; } if (!found) Log("animation blending not found");
    // the two halves only work together: change nothing unless all four functions are there, next to each other
    static const u8 rl[] = { 0xf0, 0xff, 0x41, 0x04, 0x75, 0x08, 0xf0, 0xff, 0x01, 0xf0, 0xff, 0x49, 0x04, 0xc3 }, ru[] = { 0xf0, 0xff, 0x09, 0xc3 }, wl[] = { 0xf0, 0xff, 0x41, 0x04, 0x51, 0x83, 0xc1, 0x08, 0xff, 0x15 }, wu[] = { 0xf0, 0xff, 0x49, 0x04, 0x83, 0xc1, 0x08, 0xff, 0x15 };
    for (u8 *p = P(0x401000), *e = P(end) - 128; p < e && (p = (u8 *)memchr(p, 0xf0, e - p)); p++) if (!memcmp(p, rl, sizeof rl)) {
        if (memcmp(p + 0x35, ru, sizeof ru) || memcmp(p + 0x39, wl, sizeof wl) || memcmp(p + 0x5b, wu, sizeof wu)) break;
        jump(p, (void *)hReadLock); jump(p + 0x39, (void *)hWriteLock); jump(p + 0x5b, (void *)hWriteUnlock); return; // the read unlock is one instruction already and stays
    }
    Log("engine lock not found");
}
// The engine wants to see every key that is pressed anywhere in Windows (to block the Windows key, which it does not even do by default).
// Windows waits for the game with each key then, and typing in other programs stutters whenever the game is busy.
static HHOOK(WINAPI *oSetHook)(int, HOOKPROC, HINSTANCE, DWORD);
static HHOOK WINAPI hSetHook(int id, HOOKPROC f, HINSTANCE i, DWORD t) { return id == WH_KEYBOARD_LL ? 0 : oSetHook(id, f, i, t); }
bool InstallHooks() {
    static const uint32_t chk[] = { 0x414109, 0x414b2a, 0x4168c0, 0x65d17b, 0x65d207, 0x6629ba, 0x663289, 0x6633ae, 0x4b371b, 0x4b3c8c, 0x4b6a65, 0x4b7a3d, 0x4c64c5, 0x475c7a, 0x711de8, 0x66e451, 0x66d42b, 0x7029b5, 0x6f19f1, 0x700220 };
    if (GetModuleHandleA(0) != (HMODULE)0x400000) return false;
    uint32_t end = 0x400000 + ((IMAGE_NT_HEADERS *)(0x400000 + ((IMAGE_DOS_HEADER *)0x400000)->e_lfanew))->OptionalHeader.SizeOfImage;
    auto fits = [&] {
        for (auto &q : addr) if (q[build] + 8 > end) return false;
        if (strcmp((char *)X(0x76bf88), "width") || strcmp((char *)X(0x76bf80), "height")) return false; for (uint32_t a : chk) if (memcmp(X(a), "\x55\x8b\xec", 3)) return false;
        return !memcmp(X(0x65d0fd), "\x53\x55\x56\x57\x8b\xf9", 6);
    };
    for (build = 0; build < 3 && !fits(); build++); if (build == 3) { build = 0; Log("unknown game version: renderer only, no extra resolutions or interface scaling"); return false; }
    WIDTH = (const char *)X(0x76bf88); HEIGHT = (const char *)X(0x76bf80); static const char *const bn[] = { "Legends of Aranna 1.50", "Dungeon Siege 1.11 (retail)", "Dungeon Siege 1.11 (Steam/GOG)" }; Log("%s", bn[build]);
    oSetSize = (void(FC *)(u8 *, int, int *))Hook(XA(0x414109), (void *)hSetSize, 6); oCreateWnd = (u8(FC *)(u8 *, int))Hook(XA(0x4168c0), (void *)hCreateWnd, 9);
    Hook(XA(0x65d17b), (void *)hGetModes, 6); Hook(XA(0x65d207), (void *)hClosest, 6); oMouse = (void(FC *)(u8 *, int, int))Hook(XA(0x6629ba), (void *)hMouse, 9); Hook(XA(0x663289), (void *)hMouseBlt, 9); Hook(XA(0x6633ae), (void *)hMouseDraw, 9);
    oOptInit = (void(FC *)(u8 *, int))Hook(XA(0x4b371b), (void *)hOptInit, 6); oOptApply = (void(FC *)(u8 *, int))Hook(XA(0x4b3c8c), (void *)hOptApply, 6);
    oReadMouse = (u8(FC *)(u8 *, int, int *, int *, int))Hook(XA(0x414b2a), (void *)hReadMouse, 6);
    oState = (void(FC *)(u8 *, int, int, int))Hook(XA(0x4c64c5), (void *)hState, 6);
    oSave = (u8(FC *)(void *, int, int, int, int))Hook(XA(0x475c7a), (void *)hSave, 6);
    oDock = (void(FC *)(u8 *, int, int, int, int))Hook(XA(0x711de8), (void *)hDock, 6);
    oOptDefaults = (void(FC *)(u8 *, int))Hook(XA(0x4b6a65), (void *)hOptDefaults, 6);
    oDetail = (void(FC *)(u8 *, int))Hook(XA(0x65d0fd), (void *)hDetail, 6);
    oBlob = (void(FC *)(u8 *, int, u8 *))Hook(XA(0x66e451), (void *)hBlob, 6);
    oMessage = (bool(FC *)(u8 *, int, char **, u8 *))Hook(XA(0x4b7a3d), (void *)hMessage, 6);
    oCamera = (void(FC *)(u8 *, int))Hook(XA(0x66d42b), (void *)hCamera, 6);
    oSetHook = (HHOOK(WINAPI *)(int, HOOKPROC, HINSTANCE, DWORD))Iat(XA(0x7293cc), (void *)hSetHook);
    oGetPos = (BOOL(WINAPI *)(POINT *))Iat(XA(0x7293e4), (void *)hGetPos); oSetPos = (BOOL(WINAPI *)(int, int))Iat(XA(0x7293dc), (void *)hSetPos);
    static const struct { uint32_t a; u8 was[2], now[2]; } filter[] = { { 0x4b38f3, { 0xeb, 0x35 }, { 0xeb, 0x3c } }, { 0x4b0811, { 0xeb, 0x35 }, { 0xeb, 0x3c } }, { 0x4b4b97, { 0x74, 0x53 }, { 0xeb, 0x3c } } };
    if (!memcmp(P(filter[build].a), filter[build].was, 2)) Patch(filter[build].a, filter[build].now, 2); // the options list only accepted 640x480, 800x600 and 1024x768
    if (build == 2) Fix2011();
    if (cfg.optimize) FasterEngine(); g_hooked = true; return true;
}
