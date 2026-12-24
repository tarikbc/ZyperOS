// Where the Migration Assistant reads the old card from: a folder (a card's
// FAT or exFAT volume the computer mounted, a backup on the computer, or on
// Linux any mounted partition, ext4 included), an ext4 partition read by
// the installer itself on a Mac or Windows (ext4card.rs), or an exFAT one
// the computer won't mount, read the same way (exfatcard.rs: ROCKNIX's and
// AURKNIX's games partition on a Mac). Everything after
// (otheros.rs's detection, the copy) reads through a Source, and never
// writes to it.
//
// A card's raw disk is opened once (a Mac asks for the password then) and
// kept while the installer runs; each read gives its place, so two reads at
// once never move each other's.

use std::cell::RefCell;
use std::collections::BTreeMap;
use std::io::{self, Read, Seek, SeekFrom, Write};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};

use serde::{Deserialize, Serialize};

use crate::exfatcard::{exfat_partitions, ExfatCard};
use crate::ext4card::{ext4_partitions, Ext4Card, Ext4Partition};

/// One name in a folder of a source
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Entry {
    pub name: String,
    pub dir: bool,
    pub bytes: u64,
    /// Seconds since 1970
    pub modified: i64,
}

/// A source, as the page names it
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "lowercase")]
pub enum Source {
    /// A folder on this computer
    Folder { path: PathBuf },
    /// A card's ext4 partition: the card (disk4, \\.\PhysicalDrive2) and
    /// the partition's slot in its table
    Ext4 { card: String, slot: usize },
    /// A card's exFAT partition the computer won't mount, read by the
    /// installer itself, as an ext4 one
    Exfat { card: String, slot: usize },
    /// A card with its games on a partition of their own (AURKNIX's exFAT
    /// GAMES, a ROCKNIX games card) and its system's own files on its Linux
    /// partition: `.config` read from `linux`, everything else from `games`
    Split { games: Box<Source>, linux: Box<Source> },
}

/// The folder at a split card's top that its Linux partition holds (ROCKNIX's
/// /storage/.config: DuckStation's memory cards and the system's settings)
const LINUX_ONLY: &str = ".config";

thread_local! {
    /// The files listed so far on this thread, and who is told (counting)
    static LISTED: RefCell<Option<Listed>> = const { RefCell::new(None) };
}
type Listed = (usize, Box<dyn FnMut(usize)>);

fn listed(n: usize) {
    LISTED.with_borrow_mut(|l| if let Some((all, say)) = l {
        *all += n;
        say(*all);
    });
}

/// `work`, its source's folders counted to `say` as they are listed: the files so far
pub fn counting<T>(say: impl FnMut(usize) + 'static, work: impl FnOnce() -> T) -> T {
    LISTED.set(Some((0, Box::new(say))));
    let out = work();
    LISTED.set(None);
    out
}

/// A source opened for reading. Paths in it are relative, "/"-separated,
/// "" for its top
pub enum Reader {
    Folder(PathBuf),
    Ext4(Ext4Card),
    Exfat(ExfatCard),
    Split(Box<Reader>, Box<Reader>),
}

impl Reader {
    pub fn open(src: &Source) -> Result<Reader, String> {
        match src {
            // (a backup on a drive that's been taken out: said, not read as an empty one)
            Source::Folder { path } if !path.is_dir() => Err(format!("{} is not there. Connect the drive it is on, then try again.", path.display())),
            Source::Folder { path } => Ok(Reader::Folder(path.clone())),
            Source::Ext4 { card, slot } => {
                let disk = raw(card)?;
                let parts = ext4_partitions(&mut disk.clone()).map_err(|e| format!("Reading the card: {e}"))?;
                let p = parts
                    .into_iter()
                    .find(|p| p.slot == *slot)
                    .ok_or_else(|| "That partition is not on the card any more.".to_string())?;
                Ok(Reader::Ext4(Ext4Card::open(disk, &p)?))
            }
            Source::Exfat { card, slot } => {
                let disk = raw(card)?;
                let parts = exfat_partitions(&mut disk.clone()).map_err(|e| format!("Reading the card: {e}"))?;
                let p = parts
                    .into_iter()
                    .find(|p| p.slot == *slot)
                    .ok_or_else(|| "That partition is not on the card any more.".to_string())?;
                Ok(Reader::Exfat(ExfatCard::open(disk, &p)?))
            }
            Source::Split { games, linux } => Ok(Reader::Split(Box::new(Reader::open(games)?), Box::new(Reader::open(linux)?))),
        }
    }

    /// A split card's reader for `path`: its Linux partition's under
    /// LINUX_ONLY, else its games partition's
    fn side<'a>(games: &'a Reader, linux: &'a Reader, path: &str) -> &'a Reader {
        if path.trim_matches('/').split('/').next() == Some(LINUX_ONLY) { linux } else { games }
    }

    fn abs(path: &str) -> String {
        format!("/{}", path.trim_matches('/'))
    }

    /// Every kept folder of a network share checked before a reading goes
    /// through all of them (shareindex.rs)
    pub fn ahead(&self) {
        if let Reader::Folder(root) = self {
            crate::shareindex::ahead(root, &|| false);
        }
    }

    /// The names in a folder, sorted; the ._ files macOS leaves and
    /// .DS_Store left out. A folder that isn't there has none
    pub fn list(&self, dir: &str) -> Vec<Entry> {
        match self {
            Reader::Folder(root) => {
                let at = root.join(dir);
                // (a folder on a network share from what was kept of it: shareindex.rs)
                let all = crate::shareindex::list(&at).unwrap_or_else(|| crate::shareindex::read(&at).map(|r| r.0)).unwrap_or_default();
                let mut out: Vec<Entry> = all.into_iter().map(|(e, _)| e).filter(|e| !e.name.starts_with("._") && e.name != ".DS_Store").collect();
                listed(out.iter().filter(|e| !e.dir).count());
                out.sort_by(|a, b| a.name.cmp(&b.name));
                out
            }
            Reader::Ext4(c) => c
                .list(&Self::abs(dir))
                .unwrap_or_default()
                .into_iter()
                .filter(|e| e.name != ".DS_Store")
                .map(|e| Entry { name: e.name, dir: e.dir, bytes: e.bytes, modified: e.modified })
                .collect(),
            Reader::Exfat(c) => c
                .list(&Self::abs(dir))
                .unwrap_or_default()
                .into_iter()
                .filter(|e| e.name != ".DS_Store")
                .map(|e| Entry { name: e.name, dir: e.dir, bytes: e.bytes, modified: e.modified })
                .collect(),
            // (its top: the games partition's names, and the Linux partition's LINUX_ONLY in place of any there)
            Reader::Split(g, l) if dir.trim_matches('/').is_empty() => {
                let mut out: Vec<Entry> = g.list(dir).into_iter().filter(|e| e.name != LINUX_ONLY).collect();
                out.extend(l.list(dir).into_iter().filter(|e| e.name == LINUX_ONLY));
                out.sort_by(|a, b| a.name.cmp(&b.name));
                out
            }
            Reader::Split(g, l) => Self::side(g, l, dir).list(dir),
        }
    }

    /// A folder's names, lower case, each with its own name and whether it
    /// is a folder: what otheros.rs reads signs from
    pub fn names(&self, dir: &str) -> BTreeMap<String, (String, bool)> {
        self.list(dir).into_iter().map(|e| (e.name.to_lowercase(), (e.name, e.dir))).collect()
    }

    pub fn exists(&self, path: &str) -> bool {
        match self {
            Reader::Folder(root) => root.join(path).exists(),
            Reader::Ext4(c) => c.exists(&Self::abs(path)),
            Reader::Exfat(c) => c.exists(&Self::abs(path)),
            Reader::Split(g, l) => Self::side(g, l, path).exists(path),
        }
    }

    /// A file copied into `to`; the bytes copied
    pub fn copy(&self, path: &str, to: &mut impl Write) -> Result<u64, String> {
        match self {
            Reader::Folder(root) => {
                let mut f = std::fs::File::open(root.join(path)).map_err(|e| format!("{path}: {e}"))?;
                io::copy(&mut f, to).map_err(|e| format!("{path}: {e}"))
            }
            Reader::Ext4(c) => c.copy(&Self::abs(path), to),
            Reader::Exfat(c) => c.copy(&Self::abs(path), to),
            Reader::Split(g, l) => Self::side(g, l, path).copy(path, to),
        }
    }

    /// `path`'s place on this computer, where it is in a folder (a split
    /// card's games partition, mounted, is one); None on an ext4 partition
    pub fn in_folder(&self, path: &str) -> Option<PathBuf> {
        match self {
            Reader::Folder(root) => Some(root.join(path)),
            Reader::Ext4(_) | Reader::Exfat(_) => None,
            Reader::Split(g, l) => Self::side(g, l, path).in_folder(path),
        }
    }

    /// A small file's bytes (a gamelist, a collection)
    pub fn read(&self, path: &str) -> Result<Vec<u8>, String> {
        let mut out = Vec::new();
        self.copy(path, &mut out)?;
        Ok(out)
    }
}

/// A card's raw disk, opened once, read by place
#[derive(Clone)]
pub struct RawDisk {
    file: Arc<std::fs::File>,
    at: u64,
}

impl Read for RawDisk {
    fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
        #[cfg(unix)]
        let n = std::os::unix::fs::FileExt::read_at(&*self.file, buf, self.at)?;
        #[cfg(windows)]
        let n = std::os::windows::fs::FileExt::seek_read(&*self.file, buf, self.at)?;
        self.at += n as u64;
        Ok(n)
    }
}

impl Seek for RawDisk {
    fn seek(&mut self, to: SeekFrom) -> io::Result<u64> {
        self.at = match to {
            SeekFrom::Start(n) => n,
            SeekFrom::Current(d) => self.at.checked_add_signed(d).ok_or_else(|| io::Error::other("seek before 0"))?,
            SeekFrom::End(_) => return Err(io::Error::other("a raw disk is read from its start")),
        };
        Ok(self.at)
    }
}

/// The raw disks opened, by card
static OPEN: Mutex<BTreeMap<String, Arc<std::fs::File>>> = Mutex::new(BTreeMap::new());

/// A card's raw disk, for reading only: opened the first time (on a Mac,
/// with the password), kept after
fn raw(card: &str) -> Result<RawDisk, String> {
    let mut open = OPEN.lock().unwrap_or_else(|p| p.into_inner());
    if let Some(f) = open.get(card) {
        return Ok(RawDisk { file: f.clone(), at: 0 });
    }
    #[cfg(any(target_os = "macos", windows))]
    {
        let f = Arc::new(crate::device::open_read(card)?);
        open.insert(card.to_string(), f.clone());
        Ok(RawDisk { file: f, at: 0 })
    }
    #[cfg(not(any(target_os = "macos", windows)))]
    Err("This computer reads the card's partitions itself.".into())
}

/// A disk image standing in for a card's raw disk, for the tests
#[cfg(test)]
pub fn open_as_card(card: &str, file: std::fs::File) {
    OPEN.lock().unwrap().insert(card.to_string(), Arc::new(file));
}

/// A test's card let go
#[cfg(test)]
pub fn forget(card: &str) {
    OPEN.lock().unwrap_or_else(|p| p.into_inner()).remove(card);
}

/// The cards in the readers now: the disks of those taken out let go, so a card put in under the same name is
/// opened anew
pub fn keep_only(cards: &[String]) {
    OPEN.lock().unwrap_or_else(|p| p.into_inner()).retain(|c, _| cards.contains(c));
}

/// The ext4 partitions on a card, by their slots and names
pub fn card_ext4(card: &str) -> Result<Vec<Ext4Partition>, String> {
    ext4_partitions(&mut raw(card)?).map_err(|e| format!("Reading the card: {e}"))
}

/// One of a card's partitions the computer doesn't read as a volume, as the
/// page is told of it
#[derive(Debug, Clone, Serialize)]
pub struct CardPart {
    pub slot: usize,
    pub label: String,
    /// "ext4" or "exfat": the Source kind it's read as
    pub fs: &'static str,
    pub bytes: u64,
    /// Where it is mounted, on Linux: then it is read as a folder there
    pub mounted: Option<String>,
}

/// A card's partitions for the installer to read itself: its ext4 ones, and
/// on a Mac and Windows its exFAT ones (a Mac mounts none under a FAT32
/// mark, nor a dirty one, ROCKNIX's games partition being both; one the
/// computer did mount is read there, as a folder, and its card never comes
/// here). Read by the installer itself on a Mac and Windows; on Linux the
/// ext4 ones mounted read-only through udisks, as the desktop would, only
/// now, when the Migration Assistant asks (a card's ext4 partitions are
/// never mounted when it goes in: a mount writes to an ext4 partition)
pub fn card_parts(card: &str) -> Result<Vec<CardPart>, String> {
    #[cfg(any(target_os = "macos", windows))]
    {
        let mut out: Vec<CardPart> = card_ext4(card)?
            .into_iter()
            .map(|p| CardPart { slot: p.slot, label: p.label, fs: "ext4", bytes: p.bytes, mounted: None })
            .collect();
        let ex = exfat_partitions(&mut raw(card)?).map_err(|e| format!("Reading the card: {e}"))?;
        out.extend(ex.into_iter().map(|p| CardPart { slot: p.slot, label: p.label, fs: "exfat", bytes: p.bytes, mounted: None }));
        out.sort_by_key(|p| p.slot);
        Ok(out)
    }
    #[cfg(target_os = "linux")]
    return linux_ext4(card);
}

#[cfg(target_os = "linux")]
fn linux_ext4(card: &str) -> Result<Vec<CardPart>, String> {
    use std::process::Command;
    let out = Command::new("lsblk")
        .args(["-J", "-b", "-o", "PATH,LABEL,FSTYPE,MOUNTPOINT,SIZE", card])
        .output()
        .map_err(|e| format!("lsblk: {e}"))?;
    let v: serde_json::Value = serde_json::from_slice(&out.stdout).map_err(|e| format!("lsblk: {e}"))?;
    let text = |p: &serde_json::Value, k: &str| p.get(k).and_then(|x| x.as_str()).unwrap_or("").to_string();
    let mut found = Vec::new();
    let kids = v["blockdevices"][0]["children"].as_array().cloned().unwrap_or_default();
    for (slot, p) in kids.iter().enumerate() {
        if text(p, "fstype") != "ext4" {
            continue;
        }
        let path = text(p, "path");
        let mut mounted = Some(text(p, "mountpoint")).filter(|m| !m.is_empty());
        if mounted.is_none() {
            let o = Command::new("udisksctl")
                .args(["mount", "-b", &path, "-o", "ro", "--no-user-interaction"])
                .output()
                .map_err(|_| "This computer has no udisksctl to open the card with.".to_string())?;
            if !o.status.success() {
                return Err(format!("Opening {path}: {}", String::from_utf8_lossy(&o.stderr).trim()));
            }
            // "Mounted /dev/sdb2 at /media/user/STORAGE"
            mounted = String::from_utf8_lossy(&o.stdout).trim().split_once(" at ").map(|(_, m)| m.trim_end_matches('.').to_string());
        }
        let bytes = p.get("size").and_then(|x| x.as_u64()).unwrap_or(0);
        found.push(CardPart { slot, label: text(p, "label"), fs: "ext4", bytes, mounted });
    }
    Ok(found)
}

/// The card and partition a source reads by itself (an ext4 or exFAT one,
/// or a split card's games side when it is one); None for a folder
pub fn card_part(src: &Source) -> Option<(&str, usize)> {
    match src {
        Source::Folder { .. } => None,
        Source::Ext4 { card, slot } | Source::Exfat { card, slot } => Some((card, *slot)),
        Source::Split { games, .. } => card_part(games),
    }
}

/// The source's own top: a folder's path, or "/" in an ext4 partition
pub fn top(src: &Source) -> PathBuf {
    match src {
        Source::Folder { path } => path.clone(),
        Source::Ext4 { .. } | Source::Exfat { .. } => Path::new("/").to_path_buf(),
        Source::Split { games, .. } => top(games),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A real card in a reader (ZYPEROS_REAL_CARD=disk4), read only: its partition table, what each partition
    /// starts with, its ext4 partitions, and what the Migration Assistant makes of each. Run with --ignored
    /// --nocapture; on a Mac, macOS asks for an administrator's password (authopen, read only)
    #[test]
    #[ignore]
    fn a_real_card() {
        let Ok(card) = std::env::var("ZYPEROS_REAL_CARD") else { return };
        let mut disk = raw(&card).unwrap();
        let mut mbr = vec![0u8; 512];
        disk.seek(SeekFrom::Start(0)).unwrap();
        disk.read_exact(&mut mbr).unwrap();
        for slot in 0..4 {
            let e = &mbr[446 + slot * 16..462 + slot * 16];
            let (kind, start, n) = (e[4], u32::from_le_bytes(e[8..12].try_into().unwrap()) as u64, u32::from_le_bytes(e[12..16].try_into().unwrap()) as u64);
            if kind == 0 {
                continue;
            }
            let mut head = vec![0u8; 4096];
            disk.seek(SeekFrom::Start(start * 512)).unwrap();
            disk.read_exact(&mut head).unwrap();
            let fs = if &head[82..90] == b"FAT32   " {
                "FAT32"
            } else if &head[3..11] == b"EXFAT   " {
                "exFAT"
            } else if &head[3..11] == b"NTFS    " {
                "NTFS"
            } else if head[1080..1082] == [0x53, 0xEF] {
                "ext2/3/4"
            } else if head.iter().all(|b| *b == 0) {
                "nothing (all zeros)"
            } else {
                "unknown"
            };
            println!("slot {slot}: type {kind:#04x}, {} MB at sector {start}, starts as {fs}", n * 512 >> 20);
            if fs == "unknown" {
                println!("    {:02x?}", &head[..64]);
            }
            // an exFAT boot region (Microsoft's exFAT specification, 3.1 and 3.4): what a computer checks before
            // it mounts the volume
            if fs == "exFAT" {
                let shift = head[108] as u32;
                let bps = 1u64 << shift;
                let mut region = vec![0u8; (12 * bps) as usize];
                disk.seek(SeekFrom::Start(start * 512)).unwrap();
                disk.read_exact(&mut region).unwrap();
                let le32 = |o: usize| u32::from_le_bytes(region[o..o + 4].try_into().unwrap()) as u64;
                let le64 = |o: usize| u64::from_le_bytes(region[o..o + 8].try_into().unwrap());
                let mut sum: u32 = 0;
                for (i, b) in region[..(11 * bps) as usize].iter().enumerate() {
                    if i == 106 || i == 107 || i == 112 {
                        continue;
                    }
                    sum = (if sum & 1 != 0 { 0x8000_0000 } else { 0 }) + (sum >> 1) + *b as u32;
                }
                let stored = u32::from_le_bytes(region[(11 * bps) as usize..(11 * bps) as usize + 4].try_into().unwrap());
                println!("    exFAT: partition offset {} (table {start}), volume length {} sectors of {bps} (partition {} of 512 = {}), fat at {} x{} len {}, heap at {}, {} clusters of {} sectors, root cluster {}, revision {}.{}, flags {:#06x}, signature {:02x}{:02x}, boot checksum {:#010x} stored {:#010x}",
                    le64(64), le64(72), n, n * 512 / bps, le32(80), region[110], le32(84), le32(88), le32(92), 1u64 << region[109], le32(96), region[105], region[104],
                    u16::from_le_bytes([region[106], region[107]]), region[510], region[511], sum, stored);
            }
        }
        let parts = card_ext4(&card).unwrap();
        let labels: Vec<String> = std::env::var("ZYPEROS_REAL_LABELS").unwrap_or_default().split(':').filter(|l| !l.is_empty()).map(str::to_string).collect();
        for p in &parts {
            println!("ext4 slot {}: {} ({} MB)", p.slot, p.label, p.bytes >> 20);
            let src = Source::Ext4 { card: card.clone(), slot: p.slot };
            let r = Reader::open(&src).unwrap();
            let top: Vec<String> = r.list("").into_iter().map(|e| if e.dir { e.name + "/" } else { e.name }).collect();
            println!("    top: {}", top.join(" "));
            let d = crate::otheros::detect_in(&src, &labels).unwrap();
            for c in d.candidates.iter().take(4) {
                println!("    seen as {} ({} points){}", c.name, c.points, if d.sure { "" } else { ", not sure" });
            }
            let os = d.candidates.first().map(|c| c.os);
            let games = d.games.as_ref().map(|g| g.to_string_lossy().trim_start_matches('/').to_string()).unwrap_or_default();
            let plan = crate::migplan::plan(&r, os, &games);
            println!("    plan: {} items, {} not copied (games in '{games}')", plan.items.len(), plan.skipped.len());
            for row in &plan.rows {
                println!("      {} → {} ({} files, {} MB)", row.from, row.becomes, row.files, row.bytes >> 20);
            }
            for s in plan.skipped.iter().take(15) {
                println!("      not: {} ({}) {}", s.path, s.files, s.reason);
            }
        }
        // an exFAT partition read by the installer itself, with the Linux one as a split card, as the page makes it
        let ex = exfat_partitions(&mut raw(&card).unwrap()).unwrap();
        for g in &ex {
            println!("exfat slot {}: {} ({} MB)", g.slot, g.label, g.bytes >> 20);
            let gs = Source::Exfat { card: card.clone(), slot: g.slot };
            let r = Reader::open(&gs).unwrap();
            let top: Vec<String> = r.list("").into_iter().map(|e| if e.dir { e.name + "/" } else { e.name }).collect();
            println!("    top: {}", top.join(" "));
            let Some(l) = parts.iter().find(|p| p.label.eq_ignore_ascii_case("STORAGE")).or(parts.last()) else { continue };
            let src = Source::Split { games: Box::new(gs), linux: Box::new(Source::Ext4 { card: card.clone(), slot: l.slot }) };
            let d = crate::otheros::detect_in(&src, &labels).unwrap();
            for c in d.candidates.iter().take(3) {
                println!("    split seen as {} ({} points){}", c.name, c.points, if d.sure { "" } else { ", not sure" });
            }
            let os = d.candidates.first().map(|c| c.os);
            let games = d.games.as_ref().map(|g| g.to_string_lossy().trim_start_matches('/').to_string()).unwrap_or_default();
            let r = Reader::open(&src).unwrap();
            let plan = crate::migplan::plan(&r, os, &games);
            println!("    split plan: {} items, {} MB, {} not copied (games in '{games}')", plan.items.len(), plan.items.iter().map(|i| i.bytes).sum::<u64>() >> 20, plan.skipped.len());
            for row in &plan.rows {
                println!("      {} → {} ({} files, {} MB)", row.from, row.becomes, row.files, row.bytes >> 20);
            }
            for s in plan.skipped.iter().take(15) {
                println!("      not: {} ({}) {}", s.path, s.files, s.reason);
            }
            // a save read whole through the reader, as the copy reads it
            if let Some(it) = plan.items.iter().find(|i| i.kind == crate::migplan::Kind::Save) {
                let n = r.read(&it.from).unwrap().len() as u64;
                println!("    read {}: {n} bytes (listed {})", it.from, it.bytes);
                assert_eq!(n, it.bytes);
            }
        }
    }

    /// A split card: `.config` from its Linux partition, the rest from its
    /// games partition, at one top
    #[test]
    fn a_split_source() {
        let d = std::env::temp_dir().join(format!("zyperos-migsource-split-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        for p in ["games/gba", "games/.config", "linux/.config/duckstation/memcards", "linux/roms"] {
            std::fs::create_dir_all(d.join(p)).unwrap();
        }
        std::fs::write(d.join("games/gba/A.gba"), b"abc").unwrap();
        std::fs::write(d.join("linux/.config/duckstation/memcards/shared_card_1.mcd"), b"card").unwrap();
        let src = Source::Split { games: Box::new(Source::Folder { path: d.join("games") }), linux: Box::new(Source::Folder { path: d.join("linux") }) };
        let r = Reader::open(&src).unwrap();
        let top: Vec<String> = r.list("").into_iter().map(|e| e.name).collect();
        assert_eq!(top, [".config", "gba"]);
        assert_eq!(r.read(".config/duckstation/memcards/shared_card_1.mcd").unwrap(), b"card");
        assert_eq!(r.read("gba/A.gba").unwrap(), b"abc");
        assert!(r.exists(".config/duckstation") && !r.exists("roms"));
        assert_eq!(top_of(&src), d.join("games"));
        // the page's own shape for it
        let json = serde_json::to_string(&src).unwrap();
        assert!(json.starts_with(r#"{"kind":"split","games":{"kind":"folder""#), "{json}");
        std::fs::remove_dir_all(&d).unwrap();
    }

    fn top_of(src: &Source) -> PathBuf {
        top(src)
    }

    #[test]
    fn a_folder_source() {
        let d = std::env::temp_dir().join(format!("zyperos-migsource-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(d.join("roms/gba")).unwrap();
        std::fs::write(d.join("roms/gba/A.gba"), b"abc").unwrap();
        std::fs::write(d.join("roms/gba/._A.gba"), b"x").unwrap();
        let r = Reader::open(&Source::Folder { path: d.clone() }).unwrap();
        let l = r.list("roms/gba");
        assert_eq!(l.iter().map(|e| e.name.as_str()).collect::<Vec<_>>(), ["A.gba"]);
        assert_eq!((l[0].bytes, l[0].dir), (3, false));
        assert!(r.exists("roms/gba/A.gba") && !r.exists("roms/nes"));
        assert_eq!(r.read("roms/gba/A.gba").unwrap(), b"abc");
        assert!(r.list("nothing").is_empty());
        assert_eq!(r.names("roms").get("gba"), Some(&("gba".to_string(), true)));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_raw_disk_reads_by_place() {
        let p = std::env::temp_dir().join(format!("zyperos-rawdisk-{}", std::process::id()));
        std::fs::write(&p, (0..=255u8).collect::<Vec<_>>()).unwrap();
        let f = Arc::new(std::fs::File::open(&p).unwrap());
        let mut a = RawDisk { file: f.clone(), at: 0 };
        let mut b = RawDisk { file: f, at: 0 };
        a.seek(SeekFrom::Start(200)).unwrap();
        let mut x = [0u8; 4];
        b.read_exact(&mut x).unwrap();
        assert_eq!(x, [0, 1, 2, 3]);
        a.read_exact(&mut x).unwrap();
        assert_eq!(x, [200, 201, 202, 203]);
        std::fs::remove_file(&p).unwrap();
    }
}
