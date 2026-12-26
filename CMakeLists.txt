cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(IFC_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_ifc.c
        ${CMAKE_CURRENT_SOURCE_DIR}/ifc_decode.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/ifc_stubs.c
)

# web-ifc, with the manifold library that it cuts openings with, and the runtime
# the module brings with it: it throws C++ exceptions, and the solvers export
# nothing for them. With WebAssembly exceptions and these archives, they stay
# inside the module.
#
# That C++ library must not mix with the solver's: -Bsymbolic keeps the module's
# data to itself, and the archives and include/__config_site name the library
# std::_BV instead of std::__2, so that no function of the solver's answers for
# one of them.
SET(IFC_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libwebifc.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libc++-legacyexcept.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libc++abi-legacyexcept.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libunwind-legacyexcept.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libruntime.a
)

SET(IFC_INC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/include/webifc
)

set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/ifc_decode.cpp
        PROPERTIES COMPILE_FLAGS "-std=c++20 -O2 -fwasm-exceptions -msimd128 -DNDEBUG")
# without this, the compiler sees fmodf() written in terms of fmod() and turns
# it into a call to fmodf(): to itself, until the stack runs out
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/ifc_stubs.c PROPERTIES COMPILE_FLAGS "-fno-builtin")

add_filter(webifc
        "${IFC_SRC}"
        "${IFC_LIBS}"
        []
        ""
        "${IFC_INC}"
        "-fwasm-exceptions -s SUPPORT_LONGJMP=wasm -Wl,-Bsymbolic"
        "1")
