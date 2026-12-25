/**
 * @file Phm_Cfg.h
 * @module Phm
 * @brief Sample configuration of the process health monitoring.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef PHM_CFG_H
#define PHM_CFG_H

/** Supervised entities of one monitor. */
#define PHM_ENTITY_MAX 16U

/** Alive supervisions of one entity. */
#define PHM_ALIVE_MAX 8U

/** Deadline supervisions of one entity. */
#define PHM_DEADLINE_MAX 8U

/** Checkpoint number that means any checkpoint in a logical transition. */
#define PHM_CHECKPOINT_ANY 0xFFU

/** Last checkpoint of an entity after a restart. */
#define PHM_CHECKPOINT_NONE 0xFFU

#endif /* PHM_CFG_H */
