#include "gfx.h"
#include <GLES3/gl3.h>
#include <cstring>
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "gfx_common.inc"
void *(*glProc)(const char *) = nullptr;
namespace gfx {
struct M { const std::vector<Vertex> *v; const std::vector<uint32_t> *i; GLuint b[2], a; }; static std::vector<M> ms; static int bound = -1; static GLuint prog; static GLint uM, uR, uF;
static GLuint sh(GLenum t, const char *s) { GLuint h = glCreateShader(t); glShaderSource(h, 1, &s, nullptr); glCompileShader(h); return h; }
void init() {
    ms.clear(); bound = -1; prog = glCreateProgram();
    glAttachShader(prog, sh(GL_VERTEX_SHADER, "#version 300 es\nlayout(location=0) in vec3 p;layout(location=1) in vec2 t;layout(location=2) in vec4 c;uniform mat4 m;out vec2 vt;out vec4 vc;void main(){vt=t;vc=c;gl_Position=m*vec4(p,1.);}"));
    glAttachShader(prog, sh(GL_FRAGMENT_SHADER, "#version 300 es\nprecision highp float;in vec2 vt;in vec4 vc;uniform sampler2D s;uniform float r;uniform vec4 f;out vec4 o;void main(){if(f.a>0.){o=f;return;}vec4 q=texture(s,vt)*vc;if(q.a<r)discard;o=vec4(q.rgb,1.);}"));
    glLinkProgram(prog); uM = glGetUniformLocation(prog, "m"); uR = glGetUniformLocation(prog, "r"); uF = glGetUniformLocation(prog, "f");
}
void uiInit() { ImGui_ImplOpenGL3_Init("#version 300 es"); } void uiShutdown() { if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplOpenGL3_Shutdown(); } void uiFrame() { ImGui_ImplOpenGL3_NewFrame(); } void uiDraw() { ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); }
unsigned texture(int w, int h, const uint8_t *px, bool mips) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    levels(w, h, px, mips, [](int l, int W, int H, const uint8_t *p) { glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, p); });
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mips ? GL_LINEAR : GL_NEAREST); return t;
}
void freeTexture(unsigned t) { glDeleteTextures(1, &t); }
int mesh(const std::vector<Vertex> *v, const std::vector<uint32_t> *i) {
    M m = {v, i, {0, 0}, 0}; glGenVertexArrays(1, &m.a); glBindVertexArray(m.a); glGenBuffers(2, m.b);
    glBindBuffer(GL_ARRAY_BUFFER, m.b[0]); glBufferData(GL_ARRAY_BUFFER, v->size() * sizeof(Vertex), v->data(), GL_DYNAMIC_DRAW); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.b[1]); glBufferData(GL_ELEMENT_ARRAY_BUFFER, i->size() * 4, i->data(), GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(Vertex), (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(Vertex), (void *)12); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(Vertex), (void *)20); for (int k = 0; k < 3; k++) glEnableVertexAttribArray(k);
    glBindVertexArray(0); ms.push_back(m); return int(ms.size()) - 1;
}
void freeMeshes() { for (auto &m : ms) { glDeleteBuffers(2, m.b); glDeleteVertexArrays(1, &m.a); } ms.clear(); bound = -1; }
void updateVertices(int m, uint32_t f, uint32_t n) { if (!n) return; glBindBuffer(GL_ARRAY_BUFFER, ms[m].b[0]); glBufferSubData(GL_ARRAY_BUFFER, f * sizeof(Vertex), n * sizeof(Vertex), ms[m].v->data() + f); }
void updateIndices(int m) { glBindVertexArray(ms[m].a); glBufferData(GL_ELEMENT_ARRAY_BUFFER, ms[m].i->size() * 4, ms[m].i->data(), GL_DYNAMIC_DRAW); glBindVertexArray(0); }
void clear(float r, float g, float b) { glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClearColor(r, g, b, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }
void begin(int x, int y, int w, int h) { glViewport(x, y, w, h); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glUseProgram(prog); glActiveTexture(GL_TEXTURE0); bound = -1; }
void draw(int m, uint32_t f, uint32_t n, unsigned tex, const float mvp[16], float ref, const float *flat) {
    static const float none[4] = {0, 0, 0, 0}; if (bound != m) { bound = m; glBindVertexArray(ms[m].a); } glUniformMatrix4fv(uM, 1, 0, mvp); glUniform1f(uR, ref); glUniform4fv(uF, 1, flat ? flat : none); glBindTexture(GL_TEXTURE_2D, tex);
    if (flat) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2, -2); }
    glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_INT, (void *)(size_t(f) * 4)); if (flat) { glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL); }
}
void end() { glBindVertexArray(0); glDisable(GL_DEPTH_TEST); }
void readPixels(int w, int h, uint8_t *p) { glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p); }
}
