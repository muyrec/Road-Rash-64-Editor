#ifdef _WIN32
#include <windows.h>
#endif
#include "gfx.h"
#include <GL/gl.h>
#include <cstddef>
#include <cstring>
#include "imgui.h"
#include "imgui_impl_opengl2.h"
#ifndef APIENTRY
#define APIENTRY
#endif
#include "gfx_common.inc"
void *(*glProc)(const char *) = nullptr;
typedef void(APIENTRY *GenB)(GLsizei, GLuint *); typedef void(APIENTRY *BindB)(GLenum, GLuint); typedef void(APIENTRY *DataB)(GLenum, ptrdiff_t, const void *, GLenum); typedef void(APIENTRY *SubB)(GLenum, ptrdiff_t, ptrdiff_t, const void *);
typedef void(APIENTRY *DelB)(GLsizei, const GLuint *); static DelB delB; static GenB genB; static BindB bindB; static DataB dataB; static SubB subB;
enum { VB = 0x8892, IB = 0x8893, STATIC = 0x88E4, DYNAMIC = 0x88E8 };
namespace gfx {
struct M { const std::vector<Vertex> *v; const std::vector<uint32_t> *i; GLuint b[2]; }; static std::vector<M> ms; static int bound = -1;
void init() {
    ms.clear(); bound = -1; auto get = [](const char *a, const char *b) { void *p = glProc ? glProc(a) : nullptr; return p ? p : glProc ? glProc(b) : nullptr; };
    genB = (GenB)get("glGenBuffers", "glGenBuffersARB"); bindB = (BindB)get("glBindBuffer", "glBindBufferARB"); dataB = (DataB)get("glBufferData", "glBufferDataARB"); subB = (SubB)get("glBufferSubData", "glBufferSubDataARB");
    delB = (DelB)get("glDeleteBuffers", "glDeleteBuffersARB");
    if (!delB || !genB || !bindB || !dataB || !subB) genB = nullptr;      // very old driver: draw from memory instead
}
void uiInit() { ImGui_ImplOpenGL2_Init(); } void uiShutdown() { if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplOpenGL2_Shutdown(); } void uiFrame() { ImGui_ImplOpenGL2_NewFrame(); } void uiDraw() { ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData()); }
unsigned texture(int w, int h, const uint8_t *px, bool mips) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    levels(w, h, px, mips, [](int l, int W, int H, const uint8_t *p) { glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, p); });
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mips ? GL_LINEAR : GL_NEAREST); return t;
}
void freeTexture(unsigned t) { glDeleteTextures(1, &t); }
int mesh(const std::vector<Vertex> *v, const std::vector<uint32_t> *i) {
    M m = {v, i, {0, 0}}; if (genB) { genB(2, m.b); bindB(VB, m.b[0]); dataB(VB, v->size() * sizeof(Vertex), v->data(), DYNAMIC); bindB(IB, m.b[1]); dataB(IB, i->size() * 4, i->data(), DYNAMIC); bindB(VB, 0); bindB(IB, 0); } ms.push_back(m); return int(ms.size()) - 1;
}
void freeMeshes() { if (genB) for (auto &m : ms) delB(2, m.b); ms.clear(); bound = -1; }
void updateVertices(int m, uint32_t f, uint32_t n) { if (genB && n) { bindB(VB, ms[m].b[0]); subB(VB, f * sizeof(Vertex), n * sizeof(Vertex), ms[m].v->data() + f); bindB(VB, 0); } }
void updateIndices(int m) { if (genB) { bindB(IB, ms[m].b[1]); dataB(IB, ms[m].i->size() * 4, ms[m].i->data(), DYNAMIC); bindB(IB, 0); } }
void clear(float r, float g, float b) { glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClearColor(r, g, b, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }
void begin(int x, int y, int w, int h) {
    glViewport(x, y, w, h); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDisable(GL_CULL_FACE); glDisable(GL_LIGHTING); glDisable(GL_BLEND); glEnable(GL_TEXTURE_2D); glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glMatrixMode(GL_PROJECTION); glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_TEXTURE_COORD_ARRAY); bound = -1;
}
void draw(int m, uint32_t f, uint32_t n, unsigned tex, const float mvp[16], float ref, const float *flat) {
    M &k = ms[m];
    if (bound != m) { bound = m; const char *p = nullptr; if (genB) { bindB(VB, k.b[0]); bindB(IB, k.b[1]); } else p = (const char *)k.v->data(); glVertexPointer(3, GL_FLOAT, sizeof(Vertex), p); glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), p + 12); glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), p + 20); }
    glLoadMatrixf(mvp); if (ref > 0) { glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, ref); } else glDisable(GL_ALPHA_TEST);
    if (flat) { glDisableClientState(GL_COLOR_ARRAY); glColor4fv(flat); glDisable(GL_TEXTURE_2D); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2, -2); } else { glEnableClientState(GL_COLOR_ARRAY); glBindTexture(GL_TEXTURE_2D, tex); }
    glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_INT, genB ? (const char *)nullptr + size_t(f) * 4 : (const char *)(k.i->data() + f));
    if (flat) { glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL); glEnable(GL_TEXTURE_2D); }
}
void end() { if (genB) { bindB(VB, 0); bindB(IB, 0); } glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY); glDisableClientState(GL_COLOR_ARRAY); glDisable(GL_ALPHA_TEST); glDisable(GL_DEPTH_TEST); glLoadIdentity(); glMatrixMode(GL_MODELVIEW); glColor4f(1, 1, 1, 1); }
void readPixels(int w, int h, uint8_t *p) { glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p); }
}
