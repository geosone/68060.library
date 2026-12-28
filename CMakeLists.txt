# 68060.library and its companion 68040.library for AmigaOS 3.x, built with m68k-amigaos-gcc.
#
#   cmake -S . -B build && cmake --build build
#
# Cache variables:
#   M68K_BIN      directory with m68k-amigaos-gcc (default /opt/amiga/bin)
#   LIB68060_OUT  where the two libraries go (default <build directory>/out)
#
# The compiler is called directly (no C library, no start-up code: the libraries can also be started from a
# ROM); no CMake toolchain file is needed. Can be used with add_subdirectory(). Needs python3 for the step
# that turns Motorola's hex images (motorola-060sp/*.sa) into binaries.
cmake_minimum_required(VERSION 3.16)
project(68060.library NONE)

set(M68K_BIN "/opt/amiga/bin" CACHE PATH "Directory with the m68k-amigaos GCC")
set(LIB68060_OUT "${CMAKE_CURRENT_BINARY_DIR}/out" CACHE PATH "Directory for 68060.library and 68040.library")

find_program(LIB68060_CC m68k-amigaos-gcc HINTS "${M68K_BIN}")
find_program(LIB68060_PYTHON python3)
if(NOT LIB68060_CC OR NOT LIB68060_PYTHON)
    message(FATAL_ERROR "m68k-amigaos-gcc (set M68K_BIN) and python3 are needed")
endif()
set(S "${CMAKE_CURRENT_SOURCE_DIR}")
set(G "${CMAKE_CURRENT_BINARY_DIR}/gen")
set(LIB68060_ENV ${CMAKE_COMMAND} -E env "PATH=${M68K_BIN}:$ENV{PATH}")
set(LIB68060_FLAGS -m68060 -O1 -Wall -Wno-pointer-sign -fno-toplevel-reorder -nostartfiles -nostdlib)

# Motorola's kernel modules: hex image -> binary, taken in by src/sp060.S
foreach(module isp fpsp)
    add_custom_command(
        OUTPUT "${G}/${module}.bin"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${G}"
        COMMAND "${LIB68060_PYTHON}" -I "${S}/tools/sa2bin.py" "${S}/motorola-060sp/${module}.sa" "${G}/${module}.bin"
        DEPENDS "${S}/tools/sa2bin.py" "${S}/motorola-060sp/${module}.sa"
        COMMENT "Motorola M68060 Software Package: ${module}"
        VERBATIM)
endforeach()

add_custom_command(
    OUTPUT "${LIB68060_OUT}/68060.library"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LIB68060_OUT}"
    COMMAND ${LIB68060_ENV} "${LIB68060_CC}" ${LIB68060_FLAGS} "-Wa,-I${G}" -o "${LIB68060_OUT}/68060.library"
            "${S}/src/lib68060.c" "${S}/src/mmu060.c" "${S}/src/sp060.S" "${S}/src/switch060.S" "${S}/src/mmu060sup.S" "${S}/src/patch060.S" -lgcc
    DEPENDS "${S}/src/lib68060.c" "${S}/src/mmu060.c" "${S}/src/sp060.S" "${S}/src/switch060.S" "${S}/src/mmu060sup.S" "${S}/src/patch060.S" "${G}/isp.bin" "${G}/fpsp.bin"
    COMMENT "68060.library"
    VERBATIM)
add_custom_command(
    OUTPUT "${LIB68060_OUT}/68040.library"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LIB68060_OUT}"
    COMMAND ${LIB68060_ENV} "${LIB68060_CC}" ${LIB68060_FLAGS} -o "${LIB68060_OUT}/68040.library"
            "${S}/src/lib68040.c" -lgcc
    DEPENDS "${S}/src/lib68040.c"
    COMMENT "68040.library (companion)"
    VERBATIM)
add_custom_target(lib68060 ALL DEPENDS "${LIB68060_OUT}/68060.library" "${LIB68060_OUT}/68040.library")
