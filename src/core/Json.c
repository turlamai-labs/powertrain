/**
 * @file Json.c
 * @module Json
 * @brief Minimal JSON writer and reader.
 * @description
 *   The writer keeps a cursor and a flag; every append checks the remaining
 *   room so an overflow never writes past the buffer and is reported once
 *   at the end. The reader finds a key by searching its quoted form and
 *   reading the following token up to the delimiter at the same depth.
 * @srs SRS_Json_00001, SRS_Json_00002, SRS_Json_00003
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Json.h"

/* glibc maps these to _Generic inlines; C99 wants the plain functions. */
#undef strstr
#undef strchr

/**
 * @brief Appends bytes when they fit.
 * @param writer Writer. Must not be NULL.
 * @param text Bytes. Must not be NULL.
 * @param size Byte count.
 */
static void Json_append(Json_Writer * writer, const char * text, uint32_t size)
{
    if (size == 0U)
    {
        /* Nothing to append; the state is unchanged. */
    }
    else if ((writer->buffer == NULL) || ((writer->length + size) < writer->capacity))
    {
        if (writer->buffer != NULL)
        {
            (void)memcpy(&writer->buffer[writer->length], text, size);
        }

        writer->length += size;
        writer->last = text[size - 1U];
    }
    else
    {
        writer->ok = 0U;
    }
}

/**
 * @brief Skips spaces and tabs.
 * @param text Text. Must not be NULL.
 * @return The first character that is not a space.
 */
static const char * Json_skipSpaces(const char * text)
{
    const char * position = text;

    while ((*position == ' ') || (*position == '\t'))
    {
        position++;
    }

    return position;
}

/**
 * @brief Copies an unescaped string token into the value.
 * @param token Token text starting at the quote. Must not be NULL.
 * @param length Bytes of the token.
 * @param value Receives the text. Must not be NULL.
 * @return CORE_E_OK or CORE_E_OUT_OF_RANGE.
 */
static Core_ErrorType Json_unescape(const char * token, uint32_t length, Json_Token * value)
{
    uint32_t size = (length >= 2U) ? (length - 2U) : 0U;
    Core_ErrorType result = CORE_E_OK;

    if ((length < 2U) || (token[0] != '"') || (token[length - 1U] != '"'))
    {
        result = CORE_E_INVALID_ARG; /* Unterminated string. */
    }
    else
    {
        uint32_t slashes = 0U;

        while ((size > slashes) && (token[size - slashes] == '\\'))
        {
            slashes++;
        }

        if ((slashes & 1U) != 0U)
        {
            result = CORE_E_INVALID_ARG; /* The closing quote is escaped. */
        }
    }

    if ((result == CORE_E_OK) && ((size + 1U) > JSON_TEXT_MAX))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (result == CORE_E_OK)
    {
        uint32_t index;
        uint32_t out = 0U;

        for (index = 0U; index < size; index++)
        {
            char character = token[index + 1U];

            if ((character == '\\') && ((index + 1U) < size))
            {
                index++;
                character = token[index + 1U];

                if (character == 'n')
                {
                    character = '\n';
                }
                else if (character == 't')
                {
                    character = '\t';
                }
                else if (character == 'r')
                {
                    character = '\r';
                }
                else if (character == 'u')
                {
                    uint32_t code = 0U;
                    uint32_t digit;

                    if ((size - index - 1U) < 4U)
                    {
                        result = CORE_E_INVALID_ARG;
                        break;
                    }

                    for (digit = 0U; digit < 4U; digit++)
                    {
                        const char hex = token[index + 2U + digit];
                        uint32_t nibble;

                        if ((hex >= '0') && (hex <= '9'))
                        {
                            nibble = (uint32_t)hex - (uint32_t)'0';
                        }
                        else if ((hex >= 'a') && (hex <= 'f'))
                        {
                            nibble = (uint32_t)hex - (uint32_t)'a' + 10U;
                        }
                        else if ((hex >= 'A') && (hex <= 'F'))
                        {
                            nibble = (uint32_t)hex - (uint32_t)'A' + 10U;
                        }
                        else
                        {
                            nibble = 16U;
                        }

                        code = (code * 16U) + nibble;
                    }

                    index += 4U;

                    if (code >= 16U * 16U * 16U)
                    {
                        result = CORE_E_INVALID_ARG; /* Surrogates are not supported. */
                        break;
                    }
                    else if (code < 128U)
                    {
                        character = (char)code;
                    }
                    else
                    {
                        /* Two-byte UTF-8 sequence. */
                        if ((out + 2U) >= JSON_TEXT_MAX)
                        {
                            result = CORE_E_OUT_OF_RANGE;
                            break;
                        }

                        value->value.text[out] = (char)(0xC0U | (code >> 6U));
                        out++;
                        character = (char)(0x80U | (code & 0x3FU));
                    }
                }
            }

            if (out >= JSON_TEXT_MAX)
            {
                result = CORE_E_OUT_OF_RANGE;
                break;
            }

            value->value.text[out] = character;
            out++;
        }

        if (result == CORE_E_OK)
        {
            value->value.text[out] = '\0';
            value->type = JSON_STRING;
        }
    }

    return result;
}

void Json_Init(Json_Writer * writer, char * buffer, uint32_t capacity)
{
    writer->buffer = buffer;
    writer->capacity = capacity;
    writer->length = 0U;
    writer->ok = 1U;
    writer->last = '\0';
}

Core_ErrorType Json_Finish(Json_Writer * writer)
{
    Core_ErrorType result = CORE_E_OK;

    if (writer->buffer == NULL)
    {
        result = CORE_E_OK; /* Measure mode: only the length is wanted. */
    }
    else if ((writer->ok == 0U) || (writer->length >= writer->capacity))
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else if (writer->buffer != NULL)
    {
        writer->buffer[writer->length] = '\0';
    }

    return result;
}

void Json_Raw(Json_Writer * writer, const char * text)
{
    if ((writer != NULL) && (text != NULL))
    {
        Json_append(writer, text, (uint32_t)strlen(text));
    }
}

void Json_String(Json_Writer * writer, const char * text)
{
    uint32_t index;

    Json_append(writer, "\"", 1U);

    for (index = 0U; text[index] != '\0'; index++)
    {
        char piece[8];
        const char value = text[index];

        if ((value == '"') || (value == '\\'))
        {
            piece[0] = '\\';
            piece[1] = value;
            Json_append(writer, piece, 2U);
        }
        else if ((uint8_t)value < 0x20U)
        {
            (void)snprintf(piece, sizeof(piece), "\\u%04x", (unsigned int)(uint8_t)value);
            Json_append(writer, piece, 6U);
        }
        else
        {
            Json_append(writer, &value, 1U);
        }
    }

    Json_append(writer, "\"", 1U);
}

void Json_Key(Json_Writer * writer, const char * key)
{
    /* A member after the opening brace needs a comma in front. */
    if ((writer->length > 0U) && (writer->last != '{') && (writer->last != '['))
    {
        Json_append(writer, ",", 1U);
    }

    Json_String(writer, key);
    Json_append(writer, ":", 1U);
}

void Json_Int(Json_Writer * writer, int32_t value)
{
    char piece[16];
    (void)snprintf(piece, sizeof(piece), "%ld", (long)value);
    Json_Raw(writer, piece);
}

void Json_Uint(Json_Writer * writer, uint32_t value)
{
    char piece[16];
    (void)snprintf(piece, sizeof(piece), "%lu", (unsigned long)value);
    Json_Raw(writer, piece);
}

void Json_Double(Json_Writer * writer, double value)
{
    char piece[48];
    (void)snprintf(piece, sizeof(piece), "%.17g", value);
    Json_Raw(writer, piece);
}

void Json_Bool(Json_Writer * writer, uint8_t value)
{
    Json_Raw(writer, (value != 0U) ? "true" : "false");
}

void Json_Begin(Json_Writer * writer, uint8_t array)
{
    Json_append(writer, (array != 0U) ? "[" : "{", 1U);
}

void Json_End(Json_Writer * writer, uint8_t array)
{
    Json_append(writer, (array != 0U) ? "]" : "}", 1U);
}

/**
 * @brief Finds the raw token of the first or the last member named `key`.
 * @description A hit of the key text that is not followed by a colon is not a
 *   member and is skipped. With `last` set the search continues after a match,
 *   so a member nested in an earlier value is not taken instead.
 * @param body Body text, zero terminated. Must not be NULL.
 * @param key Key. Must not be NULL.
 * @param[out] start Receives the first character of the token. Must not be NULL.
 * @param[out] length Bytes of the token. Must not be NULL.
 * @param last Nonzero to take the last member of that name.
 * @return CORE_E_OK, CORE_E_NOT_FOUND or CORE_E_INVALID_ARG for a NULL argument.
 */
static Core_ErrorType Json_find(const char * body, const char * key, const char ** start,
                                uint32_t * length, uint8_t last)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;
    char pattern[JSON_KEY_MAX + 3U];
    const char * position = body;

    if ((body == NULL) || (key == NULL) || (start == NULL) || (length == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    *start = body;
    *length = 0U;
    (void)snprintf(pattern, sizeof(pattern), "\"%s\"", key);

    for (;;)
    {
        const char * hit = strstr(position, pattern);

        if (hit == NULL)
        {
            break;
        }

        position = Json_skipSpaces(hit + strlen(pattern));

        if (*position != ':')
        {
            /* Text that looks like the key but is not a member: keep searching. */
            position = hit + strlen(pattern);
            continue;
        }

        position = Json_skipSpaces(position + 1);
        *start = position;

        if (*position == '"')
        {
            const char * end = position + 1;

            while ((*end != '\0') && ((*end != '"') || (end[-1] == '\\')))
            {
                end++;
            }

            *length = (uint32_t)(end - position) + 1U; /* The closing quote belongs to the token. */
            position = end + 1;
        }
        else if ((*position == '{') || (*position == '['))
        {
            /* Nested value: take the token up to the matching bracket. */
            const char closing = (*position == '{') ? '}' : ']';
            const char opening = *position;
            int depth = 1;
            const char * end = position + 1;

            while ((*end != '\0') && (depth > 0))
            {
                if (*end == opening)
                {
                    depth++;
                }
                else if (*end == closing)
                {
                    depth--;
                }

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

        if (last == 0U)
        {
            break;
        }
    }

    return result;
}

Core_ErrorType Json_Find(const char * body, const char * key, const char ** start, uint32_t * length)
{
    return Json_find(body, key, start, length, 0U);
}

Core_ErrorType Json_FindLast(const char * body, const char * key, const char ** start, uint32_t * length)
{
    return Json_find(body, key, start, length, 1U);
}

Core_ErrorType Json_Value(const char * token, uint32_t length, Json_Token * value)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((token != NULL) && (value != NULL))
    {
        char piece[JSON_TEXT_MAX + 1U];

        (void)memset(value, 0, sizeof(*value));
        result = CORE_E_OK;

        if (length > JSON_TEXT_MAX)
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else
        {
            (void)memcpy(piece, token, length);
            piece[length] = '\0';
        }

        if (result == CORE_E_OK)
        {
            if (piece[0] == '"')
            {
                result = Json_unescape(piece, length, value);
            }
            else if ((piece[0] == '{') || (piece[0] == '['))
            {
                value->type = JSON_RAW;
                value->length = length;
            }
            else if (strcmp(piece, "null") == 0)
            {
                value->type = JSON_NULL;
            }
            else if (strcmp(piece, "true") == 0)
            {
                value->type = JSON_BOOL;
                value->value.boolean = 1U;
            }
            else if (strcmp(piece, "false") == 0)
            {
                value->type = JSON_BOOL;
                value->value.boolean = 0U;
            }
            else if ((piece[0] == '-') || ((piece[0] >= '0') && (piece[0] <= '9')))
            {
                char * end = NULL;

                /* The whole token must be consumed, otherwise it is not a number. */
                if (strchr(piece, '.') != NULL)
                {
                    value->value.real = strtod(piece, &end);
                    value->type = JSON_DOUBLE;
                }
                else if (piece[0] == '-')
                {
                    value->value.signedInt = (int32_t)strtol(piece, &end, 10);
                    value->type = JSON_INT32;
                }
                else
                {
                    value->value.unsignedInt = (uint32_t)strtoul(piece, &end, 10);
                    value->type = JSON_UINT32;
                }

                if (*end != '\0')
                {
                    result = CORE_E_INVALID_ARG;
                }
            }
            else
            {
                result = CORE_E_INVALID_ARG;
            }
        }
    }

    return result;
}