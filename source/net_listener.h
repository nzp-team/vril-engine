#pragma once

static inline qboolean
NET_AdoptListener(int * listener, int socket)
{
    if (socket < 0 || *listener >= 0)
        return false;

    *listener = socket;
    return true;
}

static inline void
NET_SetListener(int * listener, qboolean enabled, int (*open_socket)(int), int (*close_socket)(int),
  const char * transport)
{
    int socket;

    if (enabled && *listener < 0) {
        *listener = open_socket(net_hostport);
        if (*listener < 0)
            Con_Printf("%s: cannot listen on port %d\n", transport, net_hostport);
    } else if (!enabled && *listener >= 0) {
        socket    = *listener;
        *listener = -1;
        if (close_socket(socket) < 0)
            Con_Printf("%s: failed to close listener %d\n", transport, socket);
    }
}
