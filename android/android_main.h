// Android port: shared state between the NativeActivity glue (android_main.cpp), the Win32 shim (winshim.cpp), the touch
// controls (touchui.cpp) and the input module.
#pragma once
#ifdef __ANDROID__
#include <android/native_window.h>
#include <atomic>
#include <deque>
#include <mutex>

#include "winshim.h"

struct AndroidInput {
  std::mutex mu;
  std::deque<MSG> queue;                 // pending window messages
  bool keys[256] = {};                   // virtual key state (hardware keys)
  // game controller (real) and touch pad, merged by inp::Gamepad::poll
  float padAx[8] = {};                   // LX LY RX RY LT RT RT-LT (see inp::PAD_AX_NAME)
  int padBtn = 0;                        // bit = inp::PadBtn
  bool padConnected = false;
  float touchAx[2] = {};                 // virtual stick: x right +, y up +
  int touchBtn = 0;                      // bit = inp::PadBtn
  bool touchActive = false;
  int padPulse = 0;                      // a button pressed and let go at once (Start's short press): set for one poll
  double lastPad = 0, lastTouch = 0;     // when the controller / the touch screen was used last (touch buttons: automatic)
};
extern AndroidInput gAI;
void androidPost(UINT msg, WPARAM wp, LPARAM lp);
int androidWidth();
int androidHeight();
float androidDensity();                  // screen density factor (1.0 = 160 dpi)
void androidFinish();
// the launcher's settings (f22native.ini) and the in-game menu (F22Activity.java, PlayMenu.java)
#include <string>
#include <utility>
#include <vector>
int androidCfgInt(const char* key, int def);
std::string androidCfgStr(const char* key);
void androidCfgSet(const char* key, int v);
std::string androidLangDir();
void androidOpenMenu();
std::vector<std::pair<std::string, int>> androidSettings();
void androidSwapInterval(int n);
#endif
