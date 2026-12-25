# A .purr another front end lowered, with `<file>.map` beside it (Unity's C#, PurrAnalyzer.Map; Godot's GDScript,
# purr_build.gd): the C's #line name the lines it came from, so a native debugger stops in the C# or the GDScript.
# A line the map doesn't name goes with the line before it. -DPURRC=<purrc> -DWORK=<a folder of its own>
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/out")
file(WRITE "${WORK}/game.purr" "component Mover { float x; }
scene Main { }
system Slide(mut Mover m)
{
    m.x += 1.0f;
    m.x *= 2.0f;
}
event(EarlySpawned) Setup(with Main) { Spawn(Mover); }
")
# Lines 3 to 5 from Mover.cs, line 6 not named (the lowering's own), line 8 from Setup.cs; Unity's format
file(WRITE "${WORK}/game.purr.map" "3\tC:/Game/Assets/Mover.cs\t12\t5
4\tC:/Game/Assets/Mover.cs\t12\t5
5\tC:/Game/Assets/Mover.cs\t14\t9
6\t\t0\t0
8\tC:/Game/Assets/Setup.cs\t7\t5
")
execute_process(COMMAND "${PURRC}" game.purr -o out WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purrc failed (${code}): ${out}${err}")
endif()
file(GLOB generated "${WORK}/out/*.c")
set(c "")
foreach(file IN LISTS generated)
    file(READ "${file}" part)
    string(APPEND c "${part}")
endforeach()
set(failed "")
if(NOT c MATCHES "#line 14 \"C:/Game/Assets/Mover.cs\"\n[^\n#]*x \\+ 1")
    string(APPEND failed "\n  m.x += 1 should be at Mover.cs:14")
endif()
if(NOT c MATCHES "#line 14 \"C:/Game/Assets/Mover.cs\"\n[^\n#]*x \\* 2")
    string(APPEND failed "\n  m.x *= 2, a line the map doesn't name, should go with the line before it, Mover.cs:14")
endif()
if(c MATCHES "#line [0-9]+ \"[^\"]*game.purr\"")
    string(APPEND failed "\n  no line should be game.purr's, which no developer wrote")
endif()
if(NOT c MATCHES "#line 7 \"C:/Game/Assets/Setup.cs\"")
    string(APPEND failed "\n  Setup should be at Setup.cs:7")
endif()
if(failed)
    string(REGEX MATCHALL "#line [0-9]+ \"[^\"]*\\.(cs|purr)\"" said "${c}")
    list(REMOVE_DUPLICATES said)
    message(FATAL_ERROR "the C's #line don't follow game.purr.map:${failed}\n  #line said: ${said}")
endif()
# Unity's names a file from the project's folder, which its Library is in: a project moved to another folder keeps its
# Library. #line has it whole, wherever the project is
set(project "${WORK}/Moved")
file(MAKE_DIRECTORY "${project}/Library/Purr/csharp" "${project}/out")
file(READ "${WORK}/game.purr" lowered)
string(REPLACE "    m.x *= 2.0f;" "    m.x *= 2.0f; Debug.Assert(m.x < 9.0f, \"far\");" lowered "${lowered}")
file(WRITE "${project}/Library/Purr/csharp/Game.purr" "${lowered}")
file(WRITE "${project}/Library/Purr/csharp/Game.purr.map" "3\tAssets/Mover.cs\t12\t5
5\tAssets/Mover.cs\t14\t9
6\tAssets/Mover.cs\t15\t9
8\tC:/Packages/Setup.cs\t7\t5
")
foreach(given IN ITEMS "Library/Purr/csharp/Game.purr" "${project}/Library/Purr/csharp/Game.purr")
    execute_process(COMMAND "${PURRC}" "${given}" -o out WORKING_DIRECTORY "${project}"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purrc failed (${code}): ${out}${err}")
    endif()
    file(GLOB generated "${project}/out/*.c")
    set(c "")
    foreach(file IN LISTS generated)
        file(READ "${file}" part)
        string(APPEND c "${part}")
    endforeach()
    # ...and what the game says as it runs names it as the project does, on any machine the game is played on
    if(NOT c MATCHES "\"Assets/Mover.cs\", *15")
        string(REGEX MATCH "[^\n]*Mover.cs\"[^\n]*far[^\n]*|[^\n]*far[^\n]*" said "${c}")
        message(FATAL_ERROR "${given}: a failed Debug.Assert should be said at Assets/Mover.cs, line 15: ${said}")
    endif()
    string(TOLOWER "${c}" c) # A drive's letter
    string(TOLOWER "#line 14 \"${project}/Assets/Mover.cs\"" mover)
    string(FIND "${c}" "${mover}" at)
    if(at EQUAL -1 OR NOT c MATCHES "#line 7 \"c:/packages/setup.cs\"")
        string(REGEX MATCHALL "#line [0-9]+ \"[^\"]*\\.(cs|purr)\"" said "${c}")
        list(REMOVE_DUPLICATES said)
        message(FATAL_ERROR "${given}: a file the map names from the project's folder isn't named whole.\n  #line said: ${said}")
    endif()
endforeach()
message("the C's #line follow game.purr.map")
