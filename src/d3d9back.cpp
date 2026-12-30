// Direct3D 9 implementation of the DirectDraw7 / Direct3D7 interfaces used by Dungeon Siege.
#define INITGUID
#include "common.h"
#include "ps_gamma.h"
using dx7::IDirectDraw7; using dx7::IDirect3D7; using dx7::IDirectDrawSurface7; using dx7::IDirect3DDevice7;
using dx7::IDirect3DVertexBuffer7; using dx7::IDirectDrawClipper; using dx7::IDirectDrawGammaControl;
using dx7::DDSURFACEDESC2; using dx7::DDPIXELFORMAT; using dx7::DDSCAPS2; using dx7::DDBLTFX;
#define DDOK 0
#define E_LOST ((HRESULT)0x887601C2)
#define E_NOTFOUND7 ((HRESULT)0x887600FF)
#define E_UNSUP ((HRESULT)0x80004001)

static CRITICAL_SECTION g_cs;
struct CsInit { CsInit(){ InitializeCriticalSection(&g_cs);} } g_csInit;
struct Guard { Guard(){ EnterCriticalSection(&g_cs);} ~Guard(){ LeaveCriticalSection(&g_cs);} };
#define G_ Guard _g

Display disp; CursorState g_cursor; int g_wantW, g_wantH;

static IDirect3D9 *d3d; static IDirect3DDevice9 *dev; static D3DPRESENT_PARAMETERS pp;
static bool isEx, exReset; // isEx: Direct3D 9Ex, the device and the textures survive Alt+Tab in exclusive mode
static D3DCAPS9 caps9; static D3DADAPTER_IDENTIFIER9 ident;
static IDirect3DTexture9 *sceneTex, *whiteTex, *lutTex, *cursorTex; static IDirect3DSurface9 *sceneSurf, *msSurf, *depthSurf;
static IDirect3DPixelShader9 *psGamma;
static int sceneW, sceneH; static bool sceneDirty = true;
static WORD gammaRamp[3][256]; static bool gammaIdentity = true, gammaDirty = false;
static bool inScene; volatile bool g_loading; static bool skipFrame; static DWORD lastPresent, frameStart, frameCost;
static bool deviceLost, layoutDirty; static int deskHz;
static D3DFORMAT depthFmt = D3DFMT_D24S8; static D3DMULTISAMPLE_TYPE msType = D3DMULTISAMPLE_NONE;

// ---------------------------------------------------------------- state shadow (Direct3D 9 values)
static DWORD rsDef[256], rsCur[256]; static bool rsUse[256];
static DWORD tssDef[8][33], tssCur[8][33]; static DWORD smpDef[8][14], smpCur[8][14];
static DWORD rs7[256], tss7[8][33]; // values as the game set them (for Get*)
static D3DMATRIX mats[3 + 8 + 4]; static bool matSet[15]; // world,view,proj, tex0-7
static dx7::D3DVIEWPORT7 vp7; static D3DLIGHT9 lights[16]; static bool lightSet[16], lightOn[16];
static D3DMATERIAL9 material; static bool matlSet; static float clipPlanes[6][4];
struct Surf; struct TexObj; static void Note(int id); static void FlushBatch(); static volatile bool texGone; static IDirect3DBaseTexture9 *dTex[8]; // d... = what the device has now
static TexObj *boundTex[8]; static Surf *curRT; // NULL = back buffer
static void FrameLimit(); static void ApplyAll(); static void ApplyViewport(); static bool EnsureDevice(); static bool EnsureScene(); static void Present9();

static bool Scaled() { return !curRT && (disp.sx != 1.0f || disp.sy != 1.0f); }

// ---------------------------------------------------------------- formats
static void SetPF(DDPIXELFORMAT &pf, D3DFORMAT f) {
    memset(&pf, 0, sizeof pf); pf.dwSize = 32;
    auto rgb = [&](int bpp, DWORD r, DWORD g, DWORD b, DWORD a) { pf.dwFlags = DDPF_RGB | (a ? DDPF_ALPHAPIXELS : 0); pf.dwRGBBitCount = bpp; pf.dwRBitMask = r; pf.dwGBitMask = g; pf.dwBBitMask = b; pf.dwRGBAlphaBitMask = a; };
    switch (f) {
    case D3DFMT_A8R8G8B8: rgb(32, 0xff0000, 0xff00, 0xff, 0xff000000); break;
    case D3DFMT_X8R8G8B8: rgb(32, 0xff0000, 0xff00, 0xff, 0); break;
    case D3DFMT_R5G6B5: rgb(16, 0xf800, 0x7e0, 0x1f, 0); break;
    case D3DFMT_X1R5G5B5: rgb(16, 0x7c00, 0x3e0, 0x1f, 0); break;
    case D3DFMT_A1R5G5B5: rgb(16, 0x7c00, 0x3e0, 0x1f, 0x8000); break;
    case D3DFMT_A4R4G4B4: rgb(16, 0xf00, 0xf0, 0xf, 0xf000); break;
    case D3DFMT_D16: pf.dwFlags = DDPF_ZBUFFER; pf.dwZBufferBitDepth = 16; pf.dwZBitMask = 0xffff; break;
    case D3DFMT_D24X8: pf.dwFlags = DDPF_ZBUFFER; pf.dwZBufferBitDepth = 32; pf.dwZBitMask = 0xffffff; break;
    case D3DFMT_D24S8: pf.dwFlags = DDPF_ZBUFFER | DDPF_STENCILBUFFER; pf.dwZBufferBitDepth = 32; pf.dwStencilBitDepth = 8; pf.dwZBitMask = 0xffffff; pf.dwStencilBitMask = 0xff000000; break;
    default: break;
    }
}
static D3DFORMAT FromPF(const DDPIXELFORMAT &pf) {
    if (pf.dwFlags & DDPF_RGB) {
        bool a = (pf.dwFlags & DDPF_ALPHAPIXELS) && pf.dwRGBAlphaBitMask;
        if (pf.dwRGBBitCount == 32) return a ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
        if (pf.dwRGBBitCount == 16) {
            if (pf.dwGBitMask == 0x7e0) return D3DFMT_R5G6B5;
            if (pf.dwRGBAlphaBitMask == 0xf000 && a) return D3DFMT_A4R4G4B4;
            return a ? D3DFMT_A1R5G5B5 : D3DFMT_X1R5G5B5;
        }
    }
    return D3DFMT_UNKNOWN;
}
static int Bpp(D3DFORMAT f) { return (f == D3DFMT_A8R8G8B8 || f == D3DFMT_X8R8G8B8) ? 4 : 2; }

// ---------------------------------------------------------------- textures and surfaces
struct TexObj { IDirect3DTexture9 *tex; bool rt; int w, h, levels; D3DFORMAT fmt; IDirect3DTexture9 *sys = 0; }; // sys: 9Ex has no managed textures, the copy in main memory is ours
static std::vector<TexObj *> rtTextures;
enum Kind { PRIMARY, BACK, DEPTH, TEXTURE, PLAIN };

static std::vector<DWORD> backBits; // engine-sized copy of the back buffer, only used by Lock()
static bool ReadBack(); static void WriteBack(const RECT *r);

struct Surf : IDirectDrawSurface7, IDirectDrawGammaControl {
    LONG refs = 1; Kind kind; int w = 0, h = 0; D3DFORMAT fmt = D3DFMT_X8R8G8B8; DDSCAPS2 caps; DWORD mipCount = 0;
    TexObj *to = 0; int level = 0; Surf *root = 0; std::vector<Surf *> mips; Surf *back = 0, *depth = 0; std::vector<BYTE> bits;
    RECT lockRc; DWORD lockFlags = 0;
    Surf(Kind k) : kind(k) { memset(&caps, 0, sizeof caps); }
    virtual ~Surf() {}
    int Pitch() const { return w * Bpp(fmt); }

    STDMETHOD(QueryInterface)(REFIID iid, void **o) {
        if (IsEqualGUID(iid, dx7::IID_IDirectDrawGammaControl)) { *o = static_cast<IDirectDrawGammaControl *>(this); AddRef(); return 0; }
        if (IsEqualGUID(iid, dx7::IID_IDirectDrawSurface7) || IsEqualGUID(iid, IID_IUnknown)) { *o = static_cast<IDirectDrawSurface7 *>(this); AddRef(); return 0; }
        *o = 0; return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() { return InterlockedIncrement(&refs); }
    STDMETHOD_(ULONG, Release)() {
        G_; LONG r = InterlockedDecrement(&refs);
        if (r <= 0 && !root) {
            if (kind == PRIMARY && back) back->Release();
            if (to) {
                for (int i = 0; i < 8; i++) if (boundTex[i] == to) { boundTex[i] = 0; texGone = true; }
                if (curRT == this) { FlushBatch(); curRT = 0; }
                if (to->rt) rtTextures.erase(std::remove(rtTextures.begin(), rtTextures.end(), to), rtTextures.end());
                if (to->tex) to->tex->Release(); if (to->sys) to->sys->Release();
                delete to;
            }
            for (auto m : mips) delete m;
            delete this; return 0;
        }
        return r < 0 ? 0 : r;
    }
    void FillDesc(DDSURFACEDESC2 *d) {
        memset(d, 0, sizeof *d); d->dwSize = sizeof *d; d->dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
        d->dwWidth = w; d->dwHeight = h; d->ddsCaps = caps; SetPF(d->ddpfPixelFormat, fmt);
        if (kind != DEPTH) { d->dwFlags |= DDSD_PITCH; d->lPitch = Pitch(); }
        if (kind == TEXTURE && to->levels > 1) { d->dwFlags |= DDSD_MIPMAPCOUNT; d->dwMipMapCount = to->levels - level; }
    }
    STDMETHOD(AddAttachedSurface)(IDirectDrawSurface7 *s) { depth = (Surf *)s; if (s) s->AddRef(); return 0; }
    STDMETHOD(AddOverlayDirtyRect)(LPRECT) { return E_UNSUP; }
    STDMETHOD(Blt)(LPRECT dr, IDirectDrawSurface7 *s, LPRECT sr, DWORD fl, DDBLTFX *fx) {
        G_;
        Surf *src = (Surf *)s;
        if (!src) {
            if (!(fl & DDBLT_COLORFILL) || !fx) return 0;
            return Fill(dr, fx->dwFillColor);
        }
        if (kind == PRIMARY) { if (src->kind == BACK) { Present9(); FrameLimit(); } return 0; }
        return Copy(dr, src, sr);
    }
    HRESULT Fill(const RECT *r, DWORD c) {
        if (kind == PRIMARY || kind == DEPTH) return 0;
        if (kind == BACK) {
            if (!EnsureDevice() || !EnsureScene()) return 0; FlushBatch();
            RECT q = { 0, 0, sceneW, sceneH };
            if (r) q = { (LONG)Rnd(r->left * disp.sx), (LONG)Rnd(r->top * disp.sy), (LONG)Rnd(r->right * disp.sx), (LONG)Rnd(r->bottom * disp.sy) };
            q.right = std::min<LONG>(q.right, sceneW); q.bottom = std::min<LONG>(q.bottom, sceneH);
            if (q.right > q.left && q.bottom > q.top) dev->ColorFill(msSurf ? msSurf : sceneSurf, &q, c | 0xff000000);
            return 0;
        }
        if (kind == TEXTURE && to->rt) { IDirect3DSurface9 *t; if (to->tex && SUCCEEDED(to->tex->GetSurfaceLevel(0, &t))) { FlushBatch(); dev->ColorFill(t, r, c); t->Release(); } return 0; }
        DDSURFACEDESC2 d; d.dwSize = sizeof d; RECT q = { 0, 0, w, h }; if (r) q = *r;
        if (FAILED(Lock(&q, &d, 0, 0))) return 0;
        for (int y = 0; y < q.bottom - q.top; y++) {
            BYTE *p = (BYTE *)d.lpSurface + y * d.lPitch;
            if (Bpp(fmt) == 4) for (int x = 0; x < q.right - q.left; x++) ((DWORD *)p)[x] = c;
            else for (int x = 0; x < q.right - q.left; x++) ((WORD *)p)[x] = (WORD)c;
        }
        Unlock(&q); return 0;
    }
    HRESULT Copy(const RECT *dr, Surf *src, const RECT *sr) {
        RECT a = { 0, 0, src->w, src->h }, b = { 0, 0, w, h }; if (sr) a = *sr; if (dr) b = *dr;
        DDSURFACEDESC2 s, d; s.dwSize = d.dwSize = sizeof d;
        if (Bpp(src->fmt) != Bpp(fmt)) return 0x80070057;
        if (FAILED(src->Lock(&a, &s, DDLOCK_READONLY, 0))) return 0x80004005;
        if (SUCCEEDED(Lock(&b, &d, DDLOCK_WRITEONLY, 0))) {
            int bw = b.right - b.left, bh = b.bottom - b.top, aw = a.right - a.left, ah = a.bottom - a.top;
            for (int y = 0; y < bh; y++) {
                BYTE *q = (BYTE *)d.lpSurface + y * d.lPitch, *p = (BYTE *)s.lpSurface + (bh ? y * ah / bh : 0) * s.lPitch;
                if (aw == bw) memcpy(q, p, bw * Bpp(fmt));
                else if (Bpp(fmt) == 4) for (int x = 0; x < bw; x++) ((DWORD *)q)[x] = ((DWORD *)p)[x * aw / bw];
                else for (int x = 0; x < bw; x++) ((WORD *)q)[x] = ((WORD *)p)[x * aw / bw];
            }
            Unlock(&b);
        }
        src->Unlock(&a); return 0;
    }
    STDMETHOD(BltBatch)(dx7::LPDDBLTBATCH, DWORD, DWORD) { return E_UNSUP; }
    STDMETHOD(BltFast)(DWORD x, DWORD y, IDirectDrawSurface7 *s, LPRECT sr, DWORD) {
        G_; Surf *src = (Surf *)s; if (!src) return 0x80070057; RECT a = { 0, 0, src->w, src->h }; if (sr) a = *sr;
        RECT b = { (LONG)x, (LONG)y, (LONG)x + a.right - a.left, (LONG)y + a.bottom - a.top }; return Copy(&b, src, &a);
    }
    STDMETHOD(DeleteAttachedSurface)(DWORD, IDirectDrawSurface7 *s) { if (s && depth == (Surf *)s) { depth = 0; s->Release(); } return 0; }
    STDMETHOD(EnumAttachedSurfaces)(void *, dx7::LPDDENUMSURFACESCALLBACK7) { return 0; }
    STDMETHOD(EnumOverlayZOrders)(DWORD, void *, dx7::LPDDENUMSURFACESCALLBACK7) { return E_UNSUP; }
    STDMETHOD(Flip)(IDirectDrawSurface7 *, DWORD) { { G_; Present9(); } FrameLimit(); return 0; }
    STDMETHOD(GetAttachedSurface)(DDSCAPS2 *c, IDirectDrawSurface7 **o) {
        *o = 0;
        if (kind == PRIMARY && back) { *o = back; back->AddRef(); return 0; }
        if (kind == BACK && (c->dwCaps & DDSCAPS_ZBUFFER) && depth) { *o = depth; depth->AddRef(); return 0; }
        if (kind == TEXTURE) {
            Surf *r = root ? root : this; size_t next = level; // mips[0] is level 1
            if (next < r->mips.size()) { *o = r->mips[next]; (*o)->AddRef(); return 0; }
        }
        return E_NOTFOUND7;
    }
    STDMETHOD(GetBltStatus)(DWORD) { return 0; }
    STDMETHOD(GetCaps)(DDSCAPS2 *c) { *c = caps; return 0; }
    STDMETHOD(GetClipper)(IDirectDrawClipper **) { return E_NOTFOUND7; }
    STDMETHOD(GetColorKey)(DWORD, dx7::LPDDCOLORKEY) { return E_NOTFOUND7; }
    STDMETHOD(GetDC)(HDC *) { return E_UNSUP; }
    STDMETHOD(GetFlipStatus)(DWORD) { return 0; }
    STDMETHOD(GetOverlayPosition)(LPLONG, LPLONG) { return E_UNSUP; }
    STDMETHOD(GetPalette)(dx7::LPDIRECTDRAWPALETTE *) { return E_NOTFOUND7; }
    STDMETHOD(GetPixelFormat)(DDPIXELFORMAT *p) { SetPF(*p, fmt); return 0; }
    STDMETHOD(GetSurfaceDesc)(DDSURFACEDESC2 *d) { FillDesc(d); return 0; }
    STDMETHOD(Initialize)(dx7::LPDIRECTDRAW, DDSURFACEDESC2 *) { return 0; }
    STDMETHOD(IsLost)() { return 0; }
    STDMETHOD(Lock)(LPRECT r, DDSURFACEDESC2 *d, DWORD fl, HANDLE) {
        G_;
        RECT q = { 0, 0, w, h }; if (r) q = *r;
        q.left = std::max<LONG>(q.left, 0); q.top = std::max<LONG>(q.top, 0); q.right = std::min<LONG>(q.right, w); q.bottom = std::min<LONG>(q.bottom, h);
        if (q.right <= q.left || q.bottom <= q.top) return 0x80070057;
        FillDesc(d); d->dwFlags |= DDSD_LPSURFACE; lockRc = q; lockFlags = fl;
        if (kind == BACK || kind == PRIMARY) {
            if (backBits.size() != (size_t)w * h) backBits.assign(w * h, 0);
            if (!(fl & DDLOCK_WRITEONLY) && !skipFrame) ReadBack();
            d->lPitch = w * 4; d->lpSurface = &backBits[q.top * w + q.left]; return 0;
        }
        if (kind == PLAIN) { d->lPitch = Pitch(); d->lpSurface = &bits[q.top * Pitch() + q.left * Bpp(fmt)]; return 0; }
        if (kind == TEXTURE && to->tex && !to->rt) {
            if (!(fl & DDLOCK_READONLY)) for (int i = 0; i < 8; i++) if (dTex[i] == to->tex) { FlushBatch(); break; } // draws that wait still need the old picture
            D3DLOCKED_RECT lr; HRESULT hr = (to->sys ? to->sys : to->tex)->LockRect(level, &lr, r ? &q : 0, (fl & DDLOCK_READONLY) ? D3DLOCK_READONLY : 0);
            if (FAILED(hr)) { Log("texture lock failed %08lx", hr); return 0x80004005; }
            d->lPitch = lr.Pitch; d->lpSurface = lr.pBits; return 0;
        }
        return 0x80004005;
    }
    STDMETHOD(ReleaseDC)(HDC) { return E_UNSUP; }
    STDMETHOD(Restore)() { return 0; }
    STDMETHOD(SetClipper)(IDirectDrawClipper *) { return 0; }
    STDMETHOD(SetColorKey)(DWORD, dx7::LPDDCOLORKEY) { return 0; }
    STDMETHOD(SetOverlayPosition)(LONG, LONG) { return E_UNSUP; }
    STDMETHOD(SetPalette)(dx7::LPDIRECTDRAWPALETTE) { return 0; }
    STDMETHOD(Unlock)(LPRECT) {
        G_;
        if (kind == TEXTURE && to->tex && !to->rt) {
            if (!to->sys) { to->tex->UnlockRect(level); return 0; }
            to->sys->UnlockRect(level); if (lockFlags & DDLOCK_READONLY) return 0;
            bool whole = !lockRc.left && !lockRc.top && lockRc.right == w && lockRc.bottom == h; POINT pt = { lockRc.left, lockRc.top }; IDirect3DSurface9 *a = 0, *b = 0; HRESULT hr = to->sys->GetSurfaceLevel(level, &a);
            if (SUCCEEDED(hr)) hr = to->tex->GetSurfaceLevel(level, &b); if (SUCCEEDED(hr)) { hr = dev->UpdateSurface(a, whole ? 0 : &lockRc, b, whole ? 0 : &pt); if (FAILED(hr) && !whole) hr = dev->UpdateSurface(a, 0, b, 0); }
            if (a) a->Release(); if (b) b->Release(); if (FAILED(hr)) { static int n; if (n++ < 5) Log("texture upload failed %08lx (%dx%d level %d fmt %d)", hr, to->w, to->h, level, to->fmt); } return 0;
        }
        if (kind == BACK && !(lockFlags & DDLOCK_READONLY) && !skipFrame) WriteBack(&lockRc);
        return 0;
    }
    STDMETHOD(UpdateOverlay)(LPRECT, IDirectDrawSurface7 *, LPRECT, DWORD, dx7::LPDDOVERLAYFX) { return E_UNSUP; }
    STDMETHOD(UpdateOverlayDisplay)(DWORD) { return E_UNSUP; }
    STDMETHOD(UpdateOverlayZOrder)(DWORD, IDirectDrawSurface7 *) { return E_UNSUP; }
    STDMETHOD(GetDDInterface)(void **) { return E_UNSUP; }
    STDMETHOD(PageLock)(DWORD) { return 0; }
    STDMETHOD(PageUnlock)(DWORD) { return 0; }
    STDMETHOD(SetSurfaceDesc)(DDSURFACEDESC2 *, DWORD) { return E_UNSUP; }
    STDMETHOD(SetPrivateData)(REFGUID, void *, DWORD, DWORD) { return 0; }
    STDMETHOD(GetPrivateData)(REFGUID, void *, LPDWORD) { return E_NOTFOUND7; }
    STDMETHOD(FreePrivateData)(REFGUID) { return 0; }
    STDMETHOD(GetUniquenessValue)(LPDWORD v) { *v = 1; return 0; }
    STDMETHOD(ChangeUniquenessValue)() { return 0; }
    STDMETHOD(SetPriority)(DWORD) { return 0; }
    STDMETHOD(GetPriority)(LPDWORD p) { *p = 0; return 0; }
    STDMETHOD(SetLOD)(DWORD) { return 0; }
    STDMETHOD(GetLOD)(LPDWORD p) { *p = 0; return 0; }
    // IDirectDrawGammaControl
    STDMETHOD(GetGammaRamp)(DWORD, dx7::LPDDGAMMARAMP r) { memcpy(r, gammaRamp, sizeof gammaRamp); return 0; }
    STDMETHOD(SetGammaRamp)(DWORD, dx7::LPDDGAMMARAMP r) {
        G_; if (memcmp(gammaRamp, r, sizeof gammaRamp)) {
            memcpy(gammaRamp, r, sizeof gammaRamp); gammaDirty = true; gammaIdentity = true;
            for (int c = 0; c < 3; c++) for (int i = 0; i < 256; i++) if (abs((gammaRamp[c][i] >> 8) - i) > 1) gammaIdentity = false;
        }
        return 0;
    }
};

// ---------------------------------------------------------------- device management
int DisplayMode() { return g_hooked && disp.fullscreen ? cfg.mode : BORDERLESS; }
static bool Exclusive() { return DisplayMode() == EXCLUSIVE && cfg.d3dExclusive; }
bool OwnExclusive() { return DisplayMode() == EXCLUSIVE && !cfg.d3dExclusive; }
static bool monitorSwitched; int g_reset; volatile LONG g_beat; struct InReset { InReset() { g_reset++; } ~InReset() { g_reset--; g_beat++; } };
void RequestLayout() { G_; sceneDirty = layoutDirty = true; }
void GetDesktopSize(int &w, int &h) {
    HMONITOR m = disp.hwnd ? MonitorFromWindow(disp.hwnd, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXA mi; mi.cbSize = sizeof mi; GetMonitorInfoA(m, &mi);
    if (monitorSwitched || (dev && !pp.Windowed)) { DEVMODEA dm; memset(&dm, 0, sizeof dm); dm.dmSize = sizeof dm; if (EnumDisplaySettingsA(mi.szDevice, ENUM_REGISTRY_SETTINGS, &dm) && dm.dmPelsWidth) { w = dm.dmPelsWidth; h = dm.dmPelsHeight; return; } } // the monitor is in the mode of the game now
    w = mi.rcMonitor.right - mi.rcMonitor.left; h = mi.rcMonitor.bottom - mi.rcMonitor.top;
}
void RequestSceneResize() { G_; sceneDirty = true; }
void RequestDeviceReset() { G_; if (dev) deviceLost = true; } // rebuilt by the next BeginScene

template <class T> static void SafeRelease(T *&p) { if (p) { p->Release(); p = 0; } }

static IDirect3DIndexBuffer9 *ib; static UINT ibPos; static const UINT IB_SIZE = 262144;

struct KeepFpu { unsigned short cw; KeepFpu() { __asm__ volatile("fnstcw %0" : "=m"(cw)); } ~KeepFpu() { __asm__ volatile("fldcw %0" : : "m"(cw)); } }; // Direct3D changes the rounding mode, the engine relies on its own

// ---------------------------------------------------------------- what the device has now
// The engine sets the same states again and again. Only real changes go to Direct3D, everything below has to use these functions.
static DWORD dRs[256], dTss[8][33], dSmp[8][14], dFvf; static bool kRs[256], kTss[8][33], kSmp[8][14], kTex[8], kMat[15]; static D3DMATRIX dMat[15];
static IDirect3DVertexBuffer9 *dVb; static UINT dStride; static IDirect3DIndexBuffer9 *dIb;
static void Forget() { memset(kRs, 0, sizeof kRs); memset(kTss, 0, sizeof kTss); memset(kSmp, 0, sizeof kSmp); memset(kTex, 0, sizeof kTex); memset(kMat, 0, sizeof kMat); dFvf = 0; dVb = 0; dIb = 0; } // after a reset
static inline void SetRS(DWORD s, DWORD v) { if (cfg.optimize && kRs[s] && dRs[s] == v) return; kRs[s] = true; dRs[s] = v; dev->SetRenderState((D3DRENDERSTATETYPE)s, v); }
static inline void SetTSS(DWORD s, DWORD t, DWORD v) { if (cfg.optimize && kTss[s][t] && dTss[s][t] == v) return; kTss[s][t] = true; dTss[s][t] = v; dev->SetTextureStageState(s, (D3DTEXTURESTAGESTATETYPE)t, v); }
static inline void SetSamp(DWORD s, DWORD t, DWORD v) { if (cfg.optimize && kSmp[s][t] && dSmp[s][t] == v) return; kSmp[s][t] = true; dSmp[s][t] = v; dev->SetSamplerState(s, (D3DSAMPLERSTATETYPE)t, v); }
static inline void SetTex(DWORD s, IDirect3DBaseTexture9 *t) { if (cfg.optimize && kTex[s] && dTex[s] == t) return; kTex[s] = true; dTex[s] = t; dev->SetTexture(s, t); }
static inline void SetFvf(DWORD f) { if (cfg.optimize && dFvf == f) return; dFvf = f; dev->SetFVF(f); }
static inline void SetVb(IDirect3DVertexBuffer9 *b, UINT stride) { if (cfg.optimize && dVb == b && dStride == stride) return; dVb = b; dStride = stride; dev->SetStreamSource(0, b, 0, stride); }
static inline void SetIb(IDirect3DIndexBuffer9 *b) { if (cfg.optimize && dIb == b) return; dIb = b; dev->SetIndices(b); }

// One large vertex buffer for everything the engine draws, filled from front to back. Nothing in use is ever overwritten, so nobody has to wait for the graphics card.
static IDirect3DVertexBuffer9 *ring; static UINT ringSize, ringPos, ringGen = 1;
static void *RingLock(UINT stride, UINT n, UINT &first) {
    UINT bytes = stride * n; if (!ring || bytes > ringSize) {
        FlushBatch(); if (ring) { SetVb(0, 0); ring->Release(); ring = 0; } ringSize = std::max<UINT>(4u << 20, bytes); ringGen++; ringPos = ringSize;
        if (FAILED(dev->CreateVertexBuffer(ringSize, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &ring, 0))) { ring = 0; return 0; }
    }
    UINT at = (ringPos + stride - 1) / stride * stride; DWORD fl = D3DLOCK_NOOVERWRITE; if (at + bytes > ringSize) { FlushBatch(); at = 0; fl = D3DLOCK_DISCARD; ringGen++; }
    void *p; if (FAILED(ring->Lock(at, bytes, &p, fl))) return 0; ringPos = at + bytes; first = at / stride; return p;
}

static void DropOwnBuffers();
static void ReleaseDefaultPool() {
    FlushBatch();
    if (dev) { dev->SetStreamSource(0, 0, 0, 0); dev->SetIndices(0); for (int i = 0; i < 8; i++) dev->SetTexture(i, 0); Forget();
        if (pp.hDeviceWindow) { IDirect3DSurface9 *bb; if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) { dev->SetRenderTarget(0, bb); bb->Release(); } dev->SetDepthStencilSurface(0); } }
    SafeRelease(sceneSurf); SafeRelease(sceneTex); SafeRelease(msSurf); SafeRelease(depthSurf); SafeRelease(ib); SafeRelease(ring); ringGen++; DropOwnBuffers();
    for (auto t : rtTextures) SafeRelease(t->tex);
    sceneDirty = true;
}
static void RecreateRTTextures() {
    for (auto t : rtTextures) if (!t->tex) dev->CreateTexture(t->w, t->h, 1, D3DUSAGE_RENDERTARGET, t->fmt, D3DPOOL_DEFAULT, &t->tex, 0);
}
// exclusive mode: the chosen resolution if the monitor has it, otherwise the smallest mode it fits in, otherwise the desktop
static void PickMode(int &w, int &h, int &hz) {
    int ww = g_wantW > 0 ? g_wantW : disp.logW, wh = g_wantH > 0 ? g_wantH : disp.logH, dw, dh; GetDesktopSize(dw, dh); w = dw; h = dh; hz = 0;
    D3DDISPLAYMODE m; int n = d3d->GetAdapterModeCount(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8); auto mode = [&](int i) { return SUCCEEDED(d3d->EnumAdapterModes(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8, i, &m)); };
    for (int i = 0; i < n; i++) if (mode(i)) {
        int mw = m.Width, mh = m.Height; if (mw == ww && mh == wh) { w = mw; h = mh; break; }
        if (mw >= ww && mh >= wh && mw <= dw && mh <= dh && (LONGLONG)mw * mh < (LONGLONG)w * h) { w = mw; h = mh; }
    }
    for (int i = 0; i < n; i++) if (mode(i) && (int)m.Width == w && (int)m.Height == h && hz != deskHz && ((int)m.RefreshRate == deskHz || (int)m.RefreshRate > hz)) hz = m.RefreshRate; // the rate of the desktop, or the best there is
}
static int exHz;
// Exclusive mode without Direct3D: its own version loses the graphics device with every Alt+Tab, and getting it back sometimes ends in a black screen.
// The monitor is switched by us and the picture is a window that covers it, so no other program can take the device away. (A change of resolution can still cost it once; TryRestore() handles that.)
void SwitchMonitor(bool on) {
    static int cw, ch, chz; int w = 0, h = 0, hz = 0, dw, dh; if (on) { if (!d3d) return; PickMode(w, h, hz); GetDesktopSize(dw, dh); if (w == dw && h == dh) on = false; }
    if (on ? monitorSwitched && w == cw && h == ch && hz == chz : !monitorSwitched) return;
    MONITORINFOEXA mi; mi.cbSize = sizeof mi; GetMonitorInfoA(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi); InReset r;
    if (!on) { LONG e = ChangeDisplaySettingsExA(mi.szDevice, 0, 0, 0, 0); monitorSwitched = false; Log("monitor: back to the desktop resolution%s", e ? " failed" : ""); return; }
    DEVMODEA dm; memset(&dm, 0, sizeof dm); dm.dmSize = sizeof dm; dm.dmPelsWidth = w; dm.dmPelsHeight = h; dm.dmBitsPerPel = 32; dm.dmDisplayFrequency = hz; dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | (hz ? DM_DISPLAYFREQUENCY : 0);
    LONG e = ChangeDisplaySettingsExA(mi.szDevice, &dm, 0, CDS_FULLSCREEN, 0); // Windows undoes this by itself when the game ends, whatever the reason
    if (!e) { monitorSwitched = true; cw = w; ch = h; chz = hz; } Log("monitor: %dx%d %d Hz%s", w, h, hz, e ? " refused, the picture is scaled to the desktop" : "");
}
static void FillPP() {
    memset(&pp, 0, sizeof pp);
    pp.Windowed = !Exclusive(); pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = disp.hwnd; pp.BackBufferCount = 1;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.BackBufferWidth = disp.winW; pp.BackBufferHeight = disp.winH; if (!pp.Windowed) pp.FullScreen_RefreshRateInHz = exHz;
    pp.PresentationInterval = cfg.vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
}
static void UpdateWindowSize() {
    if (Exclusive()) { PickMode(disp.winW, disp.winH, exHz); return; }
    RECT r; if (disp.hwnd && GetClientRect(disp.hwnd, &r) && r.right > 0 && r.bottom > 0) { disp.winW = r.right; disp.winH = r.bottom; }
    if (!disp.winW) GetDesktopSize(disp.winW, disp.winH);
}
static D3DDISPLAYMODEEX *ModeEx() { static D3DDISPLAYMODEEX m; if (pp.Windowed) return 0; m = { sizeof m, pp.BackBufferWidth, pp.BackBufferHeight, pp.FullScreen_RefreshRateInHz, pp.BackBufferFormat, D3DSCANLINEORDERING_PROGRESSIVE }; return &m; }
static HRESULT ResetDevice() {
    DWORD t = GetTickCount(); HRESULT hr = isEx ? ((IDirect3DDevice9Ex *)dev)->ResetEx(&pp, ModeEx()) : dev->Reset(&pp); t = GetTickCount() - t; if (t > 1000) Log("rebuilding the device took %lu ms", t); return hr;
}
static HRESULT NewDevice(DWORD flags) {
    if (isEx) return ((IDirect3D9Ex *)d3d)->CreateDeviceEx(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, disp.hwnd, flags | D3DCREATE_MULTITHREADED, &pp, ModeEx(), (IDirect3DDevice9Ex **)&dev);
    return d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, disp.hwnd, flags | D3DCREATE_MULTITHREADED, &pp, &dev);
}
// textures the processor writes to: managed, or dynamic with 9Ex
static HRESULT NewTex(int w, int h, IDirect3DTexture9 **t) { return dev->CreateTexture(w, h, 1, isEx ? D3DUSAGE_DYNAMIC : 0, D3DFMT_A8R8G8B8, isEx ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED, t, 0); }
static HRESULT DoReset() { // needs ReleaseDefaultPool() first
    InReset r; FillPP(); HRESULT hr = ResetDevice();
    if (FAILED(hr) && hr != D3DERR_DEVICELOST && Exclusive()) { Log("exclusive mode %dx%d %d Hz failed %08lx, using a borderless window", disp.winW, disp.winH, exHz, hr); cfg.mode = BORDERLESS; layoutDirty = true; UpdateWindowSize(); FillPP(); hr = ResetDevice(); }
    return hr;
}
// Puts the window where the display mode wants it and works out the size of the picture
static void PlaceWindow() {
    if (!disp.hwnd || IsIconic(disp.hwnd)) return; bool own = OwnExclusive(); if (own) SwitchMonitor(!dev || EngineActive() != 0); else SwitchMonitor(false); bool win = DisplayMode() == WINDOWED, top = !Exclusive() && (GetWindowLongA(disp.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST); LONG old = GetWindowLongA(disp.hwnd, GWL_STYLE), st = win ? WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE : WS_POPUP | WS_VISIBLE;
    MONITORINFO mi = { sizeof mi }; GetMonitorInfoA(MonitorFromWindow(disp.hwnd, Exclusive() || own ? MONITOR_DEFAULTTOPRIMARY : MONITOR_DEFAULTTONEAREST), &mi); RECT r, t = mi.rcMonitor; GetWindowRect(disp.hwnd, &r);
    if (Exclusive() || own) { mi.cbSize = sizeof mi; GetMonitorInfoA(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi); t = mi.rcMonitor; } // the main monitor
    if (win) {
        int w = g_wantW > 0 ? g_wantW : disp.logW, h = g_wantH > 0 ? g_wantH : disp.logH; RECT f = { 0, 0, 0, 0 }, c, &a = mi.rcWork; AdjustWindowRect(&f, st, FALSE); int fw = f.right - f.left, fh = f.bottom - f.top;
        float k = std::min(1.0f, std::min((a.right - a.left - fw) / (float)w, (a.bottom - a.top - fh) / (float)h)); w = (int)Rnd(w * k); h = (int)Rnd(h * k); // the whole window has to fit on the screen
        GetClientRect(disp.hwnd, &c); if ((old & WS_CAPTION) == WS_CAPTION && c.right == w && c.bottom == h && !top) return; // leave it where the player moved it
        t.left = a.left + (a.right - a.left - w - fw) / 2; t.top = a.top + (a.bottom - a.top - h - fh) / 2; t.right = t.left + w + fw; t.bottom = t.top + h + fh;
    } else if (EqualRect(&r, &t) && (old & WS_CAPTION) != WS_CAPTION && !top) return; // the engine creates it "always on top", that would cover other programs
    SetWindowLongA(disp.hwnd, GWL_STYLE, st); SetWindowPos(disp.hwnd, Exclusive() ? HWND_TOP : HWND_NOTOPMOST, t.left, t.top, t.right - t.left, t.bottom - t.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}
static void Layout() {
    layoutDirty = false; KeepFpu keep; if (!disp.logW || !disp.logH) return;
    if (dev && !pp.Windowed && !Exclusive()) { ReleaseDefaultPool(); pp.Windowed = TRUE; pp.FullScreen_RefreshRateInHz = 0; HRESULT hr; { InReset r; hr = ResetDevice(); } if (FAILED(hr)) { deviceLost = true; Log("leaving exclusive mode failed %08lx", hr); } else RecreateRTTextures(); } // gives the monitor back first
    PlaceWindow(); int w = disp.logW, h = disp.logH, pw = g_wantW, ph = g_wantH; if (!g_hooked || pw <= 0 || ph <= 0) { pw = w; ph = h; }
    if (DisplayMode() == WINDOWED) { UpdateWindowSize(); pw = disp.winW; ph = disp.winH; }
    // fit the engine picture into the chosen resolution, keeping its aspect ratio
    float k = std::min((float)pw / w, (float)ph / h); disp.physW = Rnd(w * k); disp.physH = Rnd(h * k); if (abs(disp.physW - pw) <= 2) disp.physW = pw; if (abs(disp.physH - ph) <= 2) disp.physH = ph;
    disp.sx = (float)disp.physW / w; disp.sy = (float)disp.physH / h; sceneDirty = true;
}
static void ReadDefaults() {
    for (int i = 0; i < 256; i++) rsDef[i] = 0;
    static const BYTE used[] = { 7,8,9,14,15,16,19,20,22,23,24,25,26,27,28,29,34,35,36,37,38,48,52,53,54,55,56,57,58,59,60,128,129,130,131,132,133,134,135,136,137,139,140,141,142,143,145,146,147,148,151,152,195 };
    for (BYTE u : used) { rsUse[u] = true; dev->GetRenderState((D3DRENDERSTATETYPE)u, &rsDef[u]); }
    rsDef[D3DRS_ZENABLE] = TRUE;
    for (int s = 0; s < 8; s++) {
        for (int t = 1; t < 33; t++) dev->GetTextureStageState(s, (D3DTEXTURESTAGESTATETYPE)t, &tssDef[s][t]);
        for (int t = 1; t < 14; t++) dev->GetSamplerState(s, (D3DSAMPLERSTATETYPE)t, &smpDef[s][t]);
    }
}
static void ResetStates() {
    memcpy(rsCur, rsDef, sizeof rsCur); memcpy(tssCur, tssDef, sizeof tssCur); memcpy(smpCur, smpDef, sizeof smpCur);
    memset(rs7, 0, sizeof rs7); for (int i = 0; i < 256; i++) if (rsUse[i] && i != 195) rs7[i] = rsDef[i];
    rs7[4] = 1; memset(tss7, 0, sizeof tss7);
    for (int s = 0; s < 8; s++) { for (int t = 1; t < 12; t++) tss7[s][t] = tssDef[s][t]; tss7[s][12] = tss7[s][13] = tss7[s][14] = 1; tss7[s][16] = tss7[s][17] = 1; tss7[s][18] = 1; tss7[s][21] = 1; tss7[s][24] = 0; }
    memset(matSet, 0, sizeof matSet); memset(lightSet, 0, sizeof lightSet); memset(lightOn, 0, sizeof lightOn); matlSet = false; memset(boundTex, 0, sizeof boundTex); curRT = 0;
}
static bool EnsureDevice() {
    if (dev && !deviceLost) return true;
    if (!disp.hwnd) return false;
    KeepFpu keep;
    if (!dev) {
        InReset r; UpdateWindowSize(); FillPP();
        d3d->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps9);
        DWORD vp = (caps9.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT) ? D3DCREATE_HARDWARE_VERTEXPROCESSING : D3DCREATE_SOFTWARE_VERTEXPROCESSING;
        HRESULT hr = NewDevice(vp);
        if (FAILED(hr) && Exclusive()) { Log("exclusive mode %dx%d %d Hz failed %08lx, using a borderless window", disp.winW, disp.winH, exHz, hr); cfg.mode = BORDERLESS; Layout(); UpdateWindowSize(); FillPP(); hr = NewDevice(vp); }
        if (FAILED(hr)) { Log("CreateDevice %dx%d failed %08lx, trying software vertex processing", disp.winW, disp.winH, hr); FillPP(); hr = NewDevice(D3DCREATE_SOFTWARE_VERTEXPROCESSING); }
        if (FAILED(hr)) { Log("CreateDevice failed %08lx", hr); dev = 0; return false; }
        static const char *const names[] = { "borderless", "exclusive", "windowed" }; Log("Direct3D 9%s device created, %s %dx%d, vsync %d", isEx ? "Ex" : "", names[DisplayMode()], disp.winW, disp.winH, cfg.vsync);
        // without a frame rate limit the game keeps the graphics card completely busy: let other programs go first
        if (auto prio = (LONG(WINAPI *)(HANDLE, int))GetProcAddress(GetModuleHandleA("gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass")) { LONG st = prio(GetCurrentProcess(), 1 /* below normal */); if (st) Log("graphics priority unchanged (%08lx)", st); }
        D3DLOCKED_RECT lr;
        NewTex(1, 1, &whiteTex); if (whiteTex && SUCCEEDED(whiteTex->LockRect(0, &lr, 0, 0))) { *(DWORD *)lr.pBits = 0xffffffff; whiteTex->UnlockRect(0); }
        NewTex(256, 1, &lutTex);
        if (FAILED(dev->CreatePixelShader((const DWORD *)ps_gamma, &psGamma))) { psGamma = 0; Log("gamma shader unavailable"); }
        ReadDefaults(); ResetStates(); Forget(); StartWatchdog();
    }
    return true;
}
static bool TryRestore() {
    if (!dev) return true;
    KeepFpu keep;
    if (isEx && !deviceLost) { // nothing gets lost with Alt+Tab, so there is nothing to wait for
        if (!exReset || g_focusMsg || IsIconic(disp.hwnd) || GetForegroundWindow() != disp.hwnd) return true;
        exReset = false; ReleaseDefaultPool(); if (layoutDirty) Layout(); UpdateWindowSize(); HRESULT hr = DoReset(); if (FAILED(hr)) { Log("ResetEx failed %08lx", hr); deviceLost = true; return false; } RecreateRTTextures(); Log("picture restored"); return true;
    }
    HRESULT hr = dev->TestCooperativeLevel(); static HRESULT told;
    if (hr == D3DERR_DEVICELOST) { if (!deviceLost || told != hr) Log("device lost"); told = hr; deviceLost = true; return false; }
    if (hr == D3DERR_DEVICENOTRESET || deviceLost) {
        if (g_focusMsg || (disp.hwnd && IsIconic(disp.hwnd))) { deviceLost = true; return false; } // a full screen device rebuilt for a minimized window stays black
        ReleaseDefaultPool(); if (layoutDirty) Layout(); UpdateWindowSize(); hr = DoReset();
        if (FAILED(hr)) { if (told != hr) Log("Reset failed %08lx, trying again", hr); told = hr; deviceLost = true; return false; }
        told = 0; deviceLost = false; RecreateRTTextures(); Log("device restored");
    }
    return true;
}
static void CheckWindow() { // window size changed (or first frame after a mode change)?
    if (!dev) return; KeepFpu keep; int ow = disp.winW, oh = disp.winH; UpdateWindowSize();
    if ((int)pp.BackBufferWidth != disp.winW || (int)pp.BackBufferHeight != disp.winH || !pp.Windowed != Exclusive()) {
        ReleaseDefaultPool(); HRESULT hr = DoReset(); if (FAILED(hr)) { deviceLost = true; Log("Reset failed %08lx", hr); } else RecreateRTTextures();
        Log("window %dx%d -> %dx%d%s", ow, oh, disp.winW, disp.winH, pp.Windowed ? "" : ", exclusive");
    }
}
static bool EnsureScene() {
    if (!sceneDirty && sceneSurf) return true; if (deviceLost || (disp.hwnd && IsIconic(disp.hwnd))) return false;
    FlushBatch(); if (layoutDirty) Layout(); CheckWindow(); if (layoutDirty) { Layout(); CheckWindow(); } if (deviceLost) return false;
    int w = disp.physW, h = disp.physH;
    if (w > (int)caps9.MaxTextureWidth) w = caps9.MaxTextureWidth;
    if (h > (int)caps9.MaxTextureHeight) h = caps9.MaxTextureHeight;
    dev->SetRenderTarget(0, 0); { IDirect3DSurface9 *bb; if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) { dev->SetRenderTarget(0, bb); bb->Release(); } } dev->SetDepthStencilSurface(0);
    for (int i = 0; i < 2; i++) SetTex(i, 0); ringGen++; // the scale of the interface may change
    SafeRelease(sceneSurf); SafeRelease(sceneTex); SafeRelease(msSurf); SafeRelease(depthSurf);
    HRESULT hr = dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &sceneTex, 0);
    if (FAILED(hr)) { // out of video memory: fall back to the window size
        Log("scene %dx%d failed %08lx", w, h, hr); w = std::min(w, disp.winW); h = std::min(h, disp.winH);
        hr = dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &sceneTex, 0); if (FAILED(hr)) return false;
    }
    sceneTex->GetSurfaceLevel(0, &sceneSurf);
    msType = D3DMULTISAMPLE_NONE;
    for (int a = cfg.aa; a >= 2; a /= 2) {
        if (SUCCEEDED(d3d->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, TRUE, (D3DMULTISAMPLE_TYPE)a, 0)) &&
            SUCCEEDED(d3d->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_D24S8, TRUE, (D3DMULTISAMPLE_TYPE)a, 0)) &&
            SUCCEEDED(dev->CreateRenderTarget(w, h, D3DFMT_X8R8G8B8, (D3DMULTISAMPLE_TYPE)a, 0, FALSE, &msSurf, 0))) { msType = (D3DMULTISAMPLE_TYPE)a; break; }
    }
    static const D3DFORMAT df[] = { D3DFMT_D24S8, D3DFMT_D24X8, D3DFMT_D16 };
    for (D3DFORMAT f : df) if (SUCCEEDED(dev->CreateDepthStencilSurface(w, h, f, msType, 0, FALSE, &depthSurf, 0))) { depthFmt = f; break; }
    sceneW = w; sceneH = h; disp.sx = (float)w / disp.logW; disp.sy = (float)h / disp.logH; sceneDirty = false;
    IDirect3DSurface9 *rt = msSurf ? msSurf : sceneSurf; dev->SetRenderTarget(0, rt); dev->SetDepthStencilSurface(depthSurf); dev->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff000000, 1, 0);
    Log("scene %dx%d, engine/UI %dx%d (x%.3f), AA %d, screen %dx%d", w, h, disp.logW, disp.logH, disp.sx, (int)msType, disp.winW, disp.winH);
    ApplyAll(); return true;
}
static void BindTarget() {
    FlushBatch();
    if (curRT && curRT->to && curRT->to->tex) { IDirect3DSurface9 *t; if (SUCCEEDED(curRT->to->tex->GetSurfaceLevel(0, &t))) { dev->SetRenderTarget(0, t); t->Release(); } dev->SetDepthStencilSurface(0); }
    else { dev->SetRenderTarget(0, msSurf ? msSurf : sceneSurf); dev->SetDepthStencilSurface(depthSurf); }
}
static void Resolve() { FlushBatch(); if (msSurf && sceneSurf) dev->StretchRect(msSurf, 0, sceneSurf, 0, D3DTEXF_NONE); }

static bool ReadBack() {
    if (!EnsureDevice() || !EnsureScene()) return false;
    Resolve(); IDirect3DSurface9 *small = 0, *sys = 0; bool ok = false;
    if (SUCCEEDED(dev->CreateRenderTarget(disp.logW, disp.logH, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &small, 0)) &&
        SUCCEEDED(dev->StretchRect(sceneSurf, 0, small, 0, D3DTEXF_LINEAR)) &&
        SUCCEEDED(dev->CreateOffscreenPlainSurface(disp.logW, disp.logH, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, 0)) && SUCCEEDED(dev->GetRenderTargetData(small, sys))) {
        D3DLOCKED_RECT lr; if (SUCCEEDED(sys->LockRect(&lr, 0, D3DLOCK_READONLY))) {
            for (int y = 0; y < disp.logH; y++) memcpy(&backBits[y * disp.logW], (BYTE *)lr.pBits + y * lr.Pitch, disp.logW * 4);
            sys->UnlockRect(); ok = true;
        }
    }
    SafeRelease(small); SafeRelease(sys); return ok;
}
static void WriteBack(const RECT *r) {
    if (!EnsureDevice() || !EnsureScene()) return; FlushBatch();
    static IDirect3DSurface9 *sys = 0; static int sw, sh; // system memory: survives a device reset
    IDirect3DSurface9 *def = 0;
    if (!sys || sw != disp.logW || sh != disp.logH) { SafeRelease(sys); sw = disp.logW; sh = disp.logH; dev->CreateOffscreenPlainSurface(sw, sh, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, 0); }
    if (!sys) return; D3DLOCKED_RECT lr;
    if (FAILED(sys->LockRect(&lr, 0, 0))) return;
    for (int y = r->top; y < r->bottom; y++) memcpy((BYTE *)lr.pBits + y * lr.Pitch + r->left * 4, &backBits[y * disp.logW + r->left], (r->right - r->left) * 4);
    sys->UnlockRect();
    POINT pt = { r->left, r->top }; RECT q = { (LONG)Rnd(r->left * disp.sx), (LONG)Rnd(r->top * disp.sy), (LONG)Rnd(r->right * disp.sx), (LONG)Rnd(r->bottom * disp.sy) };
    q.right = std::min<LONG>(q.right, sceneW); q.bottom = std::min<LONG>(q.bottom, sceneH);
    for (int t = 0; t < 2; t++) { // plain surface first, render target if the driver cannot stretch from it
        HRESULT hr = t ? dev->CreateRenderTarget(sw, sh, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &def, 0) : dev->CreateOffscreenPlainSurface(sw, sh, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &def, 0);
        if (SUCCEEDED(hr)) { hr = dev->UpdateSurface(sys, r, def, &pt); if (SUCCEEDED(hr)) hr = dev->StretchRect(def, r, sceneSurf, &q, D3DTEXF_LINEAR); }
        SafeRelease(def); if (SUCCEEDED(hr)) break;
    }
    if (msSurf) dev->StretchRect(sceneSurf, 0, msSurf, 0, D3DTEXF_NONE);
}

// ---------------------------------------------------------------- final picture
void DestRect(RECT &r) { // scene inside the window, keeping the aspect ratio
    int W = disp.winW, H = disp.winH; float aw = (float)disp.logW, ah = (float)disp.logH; if (!disp.fullscreen) { r = { 0, 0, W, H }; return; }
    float k = std::min(W / aw, H / ah); int w = (int)Rnd(aw * k), h = (int)Rnd(ah * k);
    if (abs(w - W) <= 2) w = W; if (abs(h - H) <= 2) h = H;
    r.left = (W - w) / 2; r.top = (H - h) / 2; r.right = r.left + w; r.bottom = r.top + h;
}
struct TLV { float x, y, z, rhw; DWORD c; float u, v; };
static void Quad(float x0, float y0, float x1, float y1, DWORD c) {
    TLV q[4] = { { x0 - .5f, y0 - .5f, 0, 1, c, 0, 0 }, { x1 - .5f, y0 - .5f, 0, 1, c, 1, 0 }, { x0 - .5f, y1 - .5f, 0, 1, c, 0, 1 }, { x1 - .5f, y1 - .5f, 0, 1, c, 1, 1 } };
    SetFvf(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1); dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(TLV)); dVb = 0;
}
static void DrawCursor(const RECT &r) {
    if (!g_cursor.valid || g_cursor.w <= 0 || g_cursor.h <= 0 || g_cursor.w > 256 || g_cursor.h > 256 || !g_cursor.pix) return;
    static DWORD lastSum; static int cw, ch; int n = g_cursor.w * g_cursor.h; DWORD sum = 2166136261u; for (int i = 0; i < n; i++) sum = (sum ^ g_cursor.pix[i]) * 16777619u;
    if (!cursorTex || cw != g_cursor.w || ch != g_cursor.h) { SafeRelease(cursorTex); cw = g_cursor.w; ch = g_cursor.h; lastSum = ~sum; if (FAILED(NewTex(cw, ch, &cursorTex))) return; }
    if (sum != lastSum) { D3DLOCKED_RECT lr; if (SUCCEEDED(cursorTex->LockRect(0, &lr, 0, 0))) { for (int y = 0; y < ch; y++) memcpy((BYTE *)lr.pBits + y * lr.Pitch, g_cursor.pix + y * cw, cw * 4); cursorTex->UnlockRect(0); lastSum = sum; } }
    float kx = (float)(r.right - r.left) / disp.logW, ky = (float)(r.bottom - r.top) / disp.logH;
    float x = r.left + g_cursor.x * kx, y = r.top + g_cursor.y * ky; if (kx == 1.0f && ky == 1.0f) { x = floorf(x + .5f); y = floorf(y + .5f); }
    SetTex(0, cursorTex); SetRS(D3DRS_ALPHABLENDENABLE, TRUE); SetRS(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); SetRS(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    Quad(x, y, x + cw * kx, y + ch * ky, 0xffffffff);
}
// ---------------------------------------------------------------- frame rate limit
static void FrameLimit() { // called without the lock, right after the picture was handed over
    static LONGLONG freq, next; static HANDLE timer; static bool hires; int lim = g_loading ? 0 : InMenu() ? cfg.fpsMenu : cfg.fps; if (lim <= 0) { next = 0; return; } lim = std::max(10, std::min(lim, 1000));
    LARGE_INTEGER t; if (!freq) {
        QueryPerformanceFrequency(&t); freq = t.QuadPart; auto cr = (HANDLE(WINAPI *)(void *, LPCWSTR, DWORD, DWORD))GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateWaitableTimerExW");
        if (cr) timer = cr(0, 0, 2 /* high resolution, Windows 10 1803+ */, 0x1f0003); hires = timer != 0; if (!hires) { auto tp = (UINT(WINAPI *)(UINT))GetProcAddress(LoadLibraryA("winmm.dll"), "timeBeginPeriod"); if (tp) tp(1); }
    }
    LONGLONG per = freq / lim; QueryPerformanceCounter(&t); LONGLONG now = t.QuadPart; if (!next || now - next > per) next = now; // too late: do not try to catch up
    for (;;) {
        LONGLONG left = next - now; if (left <= 0) break; LONGLONG us = left * 1000000 / freq;
        if (hires && us > 700) { LARGE_INTEGER d; d.QuadPart = -(us - 500) * 10; if (SetWaitableTimer(timer, &d, 0, 0, 0, FALSE)) WaitForSingleObject(timer, 100); else Sleep(0); }
        else if (us > 2500) Sleep((DWORD)(us / 1000 - 1)); else YieldProcessor();
        QueryPerformanceCounter(&t); now = t.QuadPart;
    }
    next += per;
}
static void FpsLog() { if (cfg.log < 2) return; static DWORD t0; static int n; DWORD t = GetTickCount(); n++; if (t - t0 >= 5000) { Log("%.1f fps%s", n * 1000.0 / (t - t0), InMenu() ? " (menu)" : ""); t0 = t; n = 0; } }
// 9Ex says with every picture whether it can be seen. Windows brings the full screen back by itself; only if that does not happen while the game is in front, the device is rebuilt.
static void AfterPresentEx(HRESULT hr) {
    static HRESULT last; static DWORD since, done; DWORD now = GetTickCount(); if (hr != last) { Log("Present: %s", hr == S_PRESENT_OCCLUDED ? "covered" : hr == S_PRESENT_MODE_CHANGED ? "the screen mode has changed" : SUCCEEDED(hr) ? "visible" : "failed"); if (FAILED(hr)) Log("  %08lx", hr); last = hr; since = now; }
    if (!pp.Windowed && GetForegroundWindow() == disp.hwnd && !IsIconic(disp.hwnd)) { // the engine brings its window back in the size of the desktop; without a rebuilt device nobody else corrects that
        static DWORD tried; RECT r; MONITORINFO mi = { sizeof mi }; GetMonitorInfoA(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi); int W = pp.BackBufferWidth, H = pp.BackBufferHeight;
        if (GetWindowRect(disp.hwnd, &r) && (r.left != mi.rcMonitor.left || r.top != mi.rcMonitor.top || r.right - r.left != W || r.bottom - r.top != H) && now - tried > 200) { tried = now; Log("window %ldx%ld put back to %dx%d", r.right - r.left, r.bottom - r.top, W, H); InReset x; SetWindowPos(disp.hwnd, 0, mi.rcMonitor.left, mi.rcMonitor.top, W, H, SWP_NOZORDER | SWP_NOACTIVATE); }
    }
    if (FAILED(hr)) { deviceLost = true; return; } if (hr != S_PRESENT_MODE_CHANGED && (hr != S_PRESENT_OCCLUDED || pp.Windowed)) return;
    if (GetForegroundWindow() != disp.hwnd || IsIconic(disp.hwnd)) { since = now; return; }
    if (now - since > (hr == S_PRESENT_OCCLUDED ? 1500u : 300u) && now - done > 3000) { done = now; exReset = true; }
}
static void Present9() {
    if (!EnsureDevice() || !EnsureScene()) { Sleep(10); return; }
    if (skipFrame) { g_cursor.valid = false; return; }
    static bool in; if (in) return; in = true;
    HooksPerFrame();
    Resolve();
    IDirect3DSurface9 *bb = 0; dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb); dev->SetRenderTarget(0, bb); dev->SetDepthStencilSurface(0); if (bb) bb->Release();
    D3DVIEWPORT9 v = { 0, 0, (DWORD)disp.winW, (DWORD)disp.winH, 0, 1 }; dev->SetViewport(&v); dev->Clear(0, 0, D3DCLEAR_TARGET, 0xff000000, 1, 0);
    if (SUCCEEDED(dev->BeginScene())) {
        RECT r; DestRect(r); bool exact = r.right - r.left == sceneW && r.bottom - r.top == sceneH;
        static const DWORD st[][2] = { { D3DRS_ZENABLE, 0 }, { D3DRS_ZWRITEENABLE, 0 }, { D3DRS_ALPHABLENDENABLE, 0 }, { D3DRS_ALPHATESTENABLE, 0 }, { D3DRS_FOGENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_LIGHTING, 0 }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SHADEMODE, D3DSHADE_GOURAUD }, { D3DRS_STENCILENABLE, 0 }, { D3DRS_SPECULARENABLE, 0 }, { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_DITHERENABLE, 0 }, { D3DRS_WRAP0, 0 }, { D3DRS_COLORWRITEENABLE, 15 } };
        for (auto &s : st) SetRS(s[0], s[1]);
        static const DWORD ts[][2] = { { 1, D3DTOP_MODULATE }, { 2, D3DTA_TEXTURE }, { 3, D3DTA_DIFFUSE }, { 4, D3DTOP_MODULATE }, { 5, D3DTA_TEXTURE }, { 6, D3DTA_DIFFUSE }, { 11, 0 }, { 24, 0 } };
        for (auto &s : ts) SetTSS(0, s[0], s[1]);
        SetTSS(1, D3DTSS_COLOROP, D3DTOP_DISABLE); SetTSS(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        for (int s = 0; s < 2; s++) { SetSamp(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); SetSamp(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); DWORD f = (s == 0 && !exact) ? D3DTEXF_LINEAR : D3DTEXF_POINT; SetSamp(s, D3DSAMP_MAGFILTER, f); SetSamp(s, D3DSAMP_MINFILTER, f); SetSamp(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE); }
        if (gammaDirty && lutTex) { D3DLOCKED_RECT lr; if (SUCCEEDED(lutTex->LockRect(0, &lr, 0, 0))) { for (int i = 0; i < 256; i++) ((DWORD *)lr.pBits)[i] = 0xff000000 | (gammaRamp[0][i] >> 8) << 16 | (gammaRamp[1][i] >> 8) << 8 | (gammaRamp[2][i] >> 8); lutTex->UnlockRect(0); } gammaDirty = false; }
        bool g = !gammaIdentity && psGamma; SetTex(0, sceneTex); SetTex(1, 0); if (g) { SetTex(1, lutTex); dev->SetPixelShader(psGamma); }
        Quad((float)r.left, (float)r.top, (float)r.right, (float)r.bottom, 0xffffffff);
        if (g) { dev->SetPixelShader(0); SetTex(1, 0); }
        SetSamp(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); SetSamp(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        DrawCursor(r); dev->EndScene();
    }
    g_cursor.valid = false;
    if (cfg.log > 1) { static int fr; if (++fr % 100 == 0) { Log("frame %d", fr); if (cfg.log == 3) deviceLost = true; } }
    FpsLog(); DWORD presentStart = GetTickCount(); HRESULT hr = dev->Present(0, 0, 0, 0); lastPresent = GetTickCount(); frameCost = lastPresent - frameStart; if (hr == D3DERR_DEVICELOST) deviceLost = true;
    if (frameCost > 1500 && lastPresent - presentStart > 1000) Log("showing a picture took %lu ms", lastPresent - presentStart);
    if (isEx) AfterPresentEx(hr);
    ApplyAll(); in = false;
}

// ---------------------------------------------------------------- state application
static DWORD Aniso(int s, int t, DWORD v) { if (cfg.aniso > 1 && s < 4) { if (t == D3DSAMP_MINFILTER && v == D3DTEXF_LINEAR) return D3DTEXF_ANISOTROPIC; if (t == D3DSAMP_MAXANISOTROPY) return std::min<DWORD>(cfg.aniso, caps9.MaxAnisotropy); } return v; }
static bool uiFilter;
static void SetUiFilter(bool on) { if (on == uiFilter) return; uiFilter = on; Note(0x2000 | D3DSAMP_MAGFILTER); Note(0x2000 | D3DSAMP_MINFILTER); }
static void ApplyViewport() {
    if (!vp7.dwWidth || !vp7.dwHeight) return; D3DVIEWPORT9 v; v.MinZ = vp7.dvMinZ; v.MaxZ = vp7.dvMaxZ;
    if (curRT) { v.X = vp7.dwX; v.Y = vp7.dwY; v.Width = std::min<DWORD>(vp7.dwWidth, curRT->w - v.X); v.Height = std::min<DWORD>(vp7.dwHeight, curRT->h - v.Y); }
    else {
        int x0 = Rnd(vp7.dwX * disp.sx), y0 = Rnd(vp7.dwY * disp.sy), x1 = Rnd((vp7.dwX + vp7.dwWidth) * disp.sx), y1 = Rnd((vp7.dwY + vp7.dwHeight) * disp.sy);
        x1 = std::min(x1, sceneW); y1 = std::min(y1, sceneH); if (x1 <= x0 || y1 <= y0) return; v.X = x0; v.Y = y0; v.Width = x1 - x0; v.Height = y1 - y0;
    }
    FlushBatch(); dev->SetViewport(&v);
}
static D3DTRANSFORMSTATETYPE MatType(int i) { return i == 0 ? D3DTS_WORLD : i == 1 ? D3DTS_VIEW : i == 2 ? D3DTS_PROJECTION : (D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + i - 3); }
static int MatIndex(DWORD s) { return s == 1 ? 0 : s == 2 ? 1 : s == 3 ? 2 : (s >= 16 && s < 24) ? (int)s - 16 + 3 : -1; }
static void SetXf(int i, const D3DMATRIX *m) { if (cfg.optimize && kMat[i] && !memcmp(&dMat[i], m, 64)) return; kMat[i] = true; dMat[i] = *m; dev->SetTransform(MatType(i), m); }
static const D3DMATRIX identM = { { { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 } } };
static void NoteAll();
static void ApplyAll() {
    if (!dev || deviceLost || !sceneSurf) return;
    BindTarget(); NoteAll();
    for (int i = 0; i < 16; i++) if (lightSet[i]) { dev->SetLight(i, &lights[i]); dev->LightEnable(i, lightOn[i]); }
    if (matlSet) dev->SetMaterial(&material);
    dev->SetPixelShader(0); dev->SetVertexShader(0); ApplyViewport();
}

// The engine's settings are only noted (rsCur, tssCur...) and compared with the device when something is drawn: it often switches a dozen of them off and on again in between.
enum { Q_RS = 0, Q_TSS = 0x1000, Q_SAMP = 0x2000, Q_TEX = 0x3000, Q_MAT = 0x4000, Q_END = 0x4100 };
static WORD queue[1024]; static int queued; static bool noted[Q_END];
static void Note(int id) { if (!noted[id]) { noted[id] = true; queue[queued++] = (WORD)id; } }
static void Sync() {
    bool all = !cfg.optimize;
    if (texGone) { texGone = false; for (int i = 0; i < 8; i++) Note(Q_TEX | i); } // released, perhaps by the loading thread
    for (int k = 0; k < queued; k++) {
        int id = queue[k], s = (id >> 8) & 15, t = id & 255; noted[id] = false;
        switch (id & 0xf000) {
        case Q_RS: if (all || !kRs[t] || dRs[t] != rsCur[t]) { FlushBatch(); SetRS(t, rsCur[t]); } break;
        case Q_TSS: if (all || !kTss[s][t] || dTss[s][t] != tssCur[s][t]) { FlushBatch(); SetTSS(s, t, tssCur[s][t]); } break;
        case Q_SAMP: { DWORD v = uiFilter && !s && (t == D3DSAMP_MAGFILTER || t == D3DSAMP_MINFILTER) ? (DWORD)D3DTEXF_LINEAR : Aniso(s, t, smpCur[s][t]); if (all || !kSmp[s][t] || dSmp[s][t] != v) { FlushBatch(); SetSamp(s, t, v); } break; }
        case Q_TEX: { IDirect3DBaseTexture9 *x = boundTex[t] && boundTex[t]->tex ? boundTex[t]->tex : whiteTex; if (all || !kTex[t] || dTex[t] != x) { FlushBatch(); SetTex(t, x); } break; }
        case Q_MAT: { const D3DMATRIX *m = matSet[t] ? &mats[t] : &identM; if (all || !kMat[t] || memcmp(&dMat[t], m, 64)) { FlushBatch(); SetXf(t, m); } break; }
        }
    }
    queued = 0;
}
static void NoteAll() {
    for (int i = 0; i < 256; i++) if (rsUse[i]) Note(Q_RS | i);
    for (int s = 0; s < 8; s++) { for (int t = 1; t <= 11; t++) Note(Q_TSS | s << 8 | t); for (int t = 22; t <= 24; t++) Note(Q_TSS | s << 8 | t); for (int t = 1; t <= 10; t++) Note(Q_SAMP | s << 8 | t); Note(Q_TEX | s); }
    for (int i = 0; i < 11; i++) Note(Q_MAT | i);
}
// Draws that follow each other with the same settings are handed over as one. Snow, sparks and text come in pieces of two triangles.
enum { BATCH = 49152 }; static WORD batch[BATCH]; static int batched; static UINT batchBase, batchMax;
static bool Indices(const WORD *ix, DWORD ni, UINT &first) {
    if (!ib) { if (FAILED(dev->CreateIndexBuffer(IB_SIZE * 2, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &ib, 0))) return false; ibPos = IB_SIZE; }
    DWORD lf = D3DLOCK_NOOVERWRITE; if (ibPos + ni > IB_SIZE) { ibPos = 0; lf = D3DLOCK_DISCARD; }
    void *p; if (FAILED(ib->Lock(ibPos * 2, ni * 2, &p, lf))) return false; memcpy(p, ix, ni * 2); ib->Unlock(); SetIb(ib); first = ibPos; ibPos += ni; return true;
}
static void FlushBatch() {
    if (!batched) return; UINT n = batched, i; batched = 0; if (dev && ring && Indices(batch, n, i)) dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, batchBase, 0, batchMax, i, n / 3);
}
// PerformanceOptimizations=0: every draw goes to Direct3D as the engine sends it, from a buffer of its own or straight from memory
static void DrawPlain(DWORD type, DWORD fvf, UINT stride, IDirect3DVertexBuffer9 *vb, const void *mem, UINT first, UINT n, const WORD *ix, UINT ni, UINT prims) {
    Sync(); SetFvf(fvf); D3DPRIMITIVETYPE t = (D3DPRIMITIVETYPE)type; UINT i;
    if (!vb) { if (ix) dev->DrawIndexedPrimitiveUP(t, 0, n, prims, ix, D3DFMT_INDEX16, mem, stride); else dev->DrawPrimitiveUP(t, prims, mem, stride); dVb = 0; dIb = 0; return; }
    SetVb(vb, stride); if (!ix) dev->DrawPrimitive(t, first, prims); else if (Indices(ix, ni, i)) dev->DrawIndexedPrimitive(t, first, 0, n, i, prims);
}
static void Draw(DWORD type, DWORD fvf, UINT stride, UINT first, UINT n, const WORD *ix, UINT ni, UINT prims) { // vertices are in the ring already
    Sync(); if (dFvf != fvf || dVb != ring || dStride != stride) { FlushBatch(); SetFvf(fvf); SetVb(ring, stride); }
    if (type < 4 || prims * 3 > BATCH) { FlushBatch(); UINT i; if (!ix) dev->DrawPrimitive((D3DPRIMITIVETYPE)type, first, prims); else if (Indices(ix, ni, i)) dev->DrawIndexedPrimitive((D3DPRIMITIVETYPE)type, first, 0, n, i, prims); return; }
    if (batched && (first < batchBase || first + n - batchBase > 65535 || batched + prims * 3 > BATCH)) FlushBatch(); if (!batched) { batchBase = first; batchMax = 0; }
    UINT o = first - batchBase; batchMax = std::max(batchMax, o + n); WORD *q = batch + batched; batched += prims * 3; auto V = [&](UINT i) { return (WORD)(o + (ix ? ix[i] : i)); };
    if (type == 4) { if (ix) for (UINT i = 0; i < prims * 3; i++) q[i] = (WORD)(o + ix[i]); else for (UINT i = 0; i < prims * 3; i++) q[i] = (WORD)(o + i); }
    else if (type == 5) for (UINT i = 0; i < prims; i++, q += 3) { q[0] = V(i); q[1] = V(i + 1 + (i & 1)); q[2] = V(i + 2 - (i & 1)); } // the first corner and the direction stay as they were
    else for (UINT i = 0; i < prims; i++, q += 3) { q[0] = V(i + 1); q[1] = V(i + 2); q[2] = V(0); }
}

// ---------------------------------------------------------------- vertex buffers
static UINT FvfStride(DWORD f) {
    UINT s = 0; switch (f & 0xe) { case 2: s = 12; break; case 4: s = 16; break; case 6: s = 16; break; case 8: s = 20; break; case 10: s = 24; break; case 12: s = 28; break; case 14: s = 32; break; }
    if (f & 0x10) s += 12; if (f & 0x20) s += 4; if (f & 0x40) s += 4; if (f & 0x80) s += 4;
    int n = (f >> 8) & 15; for (int i = 0; i < n; i++) { static const int c[4] = { 8, 12, 16, 4 }; s += c[(f >> (16 + i * 2)) & 3]; } return s;
}
static void ScaleTL(BYTE *dst, const BYTE *src, UINT n, UINT stride) { // never reads dst, it can be video memory
    if (!Scaled()) { memcpy(dst, src, n * stride); return; } float sx = disp.sx, sy = disp.sy;
    for (UINT i = 0; i < n; i++, dst += stride, src += stride) { const float *q = (const float *)src; float *p = (float *)dst; p[0] = (q[0] + .5f) * sx - .5f; p[1] = (q[1] + .5f) * sy - .5f; memcpy(p + 2, q + 2, stride - 8); }
}
struct VB7; static std::vector<VB7 *> vbs; // only those with a buffer of their own
struct VB7 : IDirect3DVertexBuffer7 {
    LONG refs = 1; dx7::D3DVERTEXBUFFERDESC desc; UINT stride; BYTE *mem; UINT lo = 0, hi = 0, at = 0, gen = 0; IDirect3DVertexBuffer9 *own = 0;
    VB7(const dx7::D3DVERTEXBUFFERDESC &d) : desc(d) { stride = FvfStride(d.dwFVF); mem = (BYTE *)VirtualAlloc(0, stride * d.dwNumVertices + 64, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }
    virtual ~VB7() { DropOwn(); VirtualFree(mem, 0, MEM_RELEASE); }
    void DropOwn() { if (!own) return; if (dVb == own) dVb = 0; own->Release(); own = 0; gen = 0; vbs.erase(std::remove(vbs.begin(), vbs.end(), this), vbs.end()); }
    bool TL() const { return (desc.dwFVF & 0xe) == 4; }
    bool UploadOwn(UINT a, UINT n) { // the same with a buffer of its own; gen = 0: the engine has changed everything
        UINT b = a + n; if (b > desc.dwNumVertices || !n) return false;
        if (!own) { if (FAILED(dev->CreateVertexBuffer(stride * desc.dwNumVertices, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &own, 0))) { own = 0; return false; } vbs.push_back(this); gen = 0; }
        bool fresh = !gen; if (!fresh && a >= lo && b <= hi) return true;
        void *p; if (FAILED(own->Lock(a * stride, n * stride, &p, fresh ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE))) return false;
        if (TL()) ScaleTL((BYTE *)p, mem + a * stride, n, stride); else memcpy(p, mem + a * stride, n * stride); own->Unlock();
        if (fresh || a > hi || b < lo) { lo = a; hi = b; } else { lo = std::min(lo, a); hi = std::max(hi, b); } gen = 1; return true;
    }
    int Upload(UINT a, UINT n) { // copies the used range to the shared buffer unless it is still there; returns its first vertex
        UINT b = a + n; if (b > desc.dwNumVertices || !n) return -1; if (gen == ringGen && a >= lo && b <= hi) return at + a - lo;
        UINT first; void *p = RingLock(stride, n, first); if (!p) return -1; if (TL()) ScaleTL((BYTE *)p, mem + a * stride, n, stride); else memcpy(p, mem + a * stride, n * stride);
        ring->Unlock(); lo = a; hi = b; at = first; gen = ringGen; return first;
    }
    STDMETHOD(QueryInterface)(REFIID, void **o) { *o = this; AddRef(); return 0; }
    STDMETHOD_(ULONG, AddRef)() { return InterlockedIncrement(&refs); }
    STDMETHOD_(ULONG, Release)() { G_; LONG r = InterlockedDecrement(&refs); if (!r) delete this; return r; }
    STDMETHOD(Lock)(DWORD fl, void **p, LPDWORD sz) { G_; if (!(fl & (DDLOCK_NOOVERWRITE | DDLOCK_READONLY))) gen = 0; *p = mem; if (sz) *sz = stride * desc.dwNumVertices; return 0; }
    STDMETHOD(Unlock)() { return 0; }
    STDMETHOD(ProcessVertices)(DWORD op, DWORD di, DWORD n, IDirect3DVertexBuffer7 *src, DWORD si, IDirect3DDevice7 *, DWORD) {
        G_; VB7 *s = (VB7 *)src; if (di + n > desc.dwNumVertices || si + n > s->desc.dwNumVertices) return 0x80070057;
        D3DMATRIX id = identM, a = matSet[0] ? mats[0] : id, b = matSet[1] ? mats[1] : id, c = matSet[2] ? mats[2] : id, t, m;
        auto mul = [](const D3DMATRIX &x, const D3DMATRIX &y) { D3DMATRIX r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i][j] = x.m[i][0] * y.m[0][j] + x.m[i][1] * y.m[1][j] + x.m[i][2] * y.m[2][j] + x.m[i][3] * y.m[3][j]; return r; };
        t = mul(a, b); m = mul(t, c);
        DWORD sf = s->desc.dwFVF, df = desc.dwFVF; UINT sOff = 12 + ((sf & 0x10) ? 12 : 0) + ((sf & 0x20) ? 4 : 0); // start of colours in the source
        for (DWORD i = 0; i < n; i++) {
            const BYTE *q = s->mem + (si + i) * s->stride; BYTE *o = mem + (di + i) * stride; const float *v = (const float *)q; float *w = (float *)o;
            float x = v[0] * m._11 + v[1] * m._21 + v[2] * m._31 + m._41, y = v[0] * m._12 + v[1] * m._22 + v[2] * m._32 + m._42, z = v[0] * m._13 + v[1] * m._23 + v[2] * m._33 + m._43, h = v[0] * m._14 + v[1] * m._24 + v[2] * m._34 + m._44;
            float r = h != 0 ? 1.0f / h : 1.0f;
            w[0] = vp7.dwX + (x * r + 1) * vp7.dwWidth * .5f; w[1] = vp7.dwY + (1 - y * r) * vp7.dwHeight * .5f; w[2] = vp7.dvMinZ + z * r * (vp7.dvMaxZ - vp7.dvMinZ); w[3] = r;
            const BYTE *sp = q + sOff; BYTE *dp = o + 16;
            if (df & 0x40) { *(DWORD *)dp = (sf & 0x40) ? *(const DWORD *)sp : 0xffffffff; dp += 4; } if (sf & 0x40) sp += 4;
            if (df & 0x80) { *(DWORD *)dp = (sf & 0x80) ? *(const DWORD *)sp : 0; dp += 4; } if (sf & 0x80) sp += 4;
            int nt = std::min((sf >> 8) & 15, (df >> 8) & 15); memcpy(dp, sp, nt * 8);
        }
        gen = 0; return 0;
    }
    STDMETHOD(GetVertexBufferDesc)(dx7::D3DVERTEXBUFFERDESC *d) { *d = desc; return 0; }
    STDMETHOD(Optimize)(IDirect3DDevice7 *, DWORD) { return 0; }
    STDMETHOD(ProcessVerticesStrided)(DWORD, DWORD, DWORD, dx7::LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, IDirect3DDevice7 *, DWORD) { return E_UNSUP; }
};

static void DropOwnBuffers() { while (!vbs.empty()) vbs.back()->DropOwn(); }

// ---------------------------------------------------------------- caps
static void FillCaps(dx7::D3DDEVICEDESC7 *d, bool tnl) {
    const D3DCAPS9 &c = caps9; memset(d, 0, sizeof *d);
    d->dwDevCaps = 0x00000010 | 0x20 | 0x40 | 0x100 | 0x200 | 0x400 | 0x800 | 0x1000 | 0x2000 | 0x4000 | 0x8000 | 0x80000 | (tnl ? 0x10000 : 0);
    auto prim = [&](dx7::D3DPRIMCAPS &p) {
        p.dwSize = sizeof p; p.dwMiscCaps = c.PrimitiveMiscCaps & 0x7f;
        p.dwRasterCaps = (c.RasterCaps & 0x3fffffff & ~0x04000000) | 0x40000 /*zbias*/ | 0x80 /*fog vertex*/ | 1 | 0x10;
        p.dwZCmpCaps = c.ZCmpCaps; p.dwSrcBlendCaps = c.SrcBlendCaps & 0x1fff; p.dwDestBlendCaps = c.DestBlendCaps & 0x1fff; p.dwAlphaCmpCaps = c.AlphaCmpCaps; p.dwShadeCaps = c.ShadeCaps | 0x0008 | 0x0200 | 0x4000 | 0x80000;
        p.dwTextureCaps = 0x1 | 0x4 | 0x8 | 0x80 | 0x400; // perspective, alpha, transparency, projected
        p.dwTextureFilterCaps = 0x3f | 0x100 | 0x200 | 0x10000 | 0x20000 | 0x1000000 | 0x2000000 | 0x400 | 0x4000000;
        p.dwTextureBlendCaps = 0xff; p.dwTextureAddressCaps = 0x1f;
    };
    prim(d->dpcLineCaps); prim(d->dpcTriCaps);
    d->dwDeviceRenderBitDepth = DDBD_16 | DDBD_32; d->dwDeviceZBufferBitDepth = DDBD_16 | DDBD_24 | DDBD_32;
    d->dwMinTextureWidth = d->dwMinTextureHeight = 1; d->dwMaxTextureWidth = std::min<DWORD>(c.MaxTextureWidth, 4096); d->dwMaxTextureHeight = std::min<DWORD>(c.MaxTextureHeight, 4096);
    d->dwMaxTextureRepeat = 8192; d->dwMaxTextureAspectRatio = 4096; d->dwMaxAnisotropy = c.MaxAnisotropy;
    d->dvGuardBandLeft = d->dvGuardBandTop = -32768; d->dvGuardBandRight = d->dvGuardBandBottom = 32768;
    d->dwStencilCaps = c.StencilCaps & 0xff; d->dwFVFCaps = 8 | 0x80000; d->dwTextureOpCaps = c.TextureOpCaps & 0x3ffffff;
    d->wMaxTextureBlendStages = (WORD)std::min<DWORD>(c.MaxTextureBlendStages, 8); d->wMaxSimultaneousTextures = (WORD)std::min<DWORD>(c.MaxSimultaneousTextures, 8);
    d->dwMaxActiveLights = std::min<DWORD>(c.MaxActiveLights, 8); d->dvMaxVertexW = 1e10f; d->deviceGUID = tnl ? dx7::IID_IDirect3DTnLHalDevice : dx7::IID_IDirect3DHALDevice;
    d->wMaxUserClipPlanes = 6; d->wMaxVertexBlendMatrices = 4; d->dwVertexProcessingCaps = 0x3f;
}

// ---------------------------------------------------------------- IDirect3DDevice7
struct D3D7Obj; struct DD7;
static Surf *g_back;
struct Device7 : IDirect3DDevice7 {
    LONG refs = 1; bool tnl; IDirect3D7 *owner; Surf *target;
    Device7(bool t, IDirect3D7 *o, Surf *s) : tnl(t), owner(o), target(s) {}
    virtual ~Device7() {}
    bool Ready() { return dev && !deviceLost && sceneSurf && !skipFrame; }
    STDMETHOD(QueryInterface)(REFIID, void **o) { *o = this; AddRef(); return 0; }
    STDMETHOD_(ULONG, AddRef)() { return InterlockedIncrement(&refs); }
    STDMETHOD_(ULONG, Release)() { G_; LONG r = InterlockedDecrement(&refs); if (!r) { curRT = 0; delete this; } return r; }
    STDMETHOD(GetCaps)(dx7::D3DDEVICEDESC7 *d) { FillCaps(d, tnl); return 0; }
    STDMETHOD(EnumTextureFormats)(dx7::LPD3DENUMPIXELFORMATSCALLBACK cb, void *ctx) {
        static const D3DFORMAT f[] = { D3DFMT_A8R8G8B8, D3DFMT_X8R8G8B8, D3DFMT_R5G6B5, D3DFMT_A1R5G5B5, D3DFMT_A4R4G4B4, D3DFMT_X1R5G5B5 };
        for (D3DFORMAT x : f) { DDPIXELFORMAT pf; SetPF(pf, x); if (cb(&pf, ctx) != 1) break; } return 0;
    }
    STDMETHOD(BeginScene)() {
        g_beat++; G_; if (!EnsureDevice() || !TryRestore() || !EnsureScene()) return E_LOST;
        // the loading bar is redrawn ~900 times; do not wait for the monitor each time
        DWORD now = GetTickCount(), gap = std::max<DWORD>(100, std::min<DWORD>(1500, frameCost * 8)); bool sk = g_loading && !curRT && now - lastPresent < gap; if (!sk && !curRT) frameStart = now; if (skipFrame && !sk) { skipFrame = false; ApplyAll(); } if (sk) { if (inScene) { FlushBatch(); dev->EndScene(); } inScene = false; skipFrame = true; return 0; }
        if (inScene) { FlushBatch(); dev->EndScene(); }
        BindTarget(); ApplyViewport(); inScene = SUCCEEDED(dev->BeginScene()); return inScene ? 0 : E_LOST;
    }
    STDMETHOD(EndScene)() { G_; if (!inScene) return 0; FlushBatch(); inScene = false; dev->EndScene(); return 0; }
    STDMETHOD(GetDirect3D)(IDirect3D7 **o) { *o = owner; owner->AddRef(); return 0; }
    STDMETHOD(SetRenderTarget)(IDirectDrawSurface7 *s, DWORD) {
        G_; Surf *t = (Surf *)s; target = t; curRT = (t && t->kind == TEXTURE) ? t : 0; if (!Ready()) return 0; BindTarget();
        vp7.dwX = vp7.dwY = 0; vp7.dwWidth = t->w; vp7.dwHeight = t->h; vp7.dvMinZ = 0; vp7.dvMaxZ = 1; ApplyViewport(); return 0;
    }
    STDMETHOD(GetRenderTarget)(IDirectDrawSurface7 **o) { *o = target; if (target) target->AddRef(); return 0; }
    STDMETHOD(Clear)(DWORD n, dx7::LPD3DRECT r, DWORD fl, DWORD c, float z, DWORD st) {
        G_; if (!Ready()) return 0; if (depthFmt != D3DFMT_D24S8) fl &= ~4u; if (curRT) fl &= 1; if (!fl) return 0; FlushBatch();
        std::vector<D3DRECT> v; for (DWORD i = 0; i < n && r; i++) { D3DRECT q = { r[i].x1, r[i].y1, r[i].x2, r[i].y2 }; if (Scaled()) q = { (LONG)Rnd(q.x1 * disp.sx), (LONG)Rnd(q.y1 * disp.sy), (LONG)Rnd(q.x2 * disp.sx), (LONG)Rnd(q.y2 * disp.sy) }; v.push_back(q); }
        dev->Clear((DWORD)v.size(), v.empty() ? 0 : v.data(), fl, c, z, st); return 0;
    }
    STDMETHOD(SetTransform)(dx7::D3DTRANSFORMSTATETYPE s, dx7::LPD3DMATRIX m) { int i = MatIndex(s); if (i < 0 || (matSet[i] && !memcmp(&mats[i], m, 64))) return 0; memcpy(&mats[i], m, 64); matSet[i] = true; Note(Q_MAT | i); return 0; }
    STDMETHOD(GetTransform)(dx7::D3DTRANSFORMSTATETYPE s, dx7::LPD3DMATRIX m) { G_; int i = MatIndex(s); memcpy(m, i >= 0 && matSet[i] ? &mats[i] : &identM, 64); return 0; }
    STDMETHOD(SetViewport)(dx7::LPD3DVIEWPORT7 v) { if (!memcmp(&vp7, v, sizeof vp7)) return 0; G_; vp7 = *v; if (Ready()) ApplyViewport(); return 0; }
    STDMETHOD(MultiplyTransform)(dx7::D3DTRANSFORMSTATETYPE s, dx7::LPD3DMATRIX m) {
        G_; int i = MatIndex(s); if (i < 0) return 0; const D3DMATRIX a = *(D3DMATRIX *)m, b = matSet[i] ? mats[i] : identM; for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { float t = 0; for (int k = 0; k < 4; k++) t += a.m[y][k] * b.m[k][x]; mats[i].m[y][x] = t; }
        matSet[i] = true; Note(Q_MAT | i); return 0;
    }
    STDMETHOD(GetViewport)(dx7::LPD3DVIEWPORT7 v) { *v = vp7; return 0; }
    STDMETHOD(SetMaterial)(dx7::LPD3DMATERIAL7 m) { G_; memcpy(&material, m, sizeof material); matlSet = true; FlushBatch(); if (Ready()) dev->SetMaterial(&material); return 0; }
    STDMETHOD(GetMaterial)(dx7::LPD3DMATERIAL7 m) { memcpy(m, &material, sizeof material); return 0; }
    STDMETHOD(SetLight)(DWORD i, dx7::LPD3DLIGHT7 l) { G_; if (i >= 16) { static bool w; if (!w) { w = true; Log("light %lu ignored", i); } return 0; } memcpy(&lights[i], l, sizeof lights[i]); lightSet[i] = true; FlushBatch(); if (Ready()) dev->SetLight(i, &lights[i]); return 0; }
    STDMETHOD(GetLight)(DWORD i, dx7::LPD3DLIGHT7 l) { if (i < 16) memcpy(l, &lights[i], sizeof lights[i]); return 0; }
    STDMETHOD(SetRenderState)(dx7::D3DRENDERSTATETYPE s_, DWORD v) {
        DWORD s = s_; if (s >= 256) return 0; rs7[s] = v;
        if (s == 47) { float b = -(float)v / 65536.0f; s = D3DRS_DEPTHBIAS; memcpy(&v, &b, 4); }
        if (!rsUse[s]) return 0; if (s == D3DRS_ZENABLE && v > 1) v = 1;
        if (rsCur[s] != v || !cfg.optimize) { rsCur[s] = v; Note(Q_RS | s); } return 0;
    }
    STDMETHOD(GetRenderState)(dx7::D3DRENDERSTATETYPE s, LPDWORD v) { *v = (DWORD)s < 256 ? rs7[s] : 0; return 0; }
    STDMETHOD(BeginStateBlock)() { return E_UNSUP; }
    STDMETHOD(EndStateBlock)(LPDWORD) { return E_UNSUP; }
    STDMETHOD(PreLoad)(IDirectDrawSurface7 *) { return 0; }
    static UINT Prims(DWORD t, DWORD n) { switch (t) { case 1: return n; case 2: return n / 2; case 3: return n ? n - 1 : 0; case 4: return n / 3; case 5: case 6: return n > 2 ? n - 2 : 0; } return 0; }
    // enlarged glyphs / atlas pieces: keep the bilinear filter inside the piece, otherwise neighbours bleed in
    static void InsetUV(DWORD fvf, BYTE *v, DWORD n, UINT st) {
        if (n != 4 || !(fvf & 0xf00) || !boundTex[0]) return; UINT o = 16 + ((fvf & 0x40) ? 4 : 0) + ((fvf & 0x80) ? 4 : 0);
        for (int a = 0; a < 2; a++) {
            float lo = 1e9f, hi = -1e9f, half = .5f / (a ? boundTex[0]->h : boundTex[0]->w); for (DWORD i = 0; i < 4; i++) { float t = ((float *)(v + i * st + o))[a]; lo = std::min(lo, t); hi = std::max(hi, t); }
            if (hi - lo <= half * 2.2f || lo < -.001f || hi > 1.001f) continue; float mid = (lo + hi) * .5f; bool l = lo > half * .5f, h = hi < 1 - half * .5f;
            for (DWORD i = 0; i < 4; i++) { float &t = ((float *)(v + i * st + o))[a]; if (t < mid) { if (l) t += half; } else if (h) t -= half; }
        }
    }
    const void *plain = 0;
    int Prep(DWORD fvf, const void *p, DWORD n, UINT st) {
        bool tl = (fvf & 0xe) == 4, sc = tl && Scaled(); if (sc) { static std::vector<BYTE> tmp; if (tmp.size() < n * st) tmp.resize(n * st + 4096); ScaleTL(tmp.data(), (const BYTE *)p, n, st); InsetUV(fvf, tmp.data(), n, st); p = tmp.data(); }
        if (!cfg.optimize) { SetUiFilter(sc); plain = p; return 0; }
        UINT first; void *q = RingLock(st, n, first); if (!q) return -1; memcpy(q, p, n * st); ring->Unlock(); SetUiFilter(sc); return first;
    }
    STDMETHOD(DrawPrimitive)(dx7::D3DPRIMITIVETYPE t, DWORD fvf, void *p, DWORD n, DWORD) { G_; UINT c = Prims(t, n), st = FvfStride(fvf); int f; if (!Ready() || !c || (f = Prep(fvf, p, n, st)) < 0) return 0; if (!cfg.optimize) { DrawPlain(t, fvf, st, 0, plain, 0, n, 0, 0, c); return 0; } Draw(t, fvf, st, f, n, 0, 0, c); return 0; }
    STDMETHOD(DrawIndexedPrimitive)(dx7::D3DPRIMITIVETYPE t, DWORD fvf, void *p, DWORD n, LPWORD ix, DWORD ni, DWORD) { G_; UINT c = Prims(t, ni), st = FvfStride(fvf); int f; if (!Ready() || !c || !n || ni > IB_SIZE || (f = Prep(fvf, p, n, st)) < 0) return 0; if (!cfg.optimize) { DrawPlain(t, fvf, st, 0, plain, 0, n, ix, ni, c); return 0; } Draw(t, fvf, st, f, n, ix, ni, c); return 0; }
    STDMETHOD(SetClipStatus)(dx7::LPD3DCLIPSTATUS) { return 0; }
    STDMETHOD(GetClipStatus)(dx7::LPD3DCLIPSTATUS) { return 0; }
    STDMETHOD(DrawPrimitiveStrided)(dx7::D3DPRIMITIVETYPE, DWORD, dx7::LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, DWORD) { return E_UNSUP; }
    STDMETHOD(DrawIndexedPrimitiveStrided)(dx7::D3DPRIMITIVETYPE, DWORD, dx7::LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, LPWORD, DWORD, DWORD) { return E_UNSUP; }
    HRESULT Plain(DWORD t, VB7 *b, DWORD start, DWORD n, const WORD *ix, DWORD ni, UINT c) { if (b->UploadOwn(start, n)) { SetUiFilter(b->TL() && Scaled()); DrawPlain(t, b->desc.dwFVF, b->stride, b->own, 0, start, n, ix, ni, c); } return 0; }
    STDMETHOD(DrawPrimitiveVB)(dx7::D3DPRIMITIVETYPE t, IDirect3DVertexBuffer7 *b_, DWORD start, DWORD n, DWORD) { G_; VB7 *b = (VB7 *)b_; UINT c = Prims(t, n); int f; if (!Ready() || !c) return 0; if (!cfg.optimize) return Plain(t, b, start, n, 0, 0, c); if ((f = b->Upload(start, n)) < 0) return 0; SetUiFilter(b->TL() && Scaled()); Draw(t, b->desc.dwFVF, b->stride, f, n, 0, 0, c); return 0; }
    STDMETHOD(DrawIndexedPrimitiveVB)(dx7::D3DPRIMITIVETYPE t, IDirect3DVertexBuffer7 *b_, DWORD start, DWORD n, LPWORD ix, DWORD ni, DWORD) { G_; VB7 *b = (VB7 *)b_; UINT c = Prims(t, ni); int f; if (!Ready() || !c || !n || ni > IB_SIZE) return 0; if (!cfg.optimize) return Plain(t, b, start, n, ix, ni, c); if ((f = b->Upload(start, n)) < 0) return 0; SetUiFilter(b->TL() && Scaled()); Draw(t, b->desc.dwFVF, b->stride, f, n, ix, ni, c); return 0; }
    STDMETHOD(ComputeSphereVisibility)(D3DVECTOR *, dx7::LPD3DVALUE, DWORD n, DWORD, LPDWORD r) { memset(r, 0, n * 4); return 0; }
    STDMETHOD(GetTexture)(DWORD, IDirectDrawSurface7 **o) { *o = 0; return E_UNSUP; }
    STDMETHOD(SetTexture)(DWORD s, IDirectDrawSurface7 *t) { if (s >= 8) return 0; Surf *x = (Surf *)t; if (cfg.optimize && boundTex[s] == (x ? x->to : 0)) return 0; G_; boundTex[s] = x ? x->to : 0; Note(Q_TEX | s); return 0; }
    STDMETHOD(GetTextureStageState)(DWORD s, dx7::D3DTEXTURESTAGESTATETYPE t, LPDWORD v) { *v = (s < 8 && (DWORD)t < 33) ? tss7[s][t] : 0; return 0; }
    void Samp(DWORD s, DWORD t, DWORD v) { if (smpCur[s][t] != v || !cfg.optimize) { smpCur[s][t] = v; Note(Q_SAMP | s << 8 | t); } }
    STDMETHOD(SetTextureStageState)(DWORD s, dx7::D3DTEXTURESTAGESTATETYPE t_, DWORD v) {
        DWORD t = t_; if (s >= 8 || t >= 33) return 0; tss7[s][t] = v;
        switch (t) {
        case 12: tss7[s][13] = tss7[s][14] = v; Samp(s, 1, v); Samp(s, 2, v); return 0; case 13: Samp(s, 1, v); return 0; case 14: Samp(s, 2, v); return 0; case 15: Samp(s, 4, v); return 0;
        case 16: Samp(s, 5, v == 1 ? 1 : v == 5 ? 3 : 2); return 0; case 17: Samp(s, 6, v > 3 ? 2 : v); return 0; case 18: Samp(s, 7, v > 3 ? 2 : v - 1); return 0;
        case 19: Samp(s, 8, v); return 0; case 20: Samp(s, 9, v); return 0; case 21: Samp(s, 10, v ? v : 1); return 0; }
        if (tssCur[s][t] != v || !cfg.optimize) { tssCur[s][t] = v; if (t <= 11 || (t >= 22 && t <= 24)) Note(Q_TSS | s << 8 | t); } return 0;
    }
    STDMETHOD(ValidateDevice)(LPDWORD p) { *p = 1; return 0; }
    STDMETHOD(ApplyStateBlock)(DWORD) { return E_UNSUP; }
    STDMETHOD(CaptureStateBlock)(DWORD) { return E_UNSUP; }
    STDMETHOD(DeleteStateBlock)(DWORD) { return E_UNSUP; }
    STDMETHOD(CreateStateBlock)(dx7::D3DSTATEBLOCKTYPE, LPDWORD) { return E_UNSUP; }
    STDMETHOD(Load)(IDirectDrawSurface7 *, LPPOINT, IDirectDrawSurface7 *, LPRECT, DWORD) { return E_UNSUP; }
    STDMETHOD(LightEnable)(DWORD i, BOOL on) { G_; if (i >= 16) return 0; lightOn[i] = on != 0; if (!lightSet[i]) { memset(&lights[i], 0, sizeof lights[i]); lights[i].Type = D3DLIGHT_DIRECTIONAL; lights[i].Direction.z = 1; lights[i].Diffuse.r = lights[i].Diffuse.g = lights[i].Diffuse.b = 1; lightSet[i] = true; } FlushBatch(); if (Ready()) dev->LightEnable(i, on); return 0; }
    STDMETHOD(GetLightEnable)(DWORD i, BOOL *o) { *o = i < 16 && lightOn[i]; return 0; }
    STDMETHOD(SetClipPlane)(DWORD i, dx7::D3DVALUE *p) { G_; if (i < 6) { memcpy(clipPlanes[i], p, 16); FlushBatch(); if (Ready()) dev->SetClipPlane(i, p); } return 0; }
    STDMETHOD(GetClipPlane)(DWORD i, dx7::D3DVALUE *p) { if (i < 6) memcpy(p, clipPlanes[i], 16); return 0; }
    STDMETHOD(GetInfo)(DWORD, void *, DWORD) { return 1; }
};

// ---------------------------------------------------------------- IDirect3D7 / IDirectDraw7 / clipper
struct Clip7 : IDirectDrawClipper {
    LONG refs = 1; HWND wnd = 0; virtual ~Clip7() {}
    STDMETHOD(QueryInterface)(REFIID, void **o) { *o = this; AddRef(); return 0; }
    STDMETHOD_(ULONG, AddRef)() { return InterlockedIncrement(&refs); }
    STDMETHOD_(ULONG, Release)() { LONG r = InterlockedDecrement(&refs); if (!r) delete this; return r; }
    STDMETHOD(GetClipList)(LPRECT, LPRGNDATA, LPDWORD) { return E_UNSUP; }
    STDMETHOD(GetHWnd)(HWND *h) { *h = wnd; return 0; }
    STDMETHOD(Initialize)(dx7::LPDIRECTDRAW, DWORD) { return 0; }
    STDMETHOD(IsClipListChanged)(BOOL *b) { *b = 0; return 0; }
    STDMETHOD(SetClipList)(LPRGNDATA, DWORD) { return 0; }
    STDMETHOD(SetHWnd)(DWORD, HWND h) { wnd = h; return 0; }
};
struct DD7 : IDirectDraw7, IDirect3D7 {
    LONG refs = 1; HWND hwnd = 0; virtual ~DD7() {}
    STDMETHOD(QueryInterface)(REFIID iid, void **o) {
        AddRef(); if (IsEqualGUID(iid, dx7::IID_IDirect3D7)) *o = static_cast<IDirect3D7 *>(this);
        else if (IsEqualGUID(iid, dx7::IID_IDirectDraw7) || IsEqualGUID(iid, IID_IUnknown)) *o = static_cast<IDirectDraw7 *>(this); else { Release(); *o = 0; return E_NOINTERFACE; } return 0;
    }
    STDMETHOD_(ULONG, AddRef)() { return InterlockedIncrement(&refs); }
    STDMETHOD_(ULONG, Release)() { LONG r = InterlockedDecrement(&refs); if (!r) delete this; return r; }
    // IDirectDraw7
    STDMETHOD(Compact)() { return 0; }
    STDMETHOD(CreateClipper)(DWORD, dx7::LPDIRECTDRAWCLIPPER *o, IUnknown *) { *o = new Clip7; return 0; }
    STDMETHOD(CreatePalette)(DWORD, LPPALETTEENTRY, dx7::LPDIRECTDRAWPALETTE *, IUnknown *) { return E_UNSUP; }
    STDMETHOD(CreateSurface)(DDSURFACEDESC2 *d, IDirectDrawSurface7 **o, IUnknown *) {
        G_; *o = 0; DWORD c = d->ddsCaps.dwCaps;
        if (c & DDSCAPS_PRIMARYSURFACE) {
            Surf *p = new Surf(PRIMARY); p->caps = d->ddsCaps; p->w = disp.logW; p->h = disp.logH;
            if (d->dwFlags & DDSD_BACKBUFFERCOUNT) { Surf *b = new Surf(BACK); b->caps.dwCaps = DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_LOCALVIDMEM; b->w = disp.logW; b->h = disp.logH; p->back = b; }
            else { p->w = GetSystemMetrics(SM_CXSCREEN); p->h = GetSystemMetrics(SM_CYSCREEN); }
            *o = p; return 0;
        }
        if (c & DDSCAPS_ZBUFFER) { Surf *z = new Surf(DEPTH); z->caps = d->ddsCaps; z->w = d->dwWidth; z->h = d->dwHeight; z->fmt = D3DFMT_D24S8; *o = z; return 0; }
        if (!(c & DDSCAPS_TEXTURE) && (c & DDSCAPS_3DDEVICE)) { // windowed back buffer
            Surf *b = new Surf(BACK); b->caps = d->ddsCaps; b->w = d->dwWidth; b->h = d->dwHeight; disp.fullscreen = false;
            disp.logW = disp.physW = b->w; disp.logH = disp.physH = b->h; disp.sx = disp.sy = 1; sceneDirty = true; *o = b; return 0;
        }
        D3DFORMAT f = (d->dwFlags & DDSD_PIXELFORMAT) ? FromPF(d->ddpfPixelFormat) : D3DFMT_X8R8G8B8; if (f == D3DFMT_UNKNOWN) { Log("unknown surface format"); return 0x88760218; }
        if (c & DDSCAPS_TEXTURE) {
            if (!EnsureDevice()) return 0x80004005;
            TexObj *t = new TexObj{ 0, (c & DDSCAPS_3DDEVICE) != 0, (int)d->dwWidth, (int)d->dwHeight, 1, f };
            if (!t->rt && (c & DDSCAPS_MIPMAP)) { int full = 1; for (int m = std::max(t->w, t->h); m > 1; m >>= 1) full++; t->levels = (d->dwFlags & DDSD_MIPMAPCOUNT) && d->dwMipMapCount ? std::min<int>(full, d->dwMipMapCount) : full; }
            HRESULT hr = t->rt ? dev->CreateTexture(t->w, t->h, 1, D3DUSAGE_RENDERTARGET, f, D3DPOOL_DEFAULT, &t->tex, 0) : dev->CreateTexture(t->w, t->h, t->levels, 0, f, isEx ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED, &t->tex, 0);
            if (SUCCEEDED(hr) && isEx && !t->rt) { hr = dev->CreateTexture(t->w, t->h, t->levels, 0, f, D3DPOOL_SYSTEMMEM, &t->sys, 0); if (FAILED(hr)) t->tex->Release(); }
            if (FAILED(hr)) { Log("texture %dx%d fmt %d levels %d failed %08lx", t->w, t->h, f, t->levels, hr); delete t; return 0x8876017C; }
            if (t->rt) { rtTextures.push_back(t); static int last; if (last != t->w) { last = t->w; Log("shadow texture %dx%d", t->w, t->h); } }
            Surf *r = 0; for (int i = 0; i < t->levels; i++) { Surf *s = new Surf(TEXTURE); s->caps = d->ddsCaps; if (i) { s->caps.dwCaps2 |= DDSCAPS2_MIPMAPSUBLEVEL; } s->to = t; s->level = i; s->w = std::max(1, t->w >> i); s->h = std::max(1, t->h >> i); s->fmt = f; if (!i) r = s; else { s->root = r; r->mips.push_back(s); } }
            *o = r; return 0;
        }
        Surf *s = new Surf(PLAIN); s->caps = d->ddsCaps; s->w = d->dwWidth; s->h = d->dwHeight; s->fmt = f; s->bits.assign(s->Pitch() * s->h + 16, 0); *o = s; return 0;
    }
    STDMETHOD(DuplicateSurface)(IDirectDrawSurface7 *, IDirectDrawSurface7 **) { return E_UNSUP; }
    STDMETHOD(EnumDisplayModes)(DWORD, DDSURFACEDESC2 *, void *ctx, dx7::LPDDENUMMODESCALLBACK2 cb) {
        for (int bpp = 16; bpp <= 32; bpp += 16) for (int i = 0; i < g_nmodes; i++) {
            DDSURFACEDESC2 d; memset(&d, 0, sizeof d); d.dwSize = sizeof d; d.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH | DDSD_REFRESHRATE; d.dwWidth = g_modes[i].w; d.dwHeight = g_modes[i].h; d.lPitch = d.dwWidth * bpp / 8; d.dwRefreshRate = 60; SetPF(d.ddpfPixelFormat, bpp == 16 ? D3DFMT_R5G6B5 : D3DFMT_X8R8G8B8);
            if (cb(&d, ctx) != 1) return 0; } return 0;
    }
    STDMETHOD(EnumSurfaces)(DWORD, DDSURFACEDESC2 *, void *, dx7::LPDDENUMSURFACESCALLBACK7) { return 0; }
    STDMETHOD(FlipToGDISurface)() { return 0; }
    STDMETHOD(GetCaps)(dx7::LPDDCAPS a, dx7::LPDDCAPS b) { for (auto p : { a, b }) if (p) { DWORD z = p->dwSize; memset(p, 0, z); p->dwSize = z; p->dwCaps = DDCAPS_3D | DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_BLTSTRETCH; p->dwCaps2 = DDCAPS2_PRIMARYGAMMA | DDCAPS2_CANRENDERWINDOWED; p->dwVidMemTotal = p->dwVidMemFree = 256 << 20; } return 0; }
    STDMETHOD(GetDisplayMode)(DDSURFACEDESC2 *d) { memset(d, 0, sizeof *d); d->dwSize = sizeof *d; d->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH | DDSD_REFRESHRATE; d->dwWidth = GetSystemMetrics(SM_CXSCREEN); d->dwHeight = GetSystemMetrics(SM_CYSCREEN); d->lPitch = d->dwWidth * 4; d->dwRefreshRate = 60; SetPF(d->ddpfPixelFormat, D3DFMT_X8R8G8B8); return 0; }
    STDMETHOD(GetFourCCCodes)(LPDWORD n, LPDWORD) { if (n) *n = 0; return 0; }
    STDMETHOD(GetGDISurface)(IDirectDrawSurface7 **) { return E_NOTFOUND7; }
    STDMETHOD(GetMonitorFrequency)(LPDWORD f) { *f = 60; return 0; }
    STDMETHOD(GetScanLine)(LPDWORD l) { *l = 0; return 0; }
    STDMETHOD(GetVerticalBlankStatus)(BOOL *b) { *b = TRUE; return 0; }
    STDMETHOD(Initialize)(GUID *) { return 0; }
    STDMETHOD(RestoreDisplayMode)() { return 0; }
    STDMETHOD(SetCooperativeLevel)(HWND h, DWORD fl) { G_; if (h) { hwnd = h; disp.hwnd = h; WatchWindow(h); } if (fl & (DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE)) disp.fullscreen = true; else if (h) disp.fullscreen = false; return 0; }
    STDMETHOD(SetDisplayMode)(DWORD w, DWORD h, DWORD, DWORD, DWORD) {
        G_; disp.fullscreen = true; disp.logW = w; disp.logH = h; backBits.clear(); Layout();
        Log("mode: engine %lux%lu, render %dx%d", w, h, disp.physW, disp.physH); return 0;
    }
    STDMETHOD(WaitForVerticalBlank)(DWORD, HANDLE) { return 0; }
    STDMETHOD(GetAvailableVidMem)(DDSCAPS2 *, LPDWORD t, LPDWORD f) { if (t) *t = 512u << 20; if (f) *f = 512u << 20; return 0; }
    STDMETHOD(GetSurfaceFromDC)(HDC, IDirectDrawSurface7 **) { return E_UNSUP; }
    STDMETHOD(RestoreAllSurfaces)() { return 0; }
    STDMETHOD(TestCooperativeLevel)() {
        // When it gets the focus back the engine waits here, inside the window message and without any time limit. The window only becomes visible after that message, so it would wait forever.
        // While loading it would wait 0.1 s for every step of the progress bar.
        G_; if (g_focusMsg) return 0; return TryRestore() || g_loading ? 0 : (HRESULT)0x887600E1;
    }
    STDMETHOD(GetDeviceIdentifier)(dx7::LPDDDEVICEIDENTIFIER2 i, DWORD) { memset(i, 0, sizeof *i); lstrcpynA(i->szDriver, ident.Driver, 512); lstrcpynA(i->szDescription, ident.Description, 512); i->liDriverVersion = ident.DriverVersion; if (!i->liDriverVersion.QuadPart) i->liDriverVersion.QuadPart = 0x0009000000000001LL; i->dwVendorId = ident.VendorId; i->dwDeviceId = ident.DeviceId; i->dwSubSysId = ident.SubSysId; i->dwRevision = ident.Revision; i->guidDeviceIdentifier = ident.DeviceIdentifier; return 0; }
    STDMETHOD(StartModeTest)(LPSIZE, DWORD, DWORD) { return E_UNSUP; }
    STDMETHOD(EvaluateMode)(DWORD, DWORD *) { return E_UNSUP; }
    // IDirect3D7
    STDMETHOD(EnumDevices)(dx7::LPD3DENUMDEVICESCALLBACK7 cb, void *ctx) {
        for (int t = 0; t < 2; t++) { dx7::D3DDEVICEDESC7 d; FillCaps(&d, t); char a[64], b[64]; strcpy(a, t ? "Direct3D 9 Hardware TnL" : "Direct3D 9 HAL"); strcpy(b, t ? "Direct3D 9 T&L HAL" : "Direct3D 9 HAL"); if (cb(a, b, &d, ctx) != 1) break; } return 0;
    }
    STDMETHOD(CreateDevice)(REFCLSID id, IDirectDrawSurface7 *s, IDirect3DDevice7 **o) {
        G_; if (!EnsureDevice()) return 0x80004005; ResetStates(); memset(&vp7, 0, sizeof vp7); vp7.dwWidth = disp.logW; vp7.dwHeight = disp.logH; vp7.dvMaxZ = 1; sceneDirty = true;
        *o = new Device7(IsEqualGUID(id, dx7::IID_IDirect3DTnLHalDevice), this, (Surf *)s); EnsureScene(); return 0;
    }
    STDMETHOD(CreateVertexBuffer)(dx7::D3DVERTEXBUFFERDESC *d, IDirect3DVertexBuffer7 **o, DWORD) { G_; *o = new VB7(*d); return 0; }
    STDMETHOD(EnumZBufferFormats)(REFCLSID, dx7::LPD3DENUMPIXELFORMATSCALLBACK cb, void *ctx) { static const D3DFORMAT f[] = { D3DFMT_D16, D3DFMT_D24X8, D3DFMT_D24S8 }; for (D3DFORMAT x : f) { DDPIXELFORMAT pf; SetPF(pf, x); if (cb(&pf, ctx) != 1) break; } return 0; }
    STDMETHOD(EvictManagedTextures)() { G_; if (dev && !deviceLost) dev->EvictManagedResources(); return 0; }
};

HRESULT CreateDDraw7(void **out) {
    G_;
    if (!d3d) {
        typedef IDirect3D9 *(WINAPI *F)(UINT); HMODULE m = LoadLibraryA("d3d9.dll"); F f = m ? (F)GetProcAddress(m, "Direct3DCreate9") : 0;
        // exclusive mode by Direct3D: 9Ex keeps the device when another program gets the focus. The original Direct3D 9 has to rebuild it each time, and that can hang in the graphics driver.
        if (cfg.d3dExclusive && m) { auto fx = (HRESULT(WINAPI *)(UINT, IDirect3D9Ex **))GetProcAddress(m, "Direct3DCreate9Ex"); IDirect3D9Ex *x = 0; HRESULT hr = fx ? fx(D3D_SDK_VERSION, &x) : E_NOTIMPL; if (SUCCEEDED(hr) && x) { d3d = x; isEx = true; } else Log("Direct3D 9Ex not available (%08lx)", hr); }
        if (!d3d) d3d = f ? f(D3D_SDK_VERSION) : 0; if (!d3d) { Log("Direct3D 9 not available"); return 0x80004005; }
        d3d->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps9); d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &ident);
        D3DDISPLAYMODE dm; if (SUCCEEDED(d3d->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &dm))) deskHz = dm.RefreshRate;
        for (int c = 0; c < 3; c++) for (int i = 0; i < 256; i++) gammaRamp[c][i] = i << 8;
        Log("Direct3D 9 on %s", ident.Description);
    }
    *out = static_cast<IDirectDraw7 *>(new DD7); return 0;
}
