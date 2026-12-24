// SPDX-License-Identifier: GPL-2.0-or-later
// Follows Common/GPU/Vulkan/VulkanLoader.h of PPSSPP, Copyright (c) 2016- PPSSPP Project. Shortened and changed for ppsspp-pogue.

// Stands in for a part of PPSSPP that this program is built without.
#pragma once

inline bool VulkanMayBeAvailable() { return false; }
enum class AdrenoEnvVar : unsigned int { NONE };
inline void VulkanApplyCustomDriverEnvVars(AdrenoEnvVar) {}
