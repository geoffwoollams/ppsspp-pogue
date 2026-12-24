// Stands in for a part of PPSSPP that this program is built without.
#pragma once

struct BreakpointHit;
inline void WebSocketDebuggerTick() {}
inline bool WebSocketDebuggerHasClients() { return false; }
inline void WebSocketNotifyBreakpointHit(const BreakpointHit&) {}
