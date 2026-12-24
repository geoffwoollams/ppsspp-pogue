// SPDX-License-Identifier: GPL-2.0-or-later
// Follows Core/Debugger/WebSocket.h of PPSSPP, Copyright (c) 2017- PPSSPP Project. Shortened and changed for ppsspp-pogue.

// Stands in for a part of PPSSPP that this program is built without.
#pragma once

struct BreakpointHit;
inline void WebSocketDebuggerTick() {}
inline bool WebSocketDebuggerHasClients() { return false; }
inline void WebSocketNotifyBreakpointHit(const BreakpointHit&) {}
