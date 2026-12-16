#!/usr/bin/env bash
# mayhem/test.sh — run upstream's native unit tests (native/jni/tests, googletest), built by
# mayhem/build.sh into mayhem/build-test/latinime_tests, and report CTRF counts.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

BIN="$SRC/mayhem/build-test/latinime_tests"
if [ ! -x "$BIN" ]; then
  echo "test runner $BIN missing — mayhem/build.sh must build it" >&2
  emit_ctrf gtest 0 1
  exit 1
fi
XML="$(mktemp "${TMPDIR:-/tmp}/gtest-XXXXXX.xml")"
"$BIN" --gtest_output="xml:$XML"
rc=$?
# Counts come from gtest's XML report; a runner that produced no report is a failure.
total=$(grep -o '<testsuites [^>]*' "$XML" 2>/dev/null | grep -o ' tests="[0-9]*"' | grep -o '[0-9]*')
fails=$(grep -o '<testsuites [^>]*' "$XML" 2>/dev/null | grep -o ' failures="[0-9]*"' | grep -o '[0-9]*')
skips=$(grep -o '<testsuites [^>]*' "$XML" 2>/dev/null | grep -o ' disabled="[0-9]*"' | grep -o '[0-9]*')
rm -f "$XML"
if [ -z "$total" ] || [ "$total" -eq 0 ]; then
  emit_ctrf gtest 0 1
  exit 1
fi
fails=${fails:-0}; skips=${skips:-0}
[ "$rc" -ne 0 ] && [ "$fails" -eq 0 ] && fails=1
emit_ctrf gtest $(( total - fails - skips )) "$fails" "$skips"
