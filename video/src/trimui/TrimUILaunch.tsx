/**
 * The TrimUI launch video: ZyperOS on the TrimUI Brick and the TrimUI Smart
 * Pro, for r/trimui. The pixel room of the R36S video, wider, with both
 * handhelds on the desk; each screen plays the launcher's own frames
 * (video/footage/takes.py's brick-* and sp-* takes) or rests on its home.
 */
import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill, Audio, continueRender, delayRender, Img, OffthreadVideo, Sequence, staticFile, useCurrentFrame } from "remotion";
import { ease } from "../anim";
import type { Footage } from "../parts";
import { SOUND_CUES } from "../sounds";
import { Clip, FPS } from "../timeline";
import { BEAT_TU as BEAT, TRACK_TU as MUSIC } from "./music";
import { clipDev, laptopAt, SCENES_TU, TU, TU2 } from "./timeline";
import { camAt, drawOver, drawWorld, H, nowAt, p2Joined, rects, room, videoRect, W } from "./world";

export { W, H };
/** draft: a take not recorded yet leaves its screen on the home, for style frames before the footage */
export type TrimUILaunchProps = { footage: Footage; draft?: boolean };

/** Pixelify Sans, the captions' pixel font (OFL), before the first frame */
const font = delayRender("pixelify");
new FontFace("Pixelify Sans", `url(${staticFile("fonts/pixelify-sans-latin.woff2")})`, { weight: "400 700" }).load().then((f) => {
  (document.fonts as unknown as Set<FontFace>).add(f);
  continueRender(font);
});

/** A screen: its home at rest, the clips of its scenes over it */
const ScreenClips: React.FC<{ clips: Clip[]; home: string }> = ({ clips, home }) => (
  <>
    <Img src={staticFile(home)} style={{ position: "absolute", inset: 0, width: "100%", height: "100%" }} />
    {clips.map((c, i) => (
      <Sequence key={i} from={c.at} durationInFrames={c.len} layout="none">
        {c.kind === "image" ? (
          <div style={{ position: "absolute", inset: 0, background: "#000" }}>
            <Img src={staticFile(c.src)} style={{ width: "100%", height: "100%", objectFit: "contain", imageRendering: "pixelated" }} />
          </div>
        ) : (
          <OffthreadVideo muted src={staticFile(c.kind === "take" ? `footage/${c.take}.mp4` : c.src)} playbackRate={c.rate}
            startFrom={Math.round((c.fromMs / 1000) * FPS)} style={{ position: "absolute", inset: 0, width: "100%", height: "100%" }} />
        )}
      </Sequence>
    ))}
  </>
);

const box = (r: { x: number; y: number; w: number; h: number }): React.CSSProperties => ({
  position: "absolute", left: r.x, top: r.y, width: r.w, height: r.h, overflow: "hidden", background: "#0c0e0d",
});

export const TrimUILaunch: React.FC<TrimUILaunchProps> = ({ footage }) => {
  const frame = useCurrentFrame();
  const n = nowAt(frame);
  const v = camAt(frame);
  const r = rects(n);
  const worldRef = useRef<HTMLCanvasElement>(null);
  const overRef = useRef<HTMLCanvasElement>(null);

  useLayoutEffect(() => {
    const rc = room(), wc = rc.getContext("2d")!;
    drawWorld(wc, n);
    const c = worldRef.current!.getContext("2d")!;
    c.imageSmoothingEnabled = false;
    c.fillStyle = "#181b22";
    c.fillRect(0, 0, W, H);
    c.drawImage(rc, v.vx, v.vy, W / v.sc, H / v.sc, 0, 0, W, H);
    drawOver(overRef.current!.getContext("2d")!, n, v);
  });

  const have = (c: Clip) => c.kind !== "take" || footage[c.take] !== undefined;
  const on = (dev: "brick" | "sp") => [
    ...TU.clips.filter((c) => clipDev(c.scene, false) === dev),
    ...TU2.clips.filter((c) => clipDev(c.scene, true) === dev),
  ].filter(have);
  const page = laptopAt(SCENES_TU[n.i], n.b);
  const cues = SOUND_CUES(footage, { ...TU, clips: TU.clips.filter(have) });
  return (
    <AbsoluteFill style={{ background: "#181b22" }}>
      <canvas ref={worldRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      <div style={box(videoRect(v, r.brick))}>
        <ScreenClips clips={on("brick")} home="img/tu/brick-home.png" />
      </div>
      <div style={box(videoRect(v, r.sp))}>
        <ScreenClips clips={on("sp")} home="img/tu/sp-home.png" />
      </div>
      {r.laptop && page && (
        <div style={box(videoRect(v, r.laptop))}>
          <Img src={staticFile(page)} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      {r.phone && p2Joined(n.gb) && (
        <div style={box(videoRect(v, r.phone))}>
          <Img src={staticFile("img/play-phone.png")} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      <canvas ref={overRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      <Audio src={staticFile(`music/${MUSIC.file}`)} startFrom={Math.round(MUSIC.startS * FPS)}
        volume={(f) => MUSIC.gain * (1 - ease(f, TU.total - 2 * BEAT, TU.total))} />
      {cues.map((cue, i) => (
        <Sequence key={`s${i}`} from={cue.frame} durationInFrames={20} layout="none">
          <Audio src={staticFile(`audio/ui/${cue.sound}.wav`)} volume={0.5 * (cue.volume ?? 1)} />
        </Sequence>
      ))}
    </AbsoluteFill>
  );
};
