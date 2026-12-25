/**
 * @file Bridge_Udp.c
 * @module Bridge
 * @brief Host reference transport of the ECU-internal link over UDP.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: POSIX sockets.
 */

#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "Core_Error.h"
#include "Bridge_Types.h"
#include "Bridge_Udp.h"

/* The stack is compiled with a strict feature set: name the loopback
 * address and the non-blocking flag here instead of relying on the headers
 * of the host to define them. */
#define BRIDGE_UDP_LOOPBACK     (0x7F000001U)
#ifndef MSG_DONTWAIT
#define MSG_DONTWAIT            (0x80)
#endif

Core_ErrorType Bridge_UdpOpen(Bridge_UdpType * udp, unsigned int localPort, unsigned int peerAddress, unsigned int peerPort)
{
    struct sockaddr_in address;
    int result;

    (void)memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(BRIDGE_UDP_LOOPBACK);
    address.sin_port = htons((unsigned short)localPort);
    udp->Socket = socket(AF_INET, SOCK_DGRAM, 0);
    udp->PeerAddress = peerAddress;
    udp->PeerPort = peerPort;
    result = (udp->Socket < 0) ? -1 : bind(udp->Socket, (struct sockaddr *)&address, sizeof(address));
    if (result < 0)
    {
        if (udp->Socket >= 0)
        {
            (void)close(udp->Socket);
        }
        udp->Socket = -1;
        return CORE_E_COMMUNICATION_ERROR;
    }
    return CORE_E_OK;
}

unsigned int Bridge_UdpLocalPort(const Bridge_UdpType * udp)
{
    struct sockaddr_in address;
    socklen_t length = sizeof(address);

    if (getsockname(udp->Socket, (struct sockaddr *)&address, &length) < 0)
    {
        return 0U;
    }
    return (unsigned int)ntohs(address.sin_port);
}

void Bridge_UdpClose(Bridge_UdpType * udp)
{
    if (udp->Socket >= 0)
    {
        (void)close(udp->Socket);
    }
    udp->Socket = -1;
}

Core_ErrorType Bridge_UdpWrite(void * context, const uint8_t * data, uint16_t length)
{
    Bridge_UdpType * udp = (Bridge_UdpType *)context;
    struct sockaddr_in peer;
    ssize_t sent;

    (void)memset(&peer, 0, sizeof(peer));
    peer.sin_family = AF_INET;
    peer.sin_addr.s_addr = htonl(BRIDGE_UDP_LOOPBACK);
    peer.sin_port = htons((unsigned short)udp->PeerPort);
    sent = sendto(udp->Socket, data, (size_t)length, 0, (struct sockaddr *)&peer, sizeof(peer));
    return (sent == (ssize_t)length) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
}

uint16_t Bridge_UdpRead(void * context, uint8_t * buffer, uint16_t capacity)
{
    Bridge_UdpType * udp = (Bridge_UdpType *)context;
    ssize_t received = recv(udp->Socket, buffer, (size_t)capacity, MSG_DONTWAIT);

    return (received > 0) ? (uint16_t)received : 0U;
}
