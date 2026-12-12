set(BITE_TEST_SOURCES
    test_integer.cpp
    test_scalar.cpp
    test_bitset.cpp
    test_composite.cpp
    test_schema.cpp
    test_errors.cpp
    test_decode_into.cpp
    test_optional.cpp
    test_variant.cpp
    test_span.cpp
    test_string_view.cpp
    test_inplace_vector.cpp
    test_sequence_regression.cpp
    test_compile_time.cpp
    test_constraints.cpp
    test_cursor.cpp
    headers/bite.cpp
    headers/codec.cpp
    headers/error.cpp
    headers/reader.cpp
    headers/schema.cpp
    headers/type_traits.cpp
    headers/writer.cpp
)

add_executable(bite_tests ${BITE_TEST_SOURCES})

target_link_libraries(
    bite_tests
    PRIVATE
        bite::bite
        GTest::gtest_main
)

target_compile_options(
    bite_tests
    PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wsign-conversion>
)

include(GoogleTest)
gtest_discover_tests(bite_tests)

# Standalone technical probe also compiled by the embedded check.
add_executable(bite_custom_codec_probe custom_codec_probe.cpp)
target_link_libraries(bite_custom_codec_probe PRIVATE bite::bite)
target_compile_options(bite_custom_codec_probe PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wsign-conversion>)
add_test(NAME bite_custom_codec_probe COMMAND bite_custom_codec_probe)
