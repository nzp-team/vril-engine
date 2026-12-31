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
// net_udp.c

#include "../../nzportable_def.h"
#include "../../net_listener.h"
#include "net_udp.h"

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

#define MAX_NAME 512
struct hostent{
  char  *h_name;         /* official (cannonical) name of host               */
  char **h_aliases;      /* pointer to array of pointers of alias names      */
  int    h_addrtype;     /* host address type: AF_INET                       */
  int    h_length;       /* length of address: 4                             */
  char **h_addr_list;    /* pointer to array of pointers with IPv4 addresses */
};
#define h_addr h_addr_list[0]

// Since using standard sceNet structs seems to cause problems, let's re-implement linux-like interface
#define AF_INET SCE_NET_AF_INET
#define SOCK_DGRAM SCE_NET_SOCK_DGRAM
#define IPPROTO_UDP SCE_NET_IPPROTO_UDP
#define SOL_SOCKET SCE_NET_SOL_SOCKET
#define MSG_PEEK SCE_NET_MSG_PEEK
#define INADDR_BROADCAST SCE_NET_INADDR_BROADCAST
#define SO_BROADCAST SCE_NET_SO_BROADCAST
#define INADDR_ANY SCE_NET_INADDR_ANY
#define SO_NBIO SCE_NET_SO_NBIO

struct in_addr {
    unsigned long s_addr;  // load with inet_aton()
};

struct sockaddr_in {
    short            sin_family;   // e.g. AF_INET
    unsigned short   sin_port;     // e.g. htons(3490)
    struct in_addr   sin_addr;     // see struct in_addr, below
    char             sin_zero[8];  // zero this if you want to
};

struct sockaddr {
    unsigned short    sa_family;    // address family, AF_xxx
    char              sa_data[14];  // 14 bytes of protocol address
};

inline int convertSceNetSockaddrIn(struct SceNetSockaddrIn* src, struct sockaddr_in* dst){
	if (dst == NULL || src == NULL) return -1;
	dst->sin_family = src->sin_family;
	dst->sin_port = src->sin_port;
	dst->sin_addr.s_addr = src->sin_addr.s_addr;
	return 0;
}

inline int convertSockaddrIn(struct SceNetSockaddrIn* dst, const struct sockaddr_in* src){
	if (dst == NULL || src == NULL) return -1;
	dst->sin_family = src->sin_family;
	dst->sin_port = src->sin_port;
	dst->sin_addr.s_addr = src->sin_addr.s_addr;
	return 0;
}

inline int convertSceNetSockaddr(struct SceNetSockaddr* src, struct sockaddr* dst){
	if (dst == NULL || src == NULL) return -1;
	dst->sa_family = src->sa_family;
	memcpy(dst->sa_data,src->sa_data,14);
	return 0;
}

inline int convertSockaddr(struct SceNetSockaddr* dst, const struct sockaddr* src){
	if (dst == NULL || src == NULL) return -1;
	dst->sa_len = sizeof(*dst);
	dst->sa_family = src->sa_family;
	memcpy(dst->sa_data,src->sa_data,14);
	return 0;
}

inline int socket(int domain, int type, int protocol){
	return sceNetSocket("Socket", domain, type, protocol);
}

inline int recvfrom(int sockfd, void* buf, long len, int flags, struct sockaddr* src_addr, unsigned int* addrlen){
	struct SceNetSockaddr tmp;
	int res = sceNetRecvfrom(sockfd, buf, len, flags, src_addr ? &tmp : NULL, src_addr ? addrlen : NULL);
	if (res >= 0 && src_addr)
		convertSceNetSockaddr(&tmp, src_addr);
	return res;
}

inline int getsockname(int sockfd, struct sockaddr *addr, unsigned int *addrlen){
	struct SceNetSockaddr tmp;
	int res = sceNetGetsockname(sockfd, &tmp, addrlen);
	if (res >= 0)
		convertSceNetSockaddr(&tmp, addr);
	return res;
}

inline int bind(int sockfd, const struct sockaddr* addr, unsigned int addrlen){
	struct SceNetSockaddr tmp;
	convertSockaddr(&tmp, addr);
	return sceNetBind(sockfd, &tmp, addrlen);
}

inline int close(int sockfd){
	return sceNetSocketClose(sockfd);
}

inline int setsockopt(int sockfd, int level, int optname, const void *optval, unsigned int optlen){
	return sceNetSetsockopt(sockfd, level, optname, optval, optlen);
}

inline int sendto(int sockfd, const void *buf, unsigned int len, int flags, const struct sockaddr *dest_addr, unsigned int addrlen){
	struct SceNetSockaddr tmp;
	convertSockaddr(&tmp, dest_addr);
	return sceNetSendto(sockfd, buf, len, flags, &tmp, addrlen);
}

// Copy-pasted from xyz code
static struct hostent *gethostbyname(const char *name)
{
    static struct hostent ent;
    static char sname[MAX_NAME] = "";
    static struct SceNetInAddr saddr = { 0 };
    static char *addrlist[2] = { (char *) &saddr, NULL };

    int rid;
    int err;
    rid = sceNetResolverCreate("resolver", NULL, 0);
    if(rid < 0) {
        return NULL;
    }

    err = sceNetResolverStartNtoa(rid, name, &saddr, 0, 0, 0);
    sceNetResolverDestroy(rid);
    if(err < 0) {
        return NULL;
    }

    ent.h_name = sname;
    ent.h_aliases = 0;
    ent.h_addrtype = SCE_NET_AF_INET;
    ent.h_length = sizeof(struct SceNetInAddr);
    ent.h_addr_list = addrlist;
    ent.h_addr = addrlist[0];

    return &ent;
}

static int net_acceptsocket = -1;		// socket for fielding new connections
static int net_controlsocket;
static int net_broadcastsocket = -1;
static struct qsockaddr broadcastaddr;

static unsigned long myAddr;

#include "net_udp.h"

//=============================================================================
static void *net_memory = NULL;
#define NET_INIT_SIZE 1*1024*1024

int UDP_Init (void)
{
	struct qsockaddr addr;
	char *colon;
	SceNetInitParam initparam;
	
	if (COM_CheckParm ("-noudp"))
		return -1;
	
	// Start SceNet & SceNetCtl
	int ret = sceNetShowNetstat();
	if (ret == SCE_NET_ERROR_ENOTINIT) {
		net_memory = malloc(NET_INIT_SIZE);

		initparam.memory = net_memory;
		initparam.size = NET_INIT_SIZE;
		initparam.flags = 0;

		ret = sceNetInit(&initparam);
		if (ret < 0) return -1;
		
		ret = sceNetCtlInit();
		if (ret < 0){
			sceNetTerm();
			free(net_memory);
			return -1;
		}
	}	
	
	// Getting IP address
	SceNetCtlInfo info;
	unsigned int netmask;

	myAddr = 0;
	if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) >= 0)
		sceNetInetPton (SCE_NET_AF_INET, info.ip_address, &myAddr);
	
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

	if ((net_controlsocket = UDP_OpenSocket (0)) == -1)
		return -1;

	((struct sockaddr_in *)&broadcastaddr)->sin_family = AF_INET;
	((struct sockaddr_in *)&broadcastaddr)->sin_addr.s_addr = INADDR_BROADCAST;
	if (myAddr && sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &info) >= 0 && sceNetInetPton(SCE_NET_AF_INET, info.netmask, &netmask) == 1)
		((struct sockaddr_in *)&broadcastaddr)->sin_addr.s_addr = myAddr | ~netmask;
	((struct sockaddr_in *)&broadcastaddr)->sin_port = sceNetHtons(net_hostport);

	UDP_GetSocketAddr (net_controlsocket, &addr);
	strcpy(my_tcpip_address,  UDP_AddrToString (&addr));

	colon = strrchr (my_tcpip_address, ':');
	if (colon)
		*colon = 0;
	
	Con_Printf("UDP Initialized as IP %s\n", my_tcpip_address);
	tcpipAvailable = true;

	return net_controlsocket;
}

//=============================================================================

void UDP_Shutdown (void)
{
	UDP_Listen (false);
	UDP_CloseSocket (net_controlsocket);
	net_controlsocket = -1;
	tcpipAvailable = false;
	//sceNetCtlTerm();
	//sceNetTerm();
	//free(net_memory);
}

//=============================================================================

qboolean UDP_AdoptListener(int socket)
{
	return NET_AdoptListener (&net_acceptsocket, socket);
}

void UDP_Listen (qboolean state)
{
	NET_SetListener (&net_acceptsocket, state, UDP_OpenSocket, UDP_CloseSocket, "UDP");
}

//=============================================================================

int UDP_OpenSocket (int port)
{
	int newsocket;
	struct sockaddr_in address;
	uint32_t _true = true;

	int result;
	const char *operation = "nonblocking";
	if ((newsocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) < 0) {
		Con_Printf ("UDP socket port %d: %d\n", port, newsocket);
		return -1;
	}

	result = setsockopt(newsocket, SOL_SOCKET, SO_NBIO, &_true, sizeof(_true));
	if (result < 0)
		goto ErrorReturn;

	memset(&address, 0, sizeof(struct sockaddr_in)); // JPG 1.05 - fix by JDC
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = INADDR_ANY;
	address.sin_port = sceNetHtons(port);
	operation = "bind";
	result = bind(newsocket, (struct sockaddr *)&address, sizeof(address));
	if (result < 0)
		goto ErrorReturn;

	return newsocket;

ErrorReturn:
	Con_Printf ("UDP %s port %d: %d\n", operation, port, result);
	UDP_CloseSocket (newsocket);
	return -1;
}

//=============================================================================

int UDP_CloseSocket (int socket)
{
	if (socket == net_broadcastsocket)
		net_broadcastsocket = -1;
	int result = close(socket);
	if (result < 0)
	    Con_Printf("UDP close %d: %d\n", socket, result);
	return result;
}


//=============================================================================
/*
============
PartialIPAddress

this lets you type only as much of the net address as required, using
the local network components to fill in the rest
============
*/
static int PartialIPAddress (char *in, struct qsockaddr *hostaddr)
{
	char buff[256];
	char *b;
	int addr;
	int num;
	int mask;
	int run;
	int port;

	buff[0] = '.';
	b = buff;
	strcpy(buff+1, in);
	if (buff[1] == '.')
		b++;

	addr = 0;
	mask=-1;
	while (*b == '.')
	{
		b++;
		num = 0;
		run = 0;
		while (!( *b < '0' || *b > '9'))
		{
		  num = num*10 + *b++ - '0';
		  if (++run > 3)
		  	return -1;
		}
		if ((*b < '0' || *b > '9') && *b != '.' && *b != ':' && *b != 0)
			return -1;
		if (num < 0 || num > 255)
			return -1;
		mask<<=8;
		addr = (addr<<8) + num;
	}

	if (*b++ == ':')
		port = atoi(b);
	else
		port = net_hostport;
	
	hostaddr->sa_family = SCE_NET_AF_INET;
	((struct sockaddr_in *)hostaddr)->sin_port = sceNetHtons((short)port);
	((struct sockaddr_in *)hostaddr)->sin_addr.s_addr = (myAddr & sceNetHtonl(mask)) | sceNetHtonl(addr);

	return 0;
}
//=============================================================================

int UDP_Connect (int socket, struct qsockaddr *addr)
{
	return 0;
}

//=============================================================================

int UDP_CheckNewConnections (void)
{
	byte pending;
	
	if (net_acceptsocket == -1)
		return -1;

	if (recvfrom(net_acceptsocket, &pending, sizeof(pending), MSG_PEEK, NULL, NULL) >= 0)
		return net_acceptsocket;

	return -1;
}

//=============================================================================

int UDP_Read (int socket, byte *buf, int len, struct qsockaddr *addr)
{
	unsigned int addrlen = sizeof (struct qsockaddr);
	int ret;
	
	ret = recvfrom(socket, buf, len, 0, (struct sockaddr *)addr, &addrlen);
	if (ret == SCE_NET_ERROR_EAGAIN || ret == SCE_NET_ERROR_ECONNREFUSED)
		return 0;
	else if (ret < 0)
		return -1;
	return ret;
}

//=============================================================================

int UDP_MakeSocketBroadcastCapable (int socket)
{
	int				i = 1;
	// make this socket broadcast capable
	if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, (char *)&i, sizeof(i)) < 0)
		return -1;
	net_broadcastsocket = socket;

	return 0;
}

//=============================================================================

int UDP_Broadcast (int socket, byte *buf, int len)
{
	int ret;

	if (socket != net_broadcastsocket)
	{
		ret = UDP_MakeSocketBroadcastCapable (socket);
		if (ret == -1)
		{
			Con_Printf("Unable to make socket broadcast capable\n");
			return ret;
		}
	}

	return UDP_Write (socket, buf, len, &broadcastaddr);
}

//=============================================================================

int UDP_Write (int socket, byte *buf, int len, struct qsockaddr *addr)
{
	int ret;

	ret = sendto(socket, buf, len, 0, (struct sockaddr *)addr, sizeof(struct qsockaddr));
	if (ret == SCE_NET_ERROR_EAGAIN)
		return 0;
	else if (ret < 0)
		return -1;
	return ret;
}

//=============================================================================

char *UDP_AddrToString (struct qsockaddr *addr)
{
	static char buffer[22];
	int haddr;

	haddr = sceNetNtohl(((struct sockaddr_in *)addr)->sin_addr.s_addr);
	sprintf(buffer, "%d.%d.%d.%d:%d", (haddr >> 24) & 0xff, (haddr >> 16) & 0xff, (haddr >> 8) & 0xff, haddr & 0xff, sceNetNtohs(((struct sockaddr_in *)addr)->sin_port));
	return buffer;
}

//=============================================================================

int UDP_StringToAddr (char *string, struct qsockaddr *addr)
{
	int ha1, ha2, ha3, ha4, hp;
	int ipaddr;

	sscanf(string, "%d.%d.%d.%d:%d", &ha1, &ha2, &ha3, &ha4, &hp);
	ipaddr = (ha1 << 24) | (ha2 << 16) | (ha3 << 8) | ha4;

	addr->sa_family = AF_INET;
	((struct sockaddr_in *)addr)->sin_addr.s_addr = sceNetHtonl(ipaddr);
	((struct sockaddr_in *)addr)->sin_port = sceNetHtons(hp);
	return 0;
}

//=============================================================================

int UDP_GetSocketAddr (int socket, struct qsockaddr *addr)
{
	unsigned int addrlen = sizeof(struct qsockaddr);
	unsigned int a, tmp;

	memset(addr, 0, sizeof(struct qsockaddr));
	if (getsockname(socket, (struct sockaddr *)addr, &addrlen) < 0)
		return -1;
	a = ((struct sockaddr_in *)addr)->sin_addr.s_addr;
	sceNetInetPton(SCE_NET_AF_INET, "127.0.0.1", &tmp);
	if (a == 0 || a == tmp)
		((struct sockaddr_in *)addr)->sin_addr.s_addr = myAddr;

	return 0;
}

//=============================================================================

int UDP_GetNameFromAddr (struct qsockaddr *addr, char *name)
{
	strcpy (name, UDP_AddrToString (addr));
	return 0;
}

//=============================================================================

int UDP_GetAddrFromName(char *name, struct qsockaddr *addr)
{
	struct hostent *hostentry;

	if (name[0] >= '0' && name[0] <= '9')
		return PartialIPAddress (name, addr);

	hostentry = gethostbyname (name);
	if (!hostentry)
		return -1;

	addr->sa_family = SCE_NET_AF_INET;
	((struct sockaddr_in *)addr)->sin_port = sceNetHtons(net_hostport);
	((struct sockaddr_in *)addr)->sin_addr.s_addr = *(int *)hostentry->h_addr_list[0];

	return 0;
}

//=============================================================================

int UDP_AddrCompare (struct qsockaddr *addr1, struct qsockaddr *addr2)
{
	if (addr1->sa_family != addr2->sa_family){
		return -1;
	}
	
	if (((struct sockaddr_in *)addr1)->sin_addr.s_addr != ((struct sockaddr_in *)addr2)->sin_addr.s_addr){
		return -1;
	}
	
	if (((struct sockaddr_in *)addr1)->sin_port != ((struct sockaddr_in *)addr2)->sin_port){
		return 1;
	}
	
	return 0;
}

//=============================================================================

int UDP_GetSocketPort (struct qsockaddr *addr)
{
	return sceNetNtohs(((struct sockaddr_in *)addr)->sin_port);
}


int UDP_SetSocketPort (struct qsockaddr *addr, int port)
{
	((struct sockaddr_in *)addr)->sin_port = sceNetHtons(port);
	return 0;
}

//=============================================================================
