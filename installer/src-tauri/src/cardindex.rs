//! The card's files, read once and kept while games are added: every file
//! under its Roms and Bios folders (the games, their covers, videos and
//! lists, the BIOS files), with its size. Each game a folder finds is then
//! looked for on the card in memory, not on the card one file at a time:
//! over a card reader each look is a trip to the card, and an MSU-1 game's
//! forty tracks were forty. Read again after the installer writes the card,
//! for another card, and when the card changed under the installer and the
//! player asks (main.rs's watch tells the page)

use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};

static READS: AtomicU64 = AtomicU64::new(0);

pub struct CardIndex {
    pub volume: PathBuf,
    /// Which reading of a card this is, counted from 1: a look checked
    /// against an older one is checked again (games::Scan::recheck)
    pub read: u64,
    /// Each file by its key (`key`), with its size
    files: HashMap<String, u64>,
}

/// A path's key: below the volume, "/" between its parts, lowercased, as
/// exFAT finds names (case-blind)
fn key(rel: &Path) -> String {
    rel.components().map(|c| c.as_os_str().to_string_lossy().to_lowercase()).collect::<Vec<_>>().join("/")
}

impl CardIndex {
    /// Every file under `volume`'s Roms and Bios, each folder listed once.
    /// A folder that can't be listed holds nothing the installer can use,
    /// as a file that can't be looked at isn't there for a game's look
    pub fn read(volume: &Path) -> CardIndex {
        let mut files = HashMap::new();
        for top in ["Roms", "Bios"] {
            let mut stack = vec![volume.join(top)];
            while let Some(d) = stack.pop() {
                let Ok(list) = std::fs::read_dir(&d) else { continue };
                for e in list.flatten() {
                    let Ok(t) = e.file_type() else { continue };
                    let p = e.path();
                    if t.is_dir() {
                        stack.push(p);
                    } else if t.is_file() {
                        if let (Ok(m), Ok(rel)) = (e.metadata(), p.strip_prefix(volume)) {
                            files.insert(key(rel), m.len());
                        }
                    }
                }
            }
        }
        CardIndex { volume: volume.to_path_buf(), read: READS.fetch_add(1, Ordering::Relaxed) + 1, files }
    }

    /// The size of the file at `path` (on the card), if the card has it
    pub fn size(&self, path: &Path) -> Option<u64> {
        path.strip_prefix(&self.volume).ok().and_then(|r| self.files.get(&key(r)).copied())
    }

    /// Whether the file at `path` is on the card now as the index has it:
    /// there with that size, or not there. A change the watch saw that the
    /// index already has (the installer's own writes, read again after) is
    /// no change
    pub fn agrees(&self, path: &Path) -> bool {
        match std::fs::metadata(path) {
            Ok(m) if m.is_dir() => true,
            Ok(m) if m.is_file() => Some(m.len()) == self.size(path),
            _ => self.size(path).is_none(),
        }
    }

    pub fn len(&self) -> usize {
        self.files.len()
    }

    /// How much each of Roms' folders holds (its lowercased name, its
    /// bytes, biggest first), and Bios
    pub fn usage(&self) -> (Vec<(String, u64)>, u64) {
        let mut roms: HashMap<String, u64> = HashMap::new();
        let mut bios = 0;
        for (k, len) in &self.files {
            let mut parts = k.split('/');
            match (parts.next(), parts.next(), parts.next()) {
                (Some("roms"), Some(folder), Some(_)) => *roms.entry(folder.to_string()).or_default() += len,
                (Some("bios"), _, _) => bios += len,
                _ => {}
            }
        }
        let mut roms: Vec<_> = roms.into_iter().collect();
        roms.sort_by(|a, b| b.1.cmp(&a.1).then_with(|| a.0.cmp(&b.0)));
        (roms, bios)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_card_read_once_answers_as_the_card_does() {
        let d = std::env::temp_dir().join(format!("zyperos-cardindex-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(d.join("Roms/SNES/.media")).unwrap();
        std::fs::create_dir_all(d.join("Bios")).unwrap();
        std::fs::create_dir_all(d.join("Music")).unwrap();
        std::fs::write(d.join("Roms/SNES/Zelda.sfc"), b"rom").unwrap();
        std::fs::write(d.join("Roms/SNES/.media/Zelda.png"), b"pic!").unwrap();
        std::fs::write(d.join("Bios/scph1001.bin"), b"bios!").unwrap();
        std::fs::write(d.join("Music/song.mp3"), b"not looked at").unwrap();
        let i = CardIndex::read(&d);
        assert_eq!(i.len(), 3);
        assert_eq!(i.size(&d.join("Roms/SNES/Zelda.sfc")), Some(3));
        // case-blind, as exFAT is
        assert_eq!(i.size(&d.join("roms/snes/ZELDA.SFC")), Some(3));
        assert_eq!(i.size(&d.join("Roms/SNES/.media/Zelda.png")), Some(4));
        assert_eq!(i.size(&d.join("Music/song.mp3")), None);
        // what the card holds now against the index: the same, a file come
        // since, a file changed
        assert!(i.agrees(&d.join("Roms/SNES/Zelda.sfc")) && i.agrees(&d.join("Roms/SNES/Gone.sfc")));
        std::fs::write(d.join("Roms/SNES/Mario.sfc"), b"new").unwrap();
        std::fs::write(d.join("Bios/scph1001.bin"), b"longer bios").unwrap();
        assert!(!i.agrees(&d.join("Roms/SNES/Mario.sfc")) && !i.agrees(&d.join("Bios/scph1001.bin")));
        assert!(i.agrees(&d.join("Roms/SNES")));
        // what each folder holds, biggest first, its covers counted with it
        std::fs::create_dir_all(d.join("Roms/GB")).unwrap();
        std::fs::write(d.join("Roms/GB/Tetris.gb"), b"tetris rom!!").unwrap();
        let i = CardIndex::read(&d);
        assert_eq!(i.usage(), (vec![("gb".to_string(), 12), ("snes".to_string(), 10)], 11));
        std::fs::remove_dir_all(&d).unwrap();
    }
}
