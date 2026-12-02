# The platform layer (platform.h); for now its Windows implementation, linked into every module.
add_library(platform STATIC win32/plat_thread.c win32/plat_file.c)
target_compile_options(platform PRIVATE ${DOM_MODULE_FLAGS})
target_include_directories(platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(platform PUBLIC kernel32 winmm advapi32)
