#pragma once
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0700
#include <windows.h>
#include <d3d9.h>
namespace dx7 {
#define DIRECTDRAW_VERSION 0x0700
#define DIRECT3D_VERSION 0x0700
#include <ddraw.h>
#include <d3d.h>
}
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <algorithm>

// the engine runs the FPU in "truncate" mode, so do not rely on lrintf
static inline int Rnd(float x) { return (int)floorf(x + 0.5f); }
void Log(const char *fmt, ...);

struct Config {
    int uiScale;      // percent, 0 = automatic
    int aa;           // 0,2,4,8
    int aniso;        // 0..16
    int vsync;        // 0 off, 1 on
    int shadowTex;    // 0 = game default
    int log;
    int fps, fpsMenu; // 0 = no limit
    char language[8]; // option names: auto or en, pl, de...
    int wideFov;      // 1 = widescreen shows more at the sides (Hor+)
    int mode;         // DisplayMode: see below
    int d3dExclusive; // exclusive mode by Direct3D itself instead of ours
    int optimize;     // 0 = without everything that was done for a higher frame rate, in case it causes trouble
};
enum { BORDERLESS, EXCLUSIVE, WINDOWED };
extern Config cfg;
extern char g_iniPath[MAX_PATH];
void SaveIniInt(const char *key, int v);

// what the engine asked for / what we really render
struct Display {
    HWND hwnd;
    bool fullscreen;
    int logW, logH;     // size the engine believes in (UI space)
    int physW, physH;   // size of the 3D scene
    int winW, winH;     // size of the window / monitor
    float sx, sy;       // phys / log
};
extern Display disp;
extern int g_wantW, g_wantH; // selected screen resolution (0 = desktop)

struct CursorState { bool valid; float x, y; int w, h; const DWORD *pix; };
extern CursorState g_cursor;

HRESULT CreateDDraw7(void **out);
void GetDesktopSize(int &w, int &h);
void DestRect(RECT &r);
void RequestSceneResize();
void RequestDeviceReset();
void RequestLayout();          // display mode or resolution changed: rearrange the window with the next frame
int DisplayMode();             // the mode in use now
extern int g_focusMsg;         // > 0 while the window procedure of the game handles a change of focus or size
extern int g_reset;            // > 0 while Direct3D rebuilds the device
void SwitchMonitor(bool on);   // exclusive mode: the monitor takes the resolution of the game / gets its own back
bool OwnExclusive();
extern volatile LONG g_beat;   // counts everything the main thread does, for the watchdog
void StartWatchdog();          // watchdog.cpp
int EngineActive();            // hooks.cpp: does the engine think it has the focus? -1 = unknown
void WatchWindow(HWND h);      // hooks.cpp

// hooks.cpp
bool InstallHooks();
extern bool g_hooked;
void HooksPerFrame();
bool InMenu();
struct Mode { int w, h; };
extern const Mode g_modes[];
extern const int g_nmodes;
