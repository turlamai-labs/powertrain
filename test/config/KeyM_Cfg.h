/**
 * @file KeyM_Cfg.h
 * @module KeyM
 * @brief Sample configuration of the key management.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef KEYM_CFG_H
#define KEYM_CFG_H

/** Key ids managed by the service, 0 to KEYM_SLOT_MAX - 1. */
#define KEYM_SLOT_MAX 4U

/** Longest key that can be staged for an update. */
#define KEYM_KEY_LENGTH_MAX 32U

/** Trust anchors that can be installed. */
#define KEYM_ANCHOR_MAX 2U

#endif /* KEYM_CFG_H */
