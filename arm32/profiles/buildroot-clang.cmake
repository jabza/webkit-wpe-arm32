# clang on top of Buildroot's SDK: its C library, the C++ library of its GCC and its packages.
#     cmake -DCMAKE_TOOLCHAIN_FILE=.../arm32/profiles/buildroot-clang.cmake -DBUILDROOT_SDK=/path/to/output ...
# The SDK's own toolchain file is read at the end, so its options and folders stay.
if (NOT BUILDROOT_SDK)
    message(FATAL_ERROR "Set BUILDROOT_SDK to the folder with Buildroot's host/ and target/")
endif ()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES BUILDROOT_SDK)
# clang 20 is the first that reads the C++ library of GCC 16.
find_program(BUILDROOT_CLANG NAMES clang-22 clang-21 clang-20 clang NO_CMAKE_FIND_ROOT_PATH REQUIRED)
string(REGEX REPLACE "clang([^/]*)$" "clang++\\1" cxx "${BUILDROOT_CLANG}")
set(CMAKE_C_COMPILER "${BUILDROOT_CLANG}")
set(CMAKE_CXX_COMPILER "${cxx}")
# An SDK built with a ready-made toolchain keeps its GCC in host/opt/ext-toolchain.
set(gcc "${BUILDROOT_SDK}/host")
if (EXISTS "${gcc}/opt/ext-toolchain")
    string(APPEND gcc "/opt/ext-toolchain")
endif ()
foreach (language C CXX ASM)
    set(CMAKE_${language}_COMPILER_TARGET arm-buildroot-linux-gnueabihf)
    set(CMAKE_${language}_COMPILER_EXTERNAL_TOOLCHAIN "${gcc}")
endforeach ()
foreach (tool AR RANLIB STRIP OBJCOPY NM)
    string(TOLOWER ${tool} name)
    set(CMAKE_${tool} "${BUILDROOT_SDK}/host/bin/arm-linux-${name}" CACHE FILEPATH "")
endforeach ()
# Equal functions once, and short relocations: less to read and to keep in memory.
# glibc reads these relocations since 2.36. With a profile (browsing.cmake) the busy code stays together.
foreach (kind EXE SHARED MODULE)
    set(CMAKE_${kind}_LINKER_FLAGS "-fuse-ld=lld -Wl,--icf=safe -Wl,-z,pack-relative-relocs -Wl,-z,keep-text-section-prefix" CACHE STRING "")
endforeach ()
include("${BUILDROOT_SDK}/host/share/buildroot/toolchainfile.cmake")
