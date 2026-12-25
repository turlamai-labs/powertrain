/**
 * @file harness.h
 * @module Test
 * @brief Minimal test harness of the host unit tests.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef HARNESS_H
#define HARNESS_H

/** Runs one test suite; returns 0 when every assertion held. */
int Test_RunSuite(const char *name, void (*body)(void));

/** Fails the current test when condition is zero. */
void Test_Assert(int condition, const char *file, int line, const char *message);

#define TEST_ASSERT(condition) Test_Assert((condition) ? 1 : 0, __FILE__, __LINE__, #condition)

/** Total number of failed assertions so far. */
int Test_GetFailures(void);

#endif /* HARNESS_H */
