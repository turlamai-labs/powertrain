/**
 * @file Iam.c
 * @module Iam
 * @brief Access control of processes to services and resources.
 * @description
 *   The rule table is a flat array; every lookup is a linear scan which is
 *   acceptable for the few dozen rules of a project. Checks are lock free
 *   so they may run from any context; grant and revoke must be serialized
 *   by the integrator.
 * @srs SRS_Iam_00001, SRS_Iam_00002, SRS_Iam_00003, SRS_Iam_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <stddef.h>

#include "Iam.h"

/**
 * @brief Finds the rule of a process and resource.
 * @param iam Instance. Must not be NULL.
 * @param process Process id.
 * @param resource Resource id.
 * @return The rule, or NULL when there is none.
 */
static Iam_RuleType * Iam_find(Iam_Type * iam, uint16_t process, uint32_t resource)
{
    uint32_t index;
    Iam_RuleType * found = NULL;

    for (index = 0U; index < IAM_RULE_MAX; index++)
    {
        if ((iam->rules[index].used != 0U) && (iam->rules[index].process == process) &&
            (iam->rules[index].resource == resource))
        {
            found = &iam->rules[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Finds a free rule slot.
 * @param iam Instance. Must not be NULL.
 * @return The slot, or NULL when the table is full.
 */
static Iam_RuleType * Iam_findFree(Iam_Type * iam)
{
    uint32_t index;
    Iam_RuleType * found = NULL;

    for (index = 0U; index < IAM_RULE_MAX; index++)
    {
        if (iam->rules[index].used == 0U)
        {
            found = &iam->rules[index];
            break;
        }
    }

    return found;
}

Core_ErrorType Iam_Init(Iam_Type * iam, const Iam_RuleType * rules, uint32_t ruleCount)
{
    Core_ErrorType result;

    if (iam == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((rules == NULL) && (ruleCount != 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint32_t index;

        for (index = 0U; index < IAM_RULE_MAX; index++)
        {
            iam->rules[index].used = 0U;
        }
        iam->denied = 0U;
        result = CORE_E_OK;

        for (index = 0U; (index < ruleCount) && (result == CORE_E_OK); index++)
        {
            if (rules[index].permission != 0U)
            {
                result = Iam_Grant(iam, rules[index].process, rules[index].resource, rules[index].permission);
            }
        }
    }

    return result;
}

Core_ErrorType Iam_Check(Iam_Type * iam, uint16_t process, uint32_t resource, uint8_t permission)
{
    Core_ErrorType result;

    if (iam == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const Iam_RuleType * rule = Iam_find(iam, process, resource);

        if ((rule != NULL) && ((rule->permission & permission) == permission) && (permission != 0U))
        {
            result = CORE_E_OK;
        }
        else
        {
            iam->denied++;
            result = CORE_E_NOT_ALLOWED;
        }
    }

    return result;
}

Core_ErrorType Iam_Grant(Iam_Type * iam, uint16_t process, uint32_t resource, uint8_t permission)
{
    Core_ErrorType result;

    if ((iam == NULL) || (permission == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        Iam_RuleType * rule = Iam_find(iam, process, resource);

        if (rule == NULL)
        {
            rule = Iam_findFree(iam);
        }

        if (rule == NULL)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            rule->process = process;
            rule->reserved = 0U;
            rule->resource = resource;
            rule->permission = (uint8_t)(rule->permission | permission);
            rule->used = 1U;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Iam_Revoke(Iam_Type * iam, uint16_t process, uint32_t resource, uint8_t permission)
{
    Core_ErrorType result;

    if (iam == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        Iam_RuleType * rule = Iam_find(iam, process, resource);

        if (rule == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            rule->permission = (uint8_t)(rule->permission & (uint8_t)~permission);

            if (rule->permission == 0U)
            {
                rule->used = 0U;
            }
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Iam_GetPermission(const Iam_Type * iam, uint16_t process, uint32_t resource, uint8_t * permission)
{
    Core_ErrorType result;

    if ((iam == NULL) || (permission == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const Iam_RuleType * rule = Iam_find((Iam_Type *)(uintptr_t)iam, process, resource);

        *permission = (rule != NULL) ? rule->permission : 0U;
        result = CORE_E_OK;
    }

    return result;
}

uint32_t Iam_GetDeniedCount(const Iam_Type * iam)
{
    return (iam != NULL) ? iam->denied : 0U;
}

Core_ErrorType Iam_SmAccess(void * context, uint16_t process, uint16_t service, uint16_t method, uint8_t permission)
{
    Core_ErrorType result;

    if (context == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const uint8_t bits = (permission == SM_PERMISSION_NOTIFY) ? IAM_PERMISSION_NOTIFY : IAM_PERMISSION_INVOKE;

        /* Replies carry the event bit of the method id; the resource is the method itself. */
        result = Iam_Check((Iam_Type *)context, process, IAM_RESOURCE_SERVICE(service, method & 0x7FFFU), bits);
    }

    return result;
}
