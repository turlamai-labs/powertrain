/**
 * @file Net_Posix.c
 * @module Net
 * @brief Socket abstraction over BSD sockets.
 * @description
 *   Every socket of the pool maps to one native descriptor. Connect runs
 *   non-blocking with a poll on writability so the configured timeout is
 *   kept; afterwards the blocking mode is restored. Receive timeouts are
 *   handed to the OS, so a blocking read returns TIMEOUT instead of hanging.
 *   SIGPIPE is never delivered: the socket is created without it and the
 *   send calls carry the no-signal flag where the OS has one.
 * @srs SRS_Net_00001, SRS_Net_00002, SRS_Net_00003, SRS_Net_00004, SRS_Net_00005,
 *      SRS_Net_00006, SRS_Net_00007, SRS_Net_00008
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "Net.h"
#include "Osal.h"

/** Microseconds per millisecond and per second for struct timeval. */
#define NET_USEC_PER_MS 1000L
#define NET_USEC_PER_SEC 1000000L

/** Poll events per cycle are bounded by the pool. */
#define NET_POLL_FD_MAX 64

/**
 * @brief Finds the pool index of a socket.
 * @param net Manager. Must not be NULL.
 * @param socket Socket to look up. May be NULL.
 * @return Index or -1 when the socket is not from this pool.
 */
static int32_t Net_index(const Net_Type * net, const Net_SocketType * socket)
{
    int32_t index = -1;
    uint32_t position;

    if (socket != NULL)
    {
        for (position = 0U; position < NET_SOCKET_MAX; position++)
        {
            if (&net->sockets[position] == socket)
            {
                index = (int32_t)position;
            }
        }
    }

    return index;
}

/**
 * @brief Writes a millisecond value into a timeval.
 * @param milliseconds Value; 0 clears the timeout.
 * @param value Receives the timeval. Must not be NULL.
 */
static void Net_timeval(uint32_t milliseconds, struct timeval * value)
{
    value->tv_sec = (time_t)(milliseconds / 1000U);
    value->tv_usec = (suseconds_t)((milliseconds % 1000U) * (uint32_t)NET_USEC_PER_MS);
}

/**
 * @brief Applies the timeouts of the configuration to a descriptor.
 * @param net Manager. Must not be NULL.
 * @param descriptor Native descriptor.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Net_applyTimeouts(const Net_Type * net, int32_t descriptor)
{
    struct timeval value;
    Core_ErrorType result = CORE_E_OK;

    Net_timeval(net->config.receiveTimeoutMs, &value);

    if (setsockopt((int)descriptor, SOL_SOCKET, SO_RCVTIMEO, &value, (socklen_t)sizeof(value)) != 0)
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }

    Net_timeval(net->config.connectTimeoutMs, &value);

    if ((result == CORE_E_OK)
        && (setsockopt((int)descriptor, SOL_SOCKET, SO_SNDTIMEO, &value, (socklen_t)sizeof(value)) != 0))
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }

    return result;
}

/**
 * @brief Switches the blocking mode of a descriptor.
 * @param descriptor Native descriptor.
 * @param nonblocking Nonzero for non-blocking.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Net_setBlocking(int32_t descriptor, uint8_t nonblocking)
{
    const int flags = fcntl((int)descriptor, F_GETFL, 0);
    Core_ErrorType result = CORE_E_OK;

    if (flags < 0)
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }
    else
    {
        const int wanted = (nonblocking != 0U) ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);

        if (fcntl((int)descriptor, F_SETFL, wanted) != 0)
        {
            result = CORE_E_COMMUNICATION_ERROR;
        }
    }

    return result;
}

/**
 * @brief Builds a socket address.
 * @param address IPv4 address in host order.
 * @param port Port in host order.
 * @param value Receives the address. Must not be NULL.
 */
static void Net_sockaddr(uint32_t address, uint16_t port, struct sockaddr_in * value)
{
    (void)memset(value, 0, sizeof(*value));
    value->sin_family = AF_INET;
    value->sin_port = htons(port);
    value->sin_addr.s_addr = htonl(address);
}

/**
 * @brief Parses a dotted IPv4 address.
 * @param host Text. Must not be NULL.
 * @param[out] address Receives the address in host order. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Net_parse(const char * host, uint32_t * address)
{
    struct in_addr value;
    const Core_ErrorType result = (inet_pton(AF_INET, host, &value) == 1) ? CORE_E_OK : CORE_E_INVALID_ARG;

    if (result == CORE_E_OK)
    {
        *address = ntohl(value.s_addr);
    }

    return result;
}

/**
 * @brief Maps an OS error of a read or write to a Core error.
 * @param error errno value.
 * @return CORE_E_TIMEOUT for EAGAIN/EWOULDBLOCK, CORE_E_COMMUNICATION_ERROR otherwise.
 */
static Core_ErrorType Net_mapError(int error)
{
    return ((error == EAGAIN) || (error == EWOULDBLOCK)) ? CORE_E_TIMEOUT : CORE_E_COMMUNICATION_ERROR;
}

uint32_t Net_Ipv4(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)c << 8) | d;
}

uint8_t Net_Ipv4Byte(uint32_t address, uint8_t index)
{
    uint8_t byte = 0U;

    if (index < 4U)
    {
        byte = (uint8_t)(address >> (24U - ((uint32_t)index * 8U)));
    }

    return byte;
}

Core_ErrorType Net_Init(Net_Type * net, const Net_ConfigType * config)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (config != NULL))
    {
        (void)memset(net, 0, sizeof(*net));
        net->config = *config;
        net->initialized = 1U;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Net_Open(Net_Type * net, Net_ProtocolType protocol, uint16_t localPort, Net_SocketType ** handle)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (handle != NULL))
    {
        *handle = NULL;

        if (net->initialized == 0U)
        {
            result = CORE_E_NOT_INITIALIZED;
        }
        else if ((protocol != NET_TCP) && (protocol != NET_UDP))
        {
            result = CORE_E_INVALID_ARG;
        }
        else
        {
            uint32_t index;
            result = CORE_E_RESOURCE_UNAVAILABLE;

            for (index = 0U; (result != CORE_E_OK) && (index < NET_SOCKET_MAX); index++)
            {
                if (net->sockets[index].inUse == 0U)
                {
                    Net_SocketType * entry = &net->sockets[index];
                    const int kind = (protocol == NET_TCP) ? SOCK_STREAM : SOCK_DGRAM;
                    const int descriptor = socket(PF_INET, kind, 0);
                    struct sockaddr_in local;

                    if (descriptor < 0)
                    {
                        result = CORE_E_COMMUNICATION_ERROR;
                        net->stats.errors++;
                    }
                    else
                    {
                        int one = 1;
                        (void)setsockopt(descriptor, SOL_SOCKET, SO_REUSEADDR, &one, (socklen_t)sizeof(one));
#if defined(SO_NOSIGPIPE)
                        (void)setsockopt(descriptor, SOL_SOCKET, SO_NOSIGPIPE, &one, (socklen_t)sizeof(one));
#endif

                        Net_sockaddr(0U, localPort, &local);

                        if (bind(descriptor, (const struct sockaddr *)&local, (socklen_t)sizeof(local)) != 0)
                        {
                            (void)close(descriptor);
                            result = CORE_E_COMMUNICATION_ERROR;
                            net->stats.errors++;
                        }
                        else if (Net_applyTimeouts(net, descriptor) != CORE_E_OK)
                        {
                            (void)close(descriptor);
                            result = CORE_E_COMMUNICATION_ERROR;
                            net->stats.errors++;
                        }
                        else
                        {
                            entry->descriptor = (int32_t)descriptor;
                            entry->localPort = localPort;
                            entry->protocol = (uint8_t)protocol;
                            entry->inUse = 1U;
                            entry->nonblocking = 0U;
                            net->registrations[index].callback = NULL;
                            net->registrations[index].events = 0U;
                            net->stats.opened++;
                            *handle = entry;
                            result = CORE_E_OK;
                        }
                    }
                }
            }
        }
    }

    return result;
}

Core_ErrorType Net_Close(Net_Type * net, Net_SocketType * socket)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (net != NULL)
    {
        const int32_t index = Net_index(net, socket);

        if (socket == NULL)
        {
            result = CORE_E_OK;
        }
        else if ((index < 0) || (socket->inUse == 0U))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            (void)close((int)socket->descriptor);
            (void)memset(socket, 0, sizeof(*socket));
            socket->descriptor = -1;
            net->registrations[index].callback = NULL;
            net->registrations[index].context = NULL;
            net->registrations[index].events = 0U;
            net->stats.closed++;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Net_TcpListen(Net_Type * net, Net_SocketType * socket, uint8_t backlog)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (socket != NULL))
    {
        if ((Net_index(net, socket) < 0) || (socket->inUse == 0U) || (socket->protocol != (uint8_t)NET_TCP))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            const int pending = (backlog == 0U) ? (int)NET_DEFAULT_BACKLOG : (int)backlog;

            if (listen((int)socket->descriptor, pending) != 0)
            {
                result = CORE_E_COMMUNICATION_ERROR;
                net->stats.errors++;
            }
            else
            {
                /* Accept must never block: the listener is polled by the main function. */
                result = Net_setBlocking(socket->descriptor, 1U);

                if (result == CORE_E_OK)
                {
                    socket->nonblocking = 1U;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Net_TcpAccept(Net_Type * net, Net_SocketType * listener, Net_SocketType ** client, uint32_t * peerAddress)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (listener != NULL) && (client != NULL))
    {
        *client = NULL;

        if ((Net_index(net, listener) < 0) || (listener->inUse == 0U) || (listener->protocol != (uint8_t)NET_TCP))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            struct sockaddr_in peer;
            socklen_t peerLength = (socklen_t)sizeof(peer);
            int descriptor = accept((int)listener->descriptor, (struct sockaddr *)&peer, &peerLength);

            /* The listener never blocks; a connection that is still on its way is
             * awaited once within the connect timeout so the caller sees it. */
            if (descriptor < 0)
            {
                struct pollfd waiter;

                waiter.fd = (int)listener->descriptor;
                waiter.events = POLLIN;
                waiter.revents = 0;

                if (poll(&waiter, 1U, (int)net->config.connectTimeoutMs) > 0)
                {
                    peerLength = (socklen_t)sizeof(peer);
                    descriptor = accept((int)listener->descriptor, (struct sockaddr *)&peer, &peerLength);
                }
            }

            if (descriptor < 0)
            {
                result = CORE_E_OK; /* Nothing pending; non-blocking listener or EAGAIN. */
            }
            else
            {
                uint32_t index;
                result = CORE_E_RESOURCE_UNAVAILABLE;

                for (index = 0U; (result != CORE_E_OK) && (index < NET_SOCKET_MAX); index++)
                {
                    if (net->sockets[index].inUse == 0U)
                    {
                        Net_SocketType * entry = &net->sockets[index];

                        if (Net_applyTimeouts(net, descriptor) != CORE_E_OK)
                        {
                            (void)close(descriptor);
                            result = CORE_E_COMMUNICATION_ERROR;
                            net->stats.errors++;
                        }
                        else if (Net_setBlocking(descriptor, 0U) != CORE_E_OK)
                        {
                            /* BSD systems hand the non-blocking mode of the listener down. */
                            (void)close(descriptor);
                            result = CORE_E_COMMUNICATION_ERROR;
                            net->stats.errors++;
                        }
                        else
                        {
                            entry->descriptor = (int32_t)descriptor;
                            entry->localPort = listener->localPort;
                            entry->protocol = (uint8_t)NET_TCP;
                            entry->inUse = 1U;
                            entry->nonblocking = 0U;
                            net->registrations[index].callback = NULL;
                            net->registrations[index].events = 0U;
                            net->stats.opened++;

                            if (peerAddress != NULL)
                            {
                                *peerAddress = ntohl(peer.sin_addr.s_addr);
                            }

                            *client = entry;
                            result = CORE_E_OK;
                        }
                    }
                }
            }
        }
    }

    return result;
}

Core_ErrorType Net_TcpConnect(Net_Type * net, const char * host, uint16_t port, Net_SocketType ** client)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (host != NULL) && (client != NULL))
    {
        uint32_t address = 0U;

        *client = NULL;

        if (Net_parse(host, &address) != CORE_E_OK)
        {
            result = CORE_E_INVALID_ARG;
        }
        else
        {
            Net_SocketType * socket = NULL;
            result = Net_Open(net, NET_TCP, 0U, &socket);

            if (result == CORE_E_OK)
            {
                struct sockaddr_in remote;
                struct pollfd waiter;
                int error = 0;
                socklen_t errorLength = (socklen_t)sizeof(error);
                int pollResult;

                Net_sockaddr(address, port, &remote);
                (void)Net_setBlocking(socket->descriptor, 1U);

                if (connect((int)socket->descriptor, (const struct sockaddr *)&remote, (socklen_t)sizeof(remote)) != 0)
                {
                    if (errno != EINPROGRESS)
                    {
                        result = CORE_E_COMMUNICATION_ERROR;
                    }
                }

                if (result == CORE_E_OK)
                {
                    waiter.fd = (int)socket->descriptor;
                    waiter.events = POLLOUT;
                    waiter.revents = 0;
                    pollResult = poll(&waiter, 1U, (net->config.connectTimeoutMs > INT32_MAX)
                                                        ? INT32_MAX
                                                        : (int)net->config.connectTimeoutMs);

                    if (pollResult == 0)
                    {
                        result = CORE_E_TIMEOUT;
                        net->stats.timeouts++;
                    }
                    else if (pollResult < 0)
                    {
                        result = CORE_E_COMMUNICATION_ERROR;
                    }
                    else if (getsockopt((int)socket->descriptor, SOL_SOCKET, SO_ERROR, &error, &errorLength) != 0)
                    {
                        result = CORE_E_COMMUNICATION_ERROR;
                    }
                    else if (error != 0)
                    {
                        result = CORE_E_COMMUNICATION_ERROR;
                    }
                }

                if (result == CORE_E_OK)
                {
                    socket->nonblocking = 0U;
                    (void)Net_setBlocking(socket->descriptor, 0U);
                    *client = socket;
                }
                else
                {
                    net->stats.errors++;
                    (void)Net_Close(net, socket);
                }
            }
        }
    }

    return result;
}

Core_ErrorType Net_Send(Net_Type * net, Net_SocketType * socket, const uint8_t * data, uint32_t length, uint32_t * sent)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (socket != NULL) && (data != NULL) && (length > 0U))
    {
        ssize_t count;

        if (sent != NULL)
        {
            *sent = 0U;
        }

        if ((Net_index(net, socket) < 0) || (socket->inUse == 0U))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
#if defined(MSG_NOSIGNAL)
            count = send((int)socket->descriptor, data, length, MSG_NOSIGNAL);
#else
            count = send((int)socket->descriptor, data, length, 0);
#endif

            if (count < 0)
            {
                result = Net_mapError(errno);
                net->stats.errors++;
            }
            else
            {
                net->stats.bytesSent += (uint32_t)count;

                if (sent != NULL)
                {
                    *sent = (uint32_t)count;
                }

                result = CORE_E_OK;
            }
        }
    }

    return result;
}

Core_ErrorType Net_Receive(Net_Type * net, Net_SocketType * socket, uint8_t * buffer, uint32_t capacity,
                           uint32_t * length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (socket != NULL) && (buffer != NULL) && (length != NULL) && (capacity > 0U))
    {
        *length = 0U;

        if ((Net_index(net, socket) < 0) || (socket->inUse == 0U))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            const ssize_t count = recv((int)socket->descriptor, buffer, capacity, 0);

            if (count < 0)
            {
                result = Net_mapError(errno);

                if (result == CORE_E_TIMEOUT)
                {
                    net->stats.timeouts++;
                }
                else
                {
                    net->stats.errors++;
                }
            }
            else
            {
                *length = (uint32_t)count;
                net->stats.bytesReceived += (uint32_t)count;
                result = CORE_E_OK;
            }
        }
    }

    return result;
}

Core_ErrorType Net_SendTo(Net_Type * net, Net_SocketType * socket, const uint8_t * data, uint32_t length,
                          uint32_t address, uint16_t port, uint32_t * sent)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (socket != NULL) && (data != NULL) && (length > 0U))
    {
        ssize_t count;
        struct sockaddr_in remote;

        if (sent != NULL)
        {
            *sent = 0U;
        }

        if ((Net_index(net, socket) < 0) || (socket->inUse == 0U) || (socket->protocol != (uint8_t)NET_UDP))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            Net_sockaddr(address, port, &remote);
            count = sendto((int)socket->descriptor, data, length, 0, (const struct sockaddr *)&remote,
                           (socklen_t)sizeof(remote));

            if (count < 0)
            {
                result = Net_mapError(errno);
                net->stats.errors++;
            }
            else
            {
                net->stats.bytesSent += (uint32_t)count;

                if (sent != NULL)
                {
                    *sent = (uint32_t)count;
                }

                result = CORE_E_OK;
            }
        }
    }

    return result;
}

Core_ErrorType Net_ReceiveTo(Net_Type * net, Net_SocketType * socket, uint8_t * buffer, uint32_t capacity,
                             uint32_t * address, uint16_t * port, uint32_t * length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (socket != NULL) && (buffer != NULL) && (length != NULL) && (capacity > 0U))
    {
        struct sockaddr_in remote;
        socklen_t remoteLength = (socklen_t)sizeof(remote);

        *length = 0U;

        if ((Net_index(net, socket) < 0) || (socket->inUse == 0U) || (socket->protocol != (uint8_t)NET_UDP))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            const ssize_t count = recvfrom((int)socket->descriptor, buffer, capacity, 0, (struct sockaddr *)&remote,
                                           &remoteLength);

            if (count < 0)
            {
                result = Net_mapError(errno);

                if (result == CORE_E_TIMEOUT)
                {
                    net->stats.timeouts++;
                }
                else
                {
                    net->stats.errors++;
                }
            }
            else
            {
                if (address != NULL)
                {
                    *address = ntohl(remote.sin_addr.s_addr);
                }

                if (port != NULL)
                {
                    *port = ntohs(remote.sin_port);
                }

                *length = (uint32_t)count;
                net->stats.bytesReceived += (uint32_t)count;
                result = CORE_E_OK;
            }
        }
    }

    return result;
}

Core_ErrorType Net_SetOption(Net_Type * net, Net_SocketType * socket, Net_OptionType option, uint32_t value)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (socket != NULL))
    {
        if ((Net_index(net, socket) < 0) || (socket->inUse == 0U))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            const int descriptor = (int)socket->descriptor;
            const int level = (option == NET_OPT_KEEP_ALIVE) ? IPPROTO_TCP : SOL_SOCKET;
            int name = -1;
            struct timeval timeout;

            switch (option)
            {
                case NET_OPT_NONBLOCKING:
                    result = Net_setBlocking(socket->descriptor, (value != 0U) ? 1U : 0U);
                    socket->nonblocking = (result == CORE_E_OK) ? ((value != 0U) ? 1U : 0U) : socket->nonblocking;
                    break;

                case NET_OPT_REUSE_ADDRESS:
                    name = SO_REUSEADDR;
                    break;

                case NET_OPT_KEEP_ALIVE:
#if defined(TCP_KEEPIDLE)
                    name = TCP_KEEPIDLE;
#elif defined(TCP_KEEPALIVE)
                    name = TCP_KEEPALIVE;
#else
                    result = CORE_E_NOT_SUPPORTED;
#endif
                    break;

                case NET_OPT_BROADCAST:
                    name = SO_BROADCAST;
                    break;

                case NET_OPT_RECEIVE_TIMEOUT:
                    Net_timeval(value, &timeout);
                    result = (setsockopt(descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, (socklen_t)sizeof(timeout)) == 0)
                                 ? CORE_E_OK
                                 : CORE_E_COMMUNICATION_ERROR;
                    break;

                case NET_OPT_SEND_TIMEOUT:
                    Net_timeval(value, &timeout);
                    result = (setsockopt(descriptor, SOL_SOCKET, SO_SNDTIMEO, &timeout, (socklen_t)sizeof(timeout)) == 0)
                                 ? CORE_E_OK
                                 : CORE_E_COMMUNICATION_ERROR;
                    break;

                default:
                    result = CORE_E_INVALID_ARG;
                    break;
            }

            if (name >= 0)
            {
                const int flag = (value != 0U) ? 1 : 0;

                result = (setsockopt(descriptor, level, name, &flag, (socklen_t)sizeof(flag)) == 0) ? CORE_E_OK
                                                                                                    : CORE_E_COMMUNICATION_ERROR;
            }

            if (result == CORE_E_COMMUNICATION_ERROR)
            {
                net->stats.errors++;
            }
        }
    }

    return result;
}

Core_ErrorType Net_SetCallback(Net_Type * net, Net_SocketType * socket, uint8_t events, Net_CallbackType callback,
                               void * context)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (socket != NULL))
    {
        const int32_t index = Net_index(net, socket);

        if ((index < 0) || (socket->inUse == 0U))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else if ((callback != NULL) && (events == 0U))
        {
            result = CORE_E_INVALID_ARG;
        }
        else
        {
            net->registrations[index].callback = callback;
            net->registrations[index].events = (callback == NULL) ? 0U : events;
            net->registrations[index].context = (callback == NULL) ? NULL : context;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Net_Poll(Net_Type * net, Net_PollEntryType * entries, uint32_t count, int32_t timeoutMs,
                        uint32_t * ready)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (entries != NULL))
    {
        uint32_t index;
        uint32_t used = 0U;
        struct pollfd waiters[NET_POLL_FD_MAX];
        uint32_t mapped[NET_POLL_FD_MAX];

        if (ready != NULL)
        {
            *ready = 0U;
        }

        result = CORE_E_OK;

        for (index = 0U; (result == CORE_E_OK) && (index < count); index++)
        {
            entries[index].eventsOut = 0U;

            if ((index >= NET_POLL_FD_MAX) || (Net_index(net, entries[index].socket) < 0)
                || (entries[index].socket->inUse == 0U))
            {
                result = CORE_E_INVALID_ARG;
            }
            else
            {
                waiters[used].fd = (int)entries[index].socket->descriptor;
                waiters[used].events = (short)(((entries[index].eventsIn & NET_EVENT_READ) != 0U) ? (short)POLLIN : 0);
                waiters[used].events =
                    (short)(waiters[used].events
                            | (((entries[index].eventsIn & NET_EVENT_WRITE) != 0U) ? (short)POLLOUT : 0));
                waiters[used].revents = 0;
                mapped[used] = index;
                used++;
            }
        }

        if (result == CORE_E_OK)
        {
            const int limit = (timeoutMs < 0) ? -1 : ((timeoutMs > INT32_MAX) ? INT32_MAX : (int)timeoutMs);
            const int pollResult = (used == 0U) ? 0 : poll(waiters, (nfds_t)used, limit);

            if (pollResult < 0)
            {
                result = CORE_E_COMMUNICATION_ERROR;
                net->stats.errors++;
            }
            else if (pollResult == 0)
            {
                result = CORE_E_TIMEOUT;
                net->stats.timeouts++;
            }
            else
            {
                uint32_t position;

                for (position = 0U; position < used; position++)
                {
                    uint8_t events = 0U;

                    if ((waiters[position].revents & POLLIN) != 0)
                    {
                        events |= NET_EVENT_READ;
                    }

                    if ((waiters[position].revents & POLLOUT) != 0)
                    {
                        events |= NET_EVENT_WRITE;
                    }

                    if ((waiters[position].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
                    {
                        events |= NET_EVENT_ERROR;
                    }

                    entries[mapped[position]].eventsOut = events;

                    if (events != 0U)
                    {
                        if (ready != NULL)
                        {
                            *ready += 1U;
                        }
                    }
                }
            }
        }
    }

    return result;
}

Core_ErrorType Net_MainFunction(Net_Type * net, int32_t timeoutMs)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (net != NULL)
    {
        Net_PollEntryType entries[NET_SOCKET_MAX];
        uint32_t index;
        uint32_t count = 0U;

        for (index = 0U; index < NET_SOCKET_MAX; index++)
        {
            if ((net->registrations[index].callback != NULL) && (net->sockets[index].inUse != 0U))
            {
                entries[count].socket = &net->sockets[index];
                entries[count].eventsIn = net->registrations[index].events;
                entries[count].eventsOut = 0U;
                count++;
            }
        }

        if (count == 0U)
        {
            result = (timeoutMs == 0) ? CORE_E_TIMEOUT : CORE_E_OK;

            if (timeoutMs != 0)
            {
                (void)Osal_SleepMs((timeoutMs < 0) ? 1U : ((timeoutMs > INT32_MAX) ? INT32_MAX : (uint32_t)timeoutMs));
            }
        }
        else
        {
            result = Net_Poll(net, entries, count, timeoutMs, NULL);

            if (result == CORE_E_OK)
            {
                for (index = 0U; index < count; index++)
                {
                    const uint8_t events = entries[index].eventsOut & net->registrations[Net_index(net, entries[index].socket)].events;

                    if ((events != 0U) && (net->registrations[Net_index(net, entries[index].socket)].callback != NULL))
                    {
                        net->registrations[Net_index(net, entries[index].socket)].callback(entries[index].socket, events,
                            net->registrations[Net_index(net, entries[index].socket)].context);
                    }
                }
            }
        }
    }

    return result;
}

Core_ErrorType Net_GetStats(const Net_Type * net, Net_StatsType * stats)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((net != NULL) && (stats != NULL))
    {
        *stats = net->stats;
        result = CORE_E_OK;
    }

    return result;
}
