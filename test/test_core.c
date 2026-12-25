/**
 * @file test_core.c
 * @module Test
 * @brief Unit tests of the error code module.
 * @srs SRS_Core_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "harness.h"
#include "tests.h"

static void core_names_body(void)
{
    TEST_ASSERT(strcmp(Core_Error_GetName(CORE_E_OK), "CORE_E_OK") == 0);
    TEST_ASSERT(strcmp(Core_Error_GetName(CORE_E_STATE_VIOLATION), "CORE_E_STATE_VIOLATION") == 0);
    TEST_ASSERT(strcmp(Core_Error_GetName(CORE_E_TIMEOUT), "CORE_E_TIMEOUT") == 0);
}

static void core_unknown_body(void)
{
    TEST_ASSERT(strcmp(Core_Error_GetName((Core_ErrorType)99), "CORE_E_UNKNOWN") == 0);
}

int test_core(void)
{
    int failures = Test_RunSuite("core_names", core_names_body);
    failures += Test_RunSuite("core_unknown", core_unknown_body);

    return failures;
}
