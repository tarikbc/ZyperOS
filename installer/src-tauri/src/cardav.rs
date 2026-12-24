//! Audio and Video on the card, for the SD card list: the files in one of
//! its folders (files), and the changes the player stages there, made in one
//! go when Save to Card starts, before anything is copied (apply): renames,
//! moves, new folders and deletes. The parts' folders are audio.rs's
//! (Kind::folder): Music, Menu Music, Audiobooks and Videos at the card's
//! top, all on its one exFAT volume, so a move between them is a rename.
//! A move that would need its files converted is refused here: converting
//! on the card is a job of its own. exFAT has no trash: a delete is final.

use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::audio::{ext_of, hidden, safe, Kind};

/// How deep under a folder its files are listed: audio.rs's DEPTH (an
/// album's discs, a series' seasons) and one more for the folder itself
const DEPTH: usize = 5;

/// One file on the card under a part's folder
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct AvFile {
    /// Its path under the folder asked for, "/" between its parts
    pub name: String,
    pub bytes: u64,
    /// Its length and average bitrate, where they can be read (audio:
    /// audioconv's probe; a video: its whole bitrate from its length, as
    /// audio.rs's track has it)
    pub secs: Option<f64>,
    pub kbps: Option<u32>,
    pub lossless: bool,
    /// Its type, "MP3"
    pub ext: String,
}

fn walk(kind: Kind, dir: &Path, rel: &str, depth: usize, out: &mut Vec<(PathBuf, String)>) -> std::io::Result<()> {
    let mut all: Vec<PathBuf> = std::fs::read_dir(dir)?.map(|e| e.map(|e| e.path())).collect::<std::io::Result<_>>()?;
    all.retain(|p| !hidden(p));
    all.sort_by_key(|p| p.file_name().map(|n| n.to_string_lossy().to_lowercase()));
    for p in all {
        let name = p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
        let r = if rel.is_empty() { name } else { format!("{rel}/{name}") };
        if p.is_dir() {
            if depth < DEPTH {
                walk(kind, &p, &r, depth + 1, out)?;
            }
        } else if ext_of(&p).is_some_and(|e| kind.takes(&e)) {
            out.push((p, r));
        }
    }
    Ok(())
}

/// The files of part `kind` under `folder` (a path under the part's folder;
/// "" for the part's folder itself) on the card at `volume`, each folder
/// below it too
pub fn files(volume: &Path, kind: Kind, folder: &str) -> Result<Vec<AvFile>, String> {
    let parts = safe(folder).ok_or_else(|| format!("{folder} is not a folder in {}.", kind.folder()))?;
    let dir = parts.iter().fold(volume.join(kind.folder()), |p, n| p.join(n));
    let mut found = Vec::new();
    walk(kind, &dir, "", 0, &mut found).map_err(|e| format!("Reading {}: {e}", dir.display()))?;
    Ok(found.into_iter().map(|(p, name)| {
        let ext = ext_of(&p).unwrap_or_default();
        let bytes = std::fs::metadata(&p).map(|m| m.len()).unwrap_or(0);
        let pr = crate::audioconv::probe(&p);
        let (secs, kbps, lossless) = if kind == Kind::Videos {
            let secs = if matches!(ext.as_str(), "mkv" | "webm") { crate::audio::ebml_secs(&p) } else { pr.secs };
            (secs, secs.filter(|s| *s > 0.5).map(|s| (bytes as f64 * 8.0 / s / 1000.0).round() as u32), false)
        } else {
            (pr.secs, pr.kbps, pr.lossless)
        };
        AvFile { name, bytes, secs, kbps, lossless, ext: ext.to_uppercase() }
    }).collect())
}

/// A change to the card's Audio and Video, as the page stages it. Paths are
/// under the part's folder, "/" between their parts
#[derive(Deserialize, Clone, Debug, PartialEq)]
#[serde(tag = "op", rename_all = "lowercase")]
pub enum Op {
    /// `from` renamed `to`, a name in the same folder
    Rename { kind: Kind, from: String, to: String },
    /// `from` in one part moved to `to` (its whole new path) in another, or
    /// in the same part; the folders `to` is in made where missing
    Move { from_kind: Kind, from: String, to_kind: Kind, to: String },
    /// A new folder (the folders it is in made where missing)
    Mkdir { kind: Kind, name: String },
    /// A file, or a folder and everything in it, deleted
    Delete { kind: Kind, path: String },
}

/// How far apply has got, for the page ("card-changes")
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Progress {
    pub done: usize,
    pub all: usize,
    pub what: String,
}

/// What became of one change: what it was, whether it was made, and why not
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Applied {
    pub what: String,
    pub done: bool,
    pub error: Option<String>,
}

impl Op {
    pub fn what(&self) -> String {
        match self {
            Op::Rename { kind, from, to } => format!("Rename “{from}” → “{to}” in {}", kind.folder()),
            Op::Move { from_kind, from, to_kind, to } if from_kind == to_kind => format!("Move “{from}” → “{to}” in {}", from_kind.folder()),
            Op::Move { from_kind, from, to_kind, to } => format!("Move “{from}” in {} → “{to}” in {}", from_kind.folder(), to_kind.folder()),
            Op::Mkdir { kind, name } => format!("New folder “{name}” in {}", kind.folder()),
            Op::Delete { kind, path } => format!("Delete “{path}” from {}", kind.folder()),
        }
    }
}

/// `rel` under part `kind`'s folder on the card: a path of plain names the
/// card takes, never the part's folder itself, never up or out of it
fn at(volume: &Path, kind: Kind, rel: &str) -> Result<PathBuf, String> {
    let parts = safe(rel).filter(|p| !p.is_empty() && p.iter().all(|n| crate::games::card_name(n)))
        .ok_or_else(|| format!("“{rel}” is not a name in {} the card can take.", kind.folder()))?;
    Ok(parts.iter().fold(volume.join(kind.folder()), |p, n| p.join(n)))
}

/// Whether anything is at `p` (a link counts, as what would be overwritten)
fn there(p: &Path) -> bool {
    std::fs::symlink_metadata(p).is_ok()
}

/// `to` is `from` under another case of its name (exFAT finds names
/// case-blind: "song.mp3" renamed "Song.mp3" is there already, as itself)
fn same_entry(from: &Path, to: &Path) -> bool {
    from.parent() == to.parent()
        && from.file_name().map(|n| n.to_string_lossy().to_lowercase()) == to.file_name().map(|n| n.to_string_lossy().to_lowercase())
}

/// Every file under `p` (or `p`, a file) with its path under `p` ("" for `p`)
fn tree(p: &Path, rel: &str, out: &mut Vec<(PathBuf, String)>) -> std::io::Result<()> {
    if std::fs::symlink_metadata(p)?.is_dir() {
        for e in std::fs::read_dir(p)? {
            let e = e?;
            let n = e.file_name().to_string_lossy().into_owned();
            tree(&e.path(), &if rel.is_empty() { n } else { format!("{rel}/{n}") }, out)?;
        }
    } else {
        out.push((p.to_path_buf(), rel.to_string()));
    }
    Ok(())
}

/// Whether `from` (a file or a folder) plays as part `to_kind` at `to`:
/// each file `from_kind` takes must be one `to_kind` takes and plays there
/// as it is (audio.rs's wont_play: Menu Music's formats and depth); other
/// files (a cover) go along
fn fits(from_kind: Kind, from: &Path, to_kind: Kind, to: &str) -> Result<(), String> {
    let mut all = Vec::new();
    tree(from, "", &mut all).map_err(|e| format!("Reading {}: {e}", from.display()))?;
    for (p, rel) in all {
        let Some(ext) = ext_of(&p) else { continue };
        if !from_kind.takes(&ext) && !to_kind.takes(&ext) {
            continue;
        }
        let name = p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
        if !to_kind.takes(&ext) {
            return Err(format!("{} does not take {name}.", to_kind.folder()));
        }
        let dest = if rel.is_empty() { to.to_string() } else { format!("{to}/{rel}") };
        if let Some(why) = to_kind.wont_play(&ext, dest.matches('/').count()) {
            return Err(format!("{name} cannot move as it is: {why}"));
        }
    }
    Ok(())
}

fn one(volume: &Path, op: &Op) -> Result<(), String> {
    let io = |what: &str, p: &Path, e: std::io::Error| format!("{what} {}: {e}", p.display());
    match op {
        Op::Rename { kind, from, to } => {
            let src = at(volume, *kind, from)?;
            if !there(&src) {
                return Err(format!("“{from}” is not in {} anymore.", kind.folder()));
            }
            if to.contains('/') || !crate::games::card_name(to) {
                return Err(format!("The card cannot take the name “{to}”."));
            }
            let dst = src.with_file_name(to);
            if dst == src {
                return Err(format!("“{to}” is its name already."));
            }
            // a file keeps its type: what plays where is by it
            let (was, now) = (ext_of(&src), ext_of(&dst));
            if src.is_file() && was != now {
                return Err(format!("“{to}” is not a .{} file: a file keeps its type.", was.unwrap_or_default()));
            }
            if there(&dst) && !same_entry(&src, &dst) {
                return Err(format!("“{to}” is there already."));
            }
            std::fs::rename(&src, &dst).map_err(|e| io("Renaming", &src, e))
        }
        Op::Move { from_kind, from, to_kind, to } => {
            let src = at(volume, *from_kind, from)?;
            let dst = at(volume, *to_kind, to)?;
            if !there(&src) {
                return Err(format!("“{from}” is not in {} anymore.", from_kind.folder()));
            }
            if dst.starts_with(&src) {
                return Err(format!("“{from}” cannot go inside itself."));
            }
            if there(&dst) && !same_entry(&src, &dst) {
                return Err(format!("“{to}” is in {} already.", to_kind.folder()));
            }
            fits(*from_kind, &src, *to_kind, to)?;
            if let Some(dir) = dst.parent() {
                std::fs::create_dir_all(dir).map_err(|e| io("Making", dir, e))?;
            }
            std::fs::rename(&src, &dst).map_err(|e| io("Moving", &src, e))
        }
        Op::Mkdir { kind, name } => {
            let p = at(volume, *kind, name)?;
            if there(&p) {
                return Err(format!("“{name}” is in {} already.", kind.folder()));
            }
            if let Some(dir) = p.parent() {
                std::fs::create_dir_all(dir).map_err(|e| io("Making", dir, e))?;
            }
            std::fs::create_dir(&p).map_err(|e| io("Making", &p, e))
        }
        Op::Delete { kind, path } => {
            let p = at(volume, *kind, path)?;
            let m = std::fs::symlink_metadata(&p).map_err(|_| format!("“{path}” is not in {} anymore.", kind.folder()))?;
            let r = if m.is_dir() { crate::unlink::tree(&p) } else { crate::unlink::file(&p) };
            r.map_err(|e| io("Deleting", &p, e))
        }
    }
}

/// `ops` made on the card at `volume`, in order, each checked first (a name
/// already there is never overwritten). The first that can't be made stops
/// the rest, as each may build on the one before (a move into a new
/// folder); they're returned as not done. Then the card is told to write
/// out what it holds. `progress`: after each
pub fn apply(volume: &Path, ops: &[Op], progress: &mut dyn FnMut(Progress)) -> Vec<Applied> {
    let all = ops.len();
    let mut out = Vec::with_capacity(all);
    let mut failed = false;
    progress(Progress { done: 0, all, what: ops.first().map(Op::what).unwrap_or_default() });
    for (i, op) in ops.iter().enumerate() {
        let what = op.what();
        let r = if failed { Err("Not done: a change before it could not be made.".to_string()) } else { one(volume, op) };
        failed |= r.is_err();
        out.push(Applied { what: what.clone(), done: r.is_ok(), error: r.err() });
        progress(Progress { done: i + 1, all, what });
    }
    if out.iter().any(|a| a.done) {
        if let Err(e) = crate::games::written_out(volume) {
            // the changes are made; the card not told to write them out is
            // said on the last one made
            if let Some(a) = out.iter_mut().rev().find(|a| a.done) {
                a.error = Some(format!("Made, but the card could not be told to write it out: {e}"));
            }
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs::{create_dir_all, read_to_string, write};

    fn card(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-cardav-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        create_dir_all(d.join("Music/Album/Disc 1")).unwrap();
        create_dir_all(d.join("Menu Music")).unwrap();
        create_dir_all(d.join("Videos")).unwrap();
        write(d.join("Music/Album/Disc 1/01 A.mp3"), "aaa").unwrap();
        write(d.join("Music/Album/cover.jpg"), "jpg").unwrap();
        write(d.join("Music/Album/02 B.flac"), "bb").unwrap();
        write(d.join("Music/Loose.mp3"), "l").unwrap();
        write(d.join("Music/.hidden.mp3"), "h").unwrap();
        write(d.join("Videos/Film.mkv"), "film").unwrap();
        d
    }

    fn run(d: &Path, ops: &[Op]) -> (Vec<Applied>, Vec<Progress>) {
        let mut seen = Vec::new();
        let r = apply(d, ops, &mut |p| seen.push(p));
        (r, seen)
    }

    #[test]
    fn a_folders_files_listed_with_their_paths() {
        let d = card("files");
        let f = files(&d, Kind::Music, "Album").unwrap();
        let names: Vec<(&str, u64, &str)> = f.iter().map(|f| (f.name.as_str(), f.bytes, f.ext.as_str())).collect();
        assert_eq!(names, [("02 B.flac", 2, "FLAC"), ("Disc 1/01 A.mp3", 3, "MP3")]);
        assert_eq!(files(&d, Kind::Music, "").unwrap().len(), 3, "the part's folder, hidden files left out");
        assert!(files(&d, Kind::Music, "../Videos").is_err());
        assert!(files(&d, Kind::Music, "Nothing").is_err());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn renames_never_overwrite() {
        let d = card("rename");
        let (r, p) = run(&d, &[Op::Rename { kind: Kind::Music, from: "Loose.mp3".into(), to: "Single.mp3".into() }]);
        assert!(r[0].done, "{r:?}");
        assert!(d.join("Music/Single.mp3").is_file() && !d.join("Music/Loose.mp3").exists());
        assert_eq!(p.last(), Some(&Progress { done: 1, all: 1, what: "Rename “Loose.mp3” → “Single.mp3” in Music".into() }));
        // onto a name there: refused, nothing changed
        write(d.join("Music/Other.mp3"), "o").unwrap();
        let (r, _) = run(&d, &[Op::Rename { kind: Kind::Music, from: "Single.mp3".into(), to: "Other.mp3".into() }]);
        assert_eq!(r[0].error.as_deref(), Some("“Other.mp3” is there already."));
        assert_eq!(read_to_string(d.join("Music/Other.mp3")).unwrap(), "o");
        // only its case changed: allowed (the same entry on exFAT)
        let (r, _) = run(&d, &[Op::Rename { kind: Kind::Music, from: "Single.mp3".into(), to: "single.mp3".into() }]);
        assert!(r[0].done, "{r:?}");
        // a folder, and names the card can't take
        let (r, _) = run(&d, &[Op::Rename { kind: Kind::Music, from: "Album".into(), to: "Record".into() }]);
        assert!(r[0].done && d.join("Music/Record/Disc 1/01 A.mp3").is_file());
        let (r, _) = run(&d, &[Op::Rename { kind: Kind::Music, from: "Record".into(), to: "a/b".into() }]);
        assert!(!r[0].done);
        let (r, _) = run(&d, &[Op::Rename { kind: Kind::Music, from: "../Videos/Film.mkv".into(), to: "x.mkv".into() }]);
        assert!(!r[0].done && d.join("Videos/Film.mkv").is_file());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn moves_are_renames_and_fit_where_they_go() {
        let d = card("move");
        // an album to Audiobooks: made where it's missing, its cover along
        let (r, _) = run(&d, &[Op::Move { from_kind: Kind::Music, from: "Album".into(), to_kind: Kind::Books, to: "Album".into() }]);
        assert!(r[0].done, "{r:?}");
        assert!(d.join("Audiobooks/Album/Disc 1/01 A.mp3").is_file() && d.join("Audiobooks/Album/cover.jpg").is_file());
        assert!(!d.join("Music/Album").exists());
        // into a folder of the same part
        let (r, _) = run(&d, &[Op::Move { from_kind: Kind::Music, from: "Loose.mp3".into(), to_kind: Kind::Music, to: "Singles/Loose.mp3".into() }]);
        assert!(r[0].done && d.join("Music/Singles/Loose.mp3").is_file());
        // a FLAC into Menu Music would need converting: refused here
        let (r, _) = run(&d, &[Op::Move { from_kind: Kind::Books, from: "Album/02 B.flac".into(), to_kind: Kind::Menu, to: "02 B.flac".into() }]);
        assert!(r[0].error.as_deref().is_some_and(|e| e.contains("Menu Music plays MP3 and Ogg")), "{r:?}");
        assert!(d.join("Audiobooks/Album/02 B.flac").is_file());
        // an MP3 too deep for Menu Music
        let (r, _) = run(&d, &[Op::Move { from_kind: Kind::Music, from: "Singles/Loose.mp3".into(), to_kind: Kind::Menu, to: "a/b/c/Loose.mp3".into() }]);
        assert!(!r[0].done);
        // a video into Music: not one of its files
        let (r, _) = run(&d, &[Op::Move { from_kind: Kind::Videos, from: "Film.mkv".into(), to_kind: Kind::Music, to: "Film.mkv".into() }]);
        assert_eq!(r[0].error.as_deref(), Some("Music does not take Film.mkv."));
        // onto a name there, and into itself
        write(d.join("Music/Taken.mp3"), "t").unwrap();
        let (r, _) = run(&d, &[Op::Move { from_kind: Kind::Music, from: "Singles/Loose.mp3".into(), to_kind: Kind::Music, to: "Taken.mp3".into() }]);
        assert!(!r[0].done && read_to_string(d.join("Music/Taken.mp3")).unwrap() == "t");
        let (r, _) = run(&d, &[Op::Move { from_kind: Kind::Music, from: "Singles".into(), to_kind: Kind::Music, to: "Singles/In".into() }]);
        assert!(!r[0].done);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn new_folders_and_deletes_in_order_stopping_at_the_first_that_fails() {
        let d = card("mkdir");
        let ops = [
            Op::Mkdir { kind: Kind::Music, name: "New".into() },
            Op::Move { from_kind: Kind::Music, from: "Loose.mp3".into(), to_kind: Kind::Music, to: "New/Loose.mp3".into() },
            Op::Delete { kind: Kind::Music, path: "Album".into() },
            Op::Mkdir { kind: Kind::Music, name: "New".into() },
            Op::Delete { kind: Kind::Videos, path: "Film.mkv".into() },
        ];
        let (r, p) = run(&d, &ops);
        assert_eq!(r.iter().map(|a| a.done).collect::<Vec<_>>(), [true, true, true, false, false]);
        assert_eq!(r[3].error.as_deref(), Some("“New” is in Music already."));
        assert!(r[4].error.as_deref().is_some_and(|e| e.starts_with("Not done")));
        assert!(d.join("Music/New/Loose.mp3").is_file() && !d.join("Music/Album").exists());
        assert!(d.join("Videos/Film.mkv").is_file(), "not made after the one that failed");
        assert_eq!(p.iter().map(|p| p.done).collect::<Vec<_>>(), [0, 1, 2, 3, 4, 5]);
        assert!(p.iter().all(|p| p.all == 5));
        // a delete of what isn't there, and of the part's own folder
        let (r, _) = run(&d, &[Op::Delete { kind: Kind::Music, path: "Gone.mp3".into() }]);
        assert!(!r[0].done);
        let (r, _) = run(&d, &[Op::Delete { kind: Kind::Music, path: "".into() }]);
        assert!(!r[0].done && d.join("Music").is_dir());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn ops_read_as_the_page_sends_them() {
        let ops: Vec<Op> = serde_json::from_str(r#"[
            {"op":"rename","kind":"music","from":"A","to":"B"},
            {"op":"move","from_kind":"music","from":"B","to_kind":"books","to":"B"},
            {"op":"mkdir","kind":"videos","name":"Shows"},
            {"op":"delete","kind":"menu","path":"x.mp3"}
        ]"#).unwrap();
        assert_eq!(ops[1], Op::Move { from_kind: Kind::Music, from: "B".into(), to_kind: Kind::Books, to: "B".into() });
        assert_eq!(ops.len(), 4);
    }
}
