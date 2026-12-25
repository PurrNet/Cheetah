# [Embed] (check_embed_attribute in check.c): a local handler of one of Purr's own events that the C# lowering writes
# where a class's C# hears that event on this machine. With --embed it is one of the taps
# (add_embed_taps in compile.c): the event is among the embed's events, and what is heard, as predicted and as verified,
# goes to the other program's packet. Without, it is an empty local handler, and the embed hears nothing of it.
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
