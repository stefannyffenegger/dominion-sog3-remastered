# The platform layer (platform.h); for now its Windows implementation, linked into every module.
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

# tests/platform/strcheck.c: our string and rectangle helpers and the text comparison against user32 (not installed)
add_executable(strcheck ${PROJECT_SOURCE_DIR}/tests/platform/strcheck.c ${PROJECT_SOURCE_DIR}/src/common/minicrt.c)
target_compile_options(strcheck PRIVATE ${DOM_MODULE_FLAGS})
target_link_options(strcheck PRIVATE -nostdlib -static-libgcc -Wl,-e,_check_entry@0)
target_link_libraries(strcheck PRIVATE platform kernel32 user32 gcc)
