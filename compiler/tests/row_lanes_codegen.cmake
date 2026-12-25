if(NOT DEFINED GAME_C OR NOT EXISTS "${GAME_C}")
    message(FATAL_ERROR "GAME_C must name the generated row_lanes C file")
endif()
file(READ "${GAME_C}" generated)
include("${CMAKE_CURRENT_LIST_DIR}/calls_as_written.cmake")
calls_as_written(generated)

# The text of one function, from the line that names it to its closing brace
function(function_body start output)
    string(FIND "${generated}" "${start}" begin)
    if(begin EQUAL -1)
        message(FATAL_ERROR "row_lanes is missing: ${start}")
    endif()
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

function(require body what why)
    string(FIND "${body}" "${what}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "row_lanes: ${why} (missing: ${what})")
    endif()
endfunction()

function(refuse body what why)
    string(FIND "${body}" "${what}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "row_lanes: ${why} (found: ${what})")
    endif()
endfunction()

# Step's rows: the lane its test reads, the test, then the rest for the rows it lets through, and never the
# whole component
function_body("PURR_ROWS void purr_rows_Step_0(" step)
require("${step}" "if (!purr_guard_Step(purr_w" "Step's rows don't ask its guard")
require("${step}" "memcpy((uint8_t *)&purr_v0 + " "Step's rows don't copy lanes of their own")
refuse("${step}" "purr_gather_Fat(" "Step's rows copy the whole component")
string(FIND "${step}" "if (!purr_guard_Step(" guard_at)
string(FIND "${step}" "purr_system_Step(" call_at)
string(FIND "${step}" "purr_scatter_some_Fat(" put_at)
if(NOT (guard_at LESS call_at AND call_at LESS put_at))
    message(FATAL_ERROR "row_lanes: Step's rows should test, then run, then put back")
endif()

# A guard is each test its code starts with, the parts of an `||` apart
function_body(" bool purr_guard_Count(" count)
require("${count}" "if ((f->kind != Kind_Human)) return true;" "Count's guard lacks its first test")
require("${count}" "if ((!f->live)) return true;" "Count's guard lacks its second test")
function_body(" bool purr_guard_Empty(" empty)
require("${empty}" "purr_list_count(f->cargo) == 0" "Empty's guard doesn't read its list's count")

function_body(" bool purr_guard_Tell(" tell)
require("${tell}" "f->tally.a > " "Tell's guard doesn't read its struct's field where it is")
refuse("${tell}" "purr_copy_" "Tell's guard copies the struct for the one field")

# Only the plain part of a test is a guard: the rest is the code's, for the rows that part lets through
function_body(" bool purr_guard_Lead(" lead)
refuse("${lead}" "purr_has_Fat" "Lead's guard asks the world, which isn't a plain test")
# A system that reaches the world still puts back only the lanes it writes, and copies only those it reads
function_body("PURR_ROWS void purr_rows_Reach_0(" reach)
refuse("${reach}" "purr_gather_Fat(" "Reach's rows copy the whole component")
refuse("${reach}" "purr_scatter_Fat(" "Reach's rows put back the whole component")
function_body("PURR_ROWS void purr_rows_Lead_0(" lead_rows)
refuse("${lead_rows}" "purr_gather_Fat(" "Lead's rows copy the whole component")
require("${lead_rows}" "purr_scatter_some_Fat(" "Lead's rows don't put back the lanes it writes alone")

# A row its guard reads nothing of a component for is handed none of it there
function_body("PURR_ROWS void purr_rows_Flag_0(" flag)
refuse("${flag}" "purr_guard_Flag" "Flag starts with no test, yet has a guard")
refuse("${flag}" "purr_gather_Fat(" "Flag's rows copy the whole component")

# Calls: a singleton's lists where they are beside a Set of another component, and beside a list of another
# thing to change; a copy where the Set, or the list changed, could be what was handed over
require("${generated}" "purr_function_Visit(purr_w, purr_bindings, &((*f)), PURR_WHERE_RUN(PURR_IN_MATCH, 3736u), (*ground));"
    "Visit is handed a copy of the ground, though it Sets another component")
require("${generated}" "purr_function_Append(purr_w, purr_bindings, purr_copy_Other(row.o), row.entity"
    "Append isn't handed a copy of the component it Sets")
require("${generated}" "purr_function_Route((*ground), purr_copy_Fat((*f)), "
    "Route should read the ground where it is, and a copy of the Fat whose path it changes")

# A view that runs once makes its rows where its code first names its query: after the return before it,
# and not in the function that runs it
function_body(" void purr_view_Early(" early)
string(FIND "${early}" "if (!gate->open)" gate_at)
string(FIND "${early}" "purr_q0 = purr_query_Early_0(purr_vf->w" fill_at)
if(gate_at EQUAL -1 OR fill_at EQUAL -1 OR NOT gate_at LESS fill_at)
    message(FATAL_ERROR "row_lanes: Early should make its rows after its early return")
endif()
function_body("static void purr_run_view_Early(" early_run)
refuse("${early_run}" "purr_query_Early_0(" "Early's rows are made before it runs")
require("${early_run}" "const purr_view_frame purr_frame = {" "Early isn't handed what its rows are made from")
function_body(" void purr_view_Hands(" hands)
require("${hands}" "purr_q0 = purr_query_Hands_0(purr_vf->w" "Hands doesn't make its rows")

# A component with a [Position] field: a view copies some of its lanes, the corrected ones among them, and
# corrects the copy
function_body("static void purr_run_view_Each(" each)
require("${each}" "purr_gather_some_Fat(&purr_v0" "Each copies the whole component")
require("${each}" "purr_correct_view_Fat(purr_l, purr_w, purr_ent[purr_i], &purr_v0);" "Each doesn't correct its copy")
