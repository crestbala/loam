# Writing a Zeus host

A host is the small piece of platform code that gives Zeus a window, input
and a way to draw. Everything else (layout, styling, animation, text
wrapping, SVG, scrolling, focus) runs in the engine and is the same on every
platform. The C API is `packages/zeus/hosts/common/zeus_host.h`.

## Required

These are what a host has to provide. With only these, every app runs.

| Need | How |
|---|---|
| Start-up | `zeus_set_platform(run, measure, redraw)` from a constructor: `run` owns the event loop, `measure` returns a string's width and line height at a pixel size, `redraw` asks for a frame |
| A frame | each tick: `loam_zeus_engine_layout(w, h)`, `loam_zeus_engine_step_dt(ms)`, then paint |
| Paint | `zeus_paint(ctx, draw)` with a `ZeusDraw` table, or `zeus_bind_frame(sink)` to decode the frame buffer yourself (`docs/frame-format.md`) |
| Input | `loam_zeus_engine_click / hover / drag / mouseup`, `loam_zeus_engine_scroll*`, `loam_zeus_engine_key_ev / key_up / insert / marked` |
| View size | `zeus_set_window_size(w, h)`, and `zeus_window_opened()` once a window exists |

The `loam_zeus_engine_*` calls are the engine's Loam exports, called with no
C layer in between. A `loam_str` argument is borrowed for the call, so a host
may pass `(loam_str){ptr, len, 0}` over its own buffer (the engine copies what
it keeps); a returned `loam_str` belongs to the host, which calls
`loam_abi_str_release` once it has read it.

`ZeusDraw` callbacks are optional one by one: the replay (`zeuscore/replay.loam`) falls back for any
NULL entry (`fill_a` → `fill`, `fill4` → one radius, `stroke` → four edge
fills, `text_rot` → `text`), and skips what has no fallback (shadows,
transforms, images, paths). A host can start with `fill`, `text`, `clip`,
`save` and `restore`, and add the rest later.

## Optional

Each of these is a hook with a working default. Leave it unset and the app
still runs, without that feature.

| Feature | Hook | Without it |
|---|---|---|
| Window title | `zeus_set_title_hook`: called at once with the current title, then with each new one | the window has no title |
| Clipboard | `zeus_set_clipboard_hook` | copy is kept in-process only |
| Image intrinsic size | `zeus_set_image_size` | images need an explicit size |
| Image picker | `zeus_set_pick_image` | the picker does nothing |
| Media playback, pickers, voice tools, full screen | `zeus_set_media(ZeusMedia)` (any field may be NULL) | a null player: state changes, the clock stays at 0 |
| Fonts | `zeus_set_font_hooks`, `zeus_set_font_bytes_hook` | the system font; files are read from disk |
| Software-rasterized frames | `zeus_set_blit` | not used unless the app opts in to `zeus:zeusraster` |
| Safe area | `zeus_set_insets` | no insets |
| Initial window size | `zeus_set_initial_view` | 640 × 480 until the window opens |

The web host also implements `zeus:analytics` (`track_start`, `track_send`,
`track_opt_out`, `track_opted_out`). Other hosts need nothing: those calls do
nothing there.

## The core alone (zcore)

A program that imports only `zeus:zeuscore/zcore` (or the core modules under
`zeuscore/`) and not `zeus` links the platform seam, `hosts/common/zeus_host.c`,
and nothing from the engine (`zeus_engine.c` is linked only for a Zeus program).
It declares a tree and reads the render commands:

| Call | What it does |
|---|---|
| `zcore.begin(w, h)` | the window size and the root box (once per program) |
| `zcore.box(parent, dir, gap, pad, fill)` | a box: 0 row or 1 column, gap, padding, fill (0xRRGGBB) |
| `zcore.text(parent, s, rgb, size)` | a text node |
| `zcore.frame()` | lays the tree out and paints it into the command list |
| `zcore.command_count()`, `zcore.command(i)` | the render commands, in paint order (`Draw`: kind, x, y, w, h, rgb, text slot) |

The seam supplies what the core asks of the platform: text measure, insets and
the clock. A core-only program opens a window with `zcore.run(title, w, h)`.
On macOS its engine glue is `hosts/common/zcore_engine.c`, which maps the Cocoa
host's calls onto the zcore entries (`engine_mac_frame`, `engine_paint`,
`engine_window_w/h`). That covers frames, the snapshot (`ZEUS_SNAPSHOT`) and
paint.

Pointer: a move reaches `zcore.move(x, y)`, a press and its release reach
`zcore.press(x, y)` and `zcore.release()`. A box registered with
`zcore.press_fill(id, rgb)` shows `rgb` while the pointer is pressed on it, and
one registered with `zcore.hover_fill(id, rgb)` shows `rgb` while the pointer is
over it (not while a press is held).

Wheel: `zcore.wheel(x, y, dy)` moves the scroller under the pointer by `dy` dp,
clamped to its content. Build one with `zcore.scroller(parent, gap, pad, fill,
height)`. The core clips and offsets its children.

Keys are not part of `zcore`. It has no focus model, and the element layer owns
keys. Accessibility: each text label is one item (generic text, its box, its text),
read through `engine_a11y_count` and `engine_a11y_item`, which the macOS glue
forwards. Timers and media answer "nothing" for now.

The clock: a core-only web program imports `now_ms` (an i64, so a BigInt on the
web). The loader provides it.

On the web, `hosts/web/zcore_engine_wasm.c` maps the wasm host's calls onto
`engine_wasm_paint`: the browser's animation frame lays out and paints the tree
into the frame buffer the loader draws with Canvas2D. The web glue routes `click`
and `mouseup` to press and release, as on macOS.

`examples/zcore-hello` is the example: a card and two labels, no `zeus` import.
The card turns blue while pressed and grey while hovered, and the list in it
scrolls with the wheel. It runs in a macOS window, in the macOS
snapshot, and in the web host. The `zcore_web` stanza builds it, checks the
frame under deno, and checks that a press, a release and a move change the card's
fill, and that a wheel turn moves the list.
The macOS press path is built and linked, but it has not been clicked from here.

## The hosts in this repo

| Host | Files |
|---|---|
| macOS | `hosts/desktop/mac.m`: window, view, input and IME, display path, pickers, voice tools, hot reload |
| iOS | `hosts/ios/ios.m`: window, view, touches, keyboard, pickers |
| macOS + iOS shared | `hosts/apple/`: `apple_draw.m` (every paint op, text, fonts, images) and `apple_media.m` (AVFoundation player), behind two hooks per platform (`za_cg`, `za_redraw`), see `zeus_apple.h` |
| Web | `hosts/web/wasm.c` + `loader.js`: the frame decoded in JS into Canvas2D |
| Android | `hosts/android/android.c` + `ZeusView.java` |
| Linux | `hosts/desktop/linux.c` (X11) |

## Checking a host

- The macOS host can render one frame offscreen through its real paint code,
  with no window: `ZEUS_SNAPSHOT=out.png ./app` writes a 2× PNG and exits.
  `ZEUS_SNAPSHOT_SIZE=1400x5200` sets the window size, so a tall one
  captures a whole scrolling page.
- `tests/draw_golden/replay_trace` pins the exact `ZeusDraw` call sequence.
- `hosts/web/wasm_smoke.ts` decodes every frame the wasm build paints.
