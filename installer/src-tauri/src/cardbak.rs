//! A card's game copied to the computer: the files its info sheet lists
//! (cardinfo.rs) — the game, its box art and video, its achievement list
//! and badges, its saves and states — into a folder of the game's own that
//! holds each at its path on the card, so the folder's contents copied
//! onto a card put them back. Each file is copied through a .part and
//! takes its name once its size is checked.

use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};

use serde::{Deserialize, Serialize};

/// What to copy, as the sheet offers it
#[derive(Deserialize, Debug, Clone, Copy)]
pub struct What {
    pub game: bool,
    pub art: bool,
    pub video: bool,
    pub cheevos: bool,
    pub saves: bool,
}

/// The game's files to copy, by their paths below the card
pub fn paths(volume: &Path, info: &crate::cardinfo::Info, folder: &str, name: &str, w: What) -> Vec<String> {
    let roms = format!("Roms/{folder}");
    let mut out = Vec::new();
    if w.game {
        out.extend(info.files.iter().filter(|f| f.bytes.is_some()).map(|f| format!("{roms}/{}", f.name)));
    }
    // where the handheld finds them: its own .media, or a scraped list's
    if w.art {
        out.extend(info.art_at.clone());
    }
    if w.video {
        out.extend(info.video_at.clone());
    }
    if w.cheevos {
        for p in [format!("{roms}/.cheevos/{name}.set"), format!("{roms}/.cheevos/badges/{name}.pack")] {
            if volume.join(&p).is_file() {
                out.push(p);
            }
        }
    }
    if w.saves {
        out.extend(info.saves.iter().map(|s| s.path.clone()));
    }
    out
}

/// A folder of the game's own in `dest`: its name, or with " 2", " 3"... for
/// one there already
fn fresh_dir(dest: &Path, name: &str) -> Result<PathBuf, String> {
    std::fs::create_dir_all(dest).map_err(|e| format!("{}: {e}", dest.display()))?;
    for n in 1.. {
        let d = if n == 1 { dest.join(name) } else { dest.join(format!("{name} {n}")) };
        match std::fs::create_dir(&d) {
            Ok(()) => return Ok(d),
            Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => continue,
            Err(e) => return Err(format!("{}: {e}", d.display())),
        }
    }
    unreachable!()
}

#[derive(Serialize, Debug)]
pub struct Backed {
    pub dir: String,
    pub files: usize,
    pub bytes: u64,
}

/// `rels` copied from the card at `volume` into a new folder for `name` in
/// `dest`; `progress` told the bytes done and in all. Stopped or failed,
/// the folder it made goes again
pub fn backup(volume: &Path, rels: &[String], dest: &Path, name: &str, progress: &dyn Fn(u64, u64), stop: &AtomicBool) -> Result<Backed, String> {
    if rels.is_empty() {
        return Err("Nothing is selected to copy.".into());
    }
    if rels.iter().any(|r| r.split('/').any(|p| p.is_empty() || p == "." || p == "..")) || name.contains(['/', '\\']) {
        return Err("Not a game's file.".into());
    }
    let total: u64 = rels.iter().map(|r| std::fs::metadata(volume.join(r)).map(|m| m.len()).unwrap_or(0)).sum();
    let dir = fresh_dir(dest, name)?;
    let run = || -> Result<u64, String> {
        let mut done = 0u64;
        let mut buf = vec![0u8; 1 << 20];
        for r in rels {
            let from = volume.join(r);
            let to = dir.join(r);
            std::fs::create_dir_all(to.parent().unwrap()).map_err(|e| e.to_string())?;
            let part = PathBuf::from(format!("{}.part", to.display()));
            let mut i = std::fs::File::open(&from).map_err(|e| format!("{r}: {e}"))?;
            let want = i.metadata().map_err(|e| e.to_string())?.len();
            let mut o = std::fs::File::create(&part).map_err(|e| format!("{}: {e}", part.display()))?;
            let mut got = 0u64;
            loop {
                if stop.load(Ordering::Relaxed) {
                    return Err("Stopped.".into());
                }
                let n = i.read(&mut buf).map_err(|e| format!("{r}: {e}"))?;
                if n == 0 {
                    break;
                }
                o.write_all(&buf[..n]).map_err(|e| format!("{}: {e}", to.display()))?;
                got += n as u64;
                done += n as u64;
                progress(done, total);
            }
            o.sync_all().map_err(|e| e.to_string())?;
            drop(o);
            if got != want {
                return Err(format!("{r}: read {got} bytes of {want}."));
            }
            std::fs::rename(&part, &to).map_err(|e| e.to_string())?;
        }
        Ok(done)
    };
    match run() {
        Ok(bytes) => Ok(Backed { dir: dir.to_string_lossy().into_owned(), files: rels.len(), bytes }),
        Err(e) => {
            let _ = std::fs::remove_dir_all(&dir);
            Err(e)
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_game_copied_at_its_card_paths() {
        let t = std::env::temp_dir().join(format!("zyperos-cardbak-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&t);
        let v = t.join("card");
        for (p, b) in [("Roms/GB/A.gb", &b"game"[..]), ("Roms/GB/.media/A.png", b"png"), ("Saves/A.sav", b"save")] {
            std::fs::create_dir_all(v.join(p).parent().unwrap()).unwrap();
            std::fs::write(v.join(p), b).unwrap();
        }
        let rels: Vec<String> = ["Roms/GB/A.gb", "Roms/GB/.media/A.png", "Saves/A.sav"].map(String::from).to_vec();
        let last = std::sync::Mutex::new((0, 0));
        let b = backup(&v, &rels, &t.join("out"), "A", &|d, n| *last.lock().unwrap() = (d, n), &AtomicBool::new(false)).unwrap();
        assert_eq!((b.files, b.bytes, *last.lock().unwrap()), (3, 11, (11, 11)));
        assert_eq!(std::fs::read(t.join("out/A/Saves/A.sav")).unwrap(), b"save");
        assert!(t.join("out/A/Roms/GB/.media/A.png").is_file());
        // a second one beside it; a stopped one leaves nothing
        assert!(backup(&v, &rels, &t.join("out"), "A", &|_, _| {}, &AtomicBool::new(false)).unwrap().dir.ends_with("A 2"));
        assert_eq!(backup(&v, &rels, &t.join("out"), "A", &|_, _| {}, &AtomicBool::new(true)).unwrap_err(), "Stopped.");
        assert!(!t.join("out/A 3").exists());
        assert!(backup(&v, &["../x".into()], &t.join("out"), "A", &|_, _| {}, &AtomicBool::new(false)).is_err());
        let _ = std::fs::remove_dir_all(&t);
    }
}
