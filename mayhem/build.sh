#!/usr/bin/env bash
#
# mayhem/build.sh — TeXstudio fuzz harnesses.
#
# Upstream has one CMake executable (texstudio) and no library target. We configure upstream's own
# CMake build with the sanitizer + SanCov flags, build it, then link each harness in
# mayhem/harnesses/ against every texstudio object except main.cpp.o (flags and link inputs are read
# back from CMake/ninja by mayhem/txs_flags.py, so nothing upstream is edited).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
B="$SRC/mayhem/build-fuzz"   # gitignored (upstream's `build*/` and mayhem/.gitignore)
OUT="$SRC/mayhem/out"        # gitignored (mayhem/.gitignore)
mkdir -p "$OUT"

# SanCov on the project code (not only the harness) so Mayhem/libFuzzer see edges in TeXstudio.
COV=""
case "$LIB_FUZZING_ENGINE" in *fuzzer*) COV="-fsanitize=fuzzer-no-link" ;; esac
FLAGS="-O1 $SANITIZER_FLAGS $COV $DEBUG_FLAGS"

# 1) upstream's CMake build, sanitized. No poppler in the image -> -DNO_POPPLER_PREVIEW (upstream
#    default when poppler is absent). Adwaita style needs DBus, crash handler installs signal
#    handlers that would swallow sanitizer reports: both off.
cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE= -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DTEXSTUDIO_BUILD_ADWAITA=OFF -DTEXSTUDIO_ENABLE_CRASH_HANDLER=OFF \
  -DCMAKE_C_FLAGS="$FLAGS" -DCMAKE_CXX_FLAGS="$FLAGS"
ninja -C "$B" -j"$MAYHEM_JOBS" texstudio

# txs_flags.py prints shell-quoted words (shlex.join); eval turns them back into arrays.
eval "CXXF=($(python3 "$SRC/mayhem/txs_flags.py" "$B" cflags))"
eval "OBJS=($(python3 "$SRC/mayhem/txs_flags.py" "$B" objs))"
eval "LIBS=($(python3 "$SRC/mayhem/txs_flags.py" "$B" libs))"
CXXF=($CXX "${CXXF[@]}")   # compiler by name through PATH (cache-safe), not CMake's absolute path

# UBSan relaxed on ONE upstream TU: ConfigManager's constructor takes member addresses through a
# deliberate null `Ui::ConfigDialog *pseudoDialog` (src/configmanager.cpp, "upcast of null pointer")
# on every start, before any input is read. Recompile just that file without UBSan (-fno-sanitize=undefined; -fno-sanitize=null,vptr alone did not silence it) and
# link it in place of CMake's object. ASan stays on there; UBSan stays on in every other TU.
eval "CM=($(python3 "$SRC/mayhem/txs_flags.py" "$B" tu /src/configmanager.cpp))"
cm_obj="$OUT/configmanager.o"
$CXX "${CM[@]:2}" -fno-sanitize=undefined -c "${CM[0]}" -o "$cm_obj"
for i in "${!OBJS[@]}"; do [ "${OBJS[$i]}" = "${CM[1]}" ] && OBJS[$i]="$cm_obj"; done

# SyntaxCheck::waitForQueueProcess() (upstream's own wait-for-the-checker-thread helper, used by its
# table tests) is compiled out under -DNO_TESTS. NO_TESTS hides only that one non-virtual method
# (src/syntaxcheck.h, the only header that tests it), so syntaxcheck.cpp is recompiled with the same
# flags plus -UNO_TESTS and replaces CMake's object; harnesses are compiled with -UNO_TESTS too, so
# fuzz_tex can call it. Nothing else changes in that TU.
eval "SC=($(python3 "$SRC/mayhem/txs_flags.py" "$B" tu /src/syntaxcheck.cpp))"
sc_obj="$OUT/syntaxcheck.o"
$CXX "${SC[@]:2}" -UNO_TESTS -c "${SC[0]}" -o "$sc_obj"
for i in "${!OBJS[@]}"; do [ "${OBJS[$i]}" = "${SC[1]}" ] && OBJS[$i]="$sc_obj"; done

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# 2) harnesses: libFuzzer binary + run-once standalone reproducer each.
for h in "$SRC"/mayhem/harnesses/fuzz_*.cpp; do
  n=$(basename "$h" .cpp)
  "${CXXF[@]}" -UNO_TESTS -I"$SRC/mayhem/harnesses" -c "$h" -o "$OUT/$n.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$n.o" "$OUT/lsan_off.o" \
    "${OBJS[@]}" "${LIBS[@]}" -o "$SRC/mayhem/$n"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/standalone_main.o" "$OUT/$n.o" "$OUT/lsan_off.o" \
    "${OBJS[@]}" "${LIBS[@]}" -o "$SRC/mayhem/$n-standalone"
done

# 3) known-answer oracle over the same parsers (run by mayhem/test.sh).
"${CXXF[@]}" -c "$SRC/mayhem/oracle/txs_oracle.cpp" -I"$SRC/mayhem/harnesses" -o "$OUT/txs_oracle.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $COVERAGE_FLAGS "$OUT/txs_oracle.o" "$OUT/lsan_off.o" \
  "${OBJS[@]}" "${LIBS[@]}" -o "$SRC/mayhem/txs_oracle"
