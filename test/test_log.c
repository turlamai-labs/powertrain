/**
 * @file test_log.c
 * @module Test
 * @brief Unit tests of the logging service.
 * @srs SRS_Log_00001, SRS_Log_00002, SRS_Log_00003, SRS_Log_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stddef.h>
#include <string.h>

#include "Core_Error.h"
#include "Log.h"
#include "harness.h"
#include "tests.h"

#define LOG_TEST_BUFFER_SIZE 512U

/* Captured entries of the sink. */
static char log_testBuffer[LOG_TEST_BUFFER_SIZE];
static uint32_t log_testWriteCount;
static Core_ErrorType log_testWriteResult = CORE_E_OK;

/**
 * @brief Sink of the tests: appends the entry to the buffer.
 * @param text Entry text.
 * @param length Number of characters.
 * @return The configured result.
 */
static Core_ErrorType log_testWrite(const char *text, uint32_t length)
{
    if ((log_testWriteCount + length) < LOG_TEST_BUFFER_SIZE)
    {
        (void)memcpy(&log_testBuffer[log_testWriteCount], text, (size_t)length);
        log_testWriteCount += length;
    }
    log_testBuffer[log_testWriteCount] = '\0';

    return log_testWriteResult;
}

/**
 *  Tells whether the buffer contains the text.
 *  buffer Entry text captured by the sink.
 *  text Text to find.
 *  1 when found, 0 otherwise.
 */
static uint8_t log_testContains(const char *buffer, const char *text)
{
    uint8_t found = 0U;
    size_t textLength = strlen(text);
    size_t index;

    for (index = 0U; (buffer[index] != '\0') && (found == 0U); index++)
    {
        if ((strlen(&buffer[index]) >= textLength) && (strncmp(&buffer[index], text, textLength) == 0))
        {
            found = 1U;
        }
    }

    return found;
}

static const Log_ConfigType log_testConfig =
{
    log_testWrite,
    LOG_LEVEL_INFO,
    { "exec", "sm", "app" }
};

static void log_reset(void)
{
    log_testWriteCount = 0U;
    log_testBuffer[0] = '\0';
    log_testWriteResult = CORE_E_OK;
}

static void log_uninitialized_body(void)
{
    TEST_ASSERT(Log_Write(LOG_LEVEL_ERROR, LOG_MODULE_EXEC, "x") == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Log_SetModuleLevel(LOG_MODULE_EXEC, LOG_LEVEL_DEBUG) == CORE_E_NOT_INITIALIZED);
}

static void log_init_body(void)
{
    Log_ConfigType bad = log_testConfig;

    log_reset();
    TEST_ASSERT(Log_Init(NULL) == CORE_E_INVALID_ARG);
    bad.write = NULL;
    TEST_ASSERT(Log_Init(&bad) == CORE_E_INVALID_ARG);
    bad = log_testConfig;
    bad.moduleNames[LOG_MODULE_APP] = NULL;
    TEST_ASSERT(Log_Init(&bad) == CORE_E_INVALID_ARG);
    bad = log_testConfig;
    bad.defaultLevel = (Log_LevelType)99;
    TEST_ASSERT(Log_Init(&bad) == CORE_E_INVALID_ARG);

    TEST_ASSERT(Log_Init(&log_testConfig) == CORE_E_OK);
}

/* Entries below the default level are dropped; the others reach the sink. */
static void log_filter_body(void)
{
    log_reset();
    TEST_ASSERT(Log_Write(LOG_LEVEL_DEBUG, LOG_MODULE_EXEC, "dropped %d", 1) == CORE_E_OK);
    TEST_ASSERT(log_testWriteCount == 0U);

    TEST_ASSERT(Log_Write(LOG_LEVEL_INFO, LOG_MODULE_EXEC, "kept %d", 2) == CORE_E_OK);
    TEST_ASSERT(log_testWriteCount > 0U);
    TEST_ASSERT(log_testContains(log_testBuffer, "INFO exec: kept 2") != 0U);
    TEST_ASSERT(strncmp(log_testBuffer, "[", 1U) == 0);
}

/* A module level overrides the default level for one module only. */
static void log_module_level_body(void)
{
    log_reset();
    TEST_ASSERT(Log_SetModuleLevel(LOG_MODULE_SM, LOG_LEVEL_DEBUG) == CORE_E_OK);
    TEST_ASSERT(Log_Write(LOG_LEVEL_DEBUG, LOG_MODULE_SM, "sm debug") == CORE_E_OK);
    TEST_ASSERT(Log_Write(LOG_LEVEL_DEBUG, LOG_MODULE_EXEC, "exec debug") == CORE_E_OK);
    TEST_ASSERT(log_testContains(log_testBuffer, "sm debug") != 0U);
    TEST_ASSERT(log_testContains(log_testBuffer, "exec debug") == 0U);

    TEST_ASSERT(Log_SetModuleLevel(LOG_MODULE_SM, (Log_LevelType)99) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Log_SetModuleLevel(LOG_MODULE_COUNT, LOG_LEVEL_INFO) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Log_SetModuleLevel(LOG_MODULE_SM, LOG_LEVEL_INFO) == CORE_E_OK);
}

/* Arguments, module names and levels are formatted into the entry. */
static void log_format_body(void)
{
    log_reset();
    TEST_ASSERT(Log_Write(LOG_LEVEL_WARN, LOG_MODULE_APP, "code=%u text=%s", 7U, "x") == CORE_E_OK);
    TEST_ASSERT(log_testContains(log_testBuffer, "] WARN app: code=7 text=x") != 0U);

    TEST_ASSERT(Log_Write(LOG_LEVEL_FATAL, LOG_MODULE_EXEC, "fatal") == CORE_E_OK);
    TEST_ASSERT(log_testContains(log_testBuffer, "FATAL exec: fatal") != 0U);

    TEST_ASSERT(strcmp(Log_GetLevelName(LOG_LEVEL_VERBOSE), "VERBOSE") == 0);
    TEST_ASSERT(strcmp(Log_GetLevelName((Log_LevelType)42), "UNKNOWN") == 0);
}

/* A long message is cut at the entry length and never overflows the buffer. */
static void log_truncate_body(void)
{
    const char *longText =
        "0123456789012345678901234567890123456789012345678901234567890123456789"
        "0123456789012345678901234567890123456789012345678901234567890123456789"
        "0123456789012345678901234567890123456789012345678901234567890123456789"
        "0123456789012345678901234567890123456789012345678901234567890123456789";

    log_reset();
    TEST_ASSERT(Log_Write(LOG_LEVEL_INFO, LOG_MODULE_APP, "%s", longText) == CORE_E_OK);
    TEST_ASSERT(log_testWriteCount < LOG_ENTRY_MAX_LENGTH);
    TEST_ASSERT(log_testContains(log_testBuffer, "INFO app: 0123456789") != 0U);
}

/* Invalid arguments and a failing sink are reported. */
static void log_invalid_body(void)
{
    log_reset();
    TEST_ASSERT(Log_Write((Log_LevelType)9, LOG_MODULE_EXEC, "x") == CORE_E_INVALID_ARG);
    TEST_ASSERT(Log_Write(LOG_LEVEL_INFO, LOG_MODULE_COUNT, "x") == CORE_E_INVALID_ARG);
    TEST_ASSERT(Log_Write(LOG_LEVEL_INFO, LOG_MODULE_EXEC, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(log_testWriteCount == 0U);

    log_testWriteResult = CORE_E_NOT_OK;
    TEST_ASSERT(Log_Write(LOG_LEVEL_ERROR, LOG_MODULE_EXEC, "sink fails") == CORE_E_NOT_OK);
    log_testWriteResult = CORE_E_OK;
}

int test_log(void)
{
    int failures = Test_RunSuite("log_uninitialized", log_uninitialized_body);
    failures += Test_RunSuite("log_init", log_init_body);
    failures += Test_RunSuite("log_filter", log_filter_body);
    failures += Test_RunSuite("log_module_level", log_module_level_body);
    failures += Test_RunSuite("log_format", log_format_body);
    failures += Test_RunSuite("log_truncate", log_truncate_body);
    failures += Test_RunSuite("log_invalid", log_invalid_body);

    return failures;
}
