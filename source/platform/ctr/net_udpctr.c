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
#include "net_udp.h"

#include <3ds.h>
#include <arpa/inet.h>
#include <errno.h>
#include <malloc.h>
#include <unistd.h>

#define SOC_BUFFERSIZE 0x100000
#define SOC_ALIGN 0x1000

static u32 *soc_buffer;
static Handle wifi_event;
static qboolean wifi_ac_active;
static double wifi_deadline;
static double wifi_retry_at;
static char wifi_error[80];

qboolean UDP_InfrastructureReady (void)
{
	return wifi_ac_active && !wifi_event;
}

char *UDP_InfrastructureError (char *fallback)
{
	return wifi_error[0] ? wifi_error : UDP_LastOpenError (fallback);
}

void UDP_CancelInfrastructure (void)
{
	if (!wifi_event)
		return;
	svcCloseHandle (wifi_event);
	wifi_event = 0;
	wifi_ac_active = false;
	acExit ();
}

static int UDP_InfrastructureFailed (const char *operation, Result result)
{
	u32 error, detail;

	snprintf (wifi_error, sizeof(wifi_error), "%s (0x%08X)", operation, (unsigned)result);
	Con_Printf ("%s\n", wifi_error);
	if (wifi_ac_active)
	{
		if (R_SUCCEEDED(ACU_GetLastErrorCode (&error)))
			Con_Printf ("AC last error: 0x%08X\n", (unsigned)error);
		if (R_SUCCEEDED(ACU_GetLastDetailErrorCode (&detail)))
			Con_Printf ("AC detail error: 0x%08X\n", (unsigned)detail);
	}
	UDP_CancelInfrastructure ();
	return -1;
}

// Return 0 while AC connects or the socket service is still coming up.
int UDP_PrepareInfrastructure (int *socket)
{
	const double now = Sys_FloatTime ();
	Result result;
	u32 wifi_status = 0;
	acuConfig config;

	if (wifi_event)
	{
		if (now < wifi_retry_at)
			return 0;

		result = svcWaitSynchronization (wifi_event, 0);
		if (R_DESCRIPTION(result) == RD_TIMEOUT && now < wifi_deadline)
			return 0;
		if (result != 0)
			return UDP_InfrastructureFailed ("Wi-Fi connection wait failed", result);

		result = ACU_GetWifiStatus (&wifi_status);
		if (R_FAILED(result) || !wifi_status)
		{
			if (now < wifi_deadline)
			{
				wifi_retry_at = now + 0.25;
				return 0;
			}
			return UDP_InfrastructureFailed ("Wi-Fi did not connect", result);
		}

		*socket = UDP_Init ();
		if (*socket < 0)
		{
			if (UDP_LastOpenErrno () == ENETDOWN && now < wifi_deadline)
			{
				wifi_retry_at = now + 0.25;
				return 0;
			}
			UDP_CancelInfrastructure ();
			return -1;
		}

		Con_Printf ("Wi-Fi connected through AC (status 0x%X)\n", (unsigned)wifi_status);
		svcCloseHandle (wifi_event);
		wifi_event = 0;
		return 1;
	}

	wifi_error[0] = 0;
	if (COM_CheckParm ("-noudp"))
		return -1;

	result = acInit ();
	if (R_FAILED(result))
		return UDP_InfrastructureFailed ("acInit failed", result);

	result = svcCreateEvent (&wifi_event, RESET_STICKY);
	if (R_FAILED(result))
	{
		wifi_event = 0;
		acExit ();
		return UDP_InfrastructureFailed ("Wi-Fi event creation failed", result);
	}
	wifi_ac_active = true;

	result = ACU_CreateDefaultConfig (&config);
	if (R_SUCCEEDED(result))
		result = ACU_SetNetworkArea (&config, 2);
	if (R_SUCCEEDED(result))
		result = ACU_SetAllowApType (&config, (u8)AC_AP_TYPE_ALL);
	if (R_SUCCEEDED(result))
		result = ACU_SetRequestEulaVersion (&config);
	if (R_FAILED(result))
		return UDP_InfrastructureFailed ("Wi-Fi configuration failed", result);

	result = ACU_ConnectAsync (&config, wifi_event);
	if (R_FAILED(result))
		return UDP_InfrastructureFailed ("Wi-Fi connection request failed", result);

	Con_Printf ("Requested Wi-Fi connection through AC\n");
	wifi_deadline = now + 10;
	wifi_retry_at = 0;
	return 0;
}

qboolean UDP_PlatformStart (udp_platform_config_t *config)
{
	Result result;
	struct in_addr ip, mask, broadcast;

	soc_buffer = memalign (SOC_ALIGN, SOC_BUFFERSIZE);
	if (!soc_buffer)
	{
		Con_Printf ("Failed to allocate socket service buffer\n");
		return false;
	}

	result = socInit (soc_buffer, SOC_BUFFERSIZE);
	if (R_FAILED(result))
	{
		Con_Printf ("socInit failed: 0x%08X\n", (unsigned)result);
		free (soc_buffer);
		soc_buffer = NULL;
		return false;
	}

	config->control_port = 5000;
	config->broadcast = true;
	if (SOCU_GetIPInfo (&ip, &mask, &broadcast) == 0)
	{
		config->local_address = ip.s_addr;
		config->broadcast_address = broadcast.s_addr;
		if (ip.s_addr && mask.s_addr && ntohl(~mask.s_addr) > 1)
			config->broadcast_address = ip.s_addr | ~mask.s_addr;
	}
	else
		config->local_address = gethostid ();
	Q_strlcpy (config->hostname, "3ds", sizeof(config->hostname));
	return true;
}

void UDP_PlatformStop (void)
{
	socExit ();
	free (soc_buffer);
	soc_buffer = NULL;
	if (wifi_ac_active && !wifi_event)
	{
		acExit ();
		wifi_ac_active = false;
	}
}
