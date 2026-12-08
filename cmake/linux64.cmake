# The native 64-bit Linux build (step 3c, docs/STEP3C_64BIT.md):
#   cmake -B build-linux64 -DCMAKE_TOOLCHAIN_FILE=cmake/linux64.cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER gcc)
set(CMAKE_C_FLAGS_INIT "-m64")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-m64")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-m64")
