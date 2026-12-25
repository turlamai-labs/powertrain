/**
 * @file IdsM.c
 * @module IdsM
 * @brief Local intrusion detection: sensors, thresholds and alerts.
 * @description
 *   Each tick stores the signal increase of every sensor in its window
 *   ring: reported events since the last tick, or the difference of the
 *   polled counter. The sum over the window is compared with the
 *   threshold; crossing it raises the alert once, dropping to a quarter
 *   of the threshold or below clears it.
 * @srs SRS_IdsM_00001, SRS_IdsM_00002, SRS_IdsM_00003
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "IdsM.h"

/** The alert clears when the window sum falls to this fraction of the threshold. */
#define IDSM_HYSTERESIS_SHIFT 2U

/**
 * @brief Returns the slot of a sensor id.
 * @param idsm Instance. Must not be NULL.
 * @param sensorId Sensor id.
 * @return The index or IDSM_SENSOR_MAX when unused or out of range.
 */
static uint32_t IdsM_find(const IdsM_Type * idsm, uint32_t sensorId)
{
    uint32_t index;

    for (index = 0U; index < IDSM_SENSOR_MAX; index++)
    {
        if ((idsm->states[index].used != 0U) && (idsm->sensors[index].sensorId == sensorId))
        {
            break;
        }
    }
    return index;
}

/**
 * @brief Sums the increases of a window.
 * @param state Sensor state. Must not be NULL.
 * @param length Ticks of the window.
 * @return The sum.
 */
static uint32_t IdsM_windowSum(const IdsM_SensorStateType * state, uint32_t length)
{
    uint32_t sum = 0U;

    for (uint32_t index = 0U; index < length; index++)
    {
        sum += state->window[index];
    }
    return sum;
}

/**
 * @brief Evaluates one sensor for this tick.
 * @param idsm Instance. Must not be NULL.
 * @param index Sensor slot.
 * @param increase Signal increase since the last tick.
 */
static void IdsM_evaluate(IdsM_Type * idsm, uint32_t index, uint32_t increase)
{
    IdsM_SensorConfigType * config = &idsm->sensors[index];
    IdsM_SensorStateType * state = &idsm->states[index];

    state->window[state->windowIndex] = increase;
    state->windowIndex = (state->windowIndex + 1U) % config->windowTicks;

    if (state->alerted == 0U)
    {
        if (IdsM_windowSum(state, config->windowTicks) >= config->threshold)
        {
            state->alerted = 1U;
            idsm->raised++;
            idsm->alert(idsm->alertContext, config->sensorId, config->severity, increase);
        }
    }
    else if (IdsM_windowSum(state, config->windowTicks) <= (config->threshold >> IDSM_HYSTERESIS_SHIFT))
    {
        /* Calmed down: the next crossing raises a new alert. */
        state->alerted = 0U;
    }
}

Core_ErrorType IdsM_Init(IdsM_Type * idsm, const IdsM_SensorConfigType * sensors, uint32_t sensorCount,
                         IdsM_AlertCallbackType alert, void * alertContext)
{
    Core_ErrorType result;

    if ((idsm == NULL) || ((sensorCount != 0U) && (sensors == NULL)) || (alert == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (sensorCount > IDSM_SENSOR_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        (void)memset(idsm, 0, sizeof(*idsm));
        idsm->alert = alert;
        idsm->alertContext = alertContext;
        result = CORE_E_OK;
        for (uint32_t entry = 0U; (entry < sensorCount) && (result == CORE_E_OK); entry++)
        {
            const IdsM_SensorConfigType * sensor = &sensors[entry];

            if (sensor->sensorId >= IDSM_SENSOR_MAX)
            {
                result = CORE_E_OUT_OF_RANGE;
            }
            else if ((sensor->windowTicks == 0U) || (sensor->windowTicks > IDSM_WINDOW_MAX) || (sensor->threshold == 0U))
            {
                result = CORE_E_OUT_OF_RANGE;
            }
            else if (idsm->states[sensor->sensorId].used != 0U)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                idsm->sensors[sensor->sensorId] = *sensor;
                idsm->states[sensor->sensorId].used = 1U;
            }
        }
    }

    return result;
}

Core_ErrorType IdsM_Report(IdsM_Type * idsm, uint32_t sensorId)
{
    Core_ErrorType result;
    uint32_t index = (idsm != NULL) ? IdsM_find(idsm, sensorId) : IDSM_SENSOR_MAX;

    if (idsm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (index >= IDSM_SENSOR_MAX)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        idsm->states[index].events++;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType IdsM_MainFunction(IdsM_Type * idsm)
{
    Core_ErrorType result;

    if (idsm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        idsm->ticks++;
        for (uint32_t index = 0U; index < IDSM_SENSOR_MAX; index++)
        {
            IdsM_SensorConfigType * config = &idsm->sensors[index];
            IdsM_SensorStateType * state = &idsm->states[index];
            uint32_t increase = state->events;

            if (state->used == 0U)
            {
                continue;
            }

            state->events = 0U;
            if (config->readCounter != NULL)
            {
                const uint32_t counter = config->readCounter(config->context);

                /* A counter that went backwards was reset: count from zero. */
                increase += (counter >= state->lastCounter) ? (counter - state->lastCounter) : counter;
                state->lastCounter = counter;
            }
            IdsM_evaluate(idsm, index, increase);
        }
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType IdsM_GetAlertState(const IdsM_Type * idsm, uint32_t sensorId, uint8_t * alerted)
{
    Core_ErrorType result;
    uint32_t index = (idsm != NULL) ? IdsM_find(idsm, sensorId) : IDSM_SENSOR_MAX;

    if ((idsm == NULL) || (alerted == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (index >= IDSM_SENSOR_MAX)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        *alerted = idsm->states[index].alerted;
        result = CORE_E_OK;
    }

    return result;
}

uint32_t IdsM_GetAlertCount(const IdsM_Type * idsm)
{
    return (idsm == NULL) ? 0U : idsm->raised;
}
