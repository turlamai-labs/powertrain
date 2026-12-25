/**
 * @file Rdiag_Types.h
 * @module Rdiag
 * @brief Types of the remote diagnostic session module.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef RDIAG_TYPES_H
#define RDIAG_TYPES_H

#include "Conn.h"
#include "Core_Error.h"
#include "Sovd.h"
#include "Rdiag_Cfg.h"

/** Configuration of the module. */
typedef struct
{
    uint8_t allowReadWrite; /* Nonzero: the backend may open a read-write session. */
} Rdiag_ConfigType;

/**
 * @brief Project callbacks of the module.
 * @description
 *   Audit records one answered request. It may be NULL; nothing is then
 *   recorded on the vehicle, the backend keeps the request and its answer.
 */
typedef struct
{
    void (*audit)(void * context, const char * session, const char * method, const char * path, uint32_t status);
    void * context; /* Handed to every callback. */
} Rdiag_PortType;

/** Counters. */
typedef struct
{
    uint32_t commands;  /* Commands of the contract handled. */
    uint32_t requests;  /* SOVD requests answered. */
    uint32_t forbidden; /* Requests outside the resources or writes of a read-only session (403). */
    uint32_t rejected;  /* Commands with a bad payload or about an unknown session. */
    uint32_t deferred;  /* Events kept until the channel was free. */
    uint32_t dropped;   /* Answers lost because the queue was full. */
} Rdiag_StatsType;

/** Event kept while the channel waits for an ack. */
typedef enum
{
    RDIAG_EVENT_NONE = 0,
    RDIAG_EVENT_OPENED,
    RDIAG_EVENT_CLOSED,
    RDIAG_EVENT_RESPONSE
} Rdiag_EventType;

/** One queued event. */
typedef struct
{
    Rdiag_EventType type;
    char session[RDIAG_ID_MAX]; /* The session the event is about. */
    char request[RDIAG_ID_MAX]; /* RDIAG_EVENT_RESPONSE only. */
    uint32_t status;            /* RDIAG_EVENT_RESPONSE only. */
    char body[RDIAG_RESPONSE_MAX]; /* RDIAG_EVENT_RESPONSE only: the answer text. */
    char detail[RDIAG_PATH_MAX]; /* RDIAG_EVENT_CLOSED only: why the session ended. */
} Rdiag_QueuedType;

/** Instance. */
typedef struct
{
    Rdiag_ConfigType config;
    Rdiag_PortType port;
    Conn_Type * conn;   /* Session used for events. */
    Sovd_Type * sovd;   /* Service that answers the requests. */
    char session[RDIAG_ID_MAX];  /* Open session; empty when none. */
    char resources[RDIAG_RESOURCE_MAX][RDIAG_PATH_MAX]; /* Resource prefixes of the session. */
    uint32_t resourceCount;
    uint8_t readOnly;  /* Nonzero: the session serves GET only. */
    Rdiag_QueuedType queue[RDIAG_QUEUE_MAX]; /* FIFO of events waiting for a free slot. */
    uint32_t queueHead;
    uint32_t queueCount;
    Rdiag_StatsType stats;
    uint32_t magic;
} Rdiag_Type;

#endif /* RDIAG_TYPES_H */
