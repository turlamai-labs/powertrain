/**
 * @file Net.h
 * @module Net
 * @brief Socket abstraction and poll based multiplexing.
 * @description
 *   The network layer owns a fixed pool of TCP and UDP sockets and gives
 *   the upper layers the few operations they need: listen, accept, connect,
 *   send, receive and poll. The TCP/IP stack itself is not re-implemented;
 *   the POSIX port uses BSD sockets, a chip port can use lwIP with the
 *   same interface. Big-endian fields of wire protocols are built with
 *   shifts by the upper layers.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef NET_H
#define NET_H

#include "Net_Types.h"

/**
 * @brief Builds an IPv4 address in host order from its four bytes.
 * @param a First byte (most significant).
 * @param b Second byte.
 * @param c Third byte.
 * @param d Fourth byte.
 * @return The address.
 */
uint32_t Net_Ipv4(uint8_t a, uint8_t b, uint8_t c, uint8_t d);

/**
 * @brief Returns a byte of an IPv4 address.
 * @param address Address in host order.
 * @param index 0 for the most significant byte, 3 for the least significant.
 * @return The byte, 0 for an invalid index.
 */
uint8_t Net_Ipv4Byte(uint32_t address, uint8_t index);

/**
 * @brief Initializes the network manager with an empty socket pool.
 * @param net Manager. Must not be NULL.
 * @param config Configuration. Must not be NULL.
 * @return CORE_E_OK: initialized. CORE_E_INVALID_ARG: NULL pointer.
 *         CORE_E_NOT_SUPPORTED: no socket backend for this platform.
 * @pre net points to writable storage.
 * @post all sockets are closed; counters are zero.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x180
 * @srs SRS_Net_00001
 */
Core_ErrorType Net_Init(Net_Type * net, const Net_ConfigType * config);

/**
 * @brief Opens a TCP or UDP socket and binds it to a local port.
 * @param net Manager. Must not be NULL and initialized.
 * @param protocol Transport protocol.
 * @param localPort Local port in host order; 0 lets the OS choose.
 * @param[out] socket Receives the socket. Must not be NULL.
 * @return CORE_E_OK: opened. CORE_E_INVALID_ARG: NULL pointer or unknown protocol.
 *         CORE_E_NOT_INITIALIZED: manager not initialized. CORE_E_RESOURCE_UNAVAILABLE: pool full.
 *         CORE_E_COMMUNICATION_ERROR: the OS refused socket, bind or the default timeouts.
 * @post socket is in use and bound; the pool entry stays valid until Net_Close.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x181
 * @srs SRS_Net_00002
 */
Core_ErrorType Net_Open(Net_Type * net, Net_ProtocolType protocol, uint16_t localPort, Net_SocketType ** socket);

/**
 * @brief Closes a socket and releases its pool entry.
 * @param net Manager. Must not be NULL.
 * @param socket Socket to close; NULL is ignored.
 * @return CORE_E_OK: closed (or nothing to do). CORE_E_INVALID_ARG: manager NULL.
 *         CORE_E_STATE_VIOLATION: socket is not part of the manager's pool.
 * @post socket slot is free; the registration is cleared.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x182
 * @srs SRS_Net_00002
 */
Core_ErrorType Net_Close(Net_Type * net, Net_SocketType * socket);

/**
 * @brief Prepares a TCP socket to accept connections.
 * @param net Manager. Must not be NULL.
 * @param socket TCP socket opened with Net_Open. Must not be NULL.
 * @param backlog Pending connections the OS keeps before accept.
 * @return CORE_E_OK: listening. CORE_E_INVALID_ARG: NULL pointer or not TCP.
 *         CORE_E_COMMUNICATION_ERROR: listen failed.
 * @pre socket bound to a local port.
 * @post connections can be taken with Net_TcpAccept.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x183
 * @srs SRS_Net_00003
 */
Core_ErrorType Net_TcpListen(Net_Type * net, Net_SocketType * socket, uint8_t backlog);

/**
 * @brief Takes the next pending connection of a listening socket.
 * @param net Manager. Must not be NULL.
 * @param listener Listening socket. Must not be NULL.
 * @param[out] client Receives the accepted socket; NULL when nothing is pending. Must not be NULL.
 * @param[out] peerAddress IPv4 address of the peer in host order; may be NULL.
 * @return CORE_E_OK: connection taken or nothing pending. CORE_E_INVALID_ARG: NULL pointer.
 *         CORE_E_RESOURCE_UNAVAILABLE: pool full (the connection stays pending).
 *         CORE_E_COMMUNICATION_ERROR: accept failed.
 * @post a taken client is connected and inherits the default receive timeout.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x184
 * @srs SRS_Net_00003
 */
Core_ErrorType Net_TcpAccept(Net_Type * net, Net_SocketType * listener, Net_SocketType ** client,
                             uint32_t * peerAddress);

/**
 * @brief Connects a TCP socket to a host.
 * @param net Manager. Must not be NULL.
 * @param host IPv4 address in dotted form ("192.168.1.2"). Must not be NULL.
 * @param port Remote port in host order.
 * @param[out] client Receives the connected socket. Must not be NULL.
 * @return CORE_E_OK: connected. CORE_E_INVALID_ARG: NULL pointer or malformed address.
 *         CORE_E_RESOURCE_UNAVAILABLE: pool full. CORE_E_TIMEOUT: no answer within connectTimeoutMs.
 *         CORE_E_COMMUNICATION_ERROR: connection refused or failed.
 * @post client is connected; a later failure is reported by send and receive.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x185
 * @srs SRS_Net_00004
 */
Core_ErrorType Net_TcpConnect(Net_Type * net, const char * host, uint16_t port, Net_SocketType ** client);

/**
 * @brief Sends bytes on a connected socket (TCP or connected UDP).
 * @param net Manager. Must not be NULL.
 * @param socket Socket. Must not be NULL.
 * @param data Bytes. Must not be NULL.
 * @param length Byte count.
 * @param[out] sent Bytes handed to the OS; may be NULL. May be less than length when the socket would block.
 * @return CORE_E_OK: sent bytes reported. CORE_E_INVALID_ARG: NULL pointer or zero length.
 *         CORE_E_STATE_VIOLATION: socket not in use or not connected. CORE_E_COMMUNICATION_ERROR: peer closed or OS error.
 * @reentrant Not reentrant (one socket)
 * @isr Not callable from interrupt context
 * @serviceId 0x186
 * @srs SRS_Net_00005
 */
Core_ErrorType Net_Send(Net_Type * net, Net_SocketType * socket, const uint8_t * data, uint32_t length,
                        uint32_t * sent);

/**
 * @brief Receives bytes from a connected socket.
 * @param net Manager. Must not be NULL.
 * @param socket Socket. Must not be NULL.
 * @param buffer Receives the bytes. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes received; 0 means the peer closed the connection. Must not be NULL.
 * @return CORE_E_OK: data or orderly shutdown. CORE_E_INVALID_ARG: NULL pointer or zero capacity.
 *         CORE_E_STATE_VIOLATION: socket not in use. CORE_E_TIMEOUT: nothing within the receive timeout.
 *         CORE_E_COMMUNICATION_ERROR: OS error.
 * @reentrant Not reentrant (one socket)
 * @isr Not callable from interrupt context
 * @serviceId 0x187
 * @srs SRS_Net_00005
 */
Core_ErrorType Net_Receive(Net_Type * net, Net_SocketType * socket, uint8_t * buffer, uint32_t capacity,
                           uint32_t * length);

/**
 * @brief Sends a datagram to a peer.
 * @param net Manager. Must not be NULL.
 * @param socket UDP socket. Must not be NULL.
 * @param data Bytes. Must not be NULL.
 * @param length Byte count.
 * @param address Peer IPv4 address in host order.
 * @param port Peer port in host order.
 * @param[out] sent Bytes handed to the OS; may be NULL.
 * @return CORE_E_OK: datagram sent. CORE_E_INVALID_ARG: NULL pointer, zero length or not UDP.
 *         CORE_E_COMMUNICATION_ERROR: OS error.
 * @reentrant Not reentrant (one socket)
 * @isr Not callable from interrupt context
 * @serviceId 0x188
 * @srs SRS_Net_00006
 */
Core_ErrorType Net_SendTo(Net_Type * net, Net_SocketType * socket, const uint8_t * data, uint32_t length,
                          uint32_t address, uint16_t port, uint32_t * sent);

/**
 * @brief Receives a datagram and reports its sender.
 * @param net Manager. Must not be NULL.
 * @param socket UDP socket. Must not be NULL.
 * @param buffer Receives the bytes. Must not be NULL.
 * @param capacity Bytes available; a longer datagram is truncated to it.
 * @param[out] address Sender IPv4 address in host order; may be NULL.
 * @param[out] port Sender port in host order; may be NULL.
 * @param[out] length Bytes received. Must not be NULL.
 * @return CORE_E_OK: datagram received. CORE_E_INVALID_ARG: NULL pointer or zero capacity.
 *         CORE_E_TIMEOUT: nothing within the receive timeout. CORE_E_COMMUNICATION_ERROR: OS error.
 * @reentrant Not reentrant (one socket)
 * @isr Not callable from interrupt context
 * @serviceId 0x189
 * @srs SRS_Net_00006
 */
Core_ErrorType Net_ReceiveTo(Net_Type * net, Net_SocketType * socket, uint8_t * buffer, uint32_t capacity,
                             uint32_t * address, uint16_t * port, uint32_t * length);

/**
 * @brief Sets a socket option.
 * @param net Manager. Must not be NULL.
 * @param socket Socket. Must not be NULL.
 * @param option Option.
 * @param value Value of the option (see Net_OptionType).
 * @return CORE_E_OK: set. CORE_E_INVALID_ARG: NULL pointer or unknown option.
 *         CORE_E_STATE_VIOLATION: socket not in use. CORE_E_COMMUNICATION_ERROR: the OS refused the option.
 * @reentrant Not reentrant (one socket)
 * @isr Not callable from interrupt context
 * @serviceId 0x18a
 * @srs SRS_Net_00007
 */
Core_ErrorType Net_SetOption(Net_Type * net, Net_SocketType * socket, Net_OptionType option, uint32_t value);

/**
 * @brief Registers the callback Net_MainFunction calls when the socket becomes ready.
 * @param net Manager. Must not be NULL.
 * @param socket Socket. Must not be NULL.
 * @param events NET_EVENT_* bits the callback wants.
 * @param callback Callback; NULL removes the registration.
 * @param context Handed to the callback.
 * @return CORE_E_OK: registered. CORE_E_INVALID_ARG: NULL pointer or no events with a callback.
 *         CORE_E_STATE_VIOLATION: socket not in use.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x18b
 * @srs SRS_Net_00008
 */
Core_ErrorType Net_SetCallback(Net_Type * net, Net_SocketType * socket, uint8_t events, Net_CallbackType callback,
                               void * context);

/**
 * @brief Waits once for the events of several sockets.
 * @param net Manager. Must not be NULL.
 * @param entries Poll entries; eventsOut is cleared first. Must not be NULL.
 * @param count Number of entries; 0 returns CORE_E_TIMEOUT.
 * @param timeoutMs Wait limit; 0 polls once, a negative value waits without limit.
 * @param[out] ready Number of entries with events; may be NULL.
 * @return CORE_E_OK: at least one entry is ready. CORE_E_INVALID_ARG: NULL pointer or a socket not in use.
 *         CORE_E_TIMEOUT: nothing within timeoutMs. CORE_E_COMMUNICATION_ERROR: poll failed.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x18c
 * @srs SRS_Net_00008
 */
Core_ErrorType Net_Poll(Net_Type * net, Net_PollEntryType * entries, uint32_t count, int32_t timeoutMs,
                        uint32_t * ready);

/**
 * @brief Polls every registered socket once and calls the callbacks of the ready ones.
 * @param net Manager. Must not be NULL.
 * @param timeoutMs Wait limit; 0 polls once, a negative value waits without limit.
 * @return CORE_E_OK: at least one callback ran. CORE_E_INVALID_ARG: NULL pointer.
 *         CORE_E_TIMEOUT: nothing within timeoutMs. CORE_E_COMMUNICATION_ERROR: poll failed.
 * @reentrant Not reentrant (one manager)
 * @isr Not callable from interrupt context
 * @serviceId 0x18d
 * @srs SRS_Net_00008
 */
Core_ErrorType Net_MainFunction(Net_Type * net, int32_t timeoutMs);

/**
 * @brief Returns the counters of the manager.
 * @param net Manager. Must not be NULL.
 * @param stats Receives a copy. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @reentrant Reentrant for distinct stats
 * @isr Not callable from interrupt context
 * @serviceId 0x18e
 * @srs SRS_Net_00001
 */
Core_ErrorType Net_GetStats(const Net_Type * net, Net_StatsType * stats);

#endif /* NET_H */
