add_executable(gamza_game
    main.cpp
    app.cpp
    session.cpp
    renderer.cpp)

target_link_libraries(gamza_game PRIVATE
    gamza_server_lib
    gamza_net
    gamza_core
    gamza_raylib)

if(WIN32)
    target_compile_definitions(gamza_game PRIVATE NOMINMAX)
endif()

gamza_copy_mingw_runtime(gamza_game)
