cmake_minimum_required(VERSION 3.20)

project(bite VERSION 0.7.0 LANGUAGES CXX)

include(GNUInstallDirs)

add_library(bite INTERFACE)
add_library(bite::bite ALIAS bite)

target_compile_features(bite INTERFACE cxx_std_23)
target_include_directories(
    bite
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(BITE_IS_TOP_LEVEL ON)
else()
    set(BITE_IS_TOP_LEVEL OFF)
endif()

option(BITE_BUILD_TESTS "Build bite unit tests" ${BITE_IS_TOP_LEVEL})
option(BITE_BUILD_EXAMPLES "Build bite examples" ${BITE_IS_TOP_LEVEL})
option(BITE_BUILD_BENCHMARKS "Build bite performance benchmarks" OFF)
option(BITE_BUILD_FUZZING "Build bite libFuzzer targets" OFF)
option(BITE_INSTALL "Install bite headers and CMake package files" ${BITE_IS_TOP_LEVEL})

if(BITE_INSTALL)
    include(CMakePackageConfigHelpers)

    set(BITE_INSTALL_CMAKEDIR "${CMAKE_INSTALL_DATADIR}/cmake/bite")

    install(TARGETS bite EXPORT biteTargets)
    install(DIRECTORY include/bite DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
    install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/bite")
    install(FILES package.xml DESTINATION "${CMAKE_INSTALL_DATADIR}/bite")
    install(
        EXPORT biteTargets
        NAMESPACE bite::
        DESTINATION "${BITE_INSTALL_CMAKEDIR}"
    )

    configure_package_config_file(
        cmake/biteConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/biteConfig.cmake"
        INSTALL_DESTINATION "${BITE_INSTALL_CMAKEDIR}"
    )
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/biteConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMinorVersion
        ARCH_INDEPENDENT
    )
    install(
        FILES
            "${CMAKE_CURRENT_BINARY_DIR}/biteConfig.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/biteConfigVersion.cmake"
        DESTINATION "${BITE_INSTALL_CMAKEDIR}"
    )
endif()

if(BITE_BUILD_TESTS)
    enable_testing()

    find_package(GTest 1.17.0 QUIET)

    if(GTest_FOUND)
        message(STATUS "Using system GoogleTest")
    else()
        message(STATUS "GoogleTest >= 1.17.0 not found. Fetching v1.17.0.")

        include(FetchContent)

        set(BUILD_GMOCK OFF)
        set(INSTALL_GTEST OFF)

        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()

        FetchContent_Declare(
            googletest
            URL https://github.com/google/googletest/releases/download/v1.17.0/googletest-1.17.0.tar.gz
            URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
        )

        FetchContent_MakeAvailable(googletest)
    endif()

    add_subdirectory(tests)
endif()

if(BITE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(BITE_BUILD_BENCHMARKS)
    find_package(benchmark CONFIG REQUIRED)
    add_executable(bite_benchmarks tests/benchmark_speed.cpp tests/benchmark_sequences.cpp
        tests/benchmark_schemas.cpp)
    target_link_libraries(bite_benchmarks PRIVATE bite::bite benchmark::benchmark_main)
endif()

if(BITE_BUILD_FUZZING)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "BITE_BUILD_FUZZING requires Clang with libFuzzer and compiler-rt")
    endif()
    add_executable(bite_decode_fuzz tests/fuzz/decode.cpp)
    target_link_libraries(bite_decode_fuzz PRIVATE bite::bite)
    target_compile_options(bite_decode_fuzz PRIVATE
        -O1 -g -fsanitize=fuzzer,address,undefined
        -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(bite_decode_fuzz PRIVATE
        -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all)
endif()
