#!/bin/sh
# A log of N lines with ISO timestamps and a level mix (about 1 in 50 is an ERROR).
#   sh tests/gen/log.sh N OUT.log
awk -v n="$1" 'BEGIN {
  split("INFO DEBUG INFO WARN INFO INFO INFO DEBUG INFO TRACE", lv, " ")
  for (i = 1; i <= n; i++) {
    lvl = lv[(i % 10) + 1]
    if (i % 50 == 0) lvl = "ERROR"
    printf "2026-12-05 %02d:%02d:%02d %s request %d handled in %dms\n", int(i / 3600) % 24, int(i / 60) % 60, i % 60, lvl, i, (i * 7) % 900
  }
}' > "$2"
