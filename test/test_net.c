/**
 * @file test_net.c
 * @module Test
 * @brief Unit tests of the socket abstraction on the loopback interface.
 * @description
 *   The tests talk to themselves through 127.0.0.1: a listening socket,
 *   a client that connects to it, and two UDP sockets. Ports are chosen
 *   from the process identifier so parallel runs do not collide.
 * @srs SRS_Net_00001, SRS_Net_00002, SRS_Net_00003, SRS_Net_00004, SRS_Net_00005,
 *      SRS_Net_00006, SRS_Net_00007, SRS_Net_00008
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>
#include <unistd.h>

#include "Net.h"
#include "Osal.h"
#include "harness.h"
#include "tests.h"

/** Loopback address in host order. */
#define NET_TEST_LOOPBACK 0x7F000001UL

/** Payload of the tests. */
static const uint8_t netPayload[5] = { 'h', 'e', 'l', 'l', 'o' };

/** Port base of the tests: 40000 plus the process identifier modulo 10000. */
static uint16_t netPortBase(void)
{
    return (uint16_t)(40000U + ((uint32_t)getpid() % 10000U));
}

/** Context of the callback test. */
typedef struct
{
    Net_Type * net; /* Manager that owns the listening socket. */
    Net_SocketType * accepted; /* Connection taken inside the callback. */
    uint32_t calls; /* Callback invocations. */
    uint8_t lastEvents; /* Events of the last invocation. */
} Net_TestContext;

/**
 * @brief Accepts the pending connection of a listening socket.
 * @param socket Listening socket.
 * @param events Events observed.
 * @param context Net_TestContext.
 */
static void netAccept(Net_SocketType * socket, uint8_t events, void * context)
{
    Net_TestContext * test = context;
    test->calls++;
    test->lastEvents = events;
    (void)Net_TcpAccept(test->net, socket, &test->accepted, NULL);
}

/**
 * @brief Builds the configuration of the tests.
 * @param config Receives the configuration.
 */
static void netBuildConfig(Net_ConfigType * config)
{
    (void)memset(config, 0, sizeof(*config));
    config->connectTimeoutMs = 500U;
    config->receiveTimeoutMs = 2000U;
}

static void net_init_body(void)
{
    Net_Type net;
    Net_Type *nullNet = NULL;
    Net_ConfigType config;
    Net_SocketType *socket = NULL;
    Net_SocketType *second = NULL;
    Net_StatsType stats;
    uint32_t index;

    netBuildConfig(&config);
    TEST_ASSERT(Net_Ipv4(127U, 0U, 0U, 1U) == NET_TEST_LOOPBACK);
    TEST_ASSERT(Net_Ipv4Byte(NET_TEST_LOOPBACK, 0U) == 127U);
    TEST_ASSERT(Net_Ipv4Byte(NET_TEST_LOOPBACK, 3U) == 1U);
    TEST_ASSERT(Net_Ipv4Byte(NET_TEST_LOOPBACK, 4U) == 0U);

    TEST_ASSERT(Net_Init(NULL, &config) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Init(&net, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Init(&net, &config) == CORE_E_OK);
    TEST_ASSERT(Net_GetStats(&net, &stats) == CORE_E_OK);
    TEST_ASSERT((stats.opened == 0U) && (stats.closed == 0U) && (stats.bytesSent == 0U) && (stats.bytesReceived == 0U));
    TEST_ASSERT(Net_GetStats(NULL, &stats) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_GetStats(&net, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Close(&net, NULL) == CORE_E_OK);
    TEST_ASSERT(Net_Close(NULL, socket) == CORE_E_INVALID_ARG);

    /* Before init nothing opens; unknown protocols and NULL outputs are refused. */
    TEST_ASSERT(Net_Init(nullNet, &config) == CORE_E_INVALID_ARG);
    {
        Net_Type fresh;
        (void)memset(&fresh, 0, sizeof(fresh));
        TEST_ASSERT(Net_Open(&fresh, NET_TCP, 0U, &socket) == CORE_E_NOT_INITIALIZED);
    }
    TEST_ASSERT(Net_Open(&net, (Net_ProtocolType)7, 0U, &socket) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Open(&net, NET_TCP, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Open(NULL, NET_TCP, 0U, &socket) == CORE_E_INVALID_ARG);

    /* The pool is exhausted after NET_SOCKET_MAX sockets and recovers after a close. */
    TEST_ASSERT(Net_Open(&net, NET_TCP, 0U, &socket) == CORE_E_OK);
    TEST_ASSERT((socket != NULL) && (socket->inUse != 0U) && (socket->protocol == (uint8_t)NET_TCP));

    for (index = 1U; index < NET_SOCKET_MAX; index++)
    {
        TEST_ASSERT(Net_Open(&net, NET_UDP, 0U, &second) == CORE_E_OK);
    }

    TEST_ASSERT(Net_Open(&net, NET_TCP, 0U, &second) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Net_Close(&net, socket) == CORE_E_OK);
    TEST_ASSERT(socket->inUse == 0U);
    TEST_ASSERT(Net_Close(&net, socket) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Net_Open(&net, NET_TCP, 0U, &socket) == CORE_E_OK);

    /* A socket that is not from the pool is refused. */
    {
        Net_Type other;
        Net_SocketType *foreign = NULL;
        (void)Net_Init(&other, &config);
        TEST_ASSERT(Net_Open(&other, NET_TCP, 0U, &foreign) == CORE_E_OK);
        TEST_ASSERT(Net_Close(&net, foreign) == CORE_E_STATE_VIOLATION);
        TEST_ASSERT(Net_SetCallback(&net, foreign, NET_EVENT_READ, netAccept, NULL) == CORE_E_STATE_VIOLATION);
        TEST_ASSERT(Net_SetOption(&net, foreign, NET_OPT_NONBLOCKING, 1U) == CORE_E_STATE_VIOLATION);
        TEST_ASSERT(Net_Send(&net, foreign, netPayload, 5U, NULL) == CORE_E_STATE_VIOLATION);
        TEST_ASSERT(Net_Close(&other, foreign) == CORE_E_OK);
    }

    TEST_ASSERT(Net_Close(&net, socket) == CORE_E_OK);
    TEST_ASSERT(Net_GetStats(&net, &stats) == CORE_E_OK);
    TEST_ASSERT((stats.opened == (NET_SOCKET_MAX + 1U)) && (stats.closed == 2U));
}

static void net_tcp_body(void)
{
    Net_Type net;
    Net_ConfigType config;
    Net_SocketType *listener = NULL;
    Net_SocketType *server = NULL;
    Net_SocketType *client = NULL;
    Net_SocketType *scratch = NULL;
    uint32_t peer = 0U;
    uint32_t length = 0U;
    uint32_t sent = 0U;
    uint8_t buffer[16];
    const uint16_t port = netPortBase();
    Net_StatsType stats;

    netBuildConfig(&config);
    TEST_ASSERT(Net_Init(&net, &config) == CORE_E_OK);

    /* Listen on the loopback port and connect to it. */
    TEST_ASSERT(Net_Open(&net, NET_TCP, port, &listener) == CORE_E_OK);
    TEST_ASSERT(Net_TcpListen(&net, listener, 2U) == CORE_E_OK);
    TEST_ASSERT(Net_TcpListen(NULL, listener, 2U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_TcpAccept(&net, listener, &server, &peer) == CORE_E_OK);
    TEST_ASSERT(server == NULL);
    TEST_ASSERT(Net_TcpConnect(&net, "127.0.0.1", port, &client) == CORE_E_OK);
    TEST_ASSERT(client != NULL);
    TEST_ASSERT(Net_TcpAccept(&net, listener, &server, &peer) == CORE_E_OK);
    TEST_ASSERT((server != NULL) && (peer == NET_TEST_LOOPBACK));
    /* Server and client exchange a message in both directions. */
    TEST_ASSERT(Net_Send(&net, client, netPayload, 5U, &sent) == CORE_E_OK);
    TEST_ASSERT(sent == 5U);
    TEST_ASSERT(Net_Receive(&net, server, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT((length == 5U) && (memcmp(buffer, netPayload, 5U) == 0));
    buffer[0] = 'y';
    TEST_ASSERT(Net_Send(&net, server, buffer, 1U, NULL) == CORE_E_OK);
    TEST_ASSERT(Net_Receive(&net, client, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT((length == 1U) && (buffer[0] == 'y'));

    /* Argument checks. */
    TEST_ASSERT(Net_Send(&net, client, NULL, 5U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Send(&net, client, netPayload, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Receive(&net, client, NULL, sizeof(buffer), &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Receive(&net, client, buffer, 0U, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Receive(&net, client, buffer, sizeof(buffer), NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_TcpConnect(&net, "localhost", port, &scratch) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_TcpConnect(&net, "999.0.0.1", port, &scratch) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_TcpConnect(&net, NULL, port, &scratch) == CORE_E_INVALID_ARG);

    /* A closed port refuses the connection. */
    TEST_ASSERT(Net_TcpConnect(&net, "127.0.0.1", (uint16_t)(port + 7U), &scratch) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(scratch == NULL);

    /* Nothing to read: a timeout is reported instead of hanging. */
    TEST_ASSERT(Net_SetOption(&net, client, NET_OPT_RECEIVE_TIMEOUT, 20U) == CORE_E_OK);
    TEST_ASSERT(Net_Receive(&net, client, buffer, sizeof(buffer), &length) == CORE_E_TIMEOUT);
    TEST_ASSERT(length == 0U);

    /* The peer closing the connection reads as zero bytes. */
    TEST_ASSERT(Net_Close(&net, server) == CORE_E_OK);
    TEST_ASSERT(Net_Receive(&net, client, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 0U);

    /* After the peer is gone a send fails. */
    TEST_ASSERT(Net_Send(&net, client, netPayload, 5U, NULL) != CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Close(&net, client) == CORE_E_OK);
    TEST_ASSERT(Net_Close(&net, listener) == CORE_E_OK);
    TEST_ASSERT(Net_GetStats(&net, &stats) == CORE_E_OK);
    TEST_ASSERT((stats.bytesSent >= 6U) && (stats.bytesReceived >= 6U) && (stats.timeouts >= 1U));
}

static void net_udp_body(void)
{
    Net_Type net;
    Net_ConfigType config;
    Net_SocketType *first = NULL;
    Net_SocketType *second = NULL;
    Net_SocketType *tcp = NULL;
    uint32_t address = 0U;
    uint16_t port = 0U;
    uint32_t length = 0U;
    uint8_t buffer[16];
    const uint16_t portA = netPortBase();
    const uint16_t portB = (uint16_t)(portA + 1U);

    netBuildConfig(&config);
    TEST_ASSERT(Net_Init(&net, &config) == CORE_E_OK);
    TEST_ASSERT(Net_Open(&net, NET_UDP, portA, &first) == CORE_E_OK);
    TEST_ASSERT(Net_Open(&net, NET_UDP, portB, &second) == CORE_E_OK);
    TEST_ASSERT(Net_Open(&net, NET_TCP, 0U, &tcp) == CORE_E_OK);

    /* Datagram from A to B and back; the sender is reported. */
    TEST_ASSERT(Net_SendTo(&net, first, netPayload, 5U, NET_TEST_LOOPBACK, portB, NULL) == CORE_E_OK);
    TEST_ASSERT(Net_ReceiveTo(&net, second, buffer, sizeof(buffer), &address, &port, &length) == CORE_E_OK);
    TEST_ASSERT((length == 5U) && (memcmp(buffer, netPayload, 5U) == 0));
    TEST_ASSERT((address == NET_TEST_LOOPBACK) && (port > 0U));
    TEST_ASSERT(Net_SendTo(&net, second, netPayload, 2U, NET_TEST_LOOPBACK, port, NULL) == CORE_E_OK);
    TEST_ASSERT(Net_ReceiveTo(&net, first, buffer, sizeof(buffer), NULL, NULL, &length) == CORE_E_OK);
    TEST_ASSERT(length == 2U);

    /* Argument checks and the protocol checks. */
    TEST_ASSERT(Net_SendTo(&net, first, NULL, 5U, NET_TEST_LOOPBACK, portB, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_SendTo(&net, first, netPayload, 0U, NET_TEST_LOOPBACK, portB, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_SendTo(&net, tcp, netPayload, 5U, NET_TEST_LOOPBACK, portB, NULL) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Net_ReceiveTo(&net, tcp, buffer, sizeof(buffer), &address, &port, &length) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Net_ReceiveTo(&net, second, buffer, 0U, &address, &port, &length) == CORE_E_INVALID_ARG);

    /* Nothing pending: a timeout. */
    TEST_ASSERT(Net_SetOption(&net, second, NET_OPT_RECEIVE_TIMEOUT, 20U) == CORE_E_OK);
    TEST_ASSERT(Net_ReceiveTo(&net, second, buffer, sizeof(buffer), &address, &port, &length) == CORE_E_TIMEOUT);
    TEST_ASSERT(Net_Close(&net, first) == CORE_E_OK);
    TEST_ASSERT(Net_Close(&net, second) == CORE_E_OK);
    TEST_ASSERT(Net_Close(&net, tcp) == CORE_E_OK);
}

static void net_poll_body(void)
{
    Net_Type net;
    Net_ConfigType config;
    Net_SocketType *listener = NULL;
    Net_SocketType *client = NULL;
    Net_PollEntryType entries[2];
    uint32_t ready = 0U;
    const uint16_t port = netPortBase();
    Net_TestContext context;

    (void)memset(&context, 0, sizeof(context));
    context.net = &net;

    netBuildConfig(&config);
    TEST_ASSERT(Net_Init(&net, &config) == CORE_E_OK);
    TEST_ASSERT(Net_Open(&net, NET_TCP, port, &listener) == CORE_E_OK);
    TEST_ASSERT(Net_TcpListen(&net, listener, 2U) == CORE_E_OK);
    TEST_ASSERT(Net_Open(&net, NET_UDP, (uint16_t)(port + 2U), &client) == CORE_E_OK);

    /* Nothing readable: a poll with zero timeout reports a timeout. */
    entries[0].socket = listener;
    entries[0].eventsIn = NET_EVENT_READ;
    entries[0].eventsOut = 0xFFU;
    TEST_ASSERT(Net_Poll(&net, entries, 1U, 0, &ready) == CORE_E_TIMEOUT);
    TEST_ASSERT((ready == 0U) && (entries[0].eventsOut == 0U));
    TEST_ASSERT(Net_Poll(&net, entries, 0U, 0, &ready) == CORE_E_TIMEOUT);
    TEST_ASSERT(Net_Poll(NULL, entries, 1U, 0, &ready) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_Poll(&net, NULL, 1U, 0, &ready) == CORE_E_INVALID_ARG);
    entries[1].socket = NULL;
    TEST_ASSERT(Net_Poll(&net, entries, 2U, 0, &ready) == CORE_E_INVALID_ARG);

    /* A connection makes the listener readable; the writable UDP socket reports WRITE. */
    entries[1].socket = client;
    entries[1].eventsIn = NET_EVENT_WRITE;
    TEST_ASSERT(Net_Poll(&net, entries, 2U, 0, &ready) == CORE_E_OK);
    TEST_ASSERT((ready == 1U) && (entries[0].eventsOut == 0U) && (entries[1].eventsOut == NET_EVENT_WRITE));
    {
        Net_SocketType *pending = NULL;
        TEST_ASSERT(Net_TcpConnect(&net, "127.0.0.1", port, &pending) == CORE_E_OK);
        /* The UDP socket is always writable, so poll the listener alone until the
         * connection lands. */
        {
            Net_PollEntryType listenerOnly[1];
            uint32_t guard = 0U;

            ready = 0U;

            listenerOnly[0].socket = listener;
            listenerOnly[0].eventsIn = NET_EVENT_READ;
            listenerOnly[0].eventsOut = 0U;

            while ((ready == 0U) && (guard < 20U))
            {
                TEST_ASSERT(Net_Poll(&net, listenerOnly, 1U, 100, &ready) == CORE_E_OK);
                guard++;
            }

            TEST_ASSERT((ready == 1U) && ((listenerOnly[0].eventsOut & NET_EVENT_READ) != 0U));
        }
        TEST_ASSERT(Net_Close(&net, pending) == CORE_E_OK);
    }

    /* Registration and the main function: the callback takes the connection. */
    TEST_ASSERT(Net_SetCallback(&net, listener, NET_EVENT_READ, netAccept, &context) == CORE_E_OK);
    TEST_ASSERT(Net_SetCallback(&net, listener, 0U, netAccept, &context) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_MainFunction(&net, 0) == CORE_E_OK);
    TEST_ASSERT((context.calls == 1U) && (context.accepted != NULL));
    TEST_ASSERT(Net_Close(&net, context.accepted) == CORE_E_OK);
    TEST_ASSERT(Net_MainFunction(&net, 0) == CORE_E_TIMEOUT);
    TEST_ASSERT(Net_MainFunction(NULL, 0) == CORE_E_INVALID_ARG);

    /* Without registration the main function only waits. */
    TEST_ASSERT(Net_SetCallback(&net, listener, 0U, NULL, NULL) == CORE_E_OK);
    TEST_ASSERT(Net_MainFunction(&net, 0) == CORE_E_TIMEOUT);

    /* Options: blocking mode, reuse, broadcast, keep-alive and an unknown option. */
    TEST_ASSERT(Net_SetOption(&net, client, NET_OPT_NONBLOCKING, 1U) == CORE_E_OK);
    TEST_ASSERT(client->nonblocking != 0U);
    TEST_ASSERT(Net_SetOption(&net, client, NET_OPT_NONBLOCKING, 0U) == CORE_E_OK);
    TEST_ASSERT(client->nonblocking == 0U);
    TEST_ASSERT(Net_SetOption(&net, listener, NET_OPT_REUSE_ADDRESS, 1U) == CORE_E_OK);
    TEST_ASSERT(Net_SetOption(&net, client, NET_OPT_BROADCAST, 1U) == CORE_E_OK);
    TEST_ASSERT((Net_SetOption(&net, listener, NET_OPT_KEEP_ALIVE, 30U) == CORE_E_OK)
                || (Net_SetOption(&net, listener, NET_OPT_KEEP_ALIVE, 30U) == CORE_E_NOT_SUPPORTED));
    TEST_ASSERT(Net_SetOption(&net, listener, NET_OPT_SEND_TIMEOUT, 100U) == CORE_E_OK);
    TEST_ASSERT(Net_SetOption(&net, listener, (Net_OptionType)99, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Net_SetOption(NULL, listener, NET_OPT_NONBLOCKING, 1U) == CORE_E_INVALID_ARG);

    TEST_ASSERT(Net_Close(&net, client) == CORE_E_OK);
    TEST_ASSERT(Net_Close(&net, listener) == CORE_E_OK);
}

int test_net(void)
{
    int failures = Test_RunSuite("net_init", net_init_body);
    failures += Test_RunSuite("net_tcp", net_tcp_body);
    failures += Test_RunSuite("net_udp", net_udp_body);
    failures += Test_RunSuite("net_poll", net_poll_body);
    return failures;
}
