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

#pragma once

enum
{
	COOP_LISTING_LOBBY,
	COOP_LISTING_MATCH,
	COOP_LISTING_CONNECTED_LOBBY
};

qboolean NET_RoomGetListing (coop_room_listing_t *listing);
qboolean NET_RoomHandleListenerPacket (net_landriver_t *driver, int socket, const byte *data, int size, struct qsockaddr *address);
void NET_RoomCacheListing (hostcache_t *entry, const coop_room_listing_t *listing);
char *NET_RoomPlatformTag (byte platform);
int NET_RoomListingRound (const coop_room_listing_t *listing);
qboolean NET_RoomConnect (const hostcache_t *entry);
qboolean NET_RoomOpen (void);
qboolean NET_RoomSearch (void);
qboolean NET_RoomJoin (const hostcache_t *entry);
qboolean NET_RoomStart (void);
void NET_RoomCancelCountdown (void);
float NET_RoomCountdown (void);
qboolean NET_RoomHoldGame (void);
qboolean NET_RoomInLobby (void);
qboolean NET_RoomReturnToLobby (void);
void NET_RoomReadLobby (void);
void NET_RoomClientDropped (client_t *client);
byte NET_RoomLocalPlatform (void);
qboolean NET_RoomSearching (void);
qboolean NET_RoomWaiting (void);
void NET_RoomSetMap (const char *map);
void NET_RoomSetSettings (const char *const *settings);
const coop_room_info_t *NET_RoomInfo (void);
char *NET_RoomError (void);
void NET_RoomClose (void);
void NET_RoomPoll (void);
