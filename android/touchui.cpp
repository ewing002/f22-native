// Android port: touch controls (see touchui.h). Menus: the first finger is the mouse. Flight: a floating stick on the left
// (pitch / roll = the virtual game controller's left stick), a throttle slider on the right edge, FIRE / BRAKE held buttons and tap buttons.
// The menu button (top right) opens the in-game menu in every mode. Edit mode moves and resizes the controls; touch.ini keeps them.
#ifdef __ANDROID__
#include "touchui.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "../src/gl.h"
#include "../src/input.h"
#include "android_main.h"

TouchState gTouch;
void androidAction(int act);               // main.cpp: bindAction (flight actions)
static int gSW = 0, gSH = 0;               // the real screen size in pixels (touch coordinates); the picture buffer may be smaller
static int gLW = 0, gLH = 0;
static int gStickId = -1, gThrId = -1, gEditId = -1, gMenuId = -1;
static float gEditDX = 0, gEditDY = 0;
static std::string gTouchFile;
struct Place { float x, y, s; };           // the edit mode's choice: centre (fraction of the picture) and size factor
static std::map<std::string, Place> gPlace;

void androidScreenSize(int w, int h) { gSW = w; gSH = h; }

static const int THR_ACT[7] = {inp::THR_0, inp::THR_60, inp::THR_70, inp::THR_80, inp::THR_90, inp::THR_100, inp::THR_110};
static int gThrLevel = -1;

void touchLoad(const std::string& path) {
  gTouchFile = path;
  gPlace.clear();
  FILE* f = fopen(path.c_str(), "r");
  char name[40];
  Place p;
  while (f && fscanf(f, "%39s %f %f %f", name, &p.x, &p.y, &p.s) == 4)
    if (p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1 && p.s >= 0.4f && p.s <= 2.5f) gPlace[name] = p;
  if (f) fclose(f);
}
static void touchSave() {
  if (gTouchFile.empty() || gLW <= 0) return;
  gPlace.clear();
  float w = float(gLW), h = float(gLH);
  auto put = [&](const char* k, float x, float y, float s) { gPlace[k] = {std::clamp(x / w, 0.0f, 1.0f), std::clamp(y / h, 0.0f, 1.0f), s}; };
  for (auto& b : gTouch.btn) put(b.key, b.x, b.y, b.r / b.base);
  put("STICK", gTouch.stickHomeX, gTouch.stickHomeY, gTouch.stickR / (0.16f * h));
  put("THROTTLE", gTouch.thrX, (gTouch.thrY0 + gTouch.thrY1) / 2, gTouch.thrR / (0.045f * h));
  FILE* f = fopen((gTouchFile + ".part").c_str(), "w");
  if (!f) return;
  for (auto& [k, p] : gPlace) fprintf(f, "%s %.4f %.4f %.3f\n", k.c_str(), p.x, p.y, p.s);
  fclose(f);
  rename((gTouchFile + ".part").c_str(), gTouchFile.c_str());
}

void touchLayout(int w, int h) {
  if (w == gLW && h == gLH && !gTouch.btn.empty()) return;
  gLW = w; gLH = h;
  gTouch.btn.clear();
  auto B = [&](const char* key, float fx, float fy, float fr, const char* label, int act, int special = 0, int padBit = -1) {
    TouchButton b; b.key = key; b.x = fx * w; b.y = fy * h; b.r = b.base = fr * h; b.label = label; b.act = act; b.special = special; b.padBit = padBit;
    auto p = gPlace.find(key);
    if (p != gPlace.end()) { b.x = p->second.x * w; b.y = p->second.y * h; b.r *= p->second.s; }
    gTouch.btn.push_back(b);
  };
  using namespace inp;
  const float s = 0.05f;                                      // the small buttons of the top row
  B("EJECT", 0.035f, 0.14f, s, "Eject", -1, 4);
  B("GEAR", 0.115f, 0.14f, s, "Gear", GEAR);
  B("FLAPS", 0.207f, 0.14f, s, "Flaps", FLAPS);
  B("BRAKE", 0.299f, 0.14f, s, "Brake", -1, 3, P_LT);
  B("CM", 0.391f, 0.14f, s, "CM", CM);
  B("RADAR", 0.483f, 0.14f, s, "Radar", RADAR);
  B("VIEW", 0.575f, 0.14f, s, "View", VIEW_TOGGLE);
  B("AP", 0.667f, 0.14f, s, "AP", AUTOPILOT);
  B("LEVEL", 0.759f, 0.14f, s, "Level", AUTOLEVEL);
  B("PAUSE", 0.838f, 0.14f, s, "Pause", PAUSE);
  B("END", 0.905f, 0.14f, s, "End", -1, 2);
  // the right-hand cluster: placed from the right edge (in screen heights), so that it keeps its shape on every screen
  auto R = [&](float fx) { return 1.0f - (1.0f - fx) * 2.22f * h / w; };   // fx: where it is on a 20:9 screen
  B("FIRE", R(0.855f), 0.74f, 0.115f, "Fire", -1, 3, P_RT);
  B("WPN", R(0.755f), 0.88f, 0.065f, "Weapon", WEAPON);
  B("AIR", R(0.755f), 0.68f, 0.065f, "Air", TGT_AIR);
  B("GND", R(0.665f), 0.84f, 0.055f, "Ground", TGT_GND_NEXT);
  B("NEAR", R(0.665f), 0.66f, 0.055f, "Nearest", TGT_AIR_NEAR);
  B("GOALS", R(0.665f), 0.48f, 0.055f, "Goals", GOALS);
  float ss = 1, ts = 1;
  gTouch.stickHomeX = 0.17f * w; gTouch.stickHomeY = 0.70f * h;
  if (auto p = gPlace.find("STICK"); p != gPlace.end()) { gTouch.stickHomeX = p->second.x * w; gTouch.stickHomeY = p->second.y * h; ss = p->second.s; }
  gTouch.stickR = 0.16f * h * ss;
  float tx = w - 0.1f * h, ty = 0.55f * h;
  if (auto p = gPlace.find("THROTTLE"); p != gPlace.end()) { tx = p->second.x * w; ty = p->second.y * h; ts = p->second.s; }
  gTouch.thrR = 0.045f * h * ts;
  gTouch.thrX = tx; gTouch.thrY0 = ty - 0.31f * h * ts; gTouch.thrY1 = ty + 0.31f * h * ts;
  gTouch.menuR = 0.042f * h; gTouch.menuX = w - gTouch.menuR * 1.5f; gTouch.menuY = 0.14f * h;
}

void touchSetMode(int mode) {
  if (gTouch.mode == mode) return;
  gTouch.mode = mode;
  for (auto& b : gTouch.btn) { b.down = false; b.pointer = -1; }
  gTouch.stickOn = false; gTouch.thrOn = false; gStickId = gThrId = -1;
  gTouch.enabled = gTouch.show != 0;
  gAI.touchAx[0] = gAI.touchAx[1] = 0; gAI.touchBtn = 0; gAI.touchActive = (mode == 1 && gTouch.enabled);
}

bool touchVisible() {
  if (gTouch.edit) return true;
  if (gTouch.show == 0) return false;
  if (gTouch.show == 2) return true;
  return !(gAI.padConnected && gAI.lastPad > gAI.lastTouch);      // automatic: hidden while the controller is in use
}

void touchEdit(bool on, bool quit) {
  gTouch.edit = on;
  gTouch.editQuit = quit;
  gTouch.sel = -1;
  gEditId = -1;
  if (!on) touchSave();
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
  if (gThrId < 0 && std::fabs(x - gTouch.thrX) < gTouch.thrR * 1.8f && y > gTouch.thrY0 - gTouch.thrR && y < gTouch.thrY1 + gTouch.thrR) {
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
    gAI.touchAx[0] = dx; gAI.touchAx[1] = gTouch.invert ? dy : -dy;                                                     // up = stick forward = nose down, as on a controller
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

// ---- edit mode: the touched control follows the finger; - / + its size; Default; Done
static bool inRect(const float* r, float x, float y) { return x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3]; }
static void resize(float k) {
  float h = float(gLH);
  if (gTouch.sel >= 0) { auto& b = gTouch.btn[size_t(gTouch.sel)]; b.r = std::clamp(b.r * k, 0.025f * h, 0.25f * h); }
  if (gTouch.sel == -2) gTouch.stickR = std::clamp(gTouch.stickR * k, 0.07f * h, 0.35f * h);
  if (gTouch.sel == -3) {
    float c = (gTouch.thrY0 + gTouch.thrY1) / 2, half = std::clamp((gTouch.thrY1 - gTouch.thrY0) / 2 * k, 0.12f * h, 0.45f * h);
    gTouch.thrR = std::clamp(gTouch.thrR * k, 0.02f * h, 0.1f * h);
    gTouch.thrY0 = c - half; gTouch.thrY1 = c + half;
  }
}
static void editDown(int id, float x, float y) {
  for (int i = 0; i < 4; i++) {
    if (!inRect(gTouch.editBtn[i], x, y)) continue;
    if (i == 0) resize(1 / 1.12f);
    if (i == 1) resize(1.12f);
    if (i == 2) { gPlace.clear(); gLW = 0; touchLayout(androidWidth(), androidHeight()); gTouch.sel = -1; }
    if (i == 3) { bool quit = gTouch.editQuit; touchEdit(false); if (quit) androidFinish(); }   // started from the launcher: back to it
    return;
  }
  float best = 1e9f;
  int sel = -1;
  auto test = [&](float cx, float cy, float r, int k) { float d = std::hypot(x - cx, y - cy) - r; if (d < best && d < 0.04f * gLH) { best = d; sel = k; } };
  for (size_t i = 0; i < gTouch.btn.size(); i++) test(gTouch.btn[i].x, gTouch.btn[i].y, gTouch.btn[i].r, int(i));
  test(gTouch.stickHomeX, gTouch.stickHomeY, gTouch.stickR, -2);
  if (std::fabs(x - gTouch.thrX) < gTouch.thrR * 1.6f && y > gTouch.thrY0 - gTouch.thrR && y < gTouch.thrY1 + gTouch.thrR) { sel = -3; best = 0; }
  if (sel == -1) return;
  gTouch.sel = sel; gEditId = id;
  float cx = sel >= 0 ? gTouch.btn[size_t(sel)].x : sel == -2 ? gTouch.stickHomeX : gTouch.thrX;
  float cy = sel >= 0 ? gTouch.btn[size_t(sel)].y : sel == -2 ? gTouch.stickHomeY : (gTouch.thrY0 + gTouch.thrY1) / 2;
  gEditDX = cx - x; gEditDY = cy - y;
}
static void editMove(int id, float x, float y) {
  if (id != gEditId) return;
  float cx = std::clamp(x + gEditDX, 0.0f, float(gLW)), cy = std::clamp(y + gEditDY, 0.0f, float(gLH));
  if (gTouch.sel >= 0) { gTouch.btn[size_t(gTouch.sel)].x = cx; gTouch.btn[size_t(gTouch.sel)].y = cy; }
  if (gTouch.sel == -2) { gTouch.stickHomeX = cx; gTouch.stickHomeY = cy; }
  if (gTouch.sel == -3) { float half = (gTouch.thrY1 - gTouch.thrY0) / 2; gTouch.thrX = cx; gTouch.thrY0 = cy - half; gTouch.thrY1 = cy + half; }
}

bool touchMotion(AInputEvent* e) {
  int act = AMotionEvent_getAction(e);
  int kind = act & AMOTION_EVENT_ACTION_MASK;
  int idx = (act & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
  touchLayout(androidWidth(), androidHeight());
  float k = gSW > 0 ? float(androidWidth()) / float(gSW) : 1.0f;     // screen pixels -> picture buffer pixels
  auto X = [&](size_t i) { return AMotionEvent_getX(e, i) * k; };
  auto Y = [&](size_t i) { return AMotionEvent_getY(e, i) * k; };
  int id = AMotionEvent_getPointerId(e, idx);
  bool down = kind == AMOTION_EVENT_ACTION_DOWN || kind == AMOTION_EVENT_ACTION_POINTER_DOWN;
  bool up = kind == AMOTION_EVENT_ACTION_UP || kind == AMOTION_EVENT_ACTION_POINTER_UP || kind == AMOTION_EVENT_ACTION_CANCEL;
  if (gTouch.edit) {
    if (down) editDown(id, X(idx), Y(idx));
    else if (kind == AMOTION_EVENT_ACTION_MOVE) for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) editMove(AMotionEvent_getPointerId(e, i), X(i), Y(i));
    else if (up && id == gEditId) gEditId = -1;
    return true;
  }
  // the menu button, in every mode
  if (down && gMenuId < 0 && std::hypot(X(idx) - gTouch.menuX, Y(idx) - gTouch.menuY) < gTouch.menuR * 1.4f) { gMenuId = id; gTouch.menuDown = true; return true; }
  if (id == gMenuId) {
    if (up) { gMenuId = -1; gTouch.menuDown = false; if (kind != AMOTION_EVENT_ACTION_CANCEL) androidOpenMenu(); }
    return true;
  }
  if (gTouch.mode != 1) {                                            // menus, videos: the first finger is the mouse
    float x = AMotionEvent_getX(e, 0), y = AMotionEvent_getY(e, 0);
    if (kind == AMOTION_EVENT_ACTION_DOWN) { mouse(WM_MOUSEMOVE, x, y); mouse(WM_LBUTTONDOWN, x, y); }
    else if (kind == AMOTION_EVENT_ACTION_MOVE) mouse(WM_MOUSEMOVE, x, y);
    else if (kind == AMOTION_EVENT_ACTION_UP || kind == AMOTION_EVENT_ACTION_CANCEL) mouse(WM_LBUTTONUP, x, y);
    return true;
  }
  if (!gTouch.enabled) return true;
  if (down) flightDown(id, X(idx), Y(idx));
  else if (kind == AMOTION_EVENT_ACTION_MOVE) for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) flightMove(AMotionEvent_getPointerId(e, i), X(i), Y(i));
  else if (kind == AMOTION_EVENT_ACTION_CANCEL) for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) flightUp(AMotionEvent_getPointerId(e, i));
  else if (up) flightUp(id);
  return true;
}
#endif
