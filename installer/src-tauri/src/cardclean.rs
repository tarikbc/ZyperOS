//! The `._` files macOS leaves beside what this app writes on the card.
//!
//! WORKAROUND, by the maintainer's decision (2026-12-19), named as one in the
//! pull request. The cause, proven: macOS tags every file written by a
//! process it tracks with the extended attribute `com.apple.provenance`; on
//! exFAT, which has no extended attributes, the tag is kept in an AppleDouble
//! file beside it, `._name`. Test builds are tracked (they are built from
//! inside another app, whose tag they carry), and removing the tag, mount
//! options (exFAT has no nouserxattr), `cp -X` / `ditto --noextattr` and a
//! helper started by launchd all still tag. The real fix is a release build
//! macOS doesn't track (a downloaded app was seen to write untagged files);
//! this sweep stays as a safety net until that is confirmed.
//!
//! The rule: a `._` file goes only if it holds nothing but
//! `com.apple.provenance` (an empty Finder info, at most a blank resource
//! fork, that one attribute) with this installer's own tag value, read from
//! the running app's own bundle (own_tag). An app with no tag deletes none.
//! A `._` file Finder made, the player's own, or another app's tag stays,
//! and macOS's own folders on the volume are never looked in. Run once a job
//! is done writing (main.rs, start) and after a Card tab edit, in that
//! system's folder.

use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};

/// The folders macOS keeps for itself on a volume: never looked in
const SYSTEM: &[&str] = &[".Spotlight-V100", ".fseventsd", ".Trashes", ".TemporaryItems", ".DocumentRevisions-V100"];

/// The attribute macOS tags files with
const PROVENANCE: &str = "com.apple.provenance";

/// What a sweep did: the files deleted, and those it couldn't delete, with why
#[derive(Default, Debug)]
pub struct Swept {
    pub gone: usize,
    pub failed: Vec<(PathBuf, String)>,
}

/// The `._` files in `dir` and every folder in it that hold
/// `com.apple.provenance` alone, with the value `tag`, deleted. A folder
/// that can't be read is named in `failed`, as is a file that can't be
/// deleted
pub fn sweep(dir: &Path, tag: &[u8]) -> Swept {
    let mut out = Swept::default();
    let mut todo = vec![dir.to_path_buf()];
    while let Some(d) = todo.pop() {
        let entries = match fs::read_dir(&d) {
            Ok(e) => e,
            Err(e) => {
                out.failed.push((d, e.to_string()));
                continue;
            }
        };
        for e in entries {
            let e = match e {
                Ok(e) => e,
                Err(err) => {
                    out.failed.push((d.clone(), err.to_string()));
                    continue;
                }
            };
            let name = e.file_name();
            let name = name.to_string_lossy();
            let kind = match e.file_type() {
                Ok(k) => k,
                Err(err) => {
                    out.failed.push((e.path(), err.to_string()));
                    continue;
                }
            };
            if kind.is_dir() {
                if !SYSTEM.contains(&name.as_ref()) {
                    todo.push(e.path());
                }
            } else if kind.is_file() && name.starts_with("._") && ours(&e.path(), tag) {
                match crate::unlink::file(&e.path()) {
                    Ok(()) => out.gone += 1,
                    Err(err) => out.failed.push((e.path(), err.to_string())),
                }
            }
        }
    }
    out
}

/// Whether the file at `p` is an AppleDouble file of the provenance
/// attribute alone, with the value `tag`. One that can't be read isn't
/// taken for ours
fn ours(p: &Path, tag: &[u8]) -> bool {
    let Ok(meta) = fs::metadata(p) else { return false };
    if meta.len() > 64 * 1024 {
        return false;
    }
    let mut b = Vec::new();
    if fs::File::open(p).and_then(|f| f.take(64 * 1024).read_to_end(&mut b)).is_err() {
        return false;
    }
    provenance_only(&b).is_some_and(|v| v == tag)
}

/// This installer's own provenance tag: the value macOS gave the running
/// app's bundle (the .app folder its executable is in), which is the value
/// it gives the files the app writes (proven on build 19: the card's `._`
/// files hold the bundle's value, 01 02 00 7B E6 7D 2F F3 49 5D DE). Read
/// once. None where the app has none (a release macOS doesn't track), and
/// off macOS
pub fn own_tag() -> Option<&'static [u8]> {
    static TAG: std::sync::OnceLock<Option<Vec<u8>>> = std::sync::OnceLock::new();
    TAG.get_or_init(|| {
        let exe = match std::env::current_exe() {
            Ok(e) => e,
            Err(e) => {
                log_line!("the app's own tag: where the app is: {e}");
                return None;
            }
        };
        // the bundle; a bare executable (a run from the build folder) is
        // its own
        let at = exe.ancestors().find(|a| a.extension().is_some_and(|x| x == "app")).unwrap_or(&exe).to_path_buf();
        match xattr(&at, PROVENANCE) {
            Ok(v) => v,
            Err(e) => {
                log_line!("the app's own tag on {}: {e}", at.display());
                None
            }
        }
    })
    .as_deref()
}

/// The extended attribute `name` of `p`: None where it has none
#[cfg(target_os = "macos")]
fn xattr(p: &Path, name: &str) -> Result<Option<Vec<u8>>, String> {
    use std::ffi::CString;
    use std::os::unix::ffi::OsStrExt;
    let path = CString::new(p.as_os_str().as_bytes()).map_err(|e| e.to_string())?;
    let name = CString::new(name).map_err(|e| e.to_string())?;
    let mut buf = vec![0u8; 256];
    // SAFETY: both strings end in a nought; the buffer is as long as said
    let n = unsafe { libc::getxattr(path.as_ptr(), name.as_ptr(), buf.as_mut_ptr().cast(), buf.len(), 0, 0) };
    if n < 0 {
        let e = std::io::Error::last_os_error();
        return if e.raw_os_error() == Some(libc::ENOATTR) { Ok(None) } else { Err(e.to_string()) };
    }
    buf.truncate(n as usize);
    Ok(Some(buf))
}

#[cfg(not(target_os = "macos"))]
fn xattr(_: &Path, _: &str) -> Result<Option<Vec<u8>>, String> {
    Ok(None)
}

/// A sweep of `dir` with the app's own tag, what it did said in the log;
/// nothing where the app has no tag
pub fn sweep_own(dir: &Path) {
    let Some(tag) = own_tag() else { return };
    if !dir.is_dir() {
        return;
    }
    let swept = sweep(dir, tag);
    if swept.gone > 0 {
        log_line!("._ files: {} of the installer's own deleted in {}", swept.gone, dir.display());
    }
    for (p, e) in &swept.failed {
        log_line!("._ files: {}: {e}", p.display());
    }
}

fn be16(b: &[u8], at: usize) -> Option<usize> {
    b.get(at..at + 2).map(|s| u16::from_be_bytes([s[0], s[1]]) as usize)
}
fn be32(b: &[u8], at: usize) -> Option<usize> {
    b.get(at..at + 4).map(|s| u32::from_be_bytes([s[0], s[1], s[2], s[3]]) as usize)
}

/// The length of the resource fork macOS writes when there is none (its
/// header and "This resource fork intentionally left blank")
const BLANK_FORK: usize = 286;

/// The value of the one attribute, `com.apple.provenance`, when `b` is an
/// AppleDouble file (Apple's copyfile layout) holding an empty Finder info,
/// no resource fork or a blank one, and that attribute alone; None for any
/// other
pub fn provenance_only(b: &[u8]) -> Option<&[u8]> {
    if be32(b, 0)? != 0x0005_1607 || be32(b, 4)? != 0x0002_0000 {
        return None;
    }
    let mut attrs = None;
    for k in 0..be16(b, 24)? {
        let at = 26 + k * 12;
        let (id, off, len) = (be32(b, at)?, be32(b, at + 4)?, be32(b, at + 8)?);
        match id {
            // Finder info: 32 bytes, all nought, then the attributes
            9 => {
                if b.get(off..off + 32)?.iter().any(|&x| x != 0) {
                    return None;
                }
                attrs = Some(off + 32 + 2);
            }
            // the resource fork
            2 => {
                if len != 0 && len != BLANK_FORK {
                    return None;
                }
            }
            _ => return None,
        }
    }
    // The attributes' header: "ATTR", a debug tag, the total size, where the
    // data starts and its length, 12 bytes reserved, flags, how many
    let a = attrs?;
    if b.get(a..a + 4)? != b"ATTR" || be16(b, a + 34)? != 1 {
        return None;
    }
    // the one attribute's entry: its value's offset (from the file's start)
    // and length, flags, its name's length (with its nought), its name
    let (off, len) = (be32(b, a + 36)?, be32(b, a + 40)?);
    let n = *b.get(a + 36 + 10)? as usize;
    let name = b.get(a + 36 + 11..a + 36 + 11 + n)?;
    if name.strip_suffix(&[0]).unwrap_or(name) != PROVENANCE.as_bytes() {
        return None;
    }
    b.get(off..off.checked_add(len)?)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The tag on build 19's files
    const TAG: &[u8] = &[0x01, 0x02, 0x00, 0x7b, 0xe6, 0x7d, 0x2f, 0xf3, 0x49, 0x5d, 0xde];

    /// An AppleDouble file as macOS writes it on exFAT: Finder info with
    /// one attribute named `attr` of value `value`, and a blank resource fork
    fn double(attr: &str, value: &[u8], finder: u8) -> Vec<u8> {
        let mut b = vec![0u8; 4096];
        b[0..4].copy_from_slice(&0x0005_1607u32.to_be_bytes());
        b[4..8].copy_from_slice(&0x0002_0000u32.to_be_bytes());
        b[8..24].copy_from_slice(b"Mac OS X        ");
        b[24..26].copy_from_slice(&2u16.to_be_bytes());
        let ent = |b: &mut Vec<u8>, at: usize, id: u32, off: u32, len: u32| {
            b[at..at + 4].copy_from_slice(&id.to_be_bytes());
            b[at + 4..at + 8].copy_from_slice(&off.to_be_bytes());
            b[at + 8..at + 12].copy_from_slice(&len.to_be_bytes());
        };
        ent(&mut b, 26, 9, 0x32, 0xeb0);
        ent(&mut b, 38, 2, 0xee2, BLANK_FORK as u32);
        b[0x32] = finder;
        let a = 0x32 + 32 + 2;
        b[a..a + 4].copy_from_slice(b"ATTR");
        b[a + 34..a + 36].copy_from_slice(&1u16.to_be_bytes());
        let at = 0x98;
        b[a + 36..a + 40].copy_from_slice(&(at as u32).to_be_bytes());
        b[a + 40..a + 44].copy_from_slice(&(value.len() as u32).to_be_bytes());
        b[a + 36 + 10] = attr.len() as u8 + 1;
        b[a + 36 + 11..a + 36 + 11 + attr.len()].copy_from_slice(attr.as_bytes());
        b[at..at + value.len()].copy_from_slice(value);
        b
    }

    #[test]
    fn knows_a_provenance_file() {
        assert_eq!(provenance_only(&double(PROVENANCE, TAG, 0)), Some(TAG));
        assert_eq!(provenance_only(&double("com.apple.quarantine", TAG, 0)), None);
        assert_eq!(provenance_only(&double(PROVENANCE, TAG, 1)), None);
        assert_eq!(provenance_only(b"not one"), None);
        assert_eq!(provenance_only(&[]), None);
    }

    #[test]
    fn reads_the_cards_own() {
        // The start of one from a card this app wrote (build 19)
        let mut b = vec![0u8; 4096];
        let head: &[u8] = &[
            0x00, 0x05, 0x16, 0x07, 0x00, 0x02, 0x00, 0x00, b'M', b'a', b'c', b' ', b'O', b'S', b' ', b'X',
            b' ', b' ', b' ', b' ', b' ', b' ', b' ', b' ', 0x00, 0x02, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00,
            0x00, 0x32, 0x00, 0x00, 0x0e, 0xb0, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x0e, 0xe2, 0x00, 0x00,
            0x01, 0x1e,
        ];
        b[..head.len()].copy_from_slice(head);
        let attr: &[u8] = &[
            b'A', b'T', b'T', b'R', 0, 0, 0, 0, 0, 0, 0x0e, 0xe2, 0, 0, 0, 0x98, 0, 0, 0, 0x0b, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x01, 0, 0, 0, 0x98, 0, 0, 0, 0x0b, 0, 0, 0x15,
        ];
        b[0x54..0x54 + attr.len()].copy_from_slice(attr);
        b[0x54 + attr.len()..0x54 + attr.len() + 21].copy_from_slice(b"com.apple.provenance\0");
        b[0x98..0x98 + TAG.len()].copy_from_slice(TAG);
        assert_eq!(provenance_only(&b), Some(TAG));
    }

    #[test]
    fn sweeps_only_its_own() {
        let dir = std::env::temp_dir().join(format!("cardclean-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        let shelf = dir.join("Roms").join("NES").join(".media");
        fs::create_dir_all(&shelf).unwrap();
        fs::create_dir_all(dir.join(".fseventsd")).unwrap();
        let other: &[u8] = &[0x01, 0x02, 0x00, 1, 2, 3, 4, 5, 6, 7, 8];
        fs::write(dir.join("Roms/NES/._Game.zip"), double(PROVENANCE, TAG, 0)).unwrap();
        fs::write(shelf.join("._Game.png"), double(PROVENANCE, TAG, 0)).unwrap();
        fs::write(dir.join("._Roms"), double(PROVENANCE, TAG, 0)).unwrap();
        fs::write(dir.join("Roms/NES/._Other.zip"), double(PROVENANCE, other, 0)).unwrap();
        fs::write(dir.join("Roms/NES/._Finder.zip"), double("com.apple.quarantine", TAG, 0)).unwrap();
        fs::write(dir.join("Roms/NES/._notes"), b"something of the player's").unwrap();
        fs::write(dir.join(".fseventsd/._x"), double(PROVENANCE, TAG, 0)).unwrap();
        fs::write(dir.join("Roms/NES/Game.zip"), b"game").unwrap();
        // another app's tag: nothing of ours
        assert_eq!(sweep(&dir, other).gone, 1);
        let swept = sweep(&dir, TAG);
        assert_eq!(swept.gone, 3);
        assert!(swept.failed.is_empty());
        assert!(!dir.join("Roms/NES/._Game.zip").exists());
        assert!(!shelf.join("._Game.png").exists());
        assert!(!dir.join("._Roms").exists());
        assert!(dir.join("Roms/NES/._Finder.zip").exists());
        assert!(dir.join("Roms/NES/._notes").exists());
        assert!(dir.join(".fseventsd/._x").exists());
        assert!(dir.join("Roms/NES/Game.zip").exists());
        fs::remove_dir_all(&dir).unwrap();
    }
}
