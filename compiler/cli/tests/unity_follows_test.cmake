# Colliders whose objects the game's code moves and sizes, played: C# lowered by the real lowering (purr-cs), a scene and a
# prefab as Unity saves them, baked and run, and what the game's own rays meet said in its log.
#
# - A blade under a skater's PurrRigidbody, which a field is set to, is moved and turned: rays meet its collider where its
#   Transform is on the skater, who skates on, and not where it was.
# - A wall with a collider alone, moved by another object's field: its collider goes with it.
# - A load with a PurrRigidbody of its own on a cart's: it is where its body is as the cart goes, not a tick ahead.
# - In 2D, a fist on an arm that turns, under a runner who turns around by its scale: on the runner's other side; and its
#   collider's offset set then, by which it is off its Transform, turned and flipped with it.
# - The skater's prefab, spawned twice as large: its blade's collider is where its Transform has it, twice as far.
# - Objects sized as the match goes, by a field each: a crate, a ball, a pill along y and one along z, a wall with a collider
#   alone, a board turned under one that's then flipped, a man with a CharacterController; and in 2D a crate, a disc, a pill
#   and an edge. Each collider is as large as Unity has it (measured in 6000.0), is as good as gone at no size, and is its
#   own size again after. A crate that moves keeps its mass, in 3D and in 2D.
# - A puff whose prefab is saved with no size, which its own code gives it once it's spawned.
# - A one-way shelf turned over on its raft lets down what falls on it; one left as it was holds it.
#
#   cmake -DDOTNET=<dotnet> -DPURR=<an installation's purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_follows_test.cmake

cmake_minimum_required(VERSION 3.25)
file(REMOVE_RECURSE "${WORK}/project")
execute_process(COMMAND "${DOTNET}" build "${SOURCE}/compiler/csharp/Cli" -c Release -o "${WORK}/purr-cs" --nologo -v q
    RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT built EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't build:\n${said}")
endif()
set(PROJECT "${WORK}/project")

# A class of the game's, Assets/Scripts/<name>.cs, whose script's GUID is given
function(script name guid text)
    file(WRITE "${PROJECT}/Assets/Scripts/${name}.cs" "using PurrNet.Cheetah;\nusing UnityEngine;\n\n${text}")
    file(WRITE "${PROJECT}/Assets/Scripts/${name}.cs.meta" "fileFormatVersion: 2\nguid: ${guid}\n")
endfunction()

set(SKATER 7e570000000000000000000000000001)
set(LEVER 7e570000000000000000000000000002)
set(CART 7e570000000000000000000000000003)
set(RUNNER 7e570000000000000000000000000004)
set(RINK 7e570000000000000000000000000005)
set(SPAWNED 7e570000000000000000000000000006)
set(GROWER 7e570000000000000000000000000007)
set(PUFF 7e570000000000000000000000000008)
set(PUFFED 7e570000000000000000000000000009)
set(RAFT 7e57000000000000000000000000000a)

# The blade is half a meter by two, long along its z: turned a quarter, along the skater's x
script(Skater ${SKATER} "public class Skater : SimulatedIdentity
{
    public Transform blade;
    public float scale;
    public int ticks;

    [Simulate]
    void Skate()
    {
        ticks += 1;
        var body = GetComponent<PurrRigidbody>();
        if (ticks == 10)
        {
            blade.localPosition = new Vector3(0, 0, 3);
            blade.localRotation = Quaternion.Euler(0, 90, 0);
        }
        if (ticks > 20 && ticks <= 40)
            body.MovePosition(body.position + new Vector3(0.1f, 0, 0));
        if (ticks != 60)
            return;
        Vector3 at = body.position;
        Debug.Log($\"skater {scale}: is {Met(at, 0, 3)} long {Met(at, 0.8f, 3)} across {Met(at, 0, 3.8f)} was {Met(at, 0, 1)}\");
    }

    bool Met(Vector3 at, float x, float z)
    {
        return Physics.Raycast(at + new Vector3(x * scale, 5, z * scale), Vector3.down, 10f);
    }
}
")
script(Lever ${LEVER} "public class Lever : SimulatedIdentity
{
    public Transform wall;
    public Skater prefab;
    public Puff puff;
    public int ticks;

    [Simulate]
    void Pull()
    {
        ticks += 1;
        if (ticks == 2)
        {
            var made = Instantiate(prefab, new Vector3(-40, 0, 0), Quaternion.identity);
            made.transform.localScale = new Vector3(2, 2, 2);
            made.scale = 2;
            Instantiate(puff, new Vector3(-80, 0, 0), Quaternion.identity);
        }
        if (ticks == 4 || ticks == 60)
            Debug.Log($\"puff at {ticks}: {Physics.Raycast(new Vector3(-79.1f, 5, 0), Vector3.down, 10f)}\");
        if (ticks == 10)
            wall.position = new Vector3(20, 0, 5);
        if (ticks == 60)
            Debug.Log($\"wall: is {Physics.Raycast(new Vector3(20, 5, 5), Vector3.down, 10f)} was {Physics.Raycast(new Vector3(20, 5, 0), Vector3.down, 10f)}\");
    }
}
")
script(Puff ${PUFF} "public class Puff : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Grow()
    {
        ticks += 1;
        if (ticks == 10)
            transform.localScale = new Vector3(2, 2, 2);
    }
}
")
script(Raft ${RAFT} "public class Raft : SimulatedIdentity
{
    public Transform shelf;
    public PurrRigidbody2D dropped, held;
    public int ticks;

    [Simulate]
    void Turn()
    {
        ticks += 1;
        if (ticks == 2)
            shelf.localRotation = Quaternion.Euler(0, 0, 180);
        if (ticks == 80)
            Debug.Log($\"shelves: dropped {dropped.position.y < -1f} held {held.position.y > 0.4f}\");
    }
}
")
script(Cart ${CART} "public class Cart : SimulatedIdentity
{
    public PurrRigidbody load;
    public int ticks;
    public float farthest;

    [Simulate]
    void Roll()
    {
        ticks += 1;
        var body = GetComponent<PurrRigidbody>();
        if (ticks > 1)
            farthest = Mathf.Max(farthest, (load.transform.position - load.position).magnitude);
        body.MovePosition(body.position + new Vector3(0.1f, 0, 0));
        load.MovePosition(load.position + new Vector3(0.1f, 0, 0));
        if (ticks == 60)
            Debug.Log($\"load: off {farthest > 0.001f}\");
    }
}
")
# The arm turns a quarter, which takes the fist from the runner's x to its y; and the runner turns around, so what was a
# meter to its right is to its left. The fist's own y, turned, is the runner's -x, and flipped, the world's x
script(Runner ${RUNNER} "public class Runner : SimulatedIdentity
{
    public Transform arm;
    public Collider2D fist;
    public int ticks;

    [Simulate]
    void Run()
    {
        ticks += 1;
        if (ticks == 10)
            transform.localScale = new Vector3(-1, 1, 1);
        if (ticks == 20)
            Debug.Log($\"fist flipped: is {Met(-2, 0)} was {Met(2, 0)}\");
        if (ticks == 30)
            arm.localRotation = Quaternion.Euler(0, 0, 90);
        if (ticks == 40)
            Debug.Log($\"fist turned: is {Met(0, 2)} was {Met(-2, 0)}\");
        if (ticks == 50)
            fist.offset = new Vector2(0, 1);
        if (ticks == 60)
            Debug.Log($\"fist offset: is {Met(1, 2)} was {Met(0, 2)}\");
    }

    bool Met(float x, float y)
    {
        return Physics2D.OverlapPoint(new Vector2(x, y)) != null;
    }
}
")

# What a ray down meets, how high; and what a crate of 2 kg goes at after a push of 4: 2, however large it is
script(Grower ${GROWER} "public class Grower : SimulatedIdentity
{
    public Transform crate, ball, pill, lying, wall, flipped, man, crate2D, disc, pill2D, edge;
    public PurrRigidbody pushed;
    public PurrRigidbody2D pushed2D;
    public int ticks;

    [Simulate]
    void Grow()
    {
        ticks += 1;
        if (ticks == 5)
            Said(\"at 1\");
        if (ticks == 6)
            Size(new Vector3(2, 3, 1));
        if (ticks == 15)
            Said(\"at 2 3 1\");
        if (ticks == 16)
            Size(new Vector3(-2, 1, 1));
        if (ticks == 25)
            Said(\"at -2 1 1\");
        if (ticks == 26)
            Size(Vector3.zero);
        if (ticks == 35)
            Said(\"at 0\");
        if (ticks == 36)
            Size(Vector3.one);
        if (ticks == 45)
        {
            Said(\"back at 1\");
            pushed.transform.localScale = new Vector3(3, 3, 3);
            pushed2D.transform.localScale = new Vector3(3, 3, 1);
        }
        if (ticks == 50)
        {
            pushed.AddForce(new Vector3(4, 0, 0), ForceMode.Impulse);
            pushed2D.AddForce(new Vector2(4, 0), ForceMode2D.Impulse);
        }
        if (ticks == 55)
            Debug.Log($\"pushed: {pushed.linearVelocity.x:0.00} and {pushed2D.linearVelocity.x:0.00}\");
    }

    void Size(Vector3 scale)
    {
        crate.localScale = scale;
        ball.localScale = scale;
        pill.localScale = scale;
        lying.localScale = scale;
        wall.localScale = scale;
        flipped.localScale = scale;
        man.localScale = scale;
        crate2D.localScale = scale;
        disc.localScale = scale;
        pill2D.localScale = scale;
        edge.localScale = scale;
    }

    void Said(string when)
    {
        Debug.Log($\"{when}: crate {Top(100, 0.9f)} {Top(100, -0.9f)} ball {Top(110, 0)} pill {Top(120, 0)} {Top(120, 0.9f)} lying {Top(130, 0)} {Top(130, 0.7f)}\");
        Debug.Log($\"{when}: wall {Top(140, 0.9f)} board {Top(150 + flipped.localScale.x, -1.2f)} {Top(150 + flipped.localScale.x, 1.2f)} man {Top(160, 0)}\");
        Debug.Log($\"{when}: 2D crate {Top2D(100, 0.9f)} disc {Top2D(110, 0)} pill {Top2D(120, 0)} edge {Top2D(130, 0.9f)}\");
    }

    string Top(float x, float beside)
    {
        return Physics.Raycast(new Vector3(x + beside, 50, 200), Vector3.down, out var hit, 60f) ? $\"{hit.point.y:0.00}\" : \"none\";
    }

    string Top2D(float x, float beside)
    {
        var hit = Physics2D.Raycast(new Vector2(x + beside, 50), Vector2.down, 60f);
        return hit.collider != null ? $\"{hit.point.y:0.00}\" : \"none\";
    }
}
")

# An object of a scene or a prefab, added to `yaml`: its Transform's fileID is its own and one more, its components'
# from there on, each its class number and its text with its GameObject's line left out
set(turn "{x: 0, y: 0, z: 0, w: 1}")
set(size "{x: 1, y: 1, z: 1}")
function(object id name parent position kids)
    set(text "--- !u!1 &${id}\nGameObject:\n  m_Component:\n")
    math(EXPR transform "${id} + 1")
    string(APPEND text "  - component: {fileID: ${transform}}\n")
    set(documents "")
    set(next ${transform})
    foreach(component IN LISTS ARGN)
        math(EXPR next "${next} + 1")
        string(APPEND text "  - component: {fileID: ${next}}\n")
        string(REPLACE "@ID" "${next}" component "${component}")
        string(REPLACE "@OBJECT" "  m_GameObject: {fileID: ${id}}\n" component "${component}")
        string(APPEND documents "${component}")
    endforeach()
    string(APPEND text "  m_Layer: 0\n  m_Name: ${name}\n  m_TagString: Untagged\n  m_IsActive: 1\n--- !u!4 &${transform}\nTransform:\n"
        "  m_GameObject: {fileID: ${id}}\n  m_LocalRotation: ${turn}\n  m_LocalPosition: ${position}\n"
        "  m_LocalScale: ${size}\n  m_Children:")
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
set(BODY "${TWIN}f8e2000234d74842ac12187a75f5c70d, type: 3}\n  m_Mass: 1\n  m_UseGravity: 0\n  m_IsKinematic: 1\n")
set(BODY_2D "${TWIN}82bcb3f7a75f468da94d804f0c34d8e4, type: 3}\n  m_BodyType: 1\n  m_Simulated: 1\n")
function(box out size)
    set(${out} "--- !u!65 &@ID\nBoxCollider:\n@OBJECT  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Size: ${size}\n  m_Center: {x: 0, y: 0, z: 0}\n" PARENT_SCOPE)
endfunction()
box(BLADE "{x: 0.5, y: 0.5, z: 2}")
box(CUBE "{x: 1, y: 1, z: 1}")
set(FIST "--- !u!61 &@ID\nBoxCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 0.5, y: 0.5}\n")

set(yaml "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n")
object(1000 Skater 0 "{x: 0, y: 0, z: 0}" "1100" "${BODY}" "${TWIN}${SKATER}, type: 3}\n  blade: {fileID: 1101}\n  scale: 1\n")
object(1100 Blade 1000 "{x: 0, y: 0, z: 1}" "" "${BLADE}")
file(WRITE "${PROJECT}/Assets/Skater.prefab" "${yaml}")
file(WRITE "${PROJECT}/Assets/Skater.prefab.meta" "fileFormatVersion: 2\nguid: ${SPAWNED}\n")
set(skater "${yaml}")
set(yaml "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n")
set(size "{x: 0, y: 0, z: 0}")
object(1000 Puff 0 "{x: 0, y: 0, z: 0}" "" "${BODY}" "${TWIN}${PUFF}, type: 3}\n" "${CUBE}")
set(size "{x: 1, y: 1, z: 1}")
file(WRITE "${PROJECT}/Assets/Puff.prefab" "${yaml}")
file(WRITE "${PROJECT}/Assets/Puff.prefab.meta" "fileFormatVersion: 2\nguid: ${PUFFED}\n")
set(yaml "${skater}")

object(2000 Lever 0 "{x: 0, y: 0, z: 40}" "" "${TWIN}${LEVER}, type: 3}\n  wall: {fileID: 2101}\n  prefab: {fileID: 1003, guid: ${SPAWNED}, type: 3}\n  puff: {fileID: 1003, guid: ${PUFFED}, type: 3}\n")
object(2100 Wall 0 "{x: 20, y: 0, z: 0}" "" "${CUBE}")
object(3000 Cart 0 "{x: 0, y: 0, z: -40}" "3100" "${BODY}" "${TWIN}${CART}, type: 3}\n  load: {fileID: 3102}\n" "${CUBE}")
object(3100 Load 3000 "{x: 0, y: 2, z: 0}" "" "${BODY}" "${CUBE}")
object(4000 Runner 0 "{x: 0, y: 0, z: 0}" "4100" "${BODY_2D}" "${TWIN}${RUNNER}, type: 3}\n  arm: {fileID: 4101}\n  fist: {fileID: 4202}\n")
object(4100 Arm 4000 "{x: 0, y: 0, z: 0}" "4200")
object(4200 Fist 4100 "{x: 2, y: 0, z: 0}" "" "${FIST}")
set(fields "")
set(id 6000)
function(grown name position)
    object(${id} Grown_${name} 0 "${position}" "" ${ARGN})
    math(EXPR transform "${id} + 1")
    math(EXPR id "${id} + 100")
    set(id ${id} PARENT_SCOPE)
    set(yaml "${yaml}" PARENT_SCOPE)
    set(fields "${fields}  ${name}: {fileID: ${transform}}\n" PARENT_SCOPE)
endfunction()
grown(crate "{x: 100, y: 0, z: 200}" "${BODY}" "${CUBE}")
grown(ball "{x: 110, y: 0, z: 200}" "${BODY}" "--- !u!135 &@ID\nSphereCollider:\n@OBJECT  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Radius: 0.5\n  m_Center: {x: 0, y: 1, z: 0}\n")
foreach(pill IN ITEMS "pill 120 1" "lying 130 2")
    separate_arguments(pill)
    list(GET pill 0 name)
    list(GET pill 1 x)
    list(GET pill 2 along)
    grown(${name} "{x: ${x}, y: 0, z: 200}" "${BODY}" "--- !u!136 &@ID\nCapsuleCollider:\n@OBJECT  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Radius: 0.5\n  m_Height: 2\n  m_Direction: ${along}\n  m_Center: {x: 0, y: 0, z: 0}\n")
endforeach()
grown(wall "{x: 140, y: 0, z: 200}" "${CUBE}")
grown(man "{x: 160, y: 0, z: 200}" "--- !u!143 &@ID\nCharacterController:\n@OBJECT  m_Enabled: 1\n  m_Height: 2\n  m_Radius: 0.5\n  m_SlopeLimit: 45\n  m_StepOffset: 0.3\n  m_SkinWidth: 0.08\n  m_MinMoveDistance: 0.001\n  m_Center: {x: 0, y: 1, z: 0}\n")
grown(crate2D "{x: 100, y: 0, z: 0}" "${BODY_2D}" "--- !u!61 &@ID\nBoxCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n")
grown(disc "{x: 110, y: 0, z: 0}" "${BODY_2D}" "--- !u!58 &@ID\nCircleCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 1}\n  m_Radius: 0.5\n")
grown(pill2D "{x: 120, y: 0, z: 0}" "${BODY_2D}" "--- !u!70 &@ID\nCapsuleCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 2}\n  m_Direction: 0\n")
grown(edge "{x: 130, y: 0, z: 0}" "--- !u!68 &@ID\nEdgeCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 1}\n  m_EdgeRadius: 0\n  m_Points:\n  - {x: -0.5, y: 0}\n  - {x: 0.5, y: 0}\n")
box(PLANK "{x: 4, y: 0.2, z: 0.2}")
object(8000 Flipped 0 "{x: 150, y: 0, z: 200}" "8100" "${BODY}")
set(turn "{x: 0, y: 0, z: 0.25881905, w: 0.9659258}")
object(8100 Board 8000 "{x: 1, y: 0, z: 0}" "" "${PLANK}")
set(turn "{x: 0, y: 0, z: 0, w: 1}")
object(8200 Pushed 0 "{x: 0, y: 0, z: 300}" "" "${TWIN}f8e2000234d74842ac12187a75f5c70d, type: 3}\n  m_Mass: 2\n  m_UseGravity: 0\n  m_IsKinematic: 0\n  m_LinearDamping: 0\n" "${CUBE}")
object(8300 Pushed2D 0 "{x: 0, y: 300, z: 0}" "" "${TWIN}82bcb3f7a75f468da94d804f0c34d8e4, type: 3}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 2\n  m_GravityScale: 0\n  m_LinearDamping: 0\n" "${FIST}")
set(SHELF "--- !u!61 &@ID\nBoxCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: 0\n  m_UsedByEffector: 1\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 2, y: 0.5}\n"
    "--- !u!251 &@ID\nPlatformEffector2D:\n@OBJECT  m_Enabled: 1\n  m_UseColliderMask: 0\n  m_RotationalOffset: 0\n  m_UseOneWay: 1\n  m_UseOneWayGrouping: 0\n  m_SurfaceArc: 180\n")
foreach(raft IN ITEMS "8400 Raft 200 dropped" "8700 Still 210 held")
    separate_arguments(raft)
    list(GET raft 0 id)
    list(GET raft 1 name)
    list(GET raft 2 x)
    list(GET raft 3 ball)
    math(EXPR shelf "${id} + 100")
    math(EXPR loose "${id} + 200")

    set(its "${BODY_2D}")
    if(name STREQUAL "Raft")
        list(APPEND its "${TWIN}${RAFT}, type: 3}\n  shelf: {fileID: 8501}\n  dropped: {fileID: 8602}\n  held: {fileID: 8902}\n")
    endif()
    object(${id} ${name} 0 "{x: ${x}, y: 0, z: 0}" "${shelf}" ${its})
    object(${shelf} Shelf ${id} "{x: 0, y: 0, z: 0}" "" ${SHELF})
    object(${loose} Loose 0 "{x: ${x}, y: 1, z: 0}" "" "${TWIN}82bcb3f7a75f468da94d804f0c34d8e4, type: 3}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 1\n  m_GravityScale: 1\n  m_LinearDamping: 0\n" "${FIST}")
endforeach()
object(9000 Grower 0 "{x: 0, y: 0, z: 0}" "" "${TWIN}${GROWER}, type: 3}\n${fields}  flipped: {fileID: 8001}\n  pushed: {fileID: 8202}\n  pushed2D: {fileID: 8302}\n")
file(WRITE "${PROJECT}/Assets/Rink.unity" "${yaml}")
file(WRITE "${PROJECT}/Assets/Rink.unity.meta" "fileFormatVersion: 2\nguid: ${RINK}\n")
file(WRITE "${PROJECT}/ProjectSettings/EditorBuildSettings.asset" "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1045 &1\n"
    "EditorBuildSettings:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Scenes:\n  - enabled: 1\n    path: Assets/Rink.unity\n    guid: ${RINK}\n")
file(WRITE "${PROJECT}/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
file(WRITE "${PROJECT}/Assets/purr.packages" "\"${SOURCE}/packages/box3d\"\n\"${SOURCE}/packages/box2d\"\n")

# What the project's game says in 90 ticks, into `said`
function(play)
    file(MAKE_DIRECTORY "${PROJECT}/Library/Purr/csharp")
    execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${PROJECT}/Assets/Scripts" --assembly Assembly-CSharp
            --project "${PROJECT}" -o "${PROJECT}/Library/Purr/csharp/Assembly-CSharp.purr"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr-cs didn't lower the project's C# (${code}):\n${out}${err}")
    endif()
    execute_process(COMMAND "${PURR}" run Assets --assets Assets --frames 90 WORKING_DIRECTORY "${PROJECT}"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr run failed (${code}):\n${out}${err}")
    endif()
    string(REGEX REPLACE "[^\n]*compiled \\[[^\n]*\n" "" said "${out}${err}")
    set(said "${said}" PARENT_SCOPE)
endfunction()
play()
foreach(line IN ITEMS "skater 1: is true long true across false was false" "skater 2: is true long true across false was false"
        "puff at 4: false" "puff at 60: true" "shelves: dropped true held true"
        "wall: is true was false" "load: off false" "fist flipped: is true was false" "fist turned: is true was false"
        "fist offset: is true was false"
        "at 1: crate none none ball 1.50 pill 1.00 none lying 0.50 none"
        "at 1: wall none board -0.58 0.81 man 2.00"
        "at 1: 2D crate none disc 1.50 pill 1.00 edge none"
        "at 2 3 1: crate 1.50 1.50 ball 4.50 pill 3.00 2.44 lying 1.50 1.33"
        "at 2 3 1: wall 1.50 board -0.38 1.01 man 6.00"
        "at 2 3 1: 2D crate 1.50 disc 4.50 pill 3.00 edge 3.00"
        "at -2 1 1: crate 0.50 0.50 ball 2.00 pill 1.00 0.44 lying 1.00 0.71"
        "at -2 1 1: wall 0.50 board 0.84 -0.55 man 2.00"
        "at -2 1 1: 2D crate 0.50 disc 2.00 pill 1.00 edge 1.00"
        "at 0: crate none none ball 0.00 pill 0.00 none lying 0.00 none"
        "at 0: wall none board none none man 0.00"
        "at 0: 2D crate none disc 0.00 pill 0.00 edge none"
        "back at 1: crate none none ball 1.50 pill 1.00 none lying 0.50 none"
        "back at 1: wall none board -0.58 0.81 man 2.00"
        "back at 1: 2D crate none disc 1.50 pill 1.00 edge none"
        "pushed: 2.00 and 2.00")
    string(FIND "${said}" "${line}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "no \"${line}\":\n${said}")
    endif()
endforeach()
string(FIND "${said}" "names no object" at)
if(NOT at EQUAL -1)
    message(FATAL_ERROR "a field's object isn't in the match:\n${said}")
endif()

# A game whose code sizes objects and moves none, whose packages have what sizes them alone
file(REMOVE_RECURSE "${PROJECT}/Assets/Scripts" "${PROJECT}/Library")
file(REMOVE "${PROJECT}/Assets/Skater.prefab" "${PROJECT}/Assets/Skater.prefab.meta" "${PROJECT}/Assets/Puff.prefab" "${PROJECT}/Assets/Puff.prefab.meta")
script(Swell ${GROWER} "public class Swell : SimulatedIdentity
{
    public Transform crate;
    public int ticks;

    [Simulate]
    void Grow()
    {
        ticks += 1;
        if (ticks == 10)
            crate.localScale = new Vector3(4, 4, 1);
        if (ticks == 10)
            transform.localScale = new Vector3(4, 4, 1);
        if (ticks == 20)
            Debug.Log($\"swelled: {Physics2D.OverlapPoint(new Vector2(1.9f, 0)) != null} {Physics.Raycast(new Vector3(11.9f, 5, 0), Vector3.down, 10f)}\");
    }
}
")
set(yaml "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n")
object(1000 Swell 0 "{x: 10, y: 0, z: 0}" "" "${TWIN}${GROWER}, type: 3}\n  crate: {fileID: 1101}\n" "${CUBE}")
object(1100 Crate 0 "{x: 0, y: 0, z: 0}" "" "${BODY_2D}" "--- !u!61 &@ID\nBoxCollider2D:\n@OBJECT  m_Enabled: 1\n  m_Density: 1\n  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n")
file(WRITE "${PROJECT}/Assets/Rink.unity" "${yaml}")
play()
string(FIND "${said}" "swelled: true true" at)
if(at EQUAL -1)
    message(FATAL_ERROR "a game that only sizes objects doesn't size their colliders:\n${said}")
endif()
