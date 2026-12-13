# Zeus code reduction plan

Goal: make `packages/zeus` and `packages/zeus-components` as small as possible
with no change an app can see. Every app, example and fixture builds and draws
the same before and after each phase.

## Rules for every phase

- **No app-visible change.** Every name in `api-freeze.md` stays (the
  `api_freeze` lint enforces it). Draw goldens match byte for byte.
- **Smaller or equal.** A phase that does not cut lines does not land.
- **No new cleverness.** A shared helper must be easier to read than the copies
  it replaces (Zeus-Goals: "minimal, not cryptic").
- **Verify per phase:** `./nob.sh test zeus` (the zeus fixtures, isolated),
  plus the stanzas the phase touches: `api_freeze`, `core_extra_free`,
  `core_size`, `design_lint`, `arena_lint`, `host_contract`, `one_surface`,
  `wasm_smoke`, `loader_cases` (`./nob.sh integration <stanza>`). The full
  suite runs once at the end.

## Baseline (2026-12-13)

| Measure | Lines |
|---|---|
| All tracked files in both packages (no `node_modules`) | 82,371 |
| Loam code | 50,933 |
| Loam comments | 9,490 |
| Loam blank | 4,266 |

Counted by `out/zeuscut/count.sh`. Scans used to find the work below:
`out/zeuscut/dead_fns.py` (functions referenced nowhere, comments stripped,
iterated to a fixed point, frozen API and `#[test]` excluded, host calls
through `loam_<module>_<fn>` counted) and `out/zeuscut/dupes.py` (repeated
5-line blocks).

## Phases

### Phase 1: dead weight
- [x] Delete the tracked Gradle build report
      (`hosts/android/build/reports/problems/problems-report.html`, 666 lines)
      and ignore `hosts/android/build/`.
- [x] Delete the 33 private functions nothing calls (~360 code lines plus their
      comments): `memory` cells, atlas/raster/pass counters, router helpers,
      arena/nodes leftovers and others. Rerun the scan until it is empty.
- [x] Delete dead globals the same way (`pulse_t`, the nested `step_month` / `step_day`). Kept on purpose: `param_int`, `params_live`, `opt_in` (public-looking API), the unused spacing tokens, `hooks_installed` (init-order side effect), `CHROME_SYSTEM`, `KIND_LIST`, `KIND_OWNED` (members of a value set).

### Phase 2: `zeli` uses `std:str`
`cli/zeli.loam` (6,203 lines) carries its own `starts_with`, `ends_with`,
`trim`, `slice`, `replace_all`, `contains_str`, `split_*`, `join_lines`,
`shell_quote`, `index_of`, `lower_byte`… that `std:str` already provides.
- [x] Replaced with `std:str`: `shell_quote`, `starts_with`, `ends_with`,
      `slice`, `trim`, `replace_all`, `contains_str`, `idx_of`, `drop_suffix`,
      `strip_slash`, `strip_lead_slash`, `match_at`, `is_digit`, and chunks'
      `has_at`; the `has` forwarder in `serve_tests` is gone. The one
      behaviour difference: `trim` now also strips vertical tab and form feed.
- [x] Kept, because the semantics differ: `split_lines` (no trailing empty
      piece), `split_on` (splits on a byte), `join_lines` (closes with a
      newline), `cat`, `lower_byte`, `is_alpha`, `int_of`, `int_str`,
      `split_ws`, and the list `index_of`.
- [x] Also fixed a stale check found on the way: the `build_exits` stanza
      expected the target list without `windows` and failed before this change.
- Verified: `serve_tests` (54 pass), the three serve probes compile, and the
  `routes_app`, `pkg_sync`, `fmt_tree`, `new`, `build_*`, `serve_build`,
  `watch` and `serve_boot` stanzas pass.

### Phase 3: component duplication (`zeus-components`, 12.8k lines)
- [x] `lowercase` / `uppercase` now call `str.to_lower` / `str.to_upper`.
      `zui.upper_byte` stays: it is in `api-freeze.md`.
- [x] `carousel_step`: the four copies of the wrap-around step in `Carousel`.
- [x] `icon_square_style`: five copies of the centred, clickable icon square.
- Checked and left: the `ink()` / `mute()` ternaries are one line in the
  source and only look repeated because `loam-fmt` breaks long lines; the
  props structs repeat `invalid` / `disabled` / `label` / `style`, but a struct
  has no way to share fields; the Row-direction control squares differ in
  their extra fields, so a helper would save no lines.
- Finding: the component duplication is mostly nesting shape, not copied
  logic, so this phase cut little. The remaining levers are comments
  (Phase 6) and the unused frozen API (see below).

### Phase 4: engine duplication (`zeuscore`, `zeusraster`)
- [x] `layout.loam`: eleven copies of the explicit-size block became
      `set_inner_size`; the six kinds that measure `0 x 0` share one branch.
- [x] `svg.loam`: the `svg_num` chains in the path parser became
      `svg_read_args` over a fixed `svg_arg` array (the arc loop and the
      `viewBox` reader keep their own partial-read behaviour).
- [x] `raster.loam`: five 9-line tile loops became
      `for tile in 0..raster_tile_count()` with `raster_tile_select`.
- Checked and left: `replay.loam` (the repeated argument lists are the
  formatter's vertical layout over distinct calls); `imagesize.loam`'s
  128-line zero literal (`[N]T {}` is rejected by the compiler, so it needs a
  language zero-init form, which is outside this task).
- Found, not done: `zeusraster/svg.loam` and `zeuscore/svgpath.loam` each
  parse SVG paths and shapes. Sharing one would remove several hundred lines,
  but the software rasterizer skips arcs on purpose ("host parity"), so it
  changes pixels and needs your decision.
- Found, left as is: `tests/golden/run.sh` and `capture.sh` no longer compile
  (`zeus.Image`, `zeus.Icon` do not exist); they are not run by `nob`.
  `core_size` printed a hard-coded 7,838; it now only states the limit.

### Phase 5: element layer and platform seam
- [x] Scanned every function whose whole body is one call of another
      (`out/zeuscut/forwarders.py`): 182 are frozen API (the `zeus.*` /
      `zeusraster.*` facade over the engine modules) and stay; 105 are not.
- [x] `platform.loam`: 23 `plat_X` functions that only called `X_os` are gone;
      the per-target `X_os` functions are now `plat_X` themselves, with the
      doc comment moved onto them. Hosts never named the `_os` functions.
- Left: the `engine_*` forwarders the hosts call by name
  (`loam_zeus_engine_*`), the `js_*` / `native_*` bindings under the per-OS
  functions, and `zeusbase.loam`'s single-use wrappers (`slot_close`,
  `invoke_fn`), each too small to be worth a rename.
- Verified: `nob test zeus` (467 pass) and the `api_freeze`,
  `core_extra_free`, `host_contract`, `one_surface`, `wasm_smoke`,
  `wasm_trap`, `zcore_web`, `loader_cases`, `android_project`, `serve_build`
  and `routes_app` (web + macOS build) stanzas.

### Phase 6: comments
- [x] Removed or rewrote comments that were wrong or narrated history, found by
      scanning for names in backticks that no longer exist
      (`out/zeuscut/comments.py`) and for "used to" / "no longer" wording:
      every "TypeScript CLI" parity note in `zeli.loam` (that CLI is gone), a
      comment claiming `std:str` does not exist, an orphaned alpha-layer
      comment in `frame.loam`, and references to functions deleted in Phases 1
      and 5.
- Left: the 16 repeated "Keyboard actions on this element" and "Style, merged
  over the recipe's own" field docs. Each props struct is read on its own, so
  each keeps its own line. Bulk-stripping the other 9.4k comment lines would
  remove the "why" the goals ask for, so I did not.

### Phase 7: docs
- [x] Deleted `docs/design-audit.md` (1,504 lines): the baseline and handoff
      of a finished upgrade branch, referenced by nothing; most of what it
      describes (no focus trap, borders faked, no animation pool) no longer
      holds. The five code comments that cited it now stand on their own.
      It stays in git history.
- [x] `refactor-plan.md` opened with "proposal, nothing done"; its status line
      now says what is done.
- Left: `component-model.md` (its sections 1 and 8 are history, but the rest
  of the document cites their numbering, and `nob.loam` cites section 6.1),
  `refactor-plan.md` (cited by `AGENTS/Zeus-Goals.md`), and `api-freeze.md`
  (a lint input).

## Still open (needs a decision)
- **66 frozen names nothing calls** (`radius4`, `animate_y`, `mem_dump`,
  `raw_row`, `trap_focus`, ...). Removing them means editing `api-freeze.md`.
- **Two SVG path parsers** (`zeusraster/svg.loam`, `zeuscore/svgpath.loam`).
  Sharing one removes several hundred lines but changes raster pixels, because
  the rasterizer skips arcs today.
- **`[N]T {}` zero-init** would remove the 128-line zero table in
  `imagesize.loam`; it is a language change.

## Progress

| Phase | Lines after | Cut | Verified by |
|---|---|---|---|
| Baseline | 82,371 | – | – |
| 1: dead weight | 81,404 | 967 | `nob test zeus` 467 pass, 7 lint stanzas |
| 2: zeli on `std:str` | 81,188 | 216 | `serve_tests`, 10 zeli stanzas |
| 3: components | 81,138 | 50 | `nob test zeus` 467 pass, `api_freeze`, `arena_lint`, `design_lint` |
| 4: engine | 80,939 | 199 | `nob test zeus` 467 pass, raster / svg / image / box_ fixtures, 6 stanzas |
| 5: platform seam | 80,867 | 72 | `nob test zeus` 467 pass, 11 host stanzas |
| 6: comments | 80,837 | 30 | `nob test zeus` 467 pass, `serve_tests` 54 pass, 4 stanzas |
| 7: docs | 79,334 | 1,503 | `nob test zeus` 467 pass, 9 stanzas |
