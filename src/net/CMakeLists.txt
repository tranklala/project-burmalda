add_library(gamza_net STATIC src/net.cpp)

target_include_directories(gamza_net PUBLIC include)
target_link_libraries(gamza_net PUBLIC Threads::Threads)

if(WIN32)
    target_compile_definitions(gamza_net PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(gamza_net PUBLIC ws2_32)
endif()
