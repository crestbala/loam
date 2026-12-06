#!/bin/sh
# A CSV of N rows (header plus N data rows), for the scale and timing tests.
#   sh tests/gen/csv.sh N OUT.csv
# Columns: id, name, city, amount, note. The note has a comma and quotes, so the
# quoting path is exercised on every row.
awk -v n="$1" 'BEGIN {
  print "id,name,city,amount,note"
  for (i = 1; i <= n; i++)
    printf "%d,person %d,city %d,%d.%02d,\"line %d, with \"\"quotes\"\"\"\n", i, i % 997, i % 41, (i * 37) % 99991, i % 100, i
}' > "$2"
