/**
 * @file test_persistency.c
 * @module Test
 * @brief Unit tests of the key-value store.
 * @srs SRS_Persistency_00001, SRS_Persistency_00002, SRS_Persistency_00003, SRS_Persistency_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Log.h"
#include "Persistency.h"
#include "harness.h"
#include "tests.h"

#define PERS_TEST_REGION (PERSISTENCY_BLOCK_MAX * PERSISTENCY_BLOCK_SIZE)

/* RAM backend with fault injection. */
typedef struct
{
    uint8_t data[PERS_TEST_REGION];
    uint32_t tornAt; /* The write at this call index stops after half of its bytes. */
    uint8_t failFlush; /* flush fails when set. */
    uint8_t failErase; /* erase fails when set. */
    uint8_t failRead; /* read fails when set. */
    uint32_t writes;
    uint32_t erases;
} Pers_TestRamType;

static Pers_TestRamType pers_testRam;
static Persistency_Type pers_testStore;

static Core_ErrorType pers_testRead(void * context, uint32_t offset, uint8_t * data, uint32_t length)
{
    Pers_TestRamType * ram = (Pers_TestRamType *)context;
    Core_ErrorType result = CORE_E_OK;

    if ((ram->failRead != 0U) || ((offset + length) > sizeof(ram->data)))
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }
    else
    {
        (void)memcpy(data, &ram->data[offset], length);
    }

    return result;
}

static Core_ErrorType pers_testWrite(void * context, uint32_t offset, const uint8_t * data, uint32_t length)
{
    Pers_TestRamType * ram = (Pers_TestRamType *)context;
    Core_ErrorType result = CORE_E_OK;

    if ((offset + length) > sizeof(ram->data))
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }
    else
    {
        uint32_t count = length;

        ram->writes++;
        if (ram->writes == ram->tornAt)
        {
            count = 19U; /* Power loss after the header: the value is missing. */
        }
        (void)memcpy(&ram->data[offset], data, count);
        if (count != length)
        {
            result = CORE_E_COMMUNICATION_ERROR;
        }
    }

    return result;
}

static Core_ErrorType pers_testErase(void * context, uint32_t offset, uint32_t length)
{
    Pers_TestRamType * ram = (Pers_TestRamType *)context;

    ram->erases++;
    if ((ram->failErase != 0U) || ((offset + length) > sizeof(ram->data)))
    {
        return CORE_E_COMMUNICATION_ERROR;
    }
    (void)memset(&ram->data[offset], 0xFF, length);
    return CORE_E_OK;
}

static Core_ErrorType pers_testFlush(void * context)
{
    return (((Pers_TestRamType *)context)->failFlush != 0U) ? CORE_E_COMMUNICATION_ERROR : CORE_E_OK;
}

static void pers_testPort(Persistency_PortType * port)
{
    port->read = pers_testRead;
    port->write = pers_testWrite;
    port->erase = pers_testErase;
    port->flush = pers_testFlush;
    port->context = &pers_testRam;
    port->size = sizeof(pers_testRam.data);
}

static void pers_testFormat(void)
{
    (void)memset(&pers_testRam, 0xFF, sizeof(pers_testRam.data));
    pers_testRam.tornAt = 0U;
    pers_testRam.failFlush = 0U;
    pers_testRam.failErase = 0U;
    pers_testRam.failRead = 0U;
    pers_testRam.writes = 0U;
    pers_testRam.erases = 0U;
}

static void pers_store_body(void)
{
    Persistency_PortType port;
    uint8_t buffer[PERSISTENCY_VALUE_MAX];
    uint32_t length = 0U;

    pers_testFormat();
    pers_testPort(&port);

    /* Argument checks and a region that is too small. */
    TEST_ASSERT(Persistency_Init(NULL, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_Init(&pers_testStore, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, NULL, 0U) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_GetDamagedCount(&pers_testStore) == 0U);
    port.size = PERS_TEST_REGION - 1U;
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_RESOURCE_UNAVAILABLE);
    pers_testPort(&port);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);

    /* Empty keys, range checks. */
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Persistency_Delete(&pers_testStore, 0U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Persistency_Read(&pers_testStore, PERSISTENCY_KEY_MAX, buffer, sizeof(buffer), &length) ==
                CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, NULL, 1U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, buffer, PERSISTENCY_VALUE_MAX + 1U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_GetWriteCount(NULL) == 0U);
    TEST_ASSERT(Persistency_GetDamagedCount(NULL) == 0U);

    /* Round trip with an empty value and a full value. */
    TEST_ASSERT(Persistency_Write(&pers_testStore, 1U, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 1U, NULL, 0U, &length) == CORE_E_OK);
    TEST_ASSERT(length == 0U);
    (void)memset(buffer, 0xA5U, sizeof(buffer));
    TEST_ASSERT(Persistency_Write(&pers_testStore, 2U, buffer, PERSISTENCY_VALUE_MAX) == CORE_E_OK);
    (void)memset(buffer, 0U, sizeof(buffer));
    TEST_ASSERT(Persistency_Read(&pers_testStore, 2U, buffer, PERSISTENCY_VALUE_MAX - 1U, &length) ==
                CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 2U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == PERSISTENCY_VALUE_MAX);
    TEST_ASSERT(buffer[0] == 0xA5U);
    TEST_ASSERT(buffer[PERSISTENCY_VALUE_MAX - 1U] == 0xA5U);
    TEST_ASSERT(Persistency_GetWriteCount(&pers_testStore) == 2U);

    /* An overwrite releases the old block and keeps the sequence. */
    TEST_ASSERT(Persistency_Write(&pers_testStore, 1U, (const uint8_t *)"second", 6U) == CORE_E_OK);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 1U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 6U);
    TEST_ASSERT(memcmp(buffer, "second", 6U) == 0);
    TEST_ASSERT(pers_testRam.data[0] == 0x00U); /* Magic of the first record cleared. */
    TEST_ASSERT(Persistency_Delete(&pers_testStore, 2U) == CORE_E_OK);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 2U, buffer, sizeof(buffer), &length) == CORE_E_NOT_FOUND);

    /* Re-open: everything is recovered from the records. */
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 1U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 6U);
    TEST_ASSERT(memcmp(buffer, "second", 6U) == 0);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 2U, buffer, sizeof(buffer), &length) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Persistency_GetWriteCount(&pers_testStore) == 0U);

    /* EraseAll empties the region. */
    TEST_ASSERT(Persistency_EraseAll(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_EraseAll(&pers_testStore) == CORE_E_OK);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 1U, buffer, sizeof(buffer), &length) == CORE_E_NOT_FOUND);
    TEST_ASSERT(pers_testRam.erases >= 1U);
}

static void pers_powerfail_body(void)
{
    Persistency_PortType port;
    uint8_t buffer[PERSISTENCY_VALUE_MAX];
    uint32_t length = 0U;

    pers_testFormat();
    pers_testPort(&port);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, (const uint8_t *)"old", 3U) == CORE_E_OK);

    /* The next write is torn: it fails, the old value survives and the damaged
     * record is counted at the next open. */
    pers_testRam.tornAt = pers_testRam.writes + 1U;
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, (const uint8_t *)"new value", 9U) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 3U);
    pers_testRam.tornAt = 0U;
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_GetDamagedCount(&pers_testStore) == 1U);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 3U);
    TEST_ASSERT(memcmp(buffer, "old", 3U) == 0);

    /* The torn block is free again and gets reused. */
    TEST_ASSERT(Persistency_Write(&pers_testStore, 1U, (const uint8_t *)"x", 1U) == CORE_E_OK);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    /* The torn block stays until a write needs the space and erases it. */
    TEST_ASSERT(Persistency_GetDamagedCount(&pers_testStore) == 1U);

    /* A failed flush is reported and the in-memory table keeps the old record;
     * what the backend holds afterwards is up to the backend, so the test only
     * requires the store to open again and read a consistent value. */
    pers_testRam.failFlush = 1U;
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, (const uint8_t *)"zz", 2U) == CORE_E_COMMUNICATION_ERROR);
    pers_testRam.failFlush = 0U;
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 3U);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_GetDamagedCount(&pers_testStore) == 1U);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT((length == 2U) || (length == 3U));

    /* Backend errors are reported, not hidden. */
    pers_testRam.failRead = 1U;
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, (const uint8_t *)"q", 1U) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_COMMUNICATION_ERROR);
    pers_testRam.failRead = 0U;
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    pers_testRam.failErase = 1U;
    TEST_ASSERT(Persistency_EraseAll(&pers_testStore) == CORE_E_COMMUNICATION_ERROR);
    pers_testRam.failErase = 0U;
    TEST_ASSERT(Persistency_EraseAll(&pers_testStore) == CORE_E_OK);
}

static void pers_wear_body(void)
{
    Persistency_PortType port;
    uint8_t buffer[PERSISTENCY_VALUE_MAX];
    uint32_t length = 0U;
    uint32_t round;

    pers_testFormat();
    pers_testPort(&port);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);

    /* Overwriting two keys for more rounds than there are blocks wears the
     * obsolete blocks out and erases them; every value stays readable. */
    for (round = 0U; round < (3U * PERSISTENCY_BLOCK_MAX); round++)
    {
        const uint16_t key = (uint16_t)(round % 2U);
        const uint8_t value = (uint8_t)round;

        TEST_ASSERT(Persistency_Write(&pers_testStore, key, &value, 1U) == CORE_E_OK);
        TEST_ASSERT(Persistency_Read(&pers_testStore, key, buffer, sizeof(buffer), &length) == CORE_E_OK);
        TEST_ASSERT(buffer[0] == value);
    }
    TEST_ASSERT(pers_testRam.erases != 0U);
    TEST_ASSERT(Persistency_Init(&pers_testStore, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_GetDamagedCount(&pers_testStore) == 0U);

    /* When the erase fails and no block is erased the write is refused. */
    pers_testRam.failErase = 1U;
    for (round = 0U; round < (2U * PERSISTENCY_BLOCK_MAX); round++)
    {
        const Core_ErrorType result =
            Persistency_Write(&pers_testStore, 0U, (const uint8_t *)"fill", 4U);

        if (result != CORE_E_OK)
        {
            TEST_ASSERT(result == CORE_E_COMMUNICATION_ERROR);
            break;
        }
    }
    pers_testRam.failErase = 0U;
    TEST_ASSERT(Persistency_Write(&pers_testStore, 0U, (const uint8_t *)"again", 5U) == CORE_E_OK);
    TEST_ASSERT(Persistency_Read(&pers_testStore, 0U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 5U);
}

int test_persistency(void)
{
    return Test_RunSuite("Persistency store", pers_store_body) +
           Test_RunSuite("Persistency power fail", pers_powerfail_body) +
           Test_RunSuite("Persistency wear", pers_wear_body);
}
