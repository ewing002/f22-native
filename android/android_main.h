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
};
extern AndroidInput gAI;
void androidPost(UINT msg, WPARAM wp, LPARAM lp);
int androidWidth();
int androidHeight();
float androidDensity();                  // screen density factor (1.0 = 160 dpi)
void androidFinish();
#endif
