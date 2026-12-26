# Objects under a PurrRigidbody that the game's code turns off and on by a GameObject field, played: C# lowered by the
# real lowering (purr-cs), a scene as Unity saves it, baked and run, and what the game says in its log. In 3D and in 2D:
#
# - a goalie of 2 kg with a stick under it, and a pad under the stick: rays meet each collider while its object is on, and
#   the body's mass stays its Mass and its center goes to the colliders that are on.
# - a spare under it that is saved off: no part of the body until it is turned on.
# - a zone, a trigger the stick is in: told of its going in, and of its leaving as its object goes off by 2D's physics
#   alone, as Unity's is; and told of it again as it is back.
# - a sign with nothing but an object, no simulated class and no collider: the match has whether it is on.
#
#   cmake -DDOTNET=<dotnet> -DPURR=<an installation's purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_parts_off_test.cmake

cmake_minimum_required(VERSION 3.25)
file(REMOVE_RECURSE "${WORK}/project")
execute_process(COMMAND "${DOTNET}" build "${SOURCE}/compiler/csharp/Cli" -c Release -o "${WORK}/purr-cs" --nologo -v q
    RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT built EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't build:\n${said}")
endif()
set(PROJECT "${WORK}/project")
set(RINK 7e570000000000000000000000000005)

# The goalie and the zone of 3D's physics, and of 2D's
set(goalie "using PurrNet.Cheetah;
using UnityEngine;

public class Goalie@D@ : SimulatedIdentity
{
    public GameObject stick, pad, spare, sign;
    public int ticks;

    [Simulate]
    void Play()
    {
        ticks += 1;
        if (ticks == 5) Said(\"at first\");
        if (ticks == 6) stick.SetActive(false);
        if (ticks == 10) Said(\"stick off\");
        if (ticks == 11) { stick.SetActive(true); pad.SetActive(false); sign.SetActive(false); }
        if (ticks == 15) Said(\"pad off\");
        if (ticks == 16) { pad.SetActive(true); spare.SetActive(true); }
        if (ticks == 20) Said(\"all on\");
        if (ticks == 21) gameObject.SetActive(false);
    }

    void Said(string when)
    {
        var body = GetComponent<PurrRigidbody@D@>();
        Debug.Log($\"@D@ {when}: goalie {Met(0)} stick {Met(2)} pad {Met(4)} spare {Met(6)} center {body.centerOfMass.x:0.00} mass {body.mass:0.00} on {stick.activeSelf} {pad.activeInHierarchy} {sign.activeSelf}\");
    }

    bool Met(float x)
    {
        return @MET@;
    }
}
")
set(zone "using PurrNet.Cheetah;
using UnityEngine;

public class Zone@D@ : SimulatedIdentity
{
    public int ticks;

    [Simulate] void Count() => ticks += 1;
    [On<Events.Touched@D@>] void OnTriggerEnter@D@(Collider@D@ other) => Debug.Log($\"zone@D@ in at {ticks}\");
    [On<Events.Parted@D@>] void OnTriggerExit@D@(Collider@D@ other) => Debug.Log($\"zone@D@ out at {ticks}\");
}
")
set(number 1)
foreach(D IN ITEMS "" 2D)
    if(D)
        set(MET "Physics2D.Raycast(new Vector2(x, 5), Vector2.down, 4.8f).collider != null")
    else()
        set(MET "Physics.Raycast(new Vector3(x, 5, 0), Vector3.down, 4.8f)")
    endif()
    foreach(name IN ITEMS goalie zone)
        string(CONFIGURE "${${name}}" text @ONLY)
        string(SUBSTRING "${name}" 0 1 first)
        string(TOUPPER "${first}" first)
        string(SUBSTRING "${name}" 1 -1 rest)
        set(class "${first}${rest}")
        file(WRITE "${PROJECT}/Assets/Scripts/${class}${D}.cs" "${text}")
        set(${name}${D}_guid "7e57000000000000000000000000010${number}")
        file(WRITE "${PROJECT}/Assets/Scripts/${class}${D}.cs.meta" "fileFormatVersion: 2\nguid: ${${name}${D}_guid}\n")
        math(EXPR number "${number} + 1")
    endforeach()
endforeach()

# An object of the scene, added to `yaml`: its Transform's fileID is its own and one more, its components' from there on
function(object id name parent active x y kids)
    set(text "--- !u!1 &${id}\nGameObject:\n  m_Component:\n")
    math(EXPR next "${id} + 1")
    set(transform ${next})
    string(APPEND text "  - component: {fileID: ${transform}}\n")
    set(documents "")
    foreach(component IN LISTS ARGN)
        math(EXPR next "${next} + 1")
        string(APPEND text "  - component: {fileID: ${next}}\n")
        string(REPLACE "@ID" "${next}" component "${component}")
        string(REPLACE "@OBJECT" "  m_GameObject: {fileID: ${id}}\n" component "${component}")
        string(APPEND documents "${component}")
    endforeach()
    string(APPEND text "  m_Layer: 0\n  m_Name: ${name}\n  m_TagString: Untagged\n  m_IsActive: ${active}\n--- !u!4 &${transform}\nTransform:\n"
        "  m_GameObject: {fileID: ${id}}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: ${x}, y: ${y}, z: 0}\n"
        "  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:")
    if(kids)
        foreach(kid IN LISTS kids)
            math(EXPR kid "${kid} + 1")
            string(APPEND text "\n  - {fileID: ${kid}}")
        endforeach()
    else()
        string(APPEND text " []")
    endif()
    if(parent)
        math(EXPR parent "${parent} + 1")
    endif()
    string(APPEND text "\n  m_Father: {fileID: ${parent}}\n${documents}")
    set(yaml "${yaml}${text}" PARENT_SCOPE)
endfunction()

set(TWIN "--- !u!114 &@ID\nMonoBehaviour:\n@OBJECT  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ")
set(BODY "${TWIN}f8e2000234d74842ac12187a75f5c70d, type: 3}\n  m_Mass: 2\n  m_UseGravity: 0\n  m_IsKinematic: 0\n")
set(BODY2D "${TWIN}82bcb3f7a75f468da94d804f0c34d8e4, type: 3}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 2\n  m_GravityScale: 0\n")
foreach(trigger 0 1)
    set(BOX_${trigger} "--- !u!65 &@ID\nBoxCollider:\n@OBJECT  m_IsTrigger: ${trigger}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n")
    set(BOX2D_${trigger} "--- !u!61 &@ID\nBoxCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: ${trigger}\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n")
endforeach()

set(yaml "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n")
set(id 1000)
foreach(D IN ITEMS "" 2D)
    foreach(child stick pad spare sign zone)
        math(EXPR ${child} "${id} + 100")
        math(EXPR id "${id} + 100")
    endforeach()
    math(EXPR goalie_id "${id} + 100")
    object(${goalie_id} Goalie${D} 0 1 0 0 "${stick};${spare}" "${BODY${D}}" "${BOX${D}_0}"
        "${TWIN}${goalie${D}_guid}, type: 3}\n  stick: {fileID: ${stick}}\n  pad: {fileID: ${pad}}\n  spare: {fileID: ${spare}}\n  sign: {fileID: ${sign}}\n")
    object(${stick} Stick${D} ${goalie_id} 1 2 0 "${pad}" "${BOX${D}_0}")
    object(${pad} Pad${D} ${stick} 1 2 0 "" "${BOX${D}_0}")
    object(${spare} Spare${D} ${goalie_id} 0 6 0 "" "${BOX${D}_0}")
    object(${sign} Sign${D} 0 1 0 50 "")
    # Over the stick, under where the rays end
    object(${zone} Zone${D} 0 1 2 -0.4 "" "${BOX${D}_1}" "${TWIN}${zone${D}_guid}, type: 3}\n")
    math(EXPR id "${goalie_id} + 1000")
endforeach()
file(WRITE "${PROJECT}/Assets/Rink.unity" "${yaml}")
file(WRITE "${PROJECT}/Assets/Rink.unity.meta" "fileFormatVersion: 2\nguid: ${RINK}\n")
file(WRITE "${PROJECT}/ProjectSettings/EditorBuildSettings.asset" "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1045 &1\n"
    "EditorBuildSettings:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Scenes:\n  - enabled: 1\n    path: Assets/Rink.unity\n    guid: ${RINK}\n")
file(WRITE "${PROJECT}/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
file(WRITE "${PROJECT}/Assets/purr.packages" "\"${SOURCE}/packages/box3d\"\n\"${SOURCE}/packages/box2d\"\n")

file(MAKE_DIRECTORY "${PROJECT}/Library/Purr/csharp")
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${PROJECT}/Assets/Scripts" --assembly Assembly-CSharp
        --project "${PROJECT}" -o "${PROJECT}/Library/Purr/csharp/Assembly-CSharp.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't lower the project's C# (${code}):\n${out}${err}")
endif()
execute_process(COMMAND "${PURR}" run Assets --assets Assets --frames 60 WORKING_DIRECTORY "${PROJECT}"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr run failed (${code}):\n${out}${err}")
endif()
string(REGEX REPLACE "[^\n]*compiled \\[[^\n]*\n" "" said "${out}${err}")
string(REGEX REPLACE "[ \r\n]+" " " said "${said}") # (a long line comes on two)
foreach(D IN ITEMS "" 2D)
    foreach(line IN ITEMS
            "at first: goalie true stick true pad true spare false center 2.00 mass 2.00 on true true true"
            "stick off: goalie true stick false pad false spare false center 0.00 mass 2.00 on false false true"
            "pad off: goalie true stick true pad false spare false center 1.00 mass 2.00 on true false false"
            "all on: goalie true stick true pad true spare true center 3.00 mass 2.00 on true true false")
        string(FIND "${said}" "${D} ${line}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "no \"${D} ${line}\":\n${said}")
        endif()
    endforeach()
    string(REGEX MATCHALL "zone${D} in at" ins "${said}")
    string(REGEX MATCHALL "zone${D} out at" outs "${said}")
    list(LENGTH ins ins)
    list(LENGTH outs outs)
    set(wanted 0)
    if(D)
        set(wanted 2) # The stick's object off, and then the goalie's
    endif()
    if(NOT ins EQUAL 2 OR NOT outs EQUAL wanted)
        message(FATAL_ERROR "the ${D} zone was told of ${ins} going in and ${outs} leaving, not 2 and ${wanted}:\n${said}")
    endif()
endforeach()
foreach(never IN ITEMS "names no object" "still collides")
    string(FIND "${said}" "${never}" at)
    if(NOT at EQUAL -1)
        message(FATAL_ERROR "said \"${never}\":\n${said}")
    endif()
endforeach()
