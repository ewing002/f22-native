// Input bindings: see input.h.
#include "input.h"

#ifdef __ANDROID__
#include "../android/android_main.h"
int androidScanOf(int vk);   // android_main.cpp: scan code (| 0x100 extended) of a virtual key
#else
#include <mmsystem.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <vector>

namespace inp {

// The original keys: 0x283e5 command table / 0x27b86 executors and the flight controls of 0x28667.
// Defaults of the joystick buttons (the original's fire / weapon / target / countermeasures / gear / flaps / brake
// order, 0x28304) and of the game controller (the earlier fixed layout of this program).
const ActInfo ACT[N_ACT] = {
    {"fire", "Fire (hold)", HOLD, 0x39, 1, P_RT + 1},
    {"brake", "Wheel brake (hold)", HOLD, 0x30, 7, P_LT + 1},
    {"pitch_down", "Nose down / stick forward (hold)", HOLD, 0x148, 0, 0},
    {"pitch_up", "Nose up / stick back (hold)", HOLD, 0x150, 0, 0},
    {"roll_left", "Roll left (hold)", HOLD, 0x14B, 0, 0},
    {"roll_right", "Roll right (hold)", HOLD, 0x14D, 0, 0},
    {"rudder_left", "Rudder left (hold)", HOLD, 0x153, 0, 0},
    {"rudder_right", "Rudder right (hold)", HOLD, 0x151, 0, 0},
    {"weapon", "Next weapon", PRESS, 0x11, 2, P_A + 1},
    {"weapon_amraam", "Select AMRAAM", PRESS, 0x02, 0, 0},
    {"weapon_sidewinder", "Select Sidewinder", PRESS, 0x03, 0, 0},
    {"weapon_cannon", "Select cannon", PRESS, 0x04, 0, 0},
    {"weapon_jdam", "Select JDAM", PRESS, 0x05, 0, 0},
    {"target_air", "Next air target", PRESS, 0x0F, 3, P_X + 1},
    {"target_air_prev", "Previous air target (Shift+Tab)", PRESS, 0, 0, P_LEFT + 1},
    {"target_air_nearest", "Nearest air target", PRESS, 0x28, 0, P_RS + 1},
    {"target_ground_prev", "Previous ground target", PRESS, 0x1A, 0, 0},
    {"target_ground_next", "Next ground target", PRESS, 0x1B, 0, 0},
    {"target_ground_nearest", "Nearest ground target / restart", PRESS, 0x1C, 0, 0},
    {"countermeasures", "Flares / chaff", PRESS, 0x2E, 4, P_B + 1},
    {"gear", "Landing gear", PRESS, 0x22, 5, P_LB + 1},
    {"flaps", "Flaps", PRESS, 0x21, 6, P_RB + 1},
    {"radar", "Radar on / off", PRESS, 0x13, 8, P_RIGHT + 1},
    {"autopilot", "Autopilot", PRESS, 0x1E, 0, 0},
    {"autolevel", "Autolevel", PRESS, 0x26, 0, P_LS + 1},
    {"waypoint_home", "Waypoint: home", PRESS, 0x23, 0, 0},
    {"waypoint_next", "Waypoint: next", PRESS, 0x31, 0, 0},
    {"throttle_up", "Throttle up one step (repeats)", REPEAT, 0, 0, P_UP + 1},
    {"throttle_down", "Throttle down one step (repeats)", REPEAT, 0, 0, P_DOWN + 1},
    {"throttle_0", "Throttle 0 %", PRESS, 0x06, 0, 0},
    {"throttle_60", "Throttle 60 %", PRESS, 0x07, 0, 0},
    {"throttle_70", "Throttle 70 %", PRESS, 0x08, 0, 0},
    {"throttle_80", "Throttle 80 %", PRESS, 0x09, 0, 0},
    {"throttle_90", "Throttle 90 %", PRESS, 0x0A, 0, 0},
    {"throttle_100", "Throttle 100 %", PRESS, 0x0B, 0, 0},
    {"throttle_110", "Throttle 110 % (afterburner)", PRESS, 0x0C, 0, 0},
    {"view_toggle", "Cockpit / external view", PRESS, 0, 9, P_Y + 1},
    {"view_f1", "View F1 (virtual cockpit)", PRESS, 0x3B, 0, 0},
    {"view_f2", "View F2 (cockpit)", PRESS, 0x3C, 0, 0},
    {"view_f3", "View F3", PRESS, 0x3D, 0, 0},
    {"view_f4", "View F4", PRESS, 0x3E, 0, 0},
    {"view_f5", "View F5", PRESS, 0x3F, 0, 0},
    {"view_f6", "View F6", PRESS, 0x40, 0, 0},
    {"view_f7", "View F7", PRESS, 0x41, 0, 0},
    {"view_f8", "View F8", PRESS, 0x42, 0, 0},
    {"pause", "Pause", PRESS, 0x19, 0, P_START + 1},
    {"goals", "Mission goals", PRESS, 0x32, 0, 0},
    {"invert", "Invert elevator", PRESS, 0x17, 0, 0},
    {"end_mission", "End mission (Esc)", PRESS, 0, 0, P_BACK + 1},
    {"eject", "Eject (Ctrl+J)", PRESS, 0, 0, 0},
};

const char* const PAD_BTN_NAME[N_PADBTN] = {"A", "B", "X", "Y", "LB", "RB", "BACK", "START", "LS", "RS",
                                            "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "LT", "RT"};
const char* const AX_ROLE_NAME[N_AX] = {"pitch", "roll", "rudder", "throttle"};
const char* const JOY_AX_NAME[N_JOYAX] = {"none", "X", "Y", "Z", "R", "U", "V"};
const char* const PAD_AX_NAME[N_PADAX] = {"none", "LX", "LY", "RX", "RY", "LT", "RT", "RT-LT"};

static std::wstring W(const char* s) { return std::wstring(s, s + std::strlen(s)); }

void Config::defaults() {
  for (int a = 0; a < N_ACT; a++) b[a] = {ACT[a].orig, ACT[a].joy, ACT[a].pad};
  joyAx[AX_PITCH] = {2, false};      // Y: back = +1 = pull, like the Down arrow
  joyAx[AX_ROLL] = {1, false};       // X
  joyAx[AX_RUDDER] = {4, false};     // R (4th axis, 0x614f4)
  joyAx[AX_THROTTLE] = {3, true};    // Z (3rd axis, 0x614f8): pushed forward = full thrust
  padAx[AX_PITCH] = {2, true};       // left stick up = nose down
  padAx[AX_ROLL] = {1, false};
  padAx[AX_RUDDER] = {3, false};     // right stick X
  padAx[AX_THROTTLE] = {0, false};   // d-pad up / down steps the throttle
  joyDead = 8; padDead = 24;
  joyOn = padOn = true;
  joyIgnoreXInput = 1;
}

static std::wstring get(const std::wstring& path, const wchar_t* sec, const std::wstring& key) {
#ifdef __ANDROID__
  // the launcher (LauncherActivity.java) writes the same file: [section] and key=value lines, read once
  static std::wstring was;
  static std::vector<std::pair<std::wstring, std::wstring>> kv;     // "section/key" -> value
  if (path != was) {
    was = path;
    kv.clear();
    std::string p(path.begin(), path.end());
    FILE* f = std::fopen(androidFixPath(p).c_str(), "r");
    char line[512];
    std::wstring cur;
    while (f && std::fgets(line, sizeof line, f)) {
      std::string l = line;
      while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
      if (l.empty() || l[0] == ';') continue;
      if (l[0] == '[') { cur = std::wstring(l.begin() + 1, l.end() - (l.back() == ']' ? 1 : 0)); continue; }
      size_t e = l.find('=');
      if (e != std::string::npos) kv.push_back({cur + L"/" + std::wstring(l.begin(), l.begin() + e), std::wstring(l.begin() + e + 1, l.end())});
    }
    if (f) std::fclose(f);
  }
  std::wstring k = std::wstring(sec) + L"/" + key;
  for (auto& x : kv) if (x.first == k) return x.second;
  return L"\x01";   // not there: the default
#else
  wchar_t buf[256];
  GetPrivateProfileStringW(sec, key.c_str(), L"\x01", buf, 256, path.c_str());
  return buf;
#endif
}
static bool has(const std::wstring& v) { return !(v.size() == 1 && v[0] == 1); }
static int num(const std::wstring& v, int def) {
  if (!has(v)) return def;
  if (v.empty() || v == L"none") return 0;
  wchar_t* e = nullptr;
  long n = std::wcstol(v.c_str(), &e, 0);
  return e && e != v.c_str() ? int(n) : def;
}
static int byName(const std::wstring& v, const char* const* names, int n, int def, int base) {
  if (!has(v)) return def;
  if (v.empty()) return 0;
  std::wstring u = v;
  for (auto& c : u) c = wchar_t(std::towupper(c));
  for (int i = 0; i < n; i++) {
    std::wstring s = W(names[i]);
    for (auto& c : s) c = wchar_t(std::towupper(c));
    if (u == s) return i + base;
  }
  return def;
}

void Config::load(const std::wstring& path) {
  defaults();
  for (int a = 0; a < N_ACT; a++) {
    std::wstring k = W(ACT[a].key);
    b[a].key = num(get(path, L"keyboard", k), b[a].key);
    b[a].joy = num(get(path, L"joystick", k), b[a].joy);
    b[a].pad = byName(get(path, L"gamepad", k), PAD_BTN_NAME, N_PADBTN, b[a].pad, 1);
  }
  for (int r = 0; r < N_AX; r++) {
    std::wstring k = L"axis_" + W(AX_ROLE_NAME[r]);
    joyAx[r].axis = byName(get(path, L"joystick", k), JOY_AX_NAME, N_JOYAX, joyAx[r].axis, 0);
    joyAx[r].inv = num(get(path, L"joystick", k + L"_invert"), joyAx[r].inv) != 0;
    padAx[r].axis = byName(get(path, L"gamepad", k), PAD_AX_NAME, N_PADAX, padAx[r].axis, 0);
    padAx[r].inv = num(get(path, L"gamepad", k + L"_invert"), padAx[r].inv) != 0;
  }
  joyDead = std::clamp(num(get(path, L"joystick", L"deadzone"), joyDead), 0, 50);
  padDead = std::clamp(num(get(path, L"gamepad", L"deadzone"), padDead), 0, 50);
  joyOn = num(get(path, L"joystick", L"enabled"), 1) != 0;
  padOn = num(get(path, L"gamepad", L"enabled"), 1) != 0;
  joyIgnoreXInput = num(get(path, L"joystick", L"ignore_xinput_controllers"), 1);
}

#ifdef __ANDROID__
bool Config::save(const std::wstring&) const { return false; }
#else
bool Config::save(const std::wstring& path) const {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  std::string s =
      "; F-22 Lightning II native rewrite - input bindings (the launcher's Controls window writes this file).\r\n"
      "; keyboard: scan code, +0x100 for extended keys (arrows, Del, PgDn ...), 0 = none\r\n"
      "; joystick: button 1..32, 33..36 = POV up / right / down / left, 0 = none\r\n"
      "; gamepad: A B X Y LB RB BACK START LS RS DPAD_UP DPAD_DOWN DPAD_LEFT DPAD_RIGHT LT RT, empty = none\r\n"
      "; axes: joystick none X Y Z R U V; gamepad none LX LY RX RY LT RT RT-LT\r\n";
  char line[160];
  s += "\r\n[keyboard]\r\n";
  for (int a = 0; a < N_ACT; a++) { std::snprintf(line, sizeof line, "%s=0x%03X\r\n", ACT[a].key, b[a].key); s += line; }
  s += "\r\n[joystick]\r\n";
  std::snprintf(line, sizeof line, "enabled=%d\r\ndeadzone=%d\r\nignore_xinput_controllers=%d\r\n", int(joyOn), joyDead, joyIgnoreXInput); s += line;
  for (int r = 0; r < N_AX; r++) {
    std::snprintf(line, sizeof line, "axis_%s=%s\r\naxis_%s_invert=%d\r\n", AX_ROLE_NAME[r], JOY_AX_NAME[joyAx[r].axis], AX_ROLE_NAME[r], int(joyAx[r].inv));
    s += line;
  }
  for (int a = 0; a < N_ACT; a++) { std::snprintf(line, sizeof line, "%s=%d\r\n", ACT[a].key, b[a].joy); s += line; }
  s += "\r\n[gamepad]\r\n";
  std::snprintf(line, sizeof line, "enabled=%d\r\ndeadzone=%d\r\n", int(padOn), padDead); s += line;
  for (int r = 0; r < N_AX; r++) {
    std::snprintf(line, sizeof line, "axis_%s=%s\r\naxis_%s_invert=%d\r\n", AX_ROLE_NAME[r], PAD_AX_NAME[padAx[r].axis], AX_ROLE_NAME[r], int(padAx[r].inv));
    s += line;
  }
  for (int a = 0; a < N_ACT; a++) {
    std::snprintf(line, sizeof line, "%s=%s\r\n", ACT[a].key, b[a].pad > 0 && b[a].pad <= N_PADBTN ? PAD_BTN_NAME[b[a].pad - 1] : "");
    s += line;
  }
  DWORD w = 0;
  bool ok = WriteFile(h, s.data(), DWORD(s.size()), &w, nullptr) && w == s.size();
  CloseHandle(h);
  return ok;
}

#endif

int Config::fromPhys(int K, int* act) const {
  if (K <= 0) return K;
  for (int a = 0; a < N_ACT; a++)
    if (b[a].key == K) {
      if (ACT[a].orig) return ACT[a].orig;
      if (act) *act = a;
      return -1;
    }
  for (int a = 0; a < N_ACT; a++) if (ACT[a].orig == K) return 0;   // its function was moved to another key or cleared
  return K;
}

int Config::physOf(int origK) const {
  for (int a = 0; a < N_ACT; a++) if (ACT[a].orig == origK) return b[a].key;
  return origK;
}

#ifdef __ANDROID__
int vkToK(int vk) { return vk > 0 && vk < 256 ? androidScanOf(vk) : 0; }
int kToVk(int K) {
  if (K <= 0) return 0;
  for (int vk = 1; vk < 256; vk++) if (androidScanOf(vk) == K) return vk;
  return 0;
}
std::wstring keyName(int K) {
  if (K <= 0) return L"";
  wchar_t f[32];
  std::swprintf(f, 32, L"Key 0x%03X", K);
  return f;
}
#else
int vkToK(int vk) {
  UINT v = MapVirtualKeyW(UINT(vk), 4 /* MAPVK_VK_TO_VSC_EX */);
  if (!v) return 0;
  bool ext = (v >> 8) == 0xE0 || (v >> 8) == 0xE1;
  switch (vk) {   // MapVirtualKey does not always report the E0 prefix of these (e.g. the arrows)
    case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
    case VK_PRIOR: case VK_NEXT: case VK_RCONTROL: case VK_RMENU: case VK_DIVIDE: case VK_LWIN: case VK_RWIN: case VK_APPS:
      ext = true;
  }
  return int(v & 0xFF) | (ext ? 0x100 : 0);
}
int kToVk(int K) {
  if (K <= 0) return 0;
  return int(MapVirtualKeyW(UINT((K & 0xFF) | (K & 0x100 ? 0xE000 : 0)), 3 /* MAPVK_VSC_TO_VK_EX */));
}

std::wstring keyName(int K) {
  if (K <= 0) return L"";
  wchar_t b[64] = {};
  LONG lp = LONG((K & 0xFF) << 16) | ((K & 0x100) ? (1 << 24) : 0);
  if (GetKeyNameTextW(lp, b, 64) > 0) return b;
  wchar_t f[32];
  std::swprintf(f, 32, L"Key 0x%03X", K);
  return f;
}
#endif
std::wstring joyName(int code) {
  if (code <= 0) return L"";
  static const wchar_t* pov[4] = {L"POV up", L"POV right", L"POV down", L"POV left"};
  if (code >= 33 && code <= 36) return pov[code - 33];
  return L"Button " + std::to_wstring(code);
}
std::wstring padName(int code) {
  if (code <= 0 || code > N_PADBTN) return L"";
  static const wchar_t* n[N_PADBTN] = {L"A", L"B", L"X", L"Y", L"LB", L"RB", L"Back", L"Start", L"Left stick click", L"Right stick click",
                                       L"D-pad up", L"D-pad down", L"D-pad left", L"D-pad right", L"LT", L"RT"};
  return n[code - 1];
}

#ifdef __ANDROID__
bool isXInputDevice(WORD, WORD, const std::wstring&) { return false; }
// no separate joystick on Android: a game controller is read through Gamepad (gAI)
void Joystick::init(bool) { present = false; }
void Joystick::poll() {}
#else
// An XInput controller also appears as a winmm joystick: its device path has "IG_" (Microsoft's documented test).
bool isXInputDevice(WORD vid, WORD pid, const std::wstring& name) {
  UINT n = 0;
  if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) == UINT(-1) || n == 0) n = 0;
  std::vector<RAWINPUTDEVICELIST> l(n);
  if (n && GetRawInputDeviceList(l.data(), &n, sizeof(RAWINPUTDEVICELIST)) != UINT(-1)) {
    wchar_t want[32];
    std::swprintf(want, 32, L"VID_%04X&PID_%04X", vid, pid);
    for (UINT i = 0; i < n; i++) {
      if (l[i].dwType != RIM_TYPEHID) continue;
      wchar_t dn[512] = {};
      UINT sz = 512;
      if (GetRawInputDeviceInfoW(l[i].hDevice, RIDI_DEVICENAME, dn, &sz) == UINT(-1)) continue;
      std::wstring s = dn;
      for (auto& c : s) c = wchar_t(std::towupper(c));
      if (s.find(want) != std::wstring::npos && s.find(L"IG_") != std::wstring::npos) return true;
    }
  }
  std::wstring u = name;
  for (auto& c : u) c = wchar_t(std::towupper(c));
  return u.find(L"XBOX") != std::wstring::npos || u.find(L"XINPUT") != std::wstring::npos;
}

// ---- joystick (winmm) ----
void Joystick::init(bool skipXInput) {
  present = false; skippedXInput = false;
  for (int i = 0; i < 16; i++) {
    JOYCAPSW c;
    if (joyGetDevCapsW(UINT(i), &c, sizeof c) != JOYERR_NOERROR) continue;
    JOYINFOEX j = {sizeof j, JOY_RETURNALL};
    if (joyGetPosEx(UINT(i), &j) != JOYERR_NOERROR) continue;
    std::wstring nm = c.szPname;
    if (skipXInput && isXInputDevice(c.wMid, c.wPid, nm)) { skippedXInput = true; continue; }
    present = true; id = i; name = nm; nbtn = int(c.wNumButtons);
    has[1] = has[2] = true; has[3] = c.wCaps & JOYCAPS_HASZ; has[4] = c.wCaps & JOYCAPS_HASR;
    has[5] = c.wCaps & JOYCAPS_HASU; has[6] = c.wCaps & JOYCAPS_HASV;
    lo_[1] = c.wXmin; hi_[1] = c.wXmax; lo_[2] = c.wYmin; hi_[2] = c.wYmax; lo_[3] = c.wZmin; hi_[3] = c.wZmax;
    lo_[4] = c.wRmin; hi_[4] = c.wRmax; lo_[5] = c.wUmin; hi_[5] = c.wUmax; lo_[6] = c.wVmin; hi_[6] = c.wVmax;
    if (!(c.wCaps & JOYCAPS_HASPOV)) pov = -1;
    poll(); poll();
    return;
  }
}

void Joystick::poll() {
  if (!present) return;
  JOYINFOEX j = {sizeof j, JOY_RETURNALL};
  if (joyGetPosEx(UINT(id), &j) != JOYERR_NOERROR) { present = false; btn = prevBtn = 0; pov = prevPov = -1; return; }
  DWORD v[N_JOYAX] = {0, j.dwXpos, j.dwYpos, j.dwZpos, j.dwRpos, j.dwUpos, j.dwVpos};
  for (int a = 1; a < N_JOYAX; a++)
    ax[a] = has[a] && hi_[a] > lo_[a] ? (float(v[a]) - float(lo_[a])) / float(hi_[a] - lo_[a]) * 2 - 1 : 0;
  prevBtn = btn; btn = j.dwButtons;
  prevPov = pov;
  pov = j.dwPOV == JOY_POVCENTERED || j.dwPOV > 36000 ? -1 : int((j.dwPOV + 4500) / 9000) % 4;
}

#endif

bool Joystick::down(int code) const {
  if (code >= 1 && code <= 32) return (btn >> (code - 1)) & 1;
  if (code >= 33 && code <= 36) return pov == code - 33;
  return false;
}
bool Joystick::pressed(int code) const {
  if (code >= 1 && code <= 32) return ((btn >> (code - 1)) & 1) && !((prevBtn >> (code - 1)) & 1);
  if (code >= 33 && code <= 36) return pov == code - 33 && prevPov != code - 33;
  return false;
}
int Joystick::firstPressed() const {
  for (int c = 1; c <= 36; c++) if (pressed(c)) return c;
  return 0;
}

static float dead(float v, int pct) {
  float d = pct / 100.0f, a = std::fabs(v);
  if (a <= d) return 0;
  return (v < 0 ? -1.0f : 1.0f) * std::min(1.0f, (a - d) / (1 - d));
}

float Joystick::axis(const AxisMap& m, int deadPct) const {
  if (!present || m.axis <= 0 || m.axis >= N_JOYAX || !has[m.axis]) return 0;
  float v = std::clamp(ax[m.axis], -1.0f, 1.0f);
  if (m.inv) v = -v;
  return deadPct > 0 ? dead(v, deadPct) : v;
}

// ---- game controller (XInput, loaded from the system DLL) ----
#ifdef __ANDROID__
void Gamepad::init() { poll(); }
void Gamepad::poll() {
  prev = btn;
  float tx = gAI.touchAx[0], ty = gAI.touchAx[1];
  present = gAI.padConnected || gAI.touchActive;
  if (!present) { btn = prev = 0; return; }
  std::lock_guard<std::mutex> g(gAI.mu);
  for (int i = 0; i < N_PADAX; i++) ax[i] = gAI.padAx[i];
  if (gAI.touchActive) {      // the touch stick acts as the left stick (a real controller's stick wins when it is moved)
    if (std::fabs(ax[1]) < 0.05f) ax[1] = tx;
    if (std::fabs(ax[2]) < 0.05f) ax[2] = ty;
  }
  btn = gAI.padBtn | gAI.touchBtn | gAI.padPulse;
  gAI.padPulse = 0;
  if (btn >> P_LT & 1 && ax[5] < 0.5f) ax[5] = 1;
  if (btn >> P_RT & 1 && ax[6] < 0.5f) ax[6] = 1;
  ax[7] = ax[6] - ax[5];
}
#else
struct XiState { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };

void Gamepad::init() {
  HMODULE m = LoadLibraryA("xinput1_4.dll");
  if (!m) m = LoadLibraryA("xinput1_3.dll");
  if (!m) m = LoadLibraryA("xinput9_1_0.dll");
  if (m) getState_ = reinterpret_cast<GetStateFn>(reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState")));
  poll(); poll();
}

void Gamepad::poll() {
  if (!getState_) return;
  XiState st = {};
  present = false;
  for (int k = 0; k < 4 && !present; k++) {
    int i = (idx + k) & 3;
    if (getState_(DWORD(i), &st) == 0) { present = true; idx = i; }
  }
  prev = btn;
  if (!present) { btn = prev = 0; return; }
  auto s = [](SHORT v) { return std::max(-1.0f, float(v) / 32767.0f); };
  ax[1] = s(st.lx); ax[2] = s(st.ly); ax[3] = s(st.rx); ax[4] = s(st.ry);
  ax[5] = st.lt / 255.0f; ax[6] = st.rt / 255.0f; ax[7] = ax[6] - ax[5];
  static const WORD XB[14] = {0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200, 0x20, 0x10, 0x40, 0x80, 1, 2, 4, 8};
  int b = 0;
  for (int i = 0; i < 14; i++) if (st.buttons & XB[i]) b |= 1 << i;
  if (ax[5] > 0.4f) b |= 1 << P_LT;
  if (ax[6] > 0.4f) b |= 1 << P_RT;
  btn = b;
}

#endif

int Gamepad::firstPressed() const {
  for (int c = 1; c <= N_PADBTN; c++) if (pressed(c)) return c;
  return 0;
}

float Gamepad::axis(const AxisMap& m, int deadPct) const {
  if (!present || m.axis <= 0 || m.axis >= N_PADAX) return 0;
  float v = ax[m.axis];
  if (m.axis == 5 || m.axis == 6) v = v * 2 - 1;   // a trigger: released = -1, pulled = +1
  if (m.inv) v = -v;
  return deadPct > 0 && !(m.axis == 5 || m.axis == 6) ? dead(v, deadPct) : v;
}

}  // namespace inp
