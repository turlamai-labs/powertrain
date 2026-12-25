/**
 * @file IdsM.h
 * @module IdsM
 * @brief Local intrusion detection: sensors, thresholds and alerts.
 * @description
 *   A sensor watches either events that modules report (SecOC drops,
 *   KeyM denials, signature failures) or a counter it polls. IdsM_MainFunction
 *   runs once per tick; when the signal rises by the threshold within the
 *   window the alert callback fires once and the sensor stays alerted
 *   until the signal calms down to a quarter of the threshold or less.
 *   The project reports the alerts to the backend over SOVD.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef IDSM_H
#define IDSM_H

#include "Core_Error.h"
#include "IdsM_Types.h"

/**
 * @brief Initializes the service with its sensors.
 * @param[out] idsm Instance. Must not be NULL.
 * @param[in] sensors Sensor configurations, sensorId selects the slot.
 * @param[in] sensorCount Number of entries, at most IDSM_SENSOR_MAX.
 * @param[in] alert Alert callback. Must not be NULL.
 * @param[in] alertContext Handed to alert. May be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE for a bad
 *         sensor id or window, CORE_E_RESOURCE_UNAVAILABLE for a duplicate id.
 * @serviceId 0x90
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_IdsM_00001
 */
Core_ErrorType IdsM_Init(IdsM_Type * idsm, const IdsM_SensorConfigType * sensors, uint32_t sensorCount,
                         IdsM_AlertCallbackType alert, void * alertContext);

/**
 * @brief Reports one event to a sensor.
 * @description Called by the module that detected the event. Safe to call
 *              from any context; the event is evaluated at the next tick.
 * @param[in] idsm Instance. Must not be NULL.
 * @param[in] sensorId Sensor to report to.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_FOUND.
 * @serviceId 0x91
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_IdsM_00002
 */
Core_ErrorType IdsM_Report(IdsM_Type * idsm, uint32_t sensorId);

/**
 * @brief Evaluates every sensor once.
 * @description Call it periodically; the window length of a sensor is given
 *              in these ticks. Polled counters are read here, reported
 *              events since the last tick are summed up, and the alert
 *              callback fires when a sensor crosses its threshold.
 * @param[in] idsm Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0x92
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_IdsM_00003
 */
Core_ErrorType IdsM_MainFunction(IdsM_Type * idsm);

/**
 * @brief Returns the alert state of a sensor.
 * @param[in] idsm Instance. Must not be NULL.
 * @param[in] sensorId Sensor to ask.
 * @param[out] alerted Receives 1 while alerted, 0 otherwise. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_FOUND.
 * @serviceId 0x93
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_IdsM_00003
 */
Core_ErrorType IdsM_GetAlertState(const IdsM_Type * idsm, uint32_t sensorId, uint8_t * alerted);

/**
 * @brief Returns the number of alerts raised since IdsM_Init.
 * @param[in] idsm Instance. NULL returns 0.
 * @return Alerts raised.
 * @serviceId 0x94
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_IdsM_00003
 */
uint32_t IdsM_GetAlertCount(const IdsM_Type * idsm);

#endif /* IDSM_H */
