# A prefab's body spawned at another scale than the prefab's:
# the Crate of tests/unity_own_physics/project (Box3D) and of tests/unity_own_physics2d/project (Box2D), a
# box 1 x 2 at scale 1, spawned by the game's code at scale 2 and at 1 onto a floor, and played. Where the facts of
# the game's C# say it sets a Transform's scale ("scalesSet", written here as the lowering writes it), the bake keeps
# the scale each shaped entity was made at (MadeAt) and the package sizes its shapes again as it's
# spawned: the crate at scale 2 rests 2 m up, on a box 4 m high, and the one at 1 as it was. Where they don't, neither
# is in the game, and both rest 1 m up as before. A Walker beside the crates, on a CharacterController 2 m high, has a
# capsule 4 m high at scale 2, and keeps the scale it was sized by.
#
#   cmake -DPURR=<an installation's purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_spawn_scale_test.cmake
#
# It plays the game, so its purr is an installation's (PURR_TEST_INSTALLATION), which has the engine's files: the
# tree's package is named in the project's purr.packages, so its glue is the tree's whatever the installation has.

cmake_minimum_required(VERSION 3.25)
file(REMOVE_RECURSE "${WORK}")
set(purr "${PURR}")

set(GAME_3D "using Box3D;

scene Main { }

event(EarlySpawned) Setup(with Main)
{
    Spawn(Body { type = BodyType.Static, position = float3(0, -0.5, 0) }, Box { size = float3(100, 1, 100) });
    Spawn(UnityEngine.Prefabs.Fixture.Crate, Transform { localPosition = float3(-3, 4, 0), localRotation = quaternion.identity, localScale = float3(2, 2, 2) });
    Spawn(UnityEngine.Prefabs.Fixture.Crate, Transform { localPosition = float3(3, 4, 0), localRotation = quaternion.identity, localScale = float3(1, 1, 1) });
}

system Report(Body body, Box box, Time time, with UnityEngine.Source)
{
    if (time.tick == 150) Debug.Log($\"crate at {body.position.x} rests at {body.position.y}, its box {box.size.y} high\");
}
")
set(WALKERS "
event(EarlySpawned) Walkers(with Main)
{
    Spawn(UnityEngine.Prefabs.Fixture.Walker, Transform { localPosition = float3(-9, 4, 0), localRotation = quaternion.identity, localScale = float3(2, 2, 2) });
    Spawn(UnityEngine.Prefabs.Fixture.Walker, Transform { localPosition = float3(9, 4, 0), localRotation = quaternion.identity, localScale = float3(1, 1, 1) });
}

system Walked(Capsule capsule, CharacterController controller, Transform transform, Time time)
{
    if (time.tick == 150) Debug.Log($\"walker at {transform.localPosition.x} is {capsule.height} high and {capsule.radius} wide, {capsule.offset.y} up, by {controller.scale.y}\");
}
")
# The same in 2D, Box2D's: a body's position a float2
string(REPLACE "Box3D" "Box2D" GAME_2D "${GAME_3D}")
string(REPLACE "position = float3(0, -0.5, 0) }, Box { size = float3(100, 1, 100) }"
               "position = float2(0, -0.5) }, Box { size = float2(100, 1) }" GAME_2D "${GAME_2D}")

# The Crate, as a CharacterController whose center is a meter up instead of a box and a body
function(put_walker folder)
    file(READ "${folder}/Crate.prefab" walker)
    string(FIND "${walker}" "--- !u!65 " shapes)
    string(SUBSTRING "${walker}" 0 ${shapes} walker)
    string(REPLACE "  - component: {fileID: 1002087720633158961}\n" "" walker "${walker}")
    string(REPLACE "m_Name: Crate" "m_Name: Walker" walker "${walker}")
    file(WRITE "${folder}/Walker.prefab" "${walker}--- !u!143 &8031908827880065972
CharacterController:
  m_GameObject: {fileID: 6772621597971088231}
  m_Enabled: 1
  serializedVersion: 3
  m_Height: 2
  m_Radius: 0.5
  m_SlopeLimit: 45
  m_StepOffset: 0.3
  m_SkinWidth: 0.08
  m_MinMoveDistance: 0.001
  m_Center: {x: 0, y: 1, z: 0}
")
    file(READ "${folder}/Crate.prefab.meta" meta)
    string(REPLACE "45ac089cca7582f438deea3db40c08bb" "45ac089cca7582f438deea3db40c08bc" meta "${meta}")
    file(WRITE "${folder}/Walker.prefab.meta" "${meta}")
endfunction()

# Plays `project` with `facts` as its C#'s, and gives the y each crate rests at, left (scale 2) and right (scale 1)
function(play project package game folder facts left right)
    file(COPY "${SOURCE}/compiler/cli/tests/${project}/project/" DESTINATION "${WORK}/${folder}")
    if(package STREQUAL "box3d")
        put_walker("${WORK}/${folder}/Assets/Fixture")
        string(APPEND game "${WALKERS}")
    endif()
    file(WRITE "${WORK}/${folder}/Assets/Game.purr" "${game}")
    file(WRITE "${WORK}/${folder}/Assets/purr.packages" "\"${SOURCE}/packages/${package}\"\n")
    file(WRITE "${WORK}/${folder}/Library/Purr/csharp/Game.identities.json" "${facts}")
    execute_process(COMMAND "${purr}" run Assets --assets Assets --frames 300 WORKING_DIRECTORY "${WORK}/${folder}"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "${folder}: purr run failed (${code}):\n${out}${err}")
    endif()
    foreach(side IN ITEMS left right)
        set(x "[0-9]") # The crates spawned at x -3 and 3 may slide a little as they land
        if(side STREQUAL "left")
            set(x "-")
        endif()
        string(REGEX MATCH "crate at ${x}[^ ]* rests at ([-0-9.e]+), its box ([0-9.e]+) high" said "${out}${err}")
        if(NOT said)
            message(FATAL_ERROR "${folder}: the ${side} crate said nothing of where it rests:\n${out}${err}")
        endif()
        set(${side} "${CMAKE_MATCH_1}" PARENT_SCOPE)
        set(${side}_high "${CMAKE_MATCH_2}" PARENT_SCOPE)
    endforeach()
    set(said_by_game "${out}${err}" PARENT_SCOPE)
endfunction()

# Whether `y` is `want` to a hundredth of a meter (a box comes to rest a contact's slop into what it's on)
function(near what y want)
    # CMake has no float math: the number as whole hundredths, "1.996" as 199
    set(digits "${y}")
    if(NOT digits MATCHES "\\.")
        set(digits "${digits}.")
    endif()
    string(REGEX REPLACE "^(-?[0-9]+)\\.([0-9]?)([0-9]?).*$" "\\1.\\2\\3" digits "${digits}00")
    string(REGEX REPLACE "^(-?[0-9]+)\\.([0-9])([0-9])$" "\\1\\2\\3" got "${digits}")
    string(REGEX REPLACE "^(-?)0*([0-9])" "\\1\\2" got "${got}")
    math(EXPR want_h "${want} * 100")
    math(EXPR off "${got} - ${want_h}")
    if(off LESS -2 OR off GREATER 2)
        message(FATAL_ERROR "${what}: rests at ${y}, not ${want}")
    endif()
endfunction()

foreach(d IN ITEMS 3d 2d)
    if(d STREQUAL "3d")
        set(project unity_own_physics)
        set(package box3d)
        set(game "${GAME_3D}")
    else()
        set(project unity_own_physics2d)
        set(package box2d)
        set(game "${GAME_2D}")
    endif()
    play(${project} ${package} "${game}" ${d}-scaled "{\"version\": 1, \"identities\": [], \"scalesSet\": true}" left right)
    message(STATUS "${d}, scaled: the crate at scale 2 rests at ${left} (box ${left_high} high), the one at 1 at ${right} (box ${right_high})")
    near("${d}: the crate spawned at scale 2, its box sized by it" "${left}" 2)
    near("${d}: the crate spawned at its prefab's scale" "${right}" 1)
    if(d STREQUAL "3d")
        foreach(line IN ITEMS "walker at -9 is 4 high and 1 wide, 2 up, by 2" "walker at 9 is 2 high and 0.5 wide, 1 up, by 1")
            string(FIND "${said_by_game}" "${line}" at)
            if(at EQUAL -1)
                message(FATAL_ERROR "${d}: no \"${line}\":\n${said_by_game}")
            endif()
        endforeach()
    endif()

    play(${project} ${package} "${game}" ${d}-unscaled "{\"version\": 1, \"identities\": []}" left right)
    message(STATUS "${d}, unscaled: the crates rest at ${left} and ${right}")
    near("${d}: a game whose code sets no scale bakes its crates as it always did: the one at scale 2" "${left}" 1)
    near("${d}: ...and the one at 1" "${right}" 1)
    file(GLOB_RECURSE baked "${WORK}/${d}-unscaled/*.purr")
    foreach(file IN LISTS baked)
        file(READ "${file}" text)
        string(FIND "${text}" "MadeAt" at)
        if(NOT at EQUAL -1)
            message(FATAL_ERROR "${file} has MadeAt, in a game whose code sets no scale")
        endif()
    endforeach()
endforeach()
