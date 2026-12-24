// Files and folders deleted on a card, whatever spelling its names have.
//
// A workaround for a fault in macOS 27 (seen on 27.0.1): on an exFAT card
// it lists an accented name decomposed ("e" and its accent apart), whatever
// the card itself holds, and opens and renames a file by either spelling,
// but deletes only by the card's own. A name written by a handheld or by
// Windows is composed (one letter), so deleting it by the name macOS had
// just listed fails with "not found" while the file is there. Here a
// "not found" for a file that is there is tried by the name's other
// spelling. On any other system, and for any other error, these are
// std::fs's own.

use std::io;
use std::path::{Path, PathBuf};

/// Deletes the file at `p`
pub fn file(p: &Path) -> io::Result<()> {
    spelled(p, &|p| std::fs::remove_file(p))
}

/// Deletes the empty folder at `p`
pub fn dir(p: &Path) -> io::Result<()> {
    spelled(p, &|p| std::fs::remove_dir(p))
}

/// Deletes the folder at `p` and all in it; a link in it is deleted, never followed. What is listed but gone by its
/// turn is as wanted: macOS deletes a file's "._" companion with it
pub fn tree(p: &Path) -> io::Result<()> {
    if !cfg!(target_os = "macos") {
        return std::fs::remove_dir_all(p);
    }
    if !std::fs::symlink_metadata(p)?.is_dir() {
        return file(p);
    }
    let inside = std::fs::read_dir(p)?.collect::<io::Result<Vec<_>>>()?;
    for e in inside {
        let at = e.path();
        match std::fs::symlink_metadata(&at) {
            Err(e) if e.kind() == io::ErrorKind::NotFound => {}
            Err(e) => return Err(e),
            Ok(m) if m.is_dir() => tree(&at)?,
            Ok(_) => file(&at)?,
        }
    }
    dir(p)
}

fn spelled(p: &Path, delete: &dyn Fn(&Path) -> io::Result<()>) -> io::Result<()> {
    let first = delete(p);
    let missed = first.as_ref().is_err_and(|e| e.kind() == io::ErrorKind::NotFound);
    if !missed || std::fs::symlink_metadata(p).is_err() {
        return first;
    }
    for other in spellings(p) {
        match delete(&other) {
            Err(e) if e.kind() == io::ErrorKind::NotFound => {}
            r => return r,
        }
    }
    first
}

/// `p` with its last name composed and decomposed, but for the one it has already
#[cfg(target_os = "macos")]
fn spellings(p: &Path) -> Vec<PathBuf> {
    let Some(name) = p.file_name().and_then(|n| n.to_str()) else { return Vec::new() };
    let composed = icu_normalizer::ComposingNormalizerBorrowed::new_nfc().normalize(name);
    let apart = icu_normalizer::DecomposingNormalizerBorrowed::new_nfd().normalize(name);
    [composed, apart].iter().filter(|n| n.as_ref() != name).map(|n| p.with_file_name(n.as_ref())).collect()
}

#[cfg(not(target_os = "macos"))]
fn spellings(_: &Path) -> Vec<PathBuf> {
    Vec::new()
}

#[cfg(test)]
mod tests {
    use super::*;

    const COMPOSED: &str = "Pok\u{e9}mon.gb";
    const APART: &str = "Poke\u{301}mon.gb";

    #[cfg(target_os = "macos")]
    #[test]
    fn the_other_spelling_of_a_name() {
        assert_eq!(spellings(Path::new("/x/e\u{301}").join(COMPOSED).as_path()), [Path::new("/x/e\u{301}").join(APART)]);
        assert_eq!(spellings(Path::new(APART)), [PathBuf::from(COMPOSED)]);
        assert!(spellings(Path::new("Tetris.gb")).is_empty());
    }

    /// What is really missing stays an error
    #[test]
    fn a_missing_file_is_an_error() {
        let p = std::env::temp_dir().join(format!("zyperos-unlink-none-{}", std::process::id())).join(COMPOSED);
        assert_eq!(file(&p).unwrap_err().kind(), io::ErrorKind::NotFound);
        assert_eq!(tree(&p).unwrap_err().kind(), io::ErrorKind::NotFound);
    }

    /// Every way of deleting, both spellings, by the names the system lists: on ZYPEROS_EXFAT, an exFAT volume's
    /// folder, when set (the fault shows only there), else in the temporary folder
    #[test]
    fn both_spellings_are_deleted() {
        let base = std::env::var_os("ZYPEROS_EXFAT").map_or_else(std::env::temp_dir, PathBuf::from).join(format!("zyperos-unlink-{}", std::process::id()));
        for (i, name) in [COMPOSED, APART].into_iter().enumerate() {
            let d = base.join(i.to_string());
            let sub = d.join(format!("dir {name}"));
            std::fs::create_dir_all(&sub).unwrap();
            std::fs::write(d.join(name), b"g").unwrap();
            std::fs::write(sub.join(name), b"g").unwrap();
            for e in std::fs::read_dir(&d).unwrap().collect::<Result<Vec<_>, _>>().unwrap() {
                match std::fs::symlink_metadata(e.path()) {
                    Ok(m) if m.is_dir() => tree(&e.path()).unwrap(),
                    Ok(_) => file(&e.path()).unwrap(),
                    Err(_) => assert!(e.file_name().to_string_lossy().starts_with("._")),
                }
            }
            assert_eq!(std::fs::read_dir(&d).unwrap().count(), 0);
            // and by the name as it was written
            std::fs::write(d.join(name), b"g").unwrap();
            file(&d.join(name)).unwrap();
            dir(&d).unwrap();
        }
        tree(&base).unwrap();
        assert!(!base.exists());
    }
}
