# Offline asset cooker. Third-party importers (assimp/cgltf, stb_image) live here only. docs/08-resource-assets.md
korin_add_executable(cooker
    SOURCES src/main.cpp
    LINKS korin_core)
