# The C of a game where the schedule's typed references say which reads an entry's share goes by
# (e2e/world_put_off_typed.purr). An entity the log's run reads is found by the row, and joins what the entry's
# share is worked out from, only where an entry may write what's read of it: Close's, Same's and Turned's (a
# foe's Health, an ally's that can be a Foe's), and Tip's, a function's, whoever calls it. Apart's and Trail's
# reads are of a post's Health, which no entry writes: no place is found for them, and Trail, which reads a post
# it finds in what it edits, has a log that's shared out all the same.
if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated world_put_off_typed C file")
endif()
file(READ "${GAME_C}" generated)
foreach(required IN ITEMS
    "static void purr_replay_share_Apart(void *purr_context, const uint32_t purr_task)"
    "static void purr_replay_share_Close(void *purr_context, const uint32_t purr_task)"
    "static void purr_replay_share_Same(void *purr_context, const uint32_t purr_task)"
    "static void purr_replay_share_Turned(void *purr_context, const uint32_t purr_task)"
    "static void purr_replay_share_Lends(void *purr_context, const uint32_t purr_task)"
    "static void purr_replay_share_Trail(void *purr_context, const uint32_t purr_task)"
    # A read that's a target comes before the write in Close, Same and Turned, and after it in Tip's block
    "const purr_location purr_gr0 = purr_entity_location(&purr_w->entities, "
    "uint32_t purr_gto = purr_gather_share(purr_gr0, "
    "const purr_location purr_gr1 = purr_entity_location(&purr_w->entities, "
    "purr_gto = purr_gather_share_with(purr_gto, purr_gather_share(purr_gr1, "
    # A write through an Entity<Foe> asks the place the row logged whether its entity is one
    "purr_at_Foe(purr_w, purr_gl0) ? purr_world_edit_Health_at("
    # What the log's run reads of a post, by its reference, where no entry writes it
    "purr_tryget_Health(purr_w, purr_through_Post(purr_w, ")
    string(FIND "${generated}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "world_put_off_typed is missing: ${required}")
    endif()
endforeach()
# Four reads are targets, and no other: Apart's two and Trail's one are of what no entry writes
string(REGEX MATCHALL "const purr_location purr_gr[0-9]+ = " reads "${generated}")
list(LENGTH reads count)
if(NOT count EQUAL 4)
    message(FATAL_ERROR "world_put_off_typed finds ${count} entities its entries read, where four are targets: "
        "Close's, Same's, Turned's and Tip's")
endif()
