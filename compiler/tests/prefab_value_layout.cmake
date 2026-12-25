# A Prefab's value is an int: the place of its prefab among the game's, which another build's prefabs can move.
# So:
# - the layout description (--layout) says the value as an enum of the prefabs' names, with this build's numbers,
#   which is what a reload carries a field over by (platform/src/migrate.c, carry_member), and names a Prefab<Enemy>
#   as it names a Prefab, so a field changed between the two keeps its value;
# - a build with other prefabs is another layout, with another game hash: no reload keeps the bytes where they are;
# - a list, an array or a map that holds such values is copied whole by a reload, so the layout names it with
#   a fingerprint of the game's prefabs, and it starts again where they differ instead of naming other prefabs;
# - a waiting task whose frame holds one is dropped then: the tables of tasks have another fingerprint;
# - a game that names no Prefab has nothing of it: no enum, no constant, no layout line.
#
# cmake -DPURRC=<purrc> -DOUT=<a folder> -P prefab_value_layout.cmake
set(typed_fields [=[
struct Slot { Prefab<Enemy> what; int weight; }
singleton Squad
{
    Prefab<Enemy> next;
    Prefab<Enemy>? maybe;
    List<Prefab<Enemy>> all;
    Prefab<Enemy>[2] two;
    Map<int, Prefab<Enemy>> byRank;
    Slot slot;
    List<Slot> slots;
    int done;
}
]=])
string(REPLACE "Prefab<Enemy>" "Prefab" plain_fields "${typed_fields}")
set(common [=[
component Enemy { int rank; }
scene Main { }
prefab Wolf { Enemy { rank = 1 }; }
prefab Bear { Enemy { rank = 2 }; }
async void Visit(List<Slot> slots, mut Squad squad)
{
    await Wait.Ticks(1);
    squad.done = slots.count;
}
event(EarlySpawned) Setup(with Main, mut Squad squad)
{
    squad.next = Wolf;
    Visit(squad.slots, squad);
    Spawn(squad.next);
}
]=])
# One more prefab, declared before the others: every number moves
set(more "prefab Asp { Enemy; }\n")
# No Prefab anywhere: the same game with ints
string(REPLACE "Prefab<Enemy>" "int" none_fields "${typed_fields}")
string(REPLACE "squad.next = Wolf;" "squad.next = 1;" none_common "${common}")
string(REPLACE "Spawn(squad.next);" "Spawn(Wolf);" none_common "${none_common}")

set(typed_source "${typed_fields}${common}")
set(plain_source "${plain_fields}${common}")
set(moved_source "${typed_fields}${more}${common}")
set(none_source "${none_fields}${none_common}")
foreach(kind IN ITEMS typed plain moved none)
    file(MAKE_DIRECTORY "${OUT}/${kind}")
    file(WRITE "${OUT}/${kind}.purr" "${${kind}_source}")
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
    string(REGEX MATCH "#prefabs-[0-9A-F]+" ${kind}_mark "${${kind}_generated}")
endforeach()

# A Prefab<Enemy> against a Prefab: one header, one layout, one task fingerprint
if(NOT typed_rest STREQUAL plain_rest)
    message(FATAL_ERROR "a Prefab<Enemy> field makes another header than a Prefab: ${OUT}/typed/game.h, ${OUT}/plain/game.h")
endif()
if(NOT typed_hash STREQUAL plain_hash)
    message(FATAL_ERROR "a Prefab<Enemy> field makes another layout than a Prefab (${typed_hash}, ${plain_hash}): a reload would carry the world over instead of keeping it")
endif()
if(NOT typed_layout STREQUAL plain_layout)
    message(FATAL_ERROR "the two games describe their layouts differently: ${OUT}/typed/game.c, ${OUT}/plain/game.c")
endif()
if(typed_layout MATCHES "Prefab<")
    message(FATAL_ERROR "the layout names a field by the component its prefabs have, which a reload would take for another type")
endif()
if(NOT typed_task STREQUAL plain_task)
    message(FATAL_ERROR "a task whose frame holds a Prefab<Enemy> has another fingerprint than one that holds a Prefab (${typed_task}, ${plain_task})")
endif()

# The value alone, in a singleton, a struct and a T?, is an enum of the prefabs' names; in a container it's marked
if(NOT typed_mark)
    message(FATAL_ERROR "the typed game's layout marks no container with its prefabs' fingerprint")
endif()
foreach(field IN ITEMS
        "\"next\", \"Prefab\", PURR_LAYOUT_ENUM"
        "\"what\", \"Prefab\", PURR_LAYOUT_ENUM"
        "\"maybe\", \"Prefab?\", PURR_LAYOUT_STRUCT"
        "\"all\", \"List<Prefab>${typed_mark}\""
        "\"two\", \"Prefab[2]${typed_mark}\""
        "\"byRank\", \"Map<int, Prefab>#map-order-2${typed_mark}\""
        "\"slots\", \"List<Slot>${typed_mark}\""
        "{\"no prefab\", purr_prefab_value_0_no_prefab}"
        "{\"Wolf\", purr_prefab_value_1_Wolf}"
        "{\"Bear\", purr_prefab_value_2_Bear}"
        "{\"Prefab\", 3, 4, purr_layout_members")
    string(FIND "${typed_generated}" "${field}" found)
    if(found LESS 0)
        message(FATAL_ERROR "the typed game's layout lacks ${field}: ${OUT}/typed/game.c")
    endif()
endforeach()
string(FIND "${typed_generated}" "\"slot\", \"Slot\", PURR_LAYOUT_STRUCT" found)
if(found LESS 0)
    message(FATAL_ERROR "a struct that holds a Prefab isn't carried field by field: ${OUT}/typed/game.c")
endif()

# Another prefab before them: the numbers move, the names say which is which, and the containers start again
foreach(field IN ITEMS
        "{\"Asp\", purr_prefab_value_1_Asp}"
        "{\"Wolf\", purr_prefab_value_2_Wolf}"
        "{\"Bear\", purr_prefab_value_3_Bear}"
        "\"next\", \"Prefab\", PURR_LAYOUT_ENUM")
    string(FIND "${moved_generated}" "${field}" found)
    if(found LESS 0)
        message(FATAL_ERROR "the game with one more prefab lacks ${field} in its layout: ${OUT}/moved/game.c")
    endif()
endforeach()
if(moved_hash STREQUAL typed_hash)
    message(FATAL_ERROR "a game with one more prefab has the same game hash (${moved_hash}): a reload would keep the world's bytes, whose Prefab values would name other prefabs")
endif()
if(NOT moved_mark OR moved_mark STREQUAL typed_mark)
    message(FATAL_ERROR "a list of Prefab values is named the same in a build with other prefabs ('${typed_mark}', '${moved_mark}'): a reload would copy it whole, and its values would name other prefabs")
endif()
if(moved_task STREQUAL typed_task)
    message(FATAL_ERROR "a task whose frame holds Prefab values has one fingerprint in a build with other prefabs (${typed_task}): it would carry over naming other prefabs")
endif()

# A game that names no Prefab has nothing of the value
foreach(text IN ITEMS "purr_prefab_value" "#prefabs-" "no prefab" "purr_prefab_choice")
    foreach(part IN ITEMS generated header)
        string(FIND "${none_${part}}" "${text}" found)
        if(NOT found LESS 0)
            message(FATAL_ERROR "a game with no Prefab has '${text}' in its ${part} code: ${OUT}/none")
        endif()
    endforeach()
endforeach()
message(STATUS "typed and plain: ${typed_hash}, ${typed_mark}; one more prefab: ${moved_hash}, ${moved_mark}")
