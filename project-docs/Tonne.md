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

### 5.6 Sort (tables)
Sorting a multi-GB table can't happen in RAM.

- **External merge sort:** read in chunks, sort each chunk in memory (about 64 MB), write sorted runs of `(key, row_number)` to the DiskCache, then merge them.
- **Output:** a row-number permutation in the DiskCache. The view reads through it.
- **Progress:** "Sorting… 42%". Sorting can be cancelled.
- Sorting is optional; filtering and search work without it.

### 5.7 Export
- Write the current view (after filter and sort, with chosen columns) to a new CSV or JSONL file.
- Streams row by row, so memory stays bounded.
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
- **A single JSON document:** a `JsonStructureJob` records the byte ranges of `{ }` and `[ ]` containers. Children are parsed only when a node is expanded, and arrays show a count without loading their items.
- **Table mode:** if a JSONL file, or a top-level array, contains objects with similar keys, offer "View as table", which uses TableView.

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
- **Corrupt XLSX** (a damaged ZIP or XML): show every row that parsed, plus "Stopped at row N: file is damaged".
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

- **M2 search:** a 335 MB quote-heavy CSV with 556,666 matches searches in 111 ms (was 462 ms). A 5 GB file is extrapolated to about 1.7 s, against the 3 s target. **Not measured at 5 GB.**
- **M7 sort:** 5 million rows (295 MB) sort to the end in 13.1 s (was 19.5 s). The remaining cost is per-row CSV parsing of the key column. **5 GB not measured.**
- **M1, M3, M6:** not re-measured in this pass. XLSX (46 MB, 2 M rows): first screen 227 ms, full index 18 s. JSONL (258 MB, 3 M lines): open 9 ms, index 534 ms. Single JSON document and 1 GB sizes not measured.
- **M8 web:** builds with `zeli build --target web`. In headless Chrome, a 12.9 MB CSV opened in 14 ms, and a search matched the same count as `grep -c`. **Not in the web build yet:** sort, XLSX, single JSON documents, UTF-16, follow, clear cache, and view as table. The app refuses these on web.
- **Windows:** builds and links for `x86_64-windows`, and the search threads use `CreateThread`. **Never run:** no Windows machine was available.
- **Linux:** no zeli target. The search kernel compiles for `aarch64-linux`, but the app is not built there.

## 14. Not in v1
Editing, formula evaluation, `.xls`, charts and images, compressed sources (`.gz` / `.zst`), remote files, plugins, themes, AI features, accounts.