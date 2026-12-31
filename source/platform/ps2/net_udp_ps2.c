/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
#include "../../nzportable_def.h"
#include "../../net_listener.h"
#include "../../coop_room.h"
#include "net_udp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <kernel.h>
#include <loadfile.h>
#include <netman.h>
#include <ps2ip.h>
#include <smod.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

_Static_assert (sizeof(struct qsockaddr) == sizeof(struct sockaddr_in), "PS2 IPv4 address size");

extern cvar_t hostname;
extern unsigned char ps2dev9_irx[], netman_irx[], smap_irx[];
extern unsigned int size_ps2dev9_irx, size_netman_irx, size_smap_irx;

static int net_acceptsocket = -1;
static int net_controlsocket;
static uint32_t local_address;

enum { UDP_PEER_BASE = FD_SETSIZE, UDP_QUEUE_SIZE = 4 };

typedef struct
{
	struct qsockaddr address;
	int length;
	byte data[NET_DATAGRAMSIZE];
} udp_packet_t;

typedef struct
{
	udp_packet_t packets[UDP_QUEUE_SIZE];
	int head;
	int count;
} udp_queue_t;

typedef struct
{
	qboolean active;
	struct qsockaddr address;
	udp_queue_t incoming;
} udp_peer_t;

static udp_peer_t udp_peers[MAX_SQUAD_PLAYERS - 1];
static udp_queue_t udp_requests;

static qboolean UDP_LoadModule (void *module, unsigned int size)
{
	int result = -1;

	return SifExecModuleBuffer (module, size, 0, NULL, &result) >= 0 && result >= 0 && result != 1;
}

int UDP_Init (void)
{
	smod_mod_info_t module;
	struct ip4_addr ip, mask, gateway;
	t_ip_info config;
	int broadcast = 1;

	if (COM_CheckParm ("-noudp"))
		return -1;

	// HDD boot loads DEV9 before the network starts.
	if ((!smod_get_mod_by_name ("dev9", &module) && !UDP_LoadModule (ps2dev9_irx, size_ps2dev9_irx)) ||
	    !UDP_LoadModule (netman_irx, size_netman_irx) || !UDP_LoadModule (smap_irx, size_smap_irx))
	{
		Con_Printf ("PS2 Ethernet adapter unavailable.\n");
		return -1;
	}

	ip4_addr_set_zero (&ip);
	ip4_addr_set_zero (&mask);
	ip4_addr_set_zero (&gateway);
	ps2ipInit (&ip, &mask, &gateway);
	if (ps2ip_getconfig ("sm0", &config) < 0)
		goto failed;
	config.dhcp_enabled = 1;
	if (ps2ip_setconfig (&config) < 0)
		goto failed;

	net_controlsocket = UDP_OpenSocket (0);
	if (net_controlsocket == -1)
		goto failed;
	if (setsockopt (net_controlsocket, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast)) == -1)
	{
		UDP_CloseSocket (net_controlsocket);
		goto failed;
	}

	if (!strcmp (hostname.string, "UNNAMED"))
		Cvar_Set ("hostname", "PS2");
	// DEV9 and lwIP must be able to run while the game is polling sockets.
	ChangeThreadPriority (GetThreadId (), PS2_NETWORK_GAME_PRIORITY);
	tcpipAvailable = true;
	Con_Printf ("UDP initialized.\n");
	return net_controlsocket;

failed:
	ps2ipDeinit ();
	NetManDeinit ();
	return -1;
}

void UDP_Shutdown (void)
{
	UDP_Listen (false);
	UDP_CloseSocket (net_controlsocket);
	ps2ipDeinit ();
	NetManDeinit ();
	local_address = 0;
	tcpipAvailable = false;
	ChangeThreadPriority (GetThreadId (), PS2_GAME_PRIORITY);
}

qboolean UDP_AdoptListener (int socket)
{
	return NET_AdoptListener (&net_acceptsocket, socket);
}

void UDP_Listen (qboolean state)
{
	qboolean closing = !state && net_acceptsocket >= 0;
	NET_SetListener (&net_acceptsocket, state, UDP_OpenSocket, UDP_CloseSocket, "UDP");
	if (closing)
	{
		for (int i = 0; i < (int)(sizeof(udp_peers) / sizeof(udp_peers[0])); i++)
			UDP_CloseSocket (UDP_PEER_BASE + i);
		udp_requests.head = udp_requests.count = 0;
	}
}

int UDP_OpenSocket (int port)
{
	struct sockaddr_in address = {0};
	int sock;

	sock = socket (AF_INET, SOCK_DGRAM, 0);
	if (sock == -1) {
		Con_Printf("UDP socket port %d: %d\n", port, errno);
		return -1;
	}

	address.sin_len = sizeof(address);
	address.sin_family = AF_INET;
	address.sin_port = htons (port);
	int result = fcntl (sock, F_SETFL, O_NONBLOCK);
	if (result < 0)
	    Con_Printf("UDP nonblocking port %d: %d\n", port, errno);
	else {
	    result = bind (sock, (struct sockaddr *)&address, sizeof(address));
	    if (result < 0)
	        Con_Printf("UDP bind port %d: %d\n", port, errno);
	}
	if (result < 0) {
	    UDP_CloseSocket(sock);
	    return -1;
	}

	return sock;
}

int UDP_OpenPeer (const struct qsockaddr *address)
{
	int i;

	// PS2SDK has only four UDP PCBs, including DHCP and DNS.
	// Serve all game peers through the listening socket.
	for (i = 0; i < (int)(sizeof(udp_peers) / sizeof(udp_peers[0])); i++)
	{
		if (udp_peers[i].active)
			continue;
		udp_peers[i].active = true;
		udp_peers[i].address = *address;
		return UDP_PEER_BASE + i;
	}

	return -1;
}

int UDP_CloseSocket (int sock)
{
	if (sock >= UDP_PEER_BASE)
	{
		udp_peer_t *peer = &udp_peers[sock - UDP_PEER_BASE];

		peer->active = false;
		peer->incoming.head = peer->incoming.count = 0;
		return 0;
	}

	int result = close (sock);
	if (result < 0)
	    Con_Printf("UDP close %d: %d\n", sock, errno);
	return result;
}

int UDP_Connect (int sock, struct qsockaddr *addr)
{
	(void)sock;
	(void)addr;
	return 0;
}

static qboolean UDP_HasPacket (int sock)
{
	fd_set fds;
	struct timeval timeout = {0, 0};

	if (sock < 0 || sock >= FD_SETSIZE)
		return false;

	FD_ZERO (&fds);
	FD_SET (sock, &fds);
	return select (sock + 1, &fds, NULL, NULL, &timeout) > 0;
}

static int UDP_ReadSocket (int sock, byte *buf, int len, struct qsockaddr *addr)
{
	struct sockaddr_in address;
	socklen_t addrlen = sizeof(address);
	int count;

	if (!UDP_HasPacket (sock))
		return 0;

	count = recvfrom (sock, buf, len, 0, (struct sockaddr *)&address, &addrlen);
	if (count < 0)
		return errno == EAGAIN || errno == EWOULDBLOCK ? 0 : -1;

	memcpy (addr, &address, sizeof(address));
	return count;
}

static udp_queue_t *UDP_ReceiveQueue (udp_packet_t *packet)
{
	int i;

	if (packet->length < NET_HEADERSIZE)
		return NULL;
	if (packet->data[0] & (NETFLAG_CTL >> 24))
		return &udp_requests;

	for (i = 0; i < (int)(sizeof(udp_peers) / sizeof(udp_peers[0])); i++)
	{
		if (udp_peers[i].active && UDP_AddrCompare (&udp_peers[i].address, &packet->address) == 0)
			return &udp_peers[i].incoming;
	}

	return NULL;
}

int UDP_CheckNewConnections (void)
{
	static udp_packet_t packet;
	udp_queue_t *queue;
	int i;

	if (net_acceptsocket < 0)
		return -1;

	if (!udp_requests.count)
		for (i = 0; i < MAX_SQUAD_PLAYERS * UDP_QUEUE_SIZE; i++)
		{
			packet.length = UDP_ReadSocket (net_acceptsocket, packet.data, sizeof(packet.data), &packet.address);
			if (packet.length <= 0)
				break;

			if (NET_RoomHandleListenerPacket (&net_landrivers[0], net_acceptsocket,
				packet.data, packet.length, &packet.address))
				continue;

			queue = UDP_ReceiveQueue (&packet);
			if (!queue || queue->count == UDP_QUEUE_SIZE)
				continue;

			memcpy (&queue->packets[(queue->head + queue->count) % UDP_QUEUE_SIZE], &packet, offsetof(udp_packet_t, data) + packet.length);
			queue->count++;
		}

	return udp_requests.count ? net_acceptsocket : -1;
}

int UDP_Read (int sock, byte *buf, int len, struct qsockaddr *addr)
{
	udp_queue_t *queue;
	udp_packet_t *packet;
	int length;

	if (sock >= UDP_PEER_BASE)
		queue = &udp_peers[sock - UDP_PEER_BASE].incoming;
	else if (sock == net_acceptsocket)
		queue = &udp_requests;
	else
		return UDP_ReadSocket (sock, buf, len, addr);

	if (!queue->count)
		return 0;

	packet = &queue->packets[queue->head];
	queue->head = (queue->head + 1) % UDP_QUEUE_SIZE;
	queue->count--;
	*addr = packet->address;
	length = MIN (len, packet->length);
	memcpy (buf, packet->data, length);
	return length;
}

static void UDP_UpdateAddress (void)
{
	t_ip_info config;
	struct in_addr address;

	if (ps2ip_getconfig ("sm0", &config) < 0 || local_address == config.ipaddr.s_addr)
		return;

	local_address = config.ipaddr.s_addr;
	address.s_addr = local_address;
	Q_strlcpy (my_tcpip_address, local_address ? inet_ntoa (address) : "", sizeof(my_tcpip_address));
}

int UDP_Write (int sock, byte *buf, int len, struct qsockaddr *addr)
{
	struct sockaddr_in address;
	int count;

	if (!local_address)
	{
		UDP_UpdateAddress ();
		if (!local_address)
			return 0;
	}

	if (sock >= UDP_PEER_BASE)
		sock = net_acceptsocket;

	memcpy (&address, addr, sizeof(address));
	count = sendto (sock, buf, len, MSG_DONTWAIT, (struct sockaddr *)&address, sizeof(address));
	if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
		return 0;
	return count;
}

int UDP_Broadcast (int sock, byte *buf, int len)
{
	struct sockaddr_in address = {0};
	struct qsockaddr addr;

	address.sin_len = sizeof(address);
	address.sin_family = AF_INET;
	address.sin_port = htons (net_hostport);
	address.sin_addr.s_addr = htonl (INADDR_BROADCAST);
	memcpy (&addr, &address, sizeof(address));
	return UDP_Write (sock, buf, len, &addr);
}

char *UDP_AddrToString (struct qsockaddr *addr)
{
	static char buffer[22];
	struct sockaddr_in address;
	unsigned int ip;

	memcpy (&address, addr, sizeof(address));
	ip = ntohl (address.sin_addr.s_addr);
	snprintf (buffer, sizeof(buffer), "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, ntohs (address.sin_port));
	return buffer;
}

int UDP_StringToAddr (char *name, struct qsockaddr *addr)
{
	struct sockaddr_in address = {0};
	char ip[16];
	char *colon, *end;
	size_t len;
	long port = net_hostport;

	colon = strchr (name, ':');
	len = colon ? (size_t)(colon - name) : strlen (name);
	if (!len || len >= sizeof(ip))
		return -1;
	if (colon)
	{
		port = strtol (colon + 1, &end, 10);
		if (*end || end == colon + 1 || port < 1 || port > 65535)
			return -1;
	}

	memcpy (ip, name, len);
	ip[len] = 0;
	if (!inet_aton (ip, &address.sin_addr))
		return -1;
	address.sin_len = sizeof(address);
	address.sin_family = AF_INET;
	address.sin_port = htons (port);
	memcpy (addr, &address, sizeof(address));
	return 0;
}

int UDP_GetSocketAddr (int sock, struct qsockaddr *addr)
{
	struct sockaddr_in address = {0};
	socklen_t addrlen = sizeof(address);

	if (sock >= UDP_PEER_BASE)
		sock = net_acceptsocket;

	if (getsockname (sock, (struct sockaddr *)&address, &addrlen) < 0)
		return -1;
	if (!address.sin_addr.s_addr)
	{
		UDP_UpdateAddress ();
		address.sin_addr.s_addr = local_address;
	}
	memcpy (addr, &address, sizeof(address));
	return 0;
}

int UDP_GetNameFromAddr (struct qsockaddr *addr, char *name)
{
	Q_strcpy (name, UDP_AddrToString (addr));
	return 0;
}

int UDP_GetAddrFromName (char *name, struct qsockaddr *addr)
{
	return UDP_StringToAddr (name, addr);
}

int UDP_AddrCompare (struct qsockaddr *addr1, struct qsockaddr *addr2)
{
	struct sockaddr_in first, second;

	memcpy (&first, addr1, sizeof(first));
	memcpy (&second, addr2, sizeof(second));
	if (first.sin_family != second.sin_family || first.sin_addr.s_addr != second.sin_addr.s_addr)
		return -1;
	return first.sin_port != second.sin_port;
}

int UDP_GetSocketPort (struct qsockaddr *addr)
{
	struct sockaddr_in address;

	memcpy (&address, addr, sizeof(address));
	return ntohs (address.sin_port);
}

int UDP_SetSocketPort (struct qsockaddr *addr, int port)
{
	struct sockaddr_in address;

	memcpy (&address, addr, sizeof(address));
	address.sin_port = htons (port);
	memcpy (addr, &address, sizeof(address));
	return 0;
}
