// Importing the game's files from the player's own copy, with no other program: the installed game's folder, the CD
// (a folder, a disc image .iso / .bin / .img, or a .zip of either), or single files. The CD alone is enough: its
// NOVA\RESOURCE.RES holds the installed RESOURCE.RES (as RESOURCE._02), F22.EXE and the videos (.KDV).
// Everything is checked; the messages are English texts of the launcher's language files.
#pragma once
#include <atomic>
#include <string>
#include <vector>

namespace f22imp {

struct Result {
  const char* error = "";        // "" = the game can be played now
  bool exe = false, res = false; // F22.EXE / RESOURCE.RES were written
  int videos = 0;                // .KDV files written
};

// paths: what the player chose (files or folders); dest: the program's folder (ending with '\');
// done: megabytes copied so far (for the progress text)
Result run(const std::vector<std::wstring>& paths, const std::wstring& dest, std::atomic<int>* done);

bool validRes(const std::wstring& path);   // an installed RESOURCE.RES of the game
bool validExe(const std::wstring& path);   // F22.EXE that the port can read

}  // namespace f22imp
