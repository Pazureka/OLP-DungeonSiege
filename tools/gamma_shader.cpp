// Prints src/ps_gamma.h: the gamma pixel shader, assembled with d3dx9_43.dll (DirectX End-User Runtime). Only needed if you change the shader.
//   i686-w64-mingw32-g++ -static gamma_shader.cpp -o gamma_shader.exe && gamma_shader.exe > ../src/ps_gamma.h
#include <windows.h>
#include <stdio.h>
#include <string.h>
struct Buf { virtual HRESULT __stdcall QueryInterface(void *, void **) = 0; virtual ULONG __stdcall AddRef() = 0; virtual ULONG __stdcall Release() = 0; virtual void *__stdcall Pointer() = 0; virtual DWORD __stdcall Size() = 0; };
static const char *shader =
    "ps_2_0\n"
    "def c0, 0.99609375, 0.001953125, 0, 1\n" // 255/256, half a texel of the 256 pixel wide table
    "dcl t0.xy\n"
    "dcl_2d s0\n"               // the picture
    "dcl_2d s1\n"               // the gamma table
    "texld r0, t0, s0\n"
    "mad r0, r0, c0.x, c0.y\n"
    "mov r1.xy, r0.x\n"
    "mov r2.xy, r0.y\n"
    "mov r3.xy, r0.z\n"
    "texld r1, r1, s1\n"
    "texld r2, r2, s1\n"
    "texld r3, r3, s1\n"
    "mov r4.x, r1.x\n"
    "mov r4.y, r2.y\n"
    "mov r4.z, r3.z\n"
    "mov r4.w, c0.w\n"
    "mov oC0, r4\n";
int main() {
    HMODULE m = LoadLibraryA("d3dx9_43.dll"); if (!m) { fprintf(stderr, "d3dx9_43.dll not found\n"); return 1; }
    auto assemble = (HRESULT(WINAPI *)(const char *, UINT, void *, void *, DWORD, Buf **, Buf **))GetProcAddress(m, "D3DXAssembleShader");
    Buf *b = 0, *e = 0; HRESULT hr = assemble(shader, strlen(shader), 0, 0, 0, &b, &e); if (hr) { fprintf(stderr, "%lx %s\n", hr, e ? (char *)e->Pointer() : ""); return 1; }
    DWORD *d = (DWORD *)b->Pointer(); int n = b->Size() / 4; printf("static const DWORD ps_gamma[] = {"); for (int i = 0; i < n; i++) printf("0x%08lx,", d[i]); printf("};\n");
}
