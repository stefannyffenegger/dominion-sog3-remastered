cmake_minimum_required(VERSION 3.20)
project(dominion_remastered C)

# 64-bit: the native build only (step 3c, docs/STEP3C_64BIT.md)
if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT WIN32)
    set(DOM_64 ON)
elseif(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The modules are 32-bit. Configure with -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32.cmake "
                        "(Windows DLLs that replace the game's own), cmake/linux32.cmake (the native build) "
                        "or cmake/linux64.cmake (the native 64-bit build, step 3c)")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(WIN32)
    # The game folder ships a 1998 msvcrt.dll that Windows loads before the system one,
    # so our modules avoid the C runtime entirely and link only against Win32 DLLs.
    set(DOM_MODULE_FLAGS -Wall -Wextra -O2 -ffreestanding -fno-builtin -fno-stack-protector
                         -fno-asynchronous-unwind-tables)
    set(DOM_MODULE_LINK -nostdlib -static-libgcc -Wl,--enable-stdcall-fixup -Wl,-e,_DllMain@12)
else()
    # The native build: the same code generation as the Windows build's compiler (x87 floating
    # point, Pentium Pro, doubles aligned to 8 in structures), on the C library. 64-bit keeps
    # x87 floating point, for the same results as the 32-bit builds and the original.
    if(DOM_64)
        set(DOM_ARCH_FLAGS -march=x86-64 -mfpmath=387)
        set(DOM_ALIGN_FLAGS)  # (doubles are aligned to 8 anyway)
        set(DOM_LD_EMULATION elf_x86_64)
    else()
        set(DOM_ARCH_FLAGS -march=pentiumpro -mfpmath=387)
        set(DOM_ALIGN_FLAGS -malign-double)  # (the modules only: not the C library's ABI)
        set(DOM_LD_EMULATION elf_i386)
    endif()
    set(DOM_MODULE_FLAGS -Wall -Wextra -O2 -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables
                         ${DOM_ARCH_FLAGS} ${DOM_ALIGN_FLAGS} -mms-bitfields -fno-pie
                         -fno-delete-null-pointer-checks -Wno-nonnull -D_FILE_OFFSET_BITS=64)
    if(DOM_64)
        list(APPEND DOM_MODULE_FLAGS -Wno-attributes)  # (__stdcall and __cdecl mean nothing on x86-64)
    endif()
    if(DOM_COVERAGE)
        list(APPEND DOM_MODULE_FLAGS --coverage -fprofile-update=atomic)
    endif()
    # the platform layer talks to SDL and the C library: their ABI, not the modules' layout rules
    set(DOM_PLATFORM_FLAGS -Wall -Wextra -O2 -fno-stack-protector ${DOM_ARCH_FLAGS} -fno-pie
                           -D_FILE_OFFSET_BITS=64 -D_GNU_SOURCE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(DOM_IMPORT_DEFS ${PROJECT_SOURCE_DIR}/src/engine/rtlib32.def ${PROJECT_SOURCE_DIR}/src/iso/imports_rtlib32.def
                        ${PROJECT_SOURCE_DIR}/src/iso/imports_netplay.def ${PROJECT_SOURCE_DIR}/src/iso/imports_bmpfont.def
                        ${PROJECT_SOURCE_DIR}/src/iso/imports_waveplay.def)

    # A module of the native build: its sources and its name table (tools/mkmodule.py) linked
    # into one object, in which only the table and the exports other modules call stay global.
    # The program (src/launcher) links them all.
    function(dom_native_module id def)
        cmake_parse_arguments(M "" "" "SOURCES;DEPS;IMPORT_TABLES" ${ARGN})
        set(gen ${CMAKE_CURRENT_BINARY_DIR}/${id}_module)
        set(depargs)
        foreach(d ${M_DEPS})
            list(APPEND depargs --dep ${d})
        endforeach()
        set(impargs)
        foreach(d ${DOM_IMPORT_DEFS})
            list(APPEND impargs --imports ${d})
        endforeach()
        foreach(d ${M_IMPORT_TABLES})
            list(APPEND impargs --provide-imports ${d})
        endforeach()
        add_custom_command(OUTPUT ${gen}.c ${gen}.keep
            COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/mkmodule.py ${id} ${def} ${gen} ${depargs} ${impargs}
            DEPENDS ${PROJECT_SOURCE_DIR}/tools/mkmodule.py ${def} ${DOM_IMPORT_DEFS} ${M_IMPORT_TABLES})
        # (with the modules' own memcpy and the rest, as on Windows: their exact behaviour, also
        # on overlapping memory, not the C library's)
        add_library(${id}_objs OBJECT ${M_SOURCES} ${gen}.c ${PROJECT_SOURCE_DIR}/src/common/minicrt.c)
        set_source_files_properties(${PROJECT_SOURCE_DIR}/src/common/minicrt.c TARGET_DIRECTORY ${id}_objs
                                    PROPERTIES COMPILE_OPTIONS "-ffreestanding;-fno-tree-loop-distribute-patterns")
        target_compile_options(${id}_objs PRIVATE ${DOM_MODULE_FLAGS})
        target_link_libraries(${id}_objs PRIVATE platform rtlib32)
        set(out ${CMAKE_CURRENT_BINARY_DIR}/${id}.module.o)
        add_custom_command(OUTPUT ${out}
            COMMAND ${CMAKE_LINKER} -m ${DOM_LD_EMULATION} -r -o ${out}.all "$<TARGET_OBJECTS:${id}_objs>"
            COMMAND ${CMAKE_OBJCOPY} --keep-global-symbols=${gen}.keep ${out}.all ${out}
            DEPENDS ${id}_objs "$<TARGET_OBJECTS:${id}_objs>" ${gen}.keep
            COMMAND_EXPAND_LISTS VERBATIM)
        add_custom_target(${id}_module DEPENDS ${out})
        set_property(GLOBAL APPEND PROPERTY DOM_NATIVE_MODULES ${out})
        set_property(GLOBAL APPEND PROPERTY DOM_NATIVE_MODULE_TARGETS ${id}_module)
    endfunction()
endif()

# A trace of the platform layer's calls and of the window messages (tools/plattrace.py), for
# comparing the Windows and the native build: -DDOM_PLAT_TRACE=ON, then $DOMINION_PLAT_TRACE=<file>
option(DOM_PLAT_TRACE "trace the platform layer (tools/plattrace.py)" OFF)
# Windows with SDL3 instead of the Windows API for the window, display and sound (platform.dll)
option(DOM_WINDOWS_SDL "Windows build on SDL3 (needs mingw32-SDL3)" OFF)
# Which of our code runs (the native build with gcc's coverage; tools/coverage_report.py)
option(DOM_COVERAGE "native build with gcov coverage" OFF)
if(DOM_PLAT_TRACE)
    set(DOM_TRACE_C ${CMAKE_BINARY_DIR}/plat_trace.c)
    set(DOM_TRACE_RSP ${CMAKE_BINARY_DIR}/plat_trace.rsp)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    execute_process(COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/plattrace.py
                            ${PROJECT_SOURCE_DIR}/src/platform/platform.h ${DOM_TRACE_C} ${DOM_TRACE_RSP}
                    COMMAND_ERROR_IS_FATAL ANY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/platform/platform.h
                                                                   ${PROJECT_SOURCE_DIR}/tools/plattrace.py)
    list(APPEND DOM_MODULE_LINK "@${DOM_TRACE_RSP}")
endif()

add_subdirectory(src/common)
add_subdirectory(src/platform)
add_subdirectory(src/engine)
add_subdirectory(src/bmpfont)
add_subdirectory(src/smacker)
add_subdirectory(src/waveplay)
add_subdirectory(src/netplay)
add_subdirectory(src/rtlib)
add_subdirectory(src/iso)
add_subdirectory(src/launcher)
# the installer (src/setup): on Windows it needs mingw's SDL3 (mingw32-SDL3)
if(WIN32)
    find_package(SDL3 CONFIG QUIET)
endif()
if(NOT WIN32 OR SDL3_FOUND)
    add_subdirectory(src/setup)
endif()
