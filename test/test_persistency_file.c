/**
 * @file test_persistency_file.c
 * @module Test
 * @brief Tests of the file backend of the key-value store.
 * @srs SRS_Persistency_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "Core_Error.h"
#include "Log.h"
#include "Persistency.h"
#include "Persistency_File.h"
#include "harness.h"
#include "tests.h"

#define PERS_FILE_REGION (PERSISTENCY_BLOCK_MAX * PERSISTENCY_BLOCK_SIZE)
#define PERS_FILE_PATH "/tmp/powertrain_persistency_file_test.bin"

static void pers_file_body(void)
{
    Persistency_FileType file;
    Persistency_PortType port;
    Persistency_Type store;
    uint8_t buffer[PERSISTENCY_VALUE_MAX];
    uint32_t length = 0U;

    (void)unlink(PERS_FILE_PATH);
    TEST_ASSERT(Persistency_FileOpen(NULL, PERS_FILE_PATH, PERS_FILE_REGION) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_FileOpen(&file, NULL, PERS_FILE_REGION) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_FileOpen(&file, PERS_FILE_PATH, PERS_FILE_REGION) == CORE_E_OK);
    TEST_ASSERT(Persistency_FilePort(&file, PERS_FILE_REGION, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_Init(&store, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_GetDamagedCount(&store) == 0U);

    /* Values survive closing the file and opening it again. */
    TEST_ASSERT(Persistency_Write(&store, 0U, (const uint8_t *)"disk", 4U) == CORE_E_OK);
    TEST_ASSERT(Persistency_Write(&store, 3U, (const uint8_t *)"key three", 9U) == CORE_E_OK);
    TEST_ASSERT(Persistency_FileClose(&file) == CORE_E_OK);
    TEST_ASSERT(Persistency_FileClose(&file) == CORE_E_OK); /* Idempotent. */

    TEST_ASSERT(Persistency_FileOpen(&file, PERS_FILE_PATH, PERS_FILE_REGION) == CORE_E_OK);
    TEST_ASSERT(Persistency_FilePort(&file, PERS_FILE_REGION, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_Init(&store, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_GetDamagedCount(&store) == 0U);
    TEST_ASSERT(Persistency_Read(&store, 0U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT((length == 4U) && (memcmp(buffer, "disk", 4U) == 0));
    TEST_ASSERT(Persistency_Read(&store, 3U, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT((length == 9U) && (memcmp(buffer, "key three", 9U) == 0));

    /* The erase is durable too. */
    TEST_ASSERT(Persistency_EraseAll(&store) == CORE_E_OK);
    TEST_ASSERT(Persistency_FileClose(&file) == CORE_E_OK);
    TEST_ASSERT(Persistency_FileOpen(&file, PERS_FILE_PATH, PERS_FILE_REGION) == CORE_E_OK);
    TEST_ASSERT(Persistency_FilePort(&file, PERS_FILE_REGION, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_Init(&store, &port) == CORE_E_OK);
    TEST_ASSERT(Persistency_Read(&store, 0U, buffer, sizeof(buffer), &length) == CORE_E_NOT_FOUND);

    /* Argument checks of the port. */
    TEST_ASSERT(Persistency_FilePort(NULL, PERS_FILE_REGION, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_FilePort(&file, PERS_FILE_REGION, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_FileClose(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Persistency_FileClose(&file) == CORE_E_OK);
    TEST_ASSERT(Persistency_FilePort(&file, PERS_FILE_REGION, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(unlink(PERS_FILE_PATH) == 0);
}

int test_persistency_file(void)
{
    return Test_RunSuite("Persistency file", pers_file_body);
}
