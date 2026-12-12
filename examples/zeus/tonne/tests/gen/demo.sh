#!/bin/sh
# The demo CSV: rows of orders with varied, repeatable values, sized for a demo of the
# index, the filter, the search, the sort and the export (2700000 rows is about 200 MB).
#   sh tests/gen/demo.sh ROWS OUT.csv
# Columns: id, name, city, country, amount, date, note, state. Every 7th note holds a
# comma and quotes, so the quoting path is exercised; the values repeat, so filters and
# searches keep a share of the rows. The output is the same for the same ROWS.
rows="${1:?usage: demo.sh ROWS OUT.csv}"
out="${2:?usage: demo.sh ROWS OUT.csv}"
# The values come from a Park-Miller generator: its products stay under 2^53, so awk's
# doubles hold them exactly and every awk gives the same file.
awk -v n="$rows" '
function draw(k) { seed = (seed * 16807) % 2147483647; return seed % k }
BEGIN {
  split("Ada Lovelace,Alan Turing,Grace Hopper,Donald Knuth,Barbara Liskov,Edsger Dijkstra,Margaret Hamilton,Ken Thompson,Frances Allen,John Backus,Radia Perlman,Niklaus Wirth", names, ",")
  split("Helsinki|Finland,Oslo|Norway,Lisbon|Portugal,Kyoto|Japan,Austin|United States,Nairobi|Kenya,Chennai|India,Lima|Peru,Toronto|Canada,Berlin|Germany", places, ",")
  split("open,closed,pending,refunded", states, ",")
  print "id,name,city,country,amount,date,note,state"
  seed = 12345
  for (i = 1; i <= n; i++) {
    name = names[draw(12) + 1]
    split(places[draw(10) + 1], place, "|")
    amount = sprintf("%d.%02d", draw(9000) + 10, draw(100))
    date = sprintf("%04d-%02d-%02d", 2018 + draw(8), 1 + draw(12), 1 + draw(28))
    note = "order " i
    if (i % 7 == 0) note = "\"order " i ", gift \"\"wrapped\"\"\""
    printf "%d,%s,%s,%s,%s,%s,%s,%s\n", i, name, place[1], place[2], amount, date, note, states[draw(4) + 1]
  }
}' > "$out"
