#!/bin/sh
# A workbook of N data rows (plus a header), zipped the way Excel lays one out: a
# shared-string table, a sheet with shared-string names, numbers, dates (a built-in
# date style), and an inline string. Needs zip(1) and awk.
#   sh tests/gen/xlsx.sh N OUT.xlsx
set -e
N="$1"
OUT="$2"
DIR=$(mktemp -d "${TMPDIR:-/tmp}/tonne-xlsx.XXXXXX")
mkdir -p "$DIR/xl/_rels" "$DIR/xl/worksheets"
cat > "$DIR/xl/workbook.xml" <<WB
<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets><sheet name="Data" sheetId="1" r:id="rId1"/></sheets></workbook>
WB
cat > "$DIR/xl/_rels/workbook.xml.rels" <<RELS
<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Target="worksheets/sheet1.xml"/></Relationships>
RELS
cat > "$DIR/xl/styles.xml" <<STY
<?xml version="1.0" encoding="UTF-8"?>
<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><cellXfs count="2"><xf numFmtId="0"/><xf numFmtId="14"/></cellXfs></styleSheet>
STY
cat > "$DIR/xl/sharedStrings.xml" <<SST
<?xml version="1.0" encoding="UTF-8"?>
<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" count="4" uniqueCount="4"><si><t>id</t></si><si><t>name</t></si><si><t>city</t></si><si><t>day</t></si></sst>
SST
awk -v n="$N" 'BEGIN {
  printf "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetData>"
  printf "<row r=\"1\"><c r=\"A1\" t=\"s\"><v>0</v></c><c r=\"B1\" t=\"s\"><v>1</v></c><c r=\"C1\" t=\"s\"><v>2</v></c><c r=\"D1\" t=\"s\"><v>3</v></c></row>"
  for (i = 1; i <= n; i++) {
    printf "<row r=\"%d\"><c r=\"A%d\"><v>%d</v></c><c r=\"B%d\" t=\"inlineStr\"><is><t>person %d</t></is></c><c r=\"C%d\" t=\"s\"><v>2</v></c><c r=\"D%d\" s=\"1\"><v>%d</v></c></row>", i + 1, i + 1, i, i + 1, i % 997, i + 1, i + 1, 45292 + (i % 365)
  }
  printf "</sheetData></worksheet>"
}' > "$DIR/xl/worksheets/sheet1.xml"
mkdir -p "$DIR/_rels"
(cd "$DIR" && zip -q -X -9 -r "$OUT.tmp" xl)
mv "$OUT.tmp.zip" "$OUT" 2>/dev/null || mv "$OUT.tmp" "$OUT"
rm -rf "$DIR"
