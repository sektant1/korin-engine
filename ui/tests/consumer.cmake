cmake_minimum_required(VERSION 3.25)
set(prefix "${BUILD}/consumer/prefix")
execute_process(COMMAND "${CMAKE_COMMAND}" --install "${BUILD}" --prefix "${prefix}"
    --config "${CONFIG}" COMMAND_ERROR_IS_FATAL ANY)
foreach(mode source installed)
    set(dir "${BUILD}/consumer/${mode}")
    if(mode STREQUAL "source")
        set(option "-DVIMKORIN_SOURCE_DIR=${ROOT}")
    else()
        set(option "-Dvimkorin_DIR=${prefix}/${LIBDIR}/cmake/vimkorin"
            -DCMAKE_DISABLE_FIND_PACKAGE_Vulkan=ON -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -S "${ROOT}/examples/minimal" -B "${dir}"
        -G "${GENERATOR}" "-DCMAKE_CXX_COMPILER=${COMPILER}" ${option}
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${dir}" --config "${CONFIG}" -j 4
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${dir}" -C "${CONFIG}"
        --output-on-failure --no-tests=error COMMAND_ERROR_IS_FATAL ANY)
endforeach()
