/**
 * @file test_e2e.c
 * @module Test
 * @brief Unit tests of the end-to-end protection.
 * @srs SRS_E2E_00001, SRS_E2E_00002, SRS_E2E_00003, SRS_E2E_00004, SRS_E2E_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Crc.h"
#include "E2E.h"
#include "harness.h"
#include "tests.h"

/** Length of the messages in the tests. */
#define E2E_TEST_LENGTH 16U

static void e2e_p01_body(void)
{
    E2E_P01StateType tx;
    E2E_P01StateType rx;
    E2E_P01ConfigType config;
    uint8_t data[E2E_TEST_LENGTH];
    uint8_t copy[E2E_TEST_LENGTH];
    E2E_CheckStatusType status;
    uint32_t index;

    (void)memset(&tx, 0, sizeof(tx));
    (void)memset(&rx, 0, sizeof(rx));
    (void)memset(&config, 0, sizeof(config));
    (void)memset(data, 0x5A, sizeof(data));
    config.dataId = 0x1234U;
    config.dataIdMode = (uint8_t)E2E_P01_DATAID_BOTH;
    config.crcOffset = 0U;
    config.counterOffset = 1U;
    config.maxDeltaCounter = 2U;
    config.dataLength = E2E_TEST_LENGTH;
    rx.counter = 14U; /* The receiver starts behind the first counter. */

    TEST_ASSERT(E2E_P01Protect(NULL, &config, data) == CORE_E_INVALID_ARG);
    TEST_ASSERT(E2E_P01Protect(&tx, NULL, data) == CORE_E_INVALID_ARG);
    TEST_ASSERT(E2E_P01Protect(&tx, &config, NULL) == CORE_E_INVALID_ARG);
    config.dataIdMode = 9U;
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_INVALID_ARG);
    config.dataIdMode = (uint8_t)E2E_P01_DATAID_BOTH;
    config.crcOffset = E2E_TEST_LENGTH;
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OUT_OF_RANGE);
    config.crcOffset = 0U;

    /* Protect and check agree; the counter runs 0..14 and wraps. */
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT((data[1] & 0x0FU) == 0U);
    TEST_ASSERT(tx.counter == 1U);
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_OK);
    TEST_ASSERT(rx.counter == 0U);

    for (index = 0U; index < 20U; index++)
    {
        TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
        TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
        TEST_ASSERT(status == E2E_E_OK);
    }

    TEST_ASSERT(tx.counter == 6U); /* 1 + 20 = 21, 21 mod 15 */
    TEST_ASSERT(rx.counter == 5U);

    /* A repetition is detected; a lost message is reported; a jump is a synchronization error. */
    (void)memcpy(copy, data, sizeof(data));
    TEST_ASSERT(E2E_P01Check(&rx, &config, copy, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_REPEATED);
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_OKSOMELOST);
    (void)memset(&tx, 0, sizeof(tx));
    (void)memset(&rx, 0, sizeof(rx));
    (void)rx;
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    (void)memset(&tx, 0, sizeof(tx));
    tx.counter = 10U;
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_SYNCERR);

    /* A corrupted byte is rejected. */
    data[5] ^= 0x01U;
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_WRONGCRC);

    /* Every data identifier mode protects and checks. */
    config.dataIdMode = (uint8_t)E2E_P01_DATAID_LOW;
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
    config.dataIdMode = (uint8_t)E2E_P01_DATAID_ALT;
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
    config.dataIdMode = (uint8_t)E2E_P01_DATAID_NIBBLE;
    config.dataId = 0x0A5BU;
    TEST_ASSERT(E2E_P01Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT((data[1] & 0xF0U) == 0xA0U);
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status != E2E_E_WRONGCRC);
    TEST_ASSERT(E2E_P01Check(&rx, &config, data, NULL) == CORE_E_INVALID_ARG);
}

static void e2e_p02_body(void)
{
    E2E_P02StateType tx;
    E2E_P02StateType rx;
    E2E_P02ConfigType config;
    uint8_t data[8];
    E2E_CheckStatusType status;
    uint8_t index;

    (void)memset(&tx, 0, sizeof(tx));
    (void)memset(&rx, 0, sizeof(rx));
    (void)memset(&config, 0, sizeof(config));
    (void)memset(data, 0x11, sizeof(data));
    for (index = 0U; index < E2E_P02_DATA_ID_LIST_SIZE; index++)
    {
        config.dataIdList[index] = (uint8_t)(0x40U + index);
    }

    config.crcOffset = 0U;
    config.counterOffset = 1U;
    config.maxDeltaCounter = 1U;
    config.dataLength = 8U;
    rx.counter = 15U;

    TEST_ASSERT(E2E_P02Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(data[1] == 0U);
    TEST_ASSERT(E2E_P02Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_OK);

    for (index = 0U; index < 16U; index++)
    {
        TEST_ASSERT(E2E_P02Protect(&tx, &config, data) == CORE_E_OK);
        TEST_ASSERT(E2E_P02Check(&rx, &config, data, &status) == CORE_E_OK);
        TEST_ASSERT(status == E2E_E_OK);
    }

    TEST_ASSERT(tx.counter == 1U);
    data[3] ^= 0x80U;
    TEST_ASSERT(E2E_P02Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_WRONGCRC);
    TEST_ASSERT(E2E_P02Protect(NULL, &config, data) == CORE_E_INVALID_ARG);
    config.counterOffset = 8U;
    TEST_ASSERT(E2E_P02Protect(&tx, &config, data) == CORE_E_OUT_OF_RANGE);
}

static void e2e_p04_body(void)
{
    E2E_P04StateType tx;
    E2E_P04StateType rx;
    E2E_P04ConfigType config;
    uint8_t data[12];
    E2E_CheckStatusType status;
    uint32_t crc;

    (void)memset(&tx, 0, sizeof(tx));
    (void)memset(&rx, 0, sizeof(rx));
    (void)memset(&config, 0, sizeof(config));
    (void)memset(data, 0x22, sizeof(data));
    config.dataId = 0xDEADBEEFUL;
    config.maxDeltaCounter = 2U;
    config.dataLength = 12U;
    rx.counter = 0xFFFFU;

    TEST_ASSERT(E2E_P04Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(data[0] == 0U);
    TEST_ASSERT(data[1] == 12U);
    TEST_ASSERT(data[2] == 0U);
    TEST_ASSERT(data[3] == 0U);
    crc = ((uint32_t)data[4] << 24) | ((uint32_t)data[5] << 16) | ((uint32_t)data[6] << 8) | data[7];
    TEST_ASSERT(crc != 0U);
    TEST_ASSERT(tx.counter == 1U);
    TEST_ASSERT(E2E_P04Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_OK);
    TEST_ASSERT(rx.counter == 0U);

    TEST_ASSERT(E2E_P04Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_REPEATED);
    data[9] ^= 0x01U;
    TEST_ASSERT(E2E_P04Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_WRONGCRC);
    (void)memset(data, 0x22, sizeof(data));
    TEST_ASSERT(E2E_P04Protect(&tx, &config, data) == CORE_E_OK);
    data[0] = 0U;
    data[1] = 11U;
    TEST_ASSERT(E2E_P04Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_WRONGCRC);
    config.dataLength = 8U;
    rx.counter = 15U;
    TEST_ASSERT(E2E_P04Protect(&tx, &config, data) == CORE_E_INVALID_ARG);
}

static void e2e_p05_body(void)
{
    E2E_P05StateType tx;
    E2E_P05StateType rx;
    E2E_P05ConfigType config;
    uint8_t data[10];
    E2E_CheckStatusType status;

    (void)memset(&tx, 0, sizeof(tx));
    (void)memset(&rx, 0, sizeof(rx));
    (void)memset(&config, 0, sizeof(config));
    (void)memset(data, 0x33, sizeof(data));
    config.dataId = 0x00AAU;
    config.crcOffset = 0U;
    config.counterOffset = 2U;
    config.maxDeltaCounter = 1U;
    config.dataLength = 10U;
    rx.counter = 0xFFU;

    TEST_ASSERT(E2E_P05Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(data[2] == 0U);
    TEST_ASSERT(E2E_P05Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_OK);
    TEST_ASSERT(E2E_P05Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_REPEATED);
    TEST_ASSERT(E2E_P05Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(E2E_P05Protect(&tx, &config, data) == CORE_E_OK);
    TEST_ASSERT(E2E_P05Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_SYNCERR);
    data[7] ^= 0x01U;
    TEST_ASSERT(E2E_P05Check(&rx, &config, data, &status) == CORE_E_OK);
    TEST_ASSERT(status == E2E_E_WRONGCRC);
    config.counterOffset = 0U;
    TEST_ASSERT(E2E_P05Protect(&tx, &config, data) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(E2E_P05Check(&rx, &config, data, NULL) == CORE_E_INVALID_ARG);
}

int test_e2e(void)
{
    int failures = Test_RunSuite("e2e_p01", e2e_p01_body);
    failures += Test_RunSuite("e2e_p02", e2e_p02_body);
    failures += Test_RunSuite("e2e_p04", e2e_p04_body);
    failures += Test_RunSuite("e2e_p05", e2e_p05_body);
    return failures;
}
