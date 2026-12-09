/**
 * The TrimUI launch video: ZyperOS introduced to r/trimui, in a small pixel
 * room at night, the TrimUI Brick and the TrimUI Smart Pro side by side on the
 * desk, each screen playing the launcher's own frames on its own profile
 * (video/footage/takes.py's brick-* and sp-* takes, --device brick and
 * --device smartpro). 4:5, the R36S video's long cut of "Interstellar Fleet 1"
 * (./music.ts) and its sections: the same story, each feature on the handheld
 * that shows it best, the two taking turns.
 *
 * Each scene names its handheld (`dev`): its screen plays the scene's steps,
 * and the other one keeps its home (`other` gives it steps of its own, for the
 * scenes that show both). What only one of them has goes on it: the GPU
 * consoles, Player 2 over Wi-Fi, the side lights and the sticks on the Smart
 * Pro; rumble and the charge limit on the Brick; the Link Cable between the
 * two, over Wi-Fi.
 */
import { layout, Scene, Step } from "../timeline";
import { BEAT_TU } from "./music";

/** Where the camera looks: the whole room; the desk (both handhelds); the
 * laptop and the Brick; each handheld's screen large; each handheld whole */
export type CamName = "room" | "desk" | "lap" | "bscreen" | "spscreen" | "bdev" | "spdev";
export type Dev = "brick" | "sp" | "both";

export type SceneTU = Scene & {
  dev: Dev;
  /** the other handheld's steps in this scene (the Smart Pro's when dev is "both") */
  other?: Step[];
  /** the camera, by beats into the scene: [beat, where] (the first at 0) */
  cams: [number, CamName][];
  /** the laptop's screen: a picture of a page, or pictures by beats into the scene */
  laptop?: string | [number, string][];
  /** a small pixel drawing at the caption's right, for scenes where the room is out of sight */
  icon?: "shelf" | "slots" | "trophy" | "crate" | "folders" | "card" | "shield" | "boost" | "battery" | "chip";
};

/** The laptop's picture at a beat of a scene ("" or undefined for its desktop) */
export const laptopAt = (sc: SceneTU, beat: number): string | undefined => {
  if (typeof sc.laptop !== "object") return sc.laptop;
  let pic = "";
  for (const [b, p] of sc.laptop) if (beat >= b) pic = p;
  return pic || undefined;
};

/** A take from one moment to another, played over the rest of its scene: the Brick's, the Smart Pro's */
const fb = (take: string, from: number, to: number): Step => ({ take: `brick-${take}`, from, to, fit: true });
const fs = (take: string, from: number, to: number): Step => ({ take: `sp-${take}`, from, to, fit: true });
/** A take's two beats (923 ms) at its own speed, for the finale's run of screens */
const tb = (take: string, from: number): Step => ({ take: `brick-${take}`, from, to: from + 923, rate: 1 });
const ts = (take: string, from: number): Step => ({ take: `sp-${take}`, from, to: from + 923, rate: 1 });

export const SCENES_TU: SceneTU[] = [
  // Frame 0 is the poster: the name on the wall, the room, Zyper asleep, both homes
  { id: "open", bars: 2, dev: "both", pose: "main", cams: [[0, "room"]], screen: [fb("poster", 2700, 6390)], other: [fs("home", 2700, 6390)] },
  { id: "systems", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("systems", 3200, 9100)],
    label: "45 systems, in pixel art", sub: "Each one its own console" },
  { id: "gpu", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "chip", screen: [fs("gpu", 2400, 8900)],
    label: "N64, Dreamcast, PSP, Saturn", sub: "On their own graphics chip" },
  { id: "shelf", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "shelf",
    screen: [{ take: "brick-shelf", from: 2600, to: 6000, rate: 2 }, fb("snap", 1800, 5400)],
    label: "Real box art on every shelf", sub: "And video snaps, when you rest on a game" },
  // The laptop opens; files fly to the Brick over Wi-Fi
  { id: "wifi", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], laptop: "img/portal.png", screen: [fb("wifi", 0, 6200)],
    label: "No more pulling the card", sub: "Add games from a browser, over Wi-Fi" },
  // The cable goes in; a drive on the laptop; the camera steps back and Zyper wakes
  { id: "drive", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"], [5.5, "room"]], laptop: "img/portal.png",
    screen: [fb("drive", 0, 5450)], label: "Or plug in as a flash drive", sub: "Eject, and you are back where you were" },
  // A small story on four bars: the menu, the code, a friend's phone in, joined, on your Wi-Fi
  { id: "player2", bars: 4, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("p2", 300, 7600)],
    label: "Player 2 on a friend's phone", sub: "NES games, on your Wi-Fi. No app, no account." },
  { id: "link", bars: 2, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [fb("link", 1160, 6900)],
    other: [{ image: "img/pokemon-red.png" }],
    label: "Link the two over Wi-Fi", sub: "Trade and battle in Game Boy games" },
  { id: "resume", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("resume", 0, 6000)],
    label: "Off mid-game. On, back in it." },
  { id: "ingame", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "slots", screen: [fb("ingame", 970, 5800)],
    label: "Six save slots, Undo Load", sub: "Fast forward and turbo, too" },
  { id: "cheevos", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "trophy", screen: [fs("cheevos", 0, 6150)],
    label: "RetroAchievements", sub: "They count offline, too" },
  // The break: calm. Zyper back to sleep
  { id: "import", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], screen: [fb("import", 7000, 12810)],
    label: "Coming from Knulli?", sub: "Copy your roms folder as it is" },
  { id: "media", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], icon: "boost", screen: [fs("media", 1500, 8800)],
    label: "Music and videos, in style", sub: "Cassette, vinyl, and a volume boost" },
  // The theme comes back
  { id: "tour", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]], screen: [fb("tour", 2217, 8683)],
    label: "Zyper shows you every button", sub: "Your Brick, drawn key by key" },
  { id: "looks", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("looks", 5000, 10080)],
    label: "Borders and Screen Colors", sub: "See each one before you pick it" },
  { id: "look", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], screen: [fb("look", 300, 7700)],
    label: "Light, dark, ten accents", sub: "In eight languages" },
  { id: "buttons", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("buttons", 0, 7300)],
    label: "Change any button", sub: "Hotkeys, too, on your Smart Pro drawn" },
  // The full band again: your library
  { id: "ports", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "crate", screen: [fb("ports", 0, 5900)],
    label: "PortMaster's ports, one press", sub: "Then they play like any game" },
  { id: "pico8", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("p8", 2700, 9600)],
    label: "Your own PICO-8", sub: "Splore and your carts" },
  { id: "homes", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("homegrid", 2500, 9400)],
    label: "Spotlight, Gallery or Grid", sub: "Pick your home" },
  { id: "collections", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "folders", screen: [fb("collections", 2600, 9000)],
    label: "Collections of your own", sub: "Any game, any system, one list" },
  { id: "recents", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("recents", 0, 5350)],
    label: "Recents, at your last screen", sub: "See where you stopped in each game" },
  { id: "storage", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "card", screen: [fb("storage", 0, 5950)],
    label: "See what fills your card", sub: "By part, by system, by game" },
  // The theme and the lower part again: the quieter ones
  { id: "shots", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("shots", 2500, 9400)],
    label: "Your screenshots, on the home", sub: "Newest first, on the whole screen" },
  { id: "saver", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("saver", 300, 4033)],
    label: "Video snaps as a screensaver", sub: "After a minute on a shelf" },
  { id: "lights", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], icon: "battery", screen: [fs("lights", 0, 4600)],
    label: "Lights that tell you things", sub: "The battery, the volume, a transfer" },
  { id: "eq", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]], screen: [fb("eq", 0, 3700)],
    label: "An equalizer for all you hear", sub: "Presets, or five bands of your own" },
  // The full band again: the menus. The left stick spun round, then Try It: Zyper walks, runs, jumps
  { id: "sticks", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]],
    screen: [{ take: "sp-sticks", from: 700, to: 2900, rate: 1.5 }, fs("sticks", 5100, 9300)],
    label: "Calibrate both sticks", sub: "Then try them with Zyper" },
  { id: "rumble", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]], screen: [fb("rumble", 0, 4300)],
    label: "Rumble in games", sub: "Off, Low, Medium or Full" },
  { id: "cheats", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("cheats", 0, 3900)],
    label: "Cheats, game by game", sub: "libretro's list, or a file of your own" },
  { id: "display", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("dmode", 0, 3300)],
    label: "Sharp pixels or full screen", sub: "Each choice shown on your game" },
  { id: "downloads", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("downloads", 0, 5150)],
    label: "Every download in one place", sub: "Covers, videos, names, achievements, cheats" },
  { id: "update", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "shield", screen: [fb("update", 0, 5850)],
    label: "System Update, signed", sub: "Over Wi-Fi, with Roll Back" },
  // The finale: the room again, both screens running through the features
  { id: "free", bars: 4, dev: "both", pose: "main", cams: [[0, "room"]],
    screen: [tb("poster", 3000), tb("shelf", 9000), tb("snap", 2500), tb("wifi", 3500), tb("link", 4800),
      tb("ingame", 3100), tb("ports", 3000), fb("collections", 5540, 6800)],
    other: [ts("home", 3000), ts("gpu", 4000), ts("p2", 6000), ts("media", 1450), ts("homegrid", 6000),
      ts("looks", 7500), ts("saver", 1500), fs("sticks", 6000, 7300)],
    label: "Free and open source", sub: "Tested with our Discord community" },
  // The end card from bar 72; the song's last hit on beat 4 of bar 76 rings into the last two beats
  { id: "end", bars: 4.5, dev: "both", pose: "main", cams: [[0, "room"]], screen: [fb("poster", 2700, 9450)], other: [fs("home", 2700, 9450)],
    label: "zyperos.com", sub: "Join us on Discord" },
];

/** The scenes' own steps, on the handheld each names (the Brick's for "both") */
export const TU = layout(SCENES_TU, BEAT_TU);
/** The other handheld's steps, where a scene gives them */
export const TU2 = layout(SCENES_TU.map((s) => ({ ...s, screen: s.other ?? [] })), BEAT_TU);
/** Which handheld a clip of either layout plays on */
export const clipDev = (scene: string, other: boolean): "brick" | "sp" => {
  const d = SCENES_TU.find((s) => s.id === scene)!.dev;
  return other ? (d === "sp" ? "brick" : "sp") : d === "sp" ? "sp" : "brick";
};
