/**
 * @file Bridge_Cfg.h
 * @module Bridge_Cfg
 * @brief Preprocessor configuration of the link to the MCU.
 * @description
 *   The project provides this header. The values below are the ones of the
 *   test configuration: the sample ECU routes two SOME/IP services of the
 *   MCU, one SOME/IP service of the SoC and one raw data channel.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef BRIDGE_CFG_H
#define BRIDGE_CFG_H

/** Longest payload of one frame, including an E2E trailer. */
#define BRIDGE_PAYLOAD_MAX              (64U)

/** Service the MCU offers: the FBL of the MCU (proxy on the SoC). */
#define BRIDGE_SERVICE_FBL              (0x8100U)
/** Service the MCU offers: sensor frames of the MCU (proxy on the SoC). */
#define BRIDGE_SERVICE_SENSOR           (0x8101U)
/** Service the SoC offers: diagnostics over the SoC (skeleton on the SoC). */
#define BRIDGE_SERVICE_DIAG             (0x8200U)
/** Raw data channel of the MCU image, not a SOME/IP message. */
#define BRIDGE_CHANNEL_IMAGE            (0x0001U)

/** Number of routes in Bridge_RoutesConfig. */
#define BRIDGE_ROUTE_COUNT              (4U)

#endif /* BRIDGE_CFG_H */
