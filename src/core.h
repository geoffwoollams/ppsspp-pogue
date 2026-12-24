// PPSSPP's PSP: starting a game in it, and a frame of it at a time. All of this is for the main thread.
#pragma once

#include "games.h"
#include "input.h"
#include "video.h"

namespace pogue::core {

// PPSSPP's settings and folders, before its graphics start
void Prepare(const std::string& id);
// The size of the picture the game draws, by the display's lines
void ChooseResolution(int lines);
int Resolution();

enum class State { STARTING, RUNNING, ENDED, FAILED };
void Start(const Game& game);
// Whether it runs yet; to be called until it isn't STARTING
State Starting();
// Until the game has a picture, or a few of the console's frames have gone by. Shows the picture, and waits until it is time
State RunFrame(const Pad& pad);
// The last picture again, for the menu over it
void Redraw();
void Stop();

// How many of the console's frames there have been
int Frames();
// The console's frames a second, and the game's own pictures
void Speed(double* console, double* game);
void SetVsync(bool on);
// The part of the window the picture is fit into
void SetArea(const video::Rect& area);

bool SaveState(const fs::path& path);
bool LoadState(const fs::path& path);

} // namespace pogue::core
