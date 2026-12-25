/**
 * @file IdsM_Types.h
 * @module IdsM
 * @brief Types of the local intrusion detection.
 * @description
 *   Every sensor watches one signal: either an event counter that other
 *   modules report, or a counter that the sensor polls (for example the
 *   drop counter of SecOC). The main function evaluates the sensors once
 *   per tick: when a signal rises faster than its threshold within its
 *   window, an alert is raised once until the signal calms down.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef IDSM_TYPES_H
#define IDSM_TYPES_H

#include "Core_Error.h"
#include <stdint.h>

#include "IdsM_Cfg.h"

/** Severity of an alert. */
typedef enum
{
    IDSM_SEVERITY_LOW = 0, /* Logged for the backend. */
    IDSM_SEVERITY_MEDIUM = 1, /* Reported to the backend at the next connection. */
    IDSM_SEVERITY_HIGH = 2 /* Reported at once; the project may react. */
} IdsM_SeverityType;

/**
 * @brief Reads a counter the sensor polls.
 * @param context Context given in the sensor configuration.
 * @return The current counter value; the difference between two ticks is
 *         what the sensor evaluates.
 */
typedef uint32_t (*IdsM_ReadCounterType)(void * context);

/** Called when a sensor raises an alert. */
typedef void (*IdsM_AlertCallbackType)(void * context, uint32_t sensorId, IdsM_SeverityType severity,
                                       uint32_t count);

/** Configuration of one sensor. */
typedef struct
{
    uint32_t sensorId; /* Number reported to the backend, 0 to IDSM_SENSOR_MAX - 1. */
    IdsM_SeverityType severity; /* Severity of the alert. */
    uint32_t threshold; /* Signal increase within the window that raises the alert. */
    uint32_t windowTicks; /* Length of the evaluation window in ticks, 1 or more. */
    IdsM_ReadCounterType readCounter; /* Counter to poll, NULL for a reported event. */
    void * context; /* Handed to readCounter. */
} IdsM_SensorConfigType;

/** Runtime state of one sensor. */
typedef struct
{
    uint32_t window[IDSM_WINDOW_MAX]; /* Signal increase per tick of the window. */
    uint32_t windowIndex; /* Next tick slot to overwrite. */
    uint32_t lastCounter; /* Last value read from a polled counter. */
    uint32_t events; /* Events reported since the last tick. */
    uint8_t alerted; /* 1 while the alert is raised; cleared when the signal calms down. */
    uint8_t used; /* 1 when the sensor is configured. */
} IdsM_SensorStateType;

/** Instance of the service, filled by IdsM_Init. */
typedef struct
{
    IdsM_SensorConfigType sensors[IDSM_SENSOR_MAX]; /* Sensor configurations. */
    IdsM_SensorStateType states[IDSM_SENSOR_MAX]; /* Sensor states. */
    IdsM_AlertCallbackType alert; /* Alert callback of the project. */
    void * alertContext; /* Handed to alert. */
    uint32_t raised; /* Alerts raised since IdsM_Init. */
    uint32_t ticks; /* Ticks since IdsM_Init. */
} IdsM_Type;

#endif /* IDSM_TYPES_H */
