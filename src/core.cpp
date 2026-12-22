#include "core.h"
#include "json.h"
#include "../third_party/miniz.h"
#include <algorithm>
#include <array>
#include <cmath>

const char *const SURFACE_NAMES[15] = {"", "Building wall", "Fence A", "Fence B / wall", "Fence C", "Pavement", "Dirt shoulder", "Grass shoulder",
    "Gravel shoulder", "Sand", "Off-road grass", "Off-road dirt", "Tree-line wall", "Water", "Dirt road"};
const char *const ITEM_NAMES[17] = {"", "2X damage", "4X damage", "Wrench", "Spiked club", "Tire iron", "Baseball bat", "Nightstick", "Sledgehammer",
    "Pipe", "Pipe wrench", "Fish", "Baton", "Stun gun", "Spray can", "Nunchucks", "Chain"};
const u8 ITEM_ICON[17] = {0, 13, 14, 15, 12, 6, 0, 2, 5, 9, 8, 1, 3, 11, 10, 7, 4};
static const int ZONE_MAX_BYTES = 0xAD0;
static const char *ROM_KEY = "F050746C247B820B";

static void p16(u8 *p, u32 v) { p[0] = u8(v >> 8); p[1] = u8(v); }
static void p32(u8 *p, u32 v) { p[0] = u8(v >> 24); p[1] = u8(v >> 16); p[2] = u8(v >> 8); p[3] = u8(v); }
static u32 r32(const u8 *p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3]; }

// ---------- byte order, checksum ----------
static Bytes normalise(const Bytes &in) {
    if (in.size() < 0x1000) throw Error("This is not a Nintendo 64 ROM.");
    Bytes o(in.begin(), in.begin() + (in.size() & ~size_t(3))); u32 m = r32(o.data());
    if (m == 0x80371240) return o;
    if (m == 0x37804012) for (size_t i = 0; i < o.size(); i += 2) std::swap(o[i], o[i + 1]);
    else if (m == 0x40123780) for (size_t i = 0; i < o.size(); i += 4) { std::swap(o[i], o[i + 3]); std::swap(o[i + 1], o[i + 2]); }
    else throw Error("This is not a Nintendo 64 ROM.");
    return o;
}
void checksum(const Bytes &rom, u32 &a, u32 &b) {   // CIC-6102 boot checksum over 1 MB
    u32 t1, t2, t3, t4, t5, t6; t1 = t2 = t3 = t4 = t5 = t6 = 0xF8CA4DDC;
    for (u32 i = 0x1000; i < 0x101000; i += 4) {
        u32 d = r32(&rom[i]), s = d & 31, r = s ? d << s | d >> (32 - s) : d;
        if (u32(t6 + d) < t6) t4++;
        t6 += d; t3 ^= d; t5 += r; t2 ^= t2 > d ? r : t6 ^ d; t1 += t5 ^ d;
    }
    a = t6 ^ t4 ^ t3; b = t5 ^ t2 ^ t1;
}
u32 crc32b(const u8 *p, size_t n, u32 c) { return (u32)mz_crc32(c, p, n); }

std::string Rom::str(u32 o, int max) const { std::string s; for (int i = 0; i < max && rom[o + i]; i++) s += char(rom[o + i]); return s; }

// ---------- load ----------
static int packet(const Rom &R, u32 k, float sxy, float ox, float oy, float oz, float sz, int w, int h, Mesh &m, u32 &base, int tex) {
    int nt = R.g16(k), nv = R.g16(k + 2); base = (u32)m.addr.size(); u32 o = k + 8;
    for (int i = 0; i < nv; i++, o += 16) {
        m.addr.push_back(o); m.x.push_back((int16_t(R.g16(o)) + ox) * sxy); m.y.push_back((int16_t(R.g16(o + 2)) + oy) * sxy); m.z.push_back((int16_t(R.g16(o + 4)) + oz) * sz);
        m.s.push_back(int16_t(R.g16(o + 8)) / 64.f / w); m.t.push_back(int16_t(R.g16(o + 10)) / 64.f / h);
        m.rgb.insert(m.rgb.end(), &R.rom[o + 12], &R.rom[o + 12] + 3);
    }
    o = k + 8 + R.g16(k + 6);
    for (int i = 0; i < nt; i++, o += 2) { u32 d = R.g16(o); m.tri.push_back(base + (d >> 10 & 31)); m.tri.push_back(base + (d >> 5 & 31)); m.tri.push_back(base + (d & 31)); m.tex.push_back(tex); }
    return R.g16(k + 4);
}
static std::vector<RoadPoint> along(const Rom &R, const RoadLine &g, float x, float y) {   // closest point on every piece of a line
    std::vector<RoadPoint> o; float arc = 0; bool any = false; float px = 0, py = 0;
    for (auto &s : g) for (u32 a : s) { float qx = R.gf(a), qy = R.gf(a + 4); if (any) { float dx = qx - px, dy = qy - py, l = hypotf(dx, dy); if (l >= 1e-3f) { float t = std::max(0.f, std::min(1.f, ((x - px) * dx + (y - py) * dy) / l / l)); RoadPoint p; p.ok = true; p.x = px + dx * t; p.y = py + dy * t; p.d = hypotf(x - p.x, y - p.y); p.arc = arc + l * t; p.h = atan2f(dy, dx); o.push_back(p); arc += l; } } px = qx; py = qy; any = true; }
    return o;
}
void Rom::load(const Bytes &file) {
    *this = Rom(); orig = normalise(file); rom = orig;
    std::string title = str(0x20, 20); while (!title.empty() && title.back() == ' ') title.pop_back();
    if (orig.size() < 0x2000000 || g32(at::map - 0x18) != 0x3E || g32(at::models - 0x40) != 0x40)
        throw Error(title.find("ROAD RASH") != std::string::npos ? "This is Road Rash 64, but not the US version this editor supports (or the file is cut short)."
                                                                 : "This ROM is \"" + (title.empty() ? std::string("unknown") : title) + "\", not Road Rash 64 (USA).");
    char kb[20]; snprintf(kb, sizeof kb, "%08X%08X", g32(16), g32(20)); key = kb;
    u32 ca, cb; checksum(orig, ca, cb); clean = ca == g32(16) && cb == g32(20) && key == ROM_KEY;

    auto readTex = [&](u32 a, bool onMap) {
        Texture t; t.addr = a; t.name = str(a + 12, 20); t.frames = g16(a + 0x20); t.pal = g16(a + 0x22); t.flags = g16(a + 0x24);
        t.w = g32(a + 0x2C); t.h = g32(a + 0x30); t.bits = g32(a + 0x34); t.stride = g32(a + 0x3C); t.onMap = onMap;
        t.intensity = t.flags & 0x8000; t.cut = t.flags & 0x4000; t.colors = t.intensity ? 0 : std::min(t.pal >> 1 ? t.pal >> 1 : 1 << t.bits, 1 << t.bits);
        t.id = (int)textures.size(); textures.push_back(t); return t.id;
    };
    std::vector<int> mapTex(NUM_MAP, -1);
    for (int i = 0; i < NUM_MAP; i++) { u32 r = at::map + i * 12; if (!g32(r)) continue; u32 a = r + g32(r), s = g32(a); if (s == 0x16 || s == 0x17) mapTex[i] = readTex(a, true); }
    for (int i = 0; i < NUM_MAP; i++) {
        u32 r = at::map + i * 12; if (!g32(r)) continue;
        u32 a = r + g32(r); if (g32(a) != 0x3F) continue;
        Part p; p.addr = a; p.x = gf(a + 0x1C); p.y = gf(a + 0x20); p.z = gf(a + 0x24); p.v0 = (u32)map.addr.size(); p.t0 = (u32)map.tex.size(); p.c0 = (u32)clist.size();
        std::unordered_map<u32, u32> packs;
        for (int m = 0, n = g16(a + 12); m < n; m++) {
            u32 q = a + 0xF0 + m * 12, b = q + g32(q), k = b + 0x18; int ti = g16(b + 0x12), t = ti < NUM_MAP ? mapTex[ti] : -1;
            for (int j = g16(b + 12); j > 0; j--) { u32 base; int size = packet(*this, k, .25f, p.x, p.y, p.z, .125f, t < 0 ? 1 : textures[t].w, t < 0 ? 1 : textures[t].h, map, base, t); packs[k + 8 - a] = base; k += size; }
        }
        u32 c = a + g32(a + 16);
        if (g32(c) == 0x3C) for (int g = 0, n = g16(c + 14); g < n; g++) {
            u32 z = c + g16(c + 16 + g * 2), h = z + 4;
            for (int l = g16(z + 2); l > 0; l--) {
                int nt = rom[h + 3]; auto it = packs.find(g16(h));
                if (it != packs.end()) {
                    int id = (int)surfaces.size(); surfaces.push_back({h + 2, (u32)clist.size(), (u32)nt}); surfaceAt[h + 2] = id;
                    for (int e = 0; e < nt; e++) { u32 d = g16(h + 4 + e * 2); ctri.push_back(it->second + (d >> 10 & 31)); ctri.push_back(it->second + (d >> 5 & 31)); ctri.push_back(it->second + (d & 31)); clist.push_back(id); }
                }
                h += 4 + nt * 2; if ((h - a) % 4) h += 2;
            }
        }
        p.v1 = (u32)map.addr.size(); p.t1 = (u32)map.tex.size(); p.c1 = (u32)clist.size(); bounds(p); parts.push_back(p);
    }

    modelBase = {0}; for (int i = 0; i < 16; i++) modelBase.push_back(modelBase[i] + g32(at::modelCounts + i * 4));
    models.resize(NUM_MODELS);
    for (int i = 0; i < NUM_MODELS; i++) {
        u32 r = at::models + i * 12, a = r + g32(r); Mesh &M = models[i]; std::unordered_map<u32, int> byAddr;
        for (u32 j = 0, n = g32(a + 0x60); j < n; j++) { u32 q = a + 0x68 + j * 12; byAddr[q + g32(q)] = readTex(q + g32(q), false); }
        std::function<void(u32, int)> walk = [&](u32 n, int depth) {
            if (depth > 12 || n + 0x60 > rom.size()) return;
            u32 s = g32(n), refs; int cnt;
            if (s == 0x10) {
                auto it = byAddr.find(n - g16(n + 14) * 8); int t = it == byAddr.end() ? -1 : it->second; u32 k = n + 0x28, base;
                for (int j = g16(n + 12); j > 0; j--) k += packet(*this, k, .125f, 0, 0, 0, .125f, t < 0 ? 1 : textures[t].w, t < 0 ? 1 : textures[t].h, M, base, t);
                return;
            }
            if (s == 0x13) { refs = n + 0x40; cnt = g16(n + 12); } else if (s == 0x11) { refs = n + 0x38; cnt = g16(n + 12); }
            else if (s == 0x12) { refs = n + 0x58 + g16(n + 0x18) * 24 + g16(n + 0x20) * 16; cnt = g16(n + 16); } else return;
            for (int j = 0; j < cnt; j++) { u32 q = refs + j * 12; walk(s == 0x12 ? a + ((q - a + g32(q)) & 0xFFFF) : q + g32(q), depth + 1); }
        };
        walk(a + 0x40 + g32(a + 0x44), 0);
    }

    // each object is stored in every zone its 3x3 cells touch; keep one copy
    std::set<std::string> seen;
    for (int z = 0; z < NUM_ZONES; z++) {
        u32 e = at::zones + z * 4; if (!g32(e)) continue;
        u32 b = e + g32(e); zoneAt[z] = b;
        for (u32 j = 0, n = g32(b); j < n; j++) {
            u32 o = b + 0x88 + j * 48; if (!seen.insert(std::string((const char *)&rom[o], 48)).second) continue;
            Object ob; for (int k = 0; k < 4; k++) ob.q[k] = gf(o + k * 4);
            ob.x = gf(o + 16); ob.y = gf(o + 20); ob.z = gf(o + 24); ob.a = gf(o + 28); ob.r = gf(o + 32); ob.u = g32(o + 36); ob.def = g16(o + 40); ob.id = g16(o + 42); ob.tail = g32(o + 44); ob.n = (int)objects.size();
            objects.push_back(ob); usedIds.insert(ob.id); defUse.emplace(ob.def, ob);
        }
    }
    base = objects; nextObj = (int)objects.size();
    for (int i = 0; i < NUM_POINTS; i++) { u32 a = at::paths + i * 16; if (rom[a] == 5) continue; if (rom[a] == 2 || segs.empty()) segs.push_back({}); segs.back().push_back(a + 8); }
    itemCount0 = g32(at::items);
    for (int i = 0; i < NUM_RACES; i++) {        // the road section each race starts on, and which way it goes
        u32 a = at::races + i * 76; float x = gf(a + 52), y = gf(a + 56), h = gf(a + 60), best = 1e9f;
        for (size_t k = 0; k < segs.size(); k++) for (auto &q : along(*this, {segs[k]}, x, y)) if (q.d < best) { best = q.d; lead[i].seg = (int)k; lead[i].back = cosf(q.h - h) < 0; }
    }
    for (int i = 0; i < NUM_RACES; i++) { raceTail[i] = !raceOk(i); raceOdd[i] = !raceOk(i); }
}
void Rom::bounds(Part &p) {
    float *b = p.box; b[0] = b[2] = b[4] = 1e9f; b[1] = b[3] = b[5] = -1e9f;
    for (u32 i = p.v0; i < p.v1; i++) { const float v[3] = {map.x[i], map.y[i], map.z[i]}; for (int k = 0; k < 3; k++) { b[k * 2] = std::min(b[k * 2], v[k]); b[k * 2 + 1] = std::max(b[k * 2 + 1], v[k]); } }
}
Part &Rom::partOf(u32 v) { auto it = std::upper_bound(parts.begin(), parts.end(), v, [](u32 a, const Part &p) { return a < p.v0; }); return *(it - 1); }
int Rom::vertexAt(u32 a) const { auto it = std::lower_bound(map.addr.begin(), map.addr.end(), a); return it != map.addr.end() && *it == a ? int(it - map.addr.begin()) : -1; }
void Rom::readVertex(u32 i) { Part &p = partOf(i); u32 a = map.addr[i]; map.x[i] = (int16_t(g16(a)) + p.x) / 4; map.y[i] = (int16_t(g16(a + 2)) + p.y) / 4; map.z[i] = (int16_t(g16(a + 4)) + p.z) / 8; }
int Rom::modelOf(int def) const { u32 a = at::defs + def * 24; int c = rom[a + 4]; int m = (c < 16 ? modelBase[c] : 0) + rom[a + 3]; return m < NUM_MODELS ? m : 0; }
std::string Rom::defName(int def) const {
    const Mesh &m = models[modelOf(def)]; int t = -1; if (!m.tex.empty()) { t = m.tex[0]; for (int x : m.tex) if (x >= 0 && (t < 0 || x < t)) t = x; }
    if (t < 0) return "type " + std::to_string(def);
    std::string s = textures[t].name; size_t p = s.rfind('/'); if (p != std::string::npos) s = s.substr(p + 1);
    if ((p = s.rfind('.')) != std::string::npos) s.resize(p);
    size_t i = 0; if (i < s.size() && s[i] == '_') i++; while (i < s.size() && isupper((u8)s[i])) i++; while (i < s.size() && isdigit((u8)s[i])) i++; while (i < s.size() && s[i] == '_') i++;
    std::string o; for (; i < s.size(); i++) { if (s[i] == '_') { if (!o.empty() && o.back() != ' ') o += ' '; } else o += s[i]; } while (!o.empty() && o.back() == ' ') o.pop_back();
    return o.empty() ? textures[t].name : o;
}

// ---------- picking ----------
Hit Rom::ray(const float o[3], const float d[3], bool col) const {
    const std::vector<u32> &T = col ? ctri : map.tri; Hit H; float best = 1e30f;
    for (const Part &p : parts) {
        float lo = 0, hi = best;
        for (int k = 0; k < 3; k++) { float s = d[k] ? d[k] : 1e-12f, a = (p.box[k * 2] - o[k]) / s, b = (p.box[k * 2 + 1] - o[k]) / s; if (a > b) std::swap(a, b); lo = std::max(lo, a); hi = std::min(hi, b); }
        if (lo > hi + 1e-2f) continue;
        for (u32 t = col ? p.c0 : p.t0, e = col ? p.c1 : p.t1; t < e; t++) {
            u32 a = T[t * 3], b = T[t * 3 + 1], c = T[t * 3 + 2]; double ax = map.x[a], ay = map.y[a], az = map.z[a];
            double e1x = map.x[b] - ax, e1y = map.y[b] - ay, e1z = map.z[b] - az, e2x = map.x[c] - ax, e2y = map.y[c] - ay, e2z = map.z[c] - az;
            double px = d[1] * e2z - d[2] * e2y, py = d[2] * e2x - d[0] * e2z, pz = d[0] * e2y - d[1] * e2x, det = e1x * px + e1y * py + e1z * pz; if (fabs(det) < 1e-9) continue;
            double tx = o[0] - ax, ty = o[1] - ay, tz = o[2] - az, u = (tx * px + ty * py + tz * pz) / det; if (u < 0 || u > 1) continue;
            double qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x, v = (d[0] * qx + d[1] * qy + d[2] * qz) / det; if (v < 0 || u + v > 1) continue;
            double s = (e2x * qx + e2y * qy + e2z * qz) / det; if (s > 1e-4 && s < best) { best = (float)s; H.ok = true; H.tri = t; }
        }
    }
    H.t = best; H.x = o[0] + d[0] * best; H.y = o[1] + d[1] * best; H.z = o[2] + d[2] * best; return H;
}
bool Rom::ground(float x, float y, float &z) const { float o[3] = {x, y, 5000}, d[3] = {0, 0, -1}; Hit h = ray(o, d, false); if (h.ok) z = h.z; return h.ok; }

// ---------- textures (stored bottom row first) ----------
Bytes Rom::decode(const Texture &t, int f) const {
    Bytes out(t.w * t.h * 4); u32 a = t.addr + 0x40 + f * t.stride; int n = t.w * t.h; u32 tl = a + n * t.bits / 8;
    for (int i = 0; i < n; i++) {
        int v = t.bits == 4 ? (i & 1 ? rom[a + (i >> 1)] & 15 : rom[a + (i >> 1)] >> 4) : rom[a + i]; u8 *p = &out[((t.h - 1 - i / t.w) * t.w + i % t.w) * 4];
        if (t.intensity) p[0] = p[1] = p[2] = p[3] = u8(t.bits == 4 ? v * 17 : v);
        else { u32 c = g16(tl + v * 2); p[0] = u8((c >> 11 & 31) * 255 / 31.0 + .5); p[1] = u8((c >> 6 & 31) * 255 / 31.0 + .5); p[2] = u8((c >> 1 & 31) * 255 / 31.0 + .5); p[3] = c & 1 ? 255 : 0; }
    }
    return out;
}
Bytes Rom::encode(const Texture &t, const Bytes &img) const {
    int n = t.w * t.h, size = n * t.bits / 8; std::vector<int> idx(n); std::vector<std::array<int, 3>> pal;
    auto px = [&](int i) { return &img[((t.h - 1 - i / t.w) * t.w + i % t.w) * 4]; };
    if (t.intensity) for (int i = 0; i < n; i++) { const u8 *p = px(i); double y = (p[0] * .299 + p[1] * .587 + p[2] * .114) * p[3] / 255; idx[i] = int(t.bits == 4 ? y / 17 + .5 : y + .5); }
    else {
        auto clear = [&](int i) { return t.cut && px(i)[3] < 128; }; auto k = [&](int i) { const u8 *p = px(i); return p[0] >> 3 << 10 | p[1] >> 3 << 5 | p[2] >> 3; };
        auto ch = [](int c, int s) { return c >> s & 31; }; typedef std::pair<int, int> CN; std::map<int, int> count; bool any = false;
        for (int i = 0; i < n; i++) { if (clear(i)) any = true; else count[k(i)]++; }
        std::vector<std::vector<CN>> boxes; if (!count.empty()) boxes.push_back(std::vector<CN>(count.begin(), count.end())); size_t max = std::max(1, t.colors - (any ? 1 : 0));
        while (!boxes.empty() && boxes.size() < max) {     // median cut
            int bi = -1, bc = 0; double bs = 0;
            for (size_t i = 0; i < boxes.size(); i++) { if (boxes[i].size() < 2) continue; int r = 0, s = 10; double w = 0; for (auto &e : boxes[i]) w += e.second; for (int c : {10, 5, 0}) { int lo = 31, hi = 0; for (auto &e : boxes[i]) { lo = std::min(lo, ch(e.first, c)); hi = std::max(hi, ch(e.first, c)); } if (hi - lo > r) { r = hi - lo; s = c; } } if (r * sqrt(w) > bs) { bs = r * sqrt(w); bi = (int)i; bc = s; } }
            if (bi < 0) break;
            std::vector<CN> b = boxes[bi]; std::stable_sort(b.begin(), b.end(), [&](const CN &p, const CN &q) { return ch(p.first, bc) < ch(q.first, bc); });
            double tot = 0, s = 0; for (auto &e : b) tot += e.second; size_t c = 0; while (c < b.size() - 1 && s + b[c].second / 2.0 < tot / 2) s += b[c++].second; c = std::max<size_t>(1, c);
            boxes[bi].assign(b.begin(), b.begin() + c); boxes.insert(boxes.begin() + bi + 1, std::vector<CN>(b.begin() + c, b.end()));
        }
        for (auto &b : boxes) { double w = 0, s[3] = {0, 0, 0}; for (auto &e : b) { w += e.second; s[0] += ch(e.first, 10) * e.second; s[1] += ch(e.first, 5) * e.second; s[2] += ch(e.first, 0) * e.second; } pal.push_back({int(s[0] / w + .5), int(s[1] / w + .5), int(s[2] / w + .5)}); }
        std::map<int, int> memo;
        auto near = [&](int c) { auto it = memo.find(c); if (it != memo.end()) return it->second; int b = 0, bd = 1 << 30; for (size_t i = 0; i < pal.size(); i++) { int r = pal[i][0] - ch(c, 10), g = pal[i][1] - ch(c, 5), l = pal[i][2] - ch(c, 0), d = r * r * 2 + g * g * 4 + l * l; if (d < bd) { bd = d; b = (int)i; } } return memo[c] = b; };
        for (int i = 0; i < n; i++) idx[i] = clear(i) ? (int)pal.size() : near(k(i));
    }
    Bytes out(size + t.colors * 2);
    for (int i = 0; i < n; i++) if (t.bits == 4) out[i >> 1] |= u8(i & 1 ? idx[i] : idx[i] << 4); else out[i] = u8(idx[i]);
    for (size_t i = 0; i < pal.size(); i++) p16(&out[size + i * 2], pal[i][0] << 11 | pal[i][1] << 6 | pal[i][2] << 1 | 1);
    return out;
}
Bytes Rom::icon(int item) const { Bytes o(4096); u32 a = at::itemTex + ITEM_ICON[item] * 4096; for (int i = 0; i < 4096; i++) o[i] = rom[a + (63 - (i >> 6)) * 64 + (i & 63)]; return o; }

// ---------- races ----------
std::string Rom::raceName(int i) const { return str(at::races + i * 76, 28); }
int Rom::raceNameMax(int i) const { u32 a = at::races + i * 76; int n = 28; while (n && !orig[a + n - 1]) n--; return std::max(n, 1); }
std::vector<std::vector<u32>> Rom::route(int i) const {   // connected run of road segments; bit 0 = driven backwards
    std::vector<std::vector<u32>> out; float ex = 0, ey = 0; u32 a = at::races + i * 76 + 28;
    for (int j = 0; j < 24; j++) {
        int v = rom[a + j]; if (v == 255 || (v >> 1) >= (int)segs.size()) break;
        std::vector<u32> s = segs[v >> 1]; if (v & 1) std::reverse(s.begin(), s.end());
        if (!out.empty() && hypotf(gf(s[0]) - ex, gf(s[0] + 4) - ey) > 60) break;
        ex = gf(s.back()); ey = gf(s.back() + 4); out.push_back(s);
    }
    return out;
}

std::vector<RoadLine> Rom::raceLines(int i) const {   // some races leave their last road section out of the list
    auto far = [&](u32 p, u32 q) { return hypotf(gf(p) - gf(q), gf(p + 4) - gf(q + 4)); }; RoadLine r = route(i); std::vector<u32> c = segs[lead[i].seg], z(c.rbegin(), c.rend()); if (lead[i].back) c.swap(z);
    auto joins = [&](const std::vector<u32> &s) { return !r.empty() && far(r[0][0], s.back()) < 130; }; if (!joins(c) && joins(z)) c.swap(z);
    RoadLine base = {c}; if (joins(c)) base.insert(base.end(), r.begin(), r.end()); std::vector<RoadLine> out = {base}; if (!raceTail[i]) return out;
    u32 e = base.back().back(), f = base.back().front(); for (auto &s : segs) for (int k = 0; k < 2; k++) { std::vector<u32> t = s; if (k) std::reverse(t.begin(), t.end()); if (far(t[0], e) < 60 && t.back() != f) { RoadLine l = base; l.push_back(t); out.push_back(l); } }
    return out;
}
RoadPoint Rom::racePoint(int i, bool fin, float x, float y, float reach) const {   // nearest legal point on the line
    u32 a = at::races + i * 76, b = a + (fin ? 52 : 64); RoadPoint best;
    for (auto &g : raceLines(i)) { auto o = along(*this, g, gf(b), gf(b + 4)); for (auto &q : along(*this, g, x, y)) { if (q.d > reach || (best.ok && q.d >= best.d)) continue; for (auto &p : o) if (p.d < 45 && (fin ? q.arc > p.arc + 40 : q.arc < p.arc - 40)) { best = q; break; } } }
    return best;
}
bool Rom::raceOk(int i) const { u32 a = at::races + i * 76; return racePoint(i, true, gf(a + 64), gf(a + 68), 45).ok; }
std::string Rom::raceProblem(int i) const {
    u32 a = at::races + i * 76; bool same = !memcmp(&rom[a + 52], &orig[a + 52], 8) && !memcmp(&rom[a + 64], &orig[a + 64], 8); if (raceOdd[i] ? same : raceOk(i)) return "";
    return "Race " + std::to_string(i + 1) + ", " + raceName(i) + ": the finish is not on its road ahead of the start, so the game would freeze. Fix it under Races, or undo the change.";
}
void Rom::checkRaces() const { for (int i = 0; i < NUM_RACES; i++) { std::string p = raceProblem(i); if (!p.empty()) throw Error(p); } }

// ---------- object zones ----------
static int cellOf(double v) { return (int)floor((v * 4 + 35000) / 125); }
std::vector<Cell> cellsOf(const Object &o) {
    std::vector<Cell> v; int r = cellOf(o.x), c = cellOf(o.y);
    for (int i = -1; i < 2; i++) for (int j = -1; j < 2; j++) { int R = r + i, C = c + j; if (R >= 0 && R < 560 && C >= 0 && C < 560) v.push_back({(R >> 3) * 70 + (C >> 3), (R & 7) * 8 + (C & 7), !i && !j}); }
    return v;
}
bool inMap(float x, float y) { return fabsf(x) < 8700 && fabsf(y) < 8700; }
Object *Rom::find(int n) { auto it = std::lower_bound(objects.begin(), objects.end(), n, [](const Object &o, int v) { return o.n < v; }); return it != objects.end() && it->n == n ? &*it : nullptr; }
int Rom::freeId(const Object &o) const {         // state slot not shared with anything nearby
    std::set<int> near; for (auto &p : objects) if (p.n != o.n && fabsf(p.x - o.x) < 600 && fabsf(p.y - o.y) < 600) near.insert(p.id);
    if (o.id != 0xFFFF && !near.count(o.id)) return o.id;
    for (int i = 0; i < 1630; i++) if (!usedIds.count(i) && !near.count(i)) return i;
    for (int i = 0; i < 1630; i++) if (!near.count(i)) return i;
    return 0;
}
int Rom::crowd(const Object &o) const {
    std::map<int, int> m; for (auto &c : cellsOf(o)) m[c.zone] = 0; int best = 0;
    for (auto &p : objects) { if (fabsf(p.x - o.x) > 600 || fabsf(p.y - o.y) > 600) continue; std::set<int> z; for (auto &c : cellsOf(p)) z.insert(c.zone); for (int i : z) { auto it = m.find(i); if (it != m.end()) best = std::max(best, ++it->second); } }
    return best;
}
static Bytes zoneFile(const Rom &R, int zone) {
    struct E { int c; bool home; const Object *o; }; std::vector<E> L;
    for (auto &o : R.objects) for (auto &c : cellsOf(o)) if (c.zone == zone) L.push_back({c.cell, c.home, &o});
    if (L.empty()) return {};
    std::stable_sort(L.begin(), L.end(), [](const E &a, const E &b) { return a.c != b.c ? a.c < b.c : a.home != b.home ? a.home : a.o->n < b.o->n; });
    std::vector<const Object *> order; struct C { int h = 0; std::vector<int> l; }; std::map<int, C> cells;
    for (auto &e : L) { size_t i = std::find(order.begin(), order.end(), e.o) - order.begin(); if (i == order.size()) order.push_back(e.o); C &c = cells[e.c]; c.l.push_back((int)i); c.h += e.home; }
    auto span = [](const C &c) { return std::max<size_t>(16, (8 + c.l.size() * 2 + 7) & ~size_t(7)); };
    size_t p = 0x88 + order.size() * 48, size = p; for (auto &c : cells) size += span(c.second);
    if ((int)order.size() > ZONE_MAX_OBJS || size > (size_t)ZONE_MAX_BYTES) { char b[200]; snprintf(b, sizeof b, "Too many objects close together near %d, %d (%d in one area; the limit is %d). Delete or move some.", (int)order[0]->x, (int)order[0]->y, (int)order.size(), ZONE_MAX_OBJS); throw Error(b); }
    Bytes b(size); p32(&b[0], (u32)order.size()); p32(&b[4], (u32)size);
    for (size_t i = 0; i < order.size(); i++) {
        const Object &o = *order[i]; u8 *d = &b[0x88 + i * 48]; float f[9] = {o.q[0], o.q[1], o.q[2], o.q[3], o.x, o.y, o.z, o.a, o.r};
        for (int k = 0; k < 9; k++) { u32 v; memcpy(&v, &f[k], 4); p32(d + k * 4, v); } p32(d + 36, o.u); p16(d + 40, o.def); p16(d + 42, o.id); p32(d + 44, o.tail);
    }
    for (auto &kv : cells) {
        const C &c = kv.second; size_t s = span(c), h = 8 + kv.first * 2; p16(&b[h], u32(p - h)); std::fill(b.begin() + p, b.begin() + p + s, 0xCD);
        p16(&b[p], (u32)c.l.size()); p16(&b[p + 2], c.h); p16(&b[p + 4], u32(s << 8)); p16(&b[p + 6], 0);
        for (size_t e = 0; e < c.l.size(); e++) { size_t q = p + 8 + e * 2; p16(&b[q], u32(q - (0x88 + c.l[e] * 48))); } p += s;
    }
    return b;
}
typedef std::pair<const Object *, const Object *> Change;
static std::vector<Change> changes(const Rom &R) {
    std::vector<Change> v; size_t j = 0;
    for (auto &b : R.base) { while (j < R.objects.size() && R.objects[j].n < b.n) j++; const Object *o = j < R.objects.size() && R.objects[j].n == b.n ? &R.objects[j] : nullptr; if (!o || !o->same(b)) v.push_back({&b, o}); }
    for (auto &o : R.objects) if (o.n >= (int)R.base.size()) v.push_back({nullptr, &o});
    return v;
}
Bytes Rom::build() const {
    Bytes out = rom; std::vector<int> zones; std::set<int> seen;
    for (auto &c : changes(*this)) for (const Object *o : {c.first, c.second}) if (o) for (auto &k : cellsOf(*o)) if (seen.insert(k.zone).second) zones.push_back(k.zone);
    size_t tail = orig.size(); while (tail && orig[tail - 1] == 255) tail--; tail = (tail + 0x10F) & ~size_t(15);
    for (int z : zones) {
        Bytes f = zoneFile(*this, z); u32 e = at::zones + z * 4; auto it = zoneAt.find(z);
        if (f.empty()) { p32(&out[e], 0); continue; }
        if (it != zoneAt.end() && f.size() <= r32(&orig[it->second + 4])) { std::copy(f.begin(), f.end(), out.begin() + it->second); continue; }
        if (tail + f.size() > out.size()) throw Error("The cartridge has no room left for more objects.");
        std::copy(f.begin(), f.end(), out.begin() + tail); p32(&out[e], u32(tail - e)); tail += (f.size() + 15) & ~size_t(15);
    }
    u32 a, b; checksum(out, a, b); p32(&out[16], a); p32(&out[20], b); return out;
}

// ---------- project file (same format as the browser version) ----------
static std::string objJson(const Object &o) {
    char b[700]; snprintf(b, sizeof b, "{\"q\":[%.17g,%.17g,%.17g,%.17g],\"x\":%.17g,\"y\":%.17g,\"z\":%.17g,\"a\":%.17g,\"r\":%.17g,\"u\":%u,\"def\":%d,\"id\":%d,\"tail\":%u,\"n\":%d}", o.q[0], o.q[1], o.q[2], o.q[3], o.x, o.y, o.z, o.a, o.r, o.u, o.def, o.id, o.tail, o.n); return b;
}
std::string Rom::saveProject() const {
    std::string s = "{\"format\":\"rr64-project\",\"version\":1,\"rom\":\"" + key + "\",\"bytes\":["; const char *H = "0123456789abcdef"; bool first = true;
    for (size_t i = 0; i < rom.size();) {
        if (!(i & 4095) && !memcmp(&rom[i], &orig[i], 4096)) { i += 4096; continue; }
        if (!memcmp(&rom[i], &orig[i], 4)) { i += 4; continue; }
        size_t j = i; while (j < rom.size() && memcmp(&rom[j], &orig[j], 4)) j += 4;
        s += (first ? "[" : ",[") + std::to_string(i) + ",\""; first = false; for (; i < j; i++) { s += H[rom[i] >> 4]; s += H[rom[i] & 15]; } s += "\"]";
    }
    s += "],\"objects\":["; first = true;
    for (auto &c : changes(*this)) { s += (first ? "[" : ",[") + std::to_string(c.first ? c.first->n : -1) + "," + (c.second ? objJson(*c.second) : "null") + "]"; first = false; }
    return s + "]}";
}
void Rom::applyProject(const std::string &text) {
    Json p = Json::parse(text); if (p["format"].s != "rr64-project" || p["bytes"].t != Json::Arr || p["objects"].t != Json::Arr) throw Error("That is not a project saved by this editor.");
    if (p["rom"].s != key) throw Error("That project was made with a different ROM.");
    const Error bad("The project file is damaged."); Bytes r = orig; std::map<int, Object> m; for (auto &o : base) m[o.n] = o; int k = (int)base.size();
    auto hv = [&](char c) { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'f') return c - 'a' + 10; throw bad; };
    for (auto &e : p["bytes"].a) { if (e.a.size() != 2) throw bad; double o = e.a[0].n; const std::string &h = e.a[1].s; if (o < 0x1000 || o != floor(o) || h.size() % 2 || o + h.size() / 2 > r.size()) throw bad; for (size_t i = 0; i < h.size(); i += 2) r[size_t(o) + i / 2] = u8(hv(h[i]) << 4 | hv(h[i + 1])); }
    for (auto &e : p["objects"].a) {
        if (e.a.size() != 2) throw bad; int i = (int)e.a[0].n; Json &v = e.a[1];
        if (v.t != Json::Obj) { m.erase(i); continue; }
        Object o; if (v["q"].a.size() != 4) throw bad; for (int c = 0; c < 4; c++) o.q[c] = (float)v["q"].a[c].n;
        auto num = [&](const char *f) { if (v[f].t != Json::Num || !std::isfinite(v[f].n)) throw bad; return v[f].n; };
        o.x = (float)num("x"); o.y = (float)num("y"); o.z = (float)num("z"); o.a = (float)num("a"); o.r = (float)num("r"); o.u = (u32)num("u"); o.def = (u16)num("def"); o.id = (u16)num("id"); o.tail = (u32)num("tail");
        if (!inMap(o.x, o.y) || !defUse.count(o.def) || i >= (int)base.size()) throw bad; o.n = i >= 0 ? i : k++; m[o.n] = o;
    }
    rom = r; objects.clear(); for (auto &e : m) objects.push_back(e.second); nextObj = k;
    for (u32 i = 0; i < map.addr.size(); i++) readVertex(i); for (auto &q : parts) bounds(q);
}

// ---------- patches and zip ----------
Bytes makeBps(const Bytes &s, const Bytes &d) {
    Bytes out = {'B', 'P', 'S', '1'}; auto num = [&](u32 n) { for (;;) { u8 x = n & 127; n >>= 7; if (!n) { out.push_back(128 | x); break; } out.push_back(x); n--; } }; num((u32)s.size()); num((u32)d.size()); num(0);
    for (size_t i = 0, L = d.size(); i < L;) {
        size_t j = i; if (s[i] == d[i]) { while (j < L && s[j] == d[j]) j++; num(u32(j - i - 1) * 4); }
        else { int same = 0; while (j < L && same < 8) { same = s[j] == d[j] ? same + 1 : 0; j++; } if (same >= 8) j -= same; num(u32(j - i - 1) * 4 + 1); out.insert(out.end(), d.begin() + i, d.begin() + j); }
        i = j;
    }
    auto le = [&](u32 n) { for (int i = 0; i < 4; i++) out.push_back(u8(n >> i * 8)); }; le(crc32b(s.data(), s.size())); le(crc32b(d.data(), d.size())); le(crc32b(out.data(), out.size())); return out;
}
Bytes unzipRom(const Bytes &f) {
    if (f.size() < 4 || f[0] != 'P' || f[1] != 'K') return f;
    mz_zip_archive z; memset(&z, 0, sizeof z); if (!mz_zip_reader_init_mem(&z, f.data(), f.size(), 0)) throw Error("That zip file is damaged.");
    Bytes out; mz_zip_archive_file_stat st;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z) && out.empty(); i++) {
        if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_uncomp_size > 0x4000000 || !st.m_uncomp_size) continue;
        std::string n = st.m_filename, e = n.size() > 4 ? n.substr(n.size() - 4) : ""; for (char &c : e) c = (char)tolower(c);
        if (e != ".z64" && e != ".n64" && e != ".v64" && e != ".rom") continue;
        out.resize((size_t)st.m_uncomp_size); if (!mz_zip_reader_extract_to_mem(&z, i, out.data(), out.size(), 0)) { mz_zip_reader_end(&z); throw Error("That zip file is damaged."); }
    }
    mz_zip_reader_end(&z); if (out.empty()) throw Error("There is no .z64, .n64 or .v64 file in that zip."); return out;
}
