# Guard reads_some_used: partial-lane helpers (purr_gather_some_*, purr_load_some_*,
# purr_blend_some_*, purr_prev_some_*) are emitted only for components that a view
# actually reads partially or blends via purr_prev_blended_*.
foreach(var IN ITEMS NO_VIEWS_C WITH_VIEWS_C PURRC WORK_DIR)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "${var} must be defined")
    endif()
endforeach()
foreach(var IN ITEMS NO_VIEWS_C WITH_VIEWS_C PURRC)
    if(NOT EXISTS "${${var}}")
        message(FATAL_ERROR "${var} does not exist: ${${var}}")
    endif()
endforeach()

function(require text what why)
    string(FIND "${text}" "${what}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "reads_some_codegen: ${why} (missing: ${what})")
    endif()
endfunction()

function(refuse text what why)
    string(FIND "${text}" "${what}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "reads_some_codegen: ${why} (found: ${what})")
    endif()
endfunction()

# 1. A game with no views (rows.purr, which has many float-bearing components) emits none of them.
file(READ "${NO_VIEWS_C}" no_views)
refuse("${no_views}" "purr_load_some_" "game with no views should not emit purr_load_some_*")
refuse("${no_views}" "purr_gather_some_" "game with no views should not emit purr_gather_some_*")
refuse("${no_views}" "purr_blend_some_" "game with no views should not emit purr_blend_some_*")
refuse("${no_views}" "purr_prev_some_" "game with no views should not emit purr_prev_some_*")

# 2. A game with views (view_reads.purr) keeps partial helpers for Wide and Material, omits Hops.
file(READ "${WITH_VIEWS_C}" with_views)
require("${with_views}" "purr_load_some_Wide_at(" "view_reads needs purr_load_some_Wide_at")
require("${with_views}" "purr_gather_some_Wide(" "view_reads needs purr_gather_some_Wide")
require("${with_views}" "purr_blend_some_Wide(" "view_reads needs purr_blend_some_Wide")
require("${with_views}" "purr_prev_some_Wide(" "view_reads needs purr_prev_some_Wide")
require("${with_views}" "purr_load_some_Material_at(" "view_reads needs purr_load_some_Material_at")
require("${with_views}" "purr_gather_some_Material(" "view_reads needs purr_gather_some_Material")
refuse("${with_views}" "purr_load_some_Hops_at(" "Hops is never partially read or blended")

# 3. A mixed game with views emits partial helpers only for components a view actually reads/blends.
file(MAKE_DIRECTORY "${WORK_DIR}")
set(mixed_purr "${WORK_DIR}/mixed.purr")
file(WRITE "${mixed_purr}" [=[
scene Main { }

component SimOnly { float x; int id; }
component TagOnly { float x; int id; }
component WholeView { float x; int id; }
component PartView { float x; float y; int id; }
component QueryWhole { float x; int id; }

local singleton Out { float acc; int n; }

event(EarlySpawned) Setup(with Main)
{
    Spawn(SimOnly { x = 1.0, id = 1 }, TagOnly { x = 2.0, id = 2 }, WholeView { x = 3.0, id = 3 }, PartView { x = 4.0, y = 5.0, id = 4 }, QueryWhole { x = 6.0, id = 5 });
}

system Step(mut SimOnly s, mut TagOnly t, mut WholeView w, mut PartView p, mut QueryWhole q)
{
    s.x += 1.0;
    t.x += 1.0;
    w.x += 1.0;
    p.x += 1.0;
    q.x += 1.0;
}

view DrawWhole(WholeView w, with TagOnly, mut Out o)
{
    o.acc += w.x + float(w.id);
    o.n += w.id;
}

view DrawPart(PartView p, mut Out o)
{
    o.acc += p.x;
}

view DrawQuery(query (QueryWhole q) rows, mut Out o)
{
    foreach (var r in rows)
    {
        o.acc += r.q.x + float(r.q.id);
        o.n += r.q.id;
    }
}
]=])

execute_process(
    COMMAND "${PURRC}" "${mixed_purr}" -o "${WORK_DIR}" --name game
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "reads_some_codegen: purrc failed on mixed.purr (${rc}):\n${out}\n${err}")
endif()

file(READ "${WORK_DIR}/game.c" mixed_c)
refuse("${mixed_c}" "purr_load_some_SimOnly_at(" "SimOnly is never read by any view")
refuse("${mixed_c}" "purr_prev_some_SimOnly(" "SimOnly is never blended by any view")
refuse("${mixed_c}" "purr_load_some_TagOnly_at(" "TagOnly is only in a view with-filter")
refuse("${mixed_c}" "purr_prev_some_TagOnly(" "TagOnly is only in a view with-filter")

require("${mixed_c}" "purr_load_some_WholeView_at(" "WholeView blends via purr_prev_blended_WholeView")
require("${mixed_c}" "purr_prev_some_WholeView(" "WholeView blends via purr_prev_some_WholeView")
require("${mixed_c}" "purr_load_some_PartView_at(" "PartView is partially read by DrawPart")
require("${mixed_c}" "purr_gather_some_PartView(" "PartView is partially read by DrawPart")
require("${mixed_c}" "purr_blend_some_PartView(" "PartView is partially blended by DrawPart")
require("${mixed_c}" "purr_load_some_QueryWhole_at(" "QueryWhole blends in DrawQuery rows")
require("${mixed_c}" "purr_prev_some_QueryWhole(" "QueryWhole blends in DrawQuery rows")
