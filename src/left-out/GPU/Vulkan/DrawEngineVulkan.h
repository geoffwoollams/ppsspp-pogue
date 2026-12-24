// SPDX-License-Identifier: GPL-2.0-or-later
// Follows GPU/Vulkan/DrawEngineVulkan.h of PPSSPP, Copyright (c) 2015- PPSSPP Project. Shortened and changed for ppsspp-pogue.

// Stands in for a part of PPSSPP that this program is built without.
#pragma once

// Only written into shaders for Vulkan
enum
{
  DRAW_BINDING_TEXTURE,
  DRAW_BINDING_2ND_TEXTURE,
  DRAW_BINDING_DEPAL_TEXTURE,
  DRAW_BINDING_DYNUBO_BASE,
  DRAW_BINDING_DYNUBO_LIGHT,
};
