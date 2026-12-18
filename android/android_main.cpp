// Android port: NativeActivity entry, EGL (OpenGL ES 3.0), input events (touch, game controller, keyboard), lifecycle.
#ifdef __ANDROID__
#include <android/input.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <unistd.h>

#include <jni.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "android_main.h"
#include "touchui.h"
#include "../src/port/lang.h"
#include "../src/port/osd.h"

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

// ---------------------------------------------------------------- the launcher's settings (LauncherActivity.java): f22native.ini, key=value lines
static int gMaxHeight = 1080;              // 0: the screen's own resolution
static std::string gCfgPath, gLangDir;
static std::vector<std::pair<std::string, std::string>> gCfgLines;
static void readConfig(const std::string& path) {
  gCfgPath = path;
  gCfgLines.clear();
  FILE* f = fopen(path.c_str(), "r");
  if (!f) return;
  char line[1024];
  while (fgets(line, sizeof line, f)) {
    std::string l = line;
    while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
    size_t e = l.find('=');
    if (e == std::string::npos || !e) continue;
    gCfgLines.push_back({l.substr(0, e), l.substr(e + 1)});
  }
  fclose(f);
}
std::string androidCfgStr(const char* key) {
  for (auto& kv : gCfgLines) if (kv.first == key) return kv.second;
  return "";
}
int androidCfgInt(const char* key, int def) {
  std::string v = androidCfgStr(key);
  if (v.empty()) return def;
  char* e = nullptr;
  long n = strtol(v.c_str(), &e, 10);
  return e && e != v.c_str() ? int(n) : def;
}
void androidCfgSet(const char* key, int v) {
  std::string s = std::to_string(v);
  bool put = false;
  for (auto& kv : gCfgLines) if (kv.first == key) { kv.second = s; put = true; }
  if (!put) gCfgLines.push_back({key, s});
  std::string t = gCfgPath + ".part";
  FILE* f = fopen(t.c_str(), "w");
  if (!f) return;
  for (auto& kv : gCfgLines) fprintf(f, "%s=%s\n", kv.first.c_str(), kv.second.c_str());
  fclose(f);
  rename(t.c_str(), gCfgPath.c_str());
}
std::string androidLangDir() { return gLangDir; }

// ---------------------------------------------------------------- Java (F22Activity): the launcher's options, Roboto texts, the menu
static JNIEnv* env() {
  static JNIEnv* e = nullptr;
  if (!e && gApp) gApp->activity->vm->AttachCurrentThread(&e, nullptr);
  return e;
}
static jmethodID method(const char* name, const char* sig) {
  JNIEnv* e = env();
  if (!e) return nullptr;
  jclass c = e->GetObjectClass(gApp->activity->clazz);
  jmethodID m = e->GetMethodID(c, name, sig);
  e->DeleteLocalRef(c);
  if (e->ExceptionCheck()) { e->ExceptionClear(); return nullptr; }
  return m;
}
static std::vector<std::string> launcherArgs() {
  std::vector<std::string> r;
  JNIEnv* e = env();
  jmethodID m = method("args", "()[Ljava/lang/String;");
  if (!e || !m) return r;
  jobjectArray a = (jobjectArray)e->CallObjectMethod(gApp->activity->clazz, m);
  if (!a) return r;
  for (jsize i = 0; i < e->GetArrayLength(a); i++) {
    jstring s = (jstring)e->GetObjectArrayElement(a, i);
    const char* c = e->GetStringUTFChars(s, nullptr);
    r.push_back(c);
    e->ReleaseStringUTFChars(s, c);
    e->DeleteLocalRef(s);
  }
  e->DeleteLocalRef(a);
  return r;
}
void androidOpenMenu() {
  static jmethodID m = method("openMenu", "()V");
  if (m) env()->CallVoidMethod(gApp->activity->clazz, m);
}
// osd.h: the text's coverage, drawn by android.graphics in Roboto
bool osd::raster(const std::string& s, int px, bool bold, std::vector<uint8_t>& out, int& w, int& h) {
  static jmethodID m = method("renderText", "(Ljava/lang/String;IZ)[I");
  JNIEnv* e = env();
  if (!m || !e) return false;
  jstring js = e->NewStringUTF(s.c_str());
  jintArray a = (jintArray)e->CallObjectMethod(gApp->activity->clazz, m, js, jint(px), jboolean(bold));
  e->DeleteLocalRef(js);
  if (e->ExceptionCheck()) { e->ExceptionClear(); return false; }
  if (!a) return false;
  jsize n = e->GetArrayLength(a);
  jint* p = e->GetIntArrayElements(a, nullptr);
  bool ok = n >= 2 && p[0] > 0 && p[1] > 0 && n >= 2 + p[0] * p[1];
  if (ok) {
    w = p[0]; h = p[1];
    out.resize(size_t(w) * h);
    for (size_t i = 0; i < out.size(); i++) out[i] = uint8_t(uint32_t(p[2 + i]) >> 24);
  }
  e->ReleaseIntArrayElements(a, p, JNI_ABORT);
  e->DeleteLocalRef(a);
  return ok;
}
// the menu's changes (PlayMenu.java, UI thread) -> the game's thread (main.cpp androidSettings)
static std::mutex gSetMu;
static std::vector<std::pair<std::string, int>> gSettings;
extern "C" JNIEXPORT void JNICALL Java_io_github_ewing002_f22native_F22Activity_nativeSetting(JNIEnv* e, jclass, jstring k, jint v) {
  const char* c = e->GetStringUTFChars(k, nullptr);
  std::lock_guard<std::mutex> g(gSetMu);
  gSettings.push_back({c, int(v)});
  e->ReleaseStringUTFChars(k, c);
}
std::vector<std::pair<std::string, int>> androidSettings() {
  std::lock_guard<std::mutex> g(gSetMu);
  std::vector<std::pair<std::string, int>> r;
  r.swap(gSettings);
  return r;
}
void androidSwapInterval(int n) { if (gDpy != EGL_NO_DISPLAY) eglSwapInterval(gDpy, n); }
static double gStartDown = -1;                 // Start held: the menu (a short press is Start for the game)
static double nowS() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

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
  // the 3D view is rendered at most gMaxHeight (1080) px high (battery / heat); the system scales it to the screen
  int w = ANativeWindow_getWidth(gApp->window), h = ANativeWindow_getHeight(gApp->window);
  androidScreenSize(w, h);
  if (gMaxHeight > 0 && h > gMaxHeight) { w = w * gMaxHeight / h; h = gMaxHeight; }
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
      gAI.lastPad = nowS();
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
    gAI.lastTouch = nowS();
    return touchMotion(e) ? 1 : 0;
  }
  if (type == AINPUT_EVENT_TYPE_KEY) {
    int ak = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
    bool down = act == AKEY_EVENT_ACTION_DOWN;
    bool padSrc = (src & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK;
    int pb = padBit(ak);
    if (padSrc && (ak == AKEYCODE_BUTTON_MODE || ak == AKEYCODE_MENU)) { if (down) androidOpenMenu(); return 1; }
    if (padSrc && pb == 7) {                         // Start: held for half a second opens the menu, a short press is Start
      if (down && AKeyEvent_getRepeatCount(e) == 0) gStartDown = nowS();
      if (!down && gStartDown >= 0) { gStartDown = -1; std::lock_guard<std::mutex> g(gAI.mu); gAI.padPulse = 1 << 7; }
      gAI.lastPad = nowS();
      return 1;
    }
    if (padSrc && pb >= 0) {
      std::lock_guard<std::mutex> g(gAI.mu);
      gAI.padConnected = true;
      gAI.lastPad = nowS();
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
  if (gStartDown >= 0 && nowS() - gStartDown > 0.5) { gStartDown = -1; androidOpenMenu(); }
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
  readConfig(dir + "/f22native.ini");
  gLangDir = std::string(app->activity->internalDataPath ? app->activity->internalDataPath : dir.c_str()) + "/lang";   // portui Lang.install
  lang_set_system(androidCfgStr("syslang").c_str());
  gMaxHeight = androidCfgInt("height", 1080);
  gTouch.show = androidCfgInt("touchshow", 1);
  gTouch.alpha = std::clamp(androidCfgInt("touchalpha", 100), 20, 100) / 100.0f;
  gTouch.invert = androidCfgInt("touch_invert", 0) != 0;
  touchLoad(dir + "/touch.ini");
  while (!gHasWindow && !app->destroyRequested) androidPollEvents();
  if (!app->destroyRequested) {
    static std::vector<std::string> args;
    static std::vector<char*> argv;
    args = launcherArgs();
    args.insert(args.begin(), "f22native");
    for (auto& a : args) argv.push_back(&a[0]);
    argv.push_back(nullptr);
    __argc = int(args.size()); __argv = argv.data();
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
