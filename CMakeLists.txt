cmake_minimum_required(VERSION 3.20)

project(KatzEngine
    VERSION 0.1.0
    DESCRIPTION "Katz Engine - a modular 2D and 3D game engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KATZ_BUILD_TESTS "Build Katz Engine tests" ON)

find_package(Threads REQUIRED)

function(katz_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
            -Wshadow
        )
    endif()
endfunction()

add_library(katz_core
    Engine/Core/src/Engine.cpp
    Engine/Core/src/Log.cpp
    Engine/Core/src/Clock.cpp
    Engine/Platform/src/SystemInfo.cpp
    Engine/Platform/src/Directories.cpp
)

add_library(Katz::Core ALIAS katz_core)

target_include_directories(katz_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Core/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Platform/include"
)

target_compile_features(katz_core PUBLIC cxx_std_20)

target_link_libraries(katz_core
    PUBLIC Threads::Threads
)

katz_enable_warnings(katz_core)

add_executable(katz_engine
    Engine/Runtime/main.cpp
)

target_link_libraries(katz_engine PRIVATE Katz::Core)
katz_enable_warnings(katz_engine)

if(KATZ_BUILD_TESTS)
    include(CTest)

    add_executable(katz_core_tests
        Tests/CoreTests.cpp
    )

    target_link_libraries(katz_core_tests PRIVATE Katz::Core)
    katz_enable_warnings(katz_core_tests)

    add_test(
        NAME Katz.Core.Lifecycle
        COMMAND katz_core_tests
    )
endif()
