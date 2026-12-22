// coretest rom.z64 project.json out.z64 out.bps out.json : applies a project and writes the results
#include "../src/core.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <iostream>
static Bytes rd(const char *p) { std::ifstream f(p, std::ios::binary); return Bytes(std::istreambuf_iterator<char>(f), {}); }
template <class T> static void wr(const char *p, const T &b) { std::ofstream(p, std::ios::binary).write((const char *)b.data(), b.size()); }
int main(int c, char **v) try {
    Rom R; Bytes src = rd(v[1]); R.load(src);
    printf("clean %d verts %zu tris %zu ctri %zu tex %zu objs %zu segs %zu\n", R.clean, R.map.addr.size(), R.map.tex.size(), R.clist.size(), R.textures.size(), R.objects.size(), R.segs.size());
    printf("untouched identical %d\n", R.build() == src); int bad = 0; for (auto &t : R.textures) for (int f = 0; f < t.frames; f++) { Bytes a = R.decode(t, f), e = R.encode(t, a), sv = R.rom; std::copy(e.begin(), e.end(), R.rom.begin() + t.addr + 64 + f * t.stride); Bytes b = R.decode(t, f); int m = 0; for (size_t i = 0; i < a.size(); i += 4) if (a[i + 3]) for (int k = 0; k < 3; k++) m = std::max(m, abs(a[i + k] - b[i + k])); bad += m > 10; std::copy(sv.begin() + t.addr, sv.begin() + t.addr + 64 + t.frames * t.stride, R.rom.begin() + t.addr); if (t.w & (t.w - 1) || t.h & (t.h - 1)) printf("npot %s\n", t.name.c_str()); if (t.id > 1600) break; }
    printf("texture round trips worse than 10/255: %d\n", bad);
    { int odd = 0; for (int i = 0; i < NUM_RACES; i++) odd += R.raceOdd[i]; R.checkRaces(); printf("races locked %d\n", odd); }
    if (c > 6) { Bytes t = rd(v[6]); std::copy(t.begin() + at::races, t.begin() + at::races + 76, R.rom.begin() + at::races); printf("race 1: %s\n", R.raceProblem(0).empty() ? "allowed" : "refused"); return 0; }
    if (c > 5) { Bytes p = rd(v[2]); R.applyProject(std::string(p.begin(), p.end())); Bytes o = R.build(); wr(v[3], o); wr(v[4], makeBps(R.orig, o)); wr(v[5], R.saveProject()); printf("%s %zu route %zu\n", R.raceName(0).c_str(), R.objects.size(), R.route(0).size()); }
} catch (std::exception &e) { printf("error: %s\n", e.what()); return 1; }
