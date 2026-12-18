// On-screen texts of the port, drawn over the game's picture with a real typeface (Segoe UI on Windows, Roboto on Android,
// both from the system): the frames per second (Ctrl+F11), short messages (a setting changed, a screenshot taken) and the
// benchmark's result. Texts are UTF-8 and go through T() (lang.h) before they get here when they are to be translated.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace osd {

extern bool fps;                                        // f22native.ini fps=1 / Ctrl+F11
extern float topRight;                                  // pixels to leave free at the top right (Android: the menu button)

void show(const std::string& text, float seconds = 2.0f);   // a short message, centred near the bottom
void frameTime(double seconds);                         // once per drawn frame: the FPS counter's input
// draws the FPS counter and the message; once per frame, last thing before SwapBuffers (window size in pixels)
void draw(int w, int h);
// one line of text; align: 0 left, 1 centre, 2 right of x; px: height of the letters in pixels; rgba 0xRRGGBBAA;
// box: a dark rounded panel behind it
void text(const std::string& s, float x, float y, float px, uint32_t rgba, int align = 0, bool box = false, bool bold = false);
float width(const std::string& s, float px, bool bold = false);
void panel(float x, float y, float w, float h, uint32_t rgba);   // a rounded rectangle (rgba 0xRRGGBBAA)
void size(int w, int h);                                // the picture's size for the texts drawn before draw()
void forget();                                          // drops the cached texts (the GL context is going away)

// made by the platform: the text's coverage (one byte per pixel) at the given size; false if it cannot
bool raster(const std::string& utf8, int px, bool bold, std::vector<uint8_t>& alpha, int& w, int& h);

}  // namespace osd
