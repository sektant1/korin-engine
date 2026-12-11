# Layers 4-8: runtime services, RHI, renderer, simulation, gameplay foundation. docs/00-overview.md
add_library(korin_engine STATIC
    src/version.cpp)
add_library(korin::engine ALIAS korin_engine)

target_include_directories(korin_engine
    PUBLIC include
    PRIVATE src)
target_link_libraries(korin_engine PUBLIC korin_core)
target_compile_definitions(korin_engine PRIVATE KR_VERSION_STRING="${PROJECT_VERSION}")
korin_target_warnings(korin_engine)
