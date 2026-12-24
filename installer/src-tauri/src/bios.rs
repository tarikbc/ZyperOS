// BIOS files for the games Add games copies: which a game needs, which are
// optional, and the player's own files copied into the card's Bios/ folder.
// Never downloaded: only files the player has are copied.
//
// What a game needs is what the launcher refuses a game without, from
// config/systems.cfg (a test holds the two the same): a shelf's disc bios
// for its disc games (the sys line's last field: a TurboGrafx-CD game's
// syscard3.pce), a `bios|tag|names` line's for every game on its shelf (the
// ColecoVision's), a `bios|tag|names|extensions` line's for those types of
// file (an .fds image's disksys.rom, on the NES shelf, a zip holding one
// too). The names after the first are other names for the same file, any one
// will do, as the launcher takes them (src/biosfile.h); the sizes are the
// `firmware|name|bytes` lines', a file of another size being no copy the
// core can start.
//
// Optional ones are this installer's own list, said as optional: a core that
// runs without its BIOS and does more with it (the Game Boy Advance's boot
// animation), as config/systems.cfg's notes and docs/guide.md say.

use serde::Serialize;
use std::path::{Path, PathBuf};

/// One BIOS file a shelf's games take, as the page shows it
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Bios {
    /// Which, for the games that need it ("PCE-disc", "NES-fds")
    pub key: &'static str,
    pub tag: &'static str,
    /// Its names in Bios/ (a folder in it for some), the first the one asked
    /// for: any one will do
    pub names: &'static [&'static str],
    /// The sizes a good copy is; none to judge by being there alone
    pub sizes: &'static [u64],
    /// What it is for, said on the page
    pub what: &'static str,
    pub optional: bool,
    /// An optional one only some of its shelf's games take: what `needs` says of those
    pub with: Option<&'static str>,
}

const fn need(key: &'static str, tag: &'static str, names: &'static [&'static str], sizes: &'static [u64],
              what: &'static str) -> Bios {
    Bios { key, tag, names, sizes, what, optional: false, with: None }
}

const fn may(key: &'static str, tag: &'static str, names: &'static [&'static str], sizes: &'static [u64],
             what: &'static str) -> Bios {
    Bios { key, tag, names, sizes, what, optional: true, with: None }
}

/// As `may`, for the games `needs` says `with` of
const fn some(key: &'static str, tag: &'static str, names: &'static [&'static str], sizes: &'static [u64],
              what: &'static str, with: &'static str) -> Bios {
    Bios { key, tag, names, sizes, what, optional: true, with: Some(with) }
}

/// Every BIOS the installer knows: those a game needs (config/systems.cfg),
/// then the optional ones
pub const ALL: &[Bios] = &[
    need("PCE-disc", "PCE", &["syscard3.pce"], &[262144, 262656], "TurboGrafx-CD games"),
    need("SEGACD-disc", "SEGACD", &["bios_CD_U.bin"], &[131072], "Sega CD games"),
    need("3DO-disc", "3DO", &["panafz10.bin"], &[1048576], "3DO games"),
    need("SATURN-disc", "SATURN", &["saturn_bios.bin", "sega_101.bin", "mpr-17933.bin"], &[524288], "Saturn games"),
    need("PS1-disc", "PS1", &["scph5501.bin"], &[524288], "PlayStation games"),
    need("NEOCD-disc", "NEOCD", &["neocd/neocd.bin"], &[524288], "Neo Geo CD games"),
    need("DC-disc", "DC", &["dc/dc_boot.bin"], &[2097152], "Dreamcast games"),
    need("COLECO-all", "COLECO", &["coleco.rom", "colecovision.rom", "os7.u2"], &[8192], "ColecoVision games"),
    need("NES-fds", "NES", &["disksys.rom"], &[8192], "Famicom Disk System games (.fds)"),
    may("GB-boot", "GB", &["gb_bios.bin"], &[256], "the Game Boy's start-up logo"),
    may("GBC-boot", "GBC", &["gbc_bios.bin"], &[2304], "the Game Boy Color's start-up logo"),
    may("GBA-boot", "GBA", &["gba_bios.bin"], &[16384], "the Game Boy Advance's boot animation"),
    may("A7800-boot", "A7800", &["7800 BIOS (U).rom"], &[], "the Atari logo at start"),
    may("A5200-bios", "A5200", &["5200.rom"], &[], "the Atari 5200's own BIOS; it runs without"),
    may("PKMINI-bios", "PKMINI", &["bios.min"], &[], "the Pokémon Mini's own BIOS; it runs without"),
    may("NDS-bios7", "NDS", &["bios7.bin"], &[16384], "encrypted DS dumps"),
    may("NDS-bios9", "NDS", &["bios9.bin"], &[4096], "encrypted DS dumps"),
    may("NDS-firmware", "NDS", &["firmware.bin"], &[131072, 262144, 524288], "the DS's own start screen"),
    some("SFC-bsx", "SFC", &["BS-X.bin"], &[1048576], "Satellaview games", "SFC-bsx"),
    // blueMSX's own machines (Machines/MSX2+ and MSXturboR, their config.ini); a cartridge starts without them, on C-BIOS
    may("MSX2-msx2p", "MSX2", &["Machines/Shared Roms/MSX2P.rom"], &[32768], "MSX2+ games"),
    may("MSX2-msx2pext", "MSX2", &["Machines/Shared Roms/MSX2PEXT.rom"], &[16384], "MSX2+ games"),
    may("MSX2-msx2pmus", "MSX2", &["Machines/Shared Roms/MSX2PMUS.rom"], &[16384], "MSX2+ games"),
    may("MSX2-disk", "MSX2", &["Machines/Shared Roms/PANASONICDISK.rom"], &[16384], "MSX2+ games"),
    may("MSX2-msxkanji", "MSX2", &["Machines/Shared Roms/MSXKANJI.rom"], &[32768], "MSX2+ games"),
    may("MSX2-kanji", "MSX2", &["Machines/Shared Roms/KANJI.rom"], &[262144], "MSX2+ games"),
    may("MSX2-xbasic2", "MSX2", &["Machines/Shared Roms/XBASIC2.rom"], &[16384], "MSX2+ games"),
    may("MSX2-moonsound", "MSX2", &["Machines/Shared Roms/MOONSOUND.rom"], &[2097152], "MSX2+ games"),
    some("MSX2-msxtr", "MSX2", &["Machines/Shared Roms/MSXTR.rom"], &[32768], "MSX turbo R games", "MSX2-turbor"),
    some("MSX2-msxtrext", "MSX2", &["Machines/Shared Roms/MSXTREXT.rom"], &[16384], "MSX turbo R games", "MSX2-turbor"),
    some("MSX2-msxtrmus", "MSX2", &["Machines/Shared Roms/MSXTRMUS.rom"], &[16384], "MSX turbo R games", "MSX2-turbor"),
    some("MSX2-msxtropt", "MSX2", &["Machines/Shared Roms/MSXTROPT.rom"], &[16384], "MSX turbo R games", "MSX2-turbor"),
    some("MSX2-msxdos23", "MSX2", &["Machines/Shared Roms/MSXDOS23.rom"], &[65536], "MSX turbo R games", "MSX2-turbor"),
];

/// The launcher's disc images (src/library.c's DISC_EXTS), and a Beehive
/// pack, which is one disc too
const DISC: &[&str] = &["m3u", "chd", "cue", "ccd", "toc", "iso", "cso", "img", "pbp", "mdf", "cbn", "bin", "mds", "hive"];

fn ext(p: &Path) -> String {
    p.extension().map(|e| e.to_string_lossy().to_ascii_lowercase()).unwrap_or_default()
}

/// Whether a zip holds an .fds image (a Famicom Disk System game in a zip on
/// the NES shelf)
fn zip_has_fds(p: &Path) -> bool {
    crate::games::zip_names(p).is_some_and(|n| crate::games::has_fds(&n))
}

/// Whether `main` is in a folder named `name`, its spaces and marks aside ("Nintendo - Satellaview" too)
fn in_folder(main: &Path, name: &str) -> bool {
    main.parent().is_some_and(|d| d.iter().any(|p| {
        let k: String = p.to_string_lossy().chars().filter(|c| c.is_alphanumeric()).flat_map(char::to_lowercase).collect();
        k.ends_with(name)
    }))
}

/// The BIOS a game whose main file is `main` needs on shelf `tag`, by key.
/// `fds`: whether its zip holds an .fds, where the look read the zip
/// already (the zip is opened here only when it didn't)
pub fn needs(tag: &str, main: &Path, fds: Option<bool>) -> Option<&'static str> {
    let e = ext(main);
    match tag {
        "NES" if e == "fds" || (e == "zip" && fds.unwrap_or_else(|| zip_has_fds(main))) => Some("NES-fds"),
        "COLECO" => Some("COLECO-all"),
        // (told by their folder: nothing in the file says it)
        "SFC" => in_folder(main, "satellaview").then_some("SFC-bsx"),
        "MSX2" => in_folder(main, "msxturbor").then_some("MSX2-turbor"),
        _ => ALL
            .iter()
            .find(|b| !b.optional && b.tag == tag && b.key.ends_with("-disc"))
            .filter(|_| DISC.contains(&e.as_str()) || e == "gdi" || e == "cdi")
            .map(|b| b.key),
    }
}

/// As `needs`, but none on a shelf whose every BIOS its games can need the
/// card already has a good copy of (`have`, by key): its games' files aren't
/// looked at then (a NES zip isn't opened). Any system in ALL, as it is
/// added, by its own rows. The card about to be erased by a New Install
/// isn't asked about, so `have` is empty there
pub fn needs_unless(tag: &str, main: &Path, fds: Option<bool>, have: &std::collections::BTreeSet<&'static str>) -> Option<&'static str> {
    let mut theirs = ALL.iter().filter(|b| !b.optional && b.tag == tag).peekable();
    if theirs.peek().is_some() && theirs.all(|b| have.contains(b.key)) {
        return None;
    }
    needs(tag, main, fds).filter(|k| !have.contains(k))
}

/// The keys of the BIOS the card has a good copy of (on_card's list)
pub fn good(on_card: &[(&'static str, &'static str, bool, u64)]) -> std::collections::BTreeSet<&'static str> {
    on_card.iter().filter(|(_, _, ok, _)| *ok).map(|(k, ..)| *k).collect()
}

/// The known BIOS a file named `name` is, by its name in Bios/ (the last
/// part of a name with a folder), any case
pub fn by_name(name: &str) -> Option<(&'static Bios, &'static str)> {
    let name = name.to_ascii_lowercase();
    ALL.iter().find_map(|b| {
        b.names
            .iter()
            .find(|n| n.rsplit('/').next().is_some_and(|last| last.to_ascii_lowercase() == name))
            .map(|n| (b, *n))
    })
}

/// Whether `bytes` is a size a good copy of `b` is
pub fn good_size(b: &Bios, bytes: u64) -> bool {
    b.sizes.is_empty() || b.sizes.contains(&bytes)
}

/// Whether the card's file at `there` is a BIOS of the wrong size and the
/// one going to `to` (its path on the card), of `bytes`, a good copy
pub fn replaces(to: &str, there: &Path, bytes: u64) -> bool {
    let Some((b, _)) = by_name(to.rsplit('/').next().unwrap_or(to)) else { return false };
    good_size(b, bytes) && std::fs::metadata(there).is_ok_and(|m| m.is_file() && !good_size(b, m.len()))
}

/// A BIOS file found among the player's files, or chosen
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Found {
    pub key: &'static str,
    /// Its name in Bios/, folder and all ("dc/dc_boot.bin")
    pub name: &'static str,
    pub path: String,
    pub bytes: u64,
    /// A size a good copy is
    pub good: bool,
}

/// `path` as a BIOS file, when its name is one
pub fn found(path: &Path) -> Option<Found> {
    let file = path.file_name()?.to_string_lossy().into_owned();
    let (b, name) = by_name(&file)?;
    let bytes = crate::shareindex::stamp(path)?.0;
    Some(Found { key: b.key, name, path: path.to_string_lossy().into_owned(), bytes, good: good_size(b, bytes) })
}

/// Which of each BIOS's names the card at `volume` has in Bios/, and whether
/// it is a good copy: by key
pub fn on_card(card: &crate::cardindex::CardIndex) -> Vec<(&'static str, &'static str, bool, u64)> {
    let mut out = Vec::new();
    for b in ALL {
        // The first name there, as the launcher takes it
        if let Some((n, len)) = b.names.iter().find_map(|n| {
            let p = n.split('/').fold(card.volume.join("Bios"), |p, part| p.join(part));
            card.size(&p).map(|len| (*n, len))
        }) {
            out.push((b.key, n, good_size(b, len), len));
        }
    }
    out
}

/// BIOS `key`'s file deleted from the card's Bios folder: the first of its
/// names there, the one on_card finds and the launcher takes
pub fn delete_on_card(volume: &Path, key: &str) -> Result<(), String> {
    let b = ALL.iter().find(|b| b.key == key).ok_or("That BIOS file is not known.")?;
    let p = b
        .names
        .iter()
        .map(|n| n.split('/').fold(volume.join("Bios"), |p, part| p.join(part)))
        .find(|p| p.is_file())
        .ok_or("It is not on the card anymore.")?;
    crate::unlink::file(&p).map_err(|e| format!("Deleting {}: {e}", p.display()))
}

/// The files under `dir` (its folders too, `depth` deep, none hidden, no
/// link followed) named as a BIOS the installer knows: a player's BIOS
/// folder, wherever its files are in it
pub fn look(dir: &Path, depth: usize, cancelled: &dyn Fn() -> bool) -> Vec<PathBuf> {
    let mut out = Vec::new();
    crate::shareindex::ahead(dir, cancelled);
    let mut stack = vec![(dir.to_path_buf(), 0usize)];
    let mut seen = 0usize;
    while let Some((d, at)) = stack.pop() {
        if cancelled() || seen >= crate::games::MAX_FILES {
            break;
        }
        // (on a network share, from what was kept of the folder)
        for (p, file, dir) in crate::shareindex::kinds(&d) {
            let name = p.file_name().unwrap_or_default().to_string_lossy().into_owned();
            if name.starts_with('.') {
                continue;
            }
            seen += 1;
            if dir && at < depth {
                stack.push((p, at + 1));
            } else if file && by_name(&name).is_some() {
                out.push(p);
            }
        }
    }
    out.sort();
    out
}

/// A BIOS file to copy, as the page picks it: which, and the player's file
#[derive(serde::Deserialize, Clone, Debug)]
pub struct Pick {
    pub key: String,
    pub path: String,
}

/// `path` as BIOS `key`, chosen for it: named in Bios/ as its file is where
/// that is one of the BIOS's names, else as the name asked for
pub fn chosen(key: &str, path: &Path) -> Result<Found, String> {
    let b = ALL.iter().find(|b| b.key == key).ok_or("Unknown BIOS")?;
    let file = path.file_name().map(|n| n.to_string_lossy().to_ascii_lowercase()).unwrap_or_default();
    let name = b
        .names
        .iter()
        .find(|n| n.rsplit('/').next().is_some_and(|last| last.to_ascii_lowercase() == file))
        .unwrap_or(&b.names[0]);
    let bytes = std::fs::metadata(path).map_err(|e| format!("Reading {}: {e}", path.display()))?.len();
    Ok(Found { key: b.key, name, path: path.to_string_lossy().into_owned(), bytes, good: good_size(b, bytes) })
}

/// Each BIOS picked into the card's Bios/ folder at `volume`, through
/// `put` (games.rs's: written to a hidden name, read back, renamed): the
/// names copied, and those that weren't with why. A file of a size no good
/// copy is goes nowhere: the core would not start with it
pub fn copy(volume: &Path, picks: &[Pick], put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>)
            -> (Vec<String>, Vec<(String, String)>) {
    let (mut done, mut failed) = (Vec::new(), Vec::new());
    let mut machines: std::collections::BTreeSet<PathBuf> = Default::default();
    for p in picks {
        let f = match chosen(&p.key, Path::new(&p.path)) {
            Ok(f) => f,
            Err(e) => {
                failed.push((p.key.clone(), e));
                continue;
            }
        };
        if !f.good {
            failed.push((f.name.to_string(), format!("{} bytes is no size a good copy of it is", f.bytes)));
            continue;
        }
        let mut dir = volume.join("Bios");
        let mut parts: Vec<&str> = f.name.split('/').collect();
        let last = parts.pop().unwrap_or(f.name);
        for d in parts {
            dir = dir.join(d);
        }
        let r = std::fs::create_dir_all(&dir)
            .map_err(|e| format!("Making {} on the card: {e}", dir.display()))
            .and_then(|_| put(&dir, last, Path::new(&f.path)));
        match r {
            Ok(()) => {
                if f.name.starts_with("Machines/") {
                    machines.extend(Path::new(&f.path).ancestors().nth(2).filter(|d| d.file_name().is_some_and(|n| n.eq_ignore_ascii_case("Machines"))).map(Path::to_path_buf));
                }
                done.push(f.name.to_string())
            }
            Err(e) => failed.push((f.name.to_string(), e)),
        }
    }
    for m in machines {
        if let Err(e) = msx_machines(&m, volume, put) {
            failed.push(("Machines".into(), e));
        }
    }
    (done, failed)
}

/// blueMSX's own files beside the player's MSX BIOS, without which it starts no machine: each machine's config.ini
/// in `from` (the Machines folder) and the Databases folder beside it. One on the card already stays
fn msx_machines(from: &Path, volume: &Path, put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>) -> Result<(), String> {
    let list = |d: &Path| -> Result<Vec<std::fs::DirEntry>, String> {
        std::fs::read_dir(d).and_then(|l| l.collect()).map_err(|e| format!("Reading {}: {e}", d.display()))
    };
    let mut files: Vec<(PathBuf, String, PathBuf)> = Vec::new();
    let to = volume.join("Bios");
    for d in list(from)? {
        let ini = d.path().join("config.ini");
        if ini.is_file() {
            files.push((to.join("Machines").join(d.file_name()), "config.ini".into(), ini));
        }
    }
    let db = from.with_file_name("Databases");
    if db.is_dir() {
        files.extend(list(&db)?.into_iter().filter(|f| ext(&f.path()) == "xml").map(|f| (to.join("Databases"), f.file_name().to_string_lossy().into_owned(), f.path())));
    }
    for (dir, name, file) in files {
        if dir.join(&name).exists() {
            continue;
        }
        std::fs::create_dir_all(&dir).map_err(|e| format!("Making {} on the card: {e}", dir.display()))?;
        put(&dir, &name, &file)?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_wrong_size_bios_is_replaced() {
        let b = ALL.iter().find(|b| !b.sizes.is_empty()).unwrap();
        let (name, good) = (b.names[0], b.sizes[0]);
        let p = std::env::temp_dir().join(format!("zyperos-biosrep-{}", std::process::id()));
        std::fs::write(&p, b"x").unwrap();
        let to = format!("Bios/{name}");
        assert!(replaces(&to, &p, good) && !replaces(&to, &p, 1) && !replaces("Bios/nothing known.xyz", &p, good));
        std::fs::File::create(&p).unwrap().set_len(good).unwrap();
        assert!(!replaces(&to, &p, good));
        std::fs::remove_file(&p).unwrap();
    }

    /// The BIOS a game needs is config/systems.cfg's: every disc bios, every
    /// bios line, with its sizes; and nothing more
    #[test]
    fn the_needed_bios_is_config_systems_cfgs() {
        let cfg = include_str!("../../../config/systems.cfg");
        let mut want: Vec<(String, Vec<String>)> = Vec::new();
        let mut sizes: std::collections::HashMap<String, Vec<u64>> = Default::default();
        for line in cfg.lines() {
            let f: Vec<&str> = line.split('|').collect();
            match f.as_slice() {
                ["sys", _, _, _, tag, _, _, _, disc] if !disc.is_empty() => {
                    want.push((format!("{tag}-disc"), disc.split(',').map(str::to_string).collect()))
                }
                ["bios", tag, names] => want.push((format!("{tag}-all"), names.split(',').map(str::to_string).collect())),
                ["bios", tag, names, exts] => {
                    want.push((format!("{tag}-{exts}"), names.split(',').map(str::to_string).collect()))
                }
                ["firmware", name, bytes] => {
                    sizes.insert(name.to_string(), bytes.split(',').map(|b| b.parse().unwrap()).collect());
                }
                _ => {}
            }
        }
        let have: Vec<(String, Vec<String>)> = ALL
            .iter()
            .filter(|b| !b.optional)
            .map(|b| (b.key.to_string(), b.names.iter().map(|n| n.to_string()).collect()))
            .collect();
        assert_eq!(have, want);
        for b in ALL.iter().filter(|b| !b.optional) {
            assert_eq!(b.sizes.to_vec(), sizes[b.names[0]], "{}", b.key);
        }
        for b in ALL {
            assert!(crate::games::SHELVES.iter().any(|s| s.tag == b.tag), "{} is no shelf's", b.tag);
        }
    }

    /// An MSX BIOS from a Machines folder brings the machines it is for
    #[test]
    fn an_msx_bios_brings_its_machines() {
        let d = std::env::temp_dir().join(format!("zyperos-msx-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        for (f, n) in [("b/Machines/Shared Roms/MSX2P.rom", 32768), ("b/Machines/MSX2+/config.ini", 3), ("b/Databases/msxromdb.xml", 2),
                       ("card/Bios/Databases/msxromdb.xml", 9)] {
            std::fs::create_dir_all(d.join(f).parent().unwrap()).unwrap();
            std::fs::write(d.join(f), vec![1; n]).unwrap();
        }
        let rom = d.join("b/Machines/Shared Roms/MSX2P.rom");
        assert_eq!(look(&d.join("b"), 4, &|| false), [rom.clone()]);
        let put = |dir: &Path, name: &str, from: &Path| std::fs::copy(from, dir.join(name)).map(|_| ()).map_err(|e| e.to_string());
        let (done, failed) = copy(&d.join("card"), &[Pick { key: "MSX2-msx2p".into(), path: rom.display().to_string() }], &put);
        assert_eq!((done, failed), (vec!["Machines/Shared Roms/MSX2P.rom".to_string()], vec![]));
        assert!(d.join("card/Bios/Machines/MSX2+/config.ini").is_file());
        assert_eq!(std::fs::metadata(d.join("card/Bios/Databases/msxromdb.xml")).unwrap().len(), 9, "the card's own stays");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn what_a_game_needs() {
        assert_eq!(needs("SFC", Path::new("roms/satellaview/Dragon.zip"), None), Some("SFC-bsx"));
        assert_eq!(needs("SFC", Path::new("roms/snes/Dragon.zip"), None), None);
        assert_eq!(needs("MSX2", Path::new("roms/msxturbor/Fray.rom"), None), Some("MSX2-turbor"));
        assert_eq!(needs("MSX2", Path::new("roms/msx2/Fray.m3u"), None), None);
        assert_eq!(needs("PCE", Path::new("Dracula X.cue"), None), Some("PCE-disc"));
        assert_eq!(needs("PCE", Path::new("Dracula X.hive"), None), Some("PCE-disc"));
        assert_eq!(needs("PCE", Path::new("Bonk.zip"), None), None, "a HuCard needs none");
        assert_eq!(needs("SATURN", Path::new("Nights.chd"), None), Some("SATURN-disc"));
        assert_eq!(needs("DC", Path::new("Crazy Taxi.gdi"), None), Some("DC-disc"));
        assert_eq!(needs("COLECO", Path::new("Zaxxon.col"), None), Some("COLECO-all"));
        assert_eq!(needs("NES", Path::new("Metroid.fds"), None), Some("NES-fds"));
        assert_eq!(needs("NES", Path::new("Metroid.nes"), None), None);
        assert_eq!(needs("SNES", Path::new("Zelda.sfc"), None), None);
        let optional = |tag: &str| ALL.iter().filter(|b| b.optional && b.tag == tag).count();
        assert_eq!((optional("GBA"), optional("NDS")), (1, 3));
        assert_eq!(by_name("SCPH5501.BIN").map(|(b, n)| (b.key, n)), Some(("PS1-disc", "scph5501.bin")));
        assert_eq!(by_name("dc_boot.bin").map(|(_, n)| n), Some("dc/dc_boot.bin"));
        assert_eq!(by_name("sega_101.bin").map(|(b, _)| b.key), Some("SATURN-disc"));
        assert_eq!(by_name("readme.txt"), None);
    }

    #[test]
    fn a_shelf_whose_bios_the_card_has_looks_at_no_file() {
        let have = |k: &[&'static str]| k.iter().copied().collect::<std::collections::BTreeSet<_>>();
        // a zip that isn't there: opening it would say "no .fds"; with the
        // card's disksys.rom it isn't opened, nor asked
        let gone = Path::new("/nowhere/Zelda no Densetsu (Japan).zip");
        assert_eq!(needs_unless("NES", gone, Some(true), &have(&[])), Some("NES-fds"));
        assert_eq!(needs_unless("NES", gone, Some(true), &have(&["NES-fds"])), None);
        // every system by its rows in ALL: a disc game, its BIOS on the card or not
        assert_eq!(needs_unless("PS1", Path::new("/x/Game.cue"), None, &have(&[])), Some("PS1-disc"));
        assert_eq!(needs_unless("PS1", Path::new("/x/Game.cue"), None, &have(&["PS1-disc"])), None);
        assert_eq!(needs_unless("COLECO", Path::new("/x/Game.zip"), None, &have(&["COLECO-all"])), None);
        // another system's BIOS doesn't count; a shelf with none needs none
        assert_eq!(needs_unless("PS1", Path::new("/x/Game.cue"), None, &have(&["SATURN-disc"])), Some("PS1-disc"));
        assert_eq!(needs_unless("SNES", Path::new("/x/Game.sfc"), None, &have(&[])), None);
    }

    #[test]
    fn a_zip_holding_an_fds_image_needs_disksys() {
        let dir = std::env::temp_dir().join(format!("zyperos-bios-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let zip = dir.join("Zelda no Densetsu (Japan).zip");
        let mut w = zip::ZipWriter::new(std::fs::File::create(&zip).unwrap());
        w.start_file("Zelda no Densetsu (Japan).fds", zip::write::SimpleFileOptions::default()).unwrap();
        std::io::Write::write_all(&mut w, b"FDS").unwrap();
        w.finish().unwrap();
        assert_eq!(needs("NES", &zip, None), Some("NES-fds"));
        // what the look read of the zip already is taken, not read again
        assert_eq!(needs("NES", &zip, Some(false)), None);
        assert_eq!(needs("NES", &dir.join("not there.zip"), Some(true)), Some("NES-fds"));
        let card = dir.join("card");
        std::fs::create_dir_all(card.join("Bios").join("dc")).unwrap();
        std::fs::write(card.join("Bios").join("disksys.rom"), vec![0u8; 8192]).unwrap();
        std::fs::write(card.join("Bios").join("dc").join("dc_boot.bin"), vec![0u8; 5]).unwrap();
        let on = on_card(&crate::cardindex::CardIndex::read(&card));
        assert!(on.contains(&("NES-fds", "disksys.rom", true, 8192)), "{on:?}");
        assert!(on.contains(&("DC-disc", "dc/dc_boot.bin", false, 5)), "{on:?}");
        let f = found(&card.join("Bios").join("disksys.rom")).unwrap();
        assert_eq!((f.key, f.name, f.good), ("NES-fds", "disksys.rom", true));
        // Deleted from the card: the one in a folder too; then not there
        delete_on_card(&card, "DC-disc").unwrap();
        assert!(!card.join("Bios").join("dc").join("dc_boot.bin").exists());
        assert!(delete_on_card(&card, "DC-disc").is_err());
        assert!(card.join("Bios").join("disksys.rom").exists());
        // Copied in, a folder made for one that has one; a bad size refused
        let mine = dir.join("mine");
        std::fs::create_dir_all(&mine).unwrap();
        std::fs::write(mine.join("DC_BOOT.BIN"), vec![1u8; 2097152]).unwrap();
        std::fs::write(mine.join("my ps1 bios.bin"), vec![1u8; 524288]).unwrap();
        std::fs::write(mine.join("scph5501.bin"), vec![1u8; 3]).unwrap();
        assert_eq!(chosen("DC-disc", &mine.join("DC_BOOT.BIN")).unwrap().name, "dc/dc_boot.bin");
        let picks = [
            Pick { key: "DC-disc".into(), path: mine.join("DC_BOOT.BIN").to_string_lossy().into() },
            Pick { key: "PS1-disc".into(), path: mine.join("my ps1 bios.bin").to_string_lossy().into() },
            Pick { key: "PS1-disc".into(), path: mine.join("scph5501.bin").to_string_lossy().into() },
        ];
        let put = |d: &Path, n: &str, from: &Path| std::fs::copy(from, d.join(n)).map(|_| ()).map_err(|e| e.to_string());
        let (done, failed) = copy(&card, &picks, &put);
        assert_eq!(done, ["dc/dc_boot.bin", "scph5501.bin"]);
        assert_eq!(failed.len(), 1, "{failed:?}");
        assert_eq!(std::fs::metadata(card.join("Bios/dc/dc_boot.bin")).unwrap().len(), 2097152);
        assert_eq!(std::fs::metadata(card.join("Bios/scph5501.bin")).unwrap().len(), 524288);
        // A folder looked through, its folders too, for the names known
        std::fs::create_dir_all(mine.join("Sony").join(".hidden")).unwrap();
        std::fs::write(mine.join("Sony").join("SCPH5501.BIN"), b"x").unwrap();
        std::fs::write(mine.join("Sony").join(".hidden").join("bios7.bin"), b"x").unwrap();
        std::fs::write(mine.join("readme.txt"), b"x").unwrap();
        let names: Vec<String> = look(&mine, 16, &|| false).iter()
            .map(|p| p.strip_prefix(&mine).unwrap().to_string_lossy().into_owned()).collect();
        assert_eq!(names, ["DC_BOOT.BIN", "Sony/SCPH5501.BIN", "scph5501.bin"]);
        let _ = std::fs::remove_dir_all(&dir);
    }
}
