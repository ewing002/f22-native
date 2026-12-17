// Android port: NativeActivity entry, EGL (OpenGL ES 3.0), input events (touch, game controller, keyboard), lifecycle.
#ifdef __ANDROID__
#include <android/input.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "android_main.h"
#include "touchui.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "F22", __VA_ARGS__)

extern int gameMain();                 // main.cpp: the former WinMain
void androidSetFilesDir(const std::string& d);
extern int __argc;
extern char** __argv;

static android_app* gApp = nullptr;
static EGLDisplay gDpy = EGL_NO_DISPLAY;
static EGLSurface gSurf = EGL_NO_SURFACE;
static EGLContext gCtx = EGL_NO_CONTEXT;
static EGLConfig gCfg = nullptr;
static bool gHasWindow = false, gFocus = false, gQuit = false;
static int gWidth = 0, gHeight = 0;
static float gDensity = 2.0f;

int androidWidth() { return gWidth; }
int androidHeight() { return gHeight; }
float androidDensity() { return gDensity; }
void androidFinish() { if (gApp && gApp->activity) ANativeActivity_finish(gApp->activity); }

static bool createContext() {
  gDpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  eglInitialize(gDpy, nullptr, nullptr);
  const EGLint cfg[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                        EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE};
  EGLint n = 0;
  if (!eglChooseConfig(gDpy, cfg, &gCfg, 1, &n) || n < 1) {
    const EGLint cfg2[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                           EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE};
    if (!eglChooseConfig(gDpy, cfg2, &gCfg, 1, &n) || n < 1) return false;
  }
  const EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  gCtx = eglCreateContext(gDpy, gCfg, EGL_NO_CONTEXT, ca);
  return gCtx != EGL_NO_CONTEXT;
}

static void createSurface() {
  if (!gApp->window) return;
  // the 3D view is rendered at most 1080 px high (battery / heat); the system scales it to the screen
  int w = ANativeWindow_getWidth(gApp->window), h = ANativeWindow_getHeight(gApp->window);
  androidScreenSize(w, h);
  if (h > 1080) { w = w * 1080 / h; h = 1080; }
  ANativeWindow_setBuffersGeometry(gApp->window, w, h, 0);
  gSurf = eglCreateWindowSurface(gDpy, gCfg, gApp->window, nullptr);
  if (gSurf == EGL_NO_SURFACE) { LOGI("eglCreateWindowSurface failed: 0x%x", eglGetError()); return; }
  eglMakeCurrent(gDpy, gSurf, gSurf, gCtx);
  eglSwapInterval(gDpy, 1);
  EGLint sw = 0, sh = 0;
  eglQuerySurface(gDpy, gSurf, EGL_WIDTH, &sw);
  eglQuerySurface(gDpy, gSurf, EGL_HEIGHT, &sh);
  gWidth = sw; gHeight = sh;
  AConfiguration* c = AConfiguration_new();
  AConfiguration_fromAssetManager(c, gApp->activity->assetManager);
  int d = AConfiguration_getDensity(c);
  AConfiguration_delete(c);
  gDensity = d > 0 ? d / 160.0f : 2.0f;
  androidPost(WM_SIZE, 0, LPARAM(uint16_t(gWidth)) | LPARAM(uint16_t(gHeight)) << 16);
}

static void destroySurface() {
  if (gDpy != EGL_NO_DISPLAY) eglMakeCurrent(gDpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  if (gSurf != EGL_NO_SURFACE) eglDestroySurface(gDpy, gSurf);
  gSurf = EGL_NO_SURFACE;
  gWidth = gHeight = 0;
  androidPost(WM_SIZE, 0, 0);
}

void SwapBuffers(HDC) {
  if (gSurf == EGL_NO_SURFACE) return;
  if (!eglSwapBuffers(gDpy, gSurf)) LOGI("eglSwapBuffers failed: 0x%x", eglGetError());
}

static void onCmd(android_app*, int32_t cmd) {
  switch (cmd) {
    case APP_CMD_INIT_WINDOW: gHasWindow = true; if (gCtx != EGL_NO_CONTEXT || createContext()) { createSurface(); } break;
    case APP_CMD_TERM_WINDOW: gHasWindow = false; destroySurface(); break;
    case APP_CMD_GAINED_FOCUS: gFocus = true; break;
    case APP_CMD_LOST_FOCUS: gFocus = false; for (bool& k : gAI.keys) k = false; break;
    case APP_CMD_DESTROY: gQuit = true; androidPost(WM_CLOSE, 0, 0); break;
    default: break;
  }
}

// Android key code -> Windows virtual key (hardware keyboard)
static int vkOf(int ak) {
  if (ak >= AKEYCODE_A && ak <= AKEYCODE_Z) return 'A' + (ak - AKEYCODE_A);
  if (ak >= AKEYCODE_0 && ak <= AKEYCODE_9) return '0' + (ak - AKEYCODE_0);
  if (ak >= AKEYCODE_F1 && ak <= AKEYCODE_F12) return VK_F1 + (ak - AKEYCODE_F1);
  switch (ak) {
    case AKEYCODE_SPACE: return VK_SPACE; case AKEYCODE_ENTER: return VK_RETURN; case AKEYCODE_TAB: return VK_TAB;
    case AKEYCODE_DEL: return VK_BACK; case AKEYCODE_ESCAPE: case AKEYCODE_BACK: return VK_ESCAPE;
    case AKEYCODE_DPAD_UP: return VK_UP; case AKEYCODE_DPAD_DOWN: return VK_DOWN; case AKEYCODE_DPAD_LEFT: return VK_LEFT;
    case AKEYCODE_DPAD_RIGHT: return VK_RIGHT; case AKEYCODE_MINUS: return VK_OEM_MINUS; case AKEYCODE_EQUALS: return VK_OEM_PLUS;
    case AKEYCODE_COMMA: return VK_OEM_COMMA; case AKEYCODE_PERIOD: return VK_OEM_PERIOD; case AKEYCODE_LEFT_BRACKET: return VK_OEM_4;
    case AKEYCODE_RIGHT_BRACKET: return VK_OEM_6; case AKEYCODE_SHIFT_LEFT: case AKEYCODE_SHIFT_RIGHT: return VK_SHIFT;
    case AKEYCODE_CTRL_LEFT: case AKEYCODE_CTRL_RIGHT: return VK_CONTROL; case AKEYCODE_ALT_LEFT: case AKEYCODE_ALT_RIGHT: return VK_MENU;
    case AKEYCODE_PAGE_UP: return VK_PRIOR; case AKEYCODE_PAGE_DOWN: return VK_NEXT; case AKEYCODE_MOVE_HOME: return VK_HOME;
    case AKEYCODE_MOVE_END: return VK_END; case AKEYCODE_FORWARD_DEL: return VK_DELETE;
  }
  return 0;
}
// scan code (the game reads keys by the original's scan codes) of a virtual key; bit 8 = extended
int androidScanOf(int vk) {
  static const char* ROW1 = "QWERTYUIOP", *ROW2 = "ASDFGHJKL", *ROW3 = "ZXCVBNM";
  if (vk >= 'A' && vk <= 'Z') {
    for (int i = 0; ROW1[i]; i++) if (ROW1[i] == vk) return 0x10 + i;
    for (int i = 0; ROW2[i]; i++) if (ROW2[i] == vk) return 0x1E + i;
    for (int i = 0; ROW3[i]; i++) if (ROW3[i] == vk) return 0x2C + i;
  }
  if (vk >= '1' && vk <= '9') return 0x02 + (vk - '1');
  if (vk == '0') return 0x0B;
  if (vk >= VK_F1 && vk <= VK_F10) return 0x3B + (vk - VK_F1);
  if (vk == VK_F11) return 0x57;
  if (vk == VK_F12) return 0x58;
  switch (vk) {
    case VK_ESCAPE: return 1; case VK_BACK: return 0x0E; case VK_TAB: return 0x0F; case VK_RETURN: return 0x1C; case VK_SPACE: return 0x39;
    case VK_OEM_MINUS: return 0x0C; case VK_OEM_PLUS: return 0x0D; case VK_OEM_4: return 0x1A; case VK_OEM_6: return 0x1B;
    case VK_OEM_COMMA: return 0x33; case VK_OEM_PERIOD: return 0x34;
    case VK_UP: return 0x148; case VK_DOWN: return 0x150; case VK_LEFT: return 0x14B; case VK_RIGHT: return 0x14D;
    case VK_HOME: return 0x147; case VK_END: return 0x14F; case VK_PRIOR: return 0x149; case VK_NEXT: return 0x151;
    case VK_INSERT: return 0x152; case VK_DELETE: return 0x153; case VK_SHIFT: return 0x2A; case VK_CONTROL: return 0x1D; case VK_MENU: return 0x38;
  }
  return 0;
}
void androidKeyDown(int vk, bool repeat) {
  int sc = androidScanOf(vk);
  LPARAM lp = 1 | (LPARAM(sc & 0xFF) << 16) | ((sc & 0x100) ? (LPARAM(1) << 24) : 0) | (repeat ? (LPARAM(1) << 30) : 0);
  androidPost(WM_KEYDOWN, WPARAM(vk), lp);
}

// game controller buttons (bit = inp::PadBtn: A B X Y LB RB BACK START LS RS UP DOWN LEFT RIGHT LT RT)
static int padBit(int ak) {
  switch (ak) {
    case AKEYCODE_BUTTON_A: return 0; case AKEYCODE_BUTTON_B: return 1; case AKEYCODE_BUTTON_X: return 2; case AKEYCODE_BUTTON_Y: return 3;
    case AKEYCODE_BUTTON_L1: return 4; case AKEYCODE_BUTTON_R1: return 5; case AKEYCODE_BUTTON_SELECT: return 6; case AKEYCODE_BUTTON_START: return 7;
    case AKEYCODE_BUTTON_THUMBL: return 8; case AKEYCODE_BUTTON_THUMBR: return 9;
    case AKEYCODE_DPAD_UP: return 10; case AKEYCODE_DPAD_DOWN: return 11; case AKEYCODE_DPAD_LEFT: return 12; case AKEYCODE_DPAD_RIGHT: return 13;
    case AKEYCODE_BUTTON_L2: return 14; case AKEYCODE_BUTTON_R2: return 15;
  }
  return -1;
}

static int32_t onInput(android_app*, AInputEvent* e) {
  int type = AInputEvent_getType(e);
  int src = AInputEvent_getSource(e);
  if (type == AINPUT_EVENT_TYPE_MOTION) {
    if ((src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK && (src & AINPUT_SOURCE_CLASS_JOYSTICK)) {
      std::lock_guard<std::mutex> g(gAI.mu);
      auto ax = [&](int a) { return AMotionEvent_getAxisValue(e, a, 0); };
      gAI.padConnected = true;
      gAI.padAx[0] = ax(AMOTION_EVENT_AXIS_X); gAI.padAx[1] = -ax(AMOTION_EVENT_AXIS_Y);
      gAI.padAx[2] = ax(AMOTION_EVENT_AXIS_Z); gAI.padAx[3] = -ax(AMOTION_EVENT_AXIS_RZ);
      float lt = std::max(ax(AMOTION_EVENT_AXIS_LTRIGGER), ax(AMOTION_EVENT_AXIS_BRAKE)), rt = std::max(ax(AMOTION_EVENT_AXIS_RTRIGGER), ax(AMOTION_EVENT_AXIS_GAS));
      gAI.padAx[4] = lt; gAI.padAx[5] = rt; gAI.padAx[6] = rt - lt;
      float hx = ax(AMOTION_EVENT_AXIS_HAT_X), hy = ax(AMOTION_EVENT_AXIS_HAT_Y);
      auto setb = [&](int bit, bool on) { if (on) gAI.padBtn |= 1 << bit; else gAI.padBtn &= ~(1 << bit); };
      setb(10, hy < -0.5f); setb(11, hy > 0.5f); setb(12, hx < -0.5f); setb(13, hx > 0.5f);
      setb(14, lt > 0.4f); setb(15, rt > 0.4f);
      return 1;
    }
    return touchMotion(e) ? 1 : 0;
  }
  if (type == AINPUT_EVENT_TYPE_KEY) {
    int ak = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
    bool down = act == AKEY_EVENT_ACTION_DOWN;
    bool padSrc = (src & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK;
    int pb = padBit(ak);
    if (padSrc && pb >= 0) {
      std::lock_guard<std::mutex> g(gAI.mu);
      gAI.padConnected = true;
      if (down) gAI.padBtn |= 1 << pb; else gAI.padBtn &= ~(1 << pb);
      return 1;
    }
    int vk = vkOf(ak);
    if (!vk) return 0;
    if (ak == AKEYCODE_BACK) { if (down && AKeyEvent_getRepeatCount(e) == 0) androidKeyDown(VK_ESCAPE, false); return 1; }
    gAI.keys[vk] = down;
    if (down) {
      androidKeyDown(vk, AKeyEvent_getRepeatCount(e) > 0);
      int ch = AKeyEvent_getMetaState(e);   // typed characters (campaign name): letters / digits / space
      (void)ch;
      if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || vk == VK_SPACE) androidPost(WM_CHAR, vk >= 'A' && vk <= 'Z' ? vk : vk, 0);
    }
    return 1;
  }
  return 0;
}

void androidPollEvents() {
  for (;;) {
    int ev;
    android_poll_source* src;
    int timeout = (gHasWindow && gFocus) ? 0 : 50;   // paused (no window / no focus): wait for events instead of spinning
    int id = ALooper_pollOnce(timeout, nullptr, &ev, reinterpret_cast<void**>(&src));
    if (id < 0) break;
    if (src) src->process(gApp, src);
    if (gApp->destroyRequested) { gQuit = true; androidPost(WM_CLOSE, 0, 0); return; }
    if (!(gHasWindow && gFocus)) continue;
  }
}

void android_main(android_app* app) {
  gApp = app;
  app->onAppCmd = onCmd;
  app->onInputEvent = onInput;
  std::string dir = app->activity->externalDataPath ? app->activity->externalDataPath : app->activity->internalDataPath;
  androidSetFilesDir(dir);
  LOGI("files dir: %s", dir.c_str());
  while (!gHasWindow && !app->destroyRequested) androidPollEvents();
  if (!app->destroyRequested) {
    static char arg0[] = "f22native";
    static char* argv[] = {arg0, nullptr};
    __argc = 1; __argv = argv;
    int rc = gameMain();
    LOGI("game ended: %d", rc);
  }
  destroySurface();
  if (gCtx != EGL_NO_CONTEXT) eglDestroyContext(gDpy, gCtx);
  if (gDpy != EGL_NO_DISPLAY) eglTerminate(gDpy);
  ANativeActivity_finish(app->activity);
  while (!app->destroyRequested) androidPollEvents();
}
#endif
