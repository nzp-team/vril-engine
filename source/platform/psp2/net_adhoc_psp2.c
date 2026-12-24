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
// net_adhoc.c

#include "../../nzportable_def.h"
#include "net_adhoc.h"

#include <sys/types.h>
#include <vitasdk.h>
#include <errno.h>

#ifdef __sun__
#include <sys/filio.h>
#endif

#ifdef NeXT
#include <libc.h>
#endif

extern cvar_t hostname;

#define ADHOC_NET 29

typedef struct sockaddr_adhoc
{
	short family;
	uint16_t port;
	char mac[6];
	char zero[6];
} sockaddr_adhoc;

static int net_acceptsocket = -1;		// socket for fielding new connections
static int net_controlsocket = -1;
static int net_broadcastsocket = 0;
static struct qsockaddr broadcastaddr;
static qboolean socket_failed;

static void AdHoc_SocketError (const char *operation, int result)
{
	if (!socket_failed)
		Con_Printf ("Ad-Hoc: %s failed (%08X).\n", operation, (unsigned int)result);
	socket_failed = true;
}

qboolean AdHoc_Healthy (void)
{
	struct qsockaddr addr;

	return !socket_failed && net_controlsocket >= 0 && AdHoc_GetSocketAddr (net_controlsocket, &addr) == 0;
}

//=============================================================================

int AdHoc_Init (void)
{
	struct qsockaddr addr;
	char *colon;

	socket_failed = false;
	
	// if the quake hostname isn't set, set it to player nickname
	if (!strcmp(hostname.string, "UNNAMED"))
	{
		SceAppUtilInitParam init_param;
		SceAppUtilBootParam boot_param;
		memset(&init_param, 0, sizeof(SceAppUtilInitParam));
		memset(&boot_param, 0, sizeof(SceAppUtilBootParam));
		sceAppUtilInit(&init_param, &boot_param);
		char nick[SCE_SYSTEM_PARAM_USERNAME_MAXSIZE];
		sceAppUtilSystemParamGetString(SCE_SYSTEM_PARAM_ID_USERNAME, nick, SCE_SYSTEM_PARAM_USERNAME_MAXSIZE);
		Cvar_Set ("hostname", nick);
	}

	if ((net_controlsocket = AdHoc_OpenSocket (0)) == -1)
		return -1;

	((struct sockaddr_adhoc *)&broadcastaddr)->family = ADHOC_NET;
	int i;
	for(i=0; i<6; i++) ((struct sockaddr_adhoc *)&broadcastaddr)->mac[i] = 0xFF;
	((struct sockaddr_adhoc *)&broadcastaddr)->port = net_hostport;

	if (AdHoc_GetSocketAddr (net_controlsocket, &addr) < 0)
	{
		AdHoc_CloseSocket (net_controlsocket);
		net_controlsocket = -1;
		return -1;
	}
	strcpy(my_tcpip_address,  AdHoc_AddrToString (&addr));

	colon = strrchr (my_tcpip_address, ':');
	if (colon)
		*colon = 0;
	
	
	Con_Printf("AdHoc Initialized as IP %s\n", my_tcpip_address);
	tcpipAvailable = true;

	return net_controlsocket;
}

//=============================================================================

void AdHoc_Shutdown (void)
{
	AdHoc_Listen (false);
	AdHoc_CloseSocket (net_controlsocket);
	net_controlsocket = -1;
	sceNetAdhocctlTerm();
	sceNetAdhocTerm();
	tcpipAvailable = false;
}

//=============================================================================

void AdHoc_Listen (qboolean state)
{
	// enable listening
	if (state)
	{
		if (net_acceptsocket != -1)
			return;
		if ((net_acceptsocket = AdHoc_OpenSocket (net_hostport)) == -1)
			Sys_Error ("AdHoc_Listen: Unable to open accept socket\n");
		return;
	}

	// disable listening
	if (net_acceptsocket == -1)
		return;
	AdHoc_CloseSocket (net_acceptsocket);
	net_acceptsocket = -1;
}

//=============================================================================

int AdHoc_OpenSocket (int port)
{
	SceNetEtherAddr mac;
	int result;

	result = sceNetAdhocctlGetEtherAddr (&mac);
	if (result >= 0)
		result = sceNetAdhocPdpCreate (&mac, port, 0x8000, 0);
	if (result >= 0)
		return result;

	AdHoc_SocketError ("opening a socket", result);
	return -1;
}

//=============================================================================

int AdHoc_CloseSocket (int socket)
{
	if (socket == net_broadcastsocket)
		net_broadcastsocket = 0;
	return sceNetAdhocPdpDelete(socket, 0);
}

//=============================================================================

int AdHoc_Connect (int socket, struct qsockaddr *addr)
{
	return 0;
}

//=============================================================================

static const SceNetAdhocPdpStat *AdHoc_FindPdpStat (int socket, const SceNetAdhocPdpStat *stat)
{
	for (; stat; stat = stat->next)
		if (stat->id == socket)
			return stat;

	return NULL;
}

int AdHoc_CheckNewConnections (void)
{
	SceNetAdhocPdpStat pdpStat[20];
	int len = sizeof(SceNetAdhocPdpStat) * 20;
	
	if (net_acceptsocket == -1) return -1;
	
	int err = sceNetAdhocGetPdpStat(&len, pdpStat);
	if (err < 0 || !len)
		return -1;
	
	const SceNetAdhocPdpStat *tempPdp = AdHoc_FindPdpStat(net_acceptsocket, pdpStat);
	if (!tempPdp)
		return -1;
	else if (tempPdp->rcv_sb_cc > 0) return net_acceptsocket;

	return -1;
}

//=============================================================================

int AdHoc_Read (int socket, byte *buf, int len, struct qsockaddr *addr)
{
	unsigned short port;
	int datalength = len;
	int ret;
	
	memset (addr, 0, sizeof(*addr));
	ret = sceNetAdhocPdpRecv(socket, (SceNetEtherAddr *)((sockaddr_adhoc *)addr)->mac, &port, buf, &datalength, 0, SCE_NET_ADHOC_F_NONBLOCK);
	if (ret == SCE_ERROR_NET_ADHOC_WOULD_BLOCK)
		return 0;
	if (ret < 0)
	{
		AdHoc_SocketError ("receiving a packet", ret);
		return -1;
	}
	
	addr->sa_family = ADHOC_NET;
	((sockaddr_adhoc *)addr)->port = port;
	
	return datalength;
}

//=============================================================================

int AdHoc_MakeSocketBroadcastCapable (int socket)
{
	net_broadcastsocket = socket;

	return 0;
}

//=============================================================================

int AdHoc_Broadcast (int socket, byte *buf, int len)
{
	int ret;

	if (socket != net_broadcastsocket)
	{
		if (net_broadcastsocket != 0)
			Sys_Error("Attempted to use multiple broadcasts sockets\n");
		ret = AdHoc_MakeSocketBroadcastCapable (socket);
		if (ret == -1)
		{
			Con_Printf("Unable to make socket broadcast capable\n");
			return ret;
		}
	}

	return AdHoc_Write (socket, buf, len, &broadcastaddr);
}

//=============================================================================

int AdHoc_Write (int socket, byte *buf, int len, struct qsockaddr *addr)
{
	int ret;

	ret = sceNetAdhocPdpSend(socket, (SceNetEtherAddr *)((sockaddr_adhoc *)addr)->mac, ((sockaddr_adhoc *)addr)->port, buf, len, 0, SCE_NET_ADHOC_F_NONBLOCK);
	if (ret == SCE_ERROR_NET_ADHOC_WOULD_BLOCK)
		return 0;
	if (ret < 0)
	{
		AdHoc_SocketError ("sending a packet", ret);
		return -1;
	}
	return len;
}

//=============================================================================

char *AdHoc_AddrToString (struct qsockaddr *addr)
{
	static char buffer[24];

	sceNetEtherNtostr((SceNetEtherAddr *)((sockaddr_adhoc *)addr)->mac, buffer, 22);
	snprintf (buffer + strlen(buffer), sizeof(buffer) - strlen(buffer), ":%u", ((sockaddr_adhoc *)addr)->port);
	return buffer;
}

//=============================================================================

int AdHoc_StringToAddr (char *string, struct qsockaddr *addr)
{
	int ha1, ha2, ha3, ha4, ha5, ha6, hp;

	int r = sscanf(string, "%x:%x:%x:%x:%x:%x:%d", &ha1, &ha2, &ha3, &ha4, &ha5, &ha6, &hp);
	if (r < 6) return -1;
	if (r < 7) hp = net_hostport;
	if (hp <= 0 || hp > 65535) return -1;
	memset (addr, 0, sizeof(*addr));
	addr->sa_family = ADHOC_NET;
	((struct sockaddr_adhoc *)addr)->mac[0] = ha1 & 0xFF;
	((struct sockaddr_adhoc *)addr)->mac[1] = ha2 & 0xFF;
	((struct sockaddr_adhoc *)addr)->mac[2] = ha3 & 0xFF;
	((struct sockaddr_adhoc *)addr)->mac[3] = ha4 & 0xFF;
	((struct sockaddr_adhoc *)addr)->mac[4] = ha5 & 0xFF;
	((struct sockaddr_adhoc *)addr)->mac[5] = ha6 & 0xFF;
	((struct sockaddr_adhoc *)addr)->port = hp & 0xFFFF;
	return 0;
}

//=============================================================================

int AdHoc_GetSocketAddr (int socket, struct qsockaddr *addr)
{
	SceNetAdhocPdpStat pdpStat[20];
	int len = sizeof(SceNetAdhocPdpStat) * 20;

	int err = sceNetAdhocGetPdpStat(&len, pdpStat);
	if (err < 0 || !len)
		return -1;

	const SceNetAdhocPdpStat *tempPdp = AdHoc_FindPdpStat(socket, pdpStat);
	if (!tempPdp)
		return -1;

	memset (addr, 0, sizeof(*addr));
	memcpy(((struct sockaddr_adhoc *)addr)->mac, &tempPdp->laddr, 6);
	((struct sockaddr_adhoc *)addr)->port = tempPdp->lport;
	addr->sa_family = ADHOC_NET;
	return 0;
}

//=============================================================================

int AdHoc_GetNameFromAddr (struct qsockaddr *addr, char *name)
{
	strcpy (name, AdHoc_AddrToString (addr));
	return 0;
}

//=============================================================================

int AdHoc_GetAddrFromName(char *name, struct qsockaddr *addr)
{
	return AdHoc_StringToAddr(name, addr);
}

//=============================================================================

int AdHoc_AddrCompare (struct qsockaddr *addr1, struct qsockaddr *addr2)
{
	if (memcmp(((struct sockaddr_adhoc *)addr1)->mac, ((struct sockaddr_adhoc *)addr2)->mac, 6) != 0) return -1;
	if (((struct sockaddr_adhoc *)addr1)->port != ((struct sockaddr_adhoc *)addr2)->port) return 1;
	
	return 0;
}

//=============================================================================

int AdHoc_GetSocketPort (struct qsockaddr *addr)
{
	return ((struct sockaddr_adhoc *)addr)->port;
}


int AdHoc_SetSocketPort (struct qsockaddr *addr, int port)
{
	((struct sockaddr_adhoc *)addr)->port = port;
	return 0;
}

//=============================================================================