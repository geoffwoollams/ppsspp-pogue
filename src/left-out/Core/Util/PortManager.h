// Stands in for a part of PPSSPP that this program is built without.
#pragma once
// Nothing asks a router to let anyone in.
#define IP_PROTOCOL_TCP "TCP"
#define IP_PROTOCOL_UDP "UDP"
inline void __UPnPInit(unsigned int) {}
inline void __UPnPShutdown() {}
inline void UPnP_Notify() {}
inline void UPnP_Add(const char *, unsigned short, unsigned short = 0) {}
inline void UPnP_Remove(const char *, unsigned short) {}
