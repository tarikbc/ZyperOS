//! A card's game's settings on the handheld, changed from the computer as
//! the handheld's own rows change them: Favorite (src/favorites.c), its own
//! core (src/main.c, core_game_set), Rumble (src/rumble.c, rumble_put), an
//! N64 game's Pak (src/main.c, pak_put), Reset Buttons for the game
//! (src/ctltab_screen.c, reset), and its play history cleared
//! (src/stats.c, stats_forget).
//!
//! Most live in the card's shared library. Its own core lives in each
//! handheld's own database, .userdata/<handheld>/zyperos.db (db_dev): it is
//! written to every one on the card, so the game runs on that core in any.

use std::path::{Path, PathBuf};

use rusqlite::{params, Connection, OpenFlags, OptionalExtension};
use serde::Serialize;

const SYSTEMS: &str = include_str!("../../../config/systems.cfg");
/// rumble.c's IDS
pub const RUMBLE: &[&str] = &["off", "low", "medium", "full"];

/// Each handheld's own database on the card
pub fn handheld_dbs(volume: &Path) -> Vec<PathBuf> {
    let Ok(rd) = std::fs::read_dir(volume.join(".userdata")) else { return vec![] };
    let mut out: Vec<PathBuf> = rd
        .flatten()
        .filter(|e| e.file_name() != "shared")
        .map(|e| e.path().join("zyperos.db"))
        .filter(|p| p.is_file())
        .collect();
    out.sort();
    out
}

fn get(c: &Connection, key: &str) -> Option<String> {
    c.query_row("SELECT value FROM settings WHERE key=?1", params![key], |r| r.get(0)).optional().ok().flatten()
}

fn put(c: &Connection, key: &str, value: Option<&str>) -> rusqlite::Result<()> {
    match value {
        Some(v) => c.execute("INSERT OR REPLACE INTO settings(key, value) VALUES(?1, ?2)", params![key, v]),
        None => c.execute("DELETE FROM settings WHERE key=?1", params![key]),
    }
    .map(|_| ())
}

/// The shelf's sys line's fields past "sys|"
fn sys_line(tag: &str) -> Option<Vec<&'static str>> {
    SYSTEMS.lines().filter_map(|l| l.strip_prefix("sys|")).map(|l| l.split('|').collect::<Vec<_>>()).find(|f| f.len() > 4 && f[3] == tag)
}

/// A config line `kind|tag|...`'s fields past the tag
fn line_of(kind: &str, tag: &str) -> Option<Vec<&'static str>> {
    SYSTEMS.lines().filter_map(|l| l.strip_prefix(kind)?.strip_prefix('|')).map(|l| l.split('|').collect::<Vec<_>>()).find(|f| f.first() == Some(&tag)).map(|f| f[1..].to_vec())
}

/// The shelf's cores, in its core field's order (cfg_core_at)
pub fn shelf_cores(tag: &str) -> Vec<String> {
    sys_line(tag).map(|f| f[2].split(',').map(str::trim).filter(|c| !c.is_empty()).map(String::from).collect()).unwrap_or_default()
}

/// A core on the card, with what the player brings for it (core_ready)
fn core_ready(volume: &Path, tag: &str, core: &str) -> bool {
    let present = if let Some(run) = core.strip_prefix("run:") {
        volume.join(run).is_file()
    } else {
        core == "port" || volume.join("ZyperOS/cores").join(format!("{core}_libretro.so")).is_file()
    };
    let brought = match line_of("brings", tag) {
        Some(f) if f.len() > 1 && f[0] == core => f[1].split(',').filter(|p| !p.is_empty()).all(|p| volume.join(p).is_file()),
        _ => true,
    };
    present && brought
}

/// The core opens that kind of file: a takes line for it lists the kind,
/// or it has none (cfg_core_takes)
fn core_takes(tag: &str, core: &str, kind: &str) -> bool {
    if kind.is_empty() {
        return true;
    }
    SYSTEMS
        .lines()
        .filter_map(|l| l.strip_prefix("takes|"))
        .map(|l| l.split('|').collect::<Vec<_>>())
        .find(|f| f.len() > 2 && f[0] == tag && f[1] == core)
        .is_none_or(|f| f[2].split(',').any(|e| e.trim().eq_ignore_ascii_case(kind)))
}

/// What kind of file a game is, for a shelf that has takes lines: its
/// extension, and a zip's largest entry's (core_game_kind)
fn game_kind(volume: &Path, folder: &str, tag: &str, file: &str) -> String {
    if !SYSTEMS.lines().any(|l| l.strip_prefix("takes|").is_some_and(|r| r.split('|').next() == Some(tag))) {
        return String::new();
    }
    let ext = |n: &str| {
        let b = n.rsplit('/').next().unwrap_or(n);
        b.rfind('.').filter(|&i| i + 1 < b.len()).map(|i| b[i + 1..].to_ascii_lowercase()).unwrap_or_default()
    };
    let e = ext(file);
    if e != "zip" {
        return e;
    }
    let Ok(f) = std::fs::File::open(volume.join("Roms").join(folder).join(file)) else { return String::new() };
    let Ok(mut z) = zip::ZipArchive::new(f) else { return String::new() };
    let mut best: Option<(u64, String)> = None;
    for i in 0..z.len() {
        if let Ok(en) = z.by_index_raw(i) {
            if en.is_file() && best.as_ref().is_none_or(|b| en.size() > b.0) {
                best = Some((en.size(), en.name().map(|n| n.into_owned()).unwrap_or_default()));
            }
        }
    }
    best.map(|b| ext(&b.1)).unwrap_or_default()
}

/// What the handheld runs a shelf on: the core chosen for it where that is
/// one of its cores, else the first on the card (main.c's scan)
fn shelf_choice(volume: &Path, dbs: &[Connection], tag: &str) -> String {
    let cores = shelf_cores(tag);
    if let Some(c) = dbs.iter().filter_map(|d| get(d, &format!("core.{tag}"))).find(|c| cores.contains(c)) {
        return c;
    }
    cores.iter().find(|c| core_ready(volume, tag, c)).cloned().unwrap_or_default()
}

/// What the sheet shows of a game's settings kept per handheld
#[derive(Serialize, Debug, Default, PartialEq)]
pub struct Hand {
    /// Its own core, where every handheld agrees; None for the shelf's
    pub core: Option<String>,
    /// The handhelds on the card have different cores for it
    pub core_differs: bool,
    /// The Core row's choices: "" (the shelf's) where its core opens the
    /// game, then each core of the shelf on the card that does
    /// (core_game_choices); none for a shelf of one core
    pub cores: Vec<String>,
    /// The core the shelf runs on
    pub shelf_core: String,
    /// No handheld has started from the card: nothing here can be saved
    pub no_handheld: bool,
}

fn open_ro(p: &Path) -> Option<Connection> {
    Connection::open_with_flags(p, OpenFlags::SQLITE_OPEN_READ_ONLY | OpenFlags::SQLITE_OPEN_NO_MUTEX).ok()
}

pub fn hand(volume: &Path, tag: &str, folder: &str, file: &str) -> Hand {
    let dbs: Vec<Connection> = handheld_dbs(volume).iter().filter_map(|p| open_ro(p)).collect();
    let own: Vec<String> = dbs.iter().map(|d| get(d, &format!("core.{tag}.{file}")).unwrap_or_default()).collect();
    let core_differs = own.windows(2).any(|w| w[0] != w[1]);
    let shelf_core = shelf_choice(volume, &dbs, tag);
    let all = shelf_cores(tag);
    let mut cores = Vec::new();
    if all.len() > 1 {
        let kind = game_kind(volume, folder, tag, file);
        if core_takes(tag, &shelf_core, &kind) {
            cores.push(String::new());
        }
        for c in all.iter().filter(|c| **c == shelf_core || core_ready(volume, tag, c)) {
            if core_takes(tag, c, &kind) {
                cores.push(c.clone());
            }
        }
    }
    Hand {
        core: if core_differs { None } else { own.first().filter(|c| !c.is_empty()).cloned() },
        core_differs,
        cores,
        shelf_core,
        no_handheld: dbs.is_empty(),
    }
}

/// A change to one of a game's settings
#[derive(serde::Deserialize, Debug)]
#[serde(tag = "what", content = "value", rename_all = "snake_case")]
pub enum Change {
    Favorite(bool),
    /// "" for the shelf's
    Core(String),
    /// "" for the shelf's, else one of RUMBLE
    Rumble(String),
    /// "" for the system's, else memory or rumble
    Pak(String),
    ResetButtons,
    ClearPlays,
}

/// The game's own Rumble level gone where it is what it would fall back
/// to: the shelf's, else the handheld's MENU level, else Full (rumble_put)
fn rumble_fallback(lib: &Connection, volume: &Path, tag: &str) -> Option<String> {
    if let Some(v) = get(lib, &format!("rumble.{tag}")).filter(|v| RUMBLE.contains(&v.as_str())) {
        return Some(v);
    }
    let menus: Vec<String> = handheld_dbs(volume)
        .iter()
        .filter_map(|p| open_ro(p))
        .map(|d| get(&d, "rumble").filter(|v| RUMBLE.contains(&v.as_str())).unwrap_or_else(|| "full".into()))
        .collect();
    // handhelds that differ have no one level to fall back to
    match menus.split_first() {
        None => Some("full".into()),
        Some((a, rest)) if rest.iter().all(|b| b == a) => Some(a.clone()),
        _ => None,
    }
}

/// The play sessions' keys of the game (stats.c, collect_gone)
fn sess_keys(lib: &Connection, tag: &str, file: &str) -> rusqlite::Result<Vec<String>> {
    let keys: Vec<String> = lib.prepare("SELECT key FROM settings WHERE key >= 'sess.' AND key < 'sess/'")?.query_map([], |r| r.get(0))?.collect::<Result<_, _>>()?;
    Ok(keys
        .into_iter()
        .filter(|k| {
            let mut p = k["sess.".len()..].splitn(3, '.');
            matches!((p.next(), p.next(), p.next()), (Some(_), Some(_), Some(rest)) if rest.split_once('\t') == Some((tag, file)))
        })
        .collect())
}

/// One change made, as the handheld's row makes it
pub fn change(volume: &Path, tag: &str, folder: &str, file: &str, c: Change) -> Result<(), String> {
    let locked = |e: rusqlite::Error| format!("The card could not be written: {e}");
    if let Change::Core(core) = &c {
        let h = hand(volume, tag, folder, file);
        if !h.cores.contains(core) {
            return Err("That core cannot run this game.".into());
        }
        let dbs = handheld_dbs(volume);
        if dbs.is_empty() {
            return Err("No handheld has started from this card yet.".into());
        }
        for p in dbs {
            let d = Connection::open_with_flags(&p, OpenFlags::SQLITE_OPEN_READ_WRITE).map_err(locked)?;
            put(&d, &format!("core.{tag}.{file}"), (!core.is_empty()).then_some(core.as_str())).map_err(locked)?;
        }
        return Ok(());
    }
    let lib = crate::carddel::open_library(volume).map_err(|_| "The card has no library yet. Start the handheld from it once.".to_string())?;
    match c {
        Change::Favorite(on) => put(&lib, &format!("fav.{tag}\t{file}"), on.then_some("1")),
        Change::Rumble(l) => {
            let key = format!("rumble.{tag}.{file}");
            if l.is_empty() || rumble_fallback(&lib, volume, tag).as_deref() == Some(l.as_str()) {
                put(&lib, &key, None)
            } else if RUMBLE.contains(&l.as_str()) {
                put(&lib, &key, Some(&l))
            } else {
                return Err("That is not a Rumble level.".into());
            }
        }
        Change::Pak(v) => {
            if tag != "N64" {
                return Err("Only an N64 game has a Pak.".into());
            }
            let key = format!("pak.{tag}.{file}");
            match v.as_str() {
                "" => put(&lib, &key, None),
                "memory" | "rumble" => put(&lib, &key, Some(&v)),
                _ => return Err("That is not a Pak.".into()),
            }
        }
        // This Game's Reset Buttons: its buttons the system's, and its
        // stick the system's default where the system has one (rms_reset,
        // rms_stick_put)
        Change::ResetButtons => put(&lib, &format!("map.{tag}.{file}"), None).and_then(|_| {
            if line_of("stick", tag).is_some() {
                put(&lib, &format!("stick.{tag}.{file}"), None)
            } else {
                Ok(())
            }
        }),
        Change::ClearPlays => sess_keys(&lib, tag, file).and_then(|keys| keys.iter().try_for_each(|k| put(&lib, k, None))),
        Change::Core(_) => unreachable!(),
    }
    .map_err(locked)
}

/// A game's details as the player writes them, and gamelist.xml's mark:
/// None for the player's own (an edit), the mark it had for an undo
#[derive(serde::Deserialize, Debug)]
pub struct Edit {
    pub year: String,
    pub publisher: String,
    pub developer: String,
    pub players: String,
    pub genres: String,
    pub synopsis: String,
    pub es: Option<String>,
}

/// The details' fields and their room in game_meta (src/db.h)
const ROOM: &[(&str, usize)] = &[("Year", 8), ("Publisher", 96), ("Developer", 96), ("Players", 8), ("Genre", 128), ("Description", 4096)];

/// The game's row given the player's details. Its gamelist.xml mark goes
/// with an edit: the handheld's import writes the list's details again
/// over a row it marked whose details differ (esmedia.c, es_import), and
/// leaves a titled row without the mark alone, as another writer's
pub fn details_set(volume: &Path, folder: &str, file: &str, e: Edit) -> Result<(), String> {
    let vals = [&e.year, &e.publisher, &e.developer, &e.players, &e.genres, &e.synopsis];
    for (v, (name, room)) in vals.iter().zip(ROOM) {
        if v.len() >= *room {
            return Err(format!("{name} is too long: {} characters at most.", room - 1));
        }
        if v.chars().any(|c| (c as u32) < 0x20 && c != '\n') {
            return Err(format!("{name} has a character the handheld cannot show."));
        }
    }
    let lib = crate::carddel::open_library(volume).map_err(|_| "The card has no library yet. Start the handheld from it once.".to_string())?;
    let has_es = lib.prepare("SELECT es FROM games LIMIT 0").is_ok();
    let es = e.es.filter(|v| !v.is_empty());
    let sql = if has_es {
        "UPDATE games SET year=?1, publisher=?2, developer=?3, players=?4, genres=?5, synopsis=?6, es=?9 WHERE folder=?7 AND file=?8"
    } else {
        "UPDATE games SET year=?1, publisher=?2, developer=?3, players=?4, genres=?5, synopsis=?6 WHERE folder=?7 AND file=?8"
    };
    let mut st = lib.prepare(sql).map_err(|e| format!("The card could not be written: {e}"))?;
    let n = if has_es {
        st.execute(params![e.year, e.publisher, e.developer, e.players, e.genres, e.synopsis, folder, file, es])
    } else {
        st.execute(params![e.year, e.publisher, e.developer, e.players, e.genres, e.synopsis, folder, file])
    }
    .map_err(|e| format!("The card could not be written: {e}"))?;
    if n == 0 {
        return Err("The game has no details on the card anymore.".into());
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn db(p: &Path) -> Connection {
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        let c = Connection::open(p).unwrap();
        c.execute_batch("CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY, value TEXT);").unwrap();
        c
    }

    #[test]
    fn a_games_settings_as_the_handheld_sets_them() {
        let v = std::env::temp_dir().join(format!("zyperos-cardset-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        let lib = db(&v.join(".userdata/shared/.zyperos/library.db"));
        let a = db(&v.join(".userdata/tg5040/zyperos.db"));
        let b = db(&v.join(".userdata/my355/zyperos.db"));
        for k in ["map.N64.m.z64", "stick.N64.m.z64", "sess.1.2.N64\tm.z64", "sess.3.4.N64\tm.z64", "sess.5.6.N64\tother.z64"] {
            put(&lib, k, Some("1")).unwrap();
        }
        let g = |c: &Connection, k: &str| get(c, k);
        change(&v, "N64", "N64", "m.z64", Change::Favorite(true)).unwrap();
        assert_eq!(g(&lib, "fav.N64\tm.z64").as_deref(), Some("1"));
        change(&v, "N64", "N64", "m.z64", Change::Favorite(false)).unwrap();
        assert_eq!(g(&lib, "fav.N64\tm.z64"), None);
        change(&v, "N64", "N64", "m.z64", Change::Rumble("low".into())).unwrap();
        assert_eq!(g(&lib, "rumble.N64.m.z64").as_deref(), Some("low"));
        // Full is what it falls back to: no key, as rumble_put
        change(&v, "N64", "N64", "m.z64", Change::Rumble("full".into())).unwrap();
        assert_eq!(g(&lib, "rumble.N64.m.z64"), None);
        put(&b, "rumble", Some("off")).unwrap();
        change(&v, "N64", "N64", "m.z64", Change::Rumble("full".into())).unwrap();
        assert_eq!(g(&lib, "rumble.N64.m.z64").as_deref(), Some("full"));
        change(&v, "N64", "N64", "m.z64", Change::Pak("memory".into())).unwrap();
        assert_eq!(g(&lib, "pak.N64.m.z64").as_deref(), Some("memory"));
        assert!(change(&v, "SFC", "SNES", "m.sfc", Change::Pak("memory".into())).is_err());
        change(&v, "N64", "N64", "m.z64", Change::ResetButtons).unwrap();
        assert_eq!((g(&lib, "map.N64.m.z64"), g(&lib, "stick.N64.m.z64")), (None, None));
        change(&v, "N64", "N64", "m.z64", Change::ClearPlays).unwrap();
        assert_eq!(sess_keys(&lib, "N64", "m.z64").unwrap().len(), 0);
        assert_eq!(sess_keys(&lib, "N64", "other.z64").unwrap().len(), 1);

        // Its own core, on every handheld's; only a core that's on the card
        std::fs::create_dir_all(v.join("ZyperOS/cores")).unwrap();
        for c in ["mgba", "gambatte"] {
            std::fs::write(v.join(format!("ZyperOS/cores/{c}_libretro.so")), b"x").unwrap();
        }
        let tag = "GB";
        let cores = shelf_cores(tag);
        assert!(cores.len() > 1, "{cores:?}");
        let h = hand(&v, tag, "Game Boy", "t.gb");
        assert_eq!(h.cores.first().map(String::as_str), Some(""));
        let other = h.cores.iter().find(|c| !c.is_empty() && **c != h.shelf_core).cloned().unwrap();
        change(&v, tag, "Game Boy", "t.gb", Change::Core(other.clone())).unwrap();
        assert_eq!((g(&a, "core.GB.t.gb"), g(&b, "core.GB.t.gb")), (Some(other.clone()), Some(other.clone())));
        assert_eq!(hand(&v, tag, "Game Boy", "t.gb").core, Some(other));
        put(&a, "core.GB.t.gb", None).unwrap();
        assert!(hand(&v, tag, "Game Boy", "t.gb").core_differs);
        assert!(change(&v, tag, "Game Boy", "t.gb", Change::Core("nope".into())).is_err());
        change(&v, tag, "Game Boy", "t.gb", Change::Core(String::new())).unwrap();
        assert_eq!(hand(&v, tag, "Game Boy", "t.gb"), Hand { cores: h.cores.clone(), shelf_core: h.shelf_core.clone(), ..Hand::default() });
        let _ = std::fs::remove_dir_all(&v);
    }

    #[test]
    fn details_edited_and_undone() {
        let v = std::env::temp_dir().join(format!("zyperos-cardset-d-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        let lib = db(&v.join(".userdata/shared/.zyperos/library.db"));
        lib.execute_batch("CREATE TABLE games(folder TEXT, file TEXT, year TEXT, publisher TEXT, developer TEXT, players TEXT, genres TEXT, esrb TEXT, note TEXT, synopsis TEXT, scraped INTEGER, title TEXT, renamed INTEGER, es TEXT, PRIMARY KEY(folder,file)); INSERT INTO games VALUES('SNES','a.sfc','1995','Square','Square','1','RPG','E','19','Old.',1,'A',0,'A');").unwrap();
        let ed = |y: &str, es: Option<&str>| Edit { year: y.into(), publisher: "Square".into(), developer: "Square".into(), players: "1".into(), genres: "RPG".into(), synopsis: "New.\nTwo lines.".into(), es: es.map(String::from) };
        details_set(&v, "SNES", "a.sfc", ed("1994", None)).unwrap();
        let row = |c: &Connection| c.query_row("SELECT year, synopsis, es, title, note FROM games", [], |r| Ok((r.get::<_, String>(0)?, r.get::<_, String>(1)?, r.get::<_, Option<String>>(2)?, r.get::<_, String>(3)?, r.get::<_, String>(4)?))).unwrap();
        assert_eq!(row(&lib), ("1994".into(), "New.\nTwo lines.".into(), None, "A".into(), "19".into()));
        details_set(&v, "SNES", "a.sfc", ed("1995", Some("A"))).unwrap();
        assert_eq!(row(&lib).2.as_deref(), Some("A"));
        assert!(details_set(&v, "SNES", "a.sfc", ed("19950101", None)).unwrap_err().contains("Year"));
        assert!(details_set(&v, "SNES", "b.sfc", ed("1995", None)).is_err());
        let _ = std::fs::remove_dir_all(&v);
    }

    #[test]
    fn a_core_that_cant_open_the_kind_isnt_offered() {
        assert!(!core_takes("PCE", "mednafen_pce_fast", "sgx") && core_takes("PCE", "mednafen_pce_fast", "pce"));
        assert!(core_takes("PCE", "anything_else", "sgx") && core_takes("PCE", "mednafen_pce_fast", ""));
    }
}
