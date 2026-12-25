cmake_minimum_required(VERSION 3.25)

# The functions of purr/embed.h that purr keeps in the library it builds for
# Unity (build.c's embed_exports) are the ones the header declares: a name the
# header lost fails the library's link, and one it gained is one Unity can't
# find. The same for a page's program (a Unity WebGL player's, purr web's): what
# the pages call of it, all through Purr.host (platform/web/purr.js), is what
# build.c's program exports, each of which calls the header's, and each export
# has a caller.
#   cmake -DSOURCE=<the repository> -P embed_exports_test.cmake

file(READ "${SOURCE}/platform/include/purr/embed.h" header)
file(READ "${SOURCE}/compiler/cli/build.c" build)
file(GLOB web_sources "${SOURCE}/web/packages/cheetah/src/*.ts")

set(problems "")

# What the header declares, in its order: a declaration starts its line
string(REGEX MATCHALL "\n[A-Za-z_][A-Za-z0-9_ ]*[ *]purr_embed_[a-z_]+\\(" lines "${header}")
set(declared "")
foreach(line IN LISTS lines)
    string(REGEX REPLACE "^.*(purr_embed_[a-z_]+)\\($" "\\1" name "${line}")
    list(APPEND declared "${name}")
endforeach()
list(LENGTH declared count)
if(count LESS 20)
    message(FATAL_ERROR "purr/embed.h: only ${count} functions read of it (${declared}): this test no longer reads the header")
endif()

# The library's: all of them, but the one the generated host calls itself
string(REGEX MATCH "embed_exports\\[\\] = [{][^}]*[}]" list_text "${build}")
string(REGEX MATCHALL "\"purr_embed_[a-z_]+\"" quoted "${list_text}")
set(kept "")
foreach(name IN LISTS quoted)
    string(REPLACE "\"" "" name "${name}")
    list(APPEND kept "${name}")
endforeach()
set(expected ${declared})
list(REMOVE_ITEM expected purr_embed_made_by)
if(NOT "${kept}" STREQUAL "${expected}")
    foreach(name IN LISTS kept)
        if(NOT name IN_LIST expected)
            string(APPEND problems "build.c's embed_exports keeps ${name}, which purr/embed.h doesn't declare\n")
        endif()
    endforeach()
    foreach(name IN LISTS expected)
        if(NOT name IN_LIST kept)
            string(APPEND problems "purr/embed.h declares ${name}, which build.c's embed_exports doesn't keep\n")
        endif()
    endforeach()
    if(problems STREQUAL "")
        string(APPEND problems "build.c's embed_exports isn't in purr/embed.h's order:\n  ${kept}\n  ${expected}\n")
    endif()
endif()

# What the C build.c writes calls of the embed
string(REGEX MATCHALL "purr_embed_[a-z_]+\\(" calls "${build}")
list(REMOVE_DUPLICATES calls)
foreach(call IN LISTS calls)
    string(REPLACE "(" "" name "${call}")
    if(NOT name IN_LIST declared)
        string(APPEND problems "build.c calls ${name}, which purr/embed.h doesn't declare\n")
    endif()
endforeach()

# A page and the program beside it, including direct Wasm exports from the runtime.
file(READ "${SOURCE}/platform/src/embed.c" runtime)
string(REGEX MATCHALL "export_name\\(\"purr_page_[a-z_]+\"\\)" direct "${runtime}")
string(REGEX MATCHALL "purr_page_[a-z_]+" exported "${direct}")
string(REGEX MATCHALL "PURR_PAGE_EXPORT\\(purr_page_[a-z_]+\\)" exports "${build}")
foreach(export IN LISTS exports)
    string(REGEX REPLACE "^PURR_PAGE_EXPORT\\((.*)\\)$" "\\1" name "${export}")
    list(APPEND exported "${name}")
endforeach()
list(LENGTH exported count)
if(count LESS 20)
    message(FATAL_ERROR "build.c: only ${count} functions read of its page program: this test no longer reads it")
endif()
set(used "")
foreach(page
    platform/web/purr.js
    unity/dev.purrnet.cheetah/Runtime/Plugins/WebGL/Purr.jslib
    godot/addons/purr/runtime/purr_web_simulation.gd
    web/packages/cheetah/src)
    set(sources "${SOURCE}/${page}")
    if(page MATCHES "src$")
        set(sources ${web_sources})
    endif()
    set(uses "")
    foreach(source IN LISTS sources)
        file(READ "${source}" text)
        if(page MATCHES "purr[.]js$")
            string(REGEX MATCHALL "[.]purr_page_[a-z_]+" said "${text}")
        else() # By its name: Purr.host.ask('name', ...) and keep. A page that called the program itself would be a second one
            string(REGEX MATCHALL "[^a-zA-Z](ask|keep)[(]['\"][a-z_]+" said "${text}")
            string(REGEX MATCH "[.]purr_page_[a-z_]+[(]" itself "${text}")
            if(itself)
                string(APPEND problems "${source} calls ${itself}) itself. Call it through Purr.host (platform/web/purr.js)\n")
            endif()
        endif()
        list(APPEND uses ${said})
    endforeach()
    list(LENGTH uses count)
    if(count EQUAL 0)
        message(FATAL_ERROR "${page}: no call of the page program read of it: this test no longer reads it")
    endif()
    foreach(use IN LISTS uses)
        string(REGEX MATCH "[a-z_]+$" name "${use}")
        if(NOT name MATCHES "^purr_page_")
            string(PREPEND name "purr_page_")
        endif()
        if(NOT name IN_LIST exported)
            string(APPEND problems "${page} calls ${name}, which the page program doesn't export\n")
        endif()
        list(APPEND used "${name}")
    endforeach()
endforeach()
foreach(name IN LISTS exported)
    if(NOT name IN_LIST used)
        string(APPEND problems "The page program exports ${name}, which no page calls through Purr.host\n")
    endif()
endforeach()

if(NOT problems STREQUAL "")
    message(FATAL_ERROR "${problems}")
endif()
