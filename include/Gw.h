/**
 * @file Gw.h
 * @module Gw
 * @brief Service gateway: routes the messages of one binding of Sm to another.
 * @description
 *   Every binding of the service management (Sm) carries the endpoints of
 *   one transport: the DDS binding the DDS participants, the Bridge
 *   binding the MCU, the local binding the processes of this SoC. A
 *   message that belongs to a service whose skeleton or proxies sit on
 *   another binding has no endpoint on the binding it arrives on. The
 *   gateway holds a static route table (source binding, service, target binding); Sm hands every unhandled message to the gateway,
 *   which looks up the route and sends the whole message through the
 *   target binding with Sm_BindingForward. The access hook and the
 *   protection of the target binding apply. Requests, responses and
 *   notifications are routed alike, so a DDS participant reaches a
 *   service of the MCU over the Bridge and receives its responses and
 *   events back. A route from a binding to itself is rejected. The
 *   payload is never interpreted and nothing is allocated at run time.
 * @srs SRS_Gw_00002 SRS_Gw_00003 SRS_Gw_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#ifndef GW_H
#define GW_H

#include "Core_Error.h"
#include "Gw_Types.h"

/**
 * @brief Initializes the gateway and installs its hook on every source binding.
 * @description Every route must name two different bindings and a service
 *              identifier that is not zero; two routes of one source
 *              binding must not name the same service. A
 *              rejected configuration leaves the gateway uninitialized and
 *              the hooks untouched.
 * @param gw Gateway. Must not be NULL.
 * @param config Configuration. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer, CORE_E_STATE_VIOLATION
 *         for an inconsistent configuration, CORE_E_COMMUNICATION_ERROR when a
 *         hook could not be installed (the gateway stays uninitialized).
 * @serviceId 0x01
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Gw_00002
 */
Core_ErrorType Gw_Init(Gw_Type * gw, const Gw_ConfigType * config);

/**
 * @brief Removes the hook from every source binding and de-initializes the gateway.
 * @param gw Gateway. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer, CORE_E_NOT_INITIALIZED
 *         before Gw_Init.
 * @serviceId 0x02
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Gw_00002
 */
Core_ErrorType Gw_DeInit(Gw_Type * gw);

/**
 * @brief Reads how many messages a route forwarded.
 * @param gw Gateway. Must not be NULL.
 * @param route Index of the route.
 * @param count Receives the number of forwarded messages. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer, CORE_E_NOT_INITIALIZED
 *         before Gw_Init, CORE_E_OUT_OF_RANGE for an unknown route.
 * @serviceId 0x03
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Gw_00004
 */
Core_ErrorType Gw_GetForwardedCount(Gw_Type * gw, uint32_t route, uint32_t * count);

#endif /* GW_H */
