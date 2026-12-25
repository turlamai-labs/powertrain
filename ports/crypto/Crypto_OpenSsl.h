/**
 * @file Crypto_OpenSsl.h
 * @module Crypto_OpenSsl
 * @brief Host engine of the cryptographic service bound to OpenSSL.
 * @description
 *   Reference engine for development and tests on a host with OpenSSL
 *   3. It provides every algorithm of the engine interface. OpenSSL
 *   allocates its own contexts; the project port binds the chip security
 *   module instead and allocates nothing.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: heap use by OpenSSL.
 */
#ifndef CRYPTO_OPENSSL_H
#define CRYPTO_OPENSSL_H

#include "Crypto_Types.h"

/**
 * @brief Returns the OpenSSL engine.
 * @return Pointer to a static engine table.
 */
const Crypto_EngineType * Crypto_OpenSslEngine(void);

#endif /* CRYPTO_OPENSSL_H */
