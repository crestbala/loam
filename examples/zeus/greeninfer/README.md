# GreenInfer

Ultra-lightweight, zero-dependency, local-first vector memory engine on
macOS Apple Silicon — written in Loam. Phase 1 ships the **memory engine
core + a macOS desktop check UI** (Zeus/Cocoa); the watcher and frontier
agent phases land on top next.

```
examples/zeus/greeninfer/
  greeninfer.loam            desktop UI (engine + watcher + search harness)
  engine.loam                the engine: all policy in Loam (capacity, count
                             mirror, top-k sweep, embeddings, cosine norm)
  watcher.loam               folder scan, 500-token chunker, manifest diff,
                             per-chunk labels/snippets
  agent.loam                 frontier pipeline: retrieval -> context payload
                             -> offline reply or optional TLS API call
  main.loam                  headless CLI (greeninfer-macos)
  smoke.loam                 headless self-test (no window)
  runtime/greeninfer_runtime.c   the C seam — POSIX mmap + ARM NEON kernel,
                             nothing else (files come from `std:sys`)
```

## The seam rule

Everything that decides lives in Loam, where the language's checks apply:
bounds traps on every row access, overflow traps on every counter, safe
ownership of every buffer. The C seam is only what Loam cannot express:

- `gi_sys_mmap` / `gi_sys_munmap` — POSIX zero-copy mapping (`MAP_SHARED`;
  pages fault in, nothing is ever `read()` into a Loam buffer)
- `gi_neon_dot_product` — Apple Silicon NEON kernel (`float32x4_t`,
  `vmlaq_f32`, `vaddvq_f32`)
- row trampolines — a map is an opaque `int` handle; each entry re-validates
  handle, header magic, and row bounds before touching the mapping. Loam
  never sees a raw pointer.

File layout (engine-owned constants, sealed in the seam):

```
64 B header  { magic "GIM1", u32 dim, u64 cap, u64 count }
cap rows     { u32 id + 384 f32 }        stored vectors
1 scratch row                            query staging for the search sweep
```

`search_knn` (engine.loam) stages the query once in the scratch row, then
sweeps every stored row with one in-place NEON dot each — no per-row
conversion, no copy — while Loam keeps the top-k.

## Build & run (macOS desktop)

`engine.loam` names the seam with `#![c_source]`, so every program that
imports it builds and links it. From the repo root:

```
./nob.sh                      # loam (once)
./run.sh greeninfer           # compile + open the Cocoa window
```

## Headless self-test + CLI

```
# smoke: engine + chunker + cosine + folder scan assertions
./bin/loamc --run examples/zeus/greeninfer/smoke.loam

# CLI demo: index ./examples/zeus/greeninfer, run 4 prompts, print hits + timing
./bin/loamc examples/zeus/greeninfer/main.loam -o greeninfer-macos
./greeninfer-macos
```

`./nob.sh test` also compiles and headless-runs the desktop app itself.

## Phase plan

1. **Engine core + desktop check** (done): mmap storage, NEON sweep,
   word-overlap embedding stub, timing in the UI.
2. **Watcher + chunker** (done): recursive folder scan with manifest diff,
   500-token chunk boundaries for source + markdown, cosine embeddings
   (L2-normalized on insert, so sim % is cosine), live auto-reindex in the
   desktop app.
3. **Frontier agent** (`agent.loam`, done): KNN-retrieved context assembled
   into a minimal payload; offline context answers by default, optional TLS
   call to Anthropic / xAI style endpoints when a key is configured (all
   failures degrade to the offline answer).
4. **CLI + packaging** (`main.loam`, done): `greeninfer-macos` build, RAM
   budget pass (< 15 MB RSS, measured).

Remaining for the presentation demo: final UI pass over the watcher +
search experience (kept untouched until the engine layers were complete).
