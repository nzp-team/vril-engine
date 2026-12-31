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
#include "../../net_udp_platform.h"

#include <arpa/inet.h>
#include <switch.h>

qboolean UDP_PlatformStart (udp_platform_config_t *config)
{
	Result result = socketInitializeDefault ();
	if (R_FAILED(result))
	{
		Con_Printf ("socketInitializeDefault failed: 0x%08X\n", (unsigned)result);
		return false;
	}
	config->control_port = 5000;
	result = nifmInitialize (NifmServiceType_User);
	if (R_SUCCEEDED(result))
	{
		u32 address, netmask;
		result = nifmGetCurrentIpConfigInfo (&address, &netmask, NULL, NULL, NULL);
		if (R_SUCCEEDED(result) && address)
		{
			config->local_address = address;
			if (netmask && netmask != UINT32_MAX)
				config->broadcast_address = address | ~netmask;
		}
		nifmExit ();
	}
	if (R_FAILED(result))
		Con_DPrintf ("Switch LAN address unavailable: 0x%08X\n", (unsigned)result);
	config->broadcast = true;
	config->reverse_dns = true;
	Q_strlcpy (config->hostname, "switch", sizeof(config->hostname));
	return true;
}

void UDP_PlatformStop (void)
{
	socketExit ();
}
