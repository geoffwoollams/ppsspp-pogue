// SPDX-License-Identifier: GPL-2.0-or-later
// Follows Core/LuaContext.h of PPSSPP, Copyright (c) PPSSPP Project. Shortened and changed for ppsspp-pogue.

// Stands in for a part of PPSSPP that this program is built without.
#pragma once

struct LuaContext
{
  void Init() {}
  void Shutdown() {}
};
inline LuaContext g_lua;
