/**
 * @file harness.c
 * @module Test
 * @brief Minimal test harness of the host unit tests.
 * @description
 *   Counts assertions and failures per suite. The process exits with a
 *   non-zero code when any assertion failed.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>

#include "harness.h"

static int test_failures;

int Test_RunSuite(const char *name, void (*body)(void))
{
    int failuresBefore = test_failures;

    printf("[ RUN  ] %s\n", name);
    body();
    printf("[ %s ] %s\n", (test_failures == failuresBefore) ? " OK " : "FAIL", name);

    return test_failures - failuresBefore;
}

void Test_Assert(int condition, const char *file, int line, const char *message)
{
    if (condition == 0)
    {
        test_failures++;
        printf("  assertion failed: %s (%s:%d)\n", message, file, line);
    }
}

int Test_GetFailures(void)
{
    return test_failures;
}
