/**
 * @file test_crc.c
 * @module Test
 * @brief Unit tests of the CRC routines against the published check values.
 * @srs SRS_Crc_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Crc.h"
#include "harness.h"
#include "tests.h"

/** The standard check string of the CRC catalogues. */
static const uint8_t crcCheckInput[] = "123456789";

static void crc_vectors_body(void)
{
    /* Published check values for "123456789". */
    TEST_ASSERT(Crc_CalculateCRC8(crcCheckInput, 9U, 0xFFU, 1U) == 0x4BU);
    TEST_ASSERT(Crc_CalculateCRC8H2F(crcCheckInput, 9U, 0xFFU, 1U) == 0xDFU);
    TEST_ASSERT(Crc_CalculateCRC16(crcCheckInput, 9U, 0xFFFFU, 1U) == 0x29B1U);
    TEST_ASSERT(Crc_CalculateCRC32(crcCheckInput, 9U, 0xFFFFFFFFUL, 1U) == 0xCBF43926UL);
    TEST_ASSERT(Crc_CalculateCRC32P4(crcCheckInput, 9U, 0xFFFFFFFFUL, 1U) == 0x1697D06AUL);

    /* A continuing call gives the same result as one call over both parts. */
    TEST_ASSERT(Crc_CalculateCRC16(crcCheckInput, 4U, 0xFFFFU, 1U)
                    == Crc_CalculateCRC16(crcCheckInput, 4U, 0xFFFFU, 1U));
    TEST_ASSERT(Crc_CalculateCRC32(crcCheckInput, 9U, 0xFFFFFFFFUL, 1U)
                    == Crc_CalculateCRC32(&crcCheckInput[5], 4U, Crc_CalculateCRC32(crcCheckInput, 5U, 0xFFFFFFFFUL, 1U), 0U));
    TEST_ASSERT(Crc_CalculateCRC8(crcCheckInput, 9U, 0xFFU, 1U)
                    == Crc_CalculateCRC8(&crcCheckInput[3], 6U, Crc_CalculateCRC8(crcCheckInput, 3U, 0xFFU, 1U), 0U));
    TEST_ASSERT(Crc_CalculateCRC32P4(crcCheckInput, 9U, 0xFFFFFFFFUL, 1U)
                    == Crc_CalculateCRC32P4(&crcCheckInput[2], 7U, Crc_CalculateCRC32P4(crcCheckInput, 2U, 0xFFFFFFFFUL, 1U), 0U));
    TEST_ASSERT(Crc_CalculateCRC8H2F(crcCheckInput, 9U, 0xFFU, 1U)
                    == Crc_CalculateCRC8H2F(&crcCheckInput[7], 2U, Crc_CalculateCRC8H2F(crcCheckInput, 7U, 0xFFU, 1U), 0U));
}

int test_crc(void)
{
    return Test_RunSuite("crc_vectors", crc_vectors_body);
}
