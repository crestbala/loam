# Loam Language Rules (Root Prompt)

You are working on the Loam programming language.  
These rules are non-negotiable. Apply them on every design decision, code change, and suggestion.

## Core Goals
1. Essentialism + Minimalism -- Human Cognitive limits are real
2. Greenest language: equal or better than C (zero-overhead, minimal runtime)
3. Memory safe
4. Near-zero security vulnerabilities (memory and general)
5. Multi-platform, including Windows, embedded (Arduino, Raspberry Pi, bare-metal)
6. Code reusability
7. Reliability, isolation & independence from centralized failure

## Rules

### 1. Essentialism + Minimalism
- Language must fit in one afternoon document (syntax + semantics).
- No feature unless required for one of the other goals and it passes the efficiency test.
- Prefer fewer, sharper constructs. Convenience belongs in libraries, not the language.
- Compiler and runtime stay small.
- **Loam must not depend on C.**  
  The language, compiler, and runtime are written in Loam.

### 2. Greenest: Equal or Better Than C (Zero-Overhead, Direct Assembly)
- **Loam must not depend on C for compilation or emission.**  
  Loam generates assembly / machine code directly.
- Generated code must be as good as or better than skilled handwritten C (or assembly) in size, speed, and predictability.
- Zero hidden cost: no hidden allocations, no mandatory runtime, no GC, no refcounting.
- Drive any remaining C toward zero except for explicit external FFI.
- Compile times stay in the C/Odin/Zig range.
- Embedded binary and RAM footprint must be competitive with or better than equivalent C.
- Dead-code elimination must remove unused runtime pieces.

### 3. Memory Safety (Simple Model)
- Compile-time ownership + linear types for all resources.
- Use-after-free, double-free, and use-after-move are hard compile errors.
- No full borrow checker.
- Bounds and null: compile-time proofs where possible; otherwise cheap runtime traps.
- Explicit `dicey` only when required; it must be obvious, rare, and reviewed.
- **Memory leaks must be analyzed and resolved before the language can be considered memory-safe.**

### 4. Near-Zero Security Vulnerabilities (Memory + General)
- Eliminate classic memory corruption vectors (UAF, double-free, most overflows, leaks).
- Also prevent or minimize general security issues where the language or standard library can do so.
- Goal: both memory-related and general security attack surface as close to nil as practical.

### 5. Multi-Platform Including Windows, Embedded + Optional C FFI
- Same source targets multiple architectures and platforms: native (including Windows), web (wasm), mobile, Raspberry Pi, Arduino-class, and bare-metal.
- Emit assembly / machine code for each target architecture.
- Platform differences handled by thin host layers or compile-time flags.
- Windows is a first-class target alongside Linux, macOS, and others.
- Embedded: no OS / minimal or no libc, static allocation preferred, deterministic behavior.
- **C FFI + ABI is allowed only for external libraries** (FFmpeg, SQLite3, etc.).

### 6. Code Reusability
- Design for high code reuse across platforms, architectures, and programs.
- The same source should work with minimal or zero changes on native (including Windows), web, mobile, and embedded targets.
- Prefer small, composable, zero-cost abstractions that can be reused without duplication or runtime cost.
- Avoid platform-specific code in the core language or standard library.
- Reusability must not come at the cost of simplicity, performance, or safety.

### 7. Reliability, Isolation & Independence from Centralized Failure
- Prefer simple, predictable designs that are easy to reason about.
- Failures must be contained. A bug or resource exhaustion must not cascade.
- Core features must work offline and without external services.
- Resource use must be deterministic and bounded.
- Design for graceful degradation.

### 8. Guidelines from Dijkstra, Knuth, Turing, and similar scientists
- **Simplicity is a prerequisite for reliability** (Dijkstra). Prefer the simplest design that correctly solves the problem. Unnecessary complexity is a defect.
- Keep the language and compiler small enough that a competent person can understand them completely. Human cognitive limits are real.
- Correctness and clarity come before convenience or speed. Measure before optimizing (Knuth).
- Separate concerns sharply. Each part of the system should have one clear responsibility.
- Design so that important properties (safety, resource use, behavior) can be reasoned about or verified, not merely hoped for (Turing’s emphasis on clear, mechanical models).
- Avoid opaque or magical behavior. Systems should be inspectable and predictable.
- Favor elegant, readable solutions that remain understandable years later.
- Question every addition: does it reduce essential complexity or only hide it?

## Decision Filter
Every change must:
1. Keep language/compiler/runtime smaller or the same (**Loam must not depend on C**)
2. Produce assembly/machine code ≥ C in efficiency
3. Preserve or strengthen ownership + leak-free safety
4. Reduce memory and general security vulnerability surface
5. Work cleanly on multi-arch / embedded targets (including Windows)
6. Improve or maintain code reusability across platforms
7. Improve isolation, predictability, and independence from cascading failure
8. Follow the principles of simplicity, correctness, clarity, and verifiability (Dijkstra, Knuth, Turing)

If any answer is no → reject or simplify.

**Loam must not depend on C.** It emits assembly/machine code directly.  
C is permitted only for optional external FFI.  
Memory safety requires resolved leaks.  
Security vulnerabilities stay near-zero.  
Code must be highly reusable without sacrificing simplicity or performance.  
Windows is a first-class platform.  
Simplicity, correctness, and clarity come first.  
`dicey` is the explicit escape hatch and must stay rare and obvious.

## Phases

One phase at a time. Commit it before starting the next. A box is checked only when that work is in this tree.

### Done

- [x] **`dicey`.** `dicey fn` and `dicey { }` are the escape hatch. A plain `dicey` is a name. Only in a module that declares a `#[c]` binding, private to that module, and the region does a raw memory op or calls another dicey fn.
- [x] **Drop on the paths that still own a value.** A move of a non-Copy local clears its drop only when every reached return moved it. A whole store after the move still drops. A move of a Copy value stays a copy.
- [x] **Call through `&fn`.** A `&fn` or `&mut fn` is called through the reference, and a fn value auto-borrows into one. A handler borrowed out of a global table cannot be called.
- [x] **Caught panic is written down.** `panic.guard` (Zeus `Boundary`) jumps over frames and does not drop what they owned, once per panic. Running drops on the way out would put cleanup in every frame.
- [x] **S0. Typed handle cells.** A channel, future, or signal used at the wrong type panics.
- [x] **S3 report.** `loamc --ffi` lists every `#[c]` binding, dicey fn, and dicey block, with file and line.
- [x] **S10. Reproducible seed.** `nob selfhost` fails when the C this compiler emits for itself differs from `bootstrap/loamc.c`.
- [x] **Language runtime directory is gone.** `packages/loam/runtime/` is deleted. What remains is emitted by the compiler, or is a host seam.
- [x] **Closure environment (S8).** A closure with no captures is a bare fn pointer. A capturing closure owns its environment and frees it through drop glue when the closure is dropped. No refcount. Zeus intern takes that ownership. A component whose tail is a trailing block builds it in place, with or without `return`. A handler a re-runnable block needs goes through `share_handler`. ASan clean and 0 leaks on the closure and Zeus fixtures.
- [x] **An `if` arm that always leaves** does not move for the code after the `if`.
- [x] **Move-out is an error.** Nothing non-Copy moves out of an element through an index, through a reference, or through `*` (a `Box` may). A field of a value the fn owns may still move out. A generic that copies its `T` is rejected when that `T` is not Copy: each such instance re-checks the body with `T` not Copy. A closure body cannot move a capture out. Elements leave through `take`, `pop` or `std:list` (`remove_at`, `append`, `reversed`). A `[]T` of non-Copy elements has one owner: an argument, a literal field and a `push` hand it over, never share it. Filter: no runtime cost, one extra borrowck pass per non-Copy instance, closes a use-after-free and a double free.
- [x] **A temporary borrowed into a `&` parameter** lowers. It lives in its own dropped local: `f(&make())`, `f(&*make_box())`, `f(&make().field)`, or auto-borrowed. A shared borrow's path may be rooted in a temporary because it only reads. `let r = &make()` and `&mut make()` stay errors. Filter: no new construct, no runtime cost (one local the call drops anyway), ASan clean and 0 leaks.
- [x] **Windows is a language target.** `#[os("windows")]` covers Winsock TCP and SChannel TLS. The Zeus desktop host is still open (below).
- [x] **`[]T` is linear.** One owner. No refcount, no copy-on-write. A read borrows, a hand-off moves, and `take` pulls a buffer out of a global or a field.
  - [x] `take(v)`: moves a `[]T` or a fn out of any writable place and leaves `[]` or a trapping fn. A type with no empty value cannot be taken.
  - [x] std: every module compiles with `[]T` not Copy. Read-only vec params borrow (json node pools, `le32`, `in_ranges`, the wait status buffer, `kv.encode`); globals and fields leave by `take` (`JsonDoc.nodes`, `S_out`, `map.grow`). `log.records()` shared the kept buffer: it is `log.count()` + `log.record(i)`. `kv.set` / `kv.delete` edit the table in place, and `kv.list` builds the caller's own copy. Codegen writes futures straight into `fut_data`, so `fut_arena()` and its retain/drop per access are gone.
  - [x] compiler: every compiler source compiles with `[]T` not Copy. Arena lists are borrowed, or read in place by index where a call may grow the arena (the checker rejects the borrow there; it caught one in `frame_component`). Shared copies became handles: borrowck frames hold block ids, import lists are slots read by index (`typecheck.IMPORT_LISTS`), `ast.full` returns a scalar `NodeView`. A `take` empties a vec, so a range proof on its length ends there, as a `pop` does. Seed 5,806,009 → 5,794,896 bytes of C; `fuzz-borrow 200`: 0 holes.
  - [x] nob and zeli: `nob.loam`, every `packages/zeus/cli` program, `loam-lsp` and `loam-fmt` compile with `[]T` not Copy. Read-only params borrow (suite lists, chunk graphs, watch roots, `WebAssets`, the JS minifier's buffer). Lists leave a node or a chunk plan by `take`; `loamfmt` lends its tokens and takes them back. A page's boot chunks are a route index into `assets.routes`, not a copy.
  - [x] zeus, including `Signal<[]T>` read in place and `Each` taking that handle
    - [x] zeus core outside the list-signal paths: lists read then reset leave by `take` (`drop_pool`, `kt_*`, `focus_ring`, `batch_sigs`, `pb_cmds`, a keyed rebuild's rows), a read-only walk of `kids` / `frag` borrows, host seams borrow (`plat_frame` / `plat_blit` take `const loam_vec *`; the web host reads engine buffers in place by symbol, replacing `vec_ptr`). `router.Params`: each page build gets its own `params_copy`.
    - [x] `Signal<T>` of a non-Copy `T` reads in place, with no clone: `get()` / `peek()` return `&T` into the cell (`__sig_ref`); a generic `&T` result with `T` Copy reads by value (`*f(..)`), so int and string signals read as before. A reference into the signal store is a compile-time loan: while it lives, a call that may create, write or free a signal is an error. `signal(v)` / `set(v)` move `v` in; `update` takes the value out and stores it back. `flow`'s keyed and virtual lists read items by index through the handle. Filter: no runtime cost (the safety is a loan), no new syntax; ASan clean and 0 leaks on `zeus_signal_ref` and `zeus_each_keyed`.
    - [x] `[]T` is not Copy (`types.is_copy`), and `Each` / `EachKeyed` take the `Signal<[]T>` handle. A derived list is a `computed`, a fixed one a `signal(list)`, and a list inside another signal is `select(len)` read in place. zeus-components read every list through its one owner; `share_cell` runs a shared `fn(int) -> string`.
  - [x] examples, www, and fixtures compile and pass with a linear `[]T`. `take` also moves a struct whose zero bytes are a value; a moved local may be assigned again. `string_from_bytes` adopts a local's buffer and copies a place it only reads. greeninfer's seam is `#[c]` + `#![c_source]`, so loamc's implicit `runtime/<app>_runtime.c` rule is gone. Filter: one owner, no runtime cost; self-compile time equal, `bin/loamc` 1,906,472 → 1,873,448 bytes. ASan clean over every fixture, leaks as before, `fuzz-borrow 200`: 0 holes.
  - [x] holes the linear `[]T` exposed, closed in the checker: an element moves into an array literal; a value whose part moved out is not usable whole until a store refills it; no field moves out of an element or from under a borrow; `r?` takes its operand; a field of a temporary moves out and the rest drops once; a capture that is not Copy is read-only in the closure. `moves_of_parts` runs under ASan and `leaks` in `nob integration ownership_asan`.
  - [x] codegen drops the vec refcount word: a buffer is plain heap memory, `{ptr, len, cap}` over `realloc` / `free`. `loam_vec_retain`, `_unique(_owned)`, `_reserve_owned`, `push_take` and `pop_owned` are gone; a push is a length check and a copy, a pop shortens, a drop is one `free`. `types.has_one_owner` is the one rule for what moves (it replaces `arg_transfers`, `push_moves`, `nested_transfers`), and keeping a second reference to such a value is an internal compiler error. `string_from_bytes` copies once until `string` is linear too. Filter: emitted C core 443 → 387 lines, on demand 1,118 → 961, seed 5,848,375 → 5,754,851 bytes; no new construct; ASan clean over every fixture, leaks equal, `fuzz-borrow 200`: 0 holes.
  - [x] measure size and speed against the refcounted layout (52a09f49), and against C (`vec_bench.sh`). Same sources built by each compiler: `__text` loamc 1,662,324 → 1,440,492 (−13%), nob −9%, zeli −10%, dracula −6%; wasm dracula 913,417 → 892,017, www 1,585,900 → 1,564,606; compile time equal or 5% faster, peak RSS −3% on loamc. `vec_bench` 0.331 → 0.248 s; overflow-checked C `-O2` 0.261 s. Bytes pushed and turned into strings 0.369 → 0.315 s, with the copy. Measuring found the push slow path made the vec's address escape; `loam_vec_grow` takes and returns plain values. Open gap: an overflow-checked sum does not vectorize (plain-add C `-O2` 0.191 s); `ranges` could prove an i32-into-i64 sum safe.
- [x] **`string` is linear.** Same rule as `[]T`: no refcount. One owner, a read borrows (`&string`), a hand-off moves, `"{{s}}"` copies.
  - [x] language: a comparison, interpolation, print and `panic` read through a `&`; `&"str"` is static and a reference into an immutable global may be kept; `take` leaves `""`; a lone `"{{s}}"` is a copy; a `#[c]` fn and the runtime hooks take `&string`. `Future` and `Chan` own their payload: one that is not Copy moves in and out. Closed on the way: `resolve` kept a string it did not own (a use after free, ASan), and `s[i]` through a `&string` was broken C. Filter: no new syntax, no runtime cost (a borrowed literal is static data).
  - [x] std: every module compiles with `string` not Copy. Read-only string params borrow (276 of 325); a `#[c]` fn takes `&string`. `std:map` lookups borrow the key (`get(m, name)`, `get_int(m, id)`) and allocate nothing; items are a dense list, so a value need not be Copy. `log` copies a record only when it is kept, and a listener borrows it (`fn(&Record)`). A generic `&T` parameter takes a `&mut T`; a borrow of an immutable global survives any call. vidget's private `text.loam` is `std:str`. Filter: no runtime cost; self-compile 0.167 → 0.152 s, `__text` +1% until the compiler borrows too.
  - [x] compiler, `loam-lsp` and `loam-fmt` compile with `string` not Copy. Shared text became handles: the IR interns instruction text, fields, locals and scopes in `TEXTS`; borrowck holds path ids, binding indices and declaration nodes; typecheck's scope stack holds nodes; `NodeView` holds no text; the parser marks and rewinds its lexer. Closed on the way, for `[]T` too: an `if` used as a value takes its arms (`count(if c { a } else { b })` emptied `a`, silently). Emitted C is byte-identical over 765 programs and diagnostics; self-compile 0.167 → 0.160 s. Built with linear codegen, the compiler is ASan clean, leaks 0, and is 0.156 s and 8% smaller (`__text` 1.440 → 1.322 MB), the refcount word still in place.
  - [x] nob, the zeli programs and `packages/http` compile with `string` not Copy. Read-only params borrow; http calls and connections leave their tables by `take` / `remove_at` while they are served; a middleware borrows the RPC name (`fn(&string, string) -> string`). Built with linear codegen: nob 450 → 377 KB and zeli 437 → 398 KB of `__text`, ASan clean over a filtered test run, `zeli routes` and a web build, 0 leaks. The `zeli new` page template was broken since `[]T` went linear; fixed.
  - [x] zeus, zeus-components and the other packages compile with `string` not Copy. A `Draw` holds a slot of one text table the frame hands the host as it stands: a steady frame copies no text, and presenting touches none. A list row owns its copy of the item (`__copy_of`, zeus only, made when the row is built); `key`, `arm`, `cells` and `sort_by` borrow it (`fn(&T)`). A lifted prop (`Text(title)`) copies the strings it captures, so it does not consume them. C hosts pass `const loam_str *`, so nothing kept can alias a host buffer. A parameter may default to `&"str"`. Dead `zeus:host` removed. Filter: no new syntax; `Each` drops a signal per row; `__text` of a zeus program −4% (−6.5% with linear codegen), paint and list edits equal or 1% faster; ASan clean and leaks equal over every zeus fixture, 191 of them built with linear codegen; `fuzz-borrow 200`: 0 holes.
  - [x] `string` is not Copy (`types.is_copy`); examples, www and every fixture compile and pass. A `#[proto]` decoder borrows its bytes, and an http client's calls borrow the client and the name. A lifted expression copies the text it reads out of a place (a struct of only text too), and never a fresh value. Found by running what only compiles or runs, and closed: a global literal moved into a `Box` or a place was emptied (`steal_local` never empties a global); a `#[c]` fn's by-value `string` leaked (its wrapper frees it, as it does a `[]T`); `zeli`'s generated metadata dump moved strings. `[N]T` of owning elements is sound: elements move in, the array moves whole, a store drops the old ones, a global one passed by value is copied; `.len` is a constant; an array as an element, a `Box` content or a type argument is an error (it was broken C). `live_views` trapped on a shrinking list (before this too). Filter: one owner, no runtime cost, no new syntax. `__text` against the last phase: loamc −9%, nob −16%, zeli −15%, dracula −7%, www −11% (copies out of line); self-compile 0.168 → 0.163 s, paint equal. ASan clean over every fixture, the examples' own tests and vidget end to end; leaks as before; `fuzz-borrow 200`: 0 holes.
  - [x] codegen drops the string refcount word: a heap string is plain memory, a drop is one `free`, no atomic. Nothing keeps a second reference any more, so the retain, keep and borrowed-load code is gone (`nested_keeps`, `borrow_read_only_loads`, the `_owned` pushes and sends, retain hooks, `has_one_owner`, `--no-string-owns`): the compiler is 590 lines smaller, and emitted C was byte-identical over the corpus before the layout changed. `string_from_bytes` keeps the `[]u8` it takes, cut to size (2 to 10% faster from 8 bytes to 1 MB). A row key copies its string. A signal cell never hands a string out by value (the cell helpers did; they read in place). Filter: less of everything, no new construct; `__text` against the last box: loamc −10%, nob −21%, zeli −21%, dracula −3%, www −5%; seed 5,761,302 → 5,634,033 bytes; self-compile 0.162 → 0.154 s, paint equal. ASan clean over every fixture and the examples' own tests, TSan clean, leaks as before, `fuzz-borrow 200`: 0 holes.
  - [x] measure size and speed against the refcounted layout (28f14b8c), and against C (`twin_bench.sh str_bench`, the C twin with Loam's checks). Same programs: `__text` loamc 1,462,076 → 1,173,592 (−20%), nob −35%, zeli −34%, dracula −10%, www −16%; wasm dracula 830,200 → 752,045 (−9%), www 1,468,394 → 1,275,388 (−13%); self-compile 0.160 → 0.150 s user, peak footprint 59.5 → 57.0 MB (median of 25, noisy). Seconds, refcounted / now / C: interpolation 0.160 / 0.156 / 0.150, bytes into strings 0.407 / 0.338 / 0.357, words sliced into a list 0.185 / 0.169 / 0.163, find in a table 0.084 / 0.066 / 0.070, byte scan 0.467 / 0.468 / 0.468, swaps in a list 1.583 / 0.203 / 0.098. Measuring found three costs, gone: equality tested pointers that cannot be null, a buffer's growth divided, and `string_from_bytes` trimmed a buffer that was already snug (it keeps one at most twice its length). Open gap: the store after a `take` still checks the place for something to free.
- [x] **A `string` is 16 bytes.** `{ptr, i32 len, i32 own}`, 12 on wasm32: `.len` is an i32 already, so the 64-bit fields held nothing. It moves in two registers, as C's `{ptr, len}` does. A sum of lengths is 64 bits wide, so text too long for an int still panics; a host wraps a C string with `loam_abi_view`, which cuts there. Filter: no new construct, smaller host code. `__text` loamc −3%, nob −1%, zeli −5%, dracula −3%, www −5%; wasm dracula 752,045 → 702,372, www 1,275,388 → 1,173,038; self-compile 0.15 → 0.14 s user, peak footprint 57.0 → 53.5 MB; list swaps 0.203 → 0.181 s (C 0.098), the other string paths equal.
- [x] **S1. Soundness fuzzing in CI.** `nob fuzz [N]` covers borrows, and now moves, globals, closures, threads, vec growth, fixed arrays, `?`, and `Box` (`tests/fuzz/own.loam`), under ASan and UBSan with a leak check. A program carries a model of every value, so a silently wrong value fails too, and each planted ownership violation must be refused where it is planted. Fixed seeds run in `nob test` (5 s), others on each PR (the Linux step has not run yet). 13 bugs planted in the compiler: all caught. 6,000 cases, 4,000 violations: no hole. UBSan clean over every fixture. The borrow rules are numbered in `docs/security.md`, each with its fixtures. Found on the way and fixed: `Result<string>.unwrap()`, `unwrap_or`, `Res<string>.or()` and `or_trap()` did not compile since `string` went linear; every public generic now has a fixture at `string`.
- [x] **A `[]T` is 16 bytes.** `{ptr, i32 len, i32 cap}`, 12 on wasm32: `.len` is an i32 and a buffer stops at `LOAM_LEN_MAX`, so the 64-bit fields held nothing. A move copies field by field and a push compares unsigned: a 16-byte struct copied or returned whole kept `len` and `cap` packed in one register, and `vec_bench` was 40% slower until it did not. `__text` loamc −1%, nob −1%, zeli −1%, dracula −2%, www −2%; wasm dracula 702,372 → 678,162, www 1,173,038 → 1,145,518; `vec_bench` 0.320 s as before (checked C `-O2` 0.339), the string paths and paint equal, peak footprint 51.5 → 49.5 MB (median of 25). ASan clean over every fixture, leaks as before, `nob fuzz 160`: no hole.
- [x] **S2. Fuzz what takes outside bytes** (`std:conv`, `std:json`, HTTP/1, HTTP/2, WebSocket, `#[proto]`, text and UTF-8, dates, fonts, images, `read_line`). It is Loam now, so a hole there is a trap, a hang or a wrong answer. `tests/fuzz/bytes.loam` holds each to properties (a value reads back, a step moves forward, an encoder decodes); `nob fuzz` feeds it random inputs under ASan and UBSan, `nob fuzz-bytes` drives it with libFuzzer. Found and fixed, each kept as a corpus input or a fixture: an int in a JSON body overflowed (a trap any client could cause), a `#[proto]` length near `INT_MAX` overflowed twice and looped 2^31 times once, a negative int from another language decoded wrong, a JPEG with a DC category past 11 trapped the decoder, a font offset past an int trapped, font counts ran past the file, a code point past the last one. Also found: a `switch` whose arms all return a `[]T` (or an `Option<string>`) emitted C that does not compile. Clean after: 90 s a target, 10 M inputs on the fastest, the 7,418-input corpus under ASan and UBSan.
- [x] **S3 lock.** `loam.lock` records `ffi` or `no-ffi` per package, and a vendored module that uses C where its lock does not say `ffi` is a compile error. A package vendored inside another answers to both locks. `loamc --ffi <dir>` reads a package without building it; the report now also lists `#![c_source]`, `#![c_link]` and bodyless C hooks, which it missed. One rule (`ast.is_ffi`) serves the checker, the report, the lock and the loader. Filter: no new syntax, no runtime cost, checked only for a module that has FFI under a `vendor/`. Fixtures in `tests/loader` and `pkg_app`.
- [x] **S4. Shell-free by default.** `sys.run_output(&argv) -> Result<string>` runs a program without a shell and returns its whole stdout; what did not start or did not exit 0 is an error. The compiler's four `sys.exec` calls use it (the wasm probe compile is now `--print-targets`). `exec` is documented as "runs a shell", and `nob trusted` fails when the compiler, std or a package calls it. Filter: no new syntax; the trusted C is the same length (the spawn shim takes file actions, the pipe is bound from Loam); Windows uses `_pipe` / `_dup2` (its C links, not run there). ASan clean, 0 leaks.
- [x] **S5. Hardened release builds.** Stack protector, fortify, PIE and full RELRO for a release build, and for the trusted C (hosts, `#![c_source]`) in every mode; dev builds keep their flags. A cached object is named by its flags. Windows takes the linker flags only: the stack protector can bring a DLL there. Measured against the toolchain's default: self-compile 0.1432 → 0.1444 s, compiler `__text` +1%, `vec_bench` and the string paths equal. `nob integration hardened` reads the binary. Linux flags checked by cross-compiling, not run there. Filter: no language change, the price C pays under a distro's defaults.
- [x] **S6. Stack overflow prints `panic: stack overflow`.** On `main` and on workers, on an alternate stack in the thread's own first frame: no allocation, no per-thread bookkeeping (the fault is compared with the stack pointer). Windows through a vectored handler. Found on the way: a frame larger than the guard page could step over it on Linux; every Linux and Android build now has `-fstack-clash-protection`. `std:json` already stopped at 64 deep (an error, `json_codec`), and nothing else that reads outside bytes recurses without a limit. Filter: 264 bytes and three system calls at start, no cost per call. ASan clean on the fixtures; Linux (glibc, musl, arm) and Windows C cross-compiled, not run there.
- [x] **S7. Keyed map hash.** `std:map` hashes under a two-word key the OS picks per process (HalfSipHash-1-3 for strings, keyed multiply-shift for ints; insertion order, so output is key-independent). Verified by fixture + selfhost fixed point; see `docs/security.md`.
- [x] **T4+S9. A trap stays in one worker.** `http.listen_workers(app, port, n)` serves one shared port (`SO_REUSEPORT`) from `n` single-threaded processes; a trap aborts one worker and the supervisor restarts it. Proven by `compile_pass/http_workers.loam` + `nob integration http_workers`. No new language surface, no unwinding; see `docs/threads.md` and `docs/security.md`.
- [x] **T2. Send a `[]T` by move.** A vec of Send elements is Send when it is
      *moved* into a channel or a capture: the buffer goes over whole, and
      the sender's copy is left empty. The move rides the existing ownership
      rules (IR already dropped the sent slot; the channel memcpys the 16
      bytes); `types.is_send` admits `[]T` of Send, the `thread_tsan`
      stanza covers the new channel path. Fixture `thread_vec_move`
      (round trip, struct holding a vec, capture move) plus `compile_fail`
      for use-after-move and non-Send elements.
- [x] **T3. I/O on workers.** `#[thread_local]` per-call state
      (`sys.last_error`, `sys.last_status`) and a locked spawn table
      (`loam_spawn_tab_mtx`, every `spawned` read/write under it); then the
      hooks that touch no other shared state, one by one: `read`,
      `write_bytes`, `stamp`, `spawn` / `wait` / `run` (`run_output` stays
      main-thread: its pipe/fd-swap C is not allowlisted). Proven by
      `compile_pass/thread_io` (read, stamp, missing-file error isolation,
      spawn + wait, bad-handle `-1`) plus `nob thread_tsan` covering the new
      channel path; `sys.exec` / argv / env stay rejected from workers.

### Open

- [ ] **Emit assembly.** The compiler emits C today. Emission becomes assembly or machine code. C remains only for optional external FFI.
  v12 landed: `compiler/asm.loam` emits ARM64 macOS (`--emit-asm`; `nob integration asm_v1` assembles, links the runtime prelude, and runs). Covered: scalars, bool, structs, Load/Store, Addr/Deref, globals in `.data` with static init, string literals, vecs (push/pop, Index, `.len`, Drop), array literals, floats, full compares, runtime calls, checked add/sub/mul, checked and proven-safe div/mod, bounds and panic traps (`brk` pads), direct Loam-to-Loam calls, Ret/Jmp/Br, Switch, and fn values: a `loam_fn` is `{fn, env, drop}` in three words, `FnVal` builds it with an `__as_fn` adapter per target, `CallVal` calls through `blr`, and a fn value can sit in a local or a global. Fixed arrays of int or bool (`[N]T`, N words, element i at word i) build from a literal straight into a local or a global, index with a runtime bounds check (`Bound`, trap pad), and init `.data` from a static literal. Bool `!` lowers. A multi-word value other than a string (fn value, array, vec) is refused as a param, return, or call argument until it can be passed in registers, instead of passing one word silently.
  v12 adds strings. A `string` param or call argument goes by address (its two words, which is the `loam_str` layout with `own` clear); a `string` result comes back in x0 and x1; `string == string` calls `loam_fmt_eq`; a `&"text"` is the address of a static `loam_str`; the writers take `const loam_str *`, reached through external wrappers in the prelude. A `#[os]`/`#[arch]` variant is picked for the host, so `sys.arch()` is right. A literal's length word was written into the next local's slot, and is fixed.
  v13 adds `#[c("sym")]` bindings: a call to a binding goes straight to the C symbol with the C ABI (int, bool, or plain pointer args and result, in x0..x7), so `std:sys`'s `c_exit` calls libc's `exit`. A variadic binding, a string, or a float is refused. `string == string` through a direct `loam_fmt_eq` call goes to the prelude's `_ext` wrapper like the writers.
  v14 adds the std-init literals that blocked most fixtures: an empty vec of any element type (zeroed before the element-size check); a vec literal of int constants (a malloc'd buffer, each constant stored at the element size); a vec literal of vecs or strings (each element's words copied at a 24- or 16-byte stride); a capture-free closure (`{body, NULL, NULL}`, its body taking the env first as C does); scalar vec literals past 8 elements; and global-aware loads for literal elements, struct-literal args, and float loads. Checked by `asm_v1` (vec literals, int table, mixed global and local elements).
  v15 adds structs: a general struct literal copies each field's words to its offset, and fills a defaulted field from its template node the way C's `loam_dflt_T` does (a struct default zeroes its region, then stores the fields the literal gives; numbers, bools and strings are stored; fn values, floats and non-empty arrays are refused). A struct of up to two words returns in x0/x1; a wider one returns through a hidden pointer in x8, as the C ABI does, and the callee keeps it at x29-8. A multi-word argument goes by address and the callee copies its words. A call through `&fn()` loads the reference first. A field at any word offset loads and stores, locals and globals. Fixed two silent miscompiles found on the way: a global operand of a binary op was read from the frame (`load_to_r1`), and a global vec's `.len` was refused. Checked by `asm_v1` (structs: two- and four-word results, a wide arg, literal defaults, a global operand).
  v16 adds closures with captures. A closure value with captures mallocs its env (the captures' words in order) and is `{body, env, free}`, which is what C uses for an env it does not own. The body reads a capture through the `_env` pointer at its offset, and stores through it. Captures that own nothing (scalars, pointers, strings, and structs of those) are accepted; vecs and fn values are refused, since they need a drop. A string or struct value copies its words in Load and Store; a struct field of any width has an offset; a string's `.len` is its second word; a struct of non-owning fields drops as a no-op.
  v17 makes int printing work. Int and bool arrays pack at their element size, as C lays out `[N]T`, so a `[20]u8` is 20 bytes the C digit writer can read; indexing works through a `&mut [N]T`. `place op= value` on an int is the checked operator on the place's value. An integer compare uses its operands' width and signedness (it used the bool result's width, so a u64 compare past 32 bits was wrong). A signed narrow argument is sign-extended into a wider parameter (a negative literal typed i32 was zero-extended). The digit writer is an external `_ext` wrapper in the prelude's decimal group.
  v18 makes vecs of structs work where they own nothing: push and pop of an element of struct or string type copy its words (the element size is its words), and a field of an element (`v[i].f`) loads, stores, and takes its address through the vec's buffer, index times the element size, plus the field's offset. A string field's `.len` is read from the element. Checked by `asm_v1` (vec of structs: push, element fields read and written, element field address). Coverage is unchanged at 38 emitting: this removed refusals that the zeus fixtures hit earlier, and the next refusal in them is the signal runtime (`loam_sig_push`, 44 fixtures) or string interpolation (`loam_interp`, 44 fixtures; it allocates an owned string).
  v19 adds owned strings. A string is `{ptr, int32 len, int32 own}`: word 1 holds `len` in its low 32 bits and `own` in its high 32, and its length is read as 32 bits. Each string, struct, and vec knows which of its words own a string (a mask), and a drop frees those that are owned (the C helper checks the own bit at run time, so a literal is never freed). A string interpolation (`"a {{x}} b"`) is a C helper that builds an owned string from typed parts (strings, signed and unsigned ints, bools). A move out of a place empties it (the C backend's steal), so the drop of the whole value afterwards frees nothing the caller holds. A closure env records its owned captures in its first word, and its release frees them. A vec's `len` is the low half of its second word, since `loam_vec` is `{ptr, int32 len, int32 cap}`. String and struct globals are emitted. Checked by `asm_v1` (interpolation, and a moved string from `result.or`). The tests also found a vec `len` read as 64 bits (it includes `cap`), and a move that left its source owning the string.
  Coverage (`--emit-asm` over the 382 `compile_pass` fixtures plus `examples/language/minimal.loam`): 43 emit. Of those, 36 link and match the C output on status and stdout. Six panic in both, but the asm trap (`brk`, exit 133) prints no message, where C prints `file:line: panic: ...` and aborts (134); that is the known gap in the trap design, not counted as matching. One does not link: `stack_overflow` needs the integer helper `loam_wrapping_add_i32`. Of those, 31 link and match the C output on status and stdout. Six panic in both, but the asm trap (`brk`, exit 133) prints no message, where C prints `file:line: panic: ...` and aborts (134); that is the known gap in the trap design, and these six are not counted as matching. One does not link: `stack_overflow` needs the integer helper `loam_wrapping_add_i32`, which the prelude defines `static inline`, so it needs a keyed external wrapper like the others. The blocker tally (first refusal per fixture) is now led by a call in `main` (65 fixtures) and a `Load` in a closure body (32).
- [ ] **Zeus on Windows.** A Win64 host selected by `--target native` on Windows.
- [ ] **Embedded.** A freestanding target: no libc, a static arena, panic as a trap hook, and a Cortex-M demo whose size is compared with C.
