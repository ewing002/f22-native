// See osd.h. The texts are rasterised by the system (GDI on Windows, android.graphics on Android: osd::raster), kept as
// textures (the last few dozen) and drawn with one small shader; rounded panels with the same shader.
#include "osd.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <list>

#include "../gl.h"

namespace osd {

bool fps = false;
float topRight = 0;

namespace {

struct Tex { std::string key; GLuint id = 0; int w = 0, h = 0; };
std::list<Tex> gCache;                                   // most recently used first
GLuint gProg = 0, gVao = 0;
GLint uRect = -1, uView = -1, uColor = -1, uMode = -1, uRound = -1;
std::string gMsg;
double gMsgUntil = 0;
double gFrames[64];                                      // the last frame times
int gNFrames = 0, gFrameAt = 0;
double gFpsShownAt = -1;
std::string gFpsText;

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void init() {
  if (gProg) return;
  gProg = makeProgram(R"(#version 330 core
    uniform vec4 uRect; uniform vec2 uView; out vec2 vT; out vec2 vP;
    void main() {
      vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1);
      vT = q; vP = q * uRect.zw;
      vec2 px = uRect.xy + q * uRect.zw;
      gl_Position = vec4(px.x / uView.x * 2.0 - 1.0, 1.0 - px.y / uView.y * 2.0, 0.0, 1.0);
    })",
                      R"(#version 330 core
    in vec2 vT; in vec2 vP; uniform sampler2D uTex; uniform vec4 uColor; uniform vec4 uRect; uniform int uMode; uniform float uRound;
    out vec4 o;
    void main() {
      float a;
      if (uMode == 1) a = texture(uTex, vT).r;
      else {                                              // rounded rectangle with a smooth edge
        vec2 h = uRect.zw * 0.5, d = abs(vP - h) - (h - vec2(uRound));
        float e = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - uRound;
        a = clamp(0.5 - e, 0.0, 1.0);
      }
      o = vec4(uColor.rgb, uColor.a * a);
    })");
  uRect = glGetUniformLocation(gProg, "uRect");
  uView = glGetUniformLocation(gProg, "uView");
  uColor = glGetUniformLocation(gProg, "uColor");
  uMode = glGetUniformLocation(gProg, "uMode");
  uRound = glGetUniformLocation(gProg, "uRound");
  glGenVertexArrays(1, &gVao);
}

int gVW = 1, gVH = 1;
void begin() {
  init();
  glUseProgram(gProg);
  glUniform2f(uView, float(gVW), float(gVH));
  glUniform1i(glGetUniformLocation(gProg, "uTex"), 0);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glBindVertexArray(gVao);
}

void color(uint32_t rgba) {
  glUniform4f(uColor, (rgba >> 24 & 255) / 255.0f, (rgba >> 16 & 255) / 255.0f, (rgba >> 8 & 255) / 255.0f, (rgba & 255) / 255.0f);
}

const Tex* get(const std::string& s, int px, bool bold) {
  char k[24];
  std::snprintf(k, sizeof k, "%d%c|", px, bold ? 'b' : 'n');
  std::string key = k + s;
  for (auto it = gCache.begin(); it != gCache.end(); ++it)
    if (it->key == key) { gCache.splice(gCache.begin(), gCache, it); return &gCache.front(); }
  std::vector<uint8_t> a;
  int w = 0, h = 0;
  if (!raster(s, px, bold, a, w, h) || w <= 0 || h <= 0) return nullptr;
  Tex t;
  t.key = key; t.w = w; t.h = h;
  glGenTextures(1, &t.id);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, t.id);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, a.data());
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gCache.push_front(t);
  while (gCache.size() > 48) { glDeleteTextures(1, &gCache.back().id); gCache.pop_back(); }
  return &gCache.front();
}

}  // namespace

void show(const std::string& t, float seconds) { gMsg = t; gMsgUntil = now() + seconds; }

void frameTime(double s) {
  gFrames[gFrameAt] = s;
  gFrameAt = (gFrameAt + 1) % 64;
  if (gNFrames < 64) gNFrames++;
}

void panel(float x, float y, float w, float h, uint32_t rgba) {
  begin();
  glUniform1i(uMode, 0);
  glUniform1f(uRound, std::min(h, w) * 0.3f);
  glUniform4f(uRect, x, y, w, h);
  color(rgba);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

float width(const std::string& s, float px, bool bold) {
  const Tex* t = get(s, int(px + 0.5f), bold);
  return t ? float(t->w) : 0;
}

void text(const std::string& s, float x, float y, float px, uint32_t rgba, int align, bool box, bool bold) {
  if (s.empty()) return;
  const Tex* t = get(s, int(px + 0.5f), bold);
  if (!t) return;
  float w = float(t->w), h = float(t->h);
  if (align == 1) x -= w / 2;
  if (align == 2) x -= w;
  if (box) panel(x - h * 0.45f, y - h * 0.12f, w + h * 0.9f, h * 1.24f, 0x0B0D16B8);
  begin();
  glUniform1i(uMode, 1);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, t->id);
  glUniform4f(uRect, std::round(x), std::round(y), w, h);
  color(rgba);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void draw(int w, int h) {
  if (w <= 0 || h <= 0) return;
  gVW = w; gVH = h;
  glViewport(0, 0, w, h);
  float px = std::max(13.0f, h / 40.0f);
  double t = now();
  if (fps && gNFrames) {
    if (t - gFpsShownAt > 0.5) {
      double sum = 0;
      for (int i = 0; i < gNFrames; i++) sum += gFrames[i];
      char b[32];
      std::snprintf(b, sizeof b, "%.0f FPS", sum > 0 ? gNFrames / sum : 0.0);
      gFpsText = b;
      gFpsShownAt = t;
    }
    text(gFpsText, w - px * 0.9f - topRight, px * 0.6f, px, 0xF0F2F8FF, 2, true);
  }
  if (t < gMsgUntil && !gMsg.empty()) {
    float a = float(std::min(1.0, (gMsgUntil - t) / 0.4));
    text(gMsg, w / 2.0f, h - px * 3.2f, px * 1.15f, 0xF0F2F800 | uint32_t(255 * a), 1, true);
  }
  glUseProgram(0);
  glBindVertexArray(0);
  glDisable(GL_BLEND);
}

void size(int w, int h) { if (w > 0 && h > 0) { gVW = w; gVH = h; } }

void forget() {
  for (auto& t : gCache) glDeleteTextures(1, &t.id);
  gCache.clear();
  gProg = 0; gVao = 0;
}

#ifndef __ANDROID__
// Windows: GDI draws the text white on black into a 32-bit bitmap (grey anti-aliasing, no ClearType: the result is
// used as coverage); Segoe UI, as in the launcher.
bool raster(const std::string& s, int px, bool bold, std::vector<uint8_t>& out, int& w, int& h) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  if (n <= 1) return false;
  std::wstring ws(size_t(n), 0);
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &ws[0], n);
  ws.resize(size_t(n - 1));
  HDC dc = CreateCompatibleDC(nullptr);
  HFONT f = CreateFontW(-px, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
  HGDIOBJ of = SelectObject(dc, f);
  SIZE z;
  GetTextExtentPoint32W(dc, ws.c_str(), int(ws.size()), &z);
  w = z.cx + 2; h = z.cy;
  BITMAPINFO bi = {};
  bi.bmiHeader.biSize = sizeof bi.bmiHeader;
  bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
  void* bits = nullptr;
  HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  bool ok = b && bits;
  if (ok) {
    HGDIOBJ ob = SelectObject(dc, b);
    std::fill_n(static_cast<uint32_t*>(bits), size_t(w) * h, 0u);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    TextOutW(dc, 1, 0, ws.c_str(), int(ws.size()));
    GdiFlush();
    out.resize(size_t(w) * h);
    const uint32_t* p = static_cast<const uint32_t*>(bits);
    for (size_t i = 0; i < out.size(); i++) out[i] = uint8_t(p[i] >> 8 & 255);
    SelectObject(dc, ob);
  }
  if (b) DeleteObject(b);
  SelectObject(dc, of);
  DeleteObject(f);
  DeleteDC(dc);
  return ok;
}
#endif

}  // namespace osd
