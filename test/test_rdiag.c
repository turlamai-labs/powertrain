/**
 * @file test_rdiag.c
 * @module Test
 * @brief Remote diagnostic sessions against the Conn and Sovd modules.
 * @description
 *   The transport of Conn is replaced by a log of the sent bytes and a queue
 *   of received lines, so every event of the contract is read back verbatim.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <string.h>

#include "Rdiag.h"

/* glibc maps strstr to a _Generic inline; C99 wants the plain function. */
#undef strstr
#include "harness.h"
#include "tests.h"

/* ---- Conn transport mocks --------------------------------------------------- */

static char txLog[8192];
static char rxQueue[1024];
static uint32_t rxOffset;

static Core_ErrorType connConnect(void * user, void ** session)
{
    (void)user;
    *session = (void *)&txLog;
    return CORE_E_OK;
}

static Core_ErrorType connSend(void * user, void * session, const uint8_t * data, uint32_t length)
{
    (void)user;
    (void)session;
    (void)strncat(txLog, (const char *)data, length);
    return CORE_E_OK;
}

static Core_ErrorType connReceive(void * user, void * session, uint8_t * buffer, uint32_t capacity,
                                  uint32_t * length)
{
    const uint32_t remaining = (uint32_t)strlen(rxQueue) - rxOffset;

    (void)user;
    (void)session;

    if (remaining == 0U)
    {
        return CORE_E_NOT_FOUND;
    }

    *length = (remaining < capacity) ? remaining : capacity;
    (void)memcpy(buffer, &rxQueue[rxOffset], *length);
    rxOffset += *length;
    return CORE_E_OK;
}

static void connClose(void * user, void * session)
{
    (void)user;
    (void)session;
}

static Core_ErrorType connVerify(void * user, const char * body, uint32_t length, const char * signature,
                                 uint32_t signatureLength)
{
    (void)user;
    (void)body;
    (void)length;
    (void)signatureLength;
    return (strncmp(signature, "\"good\"", 6U) == 0) ? CORE_E_OK : CORE_E_STATE_VIOLATION;
}

/* Commands go straight to the module, as the project's router would do. */
static void connCommand(void * user, const char * type, uint32_t typeLength, const char * body,
                        uint32_t bodyLength)
{
    (void)Rdiag_HandleCommand(user, type, typeLength, body, bodyLength);
}

/* ---- Sovd port mocks --------------------------------------------------------- */

static uint32_t sovdLastWrite;
static char sovdLastWriteName[SOVD_NAME_MAX];

static Core_ErrorType sovdRead(const char * app, const char * name, Sovd_DataValue * value, void * context)
{
    (void)app;
    (void)context;
    (void)memset(value, 0, sizeof(*value));

    if (strcmp(name, "speed") == 0)
    {
        value->type = SOVD_DATA_UINT32;
        value->value.unsignedInt = 42U;
        return CORE_E_OK;
    }

    return CORE_E_NOT_FOUND;
}

static Core_ErrorType sovdWrite(const char * app, const char * name, const Sovd_DataValue * value, void * context)
{
    (void)app;
    (void)context;
    (void)strncpy(sovdLastWriteName, name, sizeof(sovdLastWriteName) - 1U);
    sovdLastWrite = value->value.unsignedInt;
    return CORE_E_OK;
}

/* ---- Rdiag port mock --------------------------------------------------------- */

static char auditSession[RDIAG_ID_MAX];
static char auditMethod[RDIAG_ID_MAX];
static char auditPath[RDIAG_PATH_MAX];
static uint32_t auditStatus;
static uint32_t auditCalls;

static void audit(void * context, const char * session, const char * method, const char * path, uint32_t status)
{
    (void)context;
    (void)strncpy(auditSession, session, sizeof(auditSession) - 1U);
    (void)strncpy(auditMethod, method, sizeof(auditMethod) - 1U);
    (void)strncpy(auditPath, path, sizeof(auditPath) - 1U);
    auditStatus = status;
    auditCalls++;
}

/* ---- Fixtures ---------------------------------------------------------------- */

static const Sovd_AppConfigType apps[1] = {{"radar", "1.2.0", {"speed"}, 1U}};

static Conn_Type conn;
static Sovd_Type sovd;
static Rdiag_Type rdiag;

static void reset(uint8_t allowReadWrite)
{
    Conn_PortType port;
    Sovd_ConfigType sovdConfig;
    Sovd_PortType sovdPort;
    Rdiag_ConfigType config;
    Rdiag_PortType rdiagPort;

    (void)memset(&port, 0, sizeof(port));
    port.connect = connConnect;
    port.send = connSend;
    port.receive = connReceive;
    port.close = connClose;
    port.verifyCommand = connVerify;
    port.command = connCommand;
    port.user = &rdiag;
    (void)memset(&conn, 0, sizeof(conn));
    TEST_ASSERT(Conn_Init(&conn, &(Conn_ConfigType){2000U, 5000U, 2U, 10000U, "VIN-001", "[]"}, &port)
                == CORE_E_OK);

    (void)memset(&sovdConfig, 0, sizeof(sovdConfig));
    sovdConfig.appCount = 1U;
    sovdConfig.apps = apps;
    (void)strcpy(sovdConfig.vehicleId, "veh-0001");
    (void)strcpy(sovdConfig.model, "aod-192");
    (void)memset(&sovdPort, 0, sizeof(sovdPort));
    sovdPort.readData = sovdRead;
    sovdPort.writeData = sovdWrite;
    (void)memset(&sovd, 0, sizeof(sovd));
    TEST_ASSERT(Sovd_Init(&sovd, &sovdConfig, &sovdPort) == CORE_E_OK);

    (void)memset(&config, 0, sizeof(config));
    config.allowReadWrite = allowReadWrite;
    (void)memset(&rdiagPort, 0, sizeof(rdiagPort));
    rdiagPort.audit = audit;
    (void)memset(&rdiag, 0, sizeof(rdiag));
    TEST_ASSERT(Rdiag_Init(&rdiag, &config, &rdiagPort, &conn, &sovd) == CORE_E_OK);
    (void)memset(txLog, 0, sizeof(txLog));
    (void)memset(rxQueue, 0, sizeof(rxQueue));
    rxOffset = 0U;
    (void)memset(auditSession, 0, sizeof(auditSession));
    (void)memset(auditMethod, 0, sizeof(auditMethod));
    (void)memset(auditPath, 0, sizeof(auditPath));
    auditStatus = 0U;
    auditCalls = 0U;
}

static void connectToBackend(void)
{
    (void)Conn_MainFunction(&conn);
    (void)Conn_MainFunction(&conn);
    (void)strncpy(rxQueue, "{\"type\":\"welcome\",\"payload\":{\"heartbeat\":2000}}\n", sizeof(rxQueue) - 1U);
    rxOffset = 0U;
    (void)Conn_MainFunction(&conn);
    (void)memset(txLog, 0, sizeof(txLog));
}

/* Acknowledges the pending event so the next one can go out. */
static void ack(void)
{
    (void)memset(txLog, 0, sizeof(txLog));
    (void)snprintf(rxQueue, sizeof(rxQueue), "{\"id\":\"%s\",\"type\":\"ack\"}\n", conn.pendingId);
    rxOffset = 0U;
    (void)Conn_MainFunction(&conn);
}

/* Feeds a command and returns the module's result. */
static Core_ErrorType command(const char * type, const char * payload)
{
    return Rdiag_HandleCommand(&rdiag, type, (uint32_t)strlen(type), payload, (uint32_t)strlen(payload));
}

static Core_ErrorType openRead(const char * resources)
{
    char payload[512];

    (void)snprintf(payload, sizeof(payload), "{\"session\":\"s1\",\"mode\":\"read-only\",\"resources\":%s}",
                   resources);
    return command("\"open-session\"", payload);
}

/* ---- Suites ------------------------------------------------------------------ */

static void rdiag_init_body(void)
{
    Rdiag_StatsType stats;
    Rdiag_ConfigType config;
    Rdiag_PortType port;

    (void)memset(&config, 0, sizeof(config));
    (void)memset(&port, 0, sizeof(port));
    reset(1U);

    TEST_ASSERT(Rdiag_Init(NULL, &config, &port, &conn, &sovd) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Rdiag_MainFunction(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Rdiag_GetStats(&rdiag, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Rdiag_GetStats(NULL, &stats) == CORE_E_INVALID_ARG);
    TEST_ASSERT(command("\"download\"", "{}") == CORE_E_NOT_SUPPORTED);

    /* Without a channel no session opens. */
    TEST_ASSERT(openRead("[\"/vehicle\"]") == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(rdiag.session[0] == '\0');

    connectToBackend();
    TEST_ASSERT(openRead("[\"/vehicle\"]") == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"type\":\"session-opened\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"session\":\"s1\"") != NULL);

    /* A second session while one is open is refused; the open one stays. */
    TEST_ASSERT(openRead("[\"/vehicle\"]") == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(strcmp(rdiag.session, "s1") == 0);

    /* Unknown members or a bad mode are rejected. */
    ack();
    TEST_ASSERT(command("\"close-session\"", "{\"session\":\"s1\"}") == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"type\":\"session-closed\"") != NULL);
    TEST_ASSERT(command("\"open-session\"", "{\"session\":\"s2\",\"mode\":\"write\",\"resources\":[\"/vehicle\"]}")
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(command("\"open-session\"", "{\"session\":\"s2\",\"mode\":\"read-only\",\"resources\":[]}")
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(rdiag.session[0] == '\0');

    TEST_ASSERT(Rdiag_GetStats(&rdiag, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.commands == 6U);
    TEST_ASSERT(stats.rejected == 3U);

    TEST_ASSERT(Rdiag_DeInit(&rdiag) == CORE_E_OK);
    TEST_ASSERT(Rdiag_DeInit(&rdiag) == CORE_E_INVALID_ARG);
}

static void rdiag_request_body(void)
{
    Rdiag_StatsType stats;

    reset(1U);
    connectToBackend();
    TEST_ASSERT(openRead("[\"/vehicle/apps/radar\",\"/vehicle/faults\"]") == CORE_E_OK);
    ack();

    /* A read inside the resources answers with the service's body and status. */
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"s1\",\"request\":\"r1\",\"method\":\"GET\",\"path\":\"/vehicle/apps/radar/data/speed?x=1\",\"body\":\"\"}")
                == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"type\":\"sovd-response\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"session\":\"s1\",\"request\":\"r1\",\"status\":200") != NULL);
    TEST_ASSERT(strstr(txLog, "\"body\":\"{\\\"name\\\":\\\"speed\\\"") != NULL);
    TEST_ASSERT((auditCalls == 1U) && (auditStatus == 200U));
    TEST_ASSERT(strcmp(auditPath, "/vehicle/apps/radar/data/speed") == 0);

    /* The second answer waits for the ack; the main function sends it. */
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"s1\",\"request\":\"r2\",\"method\":\"GET\",\"path\":\"/vehicle/apps/radar\"}")
                == CORE_E_OK);
    TEST_ASSERT(rdiag.queueCount == 1U);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r2\"") == NULL);
    (void)Rdiag_MainFunction(&rdiag); /* Still busy. */
    TEST_ASSERT(rdiag.queueCount == 1U);
    ack();
    (void)Rdiag_MainFunction(&rdiag);
    TEST_ASSERT(rdiag.queueCount == 0U);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r2\",\"status\":200") != NULL);
    ack();

    /* Outside the resources, on a shared prefix and as a write: 403, audited. */
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"s1\",\"request\":\"r3\",\"method\":\"GET\",\"path\":\"/vehicle/apps\"}")
                == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r3\",\"status\":403") != NULL);
    ack();
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"s1\",\"request\":\"r4\",\"method\":\"GET\",\"path\":\"/vehicle/apps/radarx\"}")
                == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r4\",\"status\":403") != NULL);
    ack();
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"s1\",\"request\":\"r5\",\"method\":\"DELETE\",\"path\":\"/vehicle/faults\"}")
                == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r5\",\"status\":403") != NULL);
    TEST_ASSERT(strstr(txLog, "read-only session") != NULL);
    ack();

    /* Any other method is a write for a read-only session; the service's mode is restored. */
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"s1\",\"request\":\"r6\",\"method\":\"PATCH\",\"path\":\"/vehicle/faults\"}")
                == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r6\",\"status\":403") != NULL);
    ack();
    TEST_ASSERT(sovd.mode == SOVD_MODE_READ_ONLY);

    /* Another session is ignored without an answer. */
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"other\",\"request\":\"r7\",\"method\":\"GET\",\"path\":\"/vehicle\"}")
                == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r7\"") == NULL);

    TEST_ASSERT(Rdiag_GetStats(&rdiag, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.requests == 6U);
    TEST_ASSERT(stats.forbidden == 4U);
    TEST_ASSERT(stats.deferred == 1U);
    TEST_ASSERT(auditCalls == 6U);
}

static void rdiag_write_body(void)
{
    Rdiag_StatsType stats;

    /* A read-write session ends at once when the project forbids it. */
    reset(0U);
    connectToBackend();
    TEST_ASSERT(command("\"open-session\"",
                        "{\"session\":\"w1\",\"mode\":\"read-write\",\"resources\":[\"/vehicle\"]}")
                == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(strstr(txLog, "\"type\":\"session-closed\"") != NULL);
    TEST_ASSERT(strstr(txLog, "read-write sessions are not allowed") != NULL);
    TEST_ASSERT(rdiag.session[0] == '\0');
    ack();

    /* Allowed: the service runs in read-write for the request only. */
    reset(1U);
    connectToBackend();
    TEST_ASSERT(command("\"open-session\"",
                        "{\"session\":\"w2\",\"mode\":\"read-write\",\"resources\":[\"/vehicle/apps/radar\"]}")
                == CORE_E_OK);
    ack();
    TEST_ASSERT(command("\"sovd-request\"",
                        "{\"session\":\"w2\",\"request\":\"r1\",\"method\":\"PUT\","
                        "\"path\":\"/vehicle/apps/radar/data/speed\",\"body\":\"{\\\"value\\\":7}\"}")
                == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"request\":\"r1\",\"status\":200") != NULL);
    TEST_ASSERT((sovdLastWrite == 7U) && (strcmp(sovdLastWriteName, "speed") == 0));
    TEST_ASSERT(sovd.mode == SOVD_MODE_READ_ONLY);

    /* The project closes the session itself; the event waits for the ack. */
    TEST_ASSERT(Rdiag_Close(&rdiag, "safety state") == CORE_E_OK);
    TEST_ASSERT(rdiag.queueCount == 1U);
    ack();
    (void)Rdiag_MainFunction(&rdiag);
    TEST_ASSERT(strstr(txLog, "\"detail\":\"safety state\"") != NULL);
    ack();
    TEST_ASSERT(Rdiag_Close(&rdiag, NULL) == CORE_E_OK); /* Nothing open: no event. */
    TEST_ASSERT(txLog[0] == '\0');
    TEST_ASSERT(Rdiag_Close(NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(rdiag.session[0] == '\0');
    TEST_ASSERT(Rdiag_GetStats(&rdiag, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.rejected == 0U);
}

int test_rdiag(void)
{
    int failures = Test_RunSuite("rdiag_init", rdiag_init_body);
    failures += Test_RunSuite("rdiag_request", rdiag_request_body);
    failures += Test_RunSuite("rdiag_write", rdiag_write_body);
    return failures;
}
