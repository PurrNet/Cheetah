foreach(source IN ITEMS GAME_C GAME_H)
    if(NOT DEFINED ${source} OR NOT EXISTS "${${source}}")
        message(FATAL_ERROR "${source} must name its generated sparse_cache file")
    endif()
endforeach()
file(READ "${GAME_C}" generated)
file(READ "${GAME_H}" header)
foreach(required IN ITEMS "#define PURR_ROWS_CACHE_ABI 1" "struct purr_rows_cache *purr_rows_cache;")
    string(FIND "${header}" "${required}" found)
    if(found LESS 0)
        message(FATAL_ERROR "missing private cache ownership marker: ${required}")
    endif()
endforeach()

function(function_body name output)
    string(REGEX MATCH "\n(void|bool|uint32_t|uint64_t) ${name}\\([^\n]*\n\\{" signature "${generated}")
    if(NOT signature)
        message(FATAL_ERROR "missing generated ${name} definition")
    endif()
    string(FIND "${generated}" "${signature}" begin)
    string(SUBSTRING "${generated}" ${begin} -1 tail)
    string(FIND "${tail}" "\n}\n" end)
    if(end LESS 0)
        message(FATAL_ERROR "unterminated generated ${name}")
    endif()
    string(SUBSTRING "${tail}" 0 ${end} body)
    set(${output} "${body}" PARENT_SCOPE)
endfunction()

function_body(purr_world_copy copy)
if(copy MATCHES "purr_rows_cache")
    message(FATAL_ERROR "world_copy must leave the destination's owned cache alone")
endif()
function_body(purr_world_hash hash)
if(hash MATCHES "purr_rows_cache")
    message(FATAL_ERROR "selection cache pointers and metadata must not affect world hashes")
endif()
function_body(purr_world_free free)
if(NOT free MATCHES "purr_rows_cache_free\\(")
    message(FATAL_ERROR "world_free must release its cache ownership")
endif()
function_body(purr_world_pack pack)
string(FIND "${pack}" "header->purr_rows_cache = NULL;" clear)
string(FIND "${pack}" "purr_write_bytes" write)
if(clear LESS 0 OR write LESS 0 OR NOT clear LESS write)
    message(FATAL_ERROR "raw packing must clear the cache pointer before writing its header")
endif()
function_body(purr_world_unpack unpack)
string(FIND "${unpack}" "memcpy(w, data, sizeof *w);" read)
string(FIND "${unpack}" "w->purr_rows_cache = NULL;" clear)
string(FIND "${unpack}" "purr_entities_unpack" decode)
if(read LESS 0 OR clear LESS read OR decode LESS clear)
    message(FATAL_ERROR "raw unpacking must discard a received cache pointer before decoding can fail")
endif()
function_body(purr_world_tick_on tick)
string(FIND "${tick}" "purr_rows_cache_prepare(" prepare)
string(FIND "${tick}" "purr_run_systems(" run)
if(prepare LESS 0 OR run LESS 0 OR NOT prepare LESS run)
    message(FATAL_ERROR "selection caches must be prepared serially before systems/tasks run")
endif()
foreach(required IN ITEMS "purr_rows_cache_find(" "purr_rows_plan_prepare(" "purr_page_refs(page) == UINT32_MAX"
        "static __attribute__((noinline)) void purr_task_Update_slow("
        "if (purr_pieces != 1u) goto purr_fallback;"
        "purr_page_refs(purr_pages_Item[purr_lane]) != 1u) goto purr_fallback;" # Only the lanes Update writes: their mask before it
        "purr_page_now->hashed = UINT32_MAX;"
        "purr_task_Update_slow(purr_world_v, purr_task, purr_pieces);"
        "memcmp(p->filter, filter" "entry->rows != purr_table_rows"
        "// Update's rows, selecting cached sparse indices in order"
        "const purr_rows_chunk *purr_selection"
        "const uint16_t *purr_selected = purr_selection->selected;"
        "const uint32_t purr_i = purr_selected[purr_pick];"
        "#if !defined(__wasm__)"
        "const bool purr_prefetch = purr_selection->pass < (purr_selection->rows + 63u) / 64u;"
        "purr_prefetch && purr_warm < purr_to"
        "purr_warm < purr_to && purr_warm - purr_from < 4u"
        "if (purr_prefetch && purr_to - purr_pick > 4u) {"
        "const uint32_t purr_prefetch_i = purr_selected[purr_pick + 4u];"
        # (The first lane its rows copy: `ordinal`, lane 0, is none of what the system reads or writes)
        "__builtin_prefetch(purr_col_Item[1] + (size_t)purr_prefetch_i * 4u, 1, 3);"
        "purr_cached && purr_cached->pass < (purr_cached->rows + 15u) / 16u"
        "purr_rows_cache_lower(purr_cached, purr_from)"
        "purr_rows_cache_lower(purr_cached, purr_to)")
    string(FIND "${generated}" "${required}" found)
    if(found LESS 0)
        message(FATAL_ERROR "missing validated private cache path: ${required}")
    endif()
endforeach()

# A component a system changes has the lanes its rows only read in a table of their own: loaded ahead from there, as the
# table of those it writes has none of them (an offset from NULL, which Linux's sanitizers alone stop at)
file(READ "${READ_LANES_C}" read_lanes)
foreach(lane IN ITEMS 4 5) # match_clock_kept.purr's Stepped: `other` and `spare.x`
    string(FIND "${read_lanes}" "__builtin_prefetch(purr_in_Item[${lane}] + (size_t)purr_prefetch_i * 4u, 0, 3);" found)
    string(FIND "${read_lanes}" "__builtin_prefetch(purr_col_Item[${lane}]" written)
    if(found LESS 0 OR NOT written LESS 0)
        message(FATAL_ERROR "lane ${lane}, which Stepped only reads, isn't loaded ahead from purr_in_Item")
    endif()
endforeach()
