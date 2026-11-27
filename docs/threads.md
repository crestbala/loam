# Threads: what exists and what to add

Moved out of the self-hosting plan on
2026-11-12. **This is not part of the 100% self-hosting claim.** The
compiler is single-threaded and needs nothing here; it is checked after the
claim. Related plans: [security.md](security.md) (S9 relies on T4) and
[runtime-in-loam.md](runtime-in-loam.md) (R3 lands with T1).

## What exists

Checked on 2026-11-11 against `std/thread.loam`, `src/threadcheck.c` (since
deleted) / `compiler/threadcheck.loam` and `runtime/loam_rt.h` (since
moved into codegen's `thread` group):

- `thread.spawn(cb)` runs a closure or a named fn on a new detached pthread.
  `thread.chan<T>(cap, init)` makes a bounded FIFO with blocking `send` /
  `recv` and non-blocking `try_send` / `try_recv` / `ready`, guarded by a
  mutex and two condition variables in the runtime.
- The Send discipline is checked at compile time (`threadcheck.loam`). A
  spawned closure may capture only Send data: `int`, `float`, `bool`,
  `string`, a `[]T` of Send (moved whole — the sender's copy is left
  empty), `Chan<T>`, and structs of those. `fn`, `Box` and borrows are
  refused, and `#[no_send]` UI handles (`Signal<T>`, `Node`, `Future<T>`) are
  refused. The spawned code and everything it calls may not read or write a
  module global or call the C seam, except a pure allowlist (string
  plumbing, the clock, sleep, the channel ops). This is the proof that there
  are no data races: shared mutable state is unreachable from a worker.
- A worker can do file and process I/O (T3): `sys.read` / `write_bytes` /
  `stamp`, `sys.spawn` / `wait` / `run` (`run_output` stays main-thread:
  its pipe and fd-swap C is off the allowlist). Per-call state is
  thread-local (`#[thread_local]` `sys.last_error`, `sys.last_status`), and
  the spawn table has its own C lock (`loam_spawn_tab_mtx`, held across
  every table read and write in `std/sys.loam`). `compile_pass/thread_io`
  proves it: the worker reads, stamps, spawns a child and waits, while the
  main thread's error stays empty.
- A `string` has one owner and no refcount. It is Send because it moves: a send
  or a capture hands its buffer over. A `[]T` of Send is Send the same way
  (T2): the buffer goes over whole and the sender's copy is left empty.
- On wasm, `spawn` does nothing and channels are inert. The program still
  runs, on one thread.

## Limits

- Bulk data crosses threads by move. A `[]T` of Send goes over whole: a worker
  gets the buffer, and the sender's copy is left empty (rule 3 below holds it —
  a use after the move is refused).
- A worker can do file and process I/O (T3): `read`, `write_bytes`,
  `stamp`, `spawn` / `wait` / `run`. Still main-thread only: argv/env
  (`sys.arg`, `sys.env`), the shell (`sys.exec`), `run_output` (pipe and
  fd-swap C), stdin (`read_line`, `read_stdin`), `watch_*`, sockets, and the
  HTTP server (one thread; multi-core is T4's process-per-worker).
- There is no join and no thread handle. A caller learns a worker is done
  only from a message, or from `thread.running()` for all workers at once.
- ThreadSanitizer checks the runtime's thread code on every `nob test`
  (`thread_tsan`, T1), but only on the paths five programs exercise: the
  thread fixtures prove what the checker refuses, and TSan only sees the
  interleavings a run happens to produce.
- No mutexes or atomics in the language. This is deliberate: channels plus
  the Send rule are the whole model, and that stays.

## Plan, smallest first

- [x] **T1. ThreadSanitizer stanza.** Done 2026-11-15. `thread_tsan` (a
      host stanza, so every `nob test` runs it) builds `thread_stress`
      (new: 8 workers × 400 jobs, strings both ways plus a struct channel,
      every send / recv / try_* and both condition-variable waits),
      `thread_chan`, `thread_busy`, `thread_spawn_mod` and
      `async_await_stress` with `-fsanitize=thread`, all at once, and fails
      on any report, a non-zero exit, or `thread_stress` output that
      differs from its golden. The runtime's channel and mutex C
      is in each program's own C, so it is instrumented (the binaries call
      TSan's read and atomic hooks). A host that cannot run TSan at all (no
      runtime, or a Linux kernel layout TSan rejects) reports `skip`, not a
      failure. Proven to bite: a planted race in a `#![c_source]` file and,
      in a scratch copy of the runtime, a blocking `recv` with its lock
      removed are both reported (`data race ... loam_thread_recv__string`).
      Today's runtime: no reports. 1.0 s warm, 2.4 s cold; the suite stays
      at 9 s.
- [x] **T2. Send a `[]T` by move.** A vec of Send elements is Send when it is
      *moved* into a channel or a capture: the buffer goes over whole, and
      the sender's copy is left empty (IR already cleared the drop on
      `needs_drop` send payloads; the channel memcpys 16 bytes field-wise).
      The move is checked by the existing ownership rules, so no new checker.
      Test: `compile_pass/thread_vec_move.loam` (channel round trip, struct
      holding a vec, capture move), plus `compile_fail` cases for a use after
      the move and for a non-Send element (`[]fn`).
- [x] **T3. I/O on workers.** `#[thread_local]` per-call state
      (`sys.last_error`, `sys.last_status`) and a locked spawn table
      (`loam_spawn_tab_mtx`, every `spawned` read/write under it); then the
      hooks that touch no other shared state, one by one: `read`,
      `write_bytes`, `stamp`, `spawn` / `wait` / `run` (`run_output` stays
      main-thread: its pipe/fd-swap C is not allowlisted). Proven by
      `compile_pass/thread_io` (read, stamp, missing-file error isolation,
      spawn + wait, bad-handle `-1`) plus `nob thread_tsan` covering the new
      channel path; `sys.exec` / argv / env stay rejected from workers.
- [x] **T4. A multi-core HTTP server**, without new language surface: done.
      `net.tcp_listen_reuse_on` binds with `SO_REUSEPORT` (Windows: the plain
      listener; wasm: `-1`), and `http.listen_workers(app, port, n)` runs the
      supervisor: itself plus `n - 1` spawned children, each serving its own
      shared-socket listener, so handlers keep their globals and no state
      moves. A child that exits is restarted from the supervisor's serve loop
      (`sys.child_exited`, non-blocking `waitpid`/`WaitForSingleObject`).
      Each process stays single-threaded. A crash takes down one worker, not
      the server — this is S9's answer.
      Fixtures: `compile_pass/http_workers.loam` (double bind, one worker's
      round trip), `serve/http_workers.loam` + `http_workers_probe.loam`
      (`nob integration http_workers`: ping, trap one worker, ping again).
- [ ] **T5. Join, only if T3/T4 need it**: `spawn` returns a `#[no_send]`
      handle and `thread.join(h)` blocks until it is done. A channel does this
      today, so this item stays empty unless a real program needs more.
- Not planned: a multi-threaded compiler. Every pass already matches or
  beats its C twin on one thread, and the build time is `cc`, which already
  runs in parallel through `sys.spawn`.
