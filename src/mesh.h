// Consoles near each other, without a server: every copy finds the others itself and sends straight to them.
// The game's side of it is in ext/aemu_postoffice (left-out), which PPSSPP's ad hoc code calls.
#pragma once

#include <string>

namespace pogue::mesh {

// Before the game starts. `together` isn't 0 for copies that are only for each other
void Prepare(const std::string& peers);
// The player is in a match: something came from another console and something went to one, not long ago
bool InMatch();
void Close();
// A line in the log on what went over the network, for tests
void Report();

} // namespace pogue::mesh
