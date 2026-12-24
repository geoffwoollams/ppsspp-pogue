// Stands in for a part of PPSSPP that this program is built without.
#pragma once

#include <string_view>

class FileLoader;
class Path;
class PointerWrap;

namespace Achievements {

inline bool HardcoreModeActive() { return false; }
inline bool WarnUserIfHardcoreModeActive(bool, std::string_view = {}) { return false; }
inline void ChangeUMD(const Path&, FileLoader*) {}
inline void DoState(PointerWrap&) {}

} // namespace Achievements
