// Add games: the player's games, from folders and files on this computer, onto
// a started card's ZYPEROS volume (or a handheld's Flash Drive, the same
// volume), each into its shelf's folder, Roms/<folder>, as
// config/systems.cfg names them (SHELVES, which a test holds to it).
//
// Which shelf a game goes on is worked out from what it is, strongest
// evidence first:
//
// 1. a .hive says its system (Beehive's manifest);
// 2. a disc image's own sectors: a PlayStation, Saturn or Dreamcast disc,
//    a Sega CD or a PC Engine CD (Beehive's disc readers, as it packs them),
//    a PSP or a 3DO disc;
//    a ROM with a disc of its name beside it is an MSU-MD game (Genesis);
// 3. the folder it is in, or one above it, by a shelf's name (its Roms
//    folder, its tag, its name, the names other firmwares give the folder:
//    ALIASES), where that shelf takes the file;
// 4. its extension, where only one shelf takes it;
// 5. a zip whose files all belong to one shelf that takes zips.
//
// Anything else is shown with the shelves that take it, for the player to
// choose one, or to leave it out. Nothing is guessed.
//
// A game is all of its files: a CUE or GDI sheet with the tracks it names,
// a .ccd's .img and .sub, an .mds's .mdf, an MSU-1 ROM's .msu and its
// -N.pcm tracks, an MSU-MD ROM's disc. A multi-disc game (an .m3u, or discs
// named "(Disc N)") goes as Beehive lays one out, on a shelf that takes .m3u:
// its discs in a hidden folder named after it, and an .m3u beside that
// folder listing them, so it shows once. A shelf that takes no .m3u gets the
// discs as they are.
//
// Each file goes to a hidden temporary name in its folder, is synced, read
// back past this computer's cache and compared, and only then renamed into
// place; a playlist goes last, so a game cut short never shows. Nothing is
// written but under Roms/: never .userdata, so a card that never started
// still starts with its setup. The card is not trusted (drive.rs): every
// folder on the way is a plain folder, no link, under the volume.
//
// Files already on the card are asked about, as Beehive's Send to Device
// asks: a game whose file is there is left unless the player says to
// overwrite it. Games are made into a .hive, .chd or .zip first where the
// player chose (convert.rs), as Beehive's Compress page makes them.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::time::Instant;

use crate::cardindex::CardIndex;

use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};

use crate::convert::{self, Make};

mod from_card;
pub use from_card::{scan_card, Fetch};
#[cfg(test)]
use crate::writer::Progress;

/// A shelf's first core, config/systems.cfg's: what Delete Game asks of
/// it (fbneo, mame2003_plus, flycast, OpenBOR). The handheld runs a shelf
/// of more than one on the one chosen; none of those whose choice would
/// change Delete's plan has a second core that is one of these four
pub fn shelf_core(tag: &str) -> String {
    include_str!("../../../config/systems.cfg")
        .lines()
        .filter_map(|l| l.strip_prefix("sys|"))
        .map(|l| l.split('|').collect::<Vec<_>>())
        .find(|f| f.len() > 4 && f[3] == tag)
        .map(|f| f[2].split(',').next().unwrap_or("").to_string())
        .unwrap_or_default()
}

/// A shelf: config/systems.cfg's sys line (tag, Roms folder, extensions)
pub struct Shelf {
    pub tag: &'static str,
    pub folder: &'static str,
    pub exts: &'static [&'static str],
}

const fn shelf(tag: &'static str, folder: &'static str, exts: &'static [&'static str]) -> Shelf {
    Shelf { tag, folder, exts }
}

/// config/systems.cfg's sys lines, in its order (a test holds the two the
/// same). Ports is left out: a port is PortMaster's, a folder of its own
pub const SHELVES: [Shelf; 45] = [
    shelf("A2600", "Atari 2600", &["a26", "bin", "zip"]),
    shelf("GW", "Game & Watch", &["mgw"]),
    shelf("COLECO", "ColecoVision", &["col", "cv", "bin", "rom", "zip"]),
    shelf("A5200", "Atari 5200", &["a52", "bin", "zip"]),
    shelf("VECTREX", "Vectrex", &["vec", "bin", "zip"]),
    shelf("SG1000", "SG-1000", &["sg", "zip"]),
    shelf("NES", "NES", &["nes", "fds", "unf", "unif", "zip"]),
    shelf("MSX2", "MSX2", &["rom", "mx1", "mx2", "dsk", "cas", "m3u", "zip"]),
    shelf("A7800", "Atari 7800", &["a78", "bin", "zip"]),
    shelf("SMS", "Master System", &["sms", "zip"]),
    shelf("GB", "Game Boy", &["gb", "dmg", "zip"]),
    shelf("MD", "Genesis", &["hive", "md", "gen", "bin", "smd", "zip"]),
    shelf("PCE", "TurboGrafx-16", &["pce", "sgx", "cue", "ccd", "chd", "toc", "m3u", "hive", "zip"]),
    shelf("LYNX", "Atari Lynx", &["lnx", "o", "zip"]),
    shelf("GG", "Game Gear", &["gg", "zip"]),
    shelf("NEOGEO", "Neo Geo", &["zip", "7z"]),
    shelf("SFC", "SNES", &["hive", "sfc", "smc", "zip"]),
    shelf("SEGACD", "Sega CD", &["chd", "cue", "hive", "iso", "m3u"]),
    shelf("3DO", "3DO", &["iso", "chd", "cue"]),
    shelf("DOOM", "Doom", &["wad", "iwad", "pwad", "m3u"]),
    shelf("32X", "32X", &["32x", "zip"]),
    shelf("SATURN", "Saturn", &["cue", "chd", "iso", "ccd", "mds", "hive", "m3u"]),
    shelf("VB", "Virtual Boy", &["vb", "vboy", "zip"]),
    shelf("PS1", "PlayStation", &["cue", "chd", "pbp", "m3u", "ccd", "toc", "iso", "mdf", "cbn", "exe"]),
    shelf("NEOCD", "Neo Geo CD", &["chd", "cue"]),
    shelf("N64", "Nintendo 64", &["n64", "z64", "v64", "zip"]),
    shelf("NGP", "Neo Geo Pocket", &["ngp", "ngc", "ngpc", "npc", "zip"]),
    shelf("GBC", "Game Boy Color", &["gbc", "cgb", "zip"]),
    shelf("WS", "WonderSwan", &["ws", "wsc", "zip"]),
    shelf("NGPC", "Neo Geo Pocket Color", &["ngp", "ngc", "ngpc", "npc", "zip"]),
    shelf("DC", "Dreamcast", &["chd", "cdi", "gdi", "cue", "m3u"]),
    shelf("WSC", "WonderSwan Color", &["ws", "wsc", "zip"]),
    shelf("J2ME", "J2ME", &["jar", "kjx"]),
    shelf("GBA", "Game Boy Advance", &["gba", "agb", "zip"]),
    shelf("SCUMMVM", "ScummVM", &["scummvm"]),
    shelf("PKMINI", "Pokemon Mini", &["min", "zip"]),
    shelf("OPENBOR", "OpenBOR", &["pak"]),
    shelf("NDS", "Nintendo DS", &["nds", "zip"]),
    shelf("PSP", "PSP", &["iso", "cso", "chd", "pbp"]),
    shelf("PICO8", "PICO-8", &["p8", "png"]),
    shelf("TIC80", "TIC-80", &["tic", "png"]),
    shelf("ARCADE", "Arcade", &["zip", "7z"]),
    shelf("MAME", "MAME", &["zip"]),
    shelf("NAOMI", "NAOMI", &["zip", "7z"]),
    shelf("AW", "Atomiswave", &["zip", "7z"]),
];

/// The names other firmwares and collections give a shelf's folder, beyond
/// its own Roms folder, tag and name, each as `key` makes it (lower case,
/// letters and digits only)
const ALIASES: [(&str, &[&str]); 42] = [
    ("A2600", &["atari2600", "2600", "atarivcs", "vcs"]),
    ("GW", &["gameandwatch", "gamewatch", "mgw"]),
    ("COLECO", &["colecovision", "coleco"]),
    ("A5200", &["atari5200", "5200"]),
    ("VECTREX", &["vectrex", "gcevectrex"]),
    ("SG1000", &["sg1000", "segasg1000"]),
    ("NES", &["nes", "famicom", "fc", "nintendoentertainmentsystem", "fds", "famicomdisksystem", "familycomputer",
              "familycomputerdisksystem"]),
    ("MSX2", &["msx", "msx1", "msx2", "msx2plus", "msxturbor"]),
    ("A7800", &["atari7800", "7800"]),
    ("SMS", &["mastersystem", "sms", "segamastersystem"]),
    ("GB", &["gb", "gameboy", "nintendogameboy"]),
    ("MD", &["genesis", "megadrive", "md", "segagenesis", "segamegadrive", "msumd"]),
    ("PCE", &["pcengine", "pce", "tg16", "turbografx16", "turbografx", "pcenginecd", "pcecd", "tgcd",
              "turbografxcd", "supergrafx", "sgfx", "pcenginesupergrafx", "pcenginecdturbografxcd"]),
    ("LYNX", &["lynx", "atarilynx"]),
    ("GG", &["gamegear", "gg", "segagamegear"]),
    ("NEOGEO", &["neogeo", "mvs", "aes"]),
    ("SFC", &["snes", "sfc", "supernintendo", "superfamicom", "supernes", "msu1", "supernintendoentertainmentsystem",
              "snesmsu1", "satellaview"]),
    ("SEGACD", &["segacd", "megacd", "scd", "mcd"]),
    ("3DO", &["3do", "panasonic3do"]),
    ("DOOM", &["doom", "prboom"]),
    ("32X", &["32x", "sega32x", "s32x"]),
    ("SATURN", &["saturn", "segasaturn"]),
    ("VB", &["virtualboy", "vb"]),
    ("PS1", &["playstation", "psx", "ps1", "sonyplaystation"]),
    ("NEOCD", &["neogeocd", "neocd", "ngcd"]),
    ("N64", &["n64", "nintendo64"]),
    ("NGP", &["ngp", "neogeopocket"]),
    ("GBC", &["gbc", "gameboycolor", "gameboycolour"]),
    ("WS", &["wonderswan", "ws"]),
    ("NGPC", &["ngpc", "neogeopocketcolor", "neogeopocketcolour"]),
    ("DC", &["dreamcast", "dc", "segadreamcast"]),
    ("WSC", &["wonderswancolor", "wsc"]),
    ("GBA", &["gba", "gameboyadvance"]),
    ("SCUMMVM", &["scummvm", "scumm"]),
    ("PKMINI", &["pokemini", "pokemonmini"]),
    ("NDS", &["nds", "nintendods"]),
    ("PSP", &["psp", "playstationportable", "pspminis"]),
    ("PICO8", &["pico8"]),
    ("TIC80", &["tic80"]),
    ("ARCADE", &["arcade", "fbneo", "fba", "finalburn", "finalburnneo", "fbalpha", "cps1", "cps2", "cps3"]),
    ("MAME", &["mame", "mame2003", "mame2003plus", "mame2010"]),
    ("AW", &["atomiswave"]),
];

/// Folders never looked in: hidden ones are not either. Another card's or
/// collection's saves, firmware, art and the like, which are not games; and
/// its ports, which are PortMaster's (added with + PortMaster, never read as
/// games: their own sounds went to Music as songs no game claimed), and its
/// themes (spruceOS's, CrossMix's and TrimUI's each have a sound/bgm.mp3);
/// and EasyRPG's games, thousands of pictures and sounds each, which no
/// shelf takes
const NOT_GAMES: [&str; 25] = [
    "bios", "saves", "savestates", "states", "screenshots", "cheats", "media", "images", "imgs", "boxart",
    "snaps", "videos", "manuals", "music", "books", "zyperos", "tortos", "retroarch", "systemvolumeinformation",
    "macosx", "ports", "portmaster", "themes", "theme", "easyrpg",
];

/// Disc sheets and images, whose own sectors are read (Beehive's readers)
const DISCS: [&str; 4] = ["chd", "cue", "iso", "gdi"];
/// Files a game's discs may be, for grouping "(Disc N)" names
pub(crate) const DISC_LIKE: [&str; 9] = ["chd", "cue", "iso", "gdi", "cdi", "ccd", "mds", "pbp", "toc"];
/// The most files looked at, and how deep, so a whole disk picked by mistake
/// ends rather than runs for an hour
pub(crate) const MAX_FILES: usize = 500_000;
pub(crate) const MAX_DEPTH: usize = 16;

/// A shelf by its tag
pub fn shelf_of(tag: &str) -> Option<&'static Shelf> {
    SHELVES.iter().find(|s| s.tag == tag)
}

/// A name as folder names are compared: lower case, letters and digits only
/// A folder of BIOS files by its name: "bios", "BIOS Files", "bios_files",
/// "PS1 BIOS", "Bios-Collection". Nothing in one, at any depth, is a game:
/// BIOS files are added in the BIOS panel only (bios.rs), never by the
/// games' look, whatever their type (scph1001.bin is a .bin like a game)
fn bios_folder(name: &str) -> bool {
    let k = key(name);
    k.starts_with("bios") || k.ends_with("bios")
        || name.split(|c: char| !c.is_alphanumeric()).any(|w| w.eq_ignore_ascii_case("bios"))
}

fn key(name: &str) -> String {
    name.chars().filter(|c| c.is_alphanumeric()).flat_map(char::to_lowercase).collect()
}

/// A name without its bracketed parts: "Nintendo 64 (BigEndian)" is
/// "Nintendo 64"
fn unbracketed(name: &str) -> String {
    let mut out = String::new();
    let mut depth = 0usize;
    for c in name.chars() {
        match c {
            '(' | '[' => depth += 1,
            ')' | ']' => depth = depth.saturating_sub(1),
            _ if depth == 0 => out.push(c),
            _ => {}
        }
    }
    out
}

/// The shelf a folder's name names: its own Roms folder, its tag, an alias,
/// with or without its bracketed parts; "Super Nintendo (SFC)" by its
/// bracketed part too; No-Intro's "Maker - Machine - Other name" by any of
/// its parts, the last first
pub(crate) fn folder_shelf(name: &str) -> Option<&'static str> {
    let by = |k: &str| {
        if k.is_empty() {
            return None;
        }
        SHELVES.iter().find(|s| key(s.folder) == k || key(s.tag) == k).map(|s| s.tag).or_else(|| {
            ALIASES.iter().find(|(_, names)| names.contains(&k)).map(|(tag, _)| *tag)
        })
    };
    let bracketed = name.rfind('(').and_then(|open| {
        let close = name[open..].find(')')? + open;
        Some(name[open + 1..close].to_string())
    });
    let plain = unbracketed(name);
    std::iter::once(name.to_string())
        .chain(Some(plain.clone()))
        .chain(bracketed)
        .chain(plain.rsplit(" - ").map(str::to_string))
        .find_map(|n| by(&key(&n)))
}

fn ext(p: &Path) -> String {
    p.extension().map(|e| e.to_string_lossy().to_ascii_lowercase()).unwrap_or_default()
}

fn stem(p: &Path) -> String {
    p.file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default()
}

fn file_name(p: &Path) -> String {
    p.file_name().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default()
}

/// The shelves that take a file, by its name: a PNG only as a PICO-8 or
/// TIC-80 cart (.p8.png, .tic.png), never a picture
fn takers(p: &Path) -> Vec<&'static str> {
    let e = ext(p);
    if e == "png" {
        let lower = file_name(p).to_ascii_lowercase();
        return if lower.ends_with(".p8.png") {
            vec!["PICO8"]
        } else if lower.ends_with(".tic.png") {
            vec!["TIC80"]
        } else {
            Vec::new()
        };
    }
    // A .7z goes on any shelf: as it is where the shelf takes .7z, repacked
    // as a .zip where it takes .zip, its game unpacked elsewhere (convert.rs)
    if e == "7z" {
        return SHELVES.iter().filter(|s| s.tag != "PORTS").map(|s| s.tag).collect();
    }
    SHELVES.iter().filter(|s| s.exts.contains(&e.as_str())).map(|s| s.tag).collect()
}

/// The one shelf an extension means, where the shelves that take it agree on
/// which (the Pocket's and the WonderSwan's pairs each take both of theirs:
/// a file is its own machine's by its extension)
fn by_extension(p: &Path, takers: &[&'static str]) -> Option<&'static str> {
    match takers {
        [one] => Some(one),
        _ if takers == ["NGP", "NGPC"] => Some(if ext(p) == "ngp" { "NGP" } else { "NGPC" }),
        _ if takers == ["WS", "WSC"] => Some(if ext(p) == "ws" { "WS" } else { "WSC" }),
        _ => None,
    }
}

/// A .hive's system, from its manifest
fn by_hive(p: &Path) -> Option<&'static str> {
    crate::kept::of(&format!("hive {}", crate::kept::beehive()), &[p], || hive_shelf(p).map(str::to_string)).and_then(|t| tag_of(&t))
}

fn hive_shelf(p: &Path) -> Option<&'static str> {
    use beehive::manifest::System;
    Some(match beehive::hive::manifest(p).ok()?.system {
        System::Snes => "SFC",
        System::Megadrive => "MD",
        System::Megacd => "SEGACD",
        System::Pcecd => "PCE",
        System::Psx => "PS1",
        System::Saturn => "SATURN",
        System::Dreamcast => "DC",
    })
}

/// 2048 bytes of user data of a data track's sector, as Beehive reads them
fn user_data(reader: &mut beehive::disc::DiscReader, track: &beehive::disc::CdTrack, lba: u64) -> Option<Vec<u8>> {
    let beehive::disc::TrackKind::Data { sector_size, mode } = track.kind else { return None };
    let at = match (sector_size, mode) {
        (2048, _) => 0,
        (_, 1) => 16,
        _ => 24,
    };
    reader.sector(track, lba).ok().and_then(|s| s.get(at..at + 2048).map(<[u8]>::to_vec))
}

/// A disc's machine, from its own sectors: Beehive's PlayStation, Saturn and
/// Dreamcast test and its Sega CD and PC Engine CD readers; a PSP disc's
/// ISO 9660 system "PSP GAME"; a 3DO disc's Opera volume header
fn by_disc(p: &Path) -> Option<&'static str> {
    crate::kept::of(&format!("disc {}", crate::kept::beehive()), &[p], || Some(disc_shelf(p)?.map(str::to_string))).flatten().and_then(|t| tag_of(&t))
}

/// A shelf's tag, from one kept as text
fn tag_of(t: &str) -> Option<&'static str> {
    shelf_of(t).map(|s| s.tag)
}

/// None when it couldn't be read; Some(None) when it was, and is no disc of
/// a console known here
fn disc_shelf(p: &Path) -> Option<Option<&'static str>> {
    use beehive::discgame::{chd_only_system, DiscGame};
    use beehive::manifest::System;
    // (a DVD's .chd, a PSP game's, is no CD image: nothing in it says which disc it is of)
    if ext(p) == "chd" && beehive::psp::is_dvd_chd(p) {
        return Some(None);
    }
    let toc = beehive::disc::read_image(p).ok()?;
    match chd_only_system(&toc) {
        Ok(Some(System::Psx)) => return Some(Some("PS1")),
        Ok(Some(System::Saturn)) => return Some(Some("SATURN")),
        Ok(Some(System::Dreamcast)) => return Some(Some("DC")),
        _ => {}
    }
    if DiscGame::open_segacd_toc(p, toc.clone()).is_ok() {
        return Some(Some("SEGACD"));
    }
    if DiscGame::open_pcecd_toc(p, toc.clone()).is_ok() {
        return Some(Some("PCE"));
    }
    let Some(track) = toc.data_tracks().next() else { return Some(None) };
    let mut reader = beehive::disc::DiscReader::open(&toc).ok()?;
    let first = user_data(&mut reader, track, track.start)?;
    if first[0] == 1 && first[1..6] == [0x5a; 5] && first[6] == 1 {
        return Some(Some("3DO"));
    }
    let pvd = user_data(&mut reader, track, track.start + 16)?;
    Some((&pvd[1..6] == b"CD001" && pvd[8..].starts_with(b"PSP GAME")).then_some("PSP"))
}

/// Whether the disc `p` can be read now: a DVD's .chd by its header, a CD
/// image by its first data sector (one of audio alone by its track list)
pub(crate) fn disc_reads(p: &Path) -> bool {
    if ext(p) == "chd" && beehive::psp::is_dvd_chd(p) {
        return true;
    }
    let Ok(toc) = beehive::disc::read_image(p) else { return false };
    let Some(track) = toc.data_tracks().next() else { return true };
    beehive::disc::DiscReader::open(&toc).is_ok_and(|mut r| user_data(&mut r, track, track.start).is_some())
}

/// What is in a zip, by the extensions of the files in it (readme files and
/// pictures aside)
#[derive(Debug, PartialEq)]
enum InZip {
    /// One game, its shelf's, a shelf that takes zips
    Game(&'static str),
    /// No game at all (notes, pictures)
    Nothing,
    /// The shelves that take zips it could be for: one game a few take, or
    /// many files, an arcade set's (the shelves that take nothing but
    /// archives)
    Could(Vec<&'static str>),
}

/// What is in a zip, and whether it holds an .fds image (bios::needs, so
/// the zip isn't opened again for that)
fn in_zip(p: &Path) -> Option<(InZip, bool)> {
    let names = zip_names(p)?;
    Some((in_archive(&names, true), has_fds(&names)))
}

/// The names of the files in a zip, its list read from its end
pub fn zip_names(p: &Path) -> Option<Vec<String>> {
    crate::kept::of("zip", &[p], || {
        let file = std::fs::File::open(p).ok()?;
        match zip::ZipArchive::new(std::io::BufReader::new(file)) {
            Ok(zip) => Some(zip.file_names().map(|n| n.ok().map(|n| n.into_owned())).collect()),
            // (read, and no zip: kept too)
            Err(zip::result::ZipError::InvalidArchive(_)) => Some(None),
            Err(_) => None,
        }
    }).flatten()
}

/// Whether a zip's files `names` include an .fds image (a Famicom Disk
/// System game in a zip on the NES shelf)
pub fn has_fds(names: &[String]) -> bool {
    names.iter().any(|n| n.to_ascii_lowercase().ends_with(".fds"))
}

/// What is in a .7z, as in a zip, its game for any shelf (a shelf that
/// takes no archive gets it unpacked)
fn in_7z(p: &Path) -> Option<InZip> {
    let names: Vec<String> = crate::convert::list_7z(p).ok()?.into_iter().map(|e| e.0).collect();
    Some(in_archive(&names, false))
}

/// What the files `names` of an archive are; `zip`: for a zip, whose game
/// goes on a shelf that takes zips only
fn in_archive(names: &[String], zip: bool) -> InZip {
    let zips = |t: &&str| !zip || shelf_of(t).is_some_and(|s| s.exts.contains(&"zip"));
    let mut games: Vec<Vec<&'static str>> = Vec::new();
    for name in names {
        let inner = Path::new(name.as_str());
        if name.ends_with('/') || matches!(ext(inner).as_str(), "txt" | "nfo" | "diz" | "md" | "jpg" | "png" | "pdf" | "doc" | "rtf" | "htm" | "html") {
            continue;
        }
        let t = takers(inner);
        if !t.is_empty() {
            let one = by_extension(inner, &t);
            games.push(match one {
                Some(o) => vec![o],
                None => t,
            });
        }
    }
    match games.as_slice() {
        [] => InZip::Nothing,
        [one] => match one.as_slice() {
            [t] if zips(t) => InZip::Game(t),
            _ => InZip::Could(one.iter().copied().filter(zips).collect()),
        },
        _ => InZip::Could(SHELVES.iter().filter(|s| s.exts.iter().all(|e| *e == "zip" || *e == "7z")).map(|s| s.tag).collect()),
    }
}

/// One disc, or one cartridge: its main file and the files that go with it,
/// each as a path under the main file's folder
#[derive(Clone, Debug)]
struct Unit {
    main: PathBuf,
    /// Every file, the main one first: where it is, and its path from the
    /// main file's folder
    files: Vec<(PathBuf, Vec<String>, u64)>,
}

/// A game as it was found
#[derive(Clone, Debug)]
struct Found {
    name: String,
    units: Vec<Unit>,
    /// The playlist's name (without .m3u) for a multi-disc game
    title: Option<String>,
    tag: Option<&'static str>,
    choices: Vec<&'static str>,
    why: String,
    /// Whether its zip holds an .fds image, where its zip was read for its
    /// shelf (decide): bios::needs doesn't open it again
    fds: Option<bool>,
    /// A ScummVM game: its folder copied whole, as it is, nothing in it read
    whole: bool,
    /// On an old card's Linux partition: its files read from there into
    /// their places in the card's copy here when it is copied (from_card)
    fetch: Option<std::sync::Arc<from_card::Fetch>>,
}

/// Whether a game is on the card: nothing of it, all of it as it is here
/// (same sizes), or a different file of the same name
#[derive(Serialize, Clone, Copy, Debug, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum OnCard {
    New,
    Same,
    Different,
}

/// A game as the page shows it
#[derive(Serialize, Clone, Debug)]
pub struct Game {
    pub id: usize,
    pub name: String,
    /// Its shelf; None for one the player chooses
    pub tag: Option<String>,
    /// The shelves it could go on, for the player's choice
    pub choices: Vec<String>,
    /// How its shelf was known
    pub why: String,
    pub bytes: u64,
    pub files: usize,
    pub discs: usize,
    /// On its shelf on the card; for one with no shelf yet, new
    pub card: OnCard,
    /// For each shelf it can go on, what it can be made into there (Same,
    /// as it is, first where it can go as it is)
    pub makes: BTreeMap<String, Vec<Make>>,
    /// The sizes of what it can be made into
    pub info: convert::Info,
    /// The BIOS it needs on its shelf, by that shelf and bios.rs's key (one
    /// with no shelf decided: on each it can go on); a shelf where it needs
    /// none is left out
    pub needs: BTreeMap<String, String>,
    /// Its main file (a multi-disc game's first disc), where it is: which
    /// folder picked it is from
    pub path: String,
    /// Each disc's main file's name, for a game of more than one
    pub disc_names: Vec<String>,
    /// Its EmulationStation list's entry and media, where it has a list
    pub media: Option<MediaInfo>,
    /// An MSU-1 or MSU-MD game: which, and what goes with its ROM
    pub msu: Option<Msu>,
    /// On the card as what it's made into, not as it is here: that file's
    /// extension ("hive")
    pub card_as: Option<&'static str>,
    /// What the card's copy takes there, about: what replacing it frees
    pub card_bytes: u64,
}

/// What an MSU game is, for the page's Type column: an MSU-1 ROM with its
/// .msu and its numbered .pcm tracks, or an MSU-MD ROM with its disc
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Msu {
    /// "MSU-1" or "MSU-MD"
    pub kind: &'static str,
    /// An MSU-1 game's tracks
    pub tracks: usize,
    /// An MSU-MD game's disc: its sheet or .chd's name
    pub disc: Option<String>,
}

/// A game's EmulationStation media, for the page: its list (by its place in
/// the look's lists), whether it has an entry there, its covers' and videos'
/// bytes
#[derive(Serialize, Clone, Debug)]
pub struct MediaInfo {
    pub list: usize,
    pub entry: bool,
    pub covers: u64,
    pub videos: u64,
}

/// An EmulationStation list over the games, for the page: its folder, its
/// entries, and every cover's and video's bytes in its media folders (all
/// brought when all its games are added)
#[derive(Serialize, Clone, Debug)]
pub struct ListInfo {
    pub dir: String,
    pub entries: usize,
    pub covers: u64,
    pub videos: u64,
}

/// A song or video among what was picked that no game claimed (a CD's
/// tracks beside its .cue, an MSU-1 pack's, a game's own video are the
/// game's): Add Files puts it with Audio and Video. `whole`: every song or
/// video in its folder is one of these, so the folder can be added as one
/// album or show
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct AvLoose {
    pub path: String,
    pub video: bool,
    pub whole: bool,
}

/// A file looked at and left out, and why
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct LeftOut {
    pub path: String,
    pub why: String,
}

/// Which of the games' EmulationStation lists, box art and videos a look
/// reads: the page's Covers and videos switches, so one switched off is
/// never looked for (and a folder of them never walked)
#[derive(Serialize, Deserialize, Clone, Copy, Debug, PartialEq, Eq)]
pub struct MediaLook {
    pub details: bool,
    pub covers: bool,
    pub videos: bool,
}

impl MediaLook {
    pub const ALL: MediaLook = MediaLook { details: true, covers: true, videos: true };
    pub const NONE: MediaLook = MediaLook { details: false, covers: false, videos: false };
    /// Everything `other` reads, this one read too
    pub fn has(self, other: MediaLook) -> bool {
        (self.details || !other.details) && (self.covers || !other.covers) && (self.videos || !other.videos)
    }
    pub fn or(self, other: MediaLook) -> MediaLook {
        MediaLook { details: self.details || other.details, covers: self.covers || other.covers, videos: self.videos || other.videos }
    }
}

impl Default for MediaLook {
    fn default() -> Self {
        MediaLook::NONE
    }
}

/// What a look through the player's folders found
#[derive(Serialize, Clone, Debug, Default)]
pub struct Scan {
    /// Its number, the page's to name it by (main.rs keeps the last)
    pub id: u64,
    /// The reading of the card its games were looked for in (cardindex.rs)
    #[serde(skip)]
    pub card_read: u64,
    pub games: Vec<Game>,
    pub left_out: Vec<LeftOut>,
    /// Files looked at that are no game for any shelf (pictures, saves,
    /// text), only counted
    pub other: usize,
    /// The songs and videos among them (AvLoose)
    pub av: Vec<AvLoose>,
    /// The look ended at MAX_FILES
    pub cut: bool,
    /// The picked paths that are folders, as picked (the others are files):
    /// the page names them ("2 folders added", "1 folder and 1 file added")
    pub folders: Vec<String>,
    /// The BIOS the card has in Bios/: key, name, whether a good copy
    pub bios_on_card: Vec<(&'static str, &'static str, bool, u64)>,
    /// The BIOS the games' needs were worked out without (good on the card
    /// then): looked for again when one of them is gone (recheck)
    #[serde(skip)]
    pub needs_have: std::collections::BTreeSet<&'static str>,
    /// Every BIOS the installer knows (bios.rs), for the page's panel
    pub bios_known: &'static [crate::bios::Bios],
    /// The EmulationStation lists over the games (esmedia.rs), as each game's
    /// media names them by its place here
    pub lists: Vec<ListInfo>,
    #[serde(skip)]
    pub es: Vec<crate::esmedia::List>,
    /// Each found game's media: its list's, by its place in `es`
    #[serde(skip)]
    pub media: Vec<Option<crate::esmedia::GameMedia>>,
    /// What of the lists and media it read (look_media)
    pub looked: MediaLook,
    #[serde(skip)]
    found: Vec<Found>,
    /// What each found game's discs can be made into (convert.rs)
    #[serde(skip)]
    conv: Vec<Vec<convert::Unit>>,
    /// A group the player chose that couldn't be made: its name (as
    /// `path`) and why; its discs stay games of their own
    pub ungrouped: Vec<LeftOut>,
}

/// Discs the player put together as one game (the Make .m3u pane, the
/// Problem fixer's disc steps): its name, and each disc's main file on this
/// computer, in disc order. Made after the look (regroup), from the games
/// it found, so the discs may come from several folders picked; a disc the
/// automatic grouping put in a game is taken out of it
#[derive(Serialize, Deserialize, Clone, Debug, PartialEq, Eq)]
pub struct DiscGroup {
    pub name: String,
    pub discs: Vec<String>,
}

/// What a name in a folder is; neither, a link
#[derive(Clone, Copy)]
struct What {
    file: bool,
    dir: bool,
}

impl What {
    fn of(t: std::fs::FileType) -> What {
        What { file: t.is_file(), dir: t.is_dir() }
    }
}

/// Every file under the picked paths, none hidden, none a link, none in a
/// folder of NOT_GAMES, none on the card itself
fn walk(picked: &[PathBuf], volume: Option<&Path>, files: &mut Vec<PathBuf>, left: &mut Vec<LeftOut>,
        progress: &mut dyn FnMut(ScanProgress), cancelled: &dyn Fn() -> bool) -> bool {
    let card = volume.and_then(|v| v.canonicalize().ok());
    let mut stack: Vec<(PathBuf, usize)> = picked.iter().map(|p| (p.clone(), 0)).collect();
    stack.reverse();
    // Each folder's files by the type its listing gives (no look at each
    // file, which on a network share is a trip to the server each)
    let mut stack: Vec<(PathBuf, usize, Option<What>)> = stack.into_iter().map(|(p, d)| (p, d, None)).collect();
    while let Some((p, depth, kind)) = stack.pop() {
        if cancelled() || files.len() >= MAX_FILES {
            return files.len() >= MAX_FILES;
        }
        let Some(m) = kind.or_else(|| std::fs::symlink_metadata(&p).ok().map(|m| What::of(m.file_type()))) else { continue };
        if depth == 0 {
            // A BIOS folder picked, or a folder or file picked from inside one
            let folders = if m.dir { Some(p.as_path()) } else { p.parent() };
            if folders.is_some_and(|f| f.components().any(|c| bios_folder(&c.as_os_str().to_string_lossy()))) {
                left.push(LeftOut { path: p.display().to_string(), why: "is in a BIOS folder: add BIOS files in the BIOS panel".into() });
                continue;
            }
            if let (Some(card), Ok(real)) = (&card, p.canonicalize()) {
                if real.starts_with(card) || card.starts_with(&real) {
                    left.push(LeftOut { path: p.display().to_string(), why: "is on the card itself".into() });
                    continue;
                }
            }
        }
        if m.file {
            files.push(p);
            progress(ScanProgress::Looking { files: files.len() });
        } else if m.dir && depth < MAX_DEPTH {
            if depth > 0 && (NOT_GAMES.contains(&key(&file_name(&p)).as_str()) || bios_folder(&file_name(&p))) {
                continue;
            }
            // (on a network share, from what was kept of the folder: shareindex.rs)
            let mut kids: Vec<(PathBuf, Option<What>)> = match crate::shareindex::list(&p) {
                Some(Ok(l)) => l.into_iter().filter(|(e, _)| !e.name.starts_with('.'))
                    .map(|(e, link)| (p.join(&e.name), Some(What { file: !e.dir && !link, dir: e.dir }))).collect(),
                Some(Err(_)) => continue,
                None => {
                    let Ok(dir) = std::fs::read_dir(&p) else { continue };
                    dir.filter_map(|e| e.ok())
                        .filter(|e| !e.file_name().to_string_lossy().starts_with('.'))
                        .map(|e| (e.path(), e.file_type().ok().map(What::of)))
                        .collect()
                }
            };
            kids.sort_by(|a, b| a.0.cmp(&b.0));
            stack.extend(kids.into_iter().rev().map(|(k, t)| (k, depth + 1, t)));
        }
    }
    false
}

/// The path of `file` from `dir`, by name: None when it is not under it
fn rel_from(dir: &Path, file: &Path) -> Option<Vec<String>> {
    let rel = file.strip_prefix(dir).ok()?;
    let parts: Vec<String> = rel
        .components()
        .map(|c| match c {
            std::path::Component::Normal(n) => Some(n.to_string_lossy().into_owned()),
            _ => None,
        })
        .collect::<Option<_>>()?;
    (!parts.is_empty()).then_some(parts)
}

/// A name exFAT takes, as the card's volume is (exfat.rs's exfat_name): 1 to
/// 255 UTF-16 units, no control characters, none of "*/:<>?\|
pub fn card_name(name: &str) -> bool {
    let units = name.encode_utf16().count();
    (1..=255).contains(&units)
        && !name.chars().any(|c| (c as u32) < 0x20 || "\"*/:<>?\\|".contains(c))
        && name != "."
        && name != ".."
}

/// The files a sheet names, each one there: a CUE's and a GDI's tracks, a
/// .ccd's .img and .sub, an .mds's .mdf. Err names one that isn't there
fn sheet_files(main: &Path) -> Result<Vec<PathBuf>, String> {
    let dir = main.parent().unwrap_or(Path::new(""));
    let named = match ext(main).as_str() {
        // (one that names none isn't kept)
        "cue" => crate::kept::named("sheet", main, || Some(beehive::disc::cue_files(main)).filter(|l| !l.is_empty())).unwrap_or_default(),
        "gdi" => crate::kept::named("sheet", main, || Some(beehive::disc::gdi_files(main)).filter(|l| !l.is_empty())).unwrap_or_default(),
        "ccd" => ["img", "sub"].iter().map(|e| dir.join(format!("{}.{e}", stem(main)))).filter(|p| crate::shareindex::is_file(p)).collect(),
        "mds" => vec![dir.join(format!("{}.mdf", stem(main)))],
        _ => Vec::new(),
    };
    if matches!(ext(main).as_str(), "cue" | "gdi") && named.is_empty() {
        return Err("names no track files".into());
    }
    for f in &named {
        if !crate::shareindex::is_file(f) {
            return Err(format!("names {}, which is not there", file_name(f)));
        }
    }
    Ok(named)
}

fn size(p: &Path) -> u64 {
    crate::shareindex::size(p)
}

/// A unit: `main` and `extra`, each by its path from main's folder
fn unit(main: &Path, extra: &[PathBuf]) -> Result<Unit, String> {
    unit_in(main.parent().unwrap_or(Path::new("")), main, extra)
}

/// A unit whose files keep their paths from `dir` (a ScummVM game's from
/// its ScummVM folder, so its own folder goes on the card with it)
fn unit_in(dir: &Path, main: &Path, extra: &[PathBuf]) -> Result<Unit, String> {
    let mut files = Vec::new();
    let mut seen = HashSet::new();
    for f in std::iter::once(main).chain(extra.iter().map(PathBuf::as_path)) {
        if !seen.insert(f.to_path_buf()) {
            continue;
        }
        let rel = rel_from(dir, f).ok_or_else(|| format!("names {}, outside its folder", f.display()))?;
        if let Some(bad) = rel.iter().find(|n| !card_name(n)) {
            return Err(format!("has a name the card cannot take: {bad}"));
        }
        files.push((f.to_path_buf(), rel, size(f)));
    }
    Ok(Unit { main: main.to_path_buf(), files })
}

/// The shelf a game's main file goes on, and how that was known; None with
/// the shelves the player can choose from
/// `disc`: its shelf as Beehive's read of it said (convert::Unit's
/// disc_shelf), so a disc Beehive knows isn't read again here
fn decide(main: &Path, ancestors: &[String], msu_md: bool, disc: Option<&'static str>)
    -> Result<(Option<&'static str>, Vec<&'static str>, String, Option<bool>), String> {
    // (what a zip read for its shelf says of an .fds in it, kept: Found::fds)
    let mut fds = None;
    decide_shelf(main, ancestors, msu_md, disc, &mut fds).map(|(t, c, w)| (t, c, w, fds))
}

fn decide_shelf(main: &Path, ancestors: &[String], msu_md: bool, disc: Option<&'static str>, fds: &mut Option<bool>)
    -> Result<(Option<&'static str>, Vec<&'static str>, String), String> {
    let takers = takers(main);
    let e = ext(main);
    let takes = |t: &str| takers.contains(&t);
    if msu_md {
        return Ok((Some("MD"), takers, "an MSU-MD game: a Genesis ROM with its disc".into()));
    }
    if e == "hive" {
        if let Some(t) = by_hive(main).filter(|t| takes(t)) {
            return Ok((Some(t), takers, "its .hive says so".into()));
        }
    }
    if DISCS.contains(&e.as_str()) {
        if let Some(t) = disc.filter(|t| takes(t)).or_else(|| by_disc(main).filter(|t| takes(t))) {
            return Ok((Some(t), takers, "by reading the disc".into()));
        }
    }
    for name in ancestors {
        match folder_shelf(name) {
            Some(t) if takes(t) => return Ok((Some(t), takers, format!("by folder: {name}"))),
            // A zip in a shelf's folder whose core can't open it: that
            // shelf's, packed, never an arcade game by its extension
            Some(t) if e == "zip" => {
                let folder = shelf_of(t).map_or(t, |s| s.folder);
                return Err(format!("is a .{e}, and the {folder} shelf does not take .{e} files: unpack it first"));
            }
            _ => {}
        }
    }
    if let Some(t) = by_extension(main, &takers) {
        return Ok((Some(t), takers, format!("by extension: .{e}")));
    }
    if e == "7z" {
        match in_7z(main) {
            Some(InZip::Game(t)) => return Ok((Some(t), takers, "by the file in its .7z".into())),
            Some(InZip::Nothing) => return Err("is a .7z with no game in it".into()),
            Some(InZip::Could(could)) if !could.is_empty() => return Ok((None, could, String::new())),
            _ => return Err("is a .7z that cannot be read".into()),
        }
    }
    if e == "zip" {
        let read = in_zip(main).map(|(what, f)| {
            *fds = Some(f);
            what
        });
        match read {
            Some(InZip::Game(t)) => return Ok((Some(t), takers, "by the file in its zip".into())),
            Some(InZip::Nothing) => return Err("is a zip with no game in it".into()),
            Some(InZip::Could(could)) if !could.is_empty() => return Ok((None, could, String::new())),
            _ => {}
        }
    }
    Ok((None, takers, String::new()))
}

/// Look through the player's `picked` folders and files for games. `volume`,
/// the card's, is never looked in, and says which games are on it already
/// How far a look through the player's folders has got, for the page: a
/// count that moves at every stage, so a long look never looks stuck; with
/// the system (its shelf's tag) of the game at, where it is known: when
/// reading, the one its folders name, before its file says (none when no
/// folder names one)
#[derive(Serialize, Clone, Debug, PartialEq)]
#[serde(tag = "stage", rename_all = "camelCase")]
pub enum ScanProgress {
    /// Listing the folders: the files found so far
    Looking { files: usize },
    /// Opening each game found, its disc read once: `done` of `total`, and
    /// the one being read
    Reading { done: usize, total: usize, name: String, system: Option<&'static str> },
    /// Putting multi-disc games together
    Sorting { games: usize },
    /// Each game looked for on the card, its files' sizes read there: `done`
    /// of `total` (over a card reader the slowest part of a big folder's look)
    Checking { done: usize, total: usize, system: Option<&'static str> },
    /// Each game's game list (gamelist.xml) entry, covers and video looked
    /// for beside it, then each list's media folders added up: `done` of
    /// `total` (over a network share many small looks, a long wait)
    Media { done: usize, total: usize, system: Option<&'static str> },
}

/// The speed tests' games (main.rs's and games.rs's): `each` of every
/// folder of `from` (":"-separated; "=same" after one, sent as they are),
/// each made into the best it can be: .hive, .chd, .zip
#[cfg(test)]
pub(crate) fn speed_jobs(from: &str, each: usize, reuse: bool) -> Vec<Job> {
    let mut jobs = Vec::new();
    for dir in from.split(':') {
        let (dir, same) = dir.strip_suffix("=same").map_or((dir, false), |d| (d, true));
        let t = Instant::now();
        let s = scan(&[PathBuf::from(dir)], None, &mut |_| {}, &|| false);
        println!("{dir}: {} games, looked through in {:.1} s", s.games.len(), t.elapsed().as_secs_f64());
        for g in s.games.iter().filter(|g| g.tag.is_some()).take(each) {
            let tag = g.tag.clone().unwrap();
            let makes = &g.makes[&tag];
            let best = [Make::Hive, Make::Chd, Make::Zip, Make::Same].into_iter().find(|m| makes.contains(m)).unwrap();
            let make = if same && makes.contains(&Make::Same) { Make::Same } else { best };
            let p = Pick { id: g.id, tag, make, preset: handheld(), overwrite: true, reuse, cover: None, replace_cover: false, no_cover: false, no_video: false, video: None, scummvm: None };
            jobs.push(s.job(&p).unwrap());
        }
    }
    jobs
}

#[cfg(test)]
pub(crate) fn scan(picked: &[PathBuf], volume: Option<&Path>, progress: &mut dyn FnMut(ScanProgress),
            cancelled: &dyn Fn() -> bool) -> Scan {
    let card = volume.map(CardIndex::read);
    scan_with(picked, card.as_ref(), MediaLook::ALL, progress, cancelled)
}

/// A look, reading of the games' lists and media what `look` asks (the
/// page's Covers and videos switches)
/// `card`: the card's files, read once (cardindex.rs), the games looked for
/// there
pub fn scan_with(picked: &[PathBuf], card: Option<&CardIndex>, look: MediaLook, progress: &mut dyn FnMut(ScanProgress),
            cancelled: &dyn Fn() -> bool) -> Scan {
    let volume = card.map(|c| c.volume.as_path());
    let mut out = Scan::default();
    out.folders = picked.iter().filter(|p| p.is_dir()).map(|p| p.to_string_lossy().into_owned()).collect();
    for p in picked {
        crate::shareindex::ahead(p, cancelled);
    }
    let mut files = Vec::new();
    out.cut = walk(picked, volume, &mut files, &mut out.left_out, &mut *progress, cancelled);
    out.bios_on_card = card.map(crate::bios::on_card).unwrap_or_default();
    out.card_read = card.map_or(0, |c| c.read);
    out.bios_known = crate::bios::ALL;
    // Each file's folders, nearest first, up to the folder picked (named too)
    let roots: Vec<PathBuf> = picked.iter().map(|p| if p.is_dir() { p.clone() } else { p.parent().map(Path::to_path_buf).unwrap_or_default() }).collect();
    let ancestors = |f: &Path| -> Vec<String> {
        let root = roots.iter().filter(|r| f.starts_with(r)).max_by_key(|r| r.components().count());
        let mut names = Vec::new();
        let mut at = f.parent();
        while let Some(d) = at {
            names.push(file_name(d));
            if Some(d) == root.map(PathBuf::as_path) {
                break;
            }
            at = d.parent();
        }
        names
    };
    // A ScummVM folder is copied whole, nothing in it read or left out (a
    // game's INSTALL.EXE is no PlayStation game, a .bin no disc): each folder
    // in it one game, as the card's list reads them (cardgames.rs), its
    // .scummvm file its main one, else its first; the files loose beside
    // them one more. Each keeps its path from the ScummVM folder
    let mut scumm: BTreeMap<PathBuf, (PathBuf, Vec<PathBuf>)> = BTreeMap::new();
    // (its game and its ScummVM folder: the same for every file in a folder,
    // so worked out once for each)
    let in_scumm = |f: &Path| -> Option<(PathBuf, PathBuf)> {
        let mut at = f.parent();
        let mut child: Option<&Path> = None;
        for name in &ancestors(f) {
            let d = at?;
            if folder_shelf(name) == Some("SCUMMVM") {
                return Some((child.unwrap_or(d).to_path_buf(), d.to_path_buf()));
            }
            child = Some(d);
            at = d.parent();
        }
        None
    };
    let mut by_folder: HashMap<PathBuf, Option<(PathBuf, PathBuf)>> = HashMap::new();
    files.retain(|f| {
        let folder = f.parent().unwrap_or(Path::new(""));
        if !by_folder.contains_key(folder) {
            by_folder.insert(folder.to_path_buf(), in_scumm(f));
        }
        let Some((game, dir)) = &by_folder[folder] else { return true };
        scumm.entry(game.clone()).or_insert_with(|| (dir.clone(), Vec::new())).1.push(f.clone());
        false
    });
    // A BIOS file the installer knows by its name, outside a BIOS folder,
    // is no game either (scph5501.bin would be one for a shelf that takes
    // .bin); it is added in the BIOS panel, as every BIOS file is
    files.retain(|f| crate::bios::found(f).is_none());
    let mut claimed: HashSet<PathBuf> = HashSet::new();
    // (the songs and videos among the files no shelf takes, and whether each is a video)
    let mut av: Vec<(PathBuf, bool)> = Vec::new();
    let mut found: Vec<Found> = Vec::new();
    let by_lower: HashMap<String, PathBuf> =
        files.iter().map(|f| (f.to_string_lossy().to_lowercase(), f.clone())).collect();
    let sibling = |f: &Path, e: &str| -> Option<PathBuf> {
        let want = f.with_file_name(format!("{}.{e}", stem(f)));
        by_lower.get(&want.to_string_lossy().to_lowercase()).cloned()
    };
    let left = |out: &mut Scan, f: &Path, why: String| out.left_out.push(LeftOut { path: f.display().to_string(), why });

    // (several at once: files of types written in place are each looked at)
    let scumm: Vec<(PathBuf, PathBuf, Vec<PathBuf>)> = scumm.into_iter().map(|(game, (dir, mut in_it))| {
        in_it.sort();
        (game, dir, in_it)
    }).collect();
    let units = crate::several::each(&scumm, cancelled, |(_, dir, in_it)| {
        unit_in(dir, in_it.iter().find(|f| ext(f) == "scummvm").unwrap_or(&in_it[0]), in_it)
    }, |_| ());
    for ((game, dir, _), u) in scumm.into_iter().zip(units) {
        let loose = game == dir;
        match u.unwrap_or_else(|| Err("was not read: the look was stopped".into())) {
            Ok(u) => found.push(Found {
                name: if loose { format!("{} (loose files)", file_name(&dir)) } else { file_name(&game) },
                units: vec![u], title: None, tag: Some("SCUMMVM"), choices: vec!["SCUMMVM"],
                why: "by folder: a ScummVM game, copied whole".into(), fds: None, whole: true, fetch: None }),
            Err(why) => left(&mut out, &game, why),
        }
    }

    // A disc and the files its sheet names
    let disc_unit = |f: &Path| -> Result<Unit, String> { sheet_files(f).and_then(|named| unit(f, &named)) };
    // What each unit can be made into (convert.rs), from Beehive's one read
    // of it, which also says a disc's shelf; kept for out.conv, by its file
    let mut convs: HashMap<PathBuf, convert::Unit> = HashMap::new();
    let read = |u: &Unit| -> convert::Unit {
        let paths: Vec<PathBuf> = u.files.iter().map(|f| f.0.clone()).collect();
        convert::unit(&u.main, &paths)
    };
    type Decided = Result<(Option<&'static str>, Vec<&'static str>, String, Option<bool>), String>;
    let system = |f: &Path| ancestors(f).iter().find_map(|n| folder_shelf(n));

    // 1. Playlists, with their discs, several opened at once (several.rs).
    // The count is of every game in the look: those the lists claim come off
    // it once they are read
    let playlists: Vec<&PathBuf> = files.iter().filter(|f| ext(f) == "m3u").collect();
    let at_most = files.iter().filter(|f| !takers(f).is_empty()).count();
    let mut done = 0;
    let lists = crate::several::each(&playlists, cancelled, |f| -> Result<(Vec<Unit>, Vec<convert::Unit>, Decided), String> {
        let discs = match crate::kept::named("m3u", f, || beehive::multidisc::read_m3u(f).ok().filter(|l| !l.is_empty())) {
            Some(l) => l,
            None => beehive::multidisc::read_m3u(f).map_err(|e| format!("{e:#}"))?,
        };
        if discs.is_empty() {
            return Err("lists no discs".into());
        }
        let units: Vec<Unit> = discs
            .iter()
            .map(|d| if crate::shareindex::is_file(d) { disc_unit(d) } else { Err(format!("lists {}, which is not there", file_name(d))) })
            .collect::<Result<_, _>>()?;
        let read: Vec<convert::Unit> = units.iter().map(read).collect();
        let d = decide(&units[0].main, &ancestors(&units[0].main), false, read[0].disc_shelf().and_then(tag_of));
        Ok((units, read, d))
    }, |f| {
        done += 1;
        progress(ScanProgress::Reading { done, total: playlists.len() + at_most, name: stem(f), system: system(f) });
    });
    for (f, list) in playlists.into_iter().zip(lists) {
        let Some(list) = list else { continue };
        claimed.insert(f.clone());
        match list {
            Ok((units, read, decided)) => {
                for (u, c) in units.iter().zip(read) {
                    claimed.extend(u.files.iter().map(|(p, _, _)| p.clone()));
                    convs.insert(u.main.clone(), c);
                }
                let (tag, choices, why, fds) = match decided {
                    Ok(d) => d,
                    Err(why) => {
                        left(&mut out, f, why);
                        continue;
                    }
                };
                // The game's shelf must take every disc's file
                let tag = tag.filter(|t| units.iter().all(|u| takers(&u.main).contains(t)));
                let title = stem(f);
                if !card_name(&format!(".{title}")) || !card_name(&format!("{title}.m3u")) {
                    left(&mut out, f, format!("has a name the card cannot take: {title}"));
                    continue;
                }
                found.push(Found { name: title.clone(), units, title: Some(title), tag, choices, why, fds, whole: false, fetch: None });
            }
            Err(why) => left(&mut out, f, why),
        }
    }
    // 2. An MSU-MD ROM claims its disc; an MSU-1 ROM its .msu and tracks
    let mut msu_md: HashSet<PathBuf> = HashSet::new();
    let mut extras: HashMap<PathBuf, Vec<PathBuf>> = HashMap::new();
    let mut tracks: HashMap<&Path, Vec<&PathBuf>> = HashMap::new();
    for f in files.iter().filter(|f| ext(f) == "pcm") {
        tracks.entry(f.parent().unwrap_or(Path::new(""))).or_default().push(f);
    }
    for f in &files {
        if claimed.contains(f) {
            continue;
        }
        match ext(f).as_str() {
            "md" | "gen" | "bin" | "smd" => {
                if let Some(disc) = sibling(f, "cue").or_else(|| sibling(f, "chd")).filter(|d| !claimed.contains(d)) {
                    let mut with = vec![disc.clone()];
                    if ext(&disc) == "cue" {
                        with.extend(sheet_files(&disc).unwrap_or_default());
                    }
                    // A disc's own track, named by its sheet, is no cartridge
                    if with.contains(f) {
                        continue;
                    }
                    claimed.extend(with.iter().cloned());
                    msu_md.insert(f.clone());
                    extras.insert(f.clone(), with);
                }
            }
            "sfc" | "smc" => {
                if let Some(msu) = sibling(f, "msu") {
                    let s = stem(f).to_lowercase();
                    let mut with = vec![msu];
                    with.extend(tracks.get(f.parent().unwrap_or(Path::new(""))).into_iter().flatten().filter(|g| {
                        let gs = stem(g).to_lowercase();
                        gs.strip_prefix(&s).and_then(|r| r.strip_prefix('-')).is_some_and(|n| n.bytes().all(|b| b.is_ascii_digit()) && !n.is_empty())
                    }).map(|g| (*g).clone()));
                    claimed.extend(with.iter().cloned());
                    extras.insert(f.clone(), with);
                }
            }
            _ => {}
        }
    }
    // 3. Sheets claim their tracks
    for f in &files {
        if claimed.contains(f) || !matches!(ext(f).as_str(), "cue" | "gdi" | "ccd" | "mds") {
            continue;
        }
        if let Ok(named) = sheet_files(f) {
            claimed.extend(named.into_iter().filter(|n| n != f));
        }
    }
    // 4. Every other file a shelf takes is a game. A .md only in a Genesis
    // or Mega Drive folder, or with its MSU-MD disc: elsewhere most are
    // notes (Markdown, a README.md)
    let notes = |f: &Path| ext(f) == "md" && !msu_md.contains(f) && !ancestors(f).iter().any(|n| folder_shelf(n) == Some("MD"));
    let game_file = |f: &Path| !takers(f).is_empty() && !notes(f);
    let (games, others): (Vec<&PathBuf>, Vec<&PathBuf>) = files.iter().filter(|f| !claimed.contains(*f)).partition(|f| game_file(f));
    for f in others {
        out.other += 1;
        if let Some(video) = crate::audio::av_of(&ext(f)) {
            av.push((f.clone(), video));
        }
    }
    let total = done + games.len();
    let fds_asked = !crate::bios::good(&out.bios_on_card).contains("NES-fds");
    let read_games = crate::several::each(&games, cancelled, |f| -> Result<(Unit, convert::Unit, Decided), String> {
        let u = match extras.get(*f) {
            Some(with) => unit(f, with),
            None => disc_unit(f),
        }?;
        let c = read(&u);
        let mut d = decide(f, &ancestors(f), msu_md.contains(*f), c.disc_shelf().and_then(tag_of));
        // (a NES zip opened here, with the rest, for the BIOS its game needs: finish asks)
        if let Ok((Some("NES"), _, _, fds @ None)) = &mut d {
            if fds_asked && ext(f) == "zip" {
                *fds = zip_names(f).map(|n| has_fds(&n));
            }
        }
        Ok((u, c, d))
    }, |f| {
        done += 1;
        progress(ScanProgress::Reading { done, total, name: stem(f), system: system(f) });
    });
    for (f, g) in games.into_iter().zip(read_games) {
        match g {
            Some(Ok((u, c, decided))) => {
                convs.insert(u.main.clone(), c);
                match decided {
                    Ok((tag, choices, why, fds)) => found.push(Found { name: stem(f), units: vec![u], title: None, tag, choices, why, fds, whole: false, fetch: None }),
                    Err(why) => left(&mut out, f, why),
                }
            }
            Some(Err(why)) => left(&mut out, f, why),
            // (stopped before it was read)
            None => {}
        }
    }
    finish(&mut out, found, convs, card, picked, look, progress);
    // The songs and videos no game claimed, a game's own media left out;
    // whole: no claimed song or video shares their folder
    let media: HashSet<&PathBuf> = out.media.iter().flatten().flat_map(|m| m.covers.iter().chain(&m.videos).map(|c| &c.0)).collect();
    let loose: HashSet<&PathBuf> = av.iter().map(|a| &a.0).filter(|f| !media.contains(f)).collect();
    let shared = |dir: Option<&Path>| files.iter().any(|g| g.parent() == dir && crate::audio::av_of(&ext(g)).is_some() && !loose.contains(g));
    out.av = av.iter().filter(|a| loose.contains(&a.0)).map(|(f, video)| AvLoose { path: f.display().to_string(), video: *video, whole: !shared(f.parent()) }).collect();
    out
}

/// The look's last steps, a folder's or an old card's (from_card.rs): discs
/// named "(Disc N)" put together, what each game can be made into (`convs`,
/// by each unit's main file; read here where it isn't there) and the BIOS it
/// needs, each looked for on the card, and its list's media
fn finish(out: &mut Scan, mut found: Vec<Found>, mut convs: HashMap<PathBuf, convert::Unit>, card: Option<&CardIndex>,
          picked: &[PathBuf], look: MediaLook, progress: &mut dyn FnMut(ScanProgress)) {
    progress(ScanProgress::Sorting { games: found.len() });
    // 5. Discs named "(Disc N)" in one folder (or each in a folder named for
    // it), for one shelf, are one game once all are there, as Beehive groups
    // them (beehive::multidisc::named_disc, whole_set). A disc from a folder
    // of its own keeps that folder in the game's, so two discs' same-named
    // files stay apart.
    type Set = (PathBuf, String, Option<&'static str>);
    let mut sets: HashMap<Set, Vec<(usize, usize, Option<String>)>> = HashMap::new();
    for (i, g) in found.iter().enumerate() {
        let main = &g.units[0].main;
        if g.title.is_none() && g.units.len() == 1 && DISC_LIKE.contains(&ext(main).as_str()) {
            if let Some(d) = beehive::multidisc::named_disc(main) {
                if d.own_folder.as_deref().is_some_and(|n| !card_name(n)) {
                    continue;
                }
                sets.entry((d.folder, d.title, g.tag)).or_default().push((i, d.disc, d.own_folder));
            }
        }
    }
    let mut gone = HashSet::new();
    let mut sets: Vec<_> = sets.into_iter()
        .filter(|(_, v)| beehive::multidisc::whole_set(&v.iter().map(|(_, d, _)| *d).collect::<Vec<_>>()))
        .collect();
    sets.sort_by_key(|(_, v)| v.iter().map(|(i, _, _)| *i).min());
    for ((_, title, _), mut discs) in sets {
        discs.sort_by_key(|(_, d, _)| *d);
        let first = discs[0].0;
        let units = discs.iter().map(|(i, _, own)| {
            let mut u = found[*i].units[0].clone();
            if let Some(own) = own {
                for f in &mut u.files {
                    f.1.insert(0, own.clone());
                }
            }
            u
        }).collect();
        let g = Found { name: title.clone(), units, title: Some(title), ..found[first].clone() };
        gone.extend(discs.iter().map(|(i, _, _)| *i));
        found.push(g);
    }
    let mut kept: Vec<Found> = found.into_iter().enumerate().filter(|(i, _)| !gone.contains(i)).map(|(_, g)| g).collect();
    kept.sort_by_key(|g| g.name.to_lowercase());
    out.conv = kept.iter().map(|g| {
        g.units.iter().map(|u| convs.remove(&u.main).unwrap_or_else(|| {
            let files: Vec<PathBuf> = u.files.iter().map(|f| f.0.clone()).collect();
            convert::unit(&u.main, &files)
        })).collect()
    }).collect();
    out.found = kept;
    let total = out.found.len();
    // What each game can be made into, and the BIOS it needs, worked out
    // several games at a time: one that wasn't read for it above is opened
    // now, and over a network share each open waits on the network
    // (measured: 1,684 NES zips, 14.3 s one at a time, 1.9 s eight at a
    // time); then each game looked for on the card, in order
    // (none for a BIOS the card already has a good copy of: no zip opened for it)
    out.needs_have = crate::bios::good(&out.bios_on_card);
    let wants: Vec<(BTreeMap<String, Vec<Make>>, BTreeMap<String, String>)> = {
        let have = &out.needs_have;
        let all: Vec<(&Found, &Vec<convert::Unit>)> = out.found.iter().zip(&out.conv).collect();
        crate::several::each(&all, &|| false, |(g, c)| wants(g, c, have), |_| ()).into_iter().flatten().collect()
    };
    out.games = out.found.iter().zip(&out.conv).zip(wants).enumerate().map(|(id, ((g, c), (makes, needs)))| {
        if card.is_some() {
            progress(ScanProgress::Checking { done: id, total, system: g.tag });
        }
        game(id, g, c, makes, needs, card)
    }).collect();
    look_media(out, picked, look, progress);
}

/// The look's step 6: each game's EmulationStation list and media
/// (esmedia.rs), as much as `look` asks, read again from the start: the
/// nearest gamelist.xml over its first file, up to the folder picked; its
/// entry, covers and video there. With none of them asked, no list is read
/// at all
pub fn look_media(out: &mut Scan, picked: &[PathBuf], look: MediaLook, progress: &mut dyn FnMut(ScanProgress)) {
    out.media.clear();
    out.lists.clear();
    out.es.clear();
    for g in &mut out.games {
        g.media = None;
    }
    out.looked = look;
    let games_n = out.found.len();
    if look == MediaLook::NONE {
        out.media = vec![None; games_n];
        return;
    }
    let roots: Vec<PathBuf> = picked.iter().map(|p| if p.is_dir() { p.clone() } else { p.parent().map(Path::to_path_buf).unwrap_or_default() }).collect();
    let mut lists: Vec<crate::esmedia::List> = Vec::new();
    let mut list_at: HashMap<PathBuf, Option<usize>> = HashMap::new();
    let list_in = |d: &Path| ["gamelist.xml", "gameList.xml"].iter().map(|n| d.join(n)).find(|p| crate::shareindex::is_file(p)).and_then(|p| crate::esmedia::read(&p));
    // (the lists in the games' own folders, where most are, read several at once)
    let mut own: Vec<&Path> = out.found.iter().filter_map(|g| g.units.first()?.main.parent()).collect();
    own.sort();
    own.dedup();
    let mut read: HashMap<&Path, Option<crate::esmedia::List>> = own.iter().copied()
        .zip(crate::several::each(&own, &|| false, |d| list_in(d), |_| ()).into_iter().map(Option::flatten)).collect();
    let mut by_path: Vec<crate::esmedia::ByPath> = Vec::new();
    for (id, g) in out.found.iter().enumerate() {
        progress(ScanProgress::Media { done: id, total: games_n, system: g.tag });
        let Some(u) = g.units.first() else { out.media.push(None); continue };
        let root = roots.iter().filter(|r| u.main.starts_with(r)).max_by_key(|r| r.components().count()).cloned();
        let mut li = None;
        let mut at = u.main.parent();
        while let Some(d) = at {
            let got = *list_at.entry(d.to_path_buf()).or_insert_with(|| {
                read.remove(d).unwrap_or_else(|| list_in(d)).map(|l| {
                    by_path.push(crate::esmedia::ByPath::of(&l));
                    lists.push(l);
                    lists.len() - 1
                })
            });
            if got.is_some() || root.as_deref() == Some(d) {
                li = got;
                break;
            }
            at = d.parent();
        }
        let media = li.map(|li| {
            let list = &lists[li];
            let rels: Vec<Vec<String>> = g.units.iter().filter_map(|u| rel_from(&list.dir, &u.main)).collect();
            crate::esmedia::find_by(list, &by_path[li], li, &rels, look.covers, look.videos)
        });
        if let Some(m) = &media {
            out.games[id].media = Some(MediaInfo { list: m.list, entry: m.entry.is_some(), covers: m.cover_bytes(), videos: m.video_bytes() });
        }
        out.media.push(media);
    }
    // (each list's folders counted as one game more)
    let total = games_n + lists.len();
    // (each list's covers and videos are its games', each once, kept for the
    // copy: an entry whose game isn't there brings none)
    out.lists = lists.iter_mut().enumerate().map(|(k, l)| {
        progress(ScanProgress::Media { done: games_n + k, total, system: None });
        let named = crate::esmedia::of_games(k, &out.media, look.covers, look.videos);
        let all = named.files.clone();
        l.named = Some(named);
        ListInfo {
            dir: l.dir.display().to_string(),
            entries: l.entries.len(),
            covers: all.iter().filter(|a| !a.2).map(|a| a.1).sum(),
            videos: all.iter().filter(|a| a.2).map(|a| a.1).sum(),
        }
    }).collect();
    out.es = lists;
}

/// Looks through each folder apart, kept, joined into one (main.rs keeps
/// each folder's look, so adding a folder looks through that one only): in
/// their order, each one's games numbered on from the ones before, its
/// game lists after theirs. Each look was against the same card
pub fn merge(parts: Vec<Scan>) -> Scan {
    // (what of the media every part read: a part reads it again when not)
    let looked = parts.iter().map(|p| p.looked).reduce(|a, b| MediaLook { details: a.details && b.details, covers: a.covers && b.covers, videos: a.videos && b.videos });
    let mut out = Scan { bios_known: crate::bios::ALL, looked: looked.unwrap_or(MediaLook::ALL), ..Default::default() };
    for p in parts {
        let (games, lists) = (out.games.len(), out.es.len());
        out.games.extend(p.games.into_iter().map(|mut g| {
            g.id += games;
            if let Some(m) = &mut g.media {
                m.list += lists;
            }
            g
        }));
        out.media.extend(p.media.into_iter().map(|m| m.map(|mut m| { m.list += lists; m })));
        out.found.extend(p.found);
        out.conv.extend(p.conv);
        out.lists.extend(p.lists);
        out.es.extend(p.es);
        out.left_out.extend(p.left_out);
        out.other += p.other;
        out.av.extend(p.av);
        out.cut |= p.cut;
        out.folders.extend(p.folders);
        out.ungrouped.extend(p.ungrouped);
        out.bios_on_card = p.bios_on_card;
        out.needs_have.extend(p.needs_have);
    }
    out
}

/// What game `g` can be made into on each shelf it can go on, and the BIOS
/// it needs there, by key: none the card has a good copy of (`have`)
fn wants(g: &Found, conv: &[convert::Unit], have: &std::collections::BTreeSet<&'static str>) -> (BTreeMap<String, Vec<Make>>, BTreeMap<String, String>) {
    let makes: BTreeMap<String, Vec<Make>> = g.choices.iter().chain(g.tag.iter())
        .map(|t| (t.to_string(), makes_on(g, conv, t)))
        .filter(|(_, m)| !m.is_empty())
        .collect();
    let needs: BTreeMap<String, String> = match g.units.first() {
        // (on the shelf decided for it, else on each it could go on: a Game Boy zip isn't opened for what it would need as
        // a NES game)
        Some(u) => makes.keys().filter(|t| g.tag.is_none_or(|d| d == t.as_str())).filter_map(|t| crate::bios::needs_unless(t, &u.main, g.fds, have).map(|k| (t.clone(), k.to_string()))).collect(),
        None => BTreeMap::new(),
    };
    (makes, needs)
}

fn game(id: usize, g: &Found, conv: &[convert::Unit], makes: BTreeMap<String, Vec<Make>>, needs: BTreeMap<String, String>,
        card: Option<&CardIndex>) -> Game {
    let files: Vec<&(PathBuf, Vec<String>, u64)> = g.units.iter().flat_map(|u| &u.files).collect();
    // (as Beehive read it: its game an MSU-1 set or an MSU-MD disc)
    let msu = conv.first().and_then(|c| match c.msu()? {
        ("MSU-1", tracks) => Some(Msu { kind: "MSU-1", tracks, disc: None }),
        ("MSU-MD", _) => Some(Msu {
            kind: "MSU-MD",
            tracks: 0,
            disc: files.iter().map(|f| file_name(&f.0)).find(|n| matches!(ext(Path::new(n)).as_str(), "cue" | "chd")),
        }),
        _ => None,
    });
    let card_state = card_state(g, &makes, card);
    Game {
        msu,
        needs,
        path: g.units.first().map(|u| u.main.to_string_lossy().into_owned()).unwrap_or_default(),
        disc_names: if g.units.len() > 1 { g.units.iter().map(|u| file_name(&u.main)).collect() } else { Vec::new() },
        media: None,
        id,
        name: g.name.clone(),
        tag: g.tag.filter(|t| makes.contains_key(*t)).map(str::to_string),
        choices: g.choices.iter().filter(|t| makes.contains_key(**t)).map(|t| t.to_string()).collect(),
        info: convert::info(conv),
        makes,
        why: g.why.clone(),
        bytes: files.iter().map(|f| f.2).sum(),
        files: files.len(),
        discs: g.units.len(),
        card: card_state.0,
        card_as: card_state.1,
        card_bytes: card_bytes(g, card_state, card),
    }
}

/// What game `g` can be made into on shelf `tag`: a .7z as it is where the
/// shelf takes .7z, else as a .zip where it takes .zip, else its one game
/// file unpacked; anything else as it is, or into each format Beehive can
/// make of every disc that the shelf lists
fn makes_on(g: &Found, conv: &[convert::Unit], tag: &str) -> Vec<Make> {
    let Some(shelf) = shelf_of(tag) else { return Vec::new() };
    // a ScummVM game's folder: copied as it is, never made into anything
    if g.whole {
        return vec![Make::Same];
    }
    let takes = |e: &str| shelf.exts.contains(&e);
    if conv.iter().any(|u| u.sevenz.is_some()) {
        return if takes("7z") {
            vec![Make::Same]
        } else if takes("zip") {
            vec![Make::Zip]
        } else if conv.iter().all(|u| u.sevenz.as_ref().is_some_and(|e| convert::one_game(e, shelf.exts).is_some())) {
            vec![Make::Unpack]
        } else {
            Vec::new()
        };
    }
    let mut out = Vec::new();
    if g.units.iter().all(|u| takers(&u.main).contains(&tag)) {
        out.push(Make::Same);
    }
    for m in convert::info(conv).makes {
        if m.extension().is_some_and(&takes) && matches!(m, Make::Hive | Make::Chd) {
            out.push(m);
        }
    }
    out
}

/// A game laid out on a shelf: each file's path under Roms/<folder>, and the
/// playlist's name and text for a multi-disc one
#[derive(Clone, Debug)]
pub struct Placed {
    pub folder: &'static str,
    pub files: Vec<(PathBuf, Vec<String>, u64)>,
    pub playlist: Option<(String, String)>,
    /// A file whose text goes on the card in place of its own: a ScummVM
    /// game's .scummvm, edited on its sheet (the file here is left as it
    /// is). Its index in `files`, and the text
    pub edit: Option<(usize, String)>,
}

/// `g` on shelf `tag`: a multi-disc game, on a shelf that takes .m3u, in a
/// hidden folder named after it with the playlist beside it; anything else
/// as it is
fn place(g: &Found, tag: &str) -> Placed {
    let shelf = shelf_of(tag).expect("a shelf's tag");
    let multi = g.units.len() > 1 || g.title.is_some();
    match &g.title {
        Some(title) if multi && shelf.exts.contains(&"m3u") => {
            let (files, text) = hidden_set(title, &g.units);
            Placed { folder: shelf.folder, files, playlist: Some((format!("{title}.m3u"), text)), edit: None }
        }
        _ => Placed {
            folder: shelf.folder,
            files: g.units.iter().flat_map(|u| u.files.clone()).collect(),
            playlist: None,
            edit: None,
        },
    }
}

/// A multi-disc game's discs laid out as Beehive lays one out: every file
/// in the hidden folder ".<title>", and the playlist's text, a line for
/// each disc's main file in order (".<title>/<disc>")
fn hidden_set(title: &str, units: &[Unit]) -> (Vec<(PathBuf, Vec<String>, u64)>, String) {
    let hidden = format!(".{title}");
    let files = units.iter().flat_map(|u| &u.files).map(|(p, rel, n)| {
        (p.clone(), std::iter::once(hidden.clone()).chain(rel.iter().cloned()).collect(), *n)
    }).collect();
    let text: String = units.iter().map(|u| format!("{hidden}/{}\n", u.files[0].1.join("/"))).collect();
    (files, text)
}

/// Discs put together as one game's, in order: a disc from a folder named
/// for it alone keeps that folder (named_disc's own_folder, as the
/// automatic grouping does), and no two of their files may land on one
/// name in the game's folder (exFAT's names are case-blind)
fn as_set(units: Vec<Unit>) -> Result<Vec<Unit>, String> {
    let mut seen = HashSet::new();
    let mut out = Vec::new();
    for mut u in units {
        if let Some(own) = beehive::multidisc::named_disc(&u.main).and_then(|d| d.own_folder) {
            if !card_name(&own) {
                return Err(format!("has a name the card cannot take: {own}"));
            }
            for f in &mut u.files {
                f.1.insert(0, own.clone());
            }
        }
        for f in &u.files {
            let at = f.1.join("/").to_lowercase();
            if !seen.insert(at) {
                return Err(format!("two discs have a file named {}", f.1.join("/")));
            }
        }
        out.push(u);
    }
    Ok(out)
}

/// A disc's unit as found alone: the folder named for it alone that the
/// automatic grouping (or as_set) put in front of its files taken off again
fn plain(mut u: Unit) -> Unit {
    if let Some(own) = beehive::multidisc::named_disc(&u.main).and_then(|d| d.own_folder) {
        if u.files.iter().all(|f| f.1.len() > 1 && f.1[0] == own) {
            for f in &mut u.files {
                f.1.remove(0);
            }
        }
    }
    u
}

/// The player's disc groups made in a look's games (scan_games, after the
/// folders' looks are joined, so a group's discs may come from several of
/// them): each group one game of its discs in its order, under its name.
/// A disc is taken from the game it was found in; the discs of a game left
/// are each a game of their own (the group it was split from no longer
/// whole). A group that can't be made is listed in `ungrouped` and changes
/// nothing. The games' media are looked for again after (look_media)
pub fn regroup(out: &mut Scan, picked: &[PathBuf], groups: &[DiscGroup], card: Option<&CardIndex>) {
    if groups.is_empty() {
        return;
    }
    // each found game with what it can be made into, and its game for the
    // page where nothing of it changed
    let mut entries: Vec<Entry> = std::mem::take(&mut out.found)
        .into_iter()
        .zip(std::mem::take(&mut out.conv))
        .zip(std::mem::take(&mut out.games).into_iter().map(Some))
        .map(|((f, c), g)| (f, c, g))
        .collect();
    for grp in groups {
        match chosen_set(&entries, grp) {
            Ok((used, made)) => {
                // the games the discs came from: what's left of each, a
                // game of its own for each disc
                let mut from: Vec<usize> = used.iter().map(|(e, _)| *e).collect();
                from.sort_unstable();
                from.dedup();
                let mut left = Vec::new();
                for &e in &from {
                    let (f, c, _) = &entries[e];
                    for (k, (u, cu)) in f.units.iter().zip(c).enumerate() {
                        if !used.contains(&(e, k)) {
                            let u = plain(u.clone());
                            left.push((Found { name: stem(&u.main), units: vec![u], title: None, ..f.clone() }, vec![cu.clone()], None));
                        }
                    }
                }
                for &e in from.iter().rev() {
                    entries.remove(e);
                }
                entries.extend(left);
                entries.push((made.0, made.1, None));
            }
            Err(why) => out.ungrouped.push(LeftOut { path: grp.name.clone(), why }),
        }
    }
    entries.sort_by_key(|(f, _, _)| f.name.to_lowercase());
    for (id, (f, c, g)) in entries.into_iter().enumerate() {
        let g = match g {
            Some(mut g) => {
                g.id = id;
                g
            }
            None => {
                let (makes, needs) = wants(&f, &c, &out.needs_have);
                game(id, &f, &c, makes, needs, card)
            }
        };
        out.found.push(f);
        out.conv.push(c);
        out.games.push(g);
    }
    let look = out.looked;
    look_media(out, picked, look, &mut |_| {});
}

/// A found game with what its discs can be made into, and its game for
/// the page where nothing of it changed (regroup)
type Entry = (Found, Vec<convert::Unit>, Option<Game>);

/// The game a player's group makes, and where each of its discs was (its
/// game's place in `entries`, the disc's in that game); Err says why it
/// can't be made
type Chosen = (Vec<(usize, usize)>, (Found, Vec<convert::Unit>));
fn chosen_set(entries: &[Entry], grp: &DiscGroup) -> Result<Chosen, String> {
    if grp.name.trim().is_empty() || !card_name(&format!(".{}", grp.name)) || !card_name(&format!("{}.m3u", grp.name)) {
        return Err(format!("has a name the card cannot take: {}", grp.name));
    }
    if grp.discs.is_empty() {
        return Err("names no discs".into());
    }
    let mut used = Vec::new();
    for d in &grp.discs {
        let want = Path::new(d);
        let at = entries.iter().enumerate().find_map(|(e, (f, _, _))| f.units.iter().position(|u| u.main == want).map(|k| (e, k)))
            .ok_or_else(|| format!("{} is not a disc found here", file_name(want)))?;
        if used.contains(&at) {
            return Err(format!("names {} twice", file_name(want)));
        }
        used.push(at);
    }
    let units = as_set(used.iter().map(|&(e, k)| plain(entries[e].0.units[k].clone())).collect())?;
    let conv = used.iter().map(|&(e, k)| entries[e].1[k].clone()).collect();
    let first = &entries[used[0].0].0;
    // The game's shelf must take every disc's file
    let fits = |t: &&'static str| units.iter().all(|u| takers(&u.main).contains(t));
    let tag = first.tag.filter(fits);
    let choices = first.choices.iter().copied().filter(fits).collect();
    Ok((used, (Found { name: grp.name.clone(), units, title: Some(grp.name.clone()), tag, choices, why: first.why.clone(), fds: None, whole: false, fetch: None }, conv)))
}

/// The playlist the copy would write for discs `paths` on this computer,
/// in order, as one game (the Make .m3u pane's, nothing written): its
/// name, the playlist's name and text, and each file with its path in the
/// shelf's folder on the card. `name`: the player's, else the name the
/// discs share without "(Disc N)", else the first one's
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct M3uPlan {
    pub name: String,
    pub m3u: String,
    pub text: String,
    pub files: Vec<(String, String)>,
}

pub fn m3u_plan(paths: &[PathBuf], name: Option<&str>) -> Result<M3uPlan, String> {
    let first = paths.first().ok_or("No discs chosen.")?;
    let titled = |p: &Path| beehive::multidisc::disc_number(&stem(p)).map_or_else(|| stem(p), |(t, _)| t);
    let name = match name.map(str::trim).filter(|n| !n.is_empty()) {
        Some(n) => n.to_string(),
        None => titled(first),
    };
    if !card_name(&format!(".{name}")) || !card_name(&format!("{name}.m3u")) {
        return Err(format!("The card cannot take the name {name}."));
    }
    let units = paths.iter().map(|p| {
        if !p.is_file() {
            return Err(format!("{} is not there.", p.display()));
        }
        sheet_files(p).and_then(|named| unit(p, &named)).map_err(|why| format!("{} {why}.", file_name(p)))
    }).collect::<Result<Vec<Unit>, String>>()?;
    let units = as_set(units).map_err(|why| format!("The discs: {why}."))?;
    let (files, text) = hidden_set(&name, &units);
    Ok(M3uPlan {
        m3u: format!("{name}.m3u"),
        name,
        text,
        files: files.into_iter().map(|(p, rel, _)| (p.display().to_string(), rel.join("/"))).collect(),
    })
}

fn dest(volume: &Path, folder: &str, rel: &[String]) -> PathBuf {
    rel.iter().fold(volume.join("Roms").join(folder), |p, n| p.join(n))
}

/// Each of a game's files, from where it is copied, and where it goes on
/// the card at `volume` (as send_one puts it)
pub fn card_paths(volume: &Path, g: &Placed) -> Vec<(PathBuf, PathBuf)> {
    g.files.iter().map(|(src, rel, _)| (src.clone(), dest(volume, g.folder, rel))).collect()
}

/// Whether a game is on the card: as it is here, or else as what it's made
/// into (a .hive, .chd or .zip of its name there), that file's extension
fn card_state(g: &Found, makes: &BTreeMap<String, Vec<Make>>, card: Option<&CardIndex>) -> (OnCard, Option<&'static str>) {
    let (Some(t), Some(c)) = (g.tag, card) else { return (OnCard::New, None) };
    let p = place(g, t);
    let seen = on_card(&p, c);
    if seen == OnCard::Same {
        return (seen, None);
    }
    // (a set's playlist can be there with its discs in another format:
    // that looks like a different file of its name)
    if seen == OnCard::New || p.playlist.is_some() {
        let made = makes.get(t).into_iter().flatten()
            .filter(|m| matches!(m, Make::Hive | Make::Chd | Make::Zip))
            .find(|m| there_by_name(&planned_as(g, t, &made_names(g, **m)), c))
            .and_then(|m| m.extension());
        if let Some(e) = made.or_else(|| other_format(g, t, &p, &|rel| c.size(&dest(&c.volume, p.folder, rel)).is_some())) {
            return (OnCard::Same, Some(e));
        }
    }
    (seen, None)
}

/// The bytes of the card's copy of `g`: its files there of the same names,
/// and its launch file in the format it's there in (a sheet's tracks aren't
/// known from the index: never more than is freed)
fn card_bytes(g: &Found, state: (OnCard, Option<&'static str>), card: Option<&CardIndex>) -> u64 {
    let (Some(t), Some(c)) = (g.tag, card) else { return 0 };
    if state.0 == OnCard::New {
        return 0;
    }
    let p = place(g, t);
    let size = |rel: &[String]| c.size(&dest(&c.volume, p.folder, rel)).unwrap_or(0);
    let own: u64 = p.files.iter().map(|f| size(&f.1)).sum();
    let Some(e) = state.1 else { return own };
    let launches = if p.playlist.is_some() { set_discs(g, &p) } else { vec![launch_of(&p)] };
    own + launches.iter().filter_map(|l| {
        let (last, dir) = l.split_last()?;
        let name = format!("{}.{e}", stem(Path::new(last)));
        let loose: Vec<String> = dir.iter().cloned().chain([name.clone()]).collect();
        let n = size(&loose);
        Some(if n > 0 || p.files.iter().any(|f| f.1 == loose) { n } else { size(&dir.iter().cloned().chain([stem(Path::new(last)), name]).collect::<Vec<_>>()) })
    }).sum::<u64>()
}

/// The format game `g`, laid out as `p` on shelf `tag`, is on the card in,
/// where that's another than its own (sameas.rs). `has`: whether a path in
/// the shelf's folder is there
fn other_format(g: &Found, tag: &str, p: &Placed, has: &dyn Fn(&[String]) -> bool) -> Option<&'static str> {
    let shelf = shelf_of(tag)?;
    if p.playlist.is_some() {
        return crate::sameas::set_format(shelf, &set_discs(g, p), has);
    }
    if g.whole || g.units.len() != 1 {
        return None;
    }
    let there = crate::sameas::others(shelf, &launch_of(p), has);
    let e = there.first()?.last()?.rsplit('.').next()?.to_string();
    shelf.exts.iter().copied().find(|x| *x == e)
}

/// Each of a set's discs' own file, where `p` puts it
fn set_discs(g: &Found, p: &Placed) -> Vec<Vec<String>> {
    let mut at = 0;
    g.units.iter().filter_map(|u| {
        let first = p.files.get(at).map(|f| f.1.clone());
        at += u.files.len();
        first
    }).collect()
}

/// The names a game's units take made into `make` (not Unpack: those come
/// from inside its .7z): each one's own name with the make's extension
fn made_names(g: &Found, make: Make) -> Vec<String> {
    g.units.iter().map(|u| format!("{}.{}", stem(&u.main), make.extension().unwrap_or(""))).collect()
}

/// A game as it goes on shelf `tag` under the names `names` (one a unit):
/// names only, no sizes, for whether it is there
fn planned_as(g: &Found, tag: &'static str, names: &[String]) -> Placed {
    let units = names.iter().map(|n| Unit {
        main: PathBuf::from(n),
        files: vec![(PathBuf::from(n), vec![n.clone()], 0)],
    }).collect();
    place(&Found { units, ..g.clone() }, tag)
}

/// Whether every file of a planned game (and its playlist) is on the card,
/// by name
fn there_by_name(p: &Placed, card: &CardIndex) -> bool {
    let v = card.volume.as_path();
    p.files.iter().all(|(_, rel, _)| card.size(&dest(v, p.folder, rel)).is_some())
        && p.playlist.as_ref().is_none_or(|(n, _)| card.size(&dest(v, p.folder, std::slice::from_ref(n))).is_some())
}

/// Whether a placed game is on the card (by its index)
fn on_card(p: &Placed, card: &CardIndex) -> OnCard {
    let volume = card.volume.as_path();
    let mut any = false;
    let mut all = true;
    for (_, rel, n) in &p.files {
        match card.size(&dest(volume, p.folder, rel)) {
            Some(len) if len == *n => any = true,
            Some(_) => return OnCard::Different,
            None => all = false,
        }
    }
    if let Some((name, text)) = &p.playlist {
        let at = dest(volume, p.folder, std::slice::from_ref(name));
        match card.size(&at).map(|_| std::fs::read(&at)) {
            None => all = false,
            Some(r) => match r {
                Ok(t) if t == text.as_bytes() => any = true,
                Ok(_) => return OnCard::Different,
                Err(_) => all = false,
            },
        }
    }
    match (any, all) {
        (true, true) => OnCard::Same,
        (true, false) => OnCard::Different,
        _ => OnCard::New,
    }
}

/// The player's choice for one game: its shelf (the found one, or one of
/// its choices), what it is made into there, at which quality, and whether
/// it overwrites the game on the card (asked, as Beehive's Send to Device
/// asks); `reuse`: a file made before, in the folder kept, is sent as it is
#[derive(serde::Deserialize, Clone, Debug)]
pub struct Pick {
    pub id: usize,
    pub tag: String,
    #[serde(default = "same")]
    pub make: Make,
    #[serde(default = "handheld")]
    pub preset: beehive::pack::Preset,
    #[serde(default)]
    pub overwrite: bool,
    #[serde(default)]
    pub reuse: bool,
    /// Box art downloaded for it before the copy (art.rs, fetch), put on
    /// the card with it; over the one it has, with `replace_cover`
    #[serde(default)]
    pub cover: Option<PathBuf>,
    #[serde(default)]
    pub replace_cover: bool,
    /// Its own box art, or video, removed on its sheet: not copied (the
    /// file on the computer stays as it is)
    #[serde(default)]
    pub no_cover: bool,
    #[serde(default)]
    pub no_video: bool,
    /// A video chosen on its sheet (main.rs, pick_video_file): copied in
    /// place of its own
    #[serde(default)]
    pub video: Option<PathBuf>,
    /// A ScummVM game's .scummvm text, edited on its sheet: the card gets
    /// it in place of the file's own
    #[serde(default)]
    pub scummvm: Option<String>,
}

fn same() -> Make {
    Make::Same
}
fn handheld() -> beehive::pack::Preset {
    beehive::pack::Preset::Handheld
}

/// One game to add: as found, and as the player chose
#[derive(Clone, Debug)]
pub struct Job {
    found: Found,
    conv: Vec<convert::Unit>,
    pub tag: &'static str,
    pub make: Make,
    pub preset: beehive::pack::Preset,
    pub overwrite: bool,
    pub reuse: bool,
    /// Box art downloaded for it, and whether it replaces the card's
    pub cover: Option<PathBuf>,
    pub replace_cover: bool,
    /// No box art for it: its own removed on its sheet (Pick)
    pub no_cover: bool,
    /// A video chosen for it, in place of its own (Pick)
    pub video: Option<PathBuf>,
    /// Its own box art and videos its sheet took off (Pick): left out of
    /// its list's too, where a whole list's go by the names its entries give
    pub dropped: Vec<PathBuf>,
    /// Its EmulationStation entry and media, where it has a list
    pub media: Option<crate::esmedia::GameMedia>,
    /// A ScummVM game's .scummvm text, edited (Pick)
    pub scummvm: Option<String>,
}

impl Job {
    /// The game's files' bytes, as they are on the player's computer
    pub fn source_bytes(&self) -> u64 {
        self.found.units.iter().flat_map(|u| &u.files).map(|f| f.2).sum()
    }
}

impl Scan {
    /// Each game, and the BIOS files, looked for again on the card as it is
    /// read now (after a send, or the player's Check it again): the folders
    /// aren't looked through again
    pub fn recheck(&mut self, card: Option<&CardIndex>) {
        for (g, f) in self.games.iter_mut().zip(&self.found) {
            let now = card_state(f, &g.makes, card);
            (g.card, g.card_as) = now;
            g.card_bytes = card_bytes(f, now, card);
        }
        self.bios_on_card = card.map(crate::bios::on_card).unwrap_or_default();
        self.card_read = card.map_or(0, |c| c.read);
        // a BIOS the needs were worked out without, gone from the card (or
        // another card): its games' needs worked out again
        let have = crate::bios::good(&self.bios_on_card);
        if !self.needs_have.is_subset(&have) {
            for ((g, f), c) in self.games.iter_mut().zip(&self.found).zip(&self.conv) {
                g.needs = wants(f, c, &have).1;
            }
            self.needs_have = have;
        }
    }

    /// Game `id` on shelf `tag`, where it can go there
    pub fn placed(&self, id: usize, tag: &str) -> Result<Placed, String> {
        let g = self.found.get(id).ok_or("That game is not in the list anymore. Look through the folders again.")?;
        if !g.choices.contains(&tag) {
            return Err(format!("{} cannot be copied to that shelf.", g.name));
        }
        Ok(place(g, tag))
    }

    /// Whether game `id` is on the card on shelf `tag`
    pub fn on_card(&self, id: usize, tag: &str, card: &CardIndex) -> Result<OnCard, String> {
        Ok(on_card(&self.placed(id, tag)?, card))
    }

    /// The player's pick, checked: a shelf the game can go on, made into
    /// something it can be there
    /// Game `id`'s discs or cartridges, as the look read them, to measure
    pub fn units(&self, id: usize) -> Option<Vec<convert::Unit>> {
        self.conv.get(id).cloned()
    }

    /// The pictures its lists name, or with `videos` the videos, and their
    /// bytes: those that can be read here
    pub fn media_files(&self, videos: bool) -> Vec<(PathBuf, u64)> {
        let unread: Vec<&Path> = self.found.iter().filter_map(|g| g.fetch.as_ref()).map(|f| f.mirror.as_path()).take(1).collect();
        self.es.iter().filter_map(|l| l.named.as_ref()).flat_map(|n| &n.files).filter(|f| f.2 == videos)
            .filter(|f| !unread.iter().any(|m| f.0.starts_with(m)) || f.0.is_file())
            .map(|f| (f.0.clone(), f.1)).collect()
    }

    /// A ScummVM game's files as they go on the card (by their path in its
    /// folder there, and size), and its .scummvm's text; None for any
    /// other game
    pub fn scummvm(&self, id: usize) -> Option<Scumm> {
        let g = self.found.get(id).filter(|g| g.whole)?;
        let p = place(g, "SCUMMVM");
        let main = &g.units[0].main;
        let text = (ext(main) == "scummvm").then(|| read_hook(main)).flatten();
        Some(Scumm { files: p.files.iter().map(|f| (f.1.join("/"), f.2)).collect(), hook: text.map(|t| (file_name(main), t)) })
    }

    pub fn job(&self, p: &Pick) -> Result<Job, String> {
        let g = self.found.get(p.id).ok_or("That game is not in the list anymore. Look through the folders again.")?;
        let tag = *g.choices.iter().find(|t| **t == p.tag).ok_or_else(|| format!("{} cannot be copied to that shelf.", g.name))?;
        let conv = self.conv[p.id].clone();
        if !makes_on(g, &conv, tag).contains(&p.make) {
            return Err(format!("{} cannot be made into that for its shelf.", g.name));
        }
        // (its own box art, or video, removed or replaced on its sheet: not brought with its list's entry)
        let mut dropped = Vec::new();
        let media = self.media.get(p.id).cloned().flatten().map(|mut m| {
            if p.no_cover || p.cover.is_some() && p.replace_cover {
                dropped.extend(m.covers.drain(..).map(|c| c.0));
            }
            if p.no_video || p.video.is_some() {
                dropped.extend(m.videos.drain(..).map(|c| c.0));
            }
            m
        });
        Ok(Job { found: g.clone(), conv, tag, make: p.make, preset: p.preset, overwrite: p.overwrite, reuse: p.reuse,
                 cover: if p.no_cover { None } else { p.cover.clone() }, replace_cover: p.replace_cover, no_cover: p.no_cover,
                 video: if p.no_video { None } else { p.video.clone() }, dropped,
                 scummvm: if g.whole { p.scummvm.clone() } else { None }, media })
    }
}

impl Job {
    pub fn name(&self) -> &str {
        &self.found.name
    }

    /// Each disc's new file's name, for what it is made into
    fn names(&self) -> Vec<String> {
        self.found.units.iter().zip(&self.conv).map(|(u, c)| match (self.make, c.sevenz.as_ref()) {
            (Make::Unpack, Some(entries)) => {
                let shelf = shelf_of(self.tag).expect("a shelf");
                convert::one_game(entries, shelf.exts).map(|g| file_name(Path::new(&g))).unwrap_or_default()
            }
            (m, _) => format!("{}.{}", stem(&u.main), m.extension().unwrap_or("")),
        }).collect()
    }

    /// `p` with its .scummvm's text edited, where it was: the game's main
    /// file, its size the text's
    fn edited(&self, mut p: Placed) -> Placed {
        let Some(text) = &self.scummvm else { return p };
        let main = &self.found.units[0].main;
        if let Some(i) = p.files.iter().position(|f| &f.0 == main && ext(main) == "scummvm") {
            p.files[i].2 = text.len() as u64;
            p.edit = Some((i, text.clone()));
        }
        p
    }

    /// The game as it goes on the card, before anything is made: names
    /// only (no sizes), for whether it is there
    fn planned(&self) -> Placed {
        if self.make == Make::Same {
            return self.edited(place(&self.found, self.tag));
        }
        planned_as(&self.found, self.tag, &self.names())
    }

    /// Whether it's a game to make that the card has (by the names it
    /// would have, as `send` looks) and the player said to skip: then it
    /// isn't made at all
    pub fn skipped(&self, volume: &Path) -> bool {
        !self.overwrite && (self.make != Make::Same && self.on_card(volume) || self.other_there(volume))
    }

    /// Whether the card has it in another format
    fn other_there(&self, volume: &Path) -> bool {
        let p = self.planned();
        !self.others(volume, &p).is_empty()
            || p.playlist.is_some() && other_format(&self.found, self.tag, &p, &|rel| dest(volume, p.folder, rel).is_file()).is_some()
    }

    fn others(&self, volume: &Path, p: &Placed) -> Vec<Vec<String>> {
        match shelf_of(self.tag) {
            Some(s) if !self.found.whole && self.found.units.len() == 1 && p.playlist.is_none() =>
                crate::sameas::others(s, &launch_of(p), &|rel| dest(volume, p.folder, rel).is_file()),
            _ => Vec::new(),
        }
    }

    /// What the card has of it in another format, read before it's
    /// replaced: taken off once the new one is on (sameas::Old::clear)
    pub fn old(&self, volume: &Path) -> crate::sameas::Old {
        let p = self.planned();
        crate::sameas::Old::read(volume, p.folder, self.others(volume, &p), p.playlist.as_ref().map(|(n, _)| n.as_str()))
    }

    /// The bytes on the card that go when it's replaced
    pub fn there_bytes(&self, volume: &Path) -> u64 {
        let p = self.planned();
        let old = self.old(volume);
        let own: u64 = p.files.iter().map(|(_, rel, _)| dest(volume, p.folder, rel)).filter(|f| !old.discs.iter().any(|d| volume.join("Roms").join(p.folder).join(d) == *f))
            .filter_map(|f| std::fs::metadata(f).ok()).map(|m| m.len()).sum();
        own + old.bytes(volume, p.folder)
    }

    pub fn clear_old(&self, volume: &Path, old: &crate::sameas::Old, placed: &Placed) -> Result<(), String> {
        let shelf = shelf_of(self.tag).ok_or("Not a shelf this installer knows.")?;
        old.clear(volume, self.tag, shelf, placed)
    }

    /// Whether any of its files, or its playlist, is on the card (Beehive
    /// asks then: Skip, Overwrite)
    pub fn on_card(&self, volume: &Path) -> bool {
        let p = self.planned();
        p.files.iter().any(|(_, rel, _)| dest(volume, p.folder, rel).exists())
            || !self.others(volume, &p).is_empty()
            || p.playlist.as_ref().is_some_and(|(n, _)| dest(volume, p.folder, std::slice::from_ref(n)).exists())
    }

    /// The folder its new files go in under `base`: a multi-disc game's in
    /// a hidden folder named after it, beside its playlist, as Beehive
    /// keeps them
    fn made_dir(&self, base: &Path) -> PathBuf {
        match &self.found.title {
            Some(t) if self.found.units.len() > 1 => base.join(format!(".{t}")),
            _ => base.to_path_buf(),
        }
    }

    /// Whether what it is made into is in `base` already (a folder kept
    /// from before): asked about, as Beehive asks
    pub fn made_there(&self, base: &Path) -> bool {
        self.make != Make::Same && self.names().iter().any(|n| self.made_dir(base).join(n).exists())
    }

    /// Which game this is, as made: its files, what it is made into and at
    /// which quality (the same game at another quality is another)
    pub fn key(&self) -> String {
        let mains: Vec<&Path> = self.found.units.iter().map(|u| u.main.as_path()).collect();
        format!("{mains:?}|{:?}|{:?}", self.make, self.preset)
    }

    /// The files it is made into in `base` (none for a game copied as it is)
    pub fn made_files(&self, base: &Path) -> Vec<PathBuf> {
        if self.make == Make::Same {
            return Vec::new();
        }
        self.names().iter().map(|n| self.made_dir(base).join(n)).collect()
    }

    /// Bytes the card needs for it, about (made into something, the
    /// estimate)
    pub fn bytes(&self) -> u64 {
        let info = convert::info(&self.conv);
        match self.make {
            // (a disc not read yet has no size made: room for it as it is)
            Make::Hive | Make::Chd if info.unknown => self.found.units.iter().flat_map(|u| &u.files).map(|f| on_disk(f.2)).sum(),
            Make::Same => self.found.units.iter().flat_map(|u| &u.files).map(|f| on_disk(f.2)).sum(),
            Make::Hive => info.hive.get(&self.preset).copied().unwrap_or(0),
            Make::Chd => info.chd,
            Make::Zip | Make::Unpack => info.unpacked,
        }
    }

    /// Makes the game into what was chosen, in `base`, and lays out what
    /// was made on its shelf; as it is, just laid out. Returns that and
    /// whether anything was made
    pub fn prepare(&self, base: &Path, progress: &(dyn Fn(f64) + Sync), cancel: &AtomicBool)
        -> Result<Placed, String> {
        // a game on an old card's Linux partition: its files read from there
        // first, and its discs read here (from_card.rs)
        let read_here;
        let made = self.make != Make::Same && self.reuse && self.made_files(base).iter().all(|f| f.is_file());
        let conv = match &self.found.fetch {
            // (not where what it's made into is made already: nothing is read)
            Some(f) if !made => {
                read_here = f.fetch_game(&self.found.units, self.make != Make::Same)?;
                read_here.as_ref().unwrap_or(&self.conv)
            }
            _ => &self.conv,
        };
        if self.make == Make::Same {
            return Ok(self.edited(place(&self.found, self.tag)));
        }
        if !made && !convert::info(conv).makes.contains(&self.make) {
            self.let_go();
            return Err(format!("{} cannot be made into a .{}: reading its disc found it cannot",
                               self.found.name, self.make.extension().unwrap_or("")));
        }
        let made = self.make_from(base, conv, progress, cancel);
        // (what was read from the old card isn't needed once it's made)
        self.let_go();
        made
    }

    /// Its files read from an old card's Linux partition for its copy let
    /// go, once copied or made into something: the sheets and box art the
    /// look read stay
    pub fn let_go(&self) {
        if let Some(f) = &self.found.fetch {
            f.let_go(&self.found.units);
        }
    }

    fn make_from(&self, base: &Path, conv: &[convert::Unit], progress: &(dyn Fn(f64) + Sync), cancel: &AtomicBool)
        -> Result<Placed, String> {
        let shelf = shelf_of(self.tag).expect("a shelf");
        let dir = self.made_dir(base);
        let names = self.names();
        let n = self.found.units.len() as f64;
        let mut units = Vec::new();
        for (i, ((u, c), name)) in self.found.units.iter().zip(conv).zip(&names).enumerate() {
            let there = dir.join(name);
            let made = if self.reuse && there.is_file() {
                vec![there]
            } else {
                let _ = crate::unlink::file(&there);
                let part = |f: f64| progress((i as f64 + f) / n);
                convert::make(c, &u.main, self.make, self.preset, &dir, name, shelf.exts, &part, cancel)?
            };
            let rel = |f: &PathBuf| vec![file_name(f)];
            units.push(crate::games::Unit {
                main: made[0].clone(),
                files: made.iter().map(|f| (f.clone(), rel(f), size(f))).collect(),
            });
        }
        let placed = place(&Found { units, ..self.found.clone() }, self.tag);
        // The kept files a whole game too: its playlist beside its folder
        if let Some((name, text)) = &placed.playlist {
            std::fs::write(base.join(name), text).map_err(|e| format!("Writing {name}: {e}"))?;
        }
        progress(1.0);
        Ok(placed)
    }
}

/// Bytes a file needs on the card: exFAT's clusters, at most 32 KB each
pub fn on_disk(n: u64) -> u64 {
    n.div_ceil(crate::exfat::CLUSTER) * crate::exfat::CLUSTER
}

/// What a send did, as Beehive's Send to Device reports it
#[derive(Serialize, Clone, Debug, Default, PartialEq)]
#[serde(rename_all = "camelCase")]
pub struct Sent {
    pub copied: usize,
    /// On the card already, and not to be overwritten
    pub already_there: usize,
    pub bytes: u64,
    /// Games that couldn't be made or copied: name and why
    pub failed: Vec<(String, String)>,
    pub stopped: bool,
    /// The card went away: the picks (by their place in the list) not sent
    pub card_removed: Option<Vec<usize>>,
    /// The card filled up: the picks not sent
    pub card_full: Option<Vec<usize>>,
    /// Games made into something first
    pub made: usize,
    /// Covers put on the card (art.rs)
    pub covers: usize,
    /// Games copied that got no cover: name and why
    pub no_cover: Vec<(String, String)>,
    /// What the games copied were, in bytes, before any was made into
    /// something (bytes is what went on the card)
    pub source_bytes: u64,
    /// BIOS files copied into Bios/, by their names there
    pub bios: Vec<String>,
    /// BIOS files not copied: name and why
    pub bios_failed: Vec<(String, String)>,
    /// EmulationStation lists' entries, covers and videos brought (esmedia.rs)
    pub media: crate::esmedia::Brought,
    /// Audio and video files copied (audio.rs), those on the card already,
    /// and those not copied: name and why
    pub audio: usize,
    pub audio_there: usize,
    pub audio_failed: Vec<(String, String)>,
    /// Of those copied: how many were made smaller or converted first
    /// (audioconv.rs, shrink.rs's film), their bytes before and after, and
    /// those that couldn't be and went as they are: name and why
    pub audio_made: usize,
    pub audio_bytes_before: u64,
    pub audio_bytes_after: u64,
    pub audio_as_they_were: Vec<(String, String)>,
    /// The items copied, by their place in the send's list, for their covers
    #[serde(skip)]
    pub copied_items: Vec<usize>,
}

impl Sent {
    /// What the copy did, in the log: its counts, then every game, cover,
    /// video, BIOS file and audio file not copied, each with why, in full
    /// (the finished page names only the first few)
    pub fn log(&self) {
        log_line!("copy: {} games copied ({} MB, {} made into something first), {} on the card already, {} not copied{}",
                  self.copied, self.bytes / 1_000_000, self.made, self.already_there, self.failed.len(),
                  if self.stopped { "; stopped" } else { "" });
        if let Some(rest) = &self.card_removed {
            log_line!("copy: the card was taken out; {} games not sent", rest.len());
        }
        if let Some(rest) = &self.card_full {
            log_line!("copy: the card is full; {} games not sent", rest.len());
        }
        let m = &self.media;
        log_line!("copy: lists: {} entries, {} covers, {} videos; {} not copied", m.entries, m.covers, m.videos, m.failed.len());
        log_line!("copy: box art for {} games; {} got none", self.covers, self.no_cover.len());
        log_line!("copy: {} BIOS files; {} not copied", self.bios.len(), self.bios_failed.len());
        log_line!("copy: {} audio and video files, {} on the card already; {} not copied", self.audio, self.audio_there, self.audio_failed.len());
        let each = |what: &str, list: &[(String, String)]| {
            for (name, why) in list {
                log_line!("not copied: {what}: {name}: {why}");
            }
        };
        each("game", &self.failed);
        each("cover or video", &m.failed);
        each("box art", &self.no_cover);
        each("BIOS file", &self.bios_failed);
        each("audio or video file", &self.audio_failed);
        for (name, why) in m.as_they_were.iter().chain(&self.audio_as_they_were) {
            log_line!("copied as it was (not made smaller): {name}: {why}");
        }
    }
}

/// One game to send: its name, as laid out, and whether it overwrites
pub struct Item {
    pub index: usize,
    pub name: String,
    pub placed: Placed,
    pub overwrite: bool,
    /// Compressed into a .hive or .chd: its box art goes on the card with
    /// it (art.rs). Games copied as they are get none
    pub compressed: bool,
    /// A .hive's box art, fetched when its pictures went into it
    pub cover: Option<PathBuf>,
}

/// How sending one game went
pub enum Sending {
    Copied,
    /// On the card already, and not to be overwritten
    There,
    Failed(String),
    Stopped,
    /// The card went away
    CardGone,
}

/// Sends one game onto the card mounted at `volume`, as Beehive's Send to
/// Device does: on the card already, it is left unless it is to be
/// overwritten; else its files are put as one (put_all: each to a hidden
/// name, renamed when all are there, a multi-disc game's playlist last).
/// `progress`: its bytes so far
pub fn send_one(volume: &Path, it: &Item, progress: &mut dyn FnMut(u64), cancelled: &dyn Fn() -> bool, check: bool) -> Sending {
    let g = &it.placed;
    let there = g.files.iter().any(|(_, rel, _)| dest(volume, g.folder, rel).exists())
        || g.playlist.as_ref().is_some_and(|(n, _)| dest(volume, g.folder, std::slice::from_ref(n)).exists());
    if there && !it.overwrite {
        return Sending::There;
    }
    let bytes: u64 = g.files.iter().map(|f| f.2).sum();
    let r = (|| -> Result<(), String> {
        let mut puts: Vec<Put> = Vec::new();
        for (i, (src, rel, n)) in g.files.iter().enumerate() {
            let edit = g.edit.as_ref().filter(|e| e.0 == i).map(|e| e.1.as_bytes());
            if edit.is_none() {
                let now = std::fs::metadata(src).map_err(|e| format!("Reading {}: {e}", src.display()))?;
                if now.len() != *n {
                    return Err(format!("{} changed since the folders were looked through: look again.", src.display()));
                }
            }
            let parts: Vec<&str> = std::iter::once("Roms").chain(std::iter::once(g.folder))
                .chain(rel[..rel.len() - 1].iter().map(String::as_str)).collect();
            let dir = crate::drive::plain_dir(volume, &parts)?;
            let from = match edit { Some(t) => From::Bytes(t), None => From::File(src) };
            puts.push((dir, rel.last().expect("a file name").clone(), from, *n));
        }
        if let Some((name, text)) = &g.playlist {
            let dir = crate::drive::plain_dir(volume, &["Roms", g.folder])?;
            puts.push((dir, name.clone(), From::Bytes(text.as_bytes()), text.len() as u64));
        }
        put_all(&puts, &mut |c| progress(c.min(bytes)), cancelled, check)
    })();
    match r {
        Ok(()) => Sending::Copied,
        Err(_) if cancelled() => Sending::Stopped,
        Err(_) if !volume.is_dir() => Sending::CardGone,
        Err(e) => Sending::Failed(e),
    }
}

/// Sends `items` onto the card one game at a time (send_one): a game that
/// fails is reported and the next one sent; the card gone stops it, with
/// the games not sent. `step`: game i starts. (The tests' send: the job
/// copies each game as it's ready, main.rs)
#[cfg(test)]
pub fn send(volume: &Path, items: &[Item], sent: &mut Sent, progress: &mut dyn FnMut(Progress),
            step: &dyn Fn(usize, &str), cancelled: &dyn Fn() -> bool, check: bool) {
    let total: u64 = items.iter().flat_map(|i| &i.placed.files).map(|f| f.2).sum();
    let mut done = 0u64;
    progress(Progress::GameCopy { done, total });
    for (k, it) in items.iter().enumerate() {
        if cancelled() {
            sent.stopped = true;
            break;
        }
        step(k, &it.name);
        let bytes: u64 = it.placed.files.iter().map(|f| f.2).sum();
        let base = done;
        match send_one(volume, it, &mut |c| progress(Progress::GameCopy { done: base + c, total }), cancelled, check) {
            Sending::Copied => {
                sent.copied += 1;
                sent.bytes += bytes;
                sent.copied_items.push(k);
            }
            Sending::There => sent.already_there += 1,
            Sending::Failed(e) => sent.failed.push((it.name.clone(), e)),
            Sending::Stopped => {
                sent.stopped = true;
                break;
            }
            Sending::CardGone => {
                sent.card_removed = Some(items[k..].iter().map(|i| i.index).collect());
                break;
            }
        }
        done += bytes;
        progress(Progress::GameCopy { done, total });
    }
    progress(Progress::GameCopy { done: total.max(done), total });
}

/// A ScummVM game's files (path in Roms/ScummVM, size) and its .scummvm
/// (its name, its text), for its sheet
#[derive(Serialize, Clone, Debug)]
pub struct Scumm {
    pub files: Vec<(String, u64)>,
    pub hook: Option<(String, String)>,
}

/// A .scummvm's text: a line or two (the game's ScummVM id), so one of
/// more than 64 KB, or not text, isn't one to show or edit
pub fn read_hook(p: &Path) -> Option<String> {
    let m = std::fs::metadata(p).ok()?;
    if m.len() > 64 * 1024 {
        return None;
    }
    String::from_utf8(std::fs::read(p).ok()?).ok()
}

/// A placed game's launch file from its shelf's folder: its playlist, for a
/// multi-disc game, else its first file
pub fn launch_of(p: &Placed) -> Vec<String> {
    match &p.playlist {
        Some((name, _)) => vec![name.clone()],
        None => p.files.first().map(|f| f.1.clone()).unwrap_or_default(),
    }
}

/// Where a send's copying spends its time, part by part (put's): what
/// the send's log says at its end, and the speed test (a_speed_test).
/// Nanoseconds, and the files and bytes put
pub struct Times {
    pub read: AtomicU64,
    pub write: AtomicU64,
    pub sync: AtomicU64,
    pub check: AtomicU64,
    pub rename: AtomicU64,
    pub files: AtomicU64,
    pub bytes: AtomicU64,
}

pub static TIMES: Times = Times {
    read: AtomicU64::new(0),
    write: AtomicU64::new(0),
    sync: AtomicU64::new(0),
    check: AtomicU64::new(0),
    rename: AtomicU64::new(0),
    files: AtomicU64::new(0),
    bytes: AtomicU64::new(0),
};

impl Times {
    pub fn reset(&self) {
        for a in [&self.read, &self.write, &self.sync, &self.check, &self.rename, &self.files, &self.bytes] {
            a.store(0, Ordering::Relaxed);
        }
    }

    fn add(a: &AtomicU64, since: Instant) {
        a.fetch_add(since.elapsed().as_nanos() as u64, Ordering::Relaxed);
    }

    /// One line: each part's seconds, the files and the MB a second written
    pub fn report(&self) -> String {
        let s = |a: &AtomicU64| a.load(Ordering::Relaxed) as f64 / 1e9;
        let (read, write, sync, check, rename) = (s(&self.read), s(&self.write), s(&self.sync), s(&self.check), s(&self.rename));
        let all = read + write + sync + check + rename;
        let mb = self.bytes.load(Ordering::Relaxed) as f64 / 1e6;
        format!("copy times: {:.1} s in all for {} files, {:.0} MB ({:.1} MB/s): reading the source {read:.1} s, \
                 writing {write:.1} s, flushing {sync:.1} s, reading back {check:.1} s, renaming {rename:.1} s",
                all, self.files.load(Ordering::Relaxed), mb, if all > 0.0 { mb / all } else { 0.0 })
    }
}

/// The file `from` into `dir/name`, as put does it (a BIOS file, a cover,
/// a video: each on its own); `check`: read back and compared
pub fn put_file(dir: &Path, name: &str, from: &Path, check: bool) -> Result<(), String> {
    let n = std::fs::metadata(from).map_err(|e| format!("Reading {}: {e}", from.display()))?.len();
    put_all(&[(dir.to_path_buf(), name.to_string(), From::File(from), n)], &mut |_| {}, &|| false, check)
}

/// Files already read put onto the card together (put_all): each to a
/// hidden name, handed to the card, then the card told to write out once
/// for them all, and only then each renamed into place. `progress`: the
/// bytes of them all written so far
pub fn put_many(files: &[(PathBuf, String, &[u8])], progress: &mut dyn FnMut(u64), cancelled: &dyn Fn() -> bool, check: bool) -> Result<(), String> {
    let puts: Vec<Put> = files.iter().map(|(d, n, b)| (d.clone(), n.clone(), From::Bytes(b), b.len() as u64)).collect();
    put_all(&puts, progress, cancelled, check)
}

/// Where a file put comes from: a file (opened when its turn comes, so a
/// game of a hundred tracks holds one open at a time) or bytes (a playlist)
pub enum From<'a> {
    File(&'a Path),
    Bytes(&'a [u8]),
}

/// One file to put: its folder, its name, where from and its bytes
type Put<'a> = (PathBuf, String, From<'a>, u64);

/// The files of one game into the card, as Beehive's Send to Device puts
/// them: each to a hidden name, then renamed over its own when all are on
/// the card, in their order (a multi-disc game's playlist last), so a copy
/// cut short never looks finished. Each file is handed to the card as it's
/// written (fsync), and the card told to write out what it holds once, for
/// them all (F_FULLFSYNC, macOS's; Rust's sync_all asks that for every
/// file, the slow part of many small ones). `check`: each read back past
/// the cache and compared before any is renamed. `progress`: the bytes of
/// them all so far
fn put_all(files: &[Put], progress: &mut dyn FnMut(u64), cancelled: &dyn Fn() -> bool, check: bool) -> Result<(), String> {
    // Two of one name (the card doesn't tell case apart) would share a
    // hidden name: the second's would take the first's place. Nothing is
    // put then
    let mut names = std::collections::HashSet::new();
    for (dir, name, ..) in files {
        if !names.insert(dir.join(name).to_string_lossy().to_lowercase()) {
            return Err(format!("{name} was to be put on the card twice at once. Nothing of these was copied."));
        }
    }
    let mut parts: Vec<(PathBuf, PathBuf, String, Vec<u8>, u64)> = Vec::new();
    let result = (|| {
        let mut buf = vec![0u8; 1 << 20];
        let mut before = 0u64;
        for (dir, name, from, n) in files {
            // a video's MP3 sound labeled so the player plays it, in the
            // copy written (soundfix.rs); the source never changes
            let relabel = match from {
                From::File(p) => crate::soundfix::copy_offsets(name, Some(p), None)?,
                From::Bytes(b) => crate::soundfix::copy_offsets(name, None, Some(b))?,
            };
            let mut from: Box<dyn Read + '_> = match from {
                From::File(p) => Box::new(std::fs::File::open(p).map_err(|e| format!("Reading {}: {e}", p.display()))?),
                From::Bytes(b) => Box::new(*b),
            };
            let part = dir.join(format!(".{name}.part"));
            let _ = std::fs::remove_file(&part);
            let mut w = std::fs::OpenOptions::new().write(true).create_new(true).open(&part)
                .map_err(|e| format!("Copying {name} to the card: {e}"))?;
            parts.push((part.clone(), dir.join(name), name.clone(), Vec::new(), *n));
            let mut want = Sha256::new();
            let mut done = 0u64;
            loop {
                if cancelled() {
                    return Err("cancelled".to_string());
                }
                let t = Instant::now();
                let k = from.read(&mut buf).map_err(|e| format!("Reading {name}: {e}"))?;
                Times::add(&TIMES.read, t);
                if k == 0 {
                    break;
                }
                crate::soundfix::patch(&mut buf[..k], done, &relabel);
                let t = Instant::now();
                w.write_all(&buf[..k]).map_err(|e| format!("Copying {name} to the card: {e}"))?;
                Times::add(&TIMES.write, t);
                if check {
                    want.update(&buf[..k]);
                }
                done += k as u64;
                progress(before + done);
            }
            if done != *n {
                return Err(format!("{name} changed while it was copied. Try again."));
            }
            let t = Instant::now();
            handed(&w).map_err(|e| format!("Copying {name} to the card: {e}"))?;
            Times::add(&TIMES.sync, t);
            parts.last_mut().expect("just pushed").3 = want.finalize().to_vec();
            before += *n;
        }
        // Everything handed to the card, written out by it, once
        if let Some((last, ..)) = parts.last() {
            let t = Instant::now();
            written_out(last).map_err(|e| format!("Copying to the card: {e}"))?;
            Times::add(&TIMES.sync, t);
        }
        if check {
            let t = Instant::now();
            for (part, _, name, want, _) in &parts {
                let mut r = crate::portmaster::uncached(part).map_err(|e| format!("Reading {name} back from the card: {e}"))?;
                let mut got = Sha256::new();
                loop {
                    if cancelled() {
                        return Err("cancelled".to_string());
                    }
                    let k = r.read(&mut buf).map_err(|e| format!("Reading {name} back from the card: {e}"))?;
                    if k == 0 {
                        break;
                    }
                    got.update(&buf[..k]);
                }
                if got.finalize().as_slice() != want.as_slice() {
                    return Err(format!("The card did not read back {name} as it was written. The card may be failing: try again, or use another card."));
                }
            }
            Times::add(&TIMES.check, t);
        }
        let t = Instant::now();
        for (part, to, name, _, n) in &parts {
            std::fs::rename(part, to)
                .or_else(|_| crate::unlink::file(to).and_then(|_| std::fs::rename(part, to)))
                .map_err(|e| format!("Putting {name} on the card: {e}"))?;
            TIMES.files.fetch_add(1, Ordering::Relaxed);
            TIMES.bytes.fetch_add(*n, Ordering::Relaxed);
        }
        Times::add(&TIMES.rename, t);
        Ok(())
    })();
    if result.is_err() {
        for (part, ..) in &parts {
            let _ = std::fs::remove_file(part);
        }
    }
    result
}

/// A file's bytes handed to the card (macOS: fsync only, not F_FULLFSYNC,
/// which `written_out` asks once for a game)
fn handed(f: &std::fs::File) -> std::io::Result<()> {
    #[cfg(target_os = "macos")]
    {
        use std::os::unix::io::AsRawFd;
        // SAFETY: a valid descriptor
        if unsafe { libc::fsync(f.as_raw_fd()) } != 0 {
            return Err(std::io::Error::last_os_error());
        }
        Ok(())
    }
    #[cfg(not(target_os = "macos"))]
    f.sync_all()
}

/// The card told to write out what it holds (macOS: F_FULLFSYNC, through any
/// file on it; elsewhere each file's fsync did that already)
pub(crate) fn written_out(any: &Path) -> std::io::Result<()> {
    #[cfg(target_os = "macos")]
    {
        use std::os::unix::io::AsRawFd;
        let f = std::fs::File::open(any)?;
        // SAFETY: a valid descriptor, and F_FULLFSYNC takes no argument
        if unsafe { libc::fcntl(f.as_raw_fd(), libc::F_FULLFSYNC) } != 0 {
            return Err(std::io::Error::last_os_error());
        }
        Ok(())
    }
    #[cfg(not(target_os = "macos"))]
    {
        let _ = any;
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-games-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn file(at: &Path, rel: &str, bytes: &[u8]) -> PathBuf {
        let p = at.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(&p, bytes).unwrap();
        p
    }

    fn found(s: &Scan, name: &str) -> Game {
        s.games.iter().find(|g| g.name == name).unwrap_or_else(|| panic!("{name} not in {:?}", s.games)).clone()
    }

    #[test]
    fn a_shelfs_core_is_its_first() {
        assert_eq!((shelf_core("ARCADE"), shelf_core("MAME"), shelf_core("NAOMI"), shelf_core("DC")), ("fbneo".into(), "mame2003_plus".into(), "flycast2021".into(), "flycast2021".into()));
        assert!(shelf_core("OPENBOR").contains("OpenBOR"));
        assert_eq!(shelf_core("NOPE"), "");
    }

    #[test]
    fn the_shelves_are_config_systems_cfgs() {
        let cfg: Vec<(String, String, Vec<String>)> = include_str!("../../../config/systems.cfg")
            .lines()
            .filter(|l| l.starts_with("sys|"))
            .map(|l| l.split('|').collect::<Vec<_>>())
            .filter(|f| f[4] != "PRT")
            .map(|f| (f[4].to_string(), f[2].to_string(), f[7].split(',').map(str::to_string).collect()))
            .collect();
        let ours: Vec<(String, String, Vec<String>)> = SHELVES
            .iter()
            .map(|s| (s.tag.to_string(), s.folder.to_string(), s.exts.iter().map(|e| e.to_string()).collect()))
            .collect();
        assert_eq!(ours, cfg, "games.rs's SHELVES is not config/systems.cfg's sys lines");
        for (tag, _) in ALIASES {
            assert!(shelf_of(tag).is_some(), "{tag}");
        }
        // No alias names two shelves
        let mut seen = HashMap::new();
        for (tag, names) in ALIASES {
            for n in names {
                assert_eq!(*n, key(n));
                if let Some(was) = seen.insert(*n, tag) {
                    panic!("{n} is {was}'s and {tag}'s");
                }
            }
        }
    }

    #[test]
    fn folder_names() {
        assert_eq!(folder_shelf("SNES"), Some("SFC"));
        assert_eq!(folder_shelf("Super Nintendo Entertainment System (SFC)"), Some("SFC"));
        assert_eq!(folder_shelf("Mega Drive"), Some("MD"));
        assert_eq!(folder_shelf("psx"), Some("PS1"));
        assert_eq!(folder_shelf("Game & Watch"), Some("GW"));
        assert_eq!(folder_shelf("TurboGrafx-16"), Some("PCE"));
        assert_eq!(folder_shelf("Sega CD"), Some("SEGACD"));
        assert_eq!(folder_shelf("Neo Geo CD"), Some("NEOCD"));
        assert_eq!(folder_shelf("Downloads"), None);
        // No-Intro's and others' names
        assert_eq!(folder_shelf("Nintendo - Super Nintendo Entertainment System"), Some("SFC"));
        assert_eq!(folder_shelf("Sega - Mega Drive - Genesis"), Some("MD"));
        assert_eq!(folder_shelf("Sega - Master System - Mark III"), Some("SMS"));
        assert_eq!(folder_shelf("Nintendo - Nintendo 64 (BigEndian)"), Some("N64"));
        assert_eq!(folder_shelf("Nintendo - Family Computer Disk System (FDS)"), Some("NES"));
        assert_eq!(folder_shelf("NEC - PC Engine - TurboGrafx-16"), Some("PCE"));
        assert_eq!(folder_shelf("Sony - PlayStation"), Some("PS1"));
        assert_eq!(folder_shelf("Nintendo - Satellaview"), Some("SFC"));
    }

    #[test]
    fn the_folders_picked_are_named_apart_from_the_files() {
        let d = temp("picked");
        file(&d, "SNES/Chrono Trigger.sfc", b"sfc");
        file(&d, "Mario.nes", b"NES\x1a");
        let picked = [d.join("SNES"), d.join("Mario.nes")];
        let parts: Vec<Scan> = picked.iter().map(|p| scan(std::slice::from_ref(p), None, &mut |_| {}, &|| false)).collect();
        assert_eq!(parts[0].folders, vec![d.join("SNES").to_string_lossy().into_owned()]);
        assert!(parts[1].folders.is_empty());
        // as main.rs joins a look per picked path
        assert_eq!(merge(parts).folders, vec![d.join("SNES").to_string_lossy().into_owned()]);
    }

    /// A zip's list read, small or big, and an .fds in it seen
    #[test]
    fn no_bios_looked_for_when_the_card_has_a_good_copy() {
        let dir = std::env::temp_dir().join(format!("zyperos-needs-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let src = dir.join("src").join("NES");
        std::fs::create_dir_all(&src).unwrap();
        let zip = src.join("Zelda no Densetsu (Japan).zip");
        let mut w = zip::ZipWriter::new(std::fs::File::create(&zip).unwrap());
        w.start_file("Zelda no Densetsu (Japan).fds", zip::write::SimpleFileOptions::default()).unwrap();
        std::io::Write::write_all(&mut w, &[0u8; 64]).unwrap();
        w.finish().unwrap();
        let card = dir.join("card");
        std::fs::create_dir_all(card.join("Roms")).unwrap();
        std::fs::create_dir_all(card.join("Bios")).unwrap();
        let picked = [dir.join("src")];
        // (the Famicom Disk System's: a zip can go on other shelves, with their own)
        let need = |s: &Scan| s.games.iter().flat_map(|g| g.needs.values().cloned()).filter(|k| k == "NES-fds").collect::<Vec<_>>();
        // no card (a New Install's, about to be erased): the zip is checked
        let none = scan(&picked, None, &mut |_| {}, &|| false);
        assert_eq!(need(&none), ["NES-fds"]);
        // a card with no disksys.rom, or a bad one: checked
        std::fs::write(card.join("Bios").join("disksys.rom"), vec![0u8; 5]).unwrap();
        assert_eq!(need(&scan(&picked, Some(&card), &mut |_| {}, &|| false)), ["NES-fds"]);
        // a good copy on the card: nothing looked for
        std::fs::write(card.join("Bios").join("disksys.rom"), vec![0u8; 8192]).unwrap();
        let mut s = scan(&picked, Some(&card), &mut |_| {}, &|| false);
        assert!(need(&s).is_empty(), "{:?}", need(&s));
        // deleted from the card since: looked for again
        std::fs::remove_file(card.join("Bios").join("disksys.rom")).unwrap();
        s.recheck(Some(&CardIndex::read(&card)));
        assert_eq!(need(&s), ["NES-fds"]);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn a_zips_list_small_or_big() {
        let dir = std::env::temp_dir().join(format!("zyperos-ziplist-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let make = |name: &str, bytes: usize| {
            let p = dir.join(name);
            let mut w = zip::ZipWriter::new(std::fs::File::create(&p).unwrap());
            let stored = zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Stored);
            w.start_file("Game (Japan).fds", stored).unwrap();
            std::io::Write::write_all(&mut w, &vec![7u8; bytes]).unwrap();
            w.start_file("readme.txt", stored).unwrap();
            w.finish().unwrap();
            p
        };
        let small = make("small.zip", 1000);
        let big = make("big.zip", 3 << 20);
        for p in [&small, &big] {
            let names = zip_names(p).unwrap();
            assert_eq!(names, ["Game (Japan).fds", "readme.txt"], "{}", p.display());
            assert!(has_fds(&names));
        }
        assert_eq!(zip_names(&dir.join("none.zip")), None);
        std::fs::write(dir.join("broken.zip"), b"not a zip").unwrap();
        assert_eq!(zip_names(&dir.join("broken.zip")), None);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn games_by_extension_folder_and_zip() {
        let d = temp("kinds");
        file(&d, "Mario.nes", b"NES\x1a");
        file(&d, "loose/Zelda.gba", b"gba");
        file(&d, "Pocket/Game.ngc", b"x");
        file(&d, "Pocket/Old.ngp", b"x");
        file(&d, "Atari 2600/Pitfall.bin", b"2600");
        file(&d, "Nintendo 64/Mario 64.7z", b"7z");
        file(&d, "Arcade/sf2.7z", b"7z");
        file(&d, "stuff/Mystery.bin", b"??");
        file(&d, "art/Mario.png", b"png");
        file(&d, "Cart.p8.png", b"p8");
        file(&d, "notes.txt", b"t");
        file(&d, "Bios/scph1001.bin", b"bios");
        file(&d, ".hidden/Hidden.nes", b"x");
        file(&d, "Ports/PortMaster/pylibs/resources/soundtest.mp3", b"mp3");
        file(&d, "Ports/Doom/doom.sh", b"sh");
        file(&d, "PortMaster/themes/default_theme/click.ogg", b"ogg");
        file(&d, "Themes/Spruce/sound/bgm.mp3", b"mp3");
        let zip = d.join("Tetris.zip");
        {
            let mut w = zip::ZipWriter::new(std::fs::File::create(&zip).unwrap());
            w.start_file("Tetris.gb", zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Stored)).unwrap();
            w.write_all(b"gb").unwrap();
            w.finish().unwrap();
        }
        let zipped = |name: &str, files: &[&str]| {
            let mut w = zip::ZipWriter::new(std::fs::File::create(d.join(name)).unwrap());
            for f in files {
                w.start_file(*f, zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Stored)).unwrap();
                w.write_all(b"x").unwrap();
            }
            w.finish().unwrap();
        };
        zipped("Mixed.zip", &["Mixed.rom", "readme.txt"]);
        zipped("sf2set.zip", &["sf2.01", "sf2.02", "sf2.bin", "sf2_2.bin"]);
        zipped("Docs.zip", &["readme.txt", "map.jpg"]);
        let s = scan(std::slice::from_ref(&d), None, &mut |_| {}, &|| false);
        let tag = |n: &str| found(&s, n).tag;
        assert_eq!(tag("Mario").as_deref(), Some("NES"));
        assert_eq!(found(&s, "Mario").why, "by extension: .nes");
        assert_eq!(tag("Zelda").as_deref(), Some("GBA"));
        assert_eq!(tag("Game").as_deref(), Some("NGPC"));
        assert_eq!(tag("Old").as_deref(), Some("NGP"));
        assert_eq!(tag("Pitfall").as_deref(), Some("A2600"));
        assert_eq!(found(&s, "Pitfall").why, "by folder: Atari 2600");
        assert_eq!(tag("Mystery"), None);
        assert_eq!(found(&s, "Mystery").choices, ["A2600", "COLECO", "A5200", "VECTREX", "A7800", "MD"]);
        assert_eq!(tag("Tetris").as_deref(), Some("GB"));
        assert_eq!(found(&s, "Tetris").why, "by the file in its zip");
        assert_eq!(found(&s, "Mixed").choices, ["COLECO", "MSX2"]);
        assert_eq!(found(&s, "sf2set").choices, ["NEOGEO", "ARCADE", "MAME", "NAOMI", "AW"]);
        assert_eq!(tag("Cart.p8").as_deref(), Some("PICO8"));
        assert_eq!(tag("sf2").as_deref(), Some("ARCADE"));
        assert_eq!(s.left_out, [
            LeftOut { path: d.join("Docs.zip").display().to_string(), why: "is a zip with no game in it".into() },
        ]);
        // A .7z in a shelf's folder goes on that shelf (repacked or unpacked
        // when the card's copy is made)
        assert_eq!(tag("Mario 64").as_deref(), Some("N64"));
        assert_eq!(s.games.len(), 12, "{:?}", s.games);
        assert_eq!(s.other, 2); // the picture and the note; Bios, .hidden, Ports, PortMaster and Themes never looked in
        assert!(s.av.is_empty(), "{:?}", s.av);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_sheet_carries_its_tracks_and_discs_make_one_game() {
        let d = temp("discs");
        // Two PlayStation discs by name, in a PSX folder (their sectors are no
        // disc's, so the folder says)
        for n in 1..=2 {
            file(&d, &format!("PSX/FF (Disc {n}).bin"), &[n; 2352]);
            file(&d, &format!("PSX/FF (Disc {n}).cue"),
                 format!("FILE \"FF (Disc {n}).bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n").as_bytes());
        }
        file(&d, "Saturn/Panzer (Disc 1).cue", b"FILE \"Panzer (Disc 1).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        file(&d, "Saturn/Panzer (Disc 1).bin", &[0; 2352]);
        file(&d, "Saturn/Panzer (Disc 2).cue", b"FILE \"Panzer (Disc 2).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        file(&d, "Saturn/Panzer (Disc 2).bin", &[0; 2352]);
        for n in 1..=2 {
            file(&d, &format!("Saturn/Saga (USA)/Saga (USA) (Disc {n})/Track 01.bin"), &[0; 2352]);
            file(&d, &format!("Saturn/Saga (USA)/Saga (USA) (Disc {n})/Saga (USA) (Disc {n}).cue"),
                 b"FILE \"Track 01.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        }
        for n in 1..=2 {
            file(&d, &format!("Sega CD/Snatcher (USA) (Disc {n})/Snatcher (USA) (Disc {n}).cue"),
                 format!("FILE \"Snatcher (USA) (Disc {n}).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n").as_bytes());
            file(&d, &format!("Sega CD/Snatcher (USA) (Disc {n})/Snatcher (USA) (Disc {n}).bin"), &[0; 2352]);
        }
        for n in [1, 3] {
            file(&d, &format!("Saturn/Gap (Disc {n}).cue"),
                 format!("FILE \"Gap (Disc {n}).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n").as_bytes());
            file(&d, &format!("Saturn/Gap (Disc {n}).bin"), &[0; 2352]);
        }
        file(&d, "Saturn/Lone (Disc 1)/Lone (Disc 2).cue", b"FILE \"Lone (Disc 2).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        file(&d, "Saturn/Lone (Disc 1)/Lone (Disc 2).bin", &[0; 2352]);
        file(&d, "Sega CD/Broken.cue", b"FILE \"Gone.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        // MSU-1: the ROM, its .msu and its tracks
        file(&d, "SNES/Zelda.sfc", b"rom");
        file(&d, "SNES/Zelda.msu", b"");
        file(&d, "SNES/Zelda-1.pcm", b"MSU1....");
        file(&d, "SNES/Zelda-12.pcm", b"MSU1....");
        file(&d, "SNES/Zelda-x.pcm", b"MSU1....");
        let s = scan(std::slice::from_ref(&d), None, &mut |_| {}, &|| false);
        let ff = found(&s, "FF");
        assert_eq!((ff.tag.as_deref(), ff.discs, ff.files), (Some("PS1"), 2, 4));
        let p = s.placed(ff.id, "PS1").unwrap();
        assert_eq!(p.playlist, Some(("FF.m3u".into(), ".FF/FF (Disc 1).cue\n.FF/FF (Disc 2).cue\n".into())));
        assert!(p.files.iter().all(|(_, rel, _)| rel[0] == ".FF"));
        // The Saturn's shelf takes .m3u too (YabaSanshiro Beehive's): laid
        // out as the PlayStation's
        let pz = found(&s, "Panzer");
        let p = s.placed(pz.id, "SATURN").unwrap();
        assert_eq!(p.playlist, Some(("Panzer.m3u".into(), ".Panzer/Panzer (Disc 1).cue\n.Panzer/Panzer (Disc 2).cue\n".into())));
        assert_eq!(p.files.iter().map(|(_, r, _)| r.join("/")).collect::<Vec<_>>(),
                   [".Panzer/Panzer (Disc 1).cue", ".Panzer/Panzer (Disc 1).bin", ".Panzer/Panzer (Disc 2).cue", ".Panzer/Panzer (Disc 2).bin"]);
        // Each disc in a folder of its own, named for it: one game, each
        // disc's folder kept, so their same-named tracks stay apart
        let saga = found(&s, "Saga (USA)");
        assert_eq!((saga.tag.as_deref(), saga.discs, saga.files), (Some("SATURN"), 2, 4));
        let p = s.placed(saga.id, "SATURN").unwrap();
        assert_eq!(p.playlist, Some(("Saga (USA).m3u".into(),
            ".Saga (USA)/Saga (USA) (Disc 1)/Saga (USA) (Disc 1).cue\n.Saga (USA)/Saga (USA) (Disc 2)/Saga (USA) (Disc 2).cue\n".into())));
        assert_eq!(p.files.iter().map(|(_, r, _)| r.join("/")).collect::<Vec<_>>(),
                   [".Saga (USA)/Saga (USA) (Disc 1)/Saga (USA) (Disc 1).cue", ".Saga (USA)/Saga (USA) (Disc 1)/Track 01.bin",
                    ".Saga (USA)/Saga (USA) (Disc 2)/Saga (USA) (Disc 2).cue", ".Saga (USA)/Saga (USA) (Disc 2)/Track 01.bin"]);
        // The same on every disc shelf: the Sega CD's
        let sn = found(&s, "Snatcher (USA)");
        assert_eq!((sn.tag.as_deref(), sn.discs), (Some("SEGACD"), 2));
        assert_eq!(s.placed(sn.id, "SEGACD").unwrap().playlist.unwrap().1,
                   ".Snatcher (USA)/Snatcher (USA) (Disc 1)/Snatcher (USA) (Disc 1).cue\n.Snatcher (USA)/Snatcher (USA) (Disc 2)/Snatcher (USA) (Disc 2).cue\n");
        // A folder named for another disc, or for none, is not the disc's own
        let other = found(&s, "Lone (Disc 2)");
        assert_eq!(other.discs, 1);
        // Discs 1 and 3 with no disc 2 aren't a whole game: each its own, as
        // Beehive has them
        assert_eq!((found(&s, "Gap (Disc 1)").discs, found(&s, "Gap (Disc 3)").discs), (1, 1));
        let z = found(&s, "Zelda");
        assert_eq!((z.tag.as_deref(), z.files), (Some("SFC"), 4));
        assert_eq!(z.msu, Some(Msu { kind: "MSU-1", tracks: 2, disc: None }));
        assert_eq!(s.left_out.len(), 1);
        assert!(s.left_out[0].why.contains("Gone.bin"), "{:?}", s.left_out);
        assert!(s.placed(z.id, "PS1").is_err());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn the_players_groups_are_one_game_each_in_their_order() {
        let d = temp("groups");
        // two discs grouped by name, a disc of a near-miss name, and one in
        // another folder picked apart
        file(&d, "PSX/Quest (Disc 1).chd", b"not a chd");
        file(&d, "PSX/Quest (Disc 2).chd", b"not a chd");
        file(&d, "PSX/Quest - Disc Three.chd", b"not a chd");
        file(&d, "More/PSX/Quest (Disc 4).chd", b"not a chd");
        file(&d, "PSX/Solo.chd", b"not a chd");
        let picked = [d.join("PSX"), d.join("More")];
        let looks: Vec<Scan> = picked.iter().map(|p| scan(std::slice::from_ref(p), None, &mut |_| {}, &|| false)).collect();
        let mut s = merge(looks.clone());
        assert_eq!(found(&s, "Quest").discs, 2, "grouped by name on its own");
        let disc = |rel: &str| d.join(rel).display().to_string();
        let groups = [DiscGroup {
            name: "Quest Saga".into(),
            discs: vec![disc("PSX/Quest (Disc 2).chd"), disc("PSX/Quest (Disc 1).chd"), disc("PSX/Quest - Disc Three.chd"), disc("More/PSX/Quest (Disc 4).chd")],
        }];
        regroup(&mut s, &picked, &groups, None);
        assert!(s.ungrouped.is_empty(), "{:?}", s.ungrouped);
        let g = found(&s, "Quest Saga");
        assert_eq!((g.tag.as_deref(), g.discs), (Some("PS1"), 4));
        assert_eq!(s.placed(g.id, "PS1").unwrap().playlist.unwrap(), ("Quest Saga.m3u".to_string(),
            ".Quest Saga/Quest (Disc 2).chd\n.Quest Saga/Quest (Disc 1).chd\n.Quest Saga/Quest - Disc Three.chd\n.Quest Saga/Quest (Disc 4).chd\n".to_string()));
        assert_eq!(s.games.iter().map(|g| g.name.as_str()).collect::<Vec<_>>(), ["Quest Saga", "Solo"]);
        assert!(s.games.iter().enumerate().all(|(i, g)| g.id == i));
        // a group taking part of the automatic one: the disc left is a game
        // of its own; one naming a disc not found changes nothing
        let mut s = merge(looks);
        regroup(&mut s, &picked, &[
            DiscGroup { name: "Two".into(), discs: vec![disc("PSX/Quest (Disc 2).chd"), disc("PSX/Quest - Disc Three.chd")] },
            DiscGroup { name: "Nope".into(), discs: vec![disc("PSX/Gone.chd")] },
            DiscGroup { name: "Bad/Name".into(), discs: vec![disc("PSX/Solo.chd")] },
        ], None);
        let mut names: Vec<(&str, usize)> = s.games.iter().map(|g| (g.name.as_str(), g.discs)).collect();
        names.sort();
        assert_eq!(names, [("Quest (Disc 1)", 1), ("Quest (Disc 4)", 1), ("Solo", 1), ("Two", 2)]);
        assert_eq!(s.ungrouped.iter().map(|l| l.path.as_str()).collect::<Vec<_>>(), ["Nope", "Bad/Name"]);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn the_playlist_planned_is_the_one_the_copy_writes() {
        let d = temp("plan");
        file(&d, "Saturn/Panzer (Disc 1).cue", b"FILE \"Panzer (Disc 1).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        file(&d, "Saturn/Panzer (Disc 1).bin", &[0; 2352]);
        file(&d, "Saturn/Panzer (Disc 2).cue", b"FILE \"Panzer (Disc 2).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        file(&d, "Saturn/Panzer (Disc 2).bin", &[0; 2352]);
        let discs = [d.join("Saturn/Panzer (Disc 1).cue"), d.join("Saturn/Panzer (Disc 2).cue")];
        let p = m3u_plan(&discs, None).unwrap();
        let s = scan(&[d.join("Saturn")], None, &mut |_| {}, &|| false);
        let placed = s.placed(found(&s, "Panzer").id, "SATURN").unwrap();
        assert_eq!((p.name.as_str(), p.m3u.as_str()), ("Panzer", "Panzer.m3u"));
        assert_eq!(Some((p.m3u.clone(), p.text.clone())), placed.playlist);
        assert_eq!(p.files.iter().map(|f| f.1.as_str()).collect::<Vec<_>>(),
                   [".Panzer/Panzer (Disc 1).cue", ".Panzer/Panzer (Disc 1).bin", ".Panzer/Panzer (Disc 2).cue", ".Panzer/Panzer (Disc 2).bin"]);
        // the player's name and order
        let p = m3u_plan(&[discs[1].clone(), discs[0].clone()], Some("Panzer Dragoon")).unwrap();
        assert_eq!(p.text, ".Panzer Dragoon/Panzer (Disc 2).cue\n.Panzer Dragoon/Panzer (Disc 1).cue\n");
        assert!(m3u_plan(&discs, Some("a:b")).is_err());
        assert!(m3u_plan(&[d.join("Saturn/Gone.cue")], None).is_err());
        assert!(m3u_plan(&[], None).is_err());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_playlist_keeps_its_discs_together() {
        let d = temp("m3u");
        file(&d, "Dreamcast/Skies.m3u", b"#EXTM3U\r\nSkies (Disc 1).chd\r\nSkies (Disc 2).chd\r\n");
        file(&d, "Dreamcast/Skies (Disc 1).chd", b"not a chd");
        file(&d, "Dreamcast/Skies (Disc 2).chd", b"not a chd");
        file(&d, "Dreamcast/Lost.m3u", b"Lost (Disc 1).chd\n");
        let s = scan(&[d.join("Dreamcast")], None, &mut |_| {}, &|| false);
        let g = found(&s, "Skies");
        assert_eq!((g.tag.as_deref(), g.discs), (Some("DC"), 2));
        assert_eq!(g.why, "by folder: Dreamcast");
        assert_eq!(s.placed(g.id, "DC").unwrap().playlist.unwrap().1, ".Skies/Skies (Disc 1).chd\n.Skies/Skies (Disc 2).chd\n");
        assert_eq!(s.games.len(), 1);
        assert_eq!(s.left_out, [LeftOut { path: d.join("Dreamcast/Lost.m3u").display().to_string(),
                                          why: "lists Lost (Disc 1).chd, which is not there".into() }]);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn an_msu_md_rom_takes_its_disc() {
        let d = temp("msumd");
        file(&d, "games/Sonic.md", b"rom");
        file(&d, "games/Sonic.cue", b"FILE \"Sonic.bin\" BINARY\n  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n");
        file(&d, "games/Sonic.bin", &[0; 2352]);
        let s = scan(std::slice::from_ref(&d), None, &mut |_| {}, &|| false);
        assert_eq!(s.games.len(), 1);
        let g = found(&s, "Sonic");
        assert_eq!((g.tag.as_deref(), g.files), (Some("MD"), 3));
        assert_eq!(g.msu, Some(Msu { kind: "MSU-MD", tracks: 0, disc: Some("Sonic.cue".into()) }));
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// A .md is a Genesis game in a Genesis or Mega Drive folder; elsewhere
    /// it is notes (a README.md), counted with the other files
    #[test]
    fn a_md_is_a_game_only_in_a_genesis_folder() {
        let d = temp("md-notes");
        file(&d, "Mega Drive/Sonic.md", b"rom");
        file(&d, "Tools/README.md", b"# Notes\n");
        file(&d, "README.md", b"# Notes\n");
        let s = scan(std::slice::from_ref(&d), None, &mut |_| {}, &|| false);
        assert_eq!(s.games.iter().map(|g| g.name.as_str()).collect::<Vec<_>>(), ["Sonic"]);
        assert_eq!(found(&s, "Sonic").tag.as_deref(), Some("MD"));
        assert_eq!(s.other, 2);
        assert!(s.left_out.is_empty(), "{:?}", s.left_out);
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// A ScummVM folder is copied whole: each folder in it one game, every
    /// file in it as it is (an INSTALL.EXE no PlayStation game, a BIOS's
    /// name no BIOS), into its own folder on the card; the files loose
    /// beside them one more
    #[test]
    fn a_scummvm_folder_is_copied_whole() {
        let d = temp("scummvm-whole");
        file(&d, "ScummVM/Monkey Island/monkey.scummvm", b"monkey");
        file(&d, "ScummVM/Monkey Island/INSTALL.EXE", b"dos");
        file(&d, "ScummVM/Monkey Island/MONKEY.000", b"data");
        file(&d, "ScummVM/Loom/INSTALL.EXE", b"dos");
        file(&d, "ScummVM/Loom/CD/track1.bin", b"data");
        file(&d, "ScummVM/Loom/scph1001.bin", b"not a bios");
        file(&d, "ScummVM/notes.txt", b"loose");
        file(&d, "PlayStation/Demo.exe", b"ps-x exe");
        let s = scan(std::slice::from_ref(&d), None, &mut |_| {}, &|| false);
        let mut names: Vec<&str> = s.games.iter().map(|g| g.name.as_str()).collect();
        names.sort_unstable();
        assert_eq!(names, ["Demo", "Loom", "Monkey Island", "ScummVM (loose files)"]);
        assert_eq!(found(&s, "Demo").tag.as_deref(), Some("PS1"));
        assert!(s.left_out.is_empty(), "{:?}", s.left_out);
        let card = temp("scummvm-whole-card");
        for name in ["Monkey Island", "Loom", "ScummVM (loose files)"] {
            let g = found(&s, name);
            assert_eq!(g.tag.as_deref(), Some("SCUMMVM"));
            assert_eq!(g.makes["SCUMMVM"], [Make::Same]);
        }
        let mut got: Vec<String> = ["Monkey Island", "Loom", "ScummVM (loose files)"].iter()
            .flat_map(|n| card_paths(&card, &s.placed(found(&s, n).id, "SCUMMVM").unwrap()))
            .map(|(_, to)| to.strip_prefix(&card).unwrap().to_string_lossy().into_owned()).collect();
        got.sort();
        assert_eq!(got, ["Roms/ScummVM/Loom/CD/track1.bin", "Roms/ScummVM/Loom/INSTALL.EXE", "Roms/ScummVM/Loom/scph1001.bin",
                         "Roms/ScummVM/Monkey Island/INSTALL.EXE", "Roms/ScummVM/Monkey Island/MONKEY.000", "Roms/ScummVM/Monkey Island/monkey.scummvm",
                         "Roms/ScummVM/notes.txt"]);
        // its sheet: the files by their place in Roms/ScummVM, and the .scummvm's text
        let mi = found(&s, "Monkey Island").id;
        let sheet = s.scummvm(mi).unwrap();
        assert_eq!(sheet.files.iter().map(|f| f.0.as_str()).collect::<Vec<_>>(),
                   ["Monkey Island/monkey.scummvm", "Monkey Island/INSTALL.EXE", "Monkey Island/MONKEY.000"]);
        assert_eq!(sheet.hook, Some(("monkey.scummvm".into(), "monkey".into())));
        assert!(s.scummvm(found(&s, "Demo").id).is_none());
        // an edit of it goes on the card; the file here is left as it was, and the rest copied as they are
        let work = temp("scummvm-whole-work");
        let mut p = pick(&s, "Monkey Island", Make::Same, false);
        p.scummvm = Some("monkey1\n".into());
        let (sent, _) = send_picks(&s, &card, &work, &[p]);
        assert!(sent.failed.is_empty(), "{:?}", sent.failed);
        assert_eq!(std::fs::read(card.join("Roms/ScummVM/Monkey Island/monkey.scummvm")).unwrap(), b"monkey1\n");
        assert_eq!(std::fs::read(card.join("Roms/ScummVM/Monkey Island/MONKEY.000")).unwrap(), b"data");
        assert_eq!(std::fs::read(d.join("ScummVM/Monkey Island/monkey.scummvm")).unwrap(), b"monkey");
        std::fs::remove_dir_all(&d).unwrap();
        std::fs::remove_dir_all(&card).unwrap();
        let _ = std::fs::remove_dir_all(&work);
    }

    #[test]
    fn a_batch_naming_one_file_twice_puts_nothing() {
        let card = temp("put-twice");
        let at = card.join("Roms/NES/images");
        std::fs::create_dir_all(&at).unwrap();
        let files = [(at.clone(), "A-image.png".to_string(), &b"one"[..]), (at.clone(), "B.png".into(), &b"b"[..]), (at.clone(), "a-IMAGE.png".into(), &b"two"[..])];
        let e = put_many(&files, &mut |_| {}, &|| false, true).unwrap_err();
        assert!(e.contains("a-IMAGE.png"), "{e}");
        assert_eq!(std::fs::read_dir(&at).unwrap().count(), 0, "nothing put, no hidden parts left");
        std::fs::remove_dir_all(&card).unwrap();
    }

    /// Picks sent as the job sends them: made into something in `work`
    /// first, then sent
    fn send_picks(s: &Scan, card: &Path, work: &Path, picks: &[Pick]) -> (Sent, Vec<Progress>) {
        let mut sent = Sent::default();
        let mut items = Vec::new();
        for (i, p) in picks.iter().enumerate() {
            let j = s.job(p).unwrap();
            match j.prepare(work, &|_| {}, &AtomicBool::new(false)) {
                Ok(placed) => items.push(Item { index: i, name: j.name().into(), placed, overwrite: j.overwrite, compressed: false, cover: None }),
                Err(e) => sent.failed.push((j.name().into(), e)),
            }
        }
        let mut seen = Vec::new();
        send(card, &items, &mut sent, &mut |p| seen.push(p), &|_, _| {}, &|| false, true);
        (sent, seen)
    }

    /// The same game in another format on the card: one game. Skipped, the
    /// card's stays; replaced, the new one's files are on and the old one's
    /// off, its state following it, a file another game names left
    #[test]
    fn a_game_on_the_card_in_another_format() {
        let d = temp("otherformat");
        let (src, card) = (d.join("src"), d.join("card"));
        file(&src, "SNES/Mario.sfc", b"new mario");
        file(&src, "PSX/Ace.chd", b"new ace");
        for n in 1..=2 {
            file(&src, &format!("PSX/FF (Disc {n}).chd"), &[n; 10]);
        }
        file(&card, "Roms/SNES/Mario.zip", b"zipped");
        file(&card, "Roms/PlayStation/Ace.cue", b"FILE \"Ace.bin\" BINARY\nFILE \"Shared.bin\" BINARY\n");
        file(&card, "Roms/PlayStation/Ace.bin", b"old ace");
        file(&card, "Roms/PlayStation/Shared.bin", b"shared");
        file(&card, "Roms/PlayStation/Other.cue", b"FILE \"Shared.bin\" BINARY\n");
        file(&card, "Roms/PlayStation/FF.m3u", b".FF/FF (Disc 1).cue\n.FF/FF (Disc 2).cue\n");
        for n in 1..=2 {
            file(&card, &format!("Roms/PlayStation/.FF/FF (Disc {n}).cue"), format!("FILE \"FF (Disc {n}).bin\" BINARY\n").as_bytes());
            file(&card, &format!("Roms/PlayStation/.FF/FF (Disc {n}).bin"), b"disc");
        }
        file(&card, ".userdata/shared/.zyperos/PlayStation/Ace.cue.1.state", b"state");
        let s = scan(std::slice::from_ref(&src), Some(&card), &mut |_| {}, &|| false);
        let seen = |n: &str| { let g = found(&s, n); (g.card, g.card_as, g.card_bytes > 0) };
        assert_eq!(seen("Mario"), (OnCard::Same, Some("zip"), true));
        assert_eq!(seen("Ace"), (OnCard::Same, Some("cue"), true));
        assert_eq!(seen("FF"), (OnCard::Same, Some("cue"), true));
        for n in ["Mario", "Ace", "FF"] {
            let j = s.job(&pick(&s, n, Make::Same, false)).unwrap();
            assert!(j.on_card(&card) && j.skipped(&card), "{n}");
            let j = s.job(&pick(&s, n, Make::Same, true)).unwrap();
            assert!(!j.skipped(&card) && j.there_bytes(&card) > 0);
            let old = j.old(&card);
            let placed = j.prepare(&d.join("work"), &|_| {}, &AtomicBool::new(false)).unwrap();
            let it = Item { index: 0, name: n.into(), placed, overwrite: true, compressed: false, cover: None };
            assert!(matches!(send_one(&card, &it, &mut |_| {}, &|| false, true), Sending::Copied));
            j.clear_old(&card, &old, &it.placed).unwrap();
        }
        let ps = card.join("Roms/PlayStation");
        assert!(card.join("Roms/SNES/Mario.sfc").is_file() && !card.join("Roms/SNES/Mario.zip").exists());
        assert!(ps.join("Ace.chd").is_file() && !ps.join("Ace.cue").exists() && !ps.join("Ace.bin").exists());
        assert!(ps.join("Shared.bin").is_file() && ps.join("Other.cue").is_file());
        assert!(card.join(".userdata/shared/.zyperos/PlayStation/Ace.chd.1.state").is_file());
        let mut left: Vec<String> = std::fs::read_dir(ps.join(".FF")).unwrap().flatten().map(|e| e.file_name().to_string_lossy().into_owned()).filter(|n| !n.starts_with("._")).collect();
        left.sort();
        assert_eq!(left, ["FF (Disc 1).chd", "FF (Disc 2).chd"]);
        assert!(std::fs::read_to_string(ps.join("FF.m3u")).unwrap().contains("FF (Disc 1).chd"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_game_to_make_that_the_card_has_and_is_skipped_is_never_made() {
        let d = temp("skipmake");
        let card = d.join("card");
        std::fs::create_dir_all(&card).unwrap();
        std::fs::create_dir_all(d.join("games/Nintendo 64")).unwrap();
        std::fs::copy(Path::new(env!("CARGO_MANIFEST_DIR")).join("testdata/sevenz/game.7z"), d.join("games/Nintendo 64/Game.7z")).unwrap();
        std::fs::create_dir_all(d.join("games/Arcade")).unwrap();
        std::fs::copy(Path::new(env!("CARGO_MANIFEST_DIR")).join("testdata/sevenz/game.7z"), d.join("games/Arcade/sf2.7z")).unwrap();
        let s = scan(&[d.join("games")], None, &mut |_| {}, &|| false);
        let job = |make, overwrite| s.job(&pick(&s, "Game", make, overwrite)).unwrap();
        // Not on the card: made
        assert!(!job(Make::Zip, false).skipped(&card));
        // A zip of its name on the card (any bytes: a new one would differ
        // anyway): skipped, unless it's to be overwritten
        let p = job(Make::Zip, false).planned();
        let there = dest(&card, p.folder, &p.files[0].1);
        std::fs::create_dir_all(there.parent().unwrap()).unwrap();
        std::fs::write(&there, b"an older pack").unwrap();
        assert!(job(Make::Zip, false).skipped(&card));
        assert!(!job(Make::Zip, true).skipped(&card));
        // Copied as it is: never made, so nothing to skip here (send does)
        let same = s.job(&pick(&s, "sf2", Make::Same, false)).unwrap();
        let p = same.planned();
        let there = dest(&card, p.folder, &p.files[0].1);
        std::fs::create_dir_all(there.parent().unwrap()).unwrap();
        std::fs::write(&there, b"").unwrap();
        assert!(same.on_card(&card) && !same.skipped(&card));
        std::fs::remove_dir_all(&d).unwrap();
    }

    fn pick(s: &Scan, n: &str, make: Make, overwrite: bool) -> Pick {
        let g = found(s, n);
        Pick { id: g.id, tag: g.tag.clone().unwrap(), make, preset: handheld(), overwrite, reuse: false, cover: None, replace_cover: false, no_cover: false, no_video: false, video: None, scummvm: None }
    }

    #[test]
    fn sends_checks_and_leaves_whats_there() {
        let d = temp("copy");
        let src = d.join("src");
        let card = d.join("card");
        let work = d.join("work");
        std::fs::create_dir_all(&card).unwrap();
        file(&src, "Mario.nes", b"mario");
        file(&src, "Luigi.nes", b"luigi");
        file(&src, "Wario.nes", b"wario");
        file(&card, "Roms/NES/Luigi.nes", b"luigi");
        file(&card, "Roms/NES/Wario.nes", b"old wario!");
        for n in 1..=2 {
            file(&src, &format!("PSX/FF (Disc {n}).chd"), &[n; 10]);
        }
        let s = scan(std::slice::from_ref(&src), Some(&card), &mut |_| {}, &|| false);
        assert_eq!(found(&s, "Mario").card, OnCard::New);
        assert_eq!(found(&s, "Luigi").card, OnCard::Same);
        assert_eq!(found(&s, "Wario").card, OnCard::Different);
        let job = |n: &str| s.job(&pick(&s, n, Make::Same, false)).unwrap();
        assert!(!job("Mario").on_card(&card) && job("Luigi").on_card(&card) && job("Wario").on_card(&card));
        let picks: Vec<Pick> = ["Mario", "Luigi", "Wario", "FF"].iter().map(|n| pick(&s, n, Make::Same, false)).collect();
        let (sent, seen) = send_picks(&s, &card, &work, &picks);
        assert_eq!((sent.copied, sent.already_there, sent.bytes, sent.failed.len()), (2, 2, 25, 0));
        assert_eq!(std::fs::read(card.join("Roms/NES/Mario.nes")).unwrap(), b"mario");
        assert_eq!(std::fs::read(card.join("Roms/NES/Wario.nes")).unwrap(), b"old wario!");
        assert_eq!(std::fs::read_to_string(card.join("Roms/PlayStation/FF.m3u")).unwrap(),
                   ".FF/FF (Disc 1).chd\n.FF/FF (Disc 2).chd\n");
        assert_eq!(std::fs::read(card.join("Roms/PlayStation/.FF/FF (Disc 2).chd")).unwrap(), [2; 10]);
        assert_eq!(seen.last(), Some(&Progress::GameCopy { done: 35, total: 35 }));
        // Overwritten when asked; nothing left behind
        send_picks(&s, &card, &work, &[pick(&s, "Wario", Make::Same, true)]);
        assert_eq!(std::fs::read(card.join("Roms/NES/Wario.nes")).unwrap(), b"wario");
        let names: Vec<String> = std::fs::read_dir(card.join("Roms/NES")).unwrap().map(|e| file_name(&e.unwrap().path())).collect();
        assert!(names.iter().all(|n| !n.ends_with(".part")), "{names:?}");
        // A game that can't be sent is reported, and the next one goes
        std::fs::remove_file(card.join("Roms/NES/Mario.nes")).unwrap();
        std::fs::write(src.join("Luigi.nes"), b"longer luigi").unwrap();
        let (sent, _) = send_picks(&s, &card, &work, &[pick(&s, "Luigi", Make::Same, true), pick(&s, "Mario", Make::Same, false)]);
        assert_eq!((sent.copied, sent.failed.len()), (1, 1));
        assert!(sent.failed[0].1.contains("changed since"), "{:?}", sent.failed);
        // A shelf it can't be made into for is refused
        assert!(s.job(&pick(&s, "Mario", Make::Chd, false)).is_err());
        // The card's own folder is never looked in
        let s = scan(std::slice::from_ref(&card), Some(&card), &mut |_| {}, &|| false);
        assert!(s.games.is_empty() && s.left_out[0].why == "is on the card itself");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_7z_is_repacked_or_unpacked_for_its_shelf() {
        let d = temp("sevenz");
        let src = d.join("src");
        let card = d.join("card");
        let work = d.join("work");
        std::fs::create_dir_all(&card).unwrap();
        let fixture = Path::new(env!("CARGO_MANIFEST_DIR")).join("testdata/sevenz/game.7z");
        std::fs::create_dir_all(src.join("Nintendo 64")).unwrap();
        std::fs::create_dir_all(src.join("Arcade")).unwrap();
        std::fs::copy(&fixture, src.join("Nintendo 64/Game.7z")).unwrap();
        std::fs::copy(&fixture, src.join("Arcade/sf2.7z")).unwrap();
        let s = scan(std::slice::from_ref(&src), Some(&card), &mut |_| {}, &|| false);
        let g = found(&s, "Game");
        assert_eq!((g.tag.as_deref(), g.makes["N64"].as_slice()), (Some("N64"), [Make::Zip].as_slice()));
        assert_eq!(found(&s, "sf2").makes["ARCADE"], [Make::Same]);
        let (sent, _) = send_picks(&s, &card, &work, &[pick(&s, "Game", Make::Zip, false), pick(&s, "sf2", Make::Same, false)]);
        assert_eq!((sent.copied, sent.failed.len()), (2, 0), "{:?}", sent.failed);
        let mut z = zip::ZipArchive::new(std::fs::File::open(card.join("Roms/Nintendo 64/Game.zip")).unwrap()).unwrap();
        assert_eq!(z.by_name("Game.z64").unwrap().size(), 300 * 1024);
        assert_eq!(std::fs::read(card.join("Roms/Arcade/sf2.7z")).unwrap(), std::fs::read(&fixture).unwrap());
        assert!(work.join("Game.zip").is_file()); // the folder kept keeps it
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[cfg(unix)]
    #[test]
    fn a_link_on_the_card_is_refused() {
        let d = temp("link");
        let card = d.join("card");
        let away = d.join("away");
        std::fs::create_dir_all(card.join("Roms")).unwrap();
        std::fs::create_dir_all(&away).unwrap();
        std::os::unix::fs::symlink(&away, card.join("Roms/NES")).unwrap();
        let src = file(&d, "src/Mario.nes", b"mario");
        let s = scan(&[src.parent().unwrap().to_path_buf()], Some(&card), &mut |_| {}, &|| false);
        let (sent, _) = send_picks(&s, &card, &d.join("work"), &[pick(&s, "Mario", Make::Same, false)]);
        assert!(sent.failed[0].1.contains("link"), "{:?}", sent.failed);
        assert_eq!(std::fs::read_dir(&away).unwrap().count(), 0);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn nothing_in_a_bios_folder_is_a_game() {
        let d = temp("biosdirs");
        file(&d, "PlayStation/Crash.bin", b"game");
        file(&d, "PlayStation/Crash.cue", b"FILE \"Crash.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n");
        for f in ["Bios/scph1001.bin", "BIOS Files/psx/scph7001.bin", "bios_files/gba.gba", "PS1 BIOS/x.bin", "Bios-Collection/deep/er/neogeo.zip", "PlayStation/scph5501.bin"] {
            file(&d, f, b"bios");
        }
        let s = scan(std::slice::from_ref(&d), None, &mut |_| {}, &|| false);
        let names: Vec<&str> = s.games.iter().map(|g| g.name.as_str()).collect();
        assert_eq!(names, ["Crash"]);
        // a BIOS folder picked itself, or a file picked from one: left out, saying why
        let s = scan(&[d.join("Bios"), d.join("BIOS Files/psx/scph7001.bin")], None, &mut |_| {}, &|| false);
        assert!(s.games.is_empty());
        assert_eq!(s.left_out.len(), 2);
        assert!(s.left_out.iter().all(|l| l.why.contains("BIOS panel")), "{:?}", s.left_out);
        // a game's own name with "bios" in it is not a folder of them
        assert!(bios_folder("BIOS") && bios_folder("bios files") && bios_folder("PS1-BIOS") && bios_folder("BiosFiles"));
        assert!(!bios_folder("Biohazard") && !bios_folder("SNES"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn folders_looked_through_apart_and_joined_are_as_one_look() {
        let d = temp("merge");
        let card = d.join("card");
        std::fs::create_dir_all(&card).unwrap();
        let list = |name: &str| format!("<gameList><game><path>./{name}.sfc</path><name>{name}</name><image>./images/{name}.png</image></game></gameList>");
        for (dir, name) in [("one/SNES", "Mario"), ("two/SNES", "Zelda")] {
            file(&d, &format!("{dir}/{name}.sfc"), b"rom");
            file(&d, &format!("{dir}/images/{name}.png"), b"png!");
            file(&d, &format!("{dir}/gamelist.xml"), list(name).as_bytes());
        }
        let (one, two) = (d.join("one"), d.join("two"));
        let both = scan(&[one.clone(), two.clone()], Some(&card), &mut |_| {}, &|| false);
        let joined = merge(vec![
            scan(&[one], Some(&card), &mut |_| {}, &|| false),
            scan(&[two], Some(&card), &mut |_| {}, &|| false),
        ]);
        let names = |s: &Scan| s.games.iter().map(|g| (g.id, g.name.clone(), g.media.as_ref().map(|m| (m.list, m.covers)))).collect::<Vec<_>>();
        assert_eq!(names(&joined), names(&both));
        assert_eq!(names(&joined)[1], (1, "Zelda".to_string(), Some((1, 4))));
        assert_eq!((joined.es.len(), joined.media[1].as_ref().map(|m| m.list)), (2, Some(1)));
        assert_eq!(joined.es[1].dir, d.join("two/SNES"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn media_switched_off_is_never_looked_for_and_read_alone_when_on() {
        let d = temp("medialook");
        file(&d, "SNES/Mario.sfc", b"rom");
        file(&d, "SNES/images/Mario.png", b"png!");
        file(&d, "SNES/videos/Mario.mp4", b"video!");
        file(&d, "SNES/gamelist.xml", b"<gameList><game><path>./Mario.sfc</path><name>Mario</name></game></gameList>");
        let off = MediaLook::NONE;
        let s = scan_with(std::slice::from_ref(&d), None, off, &mut |_| {}, &|| false);
        assert_eq!((s.games.len(), s.es.len(), s.media.len(), s.looked), (1, 0, 1, off));
        assert!(s.games[0].media.is_none() && s.media[0].is_none());
        // names and details only: the list, no box art or video looked at
        let details = MediaLook { details: true, covers: false, videos: false };
        let mut s = scan_with(std::slice::from_ref(&d), None, details, &mut |_| {}, &|| false);
        assert_eq!(s.games[0].media.as_ref().map(|m| (m.entry, m.covers, m.videos)), Some((true, 0, 0)));
        assert_eq!((s.lists[0].covers, s.lists[0].videos), (0, 0));
        // box art switched on after: read, and only it, the games as they were
        let more = s.looked.or(MediaLook { details: false, covers: true, videos: false });
        look_media(&mut s, std::slice::from_ref(&d), more, &mut |_| {});
        assert_eq!(s.games[0].media.as_ref().map(|m| (m.entry, m.covers, m.videos)), Some((true, 4, 0)));
        assert!(s.looked.has(details) && !s.looked.has(MediaLook::ALL));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn box_art_or_video_removed_or_replaced_on_its_sheet_is_not_brought_with_its_list() {
        let d = temp("mediapick");
        file(&d, "SNES/Mario.sfc", b"rom");
        file(&d, "SNES/images/Mario.png", b"png!");
        file(&d, "SNES/videos/Mario.mp4", b"video!");
        file(&d, "SNES/gamelist.xml", b"<gameList><game><path>./Mario.sfc</path><name>Mario</name></game></gameList>");
        let s = scan_with(std::slice::from_ref(&d), None, MediaLook::ALL, &mut |_| {}, &|| false);
        let both = |j: &Job| j.media.as_ref().map(|m| (m.covers.len(), m.videos.len()));
        let mut p = pick(&s, "Mario", Make::Same, false);
        assert_eq!(both(&s.job(&p).unwrap()), Some((1, 1)));
        // removed: neither copied, nor a cover put in its place
        p.no_cover = true;
        p.no_video = true;
        p.cover = Some(d.join("other.png"));
        let j = s.job(&p).unwrap();
        assert_eq!((both(&j), j.cover.is_some(), j.no_cover, j.video.is_some()), (Some((0, 0)), false, true, false));
        assert_eq!(j.dropped, vec![d.join("SNES/images/Mario.png"), d.join("SNES/videos/Mario.mp4")]);
        // replaced: a chosen video in place of its own, a chosen picture over its list's
        let mut p = pick(&s, "Mario", Make::Same, false);
        p.video = Some(d.join("mine.mp4"));
        p.cover = Some(d.join("mine.png"));
        p.replace_cover = true;
        let j = s.job(&p).unwrap();
        assert_eq!((both(&j), j.video.clone(), j.cover.clone()), (Some((0, 0)), Some(d.join("mine.mp4")), Some(d.join("mine.png"))));
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// Real games made into what they can best be and sent to a folder:
    /// GAMES_DIR=<folder> CARD_DIR=<empty folder> cargo test games::tests::a_real_send -- --ignored --nocapture
    #[test]
    #[ignore]
    fn a_real_send() {
        let dir = PathBuf::from(std::env::var("GAMES_DIR").expect("GAMES_DIR"));
        let card = PathBuf::from(std::env::var("CARD_DIR").expect("CARD_DIR"));
        let s = scan(&[dir], Some(&card), &mut |_| {}, &|| false);
        let picks: Vec<Pick> = s.games.iter().filter_map(|g| {
            let tag = g.tag.clone()?;
            let make = *g.makes[&tag].iter().find(|m| **m != Make::Same).unwrap_or(&Make::Same);
            println!("{} on {tag}: {make:?} of {:?}, about {:?}", g.name, g.makes[&tag], g.info);
            Some(Pick { id: g.id, tag, make, preset: handheld(), overwrite: false, reuse: false, cover: None, replace_cover: false, no_cover: false, no_video: false, video: None, scummvm: None })
        }).collect();
        let t = std::time::Instant::now();
        let (sent, _) = send_picks(&s, &card, &card.join("made"), &picks);
        println!("{sent:?} in {:?}", t.elapsed());
    }

    /// What a look through real folders finds, to read:
    /// The speed test: a real send to a card, timed part by part. The first
    /// SEND_EACH games (by name) of each of SEND_FROM's folders (":" between
    /// them), each made into what compresses it best (.hive, then .chd,
    /// then .zip), in SEND_WORK (kept: a game made there before is used
    /// again, so runs after the first time only the copy), then sent to the
    /// card at SEND_TO, over what's there. A folder ending "=same" sends its
    /// games as they are (a loose MSU-1 set: many small files).
    /// SEND_FROM=<a>:<b>=same SEND_EACH=3 SEND_WORK=<folder> SEND_TO=/Volumes/ZYPEROS \
    ///   cargo test --release games::tests::a_speed_test -- --ignored --nocapture
    #[test]
    #[ignore]
    fn a_speed_test() {
        let var = |k: &str| std::env::var(k).unwrap_or_else(|_| panic!("{k}"));
        let each: usize = var("SEND_EACH").parse().unwrap();
        let (work, card) = (PathBuf::from(var("SEND_WORK")), PathBuf::from(var("SEND_TO")));
        let cancel = AtomicBool::new(false);
        let jobs = speed_jobs(&var("SEND_FROM"), each, true);
        let mut items = Vec::new();
        let (mut source, mut made_bytes) = (0u64, 0u64);
        let t = Instant::now();
        for (i, j) in jobs.iter().enumerate() {
            let one = Instant::now();
            let placed = j.prepare(&work, &|_| {}, &cancel).unwrap();
            let after: u64 = placed.files.iter().map(|f| f.2).sum();
            source += j.source_bytes();
            made_bytes += after;
            println!("  {:?} {:50} {:>6} MB -> {:>6} MB in {:.1} s", j.make, j.name(), j.source_bytes() / 1_000_000, after / 1_000_000,
                     one.elapsed().as_secs_f64());
            items.push(Item { index: i, name: j.name().into(), placed, overwrite: true, compressed: j.make != Make::Same, cover: None });
        }
        println!("made: {} games, {} MB -> {} MB, {:.1} s", jobs.len(), source / 1_000_000, made_bytes / 1_000_000, t.elapsed().as_secs_f64());
        TIMES.reset();
        let mut sent = Sent::default();
        let t = Instant::now();
        // SEND_CHECK=0: not read back
        let check = std::env::var("SEND_CHECK").map_or(true, |v| v != "0");
        send(&card, &items, &mut sent, &mut |_| {}, &|_, _| {}, &|| false, check);
        println!("sent: {} copied, {} failed {:?}, {:.1} s", sent.copied, sent.failed.len(), sent.failed, t.elapsed().as_secs_f64());
        println!("{}", TIMES.report());
    }

    /// GAMES_DIR=<folder> cargo test games::tests::a_real_scan -- --ignored --nocapture
    #[test]
    #[ignore]
    fn a_real_scan() {
        let dir = PathBuf::from(std::env::var("GAMES_DIR").expect("GAMES_DIR"));
        let t = std::time::Instant::now();
        let s = scan(&[dir], None, &mut |_| {}, &|| false);
        let mut by: std::collections::BTreeMap<String, (usize, u64)> = Default::default();
        for g in &s.games {
            let e = by.entry(g.tag.clone().unwrap_or_else(|| "(choose)".into())).or_default();
            e.0 += 1;
            e.1 += g.bytes;
        }
        println!("{} games in {:?}, {} other files, cut {}", s.games.len(), t.elapsed(), s.other, s.cut);
        for (t, (n, b)) in &by {
            println!("  {t:10} {n:6} {:>8} MB", b / 1_000_000);
        }
        let mut whys: std::collections::BTreeMap<String, usize> = Default::default();
        for g in &s.games {
            *whys.entry(g.why.split(',').next().unwrap().to_string()).or_default() += 1;
        }
        println!("why: {whys:?}");
        for g in s.games.iter().filter(|g| g.tag.is_none()).take(15) {
            println!("  choose: {} {:?}", g.name, g.choices);
        }
        for g in s.games.iter().filter(|g| g.discs > 1).take(10) {
            println!("  discs: {} {:?} {}", g.name, g.tag, g.discs);
        }
        for l in s.left_out.iter().take(15) {
            println!("  left out: {} {}", l.path, l.why);
        }
        println!("left out: {}", s.left_out.len());
    }

    #[test]
    fn card_names() {
        assert!(card_name("Final Fantasy VII (Disc 1).cue"));
        assert!(!card_name("What?.nes"));
        assert!(!card_name("a:b"));
        assert!(!card_name(""));
        assert!(!card_name(&"x".repeat(256)));
    }
}
