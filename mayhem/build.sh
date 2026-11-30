#!/usr/bin/env bash
#
# mayhem/build.sh — build agentrt's fuzz harnesses and its unit-test oracle.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image exports
# CC/CXX/SANITIZER_FLAGS/DEBUG_FLAGS/LIB_FUZZING_ENGINE/STANDALONE_FUZZ_MAIN/SRC.
#
# Upstream's CMake build cannot configure without the PRIVATE `atoms` submodule (the root and
# tools/airy_cli CMakeLists hard-require its targets), so this compiles the parts of the tree that
# do not need atoms directly, the way upstream's own unit tests link them:
#   commons   (all of it except platform_sandbox.c, whose header misses <stddef.h>)
#   protocols (all of it except standards/mcp/src/mcp_transport.c, which needs atoms airy_rt.h)
#   daemons   maths_d expression evaluator + providers chat envelope / text tool-call parser
#   tools/airy_cli  the event-stream + gateway-client sources (upstream's CLI_EV/CLI_GW sets)
# The one atoms symbol those need, airy_time_ns()/airy_time_ms() (atoms corekern clock.c), comes
# from mayhem/airy_time_stub.c (CLOCK_MONOTONIC / CLOCK_REALTIME, as the declaration documents).
# The submodule sources are checked out at the superproject's pinned gitlinks by mayhem/Dockerfile.
#
# Every build output goes under $SRC/mayhem-out (covered by upstream's `*` .gitignore, so
# `git clean -ffdX` removes it) plus the fuzz binaries in $SRC. Everything is rebuilt on every
# run, so a re-run (offline, after a patch) is just another full build.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS SRC

cd "$SRC"
for d in commons protocols daemons tools/airy_cli; do
  [ -n "$(ls -A "$d" 2>/dev/null)" ] || { echo "build.sh: $d is empty (submodule not checked out)" >&2; exit 1; }
done

OUT="$SRC/mayhem-out"
rm -rf "$OUT"
mkdir -p "$OUT"

# ---- include paths / defines (as upstream's CMake sets them) --------------------------------
C="$SRC/commons"
INC="-I$C/platform/include"
for d in types logging error sync include memory string compat token observability io security \
         cache platform config_unified execution cognition ipc sd svc uuid hall ds cjson ext; do
  INC="$INC -I$C/utils/$d"
done
INC="$INC -I$C/include -I$SRC/protocols/include"
INC="$INC $(cd "$SRC/protocols" && find . -type d \( -name include -o -name src \) -not -path '*/tests*' | LC_ALL=C sort | sed "s|^\.|-I$SRC/protocols|" | tr '\n' ' ')"
INC="$INC $(cd "$SRC/daemons" && find . -type d -name include -not -path '*/tests*' | LC_ALL=C sort | sed "s|^\.|-I$SRC/daemons|" | tr '\n' ' ')"
INC="$INC -I$SRC/daemons/maths_d/src/expr -I$SRC/daemons/providers/src/core -I$SRC/daemons/common/include"
A="$SRC/tools/airy_cli"
INC="$INC -I$A/include -I$A/src/core -I$A/src/cmd -I$A/src/net"
DEFS='-D_GNU_SOURCE -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -DAIRY_HAS_CJSON=1 -DAIRYRT_VERSION="mayhem"'
export INC DEFS

# ---- source lists ---------------------------------------------------------------------------
src_list() {
  (cd "$SRC/commons" && find . -name '*.c' -not -path './tests/*' -not -name '*_win.c' \
       -not -name platform_sandbox.c | LC_ALL=C sort | sed "s|^\.|$SRC/commons|")
  (cd "$SRC/protocols" && find . -name '*.c' -not -path './tests/*' -not -name mcp_transport.c \
       | LC_ALL=C sort | sed "s|^\.|$SRC/protocols|")
  printf '%s\n' "$SRC/daemons/maths_d/src/expr/expr_eval.c" \
                "$SRC/daemons/providers/src/core/envelope.c" \
                "$SRC/daemons/providers/src/core/texttool.c"
  for f in src/core/cli_ev.c src/core/cli_ev_frame.c src/core/cli_ev_bridge.c src/core/cli_ev_in.c \
           src/core/cli_ev_turn.c src/core/cli_clock.c src/net/cli_gw_sse.c src/cmd/cli_gw.c \
           src/net/cli_gw_rpc.c tests/cli_test_globals.c; do
    echo "$A/$f"
  done
  echo "$SRC/mayhem/airy_time_stub.c"
}

# build_lib <objdir> <archive> <cflags...>: compile every source in src_list in parallel.
build_lib() {
  local objdir="$1" lib="$2"; shift 2
  mkdir -p "$objdir"
  export BL_OBJDIR="$objdir" BL_CFLAGS="$*"
  src_list | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
    'f="$1"; o="$BL_OBJDIR/$(echo "${f#$SRC/}" | tr / _).o"; exec $CC -c $DEFS $INC $BL_CFLAGS "$f" -o "$o"' _ {}
  ar rcs "$lib" "$objdir"/*.o
}

LIBS="-lcjson -lpthread -lm"

# ---- 1) sanitized + coverage-instrumented project library ------------------------------------
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 -std=gnu11"
build_lib "$OUT/obj-fuzz" "$OUT/libagentrt_fuzz.a" $FUZZ_CFLAGS
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# ---- 2) the fuzz harnesses (libFuzzer) + their standalone reproducers --------------------------
HARNESSES="fuzz_cli_events fuzz_cli_gw fuzz_yaml fuzz_regex fuzz_a2a fuzz_mcp fuzz_unified fuzz_maths_expr fuzz_provider_chat
           fuzz_jsonrpc fuzz_cli_stream"
for h in $HARNESSES; do
  $CC $FUZZ_CFLAGS $DEFS $INC -c "$SRC/mayhem/harnesses/$h.c" -o "$OUT/$h.o"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" "$OUT/lsan_off.o" \
      "$OUT/libagentrt_fuzz.a" $LIBS -o "$SRC/$h"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/standalone_main.o" "$OUT/$h.o" "$OUT/lsan_off.o" \
      "$OUT/libagentrt_fuzz.a" $LIBS -o "$SRC/$h-standalone"
done

# ---- 3) upstream's unit tests with NORMAL flags (the test.sh oracle) ---------------------------
TEST_CFLAGS="-O1 -g -std=gnu11 $COVERAGE_FLAGS"
build_lib "$OUT/obj-test" "$OUT/libagentrt_test.a" $TEST_CFLAGS
mkdir -p "$OUT/tests"
while read -r name file; do
  file="$SRC/$file"
  $CC $TEST_CFLAGS $DEFS $INC -I"$(dirname "$file")" "$file" "$OUT/libagentrt_test.a" $LIBS \
      $COVERAGE_FLAGS -o "$OUT/tests/$name"
done < "$SRC/mayhem/unit-tests.txt"

echo "build.sh: built $(echo $HARNESSES | wc -w) harnesses and $(wc -l < "$SRC/mayhem/unit-tests.txt") unit tests"
