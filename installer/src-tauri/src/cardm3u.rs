//! Make .m3u on the card: a game's discs, each a game of its own on the
//! shelf, made one game as the copy lays a multi-disc game out (games.rs's
//! place and hidden_set, Beehive's layout): the discs moved into a hidden
//! folder named after the game, and "<name>.m3u" beside it listing
//! ".<name>/<disc>" for each, in order. Moves on the card's one volume are
//! renames. Nothing already there is overwritten; a move or the playlist's
//! write that fails puts back what was moved.

use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::cardgames::{self, CardGame};
use crate::games::{card_name, SHELVES};

/// What Make .m3u did: the playlist's path in Roms/<folder>, its text, and
/// how many files went into the hidden folder
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Made {
    pub m3u: String,
    pub text: String,
    pub moved: usize,
}

fn parent(rel: &str) -> &str {
    rel.rfind('/').map_or("", |i| &rel[..i])
}

fn under(dir: &str, rel: &str) -> String {
    if dir.is_empty() { rel.to_string() } else { rel[dir.len() + 1..].to_string() }
}

fn join(root: &Path, rel: &str) -> PathBuf {
    rel.split('/').filter(|p| !p.is_empty()).fold(root.to_path_buf(), |p, n| p.join(n))
}

/// The moves done so far put back, last first, and the folders made for
/// them taken away (each empty again once its files are back)
fn undo(done: &[(PathBuf, PathBuf)], made: &[PathBuf]) -> Result<(), String> {
    let mut first_err = None;
    for (from, to) in done.iter().rev() {
        if let Err(e) = std::fs::rename(to, from) {
            first_err.get_or_insert(format!("{} could not be put back from {}: {e}", from.display(), to.display()));
        }
    }
    for d in made.iter().rev() {
        if let Err(e) = crate::unlink::dir(d) {
            first_err.get_or_insert(format!("{} could not be taken away: {e}", d.display()));
        }
    }
    first_err.map_or(Ok(()), Err)
}

/// Discs `discs` (their launch files in Roms/<the shelf's folder>, in disc
/// order) of shelf `system` (its tag or its folder) on the card at
/// `volume` made one game named `name`. The discs are games the shelf
/// lists, in one folder of games; the playlist goes in that folder (the
/// shelf's own at the top)
pub fn make(volume: &Path, system: &str, name: &str, discs: &[String]) -> Result<Made, String> {
    let shelf = SHELVES.iter().find(|s| s.tag == system || s.folder == system).ok_or_else(|| format!("{system} is not a system the card has."))?;
    if !shelf.exts.contains(&"m3u") {
        return Err(format!("{} does not take .m3u.", shelf.folder));
    }
    let name = name.trim();
    if name.is_empty() || name.starts_with('.') || !card_name(&format!(".{name}")) || !card_name(&format!("{name}.m3u")) {
        return Err(format!("The card cannot take the name “{name}”."));
    }
    if discs.is_empty() {
        return Err("No discs chosen.".into());
    }
    let root = volume.join("Roms").join(shelf.folder);
    let games = cardgames::shelf(volume, shelf.tag, shelf.folder, shelf.exts);
    let mut picked: Vec<&CardGame> = Vec::new();
    for d in discs {
        let g = games.iter().find(|g| g.file == *d).ok_or_else(|| format!("{d} is not a game on the card."))?;
        if g.file.to_lowercase().ends_with(".m3u") {
            return Err(format!("{d} is an .m3u already."));
        }
        if picked.iter().any(|p| p.file == g.file) {
            return Err(format!("{d} is chosen twice."));
        }
        picked.push(g);
    }
    // the folder of games each disc is kept in (CardGame::dir): one for all
    let base = |g: &CardGame| g.file[..g.dir()].to_string();
    let dir = base(picked[0]);
    if picked.iter().any(|g| base(g) != dir) {
        return Err("The discs are in different folders.".into());
    }
    let hidden_rel = if dir.is_empty() { format!(".{name}") } else { format!("{dir}/.{name}") };
    let m3u_rel = if dir.is_empty() { format!("{name}.m3u") } else { format!("{dir}/{name}.m3u") };
    let hidden = join(&root, &hidden_rel);
    for (p, what) in [(&hidden, &hidden_rel), (&join(&root, &m3u_rel), &m3u_rel)] {
        if std::fs::symlink_metadata(p).is_ok() {
            return Err(format!("{what} is on the card already."));
        }
    }
    // each disc's moves: a game that is a folder of its own goes as its
    // folder; any other as its files (its sheet's tracks, its side files).
    // Each disc's line: its launch file in the hidden folder
    let mut moves: Vec<(PathBuf, String)> = Vec::new();
    let mut lines = String::new();
    let mut seen = std::collections::HashSet::new();
    for g in &picked {
        lines.push_str(&format!(".{name}/{}\n", under(&dir, &g.file)));
        let parts: Vec<String> = if g.own {
            vec![parent(&g.file).to_string()]
        } else {
            let parts = cardgames::game_parts(&root, &g.file, &g.name, false);
            if let Some(gone) = parts.iter().find(|p| p.bytes.is_none()) {
                return Err(format!("{} names {}, which is not on the card.", g.file, gone.name));
            }
            parts.into_iter().map(|p| p.name).collect()
        };
        for p in parts {
            // (two discs' sheets naming one file: it moves once)
            if seen.insert(p.to_lowercase()) {
                moves.push((join(&root, &p), under(&dir, &p)));
            }
        }
    }
    // make the folders, move, write the playlist; any failure puts it back
    let mut made: Vec<PathBuf> = Vec::new();
    let mut done: Vec<(PathBuf, PathBuf)> = Vec::new();
    let result = (|| -> Result<(), String> {
        std::fs::create_dir(&hidden).map_err(|e| format!("Making {}: {e}", hidden.display()))?;
        made.push(hidden.clone());
        for (from, rel) in &moves {
            let to = join(&hidden, rel);
            let mut need = Vec::new();
            let mut at = to.parent();
            while let Some(d) = at.filter(|d| *d != hidden && !d.exists()) {
                need.push(d.to_path_buf());
                at = d.parent();
            }
            for d in need.into_iter().rev() {
                std::fs::create_dir(&d).map_err(|e| format!("Making {}: {e}", d.display()))?;
                made.push(d);
            }
            if std::fs::symlink_metadata(&to).is_ok() {
                return Err(format!("{} is there already.", to.display()));
            }
            std::fs::rename(from, &to).map_err(|e| format!("Moving {}: {e}", from.display()))?;
            done.push((from.clone(), to));
        }
        let at = join(&root, parent(&m3u_rel));
        crate::games::put_many(&[(at, format!("{name}.m3u"), lines.as_bytes())], &mut |_| {}, &|| false, true)?;
        crate::games::written_out(&root).map_err(|e| format!("The card could not be told to write it out: {e}"))
    })();
    if let Err(why) = result {
        return Err(match undo(&done, &made) {
            Ok(()) => why,
            Err(also) => format!("{why} And: {also}"),
        });
    }
    Ok(Made { m3u: m3u_rel, text: lines, moved: done.len() })
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs::{create_dir_all, read_to_string, write};

    fn card(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-cardm3u-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        create_dir_all(d.join("Roms/PlayStation")).unwrap();
        d
    }

    fn put(d: &Path, rel: &str, body: &str) {
        let p = d.join(rel);
        create_dir_all(p.parent().unwrap()).unwrap();
        write(p, body).unwrap();
    }

    #[test]
    fn discs_go_in_the_hidden_folder_as_the_copy_lays_them_out() {
        let d = card("layout");
        put(&d, "Roms/PlayStation/FF (Disc 1).cue", "FILE \"FF (Disc 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n");
        put(&d, "Roms/PlayStation/FF (Disc 1).bin", "one");
        put(&d, "Roms/PlayStation/FF (Disc 2).chd", "two");
        put(&d, "Roms/PlayStation/Other.chd", "x");
        let m = make(&d, "PS1", "FF", &["FF (Disc 1).cue".into(), "FF (Disc 2).chd".into()]).unwrap();
        // the text games.rs's place writes for the same discs
        assert_eq!(m, Made { m3u: "FF.m3u".into(), text: ".FF/FF (Disc 1).cue\n.FF/FF (Disc 2).chd\n".into(), moved: 3 });
        let shelf = d.join("Roms/PlayStation");
        assert_eq!(read_to_string(shelf.join("FF.m3u")).unwrap(), m.text);
        for f in ["FF (Disc 1).cue", "FF (Disc 1).bin", "FF (Disc 2).chd"] {
            assert!(shelf.join(".FF").join(f).is_file() && !shelf.join(f).exists(), "{f}");
        }
        // the shelf lists it once, two discs, and nothing's missing
        let games = cardgames::shelf(&d, "PS1", "PlayStation", crate::games::shelf_of("PS1").unwrap().exts);
        let ff = games.iter().find(|g| g.file == "FF.m3u").unwrap();
        assert_eq!(ff.discs, 2);
        assert_eq!(games.len(), 2);
        assert!(crate::cardprob::missing(&d, "PlayStation", "FF.m3u").is_empty());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_disc_in_its_own_folder_moves_with_it_and_by_folder_name() {
        let d = card("own");
        put(&d, "Roms/PlayStation/RPGs/Saga (Disc 1)/Saga (Disc 1).cue", "FILE \"Saga (Disc 1).bin\" BINARY\n");
        put(&d, "Roms/PlayStation/RPGs/Saga (Disc 1)/Saga (Disc 1).bin", "1");
        put(&d, "Roms/PlayStation/RPGs/Saga (Disc 2).chd", "2");
        let games = cardgames::shelf(&d, "PS1", "PlayStation", crate::games::shelf_of("PS1").unwrap().exts);
        let mut files: Vec<&str> = games.iter().map(|g| g.file.as_str()).collect();
        files.sort();
        assert_eq!(files, ["RPGs/Saga (Disc 1)/Saga (Disc 1).cue", "RPGs/Saga (Disc 2).chd"]);
        let m = make(&d, "PlayStation", "Saga", &["RPGs/Saga (Disc 1)/Saga (Disc 1).cue".into(), "RPGs/Saga (Disc 2).chd".into()]).unwrap();
        assert_eq!(m.m3u, "RPGs/Saga.m3u");
        assert_eq!(m.text, ".Saga/Saga (Disc 1)/Saga (Disc 1).cue\n.Saga/Saga (Disc 2).chd\n");
        let shelf = d.join("Roms/PlayStation/RPGs");
        assert!(shelf.join(".Saga/Saga (Disc 1)/Saga (Disc 1).bin").is_file());
        assert!(!shelf.join("Saga (Disc 1)").exists());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn nothing_is_overwritten_or_half_done() {
        let d = card("refused");
        put(&d, "Roms/PlayStation/A (Disc 1).chd", "1");
        put(&d, "Roms/PlayStation/A (Disc 2).chd", "2");
        put(&d, "Roms/PlayStation/A.m3u", "#EXTM3U\n");
        put(&d, "Roms/PlayStation/B (Disc 1).cue", "FILE \"B (Disc 1).bin\" BINARY\n");
        put(&d, "Roms/PlayStation/Sub/C.chd", "c");
        let two = || vec!["A (Disc 1).chd".to_string(), "A (Disc 2).chd".to_string()];
        assert_eq!(make(&d, "PS1", "A", &two()).unwrap_err(), "A.m3u is on the card already.");
        assert!(make(&d, "PS1", "A/B", &two()).is_err());
        assert!(make(&d, "PS1", "A2", &["A (Disc 1).chd".into(), "A (Disc 1).chd".into()]).is_err(), "twice");
        assert!(make(&d, "PS1", "A2", &["Nope.chd".into()]).is_err());
        assert!(make(&d, "GB", "A2", &two()).is_err(), "no .m3u on that shelf");
        assert_eq!(make(&d, "PS1", "A2", &["A (Disc 1).chd".into(), "Sub/C.chd".into()]).unwrap_err(), "The discs are in different folders.");
        // a sheet naming a track that isn't there: refused before anything moves
        assert!(make(&d, "PS1", "AB", &["A (Disc 1).chd".into(), "B (Disc 1).cue".into()]).unwrap_err().contains("is not on the card"));
        assert!(d.join("Roms/PlayStation/A (Disc 1).chd").is_file());
        assert!(!d.join("Roms/PlayStation/.AB").exists() && !d.join("Roms/PlayStation/.A2").exists());
        std::fs::remove_dir_all(&d).unwrap();
    }
}
