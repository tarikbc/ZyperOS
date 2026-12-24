//! Compress a card's game: its disc (each disc of a playlist), or an MSU-1
//! set, made into a .chd or a .hive on the computer by the same maker Add
//! Files uses (convert.rs), copied to the card through a .part, checked
//! there as Check file checks it (cardinfo.rs), and only then given its
//! name. Then what the handheld keeps by the launch file follows it (its
//! states, its cheats by the file's name, its library rows, collection
//! lines and gamelist.xml path, as Rename moves them), and the old files go
//! as Delete takes a game's own files, leaving what another game shares.
//! A playlist keeps its own name: its lines are written anew, and nothing
//! keyed by it moves.

use std::path::{Path, PathBuf};
use std::sync::atomic::AtomicBool;

use beehive::pack::Preset;
use serde::Serialize;

use crate::carddel::{self, Card, Other};
use crate::convert::{self, Make};

fn ext_of(name: &str) -> String {
    let b = name.rsplit('/').next().unwrap_or(name);
    b.rfind('.').filter(|&i| i > 0).map(|i| b[i + 1..].to_ascii_lowercase()).unwrap_or_default()
}

fn stem_of(name: &str) -> &str {
    let b = name.rsplit('/').next().unwrap_or(name);
    match b.rfind('.') {
        Some(i) if i > 0 => &b[..i],
        _ => b,
    }
}

/// The discs of the game, each its path under Roms/<folder>: a playlist's
/// lines, or the game itself
pub fn discs(romdir: &Path, file: &str) -> Result<Vec<String>, String> {
    if ext_of(file) != "m3u" {
        return Ok(vec![file.to_string()]);
    }
    let dir = file.rfind('/').map_or("", |i| &file[..=i]);
    let text = std::fs::read(romdir.join(file)).map_err(|e| format!("{file}: {e}"))?;
    let lines: Vec<String> = String::from_utf8_lossy(&text)
        .lines()
        .map(|l| l.trim_start_matches('\u{feff}').trim())
        .filter(|l| !l.is_empty() && !l.starts_with('#'))
        .map(|l| format!("{dir}{}", l.replace('\\', "/")))
        .collect();
    if lines.iter().any(|l| l.split('/').any(|p| p == ".." || p.is_empty())) || lines.is_empty() {
        return Err(format!("{file} names a disc outside its folder."));
    }
    Ok(lines)
}

/// A disc's files, by its sheet's names and its MSU-1 set's
pub fn disc_files(romdir: &Path, rel: &str) -> Vec<PathBuf> {
    let mut names = vec![rel.to_string()];
    if crate::cardgames::sheet_is(rel) {
        let mut mine = Vec::new();
        crate::cardgames::sheet_read(romdir, rel, &mut mine, 0);
        names.extend(mine);
    }
    let dir = romdir.join(rel).parent().map(Path::to_path_buf).unwrap_or_default();
    let stem = stem_of(rel).to_string();
    if matches!(ext_of(rel).as_str(), "sfc" | "smc") {
        // an MSU-1 set: its .msu and numbered .pcm tracks beside it
        if let Ok(rd) = std::fs::read_dir(&dir) {
            for e in rd.flatten() {
                let n = e.file_name().to_string_lossy().into_owned();
                if n.len() > stem.len() && n[..stem.len()].eq_ignore_ascii_case(&stem) && matches!(ext_of(&n).as_str(), "msu" | "pcm") {
                    names.push(format!("{}{n}", rel.rfind('/').map_or("", |i| &rel[..=i])));
                }
            }
        }
    }
    let mut out: Vec<PathBuf> = names.iter().map(|n| romdir.join(n)).collect();
    out.dedup();
    out
}

/// What the sheet offers: each format the shelf takes and every disc can
/// be made into, and about how big
#[derive(Serialize, Debug, Default)]
pub struct Offer {
    pub makes: Vec<Make>,
    pub chd: u64,
    /// .hive by quality step
    pub hive: std::collections::BTreeMap<Preset, u64>,
    pub bytes: u64,
    pub no_flac: bool,
}

fn units(romdir: &Path, file: &str) -> Result<Vec<(String, Vec<PathBuf>, convert::Unit)>, String> {
    discs(romdir, file)?
        .into_iter()
        .map(|d| {
            let files = disc_files(romdir, &d);
            let u = convert::unit(&romdir.join(&d), &files);
            Ok((d, files, u))
        })
        .collect()
}

/// `measure`: its .hive sizes from samples of its own music and data, a
/// second or two read from the card, as Beehive's Compress page and the
/// Computer list's Compress measure a game (measure_game); without, the first
/// estimate, enough to say whether there is anything to offer
pub fn offer(volume: &Path, tag: &str, folder: &str, file: &str, measure: bool) -> Result<Offer, String> {
    let romdir = volume.join("Roms").join(folder);
    let shelf = crate::games::SHELVES.iter().find(|s| s.tag == tag).ok_or("Not a shelf this installer knows.")?;
    let us = units(&romdir, file)?;
    let conv: Vec<convert::Unit> = us.iter().map(|u| u.2.clone()).collect();
    let info = if measure { convert::info_measured(&conv, &convert::measure(&conv)) } else { convert::info(&conv) };
    let now = ext_of(&us[0].0);
    let makes: Vec<Make> = info
        .makes
        .iter()
        .copied()
        .filter(|m| matches!(m, Make::Hive | Make::Chd) && m.extension().is_some_and(|e| shelf.exts.contains(&e) && e != now))
        .collect();
    let bytes = us.iter().flat_map(|u| u.1.iter()).map(|p| std::fs::metadata(p).map(|m| m.len()).unwrap_or(0)).sum();
    Ok(Offer { makes, chd: info.chd, hive: info.hive, bytes, no_flac: info.no_flac })
}

/// What Compress did
#[derive(Serialize, Debug)]
pub struct Compressed {
    pub new_file: String,
    pub before: u64,
    pub after: u64,
    pub rows: usize,
    pub lists: usize,
    /// Old files another game shares, left
    pub kept: usize,
    pub failed: usize,
}

/// `from` copied to `to` on the card through a .part, its size checked,
/// and a .chd's or .hive's every hash, before it takes its name
pub(crate) fn copy_to_card(from: &Path, to: &Path, progress: &dyn Fn(f64), stop: &AtomicBool) -> Result<(), String> {
    copy_part(from, to, progress, stop)?;
    let part = PathBuf::from(format!("{}.part", to.display()));
    if std::fs::symlink_metadata(to).is_ok() {
        let _ = std::fs::remove_file(&part);
        return Err(format!("{} is on the card already.", to.display()));
    }
    std::fs::rename(&part, to).map_err(|e| {
        let _ = std::fs::remove_file(&part);
        e.to_string()
    })
}

/// `from` copied to `to`.part, its size checked, and a .chd's or .hive's
/// every hash; the .part left for the caller to name
pub(crate) fn copy_part(from: &Path, to: &Path, progress: &dyn Fn(f64), stop: &AtomicBool) -> Result<(), String> {
    use std::io::{Read, Write};
    let part = PathBuf::from(format!("{}.part", to.display()));
    let r = (|| -> Result<(), String> {
        let mut i = std::fs::File::open(from).map_err(|e| e.to_string())?;
        let total = i.metadata().map_err(|e| e.to_string())?.len().max(1);
        let mut o = std::fs::File::create(&part).map_err(|e| format!("{}: {e}", part.display()))?;
        let mut buf = vec![0u8; 1 << 20];
        let mut done = 0u64;
        loop {
            if stop.load(std::sync::atomic::Ordering::Relaxed) {
                return Err("cancelled".into());
            }
            let n = i.read(&mut buf).map_err(|e| e.to_string())?;
            if n == 0 {
                break;
            }
            o.write_all(&buf[..n]).map_err(|e| format!("{}: {e}", to.display()))?;
            done += n as u64;
            progress(done as f64 / total as f64);
        }
        o.sync_all().map_err(|e| e.to_string())
    })();
    if r.is_err() {
        let _ = std::fs::remove_file(&part);
    }
    r?;
    let fail = |e: String| {
        let _ = std::fs::remove_file(&part);
        Err(e)
    };
    let (want, got) = (std::fs::metadata(from).map(|m| m.len()).unwrap_or(0), std::fs::metadata(&part).map(|m| m.len()).unwrap_or(u64::MAX));
    if want != got {
        return fail(format!("{} came out {got} bytes, not {want}.", to.file_name().unwrap_or_default().to_string_lossy()));
    }
    // checked on the card, as Check file does
    let ext = to.extension().map(|e| e.to_string_lossy().to_ascii_lowercase()).unwrap_or_default();
    if matches!(ext.as_str(), "chd" | "hive") {
        if let Err(e) = crate::cardinfo::check_as(&part, &ext) {
            return fail(format!("{} did not check out on the card: {e}", to.file_name().unwrap_or_default().to_string_lossy()));
        }
    }
    Ok(())
}

/// The game at `file` on the `tag` shelf compressed to `make`;
/// `progress` told the step ("make", "copy") and how far
#[allow(clippy::too_many_arguments)]
pub fn compress(volume: &Path, tag: &str, folder: &str, file: &str, make: Make, preset: Preset, progress: &(dyn Fn(&str, f64) + Sync), stop: &AtomicBool) -> Result<Compressed, String> {
    let romdir = volume.join("Roms").join(folder);
    let all = crate::cardgames::list(volume);
    let me = all.iter().find(|g| g.tag == tag && g.folder == folder && g.file == file).ok_or("That game is not on the card anymore.")?;
    if !offer(volume, tag, folder, file, false)?.makes.contains(&make) {
        return Err("That game cannot be made into that here.".into());
    }
    let ext = make.extension().ok_or("Nothing to make.")?;
    let us = units(&romdir, file)?;
    let m3u = ext_of(file) == "m3u";
    // every new name free on the card first
    let new_of = |d: &str| format!("{}{}.{ext}", d.rfind('/').map_or("", |i| &d[..=i]), stem_of(d));
    for (d, _, _) in &us {
        if std::fs::symlink_metadata(romdir.join(new_of(d))).is_ok() {
            return Err(format!("{} is on the card already.", new_of(d)));
        }
    }
    let before: u64 = us.iter().flat_map(|u| u.1.iter()).map(|p| std::fs::metadata(p).map(|m| m.len()).unwrap_or(0)).sum();
    let tmp = std::env::temp_dir().join(format!("zyperos-compress-{}-{}", std::process::id(), std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0)));
    let n = us.len() as f64;
    let mut placed: Vec<PathBuf> = Vec::new();
    let made = (|| -> Result<u64, String> {
        let mut after = 0;
        for (k, (d, _, u)) in us.iter().enumerate() {
            let out_name = format!("{}.{ext}", stem_of(d));
            let made = convert::make(u, &romdir.join(d), make, preset, &tmp, &out_name, &[], &|f| progress("make", (k as f64 + f) / n), stop)?;
            let main = made.first().ok_or("Nothing was made.")?;
            let to = romdir.join(new_of(d));
            copy_to_card(main, &to, &|f| progress("copy", (k as f64 + f) / n), stop)?;
            after += std::fs::metadata(&to).map(|m| m.len()).unwrap_or(0);
            placed.push(to);
        }
        Ok(after)
    })();
    let _ = std::fs::remove_dir_all(&tmp);
    let after = match made {
        Ok(a) => a,
        Err(e) => {
            for p in &placed {
                let _ = crate::unlink::file(p);
            }
            return Err(if e == "cancelled" { "Stopped. The card is as it was.".into() } else { e });
        }
    };

    // what the handheld keeps by the launch file follows it
    let core = crate::games::shelf_core(tag);
    let hooked = crate::games::SHELVES.iter().any(|s| s.folder == folder && s.exts.contains(&"scummvm"));
    let card = Card::of(volume, false);
    let (mut rows, mut lists) = (0, 0);
    let new_file = if m3u {
        // the playlist's lines name the new discs; its own name stays
        let text = String::from_utf8_lossy(&std::fs::read(romdir.join(file)).map_err(|e| e.to_string())?).into_owned();
        let out: String = text
            .lines()
            .map(|l| {
                let t = l.trim_start_matches('\u{feff}').trim();
                if t.is_empty() || t.starts_with('#') {
                    format!("{l}\n")
                } else {
                    format!("{}\n", new_of(&t.replace('\\', "/")))
                }
            })
            .collect();
        let tmpm = romdir.join(format!("{file}.zyperos-tmp"));
        std::fs::write(&tmpm, out).and_then(|_| std::fs::rename(&tmpm, romdir.join(file))).map_err(|e| {
            let _ = std::fs::remove_file(&tmpm);
            e.to_string()
        })?;
        file.to_string()
    } else {
        let nf = new_of(file);
        (rows, lists) = follow_file(volume, &card, tag, folder, file, &me.name, &nf, hooked);
        nf
    };

    // the old files, as Delete takes a game's own, what another shares left
    let mut others: Vec<Other> = all
        .iter()
        .filter(|g| !(g.folder == folder && g.file == file))
        .map(|g| Other { folder: g.folder.to_string(), file: g.file.clone(), name: g.name.clone(), hooked, dir: g.dir() })
        .collect();
    others.push(Other { folder: folder.to_string(), file: new_file.clone(), name: me.name.clone(), hooked, dir: me.dir() });
    let (mut kept, mut failed) = (0, 0);
    for (d, files, _) in &us {
        // each old disc a loose file of the folder it is in: never the
        // folder of games itself, which holds the new file
        let g = carddel::Game { folder, tag, core: &core, file: d, name: stem_of(d), dir: d.rfind('/').unwrap_or(0), hooked };
        match carddel::game_files(&card, &g, &others) {
            Ok(mut p) => {
                // an MSU-1 set's own .msu and .pcm, which no sheet names
                for f in files.iter().filter(|f| matches!(f.extension().map(|e| e.to_string_lossy().to_ascii_lowercase()).as_deref(), Some("msu" | "pcm"))) {
                    if !p.paths.iter().any(|(x, _)| x == f) {
                        p.paths.push((f.clone(), carddel::Kind::File));
                    }
                }
                let done = carddel::run(&p);
                kept += done.kept;
                failed += done.failed;
            }
            Err(_) => failed += 1,
        }
    }
    Ok(Compressed { new_file, before, after, rows, lists, kept, failed })
}

/// What the handheld keeps by a game's launch file following it to
/// `nf`, its name kept: its states and their pictures, its cheats by the
/// file's name, its library rows, collection lines and gamelist.xml path.
/// The rows and lists changed
#[allow(clippy::too_many_arguments)]
pub fn follow_file(volume: &Path, card: &Card, tag: &str, folder: &str, file: &str, name: &str, nf: &str, hooked: bool) -> (usize, usize) {
    let sb = carddel::state_base(file, name, hooked).to_string();
    let nb = carddel::state_base(nf, name, hooked).to_string();
    let st = card.states.join(folder);
    if sb != nb {
        let mut moves: Vec<(String, String)> = Vec::new();
        for s in ["auto", "1", "2", "3", "4", "5", "6", "undo"] {
            for e in ["state", "bmp"] {
                moves.push((format!("{sb}.{s}.{e}"), format!("{nb}.{s}.{e}")));
            }
        }
        moves.push((format!("{sb}.auto.lang"), format!("{nb}.auto.lang")));
        for (from, to) in moves {
            let a = st.join(from);
            if a.exists() {
                crate::cardrn::move_to(&a, &st.join(to));
            }
        }
    }
    if let Some(c) = &card.cheats {
        let base = |f: &str| f.rsplit('/').next().unwrap_or(f).to_string();
        let a = c.join(folder).join(format!("{}.cht", base(file)));
        if a.exists() {
            crate::cardrn::move_to(&a, &c.join(folder).join(format!("{}.cht", base(nf))));
        }
    }
    let rows = carddel::open_library(volume).ok().and_then(|lib| crate::cardrn::refile(&lib, folder, tag, file, name, nf).ok()).unwrap_or(0);
    let lists = crate::cardrn::follow_collections(volume, folder, file, nf);
    crate::cardrn::es_list_rename(&card.roms, folder, file, name, nf, &[]);
    (rows, lists)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A cue and its bin made a .chd on the card: checked, named, its
    /// state, library row and collection line following it, the old files
    /// gone
    #[test]
    fn a_disc_compressed_on_a_card() {
        let v = std::env::temp_dir().join(format!("zyperos-cardcomp-v-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        let ps = v.join("Roms/PlayStation");
        std::fs::create_dir_all(&ps).unwrap();
        let mut bin = vec![0u8; 300 * 2352];
        // a PlayStation disc to Beehive: its ISO 9660 volume descriptor at
        // sector 16 names the system
        let pvd = 16 * 2352 + 16;
        bin[pvd] = 1;
        bin[pvd + 1..pvd + 6].copy_from_slice(b"CD001");
        bin[pvd + 8..pvd + 19].copy_from_slice(b"PLAYSTATION");
        bin.extend((0..(375 * 2352)).map(|i| (i % 251) as u8));
        std::fs::write(ps.join("A.bin"), bin).unwrap();
        std::fs::write(ps.join("A.cue"), "FILE \"A.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    INDEX 01 00:04:00\n").unwrap();
        let st = v.join(".userdata/shared/.zyperos/PlayStation");
        std::fs::create_dir_all(&st).unwrap();
        std::fs::write(st.join("A.cue.1.state"), b"s").unwrap();
        std::fs::create_dir_all(v.join("Collections")).unwrap();
        std::fs::write(v.join("Collections/X.txt"), "/Roms/PlayStation/A.cue\n").unwrap();
        let lib = rusqlite::Connection::open(v.join(".userdata/shared/.zyperos/library.db")).unwrap();
        lib.execute_batch("CREATE TABLE settings(key TEXT PRIMARY KEY, value TEXT); CREATE TABLE games(folder TEXT, file TEXT, title TEXT, renamed INTEGER, es TEXT, PRIMARY KEY(folder,file)); INSERT INTO games VALUES('PlayStation','A.cue','Alpha',0,NULL); INSERT INTO settings VALUES('fav.PS1\tA.cue','1');").unwrap();
        let o = offer(&v, "PS1", "PlayStation", "A.cue", false).unwrap();
        assert!(o.makes.contains(&Make::Chd), "{o:?}");
        let c = compress(&v, "PS1", "PlayStation", "A.cue", Make::Chd, Preset::Handheld, &|_, _| {}, &AtomicBool::new(false)).unwrap();
        assert_eq!((c.new_file.as_str(), c.failed), ("A.chd", 0), "{c:?}");
        assert!(ps.join("A.chd").is_file() && !ps.join("A.cue").exists() && !ps.join("A.bin").exists());
        assert!(st.join("A.chd.1.state").is_file() && !st.join("A.cue.1.state").exists());
        assert_eq!(std::fs::read_to_string(v.join("Collections/X.txt")).unwrap(), "/Roms/PlayStation/A.chd\n");
        let (file, title): (String, String) = lib.query_row("SELECT file, title FROM games", [], |r| Ok((r.get(0)?, r.get(1)?))).unwrap();
        assert_eq!((file.as_str(), title.as_str()), ("A.chd", "Alpha"));
        assert!(lib.query_row("SELECT 1 FROM settings WHERE key='fav.PS1\tA.chd'", [], |_| Ok(())).is_ok());
        // a .chd isn't offered a .chd again
        assert!(!offer(&v, "PS1", "PlayStation", "A.chd", false).unwrap().makes.contains(&Make::Chd));
        let _ = std::fs::remove_dir_all(&v);
    }

    #[test]
    fn a_playlists_discs_and_a_discs_files() {
        let t = std::env::temp_dir().join(format!("zyperos-cardcomp-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&t);
        std::fs::create_dir_all(t.join("FF")).unwrap();
        std::fs::write(t.join("FF/FF.m3u"), "\u{feff}# x\nFF (Disc 1).cue\r\nFF (Disc 2).cue\n").unwrap();
        assert_eq!(discs(&t, "FF/FF.m3u").unwrap(), vec!["FF/FF (Disc 1).cue", "FF/FF (Disc 2).cue"]);
        std::fs::write(t.join("bad.m3u"), "../x.cue\n").unwrap();
        assert!(discs(&t, "bad.m3u").is_err());
        std::fs::write(t.join("A.cue"), "FILE \"A (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n").unwrap();
        std::fs::write(t.join("A (Track 1).bin"), [0u8; 16]).unwrap();
        assert_eq!(disc_files(&t, "A.cue"), vec![t.join("A.cue"), t.join("A (Track 1).bin")]);
        for f in ["Z.sfc", "Z.msu", "Z-1.pcm", "Z-2.pcm", "Y.pcm"] {
            std::fs::write(t.join(f), b"x").unwrap();
        }
        let mut z = disc_files(&t, "Z.sfc");
        z.sort();
        assert_eq!(z, ["Z-1.pcm", "Z-2.pcm", "Z.msu", "Z.sfc"].map(|f| t.join(f)).to_vec());
        let _ = std::fs::remove_dir_all(&t);
    }
}
