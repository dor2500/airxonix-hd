// Start window (replaces the original video-mode dialog).
#include "render.h"
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>
#include <commdlg.h>
#include <shellapi.h>
#pragma comment(lib, "comdlg32")
enum { RES = 100, MODE, QUAL, LANG_, HEROC, EXTRA, VSYNC, PLAY, QUIT, VIEW_, GLASS, SONG, GIFT, DUAL, GMODE, CHAL };
const int BAN = HEROES;      // index of the banner picture
static HWND dlg, ctl[200]; static HFONT fnt, big; static HBITMAP art[HEROES+1]; static std::vector<std::pair<int, int>> modes; static int result; static float dpi; static HBRUSH bg;
static int S(int v) { return (int)(v*dpi+.5f); }
static bool he() { return g_set.hebrew != 0; }
static const wchar_t* tr(const wchar_t* h, const wchar_t* e) { return he() ? h : e; }
static HBITMAP load(const std::wstring& f, int w, int h) {
  Img i; if (!loadImg(f, i)) return 0; BITMAPINFO bi = {}; bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = i.w; bi.bmiHeader.biHeight = -i.h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; for (auto& p : i.p) p = (p & 0xff00ff00) | (p & 255) << 16 | ((p >> 16) & 255);
  HDC s = GetDC(0), d = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, w, h); HGDIOBJ o = SelectObject(d, b); SetStretchBltMode(d, HALFTONE); SetBrushOrgEx(d, 0, 0, 0); StretchDIBits(d, 0, 0, w, h, 0, 0, i.w, i.h, i.p.data(), &bi, 0, SRCCOPY); SelectObject(d, o); DeleteDC(d); ReleaseDC(0, s); return b;
}
static void combo(int id, int x, int y, int w, std::vector<std::wstring> items, int sel) { ctl[id] = CreateWindowExW(0, L"COMBOBOX", 0, WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST, S(x), S(y), S(w), S(320), dlg, (HMENU)(INT_PTR)id, 0, 0); for (auto& s : items) ComboBox_AddString(ctl[id], s.c_str()); ComboBox_SetCurSel(ctl[id], sel); SetWindowFont(ctl[id], fnt, 0); }
static void text(int x, int y, int w, const wchar_t* s) { HWND h = CreateWindowExW(0, L"STATIC", s, WS_CHILD|WS_VISIBLE|SS_LEFT, S(x), S(y+5), S(w), S(24), dlg, 0, 0, 0); SetWindowFont(h, fnt, 0); }
static void button(int id, int x, int y, int w, int h, const wchar_t* s, DWORD st) { ctl[id] = CreateWindowExW(0, L"BUTTON", s, WS_CHILD|WS_VISIBLE|WS_TABSTOP|st, S(x), S(y), S(w), S(h), dlg, (HMENU)(INT_PTR)id, 0, 0); SetWindowFont(ctl[id], id == PLAY ? big : fnt, 0); }
static void fill() {
  for (HWND c; (c = GetWindow(dlg, GW_CHILD));) DestroyWindow(c); Settings& s = g_set; LONG ex = GetWindowLongW(dlg, GWL_EXSTYLE); SetWindowLongW(dlg, GWL_EXSTYLE, he() ? ex|WS_EX_LAYOUTRTL : ex & ~WS_EX_LAYOUTRTL);
  std::vector<std::wstring> r; int sel = 0; for (size_t i = 0; i < modes.size(); i++) { wchar_t b[64]; swprintf_s(b, L"\u202a%d × %d\u202c%s", modes[i].first, modes[i].second, modes[i].second == 2160 ? L"  (4K)" : modes[i].second == 1440 ? L"  (2K)" : L""); r.push_back(b); if (modes[i].first == s.w && modes[i].second == s.h) sel = (int)i; }
  int x = 24, f = 170, w = 250, y = 244, d = 39; text(x, y, 140, tr(L"רזולוציה", L"Resolution")); combo(RES, f, y, w, r, sel); y += d; text(x, y, 140, tr(L"תצוגה", L"Display")); combo(MODE, f, y, w, {tr(L"מסך מלא", L"Full screen"), tr(L"חלון", L"Window")}, !s.fullscreen);
  y += d; text(x, y, 140, tr(L"איכות גרפיקה", L"Quality")); combo(QUAL, f, y, w, {tr(L"רגילה", L"Normal"), tr(L"גבוהה", L"High"), tr(L"מרבית", L"Ultra")}, s.msaa >= 8 ? 2 : s.quality >= 2 ? 1 : 0); y += d; text(x, y, 140, tr(L"שפה", L"Language")); combo(LANG_, f, y, w, {L"עברית", L"English"}, !s.hebrew);
  y += d; text(x, y, 140, tr(L"דמות", L"Character")); combo(HEROC, f, y, w, std::vector<std::wstring>(he() ? kHeroHe : kHeroEn, (he() ? kHeroHe : kHeroEn)+HEROES), s.hero);
  y += d; text(x, y, 140, tr(L"מצב משחק", L"Game mode")); combo(GMODE, f, y, w, {tr(L"רגיל", L"Normal"), tr(L"שוד בשמיים", L"Sky heist")}, s.heist);
  y += d; text(x, y, 140, tr(L"רמת אתגר", L"Challenge")); combo(CHAL, f, y, w, {tr(L"רגיל", L"Standard"), tr(L"מאסטר (מוגבר)", L"Master (Boosted)"), tr(L"אקסטרים אולטרה ריקרול", L"Extreme Ultra Rickroll")}, s.challenge);
  y += d; text(x, y, 140, tr(L"מצלמה", L"Camera")); combo(VIEW_, f, y, w, {tr(L"קלאסית, מלמעלה", L"Classic, from above"), tr(L"תלת־ממד, מבט קרוב", L"3D, close view"), tr(L"תלת־ממד, מבט טייס", L"3D, chase view"), tr(L"תלת־ממד, מתוך התא", L"3D, cockpit")}, s.view);
  y += d; text(x, y, 140, tr(L"משקפי תלת־ממד", L"3D glasses")); combo(GLASS, f, y, w, {tr(L"בלי", L"Off"), tr(L"אדום־כחול", L"Red/cyan"), tr(L"טלוויזיית 3D", L"3D TV, side by side")}, s.stereo);
  y += d; text(x, y, 140, tr(L"מסכים", L"Screens")); combo(DUAL, f, y, w, {tr(L"מסך אחד", L"One screen"), tr(L"שני מסכים: זווית נוספת", L"Two: another angle"), tr(L"שני מסכים: לוח אחד ענק", L"Two: one huge board")}, s.dual);
  y += d; text(x, y, 140, tr(L"שיר למסיבה", L"Party song")); { std::wstring n = s.song.empty() ? tr(L"המנגינה של המשחק", L"The built-in tune") : s.song.substr(s.song.find_last_of(L'\\')+1); button(SONG, f, y, w, 30, n.c_str(), BS_PUSHBUTTON); }
  y += d; button(EXTRA, x, y, 396, 26, tr(L"אויבים, מכשולים וכוחות חדשים", L"New enemies, obstacles and power-ups"), BS_AUTOCHECKBOX); Button_SetCheck(ctl[EXTRA], s.extras); button(VSYNC, x, y+28, 396, 26, tr(L"סנכרון למסך (VSync)", L"VSync"), BS_AUTOCHECKBOX); Button_SetCheck(ctl[VSYNC], s.vsync);
  button(GIFT, 450, 446, 180, 34, tr(L"♪ מתנה בשבילך", L"♪ A gift for you"), 0); button(PLAY, 450, 638, 180, 56, tr(L"שחק", L"Play"), BS_DEFPUSHBUTTON); text(x, y+58, 620, tr(L"במשחק: F4 דמות, F5 מצלמה, F6 משקפיים, F7 מסיבה, F8 מסכים, F9 שוד, F10 אולטרה ריקרול", L"In game: F4 hero, F5 camera, F6 3D, F7 party, F8 screens, F9 heist, F10 Ultra Rickroll")); button(QUIT, 450, 700, 180, 32, tr(L"יציאה", L"Exit"), 0); SetWindowTextW(dlg, L"AirXonix HD"); InvalidateRect(dlg, 0, 1); SetFocus(ctl[PLAY]);
}
static void read() { Settings& s = g_set; auto& m = modes[std::max(0, ComboBox_GetCurSel(ctl[RES]))]; s.w = m.first; s.h = m.second; s.fullscreen = !ComboBox_GetCurSel(ctl[MODE]); int q = ComboBox_GetCurSel(ctl[QUAL]); s.quality = q ? 2 : 1; s.msaa = q == 2 ? 8 : q == 1 ? 4 : 2; s.hebrew = !ComboBox_GetCurSel(ctl[LANG_]); s.hero = std::max(0, ComboBox_GetCurSel(ctl[HEROC])); s.view = std::max(0, ComboBox_GetCurSel(ctl[VIEW_])); s.stereo = std::max(0, ComboBox_GetCurSel(ctl[GLASS])); s.dual = std::max(0, ComboBox_GetCurSel(ctl[DUAL])); s.heist = ComboBox_GetCurSel(ctl[GMODE]) == 1; s.challenge = std::max(0, ComboBox_GetCurSel(ctl[CHAL])); s.extras = Button_GetCheck(ctl[EXTRA]); s.vsync = Button_GetCheck(ctl[VSYNC]); }
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
  switch (m) {
    case WM_COMMAND: {
      int id = LOWORD(a), n = HIWORD(a); if (id == PLAY || id == IDOK) { Settings o = g_set; read(); if (o.w != g_set.w || o.h != g_set.h || o.msaa != g_set.msaa || o.quality != g_set.quality) g_set.lite = 0; SaveSettings(); result = 1; DestroyWindow(w); } else if (id == QUIT || id == IDCANCEL) { result = 0; DestroyWindow(w); }
      else if (id == GIFT) ShellExecuteW(w, L"open", L"https://www.youtube.com/watch?v=dQw4w9WgXcQ", 0, 0, SW_SHOWNORMAL);      // the official video
      else if (id == SONG) {      // the player's own music file; cancelling goes back to the built-in tune
        read(); wchar_t f[MAX_PATH] = L"", cd[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, cd); OPENFILENAMEW o = {sizeof o}; o.hwndOwner = w; o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrFilter = L"MP3, WAV, M4A\0*.mp3;*.wav;*.m4a;*.wma\0"; o.Flags = OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY; o.lpstrTitle = tr(L"בחירת שיר למסיבה", L"Choose a party song");
        g_set.song = GetOpenFileNameW(&o) ? f : L""; SetCurrentDirectoryW(cd); PostMessageW(w, WM_APP, 0, 0);
      }
      else if (id == LANG_ && n == CBN_SELCHANGE) { read(); PostMessageW(w, WM_APP, 0, 0); } else if (id == HEROC && n == CBN_SELCHANGE) { g_set.hero = ComboBox_GetCurSel(ctl[HEROC]); InvalidateRect(w, 0, 0); } return 0; }
    case WM_APP: fill(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
      PAINTSTRUCT p; HDC d = BeginPaint(w, &p); RECT r; GetClientRect(w, &r); FillRect(d, &r, bg); HDC c = CreateCompatibleDC(d); DWORD keep = he() ? NOMIRRORBITMAP : 0;
      HGDIOBJ o = SelectObject(c, art[BAN]); BitBlt(d, 0, 0, r.right, S(232), c, 0, 0, SRCCOPY|keep); int h = std::max(0, std::min(HEROES-1, g_set.hero)); if (art[h]) { SelectObject(c, art[h]); BitBlt(d, S(450), S(250), S(180), S(180), c, 0, 0, SRCCOPY|keep); } SelectObject(c, o); DeleteDC(c); EndPaint(w, &p); return 0; }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)a, RGB(20, 28, 48)); SetBkMode((HDC)a, TRANSPARENT); return (LRESULT)bg;
    case WM_CLOSE: result = 0; DestroyWindow(w); return 0;
    case WM_DESTROY: dlg = 0; return 0;
  }
  return DefWindowProcW(w, m, a, b);
}
bool Launcher(HINSTANCE h) {
  // modern control style: borrow the manifest that ships with the shell
  wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); ACTCTXW ac = {sizeof ac}; ac.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID|ACTCTX_FLAG_SET_PROCESS_DEFAULT*0|ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID; ac.lpSource = L"shell32.dll"; ac.lpAssemblyDirectory = sys; ac.lpResourceName = MAKEINTRESOURCEW(124); HANDLE ctx = CreateActCtxW(&ac); ULONG_PTR ck = 0; if (ctx != INVALID_HANDLE_VALUE) ActivateActCtx(ctx, &ck);
  INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic); HDC dc = GetDC(0); dpi = GetDeviceCaps(dc, LOGPIXELSY)/96.f; ReleaseDC(0, dc); { RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); dpi = std::min(dpi, (wa.bottom-wa.top-48)/774.f); } modes.clear(); DEVMODEW dm = {}; dm.dmSize = sizeof dm;
  for (int i = 0; EnumDisplaySettingsW(0, i, &dm); i++) if (dm.dmPelsWidth >= 1024 && dm.dmPelsHeight >= 720 && dm.dmPelsWidth*9 >= dm.dmPelsHeight*12) modes.push_back({dm.dmPelsWidth, dm.dmPelsHeight}); modes.push_back({g_set.w, g_set.h}); std::sort(modes.begin(), modes.end(), [](auto& a, auto& b) { return a.second != b.second ? a.second > b.second : a.first > b.first; }); modes.erase(std::unique(modes.begin(), modes.end()), modes.end());
  bg = CreateSolidBrush(RGB(236, 240, 248)); fnt = CreateFontW(-S(15), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); big = CreateFontW(-S(24), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  int W = S(654), H = S(774); for (int i = 0; i < HEROES; i++) art[i] = load(g_dir+L"ui\\hero"+std::to_wstring(i)+L".png", S(180), S(180)); art[BAN] = load(g_dir+L"ui\\banner.png", W, S(232));
  WNDCLASSW wc = {}; wc.lpfnWndProc = proc; wc.hInstance = h; wc.hCursor = LoadCursorW(0, IDC_ARROW); wc.lpszClassName = L"AirXonixHDStart"; wc.hIcon = LoadIconW(h, MAKEINTRESOURCEW(101)); RegisterClassW(&wc); DWORD st = WS_POPUP|WS_CAPTION|WS_SYSMENU; RECT r = {0, 0, W, H}; AdjustWindowRect(&r, st, 0);
  dlg = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"AirXonix HD", st, (GetSystemMetrics(SM_CXSCREEN)-(r.right-r.left))/2, (GetSystemMetrics(SM_CYSCREEN)-(r.bottom-r.top))/2, r.right-r.left, r.bottom-r.top, 0, 0, h, 0); result = 0; fill(); ShowWindow(dlg, SW_SHOW); SetForegroundWindow(dlg);
  MSG m; while (dlg && GetMessageW(&m, 0, 0, 0) > 0) if (!IsDialogMessageW(dlg, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
  if (ck) DeactivateActCtx(0, ck); for (auto& b : art) { if (b) DeleteObject(b); b = 0; } hEnumRefresh(); return result != 0;
}
