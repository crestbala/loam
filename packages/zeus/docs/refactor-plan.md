# Zeus refactor plan: a small, simple core, with Zeus's extras on top

Status: phases 0 to 4 are done and phase 5 is done on macOS and Canvas2D; the record is in
`AGENTS/Zeus-Goals.md`. The text below is the plan as written on 2026-10-31.

## Goal

Make the Zeus engine small and simple to read, reason about and port: a
compact layout core that declares a tree, lays it out in a few passes and
returns a flat list of render commands. On top of that core sits everything
else Zeus offers: signals, animation, scroll physics, text input, focus,
accessibility, theming, routing. Two hard constraints:

1. **No app-visible change.** `Box`, `Text`, `Style(...)`, `zui.*`, `zeus.*`
   and every `zeus-components` widget keep their syntax and behaviour. An app
   that builds today builds and looks the same after every phase.
2. **No regression.** Each phase lands only when the full suite passes, the
   draw-list goldens match, and the performance probes are no worse.

## Where Zeus is today

| Area | Size | What makes it hard |
|---|---|---|
| `zeuscore/arena.loam` | 7.3k lines, 381 fns | One `UiNode` record with **176 fields** mixing layout, style, paint, scroll, animation, a11y, input and list state |
| `zeuscore/layout.loam` | 1.9k lines | Flex / grid / abs plus a ~450-line subtree re-solve (`relayout`, `find_boundary`, `imposed_w/h`) that exists only to avoid re-running layout |
| `zeuscore/scene.loam` | 2.4k lines | Kind-specific paint branches (button, progress, slider, toggle, check, input…), plus retained spans, patching, splicing and damage capture |
| `zeusbase.loam` / `zeus.loam` | 3.6k + 2.4k lines | The element layer, style application, engine entry points |
| `zeus-components` | 10.2k lines | Widgets; already built from `Box` / `Text` / `Style` |

The target core is a few thousand lines: declare the tree, size X, wrap
text, size Y, position (with scroll offsets and floating), emit render
commands, answer pointer queries. Its speed comes from a flat arena and
redoing cheap work each frame, not from caching.

Most of Zeus's complexity is caching that keeps it from recomputing: subtree
re-solve, retained op spans, patch and splice, damage rects. Each of those has
produced bugs (stale spans, scroll offsets lost in the patch walk, popups
drifting).

### Already done (2026-10-31)

- **Done:** scroll at position time. A scroll re-places floaters only and never
  re-solves layout.
- **Done:** culling. Off-screen nodes under a clip record no ops.
- **Done:** one pointer model in paint order (floaters first, window space,
  clips, occlusion, passthrough).
- **Done:** floating boxes (`Style.floating`, 9×9 attach points, root /
  parent / anchor), per-side and between-children borders, `text_align`, and
  pointer queries (`engine_hit`, `pointer_over`, `screen_x/y`).
- **Done:** scrollbar polish. Eased fade-in and fade-out with an 800 ms
  linger, a re-show during fade-out that continues from the live alpha, a
  track aligned with the thumb that shows only on hover or drag, a hot strip
  that widens the thumb, and a release that lingers.

See `docs/layout.md` for how those work today.

## Target architecture

```
┌─────────────────────────────────────────────────────────────┐
│ App / zeus-components  (unchanged syntax)                    │
├─────────────────────────────────────────────────────────────┤
│ Extras  (each optional, each one file)                       │
│  signals+retained · anim · scroll physics · focus · a11y ·   │
│  text edit · virtual lists · theme · devtools                │
├─────────────────────────────────────────────────────────────┤
│ Element layer  zeusbase: Style → core fields, events → ids   │
├─────────────────────────────────────────────────────────────┤
│ Core  ("zcore", no imports above it)                         │
│  tree.loam    flat element arena, parent / first-kid / next  │
│  layout.loam  size-x → wrap → size-y → position → floating   │
│  render.loam  culled render commands                         │
│  pointer.loam hit / pointer-over / scroll target             │
├─────────────────────────────────────────────────────────────┤
│ Host seam  platform.loam: measure text, insets, clock, blit  │
└─────────────────────────────────────────────────────────────┘
```

Rules for the core:

- It imports nothing above it. It knows nothing about signals, widgets,
  themes or animation.
- It takes **declarations** (an element config: layout, floating, clip,
  border, corner radius, background, text, image, custom) and returns a
  **render command list** plus pointer answers.
- Layout recomputes whole each layout frame, and is made fast by:
  - flat structure-of-arrays storage;
  - a text-measure cache keyed on (string, font, width);
  - layout not running on paint-only frames, which Zeus already does.
- Render commands are a small fixed set: rectangle, border, text, image, scissor
  start / end, custom. Kind-specific painting moves out of the core (below).

## Phases

Every phase follows the same loop:

1. Add the new path beside the old one.
2. Run both in tests and compare (the draw list and boxes must be identical).
3. Switch the default.
4. Delete the old path one release later.

### Phase 0: safety net (no engine change)

- Extend `tests/draw_golden` from 15 goldens to cover every `zeus-components`
  widget in its main states (closed and open, hovered, scrolled, disabled),
  plus every `examples/zeus/*` app's first frame.
- Add a box golden: each node's `(x, y, w, h)` after layout, dumped by a new
  `zeus.dump_boxes()`. Layout refactors compare against it.
- Add perf probes as tests with budgets. Use counts (draw ops, full layouts,
  nodes measured), not wall time, so they don't flake:
  - 2000-row scroll: ops < 200, full layouts 0 (exists: `zeus_scroll_cull`);
  - a 5000-node tree: layout visits ≤ 2 × nodes;
  - popup open while scrolling: 0 full layouts (exists).
- Freeze the public surface in `docs/api-freeze.md`: every `pub`/exported
  `zeus.*`, `zui.*` and `Style` key. A lint fails if one disappears.

**Exit:** the goldens cover all widgets and apps, the probes are green, and
the freeze list is checked in CI.

**Done (2026-10-31):**

- `tests/draw_golden/golden_w_*`: every public `zeus-components` widget, at
  rest and in the states that matter (open / closed, hovered, scrolled,
  disabled / invalid, collapsed). Sub-parts (`MenuItem`, `CalCell`, …) are
  covered through their parents and, where usable alone, in
  `golden_w_parts`.
- `tests/draw_golden/golden_ex_*`: the first frame of `counter`,
  `dashboard`, `dracula`, `gallery`, `membench`, `mune`, `myapp`, `vidget`,
  `vidy` and `ws`. Host start-up (servers, stores, pollers) is not run.
  `gallery` and `myapp` leave out their RAM chip (live process memory), and
  `gallery` its kv-backed form. `greeninfer` has no golden: its first frame
  indexes the source tree and prints wall-clock timings. `repl` has no Loam
  UI source.
- `zeus.dump_boxes()` and the box goldens `tests/draw_golden/box_*`.
- `zeus.layout_visits()` / `zeus.measure_visits()` and the probe
  `tests/compile_pass/zeus_layout_visits.loam` (5k nodes: today 1 visit per
  node, budget 2).
- `docs/api-freeze.md`, checked by the `api_freeze` stanza in `nob.loam`
  (run by `./nob.sh test`).

### Phase 1: split the node record (pure data move)

Split `UiNode`'s 176 fields into tables indexed by node id. Each table is
owned by one module:

| Table | Fields (examples) | Owner |
|---|---|---|
| `tree` | parent, kids, kind flags, show | core/tree |
| `lay` | sizing, padding, gap, align, pins, floating, out-box `x y w h` | core/layout |
| `look` | bg, fg, border, radius, elevation, opacity, text, font, align | core/render |
| `scroll` | scroll_x/y, ext, vel, smooth, bar stamps | extras/scroll |
| `anim` | tracks, tween, show/hover/press amounts, transforms | extras/anim |
| `ui` | handlers, focus, a11y, edit slot, cursor, list window | element layer |

The record is replaced with accessor functions first (`arena.nodes[id].x` →
`lay_x(id)`), mechanically and file by file, then the storage is split.

**Exit:** no behaviour change (goldens identical), and `arena.loam` shrinks to
the tables plus dirty flags.

**Done (2026-10-31): the storage split.** `UiNode` is gone. A node is an id
into eight tables, each at most 30 fields. There are two more tables than
planned, because six cannot hold 176 fields at that size: layout owns three.

| Table | Record | Fields | Holds |
|---|---|---|---|
| `tree` | `TreeRec` | 22 | parent / kids / frag, kind, show, dirty bits, exit flag, boundary, scoped scheme and density, list window |
| `lay` | `LayRec` | 30 | sizing, size flags (grow, percent), min / max, percent, aspect, padding, border width, dir, align x / y, wrap, reverse, gap, overflow |
| `pin` | `PinRec` | 28 | margins, position and pins, grid cell and columns, safe area, z, anchor, floating |
| `box` | `BoxRec` | 14 | layout output: `x y w h`, natural and content extents, text size, wrap scratch, measure stamp |
| `look` | `LookRec` | 27 | colors, radii, per-side borders, elevation, opacity, text, font, cursor, spin / pulse |
| `scrl` | `ScrlRec` | 10 | scroll offsets, wheel targets, velocity, scrollbar stamps |
| `anim` | `AnimRec` | 17 | tween, hover / press / show amounts, transforms, reveal, exit transition |
| `ui` | `UiRec` | 30 | handlers, bound signals, focus, edit slot, a11y, interaction flags, pointer passthrough |

`arena.nodes[id].f` became `arena.<table>[id].f` at all ~1,800 sites. The
rewrite was mechanical, and the compiler checks it, because each field exists
on exactly one record. `push_blank` / `blank_at` / `pop_slot` keep the tables
the same length, and `tree.length` is the node count. All draw and box goldens
are unchanged. Accessor functions were skipped: table-qualified access gives
the same compiler guarantee without a call per field.

**Done (2026-10-31): the tables leave the arena.** The arena sits under
layout, scene and input in the import graph, so the tables could only move
down, into a new leaf module. `zeuscore/nodes.loam` imports nothing. It holds
the eight records and tables, the slot helpers (`push_blank`, `blank_at`,
`pop_slot`, `reset`, `node_record_bytes`), and 30 queries that read only the
tables:

- corner radii (`set_corner`, `radius_at`, `radius_max`, …);
- tree walks (`child_index`, `subtree_ids`, `is_or_under`, `boundary_of`,
  `in_exiting`, `frag_parent`);
- box-model queries (`box_pad_x/y`, `gap_x/y`, `has_w/h`, `child_align`,
  `fills_cross`, `axis_frozen`);
- floater predicates (`is_floater`, `is_placed`, `is_window_floater`,
  `scrolls_x`);
- `invalidate_path`, `node_paint_bits` and the memory counters.

Every module now reads `nodes.box[id].x`, not `arena.box[id].x`. This module is
the seed of `zcore`'s `tree.loam`. `arena.loam` went from 7.7k to 6.9k lines.

What remains in `arena.loam` is signals, dirty channels, the frame clock,
focus, animation tracks, scroll physics, exit transitions, scheme and palette
resolution, and edit slots. Those are the Phase 4 extras: they move out as
modules there, not as part of this data split. Pure queries that are
domain logic (`paint_alpha`, `scheme_of`, `palette_of`, `is_focusable`,
`exit_snapshot`, `stamp_edits`) stay with them on purpose.

### Phase 2: layout passes

Rewrite `layout.loam` as five passes over the `lay` table:

1. **Size X:** fit children bottom-up, then grow / shrink / percent top-down,
   honouring min and max (fit, grow, fixed and percent sizing, which are
   today's default, `grow`, `width = px(..)` and `width = pct(..)`, with
   `minWidth` / `maxWidth`).
2. **Wrap text** at the final widths (the measure cache makes this cheap).
3. **Size Y**, the same as X on the other axis.
4. **Position:** alignment, gap, margins, absolute pins. Scroll offsets apply
   here, never in sizing.
5. **Floating:** attach points against final boxes (`place_float`, done
   already).

Grid and flex-wrap stay, as extra cases in passes 1 and 4.

Then measure, without guessing:

- If whole-tree layout of the largest app is under budget (target < 1 ms for
  5k nodes on desktop), **delete the subtree re-solve** (`relayout`,
  `find_boundary`, `imposed_*`, `snapshot_natural`, `box_mark_moved`, about
  450 lines).
- If not, keep a much simpler version: re-run layout from the nearest
  fixed-size ancestor.

**Exit:** the box goldens match pixel for pixel on every widget and app, and
the probes pass.

**Measured (2026-10-31).** Whole-tree layout of the 5,083-node probe tree, at
the shipped `-O1` flags:

| | before | after the text cache |
|---|---|---|
| warm (measure stamps current) | 7.8 ms | **0.75 ms** |
| cold (every measure invalidated) | 14.1 ms | 1.9 ms |

Nearly all of the old cost was the host re-measuring text, wrapped labels word
by word, on every layout. Headless test builds are `-O0` with stub metrics, so
they show about 7 ms either way; time the shipped flags.

**Done (2026-10-31):**

- **Text-measure cache** in `metrics.loam`: direct-mapped, 4096 slots, keyed on
  (string, px, max width, wrap). It is cleared by `bind` / `unbind`,
  `set_font_family` / `load_font`, and the new host trampoline
  `engine_fonts_changed`, which the web loader calls when a late font lands.
  That trampoline also re-lays out the tree, so text measured with the
  fallback face is measured again.
- **The subtree re-solve is deleted:** `find_boundary`, `imposed_w/h`,
  `wraps_under_column`, `snapshot_natural`, the climb loop and `lay_h`, about
  370 lines. A frame whose layout dirt names nodes now solves from the root
  and stays *targeted* for paint: a flat snapshot of every box, extent and
  scroll offset is taken before the solve, and only the nodes that moved are
  paint-marked. Retained-op reuse and small damage rects are unchanged. A
  targeted frame on the 5k tree costs 1.06 ms end to end.
  `zeus.relayout_climbs` stays in the frozen API and is always 0.

**Done (2026-10-31): frame-cost pass.** The goal is a library that never
lags, so the next step was chosen by measuring every interactive path, rather
than by refactor order. Probe: a 2,000-row list of rows with buttons, 10,003
nodes, shipped `-O1` flags, per frame:

| Frame | before | after |
|---|---|---|
| label write (targeted layout) | 5.0 ms | **1.6 ms** |
| pointer move over rows | 0.68 ms | **0.36 ms** |
| wheel scroll | 0.39 ms | **0.28 ms** |
| full repaint | 0.20 ms | 0.20 ms |
| idle | 0.04 ms | 0.04 ms |

Fixes, each found with a sampling profile:

- **Animation-track lookup was O(pool).** `anim_find` scanned all 512 track
  slots, and the chrome pass calls it three times for each hot target (hover,
  press, press scale) on every layout frame: about 3M steps per frame with
  2,000 buttons. A live-track count per node and per signal now answers
  "none" in O(1).
- **Layout memo.** `layout_node` skips a subtree laid out with the same box in
  the same epoch, with nothing invalidated inside (`dirty` bit 2, set by
  `invalidate_path`). The epoch moves with the measure generation, the window
  and the safe insets. A label write at the top of the 5k-node visits probe now
  visits under 2% of the tree. That budget is a test in
  `zeus_layout_visits.loam`. The memo also brings back most of what the
  subtree re-solve saved, without any of its boundary rules.
  `ZEUS_LAYOUT_VERIFY=1` re-runs every layout with the memo off and traps on any
  box that differs. The full suite passes in that mode.
- **Hover syncs only what changed.** A pointer move used to scan every node,
  then mark the whole interaction-state pass for the next frame, which scanned
  every node again. It now queues just the nodes whose hover changed, plus any
  still easing.
- **Hit-pass floater memo.** `floater_collect` walked the whole tree on every
  pointer event to find the few floaters. A subtree found to hold none is now
  stamped with `floater_gen` and skipped. Every layout run and every tree,
  layout or show mark bumps the generation, so the stamp cannot go stale. The
  paint pass keeps the full walk, because it must also see nodes that are
  still fading out.

**Done (2026-10-31): interaction-path pass.** A second probe covers what users
feel as lag beyond scroll and hover. It is a 9k-node screen: a text field, a
dialog, 20 spinners, a 1,000-row `Each` and 1,000 static rows, measured at the
shipped `-O1` flags:

| Path | before | after |
|---|---|---|
| replace all 1,000 `Each` rows | 385 ms | **11 ms** |
| first mount | 376 ms | **75 ms** |
| keystroke in a text field | 7.3 ms | **1.0 ms** |
| append one `Each` row | 3.0 ms | 1.7 ms |
| dialog open / close | 7.3 ms | 2.5 ms |
| resize | 2.3 ms | 1.3 ms |

Fixes:

- **Ownership records are per-owner lists.** The signals and handlers a build
  allocates were one flat list, scanned in full for every freed owner, so
  teardown was quadratic in rows. Each owner's records now form a linked list,
  with an id → record map and a sequence number for marks. Release, adopt,
  `own_end` and re-attribution cost O(that owner's records). The C allocator
  files through `arena.record_sig`.
- **One effect sweep per reconcile.** `free_subtree` swept the whole effect
  table per row. `defer_drops_begin` / `defer_drops_end` now batch the frees of
  a list reconcile, which builds nothing between them. The sweep's `member`
  test is an O(1) stamp. Its per-move rewrite of `parent_eid` / `produced_by`
  is a union-find resolved once, to the same values. `dispose_children` skips
  the scan when a row has no children (`kids_n`). `queue_layout` no longer
  scans its queue.
- **Typing is targeted.** A field's commit wrote a string signal that often
  has no reader. That counted as an unattributed write, so each keystroke
  was an untargeted whole-tree frame. The commit now marks the field itself and
  settles as targeted. It still sets `view_stale`, so a `view` app that read the
  signal untracked rebuilds as before.
- **Text cache 4k → 16k slots.** A 9k-node app has more distinct labels than
  4k slots, so a full re-measure thrashed the cache (792 misses a keystroke
  before typing was targeted).

`tests/compile_pass/zeus_perf_paths.loam` holds the budgets: a keystroke is
never untargeted and touches under 2% of the tree, and a 200-row replace
takes at most 2 effect sweeps with flat record counts.

**Done (2026-10-31): `show` writes are targeted.** Layout reads a `show`
predicate or a bound number straight from its signal, so a write used to mark
the whole tree. `arena.mark_sig_layout_node` now files each such signal
against the nodes that read it. A write queues those nodes and paint-marks
their parents, pruning nodes that no longer read the signal as it goes. It
falls back to the whole tree only when no reader is known, and it still sets
`view_stale`. Dialog open / close: 2.5 → **1.0 ms**, 11 layout visits.
`tests/compile_pass/zeus_show_targeted.loam` toggles a `Show`, a bound number
and a `Dialog`. After each toggle it checks that the targeted frame's draw list
is identical to a forced full repaint.

**Done: moved subtrees are translated, not re-solved.** A subtree called with
the same size and nothing invalidated inside, but at a new position (rows
below a growing sibling), is shifted by the delta (`layout.shift_subtree`).
That is exact unless the subtree holds a floater, which is placed in window
space against its target, so a subtree with one is laid out again. On the
earlier 10k-node frame probe, a label write is now 0.93 ms, hover 0.27 ms and
scroll 0.17 ms.

`ZEUS_LAYOUT_VERIFY` compares boxes before floaters are placed, so floater
placement is covered by the float / select / tooltip goldens and tests
instead.

**Done (2026-10-31): responsive check and host measurement.**

- **Responsive invariance** (`zeus_responsive.loam`): after any resize history,
  boxes equal a fresh build at the same size, and paint equals a full repaint.
  Live drag: 1.3 ms a frame on 9k nodes, 0.34 ms on a 1.9k-node wrap-heavy
  screen, with no text-cache misses across the drag.
- **Mount:** a warm mount is 15 ms for 7.5k nodes. A cold first mount is 40 to
  75 ms, dominated by the host measuring about 3k never-seen strings through
  `sizeWithAttributes:`. A faster CoreText line measure was not adopted: it
  could differ from what `NSString` draws by a sub-pixel, and clip text.
- **Real window** (macOS, `ZEUS_FRAME_DEBUG`): a 2,000-row list scrolling every
  frame with 20 spinners holds 60 fps at 3.8 ms of work a frame. Of that,
  about 3.5 ms is CoreGraphics CPU rasterisation: anti-aliased rounded rects
  and arcs, glyph blits, and the surface clear. The engine is about 0.2 ms.
  Going further is a GPU (Metal) draw path for the host, not engine work.

**Decision: the five-pass rewrite is dropped.** Layout is in budget, and the
memo plus the text cache are what made it fast. Rewriting 1.2k lines of
working solver into five passes would change no frame time and would put
pixel parity at risk across every golden. What remains per frame on large
trees is a few linear walks of about 0.15 ms each per 10k nodes: the
paint-diff snapshot, the overlay / anchor placement walk, and the full chrome
re-sync after a layout. They are the next candidates if a real app shows
them.

### Phase 3: render commands, widgets out of the core

- Turn `scene.loam`'s kind branches into small widget painters in the element
  layer that emit core commands:
  - kind 4 button, kind 6 progress, kind 7 toggle, kind 8 check, kind 13
    slider, kind 10 input;
  - each becomes `Box`es plus a `custom` command where a shape needs it.
- The core's paint becomes a single walk: rectangle + border + text / image,
  scissor for clips, cull, floaters after the page in z order. That is
  one final-layout loop.
- Decide the retained-ops machinery (spans, `patch_frame`, `splice_frame`,
  floater-section reuse, about 700 lines) by measurement:
  - With culling, a frame is tens to low hundreds of commands. Regenerating
    them all each paint frame is the simpler model and probably cheaper than the
    bookkeeping.
  - Keep damage rects, which hosts use to blit less, but compute them by
    diffing the previous and new command lists instead of capturing during
    paint.

**Exit:** the draw goldens match. The core paint walk is under ~400 lines. The
patch and splice code is deleted, or kept only if benchmarks prove it.

**Done (2026-12-05): Phase 3 exit.** The walk is 404 lines and has no kind
tests. The overlay (kind 9), scroller (11) and label (3) painters moved to
`widgetpaint.loam`, which returns 2 for a node it painted with its children. The
focus ring reads `look.no_ring` (set on inputs), progress spin reads `look.sweep`,
and the scroller root flag `root_floaters_inline` replaces the root kind test.
The frame tick `step` moved to `zeus.loam` as `frame_step`. Goldens 59/59,
`nob test zeus_` 454/454.

**Done (2026-12-05): retained ops removed, by measurement.** Benchmark: a
2,000-row `Each` with a button per row inside a `Scroll`, shipped `-O1` flags,
no headless env, 300 frames per path, `std:async.now_ms`:

| Path | patched (before) | full record every dirty frame | 
|---|---|---|
| label write (targeted layout) | 1,410 us | 1,386 us |
| pointer move over rows | 526 us | 523 us |
| wheel scroll | 403 us | 393 us |
| idle (re-present) | 353 us | 346 us |

Layout dominates these frames, so the patch path bought nothing. The
retained-op machinery is deleted: spans, `patch_frame`, `splice_frame`, the
floater-section reuse and the text free list (about 630 lines of `scene.loam`).
Every dirty frame re-records the whole draw list. Damage needs no diff: damage
rects are captured only inside dirty subtrees (`damage_cap`), which a full
record visits the same way. `arena.paint_all` / `paint_spans_ok` and
`mark_paint_targeted` went with it (`mark_paint` is the one mark).

Removed from the frozen surface, deliberately: `zeus.paint_patch_frames`,
`paint_splice_frames`, `paint_floaters_reused`, `paint_patch_runs`. The
counters they reported no longer exist. `zeus.paint_full_frames` now counts
every dirty frame. The six fixtures that asserted patching were rewritten to
check the draw list (`zeus_paint_splice` became `zeus_paint_roundtrip`).
Draw goldens: 59/59. `nob test zeus_`: 454/454.

**Done (2026-12-05): widget kinds painted above the core.** Button (4),
progress (6), slider (13), toggle (7), check (8) and input (10) bodies moved
out of `scene.loam` into `widgetpaint.loam`. The core asks
`scene.widget_paint` only for nodes with `look.own_paint` set, which the
element layer's constructors set. The painter returns 0 for every other kind,
so the core paints it as a plain box and the flag cannot go stale. The hook
is installed on the first `engine_paint`. Still in the core: the box chrome
(`paint_fill_box`, which also paints label-kind chrome), labels, svg and image
ops, and the focus ring's kind checks. Draw goldens 59/59, `nob test zeus_`
454/454, `api_freeze` / `arena_lint` / `design_lint` / `one_surface` green.
**Done (2026-12-05): scene split by concern.** `scene.loam` was 1,594 lines
with the walk, the draw-op primitives, the box chrome and the frame encoding in
one file. It is now `scene` (the walk), `ops` (the op list and text table),
`render` (box chrome and labels) and `frame` (`present`). The walk is about
480 lines with culling, floaters and transforms. That is above the ~400 target.
What is left is the overlay and scroll branches, the focus ring's kind checks
and the animation tick (`step`). Those are Phase 4 extras, and they move there.
The svg and image bodies moved to `widgetpaint.loam` too. Goldens 59/59,
`nob test zeus_` 454/454.

Benchmark on this machine: a ±10% noise floor, and the widget move measures
within it (label write 1,696 vs 1,726 µs, pointer 600 vs 596, scroll 450 vs 480,
min of 5 interleaved runs). The idle path's figure was too noisy to resolve.

### Phase 4: extras as modules

Move each concern behind a small interface the core never calls:

| Extra | Hooks it needs from the core |
|---|---|
| signals / retained tree | writes fields, marks layout or paint dirty |
| animation tracks | writes `look` / transform fields each step |
| scroll physics + scrollbar | owns the `scroll` table; adds a custom command for the thumb |
| focus / keyboard | reads boxes, `pointer` for click-to-focus |
| accessibility mirror | reads the tree, boxes, roles |
| text editing | owns edit slots; paints via a `custom` command |
| virtual lists | reads the scroller's box and scroll before layout |
| devtools | reads everything, writes nothing |

**Exit:** each extra is one file with a short header comment naming its hooks.
Deleting an extra's import removes the feature and nothing else.

**Status (2026-12-05): Phase 4 exit met.** Checked items are done; the one
open measure is the core size, in the measures table.

- [x] **One file per extra.** `arena.loam` is the core state. The extras are
  `theme.loam`, `lists.loam` (keyed lists and virtual rows), `signals.loam`,
  `anim.loam`, `scroll.loam`, `focus.loam` (keyboard focus and interaction
  state), `edit.loam` (text input slots and style rows), `tree.loam` (the top
  layer: teardown, boundaries, exit transitions, chrome sync) and `a11y.loam`
  (the accessibility mirror, moved out of `zeus.loam`). `devtools.loam` already
  existed.
- [x] **Each extra's header names its hooks** (the first lines of each file).
- [x] **Acyclic layers, checked by the compiler.** Order, bottom to top: core,
  theme, lists, signals, anim, scroll, focus, edit, tree. `a11y` sits above
  `nodes`, `arena` and `focus`. A call from a lower layer to a higher one is an
  import cycle, which Loam rejects, so none exist.
- [x] **Back-edges are hooks.** `tree.install_hooks` wires the lower layers once,
  from a global initializer in `zeus.loam`: the `track` hooks (scope disposer,
  trap guard, memo stale count), `lists.guarded_invoke`, and `anim_ensure`.
  `arena.ensure` keeps only the start-up of the node pool and signal table.
- [x] **Removed from the frozen surface, deliberately:** `zeus.a11y_build`,
  `a11y_control`, `a11y_num`, `a11y_push`, `a11y_redundant`, `a11y_state_bits`.
  They were internal helpers of the accessibility mirror that the freeze list
  picked up by accident. Nothing outside `zeus.loam` called them. The hosts
  still use `zeus.engine_a11y_*`, which stay.
- [x] Goldens 59/59, `nob test zeus_` 454/454 after the split. `api_freeze`,
  `arena_lint`, `design_lint` and `one_surface` are green.
- [x] **Deleting an extra's import removes the feature and nothing else.**
  The core imports no extra, through any import chain. The check is the
  `core_extra_free` integration stanza, which follows every import from the
  arena, nodes, layout, input, render, scene, frame and ops. It fails on a
  forbidden import and passes without one (both checked).
  How it was reached: input's event handlers moved to `events.loam` (31
  functions; `input.loam` keeps hit tests). Read-only queries that layout and
  paint use moved into `arena.loam` with their state (41 functions, 17
  globals). The writers stay in the extras and call down to the arena. A
  reader is "read-only" when its closure reaches no signal writer, which the
  move checked.
- [x] **devtools reads everything, writes nothing.** The memory accounting
  moved to `memstat.loam` (top layer). It reads every layer's tables and writes
  only its own high-water marks. It stays out of `devtools.loam`, because that
  file imports `zeus`, which calls the accounting.
- [x] **Text editing (decided).** The edit buffer stays in `runtime.loam`.
  Layout and paint read the shown text, so the buffer is core-level state, and
  the hosts do not call it directly. `edit.loam` holds the field slots and style
  rows; the keyboard behaviour is in `events.loam`.

### Phase 5: portability

**Status (2026-12-05): the library, the macOS window and the Canvas2D web build of
the example are done, with press, release, hover and a wheel on registered boxes.
Keys are decided out of `zcore` (no focus model; the element layer owns keys).
Accessibility is not.** Done: `zeuscore/zcore.loam` declares a tree, lays it out and
reads the render commands with no `zeus` import (fixture `compile_pass/zcore_tree`).
`examples/zcore-hello` runs in a macOS window and in the snapshot. The engine
call is split from the seam: `hosts/common/zeus_engine.c` holds `zeus_paint` for
Zeus programs, and `hosts/common/zcore_engine.c` maps the 19 host calls the Cocoa
host makes onto zcore. The compiler picks the glue by program (`zeus_engine`,
`zcore_engine`, or none for a headless core-only program), and the DCE roots for
`zcore` keep its entries alive. Input for a core-only window: press, release, hover
and wheel are done; keys are out of `zcore` by decision. Accessibility: each text
label is one item (`zcore_a11y` fixture); the web glue still answers "nothing".
The optional C header for the command list is the existing `zeus_bind_frame` /
`ZeusFrame` interface in `hosts/common/zeus_host.h` (decided 2026-12-05; no new
header).

- `zcore` builds on its own: a test program declares a tree and reads render
  commands with no `zeus` import.
- Document the host contract in one page:
  - text measure (string, font, max width) → (w, h);
  - safe-area insets;
  - a wall clock;
  - render commands to replay.
- Optional: a C header that exposes the command list, so a non-Loam host can
  drive it with its own renderer.

**Exit:** `examples/zcore-hello` renders through the existing Canvas2D and
macOS hosts using only `zcore`.

### Platform independence: a tiny host seam (2026-11-03)

The core is not platform independent yet, for two reasons: it carried a second
render backend, and its host seam is 103 bodyless `plat_*` functions, half of
which are runtime logic rather than OS services. Each paint primitive is declared
6–8 times (platform.loam → zeus_plat.c → `ZeusDraw` → wasm.c → loader.js /
mac.m / ios.m / android.c).

**Done (2026-11-03): the software rasterizer is opt-in.** `raster`, `atlas`,
`image` and `svg` moved from `zeuscore/` to `zeusraster/`, the scene's raster
pass to `zeusraster/pass.loam` (it reads only `scene.draws`), and the
`zeus.raster_*` / `image_*` / `atlas_*` / `scene_raster*` / `damage_tiles_*`
wrappers to `zeus:zeusraster` (`zeusraster.*`, listed in `api-freeze.md`).
Nothing in the core imports it. `zeuscore` is 16.2k lines; the rasterizer is
10.2k beside it. The 96 `zeus_rt.h` prototypes with no definition (the old
`loam_zeus_raw_*` / `pad*` builder ABI) are deleted.

Next, each its own change:

1. **Runtime out of the seam. Done (2026-11-03).** Edit buffers, the key
   table, interned handlers, signal cells, trap boundaries and the allocation
   counters (47 functions) moved from `platform.loam` to
   `zeuscore/runtime.loam` (`runtime.*`, C symbols `loam_runtime_*`). They are
   implemented once in `zeus_plat.c` and no host touches them. `platform.loam`
   is now the host contract alone: 56 functions, every one an OS service, and
   step 2 removes most of the paint ones.
2. **One command buffer. Done for the seam (2026-11-03).** `present()`
   flattens the draw list into one `[]int` (11 ints per op) plus a string
   table and makes one call, `platform.plat_frame`. The runtime's
   `zeus_replay` decodes it into the host's `ZeusDraw`, keeping every fallback.
   The 17 per-primitive `plat_*` functions and both C forwarding layers are
   gone; `platform.loam` is 40 functions and documents the op table.
   `tests/draw_golden/replay_trace` binds a printing host
   (`runtime.trace_draw`) and pins the exact `ZeusDraw` call sequence; it was
   recorded on the old path and matched byte for byte after the switch.
   **Done (2026-11-03): the buffer is the contract.** The format is
   versioned and specified in `docs/frame-format.md`. `present()` now also
   lowers wrapped text (one text op per word, laid out by the rules
   `measure_wrap` sizes with, and measured through the text cache), number
   labels and text opacity (an explicit `alpha` op, 18). Hosts draw
   primitives only, and the C `wrap_text` only measures. `zeus_bind_frame`
   hands a host the whole frame. The web host uses it: `wasm.c` dropped its 15
   draw imports for one `frame` import, and `loader.js` decodes the buffer
   from wasm memory (`decodeFrame`, pure, run by `wasm_smoke` on every frame).
   `replay_trace` stayed byte-identical through the lowering.
   **Done (2026-11-03): SVG is parsed once, in Loam.** Each host carried
   its own SVG parser (CoreGraphics in mac.m and ios.m, Canvas2D in
   loader.js, `android.graphics` in ZeusView.java), about 400 lines each,
   with drifting rules: none drew `<rect rx>` or arcs. `zeuscore/svgpath.loam`
   parses markup into move / line / cubic / close commands, cached per
   markup in viewBox units. `present()` lowers each `svg` op (kind 5) into
   path ops (16 fill, 17 stroke) over a shared int stream in 1/64 pt, so a
   host's `ZeusDraw.svg` became `ZeusDraw.path`, about 50 lines of path API
   calls. `zeusraster/svg.loam` reuses the same lexer, colour and style rules.
   Hosts lost about 1.6k lines. `compile_pass/zeus_svgpath` covers one parse
   per markup, `currentColor`, `rx`, arcs, viewBox fit and stroke scaling.
3. **Optional services. Done (2026-11-03), by documentation.** Every
   optional hook was already a NULL-safe setter with a working fallback, so a
   `ZeusServices` struct would only have renamed them. `docs/host-contract.md`
   lists what a host must provide (start-up, a frame, paint, input, view
   size) and every optional hook with its fallback.
4. **Hosts shrink. Done for Apple (2026-11-03).** macOS and iOS each carried
   a full copy of the paint code, text measure, fonts, image cache and
   AVFoundation player. They now share `hosts/apple/` (`apple_draw.m`,
   `apple_media.m`, `zeus_apple.h`), on plain CoreGraphics, behind two hooks
   per platform (`za_cg`, `za_redraw`). `mac.m` 3,246 → 2,207 lines, `ios.m`
   1,136 → 365, shared 1,148; 4,382 → 3,720 in all. What remains in `mac.m`
   is window, view, input and IME, the display path, pickers, voice tools and
   hot reload.
   Checked with a new offscreen host snapshot (`ZEUS_SNAPSHOT=out.png`):
   against snapshots taken before the change, macOS is pixel-identical on
   `counter` and the gallery's first screen, and differs by 3 pixels of 1/255
   on the gallery's full Components page. That needed AppKit's path flatness
   (0.6) on CoreGraphics. iOS was compared in the simulator: the same, except
   that corners are now circular, as on macOS and the web, instead of UIKit's
   continuous curve. Intrinsic image sizes are now pixels on macOS, as on iOS
   and the web (an `NSImage` reported points for a PNG tagged above 72 DPI).
   Decided, not pending: `loader.js` stays one file (now 2,688 lines). The
   compiler and three example Vite configs ship it as a single script, and a
   split would need a bundler, which the web host does not have. No goal is
   blocked by its size; revisit when a second host needs one of its parts.

## What stays exactly the same

- Every `Style` key and value constructor (`px`, `pct`, `edges*`, `corners*`,
  `line`, `ratio`, `Float`, `Border`).
- `zeus.App`, `zeus.view`, `Box`, `Text`, `Scroll`, `Overlay`, `Each`, `Show`,
  signals, `effect`, `on_mount`, refs, `anchor`, `float_on`,
  `pointer_through`.
- All `zui` / `zeus-components` widgets and their props.
- Host entry points (`engine_layout`, `engine_paint`, `engine_step_dt`,
  input calls) and the draw-record format hosts replay. Phase 3 may add
  command kinds but never changes existing ones.

## Risks and how each is contained

| Risk | Containment |
|---|---|
| Layout differences of a pixel or two after the pass rewrite | Box goldens per widget and app; the old solver runs beside the new one in tests until they match |
| Whole-tree layout too slow for big apps | Measured before deleting `relayout`; fallback is re-solving from a fixed-size ancestor |
| Dropping retained ops costs CPU on huge, unculled screens | Benchmarked in Phase 3; patching stays if it pays for itself |
| Widget painters drift from today's look | Draw goldens in every state, from Phase 0 |
| A mechanical field rename misses a site | Phase 1 goes through accessors first; the compiler finds every use |
| Hidden coupling between extras | Each extra lands with a test that removes it and checks the rest still works |

## Measures of done

| Metric | Today | Target |
|---|---|---|
| Core engine lines (tree, layout, paint, pointer and their shared state) | ~16k | ≤ 8k (decided 2026-12-05; 7,838 now). The old ≤ 6k counted the services the core needs (4,930 lines); see Zeus-Goals |
| Fields per node record | 176 in one struct | ≤ 30 per table (8 tables; 30 max, checked by count) |
| Paths that hit-test | 1 (done) | 1 |
| Kind branches in core paint | ~10 | 0 (done) |
| Draw ops for a 2000-row list frame | ~50 (done) | ≤ 60 |
| Full layouts per scroll frame | 0 (done) | 0 |
| Public API removed | — | none, with four retired Phase 3 counters and six internal Phase 4 helpers (accepted 2026-12-05; listed in `api-freeze.md`) |

## Order and rough size

| Phase | Size | Can ship alone |
|---|---|---|
| 0 Safety net | small | yes |
| 1 Split node record | large, mechanical | yes |
| 2 Layout passes | large (done as a frame-cost pass; five-pass rewrite dropped) | yes |
| 3 Render commands | large | yes |
| 4 Extras as modules | medium | yes |
| 5 Portability | small | yes |

Each phase is its own branch and PR, merged only on a green full suite with
the goldens unchanged.
