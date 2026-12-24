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
    test_someipsd.c)

target_include_directories(powertrain_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/config)
target_link_libraries(powertrain_test PRIVATE powertrain_core)

add_test(NAME powertrain_unit_tests COMMAND powertrain_test)
