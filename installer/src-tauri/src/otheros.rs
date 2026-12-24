// Which handheld system a card or a backup of one comes from, for "Import
// games and files from another card": read from its folders' names alone,
// two levels down, never a file opened, so a card on a network share is read
// in a moment.
//
// Each system makes folders that no other one makes, and those are its signs
// (the research and the real copies these were checked on are in the
// installer's notes, 2026-12-20): ArkOS's bgmusic, launchimages and
// shutdownimages beside its system folders; AmberELEC's BGM, gamedata and
// homebrew; ROCKNIX's imageviewer and its handheld variants (gbah, gbch);
// Knulli's and Batocera's userdata (system, decorations, kodi); MinUI's
// .system and its "Name (TAG)" system folders; spruceOS's spruce and
// Persistent; Onion's RApp and Saves/CurrentProfile; muOS's MUOS; TrimUI's
// and CrossMix's Best and Imgs; Anbernic's own anbernic, saves_RA and
// states_RA; ES-DE's ES-DE folder; and ZyperOS's own .userdata/shared/.zyperos
// and its shelves' names. Folders several systems make (bios, ports, roms,
// themes) are no sign at all.
//
// A backup may be a whole card or only its games folder, so the games
// folder's system folders are signs too: a ZyperOS shelf's name ("Game Boy
// Advance"), MinUI's tags, Anbernic's POKE and VARCADE, Knulli's gb2players.
// The many systems that share EmulationStation's lowercase names (snes, psx)
// tell nothing apart, and are left out. The game library is often copied
// from card to card, so a system folder's games and saves may be another
// system's: the card's own folders count most.
//
// A card's other partitions' names are signs too, where the card is known
// (2026-12-21): a ROCKNIX card's boot partition is named ROCKNIX, an
// UnofficialOS card's UNOFFICIALOS (its own source), an AURKNIX card's
// AURKNIX; their games folders are made alike, so only that name tells them
// apart, and a games card alone is all three. EmuELEC's (a K36 clone's
// system) are EMUELEC and EEROMS.
//
// Each system's points are added up. One well ahead of the rest is the
// card's system (`sure`); two close together are both offered, for the
// player to say which; none with enough points is an unknown card, read
// with the general rules Add Files uses.

use std::collections::{BTreeMap, BTreeSet};
use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::migsource::{Reader, Source};

/// The systems a card can come from
#[derive(Serialize, serde::Deserialize, Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord, Hash)]
#[serde(rename_all = "lowercase")]
pub enum Os {
    ZyperOS,
    ArkOS,
    AmberELEC,
    Rocknix,
    Knulli,
    MinUI,
    Spruce,
    Onion,
    MuOS,
    TrimUI,
    Anbernic,
    EsDe,
}

impl Os {
    /// Its name as the page shows it
    pub fn name(self) -> &'static str {
        match self {
            Os::ZyperOS => "ZyperOS",
            Os::ArkOS => "ArkOS",
            Os::AmberELEC => "AmberELEC",
            Os::Rocknix => "ROCKNIX",
            Os::Knulli => "Knulli",
            Os::MinUI => "MinUI",
            Os::Spruce => "spruceOS",
            Os::Onion => "Onion",
            Os::MuOS => "muOS",
            Os::TrimUI => "TrimUI",
            Os::Anbernic => "Anbernic",
            Os::EsDe => "ES-DE",
        }
    }
}

/// One system's points, and the signs that gave them
#[derive(Serialize, Clone, Debug)]
pub struct Candidate {
    pub os: Os,
    /// Its name, with the family member where the signs say which (dArkOS,
    /// NextUI, Batocera, CrossMix)
    pub name: String,
    pub points: u32,
    pub signs: Vec<String>,
}

/// What was found
#[derive(Serialize, Clone, Debug)]
pub struct Detection {
    /// Every system with points, the most first
    pub candidates: Vec<Candidate>,
    /// The first is the card's system, well ahead of the rest
    pub sure: bool,
    /// The folder its system folders are in (the games), as far as the
    /// signs say: the card itself, or its roms, Roms or ROMS
    pub games: Option<PathBuf>,
}

/// The fewest points a system needs, and how far ahead of the next one it
/// must be, to be the card's
const ENOUGH: u32 = 6;
const AHEAD: u32 = 4;

/// The folders whose names are read a level down
const LOOK_IN: [&str; 16] = [
    "roms", "userdata", "saves", "muos", "es-de", "retroarch", ".userdata", "config", "emus", "emu", "system", "share",
    "storage", "games", "easyroms", "themes",
];


/// What the signs are looked for in: the names at the top, and a level down
/// in the folders that hold signs
struct Tree {
    top: BTreeMap<String, (String, bool)>,
    under: BTreeMap<String, BTreeMap<String, (String, bool)>>,
    /// The names of the card's partitions, lower case: the volume picked
    /// (when the folder picked is one) and the card's others, where known
    labels: BTreeSet<String>,
}

impl Tree {
    /// `root`: the folder picked, when the source is one, for the volume's own name
    fn read(r: &Reader, root: Option<&Path>, labels: &[String]) -> Tree {
        let top = r.names("");
        let mut under = BTreeMap::new();
        for (k, (n, dir)) in &top {
            if *dir && LOOK_IN.contains(&k.as_str()) {
                under.insert(k.clone(), r.names(n));
            }
        }
        if let Some((n, _)) = top.get(".userdata") {
            under.insert(".userdata/shared".into(), r.names(&format!("{n}/shared")));
        }
        // a games folder picked by itself: its own names are the system folders
        let mut labels: BTreeSet<String> = labels.iter().map(|l| l.trim().to_lowercase()).filter(|l| !l.is_empty()).collect();
        labels.extend(
            root.and_then(|root| root.parent())
                .filter(|p| p == &Path::new("/Volumes"))
                .and_then(|_| root.and_then(|root| root.file_name()))
                .map(|n| n.to_string_lossy().to_lowercase()),
        );
        Tree { top, under, labels }
    }

    /// Whether a path of lower-case names is there: "bgmusic",
    /// "userdata/system", ".userdata/shared/.zyperos"
    fn has(&self, path: &str) -> bool {
        match path.rsplit_once('/') {
            None => self.top.contains_key(path),
            Some((dir, name)) => self.under.get(dir).is_some_and(|m| m.contains_key(name)),
        }
    }

    /// The system folders: the games folder's names, wherever it is
    fn systems(&self) -> BTreeSet<String> {
        let mut out: BTreeSet<String> = BTreeSet::new();
        let mut from = |m: &BTreeMap<String, (String, bool)>| {
            for (k, (n, dir)) in m {
                if *dir {
                    out.insert(k.clone());
                    // MinUI's "Game Boy Advance (GBA)": its tag as a name too
                    if let Some(tag) = minui_tag(n) {
                        out.insert(format!("({})", tag.to_lowercase()));
                    }
                }
            }
        };
        from(&self.top);
        if let Some(m) = self.under.get("roms") {
            from(m);
        }
        out
    }
}

/// A MinUI system folder's tag: "Game Boy Advance (GBA)" is GBA. A region
/// in a game's name ("Mario (USA)") is none
pub(crate) fn minui_tag(name: &str) -> Option<&str> {
    const REGIONS: [&str; 8] = ["USA", "US", "EU", "EUR", "JP", "JPN", "UK", "PAL"];
    let inner = name.strip_suffix(')')?.rsplit_once(" (")?.1;
    (!inner.is_empty() && !REGIONS.contains(&inner) && inner.chars().all(|c| c.is_ascii_uppercase() || c.is_ascii_digit() || c == '_'))
        .then_some(inner)
}

/// A sign: a path of lower-case names, and its points
type Sign = (&'static str, u32);

/// Each system's own folders. Points: 6 and more for a folder no other
/// system makes and every card of it has; less for one a card may lack or
/// another system may make too
const SIGNS: &[(Os, &[Sign])] = &[
    (Os::ZyperOS, &[(".userdata/shared/.zyperos", 10), ("zyperos", 3), ("menu music", 4), ("audiobooks", 1)]),
    (Os::ArkOS, &[("bgmusic", 6), ("launchimages", 4), ("shutdownimages", 4), ("tools", 1), ("backup", 1), ("movies", 1),
        ("roms/bgmusic", 6), ("roms/launchimages", 4), ("easyroms", 2)]),
    // (ports_scripts and overlays_priority: EmuELEC's, seen on a K36 clone's card, 2026-12-21)
    (Os::AmberELEC, &[("bgm", 6), ("gamedata", 4), ("homebrew", 2), ("roms/bgm", 6), ("roms/gamedata", 4),
        ("ports_scripts", 5), ("overlays_priority", 4), ("roms/ports_scripts", 5), ("roms/overlays_priority", 4)]),
    (Os::Rocknix, &[("imageviewer", 5), ("gallery.html", 3), ("config/emulationstation", 3), ("roms/imageviewer", 5),
        ("roms/gallery.html", 3)]),
    (Os::Knulli, &[("userdata/system", 6), ("userdata/decorations", 3), ("userdata/kodi", 3), ("userdata/extractions", 2),
        ("decorations", 3), ("kodi", 3), ("extractions", 2), ("recordings", 1), ("library", 1)]),
    (Os::MinUI, &[(".system", 6), ("emus", 1), ("collections", 1), ("shaders", 1), ("overlays", 1), ("palettes", 1)]),
    (Os::Spruce, &[("spruce", 7), ("persistent", 4), ("miyoo355", 3), (".tmp_update", 1), ("saves/saves", 2)]),
    (Os::Onion, &[("rapp", 6), ("saves/currentprofile", 6), (".tmp_update", 1), ("miyoo", 1), ("media", 1)]),
    (Os::MuOS, &[("muos", 8), ("muos/info", 2), ("muos/save", 2)]),
    (Os::TrimUI, &[("best", 5), ("imgs", 3), ("apps", 1), ("trimui", 1), ("icons", 1), ("pictures", 1), ("data", 1)]),
    (Os::Anbernic, &[("anbernic", 8), ("saves_ra", 5), ("states_ra", 3), ("ebook", 1)]),
    (Os::EsDe, &[("es-de", 8), ("es-de/downloaded_media", 2), ("es-de/gamelists", 2)]),
];

/// System folders only one system names that way: points for each one there
const SYSTEM_NAMES: &[(Os, &[&str], u32)] = &[
    // (not hbmame: arkos4clone makes one too)
    (Os::Anbernic, &["poke", "varcade", "ons", "pgm2", "mdcd", "pcecd"], 2),
    (Os::Knulli, &["gb2players", "gbc2players", "emulators", "plugnplay", "odcommander", "megadrivejp", "msx2+"], 2),
    (Os::Rocknix, &["gbah", "gbch", "megadriveh", "gamegearh", "ndsiware", "megadrive-msu"], 2),
    (Os::ArkOS, &["snes-hacks", "msumd", "turbografxcd"], 2),
    (Os::Spruce, &["a30ports", "ebooks", "mame2003plus"], 2),
    (Os::Onion, &["gme"], 2),
];

/// The system folders that make a games folder ZyperOS's: its shelves' names
fn zyperos_shelves(systems: &BTreeSet<String>) -> usize {
    crate::games::SHELVES.iter().filter(|s| s.folder.contains(' ') && systems.contains(&s.folder.to_lowercase())).count()
}

/// The family member the signs name, where they can
fn member(os: Os, t: &Tree) -> String {
    match os {
        Os::ArkOS if t.has("movies") || t.has("roms/movies") => "dArkOS".into(),
        Os::MinUI if t.has("shaders") || t.has("overlays") || t.has("palettes") => "NextUI".into(),
        // (Knulli and Batocera share their folders; only Knulli makes theme-customizations)
        Os::Knulli if t.has("userdata/theme-customizations") || t.has("theme-customizations") => "Knulli".into(),
        Os::Knulli => "Knulli or Batocera".into(),
        Os::TrimUI if t.has("system") && t.has("data") => "CrossMix".into(),
        // ROCKNIX, AURKNIX and UnofficialOS make their games folders alike: the boot partition's name says which
        Os::Rocknix if t.labels.contains("unofficialos") => "UnofficialOS".into(),
        Os::Rocknix if t.labels.contains("aurknix") => "AURKNIX".into(),
        Os::Rocknix if t.labels.contains("rocknix") => "ROCKNIX".into(),
        Os::Rocknix => "ROCKNIX, AURKNIX or UnofficialOS".into(),
        Os::AmberELEC
            if t.labels.contains("emuelec") || t.labels.contains("eeroms") || t.has("ports_scripts") || t.has("roms/ports_scripts") =>
        {
            "EmuELEC".into()
        }
        _ => os.name().into(),
    }
}

/// Which system the card or backup at `root` comes from
/// `labels`: the names of the card's partitions, where the card is known
pub fn detect(root: &Path, labels: &[String]) -> Detection {
    detect_in(&Source::Folder { path: root.to_path_buf() }, labels).expect("a folder always opens")
}

/// The same, from any source: a folder, or a card's partition the installer reads itself
pub fn detect_in(src: &Source, labels: &[String]) -> Result<Detection, String> {
    let r = Reader::open(src)?;
    let root = match src {
        Source::Folder { path } => Some(path.as_path()),
        Source::Ext4 { .. } | Source::Exfat { .. } | Source::Split { .. } => None,
    };
    let t = Tree::read(&r, root, labels);
    let systems = t.systems();
    let mut points: BTreeMap<Os, (u32, Vec<String>)> = BTreeMap::new();
    let mut add = |os: Os, n: u32, why: String| {
        let e = points.entry(os).or_default();
        e.0 += n;
        e.1.push(why);
    };
    for (os, signs) in SIGNS {
        for (path, n) in *signs {
            if t.has(path) {
                add(*os, *n, path.to_string());
            }
        }
    }
    for (os, list, n) in SYSTEM_NAMES {
        for name in *list {
            if systems.contains(*name) {
                add(*os, *n, format!("system folder {name}"));
            }
        }
    }
    let tags = systems.iter().filter(|s| s.starts_with('(')).count();
    if tags >= 2 {
        add(Os::MinUI, 6, format!("{tags} system folders named Name (TAG)"));
    }
    let shelves = zyperos_shelves(&systems);
    if shelves >= 3 {
        add(Os::ZyperOS, 6, format!("{shelves} ZyperOS system folders"));
    }
    // TrimUI's own system: its themes are named "TRIMUI <name>" (its SD card packages, 2026-12-21), its video
    // player a system folder, and Emus, Imgs and RetroArch side by side
    if t.under.get("themes").is_some_and(|m| m.keys().any(|k| k.starts_with("trimui "))) {
        add(Os::TrimUI, 6, "themes named TRIMUI".into());
    }
    if systems.contains("ffmpeg") {
        add(Os::TrimUI, 2, "system folder FFMPEG".into());
    }
    if t.has("emus") && t.has("imgs") && t.has("retroarch") {
        add(Os::TrimUI, 3, "Emus, Imgs and RetroArch".into());
    }
    // the card's partitions' names: EASYROMS is ArkOS's, GAMES AmberELEC's, SHARE Knulli's; a boot partition names its system
    for l in &t.labels {
        match l.as_str() {
            "easyroms" => add(Os::ArkOS, 3, "card named EASYROMS".into()),
            "games" => add(Os::AmberELEC, 2, "card named GAMES".into()),
            "eeroms" => add(Os::AmberELEC, 3, "card named EEROMS".into()),
            "emuelec" => add(Os::AmberELEC, 6, "partition named EMUELEC".into()),
            "share" => add(Os::Knulli, 3, "card named SHARE".into()),
            "zyperos" => add(Os::ZyperOS, 3, "card named ZYPEROS".into()),
            "rocknix" | "unofficialos" | "aurknix" => add(Os::Rocknix, 6, format!("partition named {}", l.to_uppercase())),
            _ => {}
        }
    }
    let mut candidates: Vec<Candidate> = points
        .into_iter()
        .map(|(os, (points, signs))| Candidate { os, name: member(os, &t), points, signs })
        .collect();
    candidates.sort_by(|a, b| b.points.cmp(&a.points).then(a.os.cmp(&b.os)));
    let first = candidates.first().map_or(0, |c| c.points);
    let second = candidates.get(1).map_or(0, |c| c.points);
    let sure = first >= ENOUGH && first >= second + AHEAD;
    // too few points is an unknown card; else the ones close to the first are offered with it
    if first < ENOUGH {
        candidates.clear();
    }
    candidates.retain(|c| c.points + AHEAD > first);
    // (by the name the folder has: a Mac's disk finds Roms when asked for roms)
    let top = crate::migsource::top(src);
    let games = t.top.get("roms").filter(|(_, dir)| *dir).map(|(n, _)| top.join(n))
        .or_else(|| (!systems.is_empty()).then(|| top.clone()));
    Ok(Detection { candidates, sure, games })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-otheros-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// A tree of folders (a name ending in a dot-extension is a file)
    fn tree(name: &str, paths: &[&str]) -> PathBuf {
        let d = temp(name);
        for p in paths {
            let at = d.join(p);
            if p.rsplit('/').next().is_some_and(|n| n.contains('.') && !n.starts_with('.')) {
                std::fs::create_dir_all(at.parent().unwrap()).unwrap();
                std::fs::write(&at, b"x").unwrap();
            } else {
                std::fs::create_dir_all(&at).unwrap();
            }
        }
        d
    }

    fn sure(d: &Path) -> (Os, String) {
        let r = detect(d, &[]);
        assert!(r.sure, "not sure: {:?}", r.candidates);
        (r.candidates[0].os, r.candidates[0].name.clone())
    }

    #[test]
    fn each_system_by_its_own_folders() {
        // the shapes of the real copies read on 2026-12-20, and the others' from their own sources
        let cases: &[(&str, &[&str], Os, &str)] = &[
            ("darkos", &["bgmusic", "bios", "themes", "tools", "ports", "backup", "launchimages", "shutdownimages", "movies",
                "gba", "snes", "psx", "snes-hacks", "msumd"], Os::ArkOS, "dArkOS"),
            ("arkos", &["bgmusic", "bios", "themes", "tools", "ports", "launchimages", "shutdownimages", "gba", "snes"], Os::ArkOS, "ArkOS"),
            ("knulli", &["roms/gba", "roms/snes", "roms/gb2players", "roms/emulators", "userdata/system", "userdata/bios",
                "userdata/decorations", "userdata/kodi", "userdata/music", "userdata/extractions"], Os::Knulli, "Knulli or Batocera"),
            ("knulli-share", &["roms/gba", "bios", "saves", "system", "decorations", "kodi", "music", "extractions", "recordings"], Os::Knulli, "Knulli or Batocera"),
            ("rocknix", &["config/emulationstation", "config/retroarch", "roms/gba", "roms/gbah", "roms/gbch", "roms/music",
                "roms/mplayer", "roms/savestates", "roms/gallery.html"], Os::Rocknix, "ROCKNIX, AURKNIX or UnofficialOS"),
            ("amberelec", &["BGM", "bios", "gamedata", "homebrew", "mplayer", "savestates", "gba", "gbh", "snesh"], Os::AmberELEC, "AmberELEC"),
            ("anbernic", &["Ebook", "Emu", "Music", "Roms/GBA", "Roms/SFC", "Roms/POKE", "Roms/VARCADE", "Roms/FC.zip", "Video",
                "anbernic/bezels", "bios", "save", "saves_RA/Roms/SFC", "states_RA/Roms/SFC"], Os::Anbernic, "Anbernic"),
            ("esde-android", &["Android", "DCIM", "ES-DE/downloaded_media", "ES-DE/gamelists", "Roms/gba", "Music", "Movies"], Os::EsDe, "ES-DE"),
            ("esde-desktop", &["ES-DE/downloaded_media", "ES-DE/gamelists", "RetroArch/saves", "RetroArch/states"], Os::EsDe, "ES-DE"),
            ("minui", &[".system", ".userdata/shared/.minui", "Bios/GBA", "Saves/GBA", "Emus", "Tools", "Collections",
                "Roms/Game Boy Advance (GBA)", "Roms/Super Nintendo (SFC)"], Os::MinUI, "MinUI"),
            ("nextui", &[".system", ".userdata", "Bios", "Saves", "Shaders", "Overlays", "Roms/Game Boy Advance (GBA)", "Roms/Nintendo (FC)"], Os::MinUI, "NextUI"),
            ("spruce", &["App", "Emu", "BIOS", "Roms/GBA", "Roms/MEDIA", "Saves/saves", "Themes", "RetroArch", "Persistent", "spruce",
                "miyoo", "miyoo355", "trimui", ".tmp_update"], Os::Spruce, "spruceOS"),
            ("onion", &["App", "Emu", "RApp", "Roms/GBA", "Roms/GME", "BIOS", "Saves/CurrentProfile", "Media/Music", "Themes", "miyoo",
                ".tmp_update"], Os::Onion, "Onion"),
            ("muos", &["MUOS/bios", "MUOS/info", "MUOS/save", "MUOS/music", "MUOS/theme", "ROMS/Game Boy Advance"], Os::MuOS, "muOS"),
            ("crossmix", &["Apps", "BIOS", "Backgrounds", "Best", "Data", "Emus", "Icons", "Imgs/GBA", "Pictures", "RetroArch", "Roms/GBA",
                "Roms/MUSIC", "System", "Themes", "trimui"], Os::TrimUI, "CrossMix"),
            ("zyperos", &["Audiobooks", "Bios", "Menu Music", "Music", "Roms/Game Boy Advance", "Roms/SNES", "Saves", "Videos", "ZyperOS",
                ".userdata/shared/.zyperos"], Os::ZyperOS, "ZyperOS"),
            ("zyperos-roms", &["Game Boy Advance", "Game Boy Color", "Nintendo 64", "SNES"], Os::ZyperOS, "ZyperOS"),
        ];
        for (name, paths, os, member) in cases {
            let d = tree(name, paths);
            assert_eq!(sure(&d), (*os, member.to_string()), "{name}");
            std::fs::remove_dir_all(&d).unwrap();
        }
    }

    #[test]
    fn a_boot_partition_names_its_system() {
        // ROCKNIX's STORAGE as all three make it; the card's boot partition says which
        let paths = ["config/emulationstation", "config/retroarch", "roms/gba", "roms/gbah", "roms/gbch", "roms/savestates"];
        let d = tree("rocknix-family", &paths);
        for (label, name) in [("ROCKNIX", "ROCKNIX"), ("UNOFFICIALOS", "UnofficialOS"), ("AURKNIX", "AURKNIX")] {
            let r = detect(&d, &[label.into(), "STORAGE".into()]);
            assert!(r.sure, "{label}: {:?}", r.candidates);
            assert_eq!((r.candidates[0].os, r.candidates[0].name.as_str()), (Os::Rocknix, name), "{label}");
        }
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_games_partition_of_its_own() {
        // AURKNIX's GAMES (exFAT, fs-resize's third partition): /storage/roms is its top, so the system folders,
        // bios and savestates are there (AveyondFly/AURKNIX's fs-resize, read 2026-12-21)
        let d = tree("aurknix-games", &["gba", "snes", "psx", "bios", "savestates", "mplayer", "music", "imageviewer", "ports",
            "gallery.html"]);
        let r = detect(&d, &["AURKNIX".into(), "GAMES".into()]);
        assert!(r.sure, "{:?}", r.candidates);
        assert_eq!((r.candidates[0].os, r.candidates[0].name.as_str(), r.games.as_deref()), (Os::Rocknix, "AURKNIX", Some(d.as_path())));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn an_emuelec_card_is_no_arkos_card() {
        // the K36 clone's EEROMS (the real copy, 2026-12-21): ArkOS's bgmusic and launchimages, and EmuELEC's own folders
        let d = tree("emuelec", &["BGM", "bgmusic", "launchimages", "bios", "bezels", "downloads", "mplayer", "ports",
            "ports_scripts", "overlays_priority", "savestates", "screenshots", "splash", "tools", "gba", "gbah", "gbch", "gamegearh", "snes"]);
        let r = detect(&d, &["EEROMS".into(), "EMUELEC".into(), "STORAGE".into()]);
        assert!(r.sure, "{:?}", r.candidates);
        assert_eq!((r.candidates[0].os, r.candidates[0].name.as_str()), (Os::AmberELEC, "EmuELEC"));
        // and without the card's names, its folders alone
        let r = detect(&d, &[]);
        assert_eq!(r.candidates[0].os, Os::AmberELEC, "{:?}", r.candidates);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn trimuis_own_system() {
        // the TrimUI Brick's SD card package, 20241105
        let d = tree("trimui", &["Apps", "Emus/NDS", "Imgs/GBA", "Ports", "RetroArch/.retroarch", "Roms/GBA", "Roms/FFMPEG",
            "Themes/TRIMUI Default", ".config"]);
        let r = detect(&d, &[]);
        assert!(r.sure, "{:?}", r.candidates);
        assert_eq!((r.candidates[0].os, r.candidates[0].name.as_str()), (Os::TrimUI, "TrimUI"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn the_games_folder_is_found() {
        let d = tree("games", &["Roms/GBA", "anbernic", "saves_RA"]);
        assert_eq!(detect(&d, &[]).games, Some(d.join("Roms")));
        let a = tree("games-top", &["bgmusic", "launchimages", "gba"]);
        assert_eq!(detect(&a, &[]).games, Some(a.clone()));
        std::fs::remove_dir_all(&d).unwrap();
        std::fs::remove_dir_all(&a).unwrap();
    }

    #[test]
    fn a_folder_of_games_alone_is_no_system() {
        // EmulationStation's lowercase names are many systems': they say nothing
        let d = tree("plain", &["gba", "snes", "psx", "bios", "ports", "themes"]);
        let r = detect(&d, &[]);
        assert!(!r.sure && r.candidates.is_empty(), "{:?}", r.candidates);
        let e = tree("empty", &[]);
        assert!(detect(&e, &[]).candidates.is_empty());
        std::fs::remove_dir_all(&d).unwrap();
        std::fs::remove_dir_all(&e).unwrap();
    }

    #[test]
    fn two_systems_close_together_are_both_offered() {
        // a games folder copied whole from a spruceOS card onto an Onion one
        let d = tree("both", &["RApp", "Roms/A30PORTS", "Roms/EBOOKS", "Roms/MAME2003PLUS"]);
        let r = detect(&d, &[]);
        assert!(!r.sure);
        let oses: Vec<Os> = r.candidates.iter().map(|c| c.os).collect();
        assert_eq!(oses, [Os::Spruce, Os::Onion], "{:?}", r.candidates);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_minui_tag() {
        assert_eq!(minui_tag("Game Boy Advance (GBA)"), Some("GBA"));
        assert_eq!(minui_tag("Arcade (FBN)"), Some("FBN"));
        assert_eq!(minui_tag("Mario (USA)"), None);
        assert_eq!(minui_tag("snes"), None);
    }

    /// A ROCKNIX-shaped ext4 card image read by the installer itself
    /// (ext4card.rs's a_made_card): ZYPEROS_EXT4_TEST_CARD
    #[test]
    #[ignore]
    fn an_ext4_card() {
        let Ok(dir) = std::env::var("ZYPEROS_EXT4_TEST_CARD") else { return };
        crate::migsource::open_as_card("test-ext4", std::fs::File::open(Path::new(&dir).join("card.img")).unwrap());
        let src = Source::Ext4 { card: "test-ext4".into(), slot: 0 };
        let r = detect_in(&src, &["ROCKNIX".into(), "STORAGE".into()]).unwrap();
        assert!(r.sure, "{:?}", r.candidates);
        assert_eq!(r.candidates[0].name, "ROCKNIX");
        assert_eq!(r.games, Some(PathBuf::from("/roms")));
        crate::migsource::forget("test-ext4");
    }

    /// The real copies, where the machine has them: ZYPEROS_IMPORT_SAMPLES,
    /// folders separated by ':'. Run with --ignored --nocapture
    #[test]
    #[ignore]
    fn real_copies() {
        let Ok(list) = std::env::var("ZYPEROS_IMPORT_SAMPLES") else { return };
        for p in list.split(':').filter(|p| !p.is_empty()) {
            let r = detect(Path::new(p), &[]);
            println!("{p}: sure={} games={:?}", r.sure, r.games);
            for c in &r.candidates {
                println!("    {} {} {:?}", c.name, c.points, c.signs);
            }
        }
    }
}
