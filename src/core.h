// Road Rash 64 editor - ROM core: parsing, editing helpers and rebuilding.
// No interface or graphics code here, so it can be tested on its own.
// Units are the game's own: map vertices are stored at 4x (x, y) and 8x (height).
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
typedef std::vector<u8> Bytes;
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

namespace at {                                   // addresses in the US ROM
const u32 modelCounts = 0xA8334, paths = 0xAA8D8, races = 0xB67C4, map = 0x18D398, models = 0x101D480,
          zones = 0x1265C50, defs = 0x1303208, items = 0x1304DC0, itemTex = 0x1F49730;
}
const int NUM_RACES = 58, NUM_POINTS = 3053, NUM_MAP = 0x16C2, NUM_MODELS = 0x175, NUM_ZONES = 4900, ZONE_MAX_OBJS = 32;
extern const char *const SURFACE_NAMES[15];
extern const char *const ITEM_NAMES[17];
extern const u8 ITEM_ICON[17];

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Object {                                  // one placed object; the first 48 bytes are the ROM record
    float q[4] = {0, 0, 0, 1}, x = 0, y = 0, z = 0, a = 0, r = 0; u32 u = 0; u16 def = 0, id = 0; u32 tail = 0; int n = 0;
    bool same(const Object &o) const { return !memcmp(this, &o, sizeof(Object)); }
};
struct Texture { u32 addr; std::string name; int frames, pal, flags, w, h, bits, stride, colors, id; bool intensity, cut, onMap; };
struct Mesh {                                    // vertices in game units; tex[i] is the texture of triangle i, or -1
    std::vector<u32> addr; std::vector<float> x, y, z, s, t; Bytes rgb; std::vector<u32> tri; std::vector<int> tex;
};
struct Part { u32 addr; float x, y, z; u32 v0, v1, t0, t1, c0, c1; float box[6]; };
struct Surface { u32 addr; u32 c0, n; };
struct Hit { bool ok = false; float t = 0, x = 0, y = 0, z = 0; u32 tri = 0; };

struct RoadPoint { bool ok = false; float d = 0, arc = 0, x = 0, y = 0, h = 0; };
typedef std::vector<std::vector<u32>> RoadLine;   // path point addresses, section by section
struct Rom {
    Bytes rom, orig; std::string key; bool clean = false;
    std::vector<Texture> textures; Mesh map; std::vector<Part> parts;
    std::vector<u32> ctri; std::vector<int> clist; std::vector<Surface> surfaces; std::unordered_map<u32, int> surfaceAt;
    std::vector<Mesh> models; std::vector<int> modelBase;
    std::vector<Object> objects, base; int nextObj = 0;
    std::map<int, u32> zoneAt; std::map<int, Object> defUse; std::set<int> usedIds;
    std::vector<std::vector<u32>> segs;          // addresses of path points, one list per road segment
    u32 itemCount0 = 0;

    u16 g16(u32 o) const { return u16(rom[o] << 8 | rom[o + 1]); }
    u32 g32(u32 o) const { return u32(rom[o]) << 24 | u32(rom[o + 1]) << 16 | u32(rom[o + 2]) << 8 | rom[o + 3]; }
    float gf(u32 o) const { u32 v = g32(o); float f; memcpy(&f, &v, 4); return f; }
    std::string str(u32 o, int max) const;

    void load(const Bytes &file);
    int modelOf(int def) const; std::string defName(int def) const;
    void readVertex(u32 i); void bounds(Part &p); Part &partOf(u32 vertex); int vertexAt(u32 addr) const;
    Hit ray(const float o[3], const float d[3], bool collision) const;
    bool ground(float x, float y, float &z) const;
    Bytes decode(const Texture &t, int frame) const;         // RGBA, top row first
    Bytes encode(const Texture &t, const Bytes &rgba) const; // the reverse; same size as the original
    Bytes icon(int item) const;                              // 64x64 alpha, top row first
    std::string raceName(int i) const; int raceNameMax(int i) const; std::vector<std::vector<u32>> route(int i) const;
    // The game freezes unless a race's finish is on its road line, ahead of the start.
    struct Lead { int seg = 0; bool back = false; }; Lead lead[58]; bool raceTail[58] = {}, raceOdd[58] = {};
    std::vector<RoadLine> raceLines(int i) const; RoadPoint racePoint(int i, bool finish, float x, float y, float reach) const; bool raceOk(int i) const; std::string raceProblem(int i) const; void checkRaces() const;
    int freeId(const Object &o) const; int crowd(const Object &o) const;
    Object *find(int n);
    Bytes build() const;
    std::string saveProject() const; void applyProject(const std::string &json);
};
struct Cell { int zone, cell; bool home; };
std::vector<Cell> cellsOf(const Object &o);
bool inMap(float x, float y);
void checksum(const Bytes &rom, u32 &a, u32 &b);
u32 crc32b(const u8 *p, size_t n, u32 c = 0);
Bytes makeBps(const Bytes &src, const Bytes &dst);
Bytes unzipRom(const Bytes &file);               // takes a ROM out of a .zip; other files pass through
