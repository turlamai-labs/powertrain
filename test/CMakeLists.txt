add_executable(powertrain_test
    harness.c
    main.c
    config/Exec_Cfg.c
    test_core.c
    test_osal.c
    test_exec.c
    test_log.c
    test_ipc.c
    test_someip.c
    test_sm.c
    test_someipsd.c
    test_crypto.c
    test_secoc.c
    test_keym.c
    test_secboot.c
    test_idsm.c
    test_persistency.c
    test_ucm.c
    test_iam.c
    test_timesync.c
    test_sched.c
    test_execdet.c
    test_crc.c
    test_e2e.c
    test_phm.c
    test_dm.c
    test_net.c
    test_sovd.c
    test_json.c
    test_conn.c
    test_ota.c
    test_rdiag.c
    test_bridge.c
    config/Bridge_Cfg.c
    test_dds.c
    config/Dds_Cfg.c
    test_gw.c)

# The UDP transport of the link runs on POSIX hosts only.
if(UNIX)
    target_sources(powertrain_test PRIVATE ../ports/host/Bridge_Udp.c ../ports/host/Dds_Udp.c)
endif()

target_include_directories(powertrain_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/config ${CMAKE_CURRENT_SOURCE_DIR}/../ports/host)
target_link_libraries(powertrain_test PRIVATE powertrain_core)
# The host engine runs the published vectors when OpenSSL is installed.
if(OPENSSL_FOUND)
    target_sources(powertrain_test PRIVATE test_crypto_vectors.c)
    target_link_libraries(powertrain_test PRIVATE powertrain_crypto_openssl)
    target_compile_definitions(powertrain_test PRIVATE POWERTRAIN_HAVE_OPENSSL=1)
endif()

# The file backend stores the region in a temporary file.
if(UNIX)
    target_sources(powertrain_test PRIVATE test_persistency_file.c)
    target_link_libraries(powertrain_test PRIVATE powertrain_persistence_file)
    target_compile_definitions(powertrain_test PRIVATE POWERTRAIN_HAVE_PERSISTENCY_FILE=1)
endif()

add_test(NAME powertrain_unit_tests COMMAND powertrain_test)
