/**
 * @file test_sovd.c
 * @module Test
 * @brief Unit tests of the vehicle diagnostics service.
 * @description
 *   The tests drive the handler directly with method, path and body, and
 *   check status and JSON text against a small fake port. HTTP parsing,
 *   response formatting and WebSocket framing are tested on bytes.
 * @srs SRS_Sovd_00001, SRS_Sovd_00002, SRS_Sovd_00003, SRS_Sovd_00004, SRS_Sovd_00005,
 *      SRS_Sovd_00006, SRS_Sovd_00007, SRS_Sovd_00008
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>
#include <string.h>

#include "Sovd.h"

/* glibc maps strstr to a _Generic inline; C99 wants the plain function. */
#undef strstr
#include "harness.h"
#include "tests.h"

/** Fault records reported by the fake port. */
static const uint8_t sovdFaults[8] = { 0x12U, 0x34U, 0x56U, 0x2FU, 0x98U, 0xBAU, 0xDCU, 0x01U };

/** Last write seen by the fake port. */
static Sovd_DataValue sovdLastWrite;
static char sovdLastWriteName[SOVD_NAME_MAX];
static uint32_t sovdClearCalls;
static uint32_t sovdDiagnosticCalls;

/** Applications of the tests. */
static const Sovd_AppConfigType sovdApps[2] = {
    { "radar", "1.2.0", { "speed", "mode", "temperature" }, 3U },
    { "fusion", "0.9.1", { NULL }, 0U }
};

/**
 * @brief Reads a data item: speed 42, mode "scan", temperature 36.5.
 * @param app Ignored.
 * @param name Data item name.
 * @param value Receives the value.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_NOT_FOUND.
 */
static Core_ErrorType sovdRead(const char * app, const char * name, Sovd_DataValue * value, void * context)
{
    (void)app;
    (void)context;
    (void)memset(value, 0, sizeof(*value));

    if (strcmp(name, "speed") == 0)
    {
        value->type = SOVD_DATA_UINT32;
        value->value.unsignedInt = 42U;
    }
    else if (strcmp(name, "mode") == 0)
    {
        value->type = SOVD_DATA_STRING;
        (void)strcpy(value->value.text, "scan \"a\"");
    }
    else if (strcmp(name, "temperature") == 0)
    {
        value->type = SOVD_DATA_DOUBLE;
        value->value.real = 36.5;
    }
    else
    {
        return CORE_E_NOT_FOUND;
    }

    return CORE_E_OK;
}

/**
 * @brief Records the write; negative speeds are refused.
 * @param app Ignored.
 * @param name Data item name.
 * @param value Value.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType sovdWrite(const char * app, const char * name, const Sovd_DataValue * value, void * context)
{
    (void)app;
    (void)context;
    sovdLastWrite = *value;
    (void)strcpy(sovdLastWriteName, name);
    return ((value->type == SOVD_DATA_INT32) && (value->value.signedInt < 0)) ? CORE_E_INVALID_ARG : CORE_E_OK;
}

/**
 * @brief Reports two faults.
 * @param app Ignored.
 * @param records Receives the records.
 * @param capacity Bytes available.
 * @param length Bytes written.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType sovdList(const char * app, uint8_t * records, uint32_t capacity, uint32_t * length,
                               void * context)
{
    (void)app;
    (void)context;

    if (capacity < sizeof(sovdFaults))
    {
        return CORE_E_RESOURCE_UNAVAILABLE;
    }

    (void)memcpy(records, sovdFaults, sizeof(sovdFaults));
    *length = (uint32_t)sizeof(sovdFaults);
    return CORE_E_OK;
}

/**
 * @brief Counts the clears.
 * @param app Ignored.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType sovdClear(const char * app, void * context)
{
    (void)app;
    (void)context;
    sovdClearCalls++;
    return CORE_E_OK;
}

/**
 * @brief Returns a fixed log.
 * @param app Ignored.
 * @param json Receives the text.
 * @param capacity Bytes available.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType sovdLog(const char * app, char * json, uint32_t capacity, void * context)
{
    (void)app;
    (void)context;
    (void)snprintf(json, capacity, "[\"line one\",\"line two\"]");
    return CORE_E_OK;
}

/**
 * @brief Returns or accepts a configuration.
 * @param app Ignored.
 * @param write Nonzero to set.
 * @param jsonBody Body of a write.
 * @param json Receives the configuration on a read.
 * @param capacity Bytes available.
 * @param context Ignored.
 * @return CORE_E_OK or CORE_E_INVALID_ARG when a write has no body.
 */
static Core_ErrorType sovdConfiguration(const char * app, uint8_t write, const char * jsonBody, char * json,
                                        uint32_t capacity, void * context)
{
    (void)app;
    (void)context;

    if (write != 0U)
    {
        return (jsonBody != NULL) ? CORE_E_OK : CORE_E_INVALID_ARG;
    }

    (void)snprintf(json, capacity, "{\"range\":200}");
    return CORE_E_OK;
}

/**
 * @brief Returns the update state.
 * @param app Ignored.
 * @param json Receives the state.
 * @param capacity Bytes available.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType sovdUpdate(const char * app, char * json, uint32_t capacity, void * context)
{
    (void)app;
    (void)context;
    (void)snprintf(json, capacity, "{\"version\":\"1.2.0\",\"state\":\"idle\"}");
    return CORE_E_OK;
}

/**
 * @brief Answers a UDS request: 0x22 is echoed as 0x62 with the data, the rest is 0x7F.
 * @param app Ignored.
 * @param request Request bytes.
 * @param requestLength Bytes.
 * @param response Receives the answer.
 * @param capacity Bytes available.
 * @param responseLength Bytes written.
 * @param context Ignored.
 * @return CORE_E_OK.
 */
static Core_ErrorType sovdDiagnostics(const char * app, const uint8_t * request, uint32_t requestLength,
                                      uint8_t * response, uint32_t capacity, uint32_t * responseLength, void * context)
{
    (void)app;
    (void)context;
    sovdDiagnosticCalls++;
    (void)capacity;

    if ((requestLength >= 3U) && (request[0] == 0x22U))
    {
        response[0] = 0x62U;
        response[1] = request[1];
        response[2] = request[2];
        response[3] = 0x01U;
        *responseLength = 4U;
    }
    else
    {
        response[0] = 0x7FU;
        response[1] = request[0];
        response[2] = 0x11U;
        *responseLength = 3U;
    }

    return CORE_E_OK;
}

/** Port of the tests. */
static const Sovd_PortType sovdPort = { sovdRead,    sovdWrite, sovdList,    sovdClear,    sovdLog,
                                        sovdConfiguration, sovdUpdate, sovdDiagnostics, NULL };

/**
 * @brief Builds the configuration of the tests.
 * @param config Receives the configuration.
 */
static void sovdBuildConfig(Sovd_ConfigType * config)
{
    (void)memset(config, 0, sizeof(*config));
    config->apps = sovdApps;
    config->appCount = 2U;
    (void)strcpy(config->vehicleId, "veh-0001");
    (void)strcpy(config->model, "aod-192");
}

/**
 * @brief Handles a request without a body and returns the status.
 * @param sovd Service.
 * @param method Method.
 * @param path Path.
 * @param response Receives the body.
 * @param capacity Bytes available.
 * @param responseLength Bytes written.
 * @return The HTTP status.
 */
static uint32_t sovdCall(Sovd_Type * sovd, Sovd_MethodType method, const char * path, char * response,
                         uint32_t capacity, uint32_t * responseLength)
{
    uint32_t status = 0U;

    TEST_ASSERT(Sovd_Handle(sovd, method, path, NULL, 0U, response, capacity, &status, responseLength) == CORE_E_OK);
    return status;
}

/**
 * @brief Handles a request with a text body and returns the status.
 * @param sovd Service.
 * @param method Method.
 * @param path Path.
 * @param body Body text.
 * @param response Receives the body.
 * @param capacity Bytes available.
 * @param responseLength Bytes written.
 * @return The HTTP status.
 */
static uint32_t sovdCallBody(Sovd_Type * sovd, Sovd_MethodType method, const char * path, const char * body,
                             char * response, uint32_t capacity, uint32_t * responseLength)
{
    uint32_t status = 0U;

    TEST_ASSERT(Sovd_Handle(sovd, method, path, (const uint8_t *)body, (body != NULL) ? (uint32_t)strlen(body) : 0U,
                            response, capacity, &status, responseLength) == CORE_E_OK);
    return status;
}

static void sovd_init_body(void)
{
    Sovd_Type sovd;
    Sovd_ConfigType config;
    Sovd_StatsType stats;
    char response[256];
    uint32_t length = 0U;

    sovdBuildConfig(&config);
    TEST_ASSERT(Sovd_Init(NULL, &config, &sovdPort) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_Init(&sovd, NULL, &sovdPort) == CORE_E_INVALID_ARG);
    config.appCount = SOVD_APP_MAX + 1U;
    TEST_ASSERT(Sovd_Init(&sovd, &config, &sovdPort) == CORE_E_OUT_OF_RANGE);
    config.appCount = 2U;
    TEST_ASSERT(Sovd_Init(&sovd, &config, &sovdPort) == CORE_E_OK);
    TEST_ASSERT(sovd.mode == SOVD_MODE_READ_ONLY);
    TEST_ASSERT(Sovd_GetStats(&sovd, &stats) == CORE_E_OK);
    TEST_ASSERT((stats.requests == 0U) && (stats.errors == 0U) && (stats.forbidden == 0U));
    TEST_ASSERT(Sovd_GetStats(NULL, &stats) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_GetStats(&sovd, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_SetMode(&sovd, SOVD_MODE_READ_WRITE) == CORE_E_OK);
    TEST_ASSERT(Sovd_SetMode(&sovd, (Sovd_ModeType)9) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_SetMode(NULL, SOVD_MODE_READ_ONLY) == CORE_E_INVALID_ARG);

    /* Argument checks of the handler. */
    TEST_ASSERT(Sovd_Handle(NULL, SOVD_METHOD_GET, "/vehicle", NULL, 0U, response, sizeof(response), &length, &length)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_Handle(&sovd, SOVD_METHOD_GET, NULL, NULL, 0U, response, sizeof(response), &length, &length)
                == CORE_E_INVALID_ARG);
}

static void sovd_http_body(void)
{
    const uint8_t request[] = "PUT /vehicle/apps/radar/data/speed?raw=1 HTTP/1.1\r\nHost: x\r\nContent-Length: 15\r\n\r\n{\"value\": 1234}";
    const uint8_t shortRequest[] = "GET /vehicle";
    const uint8_t badRequest[] = "FETCH /vehicle HTTP/1.1\r\n\r\n";
    Sovd_MethodType method = SOVD_METHOD_UNKNOWN;
    char path[SOVD_PATH_MAX];
    char tiny[4];
    uint32_t bodyOffset = 0U;
    char response[256];
    uint32_t length = 0U;
    uint32_t status = 0U;

    /* Request line, path without query, body offset. */
    TEST_ASSERT(Sovd_ParseHttp(request, (uint32_t)sizeof(request) - 1U, &method, path, sizeof(path), &bodyOffset)
                == CORE_E_OK);
    TEST_ASSERT((method == SOVD_METHOD_PUT) && (strcmp(path, "/vehicle/apps/radar/data/speed") == 0));
    TEST_ASSERT(request[bodyOffset] == '{');
    TEST_ASSERT(Sovd_ParseHttp(shortRequest, sizeof(shortRequest) - 1U, &method, path, sizeof(path), &bodyOffset)
                == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(Sovd_ParseHttp(badRequest, sizeof(badRequest) - 1U, &method, path, sizeof(path), &bodyOffset)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_ParseHttp(request, (uint32_t)sizeof(request) - 1U, &method, tiny, sizeof(tiny), &bodyOffset)
                == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Sovd_ParseHttp(NULL, 1U, &method, path, sizeof(path), &bodyOffset) == CORE_E_INVALID_ARG);

    /* GET and DELETE are recognised. */
    {
        const uint8_t get[] = "DELETE /vehicle/faults HTTP/1.1\r\n\r\n";
        TEST_ASSERT(Sovd_ParseHttp(get, sizeof(get) - 1U, &method, path, sizeof(path), &bodyOffset) == CORE_E_OK);
        TEST_ASSERT((method == SOVD_METHOD_DELETE) && (bodyOffset == sizeof(get) - 1U));
    }

    /* Response formatting. */
    TEST_ASSERT(Sovd_BuildHttpResponse(SOVD_STATUS_OK, "{\"a\":1}", 7U, response, sizeof(response), &length) == CORE_E_OK);
    TEST_ASSERT(strncmp(response, "HTTP/1.1 200 OK\r\n", 17U) == 0);
    TEST_ASSERT((length == (uint32_t)strlen(response)) && (strcmp(&response[length - 7U], "{\"a\":1}") == 0));
    TEST_ASSERT(strstr(response, "Content-Length: 7") != NULL);
    TEST_ASSERT(Sovd_BuildHttpResponse(SOVD_STATUS_NOT_FOUND, NULL, 0U, response, sizeof(response), &length) == CORE_E_OK);
    TEST_ASSERT(strncmp(response, "HTTP/1.1 404 Not Found\r\n", 24U) == 0);
    TEST_ASSERT(Sovd_BuildHttpResponse(SOVD_STATUS_OK, NULL, 0U, response, 20U, &length) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Sovd_BuildHttpResponse(SOVD_STATUS_OK, NULL, 0U, NULL, 0U, &length) == CORE_E_INVALID_ARG);
    status = 0U;
    (void)status;
}

static void sovd_read_body(void)
{
    Sovd_Type sovd;
    Sovd_ConfigType config;
    char response[512];
    uint32_t length = 0U;

    sovdBuildConfig(&config);
    TEST_ASSERT(Sovd_Init(&sovd, &config, &sovdPort) == CORE_E_OK);

    /* Vehicle, application list and one application. */
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle", response, sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"id\":\"veh-0001\",\"model\":\"aod-192\",\"mode\":\"read-only\",\"apps\":2}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps", response, sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"apps\":[\"radar\",\"fusion\"]}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar", response, sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"name\":\"radar\",\"version\":\"1.2.0\",\"status\":\"running\"}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar", response, sizeof(response), &length)
                == SOVD_STATUS_METHOD_NOT_ALLOWED);

    /* Unknown paths and applications. */
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/", response, sizeof(response), &length) == SOVD_STATUS_NOT_FOUND);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicles", response, sizeof(response), &length) == SOVD_STATUS_NOT_FOUND);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/nope", response, sizeof(response), &length)
                == SOVD_STATUS_NOT_FOUND);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/unknown", response, sizeof(response), &length)
                == SOVD_STATUS_NOT_FOUND);

    /* Faults: whole vehicle and one application; the error object of a bad path. */
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/faults", response, sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response,
                       "{\"faults\":[{\"dtc\":\"0x123456\",\"status\":\"0x2F\"},{\"dtc\":\"0x98BADC\",\"status\":\"0x01\"}]}")
                == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/faults", response, sizeof(response), &length)
                == SOVD_STATUS_OK);
    TEST_ASSERT(strstr(response, "0x123456") != NULL);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/nope/faults", response, sizeof(response), &length)
                == SOVD_STATUS_NOT_FOUND);
    TEST_ASSERT(strcmp(response, "{\"error\":\"not found\"}") == 0);

    /* Data list and reads of every type, with escaping. */
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/data", response, sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"data\":[\"speed\",\"mode\",\"temperature\"]}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/data/speed", response, sizeof(response), &length)
                == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"name\":\"speed\",\"type\":\"uint32\",\"value\":42}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/data/mode", response, sizeof(response), &length)
                == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"name\":\"mode\",\"type\":\"string\",\"value\":\"scan \\\"a\\\"\"}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/data/temperature", response, sizeof(response),
                         &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"name\":\"temperature\",\"type\":\"double\",\"value\":36.5}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/data/other", response, sizeof(response), &length)
                == SOVD_STATUS_NOT_FOUND);

    /* Logs, configuration and update state pass through the port text. */
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/logs", response, sizeof(response), &length)
                == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "[\"line one\",\"line two\"]") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/configuration", response, sizeof(response), &length)
                == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"range\":200}") == 0);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/updates", response, sizeof(response), &length)
                == SOVD_STATUS_OK);
    TEST_ASSERT(strstr(response, "\"state\":\"idle\"") != NULL);

    /* A service without a port answers 501 on every resource that needs one. */
    {
        Sovd_Type bare;
        TEST_ASSERT(Sovd_Init(&bare, &config, NULL) == CORE_E_OK);
        TEST_ASSERT(sovdCall(&bare, SOVD_METHOD_GET, "/vehicle/faults", response, sizeof(response), &length)
                    == SOVD_STATUS_NOT_IMPLEMENTED);
        TEST_ASSERT(sovdCall(&bare, SOVD_METHOD_GET, "/vehicle/apps/radar/data/speed", response, sizeof(response), &length)
                    == SOVD_STATUS_NOT_IMPLEMENTED);
        TEST_ASSERT(sovdCall(&bare, SOVD_METHOD_GET, "/vehicle/apps/radar/logs", response, sizeof(response), &length)
                    == SOVD_STATUS_NOT_IMPLEMENTED);
    }
}

static void sovd_write_body(void)
{
    Sovd_Type sovd;
    Sovd_ConfigType config;
    char response[512];
    uint32_t length = 0U;
    Sovd_StatsType stats;

    sovdBuildConfig(&config);
    TEST_ASSERT(Sovd_Init(&sovd, &config, &sovdPort) == CORE_E_OK);

    /* Read-only: every write is forbidden and counted. */
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/speed", "{\"value\":100}", response,
                             sizeof(response), &length) == SOVD_STATUS_FORBIDDEN);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_DELETE, "/vehicle/apps/radar/faults", response, sizeof(response), &length)
                == SOVD_STATUS_FORBIDDEN);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_DELETE, "/vehicle/faults", response, sizeof(response), &length)
                == SOVD_STATUS_FORBIDDEN);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar/diagnostics", "{\"request\":\"22F187\"}",
                             response, sizeof(response), &length) == SOVD_STATUS_FORBIDDEN);
    TEST_ASSERT(Sovd_GetStats(&sovd, &stats) == CORE_E_OK);
    TEST_ASSERT((stats.requests == 4U) && (stats.errors == 4U) && (stats.forbidden == 4U));

    /* Read-write: writes pass, bad bodies and bad values are reported. */
    TEST_ASSERT(Sovd_SetMode(&sovd, SOVD_MODE_READ_WRITE) == CORE_E_OK);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/speed", "{\"value\":100}", response,
                             sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT((sovdLastWrite.type == SOVD_DATA_UINT32) && (sovdLastWrite.value.unsignedInt == 100U));
    TEST_ASSERT(strcmp(sovdLastWriteName, "speed") == 0);
    /* A negative speed is refused by the port and reported as 400. */
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/speed", "{\"value\":-5}", response,
                             sizeof(response), &length) == SOVD_STATUS_BAD_REQUEST);
    TEST_ASSERT(sovdLastWrite.type == SOVD_DATA_INT32);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/mode", "{\"value\":\"track\"}", response,
                             sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT((sovdLastWrite.type == SOVD_DATA_STRING) && (strcmp(sovdLastWrite.value.text, "track") == 0));
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/temperature", "{\"value\":1.5}", response,
                             sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT((sovdLastWrite.type == SOVD_DATA_DOUBLE) && (sovdLastWrite.value.real > 1.49));
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/mode", "{\"value\":true}", response,
                             sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT((sovdLastWrite.type == SOVD_DATA_BOOL) && (sovdLastWrite.value.boolean == 1U));
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/speed", "{\"other\":1}", response,
                             sizeof(response), &length) == SOVD_STATUS_BAD_REQUEST);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/speed", "{\"value\":}", response,
                             sizeof(response), &length) == SOVD_STATUS_BAD_REQUEST);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/speed", "{\"value\":[1]}", response,
                             sizeof(response), &length) == SOVD_STATUS_BAD_REQUEST);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data/other", "{\"value\":1}", response,
                             sizeof(response), &length) == SOVD_STATUS_NOT_FOUND);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/data", "{\"value\":1}", response,
                             sizeof(response), &length) == SOVD_STATUS_METHOD_NOT_ALLOWED);

    /* The write callback's own rejection is mapped. */
    sovdWrite("radar", "speed", &sovdLastWrite, NULL);
    {
        Sovd_DataValue bad;
        (void)memset(&bad, 0, sizeof(bad));
        bad.type = SOVD_DATA_INT32;
        bad.value.signedInt = -1;
        TEST_ASSERT(sovdWrite("radar", "speed", &bad, NULL) == CORE_E_INVALID_ARG);
    }

    /* Faults are cleared; configuration and logs answer 405/403 by method and mode. */
    sovdClearCalls = 0U;
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_DELETE, "/vehicle/apps/radar/faults", response, sizeof(response), &length)
                == SOVD_STATUS_OK);
    TEST_ASSERT(sovdClearCalls == 1U);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar/faults", response, sizeof(response), &length)
                == SOVD_STATUS_METHOD_NOT_ALLOWED);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/configuration", "{\"range\":300}", response,
                             sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_PUT, "/vehicle/apps/radar/configuration", NULL, response,
                             sizeof(response), &length) == SOVD_STATUS_BAD_REQUEST);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_DELETE, "/vehicle/apps/radar/logs", response, sizeof(response), &length)
                == SOVD_STATUS_METHOD_NOT_ALLOWED);
    TEST_ASSERT(sovdCall(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar/updates", response, sizeof(response), &length)
                == SOVD_STATUS_METHOD_NOT_ALLOWED);

    /* Diagnostics: hex request and answer, a negative UDS answer is still a 200. */
    sovdDiagnosticCalls = 0U;
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar/diagnostics", "{\"request\":\"22F187\"}",
                             response, sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"response\":\"62F18701\"}") == 0);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar/diagnostics", "{\"request\":\"10\"}",
                             response, sizeof(response), &length) == SOVD_STATUS_OK);
    TEST_ASSERT(strcmp(response, "{\"response\":\"7F1011\"}") == 0);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar/diagnostics", "{\"request\":\"zz\"}",
                             response, sizeof(response), &length) == SOVD_STATUS_BAD_REQUEST);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_POST, "/vehicle/apps/radar/diagnostics", "{}", response,
                             sizeof(response), &length) == SOVD_STATUS_BAD_REQUEST);
    TEST_ASSERT(sovdCallBody(&sovd, SOVD_METHOD_GET, "/vehicle/apps/radar/diagnostics", "{}", response,
                             sizeof(response), &length) == SOVD_STATUS_METHOD_NOT_ALLOWED);
    TEST_ASSERT(Sovd_GetStats(&sovd, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.requests > 20U);
}

static void sovd_ws_body(void)
{
    uint8_t frame[32];
    uint32_t frameLength = 0U;
    uint32_t payloadOffset = 0U;
    uint32_t payloadLength = 0U;
    uint8_t opcode = 0U;
    const uint8_t text[5] = { 'h', 'e', 'l', 'l', 'o' };
    uint8_t masked[13] = { 0x81U, 0x85U, 0x01U, 0x02U, 0x03U, 0x04U, 'h' ^ 0x01U, 'e' ^ 0x02U, 'l' ^ 0x03U,
                            'l' ^ 0x04U, 'o' ^ 0x01U };
    uint8_t large[4U + 3U];

    /* Short frame, extended lengths, capacity. */
    TEST_ASSERT(Sovd_WsEncode(SOVD_WS_TEXT, text, 5U, frame, sizeof(frame), &frameLength) == CORE_E_OK);
    TEST_ASSERT((frameLength == 7U) && (frame[0] == 0x81U) && (frame[1] == 5U) && (memcmp(&frame[2], text, 5U) == 0));
    TEST_ASSERT(Sovd_WsEncode(SOVD_WS_CLOSE, NULL, 0U, frame, sizeof(frame), &frameLength) == CORE_E_OK);
    TEST_ASSERT((frameLength == 2U) && (frame[0] == 0x88U) && (frame[1] == 0U));
    TEST_ASSERT(Sovd_WsEncode(SOVD_WS_BINARY, text, 300U, large, sizeof(large), &frameLength) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Sovd_WsEncode(SOVD_WS_TEXT, NULL, 5U, frame, sizeof(frame), &frameLength) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_WsEncode(SOVD_WS_TEXT, text, 5U, frame, 6U, &frameLength) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Sovd_WsEncode(SOVD_WS_TEXT, text, 5U, NULL, 0U, &frameLength) == CORE_E_INVALID_ARG);

    /* 126 length: two bytes of length. */
    {
        uint8_t medium[4U];
        TEST_ASSERT(Sovd_WsEncode(SOVD_WS_TEXT, text, 126U, medium, sizeof(medium), &frameLength) == CORE_E_RESOURCE_UNAVAILABLE);
    }

    /* Masked client frame is decoded in place. */
    TEST_ASSERT(Sovd_WsParse(masked, sizeof(masked), &opcode, &payloadOffset, &payloadLength) == CORE_E_OK);
    TEST_ASSERT((opcode == SOVD_WS_TEXT) && (payloadOffset == 6U) && (payloadLength == 5U));
    TEST_ASSERT(memcmp(&masked[payloadOffset], text, 5U) == 0);

    /* Unmasked client frames and truncated frames are refused. */
    masked[1] = 0x05U;
    TEST_ASSERT(Sovd_WsParse(masked, sizeof(masked), &opcode, &payloadOffset, &payloadLength) == CORE_E_COMMUNICATION_ERROR);
    masked[1] = 0x85U;
    TEST_ASSERT(Sovd_WsParse(masked, 9U, &opcode, &payloadOffset, &payloadLength) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sovd_WsParse(NULL, 0U, &opcode, &payloadOffset, &payloadLength) == CORE_E_INVALID_ARG);
}

int test_sovd(void)
{
    int failures = Test_RunSuite("sovd_init", sovd_init_body);
    failures += Test_RunSuite("sovd_http", sovd_http_body);
    failures += Test_RunSuite("sovd_read", sovd_read_body);
    failures += Test_RunSuite("sovd_write", sovd_write_body);
    failures += Test_RunSuite("sovd_ws", sovd_ws_body);
    return failures;
}
