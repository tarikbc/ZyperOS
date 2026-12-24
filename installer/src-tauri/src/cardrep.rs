//! Replace a card's game's file with one from the computer, the game's
//! name kept: the file chosen (with what its sheet names: a .cue's tracks)
//! copied to the card through .part files and checked (a .chd's or .hive's
//! every hash, as Compress checks), then the old files go as Delete takes a
//! game's own, the new ones take their names, and where the launch file's
//! extension changed what the handheld keeps by it follows, as Compress
//! moves it. Its saves, states, box art and video stay linked by its name.

use std::path::{Path, PathBuf};
use std::sync::atomic::AtomicBool;

use serde::Serialize;

use crate::carddel::{self, Card, Other};

fn ext_of(p: &str) -> String {
    let b = p.rsplit(['/', '\\']).next().unwrap_or(p);
    b.rfind('.').filter(|&i| i > 0).map(|i| b[i + 1..].to_ascii_lowercase()).unwrap_or_default()
}

/// What Replace would do
#[derive(Serialize, Debug)]
pub struct Preview {
    /// The new launch path under Roms/<folder>
    pub new_file: String,
    /// The files it copies, by their new paths there, and their sizes
    pub files: Vec<(String, u64)>,
    pub bytes: u64,
    pub old_bytes: u64,
}

struct Job {
    preview: Preview,
    /// Each file's source on the computer, in `preview.files`' order
    from: Vec<PathBuf>,
    old: carddel::Plan,
    hooked: bool,
    name: String,
}

fn job(volume: &Path, tag: &str, folder: &str, file: &str, picked: &Path) -> Result<Job, String> {
    let shelf = crate::games::SHELVES.iter().find(|s| s.tag == tag && s.folder == folder).ok_or("Not a shelf this installer knows.")?;
    let all = crate::cardgames::list(volume);
    let me = all.iter().find(|g| g.tag == tag && g.folder == folder && g.file == file).ok_or("That game is not on the card anymore.")?;
    if ext_of(file) == "m3u" {
        return Err("A game of several discs cannot be replaced here.".into());
    }
    let pname = picked.file_name().map(|n| n.to_string_lossy().into_owned()).ok_or("Not a file.")?;
    let ext = ext_of(&pname);
    if ext == "m3u" {
        return Err("Choose a disc or game file, not a playlist.".into());
    }
    if !shelf.exts.contains(&ext.as_str()) {
        return Err(format!("The {} shelf does not take .{ext} files.", shelf.folder));
    }
    if !picked.is_file() {
        return Err(format!("{pname} is not a file."));
    }
    // its sheet's files, beside it: kept by their own names
    let pdir = picked.parent().ok_or("Not a file.")?;
    let mut rels: Vec<String> = Vec::new();
    if crate::cardgames::sheet_is(&pname) {
        let mut names = Vec::new();
        if crate::cardgames::sheet_read(pdir, &pname, &mut names, 0) {
            return Err(format!("{pname} names a file outside its folder."));
        }
        rels.extend(names.into_iter().filter(|n| !n.eq_ignore_ascii_case(&pname)));
    }
    for with in crate::cardgames::sheet_sides(&pname) {
        let stem = &pname[..pname.len() - ext.len() - 1];
        let r = format!("{stem}.{with}");
        if pdir.join(&r).is_file() {
            rels.push(r);
        }
    }
    let dir = file.rfind('/').map_or(String::new(), |i| file[..=i].to_string());
    let new_file = format!("{dir}{}.{ext}", me.name);
    let romdir = volume.join("Roms").join(folder);
    let mut files = vec![(new_file.clone(), std::fs::metadata(picked).map(|m| m.len()).unwrap_or(0))];
    let mut from = vec![picked.to_path_buf()];
    for r in &rels {
        let p = pdir.join(r);
        let b = std::fs::metadata(&p).map_err(|_| format!("{r}, which {pname} names, is not there."))?.len();
        files.push((format!("{dir}{r}"), b));
        from.push(p);
    }
    for (rel, _) in &files {
        if rel.split('/').any(|p| p.is_empty() || p == "." || p == "..") || !crate::games::card_name(rel.rsplit('/').next().unwrap_or(rel)) {
            return Err(format!("{rel} is a name the card cannot take."));
        }
    }
    let hooked = crate::games::SHELVES.iter().any(|s| s.folder == folder && s.exts.contains(&"scummvm"));
    let core = crate::games::shelf_core(tag);
    let others: Vec<Other> = all
        .iter()
        .filter(|g| !(g.folder == folder && g.file == file))
        .map(|g| Other { folder: g.folder.to_string(), file: g.file.clone(), name: g.name.clone(), hooked, dir: g.dir() })
        .collect();
    // the old files, each the loose file of its folder, never that folder
    let g = carddel::Game { folder, tag, core: &core, file, name: &me.name, dir: file.rfind('/').unwrap_or(0), hooked };
    let old = carddel::game_files(&Card::of(volume, false), &g, &others).map_err(|r| format!("{r:?}"))?;
    // a new name another file already has, that isn't going
    for (rel, _) in &files {
        let to = romdir.join(rel);
        if std::fs::symlink_metadata(&to).is_ok() && !old.paths.iter().any(|(p, _)| *p == to) {
            return Err(format!("{rel} is on the card already, and is not this game's."));
        }
    }
    let old_bytes = old.paths.iter().map(|(p, _)| std::fs::metadata(p).map(|m| m.len()).unwrap_or(0)).sum();
    let bytes = files.iter().map(|f| f.1).sum();
    Ok(Job { preview: Preview { new_file, files, bytes, old_bytes }, from, old, hooked, name: me.name.clone() })
}

pub fn preview(volume: &Path, tag: &str, folder: &str, file: &str, picked: &Path) -> Result<Preview, String> {
    job(volume, tag, folder, file, picked).map(|j| j.preview)
}

/// What Replace did
#[derive(Serialize, Debug)]
pub struct Replaced {
    pub new_file: String,
    pub bytes: u64,
    pub old_bytes: u64,
    pub rows: usize,
    pub failed: usize,
}

pub fn replace(volume: &Path, tag: &str, folder: &str, file: &str, picked: &Path, progress: &(dyn Fn(f64) + Sync), stop: &AtomicBool) -> Result<Replaced, String> {
    let j = job(volume, tag, folder, file, picked)?;
    let romdir = volume.join("Roms").join(folder);
    let total = j.preview.bytes.max(1) as f64;
    let mut done = 0f64;
    let mut parts: Vec<(PathBuf, PathBuf)> = Vec::new();
    for ((rel, b), src) in j.preview.files.iter().zip(&j.from) {
        let to = romdir.join(rel);
        if let Some(d) = to.parent() {
            let _ = std::fs::create_dir_all(d);
        }
        let base = done;
        if let Err(e) = crate::cardcomp::copy_part(src, &to, &|f| progress((base + f * *b as f64) / total), stop) {
            for (p, _) in &parts {
                let _ = crate::unlink::file(p);
            }
            return Err(if e == "cancelled" { "Stopped. The card is as it was.".into() } else { e });
        }
        done += *b as f64;
        parts.push((PathBuf::from(format!("{}.part", to.display())), to));
    }
    // checked: the old files go, then the new take their names
    let gone = carddel::run(&j.old);
    let mut failed = gone.failed;
    for (p, to) in &parts {
        if std::fs::symlink_metadata(to).is_ok() || std::fs::rename(p, to).is_err() {
            failed += 1;
            let _ = crate::unlink::file(p);
        }
    }
    let new_file = j.preview.new_file.clone();
    let rows = if new_file != file {
        crate::cardcomp::follow_file(volume, &Card::of(volume, false), tag, folder, file, &j.name, &new_file, j.hooked).0
    } else {
        0
    };
    Ok(Replaced { new_file, bytes: j.preview.bytes, old_bytes: j.preview.old_bytes, rows, failed })
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A .sfc replaced by a .smc: the new file takes the game's name, its
    /// save stays, its state follows the new extension; a cue brings its
    /// tracks; a name another game's file has is refused
    #[test]
    fn a_games_file_replaced() {
        let t = std::env::temp_dir().join(format!("zyperos-cardrep-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&t);
        let v = t.join("card");
        let put = |p: &Path, b: &[u8]| {
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, b).unwrap();
        };
        put(&v.join("Roms/SNES/Zelda.sfc"), b"old");
        put(&v.join("Saves/Zelda.srm"), b"save");
        put(&v.join(".userdata/shared/.zyperos/SNES/Zelda.sfc.1.state"), b"st");
        put(&t.join("pc/Zelda (Rev 1).smc"), b"new game");
        let p = preview(&v, "SFC", "SNES", "Zelda.sfc", &t.join("pc/Zelda (Rev 1).smc")).unwrap();
        assert_eq!((p.new_file.as_str(), p.bytes, p.old_bytes), ("Zelda.smc", 8, 3));
        assert!(preview(&v, "SFC", "SNES", "Zelda.sfc", &t.join("pc/nope.iso")).is_err());
        let r = replace(&v, "SFC", "SNES", "Zelda.sfc", &t.join("pc/Zelda (Rev 1).smc"), &|_| {}, &AtomicBool::new(false)).unwrap();
        assert_eq!(r.failed, 0);
        assert_eq!(std::fs::read(v.join("Roms/SNES/Zelda.smc")).unwrap(), b"new game");
        assert!(!v.join("Roms/SNES/Zelda.sfc").exists() && v.join("Saves/Zelda.srm").exists());
        assert!(v.join(".userdata/shared/.zyperos/SNES/Zelda.smc.1.state").exists());

        // a disc: its cue named for the game, its track by its own name
        put(&v.join("Roms/PlayStation/Game.cue"), b"FILE \"Game.bin\" BINARY\n");
        put(&v.join("Roms/PlayStation/Game.bin"), b"oldbin");
        put(&v.join("Roms/PlayStation/Other.cue"), b"FILE \"Other.bin\" BINARY\n");
        put(&v.join("Roms/PlayStation/Other.bin"), b"o");
        put(&t.join("pc/New.cue"), b"FILE \"New (Track 1).bin\" BINARY\n");
        put(&t.join("pc/New (Track 1).bin"), b"newbin");
        let r = replace(&v, "PS1", "PlayStation", "Game.cue", &t.join("pc/New.cue"), &|_| {}, &AtomicBool::new(false)).unwrap();
        assert_eq!((r.new_file.as_str(), r.failed), ("Game.cue", 0));
        assert!(v.join("Roms/PlayStation/New (Track 1).bin").is_file() && !v.join("Roms/PlayStation/Game.bin").exists());
        assert!(v.join("Roms/PlayStation/Other.bin").is_file());
        put(&t.join("pc/x/Other.cue"), b"FILE \"Other.bin\" BINARY\n");
        put(&t.join("pc/x/Other.bin"), b"x");
        assert!(preview(&v, "PS1", "PlayStation", "Game.cue", &t.join("pc/x/Other.cue")).unwrap_err().contains("Other.bin"));
        let _ = std::fs::remove_dir_all(&t);
    }
}
