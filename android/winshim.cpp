// Android port: Win32 shim (see winshim.h)
#ifdef __ANDROID__
#include "winshim.h"

#include <android/log.h>
#include <EGL/egl.h>
#include <sys/stat.h>
#include <time.h>

#include <cerrno>
#include <chrono>
#include <thread>

#include "android_main.h"

AndroidInput gAI;
int __argc = 0;
char** __argv = nullptr;
static WNDPROC gProc = nullptr;
static std::string gFiles;

void androidRegisterWndProc(WNDPROC p) { gProc = p; }
void androidSetFilesDir(const std::string& d) { gFiles = d; }
std::string androidFilesDir() { return gFiles; }

std::string androidFixPath(const std::string& p) {
  std::string s = p;
  for (char& c : s) if (c == '\\') c = '/';
  return s;
}
#undef fopen
FILE* f22_fopen(const char* path, const char* mode) { return std::fopen(androidFixPath(path).c_str(), mode); }

DWORD GetTickCount() {
  timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
  return DWORD(ts.tv_sec * 1000ull + ts.tv_nsec / 1000000ull);
}
void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
short GetAsyncKeyState(int vk) { return (vk >= 0 && vk < 256 && gAI.keys[vk]) ? short(0x8000) : 0; }
short GetKeyState(int vk) { return GetAsyncKeyState(vk); }
HWND GetForegroundWindow() { return reinterpret_cast<HWND>(1); }

int MessageBoxA(HWND, const char* text, const char* caption, UINT) {
  __android_log_print(ANDROID_LOG_ERROR, "F22", "%s: %s", caption ? caption : "", text ? text : "");
  return 0;
}
int MessageBoxW(HWND h, const wchar_t* text, const wchar_t* caption, UINT f) {
  std::string t, c;
  for (const wchar_t* p = text; p && *p; p++) t += *p < 128 ? char(*p) : '?';
  for (const wchar_t* p = caption; p && *p; p++) c += *p < 128 ? char(*p) : '?';
  return MessageBoxA(h, t.c_str(), c.c_str(), f);
}
void ExitProcess(UINT code) { androidFinish(); _exit(int(code)); }

void androidPost(UINT msg, WPARAM wp, LPARAM lp) {
  std::lock_guard<std::mutex> g(gAI.mu);
  gAI.queue.push_back({reinterpret_cast<HWND>(1), msg, wp, lp, GetTickCount()});
}
void androidPollEvents();   // android_main.cpp: process the looper (events, lifecycle)
bool PeekMessageW(MSG* m, HWND, UINT, UINT, UINT) {
  androidPollEvents();
  std::lock_guard<std::mutex> g(gAI.mu);
  if (gAI.queue.empty()) return false;
  *m = gAI.queue.front(); gAI.queue.pop_front();
  return true;
}
LRESULT DispatchMessageW(const MSG* m) { return gProc ? gProc(m->hwnd, m->message, m->wParam, m->lParam) : 0; }

DWORD GetModuleFileNameA(HMODULE, char* buf, DWORD n) {
  std::string p = gFiles + "/f22native.exe";   // the game finds RESOURCE.RES, the saves and the ini next to "the program"
  std::snprintf(buf, n, "%s", p.c_str());
  return DWORD(p.size());
}
DWORD GetModuleFileNameW(HMODULE, wchar_t* buf, DWORD n) {
  std::string p = gFiles + "/f22native.exe";
  DWORD i = 0;
  for (; i + 1 < n && i < p.size(); i++) buf[i] = wchar_t(uint8_t(p[i]));
  buf[i] = 0;
  return i;
}
static std::string narrow(const wchar_t* w) { std::string s; for (; *w; w++) s += char(*w < 128 ? *w : '?'); return s; }
bool DeleteFileW(const wchar_t* p) { return std::remove(narrow(p).c_str()) == 0; }
DWORD GetFileAttributesW(const wchar_t* p) { struct stat st; return stat(narrow(p).c_str(), &st) == 0 ? 0 : INVALID_FILE_ATTRIBUTES; }
int _mkdir(const char* p) { return mkdir(androidFixPath(p).c_str(), 0775); }
#endif
