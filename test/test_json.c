/**
 * @file test_json.c
 * @module Test
 * @brief Unit tests of the JSON helpers.
 * @srs SRS_Json_00001, SRS_Json_00002, SRS_Json_00003
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Json.h"
#include "harness.h"
#include "tests.h"

static void json_writer_body(void)
{
    Json_Writer writer;
    char buffer[128];
    char small[8];

    /* Object with every value type, keys add the commas. */
    Json_Init(&writer, buffer, sizeof(buffer));
    Json_Begin(&writer, 0U);
    Json_Key(&writer, "text");
    Json_String(&writer, "a\"b\\c\n\t\x01");
    Json_Key(&writer, "neg");
    Json_Int(&writer, -5);
    Json_Key(&writer, "pos");
    Json_Uint(&writer, 4000000000U);
    Json_Key(&writer, "real");
    Json_Double(&writer, 1.5);
    Json_Key(&writer, "flag");
    Json_Bool(&writer, 1U);
    Json_Key(&writer, "list");
    Json_Begin(&writer, 1U);
    Json_Uint(&writer, 1U);
    Json_Raw(&writer, ",");
    Json_String(&writer, "x");
    Json_End(&writer, 1U);
    Json_End(&writer, 0U);
    TEST_ASSERT(Json_Finish(&writer) == CORE_E_OK);
    TEST_ASSERT(strcmp(buffer,
                       "{\"text\":\"a\\\"b\\\\c\\u000a\\u0009\\u0001\",\"neg\":-5,\"pos\":4000000000,\"real\":1.5,"
                       "\"flag\":true,\"list\":[1,\"x\"]}")
                == 0);
    TEST_ASSERT(writer.length == (uint32_t)strlen(buffer));

    /* Measure mode and overflow. */
    Json_Init(&writer, NULL, 0U);
    Json_Begin(&writer, 0U);
    Json_Key(&writer, "k");
    Json_Uint(&writer, 7U);
    Json_End(&writer, 0U);
    TEST_ASSERT(Json_Finish(&writer) == CORE_E_OK);
    TEST_ASSERT(writer.length == 7U);
    Json_Init(&writer, small, sizeof(small));
    Json_String(&writer, "too long for the buffer");
    TEST_ASSERT(Json_Finish(&writer) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(small[0] == '"');
}

static void json_reader_body(void)
{
    const char * body = "{\"id\":\"a\\\"b\",\"n\":-3,\"u\":42,\"d\":1.5,\"t\":true,\"f\":false,\"z\":null,"
                        "\"o\":{\"a\":[1,2]},\"s\":  \"x y\" }";
    const char * start = NULL;
    uint32_t length = 0U;
    Json_Token token;

    TEST_ASSERT(Json_Find(body, "id", &start, &length) == CORE_E_OK);
    TEST_ASSERT((length == 6U) && (strncmp(start, "\"a\\\"b\"", 6U) == 0));
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_STRING) && (strcmp(token.value.text, "a\"b") == 0));

    TEST_ASSERT(Json_Find(body, "n", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Find("{\"u\":\"\\u0041\\u00e9\"}", "u", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT(strcmp(token.value.text, "A\xc3\xa9") == 0);
    TEST_ASSERT(Json_Find("{\"u\":\"\\u00\"}", "u", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Json_Find(body, "n", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_INT32) && (token.value.signedInt == -3));
    TEST_ASSERT(Json_Find(body, "u", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_UINT32) && (token.value.unsignedInt == 42U));
    TEST_ASSERT(Json_Find(body, "d", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_DOUBLE) && (token.value.real > 1.49));
    TEST_ASSERT(Json_Find(body, "t", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_BOOL) && (token.value.boolean == 1U));
    TEST_ASSERT(Json_Find(body, "f", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_BOOL) && (token.value.boolean == 0U));
    TEST_ASSERT(Json_Find(body, "z", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT(token.type == JSON_NULL);

    /* Nested object and a value followed by spaces. */
    TEST_ASSERT(Json_Find(body, "o", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_RAW) && (length == 11U) && (strncmp(start, "{\"a\":[1,2]}", 11U) == 0));
    TEST_ASSERT(Json_Find(body, "s", &start, &length) == CORE_E_OK);
    TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
    TEST_ASSERT((token.type == JSON_STRING) && (strcmp(token.value.text, "x y") == 0));

    /* The last occurrence wins, so a member inside the payload is not taken;
     * text that only looks like the key is skipped without hanging. */
    {
        static const char * const nested =
            "{\"id\":\"c1\",\"type\":\"download\",\"payload\":{\"signature\":\"inner\",\"sequence\":1},"
            "\"sequence\":5,\"signature\":\"good\"}";

        TEST_ASSERT(Json_Find(nested, "signature", &start, &length) == CORE_E_OK);
        TEST_ASSERT((length == 7U) && (strncmp(start, "\"inner\"", 7U) == 0));
        TEST_ASSERT(Json_FindLast(nested, "signature", &start, &length) == CORE_E_OK);
        TEST_ASSERT((length == 6U) && (strncmp(start, "\"good\"", 6U) == 0));
        TEST_ASSERT(Json_FindLast(nested, "sequence", &start, &length) == CORE_E_OK);
        TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
        TEST_ASSERT((token.type == JSON_UINT32) && (token.value.unsignedInt == 5U));
        TEST_ASSERT(Json_FindLast(nested, "type", &start, &length) == CORE_E_OK);
        TEST_ASSERT((length == 10U) && (strncmp(start, "\"download\"", 10U) == 0));
        TEST_ASSERT(Json_FindLast(nested, "missing", &start, &length) == CORE_E_NOT_FOUND);
        TEST_ASSERT(Json_Find("{\"t\":\"\\\"signature\\\" is a member\"}", "signature", &start, &length)
                    == CORE_E_NOT_FOUND);
        TEST_ASSERT(Json_Find("{\"a\":{\"b\":1}}", "b", &start, &length) == CORE_E_OK);
        TEST_ASSERT(Json_Value(start, length, &token) == CORE_E_OK);
        TEST_ASSERT(token.value.unsignedInt == 1U);
    }

    /* Errors: unknown key, bad literal, long string, NULL pointers. */
    TEST_ASSERT(Json_Find(body, "missing", &start, &length) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Json_Value("maybe", 5U, &token) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Json_Value("\"unterminated", 13U, &token) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Json_Find(NULL, "id", &start, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Json_Find(body, NULL, &start, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Json_Value(NULL, 1U, &token) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Json_Value("1", 1U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Json_Value("1", 1000U, &token) == CORE_E_OUT_OF_RANGE);
}

int test_json(void)
{
    int failures = Test_RunSuite("json_writer", json_writer_body);
    failures += Test_RunSuite("json_reader", json_reader_body);
    return failures;
}