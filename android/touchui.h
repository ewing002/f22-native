// Android port: touch controls. In the menus a touch is a mouse; in flight it is a virtual stick (pitch / roll), a throttle slider and
// buttons. The small menu button at the top right opens the in-game menu (PlayMenu.java) everywhere. The buttons can be moved and
// resized (edit mode: from the launcher or the menu), the places are kept in touch.ini. The layout is shared with the drawing code in
// main.cpp (drawTouchUi).
#pragma once
#ifdef __ANDROID__
#include <android/input.h>

#include <string>
#include <vector>

struct TouchButton {
  float x = 0, y = 0, r = 0;      // centre and radius, in picture buffer pixels
  float base = 0;                 // the radius it has by default (touch.ini keeps the size as a factor of it)
  const char* label = "";         // English, translated when drawn (lang\game)
  const char* key = "";           // its name in touch.ini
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
  float thrX = 0, thrY0 = 0, thrY1 = 0, thr = 0, thrR = 1;               // throttle slider: x, top, bottom, value 0..1, size of a step
  bool thrOn = false;
  bool enabled = true, invert = false;                                   // flight controls in use / stick up = climb
  int show = 1;                   // launcher: 0 off (only the menu button), 1 automatic (hidden while a controller is used), 2 always
  float alpha = 1;                // launcher: visibility of the buttons
  float menuX = 0, menuY = 0, menuR = 1;                                 // the menu button (top right)
  bool menuDown = false;
  int mode = 0;                   // 0 menu (mouse), 1 flight, 2 video / other (a touch is a click)
  // edit mode: drag the buttons, - / + the size of the one touched last, Default, Done
  bool edit = false, editQuit = false;                                   // editQuit: started from the launcher, Done ends the game
  int sel = -1;                   // touched last: index into btn, or -2 stick, -3 throttle
  float editBtn[4][4] = {};       // - + Default Done: x, y, w, h
};
extern TouchState gTouch;
bool touchMotion(AInputEvent* e);
void touchSetMode(int mode);
void touchLayout(int w, int h);
bool touchVisible();                                                   // the flight buttons are shown now
void touchLoad(const std::string& path);                               // touch.ini: the places chosen in edit mode
void touchEdit(bool on, bool quit = false);
void androidScreenSize(int w, int h);
void touchDisc(float cx, float cy, float r, float ring, const float* fill, const float* ringCol, int vw, int vh);   // translucent disc + ring (GL)
#endif
