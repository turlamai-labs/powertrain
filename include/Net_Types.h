/**
 * @file Net_Types.h
 * @module Net
 * @brief Types of the socket abstraction.
 * @description
 *   The stack talks to the network through sockets it owns; the
 *   descriptors live in a fixed pool so that no dynamic memory is needed.
 *   The IPv4 address is a 32-bit host-order value built from the bytes with
 *   Net_Ipv4(); the port is host order as well.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef NET_TYPES_H
#define NET_TYPES_H

#include <stdint.h>

#include "Core_Error.h"
#include "Net_Cfg.h"

#if defined(POWERTRAIN_OSAL_POSIX)
#define NET_HAVE_SOCKETS 1
#endif

/** Transport protocol of a socket. */
typedef enum
{
    NET_TCP = 0, /* Stream, connection oriented. */
    NET_UDP = 1  /* Datagram, connectionless. */
} Net_ProtocolType;

/** Socket option. */
typedef enum
{
    NET_OPT_NONBLOCKING = 0, /* Non-blocking I/O; value 0 off, 1 on. */
    NET_OPT_REUSE_ADDRESS = 1, /* Bind again while an old connection lingers; value 0 off, 1 on. */
    NET_OPT_RECEIVE_TIMEOUT = 2, /* Receive timeout in milliseconds; value 0 for none. */
    NET_OPT_SEND_TIMEOUT = 3, /* Send and connect timeout in milliseconds; value 0 for none. */
    NET_OPT_KEEP_ALIVE = 4, /* TCP keep-alive probes; value 0 off, 1 on. */
    NET_OPT_BROADCAST = 5 /* UDP broadcast; value 0 off, 1 on. */
} Net_OptionType;

/** Poll events, bit per event. */
#define NET_EVENT_READ 0x01U
#define NET_EVENT_WRITE 0x02U
#define NET_EVENT_ERROR 0x04U

/** Socket: one entry of the pool of the network manager. */
typedef struct
{
    int32_t descriptor; /* Native descriptor, -1 when closed. */
    uint16_t localPort; /* Port bound in local order; 0 when any. */
    uint8_t protocol; /* One of Net_ProtocolType. */
    uint8_t inUse; /* Nonzero while the slot is allocated. */
    uint8_t nonblocking; /* Nonzero while the socket is in non-blocking mode. */
    uint8_t reserved; /* Alignment; zero. */
} Net_SocketType;

/** Configuration of the network manager. */
typedef struct
{
    uint32_t connectTimeoutMs; /* Upper bound of a connect attempt in milliseconds. */
    uint32_t receiveTimeoutMs; /* Default receive timeout in milliseconds; 0 for none. */
} Net_ConfigType;

/**
 * @brief Reports the events of a socket after a poll cycle.
 * @param socket Socket that became ready. Never NULL.
 * @param events NET_EVENT_* bits observed in the cycle.
 * @param context Context given in Net_SetCallback.
 */
typedef void (*Net_CallbackType)(Net_SocketType * socket, uint8_t events, void * context);

/** Callback registration of a socket. */
typedef struct
{
    Net_CallbackType callback; /* May be NULL: the socket is not polled by Net_MainFunction. */
    void * context; /* Handed to the callback. */
    uint8_t events; /* Events the callback is interested in. */
} Net_RegistrationType;

/** Poll entry: one socket and the events to wait for. */
typedef struct
{
    Net_SocketType * socket; /* Must be in use. */
    uint8_t eventsIn; /* NET_EVENT_* bits to wait for. */
    uint8_t eventsOut; /* NET_EVENT_* bits observed. */
} Net_PollEntryType;

/** Statistics of the network manager. */
typedef struct
{
    uint32_t opened; /* Sockets opened since init. */
    uint32_t closed; /* Sockets closed since init. */
    uint32_t bytesSent; /* Bytes handed to the OS. */
    uint32_t bytesReceived; /* Bytes read from the OS. */
    uint32_t timeouts; /* Polls or receives that timed out. */
    uint32_t errors; /* OS errors on send or receive. */
} Net_StatsType;

/** Network manager: socket pool, registrations and counters. */
typedef struct
{
    Net_SocketType sockets[NET_SOCKET_MAX]; /* Fixed pool; no dynamic memory. */
    Net_RegistrationType registrations[NET_SOCKET_MAX]; /* One per slot. */
    Net_ConfigType config; /* Copy of the configuration. */
    Net_StatsType stats; /* Counters. */
    uint8_t initialized; /* Nonzero after a successful init. */
} Net_Type;

#endif /* NET_TYPES_H */
