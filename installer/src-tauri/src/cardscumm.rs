//! A ScummVM game on the card, for its sheet: its folder's files, and its
//! .scummvm (the game's ScummVM id, which the handheld starts it by), read,
//! and written anew when its edit is saved (at Save to Card, as the card's
//! other fixes are)

use std::path::{Component, Path, PathBuf};

use crate::games::{read_hook, Scumm};

/// `file`, a game's launch file by its path in Roms/ScummVM (cardgames.rs),
/// on the card at `volume`: only a path inside that folder
fn at(volume: &Path, file: &str) -> Result<PathBuf, String> {
    let rel = Path::new(file);
    if file.is_empty() || !rel.components().all(|c| matches!(c, Component::Normal(_))) {
        return Err("That is not a game on the card.".into());
    }
    Ok(volume.join("Roms").join("ScummVM").join(rel))
}

/// The game's files (by their path in Roms/ScummVM, and size), sorted, and
/// its .scummvm's name and text. A game in a folder of its own is the whole
/// folder; a file loose in Roms/ScummVM is just itself
pub fn read(volume: &Path, file: &str) -> Result<Scumm, String> {
    let main = at(volume, file)?;
    if !main.is_file() {
        return Err("That game is not on the card anymore.".into());
    }
    let base = volume.join("Roms").join("ScummVM");
    let dir = main.parent().unwrap_or(&base).to_path_buf();
    let mut files = Vec::new();
    if dir == base {
        files.push((file.to_string(), std::fs::metadata(&main).map(|m| m.len()).unwrap_or(0)));
    } else {
        walk(&dir, &base, &mut files);
        files.sort();
    }
    let is_hook = main.extension().is_some_and(|e| e.eq_ignore_ascii_case("scummvm"));
    let name = main.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    Ok(Scumm { files, hook: if is_hook { read_hook(&main).map(|t| (name, t)) } else { None } })
}

/// Every file under `dir` (none of the card's hidden ones: "._" files,
/// .DS_Store), by its path from `base`
fn walk(dir: &Path, base: &Path, out: &mut Vec<(String, u64)>) {
    let Ok(rd) = std::fs::read_dir(dir) else { return };
    for e in rd.flatten() {
        let p = e.path();
        let n = e.file_name().to_string_lossy().into_owned();
        if n.starts_with("._") || n == ".DS_Store" {
            continue;
        }
        if p.is_dir() {
            walk(&p, base, out);
        } else if let Ok(rel) = p.strip_prefix(base) {
            let rel = rel.components().map(|c| c.as_os_str().to_string_lossy().into_owned()).collect::<Vec<_>>().join("/");
            out.push((rel, e.metadata().map(|m| m.len()).unwrap_or(0)));
        }
    }
}

/// The game's .scummvm written as `text`: to a hidden name first, then put
/// in its place, so it's never left half written
pub fn save(volume: &Path, file: &str, text: &str) -> Result<(), String> {
    let main = at(volume, file)?;
    if !main.extension().is_some_and(|e| e.eq_ignore_ascii_case("scummvm")) {
        return Err("Only a game's .scummvm file can be edited.".into());
    }
    if !main.is_file() {
        return Err("That game is not on the card anymore.".into());
    }
    let name = main.file_name().expect("a file").to_string_lossy().into_owned();
    let tmp = main.with_file_name(format!(".{name}.new"));
    std::fs::write(&tmp, text).map_err(|e| format!("Writing {name}: {e}"))?;
    std::fs::rename(&tmp, &main).map_err(|e| {
        let _ = std::fs::remove_file(&tmp);
        format!("Writing {name}: {e}")
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn put(d: &Path, rel: &str, b: &[u8]) {
        let p = d.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, b).unwrap();
    }

    #[test]
    fn a_games_files_and_its_text_read_and_saved() {
        let dir = std::env::temp_dir().join(format!("zyperos-cardscumm-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let d = dir.as_path();
        put(d, "Roms/ScummVM/Sky/sky.scummvm", b"sky");
        put(d, "Roms/ScummVM/Sky/sky.dnr", b"data");
        put(d, "Roms/ScummVM/Sky/CD/track1.bin", b"track");
        put(d, "Roms/ScummVM/Sky/._sky.dnr", b"x");
        put(d, "Roms/ScummVM/loose.scummvm", b"loose");
        let r = read(d, "Sky/sky.scummvm").unwrap();
        assert_eq!(r.files, vec![("Sky/CD/track1.bin".into(), 5), ("Sky/sky.dnr".into(), 4), ("Sky/sky.scummvm".into(), 3)]);
        assert_eq!(r.hook, Some(("sky.scummvm".into(), "sky".into())));
        assert_eq!(read(d, "loose.scummvm").unwrap().files, vec![("loose.scummvm".into(), 5)]);
        save(d, "Sky/sky.scummvm", "sky-cd\n").unwrap();
        assert_eq!(std::fs::read_to_string(d.join("Roms/ScummVM/Sky/sky.scummvm")).unwrap(), "sky-cd\n");
        assert!(!d.join("Roms/ScummVM/Sky/.sky.scummvm.new").exists());
        // only a .scummvm, and only in Roms/ScummVM
        assert!(save(d, "Sky/sky.dnr", "x").is_err());
        assert!(save(d, "../x.scummvm", "x").is_err());
        assert!(read(d, "/etc/passwd").is_err());
        std::fs::remove_dir_all(d).unwrap();
    }
}
