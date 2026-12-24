// A card's exFAT partition, read by the installer itself, for the Migration
// Assistant: ROCKNIX and AURKNIX keep the player's games, saves and art on an
// exFAT partition marked FAT32 (type 0x0c) in the card's table, often left
// marked as in use ("dirty") by a handheld switched off without unmounting
// it. macOS mounts neither (proven on a disk image, 2026-12-21: a clean exFAT
// volume under 0x0c, and a dirty one under 0x07, both refused, even read
// only), so the partition is read here, the way ext4card.rs reads ext4:
// through the card's raw disk (device.rs: authopen on macOS), read only.
//
// Read as Microsoft's exFAT specification lays it out (learn.microsoft.com,
// "exFAT file system specification"): the boot sector (3.1), the FAT (4),
// and directory entry sets (6, 7.4 File, 7.6 Stream Extension, 7.7 File
// Name; 7.3 Volume Label). Nothing here writes, and a dirty volume reads the
// same as a clean one: its files are as the handheld left them.
//
// A raw disk is read in whole sectors only (macOS and Windows refuse
// anything else), as ext4card.rs.

use std::io::{self, Read, Seek, SeekFrom, Write};
use std::sync::Mutex;

use crate::ext4card::Entry;
use crate::writer::{table_of, HEAD, SECTOR};

/// One of a disk's exFAT partitions
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ExfatPartition {
    /// Its slot in the table, from 0
    pub slot: usize,
    /// Where it starts and how long it is, in bytes
    pub start: u64,
    pub bytes: u64,
    /// Its own name, from its root folder's Volume Label entry ("" for none)
    pub label: String,
}

/// `len` bytes at `at` from a disk read in whole sectors only
fn read_sectors<R: Read + Seek + ?Sized>(disk: &mut R, at: u64, len: usize) -> io::Result<Vec<u8>> {
    let first = at / SECTOR * SECTOR;
    let end = (at + len as u64).div_ceil(SECTOR) * SECTOR;
    let mut buf = vec![0u8; (end - first) as usize];
    disk.seek(SeekFrom::Start(first))?;
    disk.read_exact(&mut buf)?;
    let skip = (at - first) as usize;
    buf.drain(..skip);
    buf.truncate(len);
    Ok(buf)
}

fn le16(b: &[u8], o: usize) -> u16 {
    u16::from_le_bytes([b[o], b[o + 1]])
}
fn le32(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes(b[o..o + 4].try_into().unwrap())
}
fn le64(b: &[u8], o: usize) -> u64 {
    u64::from_le_bytes(b[o..o + 8].try_into().unwrap())
}

/// The exFAT partitions on a disk: each partition in its table whose boot
/// sector names exFAT ("EXFAT   " at 3), whatever its type in the table
pub fn exfat_partitions<R: Read + Seek>(disk: &mut R) -> io::Result<Vec<ExfatPartition>> {
    let head = read_sectors(disk, 0, HEAD)?;
    let Some(table) = table_of(&head) else { return Ok(Vec::new()) };
    let mut out = Vec::new();
    for (slot, p) in table.iter().enumerate() {
        let Some(p) = p else { continue };
        let start = p.start * SECTOR;
        let Ok(boot) = read_sectors(disk, start, 512) else { continue };
        if &boot[3..11] != b"EXFAT   " {
            continue;
        }
        let part = ExfatPartition { slot, start, bytes: p.sectors * SECTOR, label: String::new() };
        let label = Volume::read(&mut *disk, &part).ok().and_then(|v| v.label(&mut *disk).ok()).unwrap_or_default();
        out.push(ExfatPartition { label, ..part });
    }
    Ok(out)
}

/// The volume's layout, from its boot sector (specification 3.1)
#[derive(Debug, Clone)]
struct Volume {
    /// The partition's start on the disk, in bytes
    start: u64,
    bytes_per_cluster: u64,
    /// The FAT's place and length, in bytes from the partition's start
    fat_at: u64,
    fat_len: u64,
    /// The cluster heap's place, in bytes from the partition's start
    heap_at: u64,
    cluster_count: u32,
    root_cluster: u32,
}

impl Volume {
    fn read<R: Read + Seek + ?Sized>(disk: &mut R, p: &ExfatPartition) -> Result<Volume, String> {
        let boot = read_sectors(disk, p.start, 512).map_err(|e| format!("Reading the card: {e}"))?;
        if &boot[3..11] != b"EXFAT   " || boot[510..512] != [0x55, 0xAA] {
            return Err("That partition is not exFAT.".into());
        }
        let (bps_shift, spc_shift) = (boot[108] as u32, boot[109] as u32);
        // (the specification's ranges: sectors of 512 to 4096 bytes, clusters of at most 32 MB)
        if !(9..=12).contains(&bps_shift) || bps_shift + spc_shift > 25 {
            return Err("The card's exFAT partition has a boot sector this installer does not know.".into());
        }
        let bytes_per_sector = 1u64 << bps_shift;
        let v = Volume {
            start: p.start,
            bytes_per_cluster: bytes_per_sector << spc_shift,
            fat_at: le32(&boot, 80) as u64 * bytes_per_sector,
            fat_len: le32(&boot, 84) as u64 * bytes_per_sector,
            heap_at: le32(&boot, 88) as u64 * bytes_per_sector,
            cluster_count: le32(&boot, 92),
            root_cluster: le32(&boot, 96),
        };
        if v.root_cluster < 2 || v.root_cluster > v.cluster_count + 1 || v.fat_len < (v.cluster_count as u64 + 2) * 4 {
            return Err("The card's exFAT partition has a boot sector that does not add up.".into());
        }
        Ok(v)
    }

    /// Where a cluster's bytes start on the disk
    fn cluster_at(&self, c: u32) -> u64 {
        self.start + self.heap_at + (c as u64 - 2) * self.bytes_per_cluster
    }

    fn valid(&self, c: u32) -> bool {
        c >= 2 && c <= self.cluster_count + 1
    }

    /// The root folder's Volume Label entry (7.3), read on its own: the partitions' list needs no FAT
    fn label<R: Read + Seek + ?Sized>(&self, disk: &mut R) -> Result<String, String> {
        let bytes = read_sectors(disk, self.cluster_at(self.root_cluster), self.bytes_per_cluster as usize).map_err(|e| e.to_string())?;
        for e in bytes.chunks_exact(32) {
            match e[0] {
                0x00 => break,
                0x83 => {
                    let n = (e[1] as usize).min(11);
                    let units: Vec<u16> = (0..n).map(|i| le16(e, 2 + i * 2)).collect();
                    return Ok(String::from_utf16_lossy(&units));
                }
                _ => {}
            }
        }
        Ok(String::new())
    }
}

/// A file or folder, from its directory entry set
#[derive(Debug, Clone)]
struct Item {
    name: String,
    dir: bool,
    /// Its length, and how much of it was written: past that, it reads as zeros (7.6.4)
    bytes: u64,
    valid: u64,
    first: u32,
    /// Its clusters one after another, with no FAT chain to follow (7.6.1, NoFatChain)
    contiguous: bool,
    modified: i64,
}

/// An exFAT partition opened for reading
pub struct ExfatCard {
    disk: Mutex<Box<dyn ReadSeek + Send>>,
    vol: Volume,
    /// The FAT, read whole when opened: 4 bytes a cluster (a 50 GB card of
    /// 128 KB clusters: 1.6 MB)
    fat: Vec<u8>,
    /// Each folder's items once read, by its first cluster: a path is found from the top, and the Migration
    /// Assistant asks of 50,000 files (the AURKNIX card, 2026-12-21: 82 s with every folder read again each time).
    /// The card is read only, so what was read stays true
    folders: Mutex<std::collections::HashMap<u32, Vec<Item>>>,
}

pub trait ReadSeek: Read + Seek {}
impl<T: Read + Seek> ReadSeek for T {}

impl ExfatCard {
    /// The partition `p` of `disk`
    pub fn open<R: Read + Seek + Send + 'static>(mut disk: R, p: &ExfatPartition) -> Result<ExfatCard, String> {
        let name = if p.label.is_empty() { "exFAT".to_string() } else { p.label.clone() };
        let vol = Volume::read(&mut disk, p).map_err(|e| format!("The card's {name} partition could not be read: {e}"))?;
        let fat = read_sectors(&mut disk, vol.start + vol.fat_at, ((vol.cluster_count as u64 + 2) * 4) as usize)
            .map_err(|e| format!("The card's {name} partition could not be read: {e}"))?;
        Ok(ExfatCard { disk: Mutex::new(Box::new(disk)), vol, fat, folders: Mutex::new(std::collections::HashMap::new()) })
    }

    /// The clusters of a chain from `first`, as many as `bytes` needs:
    /// following the FAT, or one after another
    fn clusters(&self, first: u32, bytes: u64, contiguous: bool) -> Result<Vec<u32>, String> {
        let want = bytes.div_ceil(self.vol.bytes_per_cluster) as usize;
        let mut out = Vec::with_capacity(want);
        if want == 0 || first == 0 {
            return Ok(out);
        }
        let mut c = first;
        while out.len() < want {
            if !self.vol.valid(c) {
                return Err("A file on the card's exFAT partition runs past its end.".into());
            }
            out.push(c);
            if out.len() == want {
                break;
            }
            c = if contiguous { c + 1 } else { le32(&self.fat, c as usize * 4) };
        }
        Ok(out)
    }

    /// A folder's clusters: its length is its chain's (a folder's stream may say 0 for the root)
    fn folder_clusters(&self, first: u32, bytes: u64, contiguous: bool) -> Result<Vec<u32>, String> {
        if contiguous || bytes > 0 {
            return self.clusters(first, bytes, contiguous);
        }
        let mut out = Vec::new();
        let mut c = first;
        while self.vol.valid(c) {
            if out.len() > self.vol.cluster_count as usize {
                return Err("A folder on the card's exFAT partition loops.".into());
            }
            out.push(c);
            c = le32(&self.fat, c as usize * 4);
        }
        Ok(out)
    }

    fn read_cluster(&self, c: u32, len: usize) -> io::Result<Vec<u8>> {
        let mut disk = self.disk.lock().unwrap_or_else(|p| p.into_inner());
        read_sectors(&mut **disk, self.vol.cluster_at(c), len)
    }

    /// A folder's items, read once (folders)
    fn items_in(&self, first: u32, bytes: u64, contiguous: bool) -> Result<Vec<Item>, String> {
        if let Some(v) = self.folders.lock().unwrap_or_else(|p| p.into_inner()).get(&first) {
            return Ok(v.clone());
        }
        let v = self.read_items(first, bytes, contiguous)?;
        self.folders.lock().unwrap_or_else(|p| p.into_inner()).insert(first, v.clone());
        Ok(v)
    }

    /// A folder's items, from its entry sets (6.3): a File entry, its Stream Extension, then its File Name entries
    fn read_items(&self, first: u32, bytes: u64, contiguous: bool) -> Result<Vec<Item>, String> {
        let mut raw = Vec::new();
        for c in self.folder_clusters(first, bytes, contiguous)? {
            raw.extend(self.read_cluster(c, self.vol.bytes_per_cluster as usize).map_err(|e| format!("Reading the card: {e}"))?);
        }
        let mut out = Vec::new();
        let entries: Vec<&[u8]> = raw.chunks_exact(32).collect();
        let mut i = 0;
        while i < entries.len() {
            let e = entries[i];
            if e[0] == 0x00 {
                break;
            }
            if e[0] != 0x85 {
                i += 1;
                continue;
            }
            let secondary = e[1] as usize;
            let set = &entries[i + 1..(i + 1 + secondary).min(entries.len())];
            i += 1 + secondary;
            let Some(stream) = set.first().filter(|s| s[0] == 0xC0) else { continue };
            let name_len = stream[3] as usize;
            let mut units = Vec::with_capacity(name_len);
            for n in set.iter().skip(1).filter(|n| n[0] == 0xC1) {
                for k in 0..15 {
                    if units.len() < name_len {
                        units.push(le16(n, 2 + k * 2));
                    }
                }
            }
            let name = String::from_utf16_lossy(&units);
            if name.is_empty() {
                continue;
            }
            out.push(Item {
                name,
                dir: le16(e, 4) & 0x10 != 0,
                bytes: le64(stream, 24),
                valid: le64(stream, 8),
                first: le32(stream, 20),
                contiguous: stream[1] & 0x02 != 0,
                modified: timestamp(le32(e, 12), e[21], e[24]),
            });
        }
        Ok(out)
    }

    /// The item at a path ("/" and "" its top), its names matched as exFAT does, letter case aside
    fn find(&self, path: &str) -> Result<Option<Item>, String> {
        let mut here = Item {
            name: String::new(),
            dir: true,
            bytes: 0,
            valid: 0,
            first: self.vol.root_cluster,
            contiguous: false,
            modified: 0,
        };
        for part in path.split('/').filter(|p| !p.is_empty()) {
            if !here.dir {
                return Ok(None);
            }
            let want = part.to_uppercase();
            match self.items_in(here.first, here.bytes, here.contiguous)?.into_iter().find(|it| it.name.to_uppercase() == want) {
                Some(it) => here = it,
                None => return Ok(None),
            }
        }
        Ok(Some(here))
    }

    /// The names in a folder ("/" for its top), the ._ files macOS leaves left out
    pub fn list(&self, dir: &str) -> Result<Vec<Entry>, String> {
        let Some(d) = self.find(dir)?.filter(|d| d.dir) else { return Err(format!("{dir}: not a folder on the card")) };
        let mut out: Vec<Entry> = self
            .items_in(d.first, d.bytes, d.contiguous)?
            .into_iter()
            .filter(|it| !it.name.starts_with("._"))
            .map(|it| Entry { name: it.name, dir: it.dir, bytes: if it.dir { 0 } else { it.bytes }, modified: it.modified })
            .collect();
        out.sort_by(|a, b| a.name.cmp(&b.name));
        Ok(out)
    }

    /// Whether a path is there
    pub fn exists(&self, path: &str) -> bool {
        matches!(self.find(path), Ok(Some(_)))
    }

    /// A file copied into `to`, a cluster at a time; the bytes copied
    pub fn copy(&self, path: &str, to: &mut impl Write) -> Result<u64, String> {
        let f = self.find(path)?.filter(|f| !f.dir).ok_or_else(|| format!("{path}: not on the card"))?;
        let bpc = self.vol.bytes_per_cluster;
        let mut left = f.bytes;
        let mut at = 0u64;
        for c in self.clusters(f.first, f.valid.min(f.bytes), f.contiguous)? {
            let n = bpc.min(f.valid - at) as usize;
            let buf = self.read_cluster(c, n.div_ceil(SECTOR as usize) * SECTOR as usize).map_err(|e| format!("{path}: {e}"))?;
            to.write_all(&buf[..n]).map_err(|e| e.to_string())?;
            at += n as u64;
            left -= n as u64;
        }
        // (past what was written: zeros, 7.6.4)
        let zeros = vec![0u8; 1 << 16];
        while left > 0 {
            let n = left.min(zeros.len() as u64) as usize;
            to.write_all(&zeros[..n]).map_err(|e| e.to_string())?;
            left -= n as u64;
        }
        Ok(f.bytes)
    }
}

/// An exFAT timestamp (7.4.8) and its UTC offset (7.4.10), in seconds since 1970: in UTC where the offset is given,
/// else as written
fn timestamp(t: u32, tens_ms: u8, utc: u8) -> i64 {
    let sec = ((t & 0x1F) * 2) as i64 + (tens_ms as i64 / 100);
    let min = ((t >> 5) & 0x3F) as i64;
    let hour = ((t >> 11) & 0x1F) as i64;
    let day = ((t >> 16) & 0x1F) as i64;
    let month = ((t >> 21) & 0x0F) as i64;
    let year = ((t >> 25) & 0x7F) as i64 + 1980;
    if day == 0 || month == 0 {
        return 0;
    }
    let local = days_from_civil(year, month, day) * 86400 + hour * 3600 + min * 60 + sec;
    if utc & 0x80 != 0 {
        // 15-minute steps, a 7-bit signed number
        let steps = ((utc & 0x7F) as i8) << 1 >> 1;
        local - steps as i64 * 15 * 60
    } else {
        local
    }
}

/// Days since 1970-01-01 of a date (Howard Hinnant's days_from_civil)
fn days_from_civil(y: i64, m: i64, d: i64) -> i64 {
    let y = if m <= 2 { y - 1 } else { y };
    let era = if y >= 0 { y } else { y - 399 } / 400;
    let yoe = y - era * 400;
    let doy = (153 * (if m > 2 { m - 3 } else { m + 9 }) + 2) / 5 + d - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    era * 146097 + doe - 719468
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

    /// A small exFAT volume made here, as the specification lays one out: 512-byte sectors, 4 KB clusters, one
    /// FAT; its folders and files given as (path, bytes, contiguous). Only what a reader reads: no allocation
    /// bitmap or up-case table entries, no checksums
    struct Made {
        img: Vec<u8>,
        next: u32,
        fat_at: usize,
        heap_at: usize,
    }
    const CL: usize = 4096;
    impl Made {
        fn new(clusters: u32) -> Made {
            let fat_at = 24 * 512;
            let fat_len = ((clusters as usize + 2) * 4).div_ceil(512) * 512;
            let heap_at = fat_at + fat_len;
            let mut img = vec![0u8; heap_at + clusters as usize * CL];
            let b = &mut img[..512];
            b[3..11].copy_from_slice(b"EXFAT   ");
            b[72..80].copy_from_slice(&((heap_at / 512 + clusters as usize * 8) as u64).to_le_bytes());
            b[80..84].copy_from_slice(&((fat_at / 512) as u32).to_le_bytes());
            b[84..88].copy_from_slice(&((fat_len / 512) as u32).to_le_bytes());
            b[88..92].copy_from_slice(&((heap_at / 512) as u32).to_le_bytes());
            b[92..96].copy_from_slice(&clusters.to_le_bytes());
            b[96..100].copy_from_slice(&2u32.to_le_bytes());
            b[106] = 0x02; // dirty, as the AURKNIX card was
            b[108] = 9;
            b[109] = 3;
            b[110] = 1;
            b[510] = 0x55;
            b[511] = 0xAA;
            let mut m = Made { img, next: 3, fat_at, heap_at };
            m.fat(2, 0xFFFF_FFFF);
            m
        }
        fn fat(&mut self, c: u32, v: u32) {
            let o = self.fat_at + c as usize * 4;
            self.img[o..o + 4].copy_from_slice(&v.to_le_bytes());
        }
        fn at(&self, c: u32) -> usize {
            self.heap_at + (c as usize - 2) * CL
        }
        /// `n` clusters, chained in the FAT unless contiguous; the first
        fn alloc(&mut self, n: usize, contiguous: bool) -> u32 {
            let first = self.next;
            // (a chained file's clusters given out of order, every other one, so a wrong walk reads wrong bytes)
            let list: Vec<u32> = if contiguous || n < 2 {
                (0..n as u32).map(|k| first + k).collect()
            } else {
                let mut l: Vec<u32> = (0..n as u32).map(|k| first + k).collect();
                l.swap(0, 1);
                l
            };
            self.next += n.max(1) as u32;
            if !contiguous {
                for w in list.windows(2) {
                    self.fat(w[0], w[1]);
                }
                if let Some(l) = list.last() {
                    self.fat(*l, 0xFFFF_FFFF);
                }
            }
            list[0]
        }
        /// An entry set for `name` in the folder at cluster `dir` (one cluster), at slot `slot`
        #[allow(clippy::too_many_arguments)]
        fn entry(&mut self, dir: u32, slot: &mut usize, name: &str, folder: bool, first: u32, bytes: u64, valid: u64, contiguous: bool, stamp: u32, utc: u8) {
            let units: Vec<u16> = name.encode_utf16().collect();
            let names = units.len().div_ceil(15);
            let base = self.at(dir) + *slot * 32;
            let mut file = [0u8; 32];
            file[0] = 0x85;
            file[1] = (1 + names) as u8;
            file[4..6].copy_from_slice(&(if folder { 0x10u16 } else { 0x20 }).to_le_bytes());
            file[12..16].copy_from_slice(&stamp.to_le_bytes());
            file[24] = utc;
            let mut stream = [0u8; 32];
            stream[0] = 0xC0;
            stream[1] = 0x01 | if contiguous { 0x02 } else { 0 };
            stream[3] = units.len() as u8;
            stream[8..16].copy_from_slice(&valid.to_le_bytes());
            stream[20..24].copy_from_slice(&first.to_le_bytes());
            stream[24..32].copy_from_slice(&bytes.to_le_bytes());
            self.img[base..base + 32].copy_from_slice(&file);
            self.img[base + 32..base + 64].copy_from_slice(&stream);
            for k in 0..names {
                let mut n = [0u8; 32];
                n[0] = 0xC1;
                for (j, u) in units.iter().skip(k * 15).take(15).enumerate() {
                    n[2 + j * 2..4 + j * 2].copy_from_slice(&u.to_le_bytes());
                }
                let o = base + 64 + k * 32;
                self.img[o..o + 32].copy_from_slice(&n);
            }
            *slot += 2 + names;
        }
        fn file(&mut self, dir: u32, slot: &mut usize, name: &str, data: &[u8], valid: usize, contiguous: bool) {
            let first = if data.is_empty() { 0 } else { self.alloc(valid.div_ceil(CL).max(1), contiguous) };
            // the written part only, cluster by cluster along the chain
            let mut c = first;
            for (k, piece) in data[..valid].chunks(CL).enumerate() {
                let o = self.at(c);
                self.img[o..o + piece.len()].copy_from_slice(piece);
                if k + 1 < valid.div_ceil(CL) {
                    c = if contiguous { c + 1 } else { le32(&self.img, self.fat_at + c as usize * 4) };
                }
            }
            // 2026-12-21 13:51:20, UTC-5 (offset valid: -20 steps of 15 minutes)
            let stamp = ((2026 - 1980) << 25) | (12 << 21) | (21 << 16) | (13 << 11) | (51 << 5) | 10;
            self.entry(dir, slot, name, false, first, data.len() as u64, valid as u64, contiguous, stamp, 0x80 | (-20i8 as u8 & 0x7F));
        }
        fn folder(&mut self, dir: u32, slot: &mut usize, name: &str) -> u32 {
            let c = self.alloc(1, false);
            self.entry(dir, slot, name, true, c, CL as u64, CL as u64, false, 0, 0);
            c
        }
        fn label(&mut self, slot: &mut usize, label: &str) {
            let o = self.at(2) + *slot * 32;
            let units: Vec<u16> = label.encode_utf16().collect();
            self.img[o] = 0x83;
            self.img[o + 1] = units.len() as u8;
            for (j, u) in units.iter().enumerate() {
                self.img[o + 2 + j * 2..o + 4 + j * 2].copy_from_slice(&u.to_le_bytes());
            }
            *slot += 1;
        }
    }

    /// A card: an MBR with the partition at 1 MiB, marked FAT32 (0x0c) as ROCKNIX's and AURKNIX's is
    fn card(vol: &[u8]) -> Vec<u8> {
        let mut img = vec![0u8; (1 << 20) + vol.len()];
        let e = 446;
        img[e + 4] = 0x0c;
        img[e + 8..e + 12].copy_from_slice(&2048u32.to_le_bytes());
        img[e + 12..e + 16].copy_from_slice(&((vol.len() / 512) as u32).to_le_bytes());
        img[510] = 0x55;
        img[511] = 0xAA;
        img[1 << 20..].copy_from_slice(vol);
        img
    }

    fn made() -> (Vec<u8>, Vec<u8>, Vec<u8>) {
        let mut m = Made::new(64);
        let mut root = 0;
        m.label(&mut root, "GAMES");
        let roms = m.folder(2, &mut root, "roms");
        let mut r = 0;
        let gba = m.folder(roms, &mut r, "gba");
        let mut g = 0;
        // chained over 3 clusters, out of order; contiguous over 2; a long name over 2 name entries; part written
        let a: Vec<u8> = (0..10_000u32).map(|i| (i % 251) as u8).collect();
        let b: Vec<u8> = (0..5_000u32).map(|i| (i % 13) as u8).collect();
        m.file(gba, &mut g, "Golden Sun.gba", &a, a.len(), false);
        m.file(gba, &mut g, "Advance Wars (USA).gba", &b, b.len(), true);
        let mut half = b.clone();
        for x in &mut half[3000..] {
            *x = 0;
        }
        m.file(gba, &mut g, "Half.srm", &half, 3000, false);
        m.file(gba, &mut g, "._Golden Sun.gba", b"apple", 5, false);
        m.file(2, &mut root, "Empty.txt", b"", 0, false);
        (card(&m.img), a, b)
    }

    #[test]
    fn found_and_read_as_a_raw_disk_is() {
        let (img, a, b) = made();
        let parts = exfat_partitions(&mut RawLike(Cursor::new(img.clone()))).unwrap();
        assert_eq!(parts.len(), 1);
        assert_eq!((parts[0].slot, parts[0].start, parts[0].label.as_str()), (0, 1 << 20, "GAMES"));
        let card = ExfatCard::open(RawLike(Cursor::new(img)), &parts[0]).unwrap();
        let top: Vec<String> = card.list("/").unwrap().into_iter().map(|e| e.name).collect();
        assert_eq!(top, ["Empty.txt", "roms"]);
        let gba = card.list("/roms/gba").unwrap();
        let names: Vec<&str> = gba.iter().map(|e| e.name.as_str()).collect();
        assert_eq!(names, ["Advance Wars (USA).gba", "Golden Sun.gba", "Half.srm"]);
        assert_eq!(gba[1].bytes, 10_000);
        // 2026-12-21 13:51:20 at UTC-5 is 18:51:20 UTC
        assert_eq!(gba[1].modified, 1_797_879_080);
        let read = |p: &str| {
            let mut out = Vec::new();
            let n = card.copy(p, &mut out).unwrap();
            assert_eq!(n as usize, out.len());
            out
        };
        assert_eq!(read("/roms/gba/Golden Sun.gba"), a);
        assert_eq!(read("/roms/gba/Advance Wars (USA).gba"), b);
        let half = read("/roms/gba/Half.srm");
        assert_eq!(&half[..3000], &b[..3000]);
        assert!(half[3000..].iter().all(|x| *x == 0) && half.len() == 5000);
        assert_eq!(read("/Empty.txt"), b"");
        // names as exFAT matches them, letter case aside
        assert!(card.exists("/ROMS/GBA/golden sun.gba") && card.exists("roms") && !card.exists("/roms/nes"));
        assert!(card.list("/roms/gba/Golden Sun.gba").is_err());
    }

    #[test]
    fn a_disk_with_none() {
        let mut d = RawLike(Cursor::new(vec![0u8; HEAD + 4096]));
        assert!(exfat_partitions(&mut d).unwrap().is_empty());
    }

    #[test]
    fn timestamps() {
        // 1980-01-01 00:00:00, no offset
        assert_eq!(timestamp((1 << 21) | (1 << 16), 0, 0), days_from_civil(1980, 1, 1) * 86400);
        assert_eq!(days_from_civil(1970, 1, 1), 0);
        assert_eq!(days_from_civil(2000, 3, 1), 11017);
        // +1 hour (4 steps): an hour earlier in UTC
        let t = (46 << 25) | (6 << 21) | (1 << 16) | (12 << 11);
        assert_eq!(timestamp(t, 0, 0x80 | 4), timestamp(t, 0, 0) - 3600);
        assert_eq!(timestamp(0, 0, 0), 0);
    }

    /// An exFAT image made by this computer's own formatter, where the machine has one: ZYPEROS_EXFAT_IMAGE
    /// (a raw image, its partition table and one exFAT partition), with ZYPEROS_EXFAT_FILES, a folder holding
    /// the same files as its top. Run with --ignored
    #[test]
    #[ignore]
    fn a_formatted_image() {
        let Ok(path) = std::env::var("ZYPEROS_EXFAT_IMAGE") else { return };
        let files = std::path::PathBuf::from(std::env::var("ZYPEROS_EXFAT_FILES").unwrap());
        let parts = exfat_partitions(&mut std::fs::File::open(&path).unwrap()).unwrap();
        let card = ExfatCard::open(std::fs::File::open(&path).unwrap(), &parts[0]).unwrap();
        fn walk(card: &ExfatCard, files: &std::path::Path, dir: &str, n: &mut usize) {
            for e in card.list(if dir.is_empty() { "/" } else { dir }).unwrap() {
                if e.name.starts_with('.') {
                    continue;
                }
                let p = format!("{dir}/{}", e.name);
                let here = files.join(p.trim_start_matches('/'));
                if e.dir {
                    walk(card, files, &p, n);
                    continue;
                }
                let mut out = Vec::new();
                card.copy(&p, &mut out).unwrap();
                assert_eq!(out, std::fs::read(&here).unwrap(), "{p}");
                let m = std::fs::metadata(&here).unwrap().modified().unwrap().duration_since(std::time::UNIX_EPOCH).unwrap().as_secs() as i64;
                assert!((e.modified - m).abs() <= 2, "{p}: {} vs {m}", e.modified);
                *n += 1;
            }
        }
        let mut n = 0;
        walk(&card, &files, "", &mut n);
        println!("{} ({}): {n} files the same", parts[0].label, path);
        assert!(n > 0);
    }
}
