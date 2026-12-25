# Text compared in capitals or small letters is folded as it is read: the generated C makes no copy of either side
# where both are folded the same way, or one is (`purr_str_compare_folded`, `purr_str_eq_folded`, `purr_str_folds_to`).
file(READ "${GAME_C}" game)
foreach(wanted
        "purr_str_compare_folded\\(a, b, true\\)"
        "purr_str_eq_folded\\("
        "purr_str_folds_to\\([^;]*, false\\)")
    if(NOT game MATCHES "${wanted}")
        message(FATAL_ERROR "The generated C has no ${wanted}: text is copied to be compared ignoring case")
    endif()
endforeach()
if(game MATCHES "purr_str_compare\\(purr_str_to_upper\\(a\\)")
    message(FATAL_ERROR "The sort ignoring case still copies its texts")
endif()
