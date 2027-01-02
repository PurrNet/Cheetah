# Core diagnostics in the words of the language the Purr was lowered from: one game,
# lowered as Godot's GDScript (.godot/purr/src/, a map naming .gd files), as the web's TypeScript
# (node_modules/.purr/game/) and as Godot's C# named by its map's `host godot-csharp` line. Each says a
# parameter's rule in its own words, and none says the Purr's ("'mut var'").
#
#   cmake -DPURRC=<purrc> -DSOURCE=<host_diagnostics folder> -DOUT=<scratch folder> -P host_diagnostics.cmake

# `host`'s folder's Purr must fail (or build, with FAILS FALSE before the texts), saying each text
function(expect host purr)
    set(fails TRUE)
    if(ARGV2 STREQUAL "FAILS")
        set(fails "${ARGV3}")
        list(REMOVE_AT ARGN 0 1)
    endif()
    file(MAKE_DIRECTORY "${OUT}/${host}")
    execute_process(COMMAND "${PURRC}" "${purr}" -o "${OUT}/${host}" ${purrc_extra}
        WORKING_DIRECTORY "${SOURCE}/${host}" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE said)
    if("${out}${said}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
        message(FATAL_ERROR "a sanitizer's report:\n${out}${said}")
    endif()
    if(fails AND code EQUAL 0)
        message(FATAL_ERROR "${host}: purrc should have failed, and said:\n${said}")
    elseif(NOT fails AND NOT code EQUAL 0)
        message(FATAL_ERROR "${host}: purrc failed (${code}):\n${said}")
    endif()
    foreach(text IN LISTS ARGN)
        string(FIND "${said}" "${text}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "${host}: purrc should have said\n  ${text}\nand said:\n${said}")
        endif()
    endforeach()
    foreach(text IN ITEMS "can't snap" "Use a system" "mut var" "'mut " "is read-only" "Godot.Character" "GameObject"
                          "PurrEmbed" "Godot_" ".Copy()" "<purr-embed" "__on_" "Send(" "addons/")
        string(FIND "${said}" "${text}" at)
        if(NOT at EQUAL -1 AND NOT (host STREQUAL "rules" AND text STREQUAL "GameObject")) # Unity's own, of a prefab
            message(FATAL_ERROR "${host}: purrc said '${text}', which is the Purr's:\n${said}")
        endif()
    endforeach()
endfunction()

expect(godot .godot/purr/src/game.purr
    "scripts/ball.gd(12,2): error: 'speed' is a parameter, which simulated code can't change"
    "= note: copy it into a local var and change that")

expect(web node_modules/.purr/game/game.purr
    "error: 'speed' is a parameter, which simulated code can't change"
    "= note: copy it into a let and change that")

# With the map @purrnet/vite writes beside its Purr, at the TypeScript's own lines
expect(web-map node_modules/.purr/game/game.purr FAILS FALSE
    "src/pickup.ts(7,5): warning: this method never runs: no simulated code spawns a Pickup"
    "= note: spawn one where the match should get it, like Pickup.spawn({ }) in a handler of Events.Started"
    "src/runner.ts(9,5): warning: this method never runs: no simulated code spawns a Runner with an owner")
# ...and the C, a page's program, at the Purr's: @purrnet/vite builds nothing where only the TypeScript's lines moved
file(READ "${OUT}/web-map/game.c" c)
if(NOT c MATCHES "#line [0-9]+ \"[^\"\n]*game\\.purr\"" OR c MATCHES "#line [0-9]+ \"[^\"\n]*\\.ts\"")
    message(FATAL_ERROR "web-map: the C's lines should be the Purr's: ${OUT}/web-map/game.c")
endif()

expect(named out/game.purr
    "Scripts/Ball.cs(8,31): error: 'speed' is a parameter, which simulated code can't change"
    "= note: copy it into a local variable and change that")

# A statement the front end gave no Purr, no error and no reason for, which it marks `//purr:lost`: an error at the
# developer's line, whichever front end it was, and nothing is said of what only echoes it (the `z` under it)
expect(lost out/game.purr
    "Scripts/Ball.cs(8,9): error: PUR0001: Unexpected line. Write it another way, and please report it."
    "Scripts/Ball.cs(9,22): error: PUR0001: "
    "Scripts/Ball.cs(10,13): error: PUR0001: " # Two of one line are two
    "Scripts/Ball.cs(10,22): error: PUR0001: ")
execute_process(COMMAND "${PURRC}" out/game.purr -o "${OUT}/lost" WORKING_DIRECTORY "${SOURCE}/lost" OUTPUT_QUIET ERROR_VARIABLE said)
string(REGEX MATCHALL "error: " errors "${said}")
list(LENGTH errors count)
if(NOT count EQUAL 4)
    message(FATAL_ERROR "lost: four are lost, and purrc said:
${said}")
endif()
# ...and where the front end wrote no map of its lines, at the Purr's
expect(unmapped out/game.purr "game.purr:6:1: error: PUR0001: Unexpected line. Write it another way, and please report it.")

# Purr of a front end's that isn't right is its own mistake, said once for each line of the developer's, with what purrc
# says of it for the report; what the game's own code did is said as it is
expect(wrong out/game.purr
    "Scripts/Ball.cs(8,9): error: PUR0002: Unexpected line. Write it another way, and please report it with the text below."
    "= note: out/game.purr:9:14: can't assign float2 to int"
    "= note: its Purr: ball.x = float2(1.0, 2.0);"
    "out/game.purr:16:9: error: PUR0002: Unexpected line. Write it another way, and please report it with the text below.")
execute_process(COMMAND "${PURRC}" out/game.purr -o "${OUT}/wrong" WORKING_DIRECTORY "${SOURCE}/wrong" OUTPUT_QUIET ERROR_VARIABLE said)
string(REGEX MATCHALL "Ball.cs\\(8,9\\): error: " errors "${said}")
list(LENGTH errors count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "wrong: the line's mistake is one, and purrc said:
${said}")
endif()

# A rule of the match's the game's own code breaks is said as it is, and nothing of what only follows from it: an unknown
# function, where it's one this build leaves out, or a spawn of what has no prefab
expect(rules out/game.purr
    "Scripts/Ball.cs(31,5): error: the project has no prefab with Disc on its root GameObject"
    "Scripts/Ball.cs(9,9): error: the match runs the same on every machine, so it can't read Frame.dt"
    "Scripts/Ball.cs(10,9): error: 'Ball_Cheat' is 'dev', and this isn't a dev build"
    "Scripts/Ball.cs(15,9): error: a view can't change the match, and 'Ball' belongs to it"
    "Scripts/Ball.cs(16,9): error: a view can't change the match, and 'Hit' is a match event"
    "Scripts/Ball.cs(17,9): error: a view can't change the match, and 'Pit' is one of its scenes"
    "Scripts/Ball.cs(18,9): error: a view can't change the match, and this entity belongs to it"
    "Scripts/Ball.cs(19,9): error: a view can't change the match, and this entity belongs to it"
    "Scripts/Ball.cs(24,9): error: 'Ball' appears twice. An entity has at most one of each component"
    "Scripts/Ball.cs(25,9): error: an array holds 1 to 4096 elements in total, and this one would hold 100000"
    "Scripts/Ball.cs(58,9): error: 'From' can't be set on this element where it is: its type can hold the collection the element is in"
    "Scripts/Ball.cs(59,9): error: 'Whole' can't be set on this element where it is")
execute_process(COMMAND "${PURRC}" out/game.purr -o "${OUT}/rules" WORKING_DIRECTORY "${SOURCE}/rules" OUTPUT_QUIET ERROR_VARIABLE said)
string(REGEX MATCHALL "error: " errors "${said}")
list(LENGTH errors count)
if(NOT count EQUAL 12 OR said MATCHES "PUR000")
    message(FATAL_ERROR "rules: twelve are broken, and purrc said:
${said}")
endif()
set(purrc_extra --dev)
expect(rules out/game.purr "Scripts/Ball.cs(10,9): error: 'Ball_Cheat' is 'dev', so 'Ball_Tick' can't use it")
unset(purrc_extra)

# ...and so are the match's settings that don't go together, or are out of their range
expect(settings out/game.purr
    "Assets/Match.cs(4,5): error: timeout must be 2 to 3600 seconds, not 1"
    "Assets/Match.cs(6,5): error: lateJoinLimit needs "
    "Assets/Match.cs(8,5): error: predictionRange needs "
    "Assets/Match.cs(9,5): error: earlyInputs needs ")

# A method no node runs for, of a script on a character: named as Godot's node type, not the lowering's component; and
# nothing of the lowering's own system for characters (Godot_Still, at no script's line), nor of an addon's (Drifter)
expect(godot-unmatched .godot/purr/src/game.purr FAILS FALSE
    "scripts/runner.gd(5,1): warning: this method never runs: no SimulatedCharacterBody3D node in a scene of the match has Runner, and no code makes one"
    "= note: attach Runner to a SimulatedCharacterBody3D in the main scene, or in a scene simulated code instantiates")

# A base's tick copied for the scripts that override what it calls: where one's nodes run it, or an override calls it,
# nothing is said of the base's own or of another's copy; a tick that never runs is said as ever, on a line with one that does too
expect(godot-inherited .godot/purr/src/game.purr FAILS FALSE
    "scripts/base.gd(20,1): warning: this method never runs: no node in a scene of the match has Base, and no code makes one"
    "scripts/Idle.cs(6,5): warning: this method never runs: no node in a scene of the match has Idle, and no code makes one")
execute_process(COMMAND "${PURRC}" .godot/purr/src/game.purr -o "${OUT}/godot-inherited"
    WORKING_DIRECTORY "${SOURCE}/godot-inherited" OUTPUT_QUIET ERROR_VARIABLE said)
if(said MATCHES "base\\.gd\\((11|16),")
    message(FATAL_ERROR "godot-inherited: base.gd's first two ticks run, on Thing's nodes, and purrc said:\n${said}")
endif()

# Only the pilot has an owner. The researcher is present but unowned, and the diver is absent.
expect(godot-owner game.purr FAILS FALSE
    "scripts/Researcher.cs(11,5): warning: `Researcher.Move` never runs: no node matching its other requirements has an Owner"
    "= note: call GiveOwnership(player) on that node in simulated code, for example when a player joins"
    "scripts/Diver.cs(8,5): warning: `Diver.Move` never runs: no node in a scene of the match has Diver, and no code makes one"
    "= note: attach Diver to a node in the main scene, or in a scene simulated code instantiates")

# A signal nothing emits, as a game builds it (purrc --embed hears every event for the runner): said once, at the signal,
# in GDScript's words, never by the handlers purrc makes to hear it (PurrEmbedHeard_...); a function a signal nothing
# emits runs, by the name the map's `name` line gives it (Scorer._on_round_over), not the lowering's
set(purrc_extra --embed)
expect(godot-unsent .godot/purr/src/game.purr FAILS FALSE
    "scripts/events.gd(3,1): warning: no simulated code emits the signal 'scored', so nothing hears it"
    "= note: emit it in a simulated function, 'scored.emit(...)', or remove it"
    "scripts/scorer.gd(9,1): warning: no simulated code emits the signal 'round_over', so 'Scorer._on_round_over' never runs")
unset(purrc_extra)

# What's wrong with a state machine or a behavior tree, which every front end lowers to the same `machine` and `tree`
# statements (forms/): said at the state or the node, in each host's words. The Purr is one, and each host's map says
# only whose it is.
set(PACKAGES "${CMAKE_CURRENT_LIST_DIR}/../../packages")
set(purrc_extra --package StateMachines "${PACKAGES}/statemachines/statemachines.purr"
    --package BehaviorTrees "${PACKAGES}/behaviortrees/behaviortrees.purr")
function(expect_forms host states empty run no_child one_child)
    foreach(file IN ITEMS states unrun shapes)
        file(MAKE_DIRECTORY "${OUT}/forms_${host}")
        configure_file("${SOURCE}/forms/${file}.purr" "${OUT}/forms_${host}/${file}.purr" COPYONLY)
        file(WRITE "${OUT}/forms_${host}/${file}.purr.map" "host\t${host}\n")
    endforeach()
    set(SOURCE "${OUT}")
    expect("forms_${host}" states.purr
        "states.purr:13:19: error: 'Calm' is given twice: give each state ${states}"
        "states.purr:15:19: error: 'Furious' has the value of 'Angry', so the machine can't tell them apart: give each its own value in the enum")
    expect("forms_${host}" unrun.purr
        "unrun.purr:4:27: error: 'Idle' is restarted or read but never run, so its states never run"
        "= note: ${run}"
        "unrun.purr:5:24: error: 'Brain' is reset but never run, so its nodes never run")
    expect("forms_${host}" shapes.purr
        "shapes.purr:15:5: error: 'Mood' has no states: add ${empty} for each"
        "shapes.purr:20:57: error: ${no_child} needs at least one child: with none, it never runs anything"
        "shapes.purr:25:46: error: ${one_child} takes exactly one child: put several in a")
endfunction()
expect_forms(unity "once, with all of its methods" ".State(...)" "call 'Idle.Run(this)' each tick, from a [Simulate] method" Selector Cooldown)
expect_forms(godot-csharp "once, with all of its methods" ".State(...)" "call 'Idle.Run(this)' each tick, from a [Simulate] method" Selector Cooldown)
expect_forms(godot "one .state(...), with all of its functions" ".state(<value>, enter, simulate, exit)"
    "call 'Idle.run(self)' each tick, from a simulated function" selector cooldown)
expect_forms(web "one .state(...), with all of its methods" ".state(<value>, { enter, simulate, exit })"
    "call 'Idle.run(this)' each tick, from a @simulate method" selector cooldown)
expect_forms(unreal "once, with all of its methods" ".State(...)" "call 'Idle.Run(this)' each tick, from a SIMULATE method" Selector Cooldown)
unset(purrc_extra)

# A handler of an event that comes to one machine, in a match or out of one, using the match: one error for each use, in
# the words of the language (a query the handler has no part of is said once, not again at the call that needs it)
function(expect_local_event host note changes)
    file(MAKE_DIRECTORY "${OUT}/local_${host}")
    configure_file("${SOURCE}/forms/local_event.purr" "${OUT}/local_${host}/local_event.purr" COPYONLY)
    file(WRITE "${OUT}/local_${host}/local_event.purr.map" "host\t${host}\n")
    set(SOURCE "${OUT}")
    expect("local_${host}" local_event.purr
        "error: 'score' is the match's, and this event comes to one machine, in a match or not, so its handler can't use it"
        "= note: ${note}"
        "error: this event comes to one machine, in a match or not, so its handler can't go through each 'Lobby' of the match"
        "error: a local handler can't change the match, and 'Lobby' belongs to it"
        "= note: ask for it in the input or with a command, and change the match in ${changes}")
    execute_process(COMMAND "${PURRC}" local_event.purr -o "${OUT}/local_${host}"
        WORKING_DIRECTORY "${OUT}/local_${host}" OUTPUT_QUIET ERROR_VARIABLE said)
    if(said MATCHES "needs a matching query")
        message(FATAL_ERROR "local_${host}: said twice of one query:\n${said}")
    endif()
endfunction()
foreach(host IN ITEMS unity godot-csharp)
    expect_local_event(${host} "read it in a [View] method, or keep a copy in a [Local] static field while there's a match"
        "a [Simulate] or [Command] method")
endforeach()
foreach(host IN ITEMS godot web unreal)
    expect_local_event(${host} "keep a copy of it on this machine while there's a match, and use that" "simulated code")
endforeach()

# What a front end hands a method, used or not (the parameters it writes for what the method's code names, a change's old
# and new value): nothing is said of it, as no line of the developer's holds it. A local of the developer's own is said, but
# where `//purr:read` says in its function that code with no Purr reads it.
foreach(host IN ITEMS unity godot godot-csharp web unreal)
    file(MAKE_DIRECTORY "${OUT}/handed_${host}")
    configure_file("${SOURCE}/forms/handed.purr" "${OUT}/handed_${host}/handed.purr" COPYONLY)
    file(WRITE "${OUT}/handed_${host}/handed.purr.map" "host\t${host}\n")
    execute_process(COMMAND "${PURRC}" handed.purr -o "${OUT}/handed_${host}"
        WORKING_DIRECTORY "${OUT}/handed_${host}" RESULT_VARIABLE code OUTPUT_QUIET ERROR_VARIABLE said)
    string(REGEX MATCHALL "(warning|error): [^\n]*" lines "${said}")
    if(NOT code EQUAL 0 OR NOT "${lines}" STREQUAL "warning: local 'kept' is never used")
        message(FATAL_ERROR "handed_${host}: purrc should have warned of 'kept' alone (${code}), and said:\n${said}")
    endif()
endforeach()

# A coroutine that waits for itself: said where it waits, with what each language writes in place of the wait
function(expect_itself host note)
    file(MAKE_DIRECTORY "${OUT}/itself_${host}")
    configure_file("${SOURCE}/forms/itself.purr" "${OUT}/itself_${host}/itself.purr" COPYONLY)
    file(WRITE "${OUT}/itself_${host}/itself.purr.map" "host\t${host}\n")
    set(SOURCE "${OUT}")
    expect("itself_${host}" itself.purr
        "itself.purr:6:"
        "error: 'Spread' can't wait for itself in simulated code"
        "= note: use a loop, or start it without waiting for it: ${note}")
endfunction()
expect_itself(unity "'StartCoroutine(...)")
expect_itself(unreal "the call with no 'co_await'")
foreach(host IN ITEMS godot godot-csharp web)
    expect_itself(${host} "the call with no 'await'")
endforeach()

# The hint to copy what another place has too: a list, and an object, which only Purr has a call for
function(expect_copied host)
    file(MAKE_DIRECTORY "${OUT}/copied_${host}")
    configure_file("${SOURCE}/forms/copied.purr" "${OUT}/copied_${host}/copied.purr" COPYONLY)
    file(WRITE "${OUT}/copied_${host}/copied.purr.map" "host\t${host}\n")
    file(WRITE "${OUT}/copied_${host}/table.bin" "abcd")
    set(SOURCE "${OUT}")
    expect("copied_${host}" copied.purr ${ARGN})
endfunction()
expect_copied(godot "= note: copy it with '.duplicate()'" "Hand it a copy there, with '.duplicate()'" "= note: make a new one with the same values")
foreach(host IN ITEMS unity godot-csharp web unreal)
    expect_copied(${host} "= note: make a new one with the same values" "Hand it a new one there, with the same values")
endforeach()

# An object that can hold itself, which GDScript isn't given: C# is, each of its lists once (e2e/objects_ring_given.purr)
set(purrc_extra --embed)
expect(godot-ring game.purr "'next' can hold the object it's in, which the engine can't be given" "= note: keep the entity or its index")
set(purrc_extra "")
