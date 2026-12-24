// SPDX-License-Identifier: GPL-3.0-only
// Follows client/postoffice_client.h of aemu_postoffice, by Katharine Chui (Kethen): https://github.com/Kethen/aemu_postoffice, branch ppsspp.
// Shortened and changed for ppsspp-pogue.

// The console's ad hoc sockets, as PPSSPP's relay transport calls them. mesh.cpp has them: there is no relay, and what is
// sent goes straight to the other console. MAC addresses are 6 bytes.
#pragma once

#include <cstdint>

#define AEMU_POSTOFFICE_PDP_BLOCK_MAX (10 * 1024)
#define AEMU_POSTOFFICE_PTP_BLOCK_MAX (50 * 1024)

enum {
	AEMU_POSTOFFICE_CLIENT_OK = 0,
	AEMU_POSTOFFICE_CLIENT_UNKNOWN = -1,
	AEMU_POSTOFFICE_CLIENT_OUT_OF_MEMORY = -2,
	AEMU_POSTOFFICE_CLIENT_SESSION_DEAD = -3,
	AEMU_POSTOFFICE_CLIENT_SESSION_WOULD_BLOCK = -4,
	AEMU_POSTOFFICE_CLIENT_SESSION_DATA_TRUNC = -5,
	AEMU_POSTOFFICE_CLIENT_SESSION_NETWORK = -6,
};

struct aemu_postoffice_sock_addr {
	uint32_t addr;
	uint16_t port;
};

typedef bool (*aemu_postoffice_abort)(void *);

int init_aemu_postoffice(bool enet);
int pump_enet_aemu_postoffice();
void deinit_aemu_postoffice();
void set_close_delay_aemu_postoffice(int ms);

void *pdp_create_v4(const aemu_postoffice_sock_addr *, const char *mac, int port, bool, bool, aemu_postoffice_abort, void *, int *state);
void pdp_delete(void *socket);
int pdp_send(void *socket, const char *mac, int port, const char *data, int size, bool nonblock);
int pdp_recv(void *socket, char *mac, int *port, char *data, int *size, bool nonblock);
int pdp_peek_next_size(void *socket);
int pdp_buffered_data_size(void *socket);
int pdp_send_buf_not_full(void *socket);
bool pdp_is_dead(void *socket);

void *ptp_listen_v4(const aemu_postoffice_sock_addr *, const char *mac, int port, bool, aemu_postoffice_abort, void *, int *state);
void *ptp_accept(void *listener, char *mac, int *port, bool nonblock, bool blocks, aemu_postoffice_abort, void *, int *state);
// Waits until the other side accepts, or doesn't
void *ptp_connect_v4(const aemu_postoffice_sock_addr *, const char *mac, int port, const char *to_mac, int to_port, bool, bool blocks, aemu_postoffice_abort, void *, int *state);
int ptp_send(void *socket, const char *data, int size, bool nonblock);
int ptp_recv(void *socket, char *data, int *size, bool nonblock);
void ptp_close(void *socket);
void ptp_listen_close(void *listener);
int ptp_peek_next_size(void *socket);
int ptp_send_buf_not_full(void *socket);
int ptp_listen_has_request(void *listener);
bool ptp_is_dead(void *socket);
bool ptp_listen_is_dead(void *listener);
