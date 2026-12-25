/**
 * @file Exec_Cfg.c
 * @module Exec
 * @brief Transition table of the sample configuration (output of machining).
 * @description
 *   One line per transition, in the order of the configuration file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include "Exec_Cfg.h"

const Exec_TransitionType exec_transitionTable[EXEC_TRANSITION_COUNT] =
{
    /* Perception: Off -> Standby -> Active, back to Standby. */
    { EXEC_FG_PERCEPTION, EXEC_FG_STATE_OFF, EXEC_FG_PERCEPTION_STATE_STANDBY },
    { EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_STANDBY, EXEC_FG_PERCEPTION_STATE_ACTIVE },
    { EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_ACTIVE, EXEC_FG_PERCEPTION_STATE_STANDBY },
    { EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_STANDBY, EXEC_FG_STATE_OFF },

    /* Update: Off -> Flashing -> Off. */
    { EXEC_FG_UPDATE, EXEC_FG_STATE_OFF, EXEC_FG_UPDATE_STATE_FLASHING },
    { EXEC_FG_UPDATE, EXEC_FG_UPDATE_STATE_FLASHING, EXEC_FG_STATE_OFF }
};
