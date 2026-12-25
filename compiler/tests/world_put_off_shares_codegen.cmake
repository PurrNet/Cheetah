# The C of a game whose systems' logs are run by share (e2e/world_put_off_shares.purr). A system whose log's run
# can be shared out has the entries' code as purr_replay_some_<System>, of one share's entries or of them all, and
# purr_replay_share_<System> for the tick's threads; its rows say where each target is stored and push to that
# share. One whose log must stay one thread's (an entity the row doesn't know, code that logs) has the code it had:
# purr_replay_<System> alone, entries without places, and nothing by place for a component only it writes.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated world_put_off_shares C file")
endif()
file(READ "${GAME_C}" generated)
foreach(required IN ITEMS
    "static void purr_replay_some_Many(purr_world *purr_w, const purr_gather *const purr_gs, const uint32_t purr_gn,"
    "static void purr_replay_share_Many(void *purr_context, const uint32_t purr_task)"
    "purr_parallel_for(purr_run.count, purr_replay_share_Many, &purr_run, purr_run.cost);"
    "else purr_replay_some_Many(purr_w, purr_run.logs, purr_run.tasks, PURR_GATHER_ALL);"
    # A target's place, found by the row and used by the log's run
    "purr_ge.l0 = purr_entity_location(&purr_w->entities, "
    "const purr_location purr_gl0 = purr_ge.l0;"
    "PURR_HELPER Health *purr_world_edit_Health_at("
    "PURR_HELPER bool purr_store_Armor_at("
    "PURR_HELPER bool purr_world_set_Armor_at("
    # Two names of one Edit: one share's where both are stored in it
    "purr_gto = purr_gather_share_with(purr_gto, purr_gather_share(purr_ge.l1, "
    # Count's entries for its singleton go with their rows' ends
    "purr_gather_push_to(purr_log, 1u, &purr_ge, (uint32_t)sizeof purr_ge, PURR_GATHER_ORDERED);"
    "static void purr_replay_share_Count(void *purr_context, const uint32_t purr_task)"
    # Chase and Shout: as the code was
    "static void purr_replay_Chase(purr_world *purr_w)\n{\n"
    "static void purr_replay_Shout(purr_world *purr_w)\n{\n"
    "purr_gather_push(purr_log, 1u, &purr_ge, (uint32_t)sizeof purr_ge);"
    # Hit's second form pushes to its target's share, for Strike; Shout's rows, which call it too, say first that
    # their log is in the order pushed
    "purr_put_off_function_Hit(purr_gather *const purr_log, purr_world *purr_w"
    "static void purr_replay_share_Strike(void *purr_context, const uint32_t purr_task)"
    "    purr_gather_plain(purr_log);\n"
    # A statement that's put off, and a row's end, ask the log the code was handed, with the logging laid out as the
    # way off the row's straight path (purr_logs)
    "if (purr_logs(purr_log)) {"
    " if (purr_logs(purr_log)) purr_gather_row(purr_log);"
    # What an entry reads, when the log runs, of a component the system writes: the entity's share is the entry's
    # too, and no place is logged for it (Lean, Reach, Borrow)
    "static void purr_replay_share_Guard(void *purr_context, const uint32_t purr_task)"
    "static void purr_replay_share_Lends(void *purr_context, const uint32_t purr_task)"
    "const purr_location purr_gr1 = purr_entity_location(&purr_w->entities, "
    "purr_gto = purr_gather_share_with(purr_gto, purr_gather_share(purr_gr1, "
    # Trail reads an entity its row doesn't know: as the code was
    "static void purr_replay_Trail(purr_world *purr_w)\n{\n")
    string(FIND "${generated}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "world_put_off_shares is missing: ${required}")
    endif()
endforeach()
foreach(absent IN ITEMS "purr_replay_some_Chase" "purr_replay_share_Chase" "purr_replay_some_Shout" "purr_replay_share_Shout"
        "purr_replay_some_Trail" "purr_replay_share_Trail" "purr_world_edit_Link_at" "purr_store_Link_at")
    string(FIND "${generated}" "${absent}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "world_put_off_shares has code for sharing out a log that's one thread's: ${absent}")
    endif()
endforeach()
# A read of the entity the statement writes (Guard's `if`, Probe's TryGet) is no second target: every read here that
# is one comes after a write, so none is a statement's first
string(FIND "${generated}" "const purr_location purr_gr0 " found)
if(NOT found EQUAL -1)
    message(FATAL_ERROR "world_put_off_shares finds twice an entity a statement both reads and writes")
endif()
# The log's run lets go of text after an entry with targets only where the system's code makes any: Count's, which
# adds to a list, and no other's of the fourteen (the run of one that makes none is the loop it was, and no more)
string(REGEX MATCHALL "if \\(!purr_gk\\.ordered\\) purr_scratch_reset\\(purr_mark\\)" lets_go "${generated}")
list(LENGTH lets_go lets_go_count)
if(NOT lets_go_count EQUAL 1)
    message(FATAL_ERROR "world_put_off_shares: ${lets_go_count} logs' runs let go of text after each entry, and one system makes any (Count)")
endif()
# No row reads the thread's own log (purr_task_gather, which costs a row more than a local does): each function
# with a system's rows in it reads it once, before them, and hands it down as `purr_log`. So every place the
# game's C names the thread's is one of those reads, and there are some
# (the reads are marked first: a match with a `;` in it is two of a list's elements)
string(REGEX MATCHALL "purr_task_gather" named "${generated}")
string(REPLACE "\n    purr_gather *const purr_log = purr_task_gather; // Read once: its rows are handed it\n" "\n@read@\n" marked "${generated}")
string(REGEX MATCHALL "@read@" read_once "${marked}")
list(LENGTH named named_count)
list(LENGTH read_once read_count)
if(read_count EQUAL 0 OR NOT named_count EQUAL read_count)
    message(FATAL_ERROR "world_put_off_shares names the thread's own log ${named_count} times, and ${read_count} of them are a function's one read of it before its rows: a row tests it")
endif()
string(FIND "${generated}" "static void purr_replay_some_Count(" count_at)
string(FIND "${generated}" "if (!purr_gk.ordered) purr_scratch_reset(purr_mark);" lets_go_at)
string(FIND "${generated}" "static void purr_replay_share_Count(" count_end)
if(count_at EQUAL -1 OR lets_go_at LESS count_at OR lets_go_at GREATER count_end)
    message(FATAL_ERROR "world_put_off_shares: the log's run that lets go of text after each entry isn't Count's")
endif()
