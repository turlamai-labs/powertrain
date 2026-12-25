/**
 * @file Log.h
 * @module Log
 * @brief Leveled, thread-safe logging with a project sink.
 * @description
 *   Every entry is formatted as "[ms] LEVEL module: text" and handed to
 *   the sink configured at initialization. The sink writes to stdout, a
 *   file or the network; the stack does not own an output device.
 *
 *   Entries are filtered twice: by the default level and by the level of
 *   the module. A module level is set by the project at run time, which
 *   lets a service raise the verbosity of one module without restarting.
 *   The service is thread-safe: one entry is written as a whole.
 * @srs SRS_Log_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef LOG_H
#define LOG_H

#include "Core_Error.h"
#include "Log_Types.h"

/**
 * @brief Initializes the logging service.
 * @param[in] config Configuration of the service. Must not be NULL; write
 *            must not be NULL and every module name must be set.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a bad configuration,
 *         CORE_E_RESOURCE_UNAVAILABLE when the internal lock could not be
 *         created.
 * @pre Called once before any other Log service.
 * @post Every module uses config->defaultLevel.
 * @reentrant Not reentrant (initializes static state)
 * @isr Not callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_Log_00002
 */
Core_ErrorType Log_Init(const Log_ConfigType *config);

/**
 * @brief Sets the level of one module.
 * @param[in] module Module id, below LOG_MODULE_COUNT.
 * @param[in] level Level below which the module's entries are dropped.
 * @return CORE_E_OK, CORE_E_NOT_INITIALIZED, CORE_E_INVALID_ARG for a bad
 *         module id or a level outside Log_LevelType.
 * @reentrant Reentrant (protected by the internal lock)
 * @isr Not callable from interrupt context
 * @serviceId 0x02
 * @srs SRS_Log_00003
 */
Core_ErrorType Log_SetModuleLevel(Log_ModuleType module, Log_LevelType level);

/**
 * @brief Writes one entry.
 * @param[in] level Severity of the entry.
 * @param[in] module Module that writes the entry, below LOG_MODULE_COUNT.
 * @param[in] format printf-style format string. Must not be NULL. The
 *            formatted text is cut at LOG_ENTRY_MAX_LENGTH characters.
 * @param[in] ... Arguments of the format.
 * @return CORE_E_OK: written or filtered by level. CORE_E_NOT_INITIALIZED,
 *         CORE_E_INVALID_ARG for a bad level, module or format.
 * @reentrant Reentrant (protected by the internal lock)
 * @isr Not callable from interrupt context
 * @serviceId 0x03
 * @srs SRS_Log_00004
 */
Core_ErrorType Log_Write(Log_LevelType level, Log_ModuleType module, const char *format, ...);

/**
 * @brief Returns the name of a level for logs and tests.
 * @param[in] level Level to name.
 * @return Upper-case name such as "ERROR"; "UNKNOWN" for a value outside
 *         the enumeration.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x04
 * @srs SRS_Log_00001
 */
const char *Log_GetLevelName(Log_LevelType level);

#endif /* LOG_H */
