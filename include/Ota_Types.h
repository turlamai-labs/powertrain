/**
 * @file Ota_Types.h
 * @module Ota
 * @brief Types of the OTA client.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef OTA_TYPES_H
#define OTA_TYPES_H

#include "Conn.h"
#include "Core_Error.h"
#include "Crypto.h"
#include "Ota_Cfg.h"

/** Client states. */
typedef enum
{
    OTA_IDLE = 0,          /* Waiting for commands. */
    OTA_DOWNLOADING,       /* Fetching a package chunk by chunk. */
    OTA_PENDING_CONFIRM    /* Installed with reboot; the final report waits for confirm. */
} Ota_StateType;

/** Result of a download (contract values). */
typedef enum
{
    OTA_DOWNLOAD_OK = 0,
    OTA_DOWNLOAD_HASH_MISMATCH,
    OTA_DOWNLOAD_IO_ERROR,
    OTA_DOWNLOAD_ABORTED
} Ota_DownloadResultType;

/** Result of an installation (contract values). */
typedef enum
{
    OTA_INSTALL_OK = 0,
    OTA_INSTALL_FAILED_ROLLED_BACK,
    OTA_INSTALL_FAILED_PENDING_ROLLBACK
} Ota_InstallResultType;

/** Software record of a software report. */
typedef struct
{
    const char * ecu;     /* Partition or ECU name. */
    const char * id;     /* Software identifier. */
    const char * version; /* Current version. */
} Ota_SoftwareType;

/**
 * @brief Project callbacks of the OTA client.
 * @description
 *   Fetch returns CORE_E_OK with length 0 at the end of the stream and
 *   CORE_E_NOT_FOUND when no data is ready right now. Storage writes the
 *   package at an absolute offset. Install maps to Ucm and reports the
 *   outcome; persist and restore keep the pending confirmation across a
 *   reboot (persist with NULL clears it).
 */
typedef struct
{
    Core_ErrorType (*verifyPackage)(void * user, const char * packageJson, uint32_t packageLength,
                                    const char * signature, uint32_t signatureLength);
    Core_ErrorType (*fetch)(void * user, const char * url, uint32_t urlLength, uint64_t offset,
                            uint8_t * buffer, uint32_t capacity, uint32_t * length);
    Core_ErrorType (*storageWrite)(void * user, uint64_t offset, const uint8_t * data, uint32_t length);
    Core_ErrorType (*install)(void * user, const char * packageJson, uint32_t packageLength,
                              const char * slotPolicyJson, uint32_t slotPolicyLength,
                              Ota_InstallResultType * result, uint8_t * needsReboot, char * detail,
                              uint32_t detailSize);
    Core_ErrorType (*persist)(void * user, const char * assignment); /* NULL clears. */
    Core_ErrorType (*restore)(void * user, char * assignment, uint32_t capacity); /* NOT_FOUND when none. */
    void * user;
} Ota_PortType;

/** Configuration. */
typedef struct
{
    uint32_t chunkSize;      /* Bytes fetched per main function. */
    uint32_t progressEvery;   /* Bytes between download-progress events. */
    uint32_t maxPackageSize; /* Upper bound of a package. */
    const Ota_SoftwareType * software; /* Current software list for software-report. */
    uint32_t softwareCount;
} Ota_ConfigType;

/** Counters. */
typedef struct
{
    uint32_t commands;        /* OTA commands handled. */
    uint32_t reports;         /* software-report events sent. */
    uint32_t downloads;       /* Downloads started. */
    uint32_t downloadFailures;
    uint32_t installs;        /* Installs started. */
    uint32_t installFailures;
    uint32_t rejected;        /* Commands with bad payload or state. */
} Ota_StatsType;

/** One component of a package: byte range end and expected digest. */
typedef struct
{
    uint64_t end;       /* Absolute offset where the component ends. */
    uint8_t digest[32]; /* Expected SHA-256. */
} Ota_ComponentType;

/** Event kept until it can be sent. */
typedef enum
{
    OTA_EVENT_NONE = 0,
    OTA_EVENT_DOWNLOAD_RESULT,
    OTA_EVENT_INSTALL_RESULT,
    OTA_EVENT_FINAL_RESULT,
    OTA_EVENT_SOFTWARE_REPORT
} Ota_PendingEventType;

/** Instance. */
typedef struct
{
    Ota_ConfigType config;
    Ota_PortType port;
    Conn_Type * conn;       /* Session used for events. */
    Crypto_Type * crypto;   /* Hash engine. */
    Ota_StateType state;
    char assignment[OTA_TEXT_MAX]; /* Current assignment. */
    char package[OTA_PACKAGE_MAX]; /* Package object of the current assignment. */
    uint32_t packageLength;
    char url[OTA_URL_MAX];  /* Download location. */
    uint64_t totalBytes;    /* Sum of the component sizes. */
    uint64_t receivedBytes;
    uint64_t nextProgress;
    Ota_ComponentType components[OTA_COMPONENT_MAX]; /* In stream order. */
    uint32_t componentCount;
    uint32_t componentIndex; /* Component being hashed. */
    uint8_t chunk[OTA_CHUNK_MAX]; /* One fetch per main function. */
    Ota_PendingEventType pendingEvent; /* Event waiting for a free slot. */
    Ota_DownloadResultType pendingDownload;
    Ota_InstallResultType pendingInstall;
    char pendingDetail[OTA_TEXT_MAX];
    uint8_t pendingReboot;   /* The kept install-result needs a reboot. */
    uint8_t pendingConfirm;  /* An installation waits for its final report. */
    uint8_t pendingRestored; /* The report is owed after a reboot, not after a command. */
    char pendingAssignment[OTA_TEXT_MAX];
    Ota_StatsType stats;
    uint32_t magic;
} Ota_Type;

#endif /* OTA_TYPES_H */
