#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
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

# Upstream's own unit tests (commons, protocols, tools/airy_cli), built by build.sh with normal
# flags into mayhem-out/tests. Each one is a known-answer suite; a test case counts as passed only
# when the binary exits 0 AND prints its own all-passed summary line (so an exit(0) no-op fails).
TESTS="$SRC/mayhem-out/tests"
[ -d "$TESTS" ] || { echo "test.sh: $TESTS missing — run mayhem/build.sh first" >&2; exit 1; }

# name | regex its output must match on success
CASES='test_airy_regex|^test_airy_regex: ALL PASS$
test_jsonrpc|Results: ([0-9]+)/\1 passed
test_hall_event|=== Results: [0-9]+ passed, 0 failed ===
test_config_unified|[0-9]+ 通过，0 失败
test_a2a_adapter|=== Results: [0-9]+ passed, 0 failed ===
test_mcp_adapter|=== Results: [0-9]+ passed, 0 failed ===
test_protocol_detect|=== [0-9]+ passed, 0 failed ===
test_cli_ev|^ALL PASSED$
test_cli_gw|^([0-9]+)/\1 passed$'

passed=0; failed=0
export AIRY_HOME="$(mktemp -d)"
while IFS='|' read -r name want; do
  bin="$TESTS/$name"
  if [ ! -x "$bin" ]; then
    echo "FAIL $name: binary missing (build.sh bug)"; failed=$((failed + 1)); continue
  fi
  log="$(mktemp)"
  (cd "$AIRY_HOME" && timeout 300 "$bin") >"$log" 2>&1; rc=$?
  if [ "$rc" -eq 0 ] && grep -qE "$want" "$log"; then
    echo "PASS $name"; passed=$((passed + 1))
  else
    echo "FAIL $name (rc=$rc, expected /$want/)"; tail -20 "$log"; failed=$((failed + 1))
  fi
  rm -f "$log"
done <<< "$CASES"
rm -rf "$AIRY_HOME"

emit_ctrf "agentrt-unit" "$passed" "$failed" 0
