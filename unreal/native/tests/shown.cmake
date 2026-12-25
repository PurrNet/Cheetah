# purr_unreal_shown: a game in which everything changes, and what the bridge says of each frame (shown.c)
file(REMOVE_RECURSE "${OUT}")
execute_process(COMMAND "${PURR}" unity "${GAME}" -o "${OUT}" --dev RESULT_VARIABLE code OUTPUT_VARIABLE said ERROR_VARIABLE said
    TIMEOUT 200)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr didn't build the game (${code}):\n${said}")
endif()
execute_process(COMMAND "${SHOWN}" "${LIBRARY}" "${OUT}" "\"${PURR}\" unity \"${GAME}\" -o \"${OUT}\" --dev --define MORE"
    RESULT_VARIABLE code TIMEOUT 200)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "what's said to have changed isn't what did (${code}): its output is above")
endif()
