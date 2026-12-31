# From C# to a compiled game, as a Unity project has it (tests/unity_identities/project). The project's own C# is
# lowered here by the real lowering (purr-cs, built as purr_csharp builds it), each assembly given the name and the
# project's folder Unity's compile gives the analyzer, so a class's file is named as Unity names it (Assets/...,
# Packages/<package>/...); its facts and its Purr go where Unity's compile puts them (Library/Purr/csharp/); then the
# bake reads them with the prefabs and scenes Unity saved from that C#, and purr schedule --assets compiles the whole:
# every value the bake wrote goes into the type the lowering gave its field, or this fails.
#
# The facts and the Purr the fixture keeps (what the bake's own tests read, where there is no dotnet) are what the
# lowering writes, byte for byte: a difference fails here, so neither can change without the other. Unity 6000.0.85f2
# and 6000.6.3f1 wrote the same bytes when they compiled this C# with the analyzer. Refs' are written by hand
# (project/Assets/Refs/Links.cs says why), and so stay as the fixture has them.
#
# Then the project whose objects are wrong (tests/unity_identities/faults). Its C# is refused by the lowering itself
# since the lowering says what Unity requires of a script's file and which of Unity.Mathematics' types Purr lacks
# (PCS0526 for a simulated class that is not its file's script class or is declared inside another, PCS0300 for a
# bool3): that refusal is held here, at each C# line. So the facts that project keeps are no lowering's any more:
# they are as the lowering wrote them before those refusals, kept by hand like Refs', and the command fails with
# what the bake says of them.
#
#   cmake -DDOTNET=<dotnet> -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_csharp_test.cmake
#
# With -DUPDATE=1 the fixture's facts and Purr are written from what the lowering gives, in place of the comparison:
# after a change to the lowering or to the fixture's C#, to read the difference before keeping it.

set(FIXTURE "${SOURCE}/compiler/cli/tests/unity_identities")
file(REMOVE_RECURSE "${WORK}/project" "${WORK}/faults" "${WORK}/faults-lowered")
execute_process(COMMAND "${DOTNET}" build "${SOURCE}/compiler/csharp/Cli" -c Release -o "${WORK}/purr-cs" --nologo -v q
    RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT built EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't build:\n${said}")
endif()

# Lowers the C# under `folder` of the copy of `project` as the assembly `assembly`, into the copy's
# Library/Purr/csharp, and holds what the fixture keeps of it to that.
function(lower project assembly folder)
    set(lowered "${WORK}/${project}/Library/Purr/csharp")
    file(REMOVE "${lowered}/${assembly}.purr" "${lowered}/${assembly}.identities.json")
    execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/${project}/${folder}" --assembly "${assembly}"
            --project "${WORK}/${project}" -o "${lowered}/${assembly}.purr"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr-cs didn't lower ${project}'s ${folder} (${code}):\n${out}${err}")
    endif()
    foreach(file IN ITEMS "${assembly}.purr" "${assembly}.identities.json")
        set(kept "${FIXTURE}/${project}/Library/Purr/csharp/${file}")
        if(UPDATE)
            file(COPY_FILE "${lowered}/${file}" "${kept}")
            continue()
        endif()
        execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${lowered}/${file}" "${kept}" RESULT_VARIABLE differs)
        if(NOT differs EQUAL 0)
            message(FATAL_ERROR "${kept} isn't what the lowering writes of ${project}'s ${folder} now, which is "
                "${lowered}/${file}. If the change is meant, run this script with -DUPDATE=1 and read the difference.")
        endif()
    endforeach()
endfunction()

file(COPY "${FIXTURE}/project/" DESTINATION "${WORK}/project")
file(WRITE "${WORK}/project/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
lower(project Assembly-CSharp Assets/Scripts)
lower(project Units Packages/com.game.units/Runtime)
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/project"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) over the lowered C#:\n${out}${err}")
endif()
# The classes' methods are the game's systems and commands, and Unity's scenes its scenes
foreach(text IN ITEMS "Game.Enemy_Chase  (per entity)" "reads Health, Time" "writes Transform, Game.Enemy"
        "Units.Turret_Aim  (per entity)" "Game.Enemy_Poison: Game.Enemy_Poison" "Game.Enemy_Heal: Game.Enemy_Heal"
        "EarlySpawned: UnityEngine.FillLevel, UnityEngine.FillRenames")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should have '${text}', and is:\n${out}")
    endif()
endforeach()

# Refs' fields typed GameObject and Transform are the lowering's own: a field of an identity typed so, which the
# simulation's code names, is an entity. Its C# is lowered here with a class
# that names them, into a folder of its own, and each such field's fact and shape is held to what the fixture's
# facts say of it, which is what the bake reads. (Refs' three MonoBehaviour fields stand for fields of another
# assembly's classes, which the lowering can't know from that type: those stay by hand, and so does the file.)
file(REMOVE_RECURSE "${WORK}/refs")
file(COPY "${FIXTURE}/project/Assets/Refs/" DESTINATION "${WORK}/refs/Assets/Refs")
file(WRITE "${WORK}/refs/Assets/Refs/Names.cs" "using PurrNet.Cheetah;
namespace Game
{
    public class Names : SimulatedIdentity
    {
        public Links links;
        public Spawner spawner;
        public int there;

        [Simulate]
        void Count()
        {
            there = links.objects.Count;
            if (links.childObject != null) there += 1;
            if (links.aTransform != null) there += 1;
            if (links.nullObject != null) there += 1;
            if (spawner.home != null) there += 1;
        }
    }
}
")
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/refs/Assets/Refs" --assembly Refs
        --project "${WORK}/refs" -o "${WORK}/refs/Refs.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't lower Refs' C# with a class that names its objects (${code}):\n${out}${err}")
endif()
file(READ "${WORK}/refs/Refs.identities.json" lowered)
file(READ "${FIXTURE}/project/Library/Purr/csharp/Refs.identities.json" kept)

# What a file of facts says of `class`'s field `field`: its kind and its shape, a list's with its elements'
function(fact_of facts class field out)
    set(said "none")
    string(JSON count LENGTH "${facts}" identities)
    math(EXPR last "${count} - 1")
    foreach(i RANGE ${last})
        string(JSON name GET "${facts}" identities ${i} name)
        if(NOT name STREQUAL class)
            continue()
        endif()
        string(JSON fields LENGTH "${facts}" identities ${i} fields)
        math(EXPR last_field "${fields} - 1")
        foreach(k RANGE ${last_field})
            string(JSON key GET "${facts}" identities ${i} fields ${k} key)
            if(NOT key STREQUAL field)
                continue()
            endif()
            string(JSON kind GET "${facts}" identities ${i} fields ${k} kind)
            string(JSON shape ERROR_VARIABLE none GET "${facts}" identities ${i} fields ${k} shape)
            set(said "${kind}")
            if(NOT none)
                string(JSON whole GET "${facts}" shapes ${shape})
                string(JSON form GET "${whole}" form)
                string(JSON type GET "${whole}" type)
                string(JSON of ERROR_VARIABLE none GET "${whole}" of)
                string(APPEND said " ${form} ${type} of=${of}")
                string(JSON element ERROR_VARIABLE none GET "${whole}" element)
                if(NOT none)
                    string(JSON inner GET "${facts}" shapes ${element})
                    string(JSON form GET "${inner}" form)
                    string(JSON type GET "${inner}" type)
                    string(JSON of ERROR_VARIABLE none GET "${inner}" of)
                    string(APPEND said " [${form} ${type} of=${of}]")
                endif()
            endif()
        endforeach()
    endforeach()
    set(${out} "${said}" PARENT_SCOPE)
endfunction()

foreach(named IN ITEMS "Game.Links childObject" "Game.Links aTransform" "Game.Links objects" "Game.Links nullObject" "Game.Spawner home")
    string(REPLACE " " ";" named "${named}")
    list(GET named 0 class)
    list(GET named 1 field)
    fact_of("${lowered}" "${class}" "${field}" now)
    fact_of("${kept}" "${class}" "${field}" then)
    if(NOT now STREQUAL then OR NOT now MATCHES "^state (entity Entity|list List<Entity>)")
        message(FATAL_ERROR "${class}.${field}: the lowering says '${now}' of it, and the fixture's facts, which the "
            "bake reads, say '${then}'. A GameObject or a Transform the simulation's code names is an entity.")
    endif()
endforeach()
# ...and one no code of the simulation's names is Unity's own, no part of the component
file(REMOVE "${WORK}/refs/Assets/Refs/Names.cs")
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/refs/Assets/Refs" --assembly Refs
        --project "${WORK}/refs" -o "${WORK}/refs/Refs.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
file(READ "${WORK}/refs/Refs.identities.json" lowered)
fact_of("${lowered}" "Game.Spawner" "home" now)
if(NOT code EQUAL 0 OR NOT now STREQUAL "unity")
    message(FATAL_ERROR "Game.Spawner.home, which no code names, should be Unity's own ('unity'), and the lowering "
        "says '${now}' (${code}):\n${out}${err}")
endif()

# A search that takes the objects that are off too says so in the facts ("findsOff"), for the bake to keep the ones saved
# off in the match (unity_referenced.inc); one that leaves them out doesn't, nor does one Unity's side makes
foreach(search IN ITEMS "ON=GetComponentsInChildren<Names>(true).Length" "ON=FindObjectsByType<Names>(FindObjectsInactive.Include, FindObjectsSortMode.None).Length"
        "OFF=GetComponentsInChildren<Names>().Length" "OFF=FindObjectsByType<Names>(FindObjectsInactive.Exclude, FindObjectsSortMode.None).Length")
    string(REGEX MATCH "^(ON|OFF)=(.*)$" matched "${search}")
    set(wanted "${CMAKE_MATCH_1}")
    file(WRITE "${WORK}/refs/Assets/Refs/Names.cs" "using PurrNet.Cheetah;
using UnityEngine;
namespace Game
{
    public class Names : SimulatedIdentity
    {
        public int there;

        [Simulate]
        void Count() => there = ${CMAKE_MATCH_2};

        void Update() => Debug.Log(FindObjectsByType<Names>(FindObjectsInactive.Include, FindObjectsSortMode.None).Length);
    }
}
")
    execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/refs/Assets/Refs" --assembly Refs
            --project "${WORK}/refs" -o "${WORK}/refs/Refs.purr"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    file(READ "${WORK}/refs/Refs.identities.json" lowered)
    string(JSON finds ERROR_VARIABLE none GET "${lowered}" findsOff)
    if(NOT code EQUAL 0 OR (wanted STREQUAL ON AND NOT finds STREQUAL ON) OR (wanted STREQUAL OFF AND none STREQUAL NOTFOUND))
        message(FATAL_ERROR "The facts of '${search}' should have findsOff only where it is ON, and have '${finds}' (${code}):\n${out}${err}")
    endif()
endforeach()

# Tags. Two assemblies of a project name one tag, and neither
# declares its component: in a project the bake does, once, from what every assembly's facts name, in the Purr it
# writes for the scenes and prefabs. So each assembly's Purr has no declaration, its facts list its tags, and the
# whole compiles: declared by both it would be declared twice, and by neither not at all. A copy of the project,
# with a class added to each assembly and the enemy's prefab saved under the tag.
file(REMOVE_RECURSE "${WORK}/tags")
file(COPY "${FIXTURE}/project/" DESTINATION "${WORK}/tags")
file(WRITE "${WORK}/tags/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
file(WRITE "${WORK}/tags/Assets/Scripts/Tagged.cs" "using PurrNet.Cheetah;
using UnityEngine;
namespace Game
{
    public class Tagged : SimulatedIdentity
    {
        public int enemies;
        public int hits;

        [Simulate]
        void Count()
        {
            if (CompareTag(\"Enemy\")) hits++;
            if (hits > 3) tag = \"Dead\";
            enemies = GameObject.FindGameObjectsWithTag(\"Enemy\").Length;
        }
    }
}
")
file(WRITE "${WORK}/tags/Packages/com.game.units/Runtime/Seeker.cs" "using PurrNet.Cheetah;
using UnityEngine;
namespace Units
{
    public class Seeker : SimulatedIdentity
    {
        public GameObject target;
        public bool found;

        [Simulate]
        void Seek()
        {
            target = GameObject.FindWithTag(\"Enemy\");
            found = target != null && !target.CompareTag(\"Player 1\");
        }
    }
}
")
# What Unity writes beside a script: the GUID objects would name it by (no object here has either class)
file(WRITE "${WORK}/tags/Assets/Scripts/Tagged.cs.meta" "fileFormatVersion: 2\nguid: 7a66ed00000000000000000000000001\n")
file(WRITE "${WORK}/tags/Packages/com.game.units/Runtime/Seeker.cs.meta" "fileFormatVersion: 2\nguid: 7a66ed00000000000000000000000002\n")
file(READ "${WORK}/tags/Assets/Enemy.prefab" prefab)
string(REPLACE "m_Name: Enemy\n  m_TagString: Untagged" "m_Name: Enemy\n  m_TagString: Enemy" tagged "${prefab}")
if(tagged STREQUAL prefab)
    message(FATAL_ERROR "the fixture's Enemy.prefab no longer has its root's name and tag as this test looks for them")
endif()
file(WRITE "${WORK}/tags/Assets/Enemy.prefab" "${tagged}")
# ...and the unit's under the tag the code gives, whose component is kept in the row ([Sparse]): a prefab's entity is
# made with one of those as with any other
file(READ "${WORK}/tags/Assets/Unit.prefab" prefab)
string(REPLACE "m_Name: Unit\n  m_TagString: Untagged" "m_Name: Unit\n  m_TagString: Dead" tagged "${prefab}")
if(tagged STREQUAL prefab)
    message(FATAL_ERROR "the fixture's Unit.prefab no longer has its root's name and tag as this test looks for them")
endif()
file(WRITE "${WORK}/tags/Assets/Unit.prefab" "${tagged}")
foreach(assembly IN ITEMS "Assembly-CSharp=Assets/Scripts" "Units=Packages/com.game.units/Runtime")
    string(REPLACE "=" ";" assembly "${assembly}")
    list(GET assembly 0 name)
    list(GET assembly 1 folder)
    set(lowered "${WORK}/tags/Library/Purr/csharp")
    execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/tags/${folder}" --assembly "${name}"
            --project "${WORK}/tags" -o "${lowered}/${name}.purr"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr-cs didn't lower the tags project's ${folder} (${code}):\n${out}${err}")
    endif()
    file(READ "${lowered}/${name}.purr" purr)
    file(READ "${lowered}/${name}.identities.json" facts)
    string(FIND "${purr}" "namespace UnityEngine.Tags" declared)
    string(FIND "${purr}" "UnityEngine.Tags.Enemy" used)
    string(FIND "${facts}" "{ \"tag\": \"Enemy\", \"component\": \"UnityEngine.Tags.Enemy\"" named)
    if(NOT declared EQUAL -1 OR used EQUAL -1 OR named EQUAL -1)
        message(FATAL_ERROR "${name}'s Purr should name UnityEngine.Tags.Enemy and declare no tag (in a project the "
            "bake declares them), and its facts should list the tag. The Purr:\n${purr}\nThe facts:\n${facts}")
    endif()
endforeach()
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/tags"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) over two assemblies that name one tag:\n${out}${err}")
endif()
# Each assembly's method asks for the one component, and the one that sets a tag writes through the function the
# bake declared for it
foreach(text IN ITEMS "Game.Tagged_Count  (per entity)" "Units.Seeker_Seek  (per entity)" "UnityEngine.Tags.Enemy"
        "UnityEngine.Tags.Player_00201")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule of the tags project should have '${text}', and is:\n${out}")
    endif()
endforeach()
# A [ViewCall] of another assembly's: Units declares one on a class and a static one, and
# Assembly-CSharp, which references Units as an .asmdef's assembly is referenced, calls both from its simulated code.
# The event sent is the caller's own (PurrShown_<its assembly>...), its number the method's, which the caller works
# out from the method's metadata and Units from its source: the two are held to be one here, since Units' generated
# part plays a line by that number. Then the whole project compiles, each assembly's made events beside the other's.
file(REMOVE_RECURSE "${WORK}/viewcalls")
file(COPY "${FIXTURE}/project/" DESTINATION "${WORK}/viewcalls")
file(WRITE "${WORK}/viewcalls/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
file(WRITE "${WORK}/viewcalls/Packages/com.game.units/Runtime/Bell.cs" "using PurrNet.Cheetah;
using UnityEngine;
namespace Units
{
    public partial class Bell : SimulatedIdentity
    {
        public int rung;
        public AudioSource sound;

        [ViewCall]
        public void Chime(float volume, int times = 2, string by = \"nobody\") => sound.volume = volume * times;

        [ViewCall, Verified]
        public void Crack() => sound.Stop();

        [Simulate]
        void Swing() => rung++;
    }

    public static partial class Tower
    {
        public static int tolls;

        [ViewCall]
        public static void Toll(int times, string by) => tolls += times;
    }
}
")
file(WRITE "${WORK}/viewcalls/Assets/Scripts/Ringer.cs" "using PurrNet.Cheetah;
namespace Game
{
    public partial class Ringer : SimulatedIdentity
    {
        public Units.Bell bell;
        public int pulls;

        [Simulate]
        void Pull()
        {
            pulls++;
            if (pulls == 5) Units.Tower.Toll(pulls, \"the ringer\");
            if (bell == null) return;
            if (pulls == 2) bell.Chime(0.5f);
            if (pulls == 3) bell.Chime(1f, by: \"the ringer\");
            if (pulls == 4) bell.Crack();
        }
    }
}
")
file(WRITE "${WORK}/viewcalls/Packages/com.game.units/Runtime/Bell.cs.meta" "fileFormatVersion: 2\nguid: 7a66ed00000000000000000000000003\n")
file(WRITE "${WORK}/viewcalls/Assets/Scripts/Ringer.cs.meta" "fileFormatVersion: 2\nguid: 7a66ed00000000000000000000000004\n")
set(lowered "${WORK}/viewcalls/Library/Purr/csharp")
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/viewcalls/Packages/com.game.units/Runtime" --assembly Units
        --project "${WORK}/viewcalls" -o "${lowered}/Units.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't lower the [ViewCall] project's Units (${code}):\n${out}${err}")
endif()
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/viewcalls/Assets/Scripts" --assembly Assembly-CSharp
        --reference "Units=${WORK}/viewcalls/Packages/com.game.units/Runtime"
        --project "${WORK}/viewcalls" -o "${lowered}/Assembly-CSharp.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't lower the [ViewCall] project's Assets/Scripts, which calls Units' (${code}):\n${out}${err}")
endif()
file(READ "${lowered}/Assembly-CSharp.purr" purr)
file(READ "${lowered}/Units.identities.json" facts)
# What Units' facts say of each: a class's is one of its "shown", a static one of the file's "viewCalls"
set(chime "")
set(crack "")
string(JSON count LENGTH "${facts}" identities)
math(EXPR last "${count} - 1")
foreach(i RANGE ${last})
    string(JSON name GET "${facts}" identities ${i} name)
    if(NOT name STREQUAL "Units.Bell")
        continue()
    endif()
    string(JSON shown LENGTH "${facts}" identities ${i} shown)
    math(EXPR last_shown "${shown} - 1")
    foreach(k RANGE ${last_shown})
        string(JSON method GET "${facts}" identities ${i} shown ${k} method)
        string(JSON id GET "${facts}" identities ${i} shown ${k} id)
        if(method STREQUAL "Chime")
            set(chime "${id}")
        elseif(method STREQUAL "Crack")
            set(crack "${id}")
        endif()
    endforeach()
endforeach()
string(JSON toll ERROR_VARIABLE none GET "${facts}" viewCalls 0 id)
if(chime STREQUAL "" OR crack STREQUAL "" OR none)
    message(FATAL_ERROR "Units' facts should say Bell's Chime and Crack (\"shown\") and Tower's Toll (\"viewCalls\"), and are:\n${facts}")
endif()
foreach(text IN ITEMS
        "Send(PurrShown_Assembly_CSharp_int_string { line = ${toll}, a0 = ringer.pulls, a1 = \"the ringer\" });"
        "Send(PurrShown_Assembly_CSharp_float_int_string { self = ringer.bell, line = ${chime}, a0 = 0.5, a1 = 2, a2 = \"nobody\" });"
        "Send(PurrShown_Assembly_CSharp_float_int_string { self = ringer.bell, line = ${chime}, a0 = 1.0, a2 = \"the ringer\", a1 = 2 });"
        "Send(PurrShownVerified_Assembly_CSharp { self = ringer.bell, line = ${crack} });")
    string(FIND "${purr}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "Assembly-CSharp's Purr should send '${text}', by the numbers Units' facts give its "
            "[ViewCall] methods, and is:\n${purr}")
    endif()
endforeach()
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/viewcalls"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) over an assembly that calls another's [ViewCall]:\n${out}${err}")
endif()
foreach(text IN ITEMS "Game.Ringer_Pull  (per entity)" "Units.Bell_Swing  (per entity)")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule of the [ViewCall] project should have '${text}', and is:\n${out}")
    endif()
endforeach()
# A class that makes entities from prefabs its fields hold (tests/unity_identities/prefabs: its C# as a Unity
# developer writes it, its prefabs and scene written by hand as Unity writes a reference to a prefab). The lowering
# reads from the lines which fields are prefabs (`Instantiate(enemyPrefab)`), the bake writes each one's value as the
# prefab's Purr name, and the two compile together: a `Prefab<Enemy>` field takes a prefab whose root has an Enemy,
# a `Prefab` any, a list its elements, and a scene's instance one set over its prefab's.
#
# And a part of a prefab that names the prefab's root (Jaw, under Wolf): by its class, by its GameObject and by its
# Transform. The bake writes each as `this.root` in the prefab's text, and as the root's path where a scene has
# an instance; the lowering types the first field by its class (`Entity<Enemy>`) and the others as any entity, and
# the compile holds the root to having the class. A root with another class is the bake's to say, at the part, in
# the C#'s names.
#
# And a class in no namespace on a prefab of its name, the only one that holds it (Player on Player.prefab), which a
# field of another class makes from (Arena's `playerPrefab`): in the prefab's text `Player` is the prefab, so the
# bake writes the root's component as the alias PurrGame.Player.Type, which the compile takes as Player,
# so the Prefab<Player> names the prefab (it was "no prefab has 'Player' at its root, so a Prefab<Player> could name
# none"). Its fields' types have the names of other prefabs too (Weapon, an enum; Shield, a struct) and of what the
# bake itself declares (Source, Tag), and it needs a class named so (Inactive): each is written by its alias.
file(REMOVE_RECURSE "${WORK}/prefabs")
file(COPY "${FIXTURE}/prefabs/" DESTINATION "${WORK}/prefabs")
file(WRITE "${WORK}/prefabs/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
file(MAKE_DIRECTORY "${WORK}/prefabs/Library/Purr/csharp")
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/prefabs/Assets/Scripts" --assembly Assembly-CSharp
        --project "${WORK}/prefabs" -o "${WORK}/prefabs/Library/Purr/csharp/Assembly-CSharp.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr-cs didn't lower the prefabs project's C# (${code}):\n${out}${err}")
endif()
file(READ "${WORK}/prefabs/Library/Purr/csharp/Assembly-CSharp.purr" lowered)
foreach(text IN ITEMS "    Prefab<Player> playerPrefab;" "    Prefab<Enemy> enemyPrefab;" "    Prefab packPrefab;" "    List<Prefab<Enemy>> waves;" "    Entity<Enemy> first;"
        "    Entity<Enemy> owner;" "    Entity body;" "    Entity mount;" "    Entity<Jaw> self;"
        "    Spawn(spawner.enemyPrefab, Transform { localPosition = float3(spawner.made, 0, 0), localRotation = quaternion.identity }, Enemy { hp = 50, leader = spawner.first });")
    string(FIND "${lowered}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the prefabs project's lowered C# should have '${text}', and is:\n${lowered}")
    endif()
endforeach()
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/prefabs"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) over the prefabs project, whose fields the bake wrote "
        "as prefabs' names:\n${out}${err}")
endif()
# The typed field's Spawn makes Wolf alone (its root and its Jaw), and the GameObject's any prefab the game has
foreach(text IN ITEMS "Spawner_Make  (per entity)" "Jaw_Bite  (per entity)" "Spawn(Wolf) (Assembly-CSharp.purr:66): 1 of 2 kept"
        "Spawn(Pack) (Assembly-CSharp.purr:67)" "Spawn(Player) (Assembly-CSharp.purr:8)")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the prefabs project's schedule should have '${text}', and is:\n${out}")
    endif()
endforeach()
string(FIND "${out}" "Spawn(Pack) (Assembly-CSharp.purr:66)" at)
if(NOT at EQUAL -1)
    message(FATAL_ERROR "a Prefab<Enemy> field's Spawn should make no Pack, whose root has no Enemy, and the schedule is:\n${out}")
endif()
# The Inspector against the code: the field the lines hand to Instantiate set to an object of the prefab itself,
# which the bake says at the object, with the field and the C# line that makes an entity from it (the facts' own)
file(READ "${WORK}/prefabs/Assets/Nest.prefab" nest)
string(REPLACE "enemyPrefab: {fileID: 102, guid: f1000000000000000000000000000001, type: 3}" "enemyPrefab: {fileID: 202}"
    wrong "${nest}")
file(WRITE "${WORK}/prefabs/Assets/Nest.prefab" "${wrong}")
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/prefabs"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
set(text "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.enemyPrefab is set to Egg in this prefab, but the code instantiates that field (Assets/Scripts/Spawner.cs:21)")
string(FIND "${err}" "${text}" at)
if(code EQUAL 0 OR at EQUAL -1)
    message(FATAL_ERROR "purr should have failed (${code}) over an object in a field the code spawns from, saying "
        "'${text}', and said:\n${out}${err}")
endif()
file(WRITE "${WORK}/prefabs/Assets/Nest.prefab" "${nest}")
# A part's field typed by a class against a root that has another: Wolf's root given the Spawner's script in place
# of Enemy's, as a script swapped in the Inspector leaves it. Jaw's `owner` still names the root's object, which
# the text would write `this.root` into a field whose entity is said to have an Enemy; the bake says it first, at
# the part and in the C#'s names, in the prefab and in the scene that has an instance of it
file(READ "${WORK}/prefabs/Assets/Enemies/Wolf.prefab" wolf)
string(REPLACE "guid: c1000000000000000000000000000001, type: 3" "guid: c1000000000000000000000000000002, type: 3" wrong "${wolf}")
file(WRITE "${WORK}/prefabs/Assets/Enemies/Wolf.prefab" "${wrong}")
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/prefabs"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
foreach(text IN ITEMS
        "Assets/Enemies/Wolf.prefab: error: Jaw (\"Jaw\")'s Jaw.owner is set to Wolf, which has no Enemy. Add Enemy to Wolf, or set the field to an object that has it"
        "Assets/Yard.unity: error: Jaw (\"Wolf/Jaw\")'s Jaw.owner is set to Wolf, which has no Enemy. Add Enemy to Wolf, or set the field to an object that has it")
    string(FIND "${err}" "${text}" at)
    if(code EQUAL 0 OR at EQUAL -1)
        message(FATAL_ERROR "purr should have failed (${code}) over a part's field of a class its prefab's root hasn't, "
            "saying '${text}', and said:\n${out}${err}")
    endif()
endforeach()
file(WRITE "${WORK}/prefabs/Assets/Enemies/Wolf.prefab" "${wolf}")

file(COPY "${FIXTURE}/faults/" DESTINATION "${WORK}/faults")
file(WRITE "${WORK}/faults/ProjectSettings/ProjectVersion.txt" "m_EditorVersion: 6000.6.3f1\n")
# The lowering refuses this project's C#, each fault at its line, and writes nothing
execute_process(COMMAND "${DOTNET}" "${WORK}/purr-cs/purr-cs.dll" "${WORK}/faults/Assets/Scripts" --assembly Assembly-CSharp
        --project "${WORK}/faults" -o "${WORK}/faults-lowered/Assembly-CSharp.purr"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(code EQUAL 0 OR EXISTS "${WORK}/faults-lowered/Assembly-CSharp.identities.json")
    message(FATAL_ERROR "purr-cs should have refused faults' Assets/Scripts and written no facts (${code}):\n${out}${err}")
endif()
foreach(text IN ITEMS
        "Enemy.cs(19,22): error PCS0526: Move `Inner` to its own file, `Inner.cs`"
        "Enemy.cs(24,18): error PCS0526: Move `Sidekick` from Enemy.cs to its own file, `Sidekick.cs`"
        "Odd.cs(13,18): error PCS0300: `bool3` isn't supported in simulated code")
    string(FIND "${out}${err}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "purr-cs should have said '${text}' of faults' Assets/Scripts, and said:\n${out}${err}")
    endif()
endforeach()
execute_process(COMMAND "${PURR}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/faults"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets should have failed over objects that are wrong, and said:\n${out}${err}")
endif()
foreach(text IN ITEMS
        "Assets/Lone.prefab: error: Lone (\"\") has Game.Enemy, which needs Health on the same object"
        "Assets/Odd.prefab: error: Part (\"Part\") sets Odd.flags, but the build can't read a Unity.Mathematics.bool3"
        "Assets/Squad.prefab: error: Squad (\"\") has Squad, which needs Game.Sidekick on the same object. Game.Sidekick is in Assets/Scripts/Enemy.cs"
        "Assets/Twice.prefab: error: Head (\"Body/Head\") has two Health components")
    string(FIND "${err}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "purr should have said '${text}', and said:\n${err}")
    endif()
endforeach()
