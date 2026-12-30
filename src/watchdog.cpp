// Watches the main thread. If the game stops answering, the log gets the place where every thread is, and a game that missed that it has the focus again is told so.
#include "common.h"
#include <tlhelp32.h>
static DWORD mainThread;
static void Dump(DWORD id) { // where a thread is: its position and everything on its stack that looks like a return address
    static DWORD st[4096]; HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id); if (!t) return;
    CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER; SIZE_T got = 0;
    if (SuspendThread(t) != (DWORD)-1) { // nothing that takes a lock until it runs again
        if (GetThreadContext(t, &c)) for (SIZE_T n = sizeof st; n >= 256 && !got; n /= 2) if (!ReadProcessMemory(GetCurrentProcess(), (void *)c.Esp, st, n, &got)) got = 0;
        ResumeThread(t);
    }
    CloseHandle(t); if (!c.Eip) return; std::vector<DWORD> v; v.push_back(c.Eip); for (SIZE_T i = 0; i < got / 4; i++) v.push_back(st[i]);
    char line[900]; int k = 0, shown = 0; for (size_t i = 0; i < v.size() && shown < 60; i++) {
        MEMORY_BASIC_INFORMATION m; if (v[i] < 0x10000 || !VirtualQuery((void *)v[i], &m, sizeof m) || m.Type != MEM_IMAGE || !(m.Protect & 0xf0)) continue;
        if (i) { BYTE b[7]; SIZE_T r; if (!ReadProcessMemory(GetCurrentProcess(), (void *)(v[i] - 7), b, 7, &r)) continue; if (b[2] != 0xe8 && b[5] != 0xff && b[4] != 0xff && b[1] != 0xff && b[0] != 0xff && b[3] != 0xff) continue; } // no call before it
        char p[MAX_PATH]; if (!GetModuleFileNameA((HMODULE)m.AllocationBase, p, MAX_PATH)) continue; char *n = strrchr(p, '\\');
        k += sprintf(line + k, " %.24s+%lx", n ? n + 1 : p, v[i] - (DWORD)m.AllocationBase); shown++; if (k > 180) { Log("    %s", line); k = 0; }
    }
    if (k) Log("    %s", line);
}
static DWORD WINAPI Watch(void *) {
    LONG last = g_beat; int still = 0, asleep = 0; bool told = false; for (;;) {
        Sleep(500); HWND h = disp.hwnd; if (!h || !IsWindow(h)) continue; bool front = GetForegroundWindow() == h; int act = EngineActive();
        // the window is in front, but the engine sleeps because it thinks that it is not
        if (front && !IsIconic(h) && act == 0 && !g_reset) { if (++asleep == 4) { Log("watchdog: the game missed that it has the focus again"); PostMessageA(h, WM_ACTIVATEAPP, 1, 0); } if (asleep > 10) asleep = 0; } else asleep = 0;
        if (g_beat != last || (!front && act <= 0)) { if (told) Log("watchdog: the game goes on after %d s", still / 2); last = g_beat; still = 0; told = false; continue; }
        if (++still < 12 || told) continue; told = true; // six seconds without any sign of life
        Log("watchdog: the game does not answer (in front %d, minimized %d, engine active %d, resetting %d, message %d, mode %d)", front, IsIconic(h) != 0, act, g_reset, g_focusMsg, DisplayMode());
        Log("  main thread:"); Dump(mainThread); HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e; e.dwSize = sizeof e; int n = 0;
        if (s != INVALID_HANDLE_VALUE) { if (Thread32First(s, &e)) do if (e.th32OwnerProcessID == GetCurrentProcessId() && e.th32ThreadID != mainThread && e.th32ThreadID != GetCurrentThreadId() && ++n <= 12) { Log("  thread %lu:", e.th32ThreadID); Dump(e.th32ThreadID); } while (Thread32Next(s, &e)); CloseHandle(s); }
    }
}
void StartWatchdog() { if (mainThread) return; mainThread = GetCurrentThreadId(); HANDLE t = CreateThread(0, 0, Watch, 0, 0, 0); if (t) { SetThreadPriority(t, THREAD_PRIORITY_ABOVE_NORMAL); CloseHandle(t); } }
