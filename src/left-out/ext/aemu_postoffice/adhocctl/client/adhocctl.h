// SPDX-License-Identifier: GPL-3.0-only
// Follows adhocctl/client/adhocctl.h of aemu_postoffice, by Katharine Chui (Kethen): https://github.com/Kethen/aemu_postoffice, branch ppsspp.
// Shortened and changed for ppsspp-pogue.

// Finding other consoles and the groups they are in, as PPSSPP's ad hoc code calls it. mesh.cpp has it, without a server.
#pragma once

#include <cstdint>

struct adhocctl_addr_v4 {
	uint32_t ip;
	uint16_t port;
};

enum adhocctl_event_type {
	ADHOCCTL_CLIENT_EVENT_SCAN,
	ADHOCCTL_CLIENT_EVENT_SCAN_COMPLETE,
	ADHOCCTL_CLIENT_EVENT_CONNECT,
	ADHOCCTL_CLIENT_EVENT_LEADER_MAC,
	ADHOCCTL_CLIENT_EVENT_DISCONNECT,
	ADHOCCTL_CLIENT_EVENT_CHAT,
	ADHOCCTL_CLIENT_EVENT_WOULD_BLOCK,
	ADHOCCTL_CLIENT_EVENT_ERROR,
};

struct adhocctl_event_scan {
	char group_name[8];
	char leader_mac[6];
};
struct adhocctl_event_connect {
	char mac[6];
	uint32_t id; // a different one for each console
	char nickname[128];
};
struct adhocctl_event_leader_mac {
	char mac[6];
};
struct adhocctl_event_disconnect {
	uint32_t id;
};
struct adhocctl_event_chat {
	char nickname[128];
	char message[1024];
};
struct adhocctl_event {
	int type;
	union {
		adhocctl_event_scan scan;
		adhocctl_event_connect connect;
		adhocctl_event_leader_mac leader_mac;
		adhocctl_event_disconnect disconnect;
		adhocctl_event_chat chat;
	};
};

enum adhocctl_call_status {
	ADHOCCTL_CALL_SUCCESS,
	ADHOCCTL_CALL_ERROR,
	ADHOCCTL_CALL_WOULDBLOCK,
};

void *create_adhocctl_v1_session_v4(const adhocctl_addr_v4 *, const adhocctl_addr_v4 *, const char *product, const char *nickname, const char *mac, bool, bool (*abort)(void *), void *);
void destroy_adhocctl_session(void *session);
adhocctl_call_status adhocctl_get_event(void *session, adhocctl_event *event);
adhocctl_call_status adhocctl_ping(void *session);
adhocctl_call_status adhocctl_connect(void *session, const char *group);
adhocctl_call_status adhocctl_disconnect(void *session);
adhocctl_call_status adhocctl_scan(void *session);
adhocctl_call_status adhocctl_chat(void *session, const char *message);
