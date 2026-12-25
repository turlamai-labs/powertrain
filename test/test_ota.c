/**
 * @file test_ota.c
 * @module Test
 * @brief Unit tests of the OTA client with a mocked transport, storage and hash.
 * @srs SRS_Ota_00001, SRS_Ota_00002, SRS_Ota_00003, SRS_Ota_00004, SRS_Ota_00005, SRS_Ota_00006
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <string.h>

#include "Ota.h"
#include "harness.h"
#include "tests.h"

/* glibc maps these to _Generic inlines; C99 wants the plain functions. */
#undef strstr
#undef strchr
#undef memchr

/* ---- Toy hash engine: 64-bit fold, replicated into 32 bytes. ---------------- */

static void toyFold(uint8_t * context, const uint8_t * input, uint32_t length)
{
    uint64_t * accumulator = (uint64_t *)(void *)context;
    uint8_t * position = &context[8];
    uint32_t index;

    for (index = 0U; index < length; index++)
    {
        *accumulator ^= (uint64_t)input[index] << (((*position) & 7U) * 8U);
        *position = (uint8_t)((*position + 1U) & 7U);
    }
}

static Core_ErrorType toyInit(void * context)
{
    (void)memset(context, 0, CRYPTO_HASH_CONTEXT_SIZE);
    return CORE_E_OK;
}

static Core_ErrorType toyUpdate(void * context, const uint8_t * input, uint32_t length)
{
    toyFold((uint8_t *)context, input, length);
    return CORE_E_OK;
}

static Core_ErrorType toyFinish(void * context, uint8_t digest[CRYPTO_SHA256_DIGEST_SIZE])
{
    uint32_t index;

    for (index = 0U; index < 4U; index++)
    {
        (void)memcpy(&digest[index * 8U], context, 8U);
        digest[index * 8U] = (uint8_t)(digest[index * 8U] ^ index); /* Distinct words. */
    }

    return CORE_E_OK;
}

static void toyDigest(const char * text, uint8_t * digest)
{
    uint8_t context[CRYPTO_HASH_CONTEXT_SIZE];
    (void)toyInit(context);
    (void)toyUpdate(context, (const uint8_t *)text, (uint32_t)strlen(text));
    (void)toyFinish(context, digest);
}

static void hex(const uint8_t * digest, char * text)
{
    uint32_t index;

    for (index = 0U; index < 32U; index++)
    {
        (void)snprintf(&text[index * 2U], 3U, "%02x", digest[index]);
    }
}

/* ---- Conn transport mocks --------------------------------------------------- */

static char txLog[8192];
static char rxQueue[1024];
static uint32_t rxOffset;
static uint64_t nowMs;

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

static uint64_t connClock(void * user)
{
    (void)user;
    return nowMs;
}

static void connRandom(void * user, uint8_t * output, uint32_t length)
{
    uint32_t index;

    (void)user;

    for (index = 0U; index < length; index++)
    {
        output[index] = (uint8_t)(index + 1U);
    }
}

static void connCommand(void * user, const char * type, uint32_t typeLength, const char * body,
                        uint32_t bodyLength)
{
    (void)Ota_HandleCommand(user, type, typeLength, body, bodyLength);
}

/* ---- Ota port mocks --------------------------------------------------------- */

static const char * stream;      /* Bytes served by fetch. */
static uint64_t streamOffset;
static uint8_t busyOnce;         /* Next fetch reports NOT_FOUND once. */
static char stored[512];
static uint64_t storedLength;
static char lastPackage[512];
static char lastSignature[64];
static Ota_InstallResultType installOutcome;
static uint8_t installReboot;
static uint32_t installCalls;
static char persisted[64];
static char restored[64];

static Core_ErrorType portVerify(void * user, const char * packageJson, uint32_t packageLength,
                                 const char * signature, uint32_t signatureLength)
{
    (void)user;
    (void)memset(lastPackage, 0, sizeof(lastPackage));
    (void)memcpy(lastPackage, packageJson, (packageLength < sizeof(lastPackage)) ? packageLength : sizeof(lastPackage) - 1U);
    (void)memset(lastSignature, 0, sizeof(lastSignature));
    (void)memcpy(lastSignature, signature, (signatureLength < sizeof(lastSignature)) ? signatureLength : sizeof(lastSignature) - 1U);
    return (strncmp(signature, "\"good\"", 6U) == 0) ? CORE_E_OK : CORE_E_STATE_VIOLATION;
}

static Core_ErrorType portFetch(void * user, const char * url, uint32_t urlLength, uint64_t offset,
                                uint8_t * buffer, uint32_t capacity, uint32_t * length)
{
    (void)user;
    (void)url;
    (void)urlLength;
    *length = 0U;

    if (busyOnce != 0U)
    {
        busyOnce = 0U;
        return CORE_E_NOT_FOUND;
    }

    if (offset >= strlen(stream))
    {
        return CORE_E_OK; /* End of stream. */
    }

    streamOffset = offset;
    *length = (uint32_t)strlen(stream) - (uint32_t)offset;

    if (*length > capacity)
    {
        *length = capacity;
    }

    (void)memcpy(buffer, &stream[offset], *length);
    return CORE_E_OK;
}

static Core_ErrorType portWrite(void * user, uint64_t offset, const uint8_t * data, uint32_t length)
{
    (void)user;

    if ((offset + length) > sizeof(stored))
    {
        return CORE_E_OUT_OF_RANGE;
    }

    (void)memcpy(&stored[offset], data, length);
    storedLength = offset + length;
    return CORE_E_OK;
}

static Core_ErrorType portInstall(void * user, const char * packageJson, uint32_t packageLength,
                                 const char * slotPolicyJson, uint32_t slotPolicyLength,
                                 Ota_InstallResultType * result, uint8_t * needsReboot, char * detail,
                                 uint32_t detailSize)
{
    (void)user;
    (void)packageJson;
    (void)packageLength;
    (void)slotPolicyJson;
    (void)slotPolicyLength;
    installCalls++;
    *result = installOutcome;
    *needsReboot = installReboot;
    (void)memset(detail, 0, detailSize);
    (void)strncpy(detail, "done", detailSize - 1U);
    return CORE_E_OK;
}

static Core_ErrorType portPersist(void * user, const char * assignment)
{
    (void)user;
    (void)memset(persisted, 0, sizeof(persisted));

    if (assignment != NULL)
    {
        (void)strcpy(persisted, assignment);
    }

    return CORE_E_OK;
}

static Core_ErrorType portRestore(void * user, char * assignment, uint32_t capacity)
{
    (void)user;

    if (restored[0] == '\0')
    {
        return CORE_E_NOT_FOUND;
    }

    (void)memset(assignment, 0, capacity);
    (void)strncpy(assignment, restored, capacity - 1U);
    return CORE_E_OK;
}

/* ---- Fixtures --------------------------------------------------------------- */

static Conn_Type conn;
static Ota_Type ota;
static Crypto_Type crypto;
static const Crypto_EngineType engine = {0U, CRYPTO_HASH_CONTEXT_SIZE, NULL, NULL, NULL, toyInit, toyUpdate, toyFinish, NULL, NULL};

static const Ota_SoftwareType software[] = {{"soc", "com.example.radar", "1.0.0"}, {"mcu", "com.example.fbl", "2.0"}};

static void reset(void)
{
    Conn_PortType port;
    Ota_PortType otaPort;
    Ota_ConfigType config;

    (void)memset(restored, 0, sizeof(restored));
    (void)memset(persisted, 0, sizeof(persisted));
    (void)memset(&port, 0, sizeof(port));
    port.connect = connConnect;
    port.send = connSend;
    port.receive = connReceive;
    port.close = connClose;
    port.verifyCommand = connVerify;
    port.clock = connClock;
    port.random = connRandom;
    port.command = connCommand;
    port.user = &ota;
    (void)memset(&conn, 0, sizeof(conn));
    TEST_ASSERT(Conn_Init(&conn,
                         &(Conn_ConfigType){2000U, 5000U, 2U, 10000U, "VIN-001", "[]"}, &port) == CORE_E_OK);

    (void)memset(&otaPort, 0, sizeof(otaPort));
    otaPort.verifyPackage = portVerify;
    otaPort.fetch = portFetch;
    otaPort.storageWrite = portWrite;
    otaPort.install = portInstall;
    otaPort.persist = portPersist;
    otaPort.restore = portRestore;
    (void)memset(&config, 0, sizeof(config));
    config.chunkSize = 4U;
    config.progressEvery = 6U;
    config.maxPackageSize = 4096U;
    config.software = software;
    config.softwareCount = 2U;

    (void)memset(&ota, 0, sizeof(ota));
    (void)memset(&crypto, 0, sizeof(crypto));
    TEST_ASSERT(Crypto_Init(&crypto, &engine) == CORE_E_OK);
    TEST_ASSERT(Ota_Init(&ota, &config, &otaPort, &conn, &crypto) == CORE_E_OK);
    (void)memset(txLog, 0, sizeof(txLog));
    (void)memset(rxQueue, 0, sizeof(rxQueue));
    rxOffset = 0U;
    nowMs = 1000U;
    stream = "HELLOWORLD!!";
    busyOnce = 0U;
    (void)memset(stored, 0, sizeof(stored));
    storedLength = 0U;
    installOutcome = OTA_INSTALL_OK;
    installReboot = 0U;
    installCalls = 0U;
    (void)memset(persisted, 0, sizeof(persisted));
    (void)memset(restored, 0, sizeof(restored));
}

static void connectToBackend(void)
{
    (void)Ota_MainFunction(&ota);
    (void)Ota_MainFunction(&ota);
    (void)strncpy(rxQueue, "{\"type\":\"welcome\",\"payload\":{\"heartbeat\":2000}}\n", sizeof(rxQueue) - 1U);
    rxOffset = 0U;
    (void)Ota_MainFunction(&ota);
}

/* Acknowledges the pending event so the next one can go out. */
static void ack(void)
{
    (void)memset(txLog, 0, sizeof(txLog)); /* A flushed event lands in a clean log. */
    (void)snprintf(rxQueue, sizeof(rxQueue), "{\"id\":\"%s\",\"type\":\"ack\"}\n", conn.pendingId);
    rxOffset = 0U;
    (void)Ota_MainFunction(&ota); /* A deferred event may take the freed slot at once. */
}

/* Feeds a command through the Conn command callback with a signed-looking envelope. */
static void command(const char * type, const char * payload)
{
    (void)Ota_HandleCommand(&ota, type, (uint32_t)strlen(type), payload, (uint32_t)strlen(payload));
}

static void runDownload(void)
{
    uint32_t guard = 0U;

    while ((ota.state == OTA_DOWNLOADING) && (guard < 50U))
    {
        (void)Ota_MainFunction(&ota);
        guard++;
    }
}

static const char * downloadPayload(char * buffer, uint32_t size, const char * hashA, const char * hashB,
                                   const char * signature)
{
    (void)snprintf(buffer, size,
                   "{\"assignment\":\"a1\",\"package\":{\"id\":\"com.example.radar\",\"version\":\"2.0.0\","
                   "\"components\":[{\"ecu\":\"soc\",\"slot\":\"a\",\"size\":5,\"sha256\":\"%s\"},"
                   "{\"ecu\":\"mcu\",\"address\":\"0x80000\",\"size\":7,\"sha256\":\"%s\"}]},"
                   "\"urls\":[\"https://dl.example/pkg\"],\"signature\":\"%s\"}",
                   hashA, hashB, signature);
    return buffer;
}

static void ota_init_body(void)
{



    reset();
    Ota_PortType port = ota.port;
    Ota_ConfigType config = ota.config;
    TEST_ASSERT(Ota_Init(NULL, &config, &port, &conn, &crypto) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ota_GetState(&ota, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ota_GetStats(NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ota_MainFunction(NULL) == CORE_E_INVALID_ARG);

    /* A persisted assignment is restored as a pending confirmation. */
    (void)strcpy(restored, "a9");
    TEST_ASSERT(Ota_Init(&ota, &config, &port, &conn, &crypto) == CORE_E_OK);
    TEST_ASSERT(ota.pendingConfirm == 1U);
    TEST_ASSERT(strcmp(ota.pendingAssignment, "a9") == 0);
}

static void ota_report_body(void)
{
    Ota_StatsType stats;

    reset();
    TEST_ASSERT(Ota_ReportSoftware(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ota_ReportSoftware(&ota) == CORE_E_STATE_VIOLATION); /* Not connected. */
    connectToBackend();
    /* check-update reports the configured software list; the second one waits for an ack. */
    command("\"check-update\"", "{}");
    command("\"check-update\"", "{}");
    TEST_ASSERT(strstr(txLog, "\"type\":\"software-report\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"ecu\":\"soc\",\"id\":\"com.example.radar\",\"version\":\"1.0.0\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"ecu\":\"mcu\"") != NULL);
    TEST_ASSERT(Ota_GetStats(&ota, &stats) == CORE_E_OK);
    TEST_ASSERT((stats.commands == 2U) && (stats.reports == 1U));
    ack();
    TEST_ASSERT(strstr(txLog, "\"type\":\"software-report\"") != NULL);
    (void)Ota_GetStats(&ota, &stats);
    TEST_ASSERT(stats.reports == 2U);
    /* Unknown types are left to other handlers. */
    TEST_ASSERT(Ota_HandleCommand(&ota, "\"open-session\"", 14U, "{}", 2U) == CORE_E_NOT_SUPPORTED);
    TEST_ASSERT(Ota_HandleCommand(NULL, "\"install\"", 9U, "{}", 2U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ota_HandleCommand(&ota, NULL, 9U, "{}", 2U) == CORE_E_INVALID_ARG);
}

static void ota_download_body(void)
{
    char payload[512];
    char hashA[65];
    char hashB[65];
    uint8_t digest[32];
    Ota_StatsType stats;

    reset();
    connectToBackend();
    toyDigest("HELLO", digest);
    hex(digest, hashA);
    toyDigest("WORLD!!", digest);
    hex(digest, hashB);

    /* Busy once, then the full stream; the digests match component by component. */
    busyOnce = 1U;
    command("\"download\"", downloadPayload(payload, sizeof(payload), hashA, hashB, "good"));
    TEST_ASSERT(ota.state == OTA_DOWNLOADING);
    TEST_ASSERT(strstr(lastPackage, "com.example.radar") != NULL);
    TEST_ASSERT(strcmp(lastSignature, "\"good\"") == 0);
    runDownload();
    TEST_ASSERT(ota.state == OTA_IDLE);
    TEST_ASSERT(strcmp(stored, "HELLOWORLD!!") == 0);
    TEST_ASSERT(storedLength == 12U);
    /* The progress event goes first; the result waits for its ack. */
    TEST_ASSERT(strstr(txLog, "\"type\":\"download-progress\"") != NULL);
    TEST_ASSERT(strstr(txLog, "\"received-bytes\":8,\"total-bytes\":12") != NULL);
    TEST_ASSERT(strstr(txLog, "\"result\":\"ok\"") == NULL);
    ack();
    TEST_ASSERT(strstr(txLog, "\"type\":\"download-result\",\"payload\":{\"assignment\":\"a1\",\"result\":\"ok\"}") != NULL);
    (void)Ota_GetStats(&ota, &stats);
    TEST_ASSERT((stats.downloads == 1U) && (stats.downloadFailures == 0U));

    /* Wrong bytes: hash-mismatch at the first component boundary. */
    ack();
    stream = "HELLOWORLD??";
    command("\"download\"", downloadPayload(payload, sizeof(payload), hashA, hashB, "good"));
    runDownload();
    ack(); /* Progress event. */
    TEST_ASSERT(strstr(txLog, "\"result\":\"hash-mismatch\"") != NULL);
    TEST_ASSERT(ota.state == OTA_IDLE);
    (void)Ota_GetStats(&ota, &stats);
    TEST_ASSERT(stats.downloadFailures == 1U);

    /* Bad package signature: aborted before any byte is fetched. */
    ack();
    command("\"download\"", downloadPayload(payload, sizeof(payload), hashA, hashB, "bad"));
    TEST_ASSERT(ota.state == OTA_IDLE);
    TEST_ASSERT(strstr(txLog, "\"result\":\"aborted\"") != NULL);

    /* Download while busy: aborted, no second download. */
    ack();
    stream = "HELLOWORLD!!";
    command("\"download\"", downloadPayload(payload, sizeof(payload), hashA, hashB, "good"));
    TEST_ASSERT(ota.state == OTA_DOWNLOADING);
    command("\"download\"", downloadPayload(payload, sizeof(payload), hashA, hashB, "good"));
    TEST_ASSERT(ota.state == OTA_DOWNLOADING); /* The first download continues. */
    TEST_ASSERT(strstr(txLog, "\"result\":\"aborted\"") != NULL);
    runDownload();
    ack(); /* The ack frees the slot for the deferred ok result. */
    TEST_ASSERT(strstr(txLog, "\"result\":\"ok\"") != NULL);

    /* A package without a usable url is rejected. */
    ack();
    (void)Ota_DeInit(&ota);
    command("\"download\"", "{\"assignment\":\"a2\",\"package\":{},\"urls\":[],\"signature\":\"good\"}");
    TEST_ASSERT(strstr(txLog, "\"result\":\"aborted\"") == NULL);
    (void)Ota_GetStats(&ota, &stats);
    TEST_ASSERT(stats.rejected >= 3U);
}

static void ota_install_body(void)
{
    Ota_StatsType stats;

    reset();
    connectToBackend();
    /* Failure with rollback. */
    installOutcome = OTA_INSTALL_FAILED_ROLLED_BACK;
    command("\"install\"", "{\"assignment\":\"a3\",\"package\":{\"id\":\"x\"},\"slot-policy\":\"trial\"}");
    TEST_ASSERT(strstr(txLog, "\"result\":\"failed-rolled-back\",\"detail\":\"done\",\"reboot\":false,\"confirmed\":false") != NULL);
    TEST_ASSERT(installCalls == 1U);

    /* Success needing a reboot keeps a pending confirmation and persists it. */
    ack();
    installOutcome = OTA_INSTALL_OK;
    installReboot = 1U;
    command("\"install\"", "{\"assignment\":\"a4\",\"package\":{\"id\":\"x\"}}");
    TEST_ASSERT(strstr(txLog, "\"result\":\"ok\",\"detail\":\"done\",\"reboot\":true,\"confirmed\":false") != NULL);
    TEST_ASSERT(ota.pendingConfirm == 1U);
    TEST_ASSERT(strcmp(persisted, "a4") == 0);
    (void)Ota_GetStats(&ota, &stats);
    TEST_ASSERT((stats.installs == 2U) && (stats.installFailures == 1U));

    /* The confirm command for another assignment is refused. */
    TEST_ASSERT(Ota_HandleCommand(&ota, "\"confirm\"", 9U, "{\"assignment\":\"zzz\"}", 20U) != CORE_E_OK);
    /* The matching confirm sends the final report and clears the state. */
    ack();
    TEST_ASSERT(Ota_HandleCommand(&ota, "\"confirm\"", 9U, "{\"assignment\":\"a4\"}", 20U) == CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"confirmed\":true") != NULL);
    TEST_ASSERT(ota.pendingConfirm == 0U);
    TEST_ASSERT(persisted[0] == '\0');
    /* Nothing pending: confirm is refused. */
    (void)memset(txLog, 0, sizeof(txLog));
    TEST_ASSERT(Ota_HandleCommand(&ota, "\"confirm\"", 9U, "{\"assignment\":\"a4\"}", 20U) != CORE_E_OK);
    TEST_ASSERT(strstr(txLog, "\"confirmed\":true") == NULL);
}

static void ota_reboot_body(void)
{
    Ota_PortType port = ota.port;
    Ota_ConfigType config = ota.config;

    reset();
    /* After a reboot the restored pending confirmation is reported once connected. */
    (void)strcpy(restored, "a7");
    TEST_ASSERT(Ota_Init(&ota, &config, &port, &conn, &crypto) == CORE_E_OK);
    TEST_ASSERT(ota.pendingConfirm == 1U);
    (void)Ota_MainFunction(&ota); /* Connects, nothing reported yet. */
    TEST_ASSERT(strstr(txLog, "\"confirmed\":true") == NULL);
    connectToBackend();
    TEST_ASSERT(strstr(txLog, "\"confirmed\":true") != NULL);
    TEST_ASSERT(ota.pendingConfirm == 0U);
    TEST_ASSERT(persisted[0] == '\0');

    /* A result that cannot be sent at once is flushed later. */
    ack();
    TEST_ASSERT(Conn_SendEvent(&conn, "software-report", "{}") == CORE_E_OK); /* Occupies the slot. */
    installOutcome = OTA_INSTALL_FAILED_PENDING_ROLLBACK;
    command("\"install\"", "{\"assignment\":\"a8\",\"package\":{}}");
    TEST_ASSERT(ota.pendingEvent == OTA_EVENT_INSTALL_RESULT);
    ack(); /* The ack frees the slot and the main function flushes the result. */
    TEST_ASSERT(strstr(txLog, "\"result\":\"failed-pending-rollback\"") != NULL);
    TEST_ASSERT(ota.pendingEvent == OTA_EVENT_NONE);
    TEST_ASSERT(Ota_DeInit(&ota) == CORE_E_OK);
    TEST_ASSERT(Ota_DeInit(NULL) == CORE_E_INVALID_ARG);
}
int test_ota(void)
{
    int failures = Test_RunSuite("ota_init", ota_init_body);
    failures += Test_RunSuite("ota_report", ota_report_body);
    failures += Test_RunSuite("ota_download", ota_download_body);
    failures += Test_RunSuite("ota_install", ota_install_body);
    failures += Test_RunSuite("ota_reboot", ota_reboot_body);
    return failures;
}
