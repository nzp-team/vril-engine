#pragma once

typedef struct {
    int      control_port;
    uint32_t broadcast_address;
    uint32_t local_address;
    char     hostname[NET_NAMELEN];
    qboolean broadcast;
    qboolean reverse_dns;
} udp_platform_config_t;

qboolean
UDP_PlatformStart(udp_platform_config_t * config);
void
UDP_PlatformStop(void);

char *
UDP_LastOpenError(char * fallback);
int
UDP_LastOpenErrno(void);
#ifdef NET_BROADCAST_FALLBACK
char *
UDP_LastBroadcastError(void);
#endif
