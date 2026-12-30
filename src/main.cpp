#include "common.h"
#include <stdarg.h>
Config cfg; char g_iniPath[MAX_PATH]; static char g_logPath[MAX_PATH]; static bool g_active; static HMODULE g_real;
void Log(const char *fmt, ...) {
    if (!cfg.log) return; static bool first = true; FILE *f = fopen(g_logPath, first ? "w" : "a"); if (!f) return; first = false; va_list a; va_start(a, fmt); fprintf(f, "%8lu  ", GetTickCount()); vfprintf(f, fmt, a); fputc('\n', f); va_end(a); fclose(f);
}
void SaveIniInt(const char *key, int v) {
    char b[16]; sprintf(b, "%d", v); bool ok = false; DWORD e = 0; for (int i = 0; i < 5 && !ok; i++) { // a virus scanner or an editor can hold the file for a moment
        if (i) Sleep(40); ok = WritePrivateProfileStringA("OLP", key, b, g_iniPath) != 0; if (!ok) e = GetLastError(); else if ((int)GetPrivateProfileIntA("OLP", key, ~v, g_iniPath) != v) ok = false;
    }
    if (ok) Log("saved %s=%d", key, v); else Log("cannot save %s=%d (error %lu) in %s", key, v, e, g_iniPath);
}
// true when a file in the game folder can be written; removes a read-only flag
static bool Writable(const char *p) {
    DWORD a = GetFileAttributesA(p); bool isNew = a == INVALID_FILE_ATTRIBUTES; if (!isNew && (a & FILE_ATTRIBUTE_READONLY)) SetFileAttributesA(p, a & ~FILE_ATTRIBUTE_READONLY);
    for (int i = 0; i < 5; i++) { HANDLE h = CreateFileA(p, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return true; } if (GetLastError() != ERROR_SHARING_VIOLATION) break; Sleep(40); } return false;
}
// The settings live next to the game. If Windows does not let the game write there, they move to the user's own AppData folder.
static bool PickFolder() {
    char alt[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", alt, MAX_PATH - 40); bool ini = Writable(g_iniPath), log = Writable(g_logPath); if ((ini && log) || !n || n > MAX_PATH - 40) return true;
    strcat(alt, "\\OLP-DungeonSiege"); CreateDirectoryA(alt, 0); char f[MAX_PATH]; if (!log) { sprintf(f, "%s\\OLP.log", alt); strcpy(g_logPath, f); }
    if (!ini) { sprintf(f, "%s\\OLP.ini", alt); if (GetFileAttributesA(f) == INVALID_FILE_ATTRIBUTES && CopyFileA(g_iniPath, f, TRUE)) SetFileAttributesA(f, FILE_ATTRIBUTE_NORMAL); strcpy(g_iniPath, f); } return ini;
}
static FARPROC Real(const char *n) {
    if (!g_real) { char p[MAX_PATH]; GetSystemDirectoryA(p, MAX_PATH); strcat(p, "\\ddraw.dll"); g_real = LoadLibraryA(p); } return g_real ? GetProcAddress(g_real, n) : 0;
}
extern "C" {
HRESULT WINAPI x_DirectDrawCreateEx(GUID *g, void **o, REFIID i, IUnknown *u) { if (g_active) return CreateDDraw7(o); auto f = (HRESULT(WINAPI *)(GUID *, void **, REFIID, IUnknown *))Real("DirectDrawCreateEx"); return f ? f(g, o, i, u) : E_FAIL; }
HRESULT WINAPI x_DirectDrawCreate(GUID *g, void **o, IUnknown *u) { auto f = (HRESULT(WINAPI *)(GUID *, void **, IUnknown *))Real("DirectDrawCreate"); return f ? f(g, o, u) : E_FAIL; }
HRESULT WINAPI x_DirectDrawEnumerateExA(BOOL(WINAPI *cb)(GUID *, char *, char *, void *, HMONITOR), void *c, DWORD fl) {
    if (g_active) { char a[] = "Direct3D 9", b[] = "display"; cb(0, a, b, c, 0); return 0; } auto f = (HRESULT(WINAPI *)(void *, void *, DWORD))Real("DirectDrawEnumerateExA"); return f ? f((void *)cb, c, fl) : E_FAIL;
}
HRESULT WINAPI x_DirectDrawEnumerateA(void *cb, void *c) { auto f = (HRESULT(WINAPI *)(void *, void *))Real("DirectDrawEnumerateA"); return f ? f(cb, c) : E_FAIL; }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) {
    if (r == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h); char exe[MAX_PATH]; GetModuleFileNameA(0, exe, MAX_PATH); char *n = strrchr(exe, '\\'); n = n ? n + 1 : exe;
        GetModuleFileNameA(h, g_iniPath, MAX_PATH); char *s = strrchr(g_iniPath, '\\'); strcpy(s ? s + 1 : g_iniPath, "OLP.ini"); strcpy(g_logPath, g_iniPath); strcpy(g_logPath + strlen(g_logPath) - 3, "log");
        auto I = [](const char *k, int d) { return (int)GetPrivateProfileIntA("OLP", k, d, g_iniPath); };
        g_active = !lstrcmpiA(n, "DSLOA.exe") || !lstrcmpiA(n, "DungeonSiege.exe"); if (!g_active) return TRUE; bool own = PickFolder();
        cfg.uiScale = I("InterfaceScale", 0); cfg.aa = I("AntiAliasing", 0); cfg.aniso = I("Anisotropy", 0); cfg.vsync = I("VSync", 1); cfg.shadowTex = I("ShadowTextureSize", 0); cfg.wideFov = I("WidescreenFOV", 1); cfg.log = I("Log", 1);
        GetPrivateProfileStringA("OLP", "Language", "auto", cfg.language, sizeof cfg.language, g_iniPath); cfg.fps = I("FpsLimit", 0); cfg.fpsMenu = I("MenuFpsLimit", 0); cfg.d3dExclusive = I("Direct3DExclusive", 1); cfg.optimize = I("PerformanceOptimizations", 1); cfg.mode = I("DisplayMode", BORDERLESS); if (cfg.mode < 0 || cfg.mode > 2) cfg.mode = BORDERLESS;
        HMODULE u = GetModuleHandleA("user32.dll"); auto dpi = (BOOL(WINAPI *)())GetProcAddress(u, "SetProcessDPIAware"); if (dpi) dpi();
        if (cfg.log) { char old[MAX_PATH + 8]; strcpy(old, g_logPath); strcpy(old + strlen(old) - 3, "old.log"); MoveFileExA(g_logPath, old, MOVEFILE_REPLACE_EXISTING); } // the log of the last run stays
        Log("OLP-DungeonSiege 1.9.4"); Log(own ? "settings: %s" : "the game folder is write protected, settings: %s", g_iniPath); if (InstallHooks()) Log("engine hooks installed"); if (!cfg.optimize) Log("performance optimizations are off");
    }
    return TRUE;
}
