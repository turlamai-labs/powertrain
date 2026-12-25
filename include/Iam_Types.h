/**
 * @file Iam_Types.h
 * @module Iam
 * @brief Types of the access control.
 * @description
 *   Access is a list of rules: a process, a resource and the permission
 *   bits it holds on that resource. Resources of Sm are built from the
 *   service and the method or event id, resources of Ipc and Dm from the
 *   channel or the data identifier.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef IAM_TYPES_H
#define IAM_TYPES_H

#include <stdint.h>

#include "Core_Error.h"
#include "Iam_Cfg.h"

/** Permission bits of a rule. */
#define IAM_PERMISSION_READ 0x01U /* Read a resource (Dm data, Ipc channel). */
#define IAM_PERMISSION_WRITE 0x02U /* Write a resource. */
#define IAM_PERMISSION_INVOKE 0x04U /* Call a method or receive its reply. */
#define IAM_PERMISSION_NOTIFY 0x08U /* Subscribe to an event or receive it. */
#define IAM_PERMISSION_SEND 0x10U /* Send on an Ipc channel. */
#define IAM_PERMISSION_RECEIVE 0x20U /* Receive from an Ipc channel. */

/** Resource of a SOME/IP method or event. */
#define IAM_RESOURCE_SERVICE(service, method) ((((uint32_t)(service)) << 16) | (uint32_t)(method))

/** Rule: a process and its permission bits on one resource. */
typedef struct
{
    uint16_t process; /* Process id. */
    uint16_t reserved; /* Not used. */
    uint32_t resource; /* Resource id. */
    uint8_t permission; /* IAM_PERMISSION_* bits. */
    uint8_t used; /* 1 when the rule is in use. */
} Iam_RuleType;

/** Instance of the service, filled by Iam_Init. */
typedef struct
{
    Iam_RuleType rules[IAM_RULE_MAX]; /* Rules, granted at init or at runtime. */
    uint32_t denied; /* Checks refused since Iam_Init. */
} Iam_Type;

#endif /* IAM_TYPES_H */
