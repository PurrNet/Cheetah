# Godot's side of purr/embed.h: the GDExtension the addon (godot/addons/purr) loads, in plain C on Godot's own C
# interface (godot/gdextension_interface.h, Godot's, MIT). It links the shared loader of the embed
# (platform/src/embed_load.c), the view-packet reader/diff/command codec (platform/src/embed_view.c) and what is shown of
# a packet (platform/src/embed_shown.c, embed_index.c, embed_step.c), and only the engine helpers it calls from purr_pic; the embed it
# drives is the one purr builds for each project, loaded on desktop/Android and linked statically on iOS.
if(PURR_IOS)
    add_library(purr_godot STATIC
        purr_godot.c
        "${PROJECT_SOURCE_DIR}/platform/src/embed_load.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_index.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_shown.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_step.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_view.c")
    set(purr_godot_prefix "lib")
    set(purr_godot_name "purr_godot.ios.arm64")
else()
    add_library(purr_godot SHARED
        purr_godot.c
        "${PROJECT_SOURCE_DIR}/platform/src/embed_load.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_index.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_shown.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_step.c"
        "${PROJECT_SOURCE_DIR}/platform/src/embed_view.c")
    set(purr_godot_prefix "")
    if(PURR_ANDROID)
        set(purr_godot_prefix "lib") # Android has an app's lib*.so alone, so Godot's export refuses another name
        set(_purr_abi "${PURR_ANDROID_ABI}")
        if(NOT _purr_abi AND DEFINED ANDROID_ABI)
            set(_purr_abi "${ANDROID_ABI}")
        endif()
        if(_purr_abi STREQUAL "arm64-v8a")
            set(purr_godot_name "purr_godot.android.arm64")
        elseif(_purr_abi STREQUAL "x86_64")
            set(purr_godot_name "purr_godot.android.x86_64")
        else()
            message(FATAL_ERROR "godot/extension: unsupported Android ABI '${_purr_abi}' (expected arm64-v8a or x86_64)")
        endif()
    elseif(WIN32)
        set(purr_godot_name "purr_godot.windows.x86_64")
    elseif(APPLE)
        set(purr_godot_name "purr_godot.macos")
    else()
        set(purr_godot_name "purr_godot.linux.x86_64")
    endif()
endif()
target_include_directories(purr_godot SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(purr_godot PRIVATE "${PROJECT_SOURCE_DIR}/platform/include" "${PROJECT_SOURCE_DIR}/engine/include")
target_link_libraries(purr_godot PRIVATE purr_flags purr_pic)
# The editor's fetch of the addon's own purr (platform/editor/get_purr.h): where Godot has an editor purr runs on
if(TARGET purr_get)
    target_compile_definitions(purr_godot PRIVATE PURR_GODOT_GETS=1)
    target_link_libraries(purr_godot PRIVATE purr_get)
endif()
if(WIN32) # What the addon starts there (program.h)
    target_sources(purr_godot PRIVATE program.c)
    target_include_directories(purr_godot PRIVATE "${PROJECT_SOURCE_DIR}/platform/src")
endif()
# As the platform library has it: what a packet of the shown entities keeps is held against what copying it gives
if(PURR_SANITIZE OR PURR_SANITIZE_THREAD)
    set_source_files_properties("${PROJECT_SOURCE_DIR}/platform/src/embed_shown.c" PROPERTIES COMPILE_DEFINITIONS PURR_PACKET_CHECKS=1)
endif()
if(UNIX AND NOT APPLE AND NOT PURR_IOS)
    target_link_options(purr_godot PRIVATE "-Wl,--exclude-libs,ALL")
endif()
set_target_properties(purr_godot PROPERTIES PREFIX "${purr_godot_prefix}" OUTPUT_NAME "${purr_godot_name}" C_VISIBILITY_PRESET hidden)

if(NOT PURR_ANDROID AND NOT PURR_IOS)
    # The addon as a Godot project has it: godot/addons/purr with the extension built beside its files, in the build
    # tree (<build>/godot/addons/purr), which the Godot projects here (godot/Demo, the tests) are given a copy of
    set(purr_godot_addon "${CMAKE_BINARY_DIR}/godot/addons/purr")
    add_custom_target(purr_godot_addon ALL
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${PROJECT_SOURCE_DIR}/godot/addons/purr" "${purr_godot_addon}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${purr_godot_addon}/bin"
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:purr_godot>" "${purr_godot_addon}/bin/"
        DEPENDS purr_godot
        COMMENT "The Godot addon with its extension, in ${purr_godot_addon}"
        VERBATIM)

    # The demo (godot/Demo) given the addon, to open in Godot: its addons/ is the build's copy, not in git
    add_custom_target(purr_godot_demo
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${purr_godot_addon}" "${PROJECT_SOURCE_DIR}/godot/Demo/addons/purr"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${purr_godot_addon}" "${PROJECT_SOURCE_DIR}/godot/Demo2D/addons/purr"
        DEPENDS purr_godot_addon
        COMMENT "The Godot addon, in godot/Demo/addons/purr and godot/Demo2D/addons/purr"
        VERBATIM)
endif()
