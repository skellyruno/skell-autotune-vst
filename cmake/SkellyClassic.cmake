# Classic source is the exact Playground auditioned Snap overlay, plus a
# narrow standalone-only manual note hook. Never fetch private Playground.
include(FetchContent)
FetchContent_Declare(SkellyClassicSnap
    GIT_REPOSITORY https://github.com/skellyruno/skell-snap.git
    GIT_TAG 8a4876259ebf30dd100204be1cf9beae2c3b5f03
    SOURCE_SUBDIR _dependency_only)
FetchContent_MakeAvailable(SkellyClassicSnap)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(classic_generated "${CMAKE_CURRENT_BINARY_DIR}/classic-generated")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/recover_classic.py"
    "${skellyclassicsnap_SOURCE_DIR}" "${classic_generated}/SnapCore.h"
    RESULT_VARIABLE classic_result)
if(NOT classic_result EQUAL 0)
    message(FATAL_ERROR "Exact Classic source recovery failed: ${classic_result}")
endif()
add_library(skellytune_classic INTERFACE)
target_include_directories(skellytune_classic INTERFACE
    "${classic_generated}" "${CMAKE_CURRENT_SOURCE_DIR}/third_party/classic")
target_compile_features(skellytune_classic INTERFACE cxx_std_20)

# Compile only the optional kernel for AVX2. Runtime dispatch and all other
# plugin code retain the baseline architecture and original fallback.
option(SKELLYTUNE_ENABLE_AVX2_REFINEMENT "Enable runtime-dispatched AVX2 refinement" ON)
set(refinement_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/classic")
add_library(skellytune_refinement STATIC "${refinement_dir}/ClassicRefinementDispatch.cpp")
target_compile_features(skellytune_refinement PRIVATE cxx_std_20)
if(SKELLYTUNE_ENABLE_AVX2_REFINEMENT AND NOT APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|X86_64)$")
    include(CheckCXXCompilerFlag)
    if(MSVC)
        set(refinement_arch /arch:AVX2)
        set(refinement_fp /fp:strict)
    else()
        set(refinement_arch -mavx2)
        set(refinement_fp -ffp-contract=off)
    endif()
    check_cxx_compiler_flag("${refinement_arch}" SKELLYTUNE_COMPILER_AVX2)
    if(SKELLYTUNE_COMPILER_AVX2)
        add_library(skellytune_refinement_avx2 OBJECT "${refinement_dir}/ClassicRefinementAVX2.cpp")
        target_compile_features(skellytune_refinement_avx2 PRIVATE cxx_std_20)
        target_compile_options(skellytune_refinement_avx2 PRIVATE ${refinement_arch} ${refinement_fp})
        set_target_properties(skellytune_refinement_avx2 PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)
        target_compile_definitions(skellytune_refinement PRIVATE SKELLYTUNE_HAS_AVX2_KERNEL=1)
        target_sources(skellytune_refinement PRIVATE $<TARGET_OBJECTS:skellytune_refinement_avx2>)
    endif()
endif()
target_link_libraries(skellytune_classic INTERFACE skellytune_refinement)
