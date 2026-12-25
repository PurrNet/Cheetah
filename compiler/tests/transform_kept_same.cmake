# Runs one game built as purrc makes it (KEPT: an entity keeps the Transform its prefab offers only where code can
# reach it, compiler/src/transform_kept.inc) and with every offered one kept (ALL, purrc --keep-transforms), and
# checks that what they print as `transformkept` lines (e2e/transform_kept_test.c: every other component of every
# entity, the singletons, and the Transforms the rule keeps, tick by tick) is the same, and that both passed their
# own tests, which say which entities have a Transform in each.
#
# Then compiles the game again (PURRC, SOURCE, PREFABS, OUT): with every offered one kept, and with the marks
# taken out of its prefabs, so that each Transform is its entity's as it's written. The C of both is the same,
# byte for byte: the mark alone changes nothing, and neither does this pass where everything is kept. And as purrc
# makes it: its C holds every tick's parents against what purrc reckoned of them, in a build that checks.
#
# cmake -DKEPT=<program> -DALL=<program> -DEMULATOR=<how this platform runs one, parts split by |>
#       -DPURRC=<purrc> -DSOURCE=<the game's .purr> -DPREFABS=<its .tprefab> -DOUT=<a folder> -P transform_kept_same.cmake

string(REPLACE "|" ";" emulator "${EMULATOR}")
set(lines "")
foreach(program IN ITEMS "${KEPT}" "${ALL}")
    execute_process(COMMAND ${emulator} "${program}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${program} failed (${result}):\n${out}\n${err}")
    endif()
    string(REPLACE "\r" "" out "${out}")
    string(REGEX MATCHALL "transformkept [^\n]*" found "${out}")
    list(LENGTH found count)
    if(NOT count EQUAL 24)
        message(FATAL_ERROR "${program} printed ${count} ticks:\n${out}")
    endif()
    list(APPEND lines "${found}")
endforeach()
foreach(i RANGE 23)
    math(EXPR j "${i} + 24")
    list(GET lines ${i} a)
    list(GET lines ${j} b)
    if(NOT a STREQUAL b)
        message(FATAL_ERROR "an entity that lost a Transform nothing reaches changed something else:\n  as built:         ${a}\n  every one kept:   ${b}")
    endif()
endforeach()
# Both lines say how many entities have a Transform code can't reach: the builds differ in those rows alone
list(GET lines 23 last)
if(NOT last MATCHES " unreached [1-9][0-9]+ ")
    message(FATAL_ERROR "no entity's Transform is out of code's reach: nothing was compared (${last})")
endif()
message(STATUS "24 ticks the same")

file(READ "${PREFABS}" prefabs)
string(REGEX MATCHALL "offered Transform" marks "${prefabs}")
list(LENGTH marks marked)
if(marked LESS 20)
    message(FATAL_ERROR "${PREFABS} has ${marked} offered Transforms")
endif()
string(REPLACE "offered Transform" "Transform" unmarked "${prefabs}")
get_filename_component(source_name "${SOURCE}" NAME)
get_filename_component(prefabs_name "${PREFABS}" NAME)
foreach(kind IN ITEMS all unmarked kept)
    file(REMOVE_RECURSE "${OUT}/${kind}")
    file(MAKE_DIRECTORY "${OUT}/${kind}/c")
    configure_file("${SOURCE}" "${OUT}/${kind}/${source_name}" COPYONLY)
    set(option "")
    if(kind STREQUAL "all" OR kind STREQUAL "kept") # (No kind is compared with a word that names a variable here)
        file(WRITE "${OUT}/${kind}/${prefabs_name}" "${prefabs}")
    else()
        file(WRITE "${OUT}/${kind}/${prefabs_name}" "${unmarked}")
    endif()
    if(kind STREQUAL "all")
        set(option --keep-transforms)
    endif()
    execute_process(COMMAND "${PURRC}" "${source_name}" "${prefabs_name}" -o c --name game ${option}
        WORKING_DIRECTORY "${OUT}/${kind}" RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/${kind}/c/game.c" ${kind}_c)
    file(READ "${OUT}/${kind}/c/game.h" ${kind}_h)
endforeach()
if(NOT all_h STREQUAL unmarked_h)
    message(FATAL_ERROR "with every offered Transform kept, the header isn't the one of the same prefabs with no mark: ${OUT}/all/c/game.h, ${OUT}/unmarked/c/game.h")
endif()
if(NOT all_c STREQUAL unmarked_c)
    message(FATAL_ERROR "with every offered Transform kept, the C isn't that of the same prefabs with no mark: ${OUT}/all/c/game.c, ${OUT}/unmarked/c/game.c")
endif()
message(STATUS "${marked} marks, and the C of none")

# The game as purrc makes it has a system whose position is compiled as its entity's localPosition (Drift), so it
# holds what purrc reckoned of parents, and a build that checks (PURR_PARENT_CHECKS, the sanitizer builds) holds
# every link of every tick the programs above ran against that: the links of entities whose Transforms are gone
# among them. Without the call, those ticks said nothing of it.
foreach(kind IN ITEMS kept all)
    string(FIND "${${kind}_c}" "    if (!purr_parents_fit(w, false)) {" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the game (${kind}) no longer holds its ticks' parents against what purrc reckoned: no system of it has its position compiled as its localPosition (${OUT}/${kind}/c/game.c)")
    endif()
endforeach()
