# vimkorin::lua: Lua 5.4 + sol2, built from source so hosts need nothing installed.
# Lua is compiled into this library; sol2 is header-only and private. Nothing outside
# this module includes Lua or sol2 headers.
enable_language(C)
include(FetchContent)
FetchContent_Declare(vimkorin_lua_src
    URL      https://www.lua.org/ftp/lua-5.4.7.tar.gz
    URL_HASH SHA256=9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(vimkorin_sol2
    URL      https://github.com/ThePhD/sol2/archive/refs/tags/v3.5.0.tar.gz
    URL_HASH SHA256=86c0f6d2836b184a250fc2907091c076bf53c9603dd291eaebade36cc342e13c
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR  do-not-configure)  # headers only: don't run sol2's CMake
FetchContent_MakeAvailable(vimkorin_lua_src vimkorin_sol2)

set(lua_dir "${vimkorin_lua_src_SOURCE_DIR}/src")
set(lua_c)
foreach(f lapi lauxlib lbaselib lcode lcorolib lctype ldblib ldebug ldo ldump lfunc lgc
          linit liolib llex lmathlib lmem loadlib lobject lopcodes loslib lparser lstate
          lstring lstrlib ltable ltablib ltm lundump lutf8lib lvm lzio)
    list(APPEND lua_c "${lua_dir}/${f}.c")
endforeach()
# Third-party C: no project warnings.
set_source_files_properties(${lua_c} PROPERTIES LANGUAGE C COMPILE_OPTIONS "-w")

vimkorin_module(lua SOURCES src/runtime.cpp ${lua_c})
target_compile_definitions(vimkorin_lua PRIVATE LUA_USE_POSIX)
target_include_directories(vimkorin_lua SYSTEM PRIVATE "${lua_dir}" "${vimkorin_sol2_SOURCE_DIR}/include")
target_link_libraries(vimkorin_lua PUBLIC vimkorin::core PRIVATE m)
