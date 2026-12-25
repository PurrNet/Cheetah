# The match's own time scale in a Unity project: C# lowered by the real
# lowering (purr-cs, built as purr_csharp builds it), each assembly as Unity's compile names it, and then built with
# Box3D and Box2D by purr schedule --assets, as purr unity builds it.
#
# - An assembly whose code sets Match.timeScale compiles beside the packages, which take the scale from Purr's Time.
# - One assembly that sets the scale and another whose code reads the clock: both follow the one scale. Each assembly is
#   lowered alone, and its Purr is the same whether or not another sets it.
#
#   cmake -DDOTNET=<dotnet> -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_time_scale_test.cmake

file(REMOVE_RECURSE "${WORK}/scaled" "${WORK}/mixed")
execute_process(COMMAND "${DOTNET}" build "${SOURCE}/compiler/csharp/Cli" -c Release -o "${WORK}/purr-cs" --nologo -v q
    RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT built EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't build:\n${said}")
endif()

set(PAUSER "using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Pauser : SimulatedIdentity
{
    public float moved;

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Match.timeScale = 0;

    [Command]
    public void Resume([Sender] PlayerID sender = default) => Match.timeScale = 1;

    [Simulate]
    void FixedUpdate() => moved += Match.deltaTime;
}
")
set(READER "using PurrNet.Cheetah;
using UnityEngine;

public class Reader : SimulatedIdentity
{
    public float seen;

    [Simulate]
    public void OnTick() => seen += Match.deltaTime;
}
")

# A project in `project` with the physics packages, and `file` (Assets/<folder>/<name>.cs) of text `text`
function(project_with project folder name text guid)
    set(at "${WORK}/${project}")
    file(WRITE "${at}/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
    file(WRITE "${at}/Assets/purr.packages" "\"${SOURCE}/packages/box3d\"\n\"${SOURCE}/packages/box2d\"\n")
    file(WRITE "${at}/Assets/Game.purr" "scene Main { }\n")
    file(WRITE "${at}/Assets/${folder}/${name}.cs" "${text}")
    file(WRITE "${at}/Assets/${folder}/${name}.cs.meta" "fileFormatVersion: 2\nguid: ${guid}\n")
endfunction()

# Lowers Assets/<folder> of `project` as the assembly `assembly`, where Unity's compile puts it
function(lower project assembly folder)
    set(at "${WORK}/${project}")
    file(MAKE_DIRECTORY "${at}/Library/Purr/csharp")
    execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${at}/Assets/${folder}" --assembly "${assembly}"
            --project "${at}" -o "${at}/Library/Purr/csharp/${assembly}.purr"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr-cs didn't lower ${project}'s ${folder} (${code}):\n${out}${err}")
    endif()
endfunction()

# purr schedule --assets over `project`: its plan in `plan`, what it said in `said`, its code in `code`
function(schedule project)
    execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/${project}"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    set(code "${code}" PARENT_SCOPE)
    set(plan "${out}" PARENT_SCOPE)
    set(said "${err}" PARENT_SCOPE)
endfunction()

# The scale set beside the packages, FixedUpdate the step's
project_with(scaled Scripts Pauser "${PAUSER}" 7e570000000000000000000000005ca1)
lower(scaled Assembly-CSharp Scripts)
schedule(scaled)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) over a game that sets the scale:\n${plan}${said}")
endif()
file(READ "${WORK}/scaled/Library/Purr/csharp/Assembly-CSharp.purr" lowered)
string(FIND "${lowered}" "[FixedStep]" at)
if(at EQUAL -1)
    message(FATAL_ERROR "FixedUpdate should be lowered as the fixed step's, and is:\n${lowered}")
endif()

# One assembly sets it and another reads the clock it changes: one match, one clock
project_with(mixed Scripts Pauser "${PAUSER}" 7e570000000000000000000000005ca1)
file(WRITE "${WORK}/mixed/Assets/Other/Reader.cs" "${READER}")
file(WRITE "${WORK}/mixed/Assets/Other/Reader.cs.meta" "fileFormatVersion: 2\nguid: 7e570000000000000000000000005ca3\n")
lower(mixed Assembly-CSharp Scripts)
lower(mixed Other Other)
schedule(mixed)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) where one assembly sets the scale and another reads the clock:\n${plan}${said}")
endif()
foreach(text IN ITEMS "Pauser_FixedUpdate" "Reader_OnTick")
    string(FIND "${plan}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should have '${text}', and is:\n${plan}")
    endif()
endforeach()
