/**
 * @file Dds_Udp.h
 * @module Dds
 * @brief Host reference transport of the DDS binding over UDP.
 * @description
 *   One UDP socket per participant on the loopback interface; the two
 *   callbacks plug into the Dds configuration (send and receive). The
 *   address of a locator is in network byte order.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: POSIX sockets.
 */
#ifndef DDS_UDP_H
#define DDS_UDP_H

#include "Core_Error.h"
#include "Dds_Types.h"

/** One UDP socket of a participant. */
typedef struct
{
    int Socket; /* File descriptor, -1 when closed. */
} Dds_UdpType;

/**
 * @brief Binds a UDP socket on the loopback interface.
 * @param[out] udp Socket owned by the caller. Must not be NULL.
 * @param[in] port Port to bind, 0 picks a free port.
 * @return CORE_E_OK when the socket is bound, CORE_E_COMMUNICATION_ERROR otherwise.
 */
Core_ErrorType Dds_UdpOpen(Dds_UdpType * udp, uint16_t port);

/**
 * @brief Closes the socket.
 * @param[in,out] udp Socket to close. Must not be NULL.
 * @return void
 */
void Dds_UdpClose(Dds_UdpType * udp);

/**
 * @brief Sends one datagram to a locator (the send callback of the configuration).
 * @param[in] context The Dds_UdpType of the participant.
 * @param[in] locator Destination. Must not be NULL.
 * @param[in] data Bytes of the datagram. Must not be NULL.
 * @param[in] length Number of bytes.
 * @return CORE_E_OK when the datagram was sent, CORE_E_COMMUNICATION_ERROR otherwise.
 */
Core_ErrorType Dds_UdpSend(void * context, const Dds_LocatorType * locator, const uint8_t * data, uint32_t length);

/**
 * @brief Reads one pending datagram (the receive callback of the configuration).
 * @param[in] context The Dds_UdpType of the participant.
 * @param[out] locator Sender of the datagram. Must not be NULL.
 * @param[out] buffer Where the bytes go. Must not be NULL.
 * @param[in] capacity Size of buffer in bytes.
 * @return Number of bytes read, zero when nothing is pending.
 */
uint32_t Dds_UdpReceive(void * context, Dds_LocatorType * locator, uint8_t * buffer, uint32_t capacity);

#endif /* DDS_UDP_H */
