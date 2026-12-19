# Visual Editor — a video editor for talking-head and screen videos (Zeus)

Cut a recording, take out the silences and the ums, caption it, zoom into the
code, put your face in a corner, and export it for YouTube (16:9) and for
Shorts and LinkedIn (9:16, 1:1, 4:5) from the same project. Native macOS
window; preview is the host player (AVFoundation); export, recording,
silence detection are ffmpeg (`brew install ffmpeg`); captions are
whisper.cpp, run locally.

```sh
./bin/zeli serve examples/zeus/visual-editor --target macos
visual-editor talk.mov screen.mov     # the built app; each file is added in order
visual-editor talk.vep                # a saved project (the app always starts fresh)
```

Press **H** in the app for every shortcut.

Each action has one home. The tool bar is the transport (undo, redo, split,
play, the time, Export). The inspector shows what can be changed about what
is chosen; with nothing chosen it is the project (shape, clean-up, adding,
sound). The timeline shows only the lanes in use. Every action also has a key.

## What it does

| | |
|---|---|
| **Import** | MP4 / MOV / M4V (phone, camera, screen recordings) and PNG / JPG join the main track; WAV lands on the voice lane, MP3 / M4A on the music lane, at the playhead. **Add videos** on the welcome screen, **+ Media** in the inspector, ⌘O, or drop on the window |
| **Timeline** | text · overlay · **main** · voice · music; a lane takes room only once it holds something, so a plain cut is one row. Sound is drawn as its waveform (made in the background on import), so pauses are visible. The main track is magnetic (a delete closes up and takes what sits over it). Trim by dragging an edge, move lane items by dragging, **S** split, **Delete** / **⇧Delete** ripple delete, **[ ]** reorder, **N** snapping to edit points, the playhead and other items; **− +** beside the ruler (or the keys) zoom it |
| **Preview** | the export's frame at its shape, with zoom, crop, picture-in-picture and the text cards as they will be burned in. Space, **J K L** shuttle (again: 2×, 4×; J plays backwards), **← →** 1 s, **⇧← ⇧→** 5 s, **, .** frame, **↑ ↓** edit points |
| **Undo / autosave** | ⌘Z / ⇧⌘Z (a drag or a burst of typing is one step). The app starts fresh every launch and keeps no hidden session; ⌘S saves `<first clip>.vep` beside your footage, and from then on every edit is saved into it |
| **Export** | The shape chips (16:9 · 9:16 · 1:1 · 4:5, and for 16:9 1080p / 4K at 30 / 60 fps) set the project's format; Export lists every preset with the project's marked. YouTube 1080p / 4K at 30 or 60 fps, Shorts / LinkedIn 9:16 (1080×1920), LinkedIn 1:1 (1080×1080) and 4:5 (1080×1350); H.264 + AAC. "16:9 and 9:16" writes both in one go. Thumbnail: the frame at the playhead as a JPEG |
| **Cut silences** | finds the quiet gaps in the voice (the main track's sound plus the voice lane) and closes them, keeping 150 ms of air around each word |
| **Cut filler words** | transcribes, then cuts um / uh / erm / hmm |
| **Auto captions** | whisper.cpp word timings grouped into short caption cards on the text lane; choose one to fix its words, style, entrance or place |
| **Reframe** | the format chips switch the whole project between shapes; each cut keeps its own crop per shape: a press on the picture moves the crop, **F** fits it whole over a blurred copy instead |
| **Zoom / pan** | **Z** (or the 1.5× / 2× / 3× chips) puts a zoom keyframe at the playhead; while the picture is zoomed, a press on it aims the zoom there. Between keyframes the zoom eases in and out |
| **Picture-in-picture** | choose a clip (your facecam) and press **U**: it lifts onto the overlay lane at the playhead. Circle, rounded or square mask; small / medium / large; any corner. Its sound joins the voice |
| **Text** | **T** or the "+" chips: titles, lower thirds (name, then a smaller line), code callouts (monospace), captions. Fade, slide or cut in |
| **Sound** | loudness to −14 LUFS (YouTube's level), noise reduction on the voice, music ducked under the voice; per-clip volume |
| **Also** | per-cut speed 0.25×–4× (**< >**), brightness / contrast / saturation, voice recording over the picture (**R**) |

### Captions need whisper.cpp

```sh
brew install whisper-cpp
mkdir -p ~/.cache/whisper.cpp
curl -L -o ~/.cache/whisper.cpp/ggml-base.en.bin \
  https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin
```

Any `ggml-*.bin` in `~/.cache/whisper.cpp`, `~/Library/Application Support/visual-editor`
or Homebrew's `share/whisper-cpp` is found (English-only models first).

## How it fits together

```
lib/cuts.loam       the main track as lines of the edit (from to full speed fx path):
                    split, trim, speed, move, remove_span; time ↔ cut. Pure
lib/lanes.loam      the placed lanes (p <lane> at from to full fx src): add, move, trim,
                    split, ripple; remove_span across every lane; snapping. Pure
lib/fx.loam         a clip's effects as one token: zoom keyframes, crop per shape,
                    colour, PiP and text options. Pure
lib/project.loam    the header lines (format, audio) and the project file
lib/formats.loam    the export presets
lib/geometry.loam   what part of the picture the frame shows (zoom, then crop / fit),
                    shared by the preview and the export
lib/card.loam       text cards and PiP masks drawn in Loam (std:font + the Zeus glyph
                    rasterizer): PAM for ffmpeg, PNG (lib/png.loam) for the preview
lib/render.loam     the export: one ffmpeg filter graph (file) for picture, overlays,
                    cards, captions and the sound chain; also the voice bus as WAV
lib/silence.loam    silencedetect's findings → spans to cut. Pure after detection
lib/captions.loam   whisper.cpp words → captions and filler spans
lib/job.loam        a detached sh job with done / fail markers
lib/recorder.loam   the microphone take: ffmpeg until SIGINT
lib/probe.loam      ffprobe: length, picture size, sound; poster frames, waveforms
                    (drawn in the background); file kinds
edit/store.loam     signals + every action; the only code that talks to the host players
edit/keys.loam      key bindings and the help sheet's rows
components/         stage (preview), inspector, tool bar, timeline; each reads the store
```

The whole project is one text, so undo is a stack of strings and saving
writes the string. Text and captions are drawn by the same Loam code for the
preview and the export, so what you place is what you get; ffmpeg here has no
`drawtext` or libass, and needs neither.

Recordings, poster frames and preview cards live in `$TMPDIR/visual-editor`;
each launch clears everything there but your voice recordings (a saved
project may play them). The speech model stays in
`~/Library/Application Support/visual-editor` so it is fetched only once. The app asks for the microphone the first time you
record (`macos/Info.plist.part`).

## Tests (headless)

```sh
sh examples/zeus/visual-editor/tests/run.sh
```

Unit tests for `lib/` (the edit model, effects, export graphs, silence and
whisper parsing, card layout), then an e2e that drives the real screen with
keys, clicks and drags on ffmpeg-made clips: hidden empty lanes, waveforms,
shuttle, snapping, PiP, titles,
zoom keyframes, reframing, a fresh start and saving, a real silence cut, captions and filler
cut (a script stands in for whisper), 16:9 + 9:16 exports and a thumbnail,
then the macOS build.

`tests/bench.loam` times one update (an edit, a playhead step, a zoom) with
400 captions; its header has the commands. Anything a view reads per item
must stay cheap: no shell, no font measuring per edit (a `mkdir` per caption
card once made every edit take 2.4 s).
