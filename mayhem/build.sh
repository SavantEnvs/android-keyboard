#!/usr/bin/env bash
# mayhem/build.sh — build android-keyboard's native core (native/jni) and its fuzz harnesses.
#  1) upstream's host build (native/jni/CMakeLists.txt, EXT_BUILD=ON) of the core static library
#     jni_latinime_common_static, with $SANITIZER_FLAGS $DEBUG_FLAGS -> mayhem/build-fuzz
#  2) each harness in mayhem/harnesses linked against it twice (libFuzzer + standalone) -> mayhem/out
#  3) the same library with normal flags + upstream's gtest unit tests (native/jni/tests)
#     -> mayhem/build-test/latinime_tests, which mayhem/test.sh runs.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
JNI_DIR="$SRC/native/jni"
INCS=(-I"$JNI_DIR" -I"$JNI_DIR/src" -I"$JNI_DIR/src/sentencepiece/builtin_pb" -I"$JNI_DIR/src/third_party"
      -I"$JNI_DIR/src/third_party/protobuf-lite" -I"$JNI_DIR/src/third_party/esaxx"
      -I"$JNI_DIR/src/third_party/darts_clone" -I"$JNI_DIR/src/third_party/absl")
JAVA_HOME="${JAVA_HOME:-$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")}"
export JAVA_HOME
INCS+=(-I"$JAVA_HOME/include" -I"$JAVA_HOME/include/linux")
DEFS=(-DHAVE_PTHREAD -fexceptions -std=c++17)

# The headless JDK has no AWT; only jni.h is needed (no JVM at runtime), so FindJNI's AWT
# component is satisfied with placeholders.
configure_core() { # <build dir> <flags> [extra cmake args]
  cmake -S "$JNI_DIR" -B "$1" -DEXT_BUILD=ON -DANDROID_ABI=x86_64 "${@:3}" \
        -DJAVA_AWT_LIBRARY=NotNeeded -DJAVA_AWT_INCLUDE_PATH="$JAVA_HOME/include" \
        -DCMAKE_C_FLAGS="$2" -DCMAKE_CXX_FLAGS="$2"
  cmake --build "$1" -j"$MAYHEM_JOBS" --target jni_latinime_common_static
}

# -fsanitize=fuzzer-no-link: SanCov edge instrumentation for the library (unconditional, so the
# no-sanitizer build is still coverage-guided).
FUZZ_FLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS"

# 1) sanitized core (-O1: ggml/whisper/llama are unusably slow at -O0)
# mayhem/cmake/fuzz_overrides.cmake relaxes one UBSan check on each of two upstream files that
# hit it unconditionally (see that file).
configure_core "$SRC/mayhem/build-fuzz" "-O1 $FUZZ_FLAGS" \
  -DCMAKE_PROJECT_INCLUDE="$SRC/mayhem/cmake/fuzz_overrides.cmake"
LIB="$SRC/mayhem/build-fuzz/libjni_latinime_common_static.a"

# 2) harnesses
OUT="$SRC/mayhem/out"
mkdir -p "$OUT"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
for h in fuzz_dict_file fuzz_dict_ops fuzz_gguf_meta fuzz_sentencepiece fuzz_whisper_load fuzz_llama_load; do
  $CXX -O1 $FUZZ_FLAGS "${DEFS[@]}" "${INCS[@]}" -c "$SRC/mayhem/harnesses/$h.cpp" -o "$OUT/$h.o"
  $CXX $FUZZ_FLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" "$OUT/lsan_off.o" "$LIB" \
       -lpthread -lm -o "$OUT/$h"
  $CXX $FUZZ_FLAGS "$OUT/standalone_main.o" "$OUT/$h.o" "$OUT/lsan_off.o" "$LIB" \
       -lpthread -lm -o "$OUT/$h-standalone"
done

# 3) normal-flag core + upstream's gtest unit tests
configure_core "$SRC/mayhem/build-test" "-O1 $COVERAGE_FLAGS" -DCMAKE_PROJECT_INCLUDE=
TESTS=$(cd "$JNI_DIR/tests" && find . -name '*_test.cpp' | LC_ALL=C sort)
TOBJS=()
for t in $TESTS; do
  o="$SRC/mayhem/build-test/tests/${t%.cpp}.o"
  mkdir -p "$(dirname "$o")"
  # -include climits: one upstream test uses CHAR_BIT without including <climits> (AOSP's
  # toolchain pulled it in transitively).
  $CXX -O1 $COVERAGE_FLAGS "${DEFS[@]}" "${INCS[@]}" -include climits -c "$JNI_DIR/tests/$t" -o "$o"
  TOBJS+=("$o")
done
$CXX $COVERAGE_FLAGS "${TOBJS[@]}" "$SRC/mayhem/build-test/libjni_latinime_common_static.a" \
     -lgtest_main -lgtest -lpthread -lm -o "$SRC/mayhem/build-test/latinime_tests"
