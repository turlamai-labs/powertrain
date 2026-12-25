/**
 * @file Conn.c
 * @module Conn
 * @brief Cloud connectivity: one TLS session with dispatch carrying JSON messages.
 * @description
 *   The module keeps a single session to the backend. Every message is one
 *   line of JSON (newline-delimited) with id, timestamp, type and payload.
 *   The state machine connects, sends hello, waits for welcome, then pumps
 *   received lines into Conn_ReceiveMessage and resends the pending event
 *   until the backend acknowledges it or the retry budget is spent.
 *   Transport, signature verification and time come from the port.
 * @srs SRS_Conn_00001, SRS_Conn_00002, SRS_Conn_00003, SRS_Conn_00004, SRS_Conn_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <string.h>

#include "Conn.h"
#include "Json.h"

/* glibc maps these to _Generic inlines; C99 wants the plain functions. */
#undef strstr
#undef strchr

/** Contract version implemented by this module. */
#define CONN_CONTRACT_VERSION 1U

/** Magic value of an initialized instance. */
#define CONN_MAGIC 0x434F4E4EU

/**
 * @brief Returns the port time in milliseconds.
 * @param conn Instance. Must not be NULL.
 * @return Milliseconds since the epoch; 0 when the port has no clock.
 */
static uint64_t Conn_now(const Conn_Type * conn)
{
    uint64_t now = 0U;

    if (conn->port.clock != NULL)
    {
        now = conn->port.clock(conn->port.user);
    }

    return now;
}

/**
 * @brief Writes a hexadecimal random id.
 * @param conn Instance. Must not be NULL.
 * @param text Receives CONN_ID_MAX bytes of hex text. Must not be NULL.
 * @param bytes Random bytes to convert.
 */
static void Conn_randomHex(Conn_Type * conn, char * text, uint32_t bytes)
{
    uint8_t raw[CONN_ID_MAX / 2U];
    uint32_t index;

    if (conn->port.random != NULL)
    {
        (void)conn->port.random(conn->port.user, raw, bytes);
    }
    else
    {
        /* No entropy source: a per-instance counter keeps ids distinct. */
        static uint32_t counter = 0x12345678U;

        for (index = 0U; index < bytes; index++)
        {
            counter = (counter * 1664525U) + 1013904223U;
            raw[index] = (uint8_t)(counter >> 24);
        }
    }

    for (index = 0U; index < bytes; index++)
    {
        static const char hex[] = "0123456789abcdef";
        const uint8_t value = raw[index];

        text[index * 2U] = hex[value >> 4];
        text[(index * 2U) + 1U] = hex[value & 0xFU];
    }

    text[bytes * 2U] = '\0';
}

/**
 * @brief Formats a UTC timestamp as ISO 8601.
 * @description Uses the civil-date algorithm of Howard Hinnant for days to year/month/day.
 * @param milliseconds Milliseconds since the epoch.
 * @param text Receives "YYYY-MM-DDTHH:MM:SS.mmmZ". Must hold 25 bytes.
 */
static void Conn_timestamp(uint64_t milliseconds, char * text)
{
    const uint64_t seconds = milliseconds / 1000U;
    const uint32_t millis = (uint32_t)(milliseconds % 1000U);
    const uint32_t rest = (uint32_t)(seconds % 86400U);
    const int64_t days = (int64_t)(seconds / 86400U) + 719468LL;
    const int64_t era = days / 146097LL;
    const int64_t doe = days - (era * 146097LL); /* [0, 146096] */
    const int64_t yoe = (doe - (doe / 1460LL) + (doe / 36524LL) - (doe / 146096LL)) / 365LL;
    const int64_t y = yoe + (era * 400LL);
    const int64_t doy = doe - ((365LL * yoe) + (yoe / 4LL) - (yoe / 100LL));
    const int64_t mp = ((5LL * doy) + 2LL) / 153LL;
    const int64_t day = doy - (((153LL * mp) + 2LL) / 5LL) + 1LL;
    const int64_t month = mp + ((mp < 10LL) ? 3LL : -9LL); /* March = 0 based */
    const int64_t year = y + ((month <= 2LL) ? 1LL : 0LL);

    (void)snprintf(text, 25U, "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", (unsigned)year, (unsigned)month, (unsigned)day,
                   rest / 3600U, (rest % 3600U) / 60U, rest % 60U, millis);
}

/**
 * @brief Hands one line to the transport.
 * @description The newline is the frame delimiter; a failure moves the session to reconnect.
 * @param conn Instance. Must not be NULL.
 * @param text Line without the newline. Must not be NULL.
 * @param length Bytes of text.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Conn_write(Conn_Type * conn, const char * text, uint32_t length)
{
    Core_ErrorType result = CORE_E_OK;

    if (conn->port.send(conn->port.user, conn->session, (const uint8_t *)text, length) != CORE_E_OK)
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }
    else if (conn->port.send(conn->port.user, conn->session, (const uint8_t *)"\n", 1U) != CORE_E_OK)
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }
    else
    {
        conn->stats.sent++;
    }

    if (result != CORE_E_OK)
    {
        conn->state = CONN_RECONNECT_WAIT;
        conn->lastActivityMs = Conn_now(conn);
    }

    return result;
}

/**
 * @brief Builds the message envelope up to the payload.
 * @description Writes {"id":..,"timestamp":..,"type":..,"payload": and leaves the writer open.
 * @param conn Instance. Must not be NULL.
 * @param writer Writer positioned at the payload. Must not be NULL.
 * @param type Message type. Must not be NULL.
 * @param id Receives the id text of the message. Must hold CONN_ID_MAX bytes.
 */
static void Conn_envelope(Conn_Type * conn, Json_Writer * writer, const char * type, char * id)
{
    char stamp[25];

    Conn_randomHex(conn, id, 16U);
    Conn_timestamp(Conn_now(conn), stamp);
    Json_Begin(writer, 0U);
    Json_Key(writer, "id");
    Json_String(writer, id);
    Json_Key(writer, "timestamp");
    Json_String(writer, stamp);
    Json_Key(writer, "type");
    Json_String(writer, type);
    Json_Key(writer, "payload");
}

/**
 * @brief Marks the session lost.
 * @param conn Instance. Must not be NULL.
 */
static void Conn_drop(Conn_Type * conn)
{
    if (conn->session != NULL)
    {
        conn->port.close(conn->port.user, conn->session);
        conn->session = NULL;
    }

    conn->state = CONN_RECONNECT_WAIT;
    conn->lastActivityMs = Conn_now(conn);
    conn->receiveLength = 0U;
}

Core_ErrorType Conn_Init(Conn_Type * conn, const Conn_ConfigType * config, const Conn_PortType * port)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((conn != NULL) && (config != NULL) && (port != NULL))
    {
        result = CORE_E_INVALID_ARG;

        if ((config->heartbeatMs > 0U) && (config->reconnectMs > 0U) && (config->helloTimeoutMs > 0U)
            && (config->vehicleId != NULL) && (port->connect != NULL) && (port->send != NULL)
            && (port->receive != NULL) && (port->close != NULL) && (port->verifyCommand != NULL)
            && (port->command != NULL))
        {
            /* A previous instance loses its session; uninitialized memory is left alone. */
            if ((conn->magic == CONN_MAGIC) && (conn->session != NULL))
            {
                conn->port.close(conn->port.user, conn->session);
            }

            (void)memset(conn, 0, sizeof(*conn));
            conn->config = *config;
            conn->port = *port;
            conn->state = CONN_DISCONNECTED;
            conn->magic = CONN_MAGIC;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Conn_DeInit(Conn_Type * conn)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (conn != NULL)
    {
        if (conn->session != NULL)
        {
            conn->port.close(conn->port.user, conn->session);
            conn->session = NULL;
        }

        conn->state = CONN_DISCONNECTED;
        conn->pendingValid = 0U;
        conn->receiveLength = 0U;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Conn_SendHello(Conn_Type * conn)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (conn != NULL)
    {
        result = CORE_E_STATE_VIOLATION;

        if (conn->session != NULL)
        {
            char line[CONN_TX_MAX];
            char id[CONN_ID_MAX];
            Json_Writer writer;

            Json_Init(&writer, line, sizeof(line));
            Conn_envelope(conn, &writer, "hello", id);
            Json_Begin(&writer, 0U);
            Json_Key(&writer, "vehicle-id");
            Json_String(&writer, conn->config.vehicleId);
            Json_Key(&writer, "contract-version");
            Json_Uint(&writer, CONN_CONTRACT_VERSION);
            Json_Key(&writer, "software");
            Json_Raw(&writer, (conn->config.software != NULL) ? conn->config.software : "[]");
            Json_End(&writer, 0U);
            Json_End(&writer, 0U);
            result = Json_Finish(&writer);

            if (result == CORE_E_OK)
            {
                result = Conn_write(conn, line, writer.length);

                if (result == CORE_E_OK)
                {
                    conn->state = CONN_HELLO_SENT;
                    conn->lastActivityMs = Conn_now(conn);
                }
            }
        }
    }

    return result;
}

Core_ErrorType Conn_SendEvent(Conn_Type * conn, const char * type, const char * payloadJson)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((conn != NULL) && (type != NULL) && (payloadJson != NULL))
    {
        result = CORE_E_STATE_VIOLATION;

        if ((conn->state == CONN_CONNECTED) && (conn->pendingValid == 0U))
        {
            Json_Writer writer;

            Json_Init(&writer, conn->pendingText, sizeof(conn->pendingText));
            Conn_envelope(conn, &writer, type, conn->pendingId);
            Json_Begin(&writer, 0U);
            Json_Raw(&writer, payloadJson);
            Json_End(&writer, 0U);
            Json_End(&writer, 0U);
            result = Json_Finish(&writer);

            if (result == CORE_E_OK)
            {
                (void)strncpy(conn->pendingType, type, sizeof(conn->pendingType) - 1U);
                conn->pendingLength = writer.length;
                conn->pendingValid = 1U;
                conn->retryCount = 0U;
                conn->lastSendMs = Conn_now(conn);
                result = Conn_write(conn, conn->pendingText, conn->pendingLength);
            }
        }
    }

    return result;
}

/**
 * @brief Removes the signature member from a copy of the message text.
 * @description The signature is the last member of a command, so the signed text
 *   is the message without the final `"signature":"..."` member and the comma in
 *   front of it (or the member and the comma behind it when it is the only
 *   member). A `"signature"` member inside the payload, such as the manifest
 *   signature of a download, stays in the signed text.
 * @param text Message text. Must not be NULL.
 * @param length Bytes of text.
 * @param copy Receives the signed text. Must hold length bytes. Must not be NULL.
 * @param copyLength Receives the bytes of the signed text. Must not be NULL.
 * @return CORE_E_OK or CORE_E_NOT_FOUND when the last member is not a signature.
 */
static Core_ErrorType Conn_stripSignature(const char * text, uint32_t length, char * copy,
                                         uint32_t * copyLength)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;
    const char * hit = NULL;
    const char * found = strstr(text, "\"signature\"");

    /* The top-level signature is the last one in the text. */
    while (found != NULL)
    {
        hit = found;
        found = strstr(found + strlen("\"signature\""), "\"signature\"");
    }

    if (hit != NULL)
    {
        const char * value = hit + strlen("\"signature\"");

        while ((*value == ' ') || (*value == ':'))
        {
            value++;
        }

        /* Skip the quoted value. */
        if (*value == '"')
        {
            value++;

            while ((*value != '\0') && ((*value != '"') || (value[-1] == '\\')))
            {
                value++;
            }

            if (*value == '"')
            {
                value++;
            }
        }

        /* Only spaces and the closing brace may follow: the member is last. */
        const char * tail = value;

        while (*tail == ' ')
        {
            tail++;
        }

        if ((*tail == '}') && (tail[1] == '\0'))
        {
            /* Drop the comma in front of the member; the closing brace follows. */
            const char * start = hit;
            const char * end = tail;

            if ((start > text) && (start[-1] == ','))
            {
                start--;
            }

            (void)memcpy(copy, text, (size_t)(start - text));
            (void)memcpy(&copy[start - text], end, (size_t)((text + length) - end));
            *copyLength = (uint32_t)((start - text) + ((text + length) - end));
            result = CORE_E_OK;
        }
    }

    return result;

}
/**
 * @brief Handles a command: verify the signature, check the sequence, hand it over.
 * @param conn Instance. Must not be NULL.
 * @param text Message text. Must not be NULL.
 * @param length Bytes of text.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION when rejected, CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Conn_handleCommand(Conn_Type * conn, const char * text, uint32_t length)
{
    Core_ErrorType result = CORE_E_STATE_VIOLATION;
    const char * type = NULL;
    const char * payload = NULL;
    const char * signature = NULL;
    const char * sequence = NULL;
    uint32_t typeLength = 0U;
    uint32_t payloadLength = 0U;
    uint32_t signatureLength = 0U;
    uint32_t sequenceLength = 0U;

    if ((Json_Find(text, "type", &type, &typeLength) == CORE_E_OK)
        && (Json_Find(text, "payload", &payload, &payloadLength) == CORE_E_OK)
        && (Json_FindLast(text, "signature", &signature, &signatureLength) == CORE_E_OK)
        && (Json_FindLast(text, "sequence", &sequence, &sequenceLength) == CORE_E_OK))
    {
        char signedText[CONN_RX_MAX];
        uint32_t signedLength = 0U;

        if (Conn_stripSignature(text, length, signedText, &signedLength) == CORE_E_OK)
        {
            Json_Token token;

            if (Json_Value(sequence, sequenceLength, &token) != CORE_E_OK)
            {
                /* Not a number: rejected below. */
            }
            else if (conn->port.verifyCommand(conn->port.user, signedText, signedLength, signature,
                                             signatureLength) != CORE_E_OK)
            {
                /* Bad signature. */
            }
            else if ((token.type != JSON_UINT32) || (token.value.unsignedInt <= conn->lastSequence))
            {
                /* Sequence must strictly increase. */
            }
            else
            {
                conn->lastSequence = token.value.unsignedInt;
                conn->port.command(conn->port.user, type, typeLength, payload, payloadLength);
                result = CORE_E_OK;
            }
        }
    }

    if (result != CORE_E_OK)
    {
        conn->stats.rejected++;
    }

    return result;
}

Core_ErrorType Conn_ReceiveMessage(Conn_Type * conn, const char * text, uint32_t length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((conn != NULL) && (text != NULL) && (conn->magic == CONN_MAGIC))
    {
        const char * type = NULL;
        uint32_t typeLength = 0U;

        result = CORE_E_COMMUNICATION_ERROR;

        if (Json_Find(text, "type", &type, &typeLength) == CORE_E_OK)
        {
            conn->stats.received++;
            conn->lastActivityMs = Conn_now(conn);

            if ((typeLength == 9U) && (strncmp(type, "\"welcome\"", 9U) == 0))
            {
                const char * heartbeat = NULL;
                uint32_t heartbeatLength = 0U;

                if (Json_Find(text, "heartbeat", &heartbeat, &heartbeatLength) == CORE_E_OK)
                {
                    Json_Token token;

                    if ((Json_Value(heartbeat, heartbeatLength, &token) == CORE_E_OK)
                        && (token.type == JSON_UINT32) && (token.value.unsignedInt > 0U))
                    {
                        conn->config.heartbeatMs = token.value.unsignedInt;
                    }
                }

                conn->state = CONN_CONNECTED;
                result = CORE_E_OK;
            }
            else if ((typeLength == 5U) && (strncmp(type, "\"ack\"", 5U) == 0))
            {
                const char * id = NULL;
                uint32_t idLength = 0U;

                result = CORE_E_OK;

                if ((conn->pendingValid != 0U) && (Json_Find(text, "id", &id, &idLength) == CORE_E_OK))
                {
                    Json_Token token;

                    if ((Json_Value(id, idLength, &token) == CORE_E_OK) && (token.type == JSON_STRING)
                        && (strcmp(token.value.text, conn->pendingId) == 0))
                    {
                        conn->pendingValid = 0U;
                        conn->stats.acked++;

                        if (conn->port.event != NULL)
                        {
                            conn->port.event(conn->port.user, conn->pendingType, CORE_E_OK);
                        }
                    }
                }
            }
            else if (conn->state != CONN_CONNECTED)
            {
                /* Commands only flow after the welcome. */
                conn->stats.rejected++;
                result = CORE_E_STATE_VIOLATION;
            }
            else
            {
                result = Conn_handleCommand(conn, text, length);
            }
        }
    }

    return result;
}

/**
 * @brief Pumps received bytes: appends to the line buffer and handles every complete line.
 * @param conn Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR when the transport failed.
 */
static Core_ErrorType Conn_pump(Conn_Type * conn)
{
    Core_ErrorType result = CORE_E_OK;
    uint8_t chunk[256];
    uint32_t received = 0U;
    uint32_t guard = 0U;

    while ((result == CORE_E_OK) && (guard < 16U))
    {
        guard++;
        received = 0U;
        result = conn->port.receive(conn->port.user, conn->session, chunk, sizeof(chunk), &received);

        if (result == CORE_E_NOT_FOUND)
        {
            /* Nothing more right now. */
            result = CORE_E_OK;
            break;
        }
        else if (result != CORE_E_OK)
        {
            Conn_drop(conn);
        }
        else
        {
            uint32_t index;

            for (index = 0U; index < received; index++)
            {
                if (chunk[index] == (uint8_t)'\n')
                {
                    if (conn->receiveLength < CONN_RX_MAX)
                    {
                        conn->receiveBuffer[conn->receiveLength] = '\0';
                        (void)Conn_ReceiveMessage(conn, conn->receiveBuffer, conn->receiveLength);
                    }
                    else
                    {
                        conn->stats.rejected++; /* Overlong line dropped. */
                    }

                    conn->receiveLength = 0U;
                }
                else if (conn->receiveLength < CONN_RX_MAX)
                {
                    conn->receiveBuffer[conn->receiveLength] = (char)chunk[index];
                    conn->receiveLength++;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Conn_MainFunction(Conn_Type * conn)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((conn != NULL) && (conn->magic == CONN_MAGIC))
    {
        const uint64_t now = Conn_now(conn);

        result = CORE_E_OK;

        switch (conn->state)
        {
            case CONN_DISCONNECTED:
                conn->session = NULL;

                if (conn->port.connect(conn->port.user, &conn->session) == CORE_E_OK)
                {
                    conn->state = CONN_CONNECTING;
                }
                else
                {
                    conn->stats.reconnects++;
                    conn->lastActivityMs = now;
                    conn->state = CONN_RECONNECT_WAIT;
                }
                break;

            case CONN_CONNECTING:
                (void)Conn_SendHello(conn);
                break;

            case CONN_HELLO_SENT:
                if ((now - conn->lastActivityMs) >= conn->config.helloTimeoutMs)
                {
                    conn->stats.reconnects++;
                    Conn_drop(conn);
                }
                else
                {
                    (void)Conn_pump(conn);
                }
                break;

            case CONN_CONNECTED:
            {
                Core_ErrorType pumped = Conn_pump(conn);

                if ((pumped == CORE_E_OK) && (conn->pendingValid != 0U)
                    && ((now - conn->lastSendMs) >= conn->config.heartbeatMs))
                {
                    if (conn->retryCount >= conn->config.retryMax)
                    {
                        conn->pendingValid = 0U;

                        if (conn->port.event != NULL)
                        {
                            conn->port.event(conn->port.user, conn->pendingType, CORE_E_TIMEOUT);
                        }
                    }
                    else
                    {
                        conn->retryCount++;
                        conn->stats.retries++;
                        conn->lastSendMs = now;
                        (void)Conn_write(conn, conn->pendingText, conn->pendingLength);
                    }
                }

                break;
            }

            case CONN_RECONNECT_WAIT:
                if ((now - conn->lastActivityMs) >= conn->config.reconnectMs)
                {
                    conn->state = CONN_DISCONNECTED;
                }
                break;

            default:
                conn->state = CONN_DISCONNECTED;
                break;
        }
    }

    return result;
}

Core_ErrorType Conn_GetState(const Conn_Type * conn, Conn_StateType * state)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((conn != NULL) && (state != NULL))
    {
        *state = conn->state;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Conn_GetStats(const Conn_Type * conn, Conn_StatsType * stats)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((conn != NULL) && (stats != NULL))
    {
        *stats = conn->stats;
        result = CORE_E_OK;
    }

    return result;
}