# A layer set from simulated C# in a Unity project:
# C# lowered by the real lowering (purr-cs, built as purr_csharp builds it) as Unity's compile names its
# assembly, then scheduled by purr schedule --assets, as purr unity builds it.
#
# - A project with no collider and no physics package: the lowered Purr names no package, so the build has none (one
#   `gameObject.layer = n` brought the whole of Box3D into such a game, which a build tree's purr can't even find), and
#   the system that sets the layer is in the schedule, before nothing.
# - The same C# with Box3D and Box2D: the system is before the systems of each package's step.
# - A class marked `[Simulate, After(Stages.Physics)]` and one `[Simulate, Before(Stages.Physics)]`, which set no layer,
#   with no package, Box3D alone, Box2D alone and both: each is after (before) the step of each package the build has,
#   by the same two names.
# - A class that asks what a SphereCast hit (`hit.collider.GetComponent<T>()`) in a project with no asset of simulated
#   objects, as a project's first build is before its prefabs are made: the bake declares UnityEngine.Source, which
#   the lowered text asks an entity for, though no asset holds one.
#
#   cmake -DDOTNET=<dotnet> -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_layer_steps_test.cmake

file(REMOVE_RECURSE "${WORK}/plain" "${WORK}/physics" "${WORK}/after-none" "${WORK}/after-3d" "${WORK}/after-2d"
    "${WORK}/after-both" "${WORK}/no-assets")
execute_process(COMMAND "${DOTNET}" build "${SOURCE}/compiler/csharp/Cli" -c Release -o "${WORK}/purr-cs" --nologo -v q
    RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT built EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't build:\n${said}")
endif()

set(SHIFTER "using PurrNet.Cheetah;
using UnityEngine;

public class Shifter : SimulatedIdentity
{
    public int ticks, mine;

    [Simulate]
    void Shift()
    {
        ticks += 1;
        mine = gameObject.layer;
        if (ticks == 3)
            gameObject.layer = LayerMask.NameToLayer(\"Water\");
    }
}
")

# A project in `project` whose one class is `class` (`script` its C#: Shifter, which sets its object's layer, unless the
# caller says), with the physics packages `packages` lists (none: no purr.packages)
set(class Shifter)
set(script "${SHIFTER}")
function(project_with project packages)
    set(at "${WORK}/${project}")
    file(WRITE "${at}/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
    if(packages)
        file(WRITE "${at}/Assets/purr.packages" "${packages}")
    endif()
    file(WRITE "${at}/Assets/Game.purr" "scene Main { }\n")
    file(WRITE "${at}/Assets/Scripts/${class}.cs" "${script}")
    file(WRITE "${at}/Assets/Scripts/${class}.cs.meta" "fileFormatVersion: 2\nguid: 7e5700000000000000000000001a7e50\n")
    file(MAKE_DIRECTORY "${at}/Library/Purr/csharp")
    execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${at}/Assets/Scripts" --assembly Assembly-CSharp
            --project "${at}" -o "${at}/Library/Purr/csharp/Assembly-CSharp.purr"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr-cs didn't lower ${project}'s Scripts (${code}):\n${out}${err}")
    endif()
    file(READ "${at}/Library/Purr/csharp/Assembly-CSharp.purr" lowered)
    set(lowered "${lowered}" PARENT_SCOPE)
    execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${at}"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr schedule --assets failed (${code}) over ${project}, a game of ${class}:\n${out}${err}")
    endif()
    set(plan "${out}" PARENT_SCOPE)
endfunction()

# The stage of the plan's system `system` in `stage`
function(stage_of system)
    string(REGEX REPLACE "([.])" "\\\\\\1" pattern "${system}")
    if(NOT plan MATCHES "stage ([0-9]+) +${pattern}  ")
        message(FATAL_ERROR "the schedule should have the system ${system}, and is:\n${plan}")
    endif()
    set(stage "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()

# No physics: the lowered text places the system by the build's two names and names no package, and the build has none
project_with(plain "")
string(FIND "${lowered}" "[Tick(UnityEngine.PhysicsStep3D.Step, UnityEngine.PhysicsStep2D.Step)]\nsystem Shifter_Shift(" at)
if(at EQUAL -1)
    message(FATAL_ERROR "a system that sets a layer should be placed by the build's two steps, and its Purr is:\n${lowered}")
endif()
foreach(text IN ITEMS "Box3D" "Box2D")
    string(FIND "${lowered}" "${text}" at)
    if(NOT at EQUAL -1)
        message(FATAL_ERROR "the Purr of a class that sets a layer should name no physics package (naming one adds it to "
                            "the build), and names ${text}:\n${lowered}")
    endif()
    string(FIND "${plan}" "${text}." at)
    if(NOT at EQUAL -1)
        message(FATAL_ERROR "a game with no collider whose code sets a layer should have nothing of ${text}, and its "
                            "schedule is:\n${plan}")
    endif()
endforeach()
stage_of("Shifter_Shift")

# Both packages: before the first system of each one's step (each is in the schedule's first stage without the order)
project_with(physics "\"${SOURCE}/packages/box3d\"\n\"${SOURCE}/packages/box2d\"\n")
stage_of("Shifter_Shift")
set(shift "${stage}")
foreach(first IN ITEMS "Box3D.StartAtTransform" "Box2D.StartAtTransform" "Box3D.Begin" "Box2D.Begin")
    stage_of("${first}")
    if(NOT shift LESS stage)
        message(FATAL_ERROR "the system that sets a layer (stage ${shift}) should be before ${first} (stage ${stage}), of "
                            "its package's step, so the step meets the new layer. The schedule is:\n${plan}")
    endif()
endforeach()

# `[After(Stages.Physics)]` and `[Before(Stages.Physics)]` in code that sets no layer: the build declares the two names
# all the same, each package's step where it has the package and a stage with nothing in it where it hasn't. A 3D-only
# project's build once had neither name (they were declared only where code set a layer), so the game didn't build.
set(class Follower)
set(script "using PurrNet.Cheetah;

public class Follower : SimulatedIdentity
{
    public int seen, ready;

    [Simulate, After(Stages.Physics)]
    void Follow() => seen += 1;

    [Simulate, Before(Stages.Physics)]
    void Prepare() => ready += 1;
}
")
set(box3d "\"${SOURCE}/packages/box3d\"\n")
set(box2d "\"${SOURCE}/packages/box2d\"\n")
foreach(variant IN ITEMS none 3d 2d both)
    set(packages "")
    set(has "")
    if(variant STREQUAL "3d" OR variant STREQUAL "both")
        string(APPEND packages "${box3d}")
        list(APPEND has Box3D)
    endif()
    if(variant STREQUAL "2d" OR variant STREQUAL "both")
        string(APPEND packages "${box2d}")
        list(APPEND has Box2D)
    endif()
    project_with("after-${variant}" "${packages}")
    foreach(text IN ITEMS "[After(UnityEngine.PhysicsStep3D.Step, UnityEngine.PhysicsStep2D.Step)]\nsystem Follower_Follow("
                          "[Before(UnityEngine.PhysicsStep3D.Step, UnityEngine.PhysicsStep2D.Step)]\nsystem Follower_Prepare(")
        string(FIND "${lowered}" "${text}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "a system marked with Stages.Physics should be ordered by the build's two steps, and its "
                                "Purr is:\n${lowered}")
        endif()
    endforeach()
    stage_of("Follower_Follow")
    set(follow "${stage}")
    stage_of("Follower_Prepare")
    set(prepare "${stage}")
    foreach(package IN ITEMS Box3D Box2D)
        string(FIND "${plan}" "${package}." at)
        list(FIND has "${package}" with)
        if(NOT with EQUAL -1)
            stage_of("${package}.Simulate")
            if(NOT follow GREATER stage OR NOT prepare LESS stage)
                message(FATAL_ERROR "with ${has}, Follower_Follow (stage ${follow}) should be after ${package}.Simulate "
                                    "(stage ${stage}) and Follower_Prepare (stage ${prepare}) before it. The schedule is:\n${plan}")
            endif()
        elseif(NOT at EQUAL -1)
            message(FATAL_ERROR "Stages.Physics in a project without ${package} should bring nothing of it into the "
                                "build, and the schedule is:\n${plan}")
        endif()
    endforeach()
endforeach()

# A SphereCast's `hit.collider.GetComponent<Seeker>()` in a project no asset of which holds a simulated object: the
# lowered text asks the hit entity for UnityEngine.Source (UnityColliderObject), which the bake declares then too
set(class Seeker)
set(script "using PurrNet.Cheetah;
using UnityEngine;

public class Seeker : SimulatedIdentity
{
    public int found;

    [Simulate]
    void Look()
    {
        if (Physics.SphereCast(transform.position, .5f, Vector3.forward, out RaycastHit hit, 10f))
        {
            var other = hit.collider.GetComponent<Seeker>();
            if (other != null)
                found += 1;
        }
    }
}
")
set(at "${WORK}/no-assets")
file(WRITE "${at}/Assets/Scripts/Seeker.cs" "${script}")
file(MAKE_DIRECTORY "${at}/Library/Purr/csharp")
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${at}/Assets/Scripts" --assembly Assembly-CSharp
        --project "${at}" -o "${at}/Library/Purr/csharp/Assembly-CSharp.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't lower the Seeker (${code}):\n${out}${err}")
endif()
file(READ "${at}/Library/Purr/csharp/Assembly-CSharp.purr" lowered)
file(READ "${at}/Library/Purr/csharp/Assembly-CSharp.identities.json" facts)
string(FIND "${lowered}" "world.Has<UnityEngine.Source>(collider)" at)
string(FIND "${facts}" "\"namesSource\": true" said)
if(at EQUAL -1 OR said EQUAL -1)
    message(FATAL_ERROR "the Purr of a hit collider's GetComponent asks for UnityEngine.Source, which its facts should "
                        "name (\"namesSource\", which has the bake declare it where no asset holds one: "
                        "unity_own_physics_source_named). The Purr is:\n${lowered}\nand the facts:\n${facts}")
endif()
# ...and the game builds, with Box3D added by the purr that comes with it (the lowered text names the package): an
# installation of this purr, as unity_own_physics_test.cmake makes one, since a build tree's has no packages
get_filename_component(bin "${PURR}" DIRECTORY)
get_filename_component(name "${PURR}" NAME)
file(GLOB beside "${bin}/*.dll")
file(REMOVE_RECURSE "${WORK}/purr")
file(COPY "${PURR}" ${beside} DESTINATION "${WORK}/purr/bin")
file(COPY "${SOURCE}/packages/box3d" DESTINATION "${WORK}/purr/src/packages")
file(WRITE "${WORK}/no-assets/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
file(WRITE "${WORK}/no-assets/Assets/Game.purr" "scene Main { }\n")
file(WRITE "${WORK}/no-assets/Assets/Scripts/Seeker.cs.meta" "fileFormatVersion: 2\nguid: 7e5700000000000000000000005ee4e5\n")
execute_process(COMMAND "${WORK}/purr/bin/${name}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/no-assets"
    RESULT_VARIABLE code OUTPUT_VARIABLE plan ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) over a project with no asset of simulated objects whose "
                        "code asks a hit collider for its object's component:\n${plan}${err}")
endif()
stage_of("Seeker_Look")
