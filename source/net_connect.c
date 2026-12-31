/*
 * Copyright (C) 2026 NZ:P Team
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
 */

#include "nzportable_def.h"
#include "net_connect.h"

qsocket_t *
NET_ConnectDrivers(char * host, int numdrivers)
{
    net_driver_t * driver;
    qsocket_t * socket;

    for (net_driverlevel = 0; net_driverlevel < numdrivers; net_driverlevel++) {
        driver = &net_drivers[net_driverlevel];
        if (!driver->initialized)
            continue;

        socket = driver->Connect(host);
        if (socket)
            return socket;
    }
    return NULL;
}

qsocket_t *
NET_ConnectAddress(char * address)
{
    SetNetTime();
    return NET_ConnectDrivers(address, net_numdrivers);
}
