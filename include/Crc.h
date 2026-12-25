/**
 * @file Crc.h
 * @module Crc
 * @brief CRC routines shared by the protection modules (AUTOSAR CRC Supervision).
 * @description
 *   Every routine follows the AUTOSAR signature: the start value and the
 *   final XOR of the standard, and a flag that tells whether the call
 *   continues an earlier computation. The routines are reentrant and
 *   computed bitwise, so no table is stored. Persistency uses the IEEE
 *   802.3 polynomial; E2E uses the SAE J1850, the 0x2F, the CCITT-FALSE and
 *   the 0xF4ACFB13 polynomials.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef CRC_H
#define CRC_H

#include <stdint.h>

/**
 * @brief CRC-8 SAE J1850: polynomial 0x1D, start 0xFF, final XOR 0xFF.
 * @param[in] data Bytes to check. Must not be NULL for a positive length.
 * @param[in] length Number of bytes.
 * @param[in] startValue Start value; the previous result when continuing.
 * @param[in] isFirstCall TRUE starts a new computation.
 * @return The CRC.
 * @serviceId 0x130
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_Crc_00001
 */
uint8_t Crc_CalculateCRC8(const uint8_t * data, uint32_t length, uint8_t startValue, uint8_t isFirstCall);

/**
 * @brief CRC-8 0x2F (AUTOSAR H2F): polynomial 0x2F, start 0xFF, final XOR 0xFF.
 * @param[in] data Bytes to check. Must not be NULL for a positive length.
 * @param[in] length Number of bytes.
 * @param[in] startValue Start value; the previous result when continuing.
 * @param[in] isFirstCall TRUE starts a new computation.
 * @return The CRC.
 * @serviceId 0x131
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_Crc_00001
 */
uint8_t Crc_CalculateCRC8H2F(const uint8_t * data, uint32_t length, uint8_t startValue, uint8_t isFirstCall);

/**
 * @brief CRC-16 CCITT-FALSE: polynomial 0x1021, start 0xFFFF, final XOR 0x0000.
 * @param[in] data Bytes to check. Must not be NULL for a positive length.
 * @param[in] length Number of bytes.
 * @param[in] startValue Start value; the previous result when continuing.
 * @param[in] isFirstCall TRUE starts a new computation.
 * @return The CRC.
 * @serviceId 0x132
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_Crc_00001
 */
uint16_t Crc_CalculateCRC16(const uint8_t * data, uint32_t length, uint16_t startValue, uint8_t isFirstCall);

/**
 * @brief CRC-32 IEEE 802.3: polynomial 0xEDB88320 reflected, start 0xFFFFFFFF, final XOR 0xFFFFFFFF.
 * @param[in] data Bytes to check. Must not be NULL for a positive length.
 * @param[in] length Number of bytes.
 * @param[in] startValue Start value; the previous result when continuing.
 * @param[in] isFirstCall TRUE starts a new computation.
 * @return The CRC.
 * @serviceId 0x133
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_Crc_00001
 */
uint32_t Crc_CalculateCRC32(const uint8_t * data, uint32_t length, uint32_t startValue, uint8_t isFirstCall);

/**
 * @brief CRC-32 0xF4ACFB13 (AUTOSAR P4): reflected, start 0xFFFFFFFF, final XOR 0xFFFFFFFF.
 * @param[in] data Bytes to check. Must not be NULL for a positive length.
 * @param[in] length Number of bytes.
 * @param[in] startValue Start value; the previous result when continuing.
 * @param[in] isFirstCall TRUE starts a new computation.
 * @return The CRC.
 * @serviceId 0x134
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_Crc_00001
 */
uint32_t Crc_CalculateCRC32P4(const uint8_t * data, uint32_t length, uint32_t startValue, uint8_t isFirstCall);

#endif /* CRC_H */
