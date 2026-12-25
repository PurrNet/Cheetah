# The simulation runtime's identity and the asset importers' hash, made at build time from the sources
# compiler/CMakeLists.txt lists (a path from ROOT a line, sorted): each source's SHA-256 with its line endings made
# '\n', under its path, after a first line of the kind's own, and the SHA-256 of that text. Each is written into a
# header of its own as a C string, and a header is written only when what it holds changed, so only what includes it
# compiles again. Made here, not as the tree is configured, so an edit of a source configures nothing.
#
# cmake -DROOT=<repository> -DRUNTIME_LIST=<file> -DRUNTIME_HEADER=<header>
#       -DIMPORTERS_LIST=<file> -DIMPORTERS_HEADER=<header> -P identity_hash.cmake

function(purr_identity_hash list first out)
    file(STRINGS "${list}" sources)
    set(text "${first}\n")
    foreach(source IN LISTS sources)
        file(READ "${ROOT}/${source}" content)
        string(REPLACE "\r\n" "\n" content "${content}")
        string(SHA256 digest "${content}")
        string(APPEND text "${source}:${digest}\n")
    endforeach()
    string(SHA256 hash "${text}")
    set(${out} "${hash}" PARENT_SCOPE)
endfunction()

function(purr_identity_write header name hash)
    set(text "// Written by cmake/identity_hash.cmake as purrc is built. Do not edit.\n#define ${name} \"${hash}\"\n")
    if(EXISTS "${header}")
        file(READ "${header}" was)
        if(was STREQUAL text)
            return()
        endif()
    endif()
    file(WRITE "${header}" "${text}")
endfunction()

purr_identity_hash("${RUNTIME_LIST}" "Purr compiler/runtime sources 1" runtime)
purr_identity_write("${RUNTIME_HEADER}" PURR_SIMULATION_RUNTIME "${runtime}")
purr_identity_hash("${IMPORTERS_LIST}" "Purr asset cache importers 1" importers)
purr_identity_write("${IMPORTERS_HEADER}" PURR_ASSET_CACHE_IMPORTERS "${importers}")
