// Runs a core-only wasm build (examples/zcore-hello) in deno with the web host's
// imports. It paints a frame and reads the frame buffer back: the card fill and
// both labels. It then presses the card, releases, and moves the pointer away,
// painting after each step, and checks the card's fill follows each one.
const bytes = await Deno.readFile(Deno.args[0]);
let memory: WebAssembly.Memory | null = null;
const u8 = () => new Uint8Array(memory!.buffer);
const i32 = () => new Int32Array(memory!.buffer);
const frames: number[][] = [];
const zeus: Record<string, (...a: never[]) => unknown> = {
  panic: () => 0,
  // The clock is an i64 in the wasm ABI, so the loader returns a BigInt (loader.js).
  now_ms: () => BigInt(Math.floor(performance.now())),
  write: () => 0,
  media_get: () => 0,
  request_frame: () => 0,
  image_size: () => 0,
  measure: (sp: number, px: number, wp: number, hp: number) => {
    let n = 0;
    while (u8()[sp + n] !== 0) n++;
    i32()[wp >> 2] = Math.round(n * px * 0.55);
    i32()[hp >> 2] = Math.round(px * 1.2);
  },
  frame: (head: number) => {
    frames.push(Array.from(i32().slice(head >> 2, (head >> 2) + 8)));
  },
};
const { instance } = await WebAssembly.instantiate(bytes, { zeus } as unknown as WebAssembly.Imports);
memory = instance.exports.memory as WebAssembly.Memory;
const ex = instance.exports as Record<string, (...a: number[]) => number | void>;

type Row = { kind: number; x: number; y: number; w: number; h: number; rgb: number; text: number };
function lastFrame(): { rows: Row[]; strs: string[] } {
  const [, stride, n, opsPtr, ns, strsPtr] = frames[frames.length - 1];
  const ops = i32().slice(opsPtr >> 2, (opsPtr >> 2) + n * stride);
  const strs: string[] = [];
  for (let s = 0; s < ns; s++) {
    const p = i32()[(strsPtr >> 2) + s * 2], len = i32()[(strsPtr >> 2) + s * 2 + 1];
    strs.push(new TextDecoder().decode(u8().slice(p, p + len)));
  }
  const rows: Row[] = [];
  for (let k = 0; k < n; k++) {
    const o = ops.slice(k * stride, k * stride + stride);
    rows.push({ kind: o[0], x: o[1], y: o[2], w: o[3], h: o[4], rgb: o[5], text: o[10] });
  }
  return { rows, strs };
}
function paint(): { rows: Row[]; strs: string[] } {
  ex.zeus_paint();
  return lastFrame();
}
const cardFill = (rows: Row[]) => rows.find((r) => r.kind === 0);

ex.zeus_start();
let f = paint();
const card = cardFill(f.rows);
const hello = f.strs.includes("Hello from zcore");
const itemRow = (rows: Row[], strs: string[], text: string) => rows.find((r) => r.kind === 2 && strs[r.text] === text);
if (!card || card.rgb !== 0xf5f5f5 || !hello || !itemRow(f.rows, f.strs, "Item 0")) {
  console.log("FAIL the first frame", { card, strs: f.strs });
  Deno.exit(1);
}

ex.zeus_pointer_down(card.x + 4, card.y + 4);
f = paint();
if (cardFill(f.rows)?.rgb !== 0xd6e9ff) {
  console.log("FAIL the press does not show the press fill", cardFill(f.rows));
  Deno.exit(1);
}
ex.zeus_pointer_up();
f = paint();
// The release leaves the pointer over the card, so it shows the hover fill.
if (cardFill(f.rows)?.rgb !== 0xeaeaea) {
  console.log("FAIL the release over the card does not show its hover fill", cardFill(f.rows));
  Deno.exit(1);
}
ex.zeus_pointer_move(190, 90);
f = paint();
if (cardFill(f.rows)?.rgb !== 0xf5f5f5) {
  console.log("FAIL a move off the card does not restore the rest fill", cardFill(f.rows));
  Deno.exit(1);
}
// The list scrolls: a wheel turn over its first line moves that line up by the turn.
const item = itemRow(f.rows, f.strs, "Item 0")!;
const before = item.y;
ex.zeus_scroll_step(item.x + 2, item.y + 2, 0, 10);
f = paint();
const after = itemRow(f.rows, f.strs, "Item 0");
if (!after || after.y !== before - 10) {
  console.log("FAIL the wheel does not move the list", { before, after: after?.y });
  Deno.exit(1);
}
console.log("zcore web ok");
