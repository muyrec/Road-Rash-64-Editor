// Road Rash 64 editor - map view, tools and panels. Shared by Windows and Android.
#include "app.h"
#include "core.h"
#include "gfx.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "fonts.inc"
#include "../third_party/miniz.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
static FILE *fileOpen(const std::string &p, const char *m) { wchar_t w[1024], k[8]; MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, w, 1024); MultiByteToWideChar(CP_UTF8, 0, m, -1, k, 8); return _wfopen(w, k); }
#else
static FILE *fileOpen(const std::string &p, const char *m) { return fopen(p.c_str(), m); }
#endif
using namespace ImGui;
static const float PI = 3.14159265f, SKY[3] = {.612f, .769f, .863f};
enum Mode { OBJ, ITEM, RACE, PATH, LAND, SURF, TEX, MODES };
static const char *const TABS[MODES] = {"Objects", "Weapons", "Races", "Paths", "Terrain", "Surfaces", "Textures"};
static const u32 SURF_COL[15] = {0, 0x8c8c8c, 0x9b4fa5, 0x3fa3a3, 0xa8a040, 0xf0f0f0, 0xd2722a, 0x8fe08a, 0xc3c3c3, 0xb0905a, 0x2f8f3a, 0x8a7a2a, 0xffff8a, 0x3a6cff, 0xff9a3c};
static const ImU32 HOT = IM_COL32(255, 82, 54, 255), GO = IM_COL32(95, 208, 104, 255), ROAD = IM_COL32(255, 217, 64, 255), WHITE = IM_COL32(244, 243, 239, 255), INK = IM_COL32(26, 10, 6, 255), DEEP = IM_COL32(26, 28, 31, 255), CARD = IM_COL32(54, 58, 64, 255), DIM = IM_COL32(180, 183, 188, 255);

// ---------- state ----------
static Platform plat; static float S = 1; static int W = 1, H = 1, insL, insT, insR, insB; static ImFont *body, *head;
static Rom R; static bool open_ = false, menu = false, about = false, loading = false; static Bytes pendingRom; static bool pendingRemember = false; static std::string err;
static Mode mode = OBJ; static int selKind = -1, selN = 0; static bool pickType = false; static float stepSize = 5; static int curRace = 0;
static std::function<void(const Hit &)> placing; static std::string hint, toast; static float toastT = 0;
static struct { bool on = true; int kind = 0; float r = 40, s = 4; } brush; static int paint = 14;
static struct { int id = -1, page = 0, frame = 0, where = 0; std::string q; } tex; static std::string findQ;
static struct { float x = 0, y = 0, z = 0, h = 0, pitch = .5f, d = 260; } eye;
static struct { float x, y, w, h; } view; static int busy = 6;
static bool wide() { return W > 860 * S || (W > H && W > 600 * S); }

struct ByteEdit { u32 a; u8 o, n; }; struct ObjEdit { int n; bool had, has; Object o, w; }; struct Entry { std::vector<ByteEdit> b; std::vector<ObjEdit> o; };
static std::vector<Entry> undo, redo; static std::map<u32, u8> txB; static std::map<int, ObjEdit> txO; static float saveT = -1;

// graphics data
static std::vector<gfx::Vertex> mapV; static std::vector<u32> mapI, surfI; static int gMap = -1, gSurf = -1; static bool surfDirty = true;
struct Batch { int tex; u32 first, count; }; struct Chunk { float box[6]; std::vector<Batch> b; }; static std::vector<Chunk> chunks;
struct ModelG { std::vector<gfx::Vertex> v; std::vector<u32> i; std::vector<Batch> b; float c[3], rad; int g; unsigned thumb; bool made; }; static std::vector<ModelG> models;
struct Batch15 { u32 first, count; }; static Batch15 surfB[15];
static std::vector<unsigned> glTex, glList; static unsigned iconT[17];
struct Mark { int k, n; float x, y, z; ImU32 c; }; static std::vector<Mark> marks; struct Line { float a[3], b[3]; ImU32 c; }; static std::vector<Line> lines;
static std::map<std::pair<int, int>, float> heights;

static std::string words(std::string s) { if (plat.touch) return s; const char *w[2][2] = {{"Tap", "Click"}, {"tap", "click"}}; for (auto &p : w) for (size_t i = 0; (i = s.find(p[0], i)) != std::string::npos; i += 5) s.replace(i, 3, p[1]); return s; }   // a mouse clicks
static void say(const std::string &s) { toast = words(s); toastT = 3.4f; busy = 6; }
static float px(float v) { return v * S; }
static ImU32 rgb(u32 c, int a = 255) { return IM_COL32(c >> 16 & 255, c >> 8 & 255, c & 255, a); }

// ---------- edits and undo ----------
static void put(u32 a, const u8 *p, size_t n) { for (size_t i = 0; i < n; i++) { txB.emplace(a + (u32)i, R.rom[a + i]); R.rom[a + i] = p[i]; } }
static void put16(u32 a, int v) { u8 b[2] = {u8(v >> 8), u8(v)}; put(a, b, 2); }
static void put32(u32 a, u32 v) { u8 b[4] = {u8(v >> 24), u8(v >> 16), u8(v >> 8), u8(v)}; put(a, b, 4); }
static void putF(u32 a, float f) { u32 v; memcpy(&v, &f, 4); put32(a, v); }
static void touch(int n) { if (txO.count(n)) return; ObjEdit e; e.n = n; Object *o = R.find(n); e.had = o; e.has = false; if (o) e.o = *o; txO[n] = e; }
static void rebuildMarks(); static void showEntry(const Entry &);
static void changed() { saveT = 2; busy = 6; }
static void commit() {
    Entry e; for (auto &p : txB) if (R.rom[p.first] != p.second) e.b.push_back({p.first, p.second, R.rom[p.first]});
    for (auto &p : txO) { ObjEdit x = p.second; Object *o = R.find(x.n); x.has = o; if (o) x.w = *o; if (x.had != x.has || (x.had && !x.o.same(x.w))) e.o.push_back(x); }
    txB.clear(); txO.clear(); if (e.b.empty() && e.o.empty()) return;
    showEntry(e); undo.push_back(std::move(e)); if (undo.size() > 200) undo.erase(undo.begin()); redo.clear(); changed();
}
static void setObj(int n, bool has, const Object &o) { auto it = std::lower_bound(R.objects.begin(), R.objects.end(), n, [](const Object &a, int v) { return a.n < v; }); bool here = it != R.objects.end() && it->n == n; if (has && here) *it = o; else if (has) R.objects.insert(it, o); else if (here) R.objects.erase(it); }
static void stepUndo(bool back) {
    auto &from = back ? undo : redo, &to = back ? redo : undo; if (from.empty() || !txB.empty()) return; Entry e = std::move(from.back()); from.pop_back();
    for (auto &x : e.b) R.rom[x.a] = back ? x.o : x.n; for (auto &x : e.o) setObj(x.n, back ? x.had : x.has, back ? x.o : x.w);
    showEntry(e); to.push_back(std::move(e)); changed();
}
static void refreshTex(int id) { if (glTex[id]) { gfx::freeTexture(glTex[id]); glTex[id] = 0; } if (glList[id]) { gfx::freeTexture(glList[id]); glList[id] = 0; } if (!R.textures[id].onMap) for (auto &m : models) if (m.thumb) { gfx::freeTexture(m.thumb); m.thumb = 0; m.made = false; } }
static void syncVertex(u32 i) { mapV[i].x = R.map.x[i]; mapV[i].y = R.map.y[i]; mapV[i].z = R.map.z[i]; }
static std::vector<std::pair<u32, int>> texAt;
static void showEntry(const Entry &e) {          // bring the picture up to date with an edit
    std::set<u32> parts; int last = -1; bool land = false;
    for (auto &x : e.b) {
        if (x.a >= at::map && x.a < 0xF6D440) { int v = R.vertexAt((x.a & ~1u) - 4); if (v >= 0) { R.readVertex(v); syncVertex(v); parts.insert(u32(&R.partOf(v) - &R.parts[0])); continue; } if (R.surfaceAt.count(x.a)) { surfDirty = true; continue; } }
        auto it = std::upper_bound(texAt.begin(), texAt.end(), std::make_pair(x.a, 1 << 30)); if (it == texAt.begin()) continue; --it; const Texture &t = R.textures[it->second];
        if (it->second != last && x.a >= t.addr + 64 && x.a < t.addr + 64 + t.stride * t.frames) refreshTex(last = it->second);
    }
    for (u32 p : parts) { Part &q = R.parts[p]; R.bounds(q); gfx::updateVertices(gMap, q.v0, q.v1 - q.v0); land = true; } if (land) heights.clear();
    rebuildMarks(); busy = 6;
}

// ---------- marks ----------
static float height(float x, float y) { auto k = std::make_pair((int)lroundf(x * 4), (int)lroundf(y * 4)); auto it = heights.find(k); if (it != heights.end()) return it->second; float z = 0; R.ground(x, y, z); return heights[k] = z; }
static void rebuildMarks() {
    marks.clear(); lines.clear(); if (!open_) return;
    auto pt = [](u32 a, float *o) { o[0] = R.gf(a); o[1] = R.gf(a + 4); o[2] = height(o[0], o[1]) + 2; };
    auto seg = [&](u32 a, u32 b) { Line l; pt(a, l.a); pt(b, l.b); l.c = ROAD; lines.push_back(l); };
    if (mode == OBJ) for (auto &o : R.objects) marks.push_back({OBJ, o.n, o.x, o.y, o.z + 1, HOT});
    if (mode == ITEM) for (u32 i = 0, n = R.g32(at::items); i < n; i++) { u32 a = at::items + 4 + i * 16; marks.push_back({ITEM, (int)i, R.gf(a), R.gf(a + 4), R.gf(a + 8) + 2, HOT}); }
    if (mode == RACE) {
        RoadLine road = R.raceLines(curRace)[0]; for (auto &s : road) for (size_t i = 1; i < s.size(); i++) seg(s[i - 1], s[i]);
        u32 a = at::races + curRace * 76; for (int e = 0; e < 2; e++) {
            float x = R.gf(a + 52 + e * 12), y = R.gf(a + 56 + e * 12), h = R.gf(a + 60 + e * 12), z = height(x, y) + 3, c = cosf(h), s = sinf(h), L = 22; ImU32 col = e ? IM_COL32(255, 60, 44, 255) : GO; marks.push_back({RACE, e, x, y, z, col});
            Line l = {{x, y, z}, {x + c * L, y + s * L, z}, col}; lines.push_back(l); for (int k : {-1, 1}) { Line q = {{x + c * L, y + s * L, z}, {x + c * L * .7f + s * k * 5, y + s * L * .7f - c * k * 5, z}, col}; lines.push_back(q); }
        }
    }
    if (mode == PATH) for (auto &s : R.segs) for (size_t i = 0; i < s.size(); i++) { float p[3]; pt(s[i], p); marks.push_back({PATH, (int)s[i], p[0], p[1], p[2], i && i + 1 < s.size() ? WHITE : IM_COL32(60, 225, 255, 255)}); if (i) seg(s[i - 1], s[i]); }
}

// ---------- 3D ----------
struct M4 { float m[16]; };
static M4 mul(const M4 &a, const M4 &b) { M4 r; for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) { r.m[c * 4 + i] = 0; for (int k = 0; k < 4; k++) r.m[c * 4 + i] += a.m[k * 4 + i] * b.m[c * 4 + k]; } return r; }
static M4 persp(float fov, float asp, float n, float f) { float t = 1 / tanf(fov / 2); M4 r = {{t / asp, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0}}; return r; }
static M4 look(const float e[3], const float f[3], const float r[3], const float u[3]) { M4 m = {{r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0, 0, 0, 0, 1}}; for (int i = 0; i < 3; i++) { const float *v = i == 0 ? r : i == 1 ? u : f; float d = v[0] * e[0] + v[1] * e[1] + v[2] * e[2]; m.m[12 + i] = i == 2 ? d : -d; } return m; }
static M4 VP; static float camP[3], camF[3], camR[3], camU[3]; static const float FOV = 50 * PI / 180;
static void aim() {
    float c = cosf(eye.pitch), s = sinf(eye.pitch), ch = cosf(eye.h), sh = sinf(eye.h);
    camF[0] = ch * c; camF[1] = sh * c; camF[2] = -s; camR[0] = sh; camR[1] = -ch; camR[2] = 0; camU[0] = ch * s; camU[1] = sh * s; camU[2] = c;
    camP[0] = eye.x - camF[0] * eye.d; camP[1] = eye.y - camF[1] * eye.d; camP[2] = eye.z - camF[2] * eye.d;
    VP = mul(persp(FOV, view.w / std::max(1.f, view.h), std::max(.5f, eye.d / 60), eye.d * 4 + 25000), look(camP, camF, camR, camU));
}
static bool project(float x, float y, float z, ImVec2 &o, float &depth) {
    const float *m = VP.m; float w = m[3] * x + m[7] * y + m[11] * z + m[15]; depth = w; if (w < std::max(.5f, eye.d / 60)) return false;
    o.x = view.x + (1 + (m[0] * x + m[4] * y + m[8] * z + m[12]) / w) * view.w / 2; o.y = view.y + (1 - (m[1] * x + m[5] * y + m[9] * z + m[13]) / w) * view.h / 2; return true;
}
static bool seen(const float b[6]) {             // box against the view
    const float *m = VP.m; int out[5] = {0, 0, 0, 0, 0};
    for (int i = 0; i < 8; i++) { float x = b[i & 1], y = b[2 + (i >> 1 & 1)], z = b[4 + (i >> 2)], X = m[0] * x + m[4] * y + m[8] * z + m[12], Y = m[1] * x + m[5] * y + m[9] * z + m[13], w = m[3] * x + m[7] * y + m[11] * z + m[15]; out[0] += X < -w; out[1] += X > w; out[2] += Y < -w; out[3] += Y > w; out[4] += w < 0; }
    for (int k : out) if (k == 8) return false; return true;
}
static Hit rayAt(float sx, float sy, bool col) { aim(); float t = tanf(FOV / 2), a = ((sx - view.x) / view.w * 2 - 1) * t * view.w / view.h, b = (1 - (sy - view.y) / view.h * 2) * t, d[3], l = 0; for (int i = 0; i < 3; i++) { d[i] = camF[i] + camR[i] * a + camU[i] * b; l += d[i] * d[i]; } l = sqrtf(l); for (float &v : d) v /= l; return R.ray(camP, d, col); }

static void buildMesh(const Mesh &m, std::vector<gfx::Vertex> &v, bool colour) { v.resize(m.addr.size()); for (size_t i = 0; i < v.size(); i++) { v[i] = {m.x[i], m.y[i], m.z[i], m.s[i], m.t[i], {255, 255, 255, 255}}; if (colour) memcpy(v[i].c, &m.rgb[i * 3], 3); } }
static void addTris(const Mesh &m, const std::vector<u32> &order, std::vector<u32> &idx, std::vector<Batch> &b) { for (u32 t : order) { if (b.empty() || b.back().tex != m.tex[t]) b.push_back({m.tex[t], (u32)idx.size(), 0}); for (int k = 0; k < 3; k++) idx.push_back(m.tri[t * 3 + k]); b.back().count += 3; } }
static void buildCpu() {                         // everything the graphics card needs, kept so it can be sent again
    buildMesh(R.map, mapV, true); mapI.clear(); chunks.clear(); std::map<int, std::vector<u32>> by; const int G = 14;
    for (auto &p : R.parts) { int cx = std::min(G - 1, std::max(0, int((p.x + 35000) / 70000 * G))), cy = std::min(G - 1, std::max(0, int((p.y + 35000) / 70000 * G))); auto &l = by[cy * G + cx]; for (u32 t = p.t0; t < p.t1; t++) l.push_back(t); }
    for (auto &c : by) { if (c.second.empty()) continue; std::stable_sort(c.second.begin(), c.second.end(), [](u32 a, u32 b) { return R.map.tex[a] < R.map.tex[b]; }); Chunk k; for (int i = 0; i < 3; i++) { k.box[i * 2] = 1e9f; k.box[i * 2 + 1] = -1e9f; } for (u32 t : c.second) for (int j = 0; j < 3; j++) { u32 v = R.map.tri[t * 3 + j]; float p[3] = {R.map.x[v], R.map.y[v], R.map.z[v]}; for (int i = 0; i < 3; i++) { k.box[i * 2] = std::min(k.box[i * 2], p[i]); k.box[i * 2 + 1] = std::max(k.box[i * 2 + 1], p[i]); } } k.box[5] += 1000; k.box[4] -= 1000; addTris(R.map, c.second, mapI, k.b); chunks.push_back(k); }
    models.assign(NUM_MODELS, ModelG());
    for (int i = 0; i < NUM_MODELS; i++) {
        ModelG &g = models[i]; const Mesh &m = R.models[i]; buildMesh(m, g.v, false); std::vector<u32> o(m.tex.size()); for (size_t k = 0; k < o.size(); k++) o[k] = (u32)k; std::stable_sort(o.begin(), o.end(), [&](u32 a, u32 b) { return m.tex[a] < m.tex[b]; }); addTris(m, o, g.i, g.b);
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (auto &v : g.v) { const float *p = &v.x; for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); } } g.rad = 0; for (int k = 0; k < 3; k++) g.c[k] = (lo[k] + hi[k]) / 2; for (auto &v : g.v) g.rad = std::max(g.rad, sqrtf(powf(v.x - g.c[0], 2) + powf(v.y - g.c[1], 2) + powf(v.z - g.c[2], 2)));
        g.g = -1; g.thumb = 0; g.made = false;
    }
    texAt.clear(); for (auto &t : R.textures) texAt.push_back({t.addr, t.id}); std::sort(texAt.begin(), texAt.end());
}
static void buildSurf() { std::vector<u32> by[15]; for (size_t t = 0; t < R.clist.size(); t++) { int s = R.rom[R.surfaces[R.clist[t]].addr]; if (s > 0 && s < 15) by[s].push_back((u32)t); } surfI.clear(); for (int s = 0; s < 15; s++) { surfB[s] = {(u32)surfI.size(), (u32)by[s].size() * 3}; for (u32 t : by[s]) for (int k = 0; k < 3; k++) surfI.push_back(R.ctri[t * 3 + k]); } if (gSurf < 0) gSurf = gfx::mesh(&mapV, &surfI); else gfx::updateIndices(gSurf); surfDirty = false; }
static void upload() {                           // after a new ROM or a lost context
    glTex.assign(R.textures.size(), 0); glList.assign(R.textures.size(), 0); for (auto &g : models) { g.g = -1; g.thumb = 0; g.made = false; } gMap = gfx::mesh(&mapV, &mapI); gSurf = -1; surfDirty = true;
    for (int i = 1; i <= 16; i++) { Bytes a = R.icon(i), c(64 * 64 * 4); for (int k = 0; k < 4096; k++) { c[k * 4] = 255; c[k * 4 + 1] = 236; c[k * 4 + 2] = 210; c[k * 4 + 3] = a[k]; } iconT[i] = gfx::texture(64, 64, c.data(), true); }
}
static unsigned texGl(int id) {                  // the 3D view uses the stored order, so turn the picture back over
    if (id < 0) return 0; if (glTex[id]) return glTex[id]; const Texture &t = R.textures[id]; Bytes a = R.decode(t, 0), b(a.size()); for (int y = 0; y < t.h; y++) memcpy(&b[y * t.w * 4], &a[(t.h - 1 - y) * t.w * 4], t.w * 4); return glTex[id] = gfx::texture(t.w, t.h, b.data(), true);
}
static float cutoff(int id) { return id >= 0 && (R.textures[id].cut || R.textures[id].intensity) ? .35f : 0; }
static void drawModel(int m, const M4 &mvp) { ModelG &g = models[m]; if (g.i.empty()) return; if (g.g < 0) g.g = gfx::mesh(&g.v, &g.i); for (auto &b : g.b) gfx::draw(g.g, b.first, b.count, texGl(b.tex), mvp.m, cutoff(b.tex)); }
static M4 place(const Object &o) { float x = o.q[0], y = o.q[1], z = o.q[2], w = o.q[3]; x = -x; // tilts are stored mirrored
    M4 r = {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0, 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0, 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0, o.x, o.y, o.z, 1}}; return r; }
static void drawWorld() {
    aim(); gfx::begin((int)view.x, H - int(view.y + view.h), (int)view.w, (int)view.h);
    for (auto &c : chunks) if (seen(c.box)) for (auto &b : c.b) gfx::draw(gMap, b.first, b.count, texGl(b.tex), VP.m, cutoff(b.tex));
    for (auto &o : R.objects) { int m = R.modelOf(o.def); ModelG &g = models[m]; float dx = o.x - camP[0], dy = o.y - camP[1], dz = o.z - camP[2], d = dx * camF[0] + dy * camF[1] + dz * camF[2], r = g.rad + 40; if (d < -r || r < d * .012f) continue; float b[6] = {o.x - r, o.x + r, o.y - r, o.y + r, o.z - r, o.z + r}; if (seen(b)) drawModel(m, mul(VP, place(o))); }
    if (mode == SURF) { if (surfDirty) buildSurf(); for (int s = 1; s < 15; s++) if (surfB[s].count) { float c[4] = {(SURF_COL[s] >> 16) / 255.f, (SURF_COL[s] >> 8 & 255) / 255.f, (SURF_COL[s] & 255) / 255.f, .62f}; gfx::draw(gSurf, surfB[s].first, surfB[s].count, 0, VP.m, 0, c); } }
    gfx::end();
}
static bool makeThumbs() {                       // small pictures of the object types, a few per frame
    if (!open_ || mode != OBJ) return false; int n = 0; bool more = false; const int Z = 96; if (W < Z || H < Z) return false;
    for (auto &u : R.defUse) {
        int m = R.modelOf(u.first); ModelG &g = models[m]; if (g.made) continue; if (n++ >= 8) { more = true; break; } g.made = true; if (g.i.empty()) continue;
        float h = PI * .75f, p = .32f, f[3] = {cosf(h) * cosf(p), sinf(h) * cosf(p), -sinf(p)}, r[3] = {sinf(h), -cosf(h), 0}, up[3] = {cosf(h) * sinf(p), sinf(h) * sinf(p), cosf(p)}, e[3]; for (int i = 0; i < 3; i++) e[i] = g.c[i] - f[i] * g.rad * 4;
        gfx::clear(54 / 255.f, 58 / 255.f, 64 / 255.f); gfx::begin(0, 0, Z, Z); drawModel(m, mul(persp(PI / 6, 1, g.rad * .5f, g.rad * 10), look(e, f, r, up))); gfx::end();
        Bytes a(Z * Z * 4), b(Z * Z * 4); gfx::readPixels(Z, Z, a.data()); for (int y = 0; y < Z; y++) memcpy(&b[y * Z * 4], &a[(Z - 1 - y) * Z * 4], Z * 4); for (int i = 3; i < Z * Z * 4; i += 4) b[i] = 255; g.thumb = gfx::texture(Z, Z, b.data(), true);
    }
    return more;
}

// ---------- view input ----------
struct Finger { int id; float x, y; }; static std::vector<Finger> fingers; static float moved = 0, flat = 0; static bool painting = false, flatSet = false, uiHold = false, scrolling = false, orbit = false; static bool pinching = false; static float pd, pr, py; static ImGuiWindow *scrollW = nullptr; static float holdX, holdY, lastX, lastY, vel = 0; static bool noScroll = false;
static void zoomBy(float k) { eye.d = std::min(20000.f, std::max(12.f, eye.d * k)); busy = 4; }
static void fly(float x, float y, float d) { eye.x = x; eye.y = y; eye.z = height(x, y); if (d) eye.d = d; busy = 4; }
static bool brushing() { return (mode == LAND || mode == SURF) && brush.on && !placing; }
static void stroke(float x, float y) {
    Hit h = rayAt(x, y, mode == SURF); if (!h.ok) return;
    if (mode == SURF) { u32 a = R.surfaces[R.clist[h.tri]].addr; if (R.rom[a] != paint) { u8 b = (u8)paint; put(a, &b, 1); surfDirty = true; } return; }
    if (!flatSet) { flat = h.z; flatSet = true; } float r = brush.r;
    for (auto &p : R.parts) {
        if (h.x + r < p.box[0] || h.x - r > p.box[1] || h.y + r < p.box[2] || h.y - r > p.box[3]) continue; bool any = false;
        for (u32 i = p.v0; i < p.v1; i++) { float d = hypotf(R.map.x[i] - h.x, R.map.y[i] - h.y); if (d >= r || fabsf(R.map.z[i] - h.z) > r + 15) continue; float w = (1 + cosf(d / r * PI)) / 2, dz = brush.kind == 2 ? (flat - R.map.z[i]) * w * brush.s / 12 : (brush.kind ? -1 : 1) * w * brush.s * .15f; u32 a = R.map.addr[i] + 4; int v = std::min(32767, std::max(-32768, (int16_t)R.g16(a) + (int)lroundf(dz * 8))); put16(a, v); R.map.z[i] = (v + p.z) / 8; mapV[i].z = R.map.z[i]; any = true; }
        if (any) gfx::updateVertices(gMap, p.v0, p.v1 - p.v0);
    }
}
static void stopPaint() { if (painting) { painting = false; commit(); } }
static void tap(float x, float y) {
    if (placing) { Hit h = rayAt(x, y, false); if (!h.ok) return say("Tap a spot on the map."); if (!inMap(h.x, h.y)) return say("That is too close to the edge of the world."); auto f = placing; placing = nullptr; hint.clear(); f(h); commit(); rebuildMarks(); return; }
    if (mode == TEX) { Hit h = rayAt(x, y, false); if (h.ok && R.map.tex[h.tri] >= 0) { tex.id = R.map.tex[h.tri]; tex.frame = 0; } return; }
    aim(); float best = px(30); selKind = -1; for (auto &m : marks) { ImVec2 p; float d; if (!project(m.x, m.y, m.z, p, d)) continue; float e = hypotf(p.x - x, p.y - y) + std::min(8.f, d / eye.d * 2) * S; if (e < best) { best = e; selKind = m.k; selN = m.n; } } pickType = false;
}
static void viewPointer(int act, int id, float x, float y, int button) {
    auto it = std::find_if(fingers.begin(), fingers.end(), [&](Finger &f) { return f.id == id; });
    if (act == 0) { if (it != fingers.end()) return; fingers.push_back({id, x, y}); if (fingers.size() == 1) { moved = 0; orbit = button == 1; if (brushing() && !orbit) { painting = true; flatSet = false; stroke(x, y); } } else { stopPaint(); moved = 1e4f; pinching = false; } return; }
    if (it == fingers.end()) return; float dx = x - it->x, dy = y - it->y; it->x = x; it->y = y;
    if (act == 1) {
        if (fingers.size() == 1) {
            moved += fabsf(dx) + fabsf(dy); if (painting) return stroke(x, y); if (moved < px(7)) return;
            if (orbit) { eye.h += dx * .006f / S; eye.pitch = std::min(1.55f, std::max(.08f, eye.pitch + dy * .006f / S)); }
            else { float k = 2 * eye.d * tanf(FOV / 2) / view.h, c = cosf(eye.h), s = sinf(eye.h), f = dy * k / std::max(.35f, sinf(eye.pitch)); eye.x += -s * dx * k + c * f; eye.y += c * dx * k + s * f; eye.x = std::min(9000.f, std::max(-9000.f, eye.x)); eye.y = std::min(9000.f, std::max(-9000.f, eye.y)); }
        } else if (fingers.size() == 2) {
            Finger &a = fingers[0], &b = fingers[1]; float d = std::max(1.f, hypotf(a.x - b.x, a.y - b.y)), r = atan2f(b.y - a.y, b.x - a.x), m = (a.y + b.y) / 2;
            if (pinching) { zoomBy(std::min(1.4f, std::max(.7f, pd / d))); float q = r - pr; if (q > PI) q -= 2 * PI; if (q < -PI) q += 2 * PI; eye.h += q; eye.pitch = std::min(1.55f, std::max(.08f, eye.pitch + (m - py) * .005f / S)); } pinching = true; pd = d; pr = r; py = m;
        }
        return;
    }
    bool one = fingers.size() == 1; fingers.erase(it); pinching = false; if (painting) return stopPaint(); if (one && act == 2 && moved < px(8)) tap(x, y); else if (one && open_) { float z; if (R.ground(eye.x, eye.y, z)) eye.z = z; }
}
static ImRect zoomBox;
static bool inView(float x, float y) { return open_ && !menu && !about && x >= view.x && x < view.x + view.w && y >= view.y && y < view.y + view.h && !zoomBox.Contains(ImVec2(x, y)); }
void appPointer(int act, int id, float x, float y, int button) {
    busy = std::max(busy, 4); ImGuiIO &io = GetIO();
    if (act == 0 && !uiHold && inView(x, y)) { viewPointer(0, id, x, y, button); return; }
    if (std::any_of(fingers.begin(), fingers.end(), [&](Finger &f) { return f.id == id; })) { viewPointer(act, id, x, y, button); return; }
    if (!plat.touch) return;                     // Windows sends its mouse to the interface itself
    static int uiId = -1; if (act == 0) { if (uiHold) return; uiHold = true; uiId = id; scrolling = false; scrollW = nullptr; vel = 0; holdX = lastX = x; holdY = lastY = y; } else if (id != uiId) return;
    if (act == 1 && uiHold && !noScroll) {
        if (!scrolling && hypotf(x - holdX, y - holdY) > px(9)) { ImGuiWindow *w = GImGui->HoveredWindow; while (w && w->ScrollMax.x <= 0 && w->ScrollMax.y <= 0 && w->ParentWindow) w = w->ParentWindow; if (w && (w->ScrollMax.x > 0 || w->ScrollMax.y > 0)) { scrolling = true; scrollW = w; ClearActiveID(); } }
        if (scrolling) { bool hz = scrollW->ScrollMax.y <= 0; float d = hz ? x - lastX : y - lastY; if (hz) SetScrollX(scrollW, scrollW->Scroll.x - d); else SetScrollY(scrollW, scrollW->Scroll.y - d); vel = vel * .5f + d * .5f; lastX = x; lastY = y; return; }
    }
    lastX = x; lastY = y; if (scrolling && act >= 2) { io.AddMousePosEvent(-1e5f, -1e5f); io.AddMouseButtonEvent(0, false); uiHold = false; return; }
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); io.AddMousePosEvent(x, y); if (act == 0) io.AddMouseButtonEvent(0, true); if (act >= 2) { if (act == 3) ClearActiveID(); io.AddMouseButtonEvent(0, false); io.AddMousePosEvent(-1e5f, -1e5f); uiHold = false; }
}
void appWheel(float n, float x, float y) { if (inView(x, y)) zoomBy(expf(-n * .18f)); }

// ---------- opening and saving ----------
static std::string autoPath() { return plat.dataDir + R.key + ".json"; }
static bool readFile(const std::string &p, Bytes &b) { FILE *f = fileOpen(p, "rb"); if (!f) return false; u8 t[65536]; size_t n; b.clear(); while ((n = fread(t, 1, sizeof t, f)) > 0) b.insert(b.end(), t, t + n); fclose(f); return !b.empty(); }
static bool writeFile(const std::string &p, const void *d, size_t n) { std::string t = p + ".tmp"; FILE *f = fileOpen(t, "wb"); if (!f) return false; bool ok = fwrite(d, 1, n, f) == n; ok = !fclose(f) && ok; if (!ok) return false;
#ifdef _WIN32
    wchar_t a[1024], b[1024]; MultiByteToWideChar(CP_UTF8, 0, t.c_str(), -1, a, 1024); MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, b, 1024); return MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING);
#else
    return !rename(t.c_str(), p.c_str());
#endif
}
static void autosave() { saveT = -1; if (open_) { std::string s = R.saveProject(); writeFile(autoPath(), s.data(), s.size()); } }
void appPause() { if (saveT >= 0) autosave(); }
static bool haveLast = false;
static void freeGl() { for (auto t : glTex) if (t) gfx::freeTexture(t); for (auto t : glList) if (t) gfx::freeTexture(t); for (auto &m : models) if (m.thumb) gfx::freeTexture(m.thumb); for (auto &t : iconT) if (t) { gfx::freeTexture(t); t = 0; } }
static void setMode(Mode m) { mode = m; selKind = -1; placing = nullptr; hint.clear(); pickType = false; if (m == LAND || m == SURF) brush.on = true; rebuildMarks(); if (m == RACE) { u32 a = at::races + curRace * 76; fly(R.gf(a + 52), R.gf(a + 56), 350); eye.h = R.gf(a + 60); } }
static void openNow() {
    Bytes f; f.swap(pendingRom); loading = false; appPause();
    try {
        Rom n; n.load(unzipRom(f)); if (open_) { freeGl(); gfx::freeMeshes(); } R = std::move(n); f.clear(); undo.clear(); redo.clear(); txB.clear(); txO.clear(); heights.clear(); bool back = false; Bytes p;
        if (readFile(autoPath(), p)) try { std::string s(p.begin(), p.end()); if (s.find("\"bytes\":[]") == std::string::npos || s.find("\"objects\":[]") == std::string::npos) { R.applyProject(s); back = true; } } catch (std::exception &) { }
        buildCpu(); upload(); open_ = true; err.clear(); tex.id = -1; curRace = 0; setMode(OBJ); u32 a = at::races; fly(R.gf(a + 52), R.gf(a + 56), 260); eye.h = R.gf(a + 60); eye.pitch = .5f;
        say(back ? "Your earlier edits are back." : R.clean ? "ROM opened. This is the start of Milk Run." : "Opened. This ROM was already modified, so some things may differ.");
        if (pendingRemember && writeFile(plat.dataDir + "last.z64", R.orig.data(), R.orig.size())) haveLast = true;
    } catch (std::exception &e) { if (open_) say(e.what()); else err = e.what(); }
    menu = false;
}
static void applyAll(const std::string &json) {  // a whole project as one undo step
    Bytes old = R.rom; std::vector<Object> was = R.objects; R.applyProject(json); Entry e; for (size_t i = 0; i < old.size(); i += 4096) if (memcmp(&old[i], &R.rom[i], 4096)) for (size_t k = i; k < i + 4096; k++) if (old[k] != R.rom[k]) e.b.push_back({(u32)k, old[k], R.rom[k]});
    std::map<int, ObjEdit> m; for (auto &o : was) { ObjEdit x; x.n = o.n; x.had = true; x.has = false; x.o = o; m[o.n] = x; } for (auto &o : R.objects) { auto it = m.find(o.n); if (it == m.end()) { ObjEdit x; x.n = o.n; x.had = false; x.has = true; x.w = o; m[o.n] = x; } else { it->second.has = true; it->second.w = o; } } for (auto &p : m) if (!p.second.had || !p.second.has || !p.second.o.same(p.second.w)) e.o.push_back(p.second);
    if (!e.b.empty() || !e.o.empty()) { showEntry(e); undo.push_back(std::move(e)); redo.clear(); changed(); } selKind = -1; menu = false; rebuildMarks();
}
static Bytes fitImage(const u8 *s, int w, int h, int W2, int H2) { Bytes o(W2 * H2 * 4); // area average down, bilinear-ish up
    for (int y = 0; y < H2; y++) for (int x = 0; x < W2; x++) { float x0 = float(x) * w / W2, x1 = float(x + 1) * w / W2, y0 = float(y) * h / H2, y1 = float(y + 1) * h / H2; if (x1 - x0 < 1) { float c = (x0 + x1) / 2; x0 = c - .5f; x1 = c + .5f; } if (y1 - y0 < 1) { float c = (y0 + y1) / 2; y0 = c - .5f; y1 = c + .5f; } double t[4] = {0, 0, 0, 0}, sw = 0, sa = 0; for (int j = (int)floorf(y0); j < y1; j++) for (int i = (int)floorf(x0); i < x1; i++) { double k = (std::min<double>(x1, i + 1) - std::max<double>(x0, i)) * (std::min<double>(y1, j + 1) - std::max<double>(y0, j)); if (k <= 0) continue; const u8 *p = s + (std::min(h - 1, std::max(0, j)) * w + std::min(w - 1, std::max(0, i))) * 4; double a = k * (p[3] + .001); for (int c = 0; c < 3; c++) t[c] += p[c] * a; sa += a; t[3] += p[3] * k; sw += k; } u8 *d = &o[(y * W2 + x) * 4]; for (int c = 0; c < 3; c++) d[c] = u8(t[c] / sa + .5); d[3] = u8(t[3] / sw + .5); } return o; }
void appFile(FileKind k, const std::vector<uint8_t> &d) {
    busy = 8; if (d.empty()) return say("That file could not be read.");
    if (k == FILE_ROM) { pendingRom = d; pendingRemember = true; loading = true; return; } if (!open_) return;
    if (k == FILE_PROJECT) try { applyAll(std::string(d.begin(), d.end())); say("Project loaded."); } catch (std::exception &e) { say(e.what()); }
    if (k == FILE_IMAGE && tex.id >= 0) { int w, h, n; u8 *p = stbi_load_from_memory(d.data(), (int)d.size(), &w, &h, &n, 4); if (!p) return say("That image could not be read. Try a PNG or JPEG."); const Texture &t = R.textures[tex.id]; int f = std::min(tex.frame, t.frames - 1); Bytes e = R.encode(t, fitImage(p, w, h, t.w, t.h)); stbi_image_free(p); put(t.addr + 64 + f * t.stride, e.data(), e.size()); commit(); }
}
void appSaved(bool ok, const std::string &what) { say(ok ? "Saved " + what : what); if (ok) menu = false; }
static void savePng(const Texture &t, int f) { Bytes a = R.decode(t, f); size_t n = 0; void *p = tdefl_write_image_to_png_file_in_memory(a.data(), t.w, t.h, 4, &n); if (!p) return; std::string s = t.name; size_t d = s.rfind('.'); if (d != std::string::npos) s.resize(d); for (char &c : s) if (!isalnum((u8)c) && c != '-') c = '_'; plat.saveFile(s + ".png", Bytes((u8 *)p, (u8 *)p + n)); mz_free(p); }

// ---------- widgets ----------
static std::string askKey, askVal; static bool askDone = false;
void appText(const std::string &v) { askVal = v; askDone = true; busy = 6; }
struct Row { float w, gap; int i = 0; Row(int n) { gap = px(8); w = (GetContentRegionAvail().x - gap * (n - 1)) / n; } float next() { if (i++) SameLine(0, gap); return w; } };
static bool btn(const char *l, float w = 0, bool hot = false, bool off = false) { if (hot) { PushStyleColor(ImGuiCol_Button, HOT); PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 112, 84, 255)); PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(220, 64, 40, 255)); PushStyleColor(ImGuiCol_Text, INK); } BeginDisabled(off); bool r = Button(l, ImVec2(w, px(44))); EndDisabled(); if (hot) PopStyleColor(4); return r; }
static void title(const char *s) { PushFont(head); TextUnformatted(s); PopFont(); }
static void label(const char *s, float w) { float y = GetCursorPosY(); SetCursorPosY(y + (px(44) - GetFontSize()) / 2); TextUnformatted(s); SameLine(px(w)); SetCursorPosY(y); }
static void note(const char *s) { PushStyleColor(ImGuiCol_Text, DIM); TextWrapped("%s", words(s).c_str()); PopStyleColor(); }
static bool field(const char *id, const char *name, std::string &v, bool number, float w, int max = 63, const char *ph = "") {
    if (plat.touch) {
        PushID(id); PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(number ? .5f : 0.f, .5f)); PushStyleColor(ImGuiCol_Button, IM_COL32(32, 34, 38, 255)); if (v.empty()) PushStyleColor(ImGuiCol_Text, DIM); std::string l = (v.empty() ? ph : v.c_str()) + std::string("###f"); if (Button(l.c_str(), ImVec2(w, px(44)))) { askKey = id; askDone = false; plat.askText(name, v, number); } if (l[0] == ph[0] && v.empty()) PopStyleColor(); PopStyleColor(); PopStyleVar(); PopID();
        if (askDone && askKey == id) { askDone = false; askKey.clear(); v = askVal.substr(0, max); return true; } return false;
    }
    char b[128]; snprintf(b, sizeof b, "%s", v.c_str()); SetNextItemWidth(w); PushID(id); PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), (px(44) - GetFontSize()) / 2)); InputTextWithHint("##i", ph, b, std::min(max + 1, 127), number ? ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_AutoSelectAll : 0); PopStyleVar(); PopID();
    static std::string live; static ImGuiID cur = 0; if (IsItemActive()) { cur = GetItemID(); live = b; if (!number && !*name) { bool c = v != b; v = b; return c; } } if (IsItemDeactivatedAfterEdit() && cur) { v = live; cur = 0; return true; } return false;
}
static float round1(float v) { return roundf(v * 10) / 10; }
static bool number(const char *id, const char *name, float &v, float w, float step) {
    BeginGroup(); GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0; PushStyleColor(ImGuiCol_Text, DIM); PushFont(body); TextUnformatted(name); PopFont(); PopStyleColor(); PushID(id); PushItemFlag(ImGuiItemFlags_ButtonRepeat, true); bool c = false; float b = px(42), g = px(3); if (btn("-", b)) { v -= step; c = true; } SameLine(0, g); PopItemFlag();
    char t[32]; snprintf(t, sizeof t, "%g", round1(v)); std::string s = t; if (field(id, name, s, true, w - 2 * b - 2 * g)) { char *e; float n = strtof(s.c_str(), &e); if (e != s.c_str() && std::isfinite(n)) { v = n; c = true; } } SameLine(0, g); PushItemFlag(ImGuiItemFlags_ButtonRepeat, true); if (btn("+", b)) { v += step; c = true; } PopItemFlag(); PopID(); EndGroup(); return c;
}
static void slider(const char *l, float &v, float a, float b) { label(l, 90); SetNextItemWidth(GetContentRegionAvail().x); PushID(l); PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(6), px(11))); SliderFloat("##s", &v, a, b, "%.0f"); PopStyleVar(); if (IsItemActive()) noScroll = true; PopID(); }
static bool card(const char *id, unsigned t, const std::string &label, float w, bool sel, float aspect = 1) {
    float pic = std::min(px(64), w - px(8)), h = pic + px(38); ImVec2 p = GetCursorScreenPos(); PushID(id); bool c = InvisibleButton("c", ImVec2(w, h)); bool hov = IsItemHovered(), vis = IsItemVisible(); PopID(); if (!vis) return c; ImDrawList *d = GetWindowDrawList();
    d->AddRectFilled(p, ImVec2(p.x + w, p.y + h), sel ? HOT : hov ? IM_COL32(66, 71, 78, 255) : CARD, px(6)); if (t) { float iw = pic, ih = pic; if (aspect > 1) ih /= aspect; else iw *= aspect; d->AddImage((ImTextureID)(intptr_t)t, ImVec2(p.x + (w - iw) / 2, p.y + px(4) + (pic - ih) / 2), ImVec2(p.x + (w + iw) / 2, p.y + px(4) + (pic + ih) / 2)); }
    float fs = GetFontSize() * .78f, tw = body->CalcTextSizeA(fs, FLT_MAX, 0, label.c_str()).x; ImVec4 clip(p.x + px(3), p.y, p.x + w - px(3), p.y + h); if (tw <= w - px(6)) d->AddText(body, fs, ImVec2(p.x + (w - tw) / 2, p.y + pic + px(13)), sel ? INK : WHITE, label.c_str(), nullptr, 0, &clip); else d->AddText(body, fs, ImVec2(p.x + px(4), p.y + pic + px(5)), sel ? INK : WHITE, label.c_str(), nullptr, w - px(6), &clip);
    return c;
}
struct Grid { int n, i = 0; float w; Grid(float cell = 86) { float a = GetContentRegionAvail().x; n = std::max(2, int((a + px(6)) / px(cell + 6))); w = (a - px(6) * (n - 1)) / n; } float next() { if (i++ % n) SameLine(0, px(6)); return w; } };
static void ask(const std::string &h, std::function<void(const Hit &)> f) { placing = f; hint = words(h); }
static void desel() { selKind = -1; placing = nullptr; hint.clear(); }

// ---------- panels ----------
static float safe(float v) { return std::min(8690.f, std::max(-8690.f, v)); }
static float wrap(float d) { d = fmodf(d + 180, 360); return (d < 0 ? d + 360 : d) - 180; }
static bool objFits(Object &o, const Object &before) { o.x = safe(o.x); o.y = safe(o.y); if (R.crowd(o) > ZONE_MAX_OBJS) { o = before; say("That area is full. The game allows 32 objects in one area."); return false; } o.id = (u16)R.freeId(o); return true; }
static void addObject(int def, const Hit &h, const float *q) { Object o = R.defUse[def]; o.q[0] = o.q[1] = o.q[2] = 0; o.q[3] = 1; if (q) memcpy(o.q, q, 16); o.x = h.x; o.y = h.y; o.z = h.z; o.id = 0xFFFF; o.n = R.nextObj++; touch(o.n); R.objects.push_back(o); Object b = o; if (!objFits(R.objects.back(), b)) { R.objects.pop_back(); txO.erase(o.n); return; } selKind = OBJ; selN = o.n; }
static std::string low(std::string s) { for (char &c : s) c = (char)tolower(c); return s; }
static int typeGrid(int cur) {
    int hit = -1; field("find", plat.touch ? "Find a type" : "", findQ, false, GetContentRegionAvail().x, 40, "Find a type, e.g. tree"); static std::vector<std::pair<std::string, int>> L; static std::string k; if (k != R.key || L.empty()) { k = R.key; L.clear(); for (auto &u : R.defUse) L.push_back({R.defName(u.first), u.first}); std::sort(L.begin(), L.end()); }
    Grid g; std::string q = low(findQ); int shown = 0; for (auto &p : L) if (q.empty() || low(p.first).find(q) != std::string::npos) { shown++; char id[16]; snprintf(id, sizeof id, "%d", p.second); if (card(id, models[R.modelOf(p.second)].thumb, p.first, g.next(), p.second == cur)) hit = p.second; } if (!shown) note("Nothing matches. Try another word."); return hit;
}
static void stepPicker() { PushStyleColor(ImGuiCol_Text, DIM); label("Step", 56); PopStyleColor(); BeginGroup(); Row r(5); for (float s : {.5f, 1.f, 5.f, 20.f, 100.f}) { char b[16]; snprintf(b, sizeof b, "%g##s", s); r.w = (GetWindowContentRegionMax().x - px(56) - px(8) * 4) / 5; if (btn(b, r.next(), stepSize == s)) stepSize = s; } EndGroup(); }
static void panelObj() {
    Object *o = selKind == OBJ ? R.find(selN) : nullptr;
    if (!o) { title("Objects"); note("Tap a dot on the map to edit it, or pick a type below and tap where it should go."); int d = typeGrid(-1); if (d >= 0) ask("Tap the map to place: " + R.defName(d), [d](const Hit &h) { addObject(d, h, nullptr); }); return; }
    int n = o->n; if (pickType) { title("Change type"); if (btn("Cancel", GetContentRegionAvail().x)) pickType = false; int d = typeGrid(o->def); if (d >= 0) { touch(n); const Object &u = R.defUse[d]; o->a = u.a; o->r = u.r; o->u = u.u; o->tail = u.tail; o->def = (u16)d; commit(); pickType = false; } return; }
    title(R.defName(o->def).c_str()); if (btn(words("Move: tap the map").c_str(), GetContentRegionAvail().x, true)) ask("Tap where it should go", [n](const Hit &h) { Object *o = R.find(n), b; if (!o) return; b = *o; touch(n); o->x = h.x; o->y = h.y; o->z = h.z; objFits(*o, b); });
    { Row r(3); if (btn("Change type", r.next())) pickType = true; if (btn("Copy", r.next())) { Object c = *o; ask("Tap where the copy should go", [c](const Hit &h) { addObject(c.def, h, c.q); }); } if (btn("Delete", r.next())) { touch(n); setObj(n, false, *o); desel(); commit(); return; } }
    Object b = *o, c = *o; bool ch = false; { Row r(2); ch |= number("ox", "X", c.x, r.next(), stepSize); ch |= number("oy", "Y", c.y, r.next(), stepSize); } float yaw = wrap(2 * atan2f(c.q[2], c.q[3]) * 180 / PI), y2 = yaw;
    { Row r(2); ch |= number("oz", "Height", c.z, r.next(), stepSize); if (number("yaw", fabsf(c.q[0]) + fabsf(c.q[1]) < .02f ? "Turn (degrees)" : "Turn (tilted object)", y2, r.next(), 15)) { float t = (y2 - yaw) * PI / 360, s = sinf(t), k = cosf(t), *q = c.q, qx = -q[0], x = k * qx - s * q[1], y = k * q[1] + s * qx, z = k * q[2] + s * q[3], w = k * q[3] - s * q[2], l = sqrtf(x * x + y * y + z * z + w * w); q[0] = -x / l; q[1] = y / l; q[2] = z / l; q[3] = w / l; ch = true; } }
    stepPicker(); { Row r(2); if (btn("Drop to ground", r.next())) { float z; if (R.ground(c.x, c.y, z)) { c.z = z; ch = true; } else say("There is no ground under it."); } if (btn("Done", r.next())) desel(); }
    if (ch) { touch(n); c.z = std::min(4000.f, std::max(-2000.f, c.z)); *o = c; objFits(*o, b); commit(); }
}
static int iconGrid(int cur) { int h = -1; Grid g; for (int i = 1; i <= 16; i++) { char id[8]; snprintf(id, sizeof id, "%d", i); if (card(id, iconT[i], ITEM_NAMES[i], g.next(), i == cur)) h = i; } return h; }
static void panelItem() {
    u32 n = R.g32(at::items); int i = selKind == ITEM && selN < (int)n ? selN : -1; u32 a = at::items + 4 + i * 16;
    if (i < 0) { title("Weapon pickups"); char b[200]; if (n < R.itemCount0) snprintf(b, sizeof b, "%u of %u used. Tap one on the map to edit it. You can add %u: pick one below, then tap the map.", n, R.itemCount0, R.itemCount0 - n); else snprintf(b, sizeof b, "%u of %u used. Tap one on the map to edit it. Delete one to make room for another.", n, R.itemCount0); note(b); if (n < R.itemCount0) { int k = iconGrid(0); if (k > 0) ask("Tap where the " + low(ITEM_NAMES[k]) + " should go", [k](const Hit &h) { u32 n = R.g32(at::items), q = at::items + 4 + n * 16; if (n >= R.itemCount0) return; putF(q, h.x); putF(q + 4, h.y); putF(q + 8, h.z + 1); putF(q + 12, (float)k); put32(at::items, n + 1); selKind = ITEM; selN = (int)n; }); } return; }
    int t = (int)R.gf(a + 12); title(t > 0 && t < 17 ? ITEM_NAMES[t] : "Weapon pickup"); if (btn(words("Move: tap the map").c_str(), GetContentRegionAvail().x, true)) ask("Tap where it should go", [a](const Hit &h) { putF(a, h.x); putF(a + 4, h.y); putF(a + 8, h.z + 1); });
    { Row r(2); if (btn("Delete", r.next())) { u32 l = at::items + 4 + (n - 1) * 16; u8 q[16], z[16] = {0}; memcpy(q, &R.rom[l], 16); put(a, q, 16); if (l != a) put(l, z, 16); put32(at::items, n - 1); desel(); commit(); return; } if (btn("Done", r.next())) desel(); }
    int k = iconGrid(t); if (k > 0) { putF(a + 12, (float)k); commit(); } float x = R.gf(a), y = R.gf(a + 4), z = R.gf(a + 8); { Row r(2); if (number("ix", "X", x, r.next(), stepSize)) { putF(a, safe(x)); commit(); } if (number("iy", "Y", y, r.next(), stepSize)) { putF(a + 4, safe(y)); commit(); } } { Row r(2); if (number("iz", "Height", z, r.next(), stepSize)) { putF(a + 8, z); commit(); } } stepPicker();
}
static void panelRace() {
    title("Races"); u32 a = at::races + curRace * 76; auto goRace = [&](int i) { curRace = i; selKind = -1; u32 b = at::races + i * 76; rebuildMarks(); fly(R.gf(b + 52), R.gf(b + 56), 350); eye.h = R.gf(b + 60); };
    static bool list = false; char b[80]; snprintf(b, sizeof b, "%d. %s   %s###rs", curRace + 1, R.raceName(curRace).c_str(), list ? "(close list)" : "(change)"); if (btn(b, GetContentRegionAvail().x)) list = !list;
    if (list) { for (int i = 0; i < NUM_RACES; i++) { snprintf(b, sizeof b, "%d. %s##r%d", i + 1, R.raceName(i).c_str(), i); PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0, .5f)); if (btn(b, GetContentRegionAvail().x, i == curRace)) { goRace(i); list = false; SetScrollY(0); } PopStyleVar(); } return; }
    { Row r(2); if (btn("See start", r.next())) fly(R.gf(a + 52), R.gf(a + 56), 160); if (btn("See finish", r.next())) fly(R.gf(a + 64), R.gf(a + 68), 160); }
    int max = R.raceNameMax(curRace); std::string s = R.raceName(curRace); label("Name", 64); if (field("rn", "Race name", s, false, GetContentRegionAvail().x, max)) { std::string t; for (char c : s) if (c >= 32 && c < 127) t += c; while (!t.empty() && t.back() == ' ') t.pop_back(); if (!t.empty()) { u8 z[28] = {0}; memcpy(z, t.data(), std::min<size_t>(t.size(), max)); put(a, z, max); commit(); } }
    { Row r(2); for (int e = 0; e < 2; e++) if (btn(e ? "Move finish" : "Move start", r.next(), true)) ask(e ? "Tap the new finish" : "Tap the new start", [a, e](const Hit &h) { if (R.raceOdd[curRace]) return say("This race uses a special layout, so its start and finish can't be moved safely."); RoadPoint p = R.racePoint(curRace, e, h.x, h.y, 90); if (!p.ok) return say(e ? "The finish has to be on the yellow line, ahead of the start." : "The start has to be on the yellow line, before the finish."); u32 b = a + 52 + e * 12; putF(b, p.x); putF(b + 4, p.y); putF(b + 8, p.h); }); }
    { Row r(2); for (int e = 0; e < 2; e++) { float d = R.gf(a + 60 + e * 12) * 180 / PI; if (number(e ? "hf" : "hs", e ? "Finish direction" : "Start direction", d, r.next(), 15)) { putF(a + 60 + e * 12, wrap(d) * PI / 180); commit(); } } }
    snprintf(b, sizeof b, "Names here can be up to %d letters.", max); note("Green is the start, red is the finish, and the yellow line is the road the race follows. Both have to stay on that line, or the game would freeze, so they snap to it."); note(b);
}
static void movePath(u32 a, float x, float y) { putF(a, safe(x)); putF(a + 4, safe(y)); for (int i = 0; i < NUM_RACES; i++) if (!R.raceProblem(i).empty()) { for (auto &p : txB) R.rom[p.first] = p.second; say("Not moved: race " + std::to_string(i + 1) + " has its start or finish near here, and would freeze."); return; } }
static void panelPath() {
    if (selKind != PATH) { title("Road paths"); note("These lines run along the roads and mark the routes that races follow. Tap a point to move it. Blue points are where road sections join, so move the points that meet there together."); return; }
    u32 a = (u32)selN; title("Path point"); { Row r(2); if (btn(words("Move: tap the map").c_str(), r.next(), true)) ask("Tap where it should go", [a](const Hit &h) { movePath(a, h.x, h.y); }); if (btn("Done", r.next())) { desel(); return; } } float x = R.gf(a), y = R.gf(a + 4); Row r(2); if (number("px", "X", x, r.next(), stepSize)) { movePath(a, x, y); commit(); } if (number("py", "Y", y, r.next(), stepSize)) { movePath(a, x, y); commit(); } stepPicker();
}
static void brushRow(const char *on) { Row r(2); if (btn(on, r.next(), brush.on)) brush.on = true; if (btn("Move view", r.next(), !brush.on)) brush.on = false; }
static void panelLand() {
    title("Terrain"); brushRow("Brush"); { Row r(3); const char *k[] = {"Raise", "Lower", "Flatten"}; for (int i = 0; i < 3; i++) if (btn(k[i], r.next(), brush.kind == i)) { brush.kind = i; brush.on = true; } } slider("Size", brush.r, 10, 200); slider("Strength", brush.s, 1, 12);
    note(plat.touch ? "Drag on the ground to shape it. Bikes ride on the new shape. Two fingers still move the view. Objects don't follow the ground: use Drop to ground on them afterwards." : "Drag on the ground to shape it. Bikes ride on the new shape. The right mouse button still turns the view. Objects don't follow the ground: use Drop to ground on them afterwards.");
}
static void panelSurf() {
    title("Surfaces"); brushRow("Paint"); Row r(2); for (int i = 1; i < 15; i++) { r.i = !(i & 1); float w = r.next(); ImVec2 p = GetCursorScreenPos(); std::string l = "         " + std::string(SURFACE_NAMES[i]); PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0, .5f)); if (btn(l.c_str(), w, paint == i)) { paint = i; brush.on = true; } PopStyleVar(); GetWindowDrawList()->AddRectFilled(ImVec2(p.x + px(9), p.y + px(14)), ImVec2(p.x + px(25), p.y + px(30)), rgb(SURF_COL[i]), px(3)); }
    note("Sets how the ground behaves, not how it looks. Tap or drag to paint. The map is made of patches, and each patch changes as a whole.");
}
static unsigned bigT = 0; static int bk = -1;
static unsigned listTex(int id) { if (glList[id]) return glList[id]; const Texture &t = R.textures[id]; Bytes a = R.decode(t, 0); return glList[id] = gfx::texture(t.w, t.h, a.data(), false); }
static void panelTex() {
    if (tex.id < 0) {
        title("Textures"); note("Tap anything on the map to edit its texture, or pick one here."); { Row r(2); if (btn("Map", r.next(), !tex.where)) { tex.where = 0; tex.page = 0; } if (btn("Objects", r.next(), tex.where)) { tex.where = 1; tex.page = 0; } } if (field("tq", plat.touch ? "Search textures" : "", tex.q, false, GetContentRegionAvail().x, 40, "Search names")) tex.page = 0;
        std::vector<int> L; std::string q = low(tex.q); for (auto &t : R.textures) if (t.onMap == !tex.where && (q.empty() || low(t.name).find(q) != std::string::npos)) L.push_back(t.id); int P = 48, n = std::max(1, ((int)L.size() + P - 1) / P); tex.page = std::min(n - 1, std::max(0, tex.page)); Grid g;
        for (int i = tex.page * P; i < std::min((int)L.size(), tex.page * P + P); i++) { const Texture &t = R.textures[L[i]]; char id[16]; snprintf(id, sizeof id, "%d", t.id); if (card(id, listTex(t.id), t.name, g.next(), false, float(t.w) / t.h)) { tex.id = t.id; tex.frame = 0; SetScrollY(0); } } if (L.empty()) note("Nothing matches. Try another word.");
        Row r(3); if (btn("Previous", r.next(), false, tex.page == 0)) { tex.page--; SetScrollY(0); } char b[40]; snprintf(b, sizeof b, "%d of %d", tex.page + 1, n); PushStyleColor(ImGuiCol_Button, 0); btn(b, r.next()); PopStyleColor(); if (btn("Next", r.next(), false, tex.page == n - 1)) { tex.page++; SetScrollY(0); } return;
    }
    const Texture &t = R.textures[tex.id]; int f = std::min(tex.frame, t.frames - 1); title(t.name.c_str()); static Bytes last; Bytes now = R.decode(t, f); if (bk != tex.id * 100 + f || now != last || !bigT) { if (bigT && bk >= 0) gfx::freeTexture(bigT); bigT = gfx::texture(t.w, t.h, now.data(), false); bk = tex.id * 100 + f; last = now; }
    float k = std::min({GetContentRegionAvail().x / t.w, px(170) / t.h, 4 * S}); Image((ImTextureID)(intptr_t)bigT, ImVec2(t.w * k, t.h * k)); char b[200]; if (t.intensity) snprintf(b, sizeof b, "%d x %d pixels, greyscale. Any image works: it is resized to match.", t.w, t.h); else snprintf(b, sizeof b, "%d x %d pixels, %d colours%s. Any image works: it is resized and its colours reduced to match.", t.w, t.h, t.colors, t.cut ? ", with see-through parts" : ""); note(b);
    if (t.frames > 1) { Row r(3); if (btn("Frame -", r.next(), false, f == 0)) tex.frame = f - 1; snprintf(b, sizeof b, "%d of %d", f + 1, t.frames); PushStyleColor(ImGuiCol_Button, 0); btn(b, r.next()); PopStyleColor(); if (btn("Frame +", r.next(), false, f == t.frames - 1)) tex.frame = f + 1; }
    if (btn("Replace image", GetContentRegionAvail().x, true)) plat.openFile(FILE_IMAGE); { Row r(2); if (btn("Save as PNG", r.next())) savePng(t, f); if (btn("Restore original", r.next())) { u32 a = t.addr + 64 + f * t.stride, n = t.w * t.h * t.bits / 8 + t.colors * 2; put(a, &R.orig[a], n); commit(); } } if (btn("All textures", GetContentRegionAvail().x)) tex.id = -1;
}
static void (*const PANELS[MODES])() = {panelObj, panelItem, panelRace, panelPath, panelLand, panelSurf, panelTex};

// ---------- screens ----------
static void startScreen(float x, float y, float w, float h) {
    ImDrawList *d = GetBackgroundDrawList(); float ph = std::max(h * .36f, h - px(330)); bool side = w > h * 1.1f; float pw = side ? w * .55f : w; if (side) ph = h; auto P = [&](float u, float v) { return ImVec2(x + u * pw, y + v * ph); };
    d->AddRectFilledMultiColor(P(0, 0), P(1, 1), rgb(0x6fa3c4), rgb(0x6fa3c4), rgb(0xf3c9a2), rgb(0xf3c9a2)); d->PushClipRect(P(0, 0), P(1, 1)); d->AddCircleFilled(P(.7f, .4f), pw * .06f, rgb(0xffe3b8), 48);
    ImVec2 m[] = {P(0, .5f), P(.12f, .4f), P(.24f, .41f), P(.4f, .47f), P(.55f, .4f), P(.72f, .43f), P(.88f, .37f), P(1, .4f), P(1, .7f), P(0, .7f)}; d->AddConcavePolyFilled(m, 10, rgb(0x8c8a86)); ImVec2 a[] = {P(0, .6f), P(.2f, .54f), P(.5f, .56f), P(.8f, .54f), P(1, .57f), P(1, 1), P(0, 1)}; d->AddConcavePolyFilled(a, 7, rgb(0x6b7442)); ImVec2 b[] = {P(0, .7f), P(.45f, .58f), P(.55f, .58f), P(1, .66f), P(1, 1), P(0, 1)}; d->AddConcavePolyFilled(b, 6, rgb(0x566033));
    d->AddQuadFilled(P(.477f, .568f), P(.523f, .568f), P(1.02f, 1), P(-.02f, 1), rgb(0x3f4247)); d->AddQuadFilled(P(.474f, .568f), P(.478f, .568f), P(.02f, 1), P(-.03f, 1), WHITE); d->AddQuadFilled(P(.522f, .568f), P(.526f, .568f), P(1.03f, 1), P(.98f, 1), WHITE); float dash[][2] = {{.585f, .61f}, {.635f, .68f}, {.72f, .8f}, {.86f, .985f}}; for (auto &q : dash) { auto hw = [](float v) { return .0015f + (v - .568f) * .05f; }; d->AddQuadFilled(P(.5f - hw(q[0]), q[0]), P(.5f + hw(q[0]), q[0]), P(.5f + hw(q[1]), q[1]), P(.5f - hw(q[1]), q[1]), rgb(0xf0b32d)); } d->PopClipRect();
    SetNextWindowPos(side ? ImVec2(x + pw, y) : ImVec2(x, y + ph)); SetNextWindowSize(side ? ImVec2(w - pw, h) : ImVec2(w, h - ph)); PushStyleColor(ImGuiCol_WindowBg, DEEP); PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(20), px(22))); Begin("start", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings); PopStyleVar();
    if (side) SetCursorPosY(h * .28f); PushFont(head); SetWindowFontScale(1.5f); PushTextWrapPos(0); TextUnformatted("Open your Road Rash 64 ROM"); PopTextWrapPos(); SetWindowFontScale(1); PopFont(); TextWrapped("US version, as .z64, .n64, .v64 or .zip. The file stays on this device."); Dummy(ImVec2(0, px(4)));
    float bw = std::min(GetContentRegionAvail().x, px(340)); if (loading) TextUnformatted("Reading the map..."); else { if (btn("Choose ROM file", bw, true)) plat.openFile(FILE_ROM); if (haveLast && btn("Continue where I left off", bw)) { if (readFile(plat.dataDir + "last.z64", pendingRom)) { pendingRemember = false; loading = true; } else { haveLast = false; err = "The last ROM could not be read. Choose it again."; } } }
    if (!err.empty()) { PushStyleColor(ImGuiCol_Text, IM_COL32(255, 171, 156, 255)); TextWrapped("%s", err.c_str()); PopStyleColor(); } End(); PopStyleColor();
}
static bool item(const char *l, const char *sub, bool hot = false) { ImVec2 p = GetCursorScreenPos(); float w = GetContentRegionAvail().x, fs = GetFontSize(), h = sub ? px(26) + fs + body->CalcTextSizeA(fs * .86f, FLT_MAX, w - px(28), sub).y : px(46); PushID(l); bool c = InvisibleButton("i", ImVec2(w, h)), v = IsItemHovered(); PopID(); ImDrawList *d = GetWindowDrawList(); d->AddRectFilled(p, ImVec2(p.x + w, p.y + h), hot ? HOT : v ? IM_COL32(66, 71, 78, 255) : CARD, px(6)); d->AddText(ImVec2(p.x + px(14), p.y + (sub ? px(10) : (h - fs) / 2)), hot ? INK : WHITE, l); if (sub) d->AddText(body, fs * .86f, ImVec2(p.x + px(14), p.y + px(12) + fs), hot ? INK : DIM, sub, nullptr, w - px(28)); return c; }
static const char *const LICENCES =
    "Road Rash 64 Editor\nCopyright (c) 2026 Muyrec. MIT License.\n\nThis is an unofficial fan tool. It contains no game data and is not connected with the makers or owners of Road Rash.\n\nMap format notes: shygoo's rr64project.\n\nDear ImGui: Copyright (c) 2014-2024 Omar Cornut, MIT License.\nminiz: Copyright 2013-2014 RAD Game Tools and Valve Software, Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC, MIT License.\nstb_image: Sean Barrett, public domain or MIT License.\nBarlow font: Copyright 2017 The Barlow Project Authors, SIL Open Font License 1.1.";
static void menuScreen() {
    GetForegroundDrawList(); SetNextWindowPos(ImVec2(0, 0)); SetNextWindowSize(ImVec2((float)W, (float)H)); PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 150)); Begin("shade", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings); if (IsWindowAppearing()) SetWindowFocus(); bool out = InvisibleButton("out", ImVec2((float)W, (float)H)); End(); PopStyleColor();
    float w = std::min(px(480), float(W - insL - insR)); SetNextWindowPos(ImVec2(insL + (W - insL - insR) / 2.f, wide() ? H / 2.f : float(H - insB)), 0, wide() ? ImVec2(.5f, .5f) : ImVec2(.5f, 1)); SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, float(H - insT - insB))); Begin("menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize); if (IsWindowAppearing()) SetWindowFocus();
    if (about) { title("About"); TextWrapped("%s", LICENCES); if (item("Close", nullptr)) about = false; End(); if (out) about = false; return; }
    title("Save your work"); auto build = [](std::function<void()> f) { try { f(); } catch (std::exception &e) { say(e.what()); } };
    if (item("Playable ROM", "The edited game as a .z64 file. Open it in your emulator.", true)) build([] { R.checkRaces(); plat.saveFile("Road Rash 64 edited.z64", R.build()); });
    if (item("Patch to share", "A small .bps file with only your changes. Others apply it to their own ROM with a BPS patcher.")) build([] { R.checkRaces(); plat.saveFile("Road Rash 64.bps", makeBps(R.orig, R.build())); });
    if (item("Project file", "Your edits, to carry on later or in another version of this editor.")) build([] { std::string s = R.saveProject(); plat.saveFile("road rash 64 project.json", Bytes(s.begin(), s.end())); });
    if (item("Load a project file", nullptr)) plat.openFile(FILE_PROJECT); if (item("Undo everything", "Go back to the original game. You can undo this.")) { applyAll("{\"format\":\"rr64-project\",\"rom\":\"" + R.key + "\",\"bytes\":[],\"objects\":[]}"); say("Back to the original game."); }
    if (item("Open a different ROM", nullptr)) plat.openFile(FILE_ROM); if (item("About and licences", nullptr)) about = true; if (item("Close", nullptr)) menu = false; End(); if (out) menu = false;
}
static void overlay() {
    ImDrawList *d = GetBackgroundDrawList(); d->PushClipRect(ImVec2(view.x, view.y), ImVec2(view.x + view.w, view.y + view.h)); aim(); float k = view.h / 2 / tanf(FOV / 2);
    for (auto &l : lines) { ImVec2 a, b; float e; if (project(l.a[0], l.a[1], l.a[2], a, e) && project(l.b[0], l.b[1], l.b[2], b, e) && (fabsf(a.x) < 2e4f && fabsf(b.x) < 2e4f && fabsf(a.y) < 2e4f && fabsf(b.y) < 2e4f)) d->AddLine(a, b, l.c, px(2.2f)); }
    { static std::vector<std::pair<float, int>> z; z.clear(); u32 n = R.g32(at::items); for (u32 i = 0; i < n; i++) { u32 a = at::items + 4 + i * 16; ImVec2 p; float e; if (project(R.gf(a), R.gf(a + 4), R.gf(a + 8) + 2, p, e) && (mode == ITEM || e < 1500)) z.push_back({-e, (int)i}); } std::sort(z.begin(), z.end()); for (auto &q : z) { u32 a = at::items + 4 + q.second * 16; ImVec2 p; float e; project(R.gf(a), R.gf(a + 4), R.gf(a + 8) + 2, p, e); int t = (int)R.gf(a + 12); float r = std::max(mode == ITEM ? px(5) : 0, 3 * k / e); if (t > 0 && t < 17 && r > px(2)) d->AddImage((ImTextureID)(intptr_t)iconT[t], ImVec2(p.x - r, p.y - r), ImVec2(p.x + r, p.y + r)); } }
    const Mark *s = nullptr; for (auto &m : marks) { if (m.k == selKind && m.n == selN) s = &m; ImVec2 p; float e; if (!project(m.x, m.y, m.z, p, e)) continue; float r = std::min(px(5), px(5.5f) * eye.d / e); if (r < .8f) continue; d->AddRectFilled(ImVec2(p.x - r, p.y - r), ImVec2(p.x + r, p.y + r), m.c, r * .4f); }
    if (s) { ImVec2 p; float e; if (project(s->x, s->y, s->z, p, e)) { float u = px(9); d->AddCircle(p, px(11), WHITE, 0, px(2)); d->AddTriangleFilled(ImVec2(p.x, p.y - px(13)), ImVec2(p.x - u, p.y - px(30)), ImVec2(p.x + u, p.y - px(30)), WHITE); } }
    if (brushing() && mode == LAND && !plat.touch) { ImVec2 m = GetIO().MousePos; if (inView(m.x, m.y)) { Hit h = rayAt(m.x, m.y, false); if (h.ok) for (int i = 0; i < 40; i++) { ImVec2 a, b; float e, t = i * PI / 20, u = (i + 1) * PI / 20; if (project(h.x + cosf(t) * brush.r, h.y + sinf(t) * brush.r, h.z + 1, a, e) && project(h.x + cosf(u) * brush.r, h.y + sinf(u) * brush.r, h.z + 1, b, e)) d->AddLine(a, b, WHITE, px(1.5f)); } } }
    if (!hint.empty()) { float w = std::min(view.w - px(24), CalcTextSize(hint.c_str()).x + px(24)), h = CalcTextSize(hint.c_str(), nullptr, false, w - px(24)).y + px(16); ImVec2 p(view.x + (view.w - w) / 2, view.y + px(10)); d->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(26, 28, 31, 235), px(6)); d->AddText(body, GetFontSize(), ImVec2(p.x + px(12), p.y + px(8)), WHITE, hint.c_str(), nullptr, w - px(24)); }
    d->PopClipRect();
    float z = px(44), g = px(6); zoomBox = ImRect(view.x + view.w - z - px(10), view.y + view.h - z * 3 - g * 2 - px(10), view.x + view.w - px(10), view.y + view.h - px(10)); SetNextWindowPos(zoomBox.Min); SetNextWindowSize(zoomBox.GetSize()); PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(g, g)); Begin("zoom", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings); PushStyleColor(ImGuiCol_Button, IM_COL32(26, 28, 31, 225));
    if (btn("+", z)) zoomBy(.7f); if (btn("-", z)) zoomBy(1.4f); if (btn(eye.pitch > 1.2f ? "3D" : "Top", z)) eye.pitch = eye.pitch > 1.2f ? .5f : 1.55f; PopStyleColor(); End(); PopStyleVar(2);
}
static void style() {
    ImGuiStyle s; s.WindowBorderSize = 0; s.WindowRounding = 0; s.FrameRounding = 6 * S; s.FrameBorderSize = 0; s.WindowPadding = ImVec2(14 * S, 12 * S); s.ItemSpacing = ImVec2(8 * S, 9 * S); s.FramePadding = ImVec2(8 * S, 6 * S); s.ScrollbarSize = (plat.touch ? 4 : 12) * S; s.ScrollbarRounding = 6 * S; s.GrabRounding = 5 * S; s.GrabMinSize = 24 * S; s.DisabledAlpha = .4f; s.WindowMinSize = ImVec2(1, 1);
    auto c = [&](int i, ImU32 v) { s.Colors[i] = ColorConvertU32ToFloat4(v); }; c(ImGuiCol_Text, WHITE); c(ImGuiCol_WindowBg, IM_COL32(38, 40, 44, 255)); c(ImGuiCol_Button, CARD); c(ImGuiCol_ButtonHovered, IM_COL32(66, 71, 78, 255)); c(ImGuiCol_ButtonActive, IM_COL32(80, 86, 94, 255)); c(ImGuiCol_FrameBg, IM_COL32(32, 34, 38, 255)); c(ImGuiCol_FrameBgHovered, IM_COL32(40, 43, 48, 255)); c(ImGuiCol_FrameBgActive, IM_COL32(44, 47, 52, 255)); c(ImGuiCol_SliderGrab, HOT); c(ImGuiCol_SliderGrabActive, HOT); c(ImGuiCol_ScrollbarBg, 0); c(ImGuiCol_ScrollbarGrab, IM_COL32(90, 95, 103, 255)); c(ImGuiCol_TextSelectedBg, IM_COL32(255, 82, 54, 120)); c(ImGuiCol_NavCursor, IM_COL32(156, 196, 220, 255)); GetStyle() = s;
}
void appInit(const Platform &p, float scale) {
    plat = p; S = scale; IMGUI_CHECKVERSION(); CreateContext(); ImGuiIO &io = GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr; ImFontConfig c; c.FontDataOwnedByAtlas = false; static const ImWchar rg[] = {0x20, 0xFF, 0x2013, 0x2022, 0};
    body = io.Fonts->AddFontFromMemoryTTF((void *)FONT_BODY, sizeof FONT_BODY, roundf(17 * S), &c, rg); head = io.Fonts->AddFontFromMemoryTTF((void *)FONT_HEAD, sizeof FONT_HEAD, roundf(25 * S), &c, rg); style(); FILE *f = fileOpen(plat.dataDir + "last.z64", "rb"); if (f) { haveLast = true; fclose(f); }
}
void appGlInit() { gfx::uiShutdown(); bigT = 0; bk = -1; gfx::init(); gfx::uiInit(); if (open_) upload(); busy = 8; }
void appResize(int w, int h, int l, int t, int r, int b) { W = std::max(1, w); H = std::max(1, h); insL = l; insT = t; insR = r; insB = b; busy = 8; }
bool appFrame(float dt) {
    static bool drew = false; if (loading && drew) { openNow(); drew = false; } bool more = makeThumbs(); ImGuiIO &io = GetIO(); io.DisplaySize = ImVec2((float)W, (float)H); io.DeltaTime = std::min(.1f, std::max(.001f, dt)); gfx::uiFrame(); NewFrame(); noScroll = false;
    if (scrollW && !uiHold && fabsf(vel) > .5f) { bool hz = scrollW->ScrollMax.y <= 0; if (hz) SetScrollX(scrollW, scrollW->Scroll.x - vel); else SetScrollY(scrollW, scrollW->Scroll.y - vel); vel *= powf(.05f, io.DeltaTime * 2); busy = std::max(busy, 2); }
    float x = (float)insL, y = (float)insT, w = float(W - insL - insR), h = float(H - insT - insB), hh = px(58); const int WF = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;
    if (!open_) startScreen(x, y, w, h);
    else {
        bool wd = wide(); float pw = wd ? std::min(px(370), w * .45f) : w, th = px(54), ph = wd ? 0 : roundf((h - hh - th) * .44f); view.x = x; view.y = y + hh; view.w = wd ? w - pw : w; view.h = wd ? h - hh : h - hh - th - ph; overlay();
        PushStyleColor(ImGuiCol_WindowBg, DEEP); SetNextWindowPos(ImVec2(x, y)); SetNextWindowSize(ImVec2(w, hh)); PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12), px(7))); Begin("head", nullptr, WF); float bw = px(68), fx = w - px(12) - bw * 3 - px(16); PushFont(head); const char *nm = CalcTextSize("Road Rash 64 editor").x < fx - px(16) ? "Road Rash 64 editor" : "RR64 editor"; SetCursorPosY((hh - GetFontSize()) / 2); TextUnformatted(nm); PopFont(); SetCursorPos(ImVec2(fx, px(7))); if (btn("Undo", bw, false, undo.empty())) stepUndo(true); SameLine(0, px(8)); if (btn("Redo", bw, false, redo.empty())) stepUndo(false); SameLine(0, px(8)); if (btn("Save", bw, true)) menu = true; End();
        SetNextWindowPos(wd ? ImVec2(x + view.w, y + hh) : ImVec2(x, view.y + view.h)); SetNextWindowSize(ImVec2(pw, wd ? th * 2 - px(8) : th)); PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(8), px(5))); PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(4), px(2))); PushStyleVar(ImGuiStyleVar_ScrollbarSize, 0.f); Begin("tabs", nullptr, (WF & ~ImGuiWindowFlags_NoScrollbar) | ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollbar); PushStyleColor(ImGuiCol_Button, 0);
        for (int i = 0; i < MODES; i++) { float n = CalcTextSize(TABS[i]).x + px(24); if (i && !(wd && i == 4)) SameLine(); bool on = i == mode; if (btn(TABS[i], n, on)) { setMode(Mode(i)); tex.id = -1; } if (on && !wd) { static int was = -1; if (was != i) { SetScrollHereX(.5f); was = i; } } } PopStyleColor(); End(); PopStyleVar(4); PopStyleColor();
        static std::string key; std::string nk = std::to_string(mode) + (selKind >= 0 ? std::to_string(selN) : "") + (pickType ? "t" : ""); SetNextWindowPos(wd ? ImVec2(x + view.w, y + hh + th * 2 - px(8)) : ImVec2(x, view.y + view.h + th)); SetNextWindowSize(ImVec2(pw, wd ? h - hh - th * 2 + px(8) : ph)); if (nk != key) { SetNextWindowScroll(ImVec2(0, 0)); key = nk; } Begin("panel", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus); PANELS[mode](); Dummy(ImVec2(0, px(12))); End();
        if (loading) hint = "Reading the map..."; if (menu || about) menuScreen();
    }
    if (toastT > 0) { toastT -= io.DeltaTime; ImDrawList *d = GetForegroundDrawList(); float tw = std::min(w - px(30), CalcTextSize(toast.c_str()).x + px(32)), hgt = CalcTextSize(toast.c_str(), nullptr, false, tw - px(32)).y + px(20); ImVec2 p(x + (w - tw) / 2, y + h - hgt - px(22)); if (open_ && !menu) p = ImVec2(view.x + px(12), view.y + view.h - hgt - px(12)); if (open_ && !menu && tw > view.w - px(76)) { tw = view.w - px(76); hgt = CalcTextSize(toast.c_str(), nullptr, false, tw - px(32)).y + px(20); p.y = view.y + view.h - hgt - px(12); } d->AddRectFilled(p, ImVec2(p.x + tw, p.y + hgt), WHITE, px(6)); d->AddText(body, GetFontSize(), ImVec2(p.x + px(16), p.y + px(10)), IM_COL32(23, 24, 26, 255), toast.c_str(), nullptr, tw - px(32)); }
    if (saveT >= 0 && !painting) { saveT -= io.DeltaTime; if (saveT < 0) autosave(); }
    Render(); gfx::clear(open_ ? SKY[0] : .1f, open_ ? SKY[1] : .11f, open_ ? SKY[2] : .12f); if (open_) drawWorld(); gfx::uiDraw(); drew = true; if (busy > 0) busy--; return busy > 0 || more || loading || toastT > 0 || saveT >= 0 || painting || io.WantTextInput;
}
void appKey(char k) { busy = 6; if (k == 'e') { appBack(); return; } if (!open_ || menu || GetIO().WantTextInput) return; if (k == 'z') stepUndo(true); if (k == 'y') stepUndo(false); if (k == 's') menu = true; if (k == 'd' && selKind == OBJ) { Object *o = R.find(selN); if (o) { touch(selN); setObj(selN, false, *o); desel(); commit(); } } }
bool appBack() { busy = 6; if (about) { about = false; return true; } if (menu) { menu = false; return true; } if (placing) { placing = nullptr; hint.clear(); return true; } if (pickType) { pickType = false; return true; } if (mode == TEX && tex.id >= 0) { tex.id = -1; return true; } if (selKind >= 0) { selKind = -1; return true; } return false; }
