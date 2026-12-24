//! A Dreamcast memory card (VMU), as the Flycast cores keep it: a file of 256 blocks of 512 bytes, the card's
//! own file system, laid out as the Dreamcast's BIOS formats every card (Marcus Comstedt's "VMU file system"
//! notes, the reference the emulators follow): the root block (255), the FAT (254, one little-endian u16 a
//! block: 0xfffc free, 0xfffa the last of a file, else the next block), the directory (blocks 253 down to 241,
//! 16 entries of 32 bytes a block) and 200 blocks for the saves (0-199). A save is a directory entry and a chain
//! of blocks; a game's saves are named for it (SONICADV_INT), so two cards are merged save by save: the one card
//! lacks is added, and of two of one name the newer (the entry's BCD time) is kept.
//!
//! ZyperOS keeps one card (Bios/dc/vmu_save_A1.bin, flycast2021; Saves/flycast/vmu_save_A1.bin, the standalone
//! Flycast: config/systems.cfg); Knulli keeps one a controller port (bios/vmu_save_A1.bin to D1), each merged in.

pub const BLOCK: usize = 512;
pub const SIZE: usize = 256 * BLOCK;
const ROOT: usize = 255;
const FAT: usize = 254;
const DIR: usize = 253;
const DIR_BLOCKS: usize = 13;
const USER: usize = 200;
const FREE: u16 = 0xfffc;
const END: u16 = 0xfffa;
/// A directory entry's type: a save, or a VMU game (a mini-game, kept from block 0 up, never moved)
const DATA: u8 = 0x33;
const GAME: u8 = 0xcc;

/// One save of a card
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Save {
    /// Its name, as the card has it (12 bytes, space-padded)
    pub name: String,
    /// Its directory entry, as it is
    pub entry: [u8; 32],
    /// Its blocks, in order
    pub data: Vec<u8>,
}

impl Save {
    /// When it was saved, as a number that orders (the entry's BCD century, year, month, day, hour, minute,
    /// second)
    pub fn when(&self) -> u64 {
        self.entry[0x10..0x17].iter().fold(0u64, |t, b| t * 100 + u64::from(b >> 4) * 10 + u64::from(b & 0xf))
    }
    fn game(&self) -> bool {
        self.entry[0] == GAME
    }
}

/// A card's image, whole: a shorter file (Knulli's A1 is 255 blocks, no root block) made 256 blocks, and a
/// card with no root block given the one the BIOS formats, so Flycast reads it as formatted
pub fn image(bytes: &[u8]) -> Result<Vec<u8>, String> {
    if bytes.len() > SIZE || !bytes.len().is_multiple_of(BLOCK) {
        return Err(format!("Not a Dreamcast memory card: {} bytes", bytes.len()));
    }
    let mut img = bytes.to_vec();
    img.resize(SIZE, 0);
    if img[ROOT * BLOCK..ROOT * BLOCK + 16] != [0x55; 16] {
        let root = &mut img[ROOT * BLOCK..];
        root[..BLOCK].fill(0);
        root[..16].fill(0x55);
        put16(root, 0x46, FAT as u16);
        put16(root, 0x48, 1);
        put16(root, 0x4a, DIR as u16);
        put16(root, 0x4c, DIR_BLOCKS as u16);
        put16(root, 0x50, USER as u16);
        // the root's own blocks, as the BIOS chains them: the directory 253 down to 241, the FAT and root alone
        for b in (DIR + 1 - DIR_BLOCKS)..=DIR {
            set_fat(&mut img, b, if b == DIR + 1 - DIR_BLOCKS { END } else { (b - 1) as u16 });
        }
        set_fat(&mut img, FAT, END);
        set_fat(&mut img, ROOT, END);
    }
    Ok(img)
}

/// A blank card, as the BIOS formats one
pub fn blank() -> Vec<u8> {
    let mut img = vec![0u8; SIZE];
    for b in 0..USER {
        set_fat(&mut img, b, FREE);
    }
    for b in USER..(DIR + 1 - DIR_BLOCKS) {
        set_fat(&mut img, b, FREE);
    }
    image(&img).expect("a blank card")
}

fn get16(b: &[u8], at: usize) -> u16 {
    u16::from_le_bytes([b[at], b[at + 1]])
}
fn put16(b: &mut [u8], at: usize, v: u16) {
    b[at..at + 2].copy_from_slice(&v.to_le_bytes());
}
fn fat(img: &[u8], b: usize) -> u16 {
    get16(img, FAT * BLOCK + b * 2)
}
fn set_fat(img: &mut [u8], b: usize, v: u16) {
    put16(img, FAT * BLOCK + b * 2, v);
}
/// The directory's entries, as offsets into the image, in the BIOS's order
fn entries() -> impl Iterator<Item = usize> {
    (0..DIR_BLOCKS).flat_map(|k| (0..16).map(move |i| (DIR - k) * BLOCK + i * 32))
}

/// Its saves: each entry's chain of blocks followed, a broken chain an error
pub fn saves(img: &[u8]) -> Result<Vec<Save>, String> {
    let mut out = Vec::new();
    for at in entries() {
        let kind = img[at];
        if kind != DATA && kind != GAME {
            continue;
        }
        let mut entry = [0u8; 32];
        entry.copy_from_slice(&img[at..at + 32]);
        let name = String::from_utf8_lossy(&entry[4..16]).trim_end().to_string();
        let size = get16(&entry, 0x18) as usize;
        let mut data = Vec::with_capacity(size * BLOCK);
        let mut b = get16(&entry, 2) as usize;
        for k in 0..size {
            if b >= USER {
                return Err(format!("The Dreamcast memory card's {name} is broken"));
            }
            data.extend_from_slice(&img[b * BLOCK..(b + 1) * BLOCK]);
            let next = fat(img, b);
            if k + 1 < size {
                b = next as usize;
            } else if next != END {
                return Err(format!("The Dreamcast memory card's {name} is broken"));
            }
        }
        out.push(Save { name, entry, data });
    }
    Ok(out)
}

/// A save taken off a card: its blocks freed and its entry emptied
fn remove(img: &mut [u8], name: &str) {
    for at in entries() {
        if img[at] != DATA || String::from_utf8_lossy(&img[at + 4..at + 16]).trim_end() != name {
            continue;
        }
        let mut b = get16(img, at + 2) as usize;
        for _ in 0..get16(img, at + 0x18) {
            if b >= USER {
                break;
            }
            let next = fat(img, b);
            set_fat(img, b, FREE);
            b = next as usize;
        }
        img[at..at + 32].fill(0);
        return;
    }
}

/// A save put on a card, in its free blocks from the top down, as the BIOS puts them: false when it has too few
/// blocks or no free entry
fn add(img: &mut [u8], s: &Save) -> bool {
    let size = s.data.len() / BLOCK;
    let free: Vec<usize> = (0..USER).rev().filter(|&b| fat(img, b) == FREE).take(size).collect();
    let Some(slot) = entries().find(|&at| img[at] == 0) else { return false };
    if free.len() < size || size == 0 {
        return false;
    }
    for (k, &b) in free.iter().enumerate() {
        img[b * BLOCK..(b + 1) * BLOCK].copy_from_slice(&s.data[k * BLOCK..(k + 1) * BLOCK]);
        set_fat(img, b, free.get(k + 1).map_or(END, |&n| n as u16));
    }
    img[slot..slot + 32].copy_from_slice(&s.entry);
    put16(img, slot + 2, free[0] as u16);
    true
}

/// What a merge did
#[derive(Debug, Default, PartialEq, Eq)]
pub struct Merged {
    pub added: u32,
    pub replaced: u32,
    /// Saves left out: too few free blocks on the card
    pub full: Vec<String>,
    /// VMU games (mini-games) left out: one sits from block 0 up and is never moved
    pub games: Vec<String>,
}

/// The saves of the card `old` merged into the card `img`: each one `img` lacks added, and of two of one name
/// the newer kept
pub fn merge(img: &mut [u8], old: &[u8]) -> Result<Merged, String> {
    let have = saves(img)?;
    let mut m = Merged::default();
    for s in saves(old)? {
        if s.game() {
            m.games.push(s.name);
            continue;
        }
        let theirs = have.iter().find(|h| h.name == s.name);
        if let Some(t) = theirs {
            if t.game() || t.when() >= s.when() {
                continue;
            }
            // (put back if the newer doesn't fit where the older was)
            let before = img.to_vec();
            remove(img, &s.name);
            if add(img, &s) {
                m.replaced += 1;
            } else {
                img.copy_from_slice(&before);
                m.full.push(s.name);
            }
            continue;
        }
        if add(img, &s) {
            m.added += 1;
        } else {
            m.full.push(s.name);
        }
    }
    Ok(m)
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;

    /// A card with these saves (name, blocks, a BCD year, a fill byte)
    pub(crate) fn card(saves: &[(&str, usize, u8, u8)]) -> Vec<u8> {
        let mut img = blank();
        for &(name, size, year, fill) in saves {
            let mut entry = [0u8; 32];
            entry[0] = DATA;
            let n = format!("{name:<12}");
            entry[4..16].copy_from_slice(&n.as_bytes()[..12]);
            entry[0x10] = 0x20;
            entry[0x11] = year;
            put16(&mut entry, 0x18, size as u16);
            let s = Save { name: name.into(), entry, data: vec![fill; size * BLOCK] };
            assert!(add(&mut img, &s));
        }
        img
    }

    fn names(img: &[u8]) -> Vec<String> {
        let mut n: Vec<String> = saves(img).unwrap().into_iter().map(|s| s.name).collect();
        n.sort();
        n
    }

    #[test]
    fn a_blank_card_is_formatted_and_empty() {
        let b = blank();
        assert_eq!(b.len(), SIZE);
        assert_eq!(&b[ROOT * BLOCK..ROOT * BLOCK + 16], &[0x55; 16]);
        assert!(saves(&b).unwrap().is_empty());
        assert_eq!((0..USER).filter(|&k| fat(&b, k) == FREE).count(), USER);
    }

    #[test]
    fn knullis_short_card_gets_its_root_block() {
        // 255 blocks, its FAT free and no root block, as on a real Knulli card
        let mut short = blank()[..ROOT * BLOCK].to_vec();
        short[FAT * BLOCK..(FAT + 1) * BLOCK].chunks_mut(2).for_each(|c| c.copy_from_slice(&FREE.to_le_bytes()));
        let img = image(&short).unwrap();
        assert_eq!(img.len(), SIZE);
        assert_eq!(&img[ROOT * BLOCK..ROOT * BLOCK + 16], &[0x55; 16]);
        assert_eq!(get16(&img, ROOT * BLOCK + 0x50), 200);
        assert!(saves(&img).unwrap().is_empty());
        assert!(image(&[0u8; 100]).is_err());
    }

    #[test]
    fn saves_merge_the_newer_kept() {
        let mut ours = card(&[("SONICADV_INT", 10, 0x01, 1), ("CRAZYTAXI___", 4, 0x05, 2)]);
        let old = card(&[("SONICADV_INT", 12, 0x02, 3), ("CRAZYTAXI___", 4, 0x03, 4), ("SHENMUE_____", 20, 0x01, 5)]);
        let m = merge(&mut ours, &old).unwrap();
        assert_eq!(m, Merged { added: 1, replaced: 1, full: vec![], games: vec![] });
        assert_eq!(names(&ours), ["CRAZYTAXI___", "SHENMUE_____", "SONICADV_INT"].map(String::from));
        let s = saves(&ours).unwrap();
        let get = |n: &str| s.iter().find(|x| x.name == n).unwrap().clone();
        assert_eq!(get("SONICADV_INT").data, vec![3u8; 12 * BLOCK]); // the old card's, newer
        assert_eq!(get("CRAZYTAXI___").data, vec![2u8; 4 * BLOCK]); // this card's, newer
        assert_eq!(get("SHENMUE_____").data, vec![5u8; 20 * BLOCK]);
        // the blocks add up: 12 + 4 + 20 used
        assert_eq!((0..USER).filter(|&k| fat(&ours, k) == FREE).count(), USER - 36);
    }

    #[test]
    fn a_full_card_leaves_out_what_doesnt_fit() {
        // 5 blocks free; the newer BIG needs more than the older one leaves
        let mut ours = card(&[("BIG_________", 150, 0x01, 1), ("FILL________", 45, 0x01, 6)]);
        let old = card(&[("SMALL_______", 5, 0x01, 2), ("LARGE_______", 30, 0x01, 3), ("BIG_________", 160, 0x09, 4)]);
        let m = merge(&mut ours, &old).unwrap();
        assert_eq!(m.added, 1);
        assert_eq!(m.full, ["LARGE_______", "BIG_________"].map(String::from));
        // the older BIG stays where the newer one doesn't fit
        let s = saves(&ours).unwrap();
        assert_eq!(s.iter().find(|x| x.name == "BIG_________").unwrap().data, vec![1u8; 150 * BLOCK]);
        assert_eq!((0..USER).filter(|&k| fat(&ours, k) == FREE).count(), 0);
    }

    #[test]
    fn a_broken_chain_is_an_error() {
        let mut img = card(&[("SONICADV_INT", 3, 0x01, 1)]);
        let at = entries().find(|&a| img[a] == DATA).unwrap();
        let first = get16(&img, at + 2) as usize;
        set_fat(&mut img, first, END);
        assert!(saves(&img).is_err());
    }
}
