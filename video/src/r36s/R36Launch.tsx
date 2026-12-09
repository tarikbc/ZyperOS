import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill, Audio, continueRender, delayRender, Img, OffthreadVideo, Sequence, staticFile, useCurrentFrame } from "remotion";
import { ease } from "../anim";
import type { Footage } from "../parts";
import { SOUND_CUES } from "../sounds";
import { Clip, FPS } from "../timeline";
import { BEAT_R36 as BEAT, TRACK_R36 as MUSIC } from "./music";
import { laptopAt, R36, SCENES_R36 } from "./timeline";
import { camAt, drawOver, drawWorld, H, nowAt, p2Joined, rects, room, videoRect, W } from "./world";

export { W, H };
export type R36LaunchProps = { footage: Footage };

/** Pixelify Sans, the captions' pixel font (OFL), before the first frame */
const font = delayRender("pixelify");
new FontFace("Pixelify Sans", `url(${staticFile("fonts/pixelify-sans-latin.woff2")})`, { weight: "400 700" }).load().then((f) => {
  (document.fonts as unknown as Set<FontFace>).add(f);
  continueRender(font);
});

/** The R36S's screen: the clips of the scenes, each filling it */
const ScreenClips: React.FC<{ clips: Clip[] }> = ({ clips }) => (
  <>
    {clips.map((c, i) => (
      <Sequence key={i} from={c.at} durationInFrames={c.len} layout="none">
        {c.kind === "image" ? (
          <Img src={staticFile(c.src)} style={{ position: "absolute", inset: 0, width: "100%", height: "100%" }} />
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

export const R36Launch: React.FC<R36LaunchProps> = ({ footage }) => {
  const frame = useCurrentFrame();
  const n = nowAt(frame);
  const v = camAt(frame);
  const r = rects(n.gb);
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

  const page = laptopAt(SCENES_R36[n.i], n.b);
  const cues = SOUND_CUES(footage, R36);
  return (
    <AbsoluteFill style={{ background: "#181b22" }}>
      <canvas ref={worldRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      <div style={box(videoRect(v, r.r36))}>
        <ScreenClips clips={R36.clips} />
      </div>
      {r.laptop && page && (
        <div style={box(videoRect(v, r.laptop))}>
          <Img src={staticFile(page)} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      {r.pixel2 && (
        <div style={box(videoRect(v, r.pixel2))}>
          <Img src={staticFile("img/pokemon-red.png")} style={{ width: "100%", height: "100%", objectFit: "contain", imageRendering: "pixelated" }} />
        </div>
      )}
      {r.phone && p2Joined(n.gb) && (
        <div style={box(videoRect(v, r.phone))}>
          <Img src={staticFile("img/play-phone.png")} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      <canvas ref={overRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      <Audio src={staticFile(`music/${MUSIC.file}`)} startFrom={Math.round(MUSIC.startS * FPS)}
        volume={(f) => MUSIC.gain * (1 - ease(f, R36.total - 2 * BEAT, R36.total))} />
      {cues.map((cue, i) => (
        <Sequence key={`s${i}`} from={cue.frame} durationInFrames={20} layout="none">
          <Audio src={staticFile(`audio/ui/${cue.sound}.wav`)} volume={0.5 * (cue.volume ?? 1)} />
        </Sequence>
      ))}
    </AbsoluteFill>
  );
};
