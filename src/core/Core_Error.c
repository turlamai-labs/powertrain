/**
 * @file Core_Error.c
 * @module Core
 * @brief Name table of the powertrain error codes.
 * @description
 *   Maps every value of Core_ErrorType to a fixed string. The strings live
 *   in ROM and are safe to use from any thread and from signal context.
 * @srs SRS_Core_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdint.h>

#include "Core_Error.h"

#define CORE_ERROR_COUNT 13U

/* Names in the order of Core_ErrorType. */
static const char *const core_errorNames[CORE_ERROR_COUNT] =
{
    "CORE_E_OK",
    "CORE_E_NOT_OK",
    "CORE_E_NOT_INITIALIZED",
    "CORE_E_INVALID_ARG",
    "CORE_E_NOT_ALLOWED",
    "CORE_E_NOT_SUPPORTED",
    "CORE_E_NOT_FOUND",
    "CORE_E_BUSY",
    "CORE_E_TIMEOUT",
    "CORE_E_OUT_OF_RANGE",
    "CORE_E_RESOURCE_UNAVAILABLE",
    "CORE_E_COMMUNICATION_ERROR",
    "CORE_E_STATE_VIOLATION"
};

static const char core_errorUnknown[] = "CORE_E_UNKNOWN";

const char *Core_Error_GetName(Core_ErrorType error)
{
    const char *name;

    if (((uint32_t)error) < CORE_ERROR_COUNT)
    {
        name = core_errorNames[(uint32_t)error];
    }
    else
    {
        name = core_errorUnknown;
    }

    return name;
}
