// Controllers and the keyboard as the console's buttons.
#pragma once

#include "common.h"

#include <SDL3/SDL.h>

namespace pogue {

// --player's DEVICE=N. Returns whether it makes sense
bool AddPlayer(const std::string& value);
// --only-players: devices that --player doesn't name aren't the player's, but nobody's
void OnlyPlayers();
int PrintControllers();

// What is held
struct Pad
{
  uint32_t buttons;      // PPSSPP's CTRL_...
  float left[2], right[2]; // -1 to 1, right and up
};

namespace input {

// Before SDL starts
void Prepare();
void Open();
void Close();

void Event(const SDL_Event& event);
// Whether an event is this copy's: with --only-players those of other devices aren't, for the game or the menu.
// The mouse and a touch screen belong to the keyboard
bool Ours(const SDL_Event& event);
bool HasKeyboard();
// The menu has the input: nothing is held
void LetGo();
// The game has it again: the sticks are where they are
void TakeUp();

Pad Now();

} // namespace input
} // namespace pogue
