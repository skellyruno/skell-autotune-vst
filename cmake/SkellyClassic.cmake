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
