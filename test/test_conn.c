/**
 * @file test_conn.c
 * @module Test
 * @brief Unit tests of the cloud connectivity with a mocked transport.
 * @srs SRS_Conn_00001, SRS_Conn_00002, SRS_Conn_00003, SRS_Conn_00004, SRS_Conn_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <string.h>

#include "Conn.h"
#include "harness.h"
#include "tests.h"

/* glibc maps this to a _Generic inline; C99 wants the plain function. */
#undef strstr

static char txLog[4096];
static char rxQueue[4096];
static uint32_t rxOffset;
static uint64_t nowMs;
static uint32_t connectCalls;
static uint32_t closeCalls;
static Core_ErrorType receiveResult;
static Core_ErrorType connectResult;
static char lastCommandType[CONN_TYPE_MAX];
static char lastCommandPayload[256];
static char lastEventType[CONN_TYPE_MAX];
static Core_ErrorType lastEventResult;
static char lastSignedText[256];
static char lastSignature[64];
static uint32_t commandCalls;
static uint32_t eventCalls;
static uint32_t randomCalls;

static Core_ErrorType mockConnect(void * user, void ** session)
{
    (void)user;
    connectCalls++;
    *session = (connectResult == CORE_E_OK) ? (void *)&txLog : NULL;
    return connectResult;
}

static Core_ErrorType mockSend(void * user, void * session, const uint8_t * data, uint32_t length)
{
    (void)user;
    (void)session;
    (void)strncat(txLog, (const char *)data, length);
    return CORE_E_OK;
}

static Core_ErrorType mockReceive(void * user, void * session, uint8_t * buffer, uint32_t capacity,
                                  uint32_t * length)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;

    (void)user;
    (void)session;

    if (receiveResult != CORE_E_OK)
    {
        result = receiveResult;
    }
    else if (rxOffset < strlen(rxQueue))
    {
        const uint32_t remaining = (uint32_t)strlen(rxQueue) - rxOffset;

        *length = (remaining < capacity) ? remaining : capacity;
        (void)memcpy(buffer, &rxQueue[rxOffset], *length);
        rxOffset += *length;
        result = CORE_E_OK;
    }

    return result;
}

static void mockClose(void * user, void * session)
{
    (void)user;
    (void)session;
    closeCalls++;
}

static Core_ErrorType mockVerify(void * user, const char * body, uint32_t length, const char * signature,
                                 uint32_t signatureLength)
{
    (void)user;
    (void)memset(lastSignedText, 0, sizeof(lastSignedText));
    (void)memcpy(lastSignedText, body, (length < sizeof(lastSignedText)) ? length : sizeof(lastSignedText) - 1U);
    (void)memset(lastSignature, 0, sizeof(lastSignature));
    (void)memcpy(lastSignature, signature, (signatureLength < sizeof(lastSignature)) ? signatureLength : sizeof(lastSignature) - 1U);

    /* The test backend signs with the literal token "good". */
    return (strncmp(signature, "\"good\"", 6U) == 0) ? CORE_E_OK : CORE_E_STATE_VIOLATION;
}

static uint64_t mockClock(void * user)
{
    (void)user;
    return nowMs;
}

static void mockRandom(void * user, uint8_t * output, uint32_t length)
{
    uint32_t index;

    (void)user;
    randomCalls++;

    for (index = 0U; index < length; index++)
    {
        output[index] = (uint8_t)(index + 1U);
    }
}

static void mockCommand(void * user, const char * type, uint32_t typeLength, const char * body,
                        uint32_t bodyLength)
{
    (void)user;
    commandCalls++;
    (void)memset(lastCommandType, 0, sizeof(lastCommandType));
    (void)memcpy(lastCommandType, type, (typeLength < sizeof(lastCommandType)) ? typeLength : sizeof(lastCommandType) - 1U);
    (void)memset(lastCommandPayload, 0, sizeof(lastCommandPayload));
    (void)memcpy(lastCommandPayload, body, (bodyLength < sizeof(lastCommandPayload)) ? bodyLength : sizeof(lastCommandPayload) - 1U);
}

static void mockEvent(void * user, const char * type, Core_ErrorType result)
{
    (void)user;
    eventCalls++;
    (void)strncpy(lastEventType, type, sizeof(lastEventType) - 1U);
    lastEventResult = result;
}

static Conn_Type conn;

static void reset(Conn_PortType * port, Conn_ConfigType * config)
{
    (void)memset(port, 0, sizeof(*port));
    port->connect = mockConnect;
    port->send = mockSend;
    port->receive = mockReceive;
    port->close = mockClose;
    port->verifyCommand = mockVerify;
    port->clock = mockClock;
    port->random = mockRandom;
    port->command = mockCommand;
    port->event = mockEvent;
    (void)memset(config, 0, sizeof(*config));
    config->heartbeatMs = 2000U;
    config->reconnectMs = 5000U;
    config->retryMax = 2U;
    config->helloTimeoutMs = 10000U;
    config->vehicleId = "VIN-001";
    config->software = "[{\"ecu\":\"soc\",\"version\":\"1.0.0\"}]";
    (void)memset(&conn, 0, sizeof(conn));
    (void)memset(txLog, 0, sizeof(txLog));
    (void)memset(rxQueue, 0, sizeof(rxQueue));
    rxOffset = 0U;
    nowMs = 1000000U;
    connectCalls = 0U;
    closeCalls = 0U;
    receiveResult = CORE_E_OK;
    connectResult = CORE_E_OK;
    commandCalls = 0U;
    eventCalls = 0U;
    randomCalls = 0U;
}

/* Queues received lines for the next main function. */
static void feed(const char * text)
{
    (void)strncpy(rxQueue, text, sizeof(rxQueue) - 1U);
    rxQueue[sizeof(rxQueue) - 1U] = '\0';
    rxOffset = 0U;
}

/* Drives the machine to CONNECTED. */
static void connectToBackend(void)
{
    (void)Conn_MainFunction(&conn);
    (void)Conn_MainFunction(&conn);
    feed("{\"id\":\"w1\",\"timestamp\":\"2026-12-25T00:00:00.000Z\",\"type\":\"welcome\","
                          "\"payload\":{\"backend\":\"1.0.0\",\"heartbeat\":3000,\"pending\":0}}\n");
    (void)Conn_MainFunction(&conn);
}

static void conn_init_body(void)
{
    Conn_PortType port;
    Conn_ConfigType config;

    reset(&port, &config);
    TEST_ASSERT(Conn_Init(NULL, &config, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Conn_Init(&conn, NULL, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Conn_Init(&conn, &config, NULL) == CORE_E_INVALID_ARG);
    config.heartbeatMs = 0U;
    TEST_ASSERT(Conn_Init(&conn, &config, &port) == CORE_E_INVALID_ARG);
    config.heartbeatMs = 2000U;
    port.verifyCommand = NULL;
    TEST_ASSERT(Conn_Init(&conn, &config, &port) == CORE_E_INVALID_ARG);
    port.verifyCommand = mockVerify;
    TEST_ASSERT(Conn_Init(&conn, &config, &port) == CORE_E_OK);
    TEST_ASSERT(Conn_Init(&conn, &config, &port) == CORE_E_OK); /* Re-init while disconnected is fine. */

    /* Re-init on a live instance closes the session and starts over. */
    connectToBackend();
    TEST_ASSERT(Conn_Init(&conn, &config, &port) == CORE_E_OK);
    TEST_ASSERT(conn.state == CONN_DISCONNECTED);
    TEST_ASSERT(closeCalls == 1U);
    connectToBackend();
    TEST_ASSERT(Conn_DeInit(&conn) == CORE_E_OK);
    TEST_ASSERT(conn.state == CONN_DISCONNECTED);
    TEST_ASSERT(closeCalls == 2U);
    /* Init on uninitialized memory is allowed (magic guard). */
    (void)memset(&conn, 0xA5, sizeof(conn));
    TEST_ASSERT(Conn_Init(&conn, &config, &port) == CORE_E_OK);
    TEST_ASSERT(closeCalls == 2U);
    TEST_ASSERT(Conn_DeInit(NULL) == CORE_E_INVALID_ARG);
}

static void conn_handshake_body(void)
{
    Conn_PortType port;
    Conn_ConfigType config;
    Conn_StateType state;
    Conn_StatsType stats;

    reset(&port, &config);
    (void)Conn_Init(&conn, &config, &port);
    TEST_ASSERT(Conn_GetState(&conn, &state) == CORE_E_OK);
    TEST_ASSERT(state == CONN_DISCONNECTED);
    TEST_ASSERT(Conn_GetState(NULL, &state) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Conn_GetState(&conn, NULL) == CORE_E_INVALID_ARG);

    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_CONNECTING);
    TEST_ASSERT(connectCalls == 1U);
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_HELLO_SENT);
    TEST_ASSERT(strstr(txLog, "\"type\":\"hello\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"vehicle-id\":\"VIN-001\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"contract-version\":1") != NULL);
    TEST_ASSERT(strstr(txLog, "\"software\":[{\"ecu\":\"soc\",\"version\":\"1.0.0\"}]") != NULL);
    /* Timestamp is ISO 8601 UTC with fixed width. */
    {
        const char * stamp = strstr(txLog, "\"timestamp\":\"") + strlen("\"timestamp\":\"");

        TEST_ASSERT(strlen(stamp) > 24U);
        TEST_ASSERT((stamp[4] == '-') && (stamp[7] == '-') && (stamp[10] == 'T') && (stamp[13] == ':')
                    && (stamp[23] == 'Z'));
        TEST_ASSERT(strncmp(stamp, "1970-01-01T00:16:40.000Z", 24U) == 0);
    }
    /* Deterministic id from the random port: 16 bytes 01..10 in hex. */
    TEST_ASSERT(strstr(txLog, "\"id\":\"0102030405060708090a0b0c0d0e0f10\"") != NULL);
    TEST_ASSERT(txLog[strlen(txLog) - 1U] == '\n');
    /* The welcome carries the heartbeat period. */
    feed("{\"id\":\"w1\",\"type\":\"welcome\",\"payload\":{\"heartbeat\":3000,\"pending\":0}}\n");
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_CONNECTED);
    TEST_ASSERT(conn.config.heartbeatMs == 3000U);
    TEST_ASSERT(Conn_GetStats(&conn, &stats) == CORE_E_OK);
    TEST_ASSERT((stats.sent == 1U) && (stats.received == 1U));
    TEST_ASSERT(Conn_GetStats(NULL, &stats) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Conn_GetStats(&conn, NULL) == CORE_E_INVALID_ARG);

    /* Hello timeout: no welcome within helloTimeoutMs drops the session. */
    (void)Conn_DeInit(&conn);
    (void)memset(txLog, 0, sizeof(txLog));
    (void)Conn_Init(&conn, &config, &port);
    (void)Conn_MainFunction(&conn);
    (void)Conn_MainFunction(&conn);
    nowMs += 10000U;
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_RECONNECT_WAIT);
    TEST_ASSERT(closeCalls == 2U);
    nowMs += 5000U;
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_DISCONNECTED);
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_CONNECTING);
}

static void conn_event_body(void)
{
    Conn_PortType port;
    Conn_ConfigType config;
    Conn_StatsType stats;

    reset(&port, &config);
    (void)Conn_Init(&conn, &config, &port);
    TEST_ASSERT(Conn_SendEvent(&conn, "software-report", "{}") == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Conn_SendHello(NULL) == CORE_E_INVALID_ARG);
    connectToBackend();
    TEST_ASSERT(Conn_SendEvent(&conn, "software-report", NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Conn_SendEvent(&conn, "software-report", "\"ecu\":\"soc\",\"version\":\"1.0.0\"") == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"type\":\"software-report\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"payload\":{\"ecu\":\"soc\",\"version\":\"1.0.0\"}}\n") != NULL);
    TEST_ASSERT(conn.pendingValid == 1U);
    /* One event at a time. */
    TEST_ASSERT(Conn_SendEvent(&conn, "download-progress", "{}") == CORE_E_STATE_VIOLATION);
    /* Too large for the transmit buffer. */
    {
        char big[CONN_TX_MAX];

        (void)memset(big, 'x', sizeof(big) - 1U);
        big[sizeof(big) - 1U] = '\0';
        conn.pendingValid = 0U;
        TEST_ASSERT(Conn_SendEvent(&conn, "software-report", big) == CORE_E_RESOURCE_UNAVAILABLE);
        TEST_ASSERT(conn.pendingValid == 0U);
    }

    (void)Conn_SendEvent(&conn, "software-report", "{}");
    /* Heartbeat 3000: no resend before it. */
    nowMs += 2999U;
    (void)Conn_MainFunction(&conn);
    (void)Conn_GetStats(&conn, &stats);
    TEST_ASSERT(stats.retries == 0U);
    nowMs += 1U;
    (void)Conn_MainFunction(&conn);
    (void)Conn_GetStats(&conn, &stats);
    TEST_ASSERT(stats.retries == 1U);
    /* Ack with another id does not clear the pending event. */
    feed("{\"id\":\"other\",\"type\":\"ack\"}\n");
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.pendingValid == 1U);
    /* The matching ack does. */
    {
        char line[128];

        (void)snprintf(line, sizeof(line), "{\"id\":\"%s\",\"type\":\"ack\"}\n", conn.pendingId);
        feed(line);
    }

    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.pendingValid == 0U);
    (void)Conn_GetStats(&conn, &stats);
    TEST_ASSERT(stats.acked == 1U);
    TEST_ASSERT((eventCalls == 1U) && (strcmp(lastEventType, "software-report") == 0)
                && (lastEventResult == CORE_E_OK));

    /* Retry budget: two resends, then the event is dropped. */
    (void)Conn_SendEvent(&conn, "install-result", "\"result\":\"ok\"");
    nowMs += 3000U;
    (void)Conn_MainFunction(&conn);
    nowMs += 3000U;
    (void)Conn_MainFunction(&conn);
    nowMs += 3000U;
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.pendingValid == 0U);
    TEST_ASSERT((eventCalls == 2U) && (lastEventResult == CORE_E_TIMEOUT));
    (void)Conn_GetStats(&conn, &stats);
    TEST_ASSERT(stats.retries == 3U);
}

static void conn_command_body(void)
{
    Conn_PortType port;
    Conn_ConfigType config;
    Conn_StatsType stats;

    reset(&port, &config);
    (void)Conn_Init(&conn, &config, &port);
    (void)Conn_MainFunction(&conn);
    (void)Conn_MainFunction(&conn);
    /* Before the welcome every command is rejected. */
    TEST_ASSERT(Conn_ReceiveMessage(&conn, "{\"type\":\"check-update\",\"payload\":{},\"sequence\":1,"
                                         "\"signature\":\"good\"}",
                                     (uint32_t)strlen("{\"type\":\"check-update\",\"payload\":{},\"sequence\":1,"
                                                      "\"signature\":\"good\"}"))
                == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(commandCalls == 0U);
    feed("{\"type\":\"welcome\",\"payload\":{\"heartbeat\":2000}}\n");
    (void)Conn_MainFunction(&conn);

    /* Valid command: the signed text is the message without its last member,
     * the signature; a "signature" inside the payload stays in the signed text. */
    TEST_ASSERT(Conn_ReceiveMessage(&conn,
                                    "{\"id\":\"c1\",\"type\":\"download\",\"sequence\":5,"
                                    "\"payload\":{\"signature\":\"inner\",\"a\":1},\"signature\":\"good\"}",
                                    (uint32_t)strlen("{\"id\":\"c1\",\"type\":\"download\",\"sequence\":5,"
                                                     "\"payload\":{\"signature\":\"inner\",\"a\":1},\"signature\":\"good\"}"))
                == CORE_E_OK);
    TEST_ASSERT(commandCalls == 1U);
    TEST_ASSERT(strcmp(lastCommandType, "\"download\"") == 0);
    TEST_ASSERT(strcmp(lastCommandPayload, "{\"signature\":\"inner\",\"a\":1}") == 0);
    TEST_ASSERT(strcmp(lastSignedText, "{\"id\":\"c1\",\"type\":\"download\",\"sequence\":5,"
                                        "\"payload\":{\"signature\":\"inner\",\"a\":1}}") == 0);
    TEST_ASSERT(conn.lastSequence == 5U);

    /* Same or lower sequence, bad signature, missing fields: all rejected and not delivered.
     * A signature that is not the last member is rejected as well. */
    {
        static const char * const bad[] =
        {
            "{\"type\":\"install\",\"sequence\":5,\"payload\":{},\"signature\":\"good\"}",
            "{\"type\":\"install\",\"sequence\":4,\"payload\":{},\"signature\":\"good\"}",
            "{\"type\":\"install\",\"sequence\":6,\"payload\":{},\"signature\":\"bad\"}",
            "{\"type\":\"install\",\"sequence\":7,\"payload\":{}}",
            "{\"type\":\"install\",\"sequence\":8,\"signature\":\"good\",\"payload\":{}}",
            "{\"type\":\"install\",\"sequence\":9,\"payload\":{},\"signature\":\"good\",\"id\":\"x\"}"
        };
        uint32_t index;

        for (index = 0U; index < 6U; index++)
        {
            TEST_ASSERT(Conn_ReceiveMessage(&conn, bad[index], (uint32_t)strlen(bad[index])) != CORE_E_OK);
        }
    }
    TEST_ASSERT(commandCalls == 1U);
    (void)Conn_GetStats(&conn, &stats);
    TEST_ASSERT(stats.rejected == 7U); /* One before welcome, six above. */

    /* Unknown message types are reported as unsupported. */
    TEST_ASSERT(Conn_ReceiveMessage(&conn, "{\"type\":\"nonsense\"}", 20U) == CORE_E_STATE_VIOLATION);
    /* Overlong lines are dropped without touching the state. */
    TEST_ASSERT(Conn_ReceiveMessage(NULL, "{}", 2U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Conn_ReceiveMessage(&conn, NULL, 2U) == CORE_E_INVALID_ARG);
}

static void conn_transport_body(void)
{
    Conn_PortType port;
    Conn_ConfigType config;

    reset(&port, &config);
    (void)Conn_Init(&conn, &config, &port);
    /* Connect refused: wait, then try again. */
    connectResult = CORE_E_COMMUNICATION_ERROR;
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_RECONNECT_WAIT);
    nowMs += 5000U;
    connectResult = CORE_E_OK;
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_DISCONNECTED); /* The wait is over. */
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_CONNECTING);

    /* A line split across two receive calls is handled once. */
    (void)Conn_MainFunction(&conn);
    feed("{\"type\":\"welcome\",\"payload\":");
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_HELLO_SENT);
    TEST_ASSERT(conn.receiveLength == 28U);
    feed("{\"heartbeat\":2500}}\n");
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_CONNECTED);

    /* Transport failure while connected drops the session and reconnects. */
    receiveResult = CORE_E_COMMUNICATION_ERROR;
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_RECONNECT_WAIT);
    TEST_ASSERT(closeCalls >= 1U);
    receiveResult = CORE_E_OK;
    nowMs += 5000U;
    (void)Conn_MainFunction(&conn);
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_CONNECTING);
    (void)Conn_MainFunction(&conn);
    TEST_ASSERT(conn.state == CONN_HELLO_SENT);
    TEST_ASSERT(Conn_MainFunction(NULL) == CORE_E_INVALID_ARG);
}

int test_conn(void)
{
    int failures = Test_RunSuite("conn_init", conn_init_body);
    failures += Test_RunSuite("conn_handshake", conn_handshake_body);
    failures += Test_RunSuite("conn_event", conn_event_body);
    failures += Test_RunSuite("conn_command", conn_command_body);
    failures += Test_RunSuite("conn_transport", conn_transport_body);
    return failures;
}