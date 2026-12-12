# Tonne — Big File Viewer: Architecture

> **Tonne** opens huge CSV, Excel, JSON, and log files instantly. Built in Loam + Zeus, and created with **zeli**.
> Follows `zeus-implementation-guide.md`. Benchmarks follow `zeus-proof.md`.

## 1. Goal
Open files that crash Excel, VS Code, and browsers. Read them, search them, filter them, and export the part you need. Read-only, offline, with no accounts.

**Who it's for:** analysts, finance, operations, data people, and developers.

**Formats in v1:**

| Format | Extensions |
|---|---|
| CSV / TSV | `.csv` `.tsv` `.txt` (delimited) |
| Excel | `.xlsx` `.xlsm` |
| JSON | `.json` (single document) and `.jsonl` / `.ndjson` (one JSON value per line) |
| Log | `.log` and any text file |

**Targets** (desktop, mid-range laptop, NVMe SSD):

| Metric | CSV / log / JSONL, 5 GB | XLSX, 1 GB (about 10 M rows) |
|---|---|---|
| First rows visible | < 200 ms | < 1 s |
| Full index ready | background, with progress shown | background, with progress shown |
| Scrolling | 120 fps, p99 < 8 ms | 120 fps, p99 < 8 ms |
| Memory | < 150 MB, whatever the size | < 150 MB, whatever the size |
| Search or filter | < 3 s, UI responsive | < 5 s, UI responsive |

XLSX is slower to open because it's compressed and can't be read at random positions (§6.2). That's expected, and the app says so honestly in its progress display.

## 2. Principles
1. **Never load the whole file.** Read only what's visible, plus a small margin.
2. **Bounded memory.** Indexes are sparse, and caches have fixed sizes. Large intermediate data goes to a disk cache, not RAM.
3. **The UI never blocks.** All heavy work is a cancellable Job that runs in steps with a time budget each.
4. **One core, thin hosts.** All logic lives in the core; hosts only provide bytes, events, and pixels.
5. **Formats are lenses.** Every format becomes either *lines* or a *table*, so a single UI shows them all.
6. **Show the first screen first.** Render as soon as the first rows are known; index the rest afterwards.

## 3. Layers

```
┌──────────────────────────────────────────────────┐
│ UI (Zeus components)                             │
│ Tabs · Toolbar · LineList · Grid · JsonTree ·    │
│ SheetTabs · StatusBar                            │
├──────────────────────────────────────────────────┤
│ Views (lenses)                                   │
│ LogView · JsonLinesView · JsonTreeView ·         │
│ TableView (CSV / XLSX)                           │
├──────────────────────────────────────────────────┤
│ Formats                                          │
│ csv · xlsx (zip + inflate + xml) · json · log    │
├──────────────────────────────────────────────────┤
│ Core                                             │
│ Source · RowIndex · Jobs · Search · Filter ·     │
│ Sort · Export · Follow · Cache · DiskCache       │
├──────────────────────────────────────────────────┤
│ Host (thin, per platform, `dicey` only here)     │
│ win64 · cocoa · linux · wasm                     │
└──────────────────────────────────────────────────┘
```

Dependencies point downward only. The core knows nothing about the UI or the platform.

## 4. Host Layer
Each host implements one small interface. No other platform code exists.

```
Host
  open(path) -> SourceHandle          // native: mmap read-only; wasm: File handle
  read(handle, offset, len) -> bytes  // native: mmap slice; wasm: File.slice (async)
  size(handle) -> u64
  watch(handle, on_change)            // follow mode; not available on wasm in v1
  cache_dir() -> path                 // private per-user folder; wasm: OPFS
  write_new(path) -> Writer           // export only; never overwrites the source file
  window, input, paint                // provided by Zeus hosts
```

- **Native:** memory-map the source read-only. The OS page cache does the caching.
- **wasm:** use `File.slice()` with async reads, and the Origin Private File System (OPFS) for the disk cache.
- **Offsets are always `u64`.** Files over 4 GB are the normal case.
- **Windows target:** win64 (x86-64) only.

## 5. Core

### 5.1 Source
A uniform `read(offset, len)` over the host. On wasm it holds a fixed block cache (for example 64 × 256 KB).

### 5.2 RowIndex (sparse)
A "row" is a line for logs and JSONL, and a record for CSV and XLSX.

- **Sparse checkpoints:** store the byte offset of every 1,024th row. For 50 M rows that's about 400 KB, compared with about 400 MB for a full index.
- **Lookup:** to find row N, jump to checkpoint ⌊N / 1024⌋ and scan forward at most 1,023 rows.
- **CSV-aware:** the CSV indexer tracks quote state, so a newline inside `"..."` doesn't start a new row. Each checkpoint stores the quote state as well as the offset.
- **Built in the background** by an `IndexJob`. The scrollbar shows an estimated row count until indexing finishes.

### 5.3 Jobs (bounded work)
All heavy work is a `Job` with `step(budget) -> Done | More`.

- **Native:** jobs run on worker threads. Results reach the UI through signals.
- **wasm:** jobs run cooperatively, about 4 ms per frame.
- **Cancellable:** a new search cancels the old one, and closing a tab cancels all its jobs.
- **Deterministic:** the same input always gives the same result.

Job types: `IndexJob`, `XlsxExtractJob`, `SearchJob`, `FilterJob`, `SortJob`, `ExportJob`, `JsonStructureJob`.

### 5.4 Search
- **Modes:** plain text (a byte scan suited to SIMD) and regex.
- **Results:** a list of matching row numbers, stored as compressed runs of deltas. Memory is capped at 10 M matches, with a warning beyond that.
- **Progressive:** matches appear while the scan runs.

### 5.5 Filter
- **Lines (log / JSONL):** show only matching rows, or rows at certain levels (ERROR, WARN, …).
- **Tables (CSV / XLSX):** per-column conditions such as `=`, `≠`, `contains`, `>`, `<`, `empty`, `not empty`, combined with AND.
- **Output:** a row-number list, in the same format as search results. The view swaps its row mapping; nothing is copied.
- **Block pass** (`view/block_filter.loam`): the records are read in 256 KB chunks and split by the index's own record rule. A condition decodes only the cells it names (`scan.field_bounds`), and a plain ASCII cell is compared in place. The matches-only view with a plain needle runs on the native search threads. The filter follows the index while it is still growing. A record longer than a chunk falls back to the per-row test.

### 5.6 Sort (tables)
Sorting a multi-GB table can't happen in RAM.

- **External merge sort:** read in chunks, sort each chunk in memory (about 64 MB), write sorted runs of `(key, row_number)` to the DiskCache, then merge them.
- **Output:** a row-number permutation in the DiskCache. The view reads through it.
- **Progress:** "Sorting… 42%". Sorting can be cancelled.
- Sorting is optional; filtering and search work without it.

### 5.7 Export
- Write the current view (after filter and sort, with chosen columns) to a new CSV or JSONL file.
- **A `.json` source exports as `.json` only:** one JSON array, `[`, one object per line with commas between them, then `]` (`export.FORMAT_JSON`, forced in `jobs.start_export`; the dialog shows no format picker). Each object holds the chosen keys in the order picked, with the record's own value bytes compacted, so numbers, booleans, `null` and nested values keep their types. A key the record lacks is left out, as in the source. An export of no rows is `[]`. 139,859 of 1.4 M records (`country = Finland`, 214 MB source) export in about 8 s on the web, and the file parses equal to the same records of the source.
- Streams through a fixed 256 KB output buffer, so memory stays bounded.
- An unsorted view is written from 256 KB chunks of the file (`view/block_export.loam`). A plain record that holds every column is copied as it is, and other fields are decoded one by one. Cells are written in full: the grid's 4 KB display cap does not apply.
- An export started while a filter runs first catches up with the rows found so far. After that, the filter pass writes each kept row from the chunk it tested, so the file is not read again.
- A sorted view is written row by row, in the order of the sort.
- **Progress:** the status bar shows a bar and a percentage next to Cancel export (`jobs.export_permille`). The total is exact once the view is final. Before that it is estimated: the rows indexed so far, scaled to the file's size; for a filter, the share of tested records kept so far. The percentage never goes back and stays under 100% until the last row is written. A queued export (a sorted view waiting for its sort) sweeps the bar and says "waiting".
- Never writes to the source file.

### 5.8 Follow (logs)
- The host's `watch` reports growth, and the index appends the new rows.
- **Truncation or rotation** (size shrinks or the file ID changes): reset the index and say so in one line.
- When follow is on and the view is at the bottom, it auto-scrolls. Scrolling up pauses follow.

### 5.9 Cache and DiskCache
- **Cache (RAM):** decoded rows for the viewport ± 2 screens, in a fixed-size ring buffer.
- **DiskCache:** extracted XLSX sheets, sort runs, and the shared-string index.
  - Lives in a per-user folder that only the user can read.
  - Has a size cap (for example 20 GB, configurable), with the least recently used entries evicted first.
  - Entries are keyed by the file's path, size, and modification time, so reopening an unchanged file is instant.
  - Includes a one-click "Clear cache" button.

## 6. Formats

### 6.1 CSV / TSV
- **Delimiter sniff:** look at the first 64 KB for `,` `;` `\t` or `|`, with a user override.
- **Header detection:** guess whether the first row is a header, with a toggle.
- **Quotes:** supports RFC 4180 quoting, including escaped `""` and newlines inside quotes.
- **Parsing:** only rows that are visible, or that a job is scanning, are split into fields.
- **Column types:** guess number, date, or text from a sample, used for sorting and filter operators.

### 6.2 Excel (.xlsx / .xlsm)
An `.xlsx` file is a ZIP archive of XML files, so it can't be read at random positions. The plan is to extract each sheet once into the DiskCache, then treat it like a table.

```
open .xlsx
  → read the ZIP central directory (at the end of the file, with Zip64 support)
  → parse xl/workbook.xml → sheet names → SheetTabs
  → XlsxExtractJob (per sheet, in the background):
      stream-inflate xl/worksheets/sheetN.xml
      → streaming XML pull parser (<row>, <c r t s>, <v>, <is><t>)
      → write compact rows to the DiskCache + build the RowIndex
      → render the first screen as soon as the first rows arrive
  → shared strings (xl/sharedStrings.xml):
      stream into the DiskCache with an offset index; look strings up on demand (LRU cache)
  → styles (xl/styles.xml): only the number formats, so date cells display as dates
```

- **Inflate (DEFLATE)** is implemented in Loam (`format/xlsx/inflate.loam`), with no C library.
- **Formulas:** show the cached value (`<v>`). Never evaluate them.
- **Macros (`.xlsm`):** never executed.
- **Ignored in v1:** merged cells (show the value in the top-left cell), charts, images, comments, and conditional formatting.
- **Not supported in v1:** `.xls` (the old binary format). Show a clear message: "Save as .xlsx or .csv to open".

### 6.3 JSON
- **JSON Lines (`.jsonl`, or a file where each line starts with `{`):** shown as lines; clicking a line expands it into a tree. Only expanded lines are parsed.
- **An array of records (`.json` whose first bytes are `[` then `{`), on every host:** opens as a table at once, with no size cap. The source rewrites each 256 KB block as it loads (`json.array_rows_in_place`): the outer brackets become spaces, each comma between elements a newline, and a newline outside a string a space. Every element is then one JSON Lines row at the same byte offsets, so the index, filter, search, export and progress work unchanged. The parse state (depth, in a string, after a backslash) at each block's start is kept, so a block read out of order is rewritten the same. The native search threads read the file by path, so they are off for these files. A row's object opens as a tree in the row dialog. 214 MB, 1.4 M records: indexed in 1 s native, 3.5 s on the web; `country = Finland` plus an export (139,859 rows, written as a `.json` array; see 5.7) takes about 8 s on the web.
- **Any other JSON document (an object at the root, an array of plain values), on every host:** read into memory a block at a time in the jobs' frames ("reading the document N%"), up to 512 MB, then shown as a tree. Children are parsed only when a node is expanded, and arrays show a count without loading their items. A document that does not parse says so once it is read.

### 6.4 Log
- Highlight levels from a fixed table: ERROR, WARN, INFO, DEBUG, TRACE, FATAL.
- Detect common timestamp formats, used for "jump to time".
- Detect JSONL lines inside logs and allow expanding them.

### 6.5 Detection
Check the extension, then sniff the first 64 KB (ZIP magic number, `{` / `[`, delimiters, log levels). The user can always override the choice.

## 7. UI Components (Zeus)

```
App
├─ Tabs                     // one tab per open file
├─ Toolbar
│  ├─ SearchBox             // text or regex toggle
│  ├─ FilterBar             // level chips (lines) or column conditions (tables)
│  └─ Actions               // Sort · Export · Follow (logs)
├─ Body                     // one of:
│  ├─ LineList              // virtual list: Log, JSONL
│  ├─ Grid                  // virtual grid: CSV, XLSX, JSON-as-table
│  │  └─ SheetTabs          // XLSX only
│  └─ JsonTree              // virtual tree: single JSON document
└─ StatusBar                // size · rows · open time · matches · job progress
```

- **Everything is virtual:** only visible rows and columns exist as nodes, and a small pool of nodes is reused while scrolling.
- **Grid:** frozen header row, resizable columns, and a sort indicator. Double-clicking a cell shows its full value.
- **State is signals:** `scroll`, `query`, `filters`, `sort`, `matches`, `job_progress`, `follow`, `active_sheet`.
- **Keyboard first:**

| Key | Action |
|---|---|
| `Ctrl+O` | Open a file |
| `Ctrl+F` | Search |
| `Ctrl+G` | Go to a row |
| `Ctrl+E` | Export |
| `F` | Follow (logs) |
| `N` / `Shift+N` | Next / previous match |
| `Cmd+W` | Close the active tab |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next / previous tab |

- **Drag and drop** a file onto the window to open it.

## 8. Data Flow

```
open(file)
  → detect format
  → CSV / log / JSONL: render from offset 0 (< 200 ms) → IndexJob in the background
  → XLSX: read the ZIP directory → XlsxExtractJob → render the first rows (< 1 s) → keep extracting

scroll
  → scroll signal → RowIndex.lookup → Source or DiskCache read → Cache → paint

search, filter, or sort
  → cancel the old job → start a new one → row mapping signal → the view re-reads visible rows

export
  → ExportJob streams the current view to a new file → progress → "Exported 41,208 rows"
```

## 9. Edge Cases
- **Very long lines or cells:** render the first 4 KB with a "truncated: expand" marker.
- **Encoding:** UTF-8 by default. Detect a UTF-16 byte-order mark and convert during indexing. Show invalid bytes as `�`; never crash.
- **Line endings:** handle LF, CRLF, and CR.
- **Ragged CSV:** rows with more or fewer fields than the header get padded or flagged, never dropped.
- **Empty file, a header with no rows, or no newline at the end:** handle all three.
- **Binary or unknown file:** show a one-line message. A hex view is v2.
- **File changes while open (not in follow mode):** show "File changed: reload".
- **Corrupt XLSX** (a damaged ZIP or XML): show every row that parsed, plus "Stopped at row N: file is damaged". A sheet whose XML ends before `</sheetData>`, whether inside a row or between rows, is damaged too. A damaged sheet is never marked done in the cache, so the next open extracts it again over its leftover files.
- **Low disk space for the DiskCache:** pause the job and tell the user how much space is needed.

## 10. Security
- **Read-only.** Tonne never modifies source files, and export always writes a new file.
- **Nothing is ever executed:** no macros, no formulas, no scripts.
- **ZIP bombs:** cap the decompression ratio and the total extracted size, and stop if the actual size exceeds the declared size.
- **XML:** reject `DOCTYPE`, with no entity expansion (this prevents XXE and "billion laughs" attacks). Depth and length limits apply.
- **Cache file names are generated,** never taken from paths inside the ZIP archive (this prevents path traversal).
- **Every parser is bounded:** depth limits for JSON and XML, and length limits for lines, cells, and fields.
- **Fuzz** every parser: CSV, XLSX (ZIP, inflate, XML), JSON, and the row index.
- **DiskCache privacy:** folder readable only by the user, with "Clear cache" in the app.
- **Native apps (macOS, Windows) make no network calls and send no telemetry.** They have no auto-update.
- **Web demo only:** the site sends page views and time on the page to the site owner's analytics endpoint, with the referring site and a random visitor ID kept in the browser. Clicks are not reported, so file names in tabs stay private. The page says so under the app (`ui/screen.loam`, `TrackingNotice`). The web demo has no opt-out control yet.
- Files are never uploaded. Opening, searching, and sorting run on the user's machine.
- `dicey` appears only in the host's mmap and file APIs.

## 11. Project Setup and Layout

**Tooling:** the project is created, built, and run with **zeli**, the Zeus CLI.
- Scaffold Tonne with zeli. Don't hand-write the project setup or the build scripts.
- Build every target (win64, cocoa, linux, wasm) through zeli from the same source.
- Run tests, fuzzing, and benchmarks through zeli, so CI uses the same commands as local work.
- If zeli's generated layout differs from the one below, follow zeli's layout and map these folders onto it.

Commands (all from the repo root; `examples/zeus/tonne` is the app):

| Step | Command |
|---|---|
| Create (scaffold) | `./bin/zeli new tonne examples/zeus/tonne` |
| Build per target | `./bin/zeli build examples/zeus/tonne --target macos`, `--target windows`, or `--target web` (one target per run) |
| Run (dev window) | `./bin/zeli serve examples/zeus/tonne --target macos`, then `tonne [-f] <file>` for the built app |
| Test (app) | `./bin/zeli test examples/zeus/tonne` |
| Test (format parsers) | `./bin/zeli test packages/formats` |
| Fuzz | `./bin/zeli fuzz examples/zeus/tonne` (`TONNE_FUZZ_ROUNDS=20000` for a soak) |
| Bench | `TONNE_BENCH_FILE=<file> ./bin/zeli bench examples/zeus/tonne` |

Layout as built: the format parsers (CSV, sniffing, records, JSON, DEFLATE, ZIP, XML,
XLSX, log levels, column types, UTF-16) live in the Loam package `packages/formats`, so
other projects can use them. `examples/zeus/tonne/` keeps the file access (`host/`,
`core/`), the views and jobs (`view/`), the UI (`ui/`), tests (`tests/`, with
`tests/gen/` generators and `tests/fuzz/` seeds), and the benchmark (`bench/`).

```
tonne/
├─ host/
│  ├─ win64/   cocoa/   linux/   wasm/
├─ core/
│  ├─ source.loam
│  ├─ row_index.loam
│  ├─ job.loam
│  ├─ search.loam
│  ├─ filter.loam
│  ├─ sort.loam          // external merge sort
│  ├─ export.loam
│  ├─ follow.loam
│  ├─ cache.loam
│  └─ disk_cache.loam
├─ format/
│  ├─ detect.loam
│  ├─ csv.loam
│  ├─ log.loam
│  ├─ json/
│  │  ├─ lines.loam   structure.loam
│  └─ xlsx/
│     ├─ zip.loam   inflate.loam   xml.loam
│     ├─ sheet.loam   shared_strings.loam   styles.loam
├─ view/
│  ├─ log.loam   json_lines.loam   json_tree.loam   table.loam
├─ ui/
│  ├─ app.loam   line_list.loam   grid.loam   json_tree.loam
│  ├─ sheet_tabs.loam   toolbar.loam   filter_bar.loam   status_bar.loam
├─ cli/
│  └─ main.loam          // `tonne file.csv`, `tonne -f app.log`
├─ test/
│  ├─ golden/            // small files with exact expected output
│  ├─ fuzz/
│  └─ gen/               // generators for 1, 5, and 10 GB CSV, log, JSONL, and XLSX files
└─ bench/                // per zeus-proof.md: vs Excel, VS Code, Sublime, Modern CSV, klogg
```

## 12. Testing
- **Unit:**
  - row index lookup at checkpoint edges
  - CSV quote state across chunk boundaries
  - inflate against reference ZIP files
  - XML pull parser on Excel output
- **Golden:** small files in every format with exact expected rows, cells, matches, and tree shape. Include XLSX files saved by Excel, LibreOffice, and Google Sheets.
- **Fuzz:** every parser, run in CI.
- **Scale:** generated 5 GB CSV, log, and JSONL files and a 1 GB XLSX, with long lines, CRLF, quoted newlines, invalid UTF-8, and many sheets.
- **Bench:** open time, frame time, memory, search time, and sort time. Publish the results, losses included, as described in `zeus-proof.md`.
- **Tonne's tests** (`./bin/zeli test examples/zeus/tonne`, about 37 s, most of it compiling; the store tests compile the whole app, so they share one file):
  - `open_test`: delimiter sniff (`,` `;` tab `|`), LF / CRLF / CR, no final newline, a header with no rows, quoted newlines, delimiter and header overrides, ragged rows, column types, the 4 KB grid cap against the whole cell in an export, invalid UTF-8, UTF-16 LE and BE, `.xls`, a missing file, the row estimate and index progress, a damaged workbook opened twice, and JSON: arrays of records (compact, pretty-printed, across many blocks, a block read out of order) filtered, searched and exported, and documents read a block at a time into a tree, or found damaged.
  - `core_test`: the row set (runs, `at`, `position_at_or_after`, `run_from`), the block source (reads across blocks, the end of the file, growth after a reopen), and the cache folder.
  - `filter_export_test`: every operator (`=` `≠` contains `>` `<` empty, not empty) on cells, short rows and files; ANDed conditions; log levels; the export's columns, formats, quoting, escapes, long cells and refusals; and the export percentage while the index and the filter still grow.
  - `store_tabs_test`: tabs, search, Next/Prev (wrapping, and waiting for the scan), Go to row, the filter bar, level chips, header sort, the delimiter and header switches, reload after a change, the regex toggle, go to time, workbook sheets, and the export dialog with its bar and Cancel, and its JSON-only format for a `.json` file.
  - `view_test`, `block_filter_test`, `block_scan_test`, `tree_test`, `tabs_test`, `path_test`, and `fuzz/fuzz_test` (run with `zeli fuzz`).
- **Demo file:** `sh examples/zeus/tonne/tests/gen/demo.sh 2700000 tmp/tonne-demo.csv` writes the same 212 MB, 2.7 M-row CSV every time (orders: name, city, country, amount, date, note, state; every 7th note is quoted). In the web build in headless Chrome, a full export of it takes about 4.5 s and is byte-identical to the source. `country = Finland` plus an export (270,479 rows) takes about 3 s.
- **JSON demo files:** `tmp/tonne-demo.json` is the same kind of orders as one JSON array (214 MB, 1.4 M records, one per line); `tmp/tonne-demo.jsonl` holds them as JSON Lines. Both open as tables on the web and desktop.

## 13. Milestones

| # | Ships | Done when |
|---|---|---|
| M1 | CSV open and scroll (Grid) | 5 GB CSV opens in < 200 ms and scrolls at 120 fps |
| M2 | Search and column filter | 5 GB filtered in < 3 s with the UI responsive |
| M3 | Excel (.xlsx) | 1 GB XLSX shows its first rows in < 1 s; all sheets browsable |
| M4 | Export filtered view | Streams to CSV or JSONL with bounded memory |
| **Launch on LinkedIn** | CSV + Excel + filter + export | Demo: "Excel crashed. Tonne opened it in 0.3 s." |
| M5 | Logs + follow + CLI | `tonne -f` tracks a growing log and handles rotation |
| M6 | JSON (JSONL + single-document tree + view as table) | 1 GB JSON opens and expands lazily |
| M7 | Sort (external merge) | Sorting 5 GB completes with progress and can be cancelled |
| M8 | Web demo | Same core on wasm, with a 500 MB sample |

**Status (2026-12-12, branch `tonne/search-sort-platform-fixes`).** Measured on one Mac (Apple silicon, 4 search threads) unless noted. Numbers are from our own benchmarks, not from a published comparison.

- **M2 filter and M4 export (1.0 GB CSV of 1.1 billion bytes, 14.7 M rows; `bench/view_time.loam`, native, compute only):** a column filter (`country = Germany`, 1.47 M rows kept) plus a CSV export of the kept rows takes 3.7 s, down from 29.7 s. The matches-only view of the same rows plus the export takes 2.7 s, down from 8.2 s. The new export file is byte-identical to the old one. **Not measured in the desktop app's frames, and not at 5 GB.**
- **M2 and M4 on the web (same file, headless Chrome, 60 fps throughout):** the index finishes in about 8.5 s (before: about 85 s). Opening the file, adding the filter at once, and exporting takes 15.7 s end to end; the matches-only view plus export takes 17.6 s. A full export of the file takes about 16 s and is byte-identical to the source. Before this pass, the export did not finish within two minutes. The causes: `async.after(0)` from a frame step fired inside the same tick, so the host slept until the next interval timer (66 to 300 ms) between job frames; and the web host read ahead only after a miss.
- **Export progress:** a bar with the percentage in the status bar; see §5.7.
- **Scrollbar:** dragging the thumb of a tall grid (a 1 GB file is about 380 M pixels) overflowed 32-bit math in the engine, and the drag did not update the grid's scroll signal. Both are fixed (`zeus_scrollbar_tall_bind` test).
- **M2 search:** a 335 MB quote-heavy CSV with 556,666 matches searches in 111 ms (was 462 ms). A 5 GB file is extrapolated to about 1.7 s, against the 3 s target. **Not measured at 5 GB.**
- **M7 sort:** 5 million rows (295 MB) sort to the end in 13.1 s (was 19.5 s). The remaining cost is per-row CSV parsing of the key column. **5 GB not measured.**
- **M1, M3, M6:** not re-measured in this pass. XLSX (46 MB, 2 M rows): first screen 227 ms, full index 18 s. JSONL (258 MB, 3 M lines): open 9 ms, index 534 ms. Single JSON document and 1 GB sizes not measured.
- **M8 web:** builds with `zeli build --target web`. In headless Chrome, a 12.9 MB CSV opened in 14 ms, and a search matched the same count as `grep -c`. **Not in the web build yet:** sort, XLSX, UTF-16, follow, and clear cache. The app refuses these on web. JSON opens on the web: an array of records as a table, any other document as a tree (§6.3).
- **Windows:** builds and links for `x86_64-windows`, and the search threads use `CreateThread`. **Never run:** no Windows machine was available.
- **Linux:** no zeli target. The search kernel compiles for `aarch64-linux`, but the app is not built there.

## 14. Not in v1
Editing, formula evaluation, `.xls`, charts and images, compressed sources (`.gz` / `.zst`), remote files, plugins, themes, AI features, accounts.