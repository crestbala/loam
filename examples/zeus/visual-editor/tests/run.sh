#!/bin/sh
# Every Visual Editor check, headless. Run from anywhere:
#
#   sh examples/zeus/visual-editor/tests/run.sh
#
#   1. unit tests for lib/ (cuts, clocks, ffprobe text, the export graph)
#   2. the e2e: real screen, keys, clicks and drags, silence cut, captions
#      (a stand-in whisper), real exports
#   3. the macOS build
set -eu

APP=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$APP/../../.." && pwd)
cd "$ROOT"
LOAMC=./bin/loamc
[ -x "$LOAMC" ] || { echo "missing $LOAMC: run ./nob.sh in $ROOT first"; exit 1; }

export ZEUS_HEADLESS=1 MAYA_HEADLESS=1
OUT=$(mktemp -d "${TMPDIR:-/tmp}/visual-editor-tests.XXXXXX")
trap 'rm -rf "$OUT"' EXIT

say() { printf '\n== %s\n' "$1"; }

say "unit (lib/)"
"$LOAMC" test "$APP/tests/unit.loam" | tail -1

say "e2e"
rm -f "$OUT/e2e"
"$LOAMC" "$APP/tests/e2e.loam" -o "$OUT/e2e" >"$OUT/e2e.log" 2>&1 || { cat "$OUT/e2e.log"; echo "FAIL compile e2e"; exit 1; }
# Its own work dir (recordings, posters, cards), gone with $OUT even when a
# step fails: the app's real $TMPDIR/visual-editor holds your autosave.
mkdir -p "$OUT/work"
TMPDIR="$OUT/work/" "$OUT/e2e"

say "build"
./bin/zeli build "$APP" --targets macos | tail -1

printf '\nvisual-editor: all checks passed\n'
