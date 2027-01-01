# The room a game's own collision meshes get (compiler/src/collision_room_codegen.inc): each counted once for each place
# it's cooked at, and nothing said where the 160 MiB every match has is enough.
#   cmake -DPURRC=<purrc> -DSOURCE=<shipped.purr> -DPACKAGE=<box3d.purr> -DOUT=<folder> [-DBUILD_CC= -DBUILD_INCLUDE= -DBUILD_ENGINE=] -P room.cmake
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
file(READ "${SOURCE}" level)
set(build "")
if(BUILD_CC)
    set(build --build-cc "${BUILD_CC}" --build-include "${BUILD_INCLUDE}" --build-engine "${BUILD_ENGINE}")
endif()

# room(<name> <first> <last> <into> [<what else the level has>]): what the generated C says of a level with the ground cooked at
# each of those offsets
function(room name first last to)
    set(text "${level}\nevent(EarlySpawned) Many(with Main)\n{\n")
    foreach(i RANGE ${first} ${last})
        foreach(twice 1 2) # The second takes nothing more
            string(APPEND text "    Spawn(Body { type = BodyType.Static, position = float3(0, 0, ${twice}) }, MeshCollider { baked = ground, offset = float3(${i}, 0, 0) });\n")
        endforeach()
    endforeach()
    file(WRITE "${OUT}/${name}.purr" "${text}}\n${ARGN}")
    execute_process(COMMAND "${PURRC}" "${OUT}/${name}.purr" --package Box3D "${PACKAGE}" -o "${OUT}/${name}" --name game ${build}
        RESULT_VARIABLE result OUTPUT_VARIABLE said ERROR_VARIABLE said)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "purrc ${name} failed:\n${said}")
    endif()
    file(READ "${OUT}/${name}/game.c" c)
    set(found "none")
    if(c MATCHES "purr_collision_room_is\\(([0-9]+)u\\)")
        math(EXPR found "${CMAKE_MATCH_1} / 1048576")
    endif()
    set(${to} "${found}" PARENT_SCOPE)
endfunction()

room(few 1 20 few)
room(many 1 700 many)
# A front end's game whose lists of bytes are objects (compiler/src/mentions.h) counts the same
room(objects 1 700 objects "component Kept { List<byte> bytes; }\nsystem Keeps(mut Kept kept) { var bytes = kept.bytes; kept.bytes = bytes; }\n\n// plain values:\n")
if(NOT few STREQUAL "none" OR NOT many STREQUAL "224" OR NOT objects STREQUAL "224")
    message(FATAL_ERROR "expected no room said for the few and 224 MiB for the many, also as objects, got ${few}, ${many} and ${objects}")
endif()
