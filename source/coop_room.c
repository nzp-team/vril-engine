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

#include "nzportable_def.h"
#include "menu/menu_defs.h"

#ifdef MENU_COOPERATIVE
#include "coop_room.h"
#include "net_adhoc.h"
#if defined(NET_ASYNC_INFRASTRUCTURE) || defined(NET_BROADCAST_FALLBACK)
#include "net_udp_platform.h"
#endif

typedef enum
{
	ROOM_CLOSED,
	ROOM_HOST,
	ROOM_SEARCH,
	ROOM_BROWSING,
	ROOM_GUEST,
	ROOM_CONNECTING,
	ROOM_PREPARING,
	ROOM_STARTING
} room_state_t;

typedef enum
{
	ROOM_QUERY = 1,
	ROOM_OFFER,
	ROOM_JOIN,
	ROOM_ROSTER,
	ROOM_LEAVE,
	ROOM_LOADING,
	ROOM_START,
	ROOM_ABORT
} room_message_t;

typedef struct
{
	byte signature[4];
	byte kind;
	byte token[4];
	char title[sizeof(((coop_room_listing_t *)0)->name)];
	coop_room_info_t info;
} room_packet_t;

typedef struct
{
	byte signature[4];
	byte kind;
	byte token[4];
	coop_room_listing_t listing;
} room_offer_t;

typedef struct
{
	struct qsockaddr address;
	double seen;
} room_peer_t;

typedef enum
{
	ROOM_PLATFORM_UNKNOWN,
	ROOM_PLATFORM_PC,
	ROOM_PLATFORM_PSP,
	ROOM_PLATFORM_PSV,
	ROOM_PLATFORM_PS2,
	ROOM_PLATFORM_3DS,
	ROOM_PLATFORM_PS3,
	ROOM_PLATFORM_PS4,
	ROOM_PLATFORM_360,
	ROOM_PLATFORM_XBX,
	ROOM_PLATFORM_NSW,
	ROOM_PLATFORM_WEB
} room_platform_t;

static const byte room_signature[] = {'N', 'Z', 'R', 3};
static const double room_countdown_seconds = 6;
static const double room_loading_timeout = 180;
static room_packet_t room;
static room_peer_t peers[MAX_SQUAD_PLAYERS];
static struct qsockaddr room_host;
static struct qsockaddr room_search_address;
static qboolean room_search_directed;
static qboolean room_search_sent;
static room_state_t room_state;
static net_landriver_t *room_driver;
static int room_socket = -1;
static qboolean room_owns_socket;
static int room_expected;
static qboolean room_connected;
static coop_room_info_t room_sent;
static double room_send_at;
static double room_deadline;
static double room_start_deadline;
static qboolean room_host_ready;
static double room_countdown_end;
static qboolean room_guest_loading;
static qboolean room_has_roster;
static char *room_error;
static char room_socket_error[80];

byte NET_RoomLocalPlatform (void)
{
#if defined(__PSP2__)
	return ROOM_PLATFORM_PSV;
#elif defined(PSP)
	return ROOM_PLATFORM_PSP;
#elif defined(__PS2__)
	return ROOM_PLATFORM_PS2;
#elif defined(__3DS__)
	return ROOM_PLATFORM_3DS;
#elif defined(PLATFORM_PS3)
	return ROOM_PLATFORM_PS3;
#elif defined(PLATFORM_PS4)
	return ROOM_PLATFORM_PS4;
#elif defined(PLATFORM_XBOX360)
	return ROOM_PLATFORM_360;
#elif defined(PLATFORM_XBOX)
	return ROOM_PLATFORM_XBX;
#elif defined(__SWITCH__)
	return ROOM_PLATFORM_NSW;
#elif defined(__EMSCRIPTEN__)
	return ROOM_PLATFORM_WEB;
#else
	return ROOM_PLATFORM_PC;
#endif
}

char *NET_RoomPlatformTag (byte platform)
{
	static char *const tags[] = {
		[ROOM_PLATFORM_PC] = " (PC)",
		[ROOM_PLATFORM_PSP] = " (PSP)",
		[ROOM_PLATFORM_PSV] = " (PSV)",
		[ROOM_PLATFORM_PS2] = " (PS2)",
		[ROOM_PLATFORM_3DS] = " (3DS)",
		[ROOM_PLATFORM_PS3] = " (PS3)",
		[ROOM_PLATFORM_PS4] = " (PS4)",
		[ROOM_PLATFORM_360] = " (360)",
		[ROOM_PLATFORM_XBX] = " (XBX)",
		[ROOM_PLATFORM_NSW] = " (NSW)",
		[ROOM_PLATFORM_WEB] = " (WEB)"
	};

	return platform < sizeof(tags) / sizeof(tags[0]) ? tags[platform] : NULL;
}

static void Room_ShowLoading (void);

static void Room_CopyName (char *dest, size_t size, const char *name)
{
	size_t i;
	unsigned char c;

	for (i = 0; i + 1 < size && name[i]; i++)
	{
		c = name[i];
		dest[i] = c >= ' ' && c != 127 && c != '"' ? c : ' ';
	}
	dest[i] = 0;
}

static int Room_Send (room_message_t kind, struct qsockaddr *address)
{
	size_t size = sizeof(room);

	room.kind = kind;
	if (kind == ROOM_QUERY || kind == ROOM_LEAVE)
		size = offsetof(room_packet_t, title);

	if (address)
		return room_driver->Write (room_socket, (byte *)&room, size, address);
	return room_driver->Broadcast (room_socket, (byte *)&room, size);
}

static void Room_MapTitle (const char *map, char *title, size_t size)
{
	static char cached_map[MAX_QPATH];
	static char cached_title[MAX_QPATH];
	char path[MAX_QPATH + 10];
	FILE *file;

	if (!map[0])
	{
		snprintf (title, size, "Choosing map");
		return;
	}

	if (strcmp(cached_map, map))
	{
		snprintf (cached_map, sizeof(cached_map), "%s", map);
		snprintf (path, sizeof(path), "maps/%s.txt", map);
		cached_title[0] = 0;

		if (COM_FOpenFile (path, &file) != -1)
		{
			if (fgets (cached_title, sizeof(cached_title), file))
				cached_title[strcspn(cached_title, "\r\n")] = 0;
			fclose (file);
		}
	}
	Room_CopyName (title, size, cached_title[0] ? cached_title : "Untitled map");
}

static int Room_PlayerCount (void)
{
	int i, count = 1;

	for (i = 1; i < MAX_SQUAD_PLAYERS; i++)
		if (room.info.players[i][0])
			count++;
	return count;
}

qboolean NET_RoomGetListing (coop_room_listing_t *listing)
{
	int i, rounds = 0;

	memset (listing, 0, sizeof(*listing));

	if (room_state == ROOM_HOST && !room_countdown_end)
	{
		Room_CopyName (listing->name, sizeof(listing->name), room.title);
		Room_MapTitle (room.info.map, listing->map_title, sizeof(listing->map_title));
		listing->players = Room_PlayerCount ();
		listing->capacity = MAX_SQUAD_PLAYERS;
		listing->state = room_connected ? COOP_LISTING_CONNECTED_LOBBY : COOP_LISTING_LOBBY;
		listing->bots = CLAMP(0, (int)sv_botcount.value, listing->capacity - listing->players);
	}
	else if (room_state == ROOM_CLOSED && sv.active && svs.maxclients > 1)
	{
		Room_CopyName (listing->name, sizeof(listing->name), hostname.string);
		Room_MapTitle (sv.name, listing->map_title, sizeof(listing->map_title));
		listing->capacity = svs.maxclients;
		listing->state = COOP_LISTING_MATCH;
		rounds = CLAMP(0, (int)pr_global_struct->rounds, 65535);

		for (i = 0; i < svs.maxclientslimit; i++)
		{
			if (!svs.clients[i].active)
				continue;
			if (svs.clients[i].fake)
				listing->bots++;
			else
				listing->players++;
		}
	}
	else
		return false;

	listing->difficulty = CLAMP(0, (int)sv_difficulty.value, 255);
	listing->gamemode = CLAMP(0, (int)sv_gamemode.value, 255);
	listing->round[0] = rounds & 255;
	listing->round[1] = rounds >> 8;
	return true;
}

int NET_RoomListingRound (const coop_room_listing_t *listing)
{
	return listing->round[0] | (listing->round[1] << 8);
}

static void Room_SendOffer (net_landriver_t *driver, int socket, struct qsockaddr *address)
{
	room_offer_t offer;

	if (!NET_RoomGetListing (&offer.listing))
		return;

	memcpy (offer.signature, room_signature, sizeof(offer.signature));
	offer.kind = ROOM_OFFER;
	memset (offer.token, 0, sizeof(offer.token));
	driver->Write (socket, (byte *)&offer, sizeof(offer), address);
}

static qboolean Room_AnswerQuery (net_landriver_t *driver, int socket, const byte *data, int size, struct qsockaddr *address)
{
	if (size != offsetof(room_packet_t, title) || memcmp(data, room_signature, sizeof(room_signature)) || data[sizeof(room_signature)] != ROOM_QUERY)
		return false;

	Room_SendOffer (driver, socket, address);
	return true;
}

static void Room_RemoveLoadingPeer (const byte *token, struct qsockaddr *address)
{
	if (memcmp (room.token, token, sizeof(room.token)))
		return;

	for (int row = 1; row < MAX_SQUAD_PLAYERS; row++)
	{
		if (room.info.players[row][0] && !room_driver->AddrCompare (&peers[row].address, address))
		{
			room.info.players[row][0] = 0;
			room_expected = MAX(1, room_expected - 1);
			break;
		}
	}
}

qboolean NET_RoomHandleListenerPacket (net_landriver_t *driver, int socket, const byte *data, int size, struct qsockaddr *address)
{
	if (size < (int)offsetof(room_packet_t, title) ||
		memcmp (data, room_signature, sizeof(room_signature)))
		return false;

	if (!Room_AnswerQuery (driver, socket, data, size, address) &&
		room_state == ROOM_STARTING && room_driver == driver && room_socket == socket &&
		data[offsetof(room_packet_t, kind)] == ROOM_LEAVE)
		Room_RemoveLoadingPeer (data + offsetof(room_packet_t, token), address);
	return true;
}

void NET_RoomCacheListing (hostcache_t *entry, const coop_room_listing_t *listing)
{
	memset (entry, 0, sizeof(*entry));
	entry->room = *listing;
	entry->room.name[sizeof(entry->room.name) - 1] = 0;
	entry->room.map_title[sizeof(entry->room.map_title) - 1] = 0;
	Room_CopyName (entry->name, sizeof(entry->name), entry->room.name);
	entry->maxusers = CLAMP(1, listing->capacity, MAX_SQUAD_PLAYERS);
	entry->users = MIN(listing->players, entry->maxusers);
	entry->room.bots = MIN(entry->room.bots, MAX_SQUAD_PLAYERS);
}

static void Room_Close (qboolean notify)
{
	if (room_driver && room_socket >= 0)
	{
#ifdef NET_ADHOC_BEACONS
		if (room_state == ROOM_HOST || room_state == ROOM_PREPARING)
			NET_AdhocUnpublish ();
#endif
		if (notify && room_state == ROOM_GUEST)
			Room_Send (ROOM_LEAVE, &room_host);
		if (room_owns_socket)
			room_driver->CloseSocket (room_socket);
	}
	room_socket = -1;
	room_owns_socket = false;
	room_driver = NULL;
	room_state = ROOM_CLOSED;
	room_search_directed = false;
	room_expected = 0;
	room_connected = false;
	memset (&room_sent, 0, sizeof(room_sent));
	room_start_deadline = 0;
	room_host_ready = false;
	room_countdown_end = 0;
	room_guest_loading = false;
	room_has_roster = false;
	room_error = NULL;
	memset (&room, 0, sizeof(room));
	memset (peers, 0, sizeof(peers));
}

void NET_RoomClose (void)
{
	Room_Close (true);
}

static qboolean Room_OpenSocket (int port)
{
	int i;

	for (i = net_numlandrivers - 1; i >= 0; i--)
	{
		if (!net_landrivers[i].initialized)
			continue;

		room_driver = &net_landrivers[i];
		if (port)
			room_driver->Listen (false);
		room_socket = room_driver->OpenSocket (port);
		room_owns_socket = room_socket >= 0;
		if (room_socket >= 0)
			return true;
	}

	if (!room_driver)
		snprintf (room_socket_error, sizeof(room_socket_error), "No active LAN driver (%d checked)", net_numlandrivers);
	else
		snprintf (room_socket_error, sizeof(room_socket_error), "%s: cannot open port %d", room_driver->name, port);
	room_error = room_socket_error;
#ifdef NET_ADHOC_BEACONS
	if (room_driver == &net_landrivers[1])
		room_error = NET_AdhocError (room_error);
	else if (room_driver == &net_landrivers[0])
		room_error = UDP_LastOpenError (room_error);
#endif
	Con_Printf ("%s\n", room_error);
	return false;
}

qboolean NET_RoomOpen (void)
{
	size_t i;

	NET_RoomClose ();
	if (!Room_OpenSocket (net_hostport))
		return false;

	memcpy (room.signature, room_signature, sizeof(room.signature));
	for (i = 0; i < sizeof(room.token); i++)
		room.token[i] = rand () & 255;

	snprintf (room.title, sizeof(room.title), "%.31s's Game", cl_name.string);
	Room_CopyName (room.info.players[0], sizeof(room.info.players[0]), cl_name.string);
	room.info.platforms[0] = NET_RoomLocalPlatform ();
	room_state = ROOM_HOST;
	return true;
}

static qboolean Room_Search (const struct qsockaddr *address)
{
	NET_RoomClose ();
	hostCacheCount = 0;
	if (!Room_OpenSocket (0))
		return false;

	memcpy (room.signature, room_signature, sizeof(room.signature));
	room_state = ROOM_SEARCH;
	room_search_directed = address != NULL;
	room_search_sent = false;
	if (address)
		room_search_address = *address;
	room_send_at = 0;
	room_deadline = Sys_FloatTime () + (room_search_directed ? 12 : 2);
	return true;
}

qboolean NET_RoomSearch (void)
{
	return Room_Search (NULL);
}

qboolean NET_RoomJoin (const hostcache_t *entry)
{
	struct qsockaddr address = entry->addr;

	// Keep the discovery socket for the lobby.
	if ((room_state != ROOM_SEARCH && room_state != ROOM_BROWSING) ||
		room_socket < 0 || entry->ldriver < 0 || entry->ldriver >= net_numlandrivers ||
		room_driver != &net_landrivers[entry->ldriver] || !room_driver->initialized)
	{
		NET_RoomClose ();
		if (!Room_OpenSocket (0))
			return false;
	}

	room_search_directed = false;
	room_error = NULL;
	room_host = address;
	memcpy (room.signature, room_signature, sizeof(room.signature));
	Room_CopyName (room.info.players[0], sizeof(room.info.players[0]), cl_name.string);
	room_state = ROOM_GUEST;
	room_send_at = 0;
	room_deadline = Sys_FloatTime () + 6;
	return true;
}

static void Room_SendToGuests (room_message_t message)
{
	int i;

	for (i = 1; i < MAX_SQUAD_PLAYERS; i++)
		if (room.info.players[i][0])
			Room_Send (message, &peers[i].address);
}

float NET_RoomCountdown (void)
{
	return (float)MAX(0, room_countdown_end - Sys_FloatTime());
}

static void Room_SendConnected (qboolean loading)
{
	MSG_WriteByte (&sv.reliable_datagram, svc_cooplobby);
	MSG_WriteByte (&sv.reliable_datagram, loading);
	SZ_Write (&sv.reliable_datagram, &room.info, sizeof(room.info));
	room_sent = room.info;
}

static void Room_ConnectedRoster (void)
{
	client_t *client;
	int i, row = 0;

	memset (room.info.players, 0, sizeof(room.info.players));
	memset (room.info.platforms, 0, sizeof(room.info.platforms));

	for (i = 0; i < svs.maxclients && row < MAX_SQUAD_PLAYERS; i++)
	{
		client = &svs.clients[i];
		if (!client->active || client->fake)
			continue;

		Room_CopyName (room.info.players[row], sizeof(room.info.players[row]), client->name);
		room.info.platforms[row] = client->platform;
		row++;
	}
}

qboolean NET_RoomInLobby (void)
{
	return room_connected && (room_state == ROOM_HOST || room_state == ROOM_GUEST || room_state == ROOM_PREPARING);
}

qboolean NET_RoomReturnToLobby (void)
{
	static char map[MAX_QPATH];

	if (!sv.active || isDedicated || svs.maxclients <= 1 || cls.state != ca_connected)
		return false;

	if (NET_RoomInLobby ())
		return true;

	Room_Close (false);
	room_connected = true;
	room_state = ROOM_HOST;
	Room_CopyName (room.title, sizeof(room.title), hostname.string);
	snprintf (map, sizeof(map), "%s", sv.name);
	Room_ConnectedRoster ();
	S_StopAllSounds (true);
	NET_RoomSetMap (map);
	Menu_CoopConnectedLobby (true, map);
	Room_SendConnected (false);
	return true;
}

void NET_RoomReadLobby (void)
{
	coop_room_info_t info;
	byte *data = (byte *)&info;
	qboolean loading = MSG_ReadByte () != 0;
	qboolean entering;
	size_t i;

	for (i = 0; i < sizeof(info); i++)
		data[i] = MSG_ReadByte ();

	if (msg_badread || sv.active || cls.demoplayback)
		return;

	info.map[sizeof(info.map) - 1] = 0;
	for (i = 0; i < MAX_SQUAD_PLAYERS; i++)
		info.players[i][MAX_SCOREBOARDNAME - 1] = 0;
	for (i = 0; i < COOP_SETTING_COUNT; i++)
		info.settings[i][sizeof(info.settings[i]) - 1] = 0;

	entering = !room_connected || room_state != ROOM_GUEST;
	room.info = info;
	if (loading)
	{
		Room_ShowLoading ();
		Room_Close (false);
		return;
	}

	room_connected = true;
	room_state = ROOM_GUEST;
	room_countdown_end = info.countdown ? Sys_FloatTime () + info.countdown / 10.0 : 0;
	if (entering)
	{
		S_StopAllSounds (true);
		Menu_CoopConnectedLobby (false, NULL);
	}
}

static void Room_UpdateCountdown (void)
{
	room.info.countdown = (byte)ceilf(NET_RoomCountdown () * 10);
	if (room_connected)
	{
		Room_ConnectedRoster ();
		if (memcmp(&room.info, &room_sent, sizeof(room.info)))
			Room_SendConnected (false);
	}
	else
		Room_SendToGuests (ROOM_ROSTER);
}

qboolean NET_RoomStart (void)
{
	if (room_state != ROOM_HOST || !room.info.map[0] || room_countdown_end)
		return false;

	room_error = NULL;
	room_countdown_end = Sys_FloatTime () + room_countdown_seconds;
	room_send_at = 0;
	Room_UpdateCountdown ();
	return true;
}

void NET_RoomCancelCountdown (void)
{
	if (room_state != ROOM_HOST || !room_countdown_end)
		return;

	room_countdown_end = 0;
	Room_UpdateCountdown ();
}

static void Room_ShowLoading (void)
{
	char title[MAX_QPATH];

	if (!room.info.map[0] || LoadingScreen_IsActive ())
		return;

	Room_MapTitle (room.info.map, title, sizeof(title));
	menu_is_solo = false;
	key_dest = key_game;
	m_state = m_none;
	LoadingScreen_Begin (room.info.map, title, room.info.settings[COOP_SETTING_MODE], false);
}

static void Room_BeginLoading (double now)
{
	room_countdown_end = 0;
	room.info.countdown = 0;
	if (room_connected)
		Room_ConnectedRoster ();
	room_expected = Room_PlayerCount ();
	room_state = ROOM_PREPARING;
	if (room_connected)
		Room_SendConnected (true);
	room_start_deadline = now + room_loading_timeout;
	room_host_ready = false;
	room_send_at = 0;
#ifdef NET_ADHOC_BEACONS
	NET_AdhocUnpublish ();
#endif
	Room_ShowLoading ();
}

static void Room_LaunchFailed (char *error)
{
	if (room_socket >= 0 && (room_state == ROOM_PREPARING || room_state == ROOM_STARTING))
		Room_SendToGuests (ROOM_ABORT);

	if (room_state == ROOM_STARTING && !room_connected && room_driver)
		room_driver->Listen (false);
	Room_Close (false);
	if (sv.active || cls.state == ca_connected)
		CL_Disconnect_f ();
	Menu_CoopLaunchFailed (error);
}

static void Room_LaunchServer (void)
{
	if (room_connected)
	{
		room_state = ROOM_STARTING;
		svs.serverflags = 0;
		SV_SpawnServer (room.info.map);
		if (!sv.active)
			Room_LaunchFailed ("Could not load the selected map.");
		return;
	}

	// Transfer the lobby socket to the game listener.
	if (!room_driver->AdoptListener || !room_driver->AdoptListener (room_socket))
	{
		Room_LaunchFailed ("Could not transfer the lobby socket.");
		return;
	}
	room_owns_socket = false;
	room_state = ROOM_STARTING;
	room_send_at = 0;
	Menu_LoadMap (room.info.map);
}

qboolean NET_RoomHoldGame (void)
{
	return room_state == ROOM_STARTING;
}

void NET_RoomClientDropped (client_t *client)
{
	if ((room_state == ROOM_STARTING || (room_connected && room_state == ROOM_PREPARING)) &&
		client->netconnection && client->netconnection->driver != 0)
		room_expected = MAX(1, room_expected - 1);
}

qboolean NET_RoomSearching (void)
{
	return room_state == ROOM_SEARCH;
}

qboolean NET_RoomWaiting (void)
{
	return room_state == ROOM_GUEST || room_state == ROOM_CONNECTING;
}

void NET_RoomSetMap (const char *map)
{
	if (room_state == ROOM_HOST)
		snprintf (room.info.map, sizeof(room.info.map), "%s", map);
}

void NET_RoomSetSettings (const char *const *settings)
{
	int i;

	if (room_state != ROOM_HOST)
		return;

	for (i = 0; i < COOP_SETTING_COUNT; i++)
		snprintf (room.info.settings[i], sizeof(room.info.settings[i]), "%s", settings[i]);
}

const coop_room_info_t *NET_RoomInfo (void)
{
	return room_state == ROOM_HOST || room_state == ROOM_GUEST ? &room.info : NULL;
}

char *NET_RoomError (void)
{
	return room_error;
}

static void Room_AddOffer (const coop_room_listing_t *listing, struct qsockaddr *address)
{
	hostcache_t *entry;
	int i;

	if (!listing->capacity)
		return;

	for (i = 0; i < hostCacheCount; i++)
		if (!room_driver->AddrCompare (&hostcache[i].addr, address))
			break;

	if (i == HOSTCACHESIZE)
		return;
	if (i == hostCacheCount)
		hostCacheCount++;

	entry = &hostcache[i];
	NET_RoomCacheListing (entry, listing);
	entry->addr = *address;
	entry->driver = 1;
	entry->ldriver = room_driver - net_landrivers;
	snprintf (entry->cname, sizeof(entry->cname), "%s", room_driver->AddrToString(address));
}

static void Room_UpdatePeer (const room_packet_t *packet, struct qsockaddr *address, double now)
{
	int i, slot = 0;

	for (i = 1; i < MAX_SQUAD_PLAYERS; i++)
	{
		if (room.info.players[i][0])
		{
			if (!room_driver->AddrCompare (&peers[i].address, address))
			{
				slot = i;
				break;
			}
		}
		else if (!slot)
			slot = i;
	}

	if (!slot || (room_countdown_end && !room.info.players[slot][0]))
		return;

	if (packet->kind == ROOM_LEAVE)
	{
		room.info.players[slot][0] = 0;
		return;
	}

	if (!packet->info.players[0][0])
		return;

	peers[slot].address = *address;
	peers[slot].seen = now;
	Room_CopyName (room.info.players[slot], sizeof(room.info.players[slot]), packet->info.players[0]);
	room.info.platforms[slot] = packet->info.platforms[0];
	Room_Send (ROOM_ROSTER, address);
}

static qboolean Room_ConnectAddress (char *address)
{
	if (!CL_TryConnectAddress (address))
	{
		room_error = "Could not connect to the match.";
		return false;
	}

	Room_Close (false);
	menu_is_solo = false;
	key_dest = key_game;
	m_state = m_none;
	SCR_BeginLoadingPlaque ();
	return true;
}

qboolean NET_RoomConnect (const hostcache_t *entry)
{
	char address[sizeof(entry->cname)];

	snprintf (address, sizeof(address), "%s", entry->cname);
	if (room_state == ROOM_SEARCH || room_state == ROOM_BROWSING)
		NET_RoomClose ();
	return Room_ConnectAddress (address);
}

static void Room_ConnectGame (double now)
{
	char address[sizeof(hostcache[0].cname)];

	snprintf (address, sizeof(address), "%s", room_driver->AddrToString(&room_host));
	Room_ShowLoading ();
	if (now >= room_send_at && !Room_ConnectAddress (address))
		room_send_at = Sys_FloatTime () + 0.5;
}

static void Room_Read (double now)
{
	room_packet_t packet;
	room_offer_t offer;
	struct qsockaddr address;
	int i, row, size, comparison;

	for (i = 0; i < 32 && room_socket >= 0; i++)
	{
		memset (&packet, 0, sizeof(packet));
		size = room_driver->Read (room_socket, (byte *)&packet, sizeof(packet), &address);
		if (size <= 0)
			return;
		if (size < (int)offsetof(room_packet_t, title) || memcmp(packet.signature, room_signature, sizeof(packet.signature)))
			continue;
		if (room_state == ROOM_SEARCH && packet.kind == ROOM_OFFER && size == (int)sizeof(offer))
		{
			memcpy (&offer, &packet, sizeof(offer));
			Room_AddOffer (&offer.listing, &address);
			continue;
		}
		if (size != (int)sizeof(packet) && packet.kind != ROOM_QUERY && packet.kind != ROOM_LEAVE)
			continue;

		packet.title[sizeof(packet.title) - 1] = 0;
		packet.info.map[sizeof(packet.info.map) - 1] = 0;
		for (row = 0; row < MAX_SQUAD_PLAYERS; row++)
			packet.info.players[row][MAX_SCOREBOARDNAME - 1] = 0;
		for (row = 0; row < COOP_SETTING_COUNT; row++)
			packet.info.settings[row][sizeof(packet.info.settings[row]) - 1] = 0;

		if (room_state == ROOM_PREPARING && packet.kind == ROOM_LEAVE)
			Room_RemoveLoadingPeer (packet.token, &address);
		else if (room_state == ROOM_HOST)
		{
			if (packet.kind == ROOM_QUERY)
				Room_AnswerQuery (room_driver, room_socket, (byte *)&packet, size, &address);
			else if (packet.kind == ROOM_JOIN || packet.kind == ROOM_LEAVE)
				Room_UpdatePeer (&packet, &address, now);
		}
		else if (room_state == ROOM_GUEST)
		{
			comparison = room_driver->AddrCompare (&room_host, &address);
			if (!comparison && packet.kind == ROOM_ROSTER)
			{
				memcpy (room.token, packet.token, sizeof(room.token));
				if (room_guest_loading)
					continue;
				room.info = packet.info;
				room_has_roster = true;
				room_countdown_end = packet.info.countdown ? now + packet.info.countdown / 10.0 : 0;
				room_deadline = now + 12;
			}
			else if (comparison >= 0 && room_has_roster && !memcmp(room.token, packet.token, sizeof(room.token)))
			{
				if (packet.kind == ROOM_LOADING || packet.kind == ROOM_START)
				{
					room.info = packet.info;
					room_countdown_end = 0;
					if (!room_guest_loading)
					{
						room_guest_loading = true;
					Con_Printf ("Co-op: host began loading at %.1fs\n", now);
						room_send_at = 0;
					}
					room_deadline = now + room_loading_timeout;
					Room_ShowLoading ();
					if (packet.kind == ROOM_START)
					{
					Con_Printf ("Co-op: host ready, connecting at %.1fs\n", now);
						// Release the lobby socket before opening the gameplay socket.
						room_driver->CloseSocket (room_socket);
						room_socket = -1;
						room_owns_socket = false;
						room_state = ROOM_CONNECTING;
						room_send_at = now;
					}
				}
				else if (packet.kind == ROOM_ABORT)
					Room_LaunchFailed ("The host could not start the match.");
			}
		}
	}
}

static void Room_RunLANTest (void)
{
	static qboolean initialized, waiting_for_guest, waiting_for_offer;

	if (!initialized)
	{
		int host = COM_CheckParm ("-lan-test-host");
		int join = COM_CheckParm ("-lan-test-join");
#ifdef NET_SUPPORTS_ADHOC
		if (host || join)
		{
			int status = NET_SetAdhoc (false, host != 0);
			if (!status)
				return;
			if (status < 0)
				Sys_Error ("LAN test could not start infrastructure networking");
		}
#endif
		initialized = true;

		if (host)
		{
			if (host + 1 >= com_argc || !NET_RoomOpen ())
				Sys_Error ("LAN test could not open lobby: %s", room_error ? room_error : "missing map");
			NET_RoomSetMap (com_argv[host + 1]);
			waiting_for_guest = true;
			Con_Printf ("LAN test lobby ready\n");
		}
		else if (join)
		{
			struct qsockaddr address;
			net_landriver_t *udp = &net_landrivers[0];
			qboolean broadcast;

			if (join + 1 >= com_argc || !udp->initialized)
				Sys_Error ("LAN test requires a discovery target and an initialized UDP driver");
			broadcast = !strcmp (com_argv[join + 1], "broadcast");
			if ((!broadcast && udp->GetAddrFromName (com_argv[join + 1], &address) < 0) ||
				!Room_Search (broadcast ? NULL : &address))
				Sys_Error ("LAN test could not search for lobby: %s", room_error ? room_error : "invalid address or unavailable UDP");
			waiting_for_offer = true;
		}
	}

	if (waiting_for_offer)
	{
		if (room_state == ROOM_BROWSING && hostCacheCount)
		{
			if (!NET_RoomJoin (&hostcache[0]))
				Sys_Error ("LAN test could not join discovered lobby: %s", room_error);
			waiting_for_offer = false;
		}
		else if (room_state == ROOM_CLOSED)
			Sys_Error ("%s", room_error ? room_error : "LAN test received no lobby offer");
	}

	if (waiting_for_guest && room_state == ROOM_HOST && Room_PlayerCount () > 1)
	{
		if (!NET_RoomStart ())
			Sys_Error ("LAN test could not start countdown");
		waiting_for_guest = false;
		Con_Printf ("LAN test guest joined lobby\n");
	}
}

void NET_RoomPoll (void)
{
	double now = Sys_FloatTime ();
	int i, ready = 0;
	room_packet_t join;

	Room_RunLANTest ();
#ifdef NET_ADHOC_BEACONS
	NET_AdhocPublish ();
#endif

	if (room_state == ROOM_CLOSED || room_state == ROOM_BROWSING || (room_connected && room_state == ROOM_GUEST))
		return;


	if (room_state != ROOM_STARTING)
		Room_Read (now);
	if (room_state == ROOM_HOST)
	{
		if (!room_connected)
			for (i = 1; i < MAX_SQUAD_PLAYERS; i++)
				if (room.info.players[i][0] && now - peers[i].seen > 6)
					room.info.players[i][0] = 0;

		if (room_countdown_end && now >= room_countdown_end)
			Room_BeginLoading (now);
		else if ((room_connected || room_countdown_end) && now >= room_send_at)
		{
			Room_UpdateCountdown ();
			room_send_at = now + (room_connected ? 0.5 : 0.2);
		}
	}
	else if (room_state == ROOM_SEARCH)
	{
		if (now >= room_deadline)
		{
			if (hostCacheCount)
				room_state = ROOM_BROWSING;
			else
			{
				char *error = "Could not send LAN discovery.";
#ifdef NET_BROADCAST_FALLBACK
				if (!room_search_directed && room_driver == &net_landrivers[0] && UDP_LastBroadcastError ())
					error = UDP_LastBroadcastError ();
#endif
				NET_RoomClose ();
				if (!room_search_sent)
					room_error = error;
			}
		}
		else if (now >= room_send_at)
		{
			if (Room_Send (ROOM_QUERY, room_search_directed ? &room_search_address : NULL) > 0)
				room_search_sent = true;
			room_send_at = now + 0.65;
		}
	}
	else if (room_state == ROOM_GUEST && now >= room_send_at)
	{
		if (now >= room_deadline)
		{
			if (room_guest_loading)
				Room_LaunchFailed ("The host stopped responding while loading.");
			else
			{
				NET_RoomClose ();
				room_error = "The host stopped responding.";
			}
			return;
		}

		if (room_guest_loading)
			return;

		memset (&join, 0, sizeof(join));
		memcpy (join.signature, room_signature, sizeof(join.signature));
		join.kind = ROOM_JOIN;
		join.info.platforms[0] = NET_RoomLocalPlatform ();
		Room_CopyName (join.info.players[0], sizeof(join.info.players[0]), cl_name.string);
		room_driver->Write (room_socket, (byte *)&join, sizeof(join), &room_host);
		room_send_at = now + 0.7;
	}
	else if (room_state == ROOM_CONNECTING)
	{
		if (now >= room_deadline)
			Room_LaunchFailed ("Could not connect to the match.");
		else if (now >= room_send_at)
			Room_ConnectGame (now);
	}
	else if (room_state == ROOM_PREPARING)
	{
		if (!room_connected && now >= room_send_at)
		{
			Room_SendToGuests (ROOM_LOADING);
			room_send_at = now + 0.2;
		}
		if (vid_headless || LoadingScreen_IntroComplete ())
			Room_LaunchServer ();
	}
	else if (room_state == ROOM_STARTING)
	{
		// The listen server can block while its local client precaches the map.
		if (!sv.active || cls.signon != SIGNONS)
		{
			if (now >= room_start_deadline)
				Room_LaunchFailed ("The host could not finish loading.");
			return;
		}

		if (!room_host_ready)
		{
			// Start the guest deadline once the host can accept connections.
			Con_Printf ("Co-op: host loaded in %.1fs\n", now - (room_start_deadline - room_loading_timeout));
			room_host_ready = true;
			room_start_deadline = now + room_loading_timeout;
		}

		if (!room_connected && now >= room_send_at && now < room_start_deadline)
		{
			Room_SendToGuests (ROOM_START);
			room_send_at = now + 0.5;
		}

		for (i = 0; i < svs.maxclients; i++)
			if (svs.clients[i].active && svs.clients[i].match_ready && !svs.clients[i].fake)
				ready++;

		if (ready >= room_expected || now >= room_start_deadline)
		{
			Con_Printf ("Co-op: %d/%d players ready after %.1fs\n", ready, room_expected, now - (room_start_deadline - room_loading_timeout));
			for (i = 0; i < svs.maxclients; i++)
			{
				host_client = &svs.clients[i];
				if (host_client->active && !host_client->fake && !host_client->match_ready && host_client->netconnection && host_client->netconnection->driver != 0)
					SV_DropClient (false);
			}
			MSG_WriteByte (&sv.reliable_datagram, svc_matchloading);
			MSG_WriteByte (&sv.reliable_datagram, false);
			NET_RoomClose ();
		}
	}
}
#endif
