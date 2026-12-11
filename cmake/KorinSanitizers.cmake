# Sanitizer builds. GEA1 §2.4, docs/01-coding-rules.md "Tooling".
#
#   none : no instrumentation
#   asan : AddressSanitizer + UndefinedBehaviorSanitizer (heap/stack overflow, use-after-free, leaks, UB)
#   tsan : ThreadSanitizer (data races; used from Phase 11)
#
# ASan and TSan both replace the allocator and shadow memory differently, so they cannot share a build.
# Flags are global on purpose: every object file (vendor/ included) must be instrumented, or reports
# are missed and false positives appear at the boundary. Warnings, by contrast, stay per target.

set(KORIN_SANITIZER "none" CACHE STRING "Sanitizer build: none | asan | tsan")
set_property(CACHE KORIN_SANITIZER PROPERTY STRINGS none asan tsan)

if(KORIN_SANITIZER STREQUAL "none")
    return()
endif()

if(KORIN_SANITIZER STREQUAL "asan")
    if(MSVC)
        add_compile_options(/fsanitize=address)
    else()
        # vptr checks need RTTI, which is off (docs/01-coding-rules.md).
        set(_korin_san_flags -fsanitize=address,undefined -fno-sanitize=vptr -fno-sanitize-recover=all)
        add_compile_options(${_korin_san_flags} -fno-omit-frame-pointer)
        add_link_options(${_korin_san_flags})
    endif()
elseif(KORIN_SANITIZER STREQUAL "tsan")
    if(MSVC)
        message(FATAL_ERROR "ThreadSanitizer is not available with MSVC.")
    endif()
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
else()
    message(FATAL_ERROR "KORIN_SANITIZER='${KORIN_SANITIZER}' must be one of: none, asan, tsan")
endif()

message(STATUS "Korin: sanitizer = ${KORIN_SANITIZER}")
