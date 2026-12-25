/**
 * @file KeyM.h
 * @module KeyM
 * @brief Key management: ownership, life cycle, update and trust anchors.
 * @description
 *   The key material stays in the Crypto service. KeyM records the owner
 *   and the state of every slot, derives keys from a master key, unwraps
 *   a new key delivered by Ucm into a staging area and swaps it in on
 *   commit, answers permission questions for Iam and pins the trust
 *   anchors used to check certificates.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef KEYM_H
#define KEYM_H

#include "Core_Error.h"
#include "KeyM_Types.h"

/**
 * @brief Initializes one instance.
 * @description Every slot starts empty and no anchor is installed.
 * @param[out] keym Instance. Must not be NULL.
 * @param[in] crypto Service holding the key material, initialized by the caller. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0x70
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00001
 */
Core_ErrorType KeyM_Init(KeyM_Type * keym, Crypto_Type * crypto);

/**
 * @brief Imports a key into an empty slot at provisioning.
 * @description The key becomes READY with its owner and usage. The slot
 *              must be EMPTY; a key is never replaced in place, use the
 *              stage and commit pair for an update.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] keyId Slot number, 0 to KEYM_SLOT_MAX - 1.
 * @param[in] owner Owning process id or KEYM_OWNER_ANY.
 * @param[in] key Key material. Must not be NULL.
 * @param[in] length Bytes, 1 to KEYM_KEY_LENGTH_MAX.
 * @param[in] usage Usage bits allowed for the key (CRYPTO_KEY_USAGE_*).
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE for the slot,
 *         CORE_E_STATE_VIOLATION when the slot is not empty, the Crypto
 *         result otherwise.
 * @serviceId 0x71
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00002
 */
Core_ErrorType KeyM_KeyProvision(KeyM_Type * keym, uint32_t keyId, uint16_t owner, const uint8_t * key,
                                 uint32_t length, uint8_t usage);

/**
 * @brief Derives a 16-byte key from a master key into an empty slot.
 * @description The derived key is the first 16 bytes of HMAC-SHA-256(master
 *              key, info). The master key needs the DERIVE and MAC generate
 *              usage; the derived key never gets the EXPORT usage.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] masterKeyId Slot holding the master key.
 * @param[in] keyId Empty slot receiving the derived key.
 * @param[in] owner Owning process id or KEYM_OWNER_ANY.
 * @param[in] info Context bytes, for example a service or device name. Must not be NULL.
 * @param[in] infoLength Bytes of info.
 * @param[in] usage Usage bits allowed for the derived key; EXPORT is cleared.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE, CORE_E_NOT_FOUND
 *         when the master key is missing, CORE_E_NOT_ALLOWED when the master
 *         key may not derive, CORE_E_STATE_VIOLATION when the target is not
 *         empty.
 * @serviceId 0x72
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00003
 */
Core_ErrorType KeyM_KeyDerive(KeyM_Type * keym, uint32_t masterKeyId, uint32_t keyId, uint16_t owner,
                              const uint8_t * info, uint32_t infoLength, uint8_t usage);

/**
 * @brief Unwraps a new key delivered by Ucm into the staging area of a slot.
 * @description The wrapped key is the GCM ciphertext followed by the 16-byte
 *              tag; it is decrypted with the key encryption key. The slot
 *              becomes STAGED; the key in use does not change until the commit.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] keyId Slot receiving the staged key. Must be EMPTY or READY.
 * @param[in] kekId Slot holding the key encryption key (DECRYPT usage).
 * @param[in] iv Initial vector used for wrapping. Must not be NULL.
 * @param[in] ivLength Bytes of the IV, 1 to 16.
 * @param[in] wrapped Ciphertext and tag. Must not be NULL.
 * @param[in] length Bytes of wrapped; 16 bytes of tag included.
 * @param[in] usage Usage bits allowed for the staged key.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE, CORE_E_STATE_VIOLATION
 *         when the slot is STAGED or the tag does not match, the Crypto
 *         result otherwise.
 * @serviceId 0x73
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00004
 */
Core_ErrorType KeyM_KeyStage(KeyM_Type * keym, uint32_t keyId, uint32_t kekId, const uint8_t * iv,
                             uint32_t ivLength, const uint8_t * wrapped, uint32_t length, uint8_t usage);

/**
 * @brief Swaps the staged key into the slot.
 * @description The old key is erased first, so its generation moves on and a
 *              failed import never leaves the old key in place with the new
 *              one pending. The staged copy is cleared.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] keyId Slot in the STAGED state.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE, CORE_E_STATE_VIOLATION
 *         when nothing is staged, the Crypto result otherwise.
 * @serviceId 0x74
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00005
 */
Core_ErrorType KeyM_KeyCommit(KeyM_Type * keym, uint32_t keyId);

/**
 * @brief Drops the staged key of a slot.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] keyId Slot in the STAGED state.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE, CORE_E_STATE_VIOLATION
 *         when nothing is staged.
 * @serviceId 0x75
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00005
 */
Core_ErrorType KeyM_KeyAbort(KeyM_Type * keym, uint32_t keyId);

/**
 * @brief Tells whether a process may use a key for a purpose.
 * @description Iam calls this before a service touches a key. The slot must
 *              be READY, the owner must match (KEYM_OWNER_ANY matches every
 *              process) and the usage must be a subset of the slot usage.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] keyId Slot number.
 * @param[in] owner Process asking.
 * @param[in] usage Usage bits wanted.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE, CORE_E_NOT_FOUND
 *         when the slot is empty or staged, CORE_E_NOT_ALLOWED when the
 *         owner or the usage does not match.
 * @serviceId 0x76
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00006
 */
Core_ErrorType KeyM_KeyCheckPermission(KeyM_Type * keym, uint32_t keyId, uint16_t owner, uint8_t usage);

/**
 * @brief Removes a key after checking the owner.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] keyId Slot number.
 * @param[in] owner Process asking; must own the key.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE, CORE_E_NOT_FOUND,
 *         CORE_E_NOT_ALLOWED, the Crypto result otherwise.
 * @serviceId 0x77
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00007
 */
Core_ErrorType KeyM_KeyRemove(KeyM_Type * keym, uint32_t keyId, uint16_t owner);

/**
 * @brief Installs a certificate as a trust anchor by its fingerprint.
 * @description The anchor is the SHA-256 of the whole certificate; a later
 *              KeyM_TrustAnchorVerify accepts exactly that certificate.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] anchorId Anchor number, 0 to KEYM_ANCHOR_MAX - 1.
 * @param[in] certificate DER bytes. Must not be NULL.
 * @param[in] length Bytes, 1 or more.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE, the Crypto
 *         result otherwise.
 * @serviceId 0x78
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00008
 */
Core_ErrorType KeyM_TrustAnchorInstall(KeyM_Type * keym, uint32_t anchorId, const uint8_t * certificate,
                                        uint32_t length);

/**
 * @brief Checks a certificate against the installed trust anchors.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] certificate DER bytes. Must not be NULL.
 * @param[in] length Bytes.
 * @param[out] anchorId Receives the matching anchor. May be NULL.
 * @return CORE_E_OK when the fingerprint equals an anchor, CORE_E_INVALID_ARG,
 *         CORE_E_STATE_VIOLATION otherwise.
 * @serviceId 0x79
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00009
 */
Core_ErrorType KeyM_TrustAnchorVerify(KeyM_Type * keym, const uint8_t * certificate, uint32_t length,
                                      uint32_t * anchorId);

/**
 * @brief Returns the life cycle state of a slot.
 * @param[in] keym Instance. Must not be NULL.
 * @param[in] keyId Slot number.
 * @param[out] state Receives KeyM_SlotStateType. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0x7a
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_KeyM_00001
 */
Core_ErrorType KeyM_GetKeyState(KeyM_Type * keym, uint32_t keyId, uint8_t * state);

#endif /* KEYM_H */
