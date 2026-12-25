/**
 * @file Log_Cfg.h
 * @module Log
 * @brief Sample logging configuration (output of machining).
 * @description
 *   Three modules of a synthetic application. The real file is generated
 *   by the configuration tool and never written by hand.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef LOG_CFG_H
#define LOG_CFG_H

/** Number of modules that log. */
#define LOG_MODULE_COUNT 3U

/** Module identifiers used in Log_Write calls. */
#define LOG_MODULE_EXEC 0U
#define LOG_MODULE_SM 1U
#define LOG_MODULE_APP 2U

#endif /* LOG_CFG_H */
