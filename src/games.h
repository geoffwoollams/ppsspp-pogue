// What a file or folder is: the games in it, by their contents and not by their names.
#pragma once

#include "common.h"

namespace pogue {

struct Problem
{
  std::string code, message;
};

struct Game
{
  fs::path path;       // a disc image, an EBOOT.PBP, or a folder with one
  std::string name, id; // the id is made from the name and path where the game has none of its own
  std::string region;  // Europe, America, Japan, Asia, Korea or empty
  std::string version;
  std::string app_version; // of its program, which an update has a newer one of
  std::vector<uint8_t> icon, background; // PNG
  bool homebrew = false; // a program with files beside it, which it may change
};

// The game a file is, or the games in a folder. Empty: `problem` says why
std::vector<Game> FindGames(const std::string& path, Problem* problem);

// Copies homebrew to the console's memory card, as it writes where it is, and says where it starts from there. What it has written there
// stays. False if that can't be done
bool Install(Game* game);
std::vector<fs::path> WrittenByHomebrew(const Game& game);

int PrintGames(const std::string& path, const std::string& icons);

} // namespace pogue
