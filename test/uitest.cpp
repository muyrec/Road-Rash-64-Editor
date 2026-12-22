// Headless run of the real interface on Linux (EGL), with scripted taps. uitest rom w h scale touch script outprefix
#include "../src/app.h"
#include "../src/gfx.h"
#include "imgui.h"
#include <EGL/egl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <iostream>
#include <sstream>
static std::string rom, img, out; static std::vector<uint8_t> rd(const std::string &p) { std::ifstream f(p, std::ios::binary); return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}); }
static bool tch; static void ptr(int a, int id, float x, float y) { appPointer(a, id, x, y, 0); if (!tch && id == 1) { ImGuiIO &io = ImGui::GetIO(); io.AddMousePosEvent(x, y); if (a != 1) io.AddMouseButtonEvent(0, a == 0); } }
static std::string proj, asked; static int W, H;
int main(int c, char **v) {
    W = atoi(v[2]); H = atoi(v[3]); rom = v[1]; out = v[7]; EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d, 0, 0);
#ifdef ES
    eglBindAPI(EGL_OPENGL_ES_API); EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, rt = EGL_OPENGL_ES3_BIT;
#else
    eglBindAPI(EGL_OPENGL_API); EGLint ca[] = {EGL_NONE}, rt = EGL_OPENGL_BIT; glProc = [](const char *n) { return getenv("NOVBO") ? nullptr : (void *)eglGetProcAddress(n); };
#endif
    EGLint a[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, rt, EGL_DEPTH_SIZE, 24, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE}, n; EGLConfig cf; eglChooseConfig(d, a, &cf, 1, &n); EGLint pa[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE}; EGLSurface s = eglCreatePbufferSurface(d, cf, pa); eglMakeCurrent(d, s, s, eglCreateContext(d, cf, 0, ca)); if (n < 1 || eglGetError() != EGL_SUCCESS) printf("egl config %d\n", n);
    Platform p; p.touch = tch = atoi(v[5]); p.dataDir = out + "_data_"; p.openFile = [](FileKind k) { appFile(k, rd(k == FILE_ROM ? rom : k == FILE_PROJECT ? proj : img)); };
    p.saveFile = [](const std::string &n, const std::vector<uint8_t> &b) { std::string f = n; for (char &c : f) if (c == ' ') c = '_'; std::ofstream(out + "_" + f, std::ios::binary).write((const char *)b.data(), b.size()); printf("saved %s %zu\n", n.c_str(), b.size()); appSaved(true, n); };
    p.askText = [](const std::string &t, const std::string &o, bool) { asked = t; printf("ask %s [%s]\n", t.c_str(), o.c_str()); }; appInit(p, atof(v[4])); appGlInit(); appResize(W, H, 0, 0, 0, 0);
    std::ifstream f(v[6]); std::string l; auto run = [](int n) { for (int i = 0; i < n; i++) appFrame(.033f); };
    while (std::getline(f, l)) {
        std::istringstream q(l); std::string k; float x, y, x2, y2; q >> k;
        if (k == "vtx") { ImDrawData *dd = ImGui::GetDrawData(); int mx = 0; for (int i = 0; dd && i < dd->CmdListsCount; i++) mx = std::max(mx, dd->CmdLists[i]->VtxBuffer.Size); printf("vtx total %d max list %d\n", dd ? dd->TotalVtxCount : 0, mx); }
        if (k == "wheel") { int n; q >> n >> x >> y; for (int i = 0; i < n; i++) { appWheel(-1, x, y); run(1); } }
        if (k == "tap") { q >> x >> y; ptr(0, 1, x, y); run(2); ptr(2, 1, x, y); run(6); }
        if (k == "drag") { q >> x >> y >> x2 >> y2; ptr(0, 1, x, y); run(1); for (int i = 1; i <= 24; i++) { ptr(1, 1, x + (x2 - x) * i / 24, y + (y2 - y) * i / 24); run(1); } ptr(2, 1, x2, y2); run(20); }
        if (k == "pinch") { q >> x >> y >> x2 >> y2; ptr(0, 1, x - x2, y); ptr(0, 2, x + x2, y); run(1); for (int i = 1; i <= 20; i++) { float r = x2 + (y2 - x2) * i / 20; ptr(1, 1, x - r, y); ptr(1, 2, x + r, y); run(1); } ptr(2, 1, 0, 0); ptr(2, 2, 0, 0); run(4); }
        if (k == "run") { q >> x; run((int)x); } if (k == "text") { std::getline(q, l); appText(l.substr(1)); run(6); } if (k == "key") { std::string z; q >> z; appKey(z[0]); run(4); } if (k == "back") printf("back %d\n", appBack()), run(3); if (k == "img") q >> img; if (k == "proj") q >> proj; if (k == "lose") { appGlInit(); run(4); } if (k == "pause") appPause();
        if (k == "shot") { std::string n; q >> n; run(2); std::vector<uint8_t> b(W * H * 4), r(W * H * 3); gfx::readPixels(W, H, b.data()); for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < W; xx++) memcpy(&r[(yy * W + xx) * 3], &b[((H - 1 - yy) * W + xx) * 4], 3); std::ofstream o(out + "_" + n + ".ppm", std::ios::binary); o << "P6\n" << W << " " << H << "\n255\n"; o.write((char *)r.data(), r.size()); }
    }
}
