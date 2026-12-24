// Stands in for a part of PPSSPP that this program is built without.
#pragma once

inline bool VulkanMayBeAvailable() { return false; }
enum class AdrenoEnvVar : unsigned int { NONE };
inline void VulkanApplyCustomDriverEnvVars(AdrenoEnvVar) {}
