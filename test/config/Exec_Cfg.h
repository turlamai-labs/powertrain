/**
 * @file Exec_Cfg.h
 * @module Exec
 * @brief Sample configuration of the execution management (output of machining).
 * @description
 *   Two function groups of a synthetic domain controller: Perception with
 *   the states Standby and Active, and Update with the state Flashing. The
 *   file shows what the configuration tool generates; the real file is
 *   never written by hand.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef EXEC_CFG_H
#define EXEC_CFG_H

#include "Exec_Types.h"

/** Number of function groups of the machine. */
#define EXEC_FUNCTION_GROUP_COUNT 2U

/** Function group indices. */
#define EXEC_FG_PERCEPTION 0U
#define EXEC_FG_UPDATE 1U

/* States of the function group Perception. Off (0) is reserved. */
#define EXEC_FG_PERCEPTION_STATE_STANDBY 1U
#define EXEC_FG_PERCEPTION_STATE_ACTIVE 2U

/* States of the function group Update. */
#define EXEC_FG_UPDATE_STATE_FLASHING 1U

/** Number of entries in the transition table. */
#define EXEC_TRANSITION_COUNT 6U

/** Transitions that are allowed; Off is always a valid target and not listed. */
extern const Exec_TransitionType exec_transitionTable[EXEC_TRANSITION_COUNT];

#endif /* EXEC_CFG_H */
