add_library(gamza_server_lib STATIC
    src/sim.cpp
    src/server.cpp)

target_include_directories(gamza_server_lib PUBLIC include)
target_link_libraries(gamza_server_lib
    PUBLIC gamza_core gamza_net
    PRIVATE Threads::Threads)

if(WIN32)
    target_compile_definitions(gamza_server_lib PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

add_executable(gamza_server src/main.cpp)
target_link_libraries(gamza_server PRIVATE gamza_server_lib gamza_net gamza_core)
gamza_copy_mingw_runtime(gamza_server)
