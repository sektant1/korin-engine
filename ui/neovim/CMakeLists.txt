# korin::ui_neovim: embedded `nvim --embed` (msgpack-RPC) behind the TextBackend interface.
# Nothing outside this module includes msgpack.
include(FetchContent)
FetchContent_Declare(korin_ui_msgpack
    GIT_REPOSITORY https://github.com/msgpack/msgpack-c.git
    GIT_TAG 919908742b4fdbc575e77fe1a8657e70c9573c44
    SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(korin_ui_msgpack)
set(KORIN_UI_MSGPACK_INCLUDE "${korin_ui_msgpack_SOURCE_DIR}/include" CACHE INTERNAL "")

korin_ui_module(neovim EXCEPTIONS SOURCES src/rpc.cpp src/grid.cpp src/config.cpp src/session.cpp)
target_include_directories(korin_ui_neovim SYSTEM PRIVATE "${korin_ui_msgpack_SOURCE_DIR}/include")
target_compile_definitions(korin_ui_neovim PRIVATE MSGPACK_NO_BOOST)
target_link_libraries(korin_ui_neovim PUBLIC korin::ui)
