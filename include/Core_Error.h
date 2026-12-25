/**
 * @file Core_Error.h
 * @module Core
 * @brief Error codes shared by every powertrain module.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef CORE_ERROR_H
#define CORE_ERROR_H

/**
 * @brief Result of a powertrain service.
 * @description
 *   Every function of the stack returns one of these codes. The codes carry
 *   the meaning common to all modules; the detail of a failure is reported
 *   by the module itself (a log entry, a diagnostic record). The set is
 *   modelled after the generic errors of the Adaptive Platform so that the
 *   name maps one to one when a project replaces a commercial stack.
 * @srs SRS_Core_00001
 */
typedef enum
{
    CORE_E_OK = 0,                 /* Operation completed. */
    CORE_E_NOT_OK = 1,             /* Operation failed, no specific reason. */
    CORE_E_NOT_INITIALIZED = 2,    /* Service called before Exec or the module was initialized. */
    CORE_E_INVALID_ARG = 3,        /* A parameter is NULL or outside its range. */
    CORE_E_NOT_ALLOWED = 4,       /* The request is not allowed in the current state. */
    CORE_E_NOT_SUPPORTED = 5,     /* The request is valid but not compiled in. */
    CORE_E_NOT_FOUND = 6,          /* A named object does not exist. */
    CORE_E_BUSY = 7,               /* The resource is in use by another caller. */
    CORE_E_TIMEOUT = 8,            /* The operation did not complete in time. */
    CORE_E_OUT_OF_RANGE = 9,       /* A value is outside the configured range. */
    CORE_E_RESOURCE_UNAVAILABLE = 10, /* A needed resource is exhausted or locked. */
    CORE_E_COMMUNICATION_ERROR = 11, /* A message could not be sent or received. */
    CORE_E_STATE_VIOLATION = 12    /* A protocol or state machine step arrived out of order. */
} Core_ErrorType;

/**
 * @brief Returns the name of an error code for logs and tests.
 * @param[in] error Error code, any value of Core_ErrorType.
 * @return Upper-case name such as "CORE_E_TIMEOUT", "CORE_E_UNKNOWN" for
 *         a value outside the enumeration.
 */
const char *Core_Error_GetName(Core_ErrorType error);

#endif /* CORE_ERROR_H */
