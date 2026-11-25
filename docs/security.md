# Security plan: what holds, what does not, and what to do

Moved out of the self-hosting plan on
2026-11-12. **None of this is part of the 100% self-hosting claim.** That
claim needs memory safety from safe Loam (definition item 6), and it holds
since the `Box` fix.
The work here hardens what surrounds it: checker soundness found by a
generator rather than by accident, the trusted C, FFI, the shell, servers,
the binary and the seed. It is checked after self-hosting is declared.
The runtime's C moving to Loam, which shrinks the trusted C of gap 2, has
its own plan in [runtime-in-loam.md](runtime-in-loam.md).

Every item names the probe or test that closes it, and follows the
essentialist rule. S1 and S2 come first: they look for holes like the ones
below, and any hole found in safe Loam is fixed at once, whatever else is
in flight.

## What holds and what does not

"Bulletproof" is not a property any language has. The goal is narrower and
checkable: **no memory-safety bug reachable from safe Loam**, and every other
risk is on a short, explicit list with a test or a documented boundary.

Holds today (probed on 2026-11-11 with a built program, not taken from the
docs). Each of these traps with a message instead of corrupting memory:

- `+ - *` overflow;
- an out-of-range integer conversion (`int(i64(3000000000))`);
- division by zero;
- a shift past the width;
- an index out of bounds;
- out of memory (every runtime `malloc` / `realloc` is checked).

Also in place:

- Ownership, moves and borrows are checked. References are second-class.
  Safe code has no pointer type and no null. `dicey` is the C ABI only:
  a module that declares a `#[c]` binding, a
  private fn or a block, and `raw_addr` / `raw_read` / `raw_write`.
- `sys.spawn` / `sys.run` / `sys.run_output` take an argument list, with no
  shell.
- Vendored packages are pinned by checksum in `loam.lock`.

Two holes reachable from safe Loam were found while writing this plan
(2026-11-11), each by a program that compiled cleanly and then broke memory:

- **Fixed: a `#[c]` binding could be called from any module.** `sqlite` and
  `crypto` bind raw C that takes an address as an `i64` (`free`, a `memcpy`
  from a column pointer). An importer could call `crypto.c_free(i64(12345678))`;
  the program checked and then aborted in `free`. A `#[c]` fn is now private
  to the module that declares it. A call by name, through
  `import { c_fn }`, as a method, or as a fn value from anywhere else is an
  error: "#[c] fn 'c_free' is private to module 'crypto'; call one of its
  safe wrappers instead". Both compilers report it identically
  (`compile_fail/c_attr_private.loam`, with `tests/mod/c_binding.loam`), and
  no program in the repo called another module's binding. The trusted code
  of a package is now exactly its `#[c]` modules and their C sources.
- **Fixed: a handle could be forged at another element type.** `Chan<T>`,
  `Future<T>` (`std:async`) and `Signal<T>` (Zeus) are plain `{ id: int }`
  structs whose `T` no field uses, and the runtime kept each cell's bytes by
  id, untyped. `Chan<string> { id: pairs.id }` over a channel of
  `struct { i64, i64 }` read both words back as a string's pointer and
  length: `s.len` was the chosen 64, and `s[3]` read address 4099 and
  crashed. A forged `Future<[]string>` over a `[]int` future read 32 bytes
  out of an 8-byte buffer, silently. Each cell now records a type key and
  every access checks it (S0 below). The fix is in the runtime and the
  codegens, not the language: apps rely on `Signal { id: 0 }` as a
  placeholder (53 uses), and Zeus builds signals outside the module that
  declares them.

Fixed (2026-11-12): **`Box::new` of a value with owned fields dangled**
once the box outlived its fn: `Box::new(Node { name: "n{{n}}" })`
returned from a fn read a freed string. Codegen copied the value into the
box without taking references (`Op.Alloc`), and a box's drop was shallow, so
the two hid each other. Both halves are fixed, and the
`ownership_asan` stanza (the compiler under ASan) checks them.

## Gaps, by how much they matter

1. **The checkers are not proven sound.** The port found five holes, each
   fixed in both compilers while both existed:
   - a borrow of a global did not survive a call that grows it;
   - `[]T` copy-on-write was missed when the buffer had spare room;
   - a move out of a global was accepted;
   - `&` of a temporary reached IR lowering;
   - a dropped temporary leaked when pushed.

   There are likely more. `nob fuzz` writes random programs about borrows and
   about ownership (below), and runs them under ASan and UBSan.
2. **Trusted C.** The C core codegen writes into every program
   (`compiler/rtcore.loam`, 387 lines, plus about 960 lines of templates it
   emits only when called) and the host C (about 6,250 lines under
   `packages/zeus/hosts`) carry every safety guarantee. The generated C
   trusts them. `nob fuzz` runs the core under ASan and UBSan; nothing fuzzes
   the host C. `nob trusted` counts both.
3. **FFI is trusted code.** A `#[c]` binding or a `#![c_source]` file can
   break every guarantee. Since 2026-11-11 only its own module can call a
   binding, so the trust ends at that module's wrappers. `loamc --ffi` lists
   those modules, and `loam.lock` records the packages (S3).
4. **`sys.exec` runs through the shell.** A caller that interpolates input
   into the command has a shell injection. The compiler, std and the packages
   never call it (S4); `nob.loam`, the zeli CLI and some examples do, as
   scripts, and quote what they interpolate.
5. **Every trap is a denial of service.** A `panic` aborts its process, so
   one bad request kills one worker; the T4 supervisor restarts it (S9). A
   stack overflow is a panic message and an abort (S6), still the end of the
   faulting process.
6. **Unbounded memory growth.** Fixed with S8. A capturing closure owns its
   environment and frees it when the closure is dropped. A closure with no
   captures allocates nothing.
7. **Hash flooding.** Fixed with S7. `std:map` hashes under a per-process
   key, so no input predicts collisions. Only a small map seeded before
   the fix would still collide, and none ships in the tree.
8. **Hardening of the binary.** Fixed with S5 for release builds. Dev and
   headless builds leave the generated C as it was.
9. **Supply chain of the seed.** The seed (`bootstrap/loamc.c`) is the
   compiler's generated C. Nobody reviews 4.4 MB of C by eye, so its trust
   must come from the fixed point: anyone can regenerate it from the Loam
   sources with the previous seed and compare bytes.

## Plan, in order

- [x] **S0. Typed handle cells.** Done. Each channel, future and signal
      cell records a type key when it is made or first bound. Every send,
      try_send, recv, pop, load, store, bind and change test passes the key
      it expects, and a mismatch panics: "channel (future, signal) handle
      used at the wrong type". One compare per access; no app changes.
      - The key is FNV-1a (32-bit, never 0) over the type's spelling: its C
        type, with what C erases spelled in (the element of `[]T`, `[N]T`
        and `Box<T>`, a fn's signature, a handle's `T`). Without that,
        `[]int` and `[]string` share `loam_vec`, and that forgery breaks
        memory too. A type is resolved once in its generic instance and
        then walked as it is: zeus records a `get<[]T>` instance (`T` bound
        to `[]T`, emitted but never called), and resolving at each level
        unrolled it forever.
      - Both codegens (the C one, since deleted, and `codegen.loam`) emit the
        key beside the `sizeof` they already pass (`handle_key`), so the
        stage-1 = seed gates still hold. The runtime's own int-signal paths
        use `LOAM_HANDLE_KEY_INT`. A signal cell no bind has reached (the
        `Signal { id: 0 }` placeholder) still loads as zeros at any type.
        Wasm channels are inert and hold nothing to check; they gained the
        `_owned` send stubs, which were missing.
      - Tests: `compile_pass/handle_forge_{chan,future,signal}.loam`. A
        `<name>.trap` beside a fixture makes `nob` expect a panic whose
        stderr holds the file's text (the `trap` job, the `oob` job
        generalized).
      - Cost, measured (median of 5–6 runs): a Zeus frame is unchanged
        (`zeus_anim_bench`: 110 µs per frame before and after). Loops that
        do nothing but handle ops pay the compare, about 0.75 ns an access:
        2M channel send/recv pairs 116 → 120 ms, 2M future store/load pairs
        74 → 77 ms, 500k string-signal set/get pairs 129 → 132 ms. A build
        with the compares disabled ran at the old speed, so this is the
        compare, not the extra argument. The check sits inside
        `loam_ch_get`: a separate wrapper was not inlined at `-O1` and cost
        a second call per op. Codegen on dracula (240 keyed calls): Loam
        0.13 s, C 0.23 s, same C.
- [x] **S1. Soundness fuzzing in CI.** `nob fuzz [N]`: programs about borrows
      (any the checker accepts must run clean), and programs about moves,
      globals, closures, threads, list growth, fixed arrays and `Box`
      (`tests/fuzz/own.loam`). Those are written beside a model of every value,
      so a wrong value fails as a report or a leak does, and each planted
      violation must be refused where it is planted. A fixed seed range is a
      `nob test` stanza (5 s); the PR workflow runs other seeds. Checked by
      planting 13 bugs in the compiler: all 13 are caught. It found none in 6,000
      cases and 4,000 planted violations; reading std for it found
      `Result<string>.unwrap()` and three more that no longer compiled. The
      rules are numbered below, each with its fixtures.
- [x] **S2. Fuzz what takes outside bytes.** The parsers (`std:conv`,
      `std:json`, `std:str`, `std:unicode`, `std:date`, `std:font`, the image
      decoders, HTTP/1, HTTP/2, WebSocket, `#[proto]`) and stdin are Loam, so a
      hole there is a trap, a hang or a wrong answer, not corruption.
      `tests/fuzz/bytes.loam` holds each to properties; `nob fuzz` runs it on
      random inputs under ASan and UBSan (200 each in `nob test`), and
      `nob fuzz-bytes` drives it with libFuzzer. An input that broke one is in
      `tests/fuzz/corpus/<target>/` and replayed each time.
- [x] **S3. Mark the FFI boundary.** `loamc --ffi` lists every C source and
      link flag, `#[c]` binding (and whether callers must be dicey), C hook (a
      bodyless fn), `dicey` fn and `dicey` block, with the file and line; given
      a directory, it lists them for every file there without building.
      `zeli pkg sync` records `ffi` or `no-ffi` per package in `loam.lock`, and
      the compiler refuses a vendored module that uses C where the lock does
      not say `ffi` (a package vendored inside another answers to both locks).
      One rule decides: `ast.is_ffi`. A lock older than the field is refused
      only for a package that uses C. Cases in `tests/loader`.
- [x] **S4. Shell-free by default.** `sys.run_output(&argv) ->
      Result<string>` runs a program and returns its whole stdout; an error
      when it did not start or did not exit 0 (a `#[must_check]` result, where
      `exec_status` was easy to forget). It is a pipe and a `posix_spawn` file
      action on posix, `_pipe` and `_dup2` on Windows, all bound from Loam. The
      compiler's four calls are ported, and `cc --version` no longer passes
      `CC` through a shell. `exec` is documented as "runs a shell", and
      `nob trusted` (part of `nob test`) fails when the compiler, std or a
      package calls it.
- [x] **S5. Hardened native builds.** A release build compiles its C with
      `-fstack-protector-strong -D_FORTIFY_SOURCE=2` (and `-fPIE` off Apple)
      and links with `-pie -Wl,-z,relro,-z,now`; Apple's linker does that part
      on its own. The C it links (hosts, `#![c_source]`) is built so in every
      mode, and a cached object is named by its flags, so none from before is
      linked. Windows gets `--dynamicbase --nxcompat --high-entropy-va` and no
      stack protector: some MinGW GCCs take it from a DLL the program would
      then need. Cost against Apple's own default (median of 15): the compiler
      building itself 0.1432 → 0.1444 s user (0.1427 with nothing), its
      `__text` 1,141,728 → 1,153,744 bytes (+1%); `vec_bench` and five string
      paths within 0.3%. `nob integration hardened` checks the binary. The
      Linux flags were checked by cross-compiling (x86_64, aarch64) and reading
      the ELF, not by running there.
- [x] **S6. Stack overflow with a message.** `main` and each worker have an
      alternate signal stack, in their own first frame (no allocation). A
      `SIGSEGV` or `SIGBUS` within 1 MB of the stack pointer prints `panic:
      stack overflow` and aborts; any other fault goes to whoever handled it
      before. Windows: a vectored handler for `EXCEPTION_STACK_OVERFLOW` and
      `SetThreadStackGuarantee`. It is not caught by `panic.guard`. stdout
      still buffered is lost, as `fflush` may not run there. Not on iOS,
      Android (its runtime owns `SIGSEGV`) or wasm.
      - Found on the way: on Linux a frame larger than the guard page could
        step over it into other memory, a hole reachable from safe Loam (a
        large `[N]T` local). Every Linux and Android build now compiles with
        `-fstack-clash-protection`; Apple and Windows always probed.
      - Recursion over outside bytes in std, http and the rasterizer is
        `std:json` and `svg` only, limited to 64 and 24 deep before this;
        `sys.remove_path` recurses as deep as a path is long.
      - Cost: 264 bytes of code and three system calls at start, within the
        noise of starting a process. Fixtures `stack_overflow` and
        `stack_overflow_thread` (macOS, also under ASan); the Linux and Windows
        C builds by cross-compiling, not run there.
- [x] **S7. Keyed map hash.** `std:map`'s hashes are keyed by two words the OS
      picks per process (`getentropy`, the platform's equivalent, or the
      page's host on wasm), drawn before `main`, so an attacker cannot
      predict collisions. Strings hash with HalfSipHash-1-3 (checked against
      the reference under a fixed key), ints with a keyed multiply-shift;
      iteration stays insertion order, so nothing printed depends on the key.
      The C is defined only in a program that has a map. Cost: the compiler's
      own C is the same size to a byte over the corpus, and self-compile is
      0.124s check + codegen as before (cc dominates both ways).
      Fixture `compile_pass/map_keyed.loam` (reference vectors, 2000-key
      round trip on main and in a worker, key differs across runs).
- [x] **S8. Fix the closure env leak.** A closure with no captures is a bare
      fn pointer. A capturing closure owns its environment and frees it when
      the closure is dropped. No refcount. Zeus intern takes that ownership
      and drops the handler when the id is freed, the row is reused, or the
      table is reset. A per-request closure dies with the request.
- [x] **S9. Trap containment for servers.** The T4 process-per-worker model
      is the answer, with no unwinding: `http.listen_workers(app, port, n)`
      serves one shared port from `n` single-threaded processes; a trap
      aborts one worker and the supervisor restarts it, so one bad request
      no longer kills the server. Proven by `nob integration http_workers`
      (ping, trap a worker, ping again) and the `thread_tsan` stanza.
      Gap 5 ("every trap is a denial of service") now reads: one request can
      still take down one worker, which the supervisor restarts.
- [x] **S10. Reproducible seed.** A `nob` check that regenerates the
      committed seed C from the Loam sources with the previous seed and
      fails on any byte difference (this is the fixed point, run against the
      committed file). Combined with S1/S2, it makes the seed trustworthy
      without a line-by-line review. *Done 2026-11-12:* `selfhost_seed`
      builds the committed seed with `cc`, has it build the compiler
      (stage 1), and fails unless the C stage 1 emits for itself is the
      committed file byte for byte; it prints the first differing lines.
      It used to report "seed lags the sources" and pass, which let the
      seed go unregenerated from P1 until 0c. CI runs it on x86_64 and
      aarch64 for every pull request into `master`. Fixed with it: `nob`'s
      failure lines printed a log only when given a file path, so every
      stanza that passed captured output printed no detail.

### Ownership and borrow rules

Each rule and the `compile_fail` fixtures that hold it. A rule with none is a gap.

1. A value that owns memory has one owner; a moved one is not read.
   `use_after_move`, `string_use_after_move`, `fn_use_after_move`, `array_owning_moves`, `array_lit_moves`
2. A move on any path that reaches a use ends the value there.
   `if_else_move_continues`, `if_then_move_continues`, `switch_move_then_use`, `switch_fallthrough_move`, `if_expr_arm_move`
3. A loop body does not move what an earlier round moved.
   `string_from_bytes_consumes_in_loop`, `liveness_loop_read_first`
4. Nothing moves out of an element, through a reference, or through `*` of one.
   `move_out_index`, `string_move_out_of_element`, `move_field_out_of_index`, `move_out_through_ref`, `move_out_deref`, `move_out_field_of_ref`
5. Nothing moves out of a global that may change.
   `move_out_of_global`, `string_move_out_of_global`
6. A value whose part moved out is not used whole, nor that part again.
   `partial_move_then_whole`, `partial_move_then_borrow`, `field_move`, `move_box_content_twice`
7. A borrowed value is not moved, stored to, or grown while the borrow lives.
   `move_field_while_borrowed`, `assign_while_borrowed`, `incdec_while_borrowed`, `ret_ref_then_push`, `ret_ref_then_reassign`
8. One `&mut`, or any number of `&`.
   `double_borrow`, `mut_ref_passed_twice`, `mut_arg_with_shared_borrow`
9. A reference does not outlive what it points into.
   `return_local_ref`, `return_value_param_ref`, `return_box_deref_ref`, `return_index_ref`, `borrow_escapes_scope`, `borrow_escapes_loop`, `borrow_dangles_next_iter`
10. A returned reference keeps its arguments borrowed.
    `ret_ref_through_param`, `borrow_escapes_via_call`, `copied_ref_keeps_loan`, `aim_keeps_loan`
11. A reference is not stored: not in a field, a list, an array, a `Box`, a type argument.
    `struct_ref_field`, `vec_of_refs`, `box_of_ref`, `struct_ref_generic_arg`, `generic_boxes_ref_transitive`
12. A borrow of a global does not live across a call that may change it.
    `global_borrow_across_call`, `global_borrow_cross_module`, `global_borrow_passed_to_writer`
13. A reference into the signal store does not live across a call that may grow it.
    `signal_ref_across_set`, `signal_ref_across_signal`, `signal_ref_arg_grows`
14. A closure takes what it captures, captures no reference, and moves no capture out.
    `closure_move_use_after`, `closure_capture_ref`, `closure_moves_capture`, `closure_grows_capture`, `closure_refills_capture`, `stale_capture`
15. What crosses to a thread is Send, and a worker touches no module state.
    `thread_spawn_cap_vec`, `thread_chan_vec`, `thread_chan_fn`, `thread_spawn_signal`,
    `thread_spawn_global`, `thread_worker_seam`
16. A generic is checked again at each type that is not Copy.
    `generic_copy_twice`, `generic_copy_through_ref`, `generic_copies_box`, `generic_returns_ref_list`
17. `take` needs a writable place whose type has an empty value.
    `take_box`, `take_struct_with_box`, `take_temporary`, `take_through_shared_ref`
18. A bare fixed array is not an element, a `Box` content, a type argument or a return value.
    `array_of_arrays`, `list_of_arrays`, `generic_array_argument`, `fn_returns_array`
