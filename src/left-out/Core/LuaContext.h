// Stands in for a part of PPSSPP that this program is built without.
#pragma once

struct LuaContext
{
  void Init() {}
  void Shutdown() {}
};
inline LuaContext g_lua;
