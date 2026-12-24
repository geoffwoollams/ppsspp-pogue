// The console's saves: folders in memstick/PSP/SAVEDATA of the data folder.
#pragma once

#include "common.h"

namespace pogue {

int PrintSaves(const std::string& path);

namespace saves {

// Where the console's memory card is
fs::path Card();
// Before the game starts. Puts back what a save was before the program ended in the middle of writing it
void Open(const std::string& id);
// Around writing one, which is several files: they all change, or none does. PPSSPP calls these (Core/Dialog/SavedataParam.cpp)
void Begin(const std::string& folder);
void End(const std::string& folder, bool worked);

} // namespace saves
} // namespace pogue
