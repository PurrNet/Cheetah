# Checks which systems in grid_scatter.purr emitted parallel keyed scatter code
# and which loops were kept strictly serial.
file(READ "${GEN_C}" src)

function(check_scattered fn want)
    string(FIND "${src}" "PURR_CODE void purr_system_${fn}(" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR "System ${fn} not found in ${GEN_C}")
    endif()
    string(FIND "${src}" "purr_scatter_${fn}_0_p1(" has_scat)
    if(want AND has_scat EQUAL -1)
        message(FATAL_ERROR "Expected ${fn} to be scattered, but purr_scatter_${fn}_0_p1 was not emitted")
    endif()
    if(NOT want AND NOT has_scat EQUAL -1)
        message(FATAL_ERROR "Expected ${fn} NOT to be scattered, but purr_scatter_${fn}_0_p1 was emitted")
    endif()
endfunction()

foreach(fn FillOpen FillSized AccumKeep SecondMake FillSmall)
    check_scattered(${fn} TRUE)
endforeach()

foreach(fn FillOpenSerial FillSizedSerial AccumKeepSerial SecondMakeSerial FillSmallSerial
           NoScatterNeighbour NoScatterTwoKeys NoScatterOuterTotal NoScatterEffectCall NoScatterHelper
           NoScatterExtern NoScatterTask)
    check_scattered(${fn} FALSE)
endforeach()
