/**
 * @file Dds_Udp.c
 * @module Dds
 * @brief Host reference transport of the DDS binding over UDP.
 * @description
 *   The participant binds one UDP port on the loopback interface; the
 *   send callback writes one datagram per RTPS packet to the locator it
 *   is given, the receive callback hands one pending datagram back with
 *   the locator of its sender. The callbacks plug into the Dds
 *   configuration. Project transports implement the same two callbacks
 *   over the UDP socket of their TCP/IP stack (lwIP or BSD).
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: POSIX sockets.
 */

#include <arpa/inet.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Dds_Types.h"
#include "Dds_Udp.h"

/* The stack is compiled with a strict feature set: name the loopback
 * address and the non-blocking flag here instead of relying on the headers
 * of the host to define them. */
#define DDS_UDP_LOOPBACK       (0x0100007FU) /* 127.0.0.1 in network byte order */
#ifndef MSG_DONTWAIT
#define MSG_DONTWAIT           (0x80)
#endif

Core_ErrorType Dds_UdpOpen(Dds_UdpType * udp, uint16_t port)
{
    struct sockaddr_in address;
    int result;

    (void)memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = DDS_UDP_LOOPBACK;
    address.sin_port = htons((unsigned short)port);
    udp->Socket = socket(AF_INET, SOCK_DGRAM, 0);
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

void Dds_UdpClose(Dds_UdpType * udp)
{
    if (udp->Socket >= 0)
    {
        (void)close(udp->Socket);
    }
    udp->Socket = -1;
}

Core_ErrorType Dds_UdpSend(void * context, const Dds_LocatorType * locator, const uint8_t * data, uint32_t length)
{
    Dds_UdpType * udp = (Dds_UdpType *)context;
    struct sockaddr_in peer;
    ssize_t sent;

    (void)memset(&peer, 0, sizeof(peer));
    peer.sin_family = AF_INET;
    peer.sin_addr.s_addr = locator->address;
    peer.sin_port = htons((unsigned short)locator->port);
    sent = sendto(udp->Socket, data, (size_t)length, 0, (struct sockaddr *)&peer, sizeof(peer));
    return (sent == (ssize_t)length) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
}

uint32_t Dds_UdpReceive(void * context, Dds_LocatorType * locator, uint8_t * buffer, uint32_t capacity)
{
    Dds_UdpType * udp = (Dds_UdpType *)context;
    struct sockaddr_in peer;
    socklen_t peerLength = sizeof(peer);
    ssize_t received;

    (void)memset(&peer, 0, sizeof(peer));
    received = recvfrom(udp->Socket, buffer, (size_t)capacity, MSG_DONTWAIT, (struct sockaddr *)&peer, &peerLength);
    if (received <= 0)
    {
        return 0UL;
    }
    locator->address = peer.sin_addr.s_addr;
    locator->port = (uint16_t)ntohs(peer.sin_port);
    return (uint32_t)received;
}
