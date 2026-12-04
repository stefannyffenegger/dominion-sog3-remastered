# The native 32-bit Linux build (step 3b stage 3): one program, every module linked in, the
# platform layer on SDL3 and POSIX. Needs SDL3-devel.i686, glibc-devel.i686 and libatomic.i686.
# Usage: cmake -B build-linux -DCMAKE_TOOLCHAIN_FILE=cmake/linux32.cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR i686)
set(CMAKE_C_COMPILER gcc)
set(CMAKE_C_FLAGS_INIT "-m32")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-m32")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-m32")
set(CMAKE_LIBRARY_ARCHITECTURE "")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(ENV{PKG_CONFIG_LIBDIR} "/usr/lib/pkgconfig:/usr/share/pkgconfig")
