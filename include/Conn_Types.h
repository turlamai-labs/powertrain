/**
 * @file Conn_Types.h
 * @module Conn
 * @brief Types of the cloud connectivity module.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef CONN_TYPES_H
#define CONN_TYPES_H

#include "Core_Error.h"
#include "Conn_Cfg.h"

/** Session states. */
typedef enum
{
    CONN_DISCONNECTED = 0, /* No session; the next main function connects. */
    CONN_CONNECTING,       /* Transport connect issued, no session yet. */
    CONN_HELLO_SENT,       /* Session open, hello sent, waiting for welcome. */
    CONN_CONNECTED,        /* Welcome received; commands and events flow. */
    CONN_RECONNECT_WAIT    /* Connection lost; wait before the next attempt. */
} Conn_StateType;

/**
 * @brief Project callbacks of the connectivity module.
 * @description
 *   Transport callbacks return CORE_E_NOT_FOUND when a receive would block.
 *   The signature callback verifies the backend signature over a command body
 *   and returns CORE_E_OK only for a valid signature.
 */
typedef struct
{
    Core_ErrorType (*connect)(void * user, void ** session); /* Opens the TLS session. */
    Core_ErrorType (*send)(void * user, void * session, const uint8_t * data, uint32_t length);
    Core_ErrorType (*receive)(void * user, void * session, uint8_t * buffer, uint32_t capacity,
                              uint32_t * length);
    void (*close)(void * user, void * session);
    Core_ErrorType (*verifyCommand)(void * user, const char * body, uint32_t length,
                                    const char * signature, uint32_t signatureLength);
    uint64_t (*clock)(void * user); /* Milliseconds since 1970-01-01T00:00:00Z. */
    void (*random)(void * user, uint8_t * output, uint32_t length); /* Optional; NULL uses a counter. */
    void (*command)(void * user, const char * type, uint32_t typeLength, const char * body,
                    uint32_t bodyLength);
    void (*event)(void * user, const char * type, Core_ErrorType result); /* Acked (OK) or dropped. */
    void * user;
} Conn_PortType;

/** Configuration. */
typedef struct
{
    uint32_t heartbeatMs;   /* Ack timeout and resend interval. */
    uint32_t reconnectMs;   /* Wait after a lost connection. */
    uint32_t retryMax;      /* Resends of one event before it is dropped. */
    uint32_t helloTimeoutMs; /* Time allowed for the welcome message. */
    const char * vehicleId; /* Identity used in hello. */
    const char * software;  /* JSON array text reported in hello and software-report. */
} Conn_ConfigType;

/** Counters. */
typedef struct
{
    uint32_t sent;      /* Messages handed to the transport. */
    uint32_t received;  /* Message lines handled. */
    uint32_t acked;     /* Events acknowledged. */
    uint32_t retries;   /* Event resends. */
    uint32_t rejected;  /* Commands rejected (signature or sequence). */
    uint32_t reconnects; /* Reconnect attempts. */
} Conn_StatsType;

/** Instance. */
typedef struct
{
    Conn_ConfigType config;
    Conn_PortType port;
    Conn_StateType state;
    void * session;
    uint64_t lastSequence;  /* Highest command sequence accepted. */
    uint64_t lastActivityMs;
    uint64_t lastSendMs;
    uint32_t retryCount;
    uint8_t pendingValid;        /* A event waits for its ack. */
    char pendingId[CONN_ID_MAX];
    char pendingType[CONN_TYPE_MAX];
    char pendingText[CONN_TX_MAX]; /* Full text of the pending event. */
    uint32_t pendingLength;
    char receiveBuffer[CONN_RX_MAX]; /* Partial line being received. */
    uint32_t receiveLength;
    Conn_StatsType stats;
    uint32_t magic; /* CONN_MAGIC once initialized; allows Init on any memory. */
} Conn_Type;

#endif /* CONN_TYPES_H */
