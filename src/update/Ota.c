/**
 * @file Ota.c
 * @module Ota
 * @brief OTA client: download, install and report over the dispatch contract.
 * @description
 *   Commands arrive through Ota_HandleCommand (plugged into the Conn command
 *   callback). A download first verifies the package signature, then is
 *   fetched chunk by chunk in Ota_MainFunction; every component's SHA-256 is
 *   checked at its byte boundary and the bytes go through the storage
 *   callback. Events that cannot be sent right away (another event is
 *   pending) are kept and flushed by the main function. An installation that
 *   needs a reboot keeps a pending confirmation across the reboot through the
 *   persist and restore callbacks; the final report goes out once the session
 *   is connected again.
 * @srs SRS_Ota_00001, SRS_Ota_00002, SRS_Ota_00003, SRS_Ota_00004, SRS_Ota_00005, SRS_Ota_00006
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Ota.h"
#include "Json.h"

/* glibc maps these to _Generic inlines; C99 wants the plain functions. */
#undef strstr
#undef strchr
#undef memchr

/* glibc maps these to _Generic inlines; C99 wants the plain functions. */
#undef strstr
#undef strchr

/** Magic value of an initialized instance. */
#define OTA_MAGIC 0x4F54414CU /* "OTAL" */

/**
 * @brief Copies a string token into a fixed buffer.
 * @param token Token text starting at the quote. Must not be NULL.
 * @param length Bytes of token.
 * @param output Receives the text. Must not be NULL.
 * @param capacity Bytes of output.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Ota_text(const char * token, uint32_t length, char * output, uint32_t capacity)
{
    Core_ErrorType result;
    Json_Token value;

    (void)memset(output, 0, capacity);
    result = Json_Value(token, length, &value);

    if ((result == CORE_E_OK) && (value.type == JSON_STRING))
    {
        if (strlen(value.value.text) >= capacity)
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else
        {
            (void)strcpy(output, value.value.text);
        }
    }
    else if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
    }

    return result;
}

/**
 * @brief Parses a 64 character hex digest.
 * @param text Hex text. Must not be NULL.
 * @param digest Receives 32 bytes. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Ota_hexDigest(const char * text, uint8_t * digest)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index;

    for (index = 0U; (index < 32U) && (result == CORE_E_OK); index++)
    {
        uint32_t value = 0U;
        uint32_t digit;

        for (digit = 0U; (digit < 2U) && (result == CORE_E_OK); digit++)
        {
            const char hex = text[(index * 2U) + digit];
            uint32_t nibble = 16U;

            if ((hex >= '0') && (hex <= '9'))
            {
                nibble = (uint32_t)hex - (uint32_t)'0';
            }
            else if ((hex >= 'a') && (hex <= 'f'))
            {
                nibble = (uint32_t)hex - (uint32_t)'a' + 10U;
            }
            else
            {
                result = CORE_E_INVALID_ARG;
            }

            value = (value * 16U) + nibble;
        }

        digest[index] = (uint8_t)value;
    }

    return result;
}

/**
 * @brief Parses the components of a package into byte ranges and digests.
 * @description Components are read in order; each ends where the next begins. A package
 *   without components is one component of the configured maximum size and its
 *   digest is taken from the top-level sha256.
 * @param packageJson Package object. Must not be NULL.
 * @param ota Instance receiving components and total size. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Ota_parseComponents(const char * packageJson, Ota_Type * ota)
{
    Core_ErrorType result = CORE_E_OK;
    const char * cursor = strstr(packageJson, "\"components\"");
    uint64_t end = 0U;

    (void)memset(ota->components, 0, sizeof(ota->components));
    ota->componentCount = 0U;

    if (cursor == NULL)
    {
        const char * hash = strstr(packageJson, "\"sha256\":\"");

        if (hash != NULL)
        {
            ota->components[0].end = ota->config.maxPackageSize;
            result = Ota_hexDigest(hash + strlen("\"sha256\":\""), ota->components[0].digest);
            ota->componentCount = 1U;
            ota->totalBytes = ota->config.maxPackageSize;
        }
        else
        {
            result = CORE_E_INVALID_ARG;
        }
    }

    while ((result == CORE_E_OK) && (ota->componentCount < OTA_COMPONENT_MAX))
    {
        const char * size = strstr(cursor, "\"size\":");
        const char * hash;

        if (size == NULL)
        {
            break;
        }

        hash = strstr(size, "\"sha256\":\"");

        if (hash == NULL)
        {
            result = CORE_E_INVALID_ARG;
        }
        else
        {
            Ota_ComponentType * component = &ota->components[ota->componentCount];

            end += strtoull(size + strlen("\"size\":"), NULL, 10);
            component->end = end;
            result = Ota_hexDigest(hash + strlen("\"sha256\":\""), component->digest);
            cursor = hash + strlen("\"sha256\":\"");
            ota->componentCount++;
        }
    }

    ota->totalBytes = end;
    return result;
}

/**
 * @brief Sends an event or keeps it when the session is busy.
 * @param ota Instance. Must not be NULL.
 * @param type Event type. Must not be NULL.
 * @param payload Payload object text without braces. Must not be NULL.
 * @param kind Kind kept when the event cannot be sent now.
 * @param deferred Optional flag set when the event was queued instead of sent. May be NULL.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Ota_send(Ota_Type * ota, const char * type, const char * payload,
                               Ota_PendingEventType kind, uint8_t * deferred)
{
    Core_ErrorType result = Conn_SendEvent(ota->conn, type, payload);
    Conn_StateType session = CONN_DISCONNECTED;

    if (deferred != NULL)
    {
        *deferred = 0U;
    }

    /* Only a busy session defers an event; a closed one reports the violation. */
    if ((result == CORE_E_STATE_VIOLATION) && (kind != OTA_EVENT_NONE)
        && (Conn_GetState(ota->conn, &session) == CORE_E_OK) && (session == CONN_CONNECTED))
    {
        ota->pendingEvent = kind; /* Flushed by the main function. */
        result = CORE_E_OK;

        if (deferred != NULL)
        {
            *deferred = 1U;
        }
    }

    return result;
}

/**
 * @brief Sends the download-result event.
 * @param ota Instance. Must not be NULL.
 * @param result Result of the download.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Ota_downloadResult(Ota_Type * ota, Ota_DownloadResultType result)
{
    static const char * const names[] = {"ok", "hash-mismatch", "io-error", "aborted"};
    char payload[OTA_TEXT_MAX + 48U];

    (void)snprintf(payload, sizeof(payload), "\"assignment\":\"%s\",\"result\":\"%s\"", ota->assignment,
                   names[result]);
    ota->pendingDownload = result;
    return Ota_send(ota, "download-result", payload, OTA_EVENT_DOWNLOAD_RESULT, NULL);
}

/**
 * @brief Sends the install-result event.
 * @param ota Instance. Must not be NULL.
 * @param result Result of the installation.
 * @param detail Project detail text; may be NULL.
 * @param needsReboot Nonzero when a reboot is needed before the final report.
 * @param final Nonzero for the confirmed final report.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Ota_installResult(Ota_Type * ota, Ota_InstallResultType result, const char * detail,
                                        uint8_t needsReboot, uint8_t final)
{
    static const char * const names[] = {"ok", "failed-rolled-back", "failed-pending-rollback"};
    char payload[OTA_TEXT_MAX + 96U];

    (void)snprintf(payload, sizeof(payload),
                   "\"assignment\":\"%s\",\"result\":\"%s\",\"detail\":\"%s\",\"reboot\":%s,\"confirmed\":%s",
                   ota->assignment, names[result], (detail != NULL) ? detail : "",
                   (needsReboot != 0U) ? "true" : "false", (final != 0U) ? "true" : "false");
    ota->pendingInstall = result;

    if ((detail != NULL) && (detail != ota->pendingDetail))
    {
        (void)memset(ota->pendingDetail, 0, sizeof(ota->pendingDetail));
        (void)strncpy(ota->pendingDetail, detail, sizeof(ota->pendingDetail) - 1U);
    }

    ota->pendingReboot = needsReboot;
    return Ota_send(ota, "install-result", payload, OTA_EVENT_INSTALL_RESULT, NULL);
}

/**
 * @brief Sends the kept event.
 * @param ota Instance. Must not be NULL.
 * @return CORE_E_OK when nothing is pending or the event went out.
 */
static Core_ErrorType Ota_flush(Ota_Type * ota)
{
    Core_ErrorType result = CORE_E_OK;

    if (ota->pendingEvent == OTA_EVENT_DOWNLOAD_RESULT)
    {
        ota->pendingEvent = OTA_EVENT_NONE;
        result = Ota_downloadResult(ota, ota->pendingDownload);
    }
    else if ((ota->pendingEvent == OTA_EVENT_INSTALL_RESULT) || (ota->pendingEvent == OTA_EVENT_FINAL_RESULT))
    {
        const uint8_t final = (ota->pendingEvent == OTA_EVENT_FINAL_RESULT) ? 1U : 0U;

        ota->pendingEvent = OTA_EVENT_NONE;
        result = Ota_installResult(ota, ota->pendingInstall, ota->pendingDetail, ota->pendingReboot, final);
    }
    else if (ota->pendingEvent == OTA_EVENT_SOFTWARE_REPORT)
    {
        ota->pendingEvent = OTA_EVENT_NONE;
        result = Ota_ReportSoftware(ota);
    }
    else
    {
        /* Nothing pending. */
    }

    return result;
}

/**
 * @brief Extracts the first url of the urls array.
 * @param urls Raw array token. Must not be NULL.
 * @param length Bytes of urls.
 * @param ota Instance receiving the url. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Ota_firstUrl(const char * urls, uint32_t length, Ota_Type * ota)
{
    const char * start = memchr(urls, '"', length);
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (start != NULL)
    {
        const char * end = start + 1;

        while ((end < (urls + length)) && ((*end != '"') || (end[-1] == '\\')))
        {
            end++;
        }

        if (end < (urls + length))
        {
            result = Ota_text(start, (uint32_t)(end - start) + 1U, ota->url, sizeof(ota->url));
        }
    }

    return result;
}

Core_ErrorType Ota_Init(Ota_Type * ota, const Ota_ConfigType * config, const Ota_PortType * port,
                        Conn_Type * conn, Crypto_Type * crypto)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((ota != NULL) && (config != NULL) && (port != NULL) && (conn != NULL) && (crypto != NULL))
    {
        if ((config->chunkSize > 0U) && (config->chunkSize <= OTA_CHUNK_MAX) && (config->progressEvery > 0U)
            && (port->verifyPackage != NULL) && (port->fetch != NULL) && (port->storageWrite != NULL)
            && (port->install != NULL) && (port->persist != NULL) && (port->restore != NULL))
        {
            (void)memset(ota, 0, sizeof(*ota));
            ota->config = *config;
            ota->port = *port;
            ota->conn = conn;
            ota->crypto = crypto;
            ota->state = OTA_IDLE;
            ota->pendingEvent = OTA_EVENT_NONE;
            ota->magic = OTA_MAGIC;

            /* An installation that waited for a reboot keeps its final report. */
            if (port->restore(port->user, ota->pendingAssignment, sizeof(ota->pendingAssignment)) == CORE_E_OK)
            {
                ota->pendingConfirm = 1U;
                ota->pendingRestored = 1U; /* Reported by the main function once connected. */
            }

            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Ota_DeInit(Ota_Type * ota)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (ota != NULL)
    {
        ota->state = OTA_IDLE;
        ota->pendingEvent = OTA_EVENT_NONE;
        ota->pendingConfirm = 0U;
        ota->componentCount = 0U;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Ota_ReportSoftware(Ota_Type * ota)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (ota != NULL)
    {
        char payload[OTA_PACKAGE_MAX];
        Json_Writer writer;
        uint8_t deferred = 0U;
        uint32_t index;

        Json_Init(&writer, payload, sizeof(payload));
        Json_Begin(&writer, 0U);
        Json_Key(&writer, "software");
        Json_Begin(&writer, 1U);

        for (index = 0U; index < ota->config.softwareCount; index++)
        {
            Json_Begin(&writer, 0U);
            Json_Key(&writer, "ecu");
            Json_String(&writer, ota->config.software[index].ecu);
            Json_Key(&writer, "id");
            Json_String(&writer, ota->config.software[index].id);
            Json_Key(&writer, "version");
            Json_String(&writer, ota->config.software[index].version);
            Json_End(&writer, 0U);
        }

        Json_End(&writer, 1U);
        Json_End(&writer, 0U);
        result = Json_Finish(&writer);

        if (result == CORE_E_OK)
        {
            payload[writer.length - 1U] = '\0'; /* The session adds the braces. */
            result = Ota_send(ota, "software-report", &payload[1], OTA_EVENT_SOFTWARE_REPORT, &deferred);

            if ((result == CORE_E_OK) && (deferred == 0U))
            {
                ota->stats.reports++; /* Sent, not merely queued. */
            }
        }
    }

    return result;
}

/**
 * @brief Handles the download command.
 * @param ota Instance. Must not be NULL.
 * @param payload Payload object. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG or CORE_E_STATE_VIOLATION.
 */
static Core_ErrorType Ota_handleDownload(Ota_Type * ota, const char * payload)
{
    Core_ErrorType result = CORE_E_STATE_VIOLATION;

    if (ota->state == OTA_IDLE)
    {
        const char * assignment = NULL;
        const char * packageJson = NULL;
        const char * urls = NULL;
        const char * signature = NULL;
        uint32_t assignmentLength = 0U;
        uint32_t packageLength = 0U;
        uint32_t urlsLength = 0U;
        uint32_t signatureLength = 0U;

        result = CORE_E_INVALID_ARG;

        if ((Json_Find(payload, "assignment", &assignment, &assignmentLength) == CORE_E_OK)
            && (Json_Find(payload, "package", &packageJson, &packageLength) == CORE_E_OK)
            && (Json_Find(payload, "urls", &urls, &urlsLength) == CORE_E_OK)
            && (Json_Find(payload, "signature", &signature, &signatureLength) == CORE_E_OK))
        {
            result = Ota_text(assignment, assignmentLength, ota->assignment, sizeof(ota->assignment));

            if (result == CORE_E_OK)
            {
                result = CORE_E_STATE_VIOLATION; /* Bad package signature. */

                if (ota->port.verifyPackage(ota->port.user, packageJson, packageLength, signature,
                                            signatureLength) == CORE_E_OK)
                {
                    result = CORE_E_OUT_OF_RANGE;

                    if (packageLength < sizeof(ota->package))
                    {
                        (void)memcpy(ota->package, packageJson, packageLength);
                        ota->package[packageLength] = '\0';
                        ota->packageLength = packageLength;
                        result = Ota_parseComponents(ota->package, ota);

                        if (result == CORE_E_OK)
                        {
                            result = Ota_firstUrl(urls, urlsLength, ota);

                            if (result == CORE_E_OK)
                            {
                                ota->receivedBytes = 0U;
                                ota->nextProgress = ota->config.progressEvery;
                                ota->componentIndex = 0U;
                                ota->state = OTA_DOWNLOADING;
                                ota->stats.downloads++;
                                (void)Crypto_HashStart(ota->crypto);
                            }
                        }
                    }
                }
            }
        }
    }

    if (result != CORE_E_OK)
    {
        ota->stats.rejected++;
    }

    return result;
}

/**
 * @brief Handles the install command.
 * @param ota Instance. Must not be NULL.
 * @param payload Payload object. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG or CORE_E_STATE_VIOLATION.
 */
static Core_ErrorType Ota_handleInstall(Ota_Type * ota, const char * payload)
{
    Core_ErrorType result = CORE_E_STATE_VIOLATION;

    if (ota->state == OTA_IDLE)
    {
        const char * assignment = NULL;
        const char * packageJson = NULL;
        const char * policy = NULL;
        uint32_t assignmentLength = 0U;
        uint32_t packageLength = 0U;
        uint32_t policyLength = 0U;

        result = CORE_E_INVALID_ARG;

        if ((Json_Find(payload, "assignment", &assignment, &assignmentLength) == CORE_E_OK)
            && (Json_Find(payload, "package", &packageJson, &packageLength) == CORE_E_OK))
        {
            result = Ota_text(assignment, assignmentLength, ota->assignment, sizeof(ota->assignment));

            if (result == CORE_E_OK)
            {
                uint8_t needsReboot = 0U;
                char detail[OTA_TEXT_MAX];
                Ota_InstallResultType outcome = OTA_INSTALL_OK;

                (void)Json_Find(payload, "slot-policy", &policy, &policyLength); /* Optional. */
                ota->stats.installs++;
                (void)memset(detail, 0, sizeof(detail));

                if (ota->port.install(ota->port.user, packageJson, packageLength, policy, policyLength,
                                     &outcome, &needsReboot, detail, sizeof(detail)) != CORE_E_OK)
                {
                    outcome = OTA_INSTALL_FAILED_ROLLED_BACK;
                }

                if (outcome != OTA_INSTALL_OK)
                {
                    ota->stats.installFailures++;
                }

                if ((outcome == OTA_INSTALL_OK) && (needsReboot != 0U))
                {
                    /* Keep the confirmation across the reboot. */
                    (void)strncpy(ota->pendingAssignment, ota->assignment, sizeof(ota->pendingAssignment) - 1U);
                    ota->pendingConfirm = 1U;
                    (void)ota->port.persist(ota->port.user, ota->pendingAssignment);
                }

                result = Ota_installResult(ota, outcome, detail, needsReboot, 0U);
            }
        }
    }

    if (result != CORE_E_OK)
    {
        ota->stats.rejected++;
    }

    return result;
}

/**
 * @brief Handles the confirm command.
 * @param ota Instance. Must not be NULL.
 * @param payload Payload object. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG or CORE_E_STATE_VIOLATION.
 */
static Core_ErrorType Ota_handleConfirm(Ota_Type * ota, const char * payload)
{
    Core_ErrorType result = CORE_E_STATE_VIOLATION;

    if (ota->pendingConfirm != 0U)
    {
        const char * assignment = NULL;
        uint32_t assignmentLength = 0U;

        result = CORE_E_INVALID_ARG;

        if (Json_Find(payload, "assignment", &assignment, &assignmentLength) == CORE_E_OK)
        {
            char text[OTA_TEXT_MAX];

            result = Ota_text(assignment, assignmentLength, text, sizeof(text));

            if ((result == CORE_E_OK) && (strcmp(text, ota->pendingAssignment) == 0))
            {
                ota->pendingAssignment[0] = '\0';
                ota->pendingConfirm = 0U;
                (void)ota->port.persist(ota->port.user, NULL);
                (void)strncpy(ota->assignment, text, sizeof(ota->assignment) - 1U);
                (void)strncpy(ota->pendingDetail, "healthy", sizeof(ota->pendingDetail) - 1U);
                ota->pendingInstall = OTA_INSTALL_OK;
                ota->pendingReboot = 0U;
                result = Ota_installResult(ota, OTA_INSTALL_OK, ota->pendingDetail, 0U, 1U);
            }
            else
            {
                result = CORE_E_STATE_VIOLATION;
            }
        }
    }

    if (result != CORE_E_OK)
    {
        ota->stats.rejected++;
    }

    return result;
}

/**
 * @brief Fetches one chunk and hashes across component boundaries.
 * @param ota Instance in OTA_DOWNLOADING. Must not be NULL.
 * @return CORE_E_OK while downloading; any other value ends the download with io-error.
 */
static Core_ErrorType Ota_downloadChunk(Ota_Type * ota)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t length = 0U;
    const Core_ErrorType fetched = ota->port.fetch(ota->port.user, ota->url, (uint32_t)strlen(ota->url),
                                                   ota->receivedBytes, ota->chunk, ota->config.chunkSize, &length);

    if (fetched == CORE_E_NOT_FOUND)
    {
        /* No data right now; try again on the next call. */
    }
    else if (fetched != CORE_E_OK)
    {
        (void)Ota_downloadResult(ota, OTA_DOWNLOAD_IO_ERROR);
        ota->stats.downloadFailures++;
        ota->state = OTA_IDLE;
    }
    else if (length == 0U)
    {
        /* End of stream: a component still open must end exactly here. */
        uint8_t digest[32];
        Core_ErrorType compared = CORE_E_OK;

        if (ota->componentIndex < ota->componentCount)
        {
            const Ota_ComponentType * component = &ota->components[ota->componentIndex];

            (void)Crypto_HashFinish(ota->crypto, digest);

            if (memcmp(digest, component->digest, 32U) != 0)
            {
                compared = CORE_E_STATE_VIOLATION;
            }
        }

        if ((compared == CORE_E_OK) && (ota->receivedBytes == ota->totalBytes))
        {
            (void)Ota_downloadResult(ota, OTA_DOWNLOAD_OK);
        }
        else
        {
            (void)Ota_downloadResult(ota, OTA_DOWNLOAD_HASH_MISMATCH);
            ota->stats.downloadFailures++;
        }

        ota->state = OTA_IDLE;
    }
    else
    {
        uint32_t offset = 0U;

        if (ota->port.storageWrite(ota->port.user, ota->receivedBytes, ota->chunk, length) != CORE_E_OK)
        {
            (void)Ota_downloadResult(ota, OTA_DOWNLOAD_IO_ERROR);
            ota->stats.downloadFailures++;
            ota->state = OTA_IDLE;
        }
        else
        {
            while ((offset < length) && (ota->state == OTA_DOWNLOADING))
            {
                Ota_ComponentType * component = &ota->components[ota->componentIndex];
                const uint64_t remaining = (ota->receivedBytes < component->end)
                                                ? (component->end - ota->receivedBytes)
                                                : 0U;
                const uint32_t take = (remaining < (uint64_t)(length - offset)) ? (uint32_t)remaining
                                                                                 : (length - offset);

                (void)Crypto_HashUpdate(ota->crypto, &ota->chunk[offset], take);
                ota->receivedBytes += take;
                offset += take;

                if (ota->receivedBytes == component->end)
                {
                    uint8_t digest[32];

                    (void)Crypto_HashFinish(ota->crypto, digest);

                    if (memcmp(digest, component->digest, 32U) != 0)
                    {
                        (void)Ota_downloadResult(ota, OTA_DOWNLOAD_HASH_MISMATCH);
                        ota->stats.downloadFailures++;
                        ota->state = OTA_IDLE;
                    }
                    else
                    {
                        ota->componentIndex++; /* Past the last one means all digests matched. */

                        if (ota->componentIndex < ota->componentCount)
                        {
                            (void)Crypto_HashStart(ota->crypto);
                        }
                    }
                }
            }

            if ((ota->state == OTA_DOWNLOADING) && (ota->receivedBytes >= ota->nextProgress))
            {
                char payload[OTA_TEXT_MAX + 64U];

                (void)snprintf(payload, sizeof(payload),
                               "\"assignment\":\"%s\",\"received-bytes\":%llu,\"total-bytes\":%llu",
                               ota->assignment, (unsigned long long)ota->receivedBytes,
                               (unsigned long long)ota->totalBytes);
                (void)Ota_send(ota, "download-progress", payload, OTA_EVENT_NONE, NULL);
                ota->nextProgress += ota->config.progressEvery;
            }

            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Ota_MainFunction(Ota_Type * ota)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((ota != NULL) && (ota->magic == OTA_MAGIC))
    {
        Conn_StateType session = CONN_DISCONNECTED;

        result = Conn_MainFunction(ota->conn);
        (void)Conn_GetState(ota->conn, &session);

        /* The final report of a rebooted installation goes out once connected. */
        if ((session == CONN_CONNECTED) && (ota->pendingRestored != 0U) && (ota->pendingConfirm != 0U))
        {
            ota->pendingRestored = 0U;
            (void)strncpy(ota->assignment, ota->pendingAssignment, sizeof(ota->assignment) - 1U);
            ota->pendingAssignment[0] = '\0';
            ota->pendingConfirm = 0U;
            (void)ota->port.persist(ota->port.user, NULL);
            (void)strncpy(ota->pendingDetail, "healthy", sizeof(ota->pendingDetail) - 1U);
            ota->pendingInstall = OTA_INSTALL_OK;
            ota->pendingReboot = 0U;
            (void)Ota_installResult(ota, OTA_INSTALL_OK, ota->pendingDetail, 0U, 1U);
        }

        if ((ota->pendingEvent != OTA_EVENT_NONE) && (ota->state != OTA_DOWNLOADING))
        {
            (void)Ota_flush(ota);
        }

        if (ota->state == OTA_DOWNLOADING)
        {
            (void)Ota_downloadChunk(ota);
        }
    }

    return result;
}

Core_ErrorType Ota_HandleCommand(void * user, const char * type, uint32_t typeLength, const char * payload,
                                 uint32_t payloadLength)
{
    Ota_Type * ota = (Ota_Type *)user;
    Core_ErrorType result = CORE_E_INVALID_ARG;

    (void)payloadLength;

    if ((ota != NULL) && (ota->magic == OTA_MAGIC) && (type != NULL) && (payload != NULL))
    {
        result = CORE_E_NOT_SUPPORTED;

        if ((typeLength == 14U) && (strncmp(type, "\"check-update\"", 14U) == 0))
        {
            ota->stats.commands++;
            result = Ota_ReportSoftware(ota);
        }
        else if ((typeLength == 10U) && (strncmp(type, "\"download\"", 10U) == 0))
        {
            ota->stats.commands++;
            result = Ota_handleDownload(ota, payload);

            if (result == CORE_E_STATE_VIOLATION)
            {
                /* Busy or bad signature: report an aborted download. */
                (void)Ota_downloadResult(ota, OTA_DOWNLOAD_ABORTED);
            }
        }
        else if ((typeLength == 9U) && (strncmp(type, "\"install\"", 9U) == 0))
        {
            ota->stats.commands++;
            result = Ota_handleInstall(ota, payload);
        }
        else if ((typeLength == 9U) && (strncmp(type, "\"confirm\"", 9U) == 0))
        {
            ota->stats.commands++;
            result = Ota_handleConfirm(ota, payload);
        }
    }

    return result;
}

Core_ErrorType Ota_GetState(const Ota_Type * ota, Ota_StateType * state)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((ota != NULL) && (state != NULL))
    {
        *state = ota->state;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Ota_GetStats(const Ota_Type * ota, Ota_StatsType * stats)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((ota != NULL) && (stats != NULL))
    {
        *stats = ota->stats;
        result = CORE_E_OK;
    }

    return result;
}
