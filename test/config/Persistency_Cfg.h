/**
 * @file Persistency_Cfg.h
 * @module Persistency
 * @brief Sample configuration of the key-value store.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef PERSISTENCY_CFG_H
#define PERSISTENCY_CFG_H

/** Rules of the instance, granted at init or at runtime. */
#define PERSISTENCY_KEY_MAX 4U

/** Blocks of the region. */
#define PERSISTENCY_BLOCK_MAX 8U

/** Bytes per block: header plus the largest value. */
#define PERSISTENCY_BLOCK_SIZE 128U

#endif /* PERSISTENCY_CFG_H */
