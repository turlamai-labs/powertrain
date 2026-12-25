/**
 * @file Json.h
 * @module Json
 * @brief Minimal JSON writer and reader for the wire protocols of the stack.
 * @description
 *   The writer is a cursor over a fixed buffer: it appends raw text,
 *   escaped strings, keys with commas, numbers and brackets, and finishes by
 *   terminating the text or reporting that nothing fit. The reader answers
 *   the only question the protocols ask: what is the value of this key in a
 *   flat object. Nested objects are passed through as raw token text.
 *   No dynamic memory, no external library.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef JSON_H
#define JSON_H

#include <stdint.h>

#include "Core_Error.h"
#include "Json_Cfg.h"

/** Value types produced by the reader. */
typedef enum
{
    JSON_INVALID = 0, /* Not a JSON value. */
    JSON_NULL = 1, /* null */
    JSON_BOOL = 2, /* true or false */
    JSON_INT32 = 3, /* Negative integer. */
    JSON_UINT32 = 4, /* Non-negative integer. */
    JSON_DOUBLE = 5, /* Number with a fraction or exponent. */
    JSON_STRING = 6, /* Quoted string, unescaped into text. */
    JSON_RAW = 7 /* Object or array; the raw token is in start/length. */
} Json_ValueType;

/** Value read by Json_Value. */
typedef struct
{
    Json_ValueType type; /* One of Json_ValueType. */
    union
    {
        uint8_t boolean; /* JSON_BOOL. */
        int32_t signedInt; /* JSON_INT32. */
        uint32_t unsignedInt; /* JSON_UINT32. */
        double real; /* JSON_DOUBLE. */
        char text[JSON_TEXT_MAX]; /* JSON_STRING, zero terminated. */
    } value;
    uint32_t length; /* Bytes of the raw token in the body (JSON_RAW). */
} Json_Token;

/** Cursor over a fixed buffer. */
typedef struct
{
    char * buffer; /* Output buffer; NULL to only measure. */
    uint32_t capacity; /* Bytes available including the terminator. */
    uint32_t length; /* Bytes written so far. */
    uint8_t ok; /* Nonzero while everything fit. */
    char last; /* Last byte written; decides whether a key needs a comma. */
} Json_Writer;

/**
 * @brief Points a writer at a buffer and resets it.
 * @param writer Writer. Must not be NULL.
 * @param buffer Output; NULL to only measure the length.
 * @param capacity Bytes available including the terminator.
 * @serviceId 0x1b0
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Init(Json_Writer * writer, char * buffer, uint32_t capacity);

/**
 * @brief Terminates the text and reports whether everything fit.
 * @param writer Writer. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 * @serviceId 0x1b1
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
Core_ErrorType Json_Finish(Json_Writer * writer);

/**
 * @brief Appends raw text (numbers, brackets, literals).
 * @param writer Writer. Must not be NULL.
 * @param text Text. Must not be NULL.
 * @serviceId 0x1b2
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Raw(Json_Writer * writer, const char * text);

/**
 * @brief Appends a quoted and escaped string.
 * @param writer Writer. Must not be NULL.
 * @param text String, zero terminated. Must not be NULL.
 * @serviceId 0x1b3
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00002
 */
void Json_String(Json_Writer * writer, const char * text);

/**
 * @brief Appends an object key with the separating colon and the comma before it.
 * @param writer Writer. Must not be NULL.
 * @param key Key. Must not be NULL.
 * @serviceId 0x1b4
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Key(Json_Writer * writer, const char * key);

/**
 * @brief Appends a signed integer.
 * @param writer Writer. Must not be NULL.
 * @param value Value.
 * @serviceId 0x1b5
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Int(Json_Writer * writer, int32_t value);

/**
 * @brief Appends an unsigned integer.
 * @param writer Writer. Must not be NULL.
 * @param value Value.
 * @serviceId 0x1b6
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Uint(Json_Writer * writer, uint32_t value);

/**
 * @brief Appends a double in the shortest exact form.
 * @param writer Writer. Must not be NULL.
 * @param value Value.
 * @serviceId 0x1b7
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Double(Json_Writer * writer, double value);

/**
 * @brief Appends true or false.
 * @param writer Writer. Must not be NULL.
 * @param value Nonzero for true.
 * @serviceId 0x1b8
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Bool(Json_Writer * writer, uint8_t value);

/**
 * @brief Appends { or [.
 * @param writer Writer. Must not be NULL.
 * @param array Nonzero for [.
 * @serviceId 0x1b9
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_Begin(Json_Writer * writer, uint8_t array);

/**
 * @brief Appends } or ].
 * @param writer Writer. Must not be NULL.
 * @param array Nonzero for ].
 * @serviceId 0x1ba
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00001
 */
void Json_End(Json_Writer * writer, uint8_t array);

/**
 * @brief Finds the raw token of a key in a flat object.
 * @param body Body text, zero terminated. Must not be NULL.
 * @param key Key. Must not be NULL.
 * @param[out] start Receives the first character of the token. Must not be NULL.
 * @param[out] length Bytes of the token. Must not be NULL.
 * @return CORE_E_OK or CORE_E_NOT_FOUND.
 * @serviceId 0x1bb
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00003
 */
Core_ErrorType Json_Find(const char * body, const char * key, const char ** start, uint32_t * length);

/**
 * @brief Finds the raw token of the last occurrence of a key in a flat object.
 * @description Used for the members of a message that follow its payload, so
 *   that a member of the same name inside the payload is not taken instead.
 * @param body Body text, zero terminated. Must not be NULL.
 * @param key Key. Must not be NULL.
 * @param[out] start Receives the first character of the token. Must not be NULL.
 * @param[out] length Bytes of the token. Must not be NULL.
 * @return CORE_E_OK or CORE_E_NOT_FOUND.
 * @serviceId 0x1bc
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00003
 */
Core_ErrorType Json_FindLast(const char * body, const char * key, const char ** start, uint32_t * length);

/**
 * @brief Converts a token into a value; strings are unescaped into text.
 * @param token Token text. Must not be NULL.
 * @param length Bytes of the token.
 * @param[out] value Receives the value. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for an unknown literal, CORE_E_OUT_OF_RANGE for a long string.
 * @serviceId 0x1bd
 * @reentrant Reentrant (own writer)
 * @isr Not callable from interrupt context
 * @srs SRS_Json_00003
 */
Core_ErrorType Json_Value(const char * token, uint32_t length, Json_Token * value);

#endif /* JSON_H */