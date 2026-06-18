cmake_minimum_required(VERSION 3.15)
project(printemps_c LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Locate the umbrella printemps header. For development builds out of the
# source repo we use the sibling printemps/ directory; a vendored copy under
# c/_vendor/printemps/ takes precedence if present (for standalone packaging).
if(EXISTS "${PROJECT_SOURCE_DIR}/_vendor/printemps/printemps.h")
    set(PRINTEMPS_HEADER_DIR_DEFAULT "${PROJECT_SOURCE_DIR}/_vendor/printemps")
else()
    set(PRINTEMPS_HEADER_DIR_DEFAULT "${PROJECT_SOURCE_DIR}/../printemps")
endif()

set(PRINTEMPS_HEADER_DIR "${PRINTEMPS_HEADER_DIR_DEFAULT}"
    CACHE PATH "Path to the printemps header-only include directory")

if(NOT EXISTS "${PRINTEMPS_HEADER_DIR}/printemps.h")
    message(FATAL_ERROR
        "Could not find printemps.h at ${PRINTEMPS_HEADER_DIR}. "
        "Set -DPRINTEMPS_HEADER_DIR=<path to printemps/> when configuring.")
endif()

# OpenMP is optional. printemps uses it for parallel solver iterations but
# builds fine without it.
find_package(OpenMP)

# Compile the implementation once into an OBJECT library, then assemble both a
# shared and a static library from those objects so FFI consumers (Rust,
# Haskell, ...) can link whichever they prefer.
add_library(printemps_c_obj OBJECT src/printemps_c.cpp)
set_target_properties(printemps_c_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(printemps_c_obj
    PRIVATE
        "${PROJECT_SOURCE_DIR}/include"
        "${PRINTEMPS_HEADER_DIR}")

if(MSVC)
    target_compile_options(printemps_c_obj PRIVATE
        /O2 /W3 /bigobj /wd4244 /wd4267 /wd4996)
else()
    target_compile_options(printemps_c_obj PRIVATE
        -O3 -Wall -Wextra
        -Wno-error=missing-field-initializers
        -Wno-unused-parameter
        -Wno-unused-variable
        -Wno-deprecated-declarations)
endif()

if(OpenMP_CXX_FOUND)
    target_link_libraries(printemps_c_obj PRIVATE OpenMP::OpenMP_CXX)
endif()

add_library(printemps_c_shared SHARED $<TARGET_OBJECTS:printemps_c_obj>)
add_library(printemps_c_static STATIC $<TARGET_OBJECTS:printemps_c_obj>)

foreach(_lib printemps_c_shared printemps_c_static)
    set_target_properties(${_lib} PROPERTIES OUTPUT_NAME printemps_c LINKER_LANGUAGE CXX)
    target_include_directories(${_lib}
        PUBLIC
            "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
            "$<INSTALL_INTERFACE:include>")
    if(OpenMP_CXX_FOUND)
        target_link_libraries(${_lib} PUBLIC OpenMP::OpenMP_CXX)
    endif()
endforeach()

add_library(printemps::c ALIAS printemps_c_shared)

include(GNUInstallDirs)
install(TARGETS printemps_c_shared printemps_c_static
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES include/printemps_c.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

# Examples and tests.
option(PRINTEMPS_C_BUILD_EXAMPLES "Build the C binding examples" ON)
option(PRINTEMPS_C_BUILD_TESTS "Build the C binding tests" ON)

# C consumers linking the C++ implementation need the C++ runtime, so force the
# C++ linker for these otherwise-pure-C executables.
function(printemps_c_add_consumer target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE printemps_c_static)
    set_target_properties(${target} PROPERTIES LINKER_LANGUAGE CXX)
    if(OpenMP_CXX_FOUND)
        target_link_libraries(${target} PRIVATE OpenMP::OpenMP_CXX)
    endif()
endfunction()

if(PRINTEMPS_C_BUILD_EXAMPLES)
    printemps_c_add_consumer(c_example_simple_1 examples/simple_1.c)
    printemps_c_add_consumer(c_example_knapsack examples/knapsack.c)
endif()

if(PRINTEMPS_C_BUILD_TESTS)
    enable_testing()
    printemps_c_add_consumer(c_test_smoke tests/test_smoke.c)
    add_test(NAME c_smoke COMMAND c_test_smoke)
endif()
