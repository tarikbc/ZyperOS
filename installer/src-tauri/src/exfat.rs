// The card's games partition, ZYPEROS, formatted exFAT here, as the handheld's
// first start formats it (plastron's datapart: `mkfs.exfat -c 32K -L ZYPEROS`,
// exfatprogs 1.2.9, the version every image carries), so a card this
// installer writes goes into the handheld with its games already on it.
//
// What exfatprogs 1.2.9's quick format writes, byte for byte but for the
// volume serial (a new one each time, as mkfs.exfat makes): zeros from the
// partition's start to the end of the root folder's cluster, and over them
//
// - the boot region and its copy (sectors 0-11 and 12-23): the boot sector,
//   eight extended boot sectors, the OEM and the reserved sector, and the
//   checksum sector;
// - the FAT at 1 MiB from a partition that starts on a 1 MiB boundary (its
//   boundary_align, counted from the disk's start, as mkfs.exfat counts it on
//   a partition), sized for every cluster the partition could hold; its
//   first entries: the media's, then the chains of the allocation bitmap,
//   the up-case table and the root folder;
// - the cluster heap on the next 1 MiB boundary after the FAT: the
//   allocation bitmap from cluster 2, the up-case table after it, the root
//   folder after that, one cluster each but the bitmap;
// - the root folder's entries: the label, an unused entry where a volume
//   GUID could go, the bitmap's and the up-case table's.
//
// And one thing the first start adds once the partition is made: an empty
// `.metadata_never_index` at the top, which keeps a Mac from indexing the
// whole card (datapart's `touch`). Here it is in the root folder before any
// computer mounts the volume, so the first mount is already not indexed.
//
// The up-case table is exfatprogs's default (include/upcase_table.h, GPL-2.0
// or later, Namjae Jeon), the one the exFAT specification recommends:
// exfat-upcase.bin, checked against its checksum, 0xE619D30D, as mkfs.exfat
// writes it into the table's entry.
//
// Nothing here touches a card: `Volume` says what goes where, and
// `fill` gives any stretch of it, so the writer writes it and reads it back in
// chunks as it does the image.

use std::time::{SystemTime, UNIX_EPOCH};

use crate::squashfs::Node;

const SECTOR: u64 = 512;
/// mkfs.exfat -c 32K (datapart): Linux reads a folder a cluster at a time
pub const CLUSTER: u64 = 32 << 10;
/// exfatprogs's DEFAULT_BOUNDARY_ALIGNMENT
const ALIGN: u64 = 1 << 20;
/// The cluster heap's first cluster's number
const FIRST_CLUSTER: u64 = 2;
/// exfatprogs's EXFAT_MAX_NUM_CLUSTER
const MAX_CLUSTERS: u64 = 0xFFFF_FFF5;
const EOF_CLUSTER: u32 = 0xFFFF_FFFF;

pub const UPCASE: &[u8] = include_bytes!("exfat-upcase.bin");
const UPCASE_SUM: u32 = 0xE619_D30D;

/// The label the handheld's games partition has (datapart's DATA_LABEL)
pub const LABEL: &str = "ZYPEROS";
/// The empty file the first start leaves at the top (datapart)
pub const NEVER_INDEX: &str = ".metadata_never_index";

/// A volume to be made: where everything is, in bytes from the partition's
/// start, and the few small things written over the zeros.
#[derive(Debug)]
pub struct Volume {
    /// The partition's first sector on the disk, and its length in sectors
    pub start: u64,
    pub sectors: u64,
    pub fat_at: u64,
    pub fat_len: u64,
    pub heap_at: u64,
    pub clusters: u32,
    pub bitmap_len: u64,
    pub upcase_cluster: u32,
    pub root_cluster: u32,
    /// Zeros from the partition's start to here, the end of the last
    /// folder's clusters, with `patches` over them: everything but the
    /// files' bytes
    pub len: u64,
    patches: Vec<(u64, Vec<u8>)>,
    /// Each file with any bytes: its node in the tree given, where its bytes
    /// go from the partition's start, and its length
    pub files: Vec<(usize, u64, u64)>,
    /// Clusters in use: the bitmap's, up-case table's, folders' and files'
    pub used: u64,
}

fn round_up(n: u64, to: u64) -> u64 {
    n.div_ceil(to) * to
}

/// exFAT's checksum (boot region, up-case table): a rotate right and add
fn sum32(sum: u32, data: &[u8], skip: &[usize]) -> u32 {
    data.iter()
        .enumerate()
        .filter(|(i, _)| !skip.contains(i))
        .fold(sum, |s, (_, &b)| s.rotate_right(1).wrapping_add(u32::from(b)))
}

/// A file's name hash, over its name up-cased by the volume's table
fn name_hash(name: &[u16], up: &[u16]) -> u16 {
    let mut h: u16 = 0;
    for &c in name {
        let u = up.get(c as usize).copied().unwrap_or(c);
        for b in u.to_le_bytes() {
            h = h.rotate_right(1).wrapping_add(u16::from(b));
        }
    }
    h
}

/// The up-case table unpacked: a run of identities is 0xFFFF and its length
fn upcase_map() -> Vec<u16> {
    let words: Vec<u16> = UPCASE.as_chunks::<2>().0.iter().map(|w| u16::from_le_bytes(*w)).collect();
    let mut out = Vec::with_capacity(0x10000);
    let mut i = 0;
    while i < words.len() && out.len() < 0x10000 {
        if words[i] == 0xFFFF && i + 1 < words.len() {
            for _ in 0..words[i + 1] {
                let c = out.len() as u16;
                out.push(c);
            }
            i += 2;
        } else {
            out.push(words[i]);
            i += 1;
        }
    }
    out
}

/// A time as exFAT keeps one: its 2-second time and date, and its 10 ms
/// remainder, in UTC (the offset byte says so)
fn timestamp(unix: u64) -> (u32, u8) {
    let days = (unix / 86_400) as i64;
    let secs = unix % 86_400;
    // Days to a civil date (Howard Hinnant's)
    let z = days + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let day = (doy - (153 * mp + 2) / 5 + 1) as u32;
    let month = if mp < 10 { mp + 3 } else { mp - 9 } as u32;
    let year = (yoe + era * 400 + i64::from(month <= 2)) as u32;
    let year = year.clamp(1980, 1980 + 127);
    let (h, m, s) = ((secs / 3600) as u32, ((secs / 60) % 60) as u32, (secs % 60) as u32);
    let stamp = ((year - 1980) << 25) | (month << 21) | (day << 16) | (h << 11) | (m << 5) | (s / 2);
    (stamp, ((s % 2) * 100) as u8)
}

/// A file's or folder's entries in its folder, as Linux's exFAT writes
/// them: the file entry with `attributes` and the time, the stream entry
/// (allocation possible, its clusters in the FAT, `first` its first or 0
/// with none, `len` its length), then its name, 15 characters an entry, and
/// the set's checksum over them all
fn entry_set(name: &[u16], attributes: u16, first: u32, len: u64, (stamp, ms10): (u32, u8), up: &[u16]) -> Vec<u8> {
    let names = name.len().div_ceil(15);
    let mut set = vec![0u8; 32 * (2 + names)];
    {
        let f = &mut set[..32];
        f[0] = 0x85;
        f[1] = (1 + names) as u8;
        f[4..6].copy_from_slice(&attributes.to_le_bytes());
        for at in [8, 12, 16] {
            f[at..at + 4].copy_from_slice(&stamp.to_le_bytes());
        }
        f[20] = ms10;
        f[21] = ms10;
        // UTC: the offset's "valid" bit and an offset of 0
        f[22] = 0x80;
        f[23] = 0x80;
        f[24] = 0x80;
    }
    {
        let s = &mut set[32..64];
        s[0] = 0xC0;
        s[1] = 0x01; // AllocationPossible; its clusters chained in the FAT
        s[3] = name.len() as u8;
        s[4..6].copy_from_slice(&name_hash(name, up).to_le_bytes());
        s[8..16].copy_from_slice(&len.to_le_bytes());
        s[20..24].copy_from_slice(&first.to_le_bytes());
        s[24..32].copy_from_slice(&len.to_le_bytes());
    }
    for (k, part) in name.chunks(15).enumerate() {
        let e = &mut set[64 + 32 * k..96 + 32 * k];
        e[0] = 0xC1;
        for (j, c) in part.iter().enumerate() {
            e[2 + 2 * j..4 + 2 * j].copy_from_slice(&c.to_le_bytes());
        }
    }
    let sum = set.iter().enumerate().filter(|(i, _)| *i != 2 && *i != 3).fold(0u16, |s, (_, &b)| {
        s.rotate_right(1).wrapping_add(u16::from(b))
    });
    set[2..4].copy_from_slice(&sum.to_le_bytes());
    set
}

/// A name exFAT can hold: 1 to 255 UTF-16 units, none of its forbidden
/// characters (the controls and " * / : < > ? \ |)
fn exfat_name(name: &str) -> Option<Vec<u16>> {
    let units: Vec<u16> = name.encode_utf16().collect();
    let bad = |c: u16| c < 0x20 || b"\"*/:<>?\\|".iter().any(|&b| c == u16::from(b));
    (!units.is_empty() && units.len() <= 255 && !units.iter().any(|&c| bad(c))).then_some(units)
}

const DIRECTORY: u16 = 0x10;
const ARCHIVE: u16 = 0x20;

/// One folder of the volume: its path, and its names in order, each a
/// folder (its index) or a file (its node and length)
struct Folder {
    path: Vec<String>,
    names: Vec<(Vec<u16>, Child)>,
    first: u64,
    clusters: u64,
}

#[derive(Clone, Copy)]
enum Child {
    Folder(usize),
    File(usize, u64),
}

/// A folder's entry sets, in bytes
fn sets_len(names: &[(Vec<u16>, Child)]) -> u64 {
    names.iter().map(|(n, _)| 32 * (2 + n.len().div_ceil(15) as u64)).sum()
}

/// A new volume serial, as mkfs.exfat makes one from the clock, with a
/// little of this process's own randomness so two cards made in the same
/// second differ
pub fn new_serial() -> u32 {
    use std::hash::{BuildHasher, Hasher};
    let now = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default();
    let mut h = std::collections::hash_map::RandomState::new().build_hasher();
    h.write_u128(now.as_nanos());
    (h.finish() as u32) ^ (now.as_secs() as u32)
}

impl Volume {
    /// The volume for a partition of `sectors` from sector `start` of the
    /// disk, labeled ZYPEROS, with `serial`, and the folders and files in
    /// `tree` (squashfs.rs's, parents first, paths from the volume's top);
    /// `now` the time they and the empty file at the top are made at
    /// (seconds since 1970). The files' bytes are the caller's to write,
    /// where `files` says.
    pub fn new(start: u64, sectors: u64, serial: u32, now: u64, tree: &[Node]) -> Result<Volume, String> {
        let at = start * SECTOR;
        let size = sectors * SECTOR;
        // exfatprogs 1.2.9's exfat_build_mkfs_info, with bd->offset the
        // partition's start on the disk
        let fat_at = round_up(at + 24 * SECTOR, ALIGN) - at;
        let small = || "This card has no room for its games partition.".to_string();
        let max_clusters = size.checked_sub(fat_at + 8 + 1).ok_or_else(small)? / (CLUSTER + 4) + 1;
        let fat_len = round_up((max_clusters + 2) * 4, SECTOR);
        let heap_at = round_up(at + fat_at + fat_len, ALIGN) - at;
        if size <= heap_at {
            return Err(small());
        }
        let clusters = (size - heap_at) / CLUSTER;
        if clusters > MAX_CLUSTERS {
            return Err("This card is larger than its games partition can be.".into());
        }
        let bitmap_len = round_up(clusters, 8) / 8;
        let bitmap_clusters = round_up(bitmap_len, CLUSTER) / CLUSTER;
        let upcase_cluster = FIRST_CLUSTER + bitmap_clusters;
        let upcase_clusters = round_up(UPCASE.len() as u64, CLUSTER) / CLUSTER;
        let root_cluster = upcase_cluster + upcase_clusters;
        let up = upcase_map();

        // The folders, the top first, each with its names
        let mut folders = vec![Folder { path: Vec::new(), names: Vec::new(), first: 0, clusters: 0 }];
        let mut index: std::collections::HashMap<Vec<String>, usize> = [(Vec::new(), 0)].into();
        let never = exfat_name(NEVER_INDEX).unwrap();
        folders[0].names.push((never, Child::File(usize::MAX, 0)));
        for (n, node) in tree.iter().enumerate() {
            let (path, child) = match node {
                Node::Dir(p) => (p, Child::Folder(folders.len())),
                Node::File(p, len) => (p, Child::File(n, *len)),
            };
            let (name, parent) = path.split_last().ok_or_else(|| "A file with no name in ZyperOS's folder".to_string())?;
            let parent = *index.get(parent).ok_or_else(|| format!("{} comes before its folder", path.join("/")))?;
            let units = exfat_name(name).ok_or_else(|| format!("{} is not a name a card can hold", path.join("/")))?;
            let upper: Vec<u16> = units.iter().map(|&c| up.get(c as usize).copied().unwrap_or(c)).collect();
            let clash = folders[parent].names.iter().any(|(other, _)| {
                other.len() == upper.len() && other.iter().zip(&upper).all(|(&a, &b)| up.get(a as usize).copied().unwrap_or(a) == b)
            });
            if clash {
                return Err(format!("{} is there twice, for a card that does not tell capitals apart", path.join("/")));
            }
            folders[parent].names.push((units, child));
            if let Node::Dir(p) = node {
                index.insert(p.clone(), folders.len());
                folders.push(Folder { path: p.clone(), names: Vec::new(), first: 0, clusters: 0 });
            }
        }
        // Their clusters, from the root's, which mkfs.exfat puts after the
        // up-case table: a folder at least one, as Linux makes one; then each
        // file's, in the tree's order
        let mut next = root_cluster;
        for (i, f) in folders.iter_mut().enumerate() {
            let fixed = if i == 0 { 4 * 32 } else { 0 };
            f.first = next;
            f.clusters = round_up(fixed + sets_len(&f.names), CLUSTER).max(CLUSTER) / CLUSTER;
            next += f.clusters;
        }
        let len = heap_at + (next - FIRST_CLUSTER) * CLUSTER;
        let mut files = Vec::new();
        let mut file_first: std::collections::HashMap<usize, u64> = std::collections::HashMap::new();
        for (n, node) in tree.iter().enumerate() {
            if let Node::File(_, l) = node {
                if *l > 0 {
                    files.push((n, heap_at + (next - FIRST_CLUSTER) * CLUSTER, *l));
                    file_first.insert(n, next);
                    next = next.checked_add(l.div_ceil(CLUSTER)).ok_or_else(small)?;
                }
            }
        }
        let used = next - FIRST_CLUSTER;
        // Everything, and room for nothing else is fine: the card is full
        if used > clusters {
            return Err("This card is too small for ZyperOS.".into());
        }

        // The FAT: the media's two entries, then every chain
        let mut fat: Vec<u32> = vec![0xFFFF_FFF8, 0xFFFF_FFFF];
        fat.resize(next as usize, 0);
        let mut chain = |first: u64, count: u64| {
            for c in first..first + count {
                fat[c as usize] = if c + 1 < first + count { (c + 1) as u32 } else { EOF_CLUSTER };
            }
        };
        chain(FIRST_CLUSTER, bitmap_clusters);
        chain(upcase_cluster, upcase_clusters);
        for f in &folders {
            chain(f.first, f.clusters);
        }
        for &(n, _, l) in &files {
            chain(file_first[&n], l.div_ceil(CLUSTER));
        }

        let mut v = Volume {
            start,
            sectors,
            fat_at,
            fat_len,
            heap_at,
            clusters: clusters as u32,
            bitmap_len,
            upcase_cluster: upcase_cluster as u32,
            root_cluster: root_cluster as u32,
            len,
            patches: Vec::new(),
            files,
            used,
        };
        let boot = v.boot_region(serial);
        v.patches.push((0, boot.clone()));
        v.patches.push((12 * SECTOR, boot));
        v.patches.push((fat_at, fat.iter().flat_map(|e| e.to_le_bytes()).collect()));
        v.patches.push((heap_at, v.bitmap_head(used)));
        v.patches.push((v.cluster_at(upcase_cluster), UPCASE.to_vec()));
        let stamp = timestamp(now);
        for (i, f) in folders.iter().enumerate() {
            let mut bytes = if i == 0 { v.root_head() } else { Vec::new() };
            for (name, child) in &f.names {
                bytes.extend(match *child {
                    Child::Folder(k) => {
                        let d = &folders[k];
                        entry_set(name, DIRECTORY, d.first as u32, d.clusters * CLUSTER, stamp, &up)
                    }
                    Child::File(n, l) => {
                        let first = file_first.get(&n).map_or(0, |&c| c as u32);
                        entry_set(name, ARCHIVE, first, l, stamp, &up)
                    }
                });
            }
            debug_assert!(bytes.len() as u64 <= f.clusters * CLUSTER, "{:?}", f.path);
            v.patches.push((v.cluster_at(f.first), bytes));
        }
        Ok(v)
    }

    fn cluster_at(&self, n: u64) -> u64 {
        self.heap_at + (n - FIRST_CLUSTER) * CLUSTER
    }

    /// Sectors 0 to 11: the boot sector, eight extended boot sectors, the
    /// OEM and reserved sectors (zeros), and the checksum sector
    fn boot_region(&self, serial: u32) -> Vec<u8> {
        let mut r = vec![0u8; 12 * SECTOR as usize];
        {
            let b = &mut r[..512];
            b[0..3].copy_from_slice(&[0xEB, 0x76, 0x90]);
            b[3..11].copy_from_slice(b"EXFAT   ");
            b[64..72].copy_from_slice(&self.start.to_le_bytes());
            b[72..80].copy_from_slice(&self.sectors.to_le_bytes());
            b[80..84].copy_from_slice(&((self.fat_at / SECTOR) as u32).to_le_bytes());
            b[84..88].copy_from_slice(&((self.fat_len / SECTOR) as u32).to_le_bytes());
            b[88..92].copy_from_slice(&((self.heap_at / SECTOR) as u32).to_le_bytes());
            b[92..96].copy_from_slice(&self.clusters.to_le_bytes());
            b[96..100].copy_from_slice(&self.root_cluster.to_le_bytes());
            b[100..104].copy_from_slice(&serial.to_le_bytes());
            b[104] = 0; // revision 1.0: minor, then major
            b[105] = 1;
            b[108] = 9; // 512-byte sectors
            b[109] = (CLUSTER / SECTOR).trailing_zeros() as u8;
            b[110] = 1; // one FAT
            b[111] = 0x80;
            // b[112], the share in use, left 0 as 1.2.9 leaves it (1.4.5 writes
            // 0xFF, "not known"); Linux reads neither
            b[510] = 0x55;
            b[511] = 0xAA;
        }
        for s in 1..9 {
            let at = s * 512;
            r[at + 510] = 0x55;
            r[at + 511] = 0xAA;
        }
        let mut sum = sum32(0, &r[..512], &[106, 107, 112]);
        sum = sum32(sum, &r[512..11 * 512], &[]);
        for w in r[11 * 512..].as_chunks_mut::<4>().0 {
            w.copy_from_slice(&sum.to_le_bytes());
        }
        r
    }

    /// The bitmap's first bytes: the `used` clusters taken, the rest free
    fn bitmap_head(&self, used: u64) -> Vec<u8> {
        let mut b = vec![0xFFu8; (used / 8) as usize];
        if !used.is_multiple_of(8) {
            b.push((1u8 << (used % 8)) - 1);
        }
        b
    }

    /// The root folder's first entries: the label, the unused entry a
    /// volume GUID would take, the bitmap's and the up-case table's, as
    /// mkfs.exfat writes them
    fn root_head(&self) -> Vec<u8> {
        let mut e = vec![0u8; 32 * 4];
        e[0] = 0x83;
        let label: Vec<u16> = LABEL.encode_utf16().collect();
        e[1] = label.len() as u8;
        for (i, c) in label.iter().enumerate() {
            e[2 + 2 * i..4 + 2 * i].copy_from_slice(&c.to_le_bytes());
        }
        e[32] = 0x20; // EXFAT_GUID & ~EXFAT_INVAL: unused
        e[64] = 0x81;
        e[64 + 20..64 + 24].copy_from_slice(&(FIRST_CLUSTER as u32).to_le_bytes());
        e[64 + 24..64 + 32].copy_from_slice(&self.bitmap_len.to_le_bytes());
        e[96] = 0x82;
        e[96 + 4..96 + 8].copy_from_slice(&UPCASE_SUM.to_le_bytes());
        e[96 + 20..96 + 24].copy_from_slice(&self.upcase_cluster.to_le_bytes());
        e[96 + 24..96 + 32].copy_from_slice(&(UPCASE.len() as u64).to_le_bytes());
        e
    }

    /// The volume's bytes from `at`, as many as `buf` holds: zeros, and
    /// what goes over them there. Past `len` is not the format's.
    pub fn fill(&self, at: u64, buf: &mut [u8]) {
        buf.fill(0);
        let end = at + buf.len() as u64;
        for (p_at, data) in &self.patches {
            let p_end = p_at + data.len() as u64;
            let (from, to) = ((*p_at).max(at), p_end.min(end));
            if from < to {
                buf[(from - at) as usize..(to - at) as usize]
                    .copy_from_slice(&data[(from - p_at) as usize..(to - p_at) as usize]);
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The whole format, from the partition's start
    fn bytes(v: &Volume) -> Vec<u8> {
        let mut b = vec![0u8; v.len as usize];
        v.fill(0, &mut b);
        b
    }

    fn u32_at(b: &[u8], o: usize) -> u32 {
        u32::from_le_bytes(b[o..o + 4].try_into().unwrap())
    }

    #[test]
    fn the_up_case_table_is_exfatprogs() {
        assert_eq!(UPCASE.len(), 5836);
        assert_eq!(sum32(0, UPCASE, &[]), UPCASE_SUM);
        let up = upcase_map();
        assert_eq!(up.len(), 0x10000);
        assert_eq!(up[b'a' as usize], b'A' as u16);
        assert_eq!(up[b'Z' as usize], b'Z' as u16);
        assert_eq!(up[0xE9], 0xC9, "é is É");
    }

    // A card's games partition as the Pixel 2's and the R36S's layout puts
    // it (docs/updates.md): from sector 2260992, a 64 GB card's rest
    const START: u64 = 2_260_992;
    const SECTORS: u64 = 122_544_128 - START;

    #[test]
    fn laid_out_as_mkfs_exfat_lays_it_out() {
        let v = Volume::new(START, SECTORS, 0x1234_5678, 1_765_000_000, &[]).unwrap();
        // The FAT 1 MiB in (the partition starts on a 1 MiB boundary), the
        // heap on the next boundary after it
        assert_eq!(v.fat_at, ALIGN);
        assert_eq!(v.heap_at % ALIGN, 0);
        assert!(v.heap_at >= v.fat_at + v.fat_len);
        assert!(v.fat_len >= (u64::from(v.clusters) + 2) * 4);
        assert_eq!(u64::from(v.clusters), (SECTORS * 512 - v.heap_at) / CLUSTER);
        assert_eq!(v.upcase_cluster as u64, 2 + v.bitmap_len.div_ceil(CLUSTER));
        assert_eq!(v.root_cluster, v.upcase_cluster + 1);
        let b = bytes(&v);
        assert_eq!(&b[3..11], b"EXFAT   ");
        assert_eq!(u64::from_le_bytes(b[64..72].try_into().unwrap()), START);
        assert_eq!(b[109], 6, "32 KB clusters");
        assert_eq!(b[..12 * 512], b[12 * 512..24 * 512], "the boot region's copy");
        // The checksum sector, recomputed
        let sum = sum32(sum32(0, &b[..512], &[106, 107, 112]), &b[512..11 * 512], &[]);
        assert!(b[11 * 512..12 * 512].as_chunks::<4>().0.iter().all(|w| u32::from_le_bytes(*w) == sum));
        // The FAT's chains
        let fat = v.fat_at as usize;
        assert_eq!((u32_at(&b, fat), u32_at(&b, fat + 4)), (0xFFFF_FFF8, 0xFFFF_FFFF));
        assert_eq!(u32_at(&b, fat + 4 * v.root_cluster as usize), EOF_CLUSTER);
        assert_eq!(u32_at(&b, fat + 4 * (v.root_cluster as usize + 1)), 0, "free after the root");
        // The bitmap: exactly the clusters in use
        let used = v.root_cluster as usize - 1;
        let bm = &b[v.heap_at as usize..v.heap_at as usize + v.bitmap_len as usize];
        let set: usize = bm.iter().map(|x| x.count_ones() as usize).sum();
        assert_eq!(set, used);
        // The root: label, GUID's place, bitmap, up-case, then the file
        let root = v.cluster_at(v.root_cluster as u64) as usize;
        assert_eq!(b[root], 0x83);
        assert_eq!(b[root + 1], 7);
        assert_eq!(b[root + 32], 0x20);
        assert_eq!(b[root + 64], 0x81);
        assert_eq!(b[root + 96], 0x82);
        assert_eq!(u32_at(&b, root + 100), UPCASE_SUM);
        assert_eq!(b[root + 128], 0x85, "the empty file's set");
        assert_eq!(b[root + 128 + 1], 3, "a stream and two name entries: 21 characters");
        assert_eq!(b[root + 256..root + 288], [0u8; 32], "nothing after the set");
        assert_eq!(b.len() as u64, v.len);
    }

    #[test]
    fn the_empty_file_is_a_whole_entry_set() {
        let up = upcase_map();
        let name = exfat_name(NEVER_INDEX).unwrap();
        let set = entry_set(&name, ARCHIVE, 0, 0, timestamp(0), &up);
        assert_eq!(set.len(), 128);
        assert_eq!((set[0], set[32], set[64], set[96]), (0x85, 0xC0, 0xC1, 0xC1));
        let sum = set.iter().enumerate().filter(|(i, _)| *i != 2 && *i != 3).fold(0u16, |s, (_, &b)| {
            s.rotate_right(1).wrapping_add(u16::from(b))
        });
        assert_eq!(u16::from_le_bytes([set[2], set[3]]), sum);
        assert_eq!(set[32 + 3], 21);
        // The name hash over the up-cased name, as the spec's NameHash
        let upper: Vec<u16> = ".METADATA_NEVER_INDEX".encode_utf16().collect();
        assert_eq!(u16::from_le_bytes([set[36], set[37]]), name_hash(&upper, &up));
    }

    #[test]
    fn names_a_card_cannot_hold_are_refused() {
        assert!(exfat_name("a:b").is_none());
        assert!(exfat_name("").is_none());
        assert!(exfat_name(&"x".repeat(256)).is_none());
        assert!(exfat_name("Menu Music").is_some());
        let s = |p: &[&str]| p.iter().map(|x| x.to_string()).collect::<Vec<_>>();
        let twice = [Node::Dir(s(&["Roms"])), Node::Dir(s(&["roms"]))];
        assert!(Volume::new(START, SECTORS, 1, 0, &twice).unwrap_err().contains("twice"));
        let orphan = [Node::File(s(&["Roms", "a"]), 1)];
        assert!(Volume::new(START, SECTORS, 1, 0, &orphan).unwrap_err().contains("before its folder"));
    }

    #[test]
    fn a_tree_goes_in_folders_and_chains() {
        let s = |p: &[&str]| p.iter().map(|x| x.to_string()).collect::<Vec<_>>();
        let tree = [
            Node::Dir(s(&["ZyperOS"])),
            Node::File(s(&["ZyperOS", "launch.sh"]), 100),
            Node::File(s(&["ZyperOS", "big"]), 3 * CLUSTER + 1),
            Node::File(s(&["ZyperOS", "empty"]), 0),
            Node::Dir(s(&["Roms"])),
        ];
        let v = Volume::new(START, SECTORS, 1, 0, &tree).unwrap();
        let b = bytes(&v);
        let root = v.cluster_at(v.root_cluster as u64) as usize;
        // The root: mkfs.exfat's four, the empty file, then ZyperOS and Roms
        assert_eq!(b[root + 128], 0x85);
        let zy = root + 256;
        assert_eq!((b[zy], u16::from_le_bytes([b[zy + 4], b[zy + 5]])), (0x85, DIRECTORY));
        let zy_first = u32_at(&b, zy + 32 + 20);
        assert_eq!(zy_first, v.root_cluster + 1, "the next folder after the root");
        // ZyperOS's names, and where the files go: after the last folder
        let zf = v.cluster_at(zy_first as u64) as usize;
        assert_eq!(b[zf], 0x85);
        let launch_first = u32_at(&b, zf + 32 + 20);
        assert_eq!(v.files[0], (1, v.cluster_at(launch_first as u64), 100));
        assert_eq!(v.files[1].0, 2);
        assert_eq!(v.files[1].1, v.files[0].1 + CLUSTER);
        assert_eq!(v.len, v.files[0].1, "the files' bytes are the caller's");
        // Chains: big's four clusters one after the other, then the end
        let big = ((v.files[1].1 - v.heap_at) / CLUSTER + 2) as usize;
        let fat = |c: usize| u32_at(&b, v.fat_at as usize + 4 * c);
        assert_eq!((fat(big), fat(big + 1), fat(big + 2), fat(big + 3)), (big as u32 + 1, big as u32 + 2, big as u32 + 3, EOF_CLUSTER));
        // The empty one has no cluster; the bitmap holds them all
        assert_eq!(v.files.len(), 2);
        let used = big + 4 - 2;
        let bm = &b[v.heap_at as usize..v.heap_at as usize + v.bitmap_len as usize];
        assert_eq!(bm.iter().map(|x| x.count_ones() as usize).sum::<usize>(), used);
        // Too much for the card
        let huge = [Node::File(s(&["x"]), SECTORS * 512)];
        assert!(Volume::new(START, SECTORS, 1, 0, &huge).unwrap_err().contains("too small"));
    }

    #[test]
    fn a_time_is_exfats() {
        // 2026-12-14 15:30:45 UTC
        let (stamp, ms) = timestamp(1_797_262_245);
        assert_eq!(stamp >> 25, 2026 - 1980);
        assert_eq!((stamp >> 21) & 0xF, 12);
        assert_eq!((stamp >> 16) & 0x1F, 14);
        assert_eq!((stamp >> 11) & 0x1F, 15);
        assert_eq!((stamp >> 5) & 0x3F, 30);
        assert_eq!(stamp & 0x1F, 22);
        assert_eq!(ms, 100);
    }

    #[test]
    fn fill_gives_any_stretch_of_it() {
        let v = Volume::new(START, 8_000_000, 7, 0, &[]).unwrap();
        let whole = bytes(&v);
        for (at, n) in [(0u64, 4096usize), (5000, 70_000), (v.fat_at - 3, 10), (v.heap_at + 1, 100), (v.len - 64, 64)] {
            let mut part = vec![0xAAu8; n];
            v.fill(at, &mut part);
            assert_eq!(part, whole[at as usize..at as usize + n], "at {at}");
        }
    }

    #[test]
    fn too_small_is_said() {
        assert!(Volume::new(START, 2048, 1, 0, &[]).unwrap_err().contains("no room"));
    }

    /// A disk image with one partition formatted here, for a real checker:
    /// EXFAT_IMAGE=<file> cargo test exfat::tests::an_image -- --ignored
    /// (tools/exfat-check.sh runs fsck.exfat and mounts it)
    #[test]
    #[ignore]
    fn an_image() {
        use std::io::{Seek, SeekFrom, Write};
        let path = std::env::var("EXFAT_IMAGE").expect("EXFAT_IMAGE");
        let (start, sectors): (u64, u64) = (8192, 4_000_000);
        let v = Volume::new(start, sectors, new_serial(), 1_797_262_245, &[]).unwrap();
        let mut f = std::fs::File::create(&path).unwrap();
        f.set_len((start + sectors) * 512).unwrap();
        let mut mbr = [0u8; 512];
        mbr[446 + 4] = 0x07;
        mbr[446 + 8..446 + 12].copy_from_slice(&(start as u32).to_le_bytes());
        mbr[446 + 12..446 + 16].copy_from_slice(&(sectors as u32).to_le_bytes());
        mbr[510] = 0x55;
        mbr[511] = 0xAA;
        f.write_all(&mbr).unwrap();
        let mut buf = vec![0u8; v.len as usize];
        v.fill(0, &mut buf);
        f.seek(SeekFrom::Start(start * 512)).unwrap();
        f.write_all(&buf).unwrap();
    }

    /// The boot sector's fields for EXFAT_SECTORS, in hex, to compare with
    /// mkfs.exfat's on a file that size
    #[test]
    #[ignore]
    fn a_boot_sector() {
        let sectors: u64 = std::env::var("EXFAT_SECTORS").unwrap().parse().unwrap();
        let v = Volume::new(0, sectors, 0, 0, &[]).unwrap();
        let mut b = vec![0u8; 512];
        v.fill(0, &mut b);
        let hex: String = b[72..100].iter().map(|x| format!("{x:02x}")).collect();
        println!("FIELDS {hex}");
    }
}
