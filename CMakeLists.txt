cmake_minimum_required(VERSION 3.15)
project(da2_allocator
        VERSION 1.0
        DESCRIPTION "DA2 compiler register allocation tool"
        LANGUAGES CXX)

# ─────────────────────────────────────────────
# Language + warnings
# ─────────────────────────────────────────────

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(MINGW)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static")
endif()

# ─────────────────────────────────────────────
# Sources (all in project root)
# ─────────────────────────────────────────────

include_directories(${CMAKE_SOURCE_DIR})

set(LIB_SOURCES
        Graph.cpp
        Parser.cpp
        WebBuilder.cpp
        Allocator.cpp
)

set(LIB_HEADERS
        Types.h
        Graph.h
        Parser.h
        WebBuilder.h
        Allocator.h
)

add_library(da2_core STATIC ${LIB_SOURCES} ${LIB_HEADERS})

add_executable(da2_allocator main.cpp)
target_link_libraries(da2_allocator PRIVATE da2_core)

# ─────────────────────────────────────────────
# Tests (off by default, enable with -DDA2_BUILD_TESTS=ON)
# ─────────────────────────────────────────────

option(DA2_BUILD_TESTS "Build test executables" OFF)

if(DA2_BUILD_TESTS)
    enable_testing()

    add_executable(test_graph      test_graph.cpp)
    add_executable(test_parser     test_parser.cpp)
    add_executable(test_webbuilder test_webbuilder.cpp)
    add_executable(test_allocator  test_allocator.cpp)

    foreach(t test_graph test_parser test_webbuilder test_allocator)
        target_link_libraries(${t} PRIVATE da2_core)
        add_test(NAME ${t} COMMAND ${t}
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    endforeach()
endif()

# ─────────────────────────────────────────────
# Copy test_data next to the binary after build
# ─────────────────────────────────────────────

if(EXISTS ${CMAKE_SOURCE_DIR}/test_data)
    add_custom_command(TARGET da2_allocator POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/test_data
            $<TARGET_FILE_DIR:da2_allocator>/test_data)
endif()

# ─────────────────────────────────────────────
# Doxygen (optional)
# ─────────────────────────────────────────────

find_package(Doxygen)
if(DOXYGEN_FOUND)
    if(EXISTS ${CMAKE_SOURCE_DIR}/Doxyfile)
        add_custom_target(docs
                COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_SOURCE_DIR}/Doxyfile
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                COMMENT "Generating Doxygen documentation"
                VERBATIM)
    endif()
endif()

# ─────────────────────────────────────────────
# Summary
# ─────────────────────────────────────────────

message(STATUS "")
message(STATUS "── DA2 build configuration ──")
message(STATUS "  compiler      : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  C++ standard  : ${CMAKE_CXX_STANDARD}")
message(STATUS "  build type    : ${CMAKE_BUILD_TYPE}")
message(STATUS "  tests enabled : ${DA2_BUILD_TESTS}")
message(STATUS "  doxygen found : ${DOXYGEN_FOUND}")
message(STATUS "")