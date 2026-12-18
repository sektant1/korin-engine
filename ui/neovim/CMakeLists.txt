include(FetchContent)
FetchContent_Declare(vimkorin_msgpack
    GIT_REPOSITORY https://github.com/msgpack/msgpack-c.git
    GIT_TAG 919908742b4fdbc575e77fe1a8657e70c9573c44
    SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(vimkorin_msgpack)
set(VIMKORIN_MSGPACK_INCLUDE "${vimkorin_msgpack_SOURCE_DIR}/include" CACHE INTERNAL "")

vimkorin_module(neovim SOURCES src/rpc.cpp src/grid.cpp src/config.cpp src/session.cpp)
target_include_directories(vimkorin_neovim SYSTEM PRIVATE "${vimkorin_msgpack_SOURCE_DIR}/include")
target_compile_definitions(vimkorin_neovim PRIVATE MSGPACK_NO_BOOST)
target_link_libraries(vimkorin_neovim PUBLIC vimkorin::core)
