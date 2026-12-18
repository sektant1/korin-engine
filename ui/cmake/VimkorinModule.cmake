# vimkorin_module(<name> SOURCES ...): defines target vimkorin_<name>, alias
# vimkorin::<name>, public include dir <dir>/include, and registers it for install.
function(vimkorin_module name)
    cmake_parse_arguments(arg "" "" "SOURCES" ${ARGN})
    add_library(vimkorin_${name} STATIC ${arg_SOURCES})
    add_library(vimkorin::${name} ALIAS vimkorin_${name})
    set_target_properties(vimkorin_${name} PROPERTIES EXPORT_NAME ${name})
    target_compile_features(vimkorin_${name} PUBLIC cxx_std_20)
    target_include_directories(vimkorin_${name} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(vimkorin_${name} PRIVATE $<BUILD_INTERFACE:vimkorin_warnings>)
    set(VIMKORIN_EXPORT_TARGETS ${VIMKORIN_EXPORT_TARGETS} vimkorin_${name} CACHE INTERNAL "")
    set(VIMKORIN_INCLUDE_DIRS ${VIMKORIN_INCLUDE_DIRS} ${CMAKE_CURRENT_SOURCE_DIR}/include
        CACHE INTERNAL "")
endfunction()
