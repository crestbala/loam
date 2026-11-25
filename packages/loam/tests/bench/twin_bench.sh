#!/bin/sh
# twin_bench.sh: a Loam bench (a release build, -O1) against its handwritten C
# twin at -O1 and -O2, checked and plain. Same checksum, median of 9
# alternating runs. On demand only: not part of `nob test`.
#
#   sh packages/loam/tests/bench/twin_bench.sh vec_bench
#   sh packages/loam/tests/bench/twin_bench.sh str_bench [join bytes words ...]
#
# `BASE_LOAMC=path BASE_HOME=tree` also times the same source built there.
cd "$(dirname "$0")/../../../.." || exit 1
dir=packages/loam/tests/bench
name=${1:-vec_bench}
[ $# -gt 0 ] && shift
[ "$name" = str_bench ] && [ $# -eq 0 ] && set -- join bytes words find scan swap
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
./bin/loamc "$dir/$name.loam" -o "$out/loam" >/dev/null || exit 1
if [ -n "$BASE_LOAMC" ]; then
    LOAM_HOME=$BASE_HOME "$BASE_LOAMC" "$dir/$name.loam" -o "$out/base" >/dev/null || exit 1
fi
for opt in O1 O2; do
    cc -$opt "$dir/$name.c" -o "$out/c_checked_$opt" || exit 1
    cc -$opt -DUNCHECKED "$dir/$name.c" -o "$out/c_plain_$opt" || exit 1
done
python3 -I - "$out" "$@" <<'PY'
import os, statistics, subprocess, sys, time
out, paths = sys.argv[1], sys.argv[2:] or [""]
names = [n for n in ["loam", "base", "c_checked_O1", "c_checked_O2", "c_plain_O1", "c_plain_O2"] if os.path.exists(f"{out}/{n}")]
for path in paths:
    times = {n: [] for n in names}
    for _ in range(9):
        sums = set()
        for n in names:
            start = time.perf_counter()
            got = subprocess.run([f"{out}/{n}"] + ([path] if path else []), capture_output=True, check=True)
            times[n].append(time.perf_counter() - start)
            sums.add(got.stdout)
        if len(sums) != 1:
            sys.exit(f"{path}: checksums differ: {sums}")
    for n in names:
        print(f"{path:6s} {n:14s} median {statistics.median(times[n]):.3f}s  min {min(times[n]):.3f}s")
PY
