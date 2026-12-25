# An Entity<Enemy> is an Entity in a world's bytes, so a field changed from one to the other is no change of layout:
# - two games that differ in that alone have one header but for its first line, so one game hash, and a reload keeps
#   the world where it is;
# - the layout description (--layout) names such a field as the plain one's is named, in every container, so where
#   the same edit changes something else the handles carry over by name instead of starting again as null;
# - a waiting task whose frame holds one carries over likewise: the tables of tasks have one fingerprint;
# - the C# a game's types have (purrc --csharp-data) holds the handle, PurrNet.Cheetah.Entity, for either: a field
#   of a type C# has none of is left out of its struct, and this one isn't.
#
# cmake -DPURRC=<purrc> -DOUT=<a folder> -P entity_of_layout.cmake
set(plain_fields [=[
struct Slot { Entity who; int weight; }
singleton Squad
{
    Entity leader;
    Entity? maybe;
    List<Entity> all;
    Entity[4] four;
    Map<int, Entity> byRank;
    Slot slot;
    List<Slot> slots;
    int done;
}
]=])
string(REPLACE "Entity" "Entity<Enemy>" typed_fields "${plain_fields}")
set(common [=[
component Enemy { int rank; }
scene Main { }
async void Visit(List<Slot> slots, mut Squad squad)
{
    await Wait.Ticks(1);
    squad.done = slots.count;
}
event(EarlySpawned) Setup(with Main, mut Squad squad)
{
    Visit(squad.slots, squad);
}
]=])
foreach(kind IN ITEMS plain typed)
    file(MAKE_DIRECTORY "${OUT}/${kind}")
    file(WRITE "${OUT}/${kind}.purr" "${${kind}_fields}${common}")
    execute_process(COMMAND "${PURRC}" "${OUT}/${kind}.purr" -o "${OUT}/${kind}" --name game --layout
        RESULT_VARIABLE result ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} failed: ${diagnostics}")
    endif()
    file(READ "${OUT}/${kind}/game.c" ${kind}_generated)
    file(READ "${OUT}/${kind}/game.h" ${kind}_header)
    string(REGEX MATCH "\\.hash = 0x[0-9A-F]+" ${kind}_hash "${${kind}_generated}")
    if(NOT ${kind}_hash)
        message(FATAL_ERROR "${kind} has no game hash")
    endif()
    string(REGEX MATCH "\"Visit [0-9A-F]+\"" ${kind}_task "${${kind}_generated}")
    if(NOT ${kind}_task)
        message(FATAL_ERROR "${kind} has no Visit task fingerprint")
    endif()
    # The header but for its first line, which names files (the simulation's identity is in game_identity.c)
    string(FIND "${${kind}_header}" "\n" first) # (A REPLACE of "^..." takes every line)
    string(SUBSTRING "${${kind}_header}" ${first} -1 rest)
    set(${kind}_rest "${rest}")
    # The layout's own lines: every field and type it names
    string(REGEX MATCHALL "\n    {\"[^\n]*" ${kind}_layout "${${kind}_generated}")
    # The C# a game's types have (purrc --csharp-data): the handle, for either
    execute_process(COMMAND "${PURRC}" "${OUT}/${kind}.purr" --csharp-data
        RESULT_VARIABLE result OUTPUT_VARIABLE ${kind}_csharp ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} --csharp-data failed: ${diagnostics}")
    endif()
    foreach(field IN ITEMS
            "public global::PurrNet.Cheetah.Entity leader;"
            "public global::PurrNet.Cheetah.Entity? maybe;"
            "public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Entity> all;"
            "public global::System.Collections.Generic.Dictionary<int, global::PurrNet.Cheetah.Entity> byRank;"
            "public global::PurrNet.Cheetah.Entity who;")
        string(FIND "${${kind}_csharp}" "${field}" found)
        if(found LESS 0)
            message(FATAL_ERROR "the ${kind} game's C# data lacks '${field}':\n${${kind}_csharp}")
        endif()
    endforeach()
endforeach()

if(NOT typed_fields MATCHES "List<Entity<Enemy>>" OR NOT typed_fields MATCHES "Map<int, Entity<Enemy>>")
    message(FATAL_ERROR "the typed game doesn't say Entity<Enemy> where the plain one says Entity")
endif()
if(NOT plain_rest STREQUAL typed_rest)
    message(FATAL_ERROR "an Entity<Enemy> field makes another header than an Entity: ${OUT}/plain/game.h, ${OUT}/typed/game.h")
endif()
if(NOT plain_hash STREQUAL typed_hash)
    message(FATAL_ERROR "an Entity<Enemy> field makes another layout than an Entity (${plain_hash}, ${typed_hash}): a reload would carry the world over instead of keeping it")
endif()
foreach(field IN ITEMS
        "\"leader\", \"Entity\""
        "\"maybe\", \"Entity?\""
        "\"all\", \"List<Entity>\""
        "\"four\", \"Entity[4]\""
        "\"byRank\", \"Map<int, Entity>#map-order-2\""
        "\"who\", \"Entity\""
        "\"slots\", \"List<Slot>\"")
    foreach(kind IN ITEMS plain typed)
        string(FIND "${${kind}_generated}" "${field}" found)
        if(found LESS 0)
            message(FATAL_ERROR "the ${kind} game's layout lacks ${field}: a field changed between Entity and Entity<Enemy> would start again as null")
        endif()
    endforeach()
endforeach()
if(NOT plain_layout STREQUAL typed_layout)
    message(FATAL_ERROR "the two games describe their layouts differently: ${OUT}/plain/game.c, ${OUT}/typed/game.c")
endif()
if(typed_layout MATCHES "Entity<")
    message(FATAL_ERROR "the layout names a field by what its entity is expected to have, which a reload would take for another type")
endif()
if(NOT plain_task STREQUAL typed_task)
    message(FATAL_ERROR "a task whose frame holds an Entity<Enemy> has another fingerprint than one that holds an Entity (${plain_task}, ${typed_task}): it would be dropped at a reload")
endif()
message(STATUS "one layout: ${plain_hash}, ${plain_task}")
