/**
 * @file test_idsm.c
 * @module Test
 * @brief Unit tests of the local intrusion detection.
 * @srs SRS_IdsM_00001, SRS_IdsM_00002, SRS_IdsM_00003
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "IdsM.h"
#include "harness.h"
#include "tests.h"

#define IDSM_TEST_EVENT 0U /* Reported events, window 3, threshold 3. */
#define IDSM_TEST_POLLED 1U /* Polled counter, window 1, threshold 10. */

static IdsM_Type idsm_testService;
static uint32_t idsm_testCounter;
static uint32_t idsm_testAlerts;
static uint32_t idsm_testLastSensor;
static IdsM_SeverityType idsm_testLastSeverity;
static uint32_t idsm_testLastCount;

static uint32_t idsm_testRead(void * context)
{
    (void)context;
    return idsm_testCounter;
}

static void idsm_testAlert(void * context, uint32_t sensorId, IdsM_SeverityType severity, uint32_t count)
{
    (void)context;
    idsm_testAlerts++;
    idsm_testLastSensor = sensorId;
    idsm_testLastSeverity = severity;
    idsm_testLastCount = count;
}

static const IdsM_SensorConfigType idsm_testSensors[2] = {
    { IDSM_TEST_EVENT, IDSM_SEVERITY_MEDIUM, 3U, 3U, NULL, NULL },
    { IDSM_TEST_POLLED, IDSM_SEVERITY_HIGH, 10U, 1U, idsm_testRead, NULL },
};

static void idsm_testSetup(void)
{
    idsm_testCounter = 0U;
    idsm_testAlerts = 0U;
    TEST_ASSERT(IdsM_Init(&idsm_testService, idsm_testSensors, 2U, idsm_testAlert, NULL) == CORE_E_OK);
}

/* Runs the main function n times. */
static void idsm_testTick(uint32_t count)
{
    for (uint32_t index = 0U; index < count; index++)
    {
        TEST_ASSERT(IdsM_MainFunction(&idsm_testService) == CORE_E_OK);
    }
}

static void idsm_init_body(void)
{
    IdsM_SensorConfigType bad = idsm_testSensors[0];
    uint8_t alerted = 9U;

    TEST_ASSERT(IdsM_Init(NULL, idsm_testSensors, 2U, idsm_testAlert, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(IdsM_Init(&idsm_testService, NULL, 2U, idsm_testAlert, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(IdsM_Init(&idsm_testService, idsm_testSensors, 2U, NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(IdsM_Init(&idsm_testService, idsm_testSensors, IDSM_SENSOR_MAX + 1U, idsm_testAlert, NULL)
                == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(IdsM_Init(&idsm_testService, NULL, 0U, idsm_testAlert, NULL) == CORE_E_OK); /* No sensors. */
    TEST_ASSERT(IdsM_Report(&idsm_testService, 0U) == CORE_E_NOT_FOUND);

    bad.sensorId = IDSM_SENSOR_MAX;
    TEST_ASSERT(IdsM_Init(&idsm_testService, &bad, 1U, idsm_testAlert, NULL) == CORE_E_OUT_OF_RANGE);
    bad = idsm_testSensors[0];
    bad.windowTicks = 0U;
    TEST_ASSERT(IdsM_Init(&idsm_testService, &bad, 1U, idsm_testAlert, NULL) == CORE_E_OUT_OF_RANGE);
    bad.windowTicks = IDSM_WINDOW_MAX + 1U;
    TEST_ASSERT(IdsM_Init(&idsm_testService, &bad, 1U, idsm_testAlert, NULL) == CORE_E_OUT_OF_RANGE);
    bad = idsm_testSensors[0];
    bad.threshold = 0U;
    TEST_ASSERT(IdsM_Init(&idsm_testService, &bad, 1U, idsm_testAlert, NULL) == CORE_E_OUT_OF_RANGE);
    bad = idsm_testSensors[0];
    {
        bad.sensorId = IDSM_TEST_EVENT;
        const IdsM_SensorConfigType pair[2] = { idsm_testSensors[0], bad };
        TEST_ASSERT(IdsM_Init(&idsm_testService, pair, 2U, idsm_testAlert, NULL) == CORE_E_RESOURCE_UNAVAILABLE);
    }

    idsm_testSetup();
    TEST_ASSERT(IdsM_GetAlertCount(&idsm_testService) == 0U);
    TEST_ASSERT(IdsM_GetAlertCount(NULL) == 0U);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, IDSM_TEST_EVENT, &alerted) == CORE_E_OK);
    TEST_ASSERT(alerted == 0U);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, 5U, &alerted) == CORE_E_NOT_FOUND);
    TEST_ASSERT(IdsM_GetAlertState(NULL, 0U, &alerted) == CORE_E_INVALID_ARG);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(IdsM_MainFunction(NULL) == CORE_E_INVALID_ARG);
}

static void idsm_event_body(void)
{
    uint8_t alerted = 0U;

    idsm_testSetup();
    /* One event per tick stays below the threshold 3 in the window 3. */
    TEST_ASSERT(IdsM_Report(&idsm_testService, IDSM_TEST_EVENT) == CORE_E_OK);
    TEST_ASSERT(IdsM_Report(NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(IdsM_Report(&idsm_testService, 7U) == CORE_E_NOT_FOUND);
    idsm_testTick(1U);
    TEST_ASSERT(IdsM_Report(&idsm_testService, IDSM_TEST_EVENT) == CORE_E_OK);
    idsm_testTick(1U);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, IDSM_TEST_EVENT, &alerted) == CORE_E_OK);
    TEST_ASSERT(alerted == 0U); /* 1 + 1 + 0 = 2 in the window. */
    TEST_ASSERT(idsm_testAlerts == 0U);

    /* One more event crosses the threshold; the callback fires once. */
    TEST_ASSERT(IdsM_Report(&idsm_testService, IDSM_TEST_EVENT) == CORE_E_OK);
    idsm_testTick(1U);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, IDSM_TEST_EVENT, &alerted) == CORE_E_OK);
    TEST_ASSERT(alerted == 1U);
    TEST_ASSERT(idsm_testAlerts == 1U);
    TEST_ASSERT(idsm_testLastSensor == IDSM_TEST_EVENT);
    TEST_ASSERT(idsm_testLastSeverity == IDSM_SEVERITY_MEDIUM);
    TEST_ASSERT(idsm_testLastCount == 1U);
    TEST_ASSERT(IdsM_GetAlertCount(&idsm_testService) == 1U);

    /* Staying above a quarter of the threshold keeps the alert; no new callback. */
    for (uint32_t index = 0U; index < 5U; index++)
    {
        TEST_ASSERT(IdsM_Report(&idsm_testService, IDSM_TEST_EVENT) == CORE_E_OK);
        idsm_testTick(1U);
    }
    TEST_ASSERT(idsm_testAlerts == 1U);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, IDSM_TEST_EVENT, &alerted) == CORE_E_OK);
    TEST_ASSERT(alerted == 1U);

    /* Silence clears the alert after the window emptied. */
    idsm_testTick(3U);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, IDSM_TEST_EVENT, &alerted) == CORE_E_OK);
    TEST_ASSERT(alerted == 0U);

    /* A burst in one tick raises the alert again. */
    for (uint32_t index = 0U; index < 4U; index++)
    {
        TEST_ASSERT(IdsM_Report(&idsm_testService, IDSM_TEST_EVENT) == CORE_E_OK);
    }
    idsm_testTick(1U);
    TEST_ASSERT(idsm_testAlerts == 2U);
    TEST_ASSERT(idsm_testLastCount == 4U);
    TEST_ASSERT(IdsM_GetAlertCount(&idsm_testService) == 2U);
}

static void idsm_polled_body(void)
{
    uint8_t alerted = 0U;

    idsm_testSetup();
    /* The counter rises by 9, 4 and 7: never 10 in one tick. */
    idsm_testCounter = 9U;
    idsm_testTick(1U);
    idsm_testCounter += 4U;
    idsm_testTick(1U);
    TEST_ASSERT(idsm_testAlerts == 0U);
    idsm_testCounter += 7U;
    idsm_testTick(1U);
    TEST_ASSERT(idsm_testAlerts == 0U);

    /* A jump of 11 raises a HIGH alert with the increase. */
    idsm_testCounter += 11U;
    idsm_testTick(1U);
    TEST_ASSERT(idsm_testAlerts == 1U);
    TEST_ASSERT(idsm_testLastSensor == IDSM_TEST_POLLED);
    TEST_ASSERT(idsm_testLastSeverity == IDSM_SEVERITY_HIGH);
    TEST_ASSERT(idsm_testLastCount == 11U);

    /* A counter that went backwards (reset) counts from zero. */
    idsm_testCounter = 0U;
    idsm_testTick(2U);
    idsm_testCounter = 3U;
    idsm_testTick(1U);
    TEST_ASSERT(idsm_testAlerts == 1U);
    TEST_ASSERT(IdsM_GetAlertState(&idsm_testService, IDSM_TEST_POLLED, &alerted) == CORE_E_OK);
    TEST_ASSERT(alerted == 0U); /* Cleared while the counter was zero. */
}

int test_idsm(void)
{
    (void)Test_RunSuite("idsm_init", idsm_init_body);
    (void)Test_RunSuite("idsm_event", idsm_event_body);
    (void)Test_RunSuite("idsm_polled", idsm_polled_body);
    return Test_GetFailures();
}
