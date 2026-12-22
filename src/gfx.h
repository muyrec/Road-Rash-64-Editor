// Thin drawing layer. gfx_gl1.cpp uses plain OpenGL 1.1 (any Windows PC); gfx_es.cpp uses OpenGL ES 3 (Android).
#pragma once
#include <cstdint>
#include <vector>
namespace gfx {
struct Vertex { float x, y, z, u, v; uint8_t c[4]; };
void init();                                                     // call again after the context is lost
void uiInit(); void uiShutdown(); void uiFrame(); void uiDraw();
unsigned texture(int w, int h, const uint8_t *rgba, bool mips);  // returns a GL texture name
void freeTexture(unsigned t);
int mesh(const std::vector<Vertex> *v, const std::vector<uint32_t> *i); // keeps the pointers
void freeMeshes();
void updateVertices(int m, uint32_t first, uint32_t count);
void updateIndices(int m);
void clear(float r, float g, float b);
void begin(int x, int y, int w, int h);                          // 3D viewport, y from the bottom
void draw(int m, uint32_t first, uint32_t count, unsigned tex, const float mvp[16], float alphaRef, const float *flat = nullptr); // flat: one RGBA colour, blended
void end();
void readPixels(int w, int h, uint8_t *rgba);                    // from the bottom-left corner
}
extern void *(*glProc)(const char *);
