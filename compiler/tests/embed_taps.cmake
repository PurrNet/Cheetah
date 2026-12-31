# [Embed] (check_embed_attribute in check.c): a local handler of one of Purr's own events that the C# lowering writes
# where a class's C# hears that event on this machine. With --embed it is one of the taps
# (add_embed_taps in compile.c): the event is among the embed's events, and what is heard, as predicted and as verified,
# goes to the other program's packet. Without, it is an empty local handler, and the embed hears nothing of it.
# Of the game's own events, which --embed taps all, it notes the ones C# of the game hears: in a split world the regions
# tell each other of those alone.
# Run with PURRC and OUT.
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}/embed" "${OUT}/plain")
file(WRITE "${OUT}/game.purr" "scene Main { }\n"
     "singleton Board { int joined; }\n"
     "event(PlayerJoined joined) Count(mut Board board) { board.joined += 1; }\n"
     "[Embed] local event(PlayerJoined heard) PurrEmbed_PlayerJoined() { }\n"
     "[Embed] local event(verified PlayerJoined heard) PurrEmbed_PlayerJoined_Verified() { }\n"
     # An entity's own event as this machine ran the tick: a `with` filter of the match's says it's the match's
     # entities, not the local world's (Godot's and Unity's lowering tap them so). Multiple taps for the same
     # event and polarity merge into one embed-packet call, and an untargeted [Embed] tap hears the match's
     # entities too (for plain-C# PurrEvents.Subscribe<Events.Spawned/Destroyed/Shown/Hidden>).
     "component Ball { int n; }\n"
     "component Crate { int n; }\n"
     "event(EarlySpawned) Fill(with Main) { Spawn(Ball { n = 1 }); Spawn(Crate { n = 2 }); }\n"
     "[Embed] local event(Spawned heard) PurrEmbed_Spawned(with Ball) { }\n"
     "[Embed] local event(Spawned heard) PurrEmbed_Spawned_Crate(with Crate) { }\n"
     "[Embed] local event(Spawned heard) PurrEmbed_Spawned_Any() { }\n"
     "[Embed] local event(verified Spawned heard) PurrEmbed_Spawned_Verified() { }\n"
     "[Embed] local event(Destroyed heard) PurrEmbed_Destroyed(with Ball) { }\n"
     "[Embed] local event(Destroyed heard) PurrEmbed_Destroyed_Any() { }\n"
     "[Embed] local event(Shown heard) PurrEmbed_Shown(with Ball) { }\n"
     "[Embed] local event(verified Shown heard) PurrEmbed_Shown_Verified() { }\n"
     "[Embed] local event(Hidden heard) PurrEmbed_Hidden(with Ball) { }\n"
     "[Embed] local event(verified Hidden heard) PurrEmbed_Hidden_Verified() { }\n")

function(compile into)
    execute_process(
        COMMAND "${PURRC}" "${OUT}/game.purr" -o "${OUT}/${into}" ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr)
    if("${stdout}${stderr}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
        message(FATAL_ERROR "a sanitizer's report:\n${stdout}${stderr}")
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "purrc ${ARGN} didn't build the game:\n${stderr}")
    endif()
    if(NOT "${stderr}" STREQUAL "")
        message(FATAL_ERROR "purrc ${ARGN} said something of the game:\n${stderr}")
    endif()
endfunction()

compile(embed --embed)
file(READ "${OUT}/embed/game.c" code)
string(REGEX MATCH "static const purr_embed_named purr_embed_events\\[\\] = {\n(    {\"[A-Za-z]+\", [0-9]+},\n)*    {\"PlayerJoined\", [0-9]+},\n" listed "${code}")
if(NOT listed)
    message(FATAL_ERROR "with --embed, PlayerJoined is no event of the embed's: an [Embed] local handler taps it")
endif()
foreach(event Spawned Destroyed Shown Hidden)
    string(FIND "${code}" "{\"${event}\", " found)
    string(FIND "${code}" "purr_embed_heard_${event}(&purr_h.event, false, purr_r->target, purr_r->tick);" heard)
    if(found EQUAL -1 OR heard EQUAL -1)
        message(FATAL_ERROR "with --embed, ${event} tapped with [Embed] isn't heard for the other program's packet")
    endif()
    # Multiple [Embed] taps of the same polarity must merge into one purr_embed_heard_* call
    string(REGEX MATCHALL "purr_embed_heard_${event}\\(&purr_h\\.event, false, purr_r->target, purr_r->tick\\)" calls "${code}") # (No ';' in what's matched: it's a list)
    list(LENGTH calls call_count)
    if(NOT call_count EQUAL 1)
        message(FATAL_ERROR "with --embed, ${event} predicted emitted ${call_count} purr_embed_heard_${event} calls instead of 1 (duplicate records)")
    endif()
endforeach()
foreach(event Spawned Shown Hidden)
    string(FIND "${code}" "purr_embed_heard_${event}(&purr_h.event, true, purr_r->target, purr_r->tick);" heard)
    if(heard EQUAL -1)
        message(FATAL_ERROR "with --embed, verified ${event} tapped with [Embed] isn't heard for the other program's packet")
    endif()
endforeach()
foreach(heard false true)
    string(FIND "${code}" "purr_embed_heard_PlayerJoined(&purr_h.event, ${heard}, purr_r->target, purr_r->tick);" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "with --embed, what is heard of PlayerJoined (verified: ${heard}) doesn't go to the other program's packet")
    endif()
endforeach()

compile(plain)
file(READ "${OUT}/plain/game.c" code)
foreach(name purr_embed_events purr_embed_heard_PlayerJoined)
    string(FIND "${code}" "${name}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "without --embed, the game has ${name}: an [Embed] local handler is an empty one")
    endif()
endforeach()

# A split world: a region's boss dies, which C# of the game hears (`heard`), and it coughs, which none does
function(split into lowered heard hears)
    string(CONCAT source "settings { shards = true; reach = 2; }\n"
        "scene Main { }\n"
        "component Boss { [Position] float2 position; int hp; }\n"
        "event BossDied { int score; }\n"
        "event Coughed { int times; }\n"
        "event(EarlySpawned) Fill(with Main) { Spawn(Boss { hp = 3 }); }\n"
        "system Fight(mut Boss boss) { boss.hp -= 1; if (boss.hp == 0) Send(BossDied { score = 5 }); else Send(Coughed { times = 1 }); }\n")
    if(heard)
        string(APPEND source "[Embed] local event(BossDied heard) PurrEmbed_BossDied() { }\n")
    endif()
    file(REMOVE_RECURSE "${OUT}/${into}")
    file(MAKE_DIRECTORY "${OUT}/${into}")
    file(WRITE "${OUT}/${into}/game.purr" "${source}")
    if(lowered)
        file(WRITE "${OUT}/${into}/game.purr.map" "4\tGame.cs\t3\t1\n5\tGame.cs\t4\t1\n")
    endif()
    execute_process(COMMAND "${PURRC}" "${OUT}/${into}/game.purr" -o "${OUT}/${into}" --embed
        RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
    if(NOT result EQUAL 0 OR NOT "${stderr}" STREQUAL "")
        message(FATAL_ERROR "purrc didn't build the split world '${into}':\n${stdout}${stderr}")
    endif()
    file(READ "${OUT}/${into}/game.c" code)
    foreach(event BossDied Coughed)
        string(FIND "${code}" "void purr_shard_tell_${event}(" told)
        list(FIND hears ${event} wanted)
        if((wanted EQUAL -1) AND NOT (told EQUAL -1))
            message(FATAL_ERROR "'${into}': the regions tell each other of ${event}, which nothing hears")
        elseif(NOT (wanted EQUAL -1) AND (told EQUAL -1))
            message(FATAL_ERROR "'${into}': the regions don't tell each other of ${event}, which other machines hear")
        endif()
    endforeach()
endfunction()
split(split_noted ON ON "BossDied")
split(split_unheard ON OFF "")
# Purr as written says nothing of what the other program's code hears: it may hear all of them
split(split_written OFF OFF "BossDied;Coughed")
