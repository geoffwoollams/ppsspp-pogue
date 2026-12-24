#include "states.h"

#include "core.h"

#include <chrono>

namespace pogue::states {

namespace {

fs::path s_folder;

fs::path File(int slot) { return s_folder / ("slot" + std::to_string(slot + 1) + ".state"); }
bool Good(int slot) { return slot >= 0 && slot < SLOTS; }

} // namespace

void Open(const fs::path& folder) { s_folder = folder; }

bool Save(int slot) { return Good(slot) && core::SaveState(File(slot)); }
bool Load(int slot) { return Good(slot) && core::LoadState(File(slot)); }

int64_t Time(int slot)
{
  std::error_code error;
  const auto written = fs::last_write_time(File(slot), error);
  if (error) return 0;
  return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::file_clock::to_sys(written).time_since_epoch()).count();
}

} // namespace pogue::states
