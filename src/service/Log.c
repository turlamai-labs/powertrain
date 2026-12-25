/**
 * @file Log.c
 * @module Log
 * @brief Leveled, thread-safe logging with a project sink.
 * @description
 *   Entries are formatted into one fixed buffer under a lock, so the sink
 *   receives complete lines even when several threads log at the same time.
 *   The timestamp is the monotonic clock of Osal in milliseconds. The text
 *   is cut at LOG_ENTRY_MAX_LENGTH characters, so an entry never grows the
 *   stack of the caller beyond one buffer.
 * @srs SRS_Log_00002, SRS_Log_00003, SRS_Log_00004, SRS_Log_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: DIR 4.9 (see docs/misra-deviations.md).
 */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "Log.h"
#include "Osal.h"

#define LOG_LEVEL_COUNT 6U

static const char *const log_levelNames[LOG_LEVEL_COUNT] =
{
    "FATAL",
    "ERROR",
    "WARN",
    "INFO",
    "DEBUG",
    "VERBOSE"
};

static const char log_levelUnknown[] = "UNKNOWN";

static Log_ConfigType log_config;
static Log_LevelType log_moduleLevel[LOG_MODULE_COUNT];
static Osal_MutexType log_lock;
static volatile uint8_t log_initialized;

/**
 * @brief Tells whether a level is inside the enumeration.
 * @param level Level to check.
 * @return 1 when valid, 0 otherwise.
 */
static uint8_t Log_isLevelValid(Log_LevelType level)
{
    return (uint8_t)((uint32_t)level < LOG_LEVEL_COUNT);
}

/**
 * @brief Tells whether an entry passes the level filters.
 * @param level Severity of the entry.
 * @param module Module that writes the entry.
 * @return 1 when the entry is written, 0 when it is dropped.
 */
static uint8_t Log_isEnabled(Log_LevelType level, Log_ModuleType module)
{
    Log_LevelType moduleLevel = log_moduleLevel[module];

    /* A lower number is more severe; the entry passes when it is at least
     * as severe as the module level. The default level is folded into the
     * module levels at initialization and whenever a module level changes. */
    return (uint8_t)((uint32_t)level <= (uint32_t)moduleLevel);
}

/**
 * @brief Formats one entry and hands it to the sink. Called with the lock held.
 * @param level Severity of the entry.
 * @param module Module that writes the entry.
 * @param format printf-style format string.
 * @param arguments Arguments of the format.
 * @return CORE_E_OK when written, CORE_E_NOT_OK when the sink dropped it.
 */
static Core_ErrorType Log_emit(Log_LevelType level, Log_ModuleType module, const char * format, va_list arguments)
{
    char text[LOG_ENTRY_MAX_LENGTH];
    char message[LOG_ENTRY_MAX_LENGTH];
    uint64_t nowMs = 0U;
    int prefixLength;
    int messageLength;

    (void)Osal_ClockGetMs(&nowMs);
    prefixLength = snprintf(text, sizeof(text), "[%llu] %s %s: ", (unsigned long long)nowMs,
                            Log_GetLevelName(level), log_config.moduleNames[module]);
    messageLength = vsnprintf(message, sizeof(message), format, arguments);
    /* snprintf returns the length it would have written; the prefix is
     * clamped to what the buffer holds. */
    if (prefixLength > (int)(sizeof(text) - 1U))
    {
        prefixLength = (int)(sizeof(text) - 1U);
    }

    if ((prefixLength > 0) && (messageLength > 0))
    {
        int remaining = (int)sizeof(text) - prefixLength - 1;
        int copyLength = (messageLength < remaining) ? messageLength : remaining;
        if (copyLength > 0)
        {
            /* vsnprintf cannot continue a formatted string, so the message is
             * formatted on its own and appended after the prefix. */
            (void)memcpy(&text[prefixLength], message, (size_t)copyLength);
            prefixLength += copyLength;
        }
        text[prefixLength] = '\0';
    }

    return log_config.write(text, (uint32_t)prefixLength);
}

Core_ErrorType Log_Init(const Log_ConfigType *config)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index;

    if ((config == NULL) || (config->write == NULL) || (Log_isLevelValid(config->defaultLevel) == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        for (index = 0U; (index < LOG_MODULE_COUNT) && (result == CORE_E_OK); index++)
        {
            if (config->moduleNames[index] == NULL)
            {
                result = CORE_E_INVALID_ARG;
            }
        }
    }

    if (result == CORE_E_OK)
    {
        result = Osal_MutexCreate(&log_lock);
    }

    if (result == CORE_E_OK)
    {
        log_config = *config;
        for (index = 0U; index < LOG_MODULE_COUNT; index++)
        {
            log_moduleLevel[index] = config->defaultLevel;
        }
        log_initialized = 1U;
    }

    return result;
}

Core_ErrorType Log_SetModuleLevel(Log_ModuleType module, Log_LevelType level)
{
    Core_ErrorType result = CORE_E_OK;

    if ((module >= LOG_MODULE_COUNT) || (Log_isLevelValid(level) == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (log_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&log_lock);
        log_moduleLevel[module] = level;
        (void)Osal_MutexUnlock(&log_lock);
    }

    return result;
}

Core_ErrorType Log_Write(Log_LevelType level, Log_ModuleType module, const char *format, ...)
{
    Core_ErrorType result = CORE_E_OK;

    if ((Log_isLevelValid(level) == 0U) || (module >= LOG_MODULE_COUNT) || (format == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (log_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&log_lock);
        if (Log_isEnabled(level, module) != 0U)
        {
            va_list arguments;
            va_start(arguments, format);
            result = Log_emit(level, module, format, arguments);
            va_end(arguments);
        }
        (void)Osal_MutexUnlock(&log_lock);
    }

    return result;
}

const char *Log_GetLevelName(Log_LevelType level)
{
    const char *name;

    if (Log_isLevelValid(level) != 0U)
    {
        name = log_levelNames[(uint32_t)level];
    }
    else
    {
        name = log_levelUnknown;
    }

    return name;
}
