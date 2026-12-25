/**
 * @file main.c
 * @module Test
 * @brief Entry of the host unit tests.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdio.h>

#include "harness.h"
#include "tests.h"


int main(void)
{
    (void)test_core();
    (void)test_osal();
    (void)test_exec();
    (void)test_log();
    (void)test_ipc();
    (void)test_someip();
    (void)test_sm();
    (void)test_someipsd();
    (void)test_crypto();
    (void)test_secoc();
    (void)test_keym();
    (void)test_secboot();
    (void)test_iam();
    (void)test_persistency();
    (void)test_ucm();
#ifdef POWERTRAIN_HAVE_PERSISTENCY_FILE
    (void)test_persistency_file();
#endif
    (void)test_idsm();
    (void)test_timesync();
    (void)test_sched();
    (void)test_execdet();
    (void)test_crc();
    (void)test_e2e();
    (void)test_phm();
    (void)test_dm();
    (void)test_net();
    (void)test_sovd();
    (void)test_json();
    (void)test_conn();
    (void)test_ota();
    (void)test_rdiag();
    (void)test_bridge();
    (void)test_dds();
    (void)test_gw();
#ifdef POWERTRAIN_HAVE_OPENSSL
    (void)test_crypto_vectors();
#endif

    printf("%d failures\n", Test_GetFailures());

    return (Test_GetFailures() == 0) ? 0 : 1;
}
