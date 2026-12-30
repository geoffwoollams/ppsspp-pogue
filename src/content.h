// Downloadable content and updates, which belong to a game that is elsewhere: a .pkg, or what a memory stick has in PSP/GAME/<ID>.
#pragma once

#include "games.h"

namespace pogue {

// Whether this program (.pbp) is a part of a game's content or update, and no game of its own
bool IsContentProgram(const fs::path& file);

// list PATH [--game GAME]. Returns what the program ends with, and -1 for something it doesn't know
int Content(const std::vector<std::string>& args);

// Lets the game use what is at these paths where it is. What can't be used is named in the log
void UseContent(const std::vector<std::string>& paths, const Game& game);

} // namespace pogue
