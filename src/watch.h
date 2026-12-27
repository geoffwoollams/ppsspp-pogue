// Ends the program when the player wants out and the main thread doesn't get there: it is stuck in the core, in a driver
// or on a disk.
#pragma once

#include <cstdint>

namespace pogue::watch {

// The main thread calls it, before there is a window
void Start();

// The program should be gone soon: once nothing has been done for that in two seconds, it is ended with this status, and after
// seven whatever it does. For the main thread as it goes, and for signals
void End(int status = 0);
bool Ending();

// What is being ended, for the log if it takes too long
void At(const char* what);

// While one of these lives, the main thread uses neither SDL's window and events nor the overlay. When that takes longer
// than a second, they are looked at in its place
struct Away
{
  Away();
  ~Away();
  Away(const Away&) = delete;
  Away& operator=(const Away&) = delete;
};

// While one of these lives, something of the player's is being written, and the program isn't ended by force
void Keep(bool begins);
struct Keeping
{
  Keeping() { Keep(true); }
  ~Keeping() { Keep(false); }
  Keeping(const Keeping&) = delete;
  Keeping& operator=(const Keeping&) = delete;
};

// Whether the player wants out, by what waits to be dealt with. `stuck` is in milliseconds
void Look(bool (*wants_out)(uint64_t stuck));

} // namespace pogue::watch
