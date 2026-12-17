add_library(gamza_core SHARED
    src/core.cpp
    src/protocol.cpp)

target_include_directories(gamza_core PUBLIC include)
target_compile_definitions(gamza_core PRIVATE GAMZA_CORE_BUILD)
set_target_properties(gamza_core PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

if(WIN32)
    target_compile_definitions(gamza_core PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
