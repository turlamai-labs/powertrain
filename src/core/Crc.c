/**
 * @file Crc.c
 * @module Crc
 * @brief CRC routines shared by the protection modules (AUTOSAR CRC Supervision).
 * @description
 *   Each routine runs the bitwise algorithm of its standard. The AUTOSAR
 *   convention is kept: a first call starts with the start value of the
 *   standard and the result carries its final XOR; a continuing call hands
 *   the previous result back as the start value, so the XOR is undone
 *   before the reg is loaded. The two 32-bit polynomials are
 *   reflected and run with the reversed polynomial.
 * @srs SRS_Crc_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include "Crc.h"

/** Polynomial of CRC-8 SAE J1850. */
#define CRC8_J1850_POLY 0x1DU

/** Polynomial of CRC-8 H2F. */
#define CRC8_H2F_POLY 0x2FU

/** Polynomial of CRC-16 CCITT-FALSE. */
#define CRC16_CCITT_POLY 0x1021U

/** Reflected polynomial of CRC-32 IEEE 802.3. */
#define CRC32_IEEE_POLY_REFLECTED 0xEDB88320UL

/** Reversed form of the CRC-32 0xF4ACFB13 polynomial. */
#define CRC32_P4_POLY_REFLECTED 0xC8DF352FUL

/** Final XOR of the 32-bit routines. */
#define CRC32_FINAL_XOR 0xFFFFFFFFUL

/**
 * @brief Runs one byte through an 8-bit CRC reg.
 * @param reg Current reg.
 * @param value Byte to feed.
 * @param polynomial Polynomial of the CRC.
 * @return The new reg.
 */
static uint8_t Crc_step8(uint8_t reg, uint8_t value, uint8_t polynomial)
{
    uint8_t result = (uint8_t)(reg ^ value);
    uint8_t bit;

    for (bit = 0U; bit < 8U; bit++)
    {
        if ((result & 0x80U) != 0U)
        {
            result = (uint8_t)((result << 1) ^ polynomial);
        }
        else
        {
            result = (uint8_t)(result << 1);
        }
    }

    return result;
}

/**
 * @brief Runs one byte through a 16-bit CRC reg.
 * @param reg Current reg.
 * @param value Byte to feed.
 * @return The new reg.
 */
static uint16_t Crc_step16(uint16_t reg, uint8_t value)
{
    uint16_t result = (uint16_t)(reg ^ ((uint16_t)value << 8));
    uint8_t bit;

    for (bit = 0U; bit < 8U; bit++)
    {
        if ((result & 0x8000U) != 0U)
        {
            result = (uint16_t)(((uint32_t)result << 1) ^ CRC16_CCITT_POLY);
        }
        else
        {
            result = (uint16_t)(result << 1);
        }
    }

    return result;
}

/**
 * @brief Runs one byte through a reflected 32-bit CRC reg.
 * @param reg Current reg.
 * @param value Byte to feed.
 * @param polynomial Reflected polynomial of the CRC.
 * @return The new reg.
 */
static uint32_t Crc_step32(uint32_t reg, uint8_t value, uint32_t polynomial)
{
    uint32_t result = reg ^ (uint32_t)value;
    uint8_t bit;

    for (bit = 0U; bit < 8U; bit++)
    {
        if ((result & 1U) != 0U)
        {
            result = (result >> 1) ^ polynomial;
        }
        else
        {
            result = result >> 1;
        }
    }

    return result;
}

/**
 * @brief Computes an 8-bit CRC over a buffer.
 * @param data Bytes to check. Must not be NULL for a positive length.
 * @param length Number of bytes.
 * @param startValue Start value of the standard.
 * @param polynomial Polynomial of the CRC.
 * @return The reg after the last byte, before the final XOR.
 */
static uint8_t Crc_run8(const uint8_t * data, uint32_t length, uint8_t startValue, uint8_t polynomial)
{
    uint8_t reg = startValue;
    uint32_t index;

    for (index = 0U; index < length; index++)
    {
        reg = Crc_step8(reg, data[index], polynomial);
    }

    return reg;
}

/**
 * @brief Computes a reflected 32-bit CRC over a buffer.
 * @param data Bytes to check. Must not be NULL for a positive length.
 * @param length Number of bytes.
 * @param startValue Register value to start from.
 * @param polynomial Reflected polynomial of the CRC.
 * @return The reg after the last byte, before the final XOR.
 */
static uint32_t Crc_run32(const uint8_t * data, uint32_t length, uint32_t startValue, uint32_t polynomial)
{
    uint32_t reg = startValue;
    uint32_t index;

    for (index = 0U; index < length; index++)
    {
        reg = Crc_step32(reg, data[index], polynomial);
    }

    return reg;
}

uint8_t Crc_CalculateCRC8(const uint8_t * data, uint32_t length, uint8_t startValue, uint8_t isFirstCall)
{
    const uint8_t start = (isFirstCall != 0U) ? startValue : (uint8_t)(startValue ^ 0xFFU);

    return (uint8_t)(Crc_run8(data, length, start, CRC8_J1850_POLY) ^ 0xFFU);
}

uint8_t Crc_CalculateCRC8H2F(const uint8_t * data, uint32_t length, uint8_t startValue, uint8_t isFirstCall)
{
    const uint8_t start = (isFirstCall != 0U) ? startValue : (uint8_t)(startValue ^ 0xFFU);

    return (uint8_t)(Crc_run8(data, length, start, CRC8_H2F_POLY) ^ 0xFFU);
}

uint16_t Crc_CalculateCRC16(const uint8_t * data, uint32_t length, uint16_t startValue, uint8_t isFirstCall)
{
    uint16_t reg = startValue;
    uint32_t index;

    (void)isFirstCall;

    for (index = 0U; index < length; index++)
    {
        reg = Crc_step16(reg, data[index]);
    }

    return reg;
}

uint32_t Crc_CalculateCRC32(const uint8_t * data, uint32_t length, uint32_t startValue, uint8_t isFirstCall)
{
    const uint32_t start = (isFirstCall != 0U) ? startValue : (startValue ^ CRC32_FINAL_XOR);

    return Crc_run32(data, length, start, CRC32_IEEE_POLY_REFLECTED) ^ CRC32_FINAL_XOR;
}

uint32_t Crc_CalculateCRC32P4(const uint8_t * data, uint32_t length, uint32_t startValue, uint8_t isFirstCall)
{
    const uint32_t start = (isFirstCall != 0U) ? startValue : (startValue ^ CRC32_FINAL_XOR);

    return Crc_run32(data, length, start, CRC32_P4_POLY_REFLECTED) ^ CRC32_FINAL_XOR;
}
