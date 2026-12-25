/**
 * @file Dm_Cfg.h
 * @module Dm
 * @brief Sample configuration of the diagnostics on the SoC.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef DM_CFG_H
#define DM_CFG_H

/** Data identifiers of one server. */
#define DM_DID_MAX 64U

/** Routines of one server. */
#define DM_ROUTINE_MAX 16U

/** Bytes of a DoIP header. */
#define DM_DOIP_HEADER 8U

/** DoIP payload type of a diagnostic message. */
#define DM_DOIP_DIAGNOSTIC_MESSAGE 0x8001U

/** DoIP payload type of a diagnostic message acknowledgement. */
#define DM_DOIP_DIAGNOSTIC_ACK 0x8002U

#endif /* DM_CFG_H */
