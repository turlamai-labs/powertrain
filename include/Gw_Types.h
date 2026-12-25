/**
 * @file Gw_Types.h
 * @module Gw
 * @brief Types of the service gateway: static routes between the bindings of Sm.
 * @description
 *   A route names the binding a message arrives on, the service it
 *   belongs to, and the binding that shall carry it on. The
 *   gateway installs itself as the unrouted hook of every source binding
 *   of the configuration; Sm calls the hook with every message none of
 *   its endpoints accepted, and the gateway forwards the message through
 *   the target binding unchanged.
 * @srs SRS_Gw_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#ifndef GW_TYPES_H
#define GW_TYPES_H

#include "Core_Error.h"
#include "Gw_Cfg.h"
#include "Sm_Types.h"

/** One route of the gateway. */
typedef struct
{
    Sm_BindingType * GwSource;   /* Binding the message arrives on. */
    uint16_t GwServiceId;        /* Service identifier of the messages to route. */
    Sm_BindingType * GwTarget;   /* Binding that carries the message on. */
} Gw_RouteType;

/** Configuration of the gateway. */
typedef struct
{
    const Gw_RouteType * GwRoutes; /* Routes. */
    uint32_t GwRouteCount;         /* Number of routes. */
} Gw_ConfigType;

/** The gateway. */
typedef struct
{
    const Gw_ConfigType * config; /* Configuration of the last Gw_Init; NULL before it. */
    uint32_t forwarded[GW_ROUTE_MAX]; /* Messages forwarded per route. */
    uint32_t unrouted;           /* Messages no route accepted. */
    uint32_t failed;             /* Messages the target binding refused. */
} Gw_Type;

#endif /* GW_TYPES_H */
