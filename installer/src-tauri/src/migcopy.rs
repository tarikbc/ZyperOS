// The Migration Assistant's copy: the plan's files (migplan.rs) onto the
// ZyperOS card, after the games Add Files sends, by the same writer (each to
// a hidden name, then renamed into place, read back when the Review page
// says: games.rs's put_file and put_many).
//
// What is already on the card is the player's:
// - a save there too: the newer kept, the older beside it as a backup
//   (<save>.bak, then .bak2...), which a game's Saves section can restore
//   (the user, 2026-12-20); a save state the same, its picture going with
//   it (<game>.1.state.bak and <game>.1.bmp.bak: cardinfo.rs's backups);
// - a collection there too: the old card's games added to its end, each
//   once;
// - a ZyperOS card's library, or a handheld's settings, there too: the old
//   card's rows added where the card has none of the same key, the card's
//   own kept (merge_db); its saved Wi-Fi networks, those the card hasn't
//   added (merge_wifi);
// - a gamelist.xml there too: the card's kept (ZyperOS's library already
//   holds what it said);
// - any other file there with the same bytes' count: left, the same file.
//   With another count: left too, and said, as Add Files says a game it
//   didn't replace.
//
// A file from a card's ext4 partition is read into the app's cache first,
// then sent as any other: the card's raw disk is read in its own order.

use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::games::{put_file, put_many};
use crate::migplan::{collection_line, n64_join, unrzip, Convert, Item, Kind};
use crate::migsource::{Reader, Source};
use crate::shrink::{cover_from, is_jpeg, CoverLevel};

/// What the page sends: the source and the plan's items the player kept
#[derive(Deserialize, Clone, Debug)]
pub struct Migration {
    pub source: Source,
    pub items: Vec<Item>,
    /// How far its box art is made smaller (Compression Settings), as Add
    /// Files' is; None: as it is, a JPEG a PNG all the same
    #[serde(rename = "coverLevel", default)]
    pub cover_level: Option<CoverLevel>,
}

/// What was done
#[derive(Serialize, Default, Debug, Clone)]
pub struct Sent {
    pub copied: u32,
    /// Saves kept as backups beside a newer one
    pub backups: u32,
    /// Files left because the card had another of the same name
    pub left: Vec<String>,
    /// BIOS files put over the card's copy, which was the wrong size
    #[serde(rename = "biosReplaced")]
    pub bios_replaced: Vec<String>,
    /// Dreamcast saves left out: the card's memory card had too few free blocks (vmu.rs)
    #[serde(rename = "dreamcastFull")]
    pub dreamcast_full: Vec<String>,
    /// VMU games (mini-games) left out: one is never moved on a memory card (vmu.rs)
    #[serde(rename = "dreamcastGames")]
    pub dreamcast_games: Vec<String>,
    /// PlayStation saves left out: slot 2's card had too few free blocks (psmc.rs)
    #[serde(rename = "playstationFull")]
    pub playstation_full: Vec<String>,
    /// Pictures left out: JPEGs that can't be read, so can't be made the PNG ZyperOS draws
    pub unreadable: Vec<String>,
}

/// The library tables, as src/db.c makes them (SCHEMA, GAMES_SCHEMA, USER_TITLES_SCHEMA, SS_MISS_SCHEMA)
const LIBRARY_SCHEMA: &str = "PRAGMA journal_mode=WAL;
    CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS games(folder TEXT NOT NULL, file TEXT NOT NULL, year TEXT, publisher TEXT, developer TEXT,
        players TEXT, genres TEXT, esrb TEXT, note TEXT, synopsis TEXT, scraped INTEGER, title TEXT NOT NULL DEFAULT '',
        renamed INTEGER, es TEXT, PRIMARY KEY(folder, file));
    CREATE TABLE IF NOT EXISTS user_titles(folder TEXT NOT NULL, file TEXT NOT NULL, title TEXT NOT NULL, PRIMARY KEY(folder, file));
    CREATE TABLE IF NOT EXISTS ss_miss(folder TEXT NOT NULL, file TEXT NOT NULL, at INTEGER NOT NULL, PRIMARY KEY(folder, file));";

/// The handheld's own database's table, as src/db.c makes it (SCHEMA)
const DEVICE_SCHEMA: &str = "PRAGMA journal_mode=WAL;
    CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL);";

/// The settings that are a login, Sync's Accounts (src/syncgroups.c, SG_PRIVATE), and the SteamGridDB key
/// (src/sgdb.h: "the key belongs to whoever holds the device"): their own switch
pub(crate) const ACCOUNTS: &str = "key IN ('ra.user', 'ra.token', 'ss.user', 'ss.password', 'sgdb.key')";
/// The handheld's settings that stay with the old card: Sync's (its identity, and its switches, which would
/// start it on the new card as another device), the SSH keys (the handheld's identity and who may log in),
/// the battery's history (a battery's, not the player's), when downloads were last looked for (the new
/// card's to look for), and the accounts (their own switch)
const NOT_SETTINGS: &str = "NOT (key GLOB 'sync.*' OR key IN ('authorized_keys', 'dropbear_ed25519_host_key')
    OR key GLOB 'battery_*' OR key GLOB 'dl.checked.*'
    OR key IN ('ra.user', 'ra.token', 'ss.user', 'ss.password', 'sgdb.key'))";

/// A database of the old card's (`from`, with its -wal: the rows a handheld hadn't moved into the file yet) copied
/// into the folder `at`, made for it, so it is read there and nothing is written to the old card (SQLite makes a
/// -shm beside a WAL database it opens). Its path there
pub(crate) fn db_copy(r: &Reader, from: &str, at: &Path) -> Result<PathBuf, String> {
    if at.exists() {
        std::fs::remove_dir_all(at).map_err(|e| format!("{}: {e}", at.display()))?;
    }
    std::fs::create_dir_all(at).map_err(|e| format!("{}: {e}", at.display()))?;
    let old = at.join("copy.db");
    std::fs::write(&old, r.read(from)?).map_err(|e| format!("{}: {e}", old.display()))?;
    let wal = format!("{from}-wal");
    if r.exists(&wal) {
        std::fs::write(at.join("copy.db-wal"), r.read(&wal)?).map_err(|e| format!("{}: {e}", at.display()))?;
    }
    Ok(old)
}

/// The old card's database `it` into the new card's at `to`, made with `schema` if it has none: each row of
/// the old card's tables (of its settings, those `keys` says) where the new one has none of the same key, the
/// new card's own kept
fn merge_db(r: &Reader, it: &Item, to: &Path, cache: &Path, schema: &str, keys: &str) -> Result<(), String> {
    let at = cache.join("migration-db");
    let old = db_copy(r, &it.from, &at)?;
    let out = (|| -> rusqlite::Result<()> {
        let conn = rusqlite::Connection::open(to)?;
        conn.execute_batch(schema)?;
        conn.execute("ATTACH DATABASE ?1 AS o", [old.to_string_lossy()])?;
        let tables: Vec<String> = conn.prepare("SELECT name FROM o.sqlite_master WHERE type = 'table'")?
            .query_map([], |row| row.get(0))?.collect::<Result<_, _>>()?;
        let mine: Vec<String> = conn.prepare("SELECT name FROM main.sqlite_master WHERE type = 'table'")?
            .query_map([], |row| row.get(0))?.collect::<Result<_, _>>()?;
        for t in mine.iter().filter(|t| tables.contains(t)) {
            // the columns both have: a card from before title, renamed and es has fewer (src/db.c, games_schema)
            let cols = |db: &str| -> rusqlite::Result<Vec<String>> {
                conn.prepare(&format!("PRAGMA {db}.table_info(\"{t}\")"))?.query_map([], |row| row.get(1))?.collect()
            };
            let theirs = cols("main")?;
            let both: Vec<String> = cols("o")?.into_iter().filter(|c| theirs.contains(c)).map(|c| format!("\"{c}\"")).collect();
            let list = both.join(", ");
            let only = if t == "settings" { keys } else { "1" };
            conn.execute(&format!("INSERT OR IGNORE INTO main.\"{t}\" ({list}) SELECT {list} FROM o.\"{t}\" WHERE {only}"), [])?;
        }
        conn.execute("DETACH DATABASE o", [])?;
        // all of it in the file itself, nothing left in a -wal when the card is taken out
        conn.query_row("PRAGMA wal_checkpoint(TRUNCATE)", [], |_| Ok(()))?;
        Ok(())
    })();
    out.map_err(|e| format!("{} could not be copied: {e}", it.from))?;
    std::fs::remove_dir_all(&at).map_err(|e| format!("{}: {e}", at.display()))
}

/// The old card's saved Wi-Fi networks (wpa_supplicant.conf, `it`) into the new card's for the same handheld
/// at `to`: all of them where it has none, else each network it hasn't (by its name) added to its end, its
/// own kept as they are, as a network from another handheld is saved (src/wifi.h, wifi_remember)
fn merge_wifi(r: &Reader, it: &Item, to: &Path) -> Result<Option<Vec<u8>>, String> {
    let ours = String::from_utf8_lossy(&r.read(&it.from)?).into_owned();
    if !to.exists() {
        return Ok(Some(ours.into_bytes()));
    }
    let have = std::fs::read_to_string(to).map_err(|e| format!("{}: {e}", to.display()))?;
    let known: Vec<String> = networks(&have).into_iter().filter_map(ssid).collect();
    let add: Vec<&str> = networks(&ours).into_iter().filter(|n| ssid(n).is_some_and(|s| !known.contains(&s))).collect();
    if add.is_empty() {
        return Ok(None);
    }
    let mut out = have.trim_end().to_string();
    for n in add {
        out.push_str("\n\n");
        out.push_str(n.trim_end());
    }
    out.push('\n');
    Ok(Some(out.into_bytes()))
}

/// A wpa_supplicant.conf's network={...} blocks, as written
fn networks(text: &str) -> Vec<&str> {
    let mut out = Vec::new();
    let mut rest = text;
    while let Some(i) = rest.find("network={") {
        let Some(j) = rest[i..].find("\n}") else { break };
        out.push(&rest[i..i + j + 2]);
        rest = &rest[i + j + 2..];
    }
    out
}

/// A network block's ssid, its quotes kept (src/syncgroups.c's conf_value: a quoted name or hex digits)
fn ssid(block: &str) -> Option<String> {
    block.lines().find_map(|l| l.trim().strip_prefix("ssid=").map(|v| v.trim().to_string()))
}

/// A save's backup name beside `name`: name.bak, then name.bak2...
fn backup_name(dir: &Path, name: &str) -> String {
    let first = format!("{name}.bak");
    if !dir.join(&first).exists() {
        return first;
    }
    (2..).map(|n| format!("{name}.bak{n}")).find(|b| !dir.join(b).exists()).expect("a free name")
}

/// A folder's newest file's time, in seconds: what a whole save's age is (each of its files written as the game saves).
/// Not the computer's own files beside them ("._PARAM.SFO", written on exFAT by a Mac whenever it touches the save)
fn newest(dir: &Path) -> i64 {
    let mut out = 0;
    for e in std::fs::read_dir(dir).into_iter().flatten().flatten() {
        if e.file_name().to_string_lossy().starts_with("._") || e.file_name() == ".DS_Store" {
            continue;
        }
        let p = e.path();
        let t = if p.is_dir() {
            newest(&p)
        } else {
            e.metadata().and_then(|m| m.modified()).ok()
                .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map_or(0, |d| d.as_secs() as i64)
        };
        out = out.max(t);
    }
    out
}

/// A save folder's backup name in `dir`: its own name, then "name 2"...
fn backup_folder(dir: &Path, name: &str) -> String {
    if !dir.join(name).exists() {
        return name.to_string();
    }
    (2..).map(|n| format!("{name} {n}")).find(|b| !dir.join(b).exists()).expect("a free name")
}

/// The item's bytes, as the card is to have them: converted, or None for a
/// plain copy
fn converted(r: &Reader, it: &Item) -> Result<Option<Vec<u8>>, String> {
    Ok(match &it.convert {
        None => None,
        Some(Convert::Rzip) => Some(unrzip(&r.read(&it.from)?)?),
        Some(Convert::N64 { parts }) => {
            let mut read = Vec::new();
            for p in parts {
                let x = p.rsplit_once('.').map(|(_, e)| e.to_ascii_lowercase()).unwrap_or_default();
                read.push((x, r.read(p)?));
            }
            let parts: Vec<(&str, &[u8])> = read.iter().map(|(x, d)| (x.as_str(), d.as_slice())).collect();
            Some(n64_join(&parts))
        }
        // (box art, made in write: picture)
        Some(Convert::Png) => None,
        Some(Convert::Lines) => {
            let text = String::from_utf8_lossy(&r.read(&it.from)?).into_owned();
            Some(text.lines().map(collection_line).collect::<Vec<_>>().join("\n").into_bytes())
        }
    })
}

/// A picture's bytes, made as Add Files makes a cover's (shrink.rs): None
/// for one that goes as it is, a PNG that can't be drawn among them. Err:
/// a JPEG that can't
fn picture(r: &Reader, it: &Item, level: Option<CoverLevel>) -> Result<Option<Vec<u8>>, String> {
    let jpeg = is_jpeg(Path::new(&it.from));
    if !jpeg && level.is_none() {
        return Ok(None);
    }
    match cover_from(&r.read(&it.from)?, jpeg, level) {
        Err(_) if !jpeg => Ok(None),
        made => made,
    }
}

/// Whether an item is a picture of box art: made smaller, or a PNG
fn is_picture(it: &Item) -> bool {
    let end = it.from.rsplit_once('.').map(|(_, e)| e.to_ascii_lowercase()).unwrap_or_default();
    it.kind == Kind::Art && matches!(end.as_str(), "png" | "jpg" | "jpeg")
}

/// A collection's lines added to the one on the card, each game once
fn merged(on_card: &[u8], ours: &[u8]) -> Vec<u8> {
    let have = String::from_utf8_lossy(on_card).into_owned();
    let mut lines: Vec<String> = have.lines().map(str::to_string).collect();
    for l in String::from_utf8_lossy(ours).lines() {
        if !l.trim().is_empty() && !l.starts_with('#') && !lines.iter().any(|h| h == l) {
            lines.push(l.to_string());
        }
    }
    let mut out = lines.join("\n");
    out.push('\n');
    out.into_bytes()
}

/// The items onto the card whose ZYPEROS volume is `volume`. `cache`: a
/// folder of the app's for an ext4 partition's files on their way.
/// `progress`: items done, of all
pub fn write(
    volume: &Path,
    m: &Migration,
    cache: &Path,
    check: bool,
    progress: &mut dyn FnMut(usize, usize),
    cancelled: &dyn Fn() -> bool,
) -> Result<Sent, String> {
    let r = Reader::open(&m.source)?;
    let ext4 = matches!(m.source, Source::Ext4 { .. });
    let mut sent = Sent::default();
    // each whole folder (a PSP save): copied where the card had none of that name before this copy, or had an older
    // one, decided at its first file, so its later files find it made and go on with it. The newer kept, the older a
    // backup, as every save (the user, 2026-12-21): the card's older folder moved whole to "SAVEDATA backups" beside
    // SAVEDATA, where PPSSPP doesn't look (a .bak folder in SAVEDATA would show in a game as a save of its own)
    let mut whole: std::collections::HashMap<&str, bool> = std::collections::HashMap::new();
    // each state's picture goes where its state went: the ending its backup name took (".bak"), or "" for its own
    let mut states: std::collections::HashMap<String, String> = std::collections::HashMap::new();
    // each memory card of the card (Dreamcast, PlayStation slot 2), kept as a backup once, before this copy first
    // changes it
    let mut vmu_kept: std::collections::HashSet<String> = std::collections::HashSet::new();
    for (i, it) in m.items.iter().enumerate() {
        if cancelled() {
            return Err("Stopped.".into());
        }
        progress(i, m.items.len());
        if let Some(w) = it.whole.as_deref() {
            if !whole.contains_key(w) {
                let there = volume.join(w);
                let fresh = if !there.exists() {
                    true
                } else {
                    let ours = m.items.iter().filter(|i| i.whole.as_deref() == Some(w)).map(|i| i.modified).max().unwrap_or(0);
                    if ours > newest(&there) {
                        let dir = there.parent().unwrap_or(volume).with_file_name("SAVEDATA backups");
                        std::fs::create_dir_all(&dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
                        let bak = backup_folder(&dir, &file_name(&there));
                        std::fs::rename(&there, dir.join(&bak)).map_err(|e| format!("{}: {e}", there.display()))?;
                        sent.backups += 1;
                        true
                    } else {
                        false
                    }
                };
                whole.insert(w, fresh);
            }
            if !whole[w] {
                sent.left.push(it.to.clone());
                continue;
            }
        }
        let to = volume.join(&it.to);
        let (dir, name) = (to.parent().unwrap_or(volume).to_path_buf(), file_name(&to));
        std::fs::create_dir_all(&dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
        match it.kind {
            Kind::Library => {
                merge_db(&r, it, &to, cache, LIBRARY_SCHEMA, "1")?;
                sent.copied += 1;
                continue;
            }
            Kind::Settings if it.to.ends_with("/zyperos.db") => {
                merge_db(&r, it, &to, cache, DEVICE_SCHEMA, NOT_SETTINGS)?;
                sent.copied += 1;
                continue;
            }
            Kind::Accounts => {
                merge_db(&r, it, &to, cache, DEVICE_SCHEMA, ACCOUNTS)?;
                sent.copied += 1;
                continue;
            }
            Kind::Vmu => {
                let old = crate::vmu::image(&r.read(&it.from)?)?;
                let had = to.exists();
                let mut img = if had {
                    crate::vmu::image(&std::fs::read(&to).map_err(|e| format!("{}: {e}", to.display()))?)?
                } else {
                    crate::vmu::blank()
                };
                let merged = crate::vmu::merge(&mut img, &old)?;
                sent.dreamcast_full.extend(merged.full);
                sent.dreamcast_games.extend(merged.games);
                if merged.added + merged.replaced == 0 {
                    continue;
                }
                if had && vmu_kept.insert(it.to.clone()) {
                    let bak = backup_name(&dir, &name);
                    std::fs::copy(&to, dir.join(&bak)).map_err(|e| format!("{}: {e}", to.display()))?;
                    sent.backups += 1;
                }
                put_many(&[(dir.clone(), name.clone(), img.as_slice())], &mut |_| {}, &|| false, check)?;
                sent.copied += 1;
                continue;
            }
            Kind::PsCard => {
                let old = crate::psmc::image(&r.read(&it.from)?)?;
                let had = to.exists();
                let (mut img, theirs) = if had {
                    let when = std::fs::metadata(&to).and_then(|m| m.modified()).ok()
                        .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map_or(0, |d| d.as_secs() as i64);
                    (crate::psmc::image(&std::fs::read(&to).map_err(|e| format!("{}: {e}", to.display()))?)?, when)
                } else {
                    (crate::psmc::blank(), 0)
                };
                let merged = crate::psmc::merge(&mut img, &old, it.modified > theirs)?;
                sent.playstation_full.extend(merged.full);
                if merged.added + merged.replaced == 0 {
                    continue;
                }
                if had && vmu_kept.insert(it.to.clone()) {
                    let bak = backup_name(&dir, &name);
                    std::fs::copy(&to, dir.join(&bak)).map_err(|e| format!("{}: {e}", to.display()))?;
                    sent.backups += 1;
                }
                put_many(&[(dir.clone(), name.clone(), img.as_slice())], &mut |_| {}, &|| false, check)?;
                sent.copied += 1;
                continue;
            }
            Kind::Wifi => {
                if let Some(b) = merge_wifi(&r, it, &to)? {
                    put_many(&[(dir.clone(), name.clone(), b.as_slice())], &mut |_| {}, &|| false, check)?;
                    sent.copied += 1;
                }
                continue;
            }
            _ => {}
        }
        let mut bytes = converted(&r, it)?;
        if is_picture(it) && (it.convert.is_some() || m.cover_level.is_some() && !is_jpeg(Path::new(&it.from))) {
            // (one there already is the card's: not made again to be compared)
            if to.exists() {
                continue;
            }
            match picture(&r, it, m.cover_level) {
                Ok(b) => bytes = b,
                Err(e) => {
                    log_line!("{}: {e}", it.from);
                    sent.unreadable.push(it.from.clone());
                    continue;
                }
            }
        }
        if it.kind == Kind::State && !it.to.ends_with(".state") {
            // a state's picture, after its state
            let state = it.to.strip_suffix(".bmp").map(|b| format!("{b}.state")).unwrap_or_default();
            let end = states.get(&state).cloned().unwrap_or_default();
            put(&r, it, bytes, &dir, &format!("{name}{end}"), ext4, cache, check)?;
            continue;
        }
        if to.exists() {
            match it.kind {
                Kind::Save | Kind::State => {
                    // (the same save, from a migration run before: nothing to copy, and nothing to keep a backup of)
                    let ours = match bytes.take() {
                        Some(b) => b,
                        None => r.read(&it.from)?,
                    };
                    if std::fs::read(&to).map_err(|e| format!("{}: {e}", to.display()))? == ours {
                        continue;
                    }
                    bytes = Some(ours);
                    let theirs = std::fs::metadata(&to)
                        .and_then(|m| m.modified())
                        .ok()
                        .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
                        .map_or(0, |d| d.as_secs() as i64);
                    let bak = backup_name(&dir, &name);
                    let end = bak[name.len()..].to_string();
                    let picture = crate::cardinfo::picture_of(&name).map(|p| dir.join(p)).filter(|_| it.kind == Kind::State);
                    if it.modified > theirs {
                        // ours newer: the card's kept as the backup, a state's picture with it
                        std::fs::rename(&to, dir.join(&bak)).map_err(|e| format!("{}: {e}", to.display()))?;
                        if let Some(p) = picture.filter(|p| p.exists()) {
                            let pb = PathBuf::from(format!("{}{end}", p.display()));
                            std::fs::rename(&p, &pb).map_err(|e| format!("{}: {e}", p.display()))?;
                        }
                        states.insert(it.to.clone(), String::new());
                    } else {
                        // the card's newer: ours goes beside it as the backup
                        put(&r, it, bytes.take(), &dir, &bak, ext4, cache, check)?;
                        sent.backups += 1;
                        states.insert(it.to.clone(), end);
                        continue;
                    }
                    sent.backups += 1;
                }
                Kind::Collection => {
                    let have = std::fs::read(&to).map_err(|e| format!("{}: {e}", to.display()))?;
                    let ours = match bytes.take() {
                        Some(b) => b,
                        None => r.read(&it.from)?,
                    };
                    bytes = Some(merged(&have, &ours));
                }
                Kind::Gamelist => continue,
                // (the card's of a size the core won't start with, ours a good one)
                Kind::Bios if crate::bios::replaces(&it.to, &to, it.bytes) => {
                    sent.bios_replaced.push(it.to.clone());
                }
                _ => {
                    let len = std::fs::metadata(&to).map(|m| m.len()).unwrap_or(0);
                    if len != bytes.as_ref().map_or(it.bytes, |b| b.len() as u64) {
                        sent.left.push(it.to.clone());
                    }
                    continue;
                }
            }
        }
        put(&r, it, bytes, &dir, &name, ext4, cache, check)?;
        sent.copied += 1;
    }
    progress(m.items.len(), m.items.len());
    Ok(sent)
}

fn file_name(p: &Path) -> String {
    p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default()
}

/// One item onto the card as `name` in `dir`: bytes made here, a folder's
/// file as it is, an ext4 partition's through the cache
#[allow(clippy::too_many_arguments)]
fn put(r: &Reader, it: &Item, bytes: Option<Vec<u8>>, dir: &Path, name: &str, ext4: bool, cache: &Path, check: bool)
       -> Result<(), String> {
    if let Some(b) = bytes {
        return put_many(&[(dir.to_path_buf(), name.to_string(), &b)], &mut |_| {}, &|| false, check);
    }
    // (a file in a folder as it is, a split card's games partition's too: in_folder)
    match r.in_folder(&it.from).filter(|_| !ext4) {
        Some(p) => put_file(dir, name, &p, check),
        None => {
            std::fs::create_dir_all(cache).map_err(|e| format!("{}: {e}", cache.display()))?;
            let tmp: PathBuf = cache.join("migration-file");
            {
                let mut f = std::fs::File::create(&tmp).map_err(|e| format!("{}: {e}", tmp.display()))?;
                r.copy(&it.from, &mut f)?;
            }
            let out = put_file(dir, name, &tmp, check);
            let _ = std::fs::remove_file(&tmp);
            out
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::migplan::plan;
    use crate::otheros::Os;

    fn temp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-migcopy-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn put_at(d: &Path, p: &str, data: &[u8]) {
        std::fs::create_dir_all(d.join(p).parent().unwrap()).unwrap();
        std::fs::write(d.join(p), data).unwrap();
    }

    fn age(p: &Path, secs: u64) {
        let t = std::time::SystemTime::now() - std::time::Duration::from_secs(secs);
        std::fs::File::options().write(true).open(p).unwrap().set_modified(t).unwrap();
    }

    #[test]
    fn an_old_card_onto_a_zyperos_one() {
        let old = temp("old");
        let card = temp("card");
        let cache = temp("cache");
        put_at(&old, "Roms/GBA/Golden Sun.gba", b"game");
        put_at(&old, "Roms/GBA/Imgs/Golden Sun.png", b"png");
        put_at(&old, "Saves/GBA/Golden Sun.gba.sav", b"newer save");
        put_at(&old, "Saves/GBA/Advance Wars.gba.sav", b"older save");
        put_at(&old, "Roms/GBA/Advance Wars.gba", b"aw");
        put_at(&old, "Collections/RPGs.txt", b"/Roms/Game Boy Advance (GBA)/Golden Sun.gba\n");
        // the card already has: two saves (one older, one newer), and a collection
        put_at(&card, "Saves/Game Boy Advance/Golden Sun.srm", b"card save");
        age(&card.join("Saves/Game Boy Advance/Golden Sun.srm"), 3600);
        put_at(&card, "Saves/Game Boy Advance/Advance Wars.srm", b"card newer");
        age(&old.join("Saves/GBA/Advance Wars.gba.sav"), 7200);
        put_at(&card, "Collections/RPGs.txt", b"/Roms/SNES/Chrono Trigger.sfc\n");
        let src = Source::Folder { path: old.clone() };
        let r = Reader::open(&src).unwrap();
        let p = plan(&r, Some(Os::MinUI), "Roms");
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| i.kind != Kind::Game).collect() };
        let sent = write(&card, &m, &cache, true, &mut |_, _| {}, &|| false).unwrap();
        let read = |p: &str| std::fs::read(card.join(p)).unwrap();
        assert_eq!(read("Saves/Game Boy Advance/Golden Sun.srm"), b"newer save");
        assert_eq!(read("Saves/Game Boy Advance/Golden Sun.srm.bak"), b"card save");
        assert_eq!(read("Saves/Game Boy Advance/Advance Wars.srm"), b"card newer");
        assert_eq!(read("Saves/Game Boy Advance/Advance Wars.srm.bak"), b"older save");
        assert_eq!(read("Roms/Game Boy Advance/.media/Golden Sun.png"), b"png");
        assert_eq!(read("Collections/RPGs.txt"), b"/Roms/SNES/Chrono Trigger.sfc\n/Roms/Game Boy Advance/Golden Sun.gba\n");
        assert_eq!(sent.backups, 2);
        // again: nothing new, nothing lost
        let again = write(&card, &m, &cache, false, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(read("Collections/RPGs.txt"), b"/Roms/SNES/Chrono Trigger.sfc\n/Roms/Game Boy Advance/Golden Sun.gba\n");
        assert!(again.left.is_empty(), "{:?}", again.left);
        for d in [old, card, cache] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    /// PSP saves (PPSSPP's SAVEDATA, ArkOS's in its PSP games' folder, AmberELEC's in gamedata) to Saves/PSP:
    /// each save a folder, copied whole where the card has none of its name or an older one (that one moved whole to
    /// "SAVEDATA backups"), the card's own newer one left whole
    #[test]
    fn psp_saves_come_over_whole() {
        for (os, stick) in [(Os::ArkOS, "psp/ppsspp"), (Os::AmberELEC, "gamedata/ppsspp")] {
            let old = temp("psp");
            let card = temp("psp-card");
            put_at(&old, "psp/Game.iso", b"iso");
            for f in ["PARAM.SFO", "DATA.BIN", "ICON0.PNG"] {
                put_at(&old, &format!("{stick}/PSP/SAVEDATA/ULUS10041DATA00/{f}"), b"old card");
                put_at(&old, &format!("{stick}/PSP/SAVEDATA/ULES00151SYS/{f}"), b"old card");
            }
            // the card has one of them already, newer, with a file the old card's hasn't
            put_at(&card, "Saves/PSP/SAVEDATA/ULES00151SYS/PARAM.SFO", b"card");
            put_at(&card, "Saves/PSP/SAVEDATA/ULES00151SYS/SECURE.BIN", b"card");
            for f in ["PARAM.SFO", "DATA.BIN", "ICON0.PNG"] {
                age(&old.join(format!("{stick}/PSP/SAVEDATA/ULES00151SYS/{f}")), 3600);
            }
            // and one older than the old card's
            for f in ["PARAM.SFO", "DATA.BIN", "ICON0.PNG"] {
                put_at(&old, &format!("{stick}/PSP/SAVEDATA/NPJH50001/{f}"), b"old card");
            }
            put_at(&card, "Saves/PSP/SAVEDATA/NPJH50001/PARAM.SFO", b"card");
            put_at(&card, "Saves/PSP/SAVEDATA/NPJH50001/OLD.BIN", b"card");
            age(&card.join("Saves/PSP/SAVEDATA/NPJH50001/PARAM.SFO"), 7200);
            age(&card.join("Saves/PSP/SAVEDATA/NPJH50001/OLD.BIN"), 7200);
            put_at(&card, "Saves/PSP/SAVEDATA/NPJH50001/._OLD.BIN", b"a Mac's, new");
            let src = Source::Folder { path: old.clone() };
            let p = plan(&Reader::open(&src).unwrap(), Some(os), "");
            assert!(!p.skipped.iter().any(|s| s.reason.contains("PSP")), "{os:?}: {:?}", p.skipped);
            let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| i.kind == Kind::Save).collect() };
            assert_eq!(m.items.len(), 9, "{os:?}");
            let sent = write(&card, &m, &card, false, &mut |_, _| {}, &|| false).unwrap();
            let read = |p: &str| std::fs::read(card.join(p)).unwrap();
            for f in ["PARAM.SFO", "DATA.BIN", "ICON0.PNG"] {
                assert_eq!(read(&format!("Saves/PSP/SAVEDATA/ULUS10041DATA00/{f}")), b"old card");
            }
            // the card's own, newer: as it was, nothing of the old card's added to it
            assert_eq!(read("Saves/PSP/SAVEDATA/ULES00151SYS/PARAM.SFO"), b"card");
            assert!(!card.join("Saves/PSP/SAVEDATA/ULES00151SYS/DATA.BIN").exists());
            // the card's own, older: the old card's in its place, the card's whole beside SAVEDATA, nothing mixed
            for f in ["PARAM.SFO", "DATA.BIN", "ICON0.PNG"] {
                assert_eq!(read(&format!("Saves/PSP/SAVEDATA/NPJH50001/{f}")), b"old card");
            }
            assert!(!card.join("Saves/PSP/SAVEDATA/NPJH50001/OLD.BIN").exists());
            assert_eq!(read("Saves/PSP/SAVEDATA backups/NPJH50001/PARAM.SFO"), b"card");
            assert_eq!(read("Saves/PSP/SAVEDATA backups/NPJH50001/OLD.BIN"), b"card");
            assert_eq!((sent.copied, sent.left.len(), sent.backups), (6, 3, 1));
            std::fs::remove_dir_all(old).unwrap();
            std::fs::remove_dir_all(card).unwrap();
        }
    }

    /// From one ZyperOS card to another: battery saves (flat and in their system's folder, with the clock) and
    /// states with their pictures, to the same places; where both cards have one, the newer kept, the older
    /// (and its picture) as the backup
    #[test]
    fn a_zyperos_card_onto_another() {
        let old = temp("zy");
        let card = temp("zy-card");
        let st = ".userdata/shared/.zyperos/Game Boy Advance";
        put_at(&old, "Roms/Game Boy Advance/Golden Sun.gba", b"g");
        put_at(&old, "Roms/Game Boy Advance/Pokemon.gba", b"p");
        put_at(&old, "Saves/Golden Sun.srm", b"old flat");
        put_at(&old, "Saves/Game Boy Advance/Pokemon.srm", b"old save");
        put_at(&old, "Saves/Game Boy Advance/Pokemon.rtc", b"old clock");
        put_at(&old, "Saves/Game Boy Advance/Pokemon.srm.bak", b"old backup");
        for (f, d) in [("Golden Sun.1.state", "old 1"), ("Golden Sun.1.bmp", "old 1 pic"), ("Golden Sun.2.state", "old 2"),
                       ("Golden Sun.2.bmp", "old 2 pic"), ("Golden Sun.undo.state", "undo")] {
            put_at(&old, &format!("{st}/{f}"), d.as_bytes());
        }
        // the new card: slot 1 older than the old card's, slot 2 newer
        for (f, d) in [("Golden Sun.1.state", "card 1"), ("Golden Sun.1.bmp", "card 1 pic"), ("Golden Sun.2.state", "card 2"),
                       ("Golden Sun.2.bmp", "card 2 pic")] {
            put_at(&card, &format!("{st}/{f}"), d.as_bytes());
        }
        age(&card.join(format!("{st}/Golden Sun.1.state")), 3600);
        age(&old.join(format!("{st}/Golden Sun.2.state")), 3600);
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::ZyperOS), "Roms");
        let row = p.rows.iter().find(|r| r.kind == Kind::Save).unwrap();
        assert_eq!(row.files, 2, "the clock and the backup are not saves");
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| matches!(i.kind, Kind::Save | Kind::State)).collect() };
        assert!(m.items.iter().all(|i| i.shelf.as_deref() == Some("GBA")), "{:?}", m.items);
        write(&card, &m, &card, false, &mut |_, _| {}, &|| false).unwrap();
        let read = |p: &str| String::from_utf8(std::fs::read(card.join(p)).unwrap()).unwrap();
        assert_eq!(read("Saves/Golden Sun.srm"), "old flat");
        assert_eq!(read("Saves/Game Boy Advance/Pokemon.srm"), "old save");
        assert_eq!(read("Saves/Game Boy Advance/Pokemon.rtc"), "old clock");
        assert!(!card.join("Saves/Game Boy Advance/Pokemon.srm.bak").exists());
        assert_eq!(read(&format!("{st}/Golden Sun.1.state")), "old 1");
        assert_eq!(read(&format!("{st}/Golden Sun.1.bmp")), "old 1 pic");
        assert_eq!(read(&format!("{st}/Golden Sun.1.state.bak")), "card 1");
        assert_eq!(read(&format!("{st}/Golden Sun.1.bmp.bak")), "card 1 pic");
        assert_eq!(read(&format!("{st}/Golden Sun.2.state")), "card 2");
        assert_eq!(read(&format!("{st}/Golden Sun.2.bmp")), "card 2 pic");
        assert_eq!(read(&format!("{st}/Golden Sun.2.state.bak")), "old 2");
        assert_eq!(read(&format!("{st}/Golden Sun.2.bmp.bak")), "old 2 pic");
        assert!(!card.join(format!("{st}/Golden Sun.undo.state")).exists());
        std::fs::remove_dir_all(old).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }

    /// A ZyperOS card's library into the new card's: its rows where the new card has none of the same key, read
    /// with the rows still in its -wal, from a card from before the games table's title, renamed and es; the old
    /// card's files as they were
    #[test]
    fn a_library_merges() {
        let old = temp("lib");
        let card = temp("lib-card");
        let lib = ".userdata/shared/.zyperos/library.db";
        put_at(&old, "Roms/Game Boy Advance/Golden Sun.gba", b"g");
        std::fs::create_dir_all(old.join(".userdata/shared/.zyperos")).unwrap();
        let o = rusqlite::Connection::open(old.join(lib)).unwrap();
        o.execute_batch("PRAGMA journal_mode=WAL; PRAGMA wal_autocheckpoint=0;
            CREATE TABLE settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL);
            CREATE TABLE games(folder TEXT NOT NULL, file TEXT NOT NULL, year TEXT, publisher TEXT, developer TEXT, players TEXT,
                genres TEXT, esrb TEXT, note TEXT, synopsis TEXT, scraped INTEGER, PRIMARY KEY(folder, file));
            INSERT INTO settings VALUES ('fav.GBA	Golden Sun.gba', '1'), ('sess.100.GBA	Golden Sun.gba', '600	0'),
                ('timezone', 'Europe/Paris'), ('chv.1234.5', '1');
            INSERT INTO games(folder, file, year) VALUES ('Game Boy Advance', 'Golden Sun.gba', '2001');").unwrap();
        // the old card as a handheld left it: its rows still in the -wal
        let copy = temp("lib-old");
        for f in ["library.db", "library.db-wal"] {
            std::fs::copy(old.join(".userdata/shared/.zyperos").join(f), copy.join(f)).unwrap();
        }
        drop(o);
        for f in ["library.db", "library.db-wal"] {
            std::fs::copy(copy.join(f), old.join(".userdata/shared/.zyperos").join(f)).unwrap();
        }
        let shm = old.join(".userdata/shared/.zyperos/library.db-shm");
        if shm.exists() {
            std::fs::remove_file(shm).unwrap();
        }
        let before: Vec<Vec<u8>> = ["library.db", "library.db-wal"].iter().map(|f| std::fs::read(old.join(".userdata/shared/.zyperos").join(f)).unwrap()).collect();
        // the new card has a library: its own timezone, and a favorite of its own
        let n = rusqlite::Connection::open({ put_at(&card, lib, b""); card.join(lib) }).unwrap();
        n.execute_batch(LIBRARY_SCHEMA).unwrap();
        n.execute_batch("INSERT INTO settings VALUES ('timezone', 'Asia/Tokyo'), ('fav.SFC	Mario.sfc', '1');").unwrap();
        drop(n);
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::ZyperOS), "Roms");
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| i.kind == Kind::Library).collect() };
        assert_eq!(m.items.len(), 1);
        write(&card, &m, &card.join(".cache"), false, &mut |_, _| {}, &|| false).unwrap();
        let n = rusqlite::Connection::open(card.join(lib)).unwrap();
        let get = |k: &str| n.query_row("SELECT value FROM settings WHERE key = ?1", [k], |r| r.get::<_, String>(0)).ok();
        assert_eq!(get("timezone").as_deref(), Some("Asia/Tokyo"));
        assert_eq!(get("fav.SFC	Mario.sfc").as_deref(), Some("1"));
        assert_eq!(get("fav.GBA	Golden Sun.gba").as_deref(), Some("1"));
        assert_eq!(get("sess.100.GBA	Golden Sun.gba").as_deref(), Some("600	0"));
        assert_eq!(get("chv.1234.5").as_deref(), Some("1"));
        let (year, title): (String, String) = n.query_row("SELECT year, title FROM games", [], |r| Ok((r.get(0)?, r.get(1)?))).unwrap();
        assert_eq!((year.as_str(), title.as_str()), ("2001", ""));
        let after: Vec<Vec<u8>> = ["library.db", "library.db-wal"].iter().map(|f| std::fs::read(old.join(".userdata/shared/.zyperos").join(f)).unwrap()).collect();
        assert!(before == after && !old.join(".userdata/shared/.zyperos/library.db-shm").exists(), "the old card's library was written");
        assert!(!card.join(".cache/migration-library").exists());
        for d in [old, card, copy] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    /// A handheld's own from a ZyperOS card, to the same handheld's folder: its settings but Sync's, the SSH
    /// keys, the battery's and the accounts; the accounts on their own; the boot screen's files; its Wi-Fi
    /// networks added to the new card's
    #[test]
    fn a_handhelds_own() {
        let old = temp("dev");
        let card = temp("dev-card");
        let dev = ".userdata/r36s";
        put_at(&old, &format!("{dev}/language"), b"fr\n");
        put_at(&old, &format!("{dev}/logs/zyperos.log"), b"log");
        put_at(&old, &format!("{dev}/wifi/wpa_supplicant.conf"),
               b"ctrl_interface=/var/run\n\nnetwork={\n\tssid=\"Home\"\n\tpsk=\"old\"\n}\n\nnetwork={\n\tssid=\"Cafe\"\n\tkey_mgmt=NONE\n}\n");
        let o = rusqlite::Connection::open(old.join(dev).join("zyperos.db")).unwrap();
        o.execute_batch(&format!("{DEVICE_SCHEMA} INSERT INTO settings VALUES ('language', 'fr'), ('volume', '3'), ('sync.on', '1'),
            ('sync.api.key', 'k'), ('dropbear_ed25519_host_key', 'h'), ('battery_use', '9'), ('ra.user', 'me'), ('ra.token', 't'),
            ('look.accent', 'green');")).unwrap();
        drop(o);
        // the new card: its own volume, and one network of the same name
        put_at(&card, &format!("{dev}/wifi/wpa_supplicant.conf"), b"network={\n\tssid=\"Home\"\n\tpsk=\"new\"\n}\n");
        let n = rusqlite::Connection::open(card.join(dev).join("zyperos.db")).unwrap();
        n.execute_batch(&format!("{DEVICE_SCHEMA} INSERT INTO settings VALUES ('volume', '12');")).unwrap();
        drop(n);
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::ZyperOS), "Roms");
        let kinds = |k: Kind| p.items.iter().filter(|i| i.kind == k).count();
        assert_eq!((kinds(Kind::Settings), kinds(Kind::Accounts), kinds(Kind::Wifi)), (2, 1, 1), "{:?}", p.items);
        let get = |items: Vec<Item>| {
            let m = Migration { source: src.clone(), cover_level: None, items };
            write(&card, &m, &card.join(".cache"), false, &mut |_, _| {}, &|| false).unwrap();
            let n = rusqlite::Connection::open(card.join(dev).join("zyperos.db")).unwrap();
            let mut st = n.prepare("SELECT key || '=' || value FROM settings ORDER BY key").unwrap();
            st.query_map([], |r| r.get::<_, String>(0)).unwrap().collect::<Result<Vec<_>, _>>().unwrap().join(" ")
        };
        let no_accounts: Vec<Item> = p.items.iter().filter(|i| matches!(i.kind, Kind::Settings | Kind::Wifi)).cloned().collect();
        assert_eq!(get(no_accounts), "language=fr look.accent=green volume=12");
        assert_eq!(std::fs::read(card.join(dev).join("language")).unwrap(), b"fr\n");
        assert!(!card.join(dev).join("logs").exists());
        assert_eq!(std::fs::read_to_string(card.join(dev).join("wifi/wpa_supplicant.conf")).unwrap(),
                   "network={\n\tssid=\"Home\"\n\tpsk=\"new\"\n}\n\nnetwork={\n\tssid=\"Cafe\"\n\tkey_mgmt=NONE\n}\n");
        let accounts: Vec<Item> = p.items.iter().filter(|i| i.kind == Kind::Accounts).cloned().collect();
        assert_eq!(get(accounts), "language=fr look.accent=green ra.token=t ra.user=me volume=12");
        for d in [old, card] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    #[test]
    fn dreamcast_memory_cards_merge() {
        use crate::vmu::tests::card as vmu;
        let names = |b: &[u8]| {
            let mut n: Vec<String> = crate::vmu::saves(&crate::vmu::image(b).unwrap()).unwrap().into_iter().map(|s| s.name).collect();
            n.sort();
            n
        };
        let old = temp("vmu");
        let card = temp("vmu-card");
        // Knulli's four, one a controller port: A1 empty (as on a real card), B1 and C1 with saves
        put_at(&old, "userdata/bios/vmu_save_A1.bin", &crate::vmu::blank());
        put_at(&old, "userdata/bios/vmu_save_B1.bin", &vmu(&[("SONICADV_INT", 10, 0x02, 1)]));
        put_at(&old, "userdata/bios/vmu_save_C1.bin", &vmu(&[("SHENMUE_____", 20, 0x01, 2)]));
        put_at(&old, "userdata/bios/dc_boot.bin", b"bios");
        put_at(&old, "roms/dreamcast/Shenmue.chd", b"g");
        // the ZyperOS card's own, with an older Sonic and a game of its own
        put_at(&card, "Bios/dc/vmu_save_A1.bin", &vmu(&[("SONICADV_INT", 8, 0x01, 3), ("CRAZYTAXI___", 4, 0x05, 4)]));
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::Knulli), "roms");
        let cards: Vec<(&str, &str, Option<u32>)> = p.items.iter().filter(|i| i.kind == Kind::Vmu).map(|i| (i.from.as_str(), i.to.as_str(), i.holds)).collect();
        assert_eq!(cards, [("userdata/bios/vmu_save_B1.bin", "Bios/dc/vmu_save_A1.bin", Some(1)),
                           ("userdata/bios/vmu_save_C1.bin", "Bios/dc/vmu_save_A1.bin", Some(1))]);
        assert!(p.items.iter().any(|i| i.kind == Kind::Bios && i.to == "Bios/dc_boot.bin"));
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| i.kind == Kind::Vmu).collect() };
        let sent = write(&card, &m, &card.join(".cache"), false, &mut |_, _| {}, &|| false).unwrap();
        let after = std::fs::read(card.join("Bios/dc/vmu_save_A1.bin")).unwrap();
        assert_eq!(after.len(), crate::vmu::SIZE);
        assert_eq!(names(&after), ["CRAZYTAXI___", "SHENMUE_____", "SONICADV_INT"].map(String::from));
        // the card's own, as it was, kept once
        assert_eq!(names(&std::fs::read(card.join("Bios/dc/vmu_save_A1.bin.bak")).unwrap()), ["CRAZYTAXI___", "SONICADV_INT"].map(String::from));
        assert!(!card.join("Bios/dc/vmu_save_A1.bin.bak2").exists());
        assert_eq!((sent.copied, sent.backups), (2, 1));

        // from a ZyperOS card: the standalone Flycast's to its own place, onto a card with none
        let zy = temp("vmu-zy");
        let card2 = temp("vmu-zy-card");
        put_at(&zy, "Saves/flycast/vmu_save_A1.bin", &vmu(&[("SOULCALIBUR_", 6, 0x01, 5)]));
        let src = Source::Folder { path: zy.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::ZyperOS), "Roms");
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| i.kind == Kind::Vmu).collect() };
        write(&card2, &m, &card2.join(".cache"), false, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(names(&std::fs::read(card2.join("Saves/flycast/vmu_save_A1.bin")).unwrap()), ["SOULCALIBUR_".to_string()]);
        for d in [old, card, zy, card2] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    #[test]
    fn playstation_memory_cards() {
        use crate::psmc::tests::card as psc;
        let names = |b: &[u8]| {
            let mut n: Vec<String> = crate::psmc::saves(b).unwrap().into_iter().map(|s| s.name).collect();
            n.sort();
            n
        };
        let old = temp("psmc");
        let card = temp("psmc-card");
        put_at(&old, "roms/psx/Final Fantasy VII (USA).chd", b"g");
        put_at(&old, "roms/psx/Rayman (USA).cue", b"g");
        let mc = ".config/duckstation/memcards";
        // named for a game's file: that game's own card
        put_at(&old, &format!("{mc}/Final Fantasy VII (USA)_1.mcd"), &psc(&[("BASCUS-94163FF7", 1, 1)]));
        // shared, and named for a title no game's file has: into slot 2
        put_at(&old, &format!("{mc}/shared_card_1.mcd"), &psc(&[("BASLUS-00557RAYMAN", 1, 2), ("BASLUS-00067MASTER", 1, 3)]));
        put_at(&old, &format!("{mc}/Crash Bandicoot_1.mcd"), &psc(&[("BASCUS-94900CRASH", 2, 4)]));
        // empty, and not a card the emulators keep
        put_at(&old, &format!("{mc}/shared_card_2.mcd"), &crate::psmc::blank());
        put_at(&old, &format!("{mc}/Odd_1.mcd"), &[0u8; 3904]);
        // the new card's slot 2, with a Rayman of its own (written after the old card's: kept)
        put_at(&card, "Saves/pcsx-card2.mcd", &psc(&[("BASLUS-00557RAYMAN", 1, 9)]));
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::Rocknix), "roms");
        let mut got: Vec<(Kind, &str, Option<u32>)> = p.items.iter().filter(|i| matches!(i.kind, Kind::Save | Kind::PsCard))
            .map(|i| (i.kind, i.to.as_str(), i.holds)).collect();
        got.sort();
        assert_eq!(got, [(Kind::Save, "Saves/PlayStation/Final Fantasy VII (USA).srm", None),
                         (Kind::PsCard, "Saves/pcsx-card2.mcd", Some(1)), (Kind::PsCard, "Saves/pcsx-card2.mcd", Some(2))]);
        assert!(p.skipped.iter().any(|s| s.path.ends_with("Odd_1.mcd") && s.reason == "Not a PlayStation memory card ZyperOS reads"));
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| matches!(i.kind, Kind::Save | Kind::PsCard)).collect() };
        let sent = write(&card, &m, &card.join(".cache"), false, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(names(&std::fs::read(card.join("Saves/PlayStation/Final Fantasy VII (USA).srm")).unwrap()), ["BASCUS-94163FF7".to_string()]);
        let slot2 = std::fs::read(card.join("Saves/pcsx-card2.mcd")).unwrap();
        assert_eq!(names(&slot2), ["BASCUS-94900CRASH", "BASLUS-00067MASTER", "BASLUS-00557RAYMAN"].map(String::from));
        // its own Rayman kept, and the card as it was kept once
        assert_eq!(crate::psmc::saves(&slot2).unwrap().iter().find(|s| s.name == "BASLUS-00557RAYMAN").unwrap().data[0], 9);
        assert_eq!(names(&std::fs::read(card.join("Saves/pcsx-card2.mcd.bak")).unwrap()), ["BASLUS-00557RAYMAN".to_string()]);
        assert!(!card.join("Saves/pcsx-card2.mcd.bak2").exists());
        assert_eq!(sent.backups, 1);
        for d in [old, card] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    /// A split card (AURKNIX's GAMES and its STORAGE): the games and their
    /// saves from GAMES's top, DuckStation's memory cards from the Linux
    /// partition's .config, in one plan and one copy
    #[test]
    fn a_split_card() {
        use crate::psmc::tests::card as psc;
        let games = temp("split-games");
        let linux = temp("split-linux");
        let card = temp("split-card");
        put_at(&games, "psx/Rayman (USA).cue", b"g");
        put_at(&games, "gba/Pokemon.gba", b"rom");
        put_at(&games, "gba/Pokemon.srm", b"save");
        put_at(&linux, ".config/duckstation/memcards/Rayman (USA)_1.mcd", &psc(&[("BASLUS-00557RAYMAN", 1, 2)]));
        let src = Source::Split { games: Box::new(Source::Folder { path: games.clone() }), linux: Box::new(Source::Folder { path: linux.clone() }) };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::Rocknix), "");
        let mut got: Vec<(Kind, &str)> = p.items.iter().filter(|i| matches!(i.kind, Kind::Save | Kind::PsCard | Kind::Game))
            .map(|i| (i.kind, i.to.as_str())).collect();
        got.sort();
        assert_eq!(got, [(Kind::Game, "Roms/Game Boy Advance/Pokemon.gba"), (Kind::Game, "Roms/PlayStation/Rayman (USA).cue"),
                         (Kind::Save, "Saves/Game Boy Advance/Pokemon.srm"), (Kind::Save, "Saves/PlayStation/Rayman (USA).srm")]);
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| i.kind == Kind::Save).collect() };
        write(&card, &m, &card.join(".cache"), false, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(std::fs::read(card.join("Saves/Game Boy Advance/Pokemon.srm")).unwrap(), b"save");
        assert!(crate::psmc::saves(&std::fs::read(card.join("Saves/PlayStation/Rayman (USA).srm")).unwrap()).unwrap()
            .iter().any(|s| s.name == "BASLUS-00557RAYMAN"));
        for d in [games, linux, card] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    #[test]
    fn a_jpg_becomes_a_png() {
        let old = temp("jpg");
        let card = temp("jpg-card");
        let mut jpg = std::io::Cursor::new(Vec::new());
        image::RgbImage::new(4, 4).write_to(&mut jpg, image::ImageFormat::Jpeg).unwrap();
        put_at(&old, "Roms/GBA/Imgs/Game.jpg", jpg.get_ref());
        put_at(&old, "Roms/GBA/Game.gba", b"g");
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::Onion), "Roms");
        let m = Migration { source: src, cover_level: None, items: p.items.into_iter().filter(|i| i.kind == Kind::Art).collect() };
        write(&card, &m, &card, false, &mut |_, _| {}, &|| false).unwrap();
        let png = std::fs::read(card.join("Roms/Game Boy Advance/.media/Game.png")).unwrap();
        assert_eq!(&png[..8], b"\x89PNG\r\n\x1a\n");
        std::fs::remove_dir_all(old).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }

    /// Box art at the level chosen, never larger than it was; a JPEG that can't be read left out and named, the rest
    /// copied all the same; again, nothing of it said
    #[test]
    fn box_art_is_made_smaller_as_chosen() {
        let old = temp("small-art");
        let card = temp("small-art-card");
        let mut png = std::io::Cursor::new(Vec::new());
        image::RgbaImage::from_fn(900, 700, |x, y| image::Rgba([(x / 4) as u8, (y / 3) as u8, ((x * y) / 97) as u8, 255]))
            .write_to(&mut png, image::ImageFormat::Png).unwrap();
        put_at(&old, "Roms/GBA/Imgs/Big.png", png.get_ref());
        put_at(&old, "Roms/GBA/Imgs/Odd.png", b"not a picture");
        put_at(&old, "Roms/GBA/Imgs/Bad.jpg", b"not a picture");
        for g in ["Big", "Odd", "Bad"] {
            put_at(&old, &format!("Roms/GBA/{g}.gba"), b"g");
        }
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::Onion), "Roms");
        let m = Migration { source: src, cover_level: Some(CoverLevel::Smallest), items: p.items.into_iter().filter(|i| i.kind == Kind::Art).collect() };
        let sent = write(&card, &m, &card, true, &mut |_, _| {}, &|| false).unwrap();
        let at = card.join("Roms/Game Boy Advance/.media");
        let big = std::fs::read(at.join("Big.png")).unwrap();
        assert!(big.len() < png.get_ref().len());
        assert_eq!(image::load_from_memory(&big).unwrap().width(), crate::shrink::COVER_EDGE);
        assert_eq!(std::fs::read(at.join("Odd.png")).unwrap(), b"not a picture");
        assert!(!at.join("Bad.png").exists());
        assert_eq!((sent.copied, sent.unreadable), (2, vec!["Roms/GBA/Imgs/Bad.jpg".to_string()]));
        let again = write(&card, &m, &card, false, &mut |_, _| {}, &|| false).unwrap();
        assert!(again.copied == 0 && again.left.is_empty(), "{again:?}");
        std::fs::remove_dir_all(old).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }

    /// From an ext4 card image (ext4card.rs's a_made_card): a game read off
    /// the partition onto a card folder, the same bytes
    #[test]
    #[ignore]
    fn from_an_ext4_card() {
        let Ok(dir) = std::env::var("ZYPEROS_EXT4_TEST_CARD") else { return };
        crate::migsource::open_as_card("test-copy", std::fs::File::open(Path::new(&dir).join("card.img")).unwrap());
        let src = Source::Ext4 { card: "test-copy".into(), slot: 0 };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::Rocknix), "roms");
        let card = temp("ext4-card");
        let m = Migration { source: src, cover_level: None, items: p.items };
        let sent = write(&card, &m, &card.join(".cache"), true, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!(std::fs::read(card.join("Roms/Game Boy Advance/Pokemon.gba")).unwrap(), std::fs::read(Path::new(&dir).join("Pokemon.gba")).unwrap());
        assert_eq!(std::fs::read(card.join("Saves/Game Boy Advance/Pokemon.srm")).unwrap(), b"save\n");
        assert!(card.join("Roms/SNES/game 400.sfc").exists());
        assert!(sent.copied >= 403, "{sent:?}");
        crate::migsource::forget("test-copy");
        std::fs::remove_dir_all(card).unwrap();
    }

    /// A migration run again: a save that is the same on both is neither copied nor kept as a backup
    #[test]
    fn the_same_save_makes_no_backup() {
        let (old, card) = (temp("same-old"), temp("same-card"));
        put_at(&old, "Roms/Game Boy Advance (GBA)/Golden Sun.gba", b"game");
        put_at(&old, "Saves/GBA/Golden Sun.gba.sav", b"save");
        let src = Source::Folder { path: old.clone() };
        let p = plan(&Reader::open(&src).unwrap(), Some(Os::MinUI), "Roms");
        let m = Migration { source: src, cover_level: None, items: p.items };
        let first = write(&card, &m, &card, false, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!((first.copied, first.backups), (2, 0));
        let again = write(&card, &m, &card, false, &mut |_, _| {}, &|| false).unwrap();
        assert_eq!((again.copied, again.backups), (0, 0), "{again:?}");
        assert!(!card.join("Saves/Game Boy Advance/Golden Sun.srm.bak").exists());
        std::fs::remove_dir_all(old).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }

    /// A whole migration onto a real card: MIG_FROM's files (a card or a copy of one) backed up into MIG_WORK, the
    /// backup planned and written to the card at MIG_TO with every file checked, then written again, which copies
    /// nothing. Its new files are left on the card, listed in MIG_WORK/new.txt:
    /// MIG_FROM=<folder> MIG_TO=/Volumes/ZYPEROS MIG_WORK=<folder> cargo test a_real_migration -- --ignored --nocapture
    #[test]
    #[ignore]
    fn a_real_migration() {
        let var = |k: &str| std::path::PathBuf::from(std::env::var(k).unwrap_or_else(|_| panic!("{k}")));
        let (from, card, work) = (var("MIG_FROM"), var("MIG_TO"), var("MIG_WORK"));
        let t = std::time::Instant::now();
        let b = crate::migbackup::backup(&Source::Folder { path: from }, &work, "Card backup", &mut |_, _| {}, &std::sync::atomic::AtomicBool::new(false)).unwrap();
        println!("{:.1} s  backed up: {} files, {} bytes", t.elapsed().as_secs_f64(), b.files, b.bytes);
        let src = Source::Folder { path: b.path.clone() };
        let d = crate::otheros::detect_in(&src, &[]).unwrap();
        let c = d.candidates.first().expect("a system it knows");
        let games = d.games.as_ref().and_then(|g| g.strip_prefix(&b.path).ok()).map(|g| g.to_string_lossy().into_owned()).unwrap_or_default();
        let p = plan(&Reader::open(&src).unwrap(), Some(c.os), &games);
        println!("found {} (games in {games:?}): {} files to copy", c.name, p.items.len());
        for i in &p.items {
            println!("    {} -> {}", i.from, i.to);
        }
        for s in &p.skipped {
            println!("    not: {} ({})", s.path, s.reason);
        }
        let new: Vec<String> = p.items.iter().map(|i| i.to.clone()).filter(|to| !card.join(to).exists()).collect();
        std::fs::write(work.join("new.txt"), new.join("\n")).unwrap();
        let m = Migration { source: src, cover_level: None, items: p.items };
        let sent = write(&card, &m, &work.join("cache"), true, &mut |_, _| {}, &|| false).unwrap();
        println!("{:.1} s  copied: {sent:?}", t.elapsed().as_secs_f64());
        let again = write(&card, &m, &work.join("cache"), true, &mut |_, _| {}, &|| false).unwrap();
        println!("{:.1} s  again: {again:?}", t.elapsed().as_secs_f64());
        assert_eq!((again.copied, again.backups), (0, 0), "copied twice");
        crate::migbackup::delete(&b.path).unwrap();
        assert!(!b.path.exists());
    }
}
