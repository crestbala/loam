#!/bin/sh
# vec_bench.sh: vec_bench.loam (a release build, -O1) against its handwritten
# C twin vec_bench.c at -O1 and -O2, checked and plain. Same checksum, median
# of 9 alternating runs. On demand only: not part of `nob test`.
#
#   sh packages/loam/tests/bench/vec_bench.sh
cd "$(dirname "$0")/../../../.." || exit 1
dir=packages/loam/tests/bench
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
./bin/loamc "$dir/vec_bench.loam" -o "$out/loam" >/dev/null || exit 1
for opt in O1 O2; do
    cc -$opt "$dir/vec_bench.c" -o "$out/c_checked_$opt" || exit 1
    cc -$opt -DUNCHECKED "$dir/vec_bench.c" -o "$out/c_plain_$opt" || exit 1
done
expect=$("$out/loam")
for b in c_checked_O1 c_checked_O2 c_plain_O1 c_plain_O2; do
    [ "$("$out/$b")" = "$expect" ] || { echo "vec_bench: $b checksum differs"; exit 1; }
done
python3 -I - "$out" <<'PY'
import statistics, subprocess, sys, time
out = sys.argv[1]
names = ["loam", "c_checked_O1", "c_checked_O2", "c_plain_O1", "c_plain_O2"]
times = {n: [] for n in names}
for _ in range(9):
    for n in names:
        start = time.perf_counter()
        subprocess.run([f"{out}/{n}"], stdout=subprocess.DEVNULL, check=True)
        times[n].append(time.perf_counter() - start)
for n in names:
    print(f"{n:14s} median {statistics.median(times[n]):.3f}s  min {min(times[n]):.3f}s")
PY
