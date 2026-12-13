// ddraw.dll replacement. Patches the running game in memory; no game file on disk is changed.
#include "render.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <algorithm>
#include <unordered_map>
std::wstring g_dir;
bool g_test = false;
Settings g_set; volatile DWORD g_lastFrame = 0;
static FILE* lf;

void logf(const char* f, ...) {
  if (!lf) { _wfopen_s(&lf, (g_dir + L"..\\hd_log.txt").c_str(), L"w"); if (!lf) return; }
  va_list a; va_start(a, f); vfprintf(lf, f, a); va_end(a); fputc('\n', lf); fflush(lf);
}
void patchBytes(uint32_t a, const void* p, int n) {
  DWORD o; VirtualProtect((void*)a, n, PAGE_EXECUTE_READWRITE, &o); memcpy((void*)a, p, n); VirtualProtect((void*)a, n, o, &o); FlushInstructionCache(GetCurrentProcess(), (void*)a, n);
}
static void rel32(uint32_t a, const void* f, unsigned char op) { unsigned char b[5] = {op}; *(int*)(b+1) = (int)f-(int)a-5; patchBytes(a, b, 5); }
void patchJmp(uint32_t a, const void* f) { rel32(a, f, 0xE9); }
void patchCall(uint32_t a, const void* f) { rel32(a, f, 0xE8); }

// ---- mesh tracking: remember which transform produced each light-baked block
struct Baked { MeshHdr* h; M34 m; };
static std::unordered_map<uint32_t*, Baked> baked;
static std::unordered_map<MeshHdr*, M34> tmpX;
static M34 fromGame(const float* m) { M34 r = M34::id(); for (int i = 0; i < 9; i++) r.m[i] = m[i]*m[9]; return r; }
static void rotv(const float* q, const float* s, float* d) { float x = s[0], y = s[1], z = s[2]; d[0] = x*q[0]+y*q[3]+z*q[6]; d[1] = x*q[1]+y*q[4]+z*q[7]; d[2] = x*q[2]+y*q[5]+z*q[8]; }
static void transform(MeshHdr* h, const M34& M) {
  const float* m = M.m; float sc = sqrtf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]); if (sc < 1e-12f) sc = 1;
  const MeshVert* s = h->base; MeshVert* d = h->tmp;
  for (uint32_t i = 0; i < h->n; i++, s++, d++) { rotv(m, &s->x, &d->x); rotv(m, &s->nx, &d->nx); d->nx /= sc; d->ny /= sc; d->nz /= sc; d->u = s->u; d->v = s->v; }
  tmpX[h] = M;
}
static void bake(MeshHdr* h, const M34& M) {
  const float *l = GA(float, gm::LDIR); float a = G(float, gm::LAMB); OutVert* o = (OutVert*)(h->outBlock+1); const MeshVert* s = h->tmp;
  for (uint32_t i = 0; i < h->n; i++, s++, o++) { float d = -(s->nx*l[0]+s->ny*l[1]+s->nz*l[2]); o->x = s->x; o->y = s->y; o->z = s->z; o->u = s->u; o->v = s->v; o->light = (d < 0 ? 0 : d)+a; }
  baked[h->outBlock] = {h, M};
}
static void __cdecl h1490(MeshHdr* h, const float* m) { transform(h, fromGame(m)); }
static void __cdecl h1570(MeshHdr* h) { auto it = tmpX.find(h); bake(h, it == tmpX.end() ? M34::id() : it->second); }
static void __cdecl h1610(MeshHdr* h, const float* m) { M34 M = fromGame(m); transform(h, M); bake(h, M); }
static void rot(MeshHdr* h, float a, int i, int j) { float c = cosf(a), s = sinf(a); M34 M = M34::id(); M.m[i*4] = c; M.m[j*3+i] = -s; M.m[i*3+j] = s; M.m[j*4] = c; transform(h, M); }
static void __cdecl h1160(MeshHdr* h, float a) { rot(h, a, 0, 2); }
static void __cdecl h11d0(MeshHdr* h, float a) { rot(h, a, 1, 2); }
static void __cdecl h1240(MeshHdr* h, float a) { rot(h, a, 0, 1); }

// ---- drawing
static void __cdecl hMesh(uint32_t* b, float x, float y, float z) {
  if (G_DrawBall(b, x, y, z)) return;
  auto it = baked.find(b);
  if (it != baked.end() && it->second.h->outBlock == b) R_DrawMesh(it->second.h, it->second.m, b, x, y, z); else R_DrawBlock(b, x, y, z);
}
static void __cdecl hQuads(const OutVert* v, float x, float y, float z, int n) { R_DrawQuads(v, x, y, z, n); }
// The explosion code leaves two values on the x87 stack and relied on the old driver path to clear it.
static void __cdecl hSprites(const float* p, int n) { __asm { emms } R_DrawSprites(p, n); }
static void __cdecl hFull(float u, float v, float du, float dv, uint32_t c) { R_FullQuad(u, v, du, dv, c); }
static void __cdecl hText(const uint32_t* g, int t) { R_Text(g, GA(uint32_t, 0x516e18)+t*256); }
static void __cdecl hHud() { R_TLQuads(GA(TLVert, 0x53add8), G(int, 0x53ad60)*4); R_TLQuads(GA(TLVert, 0x53c528), G(int, 0x53c260)); }
static void __cdecl hNop() {}
static void __cdecl hClear() { R_ClearZ(); }
static int __cdecl hZero() { return 0; }
static int __cdecl hOne() { return 1; }
static void __cdecl hBind(int i) { R_Bind(i); }
static void __cdecl hZ(int i) { R_ZFunc(i); }
static void __cdecl hBlend(int i) { R_Blend(i); }
static void __cdecl hAtlas(const uint32_t* l) { R_LoadAtlas(l); G_AtlasLoaded(l); }

// ---- scripted test runs. hd_test.txt lines: <frame> key <vk> [frames] | shot <file> | dump x | poke <addr> <int> | quit x
struct TestStep { int f, op, a, b; std::wstring s; };
static std::vector<TestStep> steps;
static int tf = 0;
static void loadTest() {
  FILE* f = 0; _wfopen_s(&f, (g_dir + L"..\\hd_test.txt").c_str(), L"r"); if (!f) return; g_test = true; char l[300];
  while (fgets(l, 300, f)) {
    TestStep t = {}; char op[32] = "", s[200] = ""; if (sscanf_s(l, "%d %31s %199s %d", &t.f, op, 32, s, 200, &t.b) < 2) continue;
    std::string o = op; t.op = o == "key" ? 1 : o == "shot" ? 2 : o == "quit" ? 3 : o == "dump" ? 4 : o == "poke" ? 5 : o == "pokeb" ? 6 : o == "hero" ? 7 : o == "extra" ? 8 : 0;
    t.a = (int)strtoul(s, 0, 0); if (o == "level") { g_testLevel = t.a; continue; } t.s.assign(s, s+strlen(s)); steps.push_back(t);
  }
  fclose(f); patchBytes(0x409852, "\xEB", 1);     // the game normally sleeps while its window is in the background
}
static void testTick() { static int slow = -1; if (slow < 0) { wchar_t b[16] = L""; GetEnvironmentVariableW(L"AXHD_SLOW", b, 16); slow = _wtoi(b); } if (slow) Sleep(slow);      // test runs only: pretend to be a slow PC
 
  tf++; G(int, gm::ACTIVE) = 1; static DWORD t0 = GetTickCount(); if (tf % 200 == 0) { DWORD n = GetTickCount(); logf("frame %d: %.1f fps", tf, 200000.f/(n-t0+1)); t0 = n; } HWND w = G(HWND, gm::HWND_);
  for (auto& t : steps) {
    if (t.op == 1) { if (t.f == tf) PostMessageA(w, WM_KEYDOWN, t.a, 1); if (t.f+(t.b ? t.b : 6) == tf) PostMessageA(w, WM_KEYUP, t.a, 0xC0000001); continue; }
    if (t.f != tf) continue;
    if (t.op == 2) R_Screenshot((g_dir + L"..\\" + t.s).c_str());
    else if (t.op == 3) { logf("test end"); TerminateProcess(GetCurrentProcess(), 0); }
    else if (t.op == 4) R_DumpFrame();
    else if (t.op == 5) G(int, t.a) = t.b;
    else if (t.op == 7) g_set.hero = t.a;
    else if (t.op == 8) G_Test(t.a);
    else if (t.op == 6) { unsigned char v = (unsigned char)t.b; patchBytes(t.a, &v, 1); }
  }
}

// ---- frame
static int __cdecl hBegin() {
  __asm { emms }
  ((void(__cdecl*)())0x409770)(); R_Pump();                        // the game's message pump
  if (G(int, gm::REACT)) { if (G(int, 0x515a58)) { ((void(__cdecl*)())0x40a030)(); G(int, 0x515a64) = 0; } G(int, gm::REACT) = 0; }
  if (g_test) testTick();
  R_Begin(); return 1;
}
static int __cdecl hEnd() {
  G_FrameEnd(); R_End();
  ((void(__cdecl*)())0x405bf0)(); ((void(__cdecl*)(int))0x40ad80)(G(int, 0x43b0b8));
  static bool f12 = false; bool k = (GetAsyncKeyState(VK_F12) & 0x8000) && GetForegroundWindow() == G(HWND, gm::HWND_);
  if (k && !f12) { SYSTEMTIME t; GetLocalTime(&t); wchar_t b[MAX_PATH]; swprintf_s(b, L"%s..\\AirXonixHD_%02d%02d%02d_%02d%02d%02d.png", g_dir.c_str(), t.wYear % 100, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); R_Screenshot(b); }
  f12 = k; return 1;
}

static DWORD startT = 0;
static void toFront(HWND w) {      // Windows refuses a plain request when another program was used last
  HWND f = GetForegroundWindow(); if (f == w) return; DWORD a = f ? GetWindowThreadProcessId(f, 0) : 0, b = GetCurrentThreadId(); bool j = a && a != b && AttachThreadInput(b, a, TRUE);
  BringWindowToTop(w); SetForegroundWindow(w); SetFocus(w); if (j) AttachThreadInput(b, a, FALSE);
}
static void __cdecl hAway() { __asm { emms } if (!g_test && GetTickCount()-startT < 4000) toFront(G(HWND, gm::HWND_)); R_Away(); MsgWaitForMultipleObjects(0, 0, FALSE, 150, QS_ALLINPUT); }

// ---- start-up: one fake display mode, own launcher, own device
static void __cdecl hEnum() {
  int h = g_set.h, w = h*4/3; G(int, 0x447c4c) = 1; G(int, 0x447c54) = 0; G(int, 0x447c58) = 1; G(int, 0x447c5c) = 0x48443131; strcpy_s((char*)0x447c60, 32, "AirXonix HD");
  G(int, 0x447d60) = 1; G(int, 0x447d64) = 0; G(int, 0x447d68) = 0; G(int, 0x447d6c) = w; G(int, 0x447d70) = h; G(int, 0x447d74) = 32; for (int i = 0; i < 4; i++) G(int, 0x447f68+4*i) = 1;
}
void hEnumRefresh() { hEnum(); }
static int __cdecl initGfx() {
  HWND w = G(HWND, gm::HWND_); int W = g_set.w, H = g_set.h; G(int, gm::W) = H*4/3; G(int, gm::H) = H;   // the game lays out a 4:3 area, the renderer widens it
  if (g_test) {
    SetWindowLongW(w, GWL_STYLE, WS_POPUP); SetWindowLongW(w, GWL_EXSTYLE, WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE);
    SetWindowPos(w, HWND_BOTTOM, -20000, -20000, W, H, SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_FRAMECHANGED); G(int, 0x449bd0) = 0;
  } else if (g_set.fullscreen) {
    MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), &mi); RECT& r = mi.rcMonitor;
    SetWindowLongW(w, GWL_STYLE, WS_POPUP|WS_VISIBLE); SetWindowLongW(w, GWL_EXSTYLE, 0); SetWindowPos(w, HWND_TOP, r.left, r.top, r.right-r.left, r.bottom-r.top, SWP_FRAMECHANGED|SWP_SHOWWINDOW);
  } else {
    DWORD st = WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_VISIBLE; RECT r; SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    int cw = std::min(W, (int)((r.right-r.left)*.9)), ch = cw*H/W; if (ch > (r.bottom-r.top)*.85) { ch = (int)((r.bottom-r.top)*.85); cw = ch*W/H; }
    RECT q = {0, 0, cw, ch}; AdjustWindowRect(&q, st, 0); SetWindowLongW(w, GWL_STYLE, st); SetWindowLongW(w, GWL_EXSTYLE, 0);
    SetWindowPos(w, HWND_TOP, (r.left+r.right-(q.right-q.left))/2, (r.top+r.bottom-(q.bottom-q.top))/2, q.right-q.left, q.bottom-q.top, SWP_FRAMECHANGED|SWP_SHOWWINDOW);
  }
  if (!g_test) { startT = GetTickCount(); toFront(w); }
  if (!R_Init(w, W, H)) { MessageBoxW(0, L"לא ניתן להפעיל את Direct3D 11.\nיש לעדכן את מנהל ההתקן של כרטיס המסך.", L"AirXonix HD", MB_ICONERROR|MB_RTLREADING|MB_RIGHT); ExitProcess(1); }
  G(int, gm::W) = R_H()*4/3; G(int, gm::H) = R_H(); G(int, 0x449bd4) = 1; G(int, 0x43b070) = 1; G(int, gm::ACTIVE) = 1; return 1;
}
static void __declspec(naked) stubInit() {
  __asm {
    call initGfx
    xor edi, edi
    mov eax, 0x408273
    jmp eax
  }
}
static INT_PTR WINAPI hDialog(HINSTANCE h, LPCSTR t, HWND, DLGPROC, LPARAM) {
  if ((uintptr_t)t > 0xffff && !strcmp(t, "DIALOG2")) return g_test || Launcher(h) ? 1 : 0;
  return 1;
}
// Writes down where the game is if no frame was drawn for a while, so that a freeze on another PC can be understood from hd_log.txt.
static DWORD WINAPI watchdog(void* t) {
  for (bool said = false;;) {
    Sleep(1000); DWORD f = g_lastFrame; if (!f || GetTickCount()-f < 6000) { said = false; continue; } if (said || !G(int, gm::ACTIVE)) continue; said = true;
    CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL; DWORD st[40] = {}; SIZE_T n = 0; if (SuspendThread((HANDLE)t) == (DWORD)-1) continue; if (GetThreadContext((HANDLE)t, &c)) ReadProcessMemory(GetCurrentProcess(), (void*)c.Esp, st, sizeof st, &n); ResumeThread((HANDLE)t);
    logf("no frame for 6 seconds, at %08x, sound %d %d %d", c.Eip, G(int, 0x515a58), G(int, 0x515a64), G(int, 0x515a68)); for (DWORD v : st) if (v > 0x401000 && v < 0x437000) logf("  from %08x", v);
  }
}
static void install() {
  static const unsigned char sig[] = {0x55, 0x8b, 0xec};
  if (IsBadReadPtr((void*)0x40bea0, 16) || memcmp((void*)0x40bea0, sig, 3) || memcmp((void*)0x43b2ec, "AirXonix", 8)) { logf("unknown program version"); MessageBoxW(0, L"גרסת המשחק אינה נתמכת (נדרשת AirXonix 1.37).", L"AirXonix HD", MB_ICONERROR|MB_RTLREADING|MB_RIGHT); return; }
  struct { uint32_t a; const void* f; } t[] = {
    {0x42353f, hZero}, {0x423c1b, hZero}, {0x405da0, hEnum}, {0x40770c, stubInit}, {0x405500, hNop}, {0x405530, hNop}, {0x406f80, hNop}, {0x405890, hOne},
    {0x4055b0, hAtlas}, {0x405560, hOne}, {0x4056b0, hBind}, {0x4056e0, hZ}, {0x405720, hBlend}, {0x405770, hOne}, {0x405b00, hNop}, {0x405b70, hClear}, {0x405c50, hBegin}, {0x405ce0, hEnd},
    {0x40bea0, hMesh}, {0x40cd30, hQuads}, {0x40dc70, hSprites}, {0x40df20, hFull}, {0x40b8e0, hText}, {0x40e4b0, hHud}, {0x420bf0, hNop},
    {0x401490, h1490}, {0x401570, h1570}, {0x401610, h1610}, {0x401160, h1160}, {0x4011d0, h11d0}, {0x401240, h1240}};
  for (auto& p : t) patchJmp(p.a, p.f);
  void* d = (void*)hDialog; patchBytes(0x4371e0, &d, 4);
  // losing the focus waited for the sound thread without a limit: if that thread is not running the game hung for good. Now it waits 5 ms.
  patchBytes(0x409822, "\x90\x90", 2); patchBytes(0x40987d, "\x90\x90", 2);
  patchCall(0x409884, (void*)hAway); patchBytes(0x409889, "\x90", 1);      // was WaitMessage
  HANDLE me = 0; DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &me, 0, 0, DUPLICATE_SAME_ACCESS); if (me) CloseHandle(CreateThread(0, 0, watchdog, me, 0, 0));
  G_Install(); logf("patched");
}

extern "C" HRESULT WINAPI X_DirectDrawCreateEx(GUID*, void**, REFIID, IUnknown*) { return E_FAIL; }
extern "C" HRESULT WINAPI X_DirectDrawEnumerateExA(void*, void*, DWORD) { return S_OK; }
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, void*) {
  if (r == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(h); wchar_t p[MAX_PATH]; GetModuleFileNameW(h, p, MAX_PATH); g_dir = p; g_dir = g_dir.substr(0, g_dir.find_last_of(L'\\')+1)+L"hd\\";
    SetProcessDPIAware(); LoadSettings(); loadTest(); install();
  }
  return TRUE;
}
