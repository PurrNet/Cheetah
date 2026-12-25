# The E2E pins values/layouts. Also guard the constant-size entity-load path:
# correctness alone would accept the old generic per-lane memcpy calls.
file(READ "${GAME_C}" generated)
foreach(component IN ITEMS LoadBytes LoadPair LoadWide LoadTag LoadOptional
        purr_local_component_LoadBytes purr_local_component_LoadPair purr_local_component_LoadWide purr_local_component_LoadTag)
    string(FIND "${generated}" "PURR_HELPER bool purr_load_${component}_at(" begin) # The copies: purr_load_<C> finds the place and calls it
    if(begin LESS 0)
        message(FATAL_ERROR "missing ${component} load helper")
    endif()
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    if(end LESS 0)
        message(FATAL_ERROR "unterminated ${component} load helper")
    endif()
    string(SUBSTRING "${tail}" 0 ${end} body)
    if(body MATCHES "purr_table_gather" OR body MATCHES "purr_table_get"
            OR NOT body MATCHES "memcpy\\([^\n]*purr_page_data\\(purr_pages\\[[^\n]*, [124]\\);")
        message(FATAL_ERROR "${component} must load through fixed-size lane copies")
    endif()
endforeach()
