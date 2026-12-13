cmake_minimum_required(VERSION 3.20)

project(bite_consumer LANGUAGES CXX)

# Consumers must not need development dependencies or a network connection.
set(CMAKE_DISABLE_FIND_PACKAGE_GTest TRUE)
set(CMAKE_DISABLE_FIND_PACKAGE_benchmark TRUE)
set(FETCHCONTENT_FULLY_DISCONNECTED ON)

if(BITE_CONSUMER_MODE STREQUAL "subdirectory")
    add_subdirectory("${BITE_SOURCE_DIR}" bite)
elseif(BITE_CONSUMER_MODE STREQUAL "fetchcontent")
    include(FetchContent)
    FetchContent_Declare(bite SOURCE_DIR "${BITE_SOURCE_DIR}")
    FetchContent_MakeAvailable(bite)
elseif(BITE_CONSUMER_MODE STREQUAL "package")
    if(NOT DEFINED BITE_EXPECTED_VERSION OR BITE_EXPECTED_VERSION STREQUAL "")
        message(FATAL_ERROR "BITE_EXPECTED_VERSION is required in package mode")
    endif()
    find_package(bite "${BITE_EXPECTED_VERSION}" EXACT CONFIG REQUIRED)
    if(NOT bite_VERSION STREQUAL BITE_EXPECTED_VERSION)
        message(FATAL_ERROR "Expected bite ${BITE_EXPECTED_VERSION}, found ${bite_VERSION}")
    endif()
    message(STATUS "Found bite ${bite_VERSION} (expected ${BITE_EXPECTED_VERSION}, exact version verified)")

    # No fallback to headers or config files from the original tree.
    get_target_property(bite_includes bite::bite INTERFACE_INCLUDE_DIRECTORIES)
    if(NOT bite_includes STREQUAL "${CMAKE_PREFIX_PATH}/include"
       OR NOT bite_DIR STREQUAL "${CMAKE_PREFIX_PATH}/share/cmake/bite")
        message(FATAL_ERROR "bite was not imported from the requested prefix")
    endif()
else()
    message(FATAL_ERROR "Unknown BITE_CONSUMER_MODE")
endif()

if(NOT BITE_CONSUMER_MODE STREQUAL "package" AND BITE_INSTALL)
    message(FATAL_ERROR "Installation must be disabled by default for source consumers")
endif()

if(BITE_BUILD_FUZZING OR TARGET bite_tests OR TARGET bite_benchmarks OR TARGET bite_decode_fuzz)
    message(FATAL_ERROR "Development targets must be disabled for consumers")
endif()

if(BITE_BUILD_EXAMPLES)
    message(FATAL_ERROR "Examples must be disabled for consumers")
endif()
foreach(example IN ITEMS basic composite decode_into optional variant constexpr span string_view inplace_vector schema custom_codec custom_validation custom_variable)
    if(TARGET bite_${example}_example)
        message(FATAL_ERROR "Unexpected example target: bite_${example}_example")
    endif()
endforeach()

get_target_property(bite_features bite::bite INTERFACE_COMPILE_FEATURES)
if(NOT "cxx_std_23" IN_LIST bite_features)
    message(FATAL_ERROR "bite must require C++23")
endif()

foreach(property IN ITEMS
        INTERFACE_LINK_LIBRARIES
        INTERFACE_COMPILE_OPTIONS
        INTERFACE_COMPILE_DEFINITIONS
        INTERFACE_LINK_OPTIONS)
    get_target_property(value bite::bite "${property}")
    if(value)
        message(FATAL_ERROR "Unexpected bite usage requirement: ${property}=${value}")
    endif()
endforeach()

add_executable(bite_consumer main.cpp)
target_link_libraries(bite_consumer PRIVATE bite::bite)

enable_testing()
add_test(NAME bite_consumer COMMAND bite_consumer)
