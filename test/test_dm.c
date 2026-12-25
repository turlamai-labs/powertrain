/**
 * @file test_dm.c
 * @module Test
 * @brief Unit tests of the diagnostics on the SoC.
 * @srs SRS_Dm_00001, SRS_Dm_00002, SRS_Dm_00003, SRS_Dm_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Dm.h"
#include "Osal.h"
#include "harness.h"
#include "tests.h"

/** Data identifiers and routines of the tests. */
#define DM_TEST_DID_VERSION 0xF187U
#define DM_TEST_DID_WRITE 0x0201U
#define DM_TEST_DID_MCU 0x0301U
#define DM_TEST_ROUTINE 0x0203U
#define DM_TEST_ROUTINE_SECURE 0x0204U

/** Key of the tests: the seed plus one. */
static uint8_t dmLastSeed[4];

/** Counters of the port callbacks. */
static uint32_t dmForwardCalls;
static uint32_t dmDtcCalls;
static uint32_t dmClearCalls;
static uint32_t dmResetCalls;
static uint8_t dmRoutineRunning;

/**
 * @brief Reads the version.
 * @param did Identifier.
 * @param data Receives the value.
 * @param capacity Bytes available.
 * @param length Bytes written.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_NOT_FOUND.
 */
static Core_ErrorType dmRead(uint16_t did, uint8_t * data, uint32_t capacity, uint32_t * length, void * context)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;

    (void)context;

    if (did == DM_TEST_DID_VERSION)
    {
        data[0] = 1U;
        data[1] = 2U;
        data[2] = 3U;
        *length = 3U;
        result = (capacity >= 3U) ? CORE_E_OK : CORE_E_RESOURCE_UNAVAILABLE;
    }
    else if (did == DM_TEST_DID_WRITE)
    {
        data[0] = 0xAAU;
        *length = 1U;
        result = (capacity >= 1U) ? CORE_E_OK : CORE_E_RESOURCE_UNAVAILABLE;
    }

    return result;
}

/**
 * @brief Writes the test identifier; only the value 0xAA is accepted.
 * @param did Ignored.
 * @param data Value.
 * @param length Bytes.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType dmWrite(uint16_t did, const uint8_t * data, uint32_t length, void * context)
{
    (void)did;
    (void)context;
    return ((length == 1U) && (data[0] == 0xAAU)) ? CORE_E_OK : CORE_E_INVALID_ARG;
}

/**
 * @brief Controls the test routine.
 * @param routineId Ignored.
 * @param control 0x01 start, 0x02 stop, 0x03 result.
 * @param data Ignored.
 * @param length Ignored.
 * @param result Routine status.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_STATE_VIOLATION.
 */
static Core_ErrorType dmRoutine(uint16_t routineId, uint8_t control, const uint8_t * data, uint32_t length,
                                uint8_t * result, void * context)
{
    (void)routineId;
    (void)data;
    (void)length;
    (void)context;
    *result = 0x01U;

    if (control == 0x01U)
    {
        dmRoutineRunning = 1U;
        return CORE_E_OK;
    }

    if (control == 0x03U)
    {
        return CORE_E_OK;
    }

    if ((control == 0x02U) && (dmRoutineRunning != 0U))
    {
        dmRoutineRunning = 0U;
        return CORE_E_OK;
    }

    return CORE_E_STATE_VIOLATION;
}

/**
 * @brief Produces the seed 1 2 3 4.
 * @param level Level.
 * @param seed Receives the seed.
 * @param capacity Bytes available.
 * @param length Bytes written.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_NOT_SUPPORTED.
 */
static Core_ErrorType dmSeed(uint8_t level, uint8_t * seed, uint32_t capacity, uint32_t * length, void * context)
{
    (void)context;

    if (level != 0x01U)
    {
        return CORE_E_NOT_SUPPORTED;
    }

    seed[0] = 1U;
    seed[1] = 2U;
    seed[2] = 3U;
    seed[3] = 4U;
    (void)memcpy(dmLastSeed, seed, 4U);
    *length = 4U;
    return (capacity >= 4U) ? CORE_E_OK : CORE_E_RESOURCE_UNAVAILABLE;
}

/**
 * @brief Checks the key: the seed plus one.
 * @param level Level.
 * @param key Key.
 * @param length Bytes.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_NOT_OK.
 */
static Core_ErrorType dmKey(uint8_t level, const uint8_t * key, uint32_t length, void * context)
{
    uint32_t index;
    uint8_t good = 1U;

    (void)level;
    (void)context;

    if (length != 4U)
    {
        good = 0U;
    }

    for (index = 0U; index < length; index++)
    {
        if (key[index] != (uint8_t)(dmLastSeed[index] + 1U))
        {
            good = 0U;
        }
    }

    return (good != 0U) ? CORE_E_OK : CORE_E_NOT_OK;
}

/**
 * @brief Reports two DTCs.
 * @param statusMask Ignored.
 * @param buffer Receives the records.
 * @param capacity Bytes available.
 * @param length Bytes written.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType dmReadDtcs(uint8_t statusMask, uint8_t * buffer, uint32_t capacity, uint32_t * length,
                                 void * context)
{
    (void)statusMask;
    (void)context;
    dmDtcCalls++;

    if (capacity < 8U)
    {
        *length = 0U;
        return CORE_E_RESOURCE_UNAVAILABLE;
    }

    buffer[0] = 0x12U;
    buffer[1] = 0x34U;
    buffer[2] = 0x56U;
    buffer[3] = 0x2FU;
    buffer[4] = 0x98U;
    buffer[5] = 0xBAU;
    buffer[6] = 0xDCU;
    buffer[7] = 0x01U;
    *length = 8U;
    return CORE_E_OK;
}

/**
 * @brief Clears the DTCs.
 * @param group Ignored.
 * @param statusMask Ignored.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType dmClearDtcs(uint32_t group, uint8_t statusMask, void * context)
{
    (void)group;
    (void)statusMask;
    (void)context;
    dmClearCalls++;
    return CORE_E_OK;
}

/**
 * @brief Forwards to the MCU: the answer of the chassis Dcm is the echo of the request.
 * @param request Request.
 * @param requestLength Bytes.
 * @param response Receives the response.
 * @param capacity Bytes available.
 * @param responseLength Bytes written.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType dmForward(const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                uint32_t capacity, uint32_t * responseLength, void * context)
{
    (void)context;
    dmForwardCalls++;

    if (request[1] != 0x03U)
    {
        return CORE_E_COMMUNICATION_ERROR;
    }

    if (capacity < (requestLength + 1U))
    {
        return CORE_E_RESOURCE_UNAVAILABLE;
    }

    (void)memcpy(response, request, requestLength);
    response[0] = (uint8_t)(request[0] + 0x40U);
    response[requestLength] = 0x5AU;
    *responseLength = requestLength + 1U;
    return CORE_E_OK;
}

/**
 * @brief Schedules a reset.
 * @param resetType Ignored.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType dmReset(uint8_t resetType, void * context)
{
    (void)resetType;
    (void)context;
    dmResetCalls++;
    return CORE_E_OK;
}

/** Data identifiers of the tests. */
static Dm_DidConfigType dmDids[3] = {
    { DM_TEST_DID_VERSION, (uint8_t)DM_TARGET_LOCAL, 0U, 0U, 0U, dmRead, NULL },
    { DM_TEST_DID_WRITE, (uint8_t)DM_TARGET_LOCAL, DM_SESSION_EXTENDED_BIT, DM_SESSION_EXTENDED_BIT, 1U, dmRead, dmWrite },
    { DM_TEST_DID_MCU, (uint8_t)DM_TARGET_CHASSIS, 0U, 0U, 0U, NULL, NULL }
};

/** Routines of the tests. */
static const Dm_RoutineConfigType dmRoutines[2] = {
    { DM_TEST_ROUTINE, (uint8_t)DM_TARGET_LOCAL, 0U, 0U, dmRoutine },
    { DM_TEST_ROUTINE_SECURE, (uint8_t)DM_TARGET_LOCAL, DM_SESSION_EXTENDED_BIT, 1U, dmRoutine }
};

/** Port of the tests. */
static const Dm_PortType dmPort = { dmSeed, dmKey, dmReadDtcs, dmClearDtcs, dmForward, dmReset, NULL };

/**
 * @brief Builds the configuration of the tests.
 * @param config Receives the configuration.
 */
static void dmBuildConfig(Dm_ConfigType * config)
{
    (void)memset(config, 0, sizeof(*config));
    config->dids = dmDids;
    config->didCount = 3U;
    config->routines = dmRoutines;
    config->routineCount = 2U;
    config->s3TimeoutMs = 50U;
    config->securityAttempts = 3U;
    config->sourceAddress = 0x0E00U;
    config->protocolVersion = 0x02U;
}

static void dm_init_body(void)
{
    Dm_Type dm;
    Dm_Type *nullDm = NULL;
    Dm_ConfigType config;
    Dm_PortType port = dmPort;
    uint32_t responseLength = 0U;
    uint8_t response[64];
    Dm_SessionType session = DM_SESSION_EXTENDED;
    Dm_SecurityStateType security = DM_SECURITY_UNLOCKED;
    uint32_t requests = 0U;
    uint32_t nrcs = 0U;

    dmBuildConfig(&config);
    port.seed = NULL;
    TEST_ASSERT(Dm_Init(&dm, &config, &port) == CORE_E_INVALID_ARG);
    port.seed = dmSeed;
    TEST_ASSERT(Dm_Init(nullDm, &config, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dm_Init(&dm, NULL, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dm_Init(&dm, &config, NULL) == CORE_E_INVALID_ARG);
    port.forward = NULL;
    TEST_ASSERT(Dm_Init(&dm, &config, &port) == CORE_E_INVALID_ARG);
    port.forward = dmForward;
    config.didCount = DM_DID_MAX + 1U;
    TEST_ASSERT(Dm_Init(&dm, &config, &port) == CORE_E_OUT_OF_RANGE);
    config.didCount = 3U;
    /* A duplicate identifier is refused; the table is restored afterwards. */
    dmDids[0].did = DM_TEST_DID_WRITE;
    TEST_ASSERT(Dm_Init(&dm, &config, &port) == CORE_E_RESOURCE_UNAVAILABLE);
    dmDids[0].did = DM_TEST_DID_VERSION;

    TEST_ASSERT(Dm_Init(&dm, &config, &port) == CORE_E_OK);
    TEST_ASSERT(Dm_GetStatus(&dm, &session, &security, &requests, &nrcs) == CORE_E_OK);
    TEST_ASSERT(session == DM_SESSION_DEFAULT);
    TEST_ASSERT(security == DM_SECURITY_LOCKED);
    TEST_ASSERT((requests == 0U) && (nrcs == 0U));
    TEST_ASSERT(Dm_GetStatus(NULL, &session, NULL, NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dm_MainFunction(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dm_MainFunction(&dm) == CORE_E_OK);

    /* Unknown service and malformed requests produce negative responses. */
    {
        const uint8_t unknown[2] = { 0x3DU, 0x00U };
        const uint8_t shortSession[1] = { 0x10U };
        const uint8_t badSub[2] = { 0x10U, 0x05U };
        TEST_ASSERT(Dm_HandleRequest(&dm, unknown, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
        TEST_ASSERT((responseLength == 3U) && (response[0] == 0x7FU) && (response[1] == 0x3DU)
                    && (response[2] == DM_NRC_SERVICE_NOT_SUPPORTED));
        TEST_ASSERT(Dm_HandleRequest(&dm, shortSession, 1U, response, sizeof(response), &responseLength) == CORE_E_OK);
        TEST_ASSERT(response[2] == DM_NRC_INCORRECT_MESSAGE_LENGTH);
        TEST_ASSERT(Dm_HandleRequest(&dm, badSub, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
        TEST_ASSERT(response[2] == DM_NRC_SUB_FUNCTION_NOT_SUPPORTED);
        TEST_ASSERT(Dm_HandleRequest(NULL, badSub, 2U, response, sizeof(response), &responseLength) == CORE_E_INVALID_ARG);
        TEST_ASSERT(Dm_HandleRequest(&dm, NULL, 2U, response, sizeof(response), &responseLength) == CORE_E_INVALID_ARG);
        TEST_ASSERT(Dm_HandleRequest(&dm, badSub, 0U, response, sizeof(response), &responseLength) == CORE_E_INVALID_ARG);
        TEST_ASSERT(Dm_HandleRequest(&dm, badSub, 2U, response, sizeof(response), NULL) == CORE_E_INVALID_ARG);
        TEST_ASSERT(Dm_HandleRequest(&dm, badSub, 2U, response, 2U, &responseLength) == CORE_E_RESOURCE_UNAVAILABLE);
    }

    TEST_ASSERT(Dm_GetStatus(&dm, &session, &security, &requests, &nrcs) == CORE_E_OK);
    TEST_ASSERT((requests == 3U) && (nrcs == 3U));
}

static void dm_session_body(void)
{
    Dm_Type dm;
    Dm_ConfigType config;
    uint32_t responseLength = 0U;
    uint8_t response[64];
    Dm_SessionType session;
    Dm_SecurityStateType security;
    const uint8_t extended[2] = { 0x10U, 0x03U };
    const uint8_t programming[2] = { 0x10U, 0x02U };
    const uint8_t testerPresent[2] = { 0x3EU, 0x80U };
    const uint8_t testerPresentLoud[2] = { 0x3EU, 0x00U };

    dmBuildConfig(&config);
    TEST_ASSERT(Dm_Init(&dm, &config, &dmPort) == CORE_E_OK);

    /* Extended session; the programming session needs security access. */
    TEST_ASSERT(Dm_HandleRequest(&dm, extended, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 6U) && (response[0] == 0x50U) && (response[1] == 0x03U));
    TEST_ASSERT(Dm_GetStatus(&dm, &session, NULL, NULL, NULL) == CORE_E_OK);
    TEST_ASSERT(session == DM_SESSION_EXTENDED);
    TEST_ASSERT(Dm_HandleRequest(&dm, programming, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((response[0] == 0x7FU) && (response[2] == DM_NRC_SECURITY_ACCESS_DENIED));

    /* Tester present with and without suppression. */
    TEST_ASSERT(Dm_HandleRequest(&dm, testerPresent, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(responseLength == 0U);
    TEST_ASSERT(Dm_HandleRequest(&dm, testerPresentLoud, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 2U) && (response[0] == 0x7EU));

    /* The S3 timeout returns the server to the default session. */
    (void)Osal_SleepMs(60U);
    TEST_ASSERT(Dm_MainFunction(&dm) == CORE_E_OK);
    TEST_ASSERT(Dm_GetStatus(&dm, &session, &security, NULL, NULL) == CORE_E_OK);
    TEST_ASSERT(session == DM_SESSION_DEFAULT);
    TEST_ASSERT(security == DM_SECURITY_LOCKED);
}

static void dm_security_body(void)
{
    Dm_Type dm;
    Dm_ConfigType config;
    uint32_t responseLength = 0U;
    uint8_t response[64];
    const uint8_t extended[2] = { 0x10U, 0x03U };
    const uint8_t seedRequest[2] = { 0x27U, 0x01U };
    const uint8_t badLevel[2] = { 0x27U, 0x03U };
    const uint8_t keyRequest[6] = { 0x27U, 0x02U, 2U, 3U, 4U, 5U };
    const uint8_t wrongKey[6] = { 0x27U, 0x02U, 9U, 9U, 9U, 9U };
    const uint8_t writeBad[4] = { 0x2EU, 0x02U, 0x01U, 0x55U };
    const uint8_t writeGood[4] = { 0x2EU, 0x02U, 0x01U, 0xAAU };
    const uint8_t readWrite[3] = { 0x22U, 0x02U, 0x01U };
    Dm_SecurityStateType security;

    dmBuildConfig(&config);
    TEST_ASSERT(Dm_Init(&dm, &config, &dmPort) == CORE_E_OK);
    TEST_ASSERT(Dm_HandleRequest(&dm, extended, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);

    /* A key without a seed is a sequence error; an unknown level is rejected. */
    TEST_ASSERT(Dm_HandleRequest(&dm, keyRequest, 6U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_REQUEST_SEQUENCE_ERROR);
    TEST_ASSERT(Dm_HandleRequest(&dm, badLevel, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_SUB_FUNCTION_NOT_SUPPORTED);

    /* Writing needs security access. */
    TEST_ASSERT(Dm_HandleRequest(&dm, writeBad, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_SECURITY_ACCESS_DENIED);

    /* Seed, wrong key, then the right key. */
    TEST_ASSERT(Dm_HandleRequest(&dm, seedRequest, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 6U) && (response[0] == 0x67U) && (response[2] == 1U) && (response[5] == 4U));
    TEST_ASSERT(Dm_HandleRequest(&dm, wrongKey, 6U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_INVALID_KEY);
    TEST_ASSERT(Dm_HandleRequest(&dm, keyRequest, 6U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_REQUEST_SEQUENCE_ERROR);
    TEST_ASSERT(Dm_HandleRequest(&dm, seedRequest, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(Dm_HandleRequest(&dm, keyRequest, 6U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 2U) && (response[0] == 0x67U));
    TEST_ASSERT(Dm_GetStatus(&dm, NULL, &security, NULL, NULL) == CORE_E_OK);
    TEST_ASSERT(security == DM_SECURITY_UNLOCKED);

    /* Unlocked: the seed request answers with the zero seed; the write passes. */
    TEST_ASSERT(Dm_HandleRequest(&dm, seedRequest, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 4U) && (response[2] == 0U) && (response[3] == 0U));
    TEST_ASSERT(Dm_HandleRequest(&dm, writeBad, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_REQUEST_OUT_OF_RANGE);
    TEST_ASSERT(Dm_HandleRequest(&dm, writeGood, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 3U) && (response[0] == 0x6EU));
    TEST_ASSERT(Dm_HandleRequest(&dm, readWrite, 3U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((response[0] == 0x62U) && (responseLength == 4U));

    /* Too many wrong keys lock the server out. */
    TEST_ASSERT(Dm_Init(&dm, &config, &dmPort) == CORE_E_OK);
    TEST_ASSERT(Dm_HandleRequest(&dm, extended, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    for (uint32_t attempt = 0U; attempt < 3U; attempt++)
    {
        TEST_ASSERT(Dm_HandleRequest(&dm, seedRequest, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
        TEST_ASSERT(Dm_HandleRequest(&dm, wrongKey, 6U, response, sizeof(response), &responseLength) == CORE_E_OK);
    }

    TEST_ASSERT(response[2] == DM_NRC_EXCEED_NUMBER_OF_ATTEMPTS);
    TEST_ASSERT(Dm_HandleRequest(&dm, seedRequest, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_EXCEED_NUMBER_OF_ATTEMPTS);
}

static void dm_data_body(void)
{
    Dm_Type dm;
    Dm_ConfigType config;
    uint32_t responseLength = 0U;
    uint8_t response[64];
    const uint8_t extended[2] = { 0x10U, 0x03U };
    const uint8_t readVersion[3] = { 0x22U, 0xF1U, 0x87U };
    const uint8_t readUnknown[3] = { 0x22U, 0x00U, 0x01U };
    const uint8_t readShort[2] = { 0x22U, 0xF1U };
    const uint8_t readMcu[3] = { 0x22U, 0x03U, 0x01U };
    const uint8_t readDtcs[3] = { 0x19U, 0x02U, 0x08U };
    const uint8_t readDtcsBad[3] = { 0x19U, 0x01U, 0x08U };
    const uint8_t clearAll[1] = { 0x14U };
    const uint8_t clearGroup[4] = { 0x14U, 0x12U, 0x34U, 0x56U };
    const uint8_t reset[2] = { 0x11U, 0x01U };
    const uint8_t startRoutine[4] = { 0x31U, 0x01U, 0x02U, 0x03U };
    const uint8_t stopRoutine[4] = { 0x31U, 0x02U, 0x02U, 0x03U };
    const uint8_t resultRoutine[4] = { 0x31U, 0x03U, 0x02U, 0x03U };
    const uint8_t unknownRoutine[4] = { 0x31U, 0x01U, 0x09U, 0x09U };
    const uint8_t secureRoutine[4] = { 0x31U, 0x01U, 0x02U, 0x04U };

    dmBuildConfig(&config);
    TEST_ASSERT(Dm_Init(&dm, &config, &dmPort) == CORE_E_OK);
    dmForwardCalls = 0U;
    dmDtcCalls = 0U;
    dmClearCalls = 0U;
    dmResetCalls = 0U;

    /* Reading a local DID and rejecting malformed or unknown requests. */
    TEST_ASSERT(Dm_HandleRequest(&dm, readVersion, 3U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 6U) && (response[0] == 0x62U) && (response[1] == 0xF1U) && (response[5] == 3U));
    TEST_ASSERT(Dm_HandleRequest(&dm, readUnknown, 3U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_REQUEST_OUT_OF_RANGE);
    TEST_ASSERT(Dm_HandleRequest(&dm, readShort, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_INCORRECT_MESSAGE_LENGTH);

    /* Reading a DID of the MCU forwards the request to the chassis Dcm. */
    TEST_ASSERT(Dm_HandleRequest(&dm, readMcu, 3U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((dmForwardCalls == 1U) && (responseLength == 4U) && (response[0] == 0x62U) && (response[3] == 0x5AU));

    /* DTCs: report by status mask, unsupported sub-function, clear all and a group. */
    TEST_ASSERT(Dm_HandleRequest(&dm, readDtcs, 3U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 11U) && (response[0] == 0x59U) && (response[1] == 0x02U) && (response[5] == 0x56U));
    TEST_ASSERT(dmDtcCalls == 1U);
    TEST_ASSERT(Dm_HandleRequest(&dm, readDtcsBad, 3U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_SUB_FUNCTION_NOT_SUPPORTED);
    TEST_ASSERT(Dm_HandleRequest(&dm, clearAll, 1U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 1U) && (response[0] == 0x54U));
    TEST_ASSERT(Dm_HandleRequest(&dm, clearGroup, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[0] == 0x54U);
    TEST_ASSERT(dmClearCalls == 2U);

    /* ECU reset through the port. */
    TEST_ASSERT(Dm_HandleRequest(&dm, reset, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((response[0] == 0x51U) && (response[1] == 0x01U) && (dmResetCalls == 1U));

    /* Routine control: start, result, stop, then a stop that is a state violation. */
    dmRoutineRunning = 0U;
    TEST_ASSERT(Dm_HandleRequest(&dm, stopRoutine, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_CONDITIONS_NOT_CORRECT);
    TEST_ASSERT(Dm_HandleRequest(&dm, startRoutine, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((response[0] == 0x71U) && (responseLength == 4U));
    TEST_ASSERT(Dm_HandleRequest(&dm, resultRoutine, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT((responseLength == 5U) && (response[4] == 0x01U));
    TEST_ASSERT(Dm_HandleRequest(&dm, stopRoutine, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[0] == 0x71U);
    TEST_ASSERT(Dm_HandleRequest(&dm, unknownRoutine, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_REQUEST_OUT_OF_RANGE);

    /* A routine that needs security access is refused while locked. */
    TEST_ASSERT(Dm_HandleRequest(&dm, extended, 2U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(Dm_HandleRequest(&dm, secureRoutine, 4U, response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(response[2] == DM_NRC_SECURITY_ACCESS_DENIED);
}

static void dm_doip_body(void)
{
    Dm_Type dm;
    Dm_ConfigType config;
    uint32_t responseLength = 0U;
    uint8_t response[64];
    uint8_t pdu[DM_DOIP_HEADER + 4U + 3U] = {
        0x02U, 0xFDU, 0x80U, 0x01U, 0x00U, 0x00U, 0x00U, 0x07U, /* Version, inverse, type, length. */
        0x0EU, 0x80U, 0x0EU, 0x00U, /* Source (tester), target (this SoC). */
        0x22U, 0xF1U, 0x87U
    };

    dmBuildConfig(&config);
    TEST_ASSERT(Dm_Init(&dm, &config, &dmPort) == CORE_E_OK);

    TEST_ASSERT(Dm_DoipReceive(NULL, pdu, sizeof(pdu), response, sizeof(response), &responseLength) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dm_DoipReceive(&dm, pdu, 4U, response, sizeof(response), &responseLength) == CORE_E_INVALID_ARG);

    /* Wrong version, wrong target and wrong payload type are refused. */
    pdu[0] = 0x03U;
    TEST_ASSERT(Dm_DoipReceive(&dm, pdu, sizeof(pdu), response, sizeof(response), &responseLength) == CORE_E_NOT_ALLOWED);
    pdu[0] = 0x02U;
    pdu[10] = 0x0FU;
    TEST_ASSERT(Dm_DoipReceive(&dm, pdu, sizeof(pdu), response, sizeof(response), &responseLength) == CORE_E_NOT_ALLOWED);
    pdu[10] = 0x0EU;
    pdu[3] = 0x00U;
    TEST_ASSERT(Dm_DoipReceive(&dm, pdu, sizeof(pdu), response, sizeof(response), &responseLength) == CORE_E_NOT_SUPPORTED);
    pdu[3] = 0x01U;
    pdu[7] = 0x06U;
    TEST_ASSERT(Dm_DoipReceive(&dm, pdu, sizeof(pdu), response, sizeof(response), &responseLength) == CORE_E_INVALID_ARG);
    pdu[7] = 0x07U;

    /* The request runs and the answer is wrapped into 0x8002. */
    TEST_ASSERT(Dm_DoipReceive(&dm, pdu, sizeof(pdu), response, sizeof(response), &responseLength) == CORE_E_OK);
    TEST_ASSERT(responseLength == (DM_DOIP_HEADER + 4U + 6U));
    TEST_ASSERT((response[0] == 0x02U) && (response[1] == 0xFDU) && (response[2] == 0x80U) && (response[3] == 0x02U));
    TEST_ASSERT((response[7] == 10U) && (response[8] == 0x0EU) && (response[9] == 0x00U) && (response[10] == 0x0EU)
                && (response[11] == 0x80U));
    TEST_ASSERT(response[12] == 0x62U);
    TEST_ASSERT(Dm_DoipReceive(&dm, pdu, sizeof(pdu), response, DM_DOIP_HEADER + 4U, &responseLength) == CORE_E_RESOURCE_UNAVAILABLE);
}

int test_dm(void)
{
    int failures = Test_RunSuite("dm_init", dm_init_body);
    failures += Test_RunSuite("dm_session", dm_session_body);
    failures += Test_RunSuite("dm_security", dm_security_body);
    failures += Test_RunSuite("dm_data", dm_data_body);
    failures += Test_RunSuite("dm_doip", dm_doip_body);
    return failures;
}
