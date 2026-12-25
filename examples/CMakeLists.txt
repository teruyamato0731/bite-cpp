set(bite_examples basic composite optional variant decode_into span string_view constexpr schema
    custom_codec custom_validation custom_variable custom_count uart_payload)

include(CheckCXXSourceCompiles)
# Recheck when the selected C++ standard changes in this build directory.
unset(BITE_HAS_INPLACE_VECTOR CACHE)
check_cxx_source_compiles("
    #include <version>
    #if !defined(__cpp_lib_inplace_vector) || __cpp_lib_inplace_vector < 202406L
    #error inplace_vector unavailable
    #endif
    #include <inplace_vector>
    auto main() -> int {}
" BITE_HAS_INPLACE_VECTOR)
if(BITE_HAS_INPLACE_VECTOR)
    list(APPEND bite_examples inplace_vector custom_inplace_vector)
endif()

foreach(example IN LISTS bite_examples)
    set(target bite_${example}_example)
    add_executable(${target} ${example}.cpp)
    target_link_libraries(${target} PRIVATE bite::bite)

    if(BITE_BUILD_TESTS)
        add_test(NAME ${target} COMMAND ${target})
    endif()
endforeach()

# Exercise the actual C++26 codecs with exceptions and RTTI disabled.
foreach(example IN ITEMS inplace_vector custom_inplace_vector)
    if(TARGET bite_${example}_example)
        target_compile_options(bite_${example}_example PRIVATE
            $<$<CXX_COMPILER_ID:GNU,Clang>:-fno-exceptions;-fno-rtti>)
    endif()
endforeach()
