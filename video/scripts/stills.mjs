// Stills of the tour at chosen frames, and a contact sheet of them, to look at
// before the full render: npm run stills [-- FRAME ...]
// STILLS_COMP and STILLS_TIMELINE pick another composition and its scenes
// (npm run stills:reddit: Reddit105, src/reddit/timeline.ts, out/reddit/), and
// STILLS_MUSIC the file with its track's bpm (npm run stills:106).
// Without frames: two of every scene (scenes last whole bars of src/music.ts's track) (just after it lands, and past its
// middle). Writes out/stills/<frame>.jpeg and out/contact-sheet.jpg,
// six to a row in the order given.
import { bundle } from "@remotion/bundler";
import { renderStill, selectComposition } from "@remotion/renderer";
import { execFileSync } from "node:child_process";
import { mkdirSync, readFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, "..");
const comp = process.env.STILLS_COMP ?? "ZyperOSTour";
const outDir = path.join(root, process.env.STILLS_OUT ?? "out");
const out = path.join(outDir, "stills");
mkdirSync(out, { recursive: true });

let frames = process.argv.slice(2).map(Number).filter((n) => !Number.isNaN(n));
if (!frames.length) {
  // The scene starts, from the beats of the timeline's SCENES, in order
  const src = readFileSync(path.join(root, process.env.STILLS_TIMELINE ?? "src/timeline.ts"), "utf8");
  const from = src.search(/export const [A-Z_]*SCENES/);
  const table = src.slice(from, src.indexOf("];", from));
  // STILLS_MUSIC: the composition's own track, where it has one (src/v106/music.ts)
  const bpm = Number(readFileSync(path.join(root, process.env.STILLS_MUSIC ?? "src/music.ts"), "utf8").match(/bpm: ([\d.]+)/)[1]);
  const beat = 1800 / bpm;
  const beats = [...table.matchAll(/bars: ([\d.]+)/g)].map((m) => Math.round(Number(m[1]) * 4));
  let at = 0;
  for (const b of beats) {
    const len = Math.round(b * beat);
    frames.push(at + Math.min(12, len - 1), at + Math.round(len * 0.6));
    at += len;
  }
}
const serveUrl = await bundle({ entryPoint: path.join(root, "src/index.ts") });
// STILLS_PROPS: input props as JSON (the TrimUI video's {"draft":true} before all its takes exist)
const inputProps = JSON.parse(process.env.STILLS_PROPS ?? "{}");
const composition = await selectComposition({ serveUrl, id: comp, inputProps });
for (const frame of frames) {
  const file = path.join(out, `${String(frame).padStart(4, "0")}.jpeg`);
  await renderStill({ serveUrl, composition, inputProps, frame, output: file, imageFormat: "jpeg", jpegQuality: 85 });
  process.stdout.write(`${frame} `);
}
console.log();
if (frames.length < 2) process.exit(0);
const cols = 6;
const list = frames.map((f) => path.join(out, `${String(f).padStart(4, "0")}.jpeg`));
const inputs = list.flatMap((f) => ["-i", f]);
// In the order given, left to right: the file names say the frames
const tileH = Math.round((480 * composition.height) / composition.width);
const labelled = list.map((_, i) => `[${i}]scale=480:${tileH}[v${i}]`);
const layout = list.map((_, i) => `${(i % cols) * 480}_${Math.floor(i / cols) * tileH}`).join("|");
const filter = `${labelled.join(";")};${list.map((_, i) => `[v${i}]`).join("")}xstack=inputs=${list.length}:layout=${layout}:fill=black`;
execFileSync("ffmpeg", ["-loglevel", "error", "-y", ...inputs, "-filter_complex", filter, "-frames:v", "1",
  path.join(outDir, "contact-sheet.jpg")]);
console.log(path.relative(root, path.join(outDir, "contact-sheet.jpg")));
