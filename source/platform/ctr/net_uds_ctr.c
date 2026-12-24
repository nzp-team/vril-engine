/*
Copyright (C) 2026 NZ:P Team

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
#include "../../net_adhoc.h"
#include "../../coop_room.h"
#include "net_udp.h"
#include <3ds.h>

#define UDS_GAME_ID 0x4e5a5031u
#define UDS_CHANNEL 1
#define UDS_SOCKET_COUNT (MAX_SQUAD_PLAYERS + 3)
#define UDS_ADDRESS_FAMILY 30
#define UDS_EPHEMERAL_PORT 30000
#define UDS_HEADER_SIZE 8

typedef struct
{
	unsigned short port;
	unsigned short peer;
	unsigned short peer_port;
	unsigned short sequence;
	int size;
	int received;
	byte data[NET_DATAGRAMSIZE + 2];
} uds_socket_t;

static const char uds_passphrase[] = "NZP";
static udsBindContext uds_binding;
static uds_socket_t uds_sockets[UDS_SOCKET_COUNT];
static udsNetworkStruct uds_rooms[HOSTCACHESIZE];
static coop_room_listing_t uds_room;
static double uds_publish_at;
static unsigned short uds_node;
static unsigned short uds_sequence;
static int uds_accept_socket = -1;
static qboolean uds_initialized;
static qboolean uds_hosting;

extern net_landriver_t ctr_uds_driver;

static unsigned short UDS_ReadShort (const byte *bytes)
{
	return bytes[0] | (bytes[1] << 8);
}

static void UDS_WriteShort (byte *bytes, unsigned short value)
{
	bytes[0] = value & 255;
	bytes[1] = value >> 8;
}

static void UDS_SetAddress (struct qsockaddr *address, unsigned short node, unsigned short port)
{
	memset (address, 0, sizeof(*address));
	address->sa_family = UDS_ADDRESS_FAMILY;
	UDS_WriteShort (address->sa_data, node);
	UDS_WriteShort (address->sa_data + 2, port);
}

static void UDS_Pump (void)
{
	byte frame[UDS_DATAFRAME_MAXSIZE];
	size_t length;
	unsigned short peer, port, total, sequence, offset;
	uds_socket_t *socket;
	int i, attempt, payload;

	for (attempt = 0; attempt < 24; attempt++)
	{
		length = 0;
		if (R_FAILED(udsPullPacket (&uds_binding, frame, sizeof(frame), &length, &peer)) || !length)
			break;
		if (length <= UDS_HEADER_SIZE)
			continue;

		port = UDS_ReadShort (frame);
		for (i = 0; i < UDS_SOCKET_COUNT && uds_sockets[i].port != port; i++)
			;
		if (!port || i == UDS_SOCKET_COUNT)
			continue;

		socket = &uds_sockets[i];
		if (socket->size && socket->received == socket->size)
			continue;

		sequence = UDS_ReadShort (frame + 2);
		total = UDS_ReadShort (frame + 4);
		offset = UDS_ReadShort (frame + 6);
		payload = length - UDS_HEADER_SIZE;
		if (total < 3 || total > sizeof(socket->data) || offset + payload > total)
			continue;

		if (!offset)
		{
			socket->peer = peer;
			socket->sequence = sequence;
			socket->size = total;
			socket->received = 0;
		}
		if (socket->peer != peer || socket->sequence != sequence || socket->size != total || socket->received != offset)
			continue;

		memcpy (socket->data + offset, frame + UDS_HEADER_SIZE, payload);
		socket->received += payload;
		if (socket->received == total)
			socket->peer_port = UDS_ReadShort (socket->data);
	}
}

static int UDS_OpenSocket (int port)
{
	int i;

	for (i = 0; i < UDS_SOCKET_COUNT; i++)
	{
		if (port && uds_sockets[i].port == port)
			return -1;
	}
	for (i = 0; i < UDS_SOCKET_COUNT; i++)
	{
		if (!uds_sockets[i].port)
		{
			uds_sockets[i].port = port ? port : UDS_EPHEMERAL_PORT + i;
			return i;
		}
	}
	return -1;
}

static int UDS_CloseSocket (int index)
{
	memset (&uds_sockets[index], 0, sizeof(uds_sockets[index]));
	return 0;
}

static void UDS_Listen (qboolean state)
{
	if (state && uds_accept_socket < 0)
		uds_accept_socket = UDS_OpenSocket (net_hostport);
	else if (!state && uds_accept_socket >= 0)
	{
		UDS_CloseSocket (uds_accept_socket);
		uds_accept_socket = -1;
	}
}

static void UDS_Shutdown (void)
{
	if (!uds_initialized)
		return;

	if (uds_node)
	{
		udsUnbind (&uds_binding);
		if (uds_hosting)
			udsDestroyNetwork ();
		else
			udsDisconnectNetwork ();
	}

	udsExit ();
	uds_initialized = uds_hosting = false;
	uds_node = 0;
	uds_accept_socket = -1;
	uds_publish_at = 0;
	memset (&uds_room, 0, sizeof(uds_room));
	memset (uds_sockets, 0, sizeof(uds_sockets));
}

static int UDS_Init (void)
{
	return -1; // The menu opens the wireless session before enabling this driver.
}

static int UDS_Connect (int socket, struct qsockaddr *addr)
{
	return addr->sa_family == UDS_ADDRESS_FAMILY ? 0 : -1;
}

static int UDS_CheckNewConnections (void)
{
	uds_socket_t *socket;

	if (uds_accept_socket < 0)
		return -1;

	UDS_Pump ();
	socket = &uds_sockets[uds_accept_socket];
	return socket->size && socket->received == socket->size ? uds_accept_socket : -1;
}

static int UDS_Read (int index, byte *data, int size, struct qsockaddr *address)
{
	uds_socket_t *socket = &uds_sockets[index];
	int length;

	UDS_Pump ();
	if (!socket->size || socket->received != socket->size)
		return 0;

	length = socket->size - 2;
	socket->size = socket->received = 0;
	if (length > size || !socket->peer_port)
		return 0;

	UDS_SetAddress (address, socket->peer, socket->peer_port);
	memcpy (data, socket->data + 2, length);
	return length;
}

static int UDS_Write (int index, byte *data, int size, struct qsockaddr *address)
{
	byte frame[UDS_DATAFRAME_MAXSIZE];
	int offset, sent, count, header;
	unsigned short node = UDS_ReadShort (address->sa_data);
	unsigned short port = UDS_ReadShort (address->sa_data + 2);
	unsigned short sequence = ++uds_sequence;

	if (size <= 0 || size > NET_DATAGRAMSIZE)
		return -1;

	UDS_WriteShort (frame, port);
	UDS_WriteShort (frame + 2, sequence);
	UDS_WriteShort (frame + 4, size + 2);

	for (sent = 0, offset = 0; sent < size; sent += count, offset += count + header)
	{
		header = sent == 0 ? 2 : 0;
		count = MIN(size - sent, (int)sizeof(frame) - UDS_HEADER_SIZE - header);
		UDS_WriteShort (frame + 6, offset);
		if (header)
			UDS_WriteShort (frame + UDS_HEADER_SIZE, uds_sockets[index].port);
		memcpy (frame + UDS_HEADER_SIZE + header, data + sent, count);

		if (R_FAILED(udsSendTo (node, UDS_CHANNEL, UDS_SENDFLAG_Default, frame, UDS_HEADER_SIZE + header + count)))
			return 0;
	}
	return size;
}

static int UDS_Broadcast (int index, byte *data, int size)
{
	struct qsockaddr address;

	UDS_SetAddress (&address, UDS_BROADCAST_NETWORKNODEID, net_hostport);
	return UDS_Write (index, data, size, &address);
}

static char *UDS_AddrToString (struct qsockaddr *address)
{
	static char text[24];

	snprintf (text, sizeof(text), "uds:%u:%u", UDS_ReadShort(address->sa_data), UDS_ReadShort(address->sa_data + 2));
	return text;
}

static int UDS_StringToAddr (char *text, struct qsockaddr *address)
{
	unsigned int node, port;

	if (sscanf(text, "uds:%u:%u", &node, &port) != 2 || !node || node > UDS_MAXNODES || !port || port > 65535)
		return -1;

	UDS_SetAddress (address, node, port);
	return 0;
}

static int UDS_GetSocketAddr (int index, struct qsockaddr *address)
{
	UDS_SetAddress (address, uds_node, uds_sockets[index].port);
	return 0;
}

static int UDS_GetNameFromAddr (struct qsockaddr *address, char *name)
{
	strcpy (name, UDS_AddrToString(address));
	return 0;
}

static int UDS_AddrCompare (struct qsockaddr *a, struct qsockaddr *b)
{
	if (a->sa_family != b->sa_family || UDS_ReadShort(a->sa_data) != UDS_ReadShort(b->sa_data))
		return -1;

	return UDS_ReadShort(a->sa_data + 2) != UDS_ReadShort(b->sa_data + 2);
}

static int UDS_GetSocketPort (struct qsockaddr *address)
{
	return UDS_ReadShort (address->sa_data + 2);
}

static int UDS_SetSocketPort (struct qsockaddr *address, int port)
{
	UDS_WriteShort (address->sa_data + 2, port);
	return 0;
}

net_landriver_t ctr_uds_driver = {
	"UDS", false, 0,
	UDS_Init, UDS_Shutdown, UDS_Listen, UDS_OpenSocket, UDS_CloseSocket,
	UDS_Connect, UDS_CheckNewConnections, UDS_Read, UDS_Write, UDS_Broadcast,
	UDS_AddrToString, UDS_StringToAddr, UDS_GetSocketAddr, UDS_GetNameFromAddr,
	UDS_StringToAddr, UDS_AddrCompare, UDS_GetSocketPort, UDS_SetSocketPort
};

static qboolean UDS_EnableDriver (void)
{
	int socket = UDS_OpenSocket (0);

	if (socket < 0)
		return false;

	net_landrivers[1] = ctr_uds_driver;
	net_landrivers[1].initialized = true;
	net_landrivers[1].controlSock = socket;
	net_numlandrivers = 2;
	return true;
}

int NET_SetAdhoc (qboolean adhoc, qboolean hosting)
{
	udsNetworkStruct network;
	int socket;

	if (sv.active || cls.state == ca_connected || slistInProgress)
		return -1;

	if (uds_initialized)
	{
		UDS_Shutdown ();
		net_landrivers[1].initialized = false;
		net_numlandrivers = 1;
	}

	if (!adhoc)
	{
		if (net_landrivers[0].initialized)
			return 1;
		socket = UDP_Init ();
		if (socket < 0)
			return -1;
		net_landrivers[0].initialized = true;
		net_landrivers[0].controlSock = socket;
		return 1;
	}

	if (net_landrivers[0].initialized)
	{
		UDP_Shutdown ();
		net_landrivers[0].initialized = false;
	}

	if (R_FAILED(udsInit(0x10000, NULL)))
		return -1;

	uds_initialized = true;
	if (!hosting)
		return 1;

	udsGenerateDefaultNetworkStruct (&network, UDS_GAME_ID, 0, MAX_SQUAD_PLAYERS);
	if (R_FAILED(udsCreateNetwork(&network, uds_passphrase, sizeof(uds_passphrase), &uds_binding, UDS_CHANNEL, UDS_DEFAULT_RECVBUFSIZE)))
	{
		UDS_Shutdown ();
		return -1;
	}

	uds_hosting = true;
	uds_node = UDS_HOST_NETWORKNODEID;
	return UDS_EnableDriver () ? 1 : -1;
}

void NET_AdhocLeave (void)
{
	if (!uds_initialized)
		return;

	UDS_Shutdown ();
	net_landrivers[1].initialized = false;
	net_numlandrivers = 1;
}

static void UDS_DisconnectClient (void)
{
	if (!uds_node || uds_hosting)
		return;

	udsUnbind (&uds_binding);
	udsDisconnectNetwork ();
	memset (uds_sockets, 0, sizeof(uds_sockets));
	uds_node = 0;
	net_landrivers[1].initialized = false;
	net_numlandrivers = 1;
}

qboolean NET_AdhocScan (void)
{
	static byte scan_buffer[0x4000];
	udsNetworkScanInfo *networks = NULL;
	size_t count = 0, length, i;
	coop_room_listing_t room;
	hostcache_t *entry;

	hostCacheCount = 0;
	UDS_DisconnectClient ();
	if (!uds_initialized || uds_node || R_FAILED(udsScanBeacons(scan_buffer, sizeof(scan_buffer), &networks, &count, UDS_GAME_ID, 0, NULL, false)))
	{
		free (networks);
		return false;
	}

	for (i = 0; i < count && hostCacheCount < HOSTCACHESIZE; i++)
	{
		length = 0;
		if (R_FAILED(udsGetNetworkStructApplicationData(&networks[i].network, &room, sizeof(room), &length)) || length != sizeof(room) || !room.capacity)
			continue;

		entry = &hostcache[hostCacheCount];
		NET_RoomCacheListing (entry, &room);
		snprintf (entry->cname, sizeof(entry->cname), "uds:%u:%u", UDS_HOST_NETWORKNODEID, net_hostport);
		entry->driver = 1;
		entry->ldriver = 1;
		UDS_SetAddress (&entry->addr, UDS_HOST_NETWORKNODEID, net_hostport);
		uds_rooms[hostCacheCount++] = networks[i].network;
	}

	free (networks);
	return true;
}

qboolean NET_AdhocJoin (int room)
{
	udsConnectionStatus status;

	if (!uds_initialized || uds_hosting || room < 0 || room >= hostCacheCount)
		return false;

	UDS_DisconnectClient ();

	if (R_FAILED(udsConnectNetwork(&uds_rooms[room], uds_passphrase, sizeof(uds_passphrase), &uds_binding, UDS_BROADCAST_NETWORKNODEID, UDSCONTYPE_Client, UDS_CHANNEL, UDS_DEFAULT_RECVBUFSIZE)))
		return false;

	if (R_FAILED(udsGetConnectionStatus(&status)) || !status.cur_NetworkNodeID)
	{
		udsUnbind (&uds_binding);
		udsDisconnectNetwork ();
		return false;
	}

	uds_node = status.cur_NetworkNodeID;
	return UDS_EnableDriver ();
}

void NET_AdhocPublish (void)
{
	coop_room_listing_t listing;
	double now;

	if (!uds_hosting)
		return;

	now = Sys_FloatTime ();
	if (now < uds_publish_at)
		return;

	uds_publish_at = now + 0.5;
	NET_RoomGetListing (&listing);
	if (memcmp(&uds_room, &listing, sizeof(listing)) && R_SUCCEEDED(udsSetApplicationData(&listing, sizeof(listing))))
		uds_room = listing;
}

void NET_AdhocUnpublish (void)
{
	if (!uds_hosting)
		return;

	memset (&uds_room, 0, sizeof(uds_room));
	udsSetApplicationData (&uds_room, sizeof(uds_room));
}
