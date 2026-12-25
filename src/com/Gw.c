/**
 * @file Gw.c
 * @module Gw
 * @brief Service gateway: routes the messages of one binding of Sm to another.
 * @description
 *   Gw_Init checks the route table and installs Gw_onUnrouted as the
 *   unrouted hook of every source binding; the hook deserializes the
 *   header of the message, finds the route of the source binding, service
 *   and hands the message unchanged to Sm_BindingForward of
 *   the target binding. Messages without a route stay unhandled
 *   (CORE_E_NOT_FOUND). Gw_DeInit removes the hooks.
 * @srs SRS_Gw_00003 SRS_Gw_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <string.h>

#include "Gw.h"
#include "SomeIp.h"
#include "Sm.h"

/**
 * @brief Finds the route of a message.
 * @param gw Gateway. Must not be NULL.
 * @param source Binding the message arrived on.
 * @param service Service identifier of the message.
 * @return Index of the route, or gw->config->GwRouteCount when there is none.
 */
static uint32_t Gw_findRoute(const Gw_Type * gw, const Sm_BindingType * source, uint16_t service)
{
    uint32_t index;

    for (index = 0U; index < gw->config->GwRouteCount; index++)
    {
        const Gw_RouteType * route = &gw->config->GwRoutes[index];

        if ((route->GwSource == source) && (route->GwServiceId == service))
        {
            break;
        }
    }

    return index;
}

/**
 * @brief Unrouted hook of Sm: forwards a message no endpoint handled.
 * @param context The gateway.
 * @param binding Binding the message arrived on.
 * @param message Whole serialized message.
 * @param length Bytes.
 * @return CORE_E_OK when a route forwarded the message, CORE_E_NOT_FOUND
 *         without a route, CORE_E_STATE_VIOLATION for a malformed message,
 *         CORE_E_NOT_ALLOWED or CORE_E_COMMUNICATION_ERROR from the target binding.
 */
static Core_ErrorType Gw_onUnrouted(void * context, Sm_BindingType * binding, const uint8_t * message,
                                   uint32_t length)
{
    Gw_Type * gw = (Gw_Type *)context;
    SomeIp_HeaderType header;
    const uint8_t * payload = NULL;
    uint32_t payloadLength = 0U;
    Core_ErrorType result = SomeIp_DeserializeMessage(message, length, &header, &payload, &payloadLength);

    if (result != CORE_E_OK)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        const uint32_t route = Gw_findRoute(gw, binding, (uint16_t)(header.messageId >> 16));

        if (route >= gw->config->GwRouteCount)
        {
            gw->unrouted++;
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            result = Sm_BindingForward(gw->config->GwRoutes[route].GwTarget, message, length);
            if (result == CORE_E_OK)
            {
                gw->forwarded[route]++;
            }
            else
            {
                gw->failed++;
            }
        }
    }

    return result;
}

/**
 * @brief Checks the route table for consistency.
 * @param config Configuration. Must not be NULL.
 * @return CORE_E_OK or CORE_E_STATE_VIOLATION.
 */
static Core_ErrorType Gw_checkConfig(const Gw_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index;

    if ((config->GwRoutes == NULL) || (config->GwRouteCount == 0U) || (config->GwRouteCount > (uint32_t)GW_ROUTE_MAX))
    {
        result = CORE_E_STATE_VIOLATION;
    }

    for (index = 0U; (index < config->GwRouteCount) && (result == CORE_E_OK); index++)
    {
        const Gw_RouteType * route = &config->GwRoutes[index];
        uint32_t other;

        if ((route->GwSource == NULL) || (route->GwTarget == NULL) || (route->GwSource == route->GwTarget)
            || (route->GwServiceId == 0U))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        /* No second route of the same source and service. */
        for (other = index + 1U; other < config->GwRouteCount; other++)
        {
            const Gw_RouteType * next = &config->GwRoutes[other];

            if ((next->GwSource == route->GwSource) && (next->GwServiceId == route->GwServiceId))
            {
                result = CORE_E_STATE_VIOLATION;
            }
        }
    }

    return result;
}

Core_ErrorType Gw_Init(Gw_Type * gw, const Gw_ConfigType * config)
{
    Core_ErrorType result;

    if ((gw == NULL) || (config == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (Gw_checkConfig(config) != CORE_E_OK)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        uint32_t index;

        (void)memset(gw, 0, sizeof(*gw));
        gw->config = config;
        result = CORE_E_OK;
        for (index = 0U; (index < config->GwRouteCount) && (result == CORE_E_OK); index++)
        {
            if (Sm_BindingSetUnrouted(config->GwRoutes[index].GwSource, Gw_onUnrouted, gw) != CORE_E_OK)
            {
                result = CORE_E_COMMUNICATION_ERROR;
            }
        }
        if (result != CORE_E_OK)
        {
            /* Remove the hooks installed so far. */
            (void)Gw_DeInit(gw);
        }
        else
        {
            /* The hooks are installed; the gateway is ready. */
        }
    }

    return result;
}

Core_ErrorType Gw_DeInit(Gw_Type * gw)
{
    Core_ErrorType result;
    const Gw_ConfigType * config;
    uint32_t index;

    if (gw == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (gw->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        config = gw->config;
        for (index = 0U; index < config->GwRouteCount; index++)
        {
            (void)Sm_BindingSetUnrouted(config->GwRoutes[index].GwSource, NULL, NULL);
        }
        gw->config = NULL;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Gw_GetForwardedCount(Gw_Type * gw, uint32_t route, uint32_t * count)
{
    Core_ErrorType result;

    if ((gw == NULL) || (count == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (gw->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (route >= gw->config->GwRouteCount)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        *count = gw->forwarded[route];
        result = CORE_E_OK;
    }

    return result;
}
