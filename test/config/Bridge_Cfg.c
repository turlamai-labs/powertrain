/**
 * @file Bridge_Cfg.c
 * @module Bridge_Cfg
 * @brief Routing table of the link to the MCU (sample output of machining).
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include "Bridge_Types.h"

/** The two services the MCU offers and the two channels this SoC offers. */
const Bridge_RouteType Bridge_RoutesConfig[BRIDGE_ROUTE_COUNT] =
{
    { BRIDGE_SERVICE_FBL,    1U },
    { BRIDGE_SERVICE_SENSOR, 1U },
    { BRIDGE_SERVICE_DIAG,   0U },
    { BRIDGE_CHANNEL_IMAGE, 0U }
};
