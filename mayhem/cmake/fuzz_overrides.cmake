# Injected into upstream's native/jni CMake project for the sanitized fuzz build only
# (mayhem/build.sh passes -DCMAKE_PROJECT_INCLUDE=<this file>). It relaxes ONE UBSan check on ONE
# source file each, where upstream code hits it unconditionally, so it would abort every input
# before any fuzzing happens. ASan and every other UBSan check stay on and halting.
#  - forgetting_curve_utils.cpp: the static ForgettingCurveUtils::ProbabilityTable initializer casts
#    a NaN to int (line ~209) at program start-up.
#  - dynamic_pt_writing_utils.cpp: writeDictOffset() computes `targetPos - basePos` before checking
#    targetPos == NOT_A_DICT_POS (INT_MIN), so every flush of a childless node overflows.
set_source_files_properties(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/dictionary/utils/forgetting_curve_utils.cpp
    PROPERTIES COMPILE_OPTIONS "-fno-sanitize=float-cast-overflow")
set_source_files_properties(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/dictionary/structure/pt_common/dynamic_pt_writing_utils.cpp
    PROPERTIES COMPILE_OPTIONS "-fno-sanitize=signed-integer-overflow")
