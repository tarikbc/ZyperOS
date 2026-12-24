//! What the handheld keeps about the card's games, read for Add Files' info
//! sheet: its library database (<card>/.userdata/shared/.zyperos/library.db,
//! P_SHARED's, src/db.c), a
//! game's achievement list (Roms/<folder>/.cheevos/<name>.set,
//! src/cheevos.c) and the list's badges (.cheevos/badges/<name>.pack,
//! src/rapack.h). Read only, as the handheld wrote them; nothing here writes
//! the card.
//!
//! The database is SQLite in WAL mode. It is opened read-only: a card taken
//! out of the handheld after a power cut can still hold rows in its -wal,
//! which SQLite reads as the handheld would. Rows are keyed as the handheld
//! keys them, a game by its shelf's tag and its file as the shelf names it
//! (the launch path under Roms/<folder>):
//!
//!   fav.<tag>\t<file>                        a favorite (src/favorites.c)
//!   sess.<start>[.<clock>].<tag>\t<file>     a play session, "<seconds>\t<state>" (src/stats.c)
//!   chv.<game>.<id>                          an earned achievement, <game> the
//!                                            set's RetroAchievements number (src/cheevos.c)
//!   rumble.<tag>.<file>                      its own Rumble level (src/rumble.c)
//!   pak.<tag>.<file>                         an N64 game's Pak (src/game_menu.c)
//!   map.<tag>.<file>                         its own buttons (src/gamedel.c)
//!
//! and the games, user_titles and ss_miss tables by the Roms folder and file.

use std::collections::HashSet;
use std::path::{Path, PathBuf};

use rusqlite::{Connection, OpenFlags, OptionalExtension};

/// The library database of the card at `volume`
pub fn db_path(volume: &Path) -> PathBuf {
    volume.join(".userdata/shared/.zyperos/library.db")
}

pub struct Library {
    conn: Connection,
    /// The games table's columns: a card from before title, renamed and es
    /// has fewer (src/db.c, games_schema)
    columns: HashSet<String>,
}

/// A game's details as the handheld keeps them (src/db.h, game_meta)
#[derive(serde::Serialize, Default, Debug, PartialEq)]
pub struct Details {
    pub title: String,
    pub year: String,
    pub publisher: String,
    pub developer: String,
    pub players: String,
    pub genres: String,
    pub esrb: String,
    /// ScreenScraper's score, out of 20 (the games table's note)
    pub score: Option<u32>,
    pub synopsis: String,
    /// When they were downloaded, seconds since 1970
    pub scraped: Option<i64>,
    /// The name gamelist.xml gave the game, when the handheld imported it
    pub es: String,
}

#[derive(serde::Serialize, Debug, PartialEq)]
pub struct Session {
    /// When it began, seconds since 1970
    pub start: i64,
    pub seconds: i64,
}

/// What the handheld keeps about one game
#[derive(serde::Serialize, Default, Debug, PartialEq)]
pub struct Record {
    pub details: Option<Details>,
    /// The name the player gave it on the handheld, its file keeping its own
    pub user_title: Option<String>,
    pub favorite: bool,
    pub sessions: Vec<Session>,
    /// When ScreenScraper last said it doesn't know the game
    pub ss_miss: Option<i64>,
    /// Its own Rumble level: off, low, medium or full
    pub rumble: Option<String>,
    /// An N64 game's Pak: rumble or memory
    pub pak: Option<String>,
    /// It has buttons of its own
    pub own_buttons: bool,
}

impl Library {
    /// The card's library, or None when the card has none yet (a card the
    /// handheld hasn't started from)
    pub fn open(volume: &Path) -> Result<Option<Library>, String> {
        let path = db_path(volume);
        if !path.is_file() {
            return Ok(None);
        }
        let conn = Connection::open_with_flags(&path, OpenFlags::SQLITE_OPEN_READ_ONLY | OpenFlags::SQLITE_OPEN_NO_MUTEX)
            .map_err(|e| format!("The card's library cannot be read: {e}"))?;
        let mut columns = HashSet::new();
        {
            let mut st = conn.prepare("PRAGMA table_info(games)").map_err(|e| e.to_string())?;
            let names = st.query_map([], |r| r.get::<_, String>(1)).map_err(|e| e.to_string())?;
            for n in names.flatten() {
                columns.insert(n);
            }
        }
        Ok(Some(Library { conn, columns }))
    }

    /// The games marked favorite, each as "<tag>\t<file>" (fav.<tag>\t<file>)
    pub fn favorites(&self) -> std::collections::HashSet<String> {
        let mut out = std::collections::HashSet::new();
        if let Ok(mut st) = self.conn.prepare("SELECT key FROM settings WHERE key >= 'fav.' AND key < 'fav/'") {
            if let Ok(rows) = st.query_map([], |r| r.get::<_, String>(0)) {
                out.extend(rows.flatten().filter_map(|k| k.strip_prefix("fav.").map(str::to_string)));
            }
        }
        out
    }

    fn get(&self, key: &str) -> Option<String> {
        self.conn
            .query_row("SELECT value FROM settings WHERE key = ?1", [key], |r| r.get(0))
            .optional()
            .ok()
            .flatten()
    }

    /// Every row whose key starts with `prefix`, as (key, value)
    fn with_prefix(&self, prefix: &str) -> Vec<(String, String)> {
        // A range, not LIKE: a file name may hold % and _
        let mut end = prefix.to_string();
        end.push('\u{10FFFF}');
        let Ok(mut st) = self.conn.prepare("SELECT key, value FROM settings WHERE key >= ?1 AND key < ?2") else { return vec![] };
        let Ok(rows) = st.query_map([prefix, end.as_str()], |r| Ok((r.get::<_, String>(0)?, r.get::<_, String>(1)?))) else { return vec![] };
        rows.flatten().collect()
    }

    fn table_has(&self, table: &str) -> bool {
        self.conn
            .query_row("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?1", [table], |_| Ok(()))
            .optional()
            .ok()
            .flatten()
            .is_some()
    }

    fn details(&self, folder: &str, file: &str) -> Option<Details> {
        let col = |c: &str| if self.columns.contains(c) { c.to_string() } else { format!("NULL AS {c}") };
        let sql = format!(
            "SELECT {}, year, publisher, developer, players, genres, esrb, note, synopsis, scraped, {} FROM games WHERE folder = ?1 AND file = ?2",
            col("title"),
            col("es")
        );
        let text = |r: &rusqlite::Row, i: usize| r.get::<_, Option<String>>(i).ok().flatten().unwrap_or_default();
        self.conn
            .query_row(&sql, [folder, file], |r| {
                Ok(Details {
                    title: text(r, 0),
                    year: text(r, 1),
                    publisher: text(r, 2),
                    developer: text(r, 3),
                    players: text(r, 4),
                    genres: text(r, 5),
                    esrb: text(r, 6),
                    score: text(r, 7).trim().parse().ok(),
                    synopsis: text(r, 8),
                    scraped: r.get::<_, Option<i64>>(9).ok().flatten(),
                    es: text(r, 10),
                })
            })
            .optional()
            .ok()
            .flatten()
    }

    /// What the handheld keeps about the game `file` (its launch path under
    /// Roms/<folder>) on the shelf tagged `tag`
    pub fn record(&self, folder: &str, tag: &str, file: &str) -> Record {
        let mut sessions: Vec<Session> = self
            .with_prefix("sess.")
            .into_iter()
            .filter_map(|(k, v)| session(&k, &v, tag, file))
            .collect();
        sessions.sort_by_key(|s| s.start);
        let user_title = if self.table_has("user_titles") {
            self.conn
                .query_row("SELECT title FROM user_titles WHERE folder = ?1 AND file = ?2", [folder, file], |r| r.get::<_, String>(0))
                .optional()
                .ok()
                .flatten()
                .filter(|t| !t.is_empty())
        } else {
            None
        };
        let ss_miss = if self.table_has("ss_miss") {
            self.conn
                .query_row("SELECT at FROM ss_miss WHERE folder = ?1 AND file = ?2", [folder, file], |r| r.get::<_, i64>(0))
                .optional()
                .ok()
                .flatten()
        } else {
            None
        };
        Record {
            details: if self.table_has("games") { self.details(folder, file) } else { None },
            user_title,
            favorite: self.get(&format!("fav.{tag}\t{file}")).is_some(),
            sessions,
            ss_miss,
            rumble: self.get(&format!("rumble.{tag}.{file}")).filter(|v| ["off", "low", "medium", "full"].contains(&v.as_str())),
            // As the handheld reads it (gm_pak_value): memory, or else rumble
            pak: self.get(&format!("pak.{tag}.{file}")).map(|v| if v == "memory" { "memory".into() } else { "rumble".into() }),
            own_buttons: self.get(&format!("map.{tag}.{file}")).is_some(),
        }
    }

    /// The ids earned of the set numbered `game` (its header's game=)
    pub fn earned(&self, game: u32) -> HashSet<u32> {
        let prefix = format!("chv.{game}.");
        self.with_prefix(&prefix)
            .into_iter()
            .filter_map(|(k, _)| k[prefix.len()..].parse().ok())
            .filter(|&id: &u32| id > 0)
            .collect()
    }
}

/// A play session of the game, from its row: the key is
/// "sess.<start>.<clock>.<tag>\t<file>" (or, before the clock,
/// "sess.<start>.<tag>\t<file>"), the value "<seconds>\t<state>"
fn session(key: &str, value: &str, tag: &str, file: &str) -> Option<Session> {
    let (left, f) = key.strip_prefix("sess.")?.split_once('\t')?;
    if f != file {
        return None;
    }
    let (start, rest) = left.split_once('.')?;
    let row_tag = match rest.split_once('.') {
        Some((clock, t)) if clock.bytes().all(|b| b.is_ascii_digit()) && !clock.is_empty() => t,
        _ => rest,
    };
    if row_tag != tag {
        return None;
    }
    let seconds = value.split('\t').next()?.trim().parse().ok()?;
    Some(Session { start: start.parse().ok()?, seconds })
}

/// One achievement of a set, as its "#:" line has it
#[derive(serde::Serialize, Debug, PartialEq)]
pub struct Achievement {
    pub id: u32,
    pub points: u32,
    pub title: String,
    pub description: String,
    /// The badge's name in the set's pack, "" in a set from before badges
    pub badge: String,
    pub earned: bool,
}

#[derive(serde::Serialize, Debug, PartialEq)]
pub struct Set {
    /// The set's RetroAchievements number, the header's game=
    pub game: u32,
    pub achievements: Vec<Achievement>,
}

/// The set file of the game named `name` (its file name less its
/// extension) in Roms/<folder>
pub fn set_path(volume: &Path, folder: &str, name: &str) -> PathBuf {
    volume.join("Roms").join(folder).join(".cheevos").join(format!("{name}.set"))
}

/// A set file's achievements, as src/cheevos.c parses it: a header
/// "#! ...\tgame=1459\t..." (fields by name) and a "#:" line each, by
/// position, an empty field a field: "#:\t<id>\t<points>\t<title>\t<desc>\t<badge>"
pub fn parse_set(text: &str) -> Set {
    let mut game = 0;
    let mut achievements = vec![];
    for line in text.lines() {
        if let Some(h) = line.strip_prefix("#!") {
            for f in h.split('\t') {
                if let Some(v) = f.strip_prefix("game=") {
                    game = v.trim().parse().unwrap_or(0);
                }
            }
        } else if line.starts_with("#:") {
            let mut f = line.split('\t').skip(1);
            let Some(id) = f.next().and_then(|v| v.trim().parse::<u32>().ok()).filter(|&i| i > 0) else { continue };
            achievements.push(Achievement {
                id,
                points: f.next().and_then(|v| v.trim().parse().ok()).unwrap_or(0),
                title: f.next().unwrap_or("").to_string(),
                description: f.next().unwrap_or("").to_string(),
                badge: f.next().unwrap_or("").to_string(),
                earned: false,
            });
        }
    }
    Set { game, achievements }
}

/// The set of a game with which of it the card's library says is earned
pub fn read_set(volume: &Path, folder: &str, name: &str, lib: Option<&Library>) -> Option<Set> {
    let text = std::fs::read_to_string(set_path(volume, folder, name)).ok()?;
    let mut set = parse_set(&text);
    if let Some(lib) = lib {
        let earned = lib.earned(set.game);
        for a in &mut set.achievements {
            a.earned = earned.contains(&a.id);
        }
    }
    Some(set)
}

const RP_MAGIC: &[u8; 4] = b"ZYBP";
const RP_NAME: usize = 24;
const RP_MAX: u32 = 1024;

/// Badge `name` from a pack's bytes: "ZYBP", u32 version, u32 count, then
/// count x { name[24] NUL-padded, u32 offset, u32 size }, little-endian,
/// offsets from the file's start (src/rapack.h)
pub fn pack_badge(pack: &[u8], name: &str) -> Option<Vec<u8>> {
    if pack.len() < 12 || &pack[..4] != RP_MAGIC {
        return None;
    }
    let u32_at = |o: usize| pack.get(o..o + 4).map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
    let count = u32_at(8)?;
    if count > RP_MAX {
        return None;
    }
    for i in 0..count as usize {
        let at = 12 + i * (RP_NAME + 8);
        let raw = pack.get(at..at + RP_NAME)?;
        let n = &raw[..raw.iter().position(|&b| b == 0).unwrap_or(RP_NAME)];
        if n == name.as_bytes() {
            let (off, size) = (u32_at(at + RP_NAME)? as usize, u32_at(at + RP_NAME + 4)? as usize);
            return pack.get(off..off.checked_add(size)?).map(|b| b.to_vec());
        }
    }
    None
}

/// A badge picture of the set of the game named `name`: from its pack, or
/// an older card's loose badges/<badge>.png. None when the card has neither.
pub fn badge(volume: &Path, folder: &str, name: &str, badge: &str) -> Option<Vec<u8>> {
    if badge.is_empty() || badge.contains(['/', '\\']) || badge.contains("..") {
        return None;
    }
    let dir = volume.join("Roms").join(folder).join(".cheevos").join("badges");
    if let Ok(pack) = std::fs::read(dir.join(format!("{name}.pack"))) {
        if let Some(b) = pack_badge(&pack, badge) {
            return Some(b);
        }
    }
    std::fs::read(dir.join(format!("{badge}.png"))).ok()
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A library as src/db.c makes one, with an older card's games table
    /// (no title, renamed or es) when `old`
    fn library(dir: &Path, old: bool) -> Connection {
        std::fs::create_dir_all(db_path(dir).parent().unwrap()).unwrap();
        let c = Connection::open(db_path(dir)).unwrap();
        c.execute_batch("PRAGMA journal_mode=WAL; CREATE TABLE settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL);").unwrap();
        if old {
            c.execute_batch("CREATE TABLE games(folder TEXT NOT NULL, file TEXT NOT NULL, year TEXT, publisher TEXT, developer TEXT, players TEXT, genres TEXT, esrb TEXT, note TEXT, synopsis TEXT, scraped INTEGER, PRIMARY KEY(folder, file));").unwrap();
        } else {
            c.execute_batch("CREATE TABLE games(folder TEXT NOT NULL, file TEXT NOT NULL, year TEXT, publisher TEXT, developer TEXT, players TEXT, genres TEXT, esrb TEXT, note TEXT, synopsis TEXT, scraped INTEGER, title TEXT NOT NULL DEFAULT '', renamed INTEGER, es TEXT, PRIMARY KEY(folder, file));
                CREATE TABLE user_titles(folder TEXT NOT NULL, file TEXT NOT NULL, title TEXT NOT NULL, PRIMARY KEY(folder, file));
                CREATE TABLE ss_miss(folder TEXT NOT NULL, file TEXT NOT NULL, at INTEGER NOT NULL, PRIMARY KEY(folder, file));").unwrap();
        }
        c
    }

    fn kv(c: &Connection, k: &str, v: &str) {
        c.execute("INSERT INTO settings(key, value) VALUES(?1, ?2)", [k, v]).unwrap();
    }

    fn tmp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-cardlib-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        d
    }

    #[test]
    fn a_card_with_no_library_has_none() {
        let d = tmp("none");
        std::fs::create_dir_all(&d).unwrap();
        assert!(Library::open(&d).unwrap().is_none());
    }

    #[test]
    fn a_games_rows_come_back_as_the_handheld_keys_them() {
        let d = tmp("rows");
        let c = library(&d, false);
        c.execute("INSERT INTO games(folder, file, year, publisher, developer, players, genres, esrb, note, synopsis, scraped, title, es) VALUES('SNES', 'EarthBound (USA).sfc', '1994', 'Nintendo', 'Ape', '1', 'RPG', 'T', '18', 'A boy.', 1700000000, 'EarthBound', 'Earthbound')", []).unwrap();
        c.execute("INSERT INTO user_titles VALUES('SNES', 'EarthBound (USA).sfc', 'Mother 2')", []).unwrap();
        kv(&c, "fav.SFC\tEarthBound (USA).sfc", "1");
        kv(&c, "sess.1700000100.5000.SFC\tEarthBound (USA).sfc", "600\texit");
        kv(&c, "sess.1700000000.SFC\tEarthBound (USA).sfc", "60\topen");
        // Another game, and the same file on another shelf: not this one's
        kv(&c, "sess.1700000200.1.SFC\tSuper Metroid.sfc", "99\texit");
        kv(&c, "sess.1700000300.1.MD\tEarthBound (USA).sfc", "99\texit");
        kv(&c, "rumble.SFC.EarthBound (USA).sfc", "low");
        kv(&c, "map.SFC.EarthBound (USA).sfc", "x");
        drop(c);
        let lib = Library::open(&d).unwrap().unwrap();
        let r = lib.record("SNES", "SFC", "EarthBound (USA).sfc");
        let det = r.details.as_ref().unwrap();
        assert_eq!((det.title.as_str(), det.score, det.es.as_str(), det.scraped), ("EarthBound", Some(18), "Earthbound", Some(1700000000)));
        assert_eq!(r.user_title.as_deref(), Some("Mother 2"));
        assert!(r.favorite && r.own_buttons);
        assert_eq!(lib.favorites().into_iter().collect::<Vec<_>>(), vec!["SFC\tEarthBound (USA).sfc".to_string()]);
        assert_eq!(r.sessions, vec![Session { start: 1700000000, seconds: 60 }, Session { start: 1700000100, seconds: 600 }]);
        assert_eq!((r.rumble.as_deref(), r.pak.as_deref()), (Some("low"), None));
        let none = lib.record("SNES", "SFC", "Nothing.sfc");
        assert_eq!(none, Record::default());
    }

    #[test]
    fn an_older_cards_games_table_is_read_too() {
        let d = tmp("old");
        let c = library(&d, true);
        c.execute("INSERT INTO games(folder, file, year) VALUES('MD', 'Sonic.md', '1991')", []).unwrap();
        drop(c);
        let lib = Library::open(&d).unwrap().unwrap();
        let r = lib.record("MD", "MD", "Sonic.md");
        assert_eq!(r.details.unwrap().year, "1991");
        assert_eq!((r.user_title, r.ss_miss), (None, None));
    }

    #[test]
    fn a_set_and_what_of_it_is_earned() {
        let d = tmp("set");
        let c = library(&d, false);
        kv(&c, "chv.1459.24698", "s");
        kv(&c, "chv.1459.24700", "p\t1700000000\t0\tabc");
        kv(&c, "chv.14590.24699", "s");
        drop(c);
        let dir = d.join("Roms/NES/.cheevos");
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("Blaster Master.set"),
            "#! zyperos-cheevos 2\tgame=1459\tconsole=7\ttitle=Blaster Master\n#:\t24698\t0\tBringing the Heat-Seeker\tUse a homing missile.\t85741\n24698\tcond\n#:\t24699\t10\tNo Description\t\t85742\n#:\t24700\t5\tOld\tA set from before badges\n#:\t0\t5\tBad\tnot one\t1\n",
        )
        .unwrap();
        let lib = Library::open(&d).unwrap();
        let s = read_set(&d, "NES", "Blaster Master", lib.as_ref()).unwrap();
        assert_eq!(s.game, 1459);
        let got: Vec<_> = s.achievements.iter().map(|a| (a.id, a.points, a.description.as_str(), a.badge.as_str(), a.earned)).collect();
        assert_eq!(got, vec![(24698, 0, "Use a homing missile.", "85741", true), (24699, 10, "", "85742", false), (24700, 5, "A set from before badges", "", true)]);
        assert!(read_set(&d, "NES", "Nothing", lib.as_ref()).is_none());
    }

    #[test]
    fn a_badge_from_its_pack_or_loose() {
        let png1 = b"\x89PNG one".to_vec();
        let png2 = b"\x89PNG two!".to_vec();
        let mut pack = b"ZYBP".to_vec();
        pack.extend(1u32.to_le_bytes());
        pack.extend(2u32.to_le_bytes());
        let data = 12 + 2 * (RP_NAME + 8);
        for (n, off, size) in [("85741", data, png1.len()), ("85742", data + png1.len(), png2.len())] {
            let mut name = [0u8; RP_NAME];
            name[..n.len()].copy_from_slice(n.as_bytes());
            pack.extend(name);
            pack.extend((off as u32).to_le_bytes());
            pack.extend((size as u32).to_le_bytes());
        }
        pack.extend(&png1);
        pack.extend(&png2);
        assert_eq!(pack_badge(&pack, "85742"), Some(png2.clone()));
        assert_eq!(pack_badge(&pack, "8574"), None);
        assert_eq!(pack_badge(b"ZYBQ", "85741"), None);
        let d = tmp("badge");
        let dir = d.join("Roms/NES/.cheevos/badges");
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("Blaster Master.pack"), &pack).unwrap();
        std::fs::write(dir.join("99.png"), b"loose").unwrap();
        assert_eq!(badge(&d, "NES", "Blaster Master", "85741"), Some(png1));
        assert_eq!(badge(&d, "NES", "Blaster Master", "99"), Some(b"loose".to_vec()));
        assert_eq!(badge(&d, "NES", "Blaster Master", "../x"), None);
    }
}
