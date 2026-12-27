# A waiting task that takes the World across a hot reload:
# it carries over to a build where its function's code, the code of what it awaits and its frame
# are the same, which the name of its table of tasks in the layout says (a fingerprint of them), and is dropped where
# one is another's. What a developer changes, and what that does to the tasks waiting in a function:
# - the function gains a World parameter, its body as it was: other code, dropped (the World is no part of the frame,
#   so only the code says so);
# - its body reaches another entity through that World: other code, dropped;
# - a system is added elsewhere, or a plain function the task calls is changed: the same code and frame, carried
#   (it goes on in the new build and calls the new function);
# - a function it awaits is changed: that function's frame and place are part of the task's, dropped;
# - the names of a [Kind] it holds a value of change places, as when a class is added to a family: its number is for
#   another now, dropped.
#
# cmake -DPURRC=<purrc> -DOUT=<a folder> -P task_world_layout.cmake
function(game name signature after tip extra setup call dent)
    file(MAKE_DIRECTORY "${OUT}/${name}")
    file(WRITE "${OUT}/${name}.purr" "component Foe { int hp; }
singleton Board { int done; }
scene Main { }
void Dent(mut Board board, int by)
{
    board.done += by${dent};
}
async int Tip(int by)
{
    await Wait.Ticks(1);
    return by${tip};
}
async void Burn(Entity<Foe> target, int by, mut Board board${signature})
{
    await Wait.Ticks(1);
    var got = await Tip(by);
    Dent(board, got);
${after}
}
event(EarlySpawned) Setup(with Main, mut Board board${setup})
{
    Burn(Entity<Foe>(Spawn(Foe { hp = 3 })), 2, board${call});
}
${extra}
")
    execute_process(COMMAND "${PURRC}" "${OUT}/${name}.purr" -o "${OUT}/${name}" --name game --layout
        RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${name} failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/${name}/game.c" generated)
    string(REGEX MATCH "\"Burn [0-9A-F]+\"" task "${generated}")
    if(NOT task)
        message(FATAL_ERROR "${name} has no Burn task fingerprint in its layout")
    endif()
    set(${name} "${task}" PARENT_SCOPE)
endfunction()

set(world ", mut World world")
set(edit "    world.Edit<Foe>(target, foe) { foe.hp -= by; }")
game(plain "" "" "" "" "" "" "")
game(handed "${world}" "" "" "" "${world}" ", world" "")
game(reaches "${world}" "${edit}" "" "" "${world}" ", world" "")
game(elsewhere "${world}" "${edit}" "" "system Tick(mut Board board) { board.done += 0; }" "${world}" ", world" "")
game(called "${world}" "${edit}" "" "" "${world}" ", world" " + 1")
game(awaited "${world}" "${edit}" " + 1" "" "${world}" ", world" "")
set(minds "    var mind = Mind { kind = got };
    await Wait.Ticks(1);
    board.done += mind.kind;")
game(hunts "" "${minds}" "" "struct Mind { [Kind(\"Hunt\", \"Rest\")] int kind; }" "" "" "")
game(rests "" "${minds}" "" "struct Mind { [Kind(\"Rest\", \"Hunt\")] int kind; }" "" "" "")

if(plain STREQUAL handed)
    message(FATAL_ERROR "a function that gained a World parameter has the fingerprint it had (${plain}): a task waiting in the old code would go on in the new")
endif()
if(handed STREQUAL reaches)
    message(FATAL_ERROR "a function whose body changed has the fingerprint it had (${handed})")
endif()
if(NOT reaches STREQUAL elsewhere)
    message(FATAL_ERROR "a system added elsewhere gave Burn another fingerprint (${reaches}, ${elsewhere}): its waiting tasks would be dropped for a change that is none of theirs")
endif()
if(NOT reaches STREQUAL called)
    message(FATAL_ERROR "a change in a plain function Burn calls gave it another fingerprint (${reaches}, ${called}): nothing of that function is in a waiting task")
endif()
if(reaches STREQUAL awaited)
    message(FATAL_ERROR "a change in a function Burn awaits left its fingerprint (${reaches}): a task waiting in the awaited function's old code would go on in the new")
endif()
if(hunts STREQUAL rests)
    message(FATAL_ERROR "a [Kind] whose names changed places left the fingerprint (${hunts}) of a function that holds one: a task waiting in it would go on as another kind")
endif()
message(STATUS "plain ${plain}, handed the World ${handed}, reaching through it ${reaches}, awaiting other code ${awaited}")
