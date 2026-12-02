// The launcher's Controls window: key, joystick and game controller bindings and axes (f22input.ini, see src/input.h).
// An action is selected in the list, then "Set key" / "Set joystick button" / "Set controller button" waits for the
// input (Esc cancels). A key or button bound to one action is taken away from any other action. The axis rows show
// the live value of the chosen axis, so the right one is easy to find.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../input.h"

namespace {

enum Id {
  C_LIST = 300, C_SETKEY, C_SETJOY, C_SETPAD, C_CLEAR, C_DEFAULTS, C_PROMPT, C_DEVJ, C_DEVP, C_REFRESH, C_OK, C_CANCEL,
  C_GJOY, C_GPAD, C_JON, C_PON, C_JDZL, C_JDZ, C_JDZV, C_PDZL, C_PDZ, C_PDZV,
  C_JROW = 400,   // + role * 4 + {0 label, 1 combo, 2 invert, 3 live value}
  C_PROW = 450
};
enum Capture { CAP_NONE, CAP_KEY, CAP_JOY, CAP_PAD };

HWND gDlg, gOwner;
HFONT gF;
int gDpiC = 96;
std::wstring gPath;
inp::Config gCfg;
inp::Joystick gJ;
inp::Gamepad gP;
Capture gCap = CAP_NONE;
int gCapAct = -1, gCapTicks = 0;
bool gKeyWas[256];
bool gDone = false, gSaved = false;
std::map<int, HWND> gC;

int S(int v) { return MulDiv(v, gDpiC, 96); }
HWND add(int id, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h) {
  HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), gDlg, HMENU(INT_PTR(id)), nullptr, nullptr);
  SendMessageW(c, WM_SETFONT, WPARAM(gF), TRUE);
  gC[id] = c;
  return c;
}
std::wstring wide(const char* s) { return std::wstring(s, s + strlen(s)); }
void setText(int id, const std::wstring& t) { SetWindowTextW(gC[id], t.c_str()); }
int sel() { return int(SendMessageW(gC[C_LIST], LVM_GETNEXTITEM, WPARAM(-1), LVNI_SELECTED)); }

void setCell(int row, int col, const std::wstring& t) {
  LVITEMW it = {};
  it.iSubItem = col;
  it.pszText = const_cast<wchar_t*>(t.c_str());
  SendMessageW(gC[C_LIST], LVM_SETITEMTEXTW, row, LPARAM(&it));
}
void fillRow(int a) {
  setCell(a, 1, inp::keyName(gCfg.b[a].key));
  setCell(a, 2, inp::joyName(gCfg.b[a].joy));
  setCell(a, 3, inp::padName(gCfg.b[a].pad));
}

void showDevices() {
  std::wstring j = L"Joystick: ";
  if (gJ.present) j += gJ.name + L" (" + std::to_wstring(gJ.nbtn) + L" buttons)";
  else j += L"none";
  if (gJ.skippedXInput) j += L"  – an Xbox / XInput controller is read as a game controller only";
  setText(C_DEVJ, j);
  setText(C_DEVP, std::wstring(L"Game controller (XInput): ") + (gP.present ? L"connected" : gP.available() ? L"not connected" : L"XInput not available"));
}

void loadControls() {
  for (int a = 0; a < inp::N_ACT; a++) fillRow(a);
  for (int r = 0; r < inp::N_AX; r++) {
    SendMessageW(gC[C_JROW + r * 4 + 1], CB_SETCURSEL, gCfg.joyAx[r].axis, 0);
    SendMessageW(gC[C_JROW + r * 4 + 2], BM_SETCHECK, gCfg.joyAx[r].inv ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(gC[C_PROW + r * 4 + 1], CB_SETCURSEL, gCfg.padAx[r].axis, 0);
    SendMessageW(gC[C_PROW + r * 4 + 2], BM_SETCHECK, gCfg.padAx[r].inv ? BST_CHECKED : BST_UNCHECKED, 0);
  }
  SendMessageW(gC[C_JON], BM_SETCHECK, gCfg.joyOn ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(gC[C_PON], BM_SETCHECK, gCfg.padOn ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(gC[C_JDZ], TBM_SETPOS, TRUE, gCfg.joyDead);
  SendMessageW(gC[C_PDZ], TBM_SETPOS, TRUE, gCfg.padDead);
}

void readControls() {
  for (int r = 0; r < inp::N_AX; r++) {
    gCfg.joyAx[r].axis = std::max(0, int(SendMessageW(gC[C_JROW + r * 4 + 1], CB_GETCURSEL, 0, 0)));
    gCfg.joyAx[r].inv = SendMessageW(gC[C_JROW + r * 4 + 2], BM_GETCHECK, 0, 0) == BST_CHECKED;
    gCfg.padAx[r].axis = std::max(0, int(SendMessageW(gC[C_PROW + r * 4 + 1], CB_GETCURSEL, 0, 0)));
    gCfg.padAx[r].inv = SendMessageW(gC[C_PROW + r * 4 + 2], BM_GETCHECK, 0, 0) == BST_CHECKED;
  }
  gCfg.joyOn = SendMessageW(gC[C_JON], BM_GETCHECK, 0, 0) == BST_CHECKED;
  gCfg.padOn = SendMessageW(gC[C_PON], BM_GETCHECK, 0, 0) == BST_CHECKED;
  gCfg.joyDead = int(SendMessageW(gC[C_JDZ], TBM_GETPOS, 0, 0));
  gCfg.padDead = int(SendMessageW(gC[C_PDZ], TBM_GETPOS, 0, 0));
}

void prompt(const std::wstring& t) { setText(C_PROMPT, t); }

void startCapture(Capture c) {
  int a = sel();
  if (a < 0) { prompt(L"Select an action in the list first."); return; }
  if (c == CAP_JOY && !gJ.present) { prompt(L"No joystick found (an Xbox / XInput controller is set in the \"Game controller\" column)."); return; }
  if (c == CAP_PAD && !gP.present) { prompt(L"No game controller (XInput) connected."); return; }
  gCap = c; gCapAct = a; gCapTicks = 0;
  SetFocus(gDlg);   // keys must not move the list selection while waiting
  for (int v = 0; v < 256; v++) gKeyWas[v] = (GetAsyncKeyState(v) & 0x8000) != 0;
  std::wstring what = c == CAP_KEY ? L"Press a key" : c == CAP_JOY ? L"Press a joystick button or the POV hat" : L"Press a controller button";
  prompt(what + L" for \"" + wide(inp::ACT[a].label) + L"\"  (Esc: cancel)");
}

// bind and take the same input away from every other action
void bind(int a, Capture c, int code) {
  std::wstring moved;
  for (int o = 0; o < inp::N_ACT; o++) {
    if (o == a) continue;
    int& v = c == CAP_KEY ? gCfg.b[o].key : c == CAP_JOY ? gCfg.b[o].joy : gCfg.b[o].pad;
    if (v == code) { v = 0; fillRow(o); moved = wide(inp::ACT[o].label); }
  }
  (c == CAP_KEY ? gCfg.b[a].key : c == CAP_JOY ? gCfg.b[a].joy : gCfg.b[a].pad) = code;
  fillRow(a);
  std::wstring name = c == CAP_KEY ? inp::keyName(code) : c == CAP_JOY ? inp::joyName(code) : inp::padName(code);
  prompt(L"\"" + wide(inp::ACT[a].label) + L"\": " + name + (moved.empty() ? L"" : L"  (taken from \"" + moved + L"\")"));
}

void tick() {
  if (gJ.present) gJ.poll();
  if (gP.available()) gP.poll();
  if (gCap != CAP_NONE) {
    bool esc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) && !gKeyWas[VK_ESCAPE];
    if (esc || ++gCapTicks > 300) { gCap = CAP_NONE; prompt(L"Cancelled."); }
    else if (gCap == CAP_KEY) {
      for (int v = 8; v < 256; v++) {
        bool d = (GetAsyncKeyState(v) & 0x8000) != 0;
        bool nw = d && !gKeyWas[v];
        gKeyWas[v] = d;
        if (!nw) continue;
        // not bindable: mouse buttons, Esc / Enter of the window, Shift / Ctrl / Alt / Win (they are modifiers in the game)
        if (v == VK_ESCAPE || (v >= VK_SHIFT && v <= VK_MENU) || (v >= VK_LSHIFT && v <= VK_RMENU) || v == VK_LWIN || v == VK_RWIN || v == VK_CAPITAL) continue;
        int K = inp::vkToK(v);
        if (!K) continue;
        Capture c = gCap;
        gCap = CAP_NONE;
        bind(gCapAct, c, K);
        break;
      }
    } else if (gCap == CAP_JOY) {
      int b = gJ.firstPressed();
      if (b) { gCap = CAP_NONE; bind(gCapAct, CAP_JOY, b); }
    } else if (gCap == CAP_PAD) {
      int b = gP.firstPressed();
      if (b) { gCap = CAP_NONE; bind(gCapAct, CAP_PAD, b); }
    }
  }
  // live axis values
  static int n = 0;
  if (++n % 3) return;
  readControls();
  for (int r = 0; r < inp::N_AX; r++) {
    wchar_t b[16];
    if (gJ.present && gCfg.joyAx[r].axis) std::swprintf(b, 16, L"%+.2f", gJ.axis(gCfg.joyAx[r], r == inp::AX_THROTTLE ? 0 : gCfg.joyDead)); else b[0] = 0;
    setText(C_JROW + r * 4 + 3, b);
    if (gP.present && gCfg.padAx[r].axis) std::swprintf(b, 16, L"%+.2f", gP.axis(gCfg.padAx[r], r == inp::AX_THROTTLE ? 0 : gCfg.padDead)); else b[0] = 0;
    setText(C_PROW + r * 4 + 3, b);
  }
  setText(C_JDZV, std::to_wstring(gCfg.joyDead) + L"%");
  setText(C_PDZV, std::to_wstring(gCfg.padDead) + L"%");
}

void axisGroup(int gid, int onId, int rowBase, int dzl, int dz, int dzv, int x, const wchar_t* title, const wchar_t* useText,
               const char* const* names, int nNames) {
  add(gid, L"BUTTON", title, BS_GROUPBOX, x, 388, 330, 214);
  add(onId, L"BUTTON", useText, BS_AUTOCHECKBOX | WS_TABSTOP, x + 12, 408, 300, 20);
  static const wchar_t* roles[inp::N_AX] = {L"Pitch:", L"Roll:", L"Rudder:", L"Throttle:"};
  for (int r = 0; r < inp::N_AX; r++) {
    int y = 436 + r * 30;
    add(rowBase + r * 4, L"STATIC", roles[r], SS_LEFT, x + 12, y + 3, 60, 20);
    HWND cb = add(rowBase + r * 4 + 1, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + 76, y, 96, 200);
    for (int i = 0; i < nNames; i++) SendMessageW(cb, CB_ADDSTRING, 0, LPARAM(i == 0 ? L"(none)" : wide(names[i]).c_str()));
    add(rowBase + r * 4 + 2, L"BUTTON", L"Invert", BS_AUTOCHECKBOX | WS_TABSTOP, x + 182, y + 2, 70, 20);
    add(rowBase + r * 4 + 3, L"STATIC", L"", SS_RIGHT, x + 256, y + 3, 60, 20);
  }
  add(dzl, L"STATIC", L"Dead zone:", SS_LEFT, x + 12, 562, 70, 20);
  HWND tb = add(dz, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, x + 80, 558, 180, 28);
  SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELPARAM(0, 50));
  add(dzv, L"STATIC", L"", SS_RIGHT, x + 262, 562, 54, 20);
}

void build() {
  add(C_DEVJ, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 10, 8, 560, 18);
  add(C_DEVP, L"STATIC", L"", SS_LEFT, 10, 26, 560, 18);
  add(C_REFRESH, L"BUTTON", L"Refresh devices", BS_PUSHBUTTON | WS_TABSTOP, 576, 12, 104, 26);
  HWND lv = add(C_LIST, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER | WS_TABSTOP, 10, 50, 670, 262);
  SendMessageW(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
  const wchar_t* cols[4] = {L"Action", L"Keyboard", L"Joystick", L"Game controller"};
  const int cw[4] = {280, 130, 110, 124};
  for (int i = 0; i < 4; i++) {
    LVCOLUMNW c = {};
    c.mask = LVCF_TEXT | LVCF_WIDTH;
    c.pszText = const_cast<wchar_t*>(cols[i]);
    c.cx = S(cw[i]);
    SendMessageW(lv, LVM_INSERTCOLUMNW, i, LPARAM(&c));
  }
  for (int a = 0; a < inp::N_ACT; a++) {
    std::wstring t = wide(inp::ACT[a].label);
    LVITEMW it = {};
    it.mask = LVIF_TEXT;
    it.iItem = a;
    it.pszText = const_cast<wchar_t*>(t.c_str());
    SendMessageW(lv, LVM_INSERTITEMW, 0, LPARAM(&it));
  }
  add(C_SETKEY, L"BUTTON", L"Set key", BS_PUSHBUTTON | WS_TABSTOP, 10, 320, 110, 26);
  add(C_SETJOY, L"BUTTON", L"Set joystick button", BS_PUSHBUTTON | WS_TABSTOP, 126, 320, 150, 26);
  add(C_SETPAD, L"BUTTON", L"Set controller button", BS_PUSHBUTTON | WS_TABSTOP, 282, 320, 160, 26);
  add(C_CLEAR, L"BUTTON", L"Clear", BS_PUSHBUTTON | WS_TABSTOP, 448, 320, 110, 26);
  add(C_DEFAULTS, L"BUTTON", L"All defaults", BS_PUSHBUTTON | WS_TABSTOP, 564, 320, 116, 26);
  add(C_PROMPT, L"STATIC", L"Select an action, then press a \"Set\" button. Clear removes the binding of the chosen column.", SS_LEFT, 10, 356, 670, 28);
  axisGroup(C_GJOY, C_JON, C_JROW, C_JDZL, C_JDZ, C_JDZV, 10, L"Joystick axes", L"Use the joystick", inp::JOY_AX_NAME, inp::N_JOYAX);
  axisGroup(C_GPAD, C_PON, C_PROW, C_PDZL, C_PDZ, C_PDZV, 350, L"Game controller axes", L"Use the game controller", inp::PAD_AX_NAME, inp::N_PADAX);
  add(C_OK, L"BUTTON", L"Save", BS_DEFPUSHBUTTON | WS_TABSTOP, 450, 612, 110, 30);
  add(C_CANCEL, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, 570, 612, 110, 30);
  loadControls();
  showDevices();
  LVITEMW st = {};
  st.stateMask = st.state = LVIS_SELECTED | LVIS_FOCUSED;
  SendMessageW(lv, LVM_SETITEMSTATE, 0, LPARAM(&st));
}

// "Clear": the column follows the last "Set" button used (keyboard by default)
Capture gLastCol = CAP_KEY;

void command(int id) {
  switch (id) {
    case C_SETKEY: gLastCol = CAP_KEY; startCapture(CAP_KEY); break;
    case C_SETJOY: gLastCol = CAP_JOY; startCapture(CAP_JOY); break;
    case C_SETPAD: gLastCol = CAP_PAD; startCapture(CAP_PAD); break;
    case C_CLEAR: {
      int a = sel();
      if (a < 0) break;
      (gLastCol == CAP_KEY ? gCfg.b[a].key : gLastCol == CAP_JOY ? gCfg.b[a].joy : gCfg.b[a].pad) = 0;
      fillRow(a);
      prompt(L"\"" + wide(inp::ACT[a].label) + L"\": " + (gLastCol == CAP_KEY ? L"key" : gLastCol == CAP_JOY ? L"joystick button" : L"controller button") + L" cleared.");
      break;
    }
    case C_DEFAULTS:
      if (MessageBoxW(gDlg, L"Set every key, button and axis back to the defaults (the original layout)?", L"Controls", MB_YESNO | MB_ICONQUESTION) == IDYES) {
        gCfg.defaults();
        loadControls();
        prompt(L"Defaults restored (not saved yet).");
      }
      break;
    case C_REFRESH:
      gJ.init(gCfg.joyIgnoreXInput != 0);
      gP.poll();
      showDevices();
      break;
    case C_OK:
      readControls();
      if (!gCfg.save(gPath)) { MessageBoxW(gDlg, (L"Could not write " + gPath).c_str(), L"Controls", MB_ICONWARNING); break; }
      gSaved = gDone = true;
      break;
    case C_CANCEL: gDone = true; break;
  }
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
  switch (m) {
    case WM_CREATE: gDlg = h; build(); SetTimer(h, 1, 30, nullptr); return 0;
    case WM_TIMER: tick(); return 0;
    case WM_COMMAND:
      if (gCap != CAP_NONE && (LOWORD(wp) == C_OK || LOWORD(wp) == C_CANCEL || LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) return 0;   // Enter / Esc while waiting for a key
      if (LOWORD(wp) == IDCANCEL) { gDone = true; return 0; }
      command(LOWORD(wp));
      return 0;
    case WM_NOTIFY: {
      auto* nm = reinterpret_cast<NMHDR*>(lp);
      if (nm->idFrom == C_LIST && nm->code == NM_DBLCLK) startCapture(gLastCol);
      return 0;
    }
    case WM_CTLCOLORSTATIC: SetBkMode(HDC(wp), TRANSPARENT); return LRESULT(GetSysColorBrush(COLOR_BTNFACE));
    case WM_CLOSE: gDone = true; return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

}  // namespace

// Runs the window modally over the launcher; returns true when the bindings were saved.
bool showControls(HWND owner, const std::wstring& iniPath, HFONT font, int dpi) {
  gOwner = owner; gF = font; gDpiC = dpi; gPath = iniPath; gDone = gSaved = false; gCap = CAP_NONE; gC.clear();
  gCfg.load(iniPath);
  gJ = inp::Joystick();
  gJ.init(gCfg.joyIgnoreXInput != 0);
  gP.init();
  static bool reg = false;
  HINSTANCE inst = GetModuleHandleW(nullptr);
  if (!reg) {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.lpszClassName = L"F22Controls";
    RegisterClassW(&wc);
    reg = true;
  }
  DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  RECT r = {0, 0, S(690), S(652)};
  AdjustWindowRect(&r, style, FALSE);
  RECT o;
  GetWindowRect(owner, &o);
  int w = r.right - r.left, h = r.bottom - r.top;
  int x = (o.left + o.right - w) / 2, y = (o.top + o.bottom - h) / 2;
  HMONITOR mon = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi = {sizeof mi};
  if (GetMonitorInfoW(mon, &mi)) {
    x = std::max(int(mi.rcWork.left), std::min(x, int(mi.rcWork.right) - w));
    y = std::max(int(mi.rcWork.top), std::min(y, int(mi.rcWork.bottom) - h));
  }
  EnableWindow(owner, FALSE);
  HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"F22Controls", L"Controls – keys, joystick, game controller", style, x, y, w, h, owner, nullptr, inst, nullptr);
  ShowWindow(dlg, SW_SHOW);
  MSG msg;
  bool quit = false;
  while (!gDone && IsWindow(dlg)) {
    if (!GetMessageW(&msg, nullptr, 0, 0)) { quit = true; break; }   // the launcher is closing: hand WM_QUIT back to its loop
    if (!IsDialogMessageW(dlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  }
  if (IsWindow(dlg)) { KillTimer(dlg, 1); DestroyWindow(dlg); }
  EnableWindow(owner, TRUE);
  SetActiveWindow(owner);
  if (quit) PostQuitMessage(int(msg.wParam));
  return gSaved;
}
