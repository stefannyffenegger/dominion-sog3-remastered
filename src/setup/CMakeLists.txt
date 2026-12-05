# dominion-setup: installs the game from the player's discs or images with our program
# (setup.c). Linux and Windows, on SDL3; needs no other library.
add_executable(dominion-setup setup.c disc.c cab.c inflate.c cdaudio.c)
target_compile_options(dominion-setup PRIVATE -Wall -Wextra -O2)
if(WIN32)
    find_package(SDL3 REQUIRED CONFIG)
    target_link_libraries(dominion-setup PRIVATE SDL3::SDL3 ole32 uuid shell32)
    target_link_options(dominion-setup PRIVATE -mwindows)
else()
    target_link_libraries(dominion-setup PRIVATE PkgConfig::SDL3)
endif()
