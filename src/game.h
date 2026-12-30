// Running a game: from launch's arguments until it is closed.
#pragma once

#include "common.h"

namespace pogue {

struct Launch
{
  std::string path, title;
  bool windowed = false;
  std::vector<std::string> content; // paths of downloadable content and updates to use from where they are
};

// Returns the exit status
int Play(const Launch& launch);

} // namespace pogue
