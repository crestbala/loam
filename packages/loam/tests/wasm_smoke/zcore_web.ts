// Runs a core-only wasm build in deno with the web host's imports, paints one
// frame, and reads the frame buffer back: the ops, the strings, the card fill.
const bytes = await Deno.readFile(Deno.args[0]);
let memory: WebAssembly.Memory | null = null;
const u8 = () => new Uint8Array(memory!.buffer);
const i32 = () => new Int32Array(memory!.buffer);
const frames: number[][] = [];
const zeus: Record<string, (...a: number[]) => number | void> = {
  panic: () => 0,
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
    const h = i32().slice(head >> 2, (head >> 2) + 8);
    frames.push(Array.from(h));
  },
};
const { instance } = await WebAssembly.instantiate(bytes, { zeus } as unknown as WebAssembly.Imports);
memory = instance.exports.memory as WebAssembly.Memory;
const start = instance.exports.zeus_start as () => void;
const paint = instance.exports.zeus_paint as () => number;
start();
paint();
if (frames.length === 0) { console.log("FAIL no frame"); Deno.exit(1); }
const [version, stride, n, opsPtr, ns, strsPtr, np, pathPtr] = frames[frames.length - 1];
const ops = i32().slice(opsPtr >> 2, (opsPtr >> 2) + n * stride);
const strs: string[] = [];
for (let s = 0; s < ns; s++) {
  const p = i32()[(strsPtr >> 2) + s * 2], len = i32()[(strsPtr >> 2) + s * 2 + 1];
  strs.push(new TextDecoder().decode(u8().slice(p, p + len)));
}
const rows: string[] = [];
for (let k = 0; k < n; k++) {
  const o = ops.slice(k * stride, k * stride + stride);
  rows.push(`kind=${o[0]} x=${o[1]} y=${o[2]} w=${o[3]} h=${o[4]} rgb=${o[5].toString(16)} text=${o[10]}`);
}
console.log("ops", n, "version", version, "stride", stride);
console.log(rows.join("\n"));
console.log("strings", JSON.stringify(strs));
const card = rows.some((r) => r.startsWith("kind=0") && r.includes("rgb=f5f5f5"));
const hello = strs.includes("Hello from zcore");
if (version === 1 && stride === 11 && n >= 3 && card && hello) {
  console.log("zcore web ok");
} else {
  console.log("FAIL", { version, stride, n, card, hello });
  Deno.exit(1);
}
