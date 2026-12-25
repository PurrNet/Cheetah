# A flags enum is an enum whose value is any of its members together.
# So:
# - in generated C it is the int, byte or ushort an enum is, with a constant for each member: a bit of its own for a
#   member with no value;
# - the layout description (--layout) says a field of one as PURR_LAYOUT_FLAGS, with the enum's members and this
#   build's numbers, which is what a reload carries the value over by, member by member (platform/src/migrate.c,
#   carry_flags), in a singleton, a struct and a T? alike; an enum beside it stays PURR_LAYOUT_ENUM;
# - a build whose members have other bits is another layout, with another game hash: no reload keeps the bytes;
# - the C# a game's types have (--csharp-data) marks it [Flags], with every member's number, and the outline says
#   "flags": true: an enum beside it has neither;
# - the same game with a plain enum of the same numbers has none of it: no PURR_LAYOUT_FLAGS, no text made of
#   members' names; and it has the same header, so the same game hash.
#
# cmake -DPURRC=<purrc> -DOUT=<a folder> -P flags_layout.cmake
set(flags_types [=[
flags enum Sides { Left, Right, Top }
enum Kind { One, Two }
struct Wall { Sides sides; int height; }
singleton Room
{
    Sides open;
    Sides? maybe;
    List<Sides> each;
    Wall wall;
    Kind kind;
    string said;
}
scene Main { }
]=])
set(flags_code [=[
event(EarlySpawned) Setup(with Main, mut Room room)
{
    room.open = Sides.Left | Sides.Top;
    room.open ^= ~room.wall.sides;
    if (room.open.Has(Sides.Left) || room.open.HasAny(Sides.Right | Sides.Top)) room.each.Add(Sides(5) & room.open);
    room.said = $"{room.open} {room.kind}";
}
]=])
# One more member, declared before the others: every bit moves
string(REPLACE "{ Left, Right, Top }" "{ Bottom, Left, Right, Top }" moved_types "${flags_types}")
# The same types with a plain enum of the same numbers, and code that joins nothing
string(REPLACE "flags enum Sides { Left, Right, Top }" "enum Sides { Left = 1, Right = 2, Top = 4 }" plain_types "${flags_types}")
set(plain_code [=[
event(EarlySpawned) Setup(with Main, mut Room room)
{
    room.open = Sides.Left;
    if (room.open == Sides.Left && room.wall.sides != Sides.Top) room.each.Add(Sides(5));
    room.said = $"{room.open} {room.kind}";
}
]=])

set(flags_source "${flags_types}${flags_code}")
set(moved_source "${moved_types}${flags_code}")
set(plain_source "${plain_types}${plain_code}")
foreach(kind IN ITEMS flags moved plain)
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
    execute_process(COMMAND "${PURRC}" "${OUT}/${kind}.purr" --csharp-data
        RESULT_VARIABLE result OUTPUT_VARIABLE ${kind}_csharp ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} --csharp-data failed: ${diagnostics}")
    endif()
    execute_process(COMMAND "${PURRC}" "${OUT}/${kind}.purr" --outline
        RESULT_VARIABLE result OUTPUT_VARIABLE ${kind}_outline ERROR_VARIABLE diagnostics)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${kind} --outline failed: ${diagnostics}")
    endif()
endforeach()

# Each member a bit of its own, in the int an enum is
foreach(line IN ITEMS "typedef int32_t Sides;" "Sides_Left = 1," "Sides_Right = 2," "Sides_Top = 4," "Kind_One = 0," "Kind_Two = 1,")
    string(FIND "${flags_header}" "${line}" found)
    if(found LESS 0)
        message(FATAL_ERROR "the flags game's header lacks '${line}': ${OUT}/flags/game.h")
    endif()
endforeach()

# The layout: a flags field by its members' names, wherever it is; the enum beside it as an enum is
foreach(field IN ITEMS
        "\"open\", \"Sides\", PURR_LAYOUT_FLAGS"
        "\"sides\", \"Sides\", PURR_LAYOUT_FLAGS"
        "\"maybe\", \"Sides?\", PURR_LAYOUT_STRUCT"
        "\"value\", \"Sides\", PURR_LAYOUT_FLAGS"
        "\"wall\", \"Wall\", PURR_LAYOUT_STRUCT"
        "\"kind\", \"Kind\", PURR_LAYOUT_ENUM"
        "{\"Left\", Sides_Left}"
        "{\"Right\", Sides_Right}"
        "{\"Top\", Sides_Top}"
        "{\"Sides\", 3, 4, purr_layout_members"
        "{\"Kind\", 2, 4, purr_layout_members")
    string(FIND "${flags_generated}" "${field}" found)
    if(found LESS 0)
        message(FATAL_ERROR "the flags game's layout lacks ${field}: ${OUT}/flags/game.c")
    endif()
endforeach()

# What the game's code does with one: `~` and a number's conversion keep the members' bits (7), and a test is the
# operators it means
foreach(text IN ITEMS "& 7))" "((Sides)(Sides_Left | Sides_Top))")
    string(FIND "${flags_generated}" "${text}" found)
    if(found LESS 0)
        message(FATAL_ERROR "the flags game's code lacks '${text}': ${OUT}/flags/game.c")
    endif()
endforeach()

# Another member before them: the bits move, and the layout is another
foreach(line IN ITEMS "Sides_Bottom = 1," "Sides_Left = 2," "Sides_Right = 4," "Sides_Top = 8,")
    string(FIND "${moved_header}" "${line}" found)
    if(found LESS 0)
        message(FATAL_ERROR "the game with one more member lacks '${line}': ${OUT}/moved/game.h")
    endif()
endforeach()
if(moved_hash STREQUAL flags_hash)
    message(FATAL_ERROR "a game with one more member has the same game hash (${moved_hash}): a reload would keep the world's bytes, whose bits would be other members")
endif()

# C#: [Flags] on the one, with each member's number
string(REGEX MATCHALL "\\[global::System\\.Flags\\]" marks "${flags_csharp}")
list(LENGTH marks count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "the flags game's C# data has ${count} [Flags] enums, not the one:\n${flags_csharp}")
endif()
string(REGEX MATCH "\\[global::System\\.Flags\\]\n    public enum Sides : int\n    {\n        Left = 1,\n        Right = 2,\n        Top = 4,\n    }" found "${flags_csharp}")
if(NOT found)
    message(FATAL_ERROR "the flags game's C# data doesn't declare Sides as a [Flags] enum with its members' numbers:\n${flags_csharp}")
endif()

# The outline: "flags" on the one
string(JSON count LENGTH "${flags_outline}" declarations)
math(EXPR last "${count} - 1")
set(seen "")
foreach(index RANGE ${last})
    string(JSON name GET "${flags_outline}" declarations ${index} name)
    string(JSON kind GET "${flags_outline}" declarations ${index} kind)
    if(NOT kind STREQUAL "enum")
        continue()
    endif()
    string(JSON flags ERROR_VARIABLE none GET "${flags_outline}" declarations ${index} flags)
    if(name STREQUAL "Sides" AND NOT flags STREQUAL "ON")
        message(FATAL_ERROR "the outline doesn't say Sides is a flags enum:\n${flags_outline}")
    endif()
    if(name STREQUAL "Kind" AND NOT none)
        message(FATAL_ERROR "the outline says Kind is a flags enum:\n${flags_outline}")
    endif()
    list(APPEND seen "${name}")
endforeach()
list(FIND seen "Sides" has_sides)
list(FIND seen "Kind" has_kind)
if(has_sides LESS 0 OR has_kind LESS 0)
    message(FATAL_ERROR "the outline lacks the game's enums (${seen}):\n${flags_outline}")
endif()

# A plain enum of the same numbers has none of it
foreach(text IN ITEMS "PURR_LAYOUT_FLAGS" "static const int32_t numbers[")
    string(FIND "${plain_generated}" "${text}" found)
    if(NOT found LESS 0)
        message(FATAL_ERROR "a game with no flags enum has '${text}' in its code: ${OUT}/plain/game.c")
    endif()
endforeach()
foreach(field IN ITEMS "\"open\", \"Sides\", PURR_LAYOUT_ENUM" "\"sides\", \"Sides\", PURR_LAYOUT_ENUM")
    string(FIND "${plain_generated}" "${field}" found)
    if(found LESS 0)
        message(FATAL_ERROR "the plain game's layout lacks ${field}: ${OUT}/plain/game.c")
    endif()
endforeach()
string(FIND "${plain_csharp}" "System.Flags" found)
if(NOT found LESS 0)
    message(FATAL_ERROR "a game with no flags enum has a [Flags] enum in its C# data:\n${plain_csharp}")
endif()
string(FIND "${plain_outline}" "\"flags\"" found)
if(NOT found LESS 0)
    message(FATAL_ERROR "a game with no flags enum has \"flags\" in its outline:\n${plain_outline}")
endif()
# ...and is the same layout: the word is not in the header, so a reload from one to the other keeps the world
if(NOT plain_hash STREQUAL flags_hash)
    message(FATAL_ERROR "a plain enum of the same numbers has another game hash (${plain_hash}, flags ${flags_hash})")
endif()
message(STATUS "flags: ${flags_hash}; one more member: ${moved_hash}; plain: ${plain_hash}")
