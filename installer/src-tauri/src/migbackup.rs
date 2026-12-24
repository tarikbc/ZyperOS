// Card Backup, for a computer with one card reader: the old card copied
// whole to a folder on this computer, then read from there, so the ZyperOS
// card can go in its place. Every file is copied through a .part, and read
// back against the checksum taken as it was read from the card; the backup
// is the old card's only when every file matches. A note in the folder
// (NOTE) marks it as one of these, so deleting it afterwards can only ever
// delete a backup this made.

use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};

use serde::Serialize;
use sha2::{Digest, Sha256};

use crate::migsource::{Reader, Source};

/// The note a backup folder holds
pub const NOTE: &str = ".zyperos-card-backup";

#[derive(Serialize, Clone, Debug)]
pub struct Backup {
    pub path: PathBuf,
    pub files: u32,
    pub bytes: u64,
}

/// Every file in the source, from its top, with its size: folders to 32
/// down. The ._ files macOS leaves are left out (migsource.rs)
fn all_files(r: &Reader) -> Vec<(String, u64)> {
    let mut out = Vec::new();
    let mut stack = vec![(String::new(), 0usize)];
    while let Some((dir, d)) = stack.pop() {
        for e in r.list(&dir) {
            let p = if dir.is_empty() { e.name.clone() } else { format!("{dir}/{}", e.name) };
            if e.dir {
                if d < 32 {
                    stack.push((p, d + 1));
                }
            } else {
                out.push((p, e.bytes));
            }
        }
    }
    out.sort();
    out
}

/// The free bytes there would be in folder `dir`, whether it's there yet or
/// not: those of the nearest folder over it that is
pub fn free_for(dir: &Path) -> Option<u64> {
    dir.ancestors().find(|d| d.is_dir()).and_then(crate::portmaster::free_bytes)
}

/// Whether `dir` is on what the backup is read from: a card can't be backed up to itself
pub fn on_source(src: &Source, dir: &Path) -> bool {
    match src {
        Source::Folder { path } => {
            let real = |p: &Path| p.canonicalize().unwrap_or_else(|_| p.to_path_buf());
            real(dir).starts_with(real(path))
        }
        Source::Split { games, linux } => on_source(games, dir) || on_source(linux, dir),
        Source::Ext4 { .. } | Source::Exfat { .. } => false,
    }
}
pub const ON_SOURCE: &str = "That folder is on the card being backed up. Choose a folder somewhere else.";

/// The largest file a FAT drive holds
const FAT_MOST: u64 = u32::MAX as u64;

/// Whether `dir`, or the nearest folder over it that is there, is on a FAT drive
#[cfg(any(target_os = "macos", target_os = "linux"))]
fn fat(dir: &Path) -> bool {
    use std::os::unix::ffi::OsStrExt;
    let Some(c) = dir.ancestors().find(|d| d.is_dir()).and_then(|d| std::ffi::CString::new(d.as_os_str().as_bytes()).ok()) else { return false };
    // SAFETY: statfs fills the struct it is given from a NUL-terminated path
    let mut st: libc::statfs = unsafe { std::mem::zeroed() };
    if unsafe { libc::statfs(c.as_ptr(), &mut st) } != 0 {
        return false;
    }
    #[cfg(target_os = "macos")]
    // SAFETY: the kernel's own NUL-terminated name
    return unsafe { std::ffi::CStr::from_ptr(st.f_fstypename.as_ptr()) }.to_bytes() == b"msdos";
    // (MSDOS_SUPER_MAGIC)
    #[cfg(target_os = "linux")]
    return st.f_type as i64 == 0x4d44;
}
#[cfg(windows)]
fn fat(dir: &Path) -> bool {
    use std::os::windows::ffi::OsStrExt;
    use windows::core::PCWSTR;
    use windows::Win32::Storage::FileSystem::{GetVolumeInformationW, GetVolumePathNameW};
    let Some(d) = dir.ancestors().find(|d| d.is_dir()) else { return false };
    let wide: Vec<u16> = d.as_os_str().encode_wide().chain(Some(0)).collect();
    let (mut root, mut name) = ([0u16; 512], [0u16; 64]);
    // SAFETY: NUL-terminated paths and buffers to fill
    if unsafe { GetVolumePathNameW(PCWSTR(wide.as_ptr()), &mut root) }.is_err()
        || unsafe { GetVolumeInformationW(PCWSTR(root.as_ptr()), None, None, None, None, Some(&mut name)) }.is_err()
    {
        return false;
    }
    String::from_utf16_lossy(&name).starts_with("FAT")
}

/// A size as the page says it: "3.2 GB", "540 MB"
fn size_text(b: u64) -> String {
    if b >= 1_000_000_000 {
        format!("{:.1} GB", b as f64 / 1e9)
    } else {
        format!("{} MB", b.div_ceil(1_000_000))
    }
}

/// A writer that takes a checksum of what goes through it
struct Hashing<W> {
    inner: W,
    hash: Sha256,
}

impl<W: Write> Write for Hashing<W> {
    fn write(&mut self, buf: &[u8]) -> std::io::Result<usize> {
        let n = self.inner.write(buf)?;
        self.hash.update(&buf[..n]);
        Ok(n)
    }
    fn flush(&mut self) -> std::io::Result<()> {
        self.inner.flush()
    }
}

fn sha_of(p: &Path) -> Result<Vec<u8>, String> {
    let mut f = std::fs::File::open(p).map_err(|e| format!("{}: {e}", p.display()))?;
    let mut h = Sha256::new();
    let mut buf = vec![0u8; 1 << 20];
    loop {
        let n = f.read(&mut buf).map_err(|e| format!("{}: {e}", p.display()))?;
        if n == 0 {
            return Ok(h.finalize().to_vec());
        }
        h.update(&buf[..n]);
    }
}

/// The source copied into a new folder `name` in `parent`. `progress`:
/// bytes copied and checked, of all (each counted twice: copied, then
/// checked). Stopped: the folder is deleted, nothing half left
pub fn backup(src: &Source, parent: &Path, name: &str, progress: &mut dyn FnMut(u64, u64), stop: &AtomicBool)
              -> Result<Backup, String> {
    if on_source(src, parent) {
        return Err(ON_SOURCE.into());
    }
    let r = Reader::open(src)?;
    let files = all_files(&r);
    if let Some((name, _)) = files.iter().find(|(_, b)| *b > FAT_MOST).filter(|_| fat(parent)) {
        return Err(format!("{name} is larger than 4 GB, and that drive cannot hold a file that large. Save the backup somewhere else."));
    }
    let bytes: u64 = files.iter().map(|(_, b)| b).sum();
    if let Some(free) = free_for(parent) {
        if free < bytes {
            return Err(format!(
                "The backup needs {}, and {} is free there.",
                size_text(bytes),
                size_text(free)
            ));
        }
    }
    let dest = (1..)
        .map(|n| if n == 1 { parent.join(name) } else { parent.join(format!("{name} {n}")) })
        .find(|p| !p.exists())
        .expect("a free name");
    std::fs::create_dir_all(&dest).map_err(|e| format!("{}: {e}", dest.display()))?;
    std::fs::write(dest.join(NOTE), b"A card's files, copied by the ZyperOS Installer's Migration Assistant.\n")
        .map_err(|e| format!("{}: {e}", dest.display()))?;
    let out = copy_all(&r, &files, &dest, bytes, progress, stop).map_err(|e| why(e, src, &dest));
    if out.is_err() {
        let _ = crate::unlink::tree(&dest);
    }
    out.map(|()| Backup { path: dest, files: files.len() as u32, bytes })
}

pub const PLACE_GONE: &str = "The drive the backup was being saved to was disconnected.";
pub const CARD_GONE: &str = "The card was taken out.";

/// Why a backup stopped, as the page says it: the drive it was going to or
/// the card no longer there, or else the error itself
fn why(e: String, src: &Source, dest: &Path) -> String {
    if e == "cancelled" {
        e
    } else if !dest.is_dir() {
        PLACE_GONE.into()
    } else if card_gone(src) {
        CARD_GONE.into()
    } else {
        e
    }
}

/// (a partition the installer reads itself has no folder to look for)
fn card_gone(src: &Source) -> bool {
    match src {
        Source::Folder { path } => !path.is_dir(),
        Source::Split { games, linux } => card_gone(games) || card_gone(linux),
        Source::Ext4 { .. } | Source::Exfat { .. } => false,
    }
}

fn copy_all(r: &Reader, files: &[(String, u64)], dest: &Path, bytes: u64, progress: &mut dyn FnMut(u64, u64),
            stop: &AtomicBool) -> Result<(), String> {
    let total = bytes * 2;
    let mut done = 0u64;
    let mut sums = Vec::with_capacity(files.len());
    for (rel, b) in files {
        if stop.load(Ordering::Relaxed) {
            return Err("cancelled".into());
        }
        let to = dest.join(rel);
        if let Some(d) = to.parent() {
            std::fs::create_dir_all(d).map_err(|e| format!("{}: {e}", d.display()))?;
        }
        let part = to.with_file_name(format!("{}.part", to.file_name().unwrap_or_default().to_string_lossy()));
        let f = std::fs::File::create(&part).map_err(|e| format!("{}: {e}", part.display()))?;
        let mut w = Hashing { inner: std::io::BufWriter::new(f), hash: Sha256::new() };
        let n = r.copy(rel, &mut w)?;
        w.flush().map_err(|e| format!("{}: {e}", part.display()))?;
        if n != *b {
            return Err(format!("{rel} changed while it was copied."));
        }
        std::fs::rename(&part, &to).map_err(|e| format!("{}: {e}", to.display()))?;
        sums.push(w.hash.finalize().to_vec());
        done += b;
        progress(done, total);
    }
    // each read back against what was read from the card
    for ((rel, b), sum) in files.iter().zip(&sums) {
        if stop.load(Ordering::Relaxed) {
            return Err("cancelled".into());
        }
        if &sha_of(&dest.join(rel))? != sum {
            return Err(format!("{rel} did not copy right: it reads back different."));
        }
        done += b;
        progress(done, total);
    }
    Ok(())
}

/// A backup deleted, once it was read: only a folder with this one's note
pub fn delete(path: &Path) -> Result<(), String> {
    if !path.join(NOTE).is_file() {
        return Err("That folder is not a card backup the installer made.".into());
    }
    crate::unlink::tree(path).map_err(|e| format!("{}: {e}", path.display()))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_card_backed_up_and_deleted() {
        let base = std::env::temp_dir().join(format!("zyperos-migbackup-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let card = base.join("card");
        std::fs::create_dir_all(card.join("roms/gba")).unwrap();
        std::fs::write(card.join("roms/gba/A.gba"), vec![7u8; 3000]).unwrap();
        std::fs::write(card.join("bios.bin"), b"b").unwrap();
        let parent = base.join("backups");
        std::fs::create_dir_all(&parent).unwrap();
        let mut seen = Vec::new();
        let b = backup(&Source::Folder { path: card.clone() }, &parent, "ROCKNIX card", &mut |d, t| seen.push((d, t)),
                       &AtomicBool::new(false)).unwrap();
        assert_eq!((b.files, b.bytes), (2, 3001));
        assert_eq!(std::fs::read(b.path.join("roms/gba/A.gba")).unwrap(), vec![7u8; 3000]);
        assert_eq!(seen.last(), Some(&(6002, 6002)));
        // a second is beside it, never over it
        let b2 = backup(&Source::Folder { path: card.clone() }, &parent, "ROCKNIX card", &mut |_, _| {}, &AtomicBool::new(false)).unwrap();
        assert_eq!(b2.path, parent.join("ROCKNIX card 2"));
        // never onto the card itself
        let itself = backup(&Source::Folder { path: card.clone() }, &card.join("roms"), "Itself", &mut |_, _| {}, &AtomicBool::new(false));
        assert!(itself.is_err_and(|e| e == ON_SOURCE) && !card.join("roms/Itself").exists());
        assert!(!on_source(&Source::Folder { path: card.clone() }, &base.join("card 2")));
        // stopped: nothing left
        let stopped = backup(&Source::Folder { path: card }, &parent, "Stopped", &mut |_, _| {}, &AtomicBool::new(true));
        assert!(stopped.is_err() && !parent.join("Stopped").exists());
        // what it was saved to, or the card, gone partway: said so
        let two = base.join("two");
        std::fs::create_dir_all(&two).unwrap();
        std::fs::write(two.join("a.bin"), vec![1u8; 100]).unwrap();
        std::fs::write(two.join("b.bin"), vec![2u8; 100]).unwrap();
        let src = Source::Folder { path: two.clone() };
        let drive = base.join("drive");
        std::fs::create_dir_all(&drive).unwrap();
        let gone = backup(&src, &drive, "B", &mut |_, _| { let _ = std::fs::remove_dir_all(&drive); }, &AtomicBool::new(false));
        assert_eq!(gone.err().as_deref(), Some(PLACE_GONE));
        let gone = backup(&src, &parent, "Out", &mut |_, _| { let _ = std::fs::remove_dir_all(&two); }, &AtomicBool::new(false));
        assert_eq!(gone.err().as_deref(), Some(CARD_GONE));
        assert!(!parent.join("Out").exists());
        // the room asked of a folder not there yet, which stays not there
        let later = base.join("later/ZyperOS Backups");
        assert!(free_for(&later).is_some_and(|b| b > 0) && !base.join("later").exists());
        // only its own deleted
        assert!(delete(&base.join("card")).is_err() && base.join("card").exists());
        delete(&b.path).unwrap();
        assert!(!b.path.exists());
        std::fs::remove_dir_all(&base).unwrap();
    }
}
