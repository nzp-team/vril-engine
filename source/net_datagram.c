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


#include "nzportable_def.h"
#include "net_datagram.h"
#include PLATFORM_FILE(net_dgrm.h)

int packetsSent;
int packetsReSent;
int packetsReceived;
int receivedDuplicateCount;
int shortPacketCount;
int droppedDatagrams;

typedef struct {
    unsigned int header;
    unsigned int sequence;
    byte         data[MAX_DATAGRAM];
} datagram_packet_t;

static datagram_packet_t incoming_packet;
static datagram_packet_t outgoing_packet;

int
Datagram_WritePacket(qsocket_t * socket, unsigned int flags, unsigned int sequence, const byte * data, int length,
  struct qsockaddr * address)
{
    int packet_length;

    if (length < 0 || length > MAX_DATAGRAM)
        return -1;

    packet_length = NET_HEADERSIZE + length;

    outgoing_packet.header   = BigLong(packet_length | flags);
    outgoing_packet.sequence = BigLong(sequence);
    if (length)
        memcpy(outgoing_packet.data, data, length);

    return net_landrivers[socket->landriver].Write(socket->socket, (byte *) &outgoing_packet, packet_length, address);
}

static void
Datagram_Acknowledge(qsocket_t * socket, unsigned int sequence, int reliable_payload)
{
    if (sequence != socket->sendSequence - 1 || sequence != socket->ackSequence)
        return;

    socket->ackSequence++;
    socket->sendMessageLength -= reliable_payload;
    if (socket->sendMessageLength > 0) {
        memmove(socket->sendMessage, socket->sendMessage + reliable_payload, socket->sendMessageLength);
        socket->sendNext = true;
    } else {
        socket->sendMessageLength = 0;
        socket->canSend = true;
    }
}

int
Datagram_ReadPackets(qsocket_t * socket, int reliable_payload, bool * wait_for_peer)
{
    net_landriver_t * driver = &net_landrivers[socket->landriver];
    struct qsockaddr address;
    unsigned int header, sequence;
    int length;

    for (;;) {
        length = driver->Read(socket->socket, (byte *) &incoming_packet, NET_DATAGRAMSIZE, &address);
        if (length <= 0)
            return length;

        if ((!wait_for_peer || !*wait_for_peer) && driver->AddrCompare(&address, &socket->addr))
            continue;

        if (length < (int) NET_HEADERSIZE || length > NET_DATAGRAMSIZE) {
            shortPacketCount++;
            continue;
        }

        header = BigLong(incoming_packet.header);
        if ((header & NETFLAG_LENGTH_MASK) != (unsigned int) length) {
            shortPacketCount++;
            continue;
        }
        if (header & NETFLAG_CTL)
            continue;

        sequence = BigLong(incoming_packet.sequence);
        packetsReceived++;
        length -= NET_HEADERSIZE;

        if (wait_for_peer && *wait_for_peer) {
            socket->addr = address;
            Q_strlcpy(socket->address, driver->AddrToString(&address), sizeof(socket->address));
            *wait_for_peer = false;
        }

        if (header & NETFLAG_UNRELIABLE) {
            if (sequence < socket->unreliableReceiveSequence)
                continue;
            droppedDatagrams += sequence - socket->unreliableReceiveSequence;
            socket->unreliableReceiveSequence = sequence + 1;
            SZ_Clear(&net_message);
            SZ_Write(&net_message, incoming_packet.data, length);
            return 2;
        }

        if (header & NETFLAG_ACK) {
            Datagram_Acknowledge(socket, sequence, reliable_payload);
            continue;
        }

        if (!(header & NETFLAG_DATA))
            continue;
        if (sequence != socket->receiveSequence) {
            Datagram_WritePacket(socket, NETFLAG_ACK, sequence, NULL, 0, &address);
            receivedDuplicateCount++;
            continue;
        }
        if (length > NET_MAXMESSAGE - socket->receiveMessageLength)
            return -1;

        Datagram_WritePacket(socket, NETFLAG_ACK, sequence, NULL, 0, &address);
        socket->receiveSequence++;
        if (header & NETFLAG_EOM) {
            SZ_Clear(&net_message);
            SZ_Write(&net_message, socket->receiveMessage, socket->receiveMessageLength);
            SZ_Write(&net_message, incoming_packet.data, length);
            socket->receiveMessageLength = 0;
            return 1;
        }
        memcpy(socket->receiveMessage + socket->receiveMessageLength, incoming_packet.data, length);
        socket->receiveMessageLength += length;
    }
} /* Datagram_ReadPackets */

qboolean
Datagram_CanSendUnreliableMessage(qsocket_t * socket)
{
    return true;
}

#ifndef NET_CUSTOM_DATAGRAM_SEND
static int
Datagram_SendFragment(qsocket_t * socket, qboolean resend)
{
    int length            = MIN(socket->sendMessageLength, MAX_DATAGRAM);
    unsigned int flags    = NETFLAG_DATA;
    unsigned int sequence = resend ? socket->sendSequence - 1 : socket->sendSequence++;

    if (length == socket->sendMessageLength)
        flags |= NETFLAG_EOM;

    socket->sendNext = false;
    if (Datagram_WritePacket(socket, flags, sequence, socket->sendMessage, length, &socket->addr) < 0)
        return -1;

    socket->lastSendTime = net_time;
    if (resend)
        packetsReSent++;
    else
        packetsSent++;
    return 1;
}

int
Datagram_SendMessage(qsocket_t * socket, sizebuf_t * data)
{
    if (data->cursize <= 0 || data->cursize > NET_MAXMESSAGE || !socket->canSend)
        return -1;

    memcpy(socket->sendMessage, data->data, data->cursize);
    socket->sendMessageLength = data->cursize;
    socket->canSend = false;
    return Datagram_SendFragment(socket, false);
}

qboolean
Datagram_CanSendMessage(qsocket_t * socket)
{
    if (socket->sendNext)
        Datagram_SendFragment(socket, false);
    return socket->canSend;
}

int
Datagram_SendUnreliableMessage(qsocket_t * socket, sizebuf_t * data)
{
    if (Datagram_WritePacket(socket, NETFLAG_UNRELIABLE, socket->unreliableSendSequence++, data->data, data->cursize,
      &socket->addr) < 0)
        return -1;

    packetsSent++;
    return 1;
}

int
Datagram_GetMessage(qsocket_t * socket)
{
    bool * wait_for_peer = NULL;
    int result;

    #ifdef NET_DATAGRAM_WAIT_FOR_PEER
    wait_for_peer = &socket->net_wait;
    #endif
    if (!socket->canSend && net_time - socket->lastSendTime > 1.0)
        Datagram_SendFragment(socket, true);
    result = Datagram_ReadPackets(socket, MAX_DATAGRAM, wait_for_peer);
    if (result >= 0 && socket->sendNext)
        Datagram_SendFragment(socket, false);
    return result;
}

#endif /* ifndef NET_CUSTOM_DATAGRAM_SEND */
