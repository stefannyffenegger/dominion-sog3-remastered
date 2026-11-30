# Our dominion.exe: the launcher (main.c). No C library; its own entry point.
add_executable(dominion WIN32 main.c)
target_compile_options(dominion PRIVATE ${DOM_MODULE_FLAGS})
target_link_options(dominion PRIVATE -nostdlib -static-libgcc -mwindows -Wl,-e,_launcher_entry@0)
target_link_libraries(dominion PRIVATE rtlib32 kernel32 user32 gcc)
add_dependencies(dominion rtlib32_implib)
