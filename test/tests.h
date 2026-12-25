/**
 * @file tests.h
 * @module Test
 * @brief Entry points of the test suites.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef TESTS_H
#define TESTS_H

int test_core(void);
int test_osal(void);
int test_exec(void);
int test_log(void);
int test_ipc(void);
int test_someip(void);
int test_sm(void);
int test_someipsd(void);
int test_crypto(void);
int test_secoc(void);

int test_keym(void);

int test_secboot(void);

int test_iam(void);
int test_persistency(void);
int test_ucm(void);
#ifdef POWERTRAIN_HAVE_PERSISTENCY_FILE
int test_persistency_file(void);
#endif
int test_idsm(void);
int test_timesync(void);
int test_sched(void);
int test_execdet(void);
int test_crc(void);
int test_e2e(void);
int test_phm(void);
int test_dm(void);
int test_net(void);
int test_sovd(void);
int test_json(void);
int test_conn(void);
int test_ota(void);
int test_rdiag(void);
int test_bridge(void);
int test_dds(void);
int test_gw(void);

#ifdef POWERTRAIN_HAVE_OPENSSL
int test_crypto_vectors(void);
#endif

#endif /* TESTS_H */
