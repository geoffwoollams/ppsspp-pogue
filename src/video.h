// The window, and the thread that draws in it with OpenGL: PPSSPP's picture, and the menu and bar over it.
// All of this is for the main thread.
#pragma once

#include "common.h"

#include <SDL3/SDL.h>
#include <pogue_overlay_sdl3.h>

#include <mutex>

class GraphicsContext;

namespace pogue::video {

struct Rect
{
  int x, y, width, height;
};

// Makes the window; `flags` are added to its own. Returns false if there can't be one, or no OpenGL.
// With POGUE_WINDOW_PARENT it is inside that window of another program, which decides its place and size: `windowed` means nothing then.
bool Open(const std::string& title, bool windowed, SDL_WindowFlags flags);
void Close();
SDL_Window* Window();
bool Inside();
// Whether the window was destroyed from outside. SDL can't take it down any more, so SDL_Quit has to be left out
bool Gone();
// Whether a graphics card draws, not the processor pretending to be one
bool Accelerated();
const std::string& Card();
// Whether the card is a part of the processor
bool Shared();
GraphicsContext* Context();

// The menu is used by this thread and drawn by the other: whoever does either holds this. Nothing may wait for a picture
// while it is held
extern std::mutex overlay_lock;
void SetOverlay(PogueOverlay* overlay);

// The next picture has this number in its corner; less than 0: none
void ShowNumber(int number);
// Where the game's picture is in the window
void SetPicture(const Rect& where);
// The next picture that is drawn is kept there: the game's, or all that is in the window
void Keep(const fs::path& path, bool window);
// Whether it was, once it is drawn. Waits a second at most
bool Kept();
// The display's frames a second, or 0
double DisplayRate();
// For tests: the thread that draws gets stuck for so long, as in a driver; 0: for ever
void Hang(int seconds);

} // namespace pogue::video
