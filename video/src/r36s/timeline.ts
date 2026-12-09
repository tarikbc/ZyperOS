/**
 * The R36S launch video: ZyperOS introduced to R36S owners, in a small pixel
 * room at night, the R36S on the desk with the launcher's own frames on its
 * screen (video/footage/takes.py's r36-* takes, --device r36s). 4:5, the whole
 * of "Interstellar Fleet 1" (./music.ts), 56 bars and its ending.
 *
 * ZyperOS's biggest features, the ones the README's "Why ZyperOS" leads with,
 * in the song's sections (the long cut, ./music.ts: bars 30 to 49 twice): the
 * pixel-art home on the intro (bars 0-3), box art and video snaps on the theme
 * (4-7), the USB cable on the lower part (8-11), Player 2, the Link Cable,
 * resume, the in-game menu and RetroAchievements on the full band (12-23), the
 * calm ones on the break (24-27: coming from another firmware, the music
 * player), the looks and the buttons when the theme comes back (28-35), then a
 * second round of features: the library on the full band (36-47), the quieter
 * ones on the theme and the lower part again (48-55), the menus on the full
 * band again (56-67). The finale for "free and open source" (68), and the end
 * card from bar 72, where the song ends by itself on beat 4 of bar 76.
 */
import { layout, Scene, Step } from "../timeline";
import { BEAT_R36 } from "./music";

/** Where the camera looks: the whole room; the desk (the R36S and the laptop);
 * the R36S's screen large; the whole R36S large, for its keys and sticks */
export type CamName = "room" | "desk" | "screen" | "device";

export type SceneR36 = Scene & {
  /** the camera, by beats into the scene: [beat, where] (the first at 0) */
  cams: [number, CamName][];
  /** the laptop's screen: a picture of a page (it opens in the USB scene), or
   * pictures by beats into the scene, [beat, picture] ("" for its desktop) */
  laptop?: string | [number, string][];
  /** a small pixel drawing at the caption's right, for scenes where the room is out of sight */
  icon?: "shelf" | "slots" | "trophy" | "crate" | "folders" | "card" | "shield" | "boost" | "battery";
};

/** The laptop's picture at a beat of a scene ("" or undefined for its desktop) */
export const laptopAt = (sc: SceneR36, beat: number): string | undefined => {
  if (typeof sc.laptop !== "object") return sc.laptop;
  let pic = "";
  for (const [b, p] of sc.laptop) if (beat >= b) pic = p;
  return pic || undefined;
};

/** A take from one moment to another, played over the rest of its scene */
const fit = (take: string, from: number, to: number): Step => ({ take: `r36-${take}`, from, to, fit: true });
/** A take's two beats (923 ms) at its own speed, for the finale's run of screens */
const two = (take: string, from: number): Step => ({ take: `r36-${take}`, from, to: from + 923, rate: 1 });

export const SCENES_R36: SceneR36[] = [
  // Frame 0 is the poster: the name on the wall, the room, Zyper asleep, the R36S's home
  { id: "open", bars: 2, pose: "main", cams: [[0, "room"]], screen: [fit("home", 2700, 6390)] },
  { id: "systems", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("systems", 3200, 9100)],
    label: "45 systems, in pixel art", sub: "Each one its own console" },
  { id: "shelf", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "shelf", screen: [fit("shelf", 2600, 9900)],
    label: "Real box art on every shelf", sub: "Covers, Grid, List or Video view" },
  { id: "snaps", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("snap", 1000, 5400)],
    label: "Video snaps", sub: "Rest on a game, and it plays" },
  // The laptop opens, the cable goes in, files hop along it
  { id: "usb", bars: 2, pose: "main", cams: [[0, "desk"]], laptop: "img/portal.png", screen: [fit("usb", 1400, 6200)],
    label: "No more pulling the card", sub: "Add games from a browser, over the USB cable" },
  // Y on the cable page; a drive on the laptop; the camera steps back and Zyper wakes
  { id: "drive", bars: 2, pose: "main", cams: [[0, "desk"], [5.5, "room"]], laptop: "img/portal.png",
    screen: [fit("drive", 900, 5450)], label: "Or plug in as a flash drive", sub: "Y on the cable page. Eject, and you are back." },
  // A small story on four bars: the menu, the hotspot's code, a friend's phone in, joined
  { id: "player2", bars: 4, pose: "main", cams: [[0, "desk"]], screen: [fit("p2", 300, 7600)],
    label: "Player 2 on a friend's phone", sub: "NES games. No app, no account." },
  { id: "link", bars: 2, pose: "main", cams: [[0, "desk"]], screen: [fit("link", 1160, 6900)],
    label: "Link with another handheld", sub: "Trade and battle in Game Boy games" },
  { id: "resume", bars: 2, pose: "main", cams: [[0, "desk"]], screen: [fit("resume", 0, 6000)],
    label: "Off mid-game. On, back in it." },
  { id: "ingame", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "slots", screen: [fit("ingame", 970, 5800)],
    label: "Six save slots, Undo Load", sub: "Fast forward and turbo, too" },
  { id: "cheevos", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "trophy", screen: [fit("cheevos", 0, 6150)],
    label: "RetroAchievements", sub: "They count offline, too" },
  // The break: calm. Zyper back to sleep
  { id: "import", bars: 2, pose: "main", cams: [[0, "desk"]], screen: [fit("import", 7000, 12810)],
    label: "Coming from ArkOS or ROCKNIX?", sub: "Copy your roms folder as it is" },
  { id: "media", bars: 2, pose: "main", cams: [[0, "device"]], icon: "boost", screen: [fit("media", 1400, 7500)],
    label: "Music and videos, in style", sub: "Cassette, vinyl, and a volume boost" },
  // The theme comes back
  { id: "tour", bars: 2, pose: "main", cams: [[0, "device"]], screen: [fit("tour", 2217, 8683)],
    label: "Zyper shows you every button", sub: "Your R36S, drawn key by key" },
  { id: "looks", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("looks", 1100, 8500)],
    label: "Shaders, borders, Screen Colors", sub: "And Night Mode for late games" },
  { id: "look", bars: 2, pose: "main", cams: [[0, "desk"]], screen: [fit("look", 300, 7700)],
    label: "Light, dark, ten accents", sub: "In eight languages" },
  { id: "buttons", bars: 2, pose: "main", cams: [[0, "device"]], screen: [fit("buttons", 0, 7300)],
    label: "Change any button", sub: "Hotkeys, too, on your R36S drawn" },
  // The full band again: your library
  { id: "ports", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "crate", screen: [fit("ports", 0, 5900)],
    label: "PortMaster's ports, one press", sub: "Then they play like any game" },
  { id: "pico8", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("p8", 2700, 9600)],
    label: "Your own PICO-8", sub: "Splore and your carts" },
  { id: "search", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("search", 5600, 12700)],
    label: "Search Games", sub: "Every system at once" },
  { id: "homes", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("homegrid", 2500, 9400)],
    label: "Spotlight, Gallery or Grid", sub: "Pick your home" },
  { id: "collections", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "folders", screen: [fit("collections", 2600, 9000)],
    label: "Collections of your own", sub: "Any game, any system, one list" },
  { id: "recents", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("recents", 0, 5350)],
    label: "Recents, at your last screen", sub: "See where you stopped in each game" },
  // The theme and the lower part again: the quieter ones
  { id: "shots", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("shots", 2500, 9400)],
    label: "Your screenshots, on the home", sub: "Newest first, on the whole screen" },
  { id: "saver", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("saver", 300, 4033)],
    label: "Video snaps as a screensaver", sub: "After a minute on a shelf" },
  { id: "rename", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("rename", 300, 4304)],
    label: "Rename a game on the handheld", sub: "Its saves and cover follow it" },
  { id: "eq", bars: 2, pose: "main", cams: [[0, "device"]], screen: [fit("eq", 0, 3700)],
    label: "An equalizer for all you hear", sub: "Presets, or five bands of your own" },
  // The full band again: the menus. The left stick spun round, then Try It: Zyper walks, runs, jumps
  { id: "sticks", bars: 2, pose: "main", cams: [[0, "device"]],
    screen: [{ take: "r36-sticks", from: 700, to: 2900, rate: 1.5 }, fit("sticks", 5100, 9300)],
    label: "Calibrate both sticks", sub: "Then try them with Zyper" },
  { id: "cheats", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("cheats", 0, 3900)],
    label: "Cheats, game by game", sub: "libretro's list, or a file of your own" },
  { id: "display", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("dmode", 0, 3300)],
    label: "Sharp pixels or full screen", sub: "Each choice shown on your game" },
  { id: "downloads", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("downloads", 0, 5150)],
    label: "Every download in one place", sub: "Covers, videos, names, achievements, cheats" },
  { id: "storage", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "card", screen: [fit("storage", 0, 5950)],
    label: "See what fills your card", sub: "By part, by system, by game" },
  { id: "update", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "shield", screen: [fit("update", 0, 5850)],
    label: "System Update, signed", sub: "Only what changed, with Roll Back" },
  // The finale: the room again, eight screens one after another
  { id: "free", bars: 4, pose: "main", cams: [[0, "room"]],
    screen: [two("home", 3000), two("shelf", 9000), two("snap", 2500), two("usb", 3500), two("link", 4800),
      two("ingame", 3100), two("media", 1450), fit("collections", 5540, 6800)],
    label: "Free and open source", sub: "Tested with our Discord community" },
  // The end card from bar 72; the song's last hit on beat 4 of bar 56 rings into the last two beats
  { id: "end", bars: 4.5, pose: "main", cams: [[0, "room"]], screen: [fit("home", 2700, 9450)],
    label: "zyperos.com", sub: "Join us on Discord" },
];

export const R36 = layout(SCENES_R36, BEAT_R36);
