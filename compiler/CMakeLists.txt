# purrc: the Purr transpiler. Asset imports and baking share the CPU engine.
# Everything but main.c is a library, which the language server shares.
file(GLOB PURRC_SOURCES CONFIGURE_DEPENDS src/*.c)
list(REMOVE_ITEM PURRC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/main.c")

# Compatibility must change for local compiler/runtime edits too, even when
# PURR_VERSION is unchanged. Normalize checkout line endings and use relative
# names so tools built on Windows/Linux/macOS identify the same source revision.
file(GLOB_RECURSE PURR_IDENTITY_SOURCES CONFIGURE_DEPENDS LIST_DIRECTORIES false RELATIVE "${PROJECT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/compiler/src/*.c" "${PROJECT_SOURCE_DIR}/compiler/src/*.h" "${PROJECT_SOURCE_DIR}/compiler/src/*.inc"
    "${PROJECT_SOURCE_DIR}/engine/src/*.c" "${PROJECT_SOURCE_DIR}/engine/src/*.h" "${PROJECT_SOURCE_DIR}/engine/include/*.h")
list(APPEND PURR_IDENTITY_SOURCES compiler/CMakeLists.txt engine/CMakeLists.txt cmake/PurrFlags.cmake)
list(APPEND PURR_IDENTITY_SOURCES compiler/src/graph_schema.json) # Which keys of a graph's nodes are wires
list(APPEND PURR_IDENTITY_SOURCES compiler/cli/build.c platform/include/purr/managed_run.h platform/include/purr/host.h
    platform/include/purr/recording.h) # ...which those two include: a match's recording as they write it
list(SORT PURR_IDENTITY_SOURCES)
set_source_files_properties(src/version.c PROPERTIES COMPILE_DEFINITIONS "PURR_VERSION=\"${PURR_VERSION}\"")

# The import cache (.purr/assets/imports) is keyed by the code that makes what it keeps, not the whole compiler, so
# that a compiler or engine edit elsewhere keeps a game's imports. A file whose code changes what an import or
# generated tangents come out as belongs in this list.
file(GLOB_RECURSE purr_asset_importers CONFIGURE_DEPENDS LIST_DIRECTORIES false RELATIVE "${PROJECT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/compiler/third_party/ufbx/*.c" "${PROJECT_SOURCE_DIR}/compiler/third_party/ufbx/*.h"
    "${PROJECT_SOURCE_DIR}/compiler/third_party/stb_image/*.h"
    "${PROJECT_SOURCE_DIR}/compiler/src/asset_cache.*" "${PROJECT_SOURCE_DIR}/compiler/src/asset_files.*"
    "${PROJECT_SOURCE_DIR}/compiler/src/asset_import_cache.*" "${PROJECT_SOURCE_DIR}/compiler/src/assets.h"
    "${PROJECT_SOURCE_DIR}/compiler/src/fbx_files.*"
    "${PROJECT_SOURCE_DIR}/compiler/src/image_files.*" "${PROJECT_SOURCE_DIR}/compiler/src/mesh_files.*"
    "${PROJECT_SOURCE_DIR}/compiler/src/model_metadata.*" "${PROJECT_SOURCE_DIR}/compiler/src/psd_files.*"
    "${PROJECT_SOURCE_DIR}/compiler/src/sha256.*"
    "${PROJECT_SOURCE_DIR}/engine/src/mesh_decode.c" "${PROJECT_SOURCE_DIR}/engine/src/skinned_data.c"
    "${PROJECT_SOURCE_DIR}/engine/src/skinned_decode.c"
    "${PROJECT_SOURCE_DIR}/engine/src/png_read.c"
    "${PROJECT_SOURCE_DIR}/engine/src/sha256.c" "${PROJECT_SOURCE_DIR}/engine/src/math.c"
    "${PROJECT_SOURCE_DIR}/engine/src/math64/*"
    "${PROJECT_SOURCE_DIR}/engine/include/purr/math*.h" "${PROJECT_SOURCE_DIR}/engine/include/purr/mesh_data.h"
    "${PROJECT_SOURCE_DIR}/engine/include/purr/skinned_data.h"
    "${PROJECT_SOURCE_DIR}/engine/include/purr/nan.h" "${PROJECT_SOURCE_DIR}/engine/include/purr/png.h"
    "${PROJECT_SOURCE_DIR}/engine/include/purr/sha256.h"
    "${PROJECT_SOURCE_DIR}/engine/include/purr/internal/*.h")
list(SORT purr_asset_importers)

# Both hashes are made as purrc is built (cmake/identity_hash.cmake), each into a header of its own that version.c
# and asset_cache.c include, from the lists above written here. They were made here, with every source a dependency
# of the configure: an edit of any compiler or engine source configured the whole tree again before it compiled
# (about 10 s, and up to 90 s on a loaded machine). The globs keep CONFIGURE_DEPENDS, so a file added or deleted
# still configures, and writes the list again.
set(PURR_IDENTITY_DIR "${CMAKE_CURRENT_BINARY_DIR}/identity")
set(PURR_RUNTIME_IDENTITY_H "${PURR_IDENTITY_DIR}/purr_runtime_identity.h") # ...which purrc_restat.cmake reads too
set(purr_asset_importers_h "${PURR_IDENTITY_DIR}/purr_asset_importers.h")
foreach(kind runtime importers)
    if(kind STREQUAL "runtime")
        set(listed ${PURR_IDENTITY_SOURCES})
    else()
        set(listed ${purr_asset_importers})
    endif()
    string(JOIN "\n" text ${listed})
    file(CONFIGURE OUTPUT "${PURR_IDENTITY_DIR}/${kind}.txt" CONTENT "${text}\n" @ONLY)
    list(TRANSFORM listed PREPEND "${PROJECT_SOURCE_DIR}/" OUTPUT_VARIABLE purr_${kind}_files)
endforeach()
add_custom_command(OUTPUT "${PURR_RUNTIME_IDENTITY_H}" "${purr_asset_importers_h}"
    COMMAND "${CMAKE_COMMAND}" "-DROOT=${PROJECT_SOURCE_DIR}"
        "-DRUNTIME_LIST=${PURR_IDENTITY_DIR}/runtime.txt" "-DRUNTIME_HEADER=${PURR_RUNTIME_IDENTITY_H}"
        "-DIMPORTERS_LIST=${PURR_IDENTITY_DIR}/importers.txt" "-DIMPORTERS_HEADER=${purr_asset_importers_h}"
        -P "${PROJECT_SOURCE_DIR}/cmake/identity_hash.cmake"
    DEPENDS ${purr_runtime_files} ${purr_importers_files} "${PURR_IDENTITY_DIR}/runtime.txt"
        "${PURR_IDENTITY_DIR}/importers.txt" "${PROJECT_SOURCE_DIR}/cmake/identity_hash.cmake"
    COMMENT "The simulation runtime's identity and the asset importers' hash"
    VERBATIM)

# Web and Android builds use a native purrc instead (cmake/HostPurrc.cmake),
# and the language server and purr run natively, so only native builds have them.
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    # Assets: purrc reads PNG/PSD itself and imports JPEG/TGA/BMP pixels, then writes
    # its pack with the engine's own builder (purr/png.h, purr/pack.h), so what
    # it packs is what the game reads; those files bring the engine's pages and
    # hashes. Retargeted clips use the runtime's sampler and prepared maps.
    # Linking that same library keeps bake and runtime math identical, including
    # in the native host tool used by cross builds; no platform is linked.
    # Meshes: purrc reads glTF and OBJ directly and imports FBX through ufbx,
    # and a file's colors become the screen's with the engine's own pow
    # (purr/math.h), which gives the same bits whichever machine builds.
    # FBX is a build-time dependency only. Its portable math implementation
    # keeps imported transforms/animations independent of the host's libm.
    add_library(purr_fbx STATIC third_party/ufbx/ufbx.c third_party/ufbx/ufbx_math.c)
    target_include_directories(purr_fbx SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ufbx")
    target_compile_definitions(purr_fbx PRIVATE UFBX_EXTERNAL_MATH UFBX_STANDARD_C UFBX_NO_STDIO
        UFBX_NO_FORMAT_OBJ UFBX_NO_SUBDIVISION UFBX_NO_TESSELLATION UFBX_NO_GEOMETRY_CACHE)
    target_link_libraries(purr_fbx PUBLIC purr_flags)
    target_compile_options(purr_fbx PRIVATE -w) # Vendored code, as the other third-party libraries.
    install(FILES third_party/ufbx/LICENSE third_party/ufbx/MATH-LICENSE
        DESTINATION licenses/ufbx COMPONENT purr)
    install(FILES third_party/stb_image/LICENSE DESTINATION licenses/stb_image COMPONENT purr)
    add_library(purrc_core STATIC ${PURRC_SOURCES} "${PURR_RUNTIME_IDENTITY_H}" "${purr_asset_importers_h}")
    target_include_directories(purrc_core PRIVATE "${PURR_IDENTITY_DIR}")
    # What the compiler looks for of its own faults as it writes a game's C. Every build of it but a released one does
    target_compile_definitions(purrc_core PRIVATE "$<$<NOT:$<CONFIG:Release>>:PURRC_CHECKS=1>")
    target_link_libraries(purrc_core PUBLIC purr purr_fbx)
    if(WIN32)
        target_link_libraries(purrc_core PRIVATE psapi) # PURRC_MEMORY working set
    else()
        # What's made ahead of the pack is made on every processor (build_threads.c)
        find_package(Threads REQUIRED)
        target_link_libraries(purrc_core PUBLIC Threads::Threads)
    endif()
    target_include_directories(purrc_core SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb_image")
    # Expected asset digests and emitted loaders share this exact private walker.
    set(PURRC_PACK_FINGERPRINT_C "${CMAKE_CURRENT_BINARY_DIR}/pack_fingerprint_source.c")
    add_custom_command(OUTPUT "${PURRC_PACK_FINGERPRINT_C}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/src/pack_fingerprint.inc"
            "-DOUTPUT=${PURRC_PACK_FINGERPRINT_C}" "-DNAME=purr_pack_fingerprint_source"
            -P "${PROJECT_SOURCE_DIR}/cmake/embed.cmake"
        DEPENDS src/pack_fingerprint.inc "${PROJECT_SOURCE_DIR}/cmake/embed.cmake" VERBATIM)
    target_sources(purrc_core PRIVATE "${PURRC_PACK_FINGERPRINT_C}")
    # The part of every game's LLDB views (purrc --visualizers) that's the same for all.
    set(PURRC_DEBUG_VIEWS_C "${CMAKE_CURRENT_BINARY_DIR}/debug_views_py.c")
    add_custom_command(OUTPUT "${PURRC_DEBUG_VIEWS_C}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/src/debug_views.py"
            "-DOUTPUT=${PURRC_DEBUG_VIEWS_C}" "-DNAME=purr_debug_views_py"
            -P "${PROJECT_SOURCE_DIR}/cmake/embed.cmake"
        DEPENDS src/debug_views.py "${PROJECT_SOURCE_DIR}/cmake/embed.cmake" VERBATIM)
    target_sources(purrc_core PRIVATE "${PURRC_DEBUG_VIEWS_C}")
    # What a .purrgraph holds, which purrc reads its nodes' ports from and purrls serves to graph editors
    set(PURRC_GRAPH_SCHEMA_C "${CMAKE_CURRENT_BINARY_DIR}/graph_schema_json.c")
    add_custom_command(OUTPUT "${PURRC_GRAPH_SCHEMA_C}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/src/graph_schema.json"
            "-DOUTPUT=${PURRC_GRAPH_SCHEMA_C}" "-DNAME=purr_graph_schema"
            -P "${PROJECT_SOURCE_DIR}/cmake/embed.cmake"
        DEPENDS src/graph_schema.json "${PROJECT_SOURCE_DIR}/cmake/embed.cmake" VERBATIM)
    target_sources(purrc_core PRIVATE "${PURRC_GRAPH_SCHEMA_C}")
    # `#if PURR_0_3_OR_NEWER` and packages' `purr 0.3` compare with it (version.h).
    target_link_libraries(purrc_core PUBLIC purr_flags)
    # purrc reads the device member lists from purr/devices.h so Purr and C agree.
    target_include_directories(purrc_core PUBLIC src "${PROJECT_SOURCE_DIR}/engine/include")

    # The compiler goes into code as deep as it's nested, a long `else if` chain's every branch one deeper, and clang,
    # which purr has in it, does too. Windows gives a program 1 MB of stack unless it asks for more, an eighth of what
    # the others do: as much as LLVM's own clang.exe has. Its threads get the same (build_threads.c's have theirs said).
    function(purr_deep_stack target)
        if(MINGW)
            target_link_options(${target} PRIVATE "LINKER:--stack,10000000")
        elseif(WIN32 AND NOT PURR_SANITIZE) # Those have theirs (cmake/Sanitizers.cmake)
            target_link_options(${target} PRIVATE "LINKER:/STACK:10000000")
        endif()
    endfunction()

    add_executable(purrc src/main.c lsp/packages.c)
    target_include_directories(purrc PRIVATE lsp)
    target_link_libraries(purrc PRIVATE purrc_core)
    purr_deep_stack(purrc)

    if(PURR_TOOLS_ONLY)
        return()
    endif()
    add_subdirectory(lsp)
    add_subdirectory(cli)
endif()

add_subdirectory(tests)
