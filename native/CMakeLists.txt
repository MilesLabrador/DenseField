cmake_minimum_required(VERSION 3.16)
project(NeRFVolRendPOC VERSION 0.1.0 LANGUAGES C CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 17)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---------------------------------------------------------------------------
# Sibling volrend-master vendor tree
# ---------------------------------------------------------------------------
set(VOLREND_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../volrend-master")
set(CNPY_DIR     "${VOLREND_ROOT}/3rdparty/cnpy")
set(GLM_DIR      "${VOLREND_ROOT}/3rdparty/glm")
set(MISC_DIR     "${VOLREND_ROOT}/3rdparty/misc")   # half.hpp

# ---------------------------------------------------------------------------
# System zlib (always available on macOS/Linux; avoids K&R C issues)
# ---------------------------------------------------------------------------
find_package(ZLIB REQUIRED)

# ---------------------------------------------------------------------------
# cnpy (single .cpp file; links system zlib)
# ---------------------------------------------------------------------------
add_library(poc_cnpy STATIC ${CNPY_DIR}/cnpy.cpp)
target_include_directories(poc_cnpy PUBLIC ${CNPY_DIR})
target_link_libraries(poc_cnpy PUBLIC ZLIB::ZLIB)

# ---------------------------------------------------------------------------
# Optional Metal backend (macOS / Apple Silicon)
# ---------------------------------------------------------------------------
set(NERF_USE_METAL OFF)
if(APPLE)
    find_library(METAL_FRAMEWORK    Metal    REQUIRED)
    find_library(FOUNDATION_FRAMEWORK Foundation REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)

    if(METAL_FRAMEWORK)
        # Verify xcrun metal actually works (requires Metal Toolchain package)
        execute_process(COMMAND xcrun -sdk macosx metal --version
                        OUTPUT_QUIET ERROR_QUIET
                        RESULT_VARIABLE METAL_COMPILER_FOUND)
        if(METAL_COMPILER_FOUND EQUAL 0)
            set(NERF_USE_METAL ON)
            message(STATUS "Metal backend ENABLED")
        else()
            message(STATUS "Metal backend DISABLED — install Metal Toolchain via:")
            message(STATUS "  xcodebuild -downloadComponent MetalToolchain")
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Main executable sources
# ---------------------------------------------------------------------------
set(POC_SOURCES src/main.cpp)
if(NERF_USE_METAL)
    list(APPEND POC_SOURCES src/MetalRenderBackend.mm)
endif()

add_executable(nerf_poc ${POC_SOURCES})

target_include_directories(nerf_poc PRIVATE
    src
    ${CNPY_DIR}
    ${GLM_DIR}
    ${MISC_DIR}
)

target_link_libraries(nerf_poc PRIVATE poc_cnpy ZLIB::ZLIB)

# ---------------------------------------------------------------------------
# Metal: compile .metal → .metallib at build time
# ---------------------------------------------------------------------------
if(NERF_USE_METAL)
    target_link_libraries(nerf_poc PRIVATE
        ${METAL_FRAMEWORK}
        ${FOUNDATION_FRAMEWORK}
        ${QUARTZCORE_FRAMEWORK}
    )

    set(METAL_SRC "${CMAKE_CURRENT_SOURCE_DIR}/shaders/NeRFVolumeRender.metal")
    set(METAL_AIR "${CMAKE_CURRENT_BINARY_DIR}/NeRFVolumeRender.air")
    set(METAL_LIB "${CMAKE_CURRENT_BINARY_DIR}/NeRFVolumeRender.metallib")

    add_custom_command(OUTPUT ${METAL_AIR}
        COMMAND xcrun -sdk macosx metal -c ${METAL_SRC} -o ${METAL_AIR}
        DEPENDS ${METAL_SRC}
        COMMENT "Compiling Metal shader")
    add_custom_command(OUTPUT ${METAL_LIB}
        COMMAND xcrun -sdk macosx metallib ${METAL_AIR} -o ${METAL_LIB}
        DEPENDS ${METAL_AIR}
        COMMENT "Linking Metal metallib")
    add_custom_target(metal_shader ALL DEPENDS ${METAL_LIB})
    add_dependencies(nerf_poc metal_shader)

    target_compile_definitions(nerf_poc PRIVATE
        NERF_USE_METAL=1
        NERF_METAL_LIB_PATH="${METAL_LIB}"
    )
endif()

target_compile_options(nerf_poc PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-O3 -march=native>
    $<$<CXX_COMPILER_ID:MSVC>:/O2 /arch:AVX2>
)

install(TARGETS nerf_poc DESTINATION bin)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
enable_testing()

add_executable(nerf_tests tests/test_nerf_math.cpp)
target_include_directories(nerf_tests PRIVATE
    src
    ${CNPY_DIR}
    ${GLM_DIR}
    ${MISC_DIR}
)
target_compile_options(nerf_tests PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-O2>
    $<$<CXX_COMPILER_ID:MSVC>:/O2>
)

add_test(NAME nerf_math_tests COMMAND nerf_tests)
