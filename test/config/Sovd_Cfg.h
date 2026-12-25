/**
 * @file Sovd_Cfg.h
 * @module Sovd
 * @brief Sample configuration of the vehicle diagnostics service.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SOVD_CFG_H
#define SOVD_CFG_H

/** Applications the service exposes. */
#define SOVD_APP_MAX 8U

/** Data items one application exposes. */
#define SOVD_DATA_MAX 16U

/** Longest name (application, data item, version, vehicle id). */
#define SOVD_NAME_MAX 32U

/** Longest string value of a data item. */
#define SOVD_TEXT_MAX 64U

/** Longest request path handled. */
#define SOVD_PATH_MAX 128U

/** Longest HTTP header block parsed for the content length. */
#define SOVD_HEADER_MAX 512U

#endif /* SOVD_CFG_H */
