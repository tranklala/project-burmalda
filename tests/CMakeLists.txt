add_executable(gamza_tests
    test_main.cpp
    test_core.cpp
    test_protocol.cpp
    test_sim.cpp)

target_include_directories(gamza_tests PRIVATE
    "${CMAKE_SOURCE_DIR}/third_party")

target_link_libraries(gamza_tests PRIVATE
    gamza_core
    gamza_net
    gamza_server_lib)

add_test(NAME gamza_unit_tests COMMAND gamza_tests)
set_tests_properties(gamza_unit_tests PROPERTIES
    WORKING_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")

gamza_copy_mingw_runtime(gamza_tests)
