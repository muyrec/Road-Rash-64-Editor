// Windows shell: plain Win32 + OpenGL 1.1, so one exe runs on Windows 7 to 11 without installing anything.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <GL/gl.h>
#include <string>
#include "app.h"
#include "gfx.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static HWND wnd; static HDC dc; static int frames = 6; static bool ready = false;
static std::wstring wide(const std::string &s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n); w.resize(n - 1); return w; }
static std::string narrow(const std::wstring &s) { int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, nullptr, 0, 0, 0); std::string w(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, &w[0], n, 0, 0); w.resize(n - 1); return w; }
static void readTo(FileKind k, const wchar_t *path) {
    std::vector<uint8_t> b; HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h != INVALID_HANDLE_VALUE) { LARGE_INTEGER n; if (GetFileSizeEx(h, &n) && n.QuadPart > 0 && n.QuadPart < 0x10000000) { b.resize((size_t)n.QuadPart); DWORD got = 0; if (!ReadFile(h, b.data(), (DWORD)b.size(), &got, 0) || got != b.size()) b.clear(); } CloseHandle(h); } appFile(k, b);
}
static void openFile(FileKind k) {
    static const wchar_t *const F[] = {L"Nintendo 64 ROM\0*.z64;*.n64;*.v64;*.zip\0All files\0*.*\0", L"Project file\0*.json\0All files\0*.*\0", L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga\0All files\0*.*\0"};
    wchar_t p[4096] = L""; OPENFILENAMEW o = {sizeof o}; o.hwndOwner = wnd; o.lpstrFilter = F[k]; o.lpstrFile = p; o.nMaxFile = 4096; o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER; if (GetOpenFileNameW(&o)) readTo(k, p); frames = 6;
}
static void saveFile(const std::string &name, const std::vector<uint8_t> &d) {
    wchar_t p[4096]; lstrcpynW(p, wide(name).c_str(), 4096); std::wstring ext = wide(name.substr(name.rfind('.') + 1)), f = ext + L" file"; f += L'\0'; f += L"*." + ext; f += L'\0'; f += L'\0'; OPENFILENAMEW o = {sizeof o}; o.hwndOwner = wnd; o.lpstrFilter = f.c_str(); o.lpstrDefExt = ext.c_str(); o.lpstrFile = p; o.nMaxFile = 4096; o.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER; frames = 6; if (!GetSaveFileNameW(&o)) return;
    HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD n = 0; bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, d.data(), (DWORD)d.size(), &n, 0) && n == d.size(); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); std::string s = narrow(p); appSaved(ok, ok ? s.substr(s.find_last_of("\\/") + 1) : "Windows could not write that file. Try another folder.");
}
static void draw() { static LARGE_INTEGER f, last; LARGE_INTEGER now; if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&last); } QueryPerformanceCounter(&now); float dt = float(double(now.QuadPart - last.QuadPart) / f.QuadPart); last = now; ImGui_ImplWin32_NewFrame(); if (appFrame(dt)) frames = frames > 2 ? frames : 2; SwapBuffers(dc); }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (!ready) return DefWindowProcW(h, m, w, l); if (m != WM_TIMER) frames = frames > 4 ? frames : 4; float x = (float)GET_X_LPARAM(l), y = (float)GET_Y_LPARAM(l);
    if (m == WM_LBUTTONUP || m == WM_RBUTTONUP || m == WM_MBUTTONUP) appPointer(2, 1, x, y, 0);   // before ImGui lets go of the mouse, which reads as a cancel
    LRESULT r = ImGui_ImplWin32_WndProcHandler(h, m, w, l); bool ctrl = GetKeyState(VK_CONTROL) < 0;
    switch (m) {
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: SetCapture(h); appPointer(0, 1, x, y, GetKeyState(VK_SHIFT) < 0 ? 1 : 0); return 0;
        case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: SetCapture(h); appPointer(0, 1, x, y, 1); return 0;
        case WM_MOUSEMOVE: appPointer(1, 1, x, y, 0); return 0;
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: ReleaseCapture(); return 0;
        case WM_CAPTURECHANGED: if ((HWND)l != h) appPointer(3, 1, 0, 0, 0); return 0;
        case WM_MOUSEWHEEL: { POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); appWheel(GET_WHEEL_DELTA_WPARAM(w) / 120.f, (float)p.x, (float)p.y); return 0; }
        case WM_KEYDOWN: if (ctrl && w == 'Z') appKey(GetKeyState(VK_SHIFT) < 0 ? 'y' : 'z'); else if (ctrl && w == 'Y') appKey('y'); else if (ctrl && w == 'S') appKey('s'); else if (w == VK_DELETE) appKey('d'); else if (w == VK_ESCAPE) appKey('e'); break;
        case WM_SIZE: if (w != SIZE_MINIMIZED) { appResize(LOWORD(l), HIWORD(l), 0, 0, 0, 0); draw(); } return 0;
        case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize = {700, 520}; return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: ValidateRect(h, 0); return 0;
        case WM_DROPFILES: { wchar_t p[4096]; if (DragQueryFileW((HDROP)w, 0, p, 4096)) { std::string e = narrow(p); for (char &c : e) c = (char)tolower(c); e = e.substr(e.rfind('.') + 1); readTo(e == "json" ? FILE_PROJECT : e == "png" || e == "jpg" || e == "jpeg" || e == "bmp" ? FILE_IMAGE : FILE_ROM, p); } DragFinish((HDROP)w); return 0; }
        case WM_DESTROY: appPause(); PostQuitMessage(0); return 0;
        case WM_ENDSESSION: appPause(); return 0;
    }
    return r ? r : DefWindowProcW(h, m, w, l);
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
    if (auto f = (BOOL(WINAPI *)())(void *)GetProcAddress(GetModuleHandleW(L"user32"), "SetProcessDPIAware")) f();
    WNDCLASSW c = {}; c.style = CS_OWNDC | CS_DBLCLKS; c.lpfnWndProc = proc; c.hInstance = inst; c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); c.hCursor = LoadCursor(0, IDC_ARROW); c.lpszClassName = L"RR64Editor"; RegisterClassW(&c);
    HDC s = GetDC(0); float scale = GetDeviceCaps(s, LOGPIXELSX) / 96.f; ReleaseDC(0, s); RECT a; SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0); int W = int(1240 * scale), H = int(800 * scale); if (W > a.right - a.left) W = a.right - a.left; if (H > a.bottom - a.top) H = a.bottom - a.top;
    wnd = CreateWindowExW(WS_EX_ACCEPTFILES, c.lpszClassName, L"Road Rash 64 Editor", WS_OVERLAPPEDWINDOW, a.left + (a.right - a.left - W) / 2, a.top + (a.bottom - a.top - H) / 2, W, H, 0, 0, inst, 0); dc = GetDC(wnd);
    PIXELFORMATDESCRIPTOR p = {sizeof p, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32}; p.cDepthBits = 24; int pf = ChoosePixelFormat(dc, &p); HGLRC gl; if (!pf || !SetPixelFormat(dc, pf, &p) || !(gl = wglCreateContext(dc)) || !wglMakeCurrent(dc, gl)) { MessageBoxW(wnd, L"OpenGL could not start. Install the latest graphics driver for this PC, then try again.", L"Road Rash 64 Editor", MB_ICONERROR); return 1; }
    glProc = [](const char *n) { void *q = (void *)wglGetProcAddress(n); return (intptr_t)q > 3 && (intptr_t)q != -1 ? q : nullptr; }; if (auto sw = (BOOL(WINAPI *)(int))glProc("wglSwapIntervalEXT")) sw(1);
    wchar_t dir[MAX_PATH]; Platform q; if (SUCCEEDED(SHGetFolderPathW(0, CSIDL_APPDATA, 0, 0, dir))) { std::wstring d = std::wstring(dir) + L"\\Road Rash 64 Editor"; CreateDirectoryW(d.c_str(), 0); q.dataDir = narrow(d) + "\\"; }
    q.openFile = openFile; q.saveFile = saveFile; appInit(q, scale); ImGui_ImplWin32_InitForOpenGL(wnd); appGlInit(); RECT r; GetClientRect(wnd, &r); appResize(r.right, r.bottom, 0, 0, 0, 0); ready = true; ShowWindow(wnd, show);
    int n = 0; if (LPWSTR *v = CommandLineToArgvW(GetCommandLineW(), &n)) { if (n > 1) readTo(FILE_ROM, v[1]); LocalFree(v); }
    for (MSG m;;) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) return 0; TranslateMessage(&m); DispatchMessageW(&m); } if (IsIconic(wnd)) { WaitMessage(); continue; } if (frames > 0) { frames--; draw(); Sleep(1); } else MsgWaitForMultipleObjects(0, 0, FALSE, 500, QS_ALLINPUT); }
}
