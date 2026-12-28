cmake_minimum_required(VERSION 3.21)
project(DmcBringup LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(DMC_GENERATED_DIR "" CACHE PATH "Verified PS2Recomp output directory")
if(NOT EXISTS "${DMC_GENERATED_DIR}/register_functions.cpp")
    message(FATAL_ERROR "Run scripts/pipeline.py generate first and pass DMC_GENERATED_DIR")
endif()
set(PS2X_BUILD_RECOMP OFF CACHE BOOL "" FORCE)
set(PS2X_BUILD_ANALYZER OFF CACHE BOOL "" FORCE)
set(PS2X_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(PS2X_BUILD_STUDIO OFF CACHE BOOL "" FORCE)
set(PS2X_BUILD_RUNTIME ON CACHE BOOL "" FORCE)
set(PS2X_ENABLE_RUNTIME_LOGS ON CACHE BOOL "" FORCE)
set(PS2X_ENABLE_IOP_RPC_TRACE ON CACHE BOOL "" FORCE)
set(PS2X_ENABLE_DEBUG_UI OFF CACHE BOOL "Initial bring-up")
set(PS2X_ENABLE_FFMPEG OFF CACHE BOOL "Initial bring-up; no video decode")
set(PS2X_ENABLE_RUNNER_UNITY_BUILD OFF CACHE BOOL "" FORCE)
set(PS2X_ENABLE_RUNNER_PCH OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/PS2Recomp upstream)
# Replace the empty upstream table in the target, without editing vendor files.
get_target_property(runner_sources ps2EntryRunner SOURCES)
list(FILTER runner_sources EXCLUDE REGEX "[/\\\\]register_functions\\.cpp$")
set_property(TARGET ps2EntryRunner PROPERTY SOURCES "${runner_sources}")
file(GLOB generated_sources CONFIGURE_DEPENDS "${DMC_GENERATED_DIR}/*.cpp")
target_sources(ps2EntryRunner PRIVATE ${generated_sources} runtime/dmc_overrides.cpp)
# GAMEPLAY_001L: the DMC overrides configure the runtime's private IPU module (ps2xRuntime/src/lib/ipu).
set_source_files_properties(runtime/dmc_overrides.cpp TARGET_DIRECTORY ps2EntryRunner PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib")
# GAMEPLAY_001K: VU1 programs compiled ahead of time from this game's microcode. They are generated
# locally by tools/vu1_replay/make_vu1c.py from the user's own ELF into recomp/vu1c/ (ignored by Git).
# Without them the build is unchanged and every VU1 call is interpreted; with them, PS2X_VU1_NATIVE
# selects interpreter (default when unset), native or verify at run time.
file(GLOB dmc_vu1c_sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/recomp/vu1c/*.cpp")
if(dmc_vu1c_sources)
    target_sources(ps2EntryRunner PRIVATE ${dmc_vu1c_sources})
    # per-source include directory: the generated game sources keep their compile flags unchanged
    set_source_files_properties(${dmc_vu1c_sources} TARGET_DIRECTORY ps2EntryRunner PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib")
    # PERF_001: one generated function per image grows past MSVC's size limit (C4883 "function size
    # suppresses optimizations"); keep optimizing it in Release. Only these generated VU1 sources.
    if(MSVC)
        set_source_files_properties(${dmc_vu1c_sources} TARGET_DIRECTORY ps2EntryRunner PROPERTIES
            COMPILE_OPTIONS "$<$<CONFIG:Release>:/d2OptimizeHugeFunctions>")
        # Block-based programs (tools/vu1_replay/fast) use AVX2 intrinsics. Never add /fp:fast to any of these files.
        foreach(vu1c_source IN LISTS dmc_vu1c_sources)
            if(vu1c_source MATCHES "_fast\\.cpp$")
                set_property(SOURCE "${vu1c_source}" TARGET_DIRECTORY ps2EntryRunner APPEND PROPERTY
                    COMPILE_OPTIONS /arch:AVX2)
            endif()
        endforeach()
    endif()
endif()
target_include_directories(ps2EntryRunner BEFORE PRIVATE "${DMC_GENERATED_DIR}")
set_target_properties(ps2EntryRunner PROPERTIES OUTPUT_NAME dmc-recomp
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(DMC_MSVC_MP_JOBS "0" CACHE STRING "MSVC /MP job count for ps2EntryRunner (0 = let the compiler use all logical cores)")
if(MSVC)
    if(DMC_MSVC_MP_JOBS STREQUAL "0")
        target_compile_options(ps2EntryRunner PRIVATE /MP)
    else()
        target_compile_options(ps2EntryRunner PRIVATE "/MP${DMC_MSVC_MP_JOBS}")
    endif()
endif()

# PERF_012 (experimental, opt-in): paraLLEl-GS (Vulkan) as the GS, selected at run time with DMC_GS_BACKEND=pgs.
# OFF (default): nothing below is configured and the build is unchanged. The library and its Granite dependency are
# taken from a local checkout pinned to the commits below (checked here), built in their own static libraries so no
# usage requirement reaches the generated sources of ps2EntryRunner (only dmc_overrides.cpp gets DMC_HAVE_PGS).
option(DMC_ENABLE_PGS "Build the experimental paraLLEl-GS GPU GS backend (PERF_012)" OFF)
set(DMC_PGS_SOURCE_DIR "" CACHE PATH "Checkout of Arntzen-Software/parallel-gs (with Granite, volk, vulkan-headers)")
set(DMC_PGS_COMMIT "cc6184af7e0c03da603045ca371ffa5dae9b0655")
set(DMC_PGS_GRANITE_COMMIT "16e7395f6a4858c1783dbf6f521f90b9d5f82ac5")
if(DMC_ENABLE_PGS)
    find_package(Git REQUIRED)
    foreach(pgs_check "${DMC_PGS_SOURCE_DIR}|${DMC_PGS_COMMIT}" "${DMC_PGS_SOURCE_DIR}/Granite|${DMC_PGS_GRANITE_COMMIT}")
        string(REPLACE "|" ";" pgs_pair "${pgs_check}")
        list(GET pgs_pair 0 pgs_dir)
        list(GET pgs_pair 1 pgs_want)
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${pgs_dir}" rev-parse HEAD
                        OUTPUT_VARIABLE pgs_head OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE pgs_rc)
        if(NOT pgs_rc EQUAL 0 OR NOT pgs_head STREQUAL pgs_want)
            message(FATAL_ERROR "DMC_ENABLE_PGS: ${pgs_dir} is at '${pgs_head}', expected ${pgs_want}")
        endif()
    endforeach()
    set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
    # paraLLEl-GS selects the static CRT when CMAKE_MSVC_RUNTIME_LIBRARY is unset; keep the project's /MD there.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    add_subdirectory("${DMC_PGS_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/parallel-gs" EXCLUDE_FROM_ALL)
    unset(CMAKE_MSVC_RUNTIME_LIBRARY)
    add_library(dmc_pgs_core STATIC runtime/dmc_pgs_core.cpp)
    target_link_libraries(dmc_pgs_core PRIVATE parallel-gs)
    set_target_properties(dmc_pgs_core PROPERTIES CXX_STANDARD 17)
    if(MSVC)
        target_compile_options(dmc_pgs_core PRIVATE /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS)
    endif()
    add_library(dmc_gs_pgs STATIC runtime/dmc_gs_pgs.cpp runtime/dmc_pgs_diag.cpp)
    target_link_libraries(dmc_gs_pgs PRIVATE ps2_runtime dmc_pgs_core)
    # PERF_013R/014A: test injections (forced shutdown, fence delay, fallback only/race, GIF gap, GIF digest) only in
    # test builds. The definition reaches runtime/dmc_gs_pgs.cpp and runtime/dmc_pgs_diag.cpp only (no generated
    # source).
    option(DMC_PGS_TEST_HOOKS "Compile the GPU GS test injections (DMC_PGS_TEST_* variables); never for normal use" OFF)
    if(DMC_PGS_TEST_HOOKS)
        target_compile_definitions(dmc_gs_pgs PRIVATE DMC_PGS_TEST_HOOKS=1)
    endif()
    target_link_libraries(ps2EntryRunner PRIVATE dmc_gs_pgs)
    set_property(SOURCE runtime/dmc_overrides.cpp TARGET_DIRECTORY ps2EntryRunner APPEND PROPERTY
        COMPILE_DEFINITIONS DMC_HAVE_PGS=1)
endif()
