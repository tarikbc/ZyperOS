//! Problems a card's game has that are found exactly, and their fixes. A
//! sheet (.cue, .gdi, .toc, .m3u) naming a file that isn't in its folder,
//! read as the handheld reads one (cardgames::sheet_read, src/sheet.c):
//! fixed by a file chosen on this computer, copied in under the name the
//! sheet gives it and checked; or by Replace, a complete copy. And the
//! .m3u's own (Problem, find): one listing nothing, a line leading out of
//! its folder, a disc it lists that isn't there, and discs plainly one
//! game's with no .m3u, fixed with Make .m3u (cardm3u.rs).

use std::collections::HashMap;
use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::cardgames::{self, CardGame};

/// A problem of a card's game, with what the page needs to offer its fix.
/// `folder` is the shelf's Roms folder, `tag` its tag; files are paths in
/// Roms/<folder>, "/" between their parts
#[derive(Serialize, Clone, Debug, PartialEq)]
#[serde(tag = "kind", rename_all = "snake_case")]
pub enum Problem {
    /// An .m3u that lists no disc: the handheld has nothing to start
    EmptyM3u { tag: &'static str, folder: &'static str, game: String, file: String },
    /// Lines of an .m3u that lead out of its folder (an absolute path, a
    /// "..": the handheld never follows one), as written
    M3uOutside { tag: &'static str, folder: &'static str, game: String, file: String, lines: Vec<String> },
    /// Discs an .m3u lists that aren't on the card: every disc it lists in
    /// order, and the numbers (from 1) of those missing
    DiscMissing { tag: &'static str, folder: &'static str, game: String, file: String, discs: Vec<String>, missing: Vec<usize> },
    /// "Discs of one game with no .m3u": discs named "(Disc N)", every one
    /// of a game there (beehive::multidisc's named_disc and whole_set, as
    /// the copy groups them), on a shelf that takes .m3u. `game`: the name
    /// they'd share; `discs`: their launch files in disc order
    NoM3u { tag: &'static str, folder: &'static str, game: String, discs: Vec<String> },
}

fn is_m3u(file: &str) -> bool {
    Path::new(file).extension().is_some_and(|e| e.eq_ignore_ascii_case("m3u"))
}

/// An .m3u game's problems
fn m3u_problems(volume: &Path, g: &CardGame) -> Vec<Problem> {
    let root = volume.join("Roms").join(g.folder);
    let Some(lines) = cardgames::m3u_lines(&root, &g.file) else { return Vec::new() };
    let (tag, folder, game, file) = (g.tag, g.folder, g.name.clone(), g.file.clone());
    if lines.is_empty() {
        return vec![Problem::EmptyM3u { tag, folder, game, file }];
    }
    let mut out = Vec::new();
    let outside: Vec<String> = lines.iter().filter(|(_, at)| at.is_none()).map(|(l, _)| l.clone()).collect();
    if !outside.is_empty() {
        out.push(Problem::M3uOutside { tag, folder, game: game.clone(), file: file.clone(), lines: outside });
    }
    let discs: Vec<String> = lines.into_iter().filter_map(|(_, at)| at).collect();
    let missing: Vec<usize> = discs.iter().enumerate().filter(|(_, d)| !root.join(d).is_file()).map(|(i, _)| i + 1).collect();
    if !missing.is_empty() {
        out.push(Problem::DiscMissing { tag, folder, game, file, discs, missing });
    }
    out
}

/// Every game's problems put on it (`problems`), the card's games as
/// cardgames::list has them. A set of discs with no .m3u is put on each of
/// its discs, the same problem on each
pub fn find(volume: &Path, games: &mut [CardGame]) {
    for g in games.iter_mut() {
        g.problems = if is_m3u(&g.file) { m3u_problems(volume, g) } else { Vec::new() };
    }
    // discs named "(Disc N)" grouped as the copy groups a computer's
    // (games.rs, scan_with's step 5): by folder and name, on one shelf
    type Key = (&'static str, PathBuf, String);
    let mut sets: HashMap<Key, Vec<(usize, usize)>> = HashMap::new();
    for (i, g) in games.iter().enumerate() {
        let takes_m3u = crate::games::SHELVES.iter().any(|s| s.tag == g.tag && s.folder == g.folder && s.exts.contains(&"m3u"));
        let ext = Path::new(&g.file).extension().map(|e| e.to_string_lossy().to_lowercase()).unwrap_or_default();
        if !takes_m3u || !crate::games::DISC_LIKE.contains(&ext.as_str()) {
            continue;
        }
        let path = volume.join("Roms").join(g.folder).join(&g.file);
        if let Some(d) = beehive::multidisc::named_disc(&path) {
            sets.entry((g.tag, d.folder, d.title)).or_default().push((i, d.disc));
        }
    }
    for ((tag, _, title), mut discs) in sets {
        if !beehive::multidisc::whole_set(&discs.iter().map(|(_, d)| *d).collect::<Vec<_>>()) {
            continue;
        }
        discs.sort_by_key(|(_, d)| *d);
        let p = Problem::NoM3u {
            tag,
            folder: games[discs[0].0].folder,
            game: title,
            discs: discs.iter().map(|(i, _)| games[*i].file.clone()).collect(),
        };
        for (i, _) in &discs {
            games[*i].problems.push(p.clone());
        }
    }
}

/// The files `file`'s sheet names that aren't on the card, by their paths in
/// Roms/<folder>; none for a game that isn't a sheet
pub fn missing(volume: &Path, folder: &str, file: &str) -> Vec<String> {
    if !cardgames::sheet_is(file) {
        return Vec::new();
    }
    let root = volume.join("Roms").join(folder);
    let mut names = Vec::new();
    cardgames::sheet_read(&root, file, &mut names, 0);
    names.retain(|n| !root.join(n).is_file());
    names
}

/// `picked` copied to the card as `name`, one of the files game `file`'s
/// sheet names and the card hasn't, read back and checked
pub fn add_missing(volume: &Path, folder: &str, file: &str, name: &str, picked: &Path) -> Result<(), String> {
    if !missing(volume, folder, file).iter().any(|n| n == name) {
        return Err(format!("{name} is on the card already."));
    }
    let ext = |p: &str| Path::new(p).extension().map(|e| e.to_string_lossy().to_lowercase());
    let got = picked.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    if ext(&got) != ext(name) {
        return Err(format!("The sheet names a .{} file; that's {got}.", ext(name).unwrap_or_default()));
    }
    let to = volume.join("Roms").join(folder).join(name);
    let (dir, base) = (to.parent().ok_or("No folder")?, to.file_name().ok_or("No name")?.to_string_lossy().into_owned());
    crate::games::put_file(dir, &base, picked, true)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_sheets_missing_files_found_and_added() {
        let v = std::env::temp_dir().join(format!("zyperos-cardprob-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        let shelf = v.join("Roms").join("Sega CD");
        std::fs::create_dir_all(&shelf).unwrap();
        std::fs::write(shelf.join("A.cue"), "FILE \"A (Track 1).bin\" BINARY\n  TRACK 01 MODE1/2352\nFILE \"A (Track 2).bin\" BINARY\n  TRACK 02 AUDIO\n").unwrap();
        std::fs::write(shelf.join("A (Track 1).bin"), b"data").unwrap();
        std::fs::write(shelf.join("B.chd"), b"x").unwrap();
        assert_eq!(missing(&v, "Sega CD", "A.cue"), vec!["A (Track 2).bin".to_string()]);
        assert!(missing(&v, "Sega CD", "B.chd").is_empty(), "not a sheet");

        let from = v.join("picked");
        std::fs::create_dir_all(&from).unwrap();
        std::fs::write(from.join("track2.wav"), b"wave").unwrap();
        std::fs::write(from.join("track2.bin"), b"music").unwrap();
        assert!(add_missing(&v, "Sega CD", "A.cue", "A (Track 2).bin", &from.join("track2.wav")).is_err(), "another kind of file");
        assert!(add_missing(&v, "Sega CD", "A.cue", "A (Track 1).bin", &from.join("track2.bin")).is_err(), "one already there");
        add_missing(&v, "Sega CD", "A.cue", "A (Track 2).bin", &from.join("track2.bin")).unwrap();
        assert_eq!(std::fs::read(shelf.join("A (Track 2).bin")).unwrap(), b"music", "under the sheet's name");
        assert!(missing(&v, "Sega CD", "A.cue").is_empty());
        let _ = std::fs::remove_dir_all(&v);
    }

    fn put(v: &Path, rel: &str, body: &str) {
        let p = v.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, body).unwrap();
    }

    fn of<'a>(games: &'a [CardGame], file: &str) -> &'a [Problem] {
        &games.iter().find(|g| g.file == file).unwrap_or_else(|| panic!("{file} not listed")).problems
    }

    #[test]
    fn m3u_problems_found_with_what_their_fixes_need() {
        let v = std::env::temp_dir().join(format!("zyperos-cardprob-m3u-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        put(&v, "Roms/PlayStation/Empty.m3u", "#EXTM3U\n# nothing\n\n");
        put(&v, "Roms/PlayStation/Out.m3u", "\u{feff}.Out/Out (Disc 1).chd\n../Saturn/x.chd\n/abs/y.chd\n");
        put(&v, "Roms/PlayStation/.Out/Out (Disc 1).chd", "1");
        put(&v, "Roms/PlayStation/Gap.m3u", ".Gap/Gap (Disc 1).chd\r\n.Gap/Gap (Disc 2).chd\r\n.Gap/Gap (Disc 3).chd\r\n");
        put(&v, "Roms/PlayStation/.Gap/Gap (Disc 1).chd", "1");
        put(&v, "Roms/PlayStation/.Gap/Gap (Disc 3).chd", "3");
        put(&v, "Roms/PlayStation/Fine.m3u", ".Fine/Fine (Disc 1).chd\n.Fine/Fine (Disc 2).chd\n");
        put(&v, "Roms/PlayStation/.Fine/Fine (Disc 1).chd", "1");
        put(&v, "Roms/PlayStation/.Fine/Fine (Disc 2).chd", "2");
        let mut games = crate::cardgames::list(&v);
        find(&v, &mut games);
        let (tag, folder) = ("PS1", "PlayStation");
        assert_eq!(of(&games, "Empty.m3u"), [Problem::EmptyM3u { tag, folder, game: "Empty".into(), file: "Empty.m3u".into() }]);
        assert_eq!(of(&games, "Out.m3u"), [Problem::M3uOutside { tag, folder, game: "Out".into(), file: "Out.m3u".into(),
            lines: vec!["../Saturn/x.chd".into(), "/abs/y.chd".into()] }]);
        assert_eq!(of(&games, "Gap.m3u"), [Problem::DiscMissing { tag, folder, game: "Gap".into(), file: "Gap.m3u".into(),
            discs: vec![".Gap/Gap (Disc 1).chd".into(), ".Gap/Gap (Disc 2).chd".into(), ".Gap/Gap (Disc 3).chd".into()], missing: vec![2] }]);
        assert!(of(&games, "Fine.m3u").is_empty());
        // as the page has them
        let json = serde_json::to_value(&of(&games, "Gap.m3u")[0]).unwrap();
        assert_eq!((json["kind"].as_str(), json["missing"][0].as_u64()), (Some("disc_missing"), Some(2)));
        let _ = std::fs::remove_dir_all(&v);
    }

    #[test]
    fn discs_of_one_game_with_no_m3u() {
        let v = std::env::temp_dir().join(format!("zyperos-cardprob-loose-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        put(&v, "Roms/PlayStation/Quest (Disc 2).chd", "2");
        put(&v, "Roms/PlayStation/Quest (Disc 1).chd", "1");
        put(&v, "Roms/PlayStation/Saga (Disc 1)/Saga (Disc 1).cue", "FILE \"Saga (Disc 1).bin\" BINARY\n");
        put(&v, "Roms/PlayStation/Saga (Disc 1)/Saga (Disc 1).bin", "1");
        put(&v, "Roms/PlayStation/Saga (Disc 2).chd", "2");
        // not whole: disc 2 missing
        put(&v, "Roms/PlayStation/Half (Disc 1).chd", "1");
        put(&v, "Roms/PlayStation/Half (Disc 3).chd", "3");
        // a shelf that takes no .m3u: never this problem
        put(&v, "Roms/PSP/Two (Disc 1).iso", "1");
        put(&v, "Roms/PSP/Two (Disc 2).iso", "2");
        let mut games = crate::cardgames::list(&v);
        find(&v, &mut games);
        let quest = Problem::NoM3u { tag: "PS1", folder: "PlayStation", game: "Quest".into(),
            discs: vec!["Quest (Disc 1).chd".into(), "Quest (Disc 2).chd".into()] };
        assert_eq!(of(&games, "Quest (Disc 1).chd"), std::slice::from_ref(&quest));
        assert_eq!(of(&games, "Quest (Disc 2).chd"), [quest]);
        assert_eq!(of(&games, "Saga (Disc 2).chd"), [Problem::NoM3u { tag: "PS1", folder: "PlayStation", game: "Saga".into(),
            discs: vec!["Saga (Disc 1)/Saga (Disc 1).cue".into(), "Saga (Disc 2).chd".into()] }]);
        assert!(of(&games, "Half (Disc 1).chd").is_empty());
        assert!(games.iter().filter(|g| g.folder == "PSP").all(|g| g.problems.is_empty()));
        // fixed with Make .m3u, the problem's gone
        crate::cardm3u::make(&v, "PS1", "Quest", &["Quest (Disc 1).chd".into(), "Quest (Disc 2).chd".into()]).unwrap();
        let mut games = crate::cardgames::list(&v);
        find(&v, &mut games);
        assert!(of(&games, "Quest.m3u").is_empty());
        let _ = std::fs::remove_dir_all(&v);
    }
}
