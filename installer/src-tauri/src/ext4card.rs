// A card's ext4 partition, read by the installer itself, for the Migration
// Assistant: ROCKNIX, AURKNIX and UnofficialOS on one card, and EmuELEC's
// STORAGE, keep the player's games and saves on ext4, which neither macOS
// nor Windows reads. Read only, through the card's raw disk (device.rs opens
// it, as for a New Install: authopen on macOS, the administrator's handle on
// Windows, the helper on Linux), with ext4-view, which reads ext2, ext3 and
// ext4 in the installer's own code: nothing is installed on the computer,
// and nothing on the card is ever written.
//
// A raw disk is read in whole sectors only (macOS and Windows refuse
// anything else), so every read here is widened to the sectors around it.
// Read + Seek, so the tests run it on a disk image's file.

use std::io::{self, Read, Seek, SeekFrom, Write};

use ext4_view::{Ext4, Ext4Read};

use crate::writer::{table_of, HEAD, SECTOR};

/// One of a disk's ext4 partitions
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Ext4Partition {
    /// Its slot in the table, from 0
    pub slot: usize,
    /// Where it starts and how long it is, in bytes
    pub start: u64,
    pub bytes: u64,
    /// Its own name, from its superblock: STORAGE on ROCKNIX's
    pub label: String,
}

/// `len` bytes at `at` from a disk read in whole sectors only
fn read_sectors<R: Read + Seek>(disk: &mut R, at: u64, len: usize) -> io::Result<Vec<u8>> {
    let first = at / SECTOR * SECTOR;
    let end = (at + len as u64).div_ceil(SECTOR) * SECTOR;
    let mut buf = vec![0u8; (end - first) as usize];
    disk.seek(SeekFrom::Start(first))?;
    disk.read_exact(&mut buf)?;
    let skip = (at - first) as usize;
    Ok(buf[skip..skip + len].to_vec())
}

/// The ext4 partitions on a disk: each partition in its table whose
/// superblock (1024 bytes in, magic 0xEF53 at 56) says ext2, ext3 or ext4
pub fn ext4_partitions<R: Read + Seek>(disk: &mut R) -> io::Result<Vec<Ext4Partition>> {
    let head = read_sectors(disk, 0, HEAD)?;
    let Some(table) = table_of(&head) else { return Ok(Vec::new()) };
    let mut out = Vec::new();
    for (slot, p) in table.iter().enumerate() {
        let Some(p) = p else { continue };
        let start = p.start * SECTOR;
        let Ok(sb) = read_sectors(disk, start + 1024, 1024) else { continue };
        if sb[56..58] != [0x53, 0xEF] {
            continue;
        }
        let label = String::from_utf8_lossy(&sb[120..136]).trim_end_matches('\0').to_string();
        out.push(Ext4Partition { slot, start, bytes: p.sectors * SECTOR, label });
    }
    Ok(out)
}

/// A partition of a disk, as ext4-view reads it: its bytes from the
/// partition's start, in whole sectors
struct Part<R> {
    disk: R,
    start: u64,
    bytes: u64,
}

impl<R: Read + Seek> Ext4Read for Part<R> {
    fn read(&mut self, start_byte: u64, dst: &mut [u8]) -> Result<(), Box<dyn std::error::Error + Send + Sync + 'static>> {
        if start_byte + dst.len() as u64 > self.bytes {
            return Err(Box::new(io::Error::new(io::ErrorKind::UnexpectedEof, "read past the partition's end")));
        }
        let at = self.start + start_byte;
        let first = at / SECTOR * SECTOR;
        let end = (at + dst.len() as u64).div_ceil(SECTOR) * SECTOR;
        if first == at && end == at + dst.len() as u64 {
            // whole sectors already: straight into dst
            self.disk.seek(SeekFrom::Start(at))?;
            self.disk.read_exact(dst)?;
        } else {
            let got = read_sectors(&mut self.disk, at, dst.len())?;
            dst.copy_from_slice(&got);
        }
        Ok(())
    }
}

/// One name in a folder of the partition
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Entry {
    pub name: String,
    pub dir: bool,
    pub bytes: u64,
    /// Seconds since 1970, when last changed: which of two saves is newer
    pub modified: i64,
}

/// An ext4 partition opened for reading
pub struct Ext4Card {
    fs: Ext4,
}

impl Ext4Card {
    /// The partition `p` of `disk`
    pub fn open<R: Read + Seek + 'static>(disk: R, p: &Ext4Partition) -> Result<Ext4Card, String> {
        let fs = Ext4::load(Box::new(Part { disk, start: p.start, bytes: p.bytes }))
            .map_err(|e| format!("The card's {} partition could not be read: {e}", p.label))?;
        Ok(Ext4Card { fs })
    }

    /// The names in a folder ("/" for its top), the ._ files macOS leaves
    /// and . and .. left out
    pub fn list(&self, dir: &str) -> Result<Vec<Entry>, String> {
        let rd = self.fs.read_dir(dir).map_err(|e| format!("{dir}: {e}"))?;
        let mut out = Vec::new();
        for e in rd {
            let e = e.map_err(|e| format!("{dir}: {e}"))?;
            let name = e.file_name().display().to_string();
            if name == "." || name == ".." || name.starts_with("._") {
                continue;
            }
            let m = e.metadata().map_err(|e| format!("{dir}/{name}: {e}"))?;
            out.push(Entry { name, dir: m.is_dir(), bytes: m.len(), modified: m.modified().seconds() });
        }
        out.sort_by(|a, b| a.name.cmp(&b.name));
        Ok(out)
    }

    /// Whether a path is there
    pub fn exists(&self, path: &str) -> bool {
        self.fs.exists(path).unwrap_or(false)
    }

    /// A file copied into `to`, a piece at a time; the bytes copied
    pub fn copy(&self, path: &str, to: &mut impl Write) -> Result<u64, String> {
        let mut f = self.fs.open(path).map_err(|e| format!("{path}: {e}"))?;
        let mut buf = vec![0u8; 1 << 20];
        let mut n = 0u64;
        loop {
            let got = f.read(&mut buf).map_err(|e| format!("{path}: {e}"))?;
            if got == 0 {
                return Ok(n);
            }
            to.write_all(&buf[..got]).map_err(|e| e.to_string())?;
            n += got as u64;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Cursor;

    /// A reader that, like a raw disk, refuses any read not in whole sectors
    struct RawLike(Cursor<Vec<u8>>);
    impl Read for RawLike {
        fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
            if self.0.position() % SECTOR != 0 || buf.len() as u64 % SECTOR != 0 {
                return Err(io::Error::new(io::ErrorKind::InvalidInput, "not whole sectors"));
            }
            self.0.read(buf)
        }
    }
    impl Seek for RawLike {
        fn seek(&mut self, to: SeekFrom) -> io::Result<u64> {
            self.0.seek(to)
        }
    }

    #[test]
    fn reads_are_whole_sectors() {
        let data: Vec<u8> = (0..4096u32).map(|i| (i % 251) as u8).collect();
        let mut d = RawLike(Cursor::new(data.clone()));
        assert_eq!(read_sectors(&mut d, 700, 900).unwrap(), data[700..1600]);
        let mut p = Part { disk: RawLike(Cursor::new(data.clone())), start: 1024, bytes: 3072 };
        let mut out = [0u8; 10];
        p.read(5, &mut out).unwrap();
        assert_eq!(out, data[1029..1039]);
        assert!(p.read(3070, &mut out).is_err());
    }

    #[test]
    fn no_table_no_partitions() {
        let mut d = RawLike(Cursor::new(vec![0u8; HEAD + 4096]));
        assert!(ext4_partitions(&mut d).unwrap().is_empty());
    }

    /// A card image made with mke2fs (tools: see the test's note), where the
    /// machine has one: ZYPEROS_EXT4_TEST_CARD, its folder holding card.img
    /// (STORAGE at 1 MiB: roms/gba/Pokemon.gba, roms/snes with 400 games,
    /// a hashed folder) and Pokemon.gba, the same file as made
    #[test]
    #[ignore]
    fn a_made_card() {
        let Ok(dir) = std::env::var("ZYPEROS_EXT4_TEST_CARD") else { return };
        let dir = std::path::PathBuf::from(dir);
        let img = std::fs::read(dir.join("card.img")).unwrap();
        let mut disk = RawLike(Cursor::new(img.clone()));
        let parts = ext4_partitions(&mut disk).unwrap();
        assert_eq!(parts.len(), 1);
        assert_eq!((parts[0].slot, parts[0].start, parts[0].label.as_str()), (0, 1 << 20, "STORAGE"));
        let card = Ext4Card::open(RawLike(Cursor::new(img)), &parts[0]).unwrap();
        let top: Vec<String> = card.list("/").unwrap().into_iter().map(|e| e.name).collect();
        assert!(top.contains(&"roms".into()) && top.contains(&"bios".into()), "{top:?}");
        let snes = card.list("/roms/snes").unwrap();
        assert_eq!(snes.iter().filter(|e| !e.dir).count(), 400);
        assert!(snes.iter().any(|e| e.dir && e.name == "Media Folder"));
        assert!(card.exists("/roms/snes/game 400.sfc") && !card.exists("/roms/snes/game 401.sfc"));
        let mut out = Vec::new();
        assert_eq!(card.copy("/roms/gba/Pokemon.gba", &mut out).unwrap(), 300_000);
        assert_eq!(out, std::fs::read(dir.join("Pokemon.gba")).unwrap());
        let gba = card.list("/roms/gba").unwrap();
        assert!(gba.iter().all(|e| e.modified > 1_700_000_000), "{gba:?}");
    }

    /// A real card image, where the machine has one: ZYPEROS_EXT4_IMAGE (the
    /// ROCKNIX release image's STORAGE, 2026-12-21). Run with --ignored --nocapture
    #[test]
    #[ignore]
    fn a_real_image() {
        let Ok(path) = std::env::var("ZYPEROS_EXT4_IMAGE") else { return };
        let mut f = std::fs::File::open(&path).unwrap();
        let parts = ext4_partitions(&mut f).unwrap();
        println!("{parts:?}");
        let p = parts.first().expect("an ext4 partition");
        let card = Ext4Card::open(std::fs::File::open(&path).unwrap(), p).unwrap();
        for e in card.list("/").unwrap() {
            println!("  {} {} {}", if e.dir { "d" } else { "-" }, e.bytes, e.name);
        }
    }
}
