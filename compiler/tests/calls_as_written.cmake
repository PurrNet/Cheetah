# Generated C's calls spelled as the checks read them: a call handed its caches from its caller's,
# `purr_function_X_lc(purr_lc + N, a)` or `purr_function_X_lc(purr_list_caches(...), a)`, is
# checked as `purr_function_X(a)`.
# A routine's own code, `purr_function_X_lc(purr_list_cache *const purr_lc, ...)`, and its wrapper's call of
# it are left as they are.
macro(calls_as_written variable)
    string(REGEX REPLACE "_lc\\((purr_lc \\+ [0-9]+|purr_list_caches\\([^)]*\\)), " "(" ${variable} "${${variable}}")
endmacro()
