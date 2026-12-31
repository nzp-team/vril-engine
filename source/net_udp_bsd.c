/*
 * Copyright (C) 1996-1997 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 *
 */
// Shared IPv4 datagram driver for platforms with BSD-compatible sockets.
#ifdef NET_USE_WINSOCK
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <sys/fcntl.h>
#include <unistd.h>
#endif
#include <errno.h>

#include "nzportable_def.h"
#include "net_listener.h"
#include "net_udp_platform.h"
#include PLATFORM_FILE(net_udp.h)

#ifndef UDP_FIRST_EPHEMERAL_PORT
#define UDP_FIRST_EPHEMERAL_PORT 0
#endif

extern cvar_t hostname;

static int net_acceptsocket = -1; // socket for fielding new connections
static int net_controlsocket;
static int net_broadcastsocket = -1;
static struct qsockaddr broadcastaddr;

static udp_platform_config_t udp_config;
static int udp_next_port;
static char udp_open_error[64];
static int udp_open_errno;
#ifdef NET_BROADCAST_FALLBACK
static char udp_broadcast_error[64];

char *
UDP_LastBroadcastError(void)
{
    return udp_broadcast_error[0] ? udp_broadcast_error : NULL;
}

#endif


static void
UDP_InitAddress(struct qsockaddr * address)
{
    memset(address, 0, sizeof(*address));
    #ifdef NET_SOCKADDR_HAS_LEN
    address->sa_len = sizeof(*address);
    #endif
    address->sa_family = AF_INET;
}

qboolean
UDP_AdoptListener(int socket)
{
    return NET_AdoptListener(&net_acceptsocket, socket);
}

void
UDP_Listen(qboolean state)
{
    NET_SetListener(&net_acceptsocket, state, UDP_OpenSocket, UDP_CloseSocket, "UDP");
}

// =============================================================================

static int
UDP_SocketError(void)
{
    #ifdef NET_USE_WINSOCK
    return WSAGetLastError();

    #elif defined(NET_SIGNED_SOCKET_ERRNO)
    // libctru's SOC wrappers can leave a negative POSIX error in errno.
    return errno < 0 ? -errno : errno;

    #else
    return errno;

    #endif
}

char *
UDP_LastOpenError(char * fallback)
{
    return udp_open_error[0] ? udp_open_error : fallback;
}

int
UDP_LastOpenErrno(void)
{
    return udp_open_errno;
}

static void
UDP_ReportOpenError(const char * operation, int port, int error)
{
    const char * reason = "";

    udp_open_errno = error;
    #ifdef NET_BROADCAST_FALLBACK
    if (error == ENETDOWN)
        reason = "Wi-Fi network down. ";
    #endif
    snprintf(udp_open_error, sizeof(udp_open_error), "%sUDP %s %d (err %d)", reason, operation, port, error);
    Con_Printf("%s\n", udp_open_error);
}

static int
UDP_BindSocket(int socket, struct sockaddr_in * address, int port)
{
    const int first_ephemeral_port = UDP_FIRST_EPHEMERAL_PORT;
    qboolean fixed_ephemeral       = port == 0 && first_ephemeral_port != 0;
    int attempts = fixed_ephemeral ? 64 : 1;
    int error    = 0;
    int candidate;

    #ifdef NET_USE_WINSOCK
    const int busy = WSAEADDRINUSE;
    #else
    const int busy = EADDRINUSE;
    #endif

    while (attempts--) {
        candidate = port;
        if (fixed_ephemeral) {
            if (udp_next_port < first_ephemeral_port || udp_next_port > 65535)
                udp_next_port = first_ephemeral_port;
            candidate = udp_next_port++;
            if (candidate == net_hostport)
                continue;
        }

        address->sin_port = htons(candidate);
        if (!bind(socket, (struct sockaddr *) address, sizeof(*address)))
            return 0;

        error = UDP_SocketError();
        if (!fixed_ephemeral || error != busy) {
            UDP_ReportOpenError("bind", candidate, error);
            return -1;
        }
    }
    UDP_ReportOpenError("ports busy from", first_ephemeral_port, error);
    return -1;
} /* UDP_BindSocket */

int
UDP_OpenSocket(int port)
{
    struct sockaddr_in address = { 0 };
    int newsocket;

    #ifdef NET_USE_WINSOCK
    u_long mode = 1;
    #else
    int flags;
    #endif

    udp_open_error[0] = 0;
    udp_open_errno    = 0;
    newsocket         = socket(AF_INET, SOCK_DGRAM, 0);
    if (newsocket < 0) {
        UDP_ReportOpenError("socket", port, UDP_SocketError());
        return -1;
    }

    #ifdef NET_USE_WINSOCK
    if (ioctlsocket(newsocket, FIONBIO, &mode) != 0) {
        UDP_ReportOpenError("FIONBIO", port, UDP_SocketError());
        UDP_CloseSocket(newsocket);
        return -1;
    }
    #else
    flags = fcntl(newsocket, F_GETFL, 0);
    if (flags < 0) {
        UDP_ReportOpenError("F_GETFL", port, UDP_SocketError());
        UDP_CloseSocket(newsocket);
        return -1;
    }
    if (fcntl(newsocket, F_SETFL, flags | O_NONBLOCK) != 0) {
        UDP_ReportOpenError("F_SETFL", port, UDP_SocketError());
        UDP_CloseSocket(newsocket);
        return -1;
    }
    #endif /* ifdef NET_USE_WINSOCK */

    #ifdef NET_SOCKADDR_HAS_LEN
    address.sin_len = sizeof(address);
    #endif
    address.sin_family      = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (UDP_BindSocket(newsocket, &address, port) < 0) {
        UDP_CloseSocket(newsocket);
        return -1;
    }
    return newsocket;
} /* UDP_OpenSocket */

int
UDP_CloseSocket(int socket)
{
    #ifdef NET_USE_WINSOCK
    int result = closesocket(socket);
    #else
    int result = close(socket);
    #endif
    if (result < 0)
        Con_Printf("UDP close %d failed, error %d\n", socket, UDP_SocketError());
    if (socket == net_broadcastsocket)
        net_broadcastsocket = -1;
    return result;
}

int
UDP_Init(void)
{
    struct qsockaddr addr;
    char * colon;

    udp_open_error[0] = 0;
    udp_open_errno    = 0;
    if (COM_CheckParm("-noudp"))
        return -1;

    memset(&udp_config, 0, sizeof(udp_config));
    if (!UDP_PlatformStart(&udp_config))
        return -1;

    udp_next_port     = UDP_FIRST_EPHEMERAL_PORT;
    net_controlsocket = UDP_OpenSocket(udp_config.control_port);
    if (net_controlsocket < 0) {
        UDP_PlatformStop();
        return -1;
    }
    if (!strcmp(hostname.string, "UNNAMED"))
        Cvar_Set("hostname", udp_config.hostname);

    UDP_InitAddress(&broadcastaddr);
    ((struct sockaddr_in *) &broadcastaddr)->sin_addr.s_addr =
      udp_config.broadcast_address ? udp_config.broadcast_address : INADDR_BROADCAST;
    ((struct sockaddr_in *) &broadcastaddr)->sin_port = htons(net_hostport);

    UDP_GetSocketAddr(net_controlsocket, &addr);
    Q_strcpy(my_tcpip_address, UDP_AddrToString(&addr));
    colon = Q_strrchr(my_tcpip_address, ':');
    if (colon)
        *colon = 0;

    Con_Printf("UDP Initialized\n");
    tcpipAvailable = true;
    return net_controlsocket;
} /* UDP_Init */

void
UDP_Shutdown(void)
{
    UDP_Listen(false);
    UDP_CloseSocket(net_controlsocket);
    tcpipAvailable = false;
    UDP_PlatformStop();
}

/*
 * ============
 * PartialIPAddress
 *
 * this lets you type only as much of the net address as required, using
 * the local network components to fill in the rest
 * ============
 */
static int
PartialIPAddress(char * in, struct qsockaddr * hostaddr)
{
    char buff[256];
    char * b;
    uint32_t addr;
    int num;
    uint32_t mask;
    int run;
    int port;

    if (strlen(in) >= sizeof(buff) - 1)
        return -1;

    buff[0] = '.';
    b       = buff;
    strcpy(buff + 1, in);
    if (buff[1] == '.')
        b++;

    addr = 0;
    mask = -1;
    while (*b == '.') {
        b++;
        num = 0;
        run = 0;
        while (!( *b < '0' || *b > '9')) {
            num = num * 10 + *b++ - '0';
            if (++run > 3)
                return -1;
        }
        if ((*b < '0' || *b > '9') && *b != '.' && *b != ':' && *b != 0)
            return -1;

        if (num < 0 || num > 255)
            return -1;

        mask <<= 8;
        addr   = (addr << 8) + num;
    }

    if (*b++ == ':')
        port = Q_atoi(b);
    else
        port = net_hostport;

    UDP_InitAddress(hostaddr);
    ((struct sockaddr_in *) hostaddr)->sin_port        = htons((short) port);
    ((struct sockaddr_in *) hostaddr)->sin_addr.s_addr = (udp_config.local_address & htonl(mask)) | htonl(addr);

    return 0;
} /* PartialIPAddress */

// =============================================================================

int
UDP_Connect(int socket, struct qsockaddr * addr)
{
    return 0;
}

// =============================================================================

int
UDP_CheckNewConnections(void)
{
    // Winsock rejects peeks when the datagram does not fit in the buffer.
    char packet[4096];

    if (net_acceptsocket >= 0 && recv(net_acceptsocket, packet, sizeof(packet), MSG_PEEK) > 0)
        return net_acceptsocket;

    return -1;
}

// =============================================================================

int
UDP_Read(int socket, byte * buf, int len, struct qsockaddr * addr)
{
    int addrlen = sizeof(struct qsockaddr);
    int ret;

    ret = recvfrom(socket, (char *) buf, len, 0, (struct sockaddr *) addr, (socklen_t *) &addrlen);
    if (ret == -1)
        return 0;

    return ret;
}

// =============================================================================

int
UDP_MakeSocketBroadcastCapable(int socket)
{
    if (!udp_config.broadcast)
        return -1;

    // Some socket APIs define SO_BROADCAST as a placeholder.
    #if SO_BROADCAST != 0
    int enabled = 1;
    #ifdef NET_USE_WINSOCK
    if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, (const char *) &enabled, sizeof(enabled)) == SOCKET_ERROR)
        return -1;

    #else
    if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, &enabled, sizeof(enabled)) != 0)
        return -1;

    #endif
    #endif /* if SO_BROADCAST != 0 */
    net_broadcastsocket = socket;
    return 0;
}

static int
UDP_SendTo(int socket, byte * buf, int len, struct qsockaddr * addr)
{
    return sendto(socket, (const char *) buf, len, 0, (struct sockaddr *) addr, sizeof(*addr));
}

// =============================================================================

int
UDP_Broadcast(int socket, byte * buf, int len)
{
    struct qsockaddr address = broadcastaddr;
    int result, error;

    #ifdef NET_BROADCAST_FALLBACK
    udp_broadcast_error[0] = 0;
    #endif
    if (!udp_config.broadcast)
        return -1;

    if (socket != net_broadcastsocket && UDP_MakeSocketBroadcastCapable(socket) < 0) {
        Con_Printf("UDP SO_BROADCAST failed (err %d)\n", UDP_SocketError());
        return -1;
    }

    UDP_SetSocketPort(&address, net_hostport);
    result = UDP_SendTo(socket, buf, len, &address);
    #ifdef NET_BROADCAST_FALLBACK
    if (result < 0 && ((struct sockaddr_in *) &address)->sin_addr.s_addr != INADDR_BROADCAST) {
        error = UDP_SocketError();
        Con_Printf("UDP broadcast to %s failed (err %d)\n", UDP_AddrToString(&address), error);
        ((struct sockaddr_in *) &address)->sin_addr.s_addr = INADDR_BROADCAST;
        result = UDP_SendTo(socket, buf, len, &address);
    }
    #endif
    if (result < 0) {
        error = UDP_SocketError();
        Con_Printf("UDP broadcast to %s failed (err %d)\n", UDP_AddrToString(&address), error);
        #ifdef NET_BROADCAST_FALLBACK
        snprintf(udp_broadcast_error, sizeof(udp_broadcast_error), "LAN broadcast failed (err %d)", error);
        #endif
    }
    return result;
} /* UDP_Broadcast */

// =============================================================================

int
UDP_Write(int socket, byte * buf, int len, struct qsockaddr * addr)
{
    int result = UDP_SendTo(socket, buf, len, addr);

    return result < 0 ? 0 : result;
}

// =============================================================================

char *
UDP_AddrToString(struct qsockaddr * addr)
{
    static char buffer[22];
    int haddr;

    haddr = ntohl(((struct sockaddr_in *) addr)->sin_addr.s_addr);
    sprintf(buffer, "%d.%d.%d.%d:%d", (haddr >> 24) & 0xff, (haddr >> 16) & 0xff, (haddr >> 8) & 0xff, haddr & 0xff,
      ntohs(((struct sockaddr_in *) addr)->sin_port));
    return buffer;
}

// =============================================================================

int
UDP_StringToAddr(char * string, struct qsockaddr * addr)
{
    unsigned ha1, ha2, ha3, ha4, hp;
    char extra;
    uint32_t ipaddr;

    if (sscanf(string, "%u.%u.%u.%u:%u%c", &ha1, &ha2, &ha3, &ha4, &hp, &extra) != 5 ||
      ha1 > 255 || ha2 > 255 || ha3 > 255 || ha4 > 255 || hp > 65535)
        return -1;

    ipaddr = (ha1 << 24) | (ha2 << 16) | (ha3 << 8) | ha4;

    UDP_InitAddress(addr);
    ((struct sockaddr_in *) addr)->sin_addr.s_addr = htonl(ipaddr);
    ((struct sockaddr_in *) addr)->sin_port        = htons(hp);
    return 0;
}

// =============================================================================

int
UDP_GetSocketAddr(int socket, struct qsockaddr * addr)
{
    int addrlen = sizeof(struct qsockaddr);
    unsigned int a;

    memset(addr, 0, sizeof(*addr));
    getsockname(socket, (struct sockaddr *) addr, (socklen_t *) &addrlen);
    a = ((struct sockaddr_in *) addr)->sin_addr.s_addr;
    if (a == 0 || a == inet_addr("127.0.0.1"))
        ((struct sockaddr_in *) addr)->sin_addr.s_addr = udp_config.local_address;

    return 0;
}

// =============================================================================

int
UDP_GetNameFromAddr(struct qsockaddr * addr, char * name)
{
    if (udp_config.reverse_dns) {
        struct hostent * hostentry = gethostbyaddr(
            (char *) &((struct sockaddr_in *) addr)->sin_addr, sizeof(struct in_addr), AF_INET);
        if (hostentry) {
            Q_strlcpy(name, hostentry->h_name, NET_NAMELEN);
            return 0;
        }
    }
    Q_strcpy(name, UDP_AddrToString(addr));
    return 0;
}

// =============================================================================

int
UDP_GetAddrFromName(char * name, struct qsockaddr * addr)
{
    struct hostent * hostentry;

    if (name[0] >= '0' && name[0] <= '9')
        return PartialIPAddress(name, addr);

    hostentry = gethostbyname(name);
    if (!hostentry)
        return -1;

    UDP_InitAddress(addr);
    ((struct sockaddr_in *) addr)->sin_port        = htons(net_hostport);
    ((struct sockaddr_in *) addr)->sin_addr.s_addr = *(int *) hostentry->h_addr_list[0];

    return 0;
}

// =============================================================================

int
UDP_AddrCompare(struct qsockaddr * addr1, struct qsockaddr * addr2)
{
    if (addr1->sa_family != addr2->sa_family)
        return -1;

    if (((struct sockaddr_in *) addr1)->sin_addr.s_addr != ((struct sockaddr_in *) addr2)->sin_addr.s_addr)
        return -1;

    if (((struct sockaddr_in *) addr1)->sin_port != ((struct sockaddr_in *) addr2)->sin_port)
        return 1;

    return 0;
}

// =============================================================================

int
UDP_GetSocketPort(struct qsockaddr * addr)
{
    return ntohs(((struct sockaddr_in *) addr)->sin_port);
}

int
UDP_SetSocketPort(struct qsockaddr * addr, int port)
{
    ((struct sockaddr_in *) addr)->sin_port = htons(port);
    return 0;
}

// =============================================================================
