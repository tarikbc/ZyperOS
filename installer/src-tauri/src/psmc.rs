//! A PlayStation memory card, as PCSX ReARMed and DuckStation keep it: the card's 128 KB as they are, 16 blocks
//! of 8 KB (the "psx-spx" notes' "Memory Card Data Format", which the emulators follow). Block 0 is the card's:
//! its header frame ("MC"), then a directory frame (128 bytes) for each of blocks 1-15: its state (0x51 a save's
//! first block, 0x52 a middle one, 0x53 its last, 0xA0 free, 0xA1-0xA3 a deleted one's), the save's size (on its
//! first), the next block of the save (0-14, 0xFFFF for none), its name ("BASLUS-00067..." on its first) and an
//! XOR of the frame. A save is its first frame's name and its chain of blocks.
//!
//! ZyperOS's PlayStation core keeps a game's own card, slot 1, as the libretro save (<game>.srm, these same
//! 128 KB) and one card for every game in slot 2, Saves/pcsx-card2.mcd (frontend/libretro.c, load_memcards:
//! pcsx_rearmed_memcard1 "libretro" and pcsx_rearmed_memcard2 "shared", the defaults, which ZyperOS keeps). A
//! card shared by every game elsewhere (DuckStation's) is merged save by save into slot 2. The card keeps no time
//! a save was made, so of two of one name the card file saved later is taken as the newer.

pub const SIZE: usize = 128 * 1024;
const BLOCK: usize = 8 * 1024;
const FRAME: usize = 128;
const BLOCKS: usize = 15;
const FIRST: u8 = 0x51;
const MIDDLE: u8 = 0x52;
const LAST: u8 = 0x53;
const NONE: u16 = 0xffff;

/// One save of a card
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Save {
    /// Its name ("BASLUS-00067MASTER")
    pub name: String,
    /// Its blocks' directory frames, in order
    pub frames: Vec<[u8; FRAME]>,
    /// Its blocks, in order
    pub data: Vec<u8>,
}

fn frame(img: &[u8], b: usize) -> &[u8] {
    &img[(b + 1) * FRAME..(b + 2) * FRAME]
}

fn sum(f: &mut [u8]) {
    f[FRAME - 1] = f[..FRAME - 1].iter().fold(0, |x, b| x ^ b);
}

fn free_frame() -> [u8; FRAME] {
    let mut f = [0u8; FRAME];
    f[0] = 0xa0;
    f[8..10].copy_from_slice(&NONE.to_le_bytes());
    sum(&mut f);
    f
}

/// A card as the emulators keep one: 128 KB, its header frame "MC"
pub fn image(bytes: &[u8]) -> Result<Vec<u8>, String> {
    if bytes.len() != SIZE || &bytes[..2] != b"MC" {
        return Err("Not a PlayStation memory card ZyperOS reads".into());
    }
    Ok(bytes.to_vec())
}

/// A blank card, as a PlayStation formats one
pub fn blank() -> Vec<u8> {
    let mut img = vec![0u8; SIZE];
    let mut head = [0u8; FRAME];
    head[..2].copy_from_slice(b"MC");
    sum(&mut head);
    img[..FRAME].copy_from_slice(&head);
    for b in 0..BLOCKS {
        img[(b + 1) * FRAME..(b + 2) * FRAME].copy_from_slice(&free_frame());
    }
    // the broken sector list (frames 16-35), none broken
    for k in 16..36 {
        let mut f = [0u8; FRAME];
        f[..4].copy_from_slice(&[0xff; 4]);
        f[8..10].copy_from_slice(&NONE.to_le_bytes());
        sum(&mut f);
        img[k * FRAME..(k + 1) * FRAME].copy_from_slice(&f);
    }
    // the write test frame, the header's copy
    img[63 * FRAME..64 * FRAME].copy_from_slice(&head);
    img
}

/// Its saves: each first block's chain followed, a broken one an error
pub fn saves(img: &[u8]) -> Result<Vec<Save>, String> {
    let mut out = Vec::new();
    for b in 0..BLOCKS {
        let f = frame(img, b);
        if f[0] != FIRST {
            continue;
        }
        let name = name_of(f);
        let mut s = Save { name: name.clone(), frames: Vec::new(), data: Vec::new() };
        let mut at = b;
        loop {
            let mut fr = [0u8; FRAME];
            fr.copy_from_slice(frame(img, at));
            s.data.extend_from_slice(&img[(at + 1) * BLOCK..(at + 2) * BLOCK]);
            let next = u16::from_le_bytes([fr[8], fr[9]]);
            s.frames.push(fr);
            if next == NONE {
                break;
            }
            at = next as usize;
            if at >= BLOCKS || s.frames.len() >= BLOCKS || !matches!(frame(img, at)[0], MIDDLE | LAST) {
                return Err(format!("The PlayStation memory card's {name} is broken"));
            }
        }
        out.push(s);
    }
    Ok(out)
}

fn name_of(f: &[u8]) -> String {
    String::from_utf8_lossy(&f[0x0a..0x1e]).trim_end_matches('\0').to_string()
}

/// A save taken off a card: its blocks' frames made free
fn remove(img: &mut [u8], name: &str) {
    let Some(first) = (0..BLOCKS).find(|&b| frame(img, b)[0] == FIRST && name_of(frame(img, b)) == name) else { return };
    let mut at = first;
    for _ in 0..BLOCKS {
        let next = u16::from_le_bytes([frame(img, at)[8], frame(img, at)[9]]);
        img[(at + 1) * FRAME..(at + 2) * FRAME].copy_from_slice(&free_frame());
        if next == NONE {
            break;
        }
        at = next as usize;
    }
}

/// A save put in a card's free blocks, lowest first: false when it has too few
fn add(img: &mut [u8], s: &Save) -> bool {
    let free: Vec<usize> = (0..BLOCKS).filter(|&b| !matches!(frame(img, b)[0], FIRST | MIDDLE | LAST)).take(s.frames.len()).collect();
    if free.len() < s.frames.len() || s.frames.is_empty() {
        return false;
    }
    for (k, &b) in free.iter().enumerate() {
        let mut f = s.frames[k];
        let next = free.get(k + 1).map_or(NONE, |&n| n as u16);
        f[8..10].copy_from_slice(&next.to_le_bytes());
        sum(&mut f);
        img[(b + 1) * FRAME..(b + 2) * FRAME].copy_from_slice(&f);
        img[(b + 1) * BLOCK..(b + 2) * BLOCK].copy_from_slice(&s.data[k * BLOCK..(k + 1) * BLOCK]);
    }
    true
}

/// What a merge did
#[derive(Debug, Default, PartialEq, Eq)]
pub struct Merged {
    pub added: u32,
    pub replaced: u32,
    /// Saves left out: too few free blocks
    pub full: Vec<String>,
}

/// The saves of card `old` merged into card `img`: each one `img` lacks added, and of two of one name `old`'s
/// where `old_newer` (its file saved later)
pub fn merge(img: &mut [u8], old: &[u8], old_newer: bool) -> Result<Merged, String> {
    let have = saves(img)?;
    let mut m = Merged::default();
    for s in saves(old)? {
        if have.iter().any(|h| h.name == s.name) {
            if !old_newer {
                continue;
            }
            let before = img.to_vec();
            remove(img, &s.name);
            if add(img, &s) {
                m.replaced += 1;
            } else {
                img.copy_from_slice(&before);
                m.full.push(s.name);
            }
        } else if add(img, &s) {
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

    /// A card with these saves (name, blocks, a fill byte)
    pub(crate) fn card(saves: &[(&str, usize, u8)]) -> Vec<u8> {
        let mut img = blank();
        for &(name, n, fill) in saves {
            let frames = (0..n)
                .map(|k| {
                    let mut f = [0u8; FRAME];
                    f[0] = if k == 0 { FIRST } else if k + 1 == n { LAST } else { MIDDLE };
                    if k == 0 {
                        f[4..8].copy_from_slice(&((n * BLOCK) as u32).to_le_bytes());
                        f[0x0a..0x0a + name.len()].copy_from_slice(name.as_bytes());
                    }
                    f
                })
                .collect();
            assert!(add(&mut img, &Save { name: name.into(), frames, data: vec![fill; n * BLOCK] }));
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
        assert_eq!(&b[..2], b"MC");
        assert!(saves(&b).unwrap().is_empty());
        assert!(image(&b).is_ok());
        assert!(image(&b[..SIZE - 1]).is_err());
        assert!(image(&[0u8; SIZE]).is_err());
        // each frame's XOR holds
        for k in 0..36 {
            assert_eq!(b[k * FRAME..(k + 1) * FRAME].iter().fold(0, |x, y| x ^ y), 0);
        }
    }

    #[test]
    fn saves_merge() {
        let mut ours = card(&[("BASLUS-00067MASTER", 1, 1), ("BASCUS-94163FF7", 2, 2)]);
        let old = card(&[("BASCUS-94163FF7", 3, 3), ("BASLUS-00557RAYMAN", 1, 4)]);
        // ours newer: its FF7 stays
        let mut a = ours.clone();
        assert_eq!(merge(&mut a, &old, false).unwrap(), Merged { added: 1, replaced: 0, full: vec![] });
        assert_eq!(saves(&a).unwrap().iter().find(|s| s.name == "BASCUS-94163FF7").unwrap().data, vec![2u8; 2 * BLOCK]);
        // the old card newer: its FF7 taken
        assert_eq!(merge(&mut ours, &old, true).unwrap(), Merged { added: 1, replaced: 1, full: vec![] });
        assert_eq!(names(&ours), ["BASCUS-94163FF7", "BASLUS-00067MASTER", "BASLUS-00557RAYMAN"].map(String::from));
        assert_eq!(saves(&ours).unwrap().iter().find(|s| s.name == "BASCUS-94163FF7").unwrap().data, vec![3u8; 3 * BLOCK]);
        let used = (0..BLOCKS).filter(|&b| matches!(frame(&ours, b)[0], FIRST | MIDDLE | LAST)).count();
        assert_eq!(used, 5);
        for k in 0..16 {
            assert_eq!(ours[k * FRAME..(k + 1) * FRAME].iter().fold(0, |x, y| x ^ y), 0);
        }
    }

    #[test]
    fn a_full_card_leaves_out_what_doesnt_fit() {
        let mut ours = card(&[("BIG", 13, 1)]);
        let old = card(&[("SMALL", 2, 2), ("MORE", 1, 3)]);
        let m = merge(&mut ours, &old, true).unwrap();
        assert_eq!((m.added, m.full), (1, vec!["MORE".to_string()]));
    }

    #[test]
    fn a_broken_chain_is_an_error() {
        let mut img = card(&[("BASLUS-00067MASTER", 2, 1)]);
        let at = (0..BLOCKS).find(|&b| frame(&img, b)[0] == FIRST).unwrap();
        let next = u16::from_le_bytes([frame(&img, at)[8], frame(&img, at)[9]]) as usize;
        img[(next + 1) * FRAME] = 0xa0;
        assert!(saves(&img).is_err());
    }
}
