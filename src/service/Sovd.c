/**
 * @file Sovd.c
 * @module Sovd
 * @brief Vehicle diagnostics service: HTTP parsing, resource routing, JSON coding, WebSocket frames.
 * @description
 *   Sovd_ParseHttp takes the request line and finds the body. Sovd_Handle
 *   routes the path to a resource, asks the port for the content and
 *   encodes the answer as JSON; every branch ends in an HTTP status. The
 *   JSON writer is a small cursor over a fixed buffer with escaping; the
 *   reader only extracts one value of an object by key. WebSocket frames
 *   are encoded unmasked (server) and decoded masked (client).
 * @srs SRS_Sovd_00001, SRS_Sovd_00002, SRS_Sovd_00003, SRS_Sovd_00004, SRS_Sovd_00005,
 *      SRS_Sovd_00006, SRS_Sovd_00007, SRS_Sovd_00008
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). All rights reserved.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Sovd.h"

/* glibc maps these to _Generic inlines; C99 wants the plain functions. */
#undef strstr
#undef strchr

/** Path segments handled by the router. */
#define SOVD_SEGMENT_MAX 6U

/** Bytes of one fault record. */
#define SOVD_FAULT_RECORD 4U

/** Hex digits of one byte. */
#define SOVD_HEX_LENGTH 2U

/** Cursor over a fixed buffer that writes JSON text. */
typedef struct
{
    char * buffer; /* Output buffer. */
    uint32_t capacity; /* Bytes available including the terminator. */
    uint32_t length; /* Bytes written so far. */
    uint8_t ok; /* Nonzero while everything fit. */
} Sovd_Json;

/**
 * @brief Appends raw text when it fits.
 * @param json Writer. Must not be NULL.
 * @param text Text. Must not be NULL.
 */
static void Sovd_jsonRaw(Sovd_Json * json, const char * text)
{
    const uint32_t size = (uint32_t)strlen(text);

    if ((json->length + size) < json->capacity)
    {
        (void)memcpy(&json->buffer[json->length], text, size);
        json->length += size;
    }
    else
    {
        json->ok = 0U;
    }
}

/**
 * @brief Appends a string with quotes and escaping.
 * @param json Writer. Must not be NULL.
 * @param text String. Must not be NULL.
 */
static void Sovd_jsonString(Sovd_Json * json, const char * text)
{
    uint32_t index;

    Sovd_jsonRaw(json, "\"");

    for (index = 0U; text[index] != '\0'; index++)
    {
        char piece[8];
        const char value = text[index];

        if ((value == '"') || (value == '\\'))
        {
            piece[0] = '\\';
            piece[1] = value;
            piece[2] = '\0';
            Sovd_jsonRaw(json, piece);
        }
        else if ((uint8_t)value < 0x20U)
        {
            (void)snprintf(piece, sizeof(piece), "\\u%04x", (unsigned int)(uint8_t)value);
            Sovd_jsonRaw(json, piece);
        }
        else
        {
            piece[0] = value;
            piece[1] = '\0';
            Sovd_jsonRaw(json, piece);
        }
    }

    Sovd_jsonRaw(json, "\"");
}

/**
 * @brief Appends a key in an object.
 * @param json Writer. Must not be NULL.
 * @param key Key. Must not be NULL.
 */
static void Sovd_jsonKey(Sovd_Json * json, const char * key)
{
    /* A member after the opening brace needs a comma in front. */
    if ((json->length > 0U) && (json->buffer[json->length - 1U] != '{'))
    {
        Sovd_jsonRaw(json, ",");
    }

    Sovd_jsonString(json, key);
    Sovd_jsonRaw(json, ":");
}

/**
 * @brief Appends a signed integer.
 * @param json Writer. Must not be NULL.
 * @param value Value.
 */
static void Sovd_jsonInt(Sovd_Json * json, int32_t value)
{
    char piece[16];
    (void)snprintf(piece, sizeof(piece), "%ld", (long)value);
    Sovd_jsonRaw(json, piece);
}

/**
 * @brief Appends an unsigned integer.
 * @param json Writer. Must not be NULL.
 * @param value Value.
 */
static void Sovd_jsonUint(Sovd_Json * json, uint32_t value)
{
    char piece[16];
    (void)snprintf(piece, sizeof(piece), "%lu", (unsigned long)value);
    Sovd_jsonRaw(json, piece);
}

/**
 * @brief Appends a double in the shortest exact form.
 * @param json Writer. Must not be NULL.
 * @param value Value.
 */
static void Sovd_jsonDouble(Sovd_Json * json, double value)
{
    char piece[40];
    (void)snprintf(piece, sizeof(piece), "%.17g", value);
    Sovd_jsonRaw(json, piece);
}

/**
 * @brief Appends a data value by its type.
 * @param json Writer. Must not be NULL.
 * @param data Value. Must not be NULL.
 */
static void Sovd_jsonData(Sovd_Json * json, const Sovd_DataValue * data)
{
    switch (data->type)
    {
        case SOVD_DATA_STRING:
            Sovd_jsonString(json, data->value.text);
            break;

        case SOVD_DATA_INT32:
            Sovd_jsonInt(json, data->value.signedInt);
            break;

        case SOVD_DATA_UINT32:
            Sovd_jsonUint(json, data->value.unsignedInt);
            break;

        case SOVD_DATA_BOOL:
            Sovd_jsonRaw(json, (data->value.boolean != 0U) ? "true" : "false");
            break;

        case SOVD_DATA_DOUBLE:
        default:
            Sovd_jsonDouble(json, data->value.real);
            break;
    }
}

/**
 * @brief Terminates the buffer and reports whether everything fit.
 * @param json Writer. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Sovd_jsonFinish(Sovd_Json * json)
{
    Core_ErrorType result = CORE_E_OK;

    if ((json->ok == 0U) || (json->length >= json->capacity))
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        json->buffer[json->length] = '\0';
    }

    return result;
}

/**
 * @brief Skips spaces.
 * @param text Text. Must not be NULL.
 * @return The first non-space character.
 */
static const char * Sovd_skipSpaces(const char * text)
{
    const char * position = text;

    while ((*position == ' ') || (*position == '\t'))
    {
        position++;
    }

    return position;
}

/**
 * @brief Finds the value of a key in a flat JSON object.
 * @param body Body text, zero terminated. Must not be NULL.
 * @param key Key. Must not be NULL.
 * @param[out] start Receives the first character of the value. Must not be NULL.
 * @param[out] length Bytes of the value token. Must not be NULL.
 * @return CORE_E_OK or CORE_E_NOT_FOUND.
 */
static Core_ErrorType Sovd_jsonFind(const char * body, const char * key, const char ** start, uint32_t * length)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;
    char pattern[SOVD_NAME_MAX + 3U];
    const char * position = body;

    (void)snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    *start = body;
    *length = 0U;

    while (result != CORE_E_OK)
    {
        const char * hit = strstr(position, pattern);

        if (hit == NULL)
        {
            break;
        }

        position = Sovd_skipSpaces(hit + strlen(pattern));

        if (*position == ':')
        {
            position = Sovd_skipSpaces(position + 1);
            *start = position;

            if (*position == '"')
            {
                const char * end = position + 1;

                while ((*end != '\0') && ((*end != '"') || (end[-1] == '\\')))
                {
                    end++;
                }

                *length = (uint32_t)(end - position);
                position = end;
            }
            else
            {
                while ((*position != ',') && (*position != '}') && (*position != '\0'))
                {
                    position++;
                }

                *length = (uint32_t)(position - *start);
            }

            while ((*length > 0U) && ((*start)[*length - 1U] == ' '))
            {
                (*length)--;
            }

            result = CORE_E_OK;
        }
    }

    return result;
}

/**
 * @brief Converts a JSON token into a data value.
 * @param token Token text. Must not be NULL.
 * @param length Bytes of the token.
 * @param[out] value Receives the value. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Sovd_jsonValue(const char * token, uint32_t length, Sovd_DataValue * value)
{
    Core_ErrorType result = CORE_E_OK;
    char piece[SOVD_TEXT_MAX + 1U];

    (void)memset(value, 0, sizeof(*value));

    if (length > SOVD_TEXT_MAX)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memcpy(piece, token, length);
        piece[length] = '\0';

        if (piece[0] == '"')
        {
            uint32_t index;
            uint32_t size = (length >= 2U) ? (length - 2U) : 0U;

            if ((size > 0U) && (piece[size + 1U] != '"'))
            {
                size = length;
            }

            for (index = 0U; index < size; index++)
            {
                value->value.text[index] = piece[index + 1U];
            }

            value->value.text[size] = '\0';
            value->type = SOVD_DATA_STRING;
        }
        else if (strcmp(piece, "true") == 0)
        {
            value->type = SOVD_DATA_BOOL;
            value->value.boolean = 1U;
        }
        else if (strcmp(piece, "false") == 0)
        {
            value->type = SOVD_DATA_BOOL;
            value->value.boolean = 0U;
        }
        else if (strchr(piece, '.') != NULL)
        {
            value->type = SOVD_DATA_DOUBLE;
            value->value.real = strtod(piece, NULL);
        }
        else if (piece[0] == '-')
        {
            value->type = SOVD_DATA_INT32;
            value->value.signedInt = (int32_t)strtol(piece, NULL, 10);
        }
        else if ((piece[0] >= '0') && (piece[0] <= '9'))
        {
            value->type = SOVD_DATA_UINT32;
            value->value.unsignedInt = (uint32_t)strtoul(piece, NULL, 10);
        }
        else
        {
            result = CORE_E_INVALID_ARG;
        }
    }

    return result;
}

/**
 * @brief Splits a path into its segments.
 * @param path Path, zero terminated. Must not be NULL.
 * @param segments[SOVD_SEGMENT_MAX] Receives pointers to the segments inside path. Must not be NULL.
 * @param[out] count Number of segments. Must not be NULL.
 */
static void Sovd_split(char * path, const char * segments[SOVD_SEGMENT_MAX], uint32_t * count)
{
    char * position = path;

    *count = 0U;

    while ((*position != '\0') && (*count < SOVD_SEGMENT_MAX))
    {
        while (*position == '/')
        {
            *position = '\0';
            position++;
        }

        if (*position != '\0')
        {
            segments[*count] = position;
            (*count)++;

            while ((*position != '/') && (*position != '\0'))
            {
                position++;
            }
        }
    }
}

/**
 * @brief Finds an application by name.
 * @param sovd Service. Must not be NULL.
 * @param name Application name. Must not be NULL.
 * @return The configuration or NULL.
 */
static const Sovd_AppConfigType * Sovd_findApp(const Sovd_Type * sovd, const char * name)
{
    const Sovd_AppConfigType * app = NULL;
    uint32_t index;

    for (index = 0U; index < sovd->config.appCount; index++)
    {
        if (strcmp(sovd->config.apps[index].name, name) == 0)
        {
            app = &sovd->config.apps[index];
        }
    }

    return app;
}

/**
 * @brief Maps a Core error of a callback to an HTTP status.
 * @param error Error returned by the port.
 * @return 404, 501, 400 or 500.
 */
static uint32_t Sovd_statusOf(Core_ErrorType error)
{
    uint32_t status = SOVD_STATUS_OK;

    if (error == CORE_E_NOT_FOUND)
    {
        status = SOVD_STATUS_NOT_FOUND;
    }
    else if (error == CORE_E_NOT_SUPPORTED)
    {
        status = SOVD_STATUS_NOT_IMPLEMENTED;
    }
    else if (error == CORE_E_INVALID_ARG)
    {
        status = SOVD_STATUS_BAD_REQUEST;
    }
    else if (error == CORE_E_STATE_VIOLATION)
    {
        status = SOVD_STATUS_CONFLICT;
    }

    return status;
}

/**
 * @brief Answers with a status and a short error object.
 * @param status HTTP status.
 * @param message Error text. Must not be NULL.
 * @param response Receives the body. May be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Sovd_error(const char * message, char * response, uint32_t capacity,
                                 uint32_t * length)
{
    Sovd_Json json;

    json.buffer = response;
    json.capacity = capacity;
    json.length = 0U;
    json.ok = (response != NULL) ? 1U : 0U;
    *length = 0U;

    if (response != NULL)
    {
        Sovd_jsonRaw(&json, "{\"error\":");
        Sovd_jsonString(&json, message);
        Sovd_jsonRaw(&json, "}");
    }

    if (Sovd_jsonFinish(&json) == CORE_E_OK)
    {
        *length = json.length;
    }

    return CORE_E_OK;
}

/**
 * @brief Copies a JSON text produced by the port.
 * @param text JSON text, zero terminated. Must not be NULL.
 * @param response Receives a copy. May be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Sovd_passThrough(const char * text, char * response, uint32_t capacity, uint32_t * length)
{
    const uint32_t size = (uint32_t)strlen(text);
    Core_ErrorType result = CORE_E_OK;

    *length = 0U;

    if ((size + 1U) > capacity)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else if (response != NULL)
    {
        (void)memcpy(response, text, size + 1U);
        *length = size;
    }

    return result;
}

/**
 * @brief Lists the faults as JSON.
 * @param sovd Service. Must not be NULL.
 * @param app Application name; NULL for the whole vehicle.
 * @param response Receives the body. May be NULL.
 * @param capacity Bytes available.
 * @param[out] status Receives the status. Must not be NULL.
 * @param[out] length Bytes written. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Sovd_faults(Sovd_Type * sovd, const char * app, char * response, uint32_t capacity,
                                  uint32_t * status, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    uint8_t records[SOVD_DATA_MAX * SOVD_FAULT_RECORD];
    uint32_t count = 0U;

    *status = SOVD_STATUS_INTERNAL_ERROR;
    *length = 0U;

    if (sovd->port.listFaults == NULL)
    {
        *status = SOVD_STATUS_NOT_IMPLEMENTED;
    }
    else
    {
        const Core_ErrorType listed = sovd->port.listFaults(app, records, sizeof(records), &count, sovd->port.context);

        if (listed != CORE_E_OK)
        {
            *status = Sovd_statusOf(listed);
        }
        else
        {
            Sovd_Json json;
            uint32_t index;
            char piece[16];

            json.buffer = response;
            json.capacity = capacity;
            json.length = 0U;
            json.ok = (response != NULL) ? 1U : 0U;
            Sovd_jsonRaw(&json, "{\"faults\":[");

            for (index = 0U; (index + SOVD_FAULT_RECORD) <= count; index += SOVD_FAULT_RECORD)
            {
                Sovd_jsonRaw(&json, (index == 0U) ? "{" : ",{");
                (void)snprintf(piece, sizeof(piece), "0x%02X%02X%02X", records[index], records[index + 1U],
                               records[index + 2U]);
                Sovd_jsonKey(&json, "dtc");
                Sovd_jsonString(&json, piece);
                (void)snprintf(piece, sizeof(piece), "0x%02X", records[index + 3U]);
                Sovd_jsonKey(&json, "status");
                Sovd_jsonString(&json, piece);
                Sovd_jsonRaw(&json, "}");
            }

            Sovd_jsonRaw(&json, "]}");

            if (Sovd_jsonFinish(&json) != CORE_E_OK)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                *length = json.length;
                *status = SOVD_STATUS_OK;
            }
        }
    }

    return result;
}

/**
 * @brief Serves the data item resources.
 * @param sovd Service. Must not be NULL.
 * @param method HTTP method.
 * @param app Application configuration. Must not be NULL.
 * @param segments Path segments (array of pointers). Must not be NULL.
 * @param count Number of segments.
 * @param body Request body; may be NULL.
 * @param response Receives the body. May be NULL.
 * @param capacity Bytes available.
 * @param[out] status Receives the status. Must not be NULL.
 * @param[out] length Bytes written. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Sovd_data(Sovd_Type * sovd, Sovd_MethodType method, const Sovd_AppConfigType * app,
                                const char ** segments, uint32_t count, const char * body,
                                char * response, uint32_t capacity, uint32_t * status, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    Sovd_Json json;

    *status = SOVD_STATUS_INTERNAL_ERROR;
    *length = 0U;
    json.buffer = response;
    json.capacity = capacity;
    json.length = 0U;
    json.ok = (response != NULL) ? 1U : 0U;

    if (count == 4U)
    {
        /* The list of data items. */
        uint32_t index;

        if (method != SOVD_METHOD_GET)
        {
            *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
        }
        else
        {
            Sovd_jsonRaw(&json, "{\"data\":[");

            for (index = 0U; index < app->dataCount; index++)
            {
                Sovd_jsonRaw(&json, (index == 0U) ? "" : ",");
                Sovd_jsonString(&json, app->dataNames[index]);
            }

            Sovd_jsonRaw(&json, "]}");

            if (Sovd_jsonFinish(&json) != CORE_E_OK)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                *length = json.length;
                *status = SOVD_STATUS_OK;
            }
        }
    }
    else
    {
        /* One data item: read or write. */
        const char * name = segments[4];
        uint32_t index;
        uint8_t known = 0U;

        for (index = 0U; index < app->dataCount; index++)
        {
            if (strcmp(app->dataNames[index], name) == 0)
            {
                known = 1U;
            }
        }

        if (known == 0U)
        {
            *status = SOVD_STATUS_NOT_FOUND;
        }
        else if (method == SOVD_METHOD_GET)
        {
            Sovd_DataValue value;

            if (sovd->port.readData == NULL)
            {
                *status = SOVD_STATUS_NOT_IMPLEMENTED;
            }
            else
            {
                const Core_ErrorType read = sovd->port.readData(app->name, name, &value, sovd->port.context);

                if (read != CORE_E_OK)
                {
                    *status = Sovd_statusOf(read);
                }
                else
                {
                    static const char * types[] = { "string", "int32", "uint32", "bool", "double" };
                    Sovd_jsonRaw(&json, "{");
                    Sovd_jsonKey(&json, "name");
                    Sovd_jsonString(&json, name);
                    Sovd_jsonKey(&json, "type");
                    Sovd_jsonString(&json, types[value.type]);
                    Sovd_jsonKey(&json, "value");
                    Sovd_jsonData(&json, &value);
                    Sovd_jsonRaw(&json, "}");

                    if (Sovd_jsonFinish(&json) != CORE_E_OK)
                    {
                        result = CORE_E_RESOURCE_UNAVAILABLE;
                    }
                    else
                    {
                        *length = json.length;
                        *status = SOVD_STATUS_OK;
                    }
                }
            }
        }
        else if (method == SOVD_METHOD_PUT)
        {
            Sovd_DataValue value;
            const char * token = NULL;
            uint32_t tokenLength = 0U;

            if (sovd->mode == SOVD_MODE_READ_ONLY)
            {
                *status = SOVD_STATUS_FORBIDDEN;
            }
            else if ((body == NULL) || (Sovd_jsonFind(body, "value", &token, &tokenLength) != CORE_E_OK)
                     || (Sovd_jsonValue(token, tokenLength, &value) != CORE_E_OK))
            {
                *status = SOVD_STATUS_BAD_REQUEST;
            }
            else if (sovd->port.writeData == NULL)
            {
                *status = SOVD_STATUS_NOT_IMPLEMENTED;
            }
            else
            {
                *status = Sovd_statusOf(sovd->port.writeData(app->name, name, &value, sovd->port.context));
            }
        }
        else
        {
            *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
        }
    }

    return result;
}

/**
 * @brief Serves the resources of one application.
 * @param sovd Service. Must not be NULL.
 * @param method HTTP method.
 * @param app Application configuration. Must not be NULL.
 * @param segments Path segments (array of pointers). Must not be NULL.
 * @param count Number of segments.
 * @param body Request body as text; may be NULL.
 * @param response Receives the body. May be NULL.
 * @param capacity Bytes available.
 * @param[out] status Receives the status. Must not be NULL.
 * @param[out] length Bytes written. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Sovd_app(Sovd_Type * sovd, Sovd_MethodType method, const Sovd_AppConfigType * app,
                               const char ** segments, uint32_t count, const char * body,
                               char * response, uint32_t capacity, uint32_t * status, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    *status = SOVD_STATUS_INTERNAL_ERROR;
    *length = 0U;

    if (count == 3U)
    {
        Sovd_Json json;

        if (method != SOVD_METHOD_GET)
        {
            *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
            return CORE_E_OK;
        }

        json.buffer = response;
        json.capacity = capacity;
        json.length = 0U;
        json.ok = (response != NULL) ? 1U : 0U;
        Sovd_jsonRaw(&json, "{");
        Sovd_jsonKey(&json, "name");
        Sovd_jsonString(&json, app->name);
        Sovd_jsonKey(&json, "version");
        Sovd_jsonString(&json, app->version);
        Sovd_jsonKey(&json, "status");
        Sovd_jsonRaw(&json, "\"running\"}");

        if (Sovd_jsonFinish(&json) != CORE_E_OK)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            *length = json.length;
            *status = SOVD_STATUS_OK;
        }
    }
    else
    {
        const char * resource = segments[3];

        if (strcmp(resource, "faults") == 0)
        {
            if (method == SOVD_METHOD_GET)
            {
                result = Sovd_faults(sovd, app->name, response, capacity, status, length);
            }
            else if (method == SOVD_METHOD_DELETE)
            {
                if (sovd->mode == SOVD_MODE_READ_ONLY)
                {
                    *status = SOVD_STATUS_FORBIDDEN;
                }
                else if (sovd->port.clearFaults == NULL)
                {
                    *status = SOVD_STATUS_NOT_IMPLEMENTED;
                }
                else
                {
                    *status = Sovd_statusOf(sovd->port.clearFaults(app->name, sovd->port.context));
                }
            }
            else
            {
                *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
            }
        }
        else if (strcmp(resource, "data") == 0)
        {
            result = Sovd_data(sovd, method, app, segments, count, body, response, capacity, status, length);
        }
        else if ((count == 4U) && (strcmp(resource, "configuration") == 0))
        {
            if ((method != SOVD_METHOD_GET) && (method != SOVD_METHOD_PUT))
            {
                *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
            }
            else if ((method == SOVD_METHOD_PUT) && (sovd->mode == SOVD_MODE_READ_ONLY))
            {
                *status = SOVD_STATUS_FORBIDDEN;
            }
            else if (sovd->port.configuration == NULL)
            {
                *status = SOVD_STATUS_NOT_IMPLEMENTED;
            }
            else
            {
                char text[SOVD_TEXT_MAX];
                const Core_ErrorType configured = sovd->port.configuration(
                    app->name, (method == SOVD_METHOD_PUT) ? 1U : 0U, body, text, sizeof(text), sovd->port.context);

                if (configured != CORE_E_OK)
                {
                    *status = Sovd_statusOf(configured);
                }
                else
                {
                    result = Sovd_passThrough(text, response, capacity, length);
                    *status = SOVD_STATUS_OK;
                }
            }
        }
        else if ((count == 4U) && (strcmp(resource, "logs") == 0))
        {
            if (method != SOVD_METHOD_GET)
            {
                *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
            }
            else if (sovd->port.readLog == NULL)
            {
                *status = SOVD_STATUS_NOT_IMPLEMENTED;
            }
            else
            {
                char text[SOVD_TEXT_MAX];
                const Core_ErrorType read = sovd->port.readLog(app->name, text, sizeof(text), sovd->port.context);

                if (read != CORE_E_OK)
                {
                    *status = Sovd_statusOf(read);
                }
                else
                {
                    result = Sovd_passThrough(text, response, capacity, length);
                    *status = SOVD_STATUS_OK;
                }
            }
        }
        else if ((count == 4U) && (strcmp(resource, "updates") == 0))
        {
            if (method != SOVD_METHOD_GET)
            {
                *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
            }
            else if (sovd->port.updateStatus == NULL)
            {
                *status = SOVD_STATUS_NOT_IMPLEMENTED;
            }
            else
            {
                char text[SOVD_TEXT_MAX];
                const Core_ErrorType read = sovd->port.updateStatus(app->name, text, sizeof(text), sovd->port.context);

                if (read != CORE_E_OK)
                {
                    *status = Sovd_statusOf(read);
                }
                else
                {
                    result = Sovd_passThrough(text, response, capacity, length);
                    *status = SOVD_STATUS_OK;
                }
            }
        }
        else if ((count == 4U) && (strcmp(resource, "diagnostics") == 0))
        {
            if (method != SOVD_METHOD_POST)
            {
                *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
            }
            else if (sovd->mode == SOVD_MODE_READ_ONLY)
            {
                *status = SOVD_STATUS_FORBIDDEN;
            }
            else if (sovd->port.diagnostics == NULL)
            {
                *status = SOVD_STATUS_NOT_IMPLEMENTED;
            }
            else
            {
                const char * token = NULL;
                uint32_t tokenLength = 0U;
                uint8_t request[SOVD_TEXT_MAX / SOVD_HEX_LENGTH];
                uint8_t answer[SOVD_TEXT_MAX];
                uint32_t requestLength = 0U;
                uint32_t answerLength = 0U;
                uint8_t valid = 1U;

                if ((body == NULL) || (Sovd_jsonFind(body, "request", &token, &tokenLength) != CORE_E_OK)
                    || (tokenLength < 2U) || (tokenLength > SOVD_TEXT_MAX))
                {
                    valid = 0U;
                }
                else
                {
                    uint32_t index;

                    for (index = 1U; (valid != 0U) && (index + 1U < tokenLength); index += SOVD_HEX_LENGTH)
                    {
                        unsigned int byte = 0U;

                        if (sscanf(&token[index], "%2x", &byte) != 1)
                        {
                            valid = 0U;
                        }
                        else
                        {
                            request[requestLength] = (uint8_t)byte;
                            requestLength++;
                        }
                    }
                }

                if ((valid == 0U) || (requestLength == 0U))
                {
                    *status = SOVD_STATUS_BAD_REQUEST;
                }
                else
                {
                    const Core_ErrorType ran = sovd->port.diagnostics(app->name, request, requestLength, answer,
                                                                      sizeof(answer), &answerLength,
                                                                      sovd->port.context);

                    if (ran != CORE_E_OK)
                    {
                        *status = Sovd_statusOf(ran);
                    }
                    else
                    {
                        Sovd_Json json;
                        char hex[SOVD_TEXT_MAX];
                        uint32_t index;

                        for (index = 0U; (index < answerLength) && ((index * SOVD_HEX_LENGTH + 2U) < sizeof(hex));
                             index++)
                        {
                            (void)snprintf(&hex[index * SOVD_HEX_LENGTH], 3U, "%02X", answer[index]);
                        }

                        hex[index * SOVD_HEX_LENGTH] = '\0';
                        json.buffer = response;
                        json.capacity = capacity;
                        json.length = 0U;
                        json.ok = (response != NULL) ? 1U : 0U;
                        Sovd_jsonRaw(&json, "{\"response\":");
                        Sovd_jsonString(&json, hex);
                        Sovd_jsonRaw(&json, "}");

                        if (Sovd_jsonFinish(&json) != CORE_E_OK)
                        {
                            result = CORE_E_RESOURCE_UNAVAILABLE;
                        }
                        else
                        {
                            *length = json.length;
                            *status = SOVD_STATUS_OK;
                        }
                    }
                }
            }
        }
        else
        {
            *status = SOVD_STATUS_NOT_FOUND;
        }
    }

    return result;
}

Core_ErrorType Sovd_Init(Sovd_Type * sovd, const Sovd_ConfigType * config, const Sovd_PortType * port)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((sovd != NULL) && (config != NULL))
    {
        uint32_t index;
        uint32_t other;

        (void)memset(sovd, 0, sizeof(*sovd));
        sovd->config = *config;

        if (port != NULL)
        {
            sovd->port = *port;
        }

        result = CORE_E_OK;

        if ((config->appCount > SOVD_APP_MAX) || ((config->appCount > 0U) && (config->apps == NULL)))
        {
            result = CORE_E_OUT_OF_RANGE;
        }

        for (index = 0U; (result == CORE_E_OK) && (index < config->appCount); index++)
        {
            if (config->apps[index].dataCount > SOVD_DATA_MAX)
            {
                result = CORE_E_OUT_OF_RANGE;
            }

            for (other = 0U; other < index; other++)
            {
                if (strcmp(config->apps[other].name, config->apps[index].name) == 0)
                {
                    result = CORE_E_RESOURCE_UNAVAILABLE;
                }
            }
        }

        if (result == CORE_E_OK)
        {
            sovd->initialized = 1U;
        }
    }

    return result;
}

Core_ErrorType Sovd_ParseHttp(const uint8_t * request, uint32_t length, Sovd_MethodType * method, char * path,
                              uint32_t pathCapacity, uint32_t * bodyOffset)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((request != NULL) && (method != NULL) && (path != NULL) && (bodyOffset != NULL) && (pathCapacity > 0U))
    {
        uint32_t lineEnd = 0U;
        uint32_t index;

        *method = SOVD_METHOD_UNKNOWN;
        path[0] = '\0';
        *bodyOffset = 0U;
        result = CORE_E_COMMUNICATION_ERROR;

        for (index = 0U; (index + 1U) < length; index++)
        {
            if ((request[index] == '\r') && (request[index + 1U] == '\n'))
            {
                lineEnd = index;
                result = CORE_E_OK;
                break;
            }
        }

        if (result == CORE_E_OK)
        {
            for (index = lineEnd; (index + 3U) < length; index++)
            {
                if ((request[index] == '\r') && (request[index + 1U] == '\n') && (request[index + 2U] == '\r')
                    && (request[index + 3U] == '\n'))
                {
                    *bodyOffset = index + 4U;
                    break;
                }
            }

            /* Method. */
            if ((lineEnd >= 3U) && (memcmp(request, "GET", 3U) == 0) && (request[3] == ' '))
            {
                *method = SOVD_METHOD_GET;
            }
            else if ((lineEnd >= 3U) && (memcmp(request, "PUT", 3U) == 0) && (request[3] == ' '))
            {
                *method = SOVD_METHOD_PUT;
            }
            else if ((lineEnd >= 4U) && (memcmp(request, "POST", 4U) == 0) && (request[4] == ' '))
            {
                *method = SOVD_METHOD_POST;
            }
            else if ((lineEnd >= 6U) && (memcmp(request, "DELETE", 6U) == 0) && (request[6] == ' '))
            {
                *method = SOVD_METHOD_DELETE;
            }
            else
            {
                result = CORE_E_INVALID_ARG;
            }

            /* Path: from the first space to the next space, without the query. */
            if (result == CORE_E_OK)
            {
                uint32_t start = 0U;
                uint32_t size = 0U;

                while ((start < lineEnd) && (request[start] != ' '))
                {
                    start++;
                }

                start++;

                while (((start + size) < lineEnd) && (request[start + size] != ' ')
                       && (request[start + size] != '?'))
                {
                    size++;
                }

                if ((size + 1U) > pathCapacity)
                {
                    result = CORE_E_OUT_OF_RANGE;
                }
                else
                {
                    (void)memcpy(path, &request[start], size);
                    path[size] = '\0';
                }
            }
        }
    }

    return result;
}

Core_ErrorType Sovd_Handle(Sovd_Type * sovd, Sovd_MethodType method, const char * path, const uint8_t * body,
                           uint32_t bodyLength, char * response, uint32_t capacity, uint32_t * status,
                           uint32_t * responseLength)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((sovd != NULL) && (path != NULL) && (status != NULL) && (responseLength != NULL))
    {
        char route[SOVD_PATH_MAX];
        const char * segments[SOVD_SEGMENT_MAX];
        uint32_t count = 0U;
        char text[SOVD_TEXT_MAX];
        const uint32_t size = (uint32_t)strlen(path);

        *status = SOVD_STATUS_INTERNAL_ERROR;
        *responseLength = 0U;
        text[0] = '\0';
        result = CORE_E_OK;

        if (sovd->initialized == 0U)
        {
            *status = SOVD_STATUS_INTERNAL_ERROR;
        }
        else if (size >= sizeof(route))
        {
            *status = SOVD_STATUS_NOT_FOUND;
        }
        else
        {
            Sovd_Json json;

            if ((body != NULL) && (bodyLength < sizeof(text)))
            {
                (void)memcpy(text, body, bodyLength);
                text[bodyLength] = '\0';
            }

            (void)memcpy(route, path, size + 1U);
            Sovd_split(route, segments, &count);
            json.buffer = response;
            json.capacity = capacity;
            json.length = 0U;
            json.ok = (response != NULL) ? 1U : 0U;

            if ((count == 0U) || (strcmp(segments[0], "vehicle") != 0))
            {
                *status = SOVD_STATUS_NOT_FOUND;
            }
            else if (count == 1U)
            {
                Sovd_jsonRaw(&json, "{");
                Sovd_jsonKey(&json, "id");
                Sovd_jsonString(&json, sovd->config.vehicleId);
                Sovd_jsonKey(&json, "model");
                Sovd_jsonString(&json, sovd->config.model);
                Sovd_jsonKey(&json, "mode");
                Sovd_jsonRaw(&json, (sovd->mode == SOVD_MODE_READ_ONLY) ? "\"read-only\"" : "\"read-write\"");
                Sovd_jsonKey(&json, "apps");
                Sovd_jsonUint(&json, sovd->config.appCount);
                Sovd_jsonRaw(&json, "}");

                if (Sovd_jsonFinish(&json) != CORE_E_OK)
                {
                    result = CORE_E_RESOURCE_UNAVAILABLE;
                }
                else
                {
                    *responseLength = json.length;
                    *status = SOVD_STATUS_OK;
                }
            }
            else if (strcmp(segments[1], "faults") == 0)
            {
                if (count != 2U)
                {
                    *status = SOVD_STATUS_NOT_FOUND;
                }
                else if (method == SOVD_METHOD_GET)
                {
                    result = Sovd_faults(sovd, NULL, response, capacity, status, responseLength);
                }
                else if (method == SOVD_METHOD_DELETE)
                {
                    if (sovd->mode == SOVD_MODE_READ_ONLY)
                    {
                        *status = SOVD_STATUS_FORBIDDEN;
                    }
                    else if (sovd->port.clearFaults == NULL)
                    {
                        *status = SOVD_STATUS_NOT_IMPLEMENTED;
                    }
                    else
                    {
                        *status = Sovd_statusOf(sovd->port.clearFaults(NULL, sovd->port.context));
                    }
                }
                else
                {
                    *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
                }
            }
            else if (strcmp(segments[1], "apps") != 0)
            {
                *status = SOVD_STATUS_NOT_FOUND;
            }
            else if (count == 2U)
            {
                uint32_t index;

                if (method != SOVD_METHOD_GET)
                {
                    *status = SOVD_STATUS_METHOD_NOT_ALLOWED;
                }
                else
                {
                    Sovd_jsonRaw(&json, "{\"apps\":[");

                    for (index = 0U; index < sovd->config.appCount; index++)
                    {
                        Sovd_jsonRaw(&json, (index == 0U) ? "" : ",");
                        Sovd_jsonString(&json, sovd->config.apps[index].name);
                    }

                    Sovd_jsonRaw(&json, "]}");

                    if (Sovd_jsonFinish(&json) != CORE_E_OK)
                    {
                        result = CORE_E_RESOURCE_UNAVAILABLE;
                    }
                    else
                    {
                        *responseLength = json.length;
                        *status = SOVD_STATUS_OK;
                    }
                }
            }
            else
            {
                const Sovd_AppConfigType * app = Sovd_findApp(sovd, segments[2]);

                if (app == NULL)
                {
                    *status = SOVD_STATUS_NOT_FOUND;
                }
                else
                {
                    result = Sovd_app(sovd, method, app, segments, count,
                                      (text[0] != '\0') ? text : NULL, response, capacity, status, responseLength);
                }
            }
        }

        sovd->stats.requests++;

        if (*status >= 400U)
        {
            sovd->stats.errors++;
        }

        if (*status == SOVD_STATUS_FORBIDDEN)
        {
            sovd->stats.forbidden++;
        }

        if ((result == CORE_E_OK) && (*status >= 400U) && (*responseLength == 0U) && (capacity > 0U)
            && (response != NULL))
        {
            const char * reason = "error";

            switch (*status)
            {
                case SOVD_STATUS_BAD_REQUEST: reason = "bad request"; break;
                case SOVD_STATUS_FORBIDDEN: reason = "forbidden"; break;
                case SOVD_STATUS_NOT_FOUND: reason = "not found"; break;
                case SOVD_STATUS_METHOD_NOT_ALLOWED: reason = "method not allowed"; break;
                case SOVD_STATUS_CONFLICT: reason = "conflict"; break;
                case SOVD_STATUS_INTERNAL_ERROR: reason = "internal error"; break;
                case SOVD_STATUS_NOT_IMPLEMENTED: reason = "not implemented"; break;
                default: break;
            }


            (void)Sovd_error(reason, response, capacity, responseLength);
        }
    }

    return result;
}

Core_ErrorType Sovd_BuildHttpResponse(uint32_t status, const char * body, uint32_t bodyLength, char * response,
                                       uint32_t capacity, uint32_t * responseLength)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    const char * reason = "OK";

    if ((response != NULL) && (responseLength != NULL))
    {
        int written;

        switch (status)
        {
            case SOVD_STATUS_CREATED:
                reason = "Created";
                break;

            case SOVD_STATUS_NO_CONTENT:
                reason = "No Content";
                break;

            case SOVD_STATUS_BAD_REQUEST:
                reason = "Bad Request";
                break;

            case SOVD_STATUS_FORBIDDEN:
                reason = "Forbidden";
                break;

            case SOVD_STATUS_NOT_FOUND:
                reason = "Not Found";
                break;

            case SOVD_STATUS_METHOD_NOT_ALLOWED:
                reason = "Method Not Allowed";
                break;

            case SOVD_STATUS_CONFLICT:
                reason = "Conflict";
                break;

            case SOVD_STATUS_NOT_IMPLEMENTED:
                reason = "Not Implemented";
                break;

            case SOVD_STATUS_INTERNAL_ERROR:
                reason = "Internal Server Error";
                break;

            case SOVD_STATUS_OK:
            default:
                break;
        }

        *responseLength = 0U;
        written = snprintf(response, capacity, "HTTP/1.1 %lu %s\r\nContent-Type: application/json\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n",
                           (unsigned long)status, reason, (unsigned long)bodyLength);
        result = ((written > 0) && ((uint32_t)written + bodyLength <= capacity)) ? CORE_E_OK
                                                                                             : CORE_E_RESOURCE_UNAVAILABLE;

        if (result == CORE_E_OK)
        {
            if ((body != NULL) && (bodyLength > 0U))
            {
                (void)memcpy(&response[written], body, bodyLength);
            }

            *responseLength = (uint32_t)written + bodyLength;
        }
    }

    return result;
}

Core_ErrorType Sovd_WsEncode(uint8_t opcode, const uint8_t * payload, uint32_t payloadLength, uint8_t * frame,
                             uint32_t capacity, uint32_t * frameLength)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((frame != NULL) && (frameLength != NULL) && ((payload != NULL) || (payloadLength == 0U)))
    {
        uint32_t header;

        *frameLength = 0U;
        header = (payloadLength < 126U) ? 2U : ((payloadLength < 65536U) ? 4U : 10U);
        result = ((header + payloadLength) <= capacity) ? CORE_E_OK : CORE_E_RESOURCE_UNAVAILABLE;

        if (result == CORE_E_OK)
        {
            frame[0] = (uint8_t)(0x80U | (opcode & 0x0FU));

            if (header == 2U)
            {
                frame[1] = (uint8_t)payloadLength;
            }
            else if (header == 4U)
            {
                frame[1] = 126U;
                frame[2] = (uint8_t)(payloadLength >> 8);
                frame[3] = (uint8_t)payloadLength;
            }
            else
            {
                uint32_t index;

                frame[1] = 127U;

                for (index = 0U; index < 8U; index++)
                {
                    frame[2U + index] = (uint8_t)((uint64_t)payloadLength >> ((7U - index) * 8U));
                }
            }

            if (payloadLength > 0U)
            {
                (void)memcpy(&frame[header], payload, payloadLength);
            }

            *frameLength = header + payloadLength;
        }
    }

    return result;
}

Core_ErrorType Sovd_WsParse(uint8_t * frame, uint32_t length, uint8_t * opcode, uint32_t * payloadOffset,
                            uint32_t * payloadLength)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((frame != NULL) && (opcode != NULL) && (payloadOffset != NULL) && (payloadLength != NULL))
    {
        uint32_t header = 2U;
        uint64_t size = 0U;

        *opcode = 0U;
        *payloadOffset = 0U;
        *payloadLength = 0U;

        if (length < 2U)
        {
            result = CORE_E_INVALID_ARG;
        }
        else if ((frame[1] & 0x80U) == 0U)
        {
            result = CORE_E_COMMUNICATION_ERROR; /* Client frames must be masked. */
        }
        else
        {
            const uint8_t maskBit = (uint8_t)(frame[1] & 0x7FU);

            if (maskBit < 126U)
            {
                size = maskBit;
            }
            else if (maskBit == 126U)
            {
                header = 4U;
                size = ((uint64_t)frame[2] << 8) | frame[3];
            }
            else
            {
                uint32_t index;

                header = 10U;

                for (index = 0U; index < 8U; index++)
                {
                    size = (size << 8) | frame[2U + index];
                }
            }

            if ((header + 4U + size) > (uint64_t)length)
            {
                result = CORE_E_INVALID_ARG;
            }
            else
            {
                uint32_t index;
                const uint8_t * mask = &frame[header];

                *opcode = (uint8_t)(frame[0] & 0x0FU);
                *payloadOffset = header + 4U;
                *payloadLength = (uint32_t)size;

                for (index = 0U; index < *payloadLength; index++)
                {
                    frame[*payloadOffset + index] ^= mask[index % 4U];
                }

                result = CORE_E_OK;
            }
        }
    }

    return result;
}

Core_ErrorType Sovd_SetMode(Sovd_Type * sovd, Sovd_ModeType mode)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((sovd != NULL) && ((mode == SOVD_MODE_READ_ONLY) || (mode == SOVD_MODE_READ_WRITE)))
    {
        sovd->mode = mode;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Sovd_GetStats(const Sovd_Type * sovd, Sovd_StatsType * stats)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((sovd != NULL) && (stats != NULL))
    {
        *stats = sovd->stats;
        result = CORE_E_OK;
    }

    return result;
}
