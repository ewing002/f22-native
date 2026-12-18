// F-22 Lightning II native rewrite: the launcher, part of f22native.exe (started without options, or with --launcher).
// The window is src/port/lui.c, shared by all the ports; this file has F-22's pages and what the buttons do.
//  - f22native.ini [f22]: the launcher's own settings and the additions (each can be switched off; "Original" does all);
//    the game reads them when it is started with --play.
//  - f22native.sav, "opt" line: the settings of the game's own OPTIONS screens (sound, terrain detail, sky, full screen,
//    HD textures); every other line of that file (pilots, career) is kept as it is.
//  - f22input.ini: the key, joystick and game controller bindings (src/input.h).
// Every text is English here and looked up in lang\<code>.txt when it is drawn (src/port/lang.c).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "../input.h"
#include "../res.h"
#include "../port/lang.h"
#include "../port/lui.h"
#include "f22import.h"

#define VERSION "1.5.0"                                  // the same as VER in android/build_apk.py
static const char version_text[] = "v" VERSION "  (" __DATE__ ")";

extern const char* const MORE_TEXTS[];
extern const int N_MORE;
extern const char* const GAME_MESSAGES[];
extern const int N_MESSAGES;

namespace {

std::wstring gDir;                                       // the program's folder, ending with '\'
std::string gDirA, gIni, gLangs, gScene, gLogo;
char gStatus[600];
HANDLE gProc = nullptr;                                  // benchmark / tune / texture export running
enum Job { J_NONE, J_BENCH, J_TUNE, J_DUMP } gJob = J_NONE;
std::atomic<int> gImportMB{0};
std::atomic<bool> gImporting{false}, gImportDone{false};
f22imp::Result gImportResult;
bool gGameOk = false;
std::string gResPath, gExePath;                         // the game files in use

std::wstring wide(const std::string& s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  std::wstring w(size_t(n > 0 ? n : 1), 0);
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
  w.resize(wcslen(w.c_str()));
  return w;
}
std::string utf8(const std::wstring& w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
  std::string s(size_t(n > 0 ? n : 1), 0);
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
  s.resize(strlen(s.c_str()));
  return s;
}
std::string ansi(const std::wstring& w) {
  int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
  std::string s(size_t(n > 0 ? n : 1), 0);
  WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
  s.resize(strlen(s.c_str()));
  return s;
}
bool exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
bool isDir(const std::wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
std::wstring slash(std::wstring p) { if (!p.empty() && p.back() != L'\\' && p.back() != L'/') p += L'\\'; return p; }
void status(const char* english) { snprintf(gStatus, sizeof gStatus, "%s", T(english)); lui_redraw(); }

// ------------------------------------------------------------------ the game's files
std::wstring gameDir() {                                  // the chosen folder, or the program's (or one above it)
  char b[MAX_PATH * 3];
  lui_get_str("gamedir", "", b, sizeof b);
  if (b[0]) return slash(wide(b));
  std::wstring d = gDir;
  for (int i = 0; i < 4; i++) {
    if (exists(d + L"RESOURCE.RES")) return d;
    while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
    size_t k = d.find_last_of(L"\\/");
    if (k == std::wstring::npos) break;
    d = d.substr(0, k + 1);
  }
  return gDir;
}
void findGame() {
  std::wstring d = gameDir();
  std::wstring res = d + L"RESOURCE.RES", exe = d + L"F22.EXE";
  if (!exists(exe)) exe = gDir + L"F22.EXE";
  gGameOk = exists(res) && exists(exe);
  gResPath = gGameOk ? ansi(res) : "";
  gExePath = gGameOk ? ansi(exe) : "";
}
int ready() { return gGameOk && !gProc && !gImporting; }
int idle() { return !gProc && !gImporting; }
bool videos() { return isDir(gameDir() + L"video") || isDir(gDir + L"video"); }
const char* statusText() {
  if (gStatus[0]) return gStatus;
  return gGameOk ? "Ready to play" : "The game's files are missing: import them on the Game files page";
}
const char* filesNote() {
  static char t[600];
  if (!gGameOk) return "F22.EXE and RESOURCE.RES are not here yet. Import them from your CD, its image or your installed game.";
  snprintf(t, sizeof t, "%s  %s", T("F22.EXE and RESOURCE.RES are here."), T(videos() ? "The videos are here too." : "No videos (optional): they are on the CD."));
  return t;
}

// ------------------------------------------------------------------ starting f22native.exe again
HANDLE launch(const std::wstring& options, bool hidden = false) {
  wchar_t self[MAX_PATH];
  GetModuleFileNameW(nullptr, self, MAX_PATH);
  std::wstring cmd = L"\"" + std::wstring(self) + L"\" " + options;
  STARTUPINFOW si = {sizeof si};
  if (hidden) { si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; }
  PROCESS_INFORMATION pi;
  if (!CreateProcessW(self, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, gDir.c_str(), &si, &pi)) {
    lui_ask("The game could not be started.", MB_ICONERROR);
    return nullptr;
  }
  CloseHandle(pi.hThread);
  return pi.hProcess;
}
void play() {
  HANDLE p = launch(L"--play");
  if (!p) return;
  CloseHandle(p);
  lui_close();
}

// ------------------------------------------------------------------ f22native.sav "opt" line (the game's OPTIONS screens)
enum { O_SFX, O_MUSIC, O_TEX, O_SKY, O_JOY, O_FULL, O_GEFF, O_HD, N_OPT };
int gOpt[N_OPT] = {100, 80, 100, 1, 1, 0, 1, 0};
const int OPT_DEF[N_OPT] = {100, 80, 100, 1, 1, 0, 1, 0};
std::wstring savPath() { return gDir + L"f22native.sav"; }
std::vector<std::string> readLines(const std::wstring& p) {
  std::vector<std::string> v;
  std::ifstream f(p.c_str());
  for (std::string s; std::getline(f, s);) { if (!s.empty() && s.back() == '\r') s.pop_back(); v.push_back(s); }
  return v;
}
void loadOpt() {
  for (auto& s : readLines(savPath())) {
    int o[N_OPT] = {100, 80, 100, 1, 1, 0, 1, 0};
    if (s.compare(0, 4, "opt ") == 0 && std::sscanf(s.c_str() + 4, "%d %d %d %d %d %d %d %d", &o[0], &o[1], &o[2], &o[3], &o[4], &o[5], &o[6], &o[7]) >= 5)
      std::memcpy(gOpt, o, sizeof o);
  }
}
void saveOpt() {
  std::vector<std::string> v = readLines(savPath());
  char line[128];
  std::snprintf(line, sizeof line, "opt %d %d %d %d %d %d %d %d", gOpt[0], gOpt[1], gOpt[2], gOpt[3], gOpt[4], gOpt[5], gOpt[6], gOpt[7]);
  bool put = false;
  for (auto& s : v) if (s.compare(0, 4, "opt ") == 0) { s = line; put = true; }
  if (!put) v.push_back(line);
  std::ofstream f(savPath().c_str(), std::ios::trunc);
  for (auto& s : v) f << s << "\n";
}
int optGet(int k) { return gOpt[k]; }
void optSet(int k, int v) { gOpt[k] = v; saveOpt(); }

// ------------------------------------------------------------------ bindings: f22input.ini
inp::Config gCfg;
inp::Joystick gJoy;
std::wstring inputPath() { return gDir + L"f22input.ini"; }
void saveInput() { gCfg.save(inputPath()); }
const char* keyText(int a) {
  static std::string s[inp::N_ACT];
  s[a] = gCfg.b[a].key ? utf8(inp::keyName(gCfg.b[a].key)) : "";
  return s[a].c_str();
}
const char* padText(int a) {
  static std::string s[inp::N_ACT];
  s[a] = gCfg.b[a].pad ? utf8(inp::padName(gCfg.b[a].pad)) : "";
  return s[a].c_str();
}
const char* joyText(int a) {
  static std::string s[inp::N_ACT];
  s[a] = gCfg.b[a].joy ? utf8(inp::joyName(gCfg.b[a].joy)) : "";
  return s[a].c_str();
}
void bindKey(int a, int code, int) {                      // a key bound to one action is taken from every other one
  if (code) for (auto& b : gCfg.b) if (b.key == code) b.key = 0;
  gCfg.b[a].key = code;
  saveInput();
}
void bindPad(int a, int sdl, int) {                       // lui gives SDL's button order
  static const int map[17] = {inp::P_A, inp::P_B, inp::P_X, inp::P_Y, inp::P_BACK, -1, inp::P_START, inp::P_LS, inp::P_RS, inp::P_LB, inp::P_RB,
                              inp::P_UP, inp::P_DOWN, inp::P_LEFT, inp::P_RIGHT, inp::P_LT, inp::P_RT};
  int c = sdl >= 0 && sdl < 17 && map[sdl] >= 0 ? map[sdl] + 1 : 0;
  if (!c) return;
  for (auto& b : gCfg.b) if (b.pad == c) b.pad = 0;
  gCfg.b[a].pad = c;
  saveInput();
}
void bindJoy(int a, int code, int) {
  for (auto& b : gCfg.b) if (b.joy == code) b.joy = 0;
  gCfg.b[a].joy = code;
  saveInput();
}
int joyPressed() {
  static DWORD last;
  if (!gJoy.present) {                                    // connected later: looked for every few seconds
    if (GetTickCount() - last < 3000) return 0;
    last = GetTickCount();
    gJoy.init(gCfg.joyIgnoreXInput != 0);
    if (!gJoy.present) return 0;
  }
  gJoy.poll();
  return gJoy.firstPressed();
}
// axes: arg = role, + 100 for the joystick; invert: + 1000
int axisGet(int a) {
  bool j = (a % 1000) >= 100, inv = a >= 1000;
  const inp::AxisMap& m = j ? gCfg.joyAx[a % 100] : gCfg.padAx[a % 100];
  return inv ? m.inv : m.axis;
}
void axisSet(int a, int v) {
  bool j = (a % 1000) >= 100, inv = a >= 1000;
  inp::AxisMap& m = j ? gCfg.joyAx[a % 100] : gCfg.padAx[a % 100];
  if (inv) m.inv = v != 0; else m.axis = v;
  saveInput();
}
int cfgGet(int k) { return k == 0 ? gCfg.padOn : k == 1 ? gCfg.joyOn : k == 2 ? gCfg.padDead : gCfg.joyDead; }
void cfgSet(int k, int v) {
  if (k == 0) gCfg.padOn = v != 0; else if (k == 1) gCfg.joyOn = v != 0; else if (k == 2) gCfg.padDead = v; else gCfg.joyDead = v;
  saveInput();
}
const char* padNote() {
  static char t[300];
  const char* n = lui_pad_name();
  if (!n[0]) return "No game controller found (it can be connected at any time)";
  snprintf(t, sizeof t, "%s: %s", T("Connected"), n);
  return t;
}
const char* joyNote() {
  static char t[300];
  if (!gJoy.present) return "No joystick found";
  snprintf(t, sizeof t, "%s: %s", T("Joystick"), utf8(gJoy.name).c_str());
  return t;
}

// ------------------------------------------------------------------ window size
int gSizeW[24], gSizeH[24], gNSizes = 0;
char gSizeText[24][40];
const char* gSizeNames[24];
void fillSizes() {
  static const int s[][2] = {{1024, 768}, {1280, 720}, {1280, 960}, {1280, 1024}, {1366, 768}, {1600, 900}, {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1440}, {3840, 2160}};
  RECT wa;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  gNSizes = 0;
  for (auto& z : s) {
    if (z[0] > wa.right - wa.left || z[1] > wa.bottom - wa.top - 30) continue;
    gSizeW[gNSizes] = z[0]; gSizeH[gNSizes] = z[1];
    snprintf(gSizeText[gNSizes], sizeof gSizeText[0], "%d x %d", z[0], z[1]);
    gSizeNames[gNSizes] = gSizeText[gNSizes];
    gNSizes++;
  }
  if (!gNSizes) { gSizeW[0] = 1024; gSizeH[0] = 768; snprintf(gSizeText[0], 40, "1024 x 768"); gSizeNames[0] = gSizeText[0]; gNSizes = 1; }
}
int getSize() {
  int w = lui_get("width", 1280), h = lui_get("height", 720), best = 0;
  for (int i = 0; i < gNSizes; i++) if (gSizeW[i] == w && gSizeH[i] == h) return i;
  for (int i = 0; i < gNSizes; i++) if (gSizeW[i] <= w) best = i;
  return best;
}
void setSize(int i) { lui_set("width", gSizeW[i]); lui_set("height", gSizeH[i]); }
int isWindow() { return !optGet(O_FULL); }

// ------------------------------------------------------------------ benchmark, tuning, textures
char gBenchLast[300];
void readBench() {
  FILE* f = _wfopen((gDir + L"benchmark.txt").c_str(), L"r");
  if (!f) return;
  char line[300];
  while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; if (line[0]) snprintf(gBenchLast, sizeof gBenchLast, "%s", line); }
  fclose(f);
}
const char* benchNote() {
  static char t[400];
  if (!gBenchLast[0]) return "The benchmark has not been run yet";
  snprintf(t, sizeof t, "%s: %s", T("Last benchmark"), gBenchLast);
  return t;
}
void startJob(Job j, const std::wstring& opt, const char* text, bool hidden = false) {
  if (!ready()) return;
  lui_stop_countdown();
  if ((gProc = launch(opt, hidden))) { gJob = j; status(text); }
}
void benchmark() { startJob(J_BENCH, L"--benchmark", "Benchmark is running ..."); }
void tune() { startJob(J_TUNE, L"--tune " + std::to_wstring(lui_get("targetfps", 60)), "Measuring the settings ..."); }
void dumpTextures() { startJob(J_DUMP, L"--dumptex", "Saving the textures ... (a minute)", true); }
void tuneResult() {
  FILE* t = _wfopen((gDir + L"tune.txt").c_str(), L"r");
  if (!t) return;
  int ok = 0, want = 0, hd = 0, tex = 0, sky = 0, shadows = 0, fps = 0;
  if (std::fscanf(t, "%d %d %d %d %d %d %d", &ok, &want, &hd, &tex, &sky, &shadows, &fps) == 7) {
    std::string s = T(ok ? "Set" : "The target cannot be reached; the fastest is set");
    char b[300];
    snprintf(b, sizeof b, ": %s %s, %s %d%%, %s %s, %s %s (%d FPS)", T("HD textures"), T(hd ? "on" : "off"), T("terrain detail"), tex, T("sky"),
             T(sky ? "High" : "Low"), T("shadows"), T(shadows ? "on" : "off"), fps);
    snprintf(gStatus, sizeof gStatus, "%s%s", s.c_str(), b);
  }
  fclose(t);
  DeleteFileW((gDir + L"tune.txt").c_str());
  loadOpt();
}
void openFolder(const wchar_t* name) {
  std::wstring f = gDir + name;
  CreateDirectoryW(f.c_str(), nullptr);
  lui_stop_countdown();
  ShellExecuteW(lui_window(), L"open", f.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
void openShots() { openFolder(L"screenshots"); }
void openTextures() { openFolder(L"textures"); }
void openManual() {
  lui_stop_countdown();
  std::wstring f = gDir + L"manual.html";
  if (!exists(f)) { lui_ask("manual.html is not next to the program.", MB_ICONINFORMATION); return; }
  ShellExecuteW(lui_window(), L"open", f.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ------------------------------------------------------------------ choosing files and folders
std::vector<std::wstring> pick(bool folder, bool multi, const wchar_t* title, const COMDLG_FILTERSPEC* filt, UINT nfilt) {
  std::vector<std::wstring> out;
  lui_stop_countdown();
  IFileOpenDialog* d = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return out;
  DWORD o = 0;
  d->GetOptions(&o);
  d->SetOptions(o | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST) | (multi ? FOS_ALLOWMULTISELECT : 0));
  d->SetTitle(title);
  if (filt) d->SetFileTypes(nfilt, filt);
  if (SUCCEEDED(d->Show(lui_window()))) {
    IShellItemArray* a = nullptr;
    if (SUCCEEDED(d->GetResults(&a))) {
      DWORD n = 0;
      a->GetCount(&n);
      for (DWORD i = 0; i < n; i++) {
        IShellItem* it = nullptr;
        PWSTR p = nullptr;
        if (SUCCEEDED(a->GetItemAt(i, &it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out.push_back(p); CoTaskMemFree(p); }
        if (it) it->Release();
      }
      a->Release();
    }
  }
  d->Release();
  return out;
}

// ------------------------------------------------------------------ importing (in the background; the timer shows the progress)
void importStart(const std::vector<std::wstring>& paths) {
  if (paths.empty() || !idle()) return;
  gImporting = true; gImportDone = false; gImportMB = 0;
  status("Importing the game's files ...");
  std::thread([paths] {
    gImportResult = f22imp::run(paths, gDir, &gImportMB);
    gImportDone = true;
  }).detach();
}
void importFinish() {
  gImporting = false; gImportDone = false;
  const f22imp::Result& r = gImportResult;
  if (!*r.error && (r.res || r.exe)) lui_set_str("gamedir", "");       // the copies next to the program are used from now on
  findGame();
  if (*r.error) {
    gStatus[0] = 0;
    lui_redraw();
    if (!getenv("F22_LAUNCHER_TEST")) lui_ask(r.error, MB_ICONERROR); else fprintf(stderr, "%s\n", r.error);
    return;
  }
  snprintf(gStatus, sizeof gStatus, "%s%s", T("The game's files were imported."), r.videos ? T(" The videos too.") : "");
  lui_redraw();
}
void importFiles() {
  static const COMDLG_FILTERSPEC f[] = {{L"F-22 Lightning II (CD image, zip, RESOURCE.RES, F22.EXE)", L"*.iso;*.bin;*.img;*.mdf;*.zip;RESOURCE.RES;F22.EXE;*.KDV"}, {L"*.*", L"*.*"}};
  importStart(pick(false, true, L"F-22 Lightning II: CD image / zip / RESOURCE.RES + F22.EXE", f, 2));
}
void importFolder() { importStart(pick(true, false, L"F-22 Lightning II: the CD or the installed game's folder", nullptr, 0)); }
void useFolder() {                                        // the game stays where it is
  auto v = pick(true, false, L"F-22 Lightning II: the game's folder (with F22.EXE and RESOURCE.RES)", nullptr, 0);
  if (v.empty()) return;
  std::wstring d = slash(v[0]);
  if (!f22imp::validRes(d + L"RESOURCE.RES") || !f22imp::validExe(d + L"F22.EXE")) {
    lui_ask("This folder does not hold the game's F22.EXE and RESOURCE.RES.", MB_ICONWARNING);
    return;
  }
  lui_set_str("gamedir", utf8(d).c_str());
  findGame();
  status("The game is used from the chosen folder");
}
// HD textures: PNG files (or a .zip of them) into the textures folder
void importTextures() {
  static const COMDLG_FILTERSPEC f[] = {{L"PNG / BMP / zip", L"*.png;*.bmp;*.zip"}};
  auto v = pick(false, true, L"Textures (PNG files with the original names)", f, 1);
  if (v.empty()) return;
  std::wstring dst = gDir + L"textures\\";
  CreateDirectoryW(dst.c_str(), nullptr);
  int n = 0;
  for (auto& p : v) {
    std::wstring name = p.substr(p.find_last_of(L"\\/") + 1), low = name;
    for (auto& c : low) c = wchar_t(towlower(c));
    if (low.size() > 4 && low.compare(low.size() - 4, 4, L".zip") == 0) {
      wchar_t sys[MAX_PATH];
      GetSystemDirectoryW(sys, MAX_PATH);
      std::wstring cmd = L"\"" + std::wstring(sys) + L"\\tar.exe\" -xf \"" + p + L"\" -C \"" + dst + L".\"";
      STARTUPINFOW si = {sizeof si};
      PROCESS_INFORMATION pi;
      if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dst.c_str(), &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 10 * 60 * 1000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        n++;
      }
      continue;
    }
    if (CopyFileW(p.c_str(), (dst + name).c_str(), FALSE)) n++;
  }
  if (n) { optSet(O_HD, 1); status("The textures were imported; they are used from the next start"); }
}

// ------------------------------------------------------------------ language: the files in lang\ ; f22native.ini language=<code>, empty = the system's
struct Lang { std::string code, name; };
std::vector<Lang> gLangList;
std::vector<const char*> gLangNames;
lui_item* gLangItem = nullptr;
void findIn(const std::string& folder) {
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA((folder + "\\*.txt").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    std::string f = fd.cFileName, code = f.substr(0, f.rfind('.'));
    if (code.size() > 12 || code == "template") continue;
    bool dup = false;
    for (auto& l : gLangList) if (l.code == code) dup = true;
    if (dup) continue;
    Lang l{code, code};
    FILE* in = fopen((folder + "\\" + f).c_str(), "rb");
    char line[300];
    while (in && fgets(line, sizeof line, in)) {               // its own name: the line  language => Magyar
      char* to = strstr(line, "=>");
      if (strncmp(line, "language", 8) || !to) continue;
      to += 2 + strspn(to + 2, " \t");
      to[strcspn(to, "\r\n")] = 0;
      if (*to) l.name = to;
      break;
    }
    if (in) fclose(in);
    gLangList.push_back(l);
  } while (FindNextFileA(h, &fd));
  FindClose(h);
}
void findLanguages() {
  gLangList = {{"", "System language"}, {"en", "English"}};
  findIn(gLangs);
  findIn(gLangs + "\\game");
  gLangNames.clear();
  for (auto& l : gLangList) gLangNames.push_back(l.name.c_str());
  if (gLangItem) { gLangItem->names = gLangNames.data(); gLangItem->n = int(gLangNames.size()); }
}
int getLanguage() {
  char c[16];
  lui_get_str("language", "", c, sizeof c);
  for (size_t i = 0; i < gLangList.size(); i++) if (gLangList[i].code == c) return int(i);
  return 0;
}
int gameTemplate(const std::string& file);
void ensureGameTexts(std::string code) {                   // lang\game\<code>.txt for the language in use, when it is not there yet
  if (code.empty() || code == "system") code = lang_system();
  if (code == "en" || code.size() > 12 || code.find_first_of("/\\:.") != std::string::npos) return;
  CreateDirectoryA(gLangs.c_str(), nullptr);
  CreateDirectoryA((gLangs + "\\game").c_str(), nullptr);
  std::string f = gLangs + "\\game\\" + code + ".txt";
  if (GetFileAttributesA(f.c_str()) == INVALID_FILE_ATTRIBUTES) gameTemplate(f);
}
void setLanguage(int i) {
  lui_set_str("language", gLangList[size_t(i)].code.c_str());
  ensureGameTexts(gLangList[size_t(i)].code);
  lang_load(gLangs.c_str(), gLangList[size_t(i)].code.c_str());
  gStatus[0] = 0;
  lui_redraw();
}

void writeLine(FILE* f, const char* en) { fprintf(f, "%s => %s\r\n", en, strcmp(T(en), en) ? T(en) : ""); }
int gameTemplate(const std::string& file) {
  FILE* f = fopen(file.c_str(), "wb");
  if (!f) return 1;
  fprintf(f, "# texts: game\r\n# Write the translations after the arrows, save it as UTF-8, name it after the language (de-game.txt, fr-game.txt ...)\r\n"
             "# and load it with the launcher's button. A line without a translation stays English.\r\nlanguage => \r\n\r\n");
  for (int i = 0; i < N_MESSAGES; i++) {
    if (GAME_MESSAGES[i][0] == '#') fprintf(f, "\r\n%s\r\n", GAME_MESSAGES[i]); else writeLine(f, GAME_MESSAGES[i]);
  }
  fclose(f);
  return 0;
}
void saveTexts(bool game) {
  wchar_t file[MAX_PATH];
  wcscpy(file, game ? L"xx-game.txt" : L"xx-launcher.txt");
  OPENFILENAMEW o = {sizeof o};
  lui_stop_countdown();
  o.hwndOwner = lui_window();
  o.lpstrFilter = L"*.txt\0*.txt\0";
  o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"txt";
  o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetSaveFileNameW(&o)) return;
  std::string f = ansi(file);
  int bad = game ? gameTemplate(f) : lui_template(f.c_str(), MORE_TEXTS, N_MORE);
  lui_ask(bad ? "The file could not be saved." : "The texts were saved.", bad ? MB_ICONERROR : MB_ICONINFORMATION);
}
void saveLauncherTexts() { saveTexts(false); }
void saveGameTexts() { saveTexts(true); }

struct Known { const char *code, *name; };
const Known KNOWN[] = {   // every ISO 639-1 language, by name
  {"ab", "Abkhazian"}, {"aa", "Afar"}, {"af", "Afrikaans"}, {"ak", "Akan"}, {"sq", "Albanian"}, {"am", "Amharic"}, {"ar", "Arabic"}, {"an", "Aragonese"},
  {"as", "Assamese"}, {"av", "Avaric"}, {"ay", "Aymara"}, {"az", "Azerbaijani"}, {"bm", "Bambara"}, {"ba", "Bashkir"}, {"eu", "Basque"}, {"be", "Belarusian"},
  {"bn", "Bengali"}, {"bh", "Bihari"}, {"bi", "Bislama"}, {"bs", "Bosnian"}, {"br", "Breton"}, {"bg", "Bulgarian"}, {"my", "Burmese"}, {"ca", "Catalan"},
  {"ch", "Chamorro"}, {"ce", "Chechen"}, {"ny", "Chichewa"}, {"zh", "Chinese"}, {"cu", "Church Slavic"}, {"cv", "Chuvash"}, {"kw", "Cornish"}, {"co", "Corsican"},
  {"cr", "Cree"}, {"hr", "Croatian"}, {"cs", "Czech"}, {"da", "Danish"}, {"dv", "Divehi"}, {"nl", "Dutch"}, {"dz", "Dzongkha"}, {"eo", "Esperanto"},
  {"et", "Estonian"}, {"ee", "Ewe"}, {"fo", "Faroese"}, {"fj", "Fijian"}, {"fi", "Finnish"}, {"fr", "French"}, {"ff", "Fulah"}, {"gl", "Galician"},
  {"lg", "Ganda"}, {"ka", "Georgian"}, {"de", "German"}, {"el", "Greek"}, {"gn", "Guarani"}, {"gu", "Gujarati"}, {"ht", "Haitian Creole"}, {"ha", "Hausa"},
  {"he", "Hebrew"}, {"hi", "Hindi"}, {"ho", "Hiri Motu"}, {"hu", "Hungarian"}, {"is", "Icelandic"}, {"io", "Ido"}, {"ig", "Igbo"}, {"id", "Indonesian"},
  {"ia", "Interlingua"}, {"ie", "Interlingue"}, {"iu", "Inuktitut"}, {"ik", "Inupiaq"}, {"ga", "Irish"}, {"it", "Italian"}, {"ja", "Japanese"}, {"jv", "Javanese"},
  {"kl", "Kalaallisut"}, {"kn", "Kannada"}, {"kr", "Kanuri"}, {"ks", "Kashmiri"}, {"kk", "Kazakh"}, {"km", "Khmer"}, {"ki", "Kikuyu"}, {"rw", "Kinyarwanda"},
  {"rn", "Kirundi"}, {"kv", "Komi"}, {"kg", "Kongo"}, {"ko", "Korean"}, {"kj", "Kuanyama"}, {"ku", "Kurdish"}, {"ky", "Kyrgyz"}, {"lo", "Lao"},
  {"la", "Latin"}, {"lv", "Latvian"}, {"li", "Limburgish"}, {"ln", "Lingala"}, {"lt", "Lithuanian"}, {"lu", "Luba-Katanga"}, {"lb", "Luxembourgish"}, {"mk", "Macedonian"},
  {"mg", "Malagasy"}, {"ms", "Malay"}, {"ml", "Malayalam"}, {"mt", "Maltese"}, {"gv", "Manx"}, {"mi", "Maori"}, {"mr", "Marathi"}, {"mh", "Marshallese"},
  {"mn", "Mongolian"}, {"na", "Nauru"}, {"nv", "Navajo"}, {"ng", "Ndonga"}, {"ne", "Nepali"}, {"nd", "North Ndebele"}, {"se", "Northern Sami"}, {"no", "Norwegian"},
  {"nb", "Norwegian Bokmal"}, {"nn", "Norwegian Nynorsk"}, {"oc", "Occitan"}, {"or", "Odia"}, {"oj", "Ojibwa"}, {"om", "Oromo"}, {"os", "Ossetian"}, {"pi", "Pali"},
  {"ps", "Pashto"}, {"fa", "Persian"}, {"pl", "Polish"}, {"pt", "Portuguese"}, {"pa", "Punjabi"}, {"qu", "Quechua"}, {"ro", "Romanian"}, {"rm", "Romansh"},
  {"ru", "Russian"}, {"sm", "Samoan"}, {"sg", "Sango"}, {"sa", "Sanskrit"}, {"sc", "Sardinian"}, {"gd", "Scottish Gaelic"}, {"sr", "Serbian"}, {"sn", "Shona"},
  {"ii", "Sichuan Yi"}, {"sd", "Sindhi"}, {"si", "Sinhala"}, {"sk", "Slovak"}, {"sl", "Slovenian"}, {"so", "Somali"}, {"nr", "South Ndebele"}, {"st", "Southern Sotho"},
  {"es", "Spanish"}, {"su", "Sundanese"}, {"sw", "Swahili"}, {"ss", "Swati"}, {"sv", "Swedish"}, {"tl", "Tagalog"}, {"ty", "Tahitian"}, {"tg", "Tajik"},
  {"ta", "Tamil"}, {"tt", "Tatar"}, {"te", "Telugu"}, {"th", "Thai"}, {"bo", "Tibetan"}, {"ti", "Tigrinya"}, {"to", "Tongan"}, {"ts", "Tsonga"},
  {"tn", "Tswana"}, {"tr", "Turkish"}, {"tk", "Turkmen"}, {"tw", "Twi"}, {"uk", "Ukrainian"}, {"ur", "Urdu"}, {"ug", "Uyghur"}, {"uz", "Uzbek"},
  {"ve", "Venda"}, {"vi", "Vietnamese"}, {"vo", "Volapuk"}, {"wa", "Walloon"}, {"cy", "Welsh"}, {"fy", "Western Frisian"}, {"wo", "Wolof"}, {"xh", "Xhosa"},
  {"yi", "Yiddish"}, {"yo", "Yoruba"}, {"za", "Zhuang"}, {"zu", "Zulu"}};
std::vector<std::string> gAddText;
std::vector<const char*> gAddNames;
void nameIn(const std::string& file, const std::string& name) {   // "language => " becomes "language => Name"
  std::ifstream in(file, std::ios::binary);
  std::string b((std::istreambuf_iterator<char>(in)), {});
  in.close();
  size_t p = b.find("language => \r\n");
  if (p == std::string::npos) return;
  b.insert(p + 12, name);
  std::ofstream(file, std::ios::binary | std::ios::trunc) << b;
}
void addLanguage(int i) {
  if (i < 1) return;
  std::string code = i == 1 ? lang_system() : KNOWN[i - 2].code, name = code;
  for (auto& k : KNOWN) if (code == k.code) name = k.name;
  if (code == "en") return;
  char q[300];
  snprintf(q, sizeof q, "%s: %s (%s)?", T("Add this language and switch to it"), name.c_str(), code.c_str());
  if (lui_ask(q, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  CreateDirectoryA(gLangs.c_str(), nullptr);
  CreateDirectoryA((gLangs + "\\game").c_str(), nullptr);
  std::string f = gLangs + "\\" + code + ".txt", g = gLangs + "\\game\\" + code + ".txt";
  if (GetFileAttributesA(f.c_str()) == INVALID_FILE_ATTRIBUTES) { lui_template(f.c_str(), MORE_TEXTS, N_MORE); nameIn(f, name); }
  if (GetFileAttributesA(g.c_str()) == INVALID_FILE_ATTRIBUTES) { gameTemplate(g); nameIn(g, name); }
  findLanguages();
  for (size_t k = 0; k < gLangList.size(); k++) if (gLangList[k].code == code) setLanguage(int(k));
  snprintf(gStatus, sizeof gStatus, "%s: %s", T("Language added; its files are in the lang folder"), name.c_str());
  lui_redraw();
}
void fillAddNames() {
  std::string sys = lang_system(), sn = sys;
  for (auto& k : KNOWN) if (sys == k.code) sn = k.name;
  gAddText = {"Choose ...", sn + " (" + sys + ")"};
  for (auto& k : KNOWN) gAddText.push_back(std::string(k.name) + " (" + k.code + ")");
  gAddNames.clear();
  for (auto& s : gAddText) gAddNames.push_back(s.c_str());
}
int addGet() { return 0; }
int importTexts(const std::string& file) {               // de-launcher.txt / de-game.txt / de.txt; its first line says which
  std::string name = file.substr(file.find_last_of("\\/") + 1);
  size_t c = strspn(name.c_str(), "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
  if (c < 2 || c > 3 || !name.compare(0, 2, "xx")) return 0;
  std::string code = name.substr(0, c);
  for (auto& ch : code) ch = char(tolower(static_cast<unsigned char>(ch)));
  std::ifstream in(file, std::ios::binary);
  std::string b((std::istreambuf_iterator<char>(in)), {});
  if (b.find("=>") == std::string::npos) return 0;
  size_t t = b.find("texts:");
  bool game = t != std::string::npos ? !b.compare(t + 6, 5, " game") : name.find("game") != std::string::npos;
  CreateDirectoryA(gLangs.c_str(), nullptr);
  CreateDirectoryA((gLangs + "\\game").c_str(), nullptr);
  std::string to = gLangs + (game ? "\\game\\" : "\\") + code + ".txt";
  if (!CopyFileA(file.c_str(), to.c_str(), FALSE)) return 0;
  findLanguages();
  for (size_t i = 0; i < gLangList.size(); i++) if (gLangList[i].code == code) setLanguage(int(i));
  return 1;
}
void loadTexts() {
  wchar_t file[MAX_PATH] = L"";
  OPENFILENAMEW o = {sizeof o};
  lui_stop_countdown();
  o.hwndOwner = lui_window();
  o.lpstrFilter = L"*.txt\0*.txt\0";
  o.lpstrFile = file; o.nMaxFile = MAX_PATH;
  o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetOpenFileNameW(&o)) return;
  int ok = importTexts(ansi(file));
  lui_ask(ok ? "The translation was loaded." : "This is not a translation. The name of the file has to start with the code of the language (de-launcher.txt, de-game.txt).",
          ok ? MB_ICONINFORMATION : MB_ICONERROR);
}

// ------------------------------------------------------------------ Original, reset
struct Add { const char* key; int original; };
const Add ADDITIONS[] = {{"fps", 0}, {"shadows", 0}, {"sunsoft", 0}, {"ils", 0}, {"msglog", 0}, {"taxisteer", 0}, {"hudkeys", 0}, {"cheat", 0}, {"aivm", 1}};
void original() {
  for (auto& a : ADDITIONS) lui_set(a.key, a.original);
  optSet(O_HD, 0);
  optSet(O_GEFF, 0);
  lui_stop_countdown();
  status("Original settings: every addition is switched off");
}
void resetAll() {
  lui_stop_countdown();
  if (lui_ask("Set everything back to its default, the keys and controller buttons too?", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  lui_reset();
  for (int i = 0; i < N_OPT; i++) gOpt[i] = OPT_DEF[i];
  saveOpt();
  gCfg.defaults();
  saveInput();
  lui_redraw();
}

// ------------------------------------------------------------------ the timer: background jobs
void timer() {
  if (gImporting) {
    if (gImportDone) importFinish();
    else { snprintf(gStatus, sizeof gStatus, "%s %d MB", T("Importing the game's files ..."), gImportMB.load()); lui_redraw(); }
  }
  if (gProc && WaitForSingleObject(gProc, 0) == WAIT_OBJECT_0) {
    DWORD rc = 1;
    GetExitCodeProcess(gProc, &rc);
    CloseHandle(gProc);
    gProc = nullptr;
    gStatus[0] = 0;
    if (gJob == J_TUNE) tuneResult();
    else if (gJob == J_BENCH) readBench();
    else if (gJob == J_DUMP) {
      if (rc == 0) { status("The textures are in the textures folder as PNG files"); openTextures(); }
      else status("The texture export failed (see dumptex.txt)");
    }
    gJob = J_NONE;
    lui_redraw();
  }
}

// ------------------------------------------------------------------ the pages
const char* const WINDOW_FULL[] = {"Window", "Fullscreen"};
const char* const HIGH_LOW[] = {"Low", "High"};
const char* const AUTOS[] = {"Off", "3", "5", "10", "15", "20", "30", "60"};
const int AUTO_V[] = {0, 3, 5, 10, 15, 20, 30, 60};
const char* const TARGETS[] = {"30", "60", "75", "90", "120", "144", "165", "240"};
const int TARGET_V[] = {30, 60, 75, 90, 120, 144, 165, 240};

lui_item item(lui_type t, const char* label, const char* help = nullptr, const char* key = nullptr, int def = 0) {
  lui_item it;
  std::memset(&it, 0, sizeof it);
  it.type = t; it.label = label; it.help = help; it.key = key; it.def = def;
  return it;
}
lui_item toggle(const char* label, const char* help, const char* key, int def) { return item(LUI_TOGGLE, label, help, key, def); }
lui_item own(lui_item i, int arg, int (*g)(int), void (*s)(int, int)) { i.arg = arg; i.geti = g; i.seti = s; return i; }
lui_item slider(const char* label, const char* help, int arg, int (*g)(int), void (*s)(int, int), int def, int mn, int mx, int step, const char* unit) {
  lui_item i = own(item(LUI_SLIDER, label, help, nullptr, def), arg, g, s);
  i.min = mn; i.max = mx; i.step = step; i.unit = unit;
  return i;
}
lui_item seg(const char* label, const char* help, const char* key, int def, const char* const* names, const int* values, int n) {
  lui_item i = item(LUI_SEG, label, help, key, def);
  i.names = names; i.values = values; i.n = n;
  return i;
}
lui_item drop(const char* label, const char* help, const char* const* names, int n) {
  lui_item i = item(LUI_DROP, label, help);
  i.names = names; i.n = n;
  return i;
}
lui_item button(const char* label, const char* help, void (*a)(), int (*en)() = nullptr) {
  lui_item i = item(LUI_BUTTON, label, help);
  i.action = a; i.enabled = en; i.half = 1;
  return i;
}
lui_item note(const char* (*t)()) { lui_item i = item(LUI_NOTE, ""); i.text = t; return i; }
lui_item half(lui_item i) { i.half = 1; return i; }
const char* noText() { return ""; }
const char* keysNote() { return "Click, then press a key. Right click: no key. The keys not listed keep their original job."; }
const char* ownNote() { return "Nothing of the game is included; your own files are only read."; }

std::vector<lui_item> gDisplay, gSound, gKeys, gPad, gGame, gLanguage, gFiles;
std::vector<lui_page> gPages;

void bindings(std::vector<lui_item>& v, lui_type t, const char* help, const char* (*text)(int), void (*bind)(int, int, int)) {
  for (int a = 0; a < inp::N_ACT; a++) {
    lui_item i = item(t, inp::ACT[a].label, help);
    i.arg = a; i.texti = text; i.bind = bind; i.half = 1;
    v.push_back(i);
  }
  if (inp::N_ACT % 2) v.push_back(half(item(LUI_NOTE, "")));
}
const char* const AXIS_LABEL[inp::N_AX] = {"Pitch axis", "Roll axis", "Rudder axis", "Throttle axis"};
void axes(std::vector<lui_item>& v, bool joy) {
  for (int r = 0; r < inp::N_AX; r++) {
    lui_item i = joy ? drop(AXIS_LABEL[r], "Which axis of the joystick does it.", inp::JOY_AX_NAME, inp::N_JOYAX)
                     : drop(AXIS_LABEL[r], "Which stick or trigger of the controller does it.", inp::PAD_AX_NAME, inp::N_PADAX);
    v.push_back(half(own(i, (joy ? 100 : 0) + r, axisGet, axisSet)));
    v.push_back(half(own(toggle("Invert", "The other way round.", nullptr, 0), (joy ? 1100 : 1000) + r, axisGet, axisSet)));
  }
}

void buildPages() {
  gDisplay = {
    own(seg("Mode", "Alt+Enter switches in the game (F11 too, in the menus).", nullptr, 0, WINDOW_FULL, nullptr, 2), O_FULL, optGet, optSet),
    [] { lui_item i = drop("Window size", "The size of the game's window; full screen always uses the whole monitor.", gSizeNames, gNSizes);
         i.get = getSize; i.set = setSize; i.enabled = isWindow; return i; }(),
    toggle("Show FPS", "Frames per second in the corner. In the game: Ctrl+F11.", "fps", 0),
    slider("Terrain detail distance", "As far as the terrain is drawn in detail (the game's OPTIONS screen).", O_TEX, optGet, optSet, 100, 0, 100, 5, "%"),
    own(seg("Sky", "High: the textured sky of the original (the game's OPTIONS screen).", nullptr, 1, HIGH_LOW, nullptr, 2), O_SKY, optGet, optSet),
    own(toggle("HD textures", "Addition: the textures smoothed to twice their size, or your own ones from the textures folder.", nullptr, 0), O_HD, optGet, optSet),
    toggle("Shadows of the aircraft", "Addition: the models cast a shadow on the ground (the original has only the terrain's).", "shadows", 1),
    toggle("Soft edge of the sun", "Addition: the sun's hard palette edge is faded.", "sunsoft", 1),
    own(toggle("Blackout and redout", "Addition: the picture darkens or reddens under high G (the game's OPTIONS 2 screen).", nullptr, 1), O_GEFF, optGet, optSet),
  };
  gSound = {
    slider("Sound effects", "The game's OPTIONS screen.", O_SFX, optGet, optSet, 100, 0, 100, 5, "%"),
    slider("Music", "The game's OPTIONS screen.", O_MUSIC, optGet, optSet, 80, 0, 100, 5, "%"),
  };
  gKeys = {note(keysNote)};
  bindings(gKeys, LUI_KEY, "Click, then press the key. Right click: no key.", keyText, bindKey);
  for (const char* t : {"Ctrl+F11: FPS", "Alt+Enter: fullscreen (F11 in the menus)", "Ctrl+F12: screenshot (F12 in the menus)", ", / .: HUD brightness",
                        "F9 - F12: time compression", "Ctrl+C / E / P / F / M: wingman", "Ctrl+arrows: look around", "Alt+W: view back to default",
                        "Ctrl+F9: cheat on / off", "Esc: end of the mission"})
    gKeys.push_back(half(item(LUI_NOTE, t)));
  gPad = {note(padNote),
          half(own(toggle("Use the game controller", "An Xbox (XInput) controller.", nullptr, 1), 0, cfgGet, cfgSet)),
          half(own(toggle("Use the joystick", "Any Windows joystick.", nullptr, 1), 1, cfgGet, cfgSet))};
  axes(gPad, false);
  gPad.push_back(slider("Dead zone (controller)", "The part around the middle where the sticks do nothing.", 2, cfgGet, cfgSet, 24, 0, 60, 2, "%"));
  bindings(gPad, LUI_PAD, "Click (A), then press the controller button.", padText, bindPad);
  gPad.push_back(note(joyNote));
  axes(gPad, true);
  gPad.push_back(slider("Dead zone (joystick)", "The part around the middle where the stick does nothing.", 3, cfgGet, cfgSet, 8, 0, 60, 2, "%"));
  bindings(gPad, LUI_JOY, "Click, then press the joystick button.", joyText, bindJoy);
  gGame = {
    toggle("Original AI scripts", "On: the enemy and the wingmen fly by the original game's own scripts. Off: the port's simpler AI.", "aivm", 1),
    toggle("Intro videos", "The videos before the main menu (when they are imported).", "intro", 1),
    toggle("Cheat: invulnerable", "Addition: the own aircraft takes no damage. In the game: Ctrl+F9.", "cheat", 0),
    toggle("ILS landing aid", "Addition: localizer and glide slope bars on the HUD with the gear down.", "ils", 1),
    toggle("Message log on the top display", "Addition: the cockpit's top display repeats the messages.", "msglog", 1),
    toggle("Steer on the ground with the stick", "Addition: while taxiing the stick turns the nose wheel too.", "taxisteer", 1),
    toggle("HUD brightness keys", "Addition: , and . change the HUD's brightness.", "hudkeys", 1),
    seg("Start by itself after (s)", "Seconds without any input.", "autostart", 10, AUTOS, AUTO_V, 8),
    seg("Target FPS", "What the button below aims at.", "targetfps", 60, TARGETS, TARGET_V, 8),
    button("Tune the settings to it", "Tries the settings one after the other and keeps the finest that holds the target (about a minute).", tune, ready),
    button("Run benchmark", "The same flight at full speed, with the settings chosen here; average and slowest 1%.", benchmark, ready),
    button("Original", "Switches every addition off: HD textures, shadows, ILS, cheat, FPS ...", original),
    button("Reset all settings", "Everything back to its default, the keys and buttons too.", resetAll),
    button("Export the textures", "Saves every original texture as a PNG file into the textures folder, to be edited.", dumpTextures, ready),
    button("Import textures (HD)", "Your edited PNG files (or a .zip of them) into the textures folder; HD textures is switched on.", importTextures, idle),
    button("Open the textures folder", "PNG files with the original names replace the game's textures.", openTextures),
    button("Open screenshots folder", "Ctrl+F12 in the game (F12 in the menus) saves the picture there.", openShots),
    button("Open the manual", "All the keys, the additions and how to switch them off (manual.html).", openManual),
    note(benchNote),
  };
  gLanguage = {
    [] { lui_item i = drop("Language", "Language of the launcher and of the game.", gLangNames.data(), int(gLangNames.size())); i.get = getLanguage; i.set = setLanguage; return i; }(),
    [] { lui_item i = drop("Add a language", "The Windows language is the first choice. Both text files are written to the lang folder, ready to translate.",
                           gAddNames.data(), int(gAddNames.size()));
         i.get = addGet; i.set = addLanguage; return i; }(),
    button("Save the launcher's texts", "All the texts of this window, for translating.", saveLauncherTexts),
    button("Save the game's texts", "The texts the game shows, for translating.", saveGameTexts),
    button("Load a translated file", "Its name tells the language: de-launcher.txt, de-game.txt.", loadTexts),
  };
  gFiles = {
    note(filesNote),
    button("Import from a CD image, zip or files", "The CD's image (.iso, .bin), a .zip, or RESOURCE.RES and F22.EXE. The CD alone is enough, its videos come too.", importFiles, idle),
    button("Import from a folder", "The CD (its drive or a copy of it) or the installed game's folder.", importFolder, idle),
    button("Use the game where it is", "Choose the installed game's folder; nothing is copied.", useFolder, idle),
    half(item(LUI_NOTE, "")),
    note(ownNote),
  };
  gPages = {{"Display", gDisplay.data(), int(gDisplay.size())}, {"Sound", gSound.data(), int(gSound.size())},
            {"Keyboard and mouse", gKeys.data(), int(gKeys.size())}, {"Controller", gPad.data(), int(gPad.size())},
            {"Game", gGame.data(), int(gGame.size())}, {"Language", gLanguage.data(), int(gLanguage.size())},
            {"Game files", gFiles.data(), int(gFiles.size())}};
  gLangItem = &gLanguage[0];
}

}  // namespace

// texts that are not in the tables above, for the translators' template (f22native.exe --launcher --template)
const char* const MORE_TEXTS[] = {
  "1996 - native rewrite for Windows", "Ready to play", "The game's files are missing: import them on the Game files page",
  "F22.EXE and RESOURCE.RES are not here yet. Import them from your CD, its image or your installed game.", "F22.EXE and RESOURCE.RES are here.",
  "The videos are here too.", "No videos (optional): they are on the CD.", "The game could not be started.",
  "The benchmark has not been run yet", "Last benchmark", "Benchmark is running ...", "Measuring the settings ...", "Saving the textures ... (a minute)",
  "Set", "The target cannot be reached; the fastest is set", "HD textures", "terrain detail", "sky", "shadows", "on", "off",
  "The textures are in the textures folder as PNG files", "The texture export failed (see dumptex.txt)",
  "The textures were imported; they are used from the next start", "manual.html is not next to the program.",
  "Importing the game's files ...", "The game's files were imported.", " The videos too.", "The game is used from the chosen folder",
  "This folder does not hold the game's F22.EXE and RESOURCE.RES.", "No F-22 Lightning II files were found in what you chose.",
  "This F22.EXE cannot be used (another release, or damaged).", "This RESOURCE.RES cannot be used (damaged, or not from F-22 Lightning II).",
  "F22.EXE is still missing. It is in the installed game's folder, and on the CD (inside NOVA\\RESOURCE.RES).",
  "RESOURCE.RES is still missing. It is in the installed game's folder, and on the CD (inside NOVA\\RESOURCE.RES).", "The files could not be written.",
  "Original settings: every addition is switched off", "Set everything back to its default, the keys and controller buttons too?",
  "No game controller found (it can be connected at any time)", "Connected", "No joystick found", "Joystick", "System language", "English",
  "Choose ...", "Add this language and switch to it", "Language added; its files are in the lang folder", "The texts were saved.",
  "The file could not be saved.", "The translation was loaded.",
  "This is not a translation. The name of the file has to start with the code of the language (de-launcher.txt, de-game.txt).",
  "Press the joystick button. Esc leaves it as it was.", "Click, then press a key. Right click: no key. The keys not listed keep their original job.",
  "Nothing of the game is included; your own files are only read."};
const int N_MORE = int(sizeof MORE_TEXTS / sizeof MORE_TEXTS[0]);
// what the port itself writes over the game's picture (osd.cpp, main.cpp, the touch controls)
const char* const GAME_MESSAGES[] = {
  "# messages of the port", "FPS on", "FPS off", "Cheat on: invulnerable", "Cheat off", "Screenshot saved", "Screenshot could not be saved",
  "Benchmark", "average", "slowest 1%", "Measuring the settings",
  "# touch controls (Android)", "Fire", "Weapon", "Air", "Ground", "Nearest", "Goals", "Eject", "Gear", "Flaps", "Brake", "CM", "Radar", "View",
  "AP", "Level", "Pause", "End", "Done", "Default", "Drag the buttons where you want them", "- and +: the size of the one touched last"};
const int N_MESSAGES = int(sizeof GAME_MESSAGES / sizeof GAME_MESSAGES[0]);

int launcherMain() {
  wchar_t self[MAX_PATH];
  GetModuleFileNameW(nullptr, self, MAX_PATH);
  gDir = self;
  gDir = gDir.substr(0, gDir.find_last_of(L"\\/") + 1);
  gDirA = ansi(gDir);
  SetCurrentDirectoryW(gDir.c_str());
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  gIni = gDirA + "f22native.ini";
  gLangs = gDirA + "lang";
  gScene = gDirA + "data\\launcher_scene.bmp";
  gLogo = gDirA + "data\\launcher_logo.bmp";
  {                                                      // the settings of the earlier, separate launcher (f22launcher.ini), once
    std::string old = gDirA + "f22launcher.ini";
    if (GetFileAttributesA(gIni.c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesA(old.c_str()) != INVALID_FILE_ATTRIBUTES) {
      char b[MAX_PATH * 3];
      int w = 0, h = 0;
      GetPrivateProfileStringA("launcher", "gamedir", "", b, sizeof b, old.c_str());
      if (b[0]) WritePrivateProfileStringA("f22", "gamedir", utf8(std::wstring(b, b + strlen(b))).c_str(), gIni.c_str());
      GetPrivateProfileStringA("launcher", "size", "", b, sizeof b, old.c_str());
      if (std::sscanf(b, "%d x %d", &w, &h) == 2) { WritePrivateProfileStringA("f22", "width", std::to_string(w).c_str(), gIni.c_str()); WritePrivateProfileStringA("f22", "height", std::to_string(h).c_str(), gIni.c_str()); }
      WritePrivateProfileStringA("f22", "intro", GetPrivateProfileIntA("launcher", "skipintro", 0, old.c_str()) ? "0" : "1", gIni.c_str());
      WritePrivateProfileStringA("f22", "aivm", GetPrivateProfileIntA("launcher", "aivm", 1, old.c_str()) ? "1" : "0", gIni.c_str());
    }
  }
  loadOpt();
  gCfg.load(inputPath());
  gJoy.init(gCfg.joyIgnoreXInput != 0);
  fillSizes();
  fillAddNames();
  readBench();
  static lui_app app;
  std::memset(&app, 0, sizeof app);
  app.title = "F-22 Lightning II"; app.subtitle = "1996 - native rewrite for Windows";
  app.accent = RGB(240, 150, 40);
  app.ini = gIni.c_str(); app.section = "f22";
  app.scene = gScene.c_str(); app.logo = gLogo.c_str();
  app.ready = ready; app.status = statusText; app.play = play; app.timer = timer;
  app.version = version_text; app.test_env = "F22_LAUNCHER_TEST"; app.joy_pressed = joyPressed;
  lui_use(&app);                                         // the settings work from here on
  findGame();
  findLanguages();
  buildPages();
  findLanguages();
  app.pages = gPages.data(); app.npages = int(gPages.size()); app.first_page = gGameOk ? 0 : int(gPages.size()) - 1;
  lui_use(&app);
  char code[16];
  lui_get_str("language", "", code, sizeof code);
  ensureGameTexts(code);
  lang_load(gLangs.c_str(), code);
  for (int i = 1; i < __argc; i++) {
    std::string a = __argv[i];
    if (a == "--template") return lui_template((gLangs + "\\template.txt").c_str(), MORE_TEXTS, N_MORE);
    if (a == "--game-template" && i + 1 < __argc) return gameTemplate(__argv[i + 1]);
    if (a == "--import-texts" && i + 1 < __argc) return !importTexts(__argv[i + 1]);
    if (a == "--import") {                               // tests: f22native.exe --launcher --import <paths...>
      std::vector<std::wstring> v;
      for (int k = i + 1; k < __argc; k++) v.push_back(wide(__argv[k]));
      f22imp::Result r = f22imp::run(v, gDir, nullptr);
      FILE* lg = fopen((gDirA + "import.txt").c_str(), "w");
      if (lg) { fprintf(lg, "exe %d res %d videos %d: %s\n", r.exe, r.res, r.videos, *r.error ? r.error : "ok"); fclose(lg); }
      return *r.error ? 1 : 0;
    }
  }
  int rc = lui_run();
  CoUninitialize();
  return rc;
}
