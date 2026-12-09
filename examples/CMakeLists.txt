foreach(example IN ITEMS basic composite decode_into optional variant constexpr span string_view)
    set(target bite_${example}_example)
    add_executable(${target} ${example}.cpp)
    target_link_libraries(${target} PRIVATE bite::bite)

    if(BITE_BUILD_TESTS)
        add_test(NAME ${target} COMMAND ${target})
    endif()
endforeach()
