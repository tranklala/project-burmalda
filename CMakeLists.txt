cmake_minimum_required(VERSION 3.20)
project(ashen_depths VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)

if(APPLE)
    set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
    set(CMAKE_INSTALL_RPATH "@loader_path/../${CMAKE_INSTALL_LIBDIR}")
elseif(UNIX)
    set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
    set(CMAKE_INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(MINGW)
    add_link_options(-static-libgcc -static-libstdc++)
endif()

option(GAMZA_BUILD_CLIENT "Build the graphical raylib client" ON)
option(GAMZA_BUILD_TESTS "Build unit tests" ON)

if(GAMZA_BUILD_CLIENT)
    set(GAMZA_RAYLIB_DIR "${CMAKE_SOURCE_DIR}/third_party/raylib-win64/raylib-5.5_win64_mingw-w64"
        CACHE PATH "raylib package directory")

    if(MINGW AND EXISTS "${GAMZA_RAYLIB_DIR}/lib/libraylib.a")
        add_library(raylib_vendor STATIC IMPORTED)
        set_target_properties(raylib_vendor PROPERTIES
            IMPORTED_LOCATION "${GAMZA_RAYLIB_DIR}/lib/libraylib.a"
            INTERFACE_INCLUDE_DIRECTORIES "${GAMZA_RAYLIB_DIR}/include")
        add_library(gamza_raylib INTERFACE)
        target_link_libraries(gamza_raylib INTERFACE
            raylib_vendor winmm gdi32 opengl32 shell32)
        message(STATUS "raylib: vendored build ${GAMZA_RAYLIB_DIR}")
    else()
        if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0)
            set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
        endif()
        find_package(raylib 5.0 QUIET)
        if(NOT TARGET raylib)
            include(FetchContent)
            set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
            set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
            set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
            FetchContent_Declare(raylib
                GIT_REPOSITORY https://github.com/raysan5/raylib.git
                GIT_TAG 5.5
                GIT_SHALLOW TRUE)
            FetchContent_MakeAvailable(raylib)
        endif()
        add_library(gamza_raylib INTERFACE)
        target_link_libraries(gamza_raylib INTERFACE raylib)
        message(STATUS "raylib: system/FetchContent target")
    endif()
endif()

include(CTest)
find_package(Threads REQUIRED)

function(gamza_copy_mingw_runtime target)
    if(NOT MINGW)
        return()
    endif()
    get_filename_component(mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(runtime "${mingw_bin}/libwinpthread-1.dll")
    if(EXISTS "${runtime}")
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${runtime}" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    endif()
endfunction()

add_subdirectory(src/core)
add_subdirectory(src/net)
add_subdirectory(src/server)
if(GAMZA_BUILD_CLIENT)
    add_subdirectory(src/client)
endif()

if(BUILD_TESTING AND GAMZA_BUILD_TESTS)
    add_subdirectory(tests)
endif()

install(TARGETS gamza_core
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(TARGETS gamza_server
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(GAMZA_BUILD_CLIENT)
    install(TARGETS gamza_game
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES packaging/ashen-depths.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()

install(FILES README.md LICENSE THIRD_PARTY.md
    DESTINATION ${CMAKE_INSTALL_DOCDIR})

if(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR "DEB")
    set(CPACK_PACKAGE_NAME "ashen-depths")
    set(CPACK_PACKAGE_VENDOR "Ashen Depths Team")
    set(CPACK_PACKAGE_CONTACT "Ashen Depths Team <artemsoroka.reverbed@gmail.com>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Two-player co-op dungeon roguelike")
    set(CPACK_PACKAGE_DESCRIPTION "Ashen Depths is a two-player co-op roguelike with a native TCP client/server and a procedural dungeon.")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_DEBIAN_PACKAGE_SECTION "games")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6, libstdc++6, libgcc-s1, libgl1, libx11-6, libxrandr2, libxinerama1, libxcursor1, libxi6")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
    include(CPack)
endif()
