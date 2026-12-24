//! The same game on the card in another format: its .chd there and a .cue
//! to copy, a .zip there and an .sfc. One game, not two: Skip leaves the
//! card's, Replace puts the new one on and only then takes the old one off,
//! with what the handheld keeps by its file following it (cardcomp.rs).

use std::path::{Path, PathBuf};

use crate::carddel::{self, Card, Other};
use crate::games::{Placed, Shelf};

const DISC: [&str; 14] = ["cue", "chd", "hive", "ccd", "toc", "iso", "mds", "mdf", "cbn", "pbp", "cso", "cdi", "gdi", "m3u"];
/// Floppies and tapes: not the cartridge of the same name
const DISK: [&str; 3] = ["fds", "dsk", "cas"];

/// Whether files of one name ending in `a` and `b` can be one game: an
/// archive or a .hive holds either; a disc's and a cartridge's are two
fn one_game(a: &str, b: &str) -> bool {
    let kind = |e: &str| if DISC.contains(&e) { 0 } else if DISK.contains(&e) { 1 } else { 2 };
    let any = |e: &str| matches!(e, "zip" | "7z" | "hive");
    any(a) || any(b) || kind(a) == kind(b)
}

fn split(name: &str) -> (&str, String) {
    match name.rfind('.') {
        Some(i) if i > 0 => (&name[..i], name[i + 1..].to_ascii_lowercase()),
        _ => (name, String::new()),
    }
}

/// The launch files on the card, under the shelf's folder, that are the
/// game launched by `launch` in another format, or in a folder of its own
pub fn others(shelf: &Shelf, launch: &[String], has: &dyn Fn(&[String]) -> bool) -> Vec<Vec<String>> {
    let Some((last, dir)) = launch.split_last() else { return Vec::new() };
    let (stem, ext) = split(last);
    let mut out = Vec::new();
    for e in shelf.exts.iter().filter(|e| one_game(&ext, e)) {
        let name = format!("{stem}.{e}");
        let loose: Vec<String> = dir.iter().cloned().chain([name.clone()]).collect();
        let own: Vec<String> = dir.iter().cloned().chain([stem.to_string(), name]).collect();
        out.extend([(loose, *e != ext), (own, true)].into_iter().filter(|(p, other)| *other && p != launch && has(p)).map(|(p, _)| p));
    }
    out
}

/// The format every disc of a set is on the card in, where that's another
/// than its own: `discs`, each one's path in the shelf's folder
pub fn set_format(shelf: &Shelf, discs: &[Vec<String>], has: &dyn Fn(&[String]) -> bool) -> Option<&'static str> {
    shelf.exts.iter().copied().filter(|e| *e != "m3u").find(|e| {
        !discs.is_empty() && discs.iter().all(|d| {
            let Some((last, dir)) = d.split_last() else { return false };
            let (stem, ext) = split(last);
            let p: Vec<String> = dir.iter().cloned().chain([format!("{stem}.{e}")]).collect();
            ext != *e && one_game(&ext, e) && has(&p)
        })
    })
}

/// What a game to be replaced has on the card, read before the new one goes
/// on: its launch files in other formats, and its playlist's discs
#[derive(Default, Debug)]
pub struct Old {
    pub launch: Vec<String>,
    pub discs: Vec<String>,
}

impl Old {
    pub fn read(volume: &Path, folder: &str, launch: Vec<Vec<String>>, playlist: Option<&str>) -> Old {
        let romdir = volume.join("Roms").join(folder);
        let discs = playlist.filter(|p| romdir.join(p).is_file()).and_then(|p| crate::cardcomp::discs(&romdir, p).ok()).unwrap_or_default();
        Old { launch: launch.iter().map(|p| p.join("/")).collect(), discs }
    }

    /// The bytes they take on the card
    pub fn bytes(&self, volume: &Path, folder: &str) -> u64 {
        let romdir = volume.join("Roms").join(folder);
        let mut files: Vec<PathBuf> = self.launch.iter().chain(&self.discs).flat_map(|f| crate::cardcomp::disc_files(&romdir, f)).collect();
        files.sort();
        files.dedup();
        files.iter().filter_map(|f| std::fs::metadata(f).ok()).filter(|m| m.is_file()).map(|m| m.len()).sum()
    }

    /// The old copies off the card, the new one `placed` being on it whole:
    /// what another game shares, and every file of the new one, stays
    pub fn clear(&self, volume: &Path, tag: &'static str, shelf: &Shelf, placed: &Placed) -> Result<(), String> {
        if self.launch.is_empty() && self.discs.is_empty() {
            return Ok(());
        }
        let folder = placed.folder;
        let romdir = volume.join("Roms").join(folder);
        let new_file = crate::games::launch_of(placed).join("/");
        let new: std::collections::HashSet<String> = crate::games::card_paths(volume, placed).iter()
            .map(|(_, to)| to.clone()).chain([romdir.join(&new_file)]).map(|p| p.to_string_lossy().to_lowercase()).collect();
        let is_new = |p: &Path| new.contains(&p.to_string_lossy().to_lowercase());
        let hooked = shelf.exts.contains(&"scummvm");
        let core = crate::games::shelf_core(tag);
        let card = Card::of(volume, false);
        let all = crate::cardgames::shelf(volume, tag, folder, shelf.exts);
        let mut failed = Vec::new();
        let gone = |f: &str| self.launch.iter().chain(&self.discs).any(|l| l.eq_ignore_ascii_case(f)) && !is_new(&romdir.join(f));
        let others: Vec<Other> = all.iter().filter(|g| !gone(&g.file))
            .map(|g| Other { folder: folder.to_string(), file: g.file.clone(), name: g.name.clone(), hooked, dir: g.dir() }).collect();
        for (f, launches) in self.launch.iter().map(|f| (f, true)).chain(self.discs.iter().map(|f| (f, false))) {
            if is_new(&romdir.join(f)) {
                continue;
            }
            let me = all.iter().find(|g| g.file.eq_ignore_ascii_case(f));
            let base = f.rsplit('/').next().unwrap_or(f);
            let (file, name) = me.map_or((f.as_str(), split(base).0), |g| (g.file.as_str(), g.name.as_str()));
            if launches {
                crate::cardcomp::follow_file(volume, &card, tag, folder, file, name, &new_file, hooked);
            }
            let dir = me.map_or_else(|| f.rfind('/').unwrap_or(0), |g| g.dir());
            let g = carddel::Game { folder, tag, core: &core, file, name, dir, hooked };
            let mut plan = match carddel::game_files(&card, &g, &others) {
                Ok(p) => p,
                Err(r) => {
                    failed.push(format!("{file}: {r:?}"));
                    continue;
                }
            };
            // (an MSU-1 set's .msu and .pcm, which no sheet names)
            for x in crate::cardcomp::disc_files(&romdir, file) {
                let msu = x.extension().is_some_and(|e| e.eq_ignore_ascii_case("msu") || e.eq_ignore_ascii_case("pcm"));
                if msu && !plan.paths.iter().any(|(p, _)| *p == x) {
                    plan.paths.push((x, carddel::Kind::File));
                }
            }
            plan.paths.retain(|(p, _)| !is_new(p));
            let done = carddel::run(&plan);
            if done.failed > 0 {
                failed.push(format!("{file}: {}", done.why.unwrap_or_else(|| "some of its files are still there".into())));
            }
        }
        if failed.is_empty() { Ok(()) } else { Err(failed.join("; ")) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn p(s: &str) -> Vec<String> {
        s.split('/').map(String::from).collect()
    }

    #[test]
    fn one_game_in_two_formats() {
        let shelf = |t: &str| crate::games::SHELVES.iter().find(|s| s.tag == t).unwrap();
        let on = |l: &'static [&'static str]| move |x: &[String]| l.contains(&x.join("/").as_str());
        assert_eq!(others(shelf("PS1"), &p("A.cue"), &on(&["A.chd", "A.cue", "B.chd"])), [p("A.chd")]);
        assert_eq!(others(shelf("PS1"), &p("A.chd"), &on(&["A/A.cue"])), [p("A/A.cue")]);
        assert_eq!(others(shelf("SFC"), &p("A.sfc"), &on(&["A.zip", "A.hive"])).len(), 2);
        // a floppy or a disc and a cartridge of one name are two games
        assert!(others(shelf("NES"), &p("Zelda.nes"), &on(&["Zelda.fds"])).is_empty());
        assert!(others(shelf("PCE"), &p("A.pce"), &on(&["A.cue"])).is_empty());
        let discs = [p(".F/F (Disc 1).cue"), p(".F/F (Disc 2).cue")];
        assert_eq!(set_format(shelf("PS1"), &discs, &on(&[".F/F (Disc 1).chd", ".F/F (Disc 2).chd"])), Some("chd"));
        assert_eq!(set_format(shelf("PS1"), &discs, &on(&[".F/F (Disc 1).chd"])), None);
    }
}
