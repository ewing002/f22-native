// See f22import.h.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "f22import.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <memory>

#include "../sim.h"

namespace f22imp {
namespace {

// The videos the game plays (menu.cpp / main.cpp); the CD has a few more (low resolution copies) that are not needed.
bool wantedVideo(const std::string& n) {
  if (n.size() < 5 || n.compare(n.size() - 4, 4, ".KDV") != 0) return false;
  return n[0] == 'H' || n == "NOVA_640.KDV";
}

std::string upperA(std::string s) { for (auto& c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }
std::string narrow(const std::wstring& w) {
  int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
  std::string s(size_t(std::max(n, 1)), 0);
  WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
  s.resize(std::strlen(s.c_str()));
  return s;
}
std::wstring baseName(const std::wstring& p) { size_t k = p.find_last_of(L"\\/"); return k == std::wstring::npos ? p : p.substr(k + 1); }
std::string upperBase(const std::wstring& p) { return upperA(narrow(baseName(p))); }
bool isDir(const std::wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }

// ---- a stretch of bytes to read: a file, or a file inside a disc image (raw sectors: only the 2048 data bytes of each count)
struct Src {
  std::wstring file;
  uint64_t off = 0, size = 0;   // in the data bytes
  int sector = 0, head = 0;     // a raw image: bytes per sector and where the data starts in it; 0 = contiguous
  std::string name;             // upper-case file name
};

struct Reader {
  HANDLE h = INVALID_HANDLE_VALUE;
  std::wstring path;
  ~Reader() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
  bool open(const std::wstring& p) {
    if (h != INVALID_HANDLE_VALUE && p == path) return true;
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    path = p;
    h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    return h != INVALID_HANDLE_VALUE;
  }
  bool rawRead(uint64_t pos, void* buf, size_t n) {
    LARGE_INTEGER li; li.QuadPart = LONGLONG(pos);
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) return false;
    DWORD got = 0;
    return ReadFile(h, buf, DWORD(n), &got, nullptr) && got == n;
  }
  // n bytes at pos of the source's data
  bool read(const Src& s, uint64_t pos, void* buf, size_t n) {
    if (!open(s.file) || pos + n > s.size) return false;
    if (!s.sector) return rawRead(s.off + pos, buf, n);
    uint8_t* o = static_cast<uint8_t*>(buf);
    while (n) {
      uint64_t a = s.off + pos, sec = a / 2048, in = a % 2048;
      size_t k = size_t(std::min<uint64_t>(n, 2048 - in));
      if (!rawRead(sec * s.sector + s.head + in, o, k)) return false;
      o += k; pos += k; n -= k;
    }
    return true;
  }
};

uint64_t fileSize(const std::wstring& p) {
  WIN32_FILE_ATTRIBUTE_DATA a;
  if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return 0;
  return uint64_t(a.nFileSizeHigh) << 32 | a.nFileSizeLow;
}

// ---- RESOURCE.RES: the index ("RESOURCE2xxx", count, 20-byte entries: name ^ AD DE ED AC, offset, size; data at offset + 20)
struct Entry { std::string name; uint64_t start, size; };
bool resIndex(Reader& r, const Src& s, std::vector<Entry>& out) {
  uint8_t h[16];
  if (s.size < 16 || !r.read(s, 0, h, 16) || std::memcmp(h, "RESOURCE2xxx", 12) != 0) return false;
  uint32_t n; std::memcpy(&n, h + 12, 4);
  if (n == 0 || n > 20000 || 16 + uint64_t(n) * 20 > s.size) return false;
  std::vector<uint8_t> ix(size_t(n) * 20);
  if (!r.read(s, 16, ix.data(), ix.size())) return false;
  static const uint8_t key[4] = {0xAD, 0xDE, 0xED, 0xAC};
  for (uint32_t i = 0; i < n; i++) {
    const uint8_t* e = &ix[size_t(i) * 20];
    char nm[13] = {};
    for (int j = 0; j < 12; j++) nm[j] = char(e[j] ^ key[j % 4]);
    uint32_t off, size;
    std::memcpy(&off, e + 12, 4); std::memcpy(&size, e + 16, 4);
    if (!size) continue;
    if (uint64_t(off) + 20 + size > s.size) return false;
    out.push_back({upperA(nm), uint64_t(off) + 20, size});
  }
  return true;
}

// ---- disc images (ISO 9660): 2048-byte sectors, or raw 2352-byte ones (data from byte 16, or 24 for mode 2)
bool isoFiles(Reader& r, const std::wstring& img, std::vector<Src>& out) {
  if (!r.open(img)) return false;
  static const int fmt[3][2] = {{2048, 0}, {2352, 16}, {2352, 24}};
  Src base;
  base.file = img;
  for (auto& f : fmt) {
    uint8_t v[8];
    if (r.rawRead(uint64_t(16) * f[0] + f[1], v, 8) && v[0] == 1 && std::memcmp(v + 1, "CD001", 5) == 0) {
      base.sector = f[0] == 2048 ? 0 : f[0]; base.head = f[1];
      break;
    }
    base.sector = -1;
  }
  if (base.sector < 0) return false;
  base.size = base.sector ? fileSize(img) / base.sector * 2048 : fileSize(img);
  uint8_t pvd[2048];
  if (!r.read(base, 16 * 2048, pvd, 2048)) return false;
  struct Dir { uint32_t lba, size; std::string path; int depth; };
  std::vector<Dir> todo;
  uint32_t lba, size;
  std::memcpy(&lba, pvd + 156 + 2, 4); std::memcpy(&size, pvd + 156 + 10, 4);
  todo.push_back({lba, size, "", 0});
  int dirs = 0;
  while (!todo.empty() && dirs++ < 2000) {
    Dir d = todo.back(); todo.pop_back();
    if (d.size > (8u << 20)) continue;
    std::vector<uint8_t> b(d.size);
    if (!r.read(base, uint64_t(d.lba) * 2048, b.data(), b.size())) continue;
    for (size_t p = 0; p < b.size();) {
      uint8_t len = b[p];
      if (!len) { p = (p / 2048 + 1) * 2048; continue; }
      if (p + len > b.size() || len < 34) break;
      uint32_t el, es;
      std::memcpy(&el, &b[p + 2], 4); std::memcpy(&es, &b[p + 10], 4);
      bool dir = b[p + 25] & 2;
      int nl = b[p + 32];
      std::string nm(reinterpret_cast<const char*>(&b[p + 33]), size_t(std::min<int>(nl, len - 33)));
      p += len;
      if (nl == 1 && (nm[0] == 0 || nm[0] == 1)) continue;   // . and ..
      size_t semi = nm.find(';');
      if (semi != std::string::npos) nm.resize(semi);
      if (!nm.empty() && nm.back() == '.') nm.pop_back();
      nm = upperA(nm);
      if (dir) { if (d.depth < 6) todo.push_back({el, es, d.path + nm + "\\", d.depth + 1}); continue; }
      Src s = base;
      s.off = uint64_t(el) * 2048; s.size = es; s.name = nm;
      if (s.off + s.size <= base.size) out.push_back(s);
    }
  }
  return true;
}

struct Job {
  std::wstring dest;
  std::atomic<int>* done = nullptr;
  Reader r;
  Result res;
  bool anything = false, badExe = false, badRes = false, writeFail = false;
  int tempN = 0;

  bool copy(const Src& s, uint64_t from, uint64_t n, const std::wstring& to) {
    std::wstring tmp = to + L".part";
    HANDLE o = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (o == INVALID_HANDLE_VALUE) { writeFail = true; return false; }
    std::unique_ptr<uint8_t[]> buf(new uint8_t[1 << 20]);
    bool ok = true;
    for (uint64_t p = 0; p < n && ok;) {
      size_t k = size_t(std::min<uint64_t>(n - p, 1 << 20));
      DWORD w = 0;
      ok = r.read(s, from + p, buf.get(), k) && WriteFile(o, buf.get(), DWORD(k), &w, nullptr) && w == k;
      p += k;
      if (done) *done += int(k >> 20);
    }
    CloseHandle(o);
    if (ok) ok = MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    if (!ok) { DeleteFileW(tmp.c_str()); writeFail = true; }
    return ok;
  }

  void exe(const Src& s, uint64_t from, uint64_t n) {
    anything = true;
    std::wstring to = dest + L"F22.EXE", tmp = dest + L"F22.EXE.new";
    if (!copy(s, from, n, tmp)) return;
    if (!validExe(tmp)) { DeleteFileW(tmp.c_str()); badExe = true; return; }
    if (MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) res.exe = true; else { DeleteFileW(tmp.c_str()); writeFail = true; }
  }
  void installedRes(const Src& s, uint64_t from, uint64_t n) {
    anything = true;
    if (res.res) return;
    std::wstring to = dest + L"RESOURCE.RES", tmp = dest + L"RESOURCE.RES.new";
    if (!copy(s, from, n, tmp)) return;
    if (!validRes(tmp)) { DeleteFileW(tmp.c_str()); badRes = true; return; }
    if (MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) res.res = true; else { DeleteFileW(tmp.c_str()); writeFail = true; }
  }
  void video(const Src& s, uint64_t from, uint64_t n, const std::string& name) {
    anything = true;
    CreateDirectoryW((dest + L"video").c_str(), nullptr);
    std::wstring to = dest + L"video\\" + std::wstring(name.begin(), name.end());
    if (GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES && fileSize(to) == n) { res.videos++; return; }   // there already
    if (copy(s, from, n, to)) res.videos++;
  }

  // one file: what it is decides what is taken from it
  void file(const Src& s) {
    const std::string& n = s.name;
    if (n == "F22.EXE") { exe(s, 0, s.size); return; }
    if (wantedVideo(n)) { video(s, 0, s.size, n); return; }
    size_t dot = n.rfind('.');
    std::string ext = dot == std::string::npos ? "" : n.substr(dot);
    if (ext == ".RES" || n == "RESOURCE._02") {
      std::vector<Entry> ix;
      if (!resIndex(r, s, ix)) { if (n == "RESOURCE.RES") { anything = true; badRes = true; } return; }
      const Entry* inst = nullptr;
      bool menu = false;
      for (auto& e : ix) { if (e.name == "RESOURCE._02") inst = &e; if (e.name == "MAIN.PCX") menu = true; }
      if (inst) {                                       // the CD's: the installed files and the videos are in it
        for (auto& e : ix) if (e.name == "F22.EXE") exe(s, e.start, e.size);
        installedRes(s, inst->start, inst->size);
        for (auto& e : ix) if (wantedVideo(e.name)) video(s, e.start, e.size, e.name);
      } else if (menu) installedRes(s, 0, s.size);
      else { anything = true; badRes = true; }
      return;
    }
  }

  void path(const std::wstring& p, int depth) {
    if (depth > 6) return;
    if (isDir(p)) { folder(p, depth); return; }
    std::string n = upperBase(p);
    size_t dot = n.rfind('.');
    std::string ext = dot == std::string::npos ? "" : n.substr(dot);
    if (ext == ".ISO" || ext == ".BIN" || ext == ".IMG" || ext == ".MDF") {
      std::vector<Src> fs;
      if (isoFiles(r, p, fs)) { for (auto& s : fs) file(s); return; }
      if (ext != ".BIN") return;
    }
    if (ext == ".ZIP") { zip(p, depth); return; }
    Src s;
    s.file = p; s.size = fileSize(p); s.name = n;
    file(s);
  }
  void folder(const std::wstring& d, int depth) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    std::vector<std::wstring> all;
    do {
      if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..") || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
      all.push_back(d + L"\\" + fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    for (auto& p : all) path(p, depth + 1);
  }
  // a .zip: Windows' own tar.exe unpacks it into a temporary folder, which is deleted afterwards
  void zip(const std::wstring& z, int depth) {
    wchar_t tmpRoot[MAX_PATH], sys[MAX_PATH];
    GetTempPathW(MAX_PATH, tmpRoot);
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring t = std::wstring(tmpRoot) + L"f22_import_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(tempN++);
    if (!CreateDirectoryW(t.c_str(), nullptr)) return;
    std::wstring cmd = L"\"" + std::wstring(sys) + L"\\tar.exe\" -xf \"" + z + L"\" -C \"" + t + L"\"";
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi;
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, t.c_str(), &si, &pi)) {
      WaitForSingleObject(pi.hProcess, 30 * 60 * 1000);
      CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    folder(t, depth);
    remove(t);
  }
  void remove(const std::wstring& d) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
      do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        std::wstring p = d + L"\\" + fd.cFileName;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) remove(p);
        else { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); }
      } while (FindNextFileW(h, &fd));
      FindClose(h);
    }
    RemoveDirectoryW(d.c_str());
  }
};

}  // namespace

bool validRes(const std::wstring& p) {
  Reader r;
  Src s;
  s.file = p; s.size = fileSize(p); s.name = "RESOURCE.RES";
  std::vector<Entry> ix;
  if (!resIndex(r, s, ix)) return false;
  int need = 0;
  for (auto& e : ix) if (e.name == "MAIN.PCX" || e.name == "SMALL640.BMP" || e.name == "F22.PAK") need++;
  return need == 3;
}

bool validExe(const std::wstring& p) {
  sim::Exe e;
  return e.loadGameExe(narrow(p));
}

Result run(const std::vector<std::wstring>& paths, const std::wstring& dest, std::atomic<int>* done) {
  Job j;
  j.dest = dest;
  j.done = done;
  for (auto& p : paths) {
    std::wstring q = p;
    while (q.size() > 3 && (q.back() == L'\\' || q.back() == L'/')) q.pop_back();
    j.path(q, 0);
  }
  Result& r = j.res;
  bool haveExe = r.exe || validExe(dest + L"F22.EXE"), haveRes = r.res || validRes(dest + L"RESOURCE.RES");
  if (j.writeFail) r.error = "The files could not be written.";
  else if (!j.anything && !r.videos) r.error = "No F-22 Lightning II files were found in what you chose.";
  else if (j.badExe && !haveExe) r.error = "This F22.EXE cannot be used (another release, or damaged).";
  else if (j.badRes && !haveRes) r.error = "This RESOURCE.RES cannot be used (damaged, or not from F-22 Lightning II).";
  else if (!haveExe) r.error = "F22.EXE is still missing. It is in the installed game's folder, and on the CD (inside NOVA\\RESOURCE.RES).";
  else if (!haveRes) r.error = "RESOURCE.RES is still missing. It is in the installed game's folder, and on the CD (inside NOVA\\RESOURCE.RES).";
  return r;
}

}  // namespace f22imp
