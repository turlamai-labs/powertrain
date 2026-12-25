/**
 * @file Rdiag.c
 * @module Rdiag
 * @brief Remote diagnostic sessions: the vehicle side of the dispatch contract.
 * @description
 *   Commands arrive through Rdiag_HandleCommand (plugged into the Conn command
 *   callback next to the OTA client). open-session keeps the identifier, the
 *   mode and the resource prefixes; sovd-request checks the path against the
 *   prefixes and the method against the mode, then runs the request through
 *   the project's Sovd service with the session's mode and restores the
 *   service mode afterwards, so the local server is not affected. The
 *   answer goes out as sovd-response; session-opened and session-closed
 *   report the session. Events that cannot be sent right away are kept in a
 *   small queue and flushed by the main function. Strings longer than a
 *   Json_Token are decoded here, so a path or a body may be longer than
 *   JSON_TEXT_MAX.
 * @srs SRS_Rdiag_00001, SRS_Rdiag_00002, SRS_Rdiag_00003, SRS_Rdiag_00004, SRS_Rdiag_00005, SRS_Rdiag_00006
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <string.h>

#include "Rdiag.h"
#include "Json.h"

/* glibc maps these to _Generic inlines; C99 wants the plain functions. */
#undef strstr
#undef strchr

/** Magic value of an initialized instance. */
#define RDIAG_MAGIC 0x52444941U /* "RDIA" */

/**
 * @brief Reads four hexadecimal digits.
 * @param text Digits. Must not be NULL.
 * @param value Receives the number 0 to 0xFFFF.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_hex4(const char * text, uint32_t * value)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t i;

    *value = 0U;

    for (i = 0U; (i < 4U) && (result == CORE_E_OK); i++)
    {
        const char c = text[i];
        uint32_t digit = 0U;

        if ((c >= '0') && (c <= '9'))
        {
            digit = (uint32_t)(c - '0');
        }
        else if ((c >= 'a') && (c <= 'f'))
        {
            digit = 10U + (uint32_t)(c - 'a');
        }
        else if ((c >= 'A') && (c <= 'F'))
        {
            digit = 10U + (uint32_t)(c - 'A');
        }
        else
        {
            result = CORE_E_INVALID_ARG;
        }

        *value = (*value << 4U) | digit;
    }

    return result;
}

/**
 * @brief Appends one code point in UTF-8.
 * @param cp Code point. Must not be a surrogate.
 * @param output Buffer being filled. Must not be NULL.
 * @param capacity Bytes of output including the terminator.
 * @param used Offset of the next free byte; advanced.
 * @return CORE_E_OK or CORE_E_OUT_OF_RANGE.
 */
static Core_ErrorType Rdiag_utf8(uint32_t cp, char * output, uint32_t capacity, uint32_t * used)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t count;

    if (cp < 0x80U)
    {
        count = 1U;
    }
    else if (cp < 0x800U)
    {
        count = 2U;
    }
    else if (cp < 0x10000U)
    {
        count = 3U;
    }
    else
    {
        count = 4U;
    }

    if ((*used + count) >= capacity)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        const uint32_t offset = *used;

        if (count == 1U)
        {
            output[offset] = (char)cp;
        }
        else
        {
            uint32_t i;

            if (count == 2U)
            {
                output[offset] = (char)(0xC0U | (cp >> 6U));
            }
            else if (count == 3U)
            {
                output[offset] = (char)(0xE0U | (cp >> 12U));
            }
            else
            {
                output[offset] = (char)(0xF0U | (cp >> 18U));
            }

            for (i = 1U; i < count; i++)
            {
                const uint32_t shift = (count - 1U - i) * 6U;
                output[offset + i] = (char)(0x80U | ((cp >> shift) & 0x3FU));
            }
        }

        *used = offset + count;
    }

    return result;
}

/**
 * @brief Decodes a JSON string token into a fixed buffer.
 * @description
 *   Escapes are resolved (including \u with surrogate pairs); any other byte
 *   is copied as is, so UTF-8 text passes through unchanged.
 * @param token String token including the quotes. Must not be NULL.
 * @param length Bytes of token.
 * @param output Receives the text, zero terminated. Must not be NULL.
 * @param capacity Bytes of output including the terminator.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_unescape(const char * token, uint32_t length, char * output, uint32_t capacity)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    uint32_t i = 1U;
    uint32_t used = 0U;

    (void)memset(output, 0, capacity);

    if ((length >= 2U) && (token[0] == '"') && (token[length - 1U] == '"'))
    {
        result = CORE_E_OK;
    }

    while ((result == CORE_E_OK) && (i < (length - 1U)))
    {
        const char c = token[i];

        if (c == '"')
        {
            result = CORE_E_INVALID_ARG; /* Ends early: not a string token. */
        }
        else if (c != '\\')
        {
            if ((used + 1U) >= capacity)
            {
                result = CORE_E_OUT_OF_RANGE;
            }
            else
            {
                output[used] = c;
                used++;
            }

            i++;
        }
        else
        {
            /* An escape: one more character must follow inside the token. */
            const char e = token[i + 1U];
            char plain = '\0';

            i += 2U;

            switch (e)
            {
                case '"': plain = '"'; break;
                case '\\': plain = '\\'; break;
                case '/': plain = '/'; break;
                case 'b': plain = '\b'; break;
                case 'f': plain = '\f'; break;
                case 'n': plain = '\n'; break;
                case 'r': plain = '\r'; break;
                case 'u':
                {
                    uint32_t cp;

                    result = Rdiag_hex4(&token[i], &cp);
                    i += 4U;

                    if ((result == CORE_E_OK) && (cp >= 0xD800U) && (cp <= 0xDBFFU) && (token[i] == '\\')
                        && (token[i + 1U] == 'u'))
                    {
                        uint32_t low;
                        result = Rdiag_hex4(&token[i + 2U], &low);
                        i += 6U;

                        if ((result == CORE_E_OK) && (low >= 0xDC00U) && (low <= 0xDFFFU))
                        {
                            cp = 0x10000U + ((cp - 0xD800U) << 10U) + (low - 0xDC00U);
                        }
                        else if (result == CORE_E_OK)
                        {
                            result = CORE_E_INVALID_ARG;
                        }
                    }

                    if (result == CORE_E_OK)
                    {
                        result = Rdiag_utf8(cp, output, capacity, &used);
                    }

                    break;
                }
                default:
                    result = CORE_E_INVALID_ARG;
                    break;
            }

            if (plain != '\0')
            {
                if ((used + 1U) >= capacity)
                {
                    result = CORE_E_OUT_OF_RANGE;
                }
                else
                {
                    output[used] = plain;
                    used++;
                }
            }
        }
    }

    return result;
}

/**
 * @brief Reads a string member of a payload object.
 * @param payload Payload object including braces. Must not be NULL.
 * @param key Member name. Must not be NULL.
 * @param output Receives the text. Must not be NULL.
 * @param capacity Bytes of output.
 * @return CORE_E_OK, CORE_E_NOT_FOUND, CORE_E_OUT_OF_RANGE or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_member(const char * payload, const char * key, char * output, uint32_t capacity)
{
    Core_ErrorType result;
    const char * start = NULL;
    uint32_t length = 0U;

    result = Json_Find(payload, key, &start, &length);

    if (result == CORE_E_OK)
    {
        result = Rdiag_unescape(start, length, output, capacity);
    }
    else
    {
        (void)memset(output, 0, capacity);
    }

    return result;
}

/**
 * @brief Whether a byte of a token is escaped.
 * @param token Token text. Must not be NULL.
 * @param position Index of the byte.
 * @return Nonzero when an odd number of backslashes precedes the byte.
 */
static uint8_t Rdiag_escaped(const char * token, uint32_t position)
{
    uint32_t backslashes = 0U;
    uint32_t i = position;

    while ((i > 0U) && (token[i - 1U] == '\\'))
    {
        backslashes++;
        i--;
    }

    return (uint8_t)((backslashes % 2U) != 0U);
}

/**
 * @brief Reads the n-th string of a raw array token.
 * @param raw Array token including the brackets. Must not be NULL.
 * @param rawLength Bytes of raw.
 * @param index Zero-based position of the string.
 * @param output Receives the text. Must not be NULL.
 * @param capacity Bytes of output.
 * @return CORE_E_OK, CORE_E_NOT_FOUND when the array has no such string, CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_arrayString(const char * raw, uint32_t rawLength, uint32_t index, char * output,
                                        uint32_t capacity)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;
    uint32_t position = 0U;

    (void)memset(output, 0, capacity);

    while ((position < rawLength) && (result == CORE_E_NOT_FOUND))
    {
        if ((raw[position] == '"') && (Rdiag_escaped(raw, position) == 0U))
        {
            /* Find the closing quote of this string. */
            uint32_t end = position + 1U;

            while ((end < rawLength) && ((raw[end] != '"') || (Rdiag_escaped(raw, end) != 0U)))
            {
                end++;
            }

            if (end >= rawLength)
            {
                result = CORE_E_INVALID_ARG;
            }
            else if (index == 0U)
            {
                result = Rdiag_unescape(&raw[position], (end - position) + 1U, output, capacity);
                position = end + 1U;
            }
            else
            {
                index--;
                position = end + 1U;
            }
        }
        else
        {
            position++;
        }
    }

    return result;
}

/**
 * @brief Whether a path lies under one of the resource prefixes.
 * @description
 *   A prefix matches the whole path or its first segments; the next
 *   character after the prefix is a slash, so /vehicle/app does not cover
 *   /vehicle/apps.
 * @param rdiag Instance. Must not be NULL.
 * @param path Absolute path without the query. Must not be NULL.
 * @return Nonzero when the path is covered.
 */
static uint8_t Rdiag_within(const Rdiag_Type * rdiag, const char * path)
{
    uint8_t covered = 0U;
    uint32_t i;

    for (i = 0U; (i < rdiag->resourceCount) && (covered == 0U); i++)
    {
        const char * prefix = rdiag->resources[i];
        const size_t length = strlen(prefix);

        if (strncmp(path, prefix, length) == 0)
        {
            covered = (uint8_t)((path[length] == '\0') || (path[length] == '/'));
        }
    }

    return covered;
}

/**
 * @brief Copies a path and cuts the query off.
 * @param payload Payload object including braces. Must not be NULL.
 * @param output Receives the path. Must not be NULL.
 * @param capacity Bytes of output.
 * @return CORE_E_OK, CORE_E_NOT_FOUND, CORE_E_OUT_OF_RANGE or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_path(const char * payload, char * output, uint32_t capacity)
{
    Core_ErrorType result = Rdiag_member(payload, "path", output, capacity);
    char * query;

    if (result == CORE_E_OK)
    {
        query = strchr(output, '?');

        if (query != NULL)
        {
            *query = '\0';
        }

        if (output[0] != '/')
        {
            result = CORE_E_INVALID_ARG;
        }
    }

    return result;
}

/**
 * @brief Maps a method name to the Sovd method.
 * @param method Name such as "GET". Must not be NULL.
 * @return The Sovd method; SOVD_METHOD_UNKNOWN for anything else.
 */
static Sovd_MethodType Rdiag_method(const char * method)
{
    Sovd_MethodType result = SOVD_METHOD_UNKNOWN;

    if (strcmp(method, "GET") == 0)
    {
        result = SOVD_METHOD_GET;
    }
    else if (strcmp(method, "PUT") == 0)
    {
        result = SOVD_METHOD_PUT;
    }
    else if (strcmp(method, "POST") == 0)
    {
        result = SOVD_METHOD_POST;
    }
    else if (strcmp(method, "DELETE") == 0)
    {
        result = SOVD_METHOD_DELETE;
    }
    else
    {
        /* Anything else answers 405 through the service. */
    }

    return result;
}

/**
 * @brief Names the type of a queued event.
 * @param entry Queued event. Must not be NULL.
 * @return The event type of the contract. Must not be NULL.
 */
static const char * Rdiag_eventName(const Rdiag_QueuedType * entry)
{
    const char * name = "session-opened";

    if (entry->type == RDIAG_EVENT_RESPONSE)
    {
        name = "sovd-response";
    }
    else if (entry->type == RDIAG_EVENT_CLOSED)
    {
        name = "session-closed";
    }
    else
    {
        /* RDIAG_EVENT_OPENED. */
    }

    return name;
}

/**
 * @brief Builds the payload text of a queued event.
 * @param entry Queued event. Must not be NULL.
 * @param buffer Receives the payload without braces. May be NULL to measure.
 * @param capacity Bytes of buffer including the terminator.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_payload(const Rdiag_QueuedType * entry, char * buffer, uint32_t capacity)
{
    Json_Writer writer;
    Core_ErrorType result;

    (void)memset(&writer, 0, sizeof(writer));
    Json_Init(&writer, buffer, capacity);
    Json_Key(&writer, "session");
    Json_String(&writer, entry->session);

    if (entry->type == RDIAG_EVENT_RESPONSE)
    {
        Json_Key(&writer, "request");
        Json_String(&writer, entry->request);
        Json_Key(&writer, "status");
        Json_Uint(&writer, entry->status);
        Json_Key(&writer, "body");
        Json_String(&writer, entry->body);
    }
    else if ((entry->type == RDIAG_EVENT_CLOSED) && (entry->detail[0] != '\0'))
    {
        Json_Key(&writer, "detail");
        Json_String(&writer, entry->detail);
    }
    else
    {
        /* session-opened, and session-closed without a detail. */
    }

    result = Json_Finish(&writer);

    if (result != CORE_E_OK)
    {
        result = CORE_E_OUT_OF_RANGE;
    }

    return result;
}

/**
 * @brief Sends one event; an answer that does not fit becomes a short 500.
 * @description
 *   The request must not stay unanswered, so a response too long for the
 *   channel line is replaced by a short internal error answer.
 * @param rdiag Instance. Must not be NULL.
 * @param entry Event to send. Must not be NULL.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION when the channel is closed or busy,
 *         CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Rdiag_send(Rdiag_Type * rdiag, const Rdiag_QueuedType * entry)
{
    char buffer[CONN_TX_MAX];
    Core_ErrorType result = Rdiag_payload(entry, buffer, sizeof(buffer));

    if (result == CORE_E_OUT_OF_RANGE)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else if (result == CORE_E_OK)
    {
        result = Conn_SendEvent(rdiag->conn, Rdiag_eventName(entry), buffer);
    }

    if ((result == CORE_E_RESOURCE_UNAVAILABLE) && (entry->type == RDIAG_EVENT_RESPONSE))
    {
        Rdiag_QueuedType brief;
        (void)memset(&brief, 0, sizeof(brief));
        brief.type = RDIAG_EVENT_RESPONSE;
        (void)strcpy(brief.session, entry->session);
        (void)strcpy(brief.request, entry->request);
        brief.status = SOVD_STATUS_INTERNAL_ERROR;
        (void)strcpy(brief.body, "{\"error\":\"answer too large for the channel\"}");
        (void)Rdiag_payload(&brief, buffer, sizeof(buffer));
        result = Conn_SendEvent(rdiag->conn, "sovd-response", buffer);
    }

    return result;
}

/**
 * @brief Sends an event now or keeps it in the queue.
 * @param rdiag Instance. Must not be NULL.
 * @param entry Event to send. Must not be NULL.
 * @return CORE_E_OK when sent or kept, CORE_E_STATE_VIOLATION when the channel
 *         is closed, CORE_E_RESOURCE_UNAVAILABLE when the queue is full.
 */
static Core_ErrorType Rdiag_emit(Rdiag_Type * rdiag, const Rdiag_QueuedType * entry)
{
    Core_ErrorType result = Rdiag_send(rdiag, entry);

    if (result == CORE_E_OK)
    {
        return result;
    }

    if (result == CORE_E_STATE_VIOLATION)
    {
        Conn_StateType state = CONN_DISCONNECTED;

        /* Only a busy channel keeps the event; a closed one reports the violation. */
        (void)Conn_GetState(rdiag->conn, &state);

        if (state != CONN_CONNECTED)
        {
            return result;
        }
    }

    if (rdiag->queueCount >= RDIAG_QUEUE_MAX)
    {
        rdiag->stats.dropped++;
        return CORE_E_RESOURCE_UNAVAILABLE;
    }

    {
        const uint32_t slot = (rdiag->queueHead + rdiag->queueCount) % RDIAG_QUEUE_MAX;
        rdiag->queue[slot] = *entry;
        rdiag->queueCount++;
        rdiag->stats.deferred++;
    }

    return CORE_E_OK;
}

/**
 * @brief Handles the open-session command.
 * @param rdiag Instance. Must not be NULL.
 * @param payload Payload object including braces. Must not be NULL.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION, CORE_E_INVALID_ARG or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Rdiag_open(Rdiag_Type * rdiag, const char * payload)
{
    Core_ErrorType result;
    Rdiag_QueuedType event;
    char mode[RDIAG_ID_MAX];
    char session[RDIAG_ID_MAX];

    (void)memset(&event, 0, sizeof(event));

    if (rdiag->session[0] != '\0')
    {
        /* The backend allows one session per vehicle; a second one is refused. */
        rdiag->stats.rejected++;
        return CORE_E_STATE_VIOLATION;
    }

    result = Rdiag_member(payload, "session", session, sizeof(session));

    if (result != CORE_E_OK)
    {
        rdiag->stats.rejected++;
        return result;
    }

    result = Rdiag_member(payload, "mode", mode, sizeof(mode));

    if ((result != CORE_E_OK) || (strcmp(mode, "read-only") != 0))
    {
        if (strcmp(mode, "read-write") != 0)
        {
            rdiag->stats.rejected++;
            return (result == CORE_E_OK) ? CORE_E_INVALID_ARG : result;
        }
    }

    /* A read-write session needs the project's permission. */
    if ((strcmp(mode, "read-write") == 0) && (rdiag->config.allowReadWrite == 0U))
    {
        (void)strcpy(event.session, session);
        event.type = RDIAG_EVENT_CLOSED;
        (void)strcpy(event.detail, "read-write sessions are not allowed");
        (void)Rdiag_emit(rdiag, &event);
        rdiag->stats.rejected++;
        return CORE_E_STATE_VIOLATION;
    }

    rdiag->resourceCount = 0U;

    {
        const char * raw = NULL;
        uint32_t rawLength = 0U;

        if (result == CORE_E_OK)
        {
            result = Json_Find(payload, "resources", &raw, &rawLength);
        }

        while (result == CORE_E_OK)
        {
            if (rdiag->resourceCount >= RDIAG_RESOURCE_MAX)
            {
                result = CORE_E_OUT_OF_RANGE;
            }
            else
            {
                result = Rdiag_arrayString(raw, rawLength, rdiag->resourceCount,
                                            rdiag->resources[rdiag->resourceCount],
                                            sizeof(rdiag->resources[0]));
            }

            if (result == CORE_E_OK)
            {
                rdiag->resourceCount++;
            }
        }

        if (result == CORE_E_NOT_FOUND)
        {
            result = (rdiag->resourceCount > 0U) ? CORE_E_OK : CORE_E_INVALID_ARG;
        }
    }

    if (result != CORE_E_OK)
    {
        rdiag->resourceCount = 0U;
        rdiag->stats.rejected++;
        return result;
    }

    (void)strcpy(rdiag->session, session);
    rdiag->readOnly = (uint8_t)(strcmp(mode, "read-only") == 0);
    (void)strcpy(event.session, session);
    event.type = RDIAG_EVENT_OPENED;
    result = Rdiag_emit(rdiag, &event);

    if (result != CORE_E_OK)
    {
        /* Nobody learned about the session: it does not exist. */
        rdiag->session[0] = '\0';
        rdiag->resourceCount = 0U;
    }

    return result;
}

/**
 * @brief Handles the close-session command.
 * @param rdiag Instance. Must not be NULL.
 * @param payload Payload object including braces. Must not be NULL.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_closeCommand(Rdiag_Type * rdiag, const char * payload)
{
    Core_ErrorType result;
    char session[RDIAG_ID_MAX];

    result = Rdiag_member(payload, "session", session, sizeof(session));

    if (result != CORE_E_OK)
    {
        rdiag->stats.rejected++;
    }
    else if (strcmp(session, rdiag->session) == 0)
    {
        result = Rdiag_Close(rdiag, NULL);
    }
    else
    {
        /* Another session: the backend closed it while the vehicle was away. */
    }

    return result;
}

/**
 * @brief Handles the sovd-request command.
 * @param rdiag Instance. Must not be NULL.
 * @param payload Payload object including braces. Must not be NULL.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Rdiag_request(Rdiag_Type * rdiag, const char * payload)
{
    Core_ErrorType result;
    Rdiag_QueuedType event;
    char session[RDIAG_ID_MAX];
    char method[RDIAG_ID_MAX];
    char path[RDIAG_PATH_MAX];
    char body[RDIAG_BODY_MAX];
    uint32_t bodyLength = 0U;
    const char * start = NULL;
    uint32_t length = 0U;
    Sovd_MethodType sovdMethod;

    (void)memset(&event, 0, sizeof(event));
    (void)memset(body, 0, sizeof(body));
    event.type = RDIAG_EVENT_RESPONSE;

    result = Rdiag_member(payload, "request", event.request, sizeof(event.request));

    if (result != CORE_E_OK)
    {
        rdiag->stats.rejected++;
        return result;
    }

    result = Rdiag_member(payload, "session", session, sizeof(session));

    if (result != CORE_E_OK)
    {
        rdiag->stats.rejected++;
        return result;
    }

    if (strcmp(session, rdiag->session) != 0)
    {
        /* Not this session: nothing is answered, the backend dropped it. */
        rdiag->stats.rejected++;
        return CORE_E_OK;
    }

    (void)strcpy(event.session, session);
    result = Rdiag_member(payload, "method", method, sizeof(method));

    if (result != CORE_E_OK)
    {
        rdiag->stats.rejected++;
        return result;
    }

    result = Rdiag_path(payload, path, sizeof(path));

    if (result != CORE_E_OK)
    {
        rdiag->stats.rejected++;
        return result;
    }

    sovdMethod = Rdiag_method(method);

    if ((rdiag->readOnly != 0U) && (sovdMethod != SOVD_METHOD_GET))
    {
        /* A read-only session serves nothing but GET, whatever the resources. */
        event.status = SOVD_STATUS_FORBIDDEN;
        (void)strcpy(event.body, "{\"error\":\"read-only session\"}");
        rdiag->stats.forbidden++;
    }
    else if (Rdiag_within(rdiag, path) == 0U)
    {
        event.status = SOVD_STATUS_FORBIDDEN;
        (void)strcpy(event.body, "{\"error\":\"resource outside the session\"}");
        rdiag->stats.forbidden++;
    }
    else
    {
        Sovd_ModeType saved = rdiag->sovd->mode;

        if (Json_Find(payload, "body", &start, &length) == CORE_E_OK)
        {
            result = Rdiag_unescape(start, length, body, sizeof(body));
            bodyLength = (uint32_t)strlen(body);
        }

        if (result == CORE_E_OK)
        {
            /* Run with the session's mode; the service's own mode comes back afterwards. */
            (void)Sovd_SetMode(rdiag->sovd, (rdiag->readOnly != 0U) ? SOVD_MODE_READ_ONLY : SOVD_MODE_READ_WRITE);
            result = Sovd_Handle(rdiag->sovd, sovdMethod, path, (bodyLength > 0U) ? (const uint8_t *)body : NULL,
                                 bodyLength, event.body, sizeof(event.body), &event.status, &length);
            (void)Sovd_SetMode(rdiag->sovd, saved);
        }

        if (result != CORE_E_OK)
        {
            event.status = SOVD_STATUS_INTERNAL_ERROR;
            (void)strcpy(event.body, "{\"error\":\"request could not be served\"}");
        }
    }

    rdiag->stats.requests++;

    if (rdiag->port.audit != NULL)
    {
        rdiag->port.audit(rdiag->port.context, session, method, path, event.status);
    }

    (void)Rdiag_emit(rdiag, &event);

    return CORE_E_OK;
}

/**
 * @brief Checks whether an instance is initialized.
 * @param rdiag Instance. May be NULL.
 * @return Nonzero when the instance can be used.
 */
static uint8_t Rdiag_valid(const Rdiag_Type * rdiag)
{
    return (uint8_t)((rdiag != NULL) && (rdiag->magic == RDIAG_MAGIC));
}

Core_ErrorType Rdiag_Init(Rdiag_Type * rdiag, const Rdiag_ConfigType * config, const Rdiag_PortType * port,
                          Conn_Type * conn, Sovd_Type * sovd)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((rdiag != NULL) && (config != NULL) && (conn != NULL) && (sovd != NULL))
    {
        (void)memset(rdiag, 0, sizeof(*rdiag));
        rdiag->config = *config;

        if (port != NULL)
        {
            rdiag->port = *port;
        }

        rdiag->conn = conn;
        rdiag->sovd = sovd;
        rdiag->magic = RDIAG_MAGIC;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Rdiag_DeInit(Rdiag_Type * rdiag)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (Rdiag_valid(rdiag))
    {
        rdiag->magic = 0U;
        rdiag->session[0] = '\0';
        rdiag->resourceCount = 0U;
        rdiag->queueCount = 0U;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Rdiag_MainFunction(Rdiag_Type * rdiag)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (Rdiag_valid(rdiag))
    {
        result = CORE_E_OK;

        while ((rdiag->queueCount > 0U) && (result == CORE_E_OK))
        {
            result = Rdiag_send(rdiag, &rdiag->queue[rdiag->queueHead]);

            if (result == CORE_E_OK)
            {
                rdiag->queueHead = (rdiag->queueHead + 1U) % RDIAG_QUEUE_MAX;
                rdiag->queueCount--;
            }
        }

        /* A busy or closed channel keeps the queue; that is not an error. */
        if ((result == CORE_E_STATE_VIOLATION) || (result == CORE_E_RESOURCE_UNAVAILABLE))
        {
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Rdiag_HandleCommand(void * user, const char * type, uint32_t typeLength, const char * payload,
                                   uint32_t payloadLength)
{
    Rdiag_Type * rdiag = (Rdiag_Type *)user;
    Core_ErrorType result = CORE_E_INVALID_ARG;

    (void)payloadLength;

    if (Rdiag_valid(rdiag) && (type != NULL) && (payload != NULL))
    {
        result = CORE_E_NOT_SUPPORTED;

        if ((typeLength == 14U) && (strncmp(type, "\"open-session\"", 14U) == 0))
        {
            rdiag->stats.commands++;
            result = Rdiag_open(rdiag, payload);
        }
        else if ((typeLength == 15U) && (strncmp(type, "\"close-session\"", 15U) == 0))
        {
            rdiag->stats.commands++;
            result = Rdiag_closeCommand(rdiag, payload);
        }
        else if ((typeLength == 14U) && (strncmp(type, "\"sovd-request\"", 14U) == 0))
        {
            rdiag->stats.commands++;
            result = Rdiag_request(rdiag, payload);
        }
    }

    return result;
}

Core_ErrorType Rdiag_Close(Rdiag_Type * rdiag, const char * detail)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (Rdiag_valid(rdiag))
    {
        result = CORE_E_OK;

        if (rdiag->session[0] != '\0')
        {
            Rdiag_QueuedType event;
            (void)memset(&event, 0, sizeof(event));
            event.type = RDIAG_EVENT_CLOSED;
            (void)strcpy(event.session, rdiag->session);

            if (detail != NULL)
            {
                (void)strncpy(event.detail, detail, sizeof(event.detail) - 1U);
            }

            rdiag->session[0] = '\0';
            rdiag->resourceCount = 0U;
            result = Rdiag_emit(rdiag, &event);
        }
    }

    return result;
}

Core_ErrorType Rdiag_GetStats(const Rdiag_Type * rdiag, Rdiag_StatsType * stats)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (Rdiag_valid(rdiag) && (stats != NULL))
    {
        *stats = rdiag->stats;
        result = CORE_E_OK;
    }

    return result;
}
