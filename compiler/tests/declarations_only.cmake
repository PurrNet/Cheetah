# purrc --declarations: the game's types build while its code doesn't, as purr unity builds them for the C# of a Unity
# project's components. A game whose handler spawns a Unity prefab that isn't made yet fails as a whole and builds
# declared alone, with its component and event in the header and none of its code; a component's own error still
# fails. Package functions remain real dependencies of package types/defaults.
# Run with PURRC, OUT and CC; TARGET/SYSROOT optionally select the configured C target.
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}/out")
file(WRITE "${OUT}/game.purr" "scene Main { }\n"
     "component Ball { float bounce = 0.5; }\n"
     "event Bounced { float speed; }\n"
     "event(EarlySpawned) Go(with Main) { Spawn(UnityEngine.Prefabs.Roller); }\n"
     "system Roll(mut Ball ball) { ball.bounce += Missing(); }\n"
     "float Twice(float x) { return x * Unknown; }\n")

function(compile expect_built)
    execute_process(
        COMMAND "${PURRC}" "${OUT}/game.purr" ${package_sources} -o "${OUT}/out" --embed ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr)
    if("${stdout}${stderr}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
        message(FATAL_ERROR "a sanitizer's report:\n${stdout}${stderr}")
    endif()
    if(expect_built AND NOT result EQUAL 0)
        message(FATAL_ERROR "purrc ${ARGN} didn't build:\n${stderr}")
    elseif(NOT expect_built AND result EQUAL 0)
        message(FATAL_ERROR "purrc ${ARGN} built a game it shouldn't have")
    endif()
    set(stderr "${stderr}" PARENT_SCOPE)
    set(stdout "${stdout}" PARENT_SCOPE)
endfunction()

# A concrete C syntax check catches Func dispatchers which reference discarded
# callback definitions, even though the declarations library is never executed.
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
if(NOT CC)
    message(FATAL_ERROR "the declarations regression needs the configured clang in CC")
endif()
set(c_args -std=c17 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off -fsyntax-only
    -I "${root}/engine/include" -I "${root}/platform/include" -I "${OUT}/out")
if(NOT "${TARGET}" STREQUAL "")
    list(APPEND c_args "--target=${TARGET}")
endif()
if(SYSROOT)
    list(APPEND c_args "--sysroot=${SYSROOT}")
endif()
if("${TARGET}" MATCHES "wasm")
    list(APPEND c_args -pthread -msimd128)
endif()
function(valid_c whose)
    execute_process(COMMAND "${CC}" ${c_args} "${OUT}/out/game.c"
        RESULT_VARIABLE result OUTPUT_VARIABLE c_stdout ERROR_VARIABLE c_stderr)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${whose} declarations did not produce valid C17:\n${c_stdout}${c_stderr}")
    endif()
endfunction()

compile(FALSE)
compile(TRUE --declarations)
# Warnings it may have (nothing sends an event, with the code left out): purr unity runs it quietly
string(FIND "${stderr}" "error" said)
if(NOT said EQUAL -1)
    message(FATAL_ERROR "the declarations' build said an error:\n${stderr}")
endif()
file(READ "${OUT}/out/game.h" header)
foreach(name Ball Bounced)
    string(FIND "${header}" "typedef struct ${name} {" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "the declarations' header has no ${name}")
    endif()
endforeach()
file(READ "${OUT}/out/game.c" code)
foreach(name "Roll[^b]" Twice) # Not Prediction's Rollback
    string(REGEX MATCH "${name}" found "${code}")
    if(found)
        message(FATAL_ERROR "the declarations' code has ${name}, which is the game's code")
    endif()
endforeach()

file(APPEND "${OUT}/game.purr" "component Broken { Nothing value; }\n")
compile(FALSE --declarations)
string(FIND "${stderr}" "Nothing" said)
if(said EQUAL -1)
    message(FATAL_ERROR "a component's own error wasn't said:\n${stderr}")
endif()

# A game that opens scenes by their numbers: the methods of SceneLoads.Scenes, Purr's own, call its functions
file(WRITE "${OUT}/game.purr" "scene Main { }\n"
     "[SceneNumber(1)] scene Cave { }\n"
     "component Door { int opens; }\n"
     "event(Spawned) Enter(with Door, mut SceneLoads.Scenes scenes) { scenes.Beside(1); SceneLoads.To(1); Missing(); }\n")
compile(FALSE)
compile(TRUE --declarations)
file(READ "${OUT}/out/game.h" header)
foreach(name Door SceneLoads_Scenes)
    string(FIND "${header}" "typedef struct ${name} {" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "the declarations of a game with scenes have no ${name}")
    endif()
endforeach()
valid_c("a game with scenes'")

# A package's component holds a Func default, one of the package's own functions.
# Keeping only data declarations used to erase such types and their targets.
# Game code can still be incomplete while its declarations build.
file(WRITE "${OUT}/kit.purr"
    "namespace Kit;\n"
    "struct Reading { float value; }\n"
    "void Standard(Reading input, mut float result) { result = input.value * 2; }\n"
    "component Gauge\n{\n"
    "    float scale = 1;\n"
    "    local Func<Reading, mut float, void> curve = Kit.Standard;\n"
    "}\n"
    "float Curved(Reading input, float scale, Func<Reading, mut float, void> curve)\n{\n"
    "    mut float result = 0;\n"
    "    curve(input, result);\n"
    "    return result * scale;\n"
    "}\n")
set(package_sources --package Kit "${OUT}/kit.purr")
file(WRITE "${OUT}/game.purr"
    "scene Main;\n"
    "component Consumer { float value = 7; }\n"
    "event(EarlySpawned) PendingGameHandler(with Main) { Spawn(UnityEngine.Prefabs.Pending); }\n"
    "float PendingGameHelper(float x) { return x + UnknownGameSymbol; }\n")
compile(FALSE)
compile(TRUE --declarations)
file(READ "${OUT}/out/game.h" header)
foreach(name Consumer Kit_Gauge Kit_Gauge_local)
    string(FIND "${header}" "typedef struct ${name} {" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "the package's declarations have no ${name}")
    endif()
endforeach()
file(READ "${OUT}/out/game.c" code)
foreach(name PendingGameHandler PendingGameHelper)
    string(FIND "${code}" "${name}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "declarations retained game executable ${name}")
    endif()
endforeach()
foreach(name Standard Curved)
    string(FIND "${code}" "purr_function_Kit_${name}(" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "declarations lost real package callback ${name}")
    endif()
endforeach()

valid_c("the package's")

# Assets and package bodies retain ordinary checking; neither is bypassed by
# signature retention. Keep these negatives after the successful C probe.
file(APPEND "${OUT}/game.purr" "asset string required = \"missing-declarations-asset.txt\";\n")
compile(FALSE --declarations)
string(FIND "${stderr}" "missing-declarations-asset.txt" found)
if(found EQUAL -1)
    message(FATAL_ERROR "declarations did not report its missing asset:\n${stderr}")
endif()
file(WRITE "${OUT}/game.purr" "scene Main;\ncomponent Consumer { float value; }\n")
file(WRITE "${OUT}/broken-package.purr" "namespace BrokenPackage;\nfloat Broken(float x) { return x + UnknownPackageSymbol; }\n")
list(APPEND package_sources --package BrokenPackage "${OUT}/broken-package.purr")
compile(FALSE --declarations)
string(FIND "${stderr}" "UnknownPackageSymbol" found)
if(found EQUAL -1)
    message(FATAL_ERROR "declarations did not check the retained package body:\n${stderr}")
endif()
