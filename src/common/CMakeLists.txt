# Our own code that every module uses: Windows' string and rectangle helpers (strfmt.h).
# minicrt.c is compiled into each module instead, since the compiler itself calls it.
add_library(common STATIC strfmt.c)
target_compile_options(common PRIVATE ${DOM_MODULE_FLAGS})
target_include_directories(common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(WIN32)
    target_link_libraries(common PUBLIC gcc) # 64-bit division for %I64
endif()
