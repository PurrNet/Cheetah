# New .c files under src/ are picked up automatically on the next build.
file(GLOB_RECURSE PURR_ENGINE_SOURCES CONFIGURE_DEPENDS src/*.c)

add_library(purr STATIC ${PURR_ENGINE_SOURCES})
target_include_directories(purr PUBLIC include)
target_link_libraries(purr PUBLIC purr_flags)

# The engine as a shared library's own copy, as `purr run`'s game libraries have one (tests of the host and a
# library together). Windows' and Apple's code is position-independent anyway; elsewhere it's built again so.
if(WIN32 OR APPLE OR CMAKE_POSITION_INDEPENDENT_CODE)
    add_library(purr_pic ALIAS purr)
else()
    add_library(purr_pic_objects STATIC EXCLUDE_FROM_ALL ${PURR_ENGINE_SOURCES})
    target_include_directories(purr_pic_objects PUBLIC include)
    target_link_libraries(purr_pic_objects PUBLIC purr_flags)
    set_target_properties(purr_pic_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
    add_library(purr_pic ALIAS purr_pic_objects)
endif()

# In the package, the engine is sources: purr compiles them with each game.
install(DIRECTORY include/purr DESTINATION include COMPONENT purr)
# Sources include private headers relative to their own folders.
install(DIRECTORY src/ DESTINATION src/engine COMPONENT purr
    FILES_MATCHING PATTERN "*.c" PATTERN "*.h")
# The double math in src/math64 is musl's, under its license (src/math64/README.md).
install(FILES src/math64/COPYRIGHT.h DESTINATION licenses/musl COMPONENT purr)
