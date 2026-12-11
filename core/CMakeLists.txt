# Layers 1-3: platform independence, core systems, concurrency. docs/00-overview.md
add_library(korin_core STATIC
    src/build_config.cpp)
add_library(korin::core ALIAS korin_core)

target_include_directories(korin_core
    PUBLIC include
    PRIVATE src)
target_link_libraries(korin_core PUBLIC korin_build_settings)
korin_target_warnings(korin_core)
