// Android port: touch controls. In the menus a touch is a mouse; in flight it is a virtual stick (pitch / roll), a throttle slider and
// buttons. The layout is shared with the drawing code in main.cpp (drawTouchUi).
#pragma once
#ifdef __ANDROID__
#include <android/input.h>

#include <vector>

struct TouchButton {
  float x = 0, y = 0, r = 0;      // centre and radius, in surface pixels
  const char* label = "";
  int act = -1;                   // inp::Act dispatched on a tap (-1: none)
  int special = 0;                // 1 view cycle, 2 end mission (long press), 3 weapon / pad hold bits, 4 eject (long press)
  int padBit = -1;                // held buttons: the game controller button bit it stands in for (inp::PadBtn)
  bool down = false;
  int pointer = -1;
  double since = 0;
};
struct TouchState {
  std::vector<TouchButton> btn;
  bool stickOn = false;
  float stickX0 = 0, stickY0 = 0, stickX = 0, stickY = 0, stickR = 1;   // floating stick: where the finger went down, where it is
  float stickHomeX = 0, stickHomeY = 0;                                   // the resting position drawn while idle
  float thrX = 0, thrY0 = 0, thrY1 = 0, thr = 0;                         // throttle slider: x, top, bottom, value 0..1
  bool thrOn = false;
  int mode = 0;                   // 0 menu (mouse), 1 flight, 2 video / other (a touch is a click)
};
extern TouchState gTouch;
bool touchMotion(AInputEvent* e);
void touchSetMode(int mode);
void touchLayout(int w, int h);
void androidScreenSize(int w, int h);
void touchDisc(float cx, float cy, float r, float ring, const float* fill, const float* ringCol, int vw, int vh);   // translucent disc + ring (GL)
#endif
