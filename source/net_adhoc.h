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

#pragma once

#define NZP_ADHOC_PRODUCT "NZPORT001"
#define NZP_ADHOC_GROUP   "NZP"

// Positive when ready, zero while a system dialog is open, negative on failure.
int NET_SetAdhoc (qboolean adhoc, qboolean hosting);

#ifdef NET_ASYNC_INFRASTRUCTURE
void UDP_CancelInfrastructure (void);
char *UDP_InfrastructureError (char *fallback);
#endif

#ifdef NET_ADHOC_BEACONS
char *NET_AdhocError (char *fallback);
void NET_AdhocLeave (void);
qboolean NET_AdhocScan (void);
qboolean NET_AdhocJoin (int room);
void NET_AdhocPublish (void);
void NET_AdhocUnpublish (void);
#endif
