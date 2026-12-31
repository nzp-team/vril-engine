#pragma once

#include <stdbool.h>

extern int packetsSent;
extern int packetsReSent;
extern int packetsReceived;
extern int receivedDuplicateCount;
extern int shortPacketCount;
extern int droppedDatagrams;

int
Datagram_WritePacket(qsocket_t * socket, unsigned int flags, unsigned int sequence,
  const byte * data, int length, struct qsockaddr * address);
int
Datagram_ReadPackets(qsocket_t * socket, int reliable_payload, bool * wait_for_peer);
