// Android port: touch controls (see touchui.h). Menus: the first finger is the mouse. Flight: a floating stick on the left
// (pitch / roll = the virtual game controller's left stick), a throttle slider on the right edge, FIRE / BRAKE held buttons and tap buttons.
#ifdef __ANDROID__
#include "touchui.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>

#include "../src/gl.h"
#include "../src/input.h"
#include "android_main.h"

TouchState gTouch;
void androidAction(int act);               // main.cpp: bindAction (flight actions)
static int gSW = 0, gSH = 0;               // the real screen size in pixels (touch coordinates); the picture buffer may be smaller
static int gLW = 0, gLH = 0;
static int gStickId = -1, gThrId = -1;

void androidScreenSize(int w, int h) { gSW = w; gSH = h; }

static const int THR_ACT[7] = {inp::THR_0, inp::THR_60, inp::THR_70, inp::THR_80, inp::THR_90, inp::THR_100, inp::THR_110};
static int gThrLevel = -1;

void touchLayout(int w, int h) {
  if (w == gLW && h == gLH && !gTouch.btn.empty()) return;
  gLW = w; gLH = h;
  gTouch.btn.clear();
  auto B = [&](float fx, float fy, float fr, const char* label, int act, int special = 0, int padBit = -1) {
    TouchButton b; b.x = fx * w; b.y = fy * h; b.r = fr * h; b.label = label; b.act = act; b.special = special; b.padBit = padBit;
    gTouch.btn.push_back(b);
  };
  using namespace inp;
  const float s = 0.05f;                                      // the small buttons of the top row
  B(0.035f, 0.14f, s, "EJECT", -1, 4);
  const char* L[] = {"GEAR", "FLAPS", "BRAKE", "CM", "RADAR", "VIEW", "AP", "LEVEL"};
  for (int i = 0; i < 8; i++) {
    float fx = 0.115f + 0.092f * i;
    if (i == 2) B(fx, 0.14f, s, L[i], -1, 3, P_LT);
    else B(fx, 0.14f, s, L[i], i == 0 ? GEAR : i == 1 ? FLAPS : i == 3 ? CM : i == 4 ? RADAR : i == 5 ? VIEW_TOGGLE : i == 6 ? AUTOPILOT : AUTOLEVEL);
  }
  B(0.880f, 0.14f, s, "PAUSE", PAUSE);
  B(0.945f, 0.14f, s, "END", -1, 2);
  // the right-hand cluster
  B(0.855f, 0.74f, 0.115f, "FIRE", -1, 3, P_RT);
  B(0.755f, 0.88f, 0.065f, "WPN", WEAPON);
  B(0.755f, 0.68f, 0.065f, "AIR", TGT_AIR);
  B(0.665f, 0.84f, 0.055f, "GND", TGT_GND_NEXT);
  B(0.665f, 0.66f, 0.055f, "NEAR", TGT_AIR_NEAR);
  B(0.665f, 0.48f, 0.055f, "GOALS", GOALS);
  gTouch.stickR = 0.16f * h;
  gTouch.stickHomeX = 0.17f * w; gTouch.stickHomeY = 0.70f * h;
  gTouch.thrX = 0.955f * w; gTouch.thrY0 = 0.24f * h; gTouch.thrY1 = 0.86f * h;
}

void touchSetMode(int mode) {
  if (gTouch.mode == mode) return;
  gTouch.mode = mode;
  for (auto& b : gTouch.btn) { b.down = false; b.pointer = -1; }
  gTouch.stickOn = false; gTouch.thrOn = false; gStickId = gThrId = -1;
  gAI.touchAx[0] = gAI.touchAx[1] = 0; gAI.touchBtn = 0; gAI.touchActive = (mode == 1);
}

// a translucent dark disc with a bright ring: readable over sky, terrain and cockpit alike
void touchDisc(float cx, float cy, float r, float ring, const float* fill, const float* rc, int vw, int vh) {
  static GLuint prog = 0, vao = 0;
  if (!prog) {
    prog = makeProgram(R"(#version 330 core
      uniform vec4 uD; uniform vec2 uV; out vec2 vP;
      void main() {
        vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
        vP = q * (uD.z + 2.0);
        vec2 px = uD.xy + vP;
        gl_Position = vec4(px.x / uV.x * 2.0 - 1.0, 1.0 - px.y / uV.y * 2.0, 0.0, 1.0);
      })",
                       R"(#version 330 core
      in vec2 vP; uniform vec4 uD; uniform vec4 uFill, uRing; out vec4 o;
      void main() {
        float d = length(vP), r = uD.z, w = uD.w;
        float inside = clamp(r - d + 0.5, 0.0, 1.0);
        float ringA = clamp(1.0 - abs(d - (r - w * 0.5)) / (w * 0.5 + 0.5), 0.0, 1.0);
        vec4 c = mix(uFill, uRing, ringA);
        o = vec4(c.rgb, mix(uFill.a * inside, uRing.a, ringA) * clamp(r + 1.0 - d, 0.0, 1.0));
      })");
    glGenVertexArrays(1, &vao);
  }
  glUseProgram(prog);
  glUniform4f(glGetUniformLocation(prog, "uD"), cx, cy, r, ring);
  glUniform4f(glGetUniformLocation(prog, "uFill"), fill[0], fill[1], fill[2], fill[3]);
  glUniform4f(glGetUniformLocation(prog, "uRing"), rc[0], rc[1], rc[2], rc[3]);
  glUniform2f(glGetUniformLocation(prog, "uV"), float(vw), float(vh));
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glBindVertexArray(vao);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glBindVertexArray(0);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
}

static double nowSec() { return GetTickCount() / 1000.0; }

// menus / videos: window messages for the first finger (the coordinates go from screen pixels to the picture buffer)
static void mouse(UINT msg, float x, float y) {
  int w = androidWidth(), h = androidHeight();
  int bx = gSW > 0 ? int(x * w / gSW) : int(x), by = gSH > 0 ? int(y * h / gSH) : int(y);
  androidPost(msg, 0, LPARAM(uint16_t(bx)) | LPARAM(uint16_t(by)) << 16);
}

static void setThrottle(float y) {
  float f = 1.0f - std::clamp((y - gTouch.thrY0) / (gTouch.thrY1 - gTouch.thrY0), 0.0f, 1.0f);
  gTouch.thr = f;
  int lv = std::clamp(int(f * 6 + 0.5f), 0, 6);
  if (lv != gThrLevel) { gThrLevel = lv; androidAction(THR_ACT[lv]); }
}

static void flightDown(int id, float x, float y) {
  for (auto& b : gTouch.btn) {
    float dx = x - b.x, dy = y - b.y;
    if (dx * dx + dy * dy > b.r * b.r * 1.5f) continue;
    b.down = true; b.pointer = id; b.since = nowSec();
    if (b.special == 3 && b.padBit >= 0) gAI.touchBtn |= 1 << b.padBit;
    else if (b.act >= 0) androidAction(b.act);
    return;
  }
  float H = float(androidHeight());
  if (gThrId < 0 && x > gTouch.thrX - 0.08f * H && y > gTouch.thrY0 - 0.05f * H && y < gTouch.thrY1 + 0.05f * H) {
    gTouch.thrOn = true; gThrId = id;
    setThrottle(y);
    return;
  }
  if (gStickId < 0 && x < 0.5f * float(androidWidth())) {
    gTouch.stickOn = true; gStickId = id;
    gTouch.stickX0 = gTouch.stickX = x; gTouch.stickY0 = gTouch.stickY = y;
    gAI.touchAx[0] = gAI.touchAx[1] = 0;
  }
}

static void flightMove(int id, float x, float y) {
  if (id == gStickId) {
    gTouch.stickX = x; gTouch.stickY = y;
    float dx = (x - gTouch.stickX0) / gTouch.stickR, dy = (y - gTouch.stickY0) / gTouch.stickR;
    float l = std::sqrt(dx * dx + dy * dy);
    if (l > 1) { dx /= l; dy /= l; gTouch.stickX0 = x - dx * gTouch.stickR; gTouch.stickY0 = y - dy * gTouch.stickR; }   // the stick centre follows the finger
    gAI.touchAx[0] = dx; gAI.touchAx[1] = -dy;                                                                          // up = pull back = pitch up: +y is "up" on screen
  } else if (id == gThrId) {
    setThrottle(y);
  }
}

static void flightUp(int id) {
  if (id == gStickId) { gTouch.stickOn = false; gStickId = -1; gAI.touchAx[0] = gAI.touchAx[1] = 0; }
  if (id == gThrId) { gTouch.thrOn = false; gThrId = -1; }
  for (auto& b : gTouch.btn) {
    if (b.pointer != id) continue;
    b.down = false; b.pointer = -1;
    if (b.special == 3 && b.padBit >= 0) gAI.touchBtn &= ~(1 << b.padBit);
    if (nowSec() - b.since > 0.6) {                                  // long press: end the mission / eject (never by accident)
      if (b.special == 2) androidAction(inp::END_MISSION);
      if (b.special == 4) androidAction(inp::EJECT);
    }
  }
}

bool touchMotion(AInputEvent* e) {
  int act = AMotionEvent_getAction(e);
  int kind = act & AMOTION_EVENT_ACTION_MASK;
  int idx = (act & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
  if (gTouch.mode != 1) {                                            // menus, videos: the first finger is the mouse
    float x = AMotionEvent_getX(e, 0), y = AMotionEvent_getY(e, 0);
    if (kind == AMOTION_EVENT_ACTION_DOWN) { mouse(WM_MOUSEMOVE, x, y); mouse(WM_LBUTTONDOWN, x, y); }
    else if (kind == AMOTION_EVENT_ACTION_MOVE) mouse(WM_MOUSEMOVE, x, y);
    else if (kind == AMOTION_EVENT_ACTION_UP || kind == AMOTION_EVENT_ACTION_CANCEL) mouse(WM_LBUTTONUP, x, y);
    return true;
  }
  touchLayout(androidWidth(), androidHeight());
  float k = gSW > 0 ? float(androidWidth()) / float(gSW) : 1.0f;     // screen pixels -> picture buffer pixels
  auto X = [&](size_t i) { return AMotionEvent_getX(e, i) * k; };
  auto Y = [&](size_t i) { return AMotionEvent_getY(e, i) * k; };
  if (kind == AMOTION_EVENT_ACTION_DOWN || kind == AMOTION_EVENT_ACTION_POINTER_DOWN) {
    flightDown(AMotionEvent_getPointerId(e, idx), X(idx), Y(idx));
  } else if (kind == AMOTION_EVENT_ACTION_MOVE) {
    for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) flightMove(AMotionEvent_getPointerId(e, i), X(i), Y(i));
  } else if (kind == AMOTION_EVENT_ACTION_UP || kind == AMOTION_EVENT_ACTION_POINTER_UP) {
    flightUp(AMotionEvent_getPointerId(e, idx));
  } else if (kind == AMOTION_EVENT_ACTION_CANCEL) {
    for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) flightUp(AMotionEvent_getPointerId(e, i));
  }
  return true;
}
#endif
