// What the Migration Assistant makes of an old card: each of its files
// that comes over, where it goes on the ZyperOS card and how, and each that
// doesn't, with why. Read through a Source (migsource.rs), so a folder and
// a card's ext4 partition give the same plan; nothing is written here.
//
// Where each system keeps what (the research in the installer's notes,
// 2026-12-20, and the real copies on /Volumes/Games):
// - games: the system folders of its games folder (otheros.rs finds it),
//   each to the ZyperOS shelf its name names (games.rs's folder_shelf, the
//   names Add Files knows, and the few here only these systems use);
// - BIOS: bios (Bios/<TAG>/ on MinUI, MUOS/bios on muOS), to Bios/;
// - menu music: ArkOS's bgmusic, AmberELEC's and EmuELEC's BGM, ROCKNIX's
//   roms/music, Knulli's and Batocera's music, muOS's MUOS/music, to Menu
//   Music/;
// - the player's music and video: dArkOS's movies, the ELECs' and
//   ROCKNIX's mplayer, ArkOS's videos, CrossMix's MUSIC and VIDEOS, Onion's
//   Media, spruceOS's MEDIA, Anbernic's Music and Video, to Music/ and
//   Videos/; and a Music, Videos or Audiobooks folder at the top of any
//   system's card, whatever the system does with it: the player made it;
// - art: EmulationStation's gamelist.xml and the folders it names (images,
//   videos...) as they are, which ZyperOS reads itself (src/esmedia.c);
//   MinUI's .res, NextUI's .media, and Imgs, as Roms/<shelf>/.media/<game>.png;
// - saves: beside the games (the ES systems), or in a folder of their own,
//   by system or by the core that wrote them, to Saves/<shelf>/<game>.srm,
//   as ZyperOS keeps them (src/syncd.c);
// - collections: MinUI's, NextUI's and ZyperOS's Collections/*.txt, their lines to the
//   new places (src/collect.h reads the same format).
//
// Save states never come over from another system (its emulators' states
// don't load in ZyperOS's), nor ports (added again with + PortMaster), nor a
// system's own folders.

use std::collections::{BTreeMap, BTreeSet};

use serde::Serialize;

use crate::games::{folder_shelf, shelf_of};
use crate::migsource::{Entry, Reader};
use crate::otheros::Os;

/// What a file is to the card
#[derive(Serialize, serde::Deserialize, Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[serde(rename_all = "lowercase")]
pub enum Kind {
    Game,
    Bios,
    MenuMusic,
    Music,
    /// An Audiobooks folder: ZyperOS's own, or one the player made (no other system has one)
    Audiobook,
    Video,
    Art,
    Gamelist,
    Save,
    /// A save state from a ZyperOS card, and its picture (<game>.<slot>.bmp, the item after it)
    State,
    Collection,
    /// From a ZyperOS card, a handheld's own (.userdata/<handheld>/), to the same handheld's folder on the new
    /// card, so only a handheld of the same model reads them: its settings database (all but what migcopy.rs's
    /// NOT_SETTINGS keeps back) and the files the launcher keeps beside it from them for the boot screen
    /// (language, boot-theme, boot-brightness, boot.env)
    Settings,
    /// Its accounts, of the same database (migcopy.rs's ACCOUNTS)
    Accounts,
    /// Its saved Wi-Fi networks (wifi/wpa_supplicant.conf)
    Wifi,
    /// A ZyperOS card's library (favorites, play time, achievements, its games' details), merged into the new
    /// card's (migcopy.rs)
    Library,
    /// A Dreamcast memory card, merged save by save into the card's one (vmu.rs): every one a system keeps
    /// (Knulli's one a controller port, A1 to D1) into ZyperOS's one
    Vmu,
    /// A PlayStation memory card no game's file is named for (DuckStation's shared one, one named for a game's
    /// title), merged save by save into the one every game has in slot 2 (psmc.rs)
    PsCard,
}

/// What is done to a file on its way, beyond the copy
#[derive(Serialize, serde::Deserialize, Clone, Debug, PartialEq, Eq)]
#[serde(tag = "kind", rename_all = "lowercase")]
pub enum Convert {
    /// A picture made a PNG (ZyperOS's .media covers are PNGs)
    Png,
    /// NextUI's compressed save (rzip) unpacked
    Rzip,
    /// A standalone N64 emulator's save files joined into one, as the
    /// libretro cores keep them: `parts` (.eep, .mpk, .sra, .fla) beside
    /// `from`, which is the first
    N64 { parts: Vec<String> },
    /// A collection's lines rewritten to the games' new places
    Lines,
}

/// One file that comes over
#[derive(Serialize, serde::Deserialize, Clone, Debug, PartialEq, Eq)]
pub struct Item {
    pub kind: Kind,
    /// In the source, "/"-separated from its top
    pub from: String,
    /// On the card, from its root
    pub to: String,
    pub bytes: u64,
    pub modified: i64,
    pub convert: Option<Convert>,
    /// The shelf it is for, where it is a shelf's
    pub shelf: Option<String>,
    /// The folder on the card it comes over with, whole or not at all: a PSP save, its files one save together
    /// (PSP/SAVEDATA/<its id>), copied where the card has no folder of that name or an older one (moved whole to a
    /// backup first), never mixed with one there
    #[serde(default)]
    pub whole: Option<String>,
    /// The saves it holds, for a Dreamcast memory card
    #[serde(default)]
    pub holds: Option<u32>,
    /// Box art and videos from a folder with no gamelist.xml: Add Files, which goes by the lists, doesn't send them
    #[serde(default)]
    pub unlisted: bool,
}

/// One thing that doesn't come over, and why
#[derive(Serialize, Clone, Debug, PartialEq, Eq)]
pub struct Skip {
    pub path: String,
    pub reason: String,
    /// Its files, for a folder
    pub files: u32,
    /// Where the same names already are, for files left behind for that
    pub to: Option<String>,
}

/// The page looks for these (migration.js, notList)
const NO_SYSTEM: &str = "ZyperOS has no system for these";
const UNUSED: &str = "Folders ZyperOS does not use";
const NO_GAME: &str = "Box art and videos of no game here, or second copies";
const SAME_NAMES: &str = "The same names are already there";

/// A system's folder with no game in it: Knulli and Batocera make one for every system they have, with a note
/// in it. Only its own list is read, none of its folders'
fn is_empty(list: &[Entry]) -> bool {
    !list.iter().any(|e| !e.name.starts_with('.') && (e.dir || !e.name.eq_ignore_ascii_case("_info.txt")))
}

/// A row of the summary: a folder of the old card and what it becomes
#[derive(Serialize, Clone, Debug, PartialEq, Eq)]
pub struct Row {
    pub from: String,
    pub becomes: String,
    pub kind: Kind,
    pub files: u32,
    pub bytes: u64,
}

#[derive(Serialize, Clone, Debug, Default)]
pub struct Plan {
    pub items: Vec<Item>,
    pub skipped: Vec<Skip>,
    pub rows: Vec<Row>,
}

/// The names only some of these systems give a system folder, beyond Add
/// Files' (games.rs): MinUI's, spruceOS's, Onion's, TrimUI's and Anbernic's
/// short upper-case ones, and the ES handheld variants (gbh, snesh: the same
/// games, another screen)
const MORE_NAMES: &[(&str, &str)] = &[
    ("ps", "PS1"), ("ms", "SMS"), ("poke", "PKMINI"), ("pico", "PICO8"), ("pico-8", "PICO8"), ("md", "MD"),
    ("mdcd", "SEGACD"), ("pcecd", "PCE"), ("megadrive-japan", "MD"), ("megadrivejp", "MD"), ("megadrivemsu", "MD"),
    ("megadrive-msu", "MD"), ("snes-hacks", "SFC"), ("gbh", "GB"), ("gbch", "GBC"),
    ("gbah", "GBA"), ("nesh", "NES"), ("snesh", "SFC"), ("genh", "MD"), ("megadriveh", "MD"), ("gamegearh", "GG"),
    ("tg16cd", "PCE"), ("tg16", "PCE"), ("sgfx", "PCE"), ("cps", "ARCADE"), ("fbn", "ARCADE"), ("gw", "GW"),
    ("tic", "TIC80"), ("tic-80", "TIC80"), ("pokemini", "PKMINI"), ("wswan", "WS"), ("wswanc", "WSC"),
    ("colecovision", "COLECO"), ("amiga500", ""), ("vmu", ""),
];

/// A system folder's shelf: its MinUI tag first, then the names above, then
/// Add Files' own. None for a system ZyperOS has no shelf for
fn shelf_for(name: &str) -> Option<&'static str> {
    let low = name.to_lowercase();
    if let Some(tag) = crate::otheros::minui_tag(name) {
        if let Some(t) = MORE_NAMES.iter().find(|(n, _)| n.eq_ignore_ascii_case(tag)).map(|(_, t)| *t) {
            return Some(t).filter(|t| !t.is_empty());
        }
        if let Some(t) = folder_shelf(tag) {
            return Some(t);
        }
    }
    if let Some((_, t)) = MORE_NAMES.iter().find(|(n, _)| *n == low) {
        return Some(*t).filter(|t| !t.is_empty());
    }
    folder_shelf(name)
}

/// The art folders ZyperOS reads beside a gamelist.xml (src/library.c's
/// lib_es_media_dir)
const ES_MEDIA: [&str; 21] = [
    "images", "videos", "media", "manuals", "downloaded_images", "downloaded_videos", "downloaded_media", "boxart",
    "box2dfront", "box3d", "covers", "marquees", "wheel", "snap", "snaps", "screenshots", "titles", "titleshots",
    "fanart", "thumbnails", "mixart",
];
/// The art folders of the systems without gamelist.xml: one picture a game,
/// named for it
const OWN_ART: [&str; 3] = ["imgs", ".media", ".res"];

const STATES: &str = "Save states from another system do not load in ZyperOS";

/// Files a game's save may be: battery saves, and the standalone emulators'
const SAVES: [&str; 9] = ["srm", "sav", "dsv", "eep", "sra", "fla", "mpk", "mcd", "mcr"];
/// The N64 standalone emulators' save files, joined into one .srm
const N64_PARTS: [&str; 4] = ["eep", "mpk", "sra", "fla"];

/// A save's type, on `shelf`: the N64's own only there (a ScummVM game's
/// music is .fla files too, FLAC)
fn is_save(x: &str, shelf: &str) -> bool {
    SAVES.contains(&x) && (shelf == "N64" || !N64_PARTS.contains(&x))
}

fn ext(name: &str) -> String {
    name.rsplit_once('.').map(|(_, e)| e.to_ascii_lowercase()).unwrap_or_default()
}

fn stem(name: &str) -> &str {
    name.rsplit_once('.').map_or(name, |(s, _)| s)
}

/// A save state: RetroArch's .state, .state1 to .state9 and .state.auto,
/// MinUI's .st0 to .st9, and their pictures
fn is_state(name: &str) -> bool {
    let low = name.to_lowercase();
    let e = ext(&low);
    e.starts_with("state")
        || low.ends_with(".state.auto")
        || (e.len() == 3 && e.starts_with("st") && e.as_bytes()[2].is_ascii_digit())
        || low.ends_with(".state.png")
        || low.ends_with(".auto.png")
}

/// A path in the source, found whatever its names' case: "MUOS/bios" finds
/// muos/BIOS. Its own spelling, or None
fn find(r: &Reader, path: &str) -> Option<String> {
    let mut at = String::new();
    for part in path.split('/').filter(|p| !p.is_empty()) {
        let names = r.names(&at);
        let (real, _) = names.get(&part.to_lowercase())?;
        at = if at.is_empty() { real.clone() } else { format!("{at}/{real}") };
    }
    Some(at)
}

fn join(a: &str, b: &str) -> String {
    if a.is_empty() {
        b.to_string()
    } else {
        format!("{a}/{b}")
    }
}

/// Every file under a folder, with its path from the folder, to `depth`
/// folders down; folders named in `leave` left out
fn files_under(r: &Reader, dir: &str, depth: usize, leave: &dyn Fn(&str) -> bool) -> Vec<(String, Entry)> {
    files_below(r, dir, r.list(dir), depth, leave)
}

/// The same, the folder's own names (`top`) listed already
fn files_below(r: &Reader, dir: &str, top: Vec<Entry>, depth: usize, leave: &dyn Fn(&str) -> bool) -> Vec<(String, Entry)> {
    let mut out = Vec::new();
    let mut top = Some(top);
    let mut stack = vec![(String::new(), 0usize)];
    while let Some((rel, d)) = stack.pop() {
        for e in top.take().unwrap_or_else(|| r.list(&join(dir, &rel))) {
            let p = join(&rel, &e.name);
            if e.dir {
                if d < depth && !leave(&e.name) && !e.name.starts_with('.') {
                    stack.push((p, d + 1));
                }
            } else if !e.name.starts_with('.') {
                out.push((p, e));
            }
        }
    }
    out.sort_by(|a, b| a.0.cmp(&b.0));
    out
}

/// Where each system keeps its BIOS, menu music, and the player's music and
/// video, from the source's top
struct Places {
    bios: &'static [&'static str],
    menu_music: &'static [&'static str],
    music: &'static [&'static str],
    video: &'static [&'static str],
    /// Folders of saves by system (`<dir>/<system>/<game>.srm`)
    saves_by_system: &'static [&'static str],
    /// Folders of saves by the core that wrote them
    saves_by_core: &'static [&'static str],
    /// Its save states' folders, said in "Not copied"
    states: &'static [&'static str],
    /// PPSSPP's memory sticks: folders with its PSP/SAVEDATA in them
    psp: &'static [&'static str],
}

fn places(os: Option<Os>) -> Places {
    const NONE: &[&str] = &[];
    let Some(os) = os else {
        // a card no system's signs name: its games and its bios folder, nothing guessed
        return Places { bios: &["bios"], menu_music: NONE, music: NONE, video: NONE, saves_by_system: NONE, saves_by_core: NONE,
                        states: NONE, psp: NONE };
    };
    match os {
        Os::ArkOS => Places {
            bios: &["bios"], menu_music: &["bgmusic", "roms/bgmusic"], music: NONE,
            video: &["movies", "videos", "roms/movies", "roms/videos"], saves_by_system: NONE, saves_by_core: NONE,
            states: NONE, psp: NONE
        },
        Os::AmberELEC => Places {
            bios: &["bios", "roms/bios"], menu_music: &["bgm", "roms/bgm"], music: NONE, video: &["mplayer", "roms/mplayer"],
            saves_by_system: NONE, saves_by_core: NONE, states: &["savestates", "roms/savestates"], psp: &["gamedata/ppsspp", "roms/gamedata/ppsspp"]
        },
        Os::Rocknix => Places {
            // (roms/music is its menu music and its music player's library both: thousands of songs on a real
            // card, DSBee, 2026-12-21; the player's music)
            bios: &["bios", "roms/bios"], menu_music: NONE, music: &["music", "roms/music"], video: &["mplayer", "roms/mplayer"],
            saves_by_system: NONE, saves_by_core: NONE, states: &["savestates", "roms/savestates"], psp: NONE
        },
        Os::Knulli => Places {
            bios: &["bios", "userdata/bios"], menu_music: &["music", "userdata/music"], music: NONE, video: NONE,
            saves_by_system: &["saves", "userdata/saves"], saves_by_core: NONE, states: NONE, psp: &["saves/ppsspp", "userdata/saves/ppsspp"]
        },
        Os::MinUI => Places {
            bios: &["bios"], menu_music: NONE, music: NONE, video: NONE, saves_by_system: &["saves"], saves_by_core: NONE,
            states: NONE, psp: NONE
        },
        Os::Spruce => Places {
            bios: &["bios"], menu_music: NONE, music: &["roms/media"], video: NONE, saves_by_system: NONE,
            saves_by_core: &["saves/saves"], states: &["saves/states"], psp: NONE
        },
        Os::Onion => Places {
            bios: &["bios"], menu_music: NONE, music: &["media/music"], video: &["media/videos"], saves_by_system: NONE,
            saves_by_core: &["saves/currentprofile/saves"], states: &["saves/currentprofile/states"], psp: NONE
        },
        Os::MuOS => Places {
            bios: &["muos/bios"], menu_music: &["muos/music"], music: NONE, video: NONE, saves_by_system: NONE,
            saves_by_core: &["muos/save/file"], states: &["muos/save/state"], psp: NONE
        },
        Os::TrimUI => Places {
            bios: &["bios"], menu_music: NONE, music: &["roms/music"], video: &["roms/videos"], saves_by_system: NONE,
            saves_by_core: &["retroarch/.retroarch/saves"], states: &["retroarch/.retroarch/states"], psp: NONE
        },
        Os::Anbernic => Places {
            bios: &["bios"], menu_music: NONE, music: &["music"], video: &["video"], saves_by_system: &["saves_ra/roms"],
            saves_by_core: NONE, states: &["states_ra"], psp: NONE
        },
        Os::EsDe => Places {
            bios: &["bios", "retroarch/system"], menu_music: NONE, music: &["music"], video: &["movies"], saves_by_system: NONE,
            saves_by_core: &["retroarch/saves"], states: &["retroarch/states"], psp: NONE
        },
        Os::ZyperOS => Places {
            bios: &["bios"], menu_music: &["menu music"], music: &["music"], video: &["videos"], saves_by_system: NONE,
            saves_by_core: NONE, states: NONE, psp: &["saves"]
        },
    }
}

/// Folders of a games folder that are never a system: the systems' own, and
/// the player's media and the like, which have their places above
const NOT_SYSTEMS: &[&str] = &[
    "bios", "bgmusic", "bgm", "music", "media", "videos", "movies", "mplayer", "themes", "tools", "backup",
    "launchimages", "shutdownimages", "savestates", "screenshots", "bezels", "splash", "downloads", "overlays_priority",
    "ports_scripts", "gamedata", "homebrew", "imageviewer", "update", "build", "apps", "imgs", "saves", "states",
];

/// What a games folder's system folder holds: its games, its art and
/// gamelist, and the saves beside its games
fn system_folder(r: &Reader, dir: &str, shelf: &'static str, plan: &mut Plan, stems: &mut BTreeMap<String, Vec<&'static str>>) {
    let folder = shelf_of(shelf).map_or(shelf, |s| s.folder);
    let exts: BTreeSet<&str> = shelf_of(shelf).map(|s| s.exts.iter().copied().collect()).unwrap_or_default();
    let top = r.list(dir);
    let es = top.iter().any(|e| e.name == "gamelist.xml");
    let folders: Vec<Entry> = top.iter().filter(|e| e.dir).cloned().collect();
    let leave = |n: &str| {
        let low = n.to_lowercase();
        ES_MEDIA.contains(&low.as_str()) || OWN_ART.contains(&low.as_str()) || low == "backup" || low == "ppsspp"
    };
    let mut games = Row { from: dir.to_string(), becomes: format!("Roms/{folder}"), kind: Kind::Game, files: 0, bytes: 0 };
    let mut n64: BTreeMap<String, Vec<(String, Entry)>> = BTreeMap::new();
    let mut files: Vec<String> = Vec::new();
    for (rel, e) in files_below(r, dir, top, 4, &leave) {
        let from = join(dir, &rel);
        let x = ext(&e.name);
        if e.name.eq_ignore_ascii_case("gamelist.xml") && !rel.contains('/') {
            plan.items.push(item(Kind::Gamelist, &from, &format!("Roms/{folder}/gamelist.xml"), &e, None, shelf));
        } else if is_state(&e.name) {
            plan.skipped.push(Skip { path: from, reason: STATES.into(), files: 1, to: None });
        } else if shelf == "N64" && N64_PARTS.contains(&x.as_str()) {
            n64.entry(stem(&e.name).to_string()).or_default().push((from, e));
        } else if is_save(&x, shelf) {
            let to = format!("Saves/{folder}/{}.{}", stem(&e.name), save_ext(&x));
            plan.items.push(item(Kind::Save, &from, &to, &e, None, shelf));
        } else if exts.contains(x.as_str()) || companion(&x) {
            stems.entry(stem(&e.name).to_lowercase()).or_default().push(shelf);
            games.files += u32::from(!companion(&x) || exts.contains(x.as_str()));
            games.bytes += e.bytes;
            files.push(rel.clone());
            plan.items.push(item(Kind::Game, &from, &format!("Roms/{folder}/{rel}"), &e, None, shelf));
        }
    }
    for (s, parts) in n64 {
        let (first, e) = &parts[0];
        let names = parts.iter().map(|(p, _)| p.clone()).collect();
        let newest = parts.iter().map(|(_, e)| e.modified).max().unwrap_or(0);
        let mut it = item(Kind::Save, first, &format!("Saves/{folder}/{s}.srm"), e, Some(Convert::N64 { parts: names }), shelf);
        it.bytes = 0x48800;
        it.modified = newest;
        plan.items.push(it);
    }
    // art, only its games': EmulationStation's as its gamelist names it, or by the games' names where there's no list;
    // the others' one picture a game
    let mut media: Vec<(String, Entry)> = Vec::new();
    for e in folders {
        let low = e.name.to_lowercase();
        let sub = join(dir, &e.name);
        if ES_MEDIA.contains(&low.as_str()) {
            media.extend(files_under(r, &sub, 3, &|_| false).into_iter().map(|(rel, f)| (format!("{}/{rel}", e.name), f)));
        } else if OWN_ART.contains(&low.as_str()) {
            own_art(r, &sub, folder, shelf, &files, plan);
        } else if low == "backup" && shelf == "NDS" {
            // DraStic's saves (ArkOS's nds/backup): ZyperOS's DSperate takes .dsv over on its first start
            for (_, f) in files_under(r, &sub, 0, &|_| false).into_iter().filter(|(_, f)| ext(&f.name) == "dsv") {
                plan.items.push(item(Kind::Save, &join(&sub, &f.name), &format!("Saves/{folder}/{}", f.name), &f, None, shelf));
            }
        } else if low == "ppsspp" && shelf == "PSP" {
            // ArkOS's and dArkOS's PPSSPP keeps its memory stick in the PSP games' folder
            psp_saves(r, &sub, plan);
        }
    }
    if !media.is_empty() {
        let entries = if !es { Vec::new() } else { match r.read(&join(dir, "gamelist.xml")) {
            Ok(b) => crate::esmedia::parse(&String::from_utf8_lossy(&b)).unwrap_or_default(),
            Err(e) => {
                log_line!("the game list in {dir}: {e}");
                Vec::new()
            }
        } };
        let rels: Vec<String> = media.iter().map(|m| m.0.clone()).collect();
        let keep = crate::esmedia::games_files(&entries, &files, &rels);
        let mut left: BTreeMap<String, u32> = BTreeMap::new();
        for (rel, f) in media {
            if keep.contains(&rel) {
                plan.items.push(Item { unlisted: !es, ..item(Kind::Art, &join(dir, &rel), &format!("Roms/{folder}/{rel}"), &f, None, shelf) });
            } else {
                *left.entry(join(dir, rel.rsplit_once('/').map_or("", |(d, _)| d))).or_default() += 1;
            }
        }
        plan.skipped.extend(left.into_iter().map(|(path, files)| Skip { path, reason: NO_GAME.into(), files, to: None }));
    }
    if games.files > 0 {
        plan.rows.push(games);
    }
}

/// MinUI's .res, NextUI's .media and Imgs: one picture a game, named for it
/// ("Game.gba.png" or "Game.png"), to Roms/<shelf>/.media/<game>.png
/// (`games`: the games' files' paths, a picture named for one or for its folder)
fn own_art(r: &Reader, dir: &str, folder: &str, shelf: &'static str, games: &[String], plan: &mut Plan) {
    let names: BTreeSet<String> = games.iter().flat_map(|g| {
        let mut parts = g.split('/').map(str::to_lowercase).collect::<Vec<_>>();
        let file = parts.pop().unwrap_or_default();
        parts.push(stem(&file).to_string());
        parts
    }).collect();
    let mut left = 0;
    for (rel, f) in files_under(r, dir, 0, &|_| false) {
        let x = ext(&f.name);
        if !matches!(x.as_str(), "png" | "jpg" | "jpeg") {
            continue;
        }
        let mut name = stem(&f.name).to_string();
        // "Game.gba.png": the game's own name, its type left off
        if shelf_of(shelf).is_some_and(|s| s.exts.contains(&ext(&name).as_str())) {
            name = stem(&name).to_string();
        }
        if !names.contains(&name.to_lowercase()) {
            left += 1;
            continue;
        }
        let convert = (x != "png").then_some(Convert::Png);
        plan.items.push(item(Kind::Art, &join(dir, &rel), &format!("Roms/{folder}/.media/{name}.png"), &f, convert, shelf));
    }
    if left > 0 {
        plan.skipped.push(Skip { path: dir.to_string(), reason: NO_GAME.into(), files: left, to: None });
    }
}

/// Files that come with a game's own: a disc sheet's tracks, a game's
/// patches and the like
fn companion(x: &str) -> bool {
    matches!(x, "bin" | "img" | "sub" | "wav" | "ogg" | "mp3" | "iso" | "ccd" | "cue" | "m3u" | "ips" | "bps" | "ups" | "msu" | "pcm")
}

/// ZyperOS's name for a save's type: MinUI's .sav is a battery save's same
/// bytes (.srm); the others keep theirs
fn save_ext(x: &str) -> &str {
    if x == "sav" {
        "srm"
    } else {
        x
    }
}

fn item(kind: Kind, from: &str, to: &str, e: &Entry, convert: Option<Convert>, shelf: &'static str) -> Item {
    Item { kind, from: from.to_string(), to: to.to_string(), bytes: e.bytes, modified: e.modified, convert, shelf: Some(shelf.to_string()), whole: None, holds: None, unlisted: false }
}

/// A folder of plain files (BIOS, music, video) to one on the card, its
/// folders kept
fn plain(r: &Reader, dir: &str, to: &str, kind: Kind, plan: &mut Plan, flatten_tags: bool) {
    let mut row = Row { from: dir.to_string(), becomes: to.to_string(), kind, files: 0, bytes: 0 };
    for (rel, e) in files_under(r, dir, 4, &|_| false) {
        // MinUI's Bios/<TAG>/x: ZyperOS's Bios is flat
        let rel_to = if flatten_tags { e.name.clone() } else { rel.clone() };
        row.files += 1;
        row.bytes += e.bytes;
        plan.items.push(Item {
            kind,
            from: join(dir, &rel),
            to: format!("{to}/{rel_to}"),
            bytes: e.bytes,
            modified: e.modified,
            convert: None,
            shelf: None,
            whole: None,
            holds: None,
            unlisted: false,
        });
    }
    if row.files > 0 {
        plan.rows.push(row);
    }
}

/// The plan for the source `r`, from system `os` (None: a card no system's
/// signs name), its games in `games` (otheros.rs's Detection.games, from
/// the source's top; "" for its top)
pub fn plan(r: &Reader, os: Option<Os>, games: &str) -> Plan {
    r.ahead();
    let mut plan = Plan::default();
    let mut stems: BTreeMap<String, Vec<&'static str>> = BTreeMap::new();
    let p = places(os);
    let games = games.trim_matches('/');
    // the games, system folder by system folder
    for e in r.list(games).into_iter().filter(|e| e.dir && !e.name.starts_with('.')) {
        let low = e.name.to_lowercase();
        let dir = join(games, &e.name);
        if low == "ports" {
            plan.skipped.push(Skip { path: dir, reason: "Ports: add them again with + PortMaster".into(), files: 0, to: None });
            continue;
        }
        if NOT_SYSTEMS.contains(&low.as_str()) {
            continue;
        }
        match shelf_for(&e.name) {
            Some(shelf) => system_folder(r, &dir, shelf, &mut plan, &mut stems),
            // (named, its files not counted: one of these can hold most of a source's files, and none comes over. An
            // EasyRPG folder on a real Knulli backup had 55,000 of the first 70,000, minutes of a network share's time)
            None if is_empty(&r.list(&dir)) => {}
            None => plan.skipped.push(Skip { path: dir, reason: NO_SYSTEM.into(), files: 0, to: None }),
        }
    }
    let first = |list: &[&str]| list.iter().find_map(|d| find(r, d));
    if let Some(d) = first(p.bios) {
        plain(r, &d, "Bios", Kind::Bios, &mut plan, os == Some(Os::MinUI));
        memory_cards(r, &mut plan, "Bios/dc/vmu_save_A1.bin");
    }
    let menu_music = first(p.menu_music);
    if let Some(d) = &menu_music {
        plain(r, d, "Menu Music", Kind::MenuMusic, &mut plan, false);
    }
    // the system's own folders, and one of the player's at the top (no two of `dirs` are the same: a set)
    let with_top = |dirs: &[&str], top: &str| -> BTreeSet<String> {
        dirs.iter().chain([&top]).filter_map(|d| find(r, d)).filter(|d| Some(d) != menu_music.as_ref()).collect()
    };
    for d in with_top(p.music, "music") {
        plain(r, &d, "Music", Kind::Music, &mut plan, false);
    }
    if let Some(d) = find(r, "audiobooks") {
        plain(r, &d, "Audiobooks", Kind::Audiobook, &mut plan, false);
    }
    for d in with_top(p.video, "videos") {
        plain(r, &d, "Videos", Kind::Video, &mut plan, false);
    }
    // saves in folders of their own
    for d in p.saves_by_system.iter().filter_map(|d| find(r, d)) {
        for sys in r.list(&d).into_iter().filter(|e| e.dir) {
            let Some(shelf) = shelf_for(&sys.name) else { continue };
            let folder = shelf_of(shelf).map_or(shelf, |s| s.folder);
            let sub = join(&d, &sys.name);
            for (_, f) in files_under(r, &sub, 0, &|_| false) {
                save_by_name(&sub, &f, shelf, folder, os, &mut plan);
            }
        }
    }
    for d in p.saves_by_core.iter().filter_map(|d| find(r, d)) {
        for core in r.list(&d).into_iter().filter(|e| e.dir) {
            let sub = join(&d, &core.name);
            for (_, f) in files_under(r, &sub, 0, &|_| false) {
                if !SAVES.contains(&ext(&f.name).as_str()) {
                    continue;
                }
                // the core's folder names no system: the game the save is named for does
                let mut s = stem(&f.name).to_lowercase();
                if !stems.contains_key(&s) {
                    s = stem(&s).to_string();
                }
                match stems.get(&s).map(|v| v.iter().collect::<BTreeSet<_>>()) {
                    Some(set) if set.len() == 1 => {
                        let shelf = **set.iter().next().unwrap();
                        let folder = shelf_of(shelf).map_or(shelf, |s| s.folder);
                        save_by_name(&sub, &f, shelf, folder, os, &mut plan);
                    }
                    Some(_) => plan.skipped.push(Skip {
                        path: join(&sub, &f.name),
                        reason: "Games on more than one system have this name".into(),
                        files: 1,
                        to: None,
                    }),
                    // a PlayStation memory card no game is named for: to the card every game has (ps_cards)
                    None if is_ps_card(&f.name) => save_by_name(&sub, &f, "PS1", "PlayStation", os, &mut plan),
                    None => plan.skipped.push(Skip { path: join(&sub, &f.name), reason: "No game for this save".into(), files: 1, to: None }),
                }
            }
        }
    }
    if os == Some(Os::ZyperOS) {
        zyperos_saves(r, &stems, &mut plan);
        handhelds(r, &mut plan);
    }
    for d in p.psp.iter().filter_map(|d| find(r, d)) {
        psp_saves(r, &d, &mut plan);
    }
    for d in p.states.iter().filter_map(|d| find(r, d)) {
        let n = files_under(r, &d, 3, &|_| false).len() as u32;
        if n > 0 {
            plan.skipped.push(Skip { path: d, reason: STATES.into(), files: n, to: None });
        }
    }
    // MinUI's and NextUI's save states, a folder a core (.userdata/shared/GBA-gpsp) among its settings
    if let Some(d) = find(r, ".userdata/shared").filter(|_| os == Some(Os::MinUI)) {
        for core in r.list(&d).into_iter().filter(|e| e.dir && !e.name.starts_with('.')) {
            let sub = join(&d, &core.name);
            let n = r.list(&sub).iter().filter(|f| !f.dir && is_state(&f.name)).count() as u32;
            if n > 0 {
                plan.skipped.push(Skip { path: sub, reason: STATES.into(), files: n, to: None });
            }
        }
    }
    if os == Some(Os::ArkOS) {
        plan.skipped.push(Skip {
            path: "Collections".into(),
            reason: "ArkOS keeps its collections on its system partition, which cannot be read".into(),
            files: 0,
            to: None,
        });
    }
    if matches!(os, Some(Os::MinUI | Os::ZyperOS)) {
        collections(r, &mut plan);
    }
    // DuckStation's memory cards, in its own folder (ROCKNIX's and AmberELEC's standalone DuckStation, on the
    // system's ext4 partition; likely, not yet seen on a real card)
    for d in [".config/duckstation/memcards"].iter().filter_map(|d| find(r, d)) {
        for f in r.list(&d).into_iter().filter(|f| !f.dir && is_ps_card(&f.name)) {
            save_by_name(&d, &f, "PS1", "PlayStation", os, &mut plan);
        }
    }
    ps_cards(r, &stems, &mut plan);
    unused(r, games, &p, &mut plan);
    // the same file named twice (gb and gbh both on Game Boy, fbneo and mame both Arcade): the first kept, the
    // others one line a folder
    let mut seen = BTreeSet::new();
    let mut doubles: BTreeMap<(String, String), u32> = BTreeMap::new();
    let parent = |p: &str| p.rsplit_once('/').map_or(String::new(), |(d, _)| d.to_string());
    plan.items.retain(|i| {
        // (the accounts are rows of the settings' database, not a file of their own)
        // (and every Dreamcast memory card goes into the card's one)
        let fresh = matches!(i.kind, Kind::Accounts | Kind::Vmu | Kind::PsCard) || seen.insert(i.to.to_lowercase());
        if !fresh {
            *doubles.entry((parent(&i.from), parent(&i.to))).or_default() += 1;
        }
        fresh
    });
    plan.skipped.extend(doubles.into_iter().map(|((from, to), files)| Skip {
        path: from,
        reason: SAME_NAMES.into(),
        files,
        to: Some(to),
    }));
    // save states beside the games: one line a folder
    let mut states: BTreeMap<String, u32> = BTreeMap::new();
    plan.skipped.retain(|s| {
        if s.reason == STATES && is_state(&s.path) {
            *states.entry(s.path.rsplit_once('/').map_or("", |(d, _)| d).to_string()).or_default() += 1;
            return false;
        }
        true
    });
    plan.skipped.extend(states.into_iter().map(|(path, files)| Skip { path, reason: STATES.into(), files, to: None }));
    // (a save that is a folder, a PSP one, counted once)
    let wholes: BTreeSet<&str> = plan.items.iter().filter(|i| i.kind == Kind::Save).filter_map(|i| i.whole.as_deref()).collect();
    let saves = (plan.items.iter().filter(|i| i.kind == Kind::Save && i.whole.is_none() && !i.to.ends_with(".rtc")).count() + wholes.len()) as u32;
    if saves > 0 {
        let bytes = plan.items.iter().filter(|i| i.kind == Kind::Save).map(|i| i.bytes).sum();
        plan.rows.push(Row { from: "Saves".into(), becomes: "Saves".into(), kind: Kind::Save, files: saves, bytes });
    }
    plan
}

/// The folders at the source's top that nothing is read from: named, their files not counted, as a folder of no
/// system's games is. Not the games folder nor a place this system keeps something (it can be empty), nor the
/// computers' own folders
fn unused(r: &Reader, games: &str, p: &Places, plan: &mut Plan) {
    const COMPUTERS: &[&str] = &["system volume information", "$recycle.bin", "recycler", "lost+found", "lost.dir", "found.000"];
    let top = |path: &str| path.split('/').next().unwrap_or_default().to_lowercase();
    let mut used: BTreeSet<String> = COMPUTERS.iter().map(|d| d.to_string()).collect();
    used.insert(top(games));
    for places in [p.bios, p.menu_music, p.music, p.video, p.saves_by_system, p.saves_by_core, p.states, p.psp] {
        used.extend(places.iter().map(|d| top(d)));
    }
    used.extend(["music", "videos", "audiobooks"].map(String::from));
    used.extend(plan.items.iter().map(|i| top(&i.from)));
    used.extend(plan.skipped.iter().map(|s| top(&s.path)));
    for e in r.list("").into_iter().filter(|e| e.dir && !e.name.starts_with('.') && !used.contains(&e.name.to_lowercase())) {
        // (a source whose games are at its top: a system's empty folder is no folder to name, as in plan)
        if !is_empty(&r.list(&e.name)) {
            plan.skipped.push(Skip { path: e.name, reason: UNUSED.into(), files: 0, to: None });
        }
    }
}

/// A save in a folder of saves, to Saves/<shelf>/<game>.<type>: MinUI's
/// "Game.gba.sav" is Game.srm; NextUI's compressed .srm unpacked
fn save_by_name(dir: &str, f: &Entry, shelf: &'static str, folder: &str, os: Option<Os>, plan: &mut Plan) {
    let x = ext(&f.name);
    if is_state(&f.name) || !is_save(&x, shelf) {
        return;
    }
    let mut name = stem(&f.name).to_string();
    if shelf_of(shelf).is_some_and(|s| s.exts.contains(&ext(&name).as_str())) {
        name = stem(&name).to_string();
    }
    let convert = (os == Some(Os::MinUI) && x == "srm").then_some(Convert::Rzip);
    let to = format!("Saves/{folder}/{name}.{}", save_ext(&x));
    plan.items.push(Item {
        kind: Kind::Save,
        from: join(dir, &f.name),
        to,
        bytes: f.bytes,
        modified: f.modified,
        convert,
        shelf: Some(shelf.to_string()),
        whole: None,
        holds: None,
        unlisted: false,
    });
}

/// A ZyperOS card's battery saves and save states, each to the same place on the new card (the same handheld's
/// emulators wrote them): Saves/<game>.<type> and Saves/<its system>/<game>.<type> (src/syncd.c's
/// syncd_save_dir), with their clocks (.rtc); the states in .userdata/shared/.zyperos/<its system>/, each slot
/// with its picture (src/gamedel.c), not the one Undo keeps. Their backups (.bak) stay on the old card
/// A Flycast memory card's name: vmu_save_<port A-D><slot 1-2>.bin
fn is_vmu(name: &str) -> bool {
    let n = name.to_ascii_lowercase();
    n.strip_prefix("vmu_save_").and_then(|r| r.strip_suffix(".bin")).is_some_and(|p| {
        let b = p.as_bytes();
        b.len() == 2 && (b'a'..=b'd').contains(&b[0]) && (b'1'..=b'2').contains(&b[1])
    })
}

/// The Dreamcast memory cards among the BIOS just planned (Knulli's in bios/, RetroArch's Flycast's in bios/dc/,
/// a ZyperOS card's in Bios/dc/), each made one to merge into the card's `to` (vmu.rs), A1 first: one with no
/// saves left out, one that can't be read said so
fn memory_cards(r: &Reader, plan: &mut Plan, to: &str) {
    let base = |p: &str| p.rsplit('/').next().unwrap_or(p).to_string();
    let mut cards: Vec<Item> = Vec::new();
    plan.items.retain(|i| {
        if i.kind == Kind::Bios && is_vmu(&base(&i.from)) {
            cards.push(i.clone());
            return false;
        }
        true
    });
    cards.sort_by_key(|i| base(&i.from).to_ascii_lowercase());
    for i in cards {
        memory_card(r, plan, i, to);
    }
}

/// One Dreamcast memory card, to merge into the card's `to`, with the saves it holds: one with none left out,
/// one that can't be read said so
fn memory_card(r: &Reader, plan: &mut Plan, mut i: Item, to: &str) {
    match r.read(&i.from).and_then(|b| crate::vmu::image(&b)).and_then(|img| crate::vmu::saves(&img)) {
        Ok(s) if s.is_empty() => {}
        Ok(s) => {
            i.kind = Kind::Vmu;
            i.to = to.to_string();
            i.holds = Some(s.len() as u32);
            plan.items.push(i);
        }
        Err(e) => plan.skipped.push(Skip { path: i.from, reason: e, files: 1, to: None }),
    }
}

/// A PlayStation memory card's file: .mcd (PCSX ReARMed's, DuckStation's) or .mcr
fn is_ps_card(name: &str) -> bool {
    matches!(ext(name).as_str(), "mcd" | "mcr")
}

/// The PlayStation memory cards among the saves planned: one named for a game's file (DuckStation's
/// <game>_1.mcd too) becomes that game's own, slot 1, <game>.srm (the same 128 KB: psmc.rs); the others are
/// merged into slot 2's, Saves/pcsx-card2.mcd. One with no saves is left out, one not as the emulators keep
/// them (a DexDrive .gme) said so.
fn ps_cards(r: &Reader, stems: &BTreeMap<String, Vec<&'static str>>, plan: &mut Plan) {
    let ps = |it: &Item| it.kind == Kind::Save && is_ps_card(&it.to) && it.shelf.as_deref().is_none_or(|s| s == "PS1");
    let (cards, rest): (Vec<Item>, Vec<Item>) = std::mem::take(&mut plan.items).into_iter().partition(ps);
    plan.items = rest;
    let ours = |s: &str| stems.get(&s.to_lowercase()).is_some_and(|v| v.contains(&"PS1"));
    for mut it in cards {
        let held = r.read(&it.from).and_then(|b| crate::psmc::image(&b)).and_then(|img| crate::psmc::saves(&img));
        let held = match held {
            Ok(h) => h,
            Err(e) => {
                plan.skipped.push(Skip { path: it.from, reason: e, files: 1, to: None });
                continue;
            }
        };
        let base = it.from.rsplit('/').next().unwrap_or(&it.from);
        let mut game = stem(base).to_string();
        if !ours(&game) {
            // DuckStation's: the card's slot after the game's name
            if let Some(g) = game.strip_suffix("_1").or_else(|| game.strip_suffix("_2")).filter(|g| ours(g)) {
                game = g.to_string();
            }
        }
        if ours(&game) {
            it.to = format!("Saves/PlayStation/{game}.srm");
            it.shelf = Some("PS1".into());
            plan.items.push(it);
        } else if !held.is_empty() {
            it.kind = Kind::PsCard;
            it.to = "Saves/pcsx-card2.mcd".into();
            it.holds = Some(held.len() as u32);
            plan.items.push(it);
        }
    }
}

fn zyperos_saves(r: &Reader, stems: &BTreeMap<String, Vec<&'static str>>, plan: &mut Plan) {
    const BATTERY: [&str; 4] = ["srm", "sav", "dsv", "rtc"];
    let one = |shelf: Option<&'static str>, from: String, f: &Entry, kind: Kind, plan: &mut Plan| {
        plan.items.push(Item {
            kind,
            to: from.clone(),
            from,
            bytes: f.bytes,
            modified: f.modified,
            convert: None,
            shelf: shelf.map(str::to_string),
            whole: None,
            holds: None,
            unlisted: false,
        });
    };
    if let Some(saves) = find(r, "saves") {
        for e in r.list(&saves) {
            let from = join(&saves, &e.name);
            if !e.dir {
                // the card every PlayStation game has in slot 2 (psmc.rs), merged into the new card's (ps_cards)
                if e.name.eq_ignore_ascii_case("pcsx-card2.mcd") {
                    one(Some("PS1"), from, &e, Kind::Save, plan);
                    continue;
                }
                if BATTERY.contains(&ext(&e.name).as_str()) {
                    // flat: the game it is named for says its system, where only one has that name
                    let shelf = stems.get(&stem(&e.name).to_lowercase()).filter(|v| v.iter().collect::<BTreeSet<_>>().len() == 1).map(|v| v[0]);
                    one(shelf, from, &e, Kind::Save, plan);
                }
                continue;
            }
            // the standalone Flycast's memory card (config/systems.cfg), to its place
            if e.name == "flycast" {
                let mut cards: Vec<Entry> = r.list(&from).into_iter().filter(|f| !f.dir && is_vmu(&f.name)).collect();
                cards.sort_by_key(|f| f.name.to_ascii_lowercase());
                for f in cards {
                    let it = Item { kind: Kind::Vmu, from: join(&from, &f.name), to: String::new(), bytes: f.bytes, modified: f.modified,
                                    convert: None, shelf: None, whole: None, holds: None, unlisted: false };
                    memory_card(r, plan, it, "Saves/flycast/vmu_save_A1.bin");
                }
                continue;
            }
            let Some(shelf) = shelf_for(&e.name) else { continue };
            for (_, f) in files_under(r, &from, 0, &|_| false).into_iter().filter(|(_, f)| BATTERY.contains(&ext(&f.name).as_str())) {
                one(Some(shelf), join(&from, &f.name), &f, Kind::Save, plan);
            }
        }
    }
    let Some(states) = find(r, crate::cardinfo::STATES) else { return };
    // the library: per card, made to go with the card's games to another handheld (src/db.h, DB_LIBRARY)
    if let Some(e) = r.list(&states).into_iter().find(|e| !e.dir && e.name == "library.db") {
        let from = join(&states, &e.name);
        one(None, from, &e, Kind::Library, plan);
    }
    for sys in r.list(&states).into_iter().filter(|e| e.dir) {
        let Some(shelf) = shelf_for(&sys.name) else { continue };
        let sub = join(&states, &sys.name);
        let files = files_under(r, &sub, 0, &|_| false);
        let pictures: BTreeMap<&str, &Entry> = files.iter().map(|(_, f)| (f.name.as_str(), f)).collect();
        for (_, f) in files.iter().filter(|(_, f)| f.name.ends_with(".state") && !f.name.ends_with(".undo.state")) {
            one(Some(shelf), join(&sub, &f.name), f, Kind::State, plan);
            let pic = crate::cardinfo::picture_of(&f.name).unwrap_or_default();
            if let Some(p) = pictures.get(pic.as_str()) {
                one(Some(shelf), join(&sub, &pic), p, Kind::State, plan);
            }
        }
    }
}

/// A ZyperOS card's handhelds' own: each .userdata/<handheld>/ (the card's are in shared/) to the same folder
fn handhelds(r: &Reader, plan: &mut Plan) {
    let Some(ud) = find(r, ".userdata") else { return };
    for dev in r.list(&ud).into_iter().filter(|e| e.dir && e.name != "shared" && !e.name.starts_with('.')) {
        let dir = join(&ud, &dev.name);
        let files = r.list(&dir);
        let one = |kind: Kind, from: String, e: &Entry, plan: &mut Plan| {
            plan.items.push(Item { kind, to: from.clone(), from, bytes: e.bytes, modified: e.modified, convert: None, shelf: None, whole: None, holds: None, unlisted: false });
        };
        let Some(db) = files.iter().find(|e| !e.dir && e.name == "zyperos.db") else { continue };
        let from = join(&dir, &db.name);
        one(Kind::Settings, from.clone(), db, plan);
        for f in files.iter().filter(|e| !e.dir && ["language", "boot-theme", "boot-brightness", "boot.env"].contains(&e.name.as_str())) {
            one(Kind::Settings, join(&dir, &f.name), f, plan);
        }
        match has_accounts(r, &from) {
            Ok(true) => one(Kind::Accounts, from, db, plan),
            Ok(false) => {}
            Err(e) => plan.skipped.push(Skip { path: from, reason: format!("The accounts cannot be read: {e}"), files: 1, to: None }),
        }
        if let Some(w) = find(r, &join(&dir, "wifi/wpa_supplicant.conf")) {
            if let Some(e) = r.list(&join(&dir, "wifi")).into_iter().find(|e| e.name == "wpa_supplicant.conf") {
                one(Kind::Wifi, w, &e, plan);
            }
        }
    }
}

/// Whether the handheld's database `db` holds an account (migcopy.rs's ACCOUNTS), read from a copy
fn has_accounts(r: &Reader, db: &str) -> Result<bool, String> {
    let at = std::env::temp_dir().join(format!("zyperos-migplan-{}", std::process::id()));
    let copy = crate::migcopy::db_copy(r, db, &at)?;
    let n = rusqlite::Connection::open_with_flags(&copy, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY).and_then(|c| {
        c.query_row(&format!("SELECT count(*) FROM settings WHERE {} AND value != ''", crate::migcopy::ACCOUNTS), [], |row| row.get::<_, i64>(0))
    });
    std::fs::remove_dir_all(&at).map_err(|e| format!("{}: {e}", at.display()))?;
    Ok(n.map_err(|e| e.to_string())? > 0)
}

/// The PSP saves on a PPSSPP memory stick `stick` (its PSP/SAVEDATA/<a game's id>/...), to ZyperOS's, where
/// PPSSPP's memory stick is the save folder the core is given, Saves/ (src/launch_screen.c's --save; libretro.cpp's
/// memStickDirectory): each save a folder, coming over whole or not at all (Item.whole, migcopy.rs)
fn psp_saves(r: &Reader, stick: &str, plan: &mut Plan) {
    let Some(sd) = find(r, &join(stick, "PSP/SAVEDATA")) else { return };
    for save in r.list(&sd).into_iter().filter(|e| e.dir && !e.name.starts_with('.')) {
        let whole = format!("Saves/PSP/SAVEDATA/{}", save.name);
        let sub = join(&sd, &save.name);
        for (rel, f) in files_under(r, &sub, 2, &|_| false) {
            plan.items.push(Item {
                kind: Kind::Save,
                from: join(&sub, &rel),
                to: format!("{whole}/{rel}"),
                bytes: f.bytes,
                modified: f.modified,
                convert: None,
                shelf: Some("PSP".to_string()),
                whole: Some(whole.clone()),
                holds: None,
                unlisted: false,
            });
        }
    }
}

/// MinUI's, NextUI's and ZyperOS's Collections/*.txt, their lines rewritten when copied
fn collections(r: &Reader, plan: &mut Plan) {
    let Some(d) = find(r, "collections") else { return };
    for (_, f) in files_under(r, &d, 0, &|_| false).into_iter().filter(|(_, f)| ext(&f.name) == "txt") {
        plan.items.push(Item {
            kind: Kind::Collection,
            from: join(&d, &f.name),
            to: format!("Collections/{}", f.name),
            bytes: f.bytes,
            modified: f.modified,
            convert: Some(Convert::Lines),
            shelf: None,
            whole: None,
            holds: None,
            unlisted: false,
        });
    }
}

/// A collection's line on the old card, on the new one: "/Roms/Game Boy
/// Advance (GBA)/Golden Sun.gba" is "/Roms/Game Boy Advance/Golden Sun.gba".
/// A line of no game (empty, or # and a note) as it is
pub fn collection_line(line: &str) -> String {
    let t = line.trim_end_matches('\r');
    let path = t.replace('\\', "/");
    let rest = path.trim_start_matches('/');
    let rest = rest.strip_prefix("Roms/").or_else(|| rest.strip_prefix("roms/")).unwrap_or(rest);
    if t.trim().is_empty() || t.starts_with('#') {
        return t.to_string();
    }
    let Some((sys, game)) = rest.split_once('/') else { return t.to_string() };
    match shelf_for(sys).and_then(shelf_of) {
        Some(s) => format!("/Roms/{}/{game}", s.folder),
        None => t.to_string(),
    }
}

/// A NextUI save compressed with rzip ("#RZIPv" first), unpacked; any other
/// as it is
pub fn unrzip(data: &[u8]) -> Result<Vec<u8>, String> {
    // NextUI's rzip (libretro's): "#RZIPv", version, "#", chunk size u32, total size u64, then
    // chunks of a u32 length and zlib data
    if data.len() < 20 || &data[..6] != b"#RZIPv" {
        return Ok(data.to_vec());
    }
    let total = u64::from_le_bytes(data[12..20].try_into().unwrap()) as usize;
    let mut out = Vec::with_capacity(total);
    let mut at = 20;
    while at + 4 <= data.len() && out.len() < total {
        let n = u32::from_le_bytes(data[at..at + 4].try_into().unwrap()) as usize;
        at += 4;
        let chunk = data.get(at..at + n).ok_or("A compressed save is cut short")?;
        let mut d = flate2::read::ZlibDecoder::new(chunk);
        std::io::Read::read_to_end(&mut d, &mut out).map_err(|e| format!("A compressed save: {e}"))?;
        at += n;
    }
    if out.len() != total {
        return Err("A compressed save is cut short".into());
    }
    Ok(out)
}

/// The standalone N64 emulators' saves of one game, joined as the libretro
/// cores (parallel_n64, mupen64plus_next) keep them in one .srm: EEPROM at
/// 0, the four Controller Paks from 0x800, SRAM at 0x20800, FlashRAM at
/// 0x28800, 0x48800 bytes in all, the rest 0xFF
pub fn n64_join(parts: &[(&str, &[u8])]) -> Vec<u8> {
    let mut out = vec![0xFFu8; 0x48800];
    for (x, data) in parts {
        let (at, len) = match *x {
            "eep" => (0, 0x800),
            "mpk" => (0x800, 0x20000),
            "sra" => (0x20800, 0x8000),
            "fla" => (0x28800, 0x20000),
            _ => continue,
        };
        let n = data.len().min(len);
        out[at..at + n].copy_from_slice(&data[..n]);
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::migsource::Source;
    use std::path::PathBuf;

    fn tree(name: &str, files: &[(&str, &[u8])]) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-migplan-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        for (p, data) in files {
            let at = d.join(p);
            std::fs::create_dir_all(at.parent().unwrap()).unwrap();
            std::fs::write(at, data).unwrap();
        }
        d
    }

    fn to_of(p: &Plan, from: &str) -> Option<String> {
        p.items.iter().find(|i| i.from == from).map(|i| i.to.clone())
    }

    #[test]
    fn an_arkos_card() {
        let d = tree("arkos", &[
            ("gba/Golden Sun (USA).gba", b"g"), ("gba/Golden Sun (USA).srm", b"s"), ("gba/Golden Sun (USA).state1", b"x"),
            ("gba/gamelist.xml", b"<gameList/>"), ("gba/images/Golden Sun (USA)-image.png", b"p"),
            ("gbah/Golden Sun (USA).gba", b"g"), ("snes-hacks/Hack.sfc", b"h"), ("psx/Game/Game.cue", b"c"),
            ("psx/Game/Game (Track 1).bin", b"b"), ("bgmusic/song.mp3", b"m"), ("bios/scph1001.bin", b"b"),
            ("movies/clip.mp4", b"v"), ("ports/Celeste.sh", b"p"), ("odd/x.foo", b"f"), ("themes/t/x.xml", b"t"),
            ("nds/backup/Pokemon.dsv", b"d"), ("nds/Pokemon.nds", b"n"),
        ]);
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let p = plan(&r, Some(Os::ArkOS), "");
        assert_eq!(to_of(&p, "gba/Golden Sun (USA).gba").as_deref(), Some("Roms/Game Boy Advance/Golden Sun (USA).gba"));
        assert_eq!(to_of(&p, "gba/Golden Sun (USA).srm").as_deref(), Some("Saves/Game Boy Advance/Golden Sun (USA).srm"));
        assert_eq!(to_of(&p, "gba/gamelist.xml").as_deref(), Some("Roms/Game Boy Advance/gamelist.xml"));
        assert_eq!(to_of(&p, "gba/images/Golden Sun (USA)-image.png").as_deref(), Some("Roms/Game Boy Advance/images/Golden Sun (USA)-image.png"));
        assert_eq!(to_of(&p, "snes-hacks/Hack.sfc").as_deref(), Some("Roms/SNES/Hack.sfc"));
        assert_eq!(to_of(&p, "psx/Game/Game (Track 1).bin").as_deref(), Some("Roms/PlayStation/Game/Game (Track 1).bin"));
        assert_eq!(to_of(&p, "bgmusic/song.mp3").as_deref(), Some("Menu Music/song.mp3"));
        assert_eq!(to_of(&p, "bios/scph1001.bin").as_deref(), Some("Bios/scph1001.bin"));
        assert_eq!(to_of(&p, "movies/clip.mp4").as_deref(), Some("Videos/clip.mp4"));
        assert_eq!(to_of(&p, "nds/backup/Pokemon.dsv").as_deref(), Some("Saves/Nintendo DS/Pokemon.dsv"));
        // the handheld variant's copy is the same game: kept once
        assert!(to_of(&p, "gbah/Golden Sun (USA).gba").is_none());
        let why = |path: &str| p.skipped.iter().find(|s| s.path == path).map(|s| s.reason.clone());
        assert_eq!(why("gba").as_deref(), Some(STATES));
        assert!(why("ports").unwrap().contains("PortMaster"));
        assert!(why("odd").unwrap().contains("no system"));
        assert!(why("Collections").is_some());
        assert!(!p.items.iter().any(|i| i.from.starts_with("themes")));
        let row = p.rows.iter().find(|r| r.from == "gba").unwrap();
        assert_eq!((row.becomes.as_str(), row.files), ("Roms/Game Boy Advance", 1));
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// A system ZyperOS has none for, and the ports: named, their folders never listed
    #[test]
    fn folders_that_stay_are_not_listed() {
        let d = tree("stay", &[("roms/easyrpg/Theia.easyrpg/Map0001.lmu", b"m"), ("roms/ports/Doom/doom.wad", b"w"), ("roms/snes/A.sfc", b"a"),
            ("roms/x1/_info.txt", b"i")]);
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let n = std::rc::Rc::new(std::cell::Cell::new(0));
        let seen = n.clone();
        let p = crate::migsource::counting(move |k| seen.set(k), || plan(&r, Some(Os::Knulli), "roms"));
        assert_eq!(n.get(), 2, "the one game, and the note in the folder with no game; none of easyrpg's own folders");
        assert_eq!(p.items.len(), 1);
        let stay: Vec<&str> = p.skipped.iter().map(|s| s.path.as_str()).collect();
        assert_eq!(stay, ["roms/easyrpg", "roms/ports"]);
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// Box art and videos: a game's own, each once; not a second copy in a folder of theirs, nor one of a game that isn't there
    #[test]
    fn only_the_games_own_art() {
        let list = b"<gameList><game><path>./Contra.nes</path><image>./images/c1.png</image><video>./videos/Contra-video.mp4</video></game>\
            <game><path>./Gone.nes</path><video>./videos/Gone-video.mp4</video></game></gameList>";
        let d = tree("ownart", &[("nes/Contra.nes", b"c"), ("nes/Mega Man.nes", b"m"), ("nes/gamelist.xml", list),
            ("nes/images/c1.png", b"p"), ("nes/images/Contra-image.png", b"p"), ("nes/images/Mega Man-image.png", b"p"),
            ("nes/videos/Contra-video.mp4", b"v"), ("nes/videos/converted/Contra-video.mp4", b"v"), ("nes/videos/Gone-video.mp4", b"v"),
            ("nes/videos/Mega Man-video.mp4", b"v"), ("scummvm/Loom/Track1.fla", b"f"), ("scummvm/Loom/loom.scummvm", b"l"), ("n64/Zelda.z64", b"z"), ("n64/Zelda.fla", b"f")]);
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let p = plan(&r, Some(Os::Knulli), "");
        let mut art: Vec<&str> = p.items.iter().filter(|i| i.kind == Kind::Art).map(|i| i.from.as_str()).collect();
        art.sort();
        assert_eq!(art, ["nes/images/Mega Man-image.png", "nes/images/c1.png", "nes/videos/Contra-video.mp4", "nes/videos/Mega Man-video.mp4"]);
        assert!(p.skipped.iter().any(|s| s.path == "nes/videos/converted" && s.reason == NO_GAME && s.files == 1));
        // a ScummVM game's music is no save; an N64 game's flash save is
        let saves: Vec<&str> = p.items.iter().filter(|i| i.kind == Kind::Save).map(|i| i.from.as_str()).collect();
        assert_eq!(saves, ["n64/Zelda.fla"]);
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// With no gamelist.xml: by the games' names, in a frontend's folders and in NextUI's; a picture of no game here stays
    #[test]
    fn art_with_no_list_goes_by_name() {
        let d = tree("nolist", &[("nes/Contra.nes", b"c"), ("nes/images/Contra.png", b"p"), ("nes/images/Gone.png", b"p"), ("nes/videos/Contra.mp4", b"v"),
            ("nes/videos/converted/Contra.mp4", b"v"), ("gba/Golden Sun.gba", b"g"), ("gba/Two Discs/a.m3u", b"m"), ("gba/.media/Golden Sun.png", b"p"),
            ("gba/.media/Two Discs.png", b"p"), ("gba/.media/bg.png", b"p")]);
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let p = plan(&r, Some(Os::MinUI), "");
        let mut art: Vec<(&str, bool)> = p.items.iter().filter(|i| i.kind == Kind::Art).map(|i| (i.from.as_str(), i.unlisted)).collect();
        art.sort();
        assert_eq!(art, [("gba/.media/Golden Sun.png", false), ("gba/.media/Two Discs.png", false), ("nes/images/Contra.png", true), ("nes/videos/Contra.mp4", true)]);
        assert_eq!(p.skipped.iter().filter(|s| s.reason == NO_GAME).map(|s| s.files).sum::<u32>(), 3);
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// Knulli's folders for more of a system's games
    #[test]
    fn folders_of_one_system() {
        for (name, tag) in [("snes-msu1", "SFC"), ("snesmsu1", "SFC"), ("satellaview", "SFC"), ("pspminis", "PSP"), ("msx1", "MSX2"),
                            ("msx2+", "MSX2"), ("msxturbor", "MSX2")] {
            assert_eq!(shelf_for(name), Some(tag), "{name}");
        }
    }

    #[test]
    fn a_minui_card() {
        let d = tree("minui", &[
            ("Roms/Game Boy Advance (GBA)/Golden Sun.gba", b"g"), ("Roms/Game Boy Advance (GBA)/.res/Golden Sun.gba.png", b"p"),
            ("Saves/GBA/Golden Sun.gba.sav", b"s"), ("Bios/PS/scph1001.bin", b"b"), ("Roms/Sony PlayStation (PS)/Crash.chd", b"c"),
            ("Collections/RPGs.txt", b"/Roms/Game Boy Advance (GBA)/Golden Sun.gba\n"), (".system/x", b"x"),
            (".userdata/shared/GBA-gpsp/Golden Sun.gba.st0", b"s"), (".userdata/shared/GBA-gpsp/minarch.cfg", b"c"), (".userdata/shared/PS-pcsx_rearmed/minarch.cfg", b"c"),
        ]);
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let p = plan(&r, Some(Os::MinUI), "Roms");
        assert_eq!(p.skipped, vec![Skip { path: ".userdata/shared/GBA-gpsp".into(), reason: STATES.into(), files: 1, to: None }]);
        assert_eq!(to_of(&p, "Roms/Game Boy Advance (GBA)/Golden Sun.gba").as_deref(), Some("Roms/Game Boy Advance/Golden Sun.gba"));
        assert_eq!(to_of(&p, "Roms/Game Boy Advance (GBA)/.res/Golden Sun.gba.png").as_deref(), Some("Roms/Game Boy Advance/.media/Golden Sun.png"));
        assert_eq!(to_of(&p, "Saves/GBA/Golden Sun.gba.sav").as_deref(), Some("Saves/Game Boy Advance/Golden Sun.srm"));
        assert_eq!(to_of(&p, "Bios/PS/scph1001.bin").as_deref(), Some("Bios/scph1001.bin"));
        assert_eq!(to_of(&p, "Roms/Sony PlayStation (PS)/Crash.chd").as_deref(), Some("Roms/PlayStation/Crash.chd"));
        assert_eq!(to_of(&p, "Collections/RPGs.txt").as_deref(), Some("Collections/RPGs.txt"));
        assert_eq!(collection_line("/Roms/Game Boy Advance (GBA)/Golden Sun.gba"), "/Roms/Game Boy Advance/Golden Sun.gba");
        assert_eq!(collection_line("# mine"), "# mine");
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// The player's own Music, Videos and Audiobooks at the top, on a system with no place for them; any other folder
    /// there is named; the menu music of a system that keeps it in "music" is not the player's
    #[test]
    fn folders_at_the_top() {
        let files: &[(&str, &[u8])] = &[("Roms/Game Boy (GB)/Tetris.gb", b"g"), ("Music/A/song.mp3", b"m"), ("Videos/clip.mp4", b"v"), ("Audiobooks/Book/1.m4b", b"a"),
            ("Homework/essay.txt", b"e"), ("Empty/_info.txt", b"i"), ("System Volume Information/x", b"x"), (".system/x", b"x"), ("Saves/GB/none.txt", b"n")];
        let d = tree("top", files);
        let p = plan(&Reader::open(&Source::Folder { path: d.clone() }).unwrap(), Some(Os::MinUI), "Roms");
        assert_eq!(to_of(&p, "Music/A/song.mp3").as_deref(), Some("Music/A/song.mp3"));
        assert_eq!(to_of(&p, "Videos/clip.mp4").as_deref(), Some("Videos/clip.mp4"));
        assert_eq!(to_of(&p, "Audiobooks/Book/1.m4b").as_deref(), Some("Audiobooks/Book/1.m4b"));
        assert_eq!(p.skipped, vec![Skip { path: "Homework".into(), reason: UNUSED.into(), files: 0, to: None }]);
        std::fs::remove_dir_all(&d).unwrap();
        let d = tree("topzyper", &[("Roms/SNES/A.sfc", b"a"), ("Collections/Best.txt", b"/Roms/SNES/A.sfc\n")]);
        let p = plan(&Reader::open(&Source::Folder { path: d.clone() }).unwrap(), Some(Os::ZyperOS), "Roms");
        assert_eq!(to_of(&p, "Collections/Best.txt").as_deref(), Some("Collections/Best.txt"));
        assert_eq!(collection_line("/Roms/SNES/A.sfc"), "/Roms/SNES/A.sfc");
        assert!(p.skipped.is_empty(), "{:?}", p.skipped);
        std::fs::remove_dir_all(&d).unwrap();
        let d = tree("topknulli", &[("roms/snes/A.sfc", b"a"), ("music/menu.ogg", b"m"), ("themes/t/t.xml", b"t")]);
        let p = plan(&Reader::open(&Source::Folder { path: d.clone() }).unwrap(), Some(Os::Knulli), "roms");
        assert_eq!(p.items.iter().filter(|i| i.from == "music/menu.ogg").map(|i| i.kind).collect::<Vec<_>>(), [Kind::MenuMusic]);
        assert_eq!(p.skipped.iter().map(|s| s.path.as_str()).collect::<Vec<_>>(), ["themes"]);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn saves_by_core_find_their_game() {
        let d = tree("onion", &[
            ("Roms/GBA/Golden Sun.gba", b"g"), ("Roms/GBA/Imgs/Golden Sun.png", b"p"), ("Roms/SFC/Mario.sfc", b"m"),
            ("Saves/CurrentProfile/saves/gpSP/Golden Sun.srm", b"s"), ("Saves/CurrentProfile/saves/Snes9x/Nobody.srm", b"n"),
            ("Saves/CurrentProfile/states/gpSP/Golden Sun.state", b"x"), ("Media/Music/a.mp3", b"a"),
        ]);
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let p = plan(&r, Some(Os::Onion), "Roms");
        assert_eq!(to_of(&p, "Saves/CurrentProfile/saves/gpSP/Golden Sun.srm").as_deref(), Some("Saves/Game Boy Advance/Golden Sun.srm"));
        assert_eq!(to_of(&p, "Roms/GBA/Imgs/Golden Sun.png").as_deref(), Some("Roms/Game Boy Advance/.media/Golden Sun.png"));
        assert_eq!(to_of(&p, "Media/Music/a.mp3").as_deref(), Some("Music/a.mp3"));
        assert!(p.skipped.iter().any(|s| s.path.ends_with("Nobody.srm") && s.reason == "No game for this save"));
        assert!(p.skipped.iter().any(|s| s.path == "Saves/CurrentProfile/states"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn n64_saves_join() {
        let d = tree("n64", &[("n64/Zelda.z64", b"z"), ("n64/Zelda.eep", &[1u8; 0x200]), ("n64/Zelda.mpk", &[2u8; 0x8000])]);
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let p = plan(&r, Some(Os::ArkOS), "");
        let s = p.items.iter().find(|i| i.to == "Saves/Nintendo 64/Zelda.srm").expect("one save");
        assert!(matches!(&s.convert, Some(Convert::N64 { parts }) if parts.len() == 2));
        let j = n64_join(&[("eep", &[1u8; 0x200]), ("mpk", &[2u8; 0x8000])]);
        assert_eq!(j.len(), 0x48800);
        assert_eq!((j[0], j[0x1FF], j[0x200], j[0x800], j[0x87FF], j[0x8800]), (1, 1, 0xFF, 2, 2, 0xFF));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn rzip_unpacks() {
        use std::io::Write;
        let save: Vec<u8> = (0..70000u32).map(|i| (i % 7) as u8).collect();
        let mut z = flate2::write::ZlibEncoder::new(Vec::new(), flate2::Compression::default());
        z.write_all(&save).unwrap();
        let chunk = z.finish().unwrap();
        let mut f = b"#RZIPv\x01#".to_vec();
        f.extend(131072u32.to_le_bytes());
        f.extend((save.len() as u64).to_le_bytes());
        f.extend((chunk.len() as u32).to_le_bytes());
        f.extend(&chunk);
        assert_eq!(unrzip(&f).unwrap(), save);
        assert_eq!(unrzip(b"plain").unwrap(), b"plain");
        assert!(unrzip(&f[..f.len() - 3]).is_err());
    }

    /// The real copies (ZYPEROS_IMPORT_SAMPLES, as otheros.rs's): each one's
    /// plan in short. Run with --ignored --nocapture
    #[test]
    #[ignore]
    fn real_copies() {
        let Ok(list) = std::env::var("ZYPEROS_IMPORT_SAMPLES") else { return };
        for path in list.split(':').filter(|p| !p.is_empty()) {
            let src = Source::Folder { path: path.into() };
            let d = crate::otheros::detect_in(&src, &[]).unwrap();
            let Some(c) = d.candidates.first() else {
                println!("{path}: unknown");
                continue;
            };
            let games = d.games.as_ref().and_then(|g| g.strip_prefix(path).ok()).map(|g| g.to_string_lossy().into_owned()).unwrap_or_default();
            let r = Reader::open(&src).unwrap();
            let p = plan(&r, Some(c.os), &games);
            println!("{path}: {} — {} items, {} not copied", c.name, p.items.len(), p.skipped.len());
            for row in &p.rows {
                println!("    {} → {} ({} files, {} MB)", row.from, row.becomes, row.files, row.bytes >> 20);
            }
            for s in p.skipped.iter().take(12) {
                println!("    not: {} ({}) {}", s.path, s.files, s.reason);
            }
        }
    }
}
