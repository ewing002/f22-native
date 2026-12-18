// Android port: the small part of the Win32 API the game uses, implemented on top of NativeActivity / EGL
// (android/winshim.cpp, android/android_main.cpp). The game code stays the same; only a few places check __ANDROID__.
#pragma once
#ifdef __ANDROID__
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <unistd.h>

#define WINAPI
#define CALLBACK
#define MAX_PATH 1024
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu
typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef uint8_t BYTE;
typedef int BOOL;
typedef unsigned int UINT;
typedef int32_t LONG;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t LRESULT;
typedef uintptr_t DWORD_PTR;
typedef void* HANDLE;
typedef void* HWND;
typedef void* HDC;
typedef void* HGLRC;
typedef void* HINSTANCE;
typedef void* HMODULE;
typedef void* HCURSOR;
typedef const char* LPCSTR;
typedef char* LPSTR;
typedef const wchar_t* LPCWSTR;
#define TRUE 1
#define FALSE 0
#define LOWORD(l) (uint16_t((l) & 0xFFFF))
#define HIWORD(l) (uint16_t(((l) >> 16) & 0xFFFF))

// window messages (only those the game handles)
enum { WM_SIZE = 5, WM_CLOSE = 0x10, WM_SETCURSOR = 0x20, WM_KEYDOWN = 0x100, WM_CHAR = 0x102, WM_SYSKEYDOWN = 0x104,
       WM_MOUSEMOVE = 0x200, WM_LBUTTONDOWN = 0x201, WM_LBUTTONUP = 0x202, WM_QUIT = 0x12, PM_REMOVE = 1, HTCLIENT = 1 };
struct MSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; };
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);

// virtual keys
enum { VK_BACK = 8, VK_TAB = 9, VK_RETURN = 13, VK_SHIFT = 16, VK_CONTROL = 17, VK_MENU = 18, VK_PAUSE = 19, VK_ESCAPE = 27, VK_SPACE = 32,
       VK_PRIOR = 33, VK_NEXT = 34, VK_END = 35, VK_HOME = 36, VK_LEFT = 37, VK_UP = 38, VK_RIGHT = 39, VK_DOWN = 40, VK_INSERT = 45,
       VK_DELETE = 46, VK_F1 = 0x70, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12,
       VK_OEM_1 = 0xBA, VK_OEM_PLUS = 0xBB, VK_OEM_COMMA = 0xBC, VK_OEM_MINUS = 0xBD, VK_OEM_PERIOD = 0xBE, VK_OEM_2 = 0xBF, VK_OEM_3 = 0xC0,
       VK_OEM_4 = 0xDB, VK_OEM_5 = 0xDC, VK_OEM_6 = 0xDD, VK_OEM_7 = 0xDE };

DWORD GetTickCount();
void Sleep(DWORD ms);
short GetAsyncKeyState(int vk);
short GetKeyState(int vk);
HWND GetForegroundWindow();
int MessageBoxA(HWND, const char* text, const char* caption, UINT);
int MessageBoxW(HWND, const wchar_t* text, const wchar_t* caption, UINT);
#define MB_ICONERROR 0x10
void ExitProcess(UINT code);
bool PeekMessageW(MSG* m, HWND, UINT, UINT, UINT);
inline bool TranslateMessage(const MSG*) { return true; }
LRESULT DispatchMessageW(const MSG* m);
inline LRESULT DefWindowProcW(HWND, UINT, WPARAM, LPARAM) { return 0; }
inline void SetCapture(HWND) {}
inline void ReleaseCapture() {}
inline void SetCursor(HCURSOR) {}
void SwapBuffers(HDC);
DWORD GetModuleFileNameA(HMODULE, char* buf, DWORD n);
DWORD GetModuleFileNameW(HMODULE, wchar_t* buf, DWORD n);
bool DeleteFileW(const wchar_t* p);
DWORD GetFileAttributesW(const wchar_t* p);
int _mkdir(const char* p);
void androidRegisterWndProc(WNDPROC p);
int androidWidth();                  // 0: no surface (the app is in the background)

// the app's files directory (RESOURCE.RES, F22.EXE, saves, ini) and path helpers: the game builds paths with a backslash
std::string androidFilesDir();
std::string androidFixPath(const std::string& p);
FILE* f22_fopen(const char* path, const char* mode);
namespace std { using ::f22_fopen; }
#define fopen f22_fopen
extern int __argc;
extern char** __argv;
#endif
