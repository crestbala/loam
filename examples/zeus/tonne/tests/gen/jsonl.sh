#!/bin/sh
# JSON Lines of N objects, one per line.
#   sh tests/gen/jsonl.sh N OUT.jsonl
awk -v n="$1" 'BEGIN {
  for (i = 1; i <= n; i++)
    printf "{\"id\":%d,\"name\":\"person %d\",\"city\":\"city %d\",\"amount\":%d.%02d,\"tags\":[\"a\",\"b\"]}\n", i, i % 997, i % 41, (i * 37) % 99991, i % 100
}' > "$2"
