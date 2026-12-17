// Input bindings: keyboard, joystick (winmm) and game controller (XInput). Shared by the game and the launcher.
//
// The original game reads the keyboard by scan code (0x27c0a) and a joystick through the BIOS / game port (0x28304).
// This module adds what the original did not have: every action can be bound to another key, joystick button or game
// controller button, and the axes can be chosen and inverted. The bindings live in f22input.ini next to the program
// (written by the launcher's "Controls" window; without the file the defaults below apply, which match the
// original layout and the earlier fixed joystick / game controller layout).
//
// Key codes ("K"): scan code | 0x100 for an extended (E0) key, e.g. Up arrow = 0x148, Space = 0x39.
// A keyboard binding of an action that has an original key works as a remap: the bound key does what the original
// key did (so every command of the original keeps its exact behaviour); the original key then does nothing unless
// it is bound to something else. Keys that no action lists keep their original function.
#pragma once
#ifdef __ANDROID__
#include "../android/winshim.h"
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <string>

namespace inp {

enum Kind { HOLD, PRESS, REPEAT };   // HOLD: read while held; PRESS: once per press; REPEAT: repeats while held

enum Act {
  FIRE, BRAKE, PITCH_DOWN, PITCH_UP, ROLL_L, ROLL_R, RUD_L, RUD_R,
  WEAPON, WPN_AMRAAM, WPN_AIM9, WPN_GUN, WPN_JDAM,
  TGT_AIR, TGT_AIR_PREV, TGT_AIR_NEAR, TGT_GND_PREV, TGT_GND_NEXT, TGT_GND_NEAR,
  CM, GEAR, FLAPS, RADAR, AUTOPILOT, AUTOLEVEL, WP_HOME, WP_NEXT,
  THR_UP, THR_DOWN, THR_0, THR_60, THR_70, THR_80, THR_90, THR_100, THR_110,
  VIEW_TOGGLE, VIEW_F1, VIEW_F2, VIEW_F3, VIEW_F4, VIEW_F5, VIEW_F6, VIEW_F7, VIEW_F8,
  PAUSE, GOALS, INVERT, END_MISSION, EJECT,
  N_ACT
};

struct ActInfo {
  const char* key;     // name in f22input.ini
  const char* label;   // shown in the launcher
  Kind kind;
  int orig;            // the original key (K code), 0: none (the action is dispatched directly)
  int joy;             // default joystick button (1..32, 33..36 = POV up / right / down / left), 0: none
  int pad;             // default game controller button (PadBtn + 1), 0: none
};
extern const ActInfo ACT[N_ACT];

// game controller buttons (XInput); LT / RT count as buttons when pulled past 40 %
enum PadBtn { P_A, P_B, P_X, P_Y, P_LB, P_RB, P_BACK, P_START, P_LS, P_RS, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_LT, P_RT, N_PADBTN };
extern const char* const PAD_BTN_NAME[N_PADBTN];

// axes
enum AxisRole { AX_PITCH, AX_ROLL, AX_RUDDER, AX_THROTTLE, N_AX };
extern const char* const AX_ROLE_NAME[N_AX];
// joystick axes: 0 none, 1..6 = X Y Z R U V;  game controller axes: 0 none, 1..7 = LX LY RX RY LT RT RT-LT
constexpr int N_JOYAX = 7, N_PADAX = 8;
extern const char* const JOY_AX_NAME[N_JOYAX];
extern const char* const PAD_AX_NAME[N_PADAX];

struct Binding { int key = 0, joy = 0, pad = 0; };
struct AxisMap { int axis = 0; bool inv = false; };

struct Config {
  Binding b[N_ACT];
  AxisMap joyAx[N_AX], padAx[N_AX];
  int joyDead = 8, padDead = 24;          // dead zone in % (stick axes only)
  bool joyOn = true, padOn = true;
  int joyIgnoreXInput = 1;                // skip a winmm joystick that is really an XInput controller (it would act twice)
  void defaults();
  void load(const std::wstring& path);    // missing file / keys: defaults
  bool save(const std::wstring& path) const;
  // keyboard: what the physical key K does. Returns the original key to run (remap), 0 if the key does nothing,
  // or -1 with *act set when it triggers an action without an original key.
  int fromPhys(int K, int* act) const;
  int physOf(int origK) const;            // the physical key that now does what origK did (0: none)
};

std::wstring keyName(int K);              // "Space", "Up", "F1" ... (from the keyboard layout)
std::wstring joyName(int code);           // "Button 3", "POV up"
std::wstring padName(int code);           // "A", "LT" ...
int vkToK(int vk);                        // virtual key -> K code
int kToVk(int K);                         // K code -> virtual key (for GetAsyncKeyState)

// ---- devices ----
struct Joystick {
  bool present = false;
  int id = -1, nbtn = 0;
  std::wstring name;
  bool skippedXInput = false;             // a joystick was skipped because it is an XInput controller
  float ax[N_JOYAX] = {};                 // -1..1 (no dead zone), index = joystick axis number
  bool has[N_JOYAX] = {};
  DWORD btn = 0, prevBtn = 0;
  int pov = -1, prevPov = -1;             // 0 up, 1 right, 2 down, 3 left, -1 centred
  void init(bool skipXInput);
  void poll();
  bool down(int code) const;
  bool pressed(int code) const;
  int firstPressed() const;               // a newly pressed button / POV code, 0: none (for the launcher)
  float axis(const AxisMap& m, int deadPct) const;
 private:
  DWORD lo_[N_JOYAX] = {}, hi_[N_JOYAX] = {};
};

struct Gamepad {
  bool present = false;
  int idx = 0;
  float ax[N_PADAX] = {};                 // LX LY RX RY: -1..1 (up / right = +), LT RT: 0..1, RT-LT: -1..1
  int btn = 0, prev = 0;                  // bit = PadBtn
  void init();
  void poll();
#ifdef __ANDROID__
  bool available() const { return true; }
#else
  bool available() const { return getState_ != nullptr; }
#endif
  bool down(int code) const { return code > 0 && (btn >> (code - 1) & 1); }
  bool pressed(int code) const { return code > 0 && (btn >> (code - 1) & 1) && !(prev >> (code - 1) & 1); }
  int firstPressed() const;
  float axis(const AxisMap& m, int deadPct) const;
 private:
  typedef DWORD(WINAPI* GetStateFn)(DWORD, void*);
  GetStateFn getState_ = nullptr;
};

bool isXInputDevice(WORD vid, WORD pid, const std::wstring& name);

}  // namespace inp
