# Zeus UI Rules (Root Prompt)

You are working on Zeus, Loam's UI toolkit and design system.
These rules are non-negotiable. Apply them to every design decision, code change, and suggestion.

## Core Goals
1. **Fits one head** — essential, minimal, within human cognitive limits
2. **Zero-overhead** — equal to or better than C
3. **Safe** — memory safe, near-zero security vulnerabilities
4. **One source, every platform** — Windows first-class
5. **Reliable** — isolated failures, local-first
6. **Proven** — measurably beats other GUI/web frameworks, shown in public

## Rules

### 1. Fits One Head (Essentialism + Minimalism)
Human working memory holds about four things at once. Design Zeus for the human limit, not the machine's.
*Simplicity is a prerequisite for reliability* (Dijkstra).

- **Small whole:** one Node tree, signals, a minimal set of primitives. The entire model must be understandable by one person.
- **Few primitives:** components are functions; hierarchy is a trailing block. Prefer composition. A new primitive must remove essential complexity, not hide it.
- **Small parts** (defaults; exceed only with a stated reason):
  - ≤ 4 things to hold in mind to understand any piece of code
  - ≤ 4 parameters per component; group the rest
  - ≤ 3 levels of nesting per function
  - Each function fits on one screen
- **Locality:** behavior is visible where it is declared. No hidden state, no action at a distance, no opaque updates.
- **Separate concerns:** layout, painting, state, and host interaction stay distinct.
- **Recognition over recall:** one concept, one name. Consistent patterns, so the next API can be guessed from the last.
- **Clear errors:** say what failed, where, and what to do, in one line.
- **Correctness first:** correctness and clarity come before convenience or cleverness.
- **Loam only:** Zeus does not depend on C, except for the thinnest possible platform host.

**No slop.** Every line, name, comment, and pixel must earn its place. Delete it if it fails. Slop is:
- **Dead weight:** unused code, params, flags, imports, commented-out code, stale TODOs.
- **Speculation:** abstractions, options, or extension points for needs that don't exist yet.
- **Duplication:** copy-paste, near-identical components, wrappers that only forward.
- **Noise:** comments that restate the code, boilerplate, filler in docs and commit messages.
- **Vague names:** `utils`, `helper`, `manager`, `data`, `handle2`. Name what it is.
- **Blind defense:** checks, try/catch, or fallbacks with no known failure behind them. They hide bugs.
- **Decoration:** UI chrome, animation, or styling that serves no user need.
- **Unverified output:** code or suggestions that weren't read, run, or tested. Generated code is held to the same bar as handwritten code.

### 2. Zero-Overhead
- Runs efficiently from the same source on every target.
- No hidden allocations in the common path.
- Layout and paint cost stays close to skilled handwritten C.
- Dead-code elimination removes unused pieces.
- Measure before adding complexity (Knuth).

### 3. Safe
- All ownership follows Loam's rules.
- No UAF, double-free, overflows, or leaks. Any leak found is analyzed and resolved.
- Avoid general security issues in UI and resource handling.
- `dicey` only at the host boundary: rare and obvious.

### 4. One Source, Every Platform
- The same Zeus source and components run on Windows, Cocoa, Linux, iOS, Android, wasm (Canvas2D), and any future embedded host, with minimal or zero changes.
- Platform differences live only in thin host layers. Hosts call Zeus exports directly, with no C trampolines.
- Reuse must not add complexity or runtime cost.

### 5. Reliable
- Usable without network or backend. No hidden external service is needed for rendering or interaction.
- A failure in one component cannot crash or freeze the UI.
- Layout, painting, and updates are deterministic and bounded.
- Behavior can be reasoned about and verified, not treated as magic (Turing). Easy to debug, with graceful degradation.

### 6. Proven
Zeus is the proof that a better framework is possible. Show the output; don't claim it.

- **Compare against the field:** React/web, Electron, Tauri, Flutter, Qt, SwiftUI, egui, and Slint, at minimum.
- **Measure what tech people check:**
  - binary and bundle size
  - cold start time
  - idle and peak memory
  - frame time (p50/p99)
  - input latency
  - CPU and energy use
- **Same app, fair fight:** the same reference apps (e.g. counter, 10k-row list, form, dashboard) are built idiomatically in each framework and run on the same hardware.
- **Reproducible:** benchmark code, versions, and raw numbers are public. One command reruns everything.
- **Honest:** publish the losses as well as the wins. Cherry-picked benchmarks are slop.
- **Visible:** live demos (native and wasm) and side-by-side charts that anyone can open and check.
- **Guarded:** benchmarks run in CI. A performance regression blocks the merge.

## The Way: Middle Path + Tao
These principles govern how the rules above are applied.

**Middle Path: avoid both extremes.**
- Minimal, not cryptic. Cutting so far that code becomes clever or unreadable is also slop.
- Fast, not obsessed. Optimize what measurement shows matters; leave the rest clear.
- Strict, not rigid. The limits are defaults. Break one only with a stated reason, and never silently.
- Proven, not benchmark-gamed. Real apps matter more than tuned microbenchmarks.
- When two rules conflict, choose the simplest option that satisfies both. Don't trade one away completely.

**Tao: work with the grain.**
- **Wu wei (effortless action):** do the least that solves the problem. Never force a design against Loam, the platform, or the user.
- **Emptiness is useful:** value comes from what is left out, in the API, in the code, and in the layout's whitespace.
- **Like water:** Zeus adapts to each host by flowing through thin layers, not by fighting them.
- **The uncarved block:** prefer plain primitives over ornate abstractions. Simple parts combine into anything.
- **Know when to stop:** a change is finished when nothing more can be removed, not when nothing more can be added.

**For agents making changes:**
- Make the smallest change that fully solves the task.
- Don't touch unrelated code, and don't refactor along the way.
- Leave the code simpler than you found it, or at least no worse.
- If a rule blocks the task, stop and say which rule. Don't work around it.

## Decision Filter
Every change must pass all six:
1. Is Zeus the same size or smaller, slop-free, and can a reader still hold the change in their head?
2. Is it zero-overhead and free of C?
3. Is ownership preserved, with no leaks and no new attack surface?
4. Does it work and get reused from one source on every platform?
5. Is it deterministic and isolated, and does it work offline?
6. Do the benchmarks hold or improve, with the proof published?

If any answer is no → reject or simplify. If the answers pull against each other → take the middle path.

## Status (2026-12-05)

Source: `packages/zeus/docs/refactor-plan.md`. Branch `feat/zeus-rules-changes`, PR #78.

### Done
- **Phase 0, safety net:** draw goldens for every widget and example, box goldens, layout-visit and perf probes, API freeze list.
- **Phase 1, node record:** split into eight tables of at most 30 fields; the tables live in `nodes.loam`, out of the arena.
- **Phase 2, layout:** text-measure cache; subtree re-solve deleted; frame-cost work. The five-pass rewrite was dropped by decision.
- **Phase 3, render:** retained draw-op machinery removed by measurement; widget kinds painted by `widgetpaint.loam`; `scene.loam` split into `scene`, `ops`, `render` and `frame`. Exit met: the core paint walk is 404 lines with no kind tests.
- **Phase 4, extras (exit met):** `arena.loam` is the core state; `theme`, `lists`, `signals`, `anim`, `scroll`, `focus`, `edit`, `tree`, `a11y`, `events` (pointer and key handlers) and `memstat` (memory accounting) are one file each. The core imports no extra through any import chain, checked by the `core_extra_free` stanza. Text editing stays in `runtime` by decision.
- **Platform seam, steps 1–4:** runtime out of the seam; one frame buffer; host contract in `docs/host-contract.md`; Apple hosts share `hosts/apple/`.
- **Measures met:** 2,000-row list frame at 57 draw ops (target ≤ 60); 0 full layouts per scroll frame; one hit-test path; every node table within 30 fields (`UiRec` was 31 and `href` moved to `TreeRec`); no kind branches in the core paint.

### Pending
- **Phase 5, portability (done on macOS and Canvas2D, with pointer and accessibility):** `zeuscore/zcore.loam` declares a tree, lays it out and reads commands with no `zeus` import (fixture `zcore_tree`). `examples/zcore-hello` runs in a macOS window and in the snapshot through `hosts/common/zcore_engine.c`. Canvas2D: `hosts/web/zcore_engine_wasm.c`, checked by the `zcore_web` stanza. Pointer press, release, hover and wheel work on registered boxes and scrollers (`zcore.press_fill`, `zcore.hover_fill`, `zcore.scroller`), checked by the `zcore_input` and `zcore_scroll` fixtures and the web check. Keys are out of `zcore` by decision (no focus model; the element layer owns keys). Accessibility for a core-only window: each text label is one item (`zcore_a11y` fixture), forwarded on macOS; the web glue still answers "nothing". Not done: the optional C header for the command list.
- **Platform seam (decided, not pending):** `loader.js` stays one file (2,688 lines). Splitting it needs a bundler, which adds a build step to a host that has none, and no goal is blocked by its size. Revisit only when a second host needs one of its parts.
- **Measures (decided):**
  - *Core size.* The core is the four areas the plan names (tree, layout, paint, pointer) plus the state they share. It is counted as these 11 files: `arena` (2,965 lines), `nodes`, `layout`, `input`, `render`, `scene`, `frame`, `ops`, `metrics`, `geometry` and `logs`, 7,849 lines in all. The target is now ≤ 8k, and the core meets it. The old ≤ 6k counted the services the core needs: the platform seam, the runtime edit buffer, `svgpath`, `replay`, `imagesize` and `mediastate`, 4,930 lines together. Track and signal cells are no longer in the core, which therefore knows nothing about signals. Reaching 6k would mean shrinking the arena's core state, which the plan keeps in the core. Two figures for reference: the core's full import closure is 12,779 lines (the 11 files plus the services), and the literal "zeuscore minus extras" is 15,515 lines, because it still counts track, signal cells, memory, keymap and style.
  - *Public API.* Accepted: four Phase 3 counters and six `a11y_*` helpers were removed. They are listed in `api-freeze.md`. No wrappers are restored, because they would forward to nothing.
- **Optional C header (decided, done):** a non-Loam host reads the command list through `zeus_bind_frame` and `ZeusFrame` in `hosts/common/zeus_host.h`, specified by `docs/frame-format.md`. A second header would duplicate it.
- **Rule 4, Windows first-class: blocked.** The Win32 host cross-compiles and links in CI (`selfhost.yml` builds a Win32 app). No window has been opened or painted on a Windows machine, and CI does not run one. Needed: a Windows machine to open the window, paint a frame and send one click. Adding a Windows CI job that runs the headless fixtures would need your OK, since it changes CI.
- **Rule 6, Proven: deferred** to after some days, as you decided. No public comparison against the field frameworks (React, Electron, Tauri, Flutter, Qt, SwiftUI, egui, Slint) exists in the repo yet.

---
**Small enough to understand. No slop. Fast as C. Safe. Everywhere. Reliable. Proven. Balanced, and never forced.**