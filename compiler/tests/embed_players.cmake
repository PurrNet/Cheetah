# A server for games another engine runs (purr build --server --embedded-clients, purrc --embed-players): the match
# has what --embed adds to it (add_embed_players in compile.c: the players' numbers), so the server's build and an
# embedded game's are one simulation, and a plain build of the same source is another.
# Run with PURRC and OUT.
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}/embed" "${OUT}/players" "${OUT}/plain")
file(WRITE "${OUT}/game.purr" "scene Main { }\n"
     "singleton Board { int joined; }\n"
     "event(PlayerJoined joined) Count(mut Board board) { board.joined += 1; }\n")

function(identity_of into out)
    execute_process(
        COMMAND "${PURRC}" "${OUT}/game.purr" -o "${OUT}/${into}" ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "purrc ${ARGN} failed (${result}):\n${stdout}${stderr}")
    endif()
    file(STRINGS "${OUT}/${into}/game_identity.c" line REGEX "#define PURR_SIMULATION_ID")
    if(NOT line)
        message(FATAL_ERROR "purrc ${ARGN} wrote no PURR_SIMULATION_ID in ${OUT}/${into}/game_identity.c")
    endif()
    set(${out} "${line}" PARENT_SCOPE)
endfunction()

identity_of(embed embedded --embed)
identity_of(players server --embed-players)
identity_of(plain plain)
if(NOT embedded STREQUAL server)
    message(FATAL_ERROR "an embedded game's build and --embed-players' are other simulations:\n  ${embedded}\n  ${server}")
endif()
if(plain STREQUAL server)
    message(FATAL_ERROR "a plain build is the same simulation as --embed-players': the players' numbers are missing")
endif()

# With Visibility/events/Changed: --embed and --embed-players must still match simulation identity
# and --embed-players must keep journaling for embedded clients (no undefined purr_embed_heard_* calls).
file(MAKE_DIRECTORY "${OUT}/vis_embed" "${OUT}/vis_players")
file(WRITE "${OUT}/vis.purr"
     "settings { maxPlayers = 4; }\n"
     "scene Main { }\n"
     "component Guard { int state; }\n"
     "event Stun { int ticks; }\n"
     "[Shown]\n"
     "event Flash { Entity self; int line; int ticks; }\n"
     "event(PlayerJoined joined) Join() {\n"
     "    var g = Spawn(Guard { state = 1 }, Visibility { group = Visibility.CreateGroup(Audience.All) });\n"
     "    g.Send(Stun { ticks = 3 });\n"
     "    Send(Flash { self = g, line = 1, ticks = 3 });\n"
     "}\n"
     "event(Stun s) OnStun(mut Guard g) { g.state += s.ticks; }\n")
execute_process(COMMAND "${PURRC}" "${OUT}/vis.purr" -o "${OUT}/vis_embed" --embed RESULT_VARIABLE r1 ERROR_VARIABLE e1)
execute_process(COMMAND "${PURRC}" "${OUT}/vis.purr" -o "${OUT}/vis_players" --embed-players RESULT_VARIABLE r2 ERROR_VARIABLE e2)
if(NOT r1 EQUAL 0 OR NOT r2 EQUAL 0)
    message(FATAL_ERROR "purrc vis failed: embed=${r1} (${e1}) players=${r2} (${e2})")
endif()
file(STRINGS "${OUT}/vis_embed/vis_identity.c" vis_embed_id REGEX "#define PURR_SIMULATION_ID")
file(STRINGS "${OUT}/vis_players/vis_identity.c" vis_players_id REGEX "#define PURR_SIMULATION_ID")
if(NOT vis_embed_id STREQUAL vis_players_id)
    message(FATAL_ERROR "visibility --embed and --embed-players identity mismatch:\n  ${vis_embed_id}\n  ${vis_players_id}")
endif()
file(READ "${OUT}/vis_players/vis.c" vis_players_c)
string(FIND "${vis_players_c}" "PURR_HEARD_JOURNALED" has_journal)
if(has_journal EQUAL -1)
    message(FATAL_ERROR "--embed-players dropped PURR_HEARD_JOURNALED for embedded clients' events")
endif()
string(FIND "${vis_players_c}" "purr_embed_heard_" has_embed_call)
if(NOT has_embed_call EQUAL -1)
    message(FATAL_ERROR "--embed-players emitted undefined purr_embed_heard_* call")
endif()
message("--embed and --embed-players: one simulation (plain & visibility); a plain build another")
