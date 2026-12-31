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
#ifdef NET_USE_WINSOCK
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#else
#include <unistd.h>
#endif

#include "../../nzportable_def.h"
#include "../../net_udp_platform.h"

qboolean UDP_PlatformStart (udp_platform_config_t *config)
{
#ifdef NET_USE_WINSOCK
	WSADATA data;
	int error = WSAStartup (MAKEWORD(2, 2), &data);
	if (error)
	{
		Con_Printf ("WSAStartup failed, error %d\n", error);
		return false;
	}
#endif
	Q_strlcpy (config->hostname, "localhost", sizeof(config->hostname));
	gethostname (config->hostname, sizeof(config->hostname));
	config->hostname[sizeof(config->hostname) - 1] = 0;
#ifdef NET_USE_WINSOCK
	struct hostent *host = gethostbyname (config->hostname);
	config->local_address = inet_addr ("127.0.0.1");
	if (host && host->h_addr_list[0])
		memcpy (&config->local_address, host->h_addr_list[0], sizeof(config->local_address));
#else
	config->local_address = gethostid ();
#endif
	config->broadcast = true;
	config->reverse_dns = true;
	return true;
}

void UDP_PlatformStop (void)
{
#ifdef NET_USE_WINSOCK
	WSACleanup ();
#endif
}
