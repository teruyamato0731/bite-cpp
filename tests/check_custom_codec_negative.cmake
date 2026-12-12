# Run through CTest; a positive control prevents missing headers or a broken
# compiler from being mistaken for an expected constraint failure.
function(compile_case definition)
    set(flags "-std=c++${STANDARD}" "-I${INCLUDE_DIR}")
    if(NOT definition STREQUAL "")
        list(APPEND flags "-D${definition}")
    endif()
    execute_process(
        COMMAND "${CXX}" ${flags} -c "${SOURCE}" -o "${OUTPUT}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr
    )
    if(definition STREQUAL "")
        if(NOT status STREQUAL "0")
            message(FATAL_ERROR "Positive control failed: ${stdout}\n${stderr}")
        endif()
    else()
        if(status STREQUAL "0")
            message(FATAL_ERROR "${definition}: unexpected compile success")
        endif()
        if(NOT "${stdout}\n${stderr}" MATCHES
            "constraints not satisfied|no matching (member )?function")
            message(FATAL_ERROR "${definition}: unexpected diagnostic: ${stdout}\n${stderr}")
        endif()
        message(STATUS "Rejected ${definition}")
    endif()
endfunction()

compile_case("")
foreach(case IN ITEMS DIRECT MUTUAL TUPLE OPTIONAL VARIANT MIXED
        DECODE_SELF DECODE_CONST DECODE_VOLATILE DECODE_RVALUE DECODE_BORROW)
    compile_case("${case}")
endforeach()
file(REMOVE "${OUTPUT}")
