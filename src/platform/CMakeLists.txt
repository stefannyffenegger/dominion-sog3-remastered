# The platform layer (platform.h): linked into every module (Windows) or the program (native).
if(WIN32)
    add_library(platform STATIC peimage.c win32/plat_thread.c win32/plat_file.c win32/plat_window.c win32/plat_display.c win32/plat_sound.c win32/plat_net.c win32/plat_system.c)
    target_compile_options(platform PRIVATE ${DOM_MODULE_FLAGS})
    target_include_directories(platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(platform PUBLIC common kernel32 user32 gdi32 ddraw dsound winmm advapi32 ws2_32)

    # tests/platform/imagecheck.c: our image mapper against Windows' loader (not installed)
    add_executable(imagecheck ${PROJECT_SOURCE_DIR}/tests/platform/imagecheck.c ${PROJECT_SOURCE_DIR}/src/common/minicrt.c)
    target_compile_options(imagecheck PRIVATE ${DOM_MODULE_FLAGS})
    target_link_options(imagecheck PRIVATE -nostdlib -static-libgcc -Wl,-e,_check_entry@0)
    target_link_libraries(imagecheck PRIVATE platform kernel32 user32 shell32 gcc)

    # tests/platform/windowcheck.c: the window, messages and clipboard (not installed)
    add_executable(windowcheck ${PROJECT_SOURCE_DIR}/tests/platform/windowcheck.c ${PROJECT_SOURCE_DIR}/src/common/minicrt.c)
    target_compile_options(windowcheck PRIVATE ${DOM_MODULE_FLAGS})
    target_link_options(windowcheck PRIVATE -nostdlib -static-libgcc -Wl,-e,_check_entry@0)
    target_link_libraries(windowcheck PRIVATE platform kernel32 user32 gcc)

    # tests/platform/inicheck.c: our .ini functions (ini.c, for the POSIX layer) against Windows' (not installed)
    add_executable(inicheck ${PROJECT_SOURCE_DIR}/tests/platform/inicheck.c ${PROJECT_SOURCE_DIR}/src/platform/ini.c ${PROJECT_SOURCE_DIR}/src/common/minicrt.c)
    set_source_files_properties(${PROJECT_SOURCE_DIR}/src/platform/ini.c TARGET_DIRECTORY inicheck PROPERTIES
        COMPILE_DEFINITIONS "plat_ini_int=our_ini_int;plat_ini_string=our_ini_string;plat_ini_write=our_ini_write")
    target_compile_options(inicheck PRIVATE ${DOM_MODULE_FLAGS})
    target_link_options(inicheck PRIVATE -nostdlib -static-libgcc -Wl,-e,_check_entry@0)
    target_link_libraries(inicheck PRIVATE platform kernel32 user32 gcc)

    # tests/platform/strcheck.c: our string and rectangle helpers and the text comparison against user32 (not installed)
    add_executable(strcheck ${PROJECT_SOURCE_DIR}/tests/platform/strcheck.c ${PROJECT_SOURCE_DIR}/src/platform/textsort.c ${PROJECT_SOURCE_DIR}/src/common/minicrt.c)
    set_source_files_properties(${PROJECT_SOURCE_DIR}/src/platform/textsort.c TARGET_DIRECTORY strcheck PROPERTIES
        COMPILE_DEFINITIONS "plat_text_compare=our_text_compare;plat_char_lower=our_char_lower")
    target_compile_options(strcheck PRIVATE ${DOM_MODULE_FLAGS})
    target_link_options(strcheck PRIVATE -nostdlib -static-libgcc -Wl,-e,_check_entry@0)
    target_link_libraries(strcheck PRIVATE platform kernel32 user32 gcc)
else()
    # SDL3 and POSIX (stage 3). The functions not written yet are stubs, generated
    # (tools/platstubs.py) until the layer is complete.
    set(PLATFORM_NATIVE_SOURCES peimage.c ini.c textsort.c posix/plat_thread.c posix/plat_file.c posix/plat_registry.c
                                posix/plat_system.c)
    set(stubs ${CMAKE_CURRENT_BINARY_DIR}/plat_stubs.c)
    list(TRANSFORM PLATFORM_NATIVE_SOURCES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/ OUTPUT_VARIABLE native_paths)
    add_custom_command(OUTPUT ${stubs}
        COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/platstubs.py ${CMAKE_CURRENT_SOURCE_DIR}/platform.h ${stubs} ${native_paths}
        DEPENDS ${PROJECT_SOURCE_DIR}/tools/platstubs.py ${CMAKE_CURRENT_SOURCE_DIR}/platform.h ${native_paths})
    add_library(platform STATIC ${PLATFORM_NATIVE_SOURCES} ${stubs})
    target_compile_options(platform PRIVATE ${DOM_PLATFORM_FLAGS})
    set_source_files_properties(${stubs} PROPERTIES COMPILE_OPTIONS -Wno-unused-parameter)
    target_include_directories(platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(platform PUBLIC common PkgConfig::SDL3 pthread m dl)
endif()
