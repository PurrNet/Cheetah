foreach(source IN ITEMS GAME_C SCENE_C)
    if(NOT DEFINED ${source} OR NOT EXISTS "${${source}}")
        message(FATAL_ERROR "${source} must name its generated C file")
    endif()
endforeach()
file(READ "${GAME_C}" generated)

function(rows_body text system selection output)
    string(FIND "${text}" "// ${system}'s rows, ${selection}," begin)
    if(begin LESS 0)
        message(FATAL_ERROR "missing ${system} ${selection} rows")
    endif()
    string(SUBSTRING "${text}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    if(end LESS 0)
        message(FATAL_ERROR "unterminated ${system} ${selection} rows")
    endif()
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

foreach(system IN ITEMS Update Record)
    rows_body("${generated}" "${system}" "selecting sparse matching bits in order" body)
    foreach(required IN ITEMS
        "purr_to - purr_base < 16u ? purr_to : purr_base + 16u"
        "if (purr_end - purr_base == 16u) {"
        "memcpy(&purr_presence, purr_pres_NeededA + purr_base, sizeof purr_presence);"
        "memcpy(&purr_presence, purr_pres_NeededB + purr_base, sizeof purr_presence);"
        "memcpy(&purr_presence, purr_pres_SkippedA + purr_base, sizeof purr_presence);"
        "memcpy(&purr_presence, purr_pres_SkippedB + purr_base, sizeof purr_presence);"
        "purr_mask = (purr_signs16)(purr_presence != (purr_bytes16){0});"
        "purr_mask &= (purr_signs16)(purr_presence == (purr_bytes16){0});"
        "__builtin_ia32_pmovmskb128(purr_mask)"
        "__builtin_wasm_bitmask_i8x16(purr_mask)"
        "(uint32_t)(purr_mask[purr_lane] != 0) << purr_lane"
        "purr_scan < purr_end"
        "<< (purr_scan - purr_base)"
        "while (purr_bits) {\n            const uint32_t purr_i = purr_base + (uint32_t)__builtin_ctz(purr_bits);"
        "purr_bits &= purr_bits - 1u;")
        string(FIND "${body}" "${required}" found)
        if(found LESS 0)
            message(FATAL_ERROR "${system} is missing its bounded sparse mask path: ${required}")
        endif()
    endforeach()
endforeach()
string(FIND "${generated}" "if (purr_pass < (purr_to - purr_from + 15u) / 16u) purr_rows_Update_" found)
if(found LESS 0)
    message(FATAL_ERROR "Update must select its sparse mask variant only for rare matches")
endif()
# Apart loops still visit/copy skipped rows, and scenes use the established
# index-selection/ordinary paths rather than the sparse-only vector mask.
string(FIND "${generated}" "// Update's rows, each lane it changes read in one place and written in another" begin)
if(begin LESS 0)
    message(FATAL_ERROR "missing Update's apart rows")
endif()
string(SUBSTRING "${generated}" ${begin} -1 tail)
string(FIND "${tail}" "\n}\n" end)
string(SUBSTRING "${tail}" 0 ${end} apart)
if(apart MATCHES "purr_bits" OR NOT apart MATCHES "do \\{" OR NOT apart MATCHES "break;")
    message(FATAL_ERROR "Update's apart rows must retain copying through skipped rows")
endif()
file(READ "${SCENE_C}" scenes)
foreach(system IN ITEMS ArenaVisit OutsideVisit)
    string(FIND "${scenes}" "// ${system}'s rows, selecting sparse matching bits" found)
    if(NOT found LESS 0)
        message(FATAL_ERROR "scene-filtered ${system} must retain its existing filtering paths")
    endif()
endforeach()
