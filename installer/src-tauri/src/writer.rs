// Writing a card image to a card: the whole image for a fresh install, or
// only its system part for an update. The GKD Pixel 2's image has an MBR, the
// Brick's a GPT: sector 0 holds the GPT's "protective" MBR entry, and its
// header and partition list follow in sectors 1 to 33.
//
// AN UPDATE writes the image from `skip` (the bootloader: 32 KB on the Pixel,
// 128 KB on the Brick) to the end of the root, partition `through`, and
// nothing past it: the Brick's state partition after the root (its Bluetooth
// pairings) and the games partition the first boot added over the rest of the
// card stay as they are. That is only safe while the card's partitions are
// where the image's are, so the card's own table is checked first, and
// nothing is written when they differ. Its table is never written either, so
// an update cut short is finished by running it again.
//
// A FRESH INSTALL writes the whole image, the partition table LAST. The
// first thing written is an empty table, an MBR's signature with no entries,
// so the computer sees a disk with no partitions to mount while the rest goes
// on, and a card that is pulled halfway has none rather than half a system
// that looks whole. Not zeros: Windows takes a card whose first sector is
// zeros for one whole unformatted volume, mounts it mid-write, offers to
// format it and refuses the writes inside it (seen 2026-10-24). On the Brick the
// GPT is fitted to the card as it goes on: as the image has it, it describes a
// disk the image's size (its second copy at the image's end, its protective
// MBR covering only the image), which Windows "repairs" when the card goes in,
// leaving a primary header that points its partition list into the boot
// loader (seen 2026-10-24). So the protective MBR covers the card, the headers
// name its last sector, and the second copy goes at the card's end.
//
// A fresh install also makes the card's games partition, ZYPEROS, as the
// handheld's first start would (plastron's datapart): where datapart puts it,
// over the rest of the card, formatted exFAT as its mkfs.exfat formats it
// (exfat.rs), with ZyperOS's own files on it from the same image (seed.rs,
// the folder that start would copy). It goes on after the image and before
// the table, so until the table is written the card still shows no
// partitions; the handheld then finds it all there and copies nothing.
// Updates leave it as it is.
//
// Both read everything back against a second pass of the image: no checksum
// to trust, and a mismatch says where it is. Everything here works on any
// Read + Write + Seek, so the tests run it on files.

use std::io::{self, Read, Seek, SeekFrom, Write};

pub const SECTOR: u64 = 512;

/// Written and read this much at a time: a whole number of sectors, as raw
/// disks on Windows and macOS insist.
const CHUNK: usize = 4 << 20;

/// A GPT's own sectors at the start of the disk: the protective MBR, the
/// header, and 128 partition entries of 128 bytes, as genimage writes them.
/// Read in full from card and image; an MBR's table is only the first.
pub const GPT_SECTORS: u64 = 34;
pub const HEAD: usize = (GPT_SECTORS * SECTOR) as usize;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Partition {
    pub kind: u8,
    /// In sectors, as the table has them
    pub start: u64,
    pub sectors: u64,
}

impl Partition {
    fn end(&self) -> u64 {
        self.start + self.sectors
    }
}

/// An MBR's four primary entries, None where one is empty.
pub fn partitions(sector0: &[u8]) -> Option<[Option<Partition>; 4]> {
    if sector0.len() < 512 || sector0[510..512] != [0x55, 0xAA] {
        return None;
    }
    let mut out = [None; 4];
    for (i, slot) in out.iter_mut().enumerate() {
        let e = &sector0[446 + 16 * i..462 + 16 * i];
        let start = u64::from(u32::from_le_bytes([e[8], e[9], e[10], e[11]]));
        let sectors = u64::from(u32::from_le_bytes([e[12], e[13], e[14], e[15]]));
        if e[4] != 0 && sectors != 0 {
            *slot = Some(Partition { kind: e[4], start, sectors });
        }
    }
    Some(out)
}

/// Whether sector 0 is a GPT's protective MBR: one entry of type 0xEE.
fn is_gpt(sector0: &[u8]) -> bool {
    partitions(sector0).is_some_and(|p| p.iter().flatten().any(|e| e.kind == 0xEE))
}

/// A GPT's partitions, from the disk's first sectors (HEAD bytes), in their
/// slots, None where one is empty; None if there is no GPT header. `kind` is
/// 0 for all of them: what an update checks is where they are.
pub fn gpt_partitions(head: &[u8]) -> Option<Vec<Option<Partition>>> {
    let header = head.get(512..604)?;
    if &header[..8] != b"EFI PART" {
        return None;
    }
    let u32_at = |o: usize| u32::from_le_bytes(header[o..o + 4].try_into().unwrap());
    let lba = u64::from_le_bytes(header[72..80].try_into().unwrap());
    let (count, size) = (u32_at(80) as usize, u32_at(84) as usize);
    if size < 128 || count > 128 {
        return None;
    }
    let mut out = Vec::new();
    for i in 0..count {
        let at = usize::try_from(lba * SECTOR).ok()? + i * size;
        let e = head.get(at..at + 128)?;
        let first = u64::from_le_bytes(e[32..40].try_into().unwrap());
        let last = u64::from_le_bytes(e[40..48].try_into().unwrap());
        out.push((e[..16] != [0u8; 16] && last >= first).then(|| Partition { kind: 0, start: first, sectors: last - first + 1 }));
    }
    while out.last() == Some(&None) {
        out.pop();
    }
    Some(out)
}

/// A disk's partitions from its first sectors, whichever kind of table.
pub fn table_of(head: &[u8]) -> Option<Vec<Option<Partition>>> {
    if is_gpt(head) {
        gpt_partitions(head)
    } else {
        partitions(head).map(|p| p.to_vec())
    }
}

/// CRC-32 as the GPT uses it (IEEE, reflected), for its headers and list.
fn crc32(data: &[u8]) -> u32 {
    let mut crc = 0xFFFF_FFFFu32;
    for &b in data {
        crc ^= u32::from(b);
        for _ in 0..8 {
            crc = if crc & 1 != 0 { (crc >> 1) ^ 0xEDB8_8320 } else { crc >> 1 };
        }
    }
    !crc
}

/// A GPT image's first sectors fitted to a card of `card_bytes`, and the
/// second copy for the card's end: the partition list, then the header, from
/// the returned offset. Also where the image's own second header was, to clear.
fn fit_gpt(head: &[u8], card_bytes: u64) -> Result<(Vec<u8>, u64, Vec<u8>, u64), String> {
    let u64_at = |h: &[u8], o: usize| u64::from_le_bytes(h[o..o + 8].try_into().unwrap());
    let u32_at = |h: &[u8], o: usize| u32::from_le_bytes(h[o..o + 4].try_into().unwrap());
    let mut head = head.to_vec();
    let size = u32_at(&head, 512 + 12) as usize;
    let list_at = u64_at(&head, 512 + 72);
    let list_len = u32_at(&head, 512 + 80) as usize * u32_at(&head, 512 + 84) as usize;
    if size < 92 || size > 512 || list_at != 2 || 1024 + list_len > head.len() {
        return Err("The image's partition table is not laid out as expected".into());
    }
    let list = head[1024..1024 + list_len].to_vec();
    let list_sectors = (list_len as u64).div_ceil(SECTOR);
    let last = card_bytes / SECTOR - 1;
    let old_backup = u64_at(&head, 512 + 32);
    let ends = gpt_partitions(&head).unwrap_or_default().into_iter().flatten().map(|p| p.end()).max().unwrap_or(0);
    if ends > last - list_sectors {
        return Err("This card is too small for ZyperOS.".into());
    }
    // Protective MBR: one 0xEE entry from sector 1 over the whole card
    let cover = (last).min(0xFFFF_FFFF) as u32;
    head[446 + 12..446 + 16].copy_from_slice(&cover.to_le_bytes());
    let mut header = head[512..512 + size].to_vec();
    // The list's checksum, for a list the games partition was added to
    header[88..92].copy_from_slice(&crc32(&list).to_le_bytes());
    header[32..40].copy_from_slice(&last.to_le_bytes());
    header[48..56].copy_from_slice(&(last - list_sectors - 1).to_le_bytes());
    let sum = |h: &mut Vec<u8>| {
        h[16..20].fill(0);
        let c = crc32(h);
        h[16..20].copy_from_slice(&c.to_le_bytes());
    };
    let mut backup = header.clone();
    sum(&mut header);
    head[512..512 + size].copy_from_slice(&header);
    backup[24..32].copy_from_slice(&last.to_le_bytes());
    backup[32..40].copy_from_slice(&1u64.to_le_bytes());
    backup[72..80].copy_from_slice(&(last - list_sectors).to_le_bytes());
    sum(&mut backup);
    let mut tail = list;
    tail.resize((list_sectors * SECTOR) as usize, 0);
    tail.extend_from_slice(&backup);
    tail.resize(((list_sectors + 1) * SECTOR) as usize, 0);
    Ok((head, (last - list_sectors) * SECTOR, tail, old_backup * SECTOR))
}

/// datapart's 4 MiB boundary (the card's erase blocks), in sectors
const GAMES_ALIGN: u64 = 8192;
/// sfdisk's grain, where it ends a GPT partition it sizes itself
const GRAIN: u64 = 2048;
/// The games partition's type in a GPT: Microsoft basic data (datapart)
const GAMES_GUID: [u8; 16] = [
    0xA2, 0xA0, 0xD0, 0xEB, 0xE5, 0xB9, 0x33, 0x44, 0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7,
];

/// Where the games partition goes, and in which slot of the table.
#[derive(Debug, PartialEq, Eq)]
pub struct Games {
    pub slot: usize,
    pub part: Partition,
}

/// A GPT entry's name (UTF-16, up to 36 characters).
fn gpt_name(e: &[u8]) -> String {
    let units: Vec<u16> = e[56..128].as_chunks::<2>().0.iter().map(|c| u16::from_le_bytes(*c)).take_while(|&c| c != 0).collect();
    String::from_utf16_lossy(&units)
}

/// Where the handheld's first start would put the games partition, from the
/// image's table and the card's size, as plastron's datapart works it out
/// (verified against sfdisk 2.41, the images' own, 2026-12-14):
///
/// - an MBR (the Pixel 2, R36S and G350): entry 3, after root or root B
///   (entries 2 and 4), whichever ends later, on a 4 MiB boundary, to the
///   card's last sector (`sfdisk -N 3`), type 7;
/// - a GPT (the Brick and Smart Pros): the entry after the one named
///   plastron-root-b, after it on a 4 MiB boundary, to the last 1 MiB
///   boundary before the GPT's second copy (`sfdisk --append`), named
///   zyperos. No root B, no games partition, as datapart makes none.
///
fn games_place(head: &[u8], card_bytes: u64) -> Result<Option<Games>, String> {
    let laid_out = || "The image's partition table is not laid out as expected".to_string();
    let small = || "This card is too small for ZyperOS.".to_string();
    let card_sectors = card_bytes / SECTOR;
    let place = |after: u64, end: u64| -> Result<Partition, String> {
        let start = after.div_ceil(GAMES_ALIGN) * GAMES_ALIGN;
        let sectors = end.checked_sub(start).filter(|&n| n > 0).ok_or_else(small)?;
        Ok(Partition { kind: 0, start, sectors })
    };
    if !is_gpt(head) {
        let parts = partitions(head).ok_or_else(laid_out)?;
        if parts[2].is_some() {
            return Err(laid_out());
        }
        let after = [parts[1], parts[3]].iter().flatten().map(|p| p.end()).max().ok_or_else(laid_out)?;
        // An MBR counts sectors in 32 bits: a card past 2 TiB ends there
        let mut part = place(after, card_sectors.min(u64::from(u32::MAX)))?;
        if part.start > u64::from(u32::MAX) {
            return Err(laid_out());
        }
        part.kind = 0x07;
        return Ok(Some(Games { slot: 2, part }));
    }
    let size = u32::from_le_bytes(head[512 + 84..512 + 88].try_into().unwrap()) as usize;
    let count = u32::from_le_bytes(head[512 + 80..512 + 84].try_into().unwrap()) as usize;
    let entry = |i: usize| head.get(1024 + size * i..1024 + size * i + 128);
    let Some(root_b) = (0..count).find(|&i| entry(i).is_some_and(|e| e[..16] != [0u8; 16] && gpt_name(e) == "plastron-root-b"))
    else {
        return Ok(None);
    };
    let slot = root_b + 1;
    if slot >= count || entry(slot).is_none_or(|e| e[..16] != [0u8; 16]) {
        return Err(laid_out());
    }
    let e = entry(root_b).unwrap();
    let after = u64::from_le_bytes(e[40..48].try_into().unwrap()) + 1;
    // The last usable sector once the GPT is fitted to the card (fit_gpt):
    // before its list and second header at the card's end
    let list_sectors = ((count * size) as u64).div_ceil(SECTOR);
    let last_usable = card_sectors.checked_sub(list_sectors + 2).ok_or_else(small)?;
    let end = (last_usable + 1) / GRAIN * GRAIN;
    Ok(Some(Games { slot, part: place(after, end)? }))
}

/// Sixteen bytes no other card shares, for the games partition's GPT entry
/// (a version 4 UUID, as sfdisk gives it), from the clock and this process's
/// own random keys.
fn unique_guid() -> [u8; 16] {
    use std::hash::{BuildHasher, Hasher};
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap_or_default();
    let mut g = [0u8; 16];
    for (i, half) in g.as_chunks_mut::<8>().0.iter_mut().enumerate() {
        let mut h = std::collections::hash_map::RandomState::new().build_hasher();
        h.write_u128(now.as_nanos());
        h.write_usize(i);
        half.copy_from_slice(&h.finish().to_le_bytes());
    }
    g[7] = (g[7] & 0x0F) | 0x40;
    g[8] = (g[8] & 0x3F) | 0x80;
    g
}

/// An MBR entry's CHS address, as sfdisk writes one: 255 heads and 63
/// sectors a track, and past cylinder 1023 the largest there is.
fn chs(lba: u64) -> [u8; 3] {
    let c = lba / (255 * 63);
    if c > 1023 {
        return [0xFE, 0xFF, 0xFF];
    }
    let h = (lba / 63) % 255;
    let s = lba % 63 + 1;
    [h as u8, (s as u8) | (((c >> 8) as u8) << 6), c as u8]
}

/// The games partition into the image's table, in memory.
fn add_games(head: &mut [u8], games: &Games) {
    let p = games.part;
    if !is_gpt(head) {
        let e = &mut head[446 + 16 * games.slot..462 + 16 * games.slot];
        e.fill(0);
        e[1..4].copy_from_slice(&chs(p.start));
        e[4] = p.kind;
        e[5..8].copy_from_slice(&chs(p.end() - 1));
        e[8..12].copy_from_slice(&(p.start as u32).to_le_bytes());
        e[12..16].copy_from_slice(&(p.sectors as u32).to_le_bytes());
        return;
    }
    let size = u32::from_le_bytes(head[512 + 84..512 + 88].try_into().unwrap()) as usize;
    let e = &mut head[1024 + size * games.slot..1024 + size * (games.slot + 1)];
    e.fill(0);
    e[..16].copy_from_slice(&GAMES_GUID);
    e[16..32].copy_from_slice(&unique_guid());
    e[32..40].copy_from_slice(&p.start.to_le_bytes());
    e[40..48].copy_from_slice(&(p.end() - 1).to_le_bytes());
    for (i, c) in "zyperos".encode_utf16().enumerate() {
        e[56 + 2 * i..58 + 2 * i].copy_from_slice(&c.to_le_bytes());
    }
}

/// The games partition formatted, with ZyperOS's own files in (seed.rs):
/// the volume's bytes onto the card in chunks, then each of the seed's
/// files where the volume puts it, as the image gives its bytes; then, with
/// `verify`, all of it read back and compared, as the image is. A file's bytes go on in
/// whole sectors, as raw disks insist, its last padded with zeros inside its
/// last cluster, and are compared by their SHA-256.
fn write_volume(
    card: &mut dyn Card,
    at: u64,
    v: &crate::exfat::Volume,
    seed: Option<&crate::seed::Seed>,
    open: OpenImage,
    verify: bool,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<(), String> {
    use sha2::{Digest, Sha256};
    let seed_bytes = seed.map_or(0, |s| s.bytes);
    let total = if verify { 2 * (v.len + seed_bytes) } else { v.len + seed_bytes };
    let mut buf = vec![0u8; CHUNK];
    let mut back = vec![0u8; CHUNK];
    progress(Progress::Formatting { done: 0, total });
    card.seek(SeekFrom::Start(at)).map_err(|e| format!("Seeking on the card: {e}"))?;
    let mut done = 0;
    while done < v.len {
        if cancelled() {
            return Err("cancelled".into());
        }
        let n = CHUNK.min((v.len - done) as usize);
        v.fill(done, &mut buf[..n]);
        card.write_all(&buf[..n]).map_err(|e| format!("Writing the card at byte {}: {e}", at + done))?;
        done += n as u64;
        progress(Progress::Formatting { done, total });
    }
    // Where each piece went, how long, and its SHA-256
    let mut pieces: Vec<(u64, usize, [u8; 32])> = Vec::new();
    if let Some(seed) = seed {
        let place: std::collections::HashMap<usize, (u64, u64)> = v.files.iter().map(|&(n, o, l)| (n, (o, l))).collect();
        let mut written = 0u64;
        let mut padded = Vec::new();
        seed.stream(
            open,
            &mut |n, off, piece| {
                if cancelled() {
                    return Err("cancelled".into());
                }
                let &(o, len) = place.get(&n).ok_or_else(|| "A file of ZyperOS's that the card has no room for".to_string())?;
                let end = off + piece.len() as u64;
                // Whole sectors from a sector's start; only a file's end short
                if !off.is_multiple_of(SECTOR) || end > len || (!(piece.len() as u64).is_multiple_of(SECTOR) && end != len) {
                    return Err("A file of ZyperOS's in pieces this installer cannot place".into());
                }
                padded.clear();
                padded.extend_from_slice(piece);
                padded.resize((piece.len() as u64).div_ceil(SECTOR) as usize * SECTOR as usize, 0);
                let pos = at + o + off;
                card.seek(SeekFrom::Start(pos)).map_err(|e| format!("Seeking on the card: {e}"))?;
                card.write_all(&padded).map_err(|e| format!("Writing the card at byte {pos}: {e}"))?;
                pieces.push((pos, padded.len(), Sha256::digest(&padded).into()));
                written += piece.len() as u64;
                progress(Progress::Formatting { done: v.len + written, total });
                Ok(())
            },
            &mut |_, _| {},
            cancelled,
        )?;
        if written != seed_bytes {
            return Err("ZyperOS's files did not all come from the image".into());
        }
    }
    card.sync().map_err(|e| format!("Flushing the card: {e}"))?;
    if !verify {
        progress(Progress::Formatting { done: total, total });
        return Ok(());
    }
    card.drop_cache().map_err(|e| format!("Clearing the card's cache: {e}"))?;
    let failing = |pos: u64| {
        format!("The card did not read back what was written, at byte {pos}. The card may be failing: try again, or use another card.")
    };
    card.seek(SeekFrom::Start(at)).map_err(|e| format!("Seeking on the card: {e}"))?;
    let mut read = 0;
    while read < v.len {
        if cancelled() {
            return Err("cancelled".into());
        }
        let n = CHUNK.min((v.len - read) as usize);
        v.fill(read, &mut buf[..n]);
        card.read_exact(&mut back[..n]).map_err(|e| format!("Reading the card back at byte {}: {e}", at + read))?;
        if let Some(i) = buf[..n].iter().zip(&back[..n]).position(|(a, b)| a != b) {
            return Err(failing(at + read + i as u64));
        }
        read += n as u64;
        progress(Progress::Formatting { done: v.len + seed_bytes + read, total });
    }
    pieces.sort_by_key(|p| p.0);
    let mut checked = 0u64;
    for (pos, len, sum) in pieces {
        if cancelled() {
            return Err("cancelled".into());
        }
        back.resize(back.len().max(len), 0);
        card.seek(SeekFrom::Start(pos)).map_err(|e| format!("Seeking on the card: {e}"))?;
        card.read_exact(&mut back[..len]).map_err(|e| format!("Reading the card back at byte {pos}: {e}"))?;
        if <[u8; 32]>::from(Sha256::digest(&back[..len])) != sum {
            return Err(failing(pos));
        }
        checked = (checked + len as u64).min(seed_bytes);
        progress(Progress::Formatting { done: 2 * v.len + seed_bytes + checked, total });
    }
    progress(Progress::Formatting { done: total, total });
    Ok(())
}

/// Bytes written at `at`, flushed, and read back.
fn put_checked(card: &mut dyn Card, at: u64, data: &[u8]) -> Result<(), String> {
    card.seek(SeekFrom::Start(at)).map_err(|e| format!("Seeking on the card: {e}"))?;
    card.write_all(data).map_err(|e| format!("Writing the card's table: {e}"))?;
    card.sync().map_err(|e| format!("Flushing the card: {e}"))?;
    card.drop_cache().map_err(|e| format!("Clearing the card's cache: {e}"))?;
    card.seek(SeekFrom::Start(at)).map_err(|e| format!("Seeking on the card: {e}"))?;
    let mut back = vec![0u8; data.len()];
    card.read_exact(&mut back).map_err(|e| format!("Reading a partition table: {e}"))?;
    if back != data {
        return Err("The card did not read back its new partition table. The card may be failing: \
                    try again, or use another card."
            .into());
    }
    Ok(())
}

/// The bytes an update writes, from..to, the same offsets in image and card.
#[derive(Debug, PartialEq, Eq)]
pub struct Span {
    pub from: u64,
    pub to: u64,
}

/// Why a card can't be updated in place: shown as it is, so it says what to
/// do as well.
fn layout_differs(why: &str) -> String {
    format!(
        "This card's partitions are not where this version puts them ({why}), so it cannot be \
         updated in place. A fresh install will work, but it erases the card."
    )
}

/// What an update of this card from this image would write, or why it can't:
/// `image_head` and `card_head` are each disk's first sectors (an MBR's
/// sector 0 is enough), and the update writes from `skip` to the end of the
/// image's partition `through` (counted from 1).
pub fn plan_update(image_head: &[u8], image_len: u64, card_head: &[u8], skip: u64, through: usize) -> Result<Span, String> {
    let gpt = is_gpt(image_head);
    let image = table_of(image_head).ok_or("The image has no partition table")?;
    if gpt != is_gpt(card_head) {
        return Err(layout_differs("the card's partition table is another kind"));
    }
    let card = table_of(card_head).ok_or_else(|| layout_differs("the card has no partition table"))?;
    let ours: Vec<(usize, Partition)> =
        image.iter().enumerate().filter_map(|(i, p)| p.map(|p| (i, p))).collect();
    let first = ours.iter().map(|(_, p)| p.start).min().ok_or("The image has no partitions")? * SECTOR;
    let to = match image.get(through.wrapping_sub(1)) {
        Some(Some(p)) => p.end() * SECTOR,
        _ => return Err(format!("The image has no partition {through}")),
    };
    let table = if gpt { GPT_SECTORS * SECTOR } else { SECTOR };
    if skip < table || skip % SECTOR != 0 || skip > first {
        return Err(format!("An update cannot start at byte {skip} of this image"));
    }
    if image_len < to {
        return Err(format!("The image ({image_len} bytes) is shorter than its partitions ({to})"));
    }
    // The image's partitions exactly where the card has them, the ones the
    // update leaves too. Except a partition wholly past what the update
    // writes, which a card from before it may not have: root B, the second
    // system slot (docs/updates.md), which only a fresh install lays out. A
    // card without it keeps its games partition there, and the update never
    // writes past root A.
    for &(i, p) in &ours {
        match card.get(i).copied().flatten() {
            None if p.start * SECTOR >= to => {}
            Some(c) if c == p => {}
            Some(c) => {
                return Err(layout_differs(&format!(
                    "partition {}: sector {} for {} on the card, {} for {} in the image",
                    i + 1, c.start, c.sectors, p.start, p.sectors
                )))
            }
            None => return Err(layout_differs(&format!("the card has no partition {}", i + 1))),
        }
    }
    // ...and the card's others, the games partition, wholly past them: past
    // everything the image has where the card has it too, and always past
    // what the update writes
    let end = ours
        .iter()
        .filter(|(i, _)| card.get(*i).copied().flatten().is_some())
        .map(|(_, p)| p.end() * SECTOR)
        .max()
        .unwrap_or(0)
        .max(to);
    for (i, c) in card.iter().enumerate() {
        if let Some(c) = c {
            if image.get(i).copied().flatten().is_none() && c.start * SECTOR < end {
                return Err(layout_differs(&format!(
                    "the card's partition {} starts at sector {}, inside the system",
                    i + 1, c.start
                )));
            }
        }
    }
    Ok(Span { from: skip, to })
}

/// A card opened for writing, as each system opens it (device.rs).
pub trait Card: Read + Write + Seek {
    /// What was written is on the card, not in a cache.
    fn sync(&mut self) -> io::Result<()>;
    /// What is read next comes from the card, not memory: a read-back of the
    /// cache proves nothing.
    fn drop_cache(&mut self) -> io::Result<()> {
        Ok(())
    }
}

#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Progress {
    /// The release coming from GitHub, before anything is written
    Downloading { done: u64, total: u64 },
    Writing { done: u64, total: u64 },
    Checking { done: u64, total: u64 },
    /// A local image read once, against the SHA256SUMS beside it
    Verifying { done: u64, total: u64 },
    /// The image read for its system's lists of the closed files it needs,
    /// in bytes, in two passes (closed.rs, squashfs.rs)
    Reading { done: u64, total: u64 },
    /// ...and those files coming from where they are published, in bytes,
    /// before anything is written
    Fetching { done: u64, total: u64 },
    /// The player's PICO-8 going on the card (pico8.rs), by count of its two
    /// files: into Bios/PICO-8, or into the image's boot partition
    Pico8 { done: u64, total: u64 },
    /// ...and read back from Bios/PICO-8
    Pico8Check { done: u64, total: u64 },
    /// PortMaster's full installer coming from PortMaster's GitHub, in bytes,
    /// before anything is written (portmaster.rs)
    PortMaster { done: u64, total: u64 },
    /// ...copied to Roms/Ports/PortMaster-offline on the card, in bytes
    PortMasterCopy { done: u64, total: u64 },
    /// ...and read back from there
    PortMasterCheck { done: u64, total: u64 },
    /// The Migration Assistant's files from the old card going on, after
    /// the games, by count (migcopy.rs)
    Migrating { done: u64, total: u64 },
    /// A fresh install's games partition formatted, then read back, in
    /// bytes of both (exfat.rs)
    Formatting { done: u64, total: u64 },
    /// ZyperOS's own files for that partition found in the image, before
    /// anything is written: in bytes of the image read (seed.rs)
    Seed { done: u64, total: u64 },
    /// Add games (games.rs): the games' bytes copied and read back
    GameCopy { done: u64, total: u64 },
    /// Add games: games made into a .hive, .chd or .zip first, in
    /// thousandths of each game
    GameMake { done: u64, total: u64 },
    /// Add games: covers fetched and put on the card, in games (art.rs)
    GameArt { done: u64, total: u64 },
}

/// The image, from its first byte, as many times as asked.
pub type OpenImage<'a> = &'a dyn Fn() -> io::Result<Box<dyn Read + Send>>;

fn skip_bytes(r: &mut dyn Read, n: u64) -> Result<(), String> {
    let got = io::copy(&mut r.take(n), &mut io::sink()).map_err(|e| format!("Reading the image: {e}"))?;
    if got < n {
        return Err("The image ended early".into());
    }
    Ok(())
}

/// The image's bytes from..to onto the card at the same offsets, then, with
/// `verify`, read back and compared. `cancelled` is asked between chunks.
fn write_span(
    card: &mut dyn Card,
    open: OpenImage,
    from: u64,
    to: u64,
    verify: bool,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<(), String> {
    let total = to - from;
    let mut buf = vec![0u8; CHUNK];
    let mut image = open().map_err(|e| format!("Opening the image: {e}"))?;
    skip_bytes(&mut image, from)?;
    progress(Progress::Writing { done: 0, total });
    card.seek(SeekFrom::Start(from)).map_err(|e| format!("Seeking on the card: {e}"))?;
    let mut at = from;
    while at < to {
        if cancelled() {
            return Err("cancelled".into());
        }
        let n = CHUNK.min((to - at) as usize);
        image.read_exact(&mut buf[..n]).map_err(|e| format!("Reading the image at byte {at}: {e}"))?;
        card.write_all(&buf[..n]).map_err(|e| format!("Writing the card at byte {at}: {e}"))?;
        at += n as u64;
        progress(Progress::Writing { done: at - from, total });
    }
    card.sync().map_err(|e| format!("Flushing the card: {e}"))?;
    drop(image);
    // (the player's Verify data off: written and flushed, not read back)
    if !verify {
        return Ok(());
    }
    card.drop_cache().map_err(|e| format!("Clearing the card's cache: {e}"))?;

    let mut image = open().map_err(|e| format!("Opening the image: {e}"))?;
    let mut back = vec![0u8; CHUNK];
    skip_bytes(&mut image, from)?;
    card.seek(SeekFrom::Start(from)).map_err(|e| format!("Seeking on the card: {e}"))?;
    let mut at = from;
    while at < to {
        if cancelled() {
            return Err("cancelled".into());
        }
        let n = CHUNK.min((to - at) as usize);
        image.read_exact(&mut buf[..n]).map_err(|e| format!("Reading the image at byte {at}: {e}"))?;
        card.read_exact(&mut back[..n]).map_err(|e| format!("Reading the card back at byte {at}: {e}"))?;
        if let Some(i) = buf[..n].iter().zip(&back[..n]).position(|(a, b)| a != b) {
            return Err(format!(
                "The card did not read back what was written, at byte {}. The card may be failing: \
                 try again, or use another card.",
                at + i as u64
            ));
        }
        at += n as u64;
        progress(Progress::Checking { done: at - from, total });
    }
    Ok(())
}

/// A disk's first sectors: enough for either kind of table.
fn read_head(r: &mut dyn Read) -> Result<Vec<u8>, String> {
    let mut s = vec![0u8; HEAD];
    r.read_exact(&mut s).map_err(|e| format!("Reading a partition table: {e}"))?;
    Ok(s)
}

/// An update: the system part only, from `skip` to the end of partition
/// `through`, after checking the card can take it; always read back (Verify
/// data is New Install's).
pub fn update(
    card: &mut dyn Card,
    open: OpenImage,
    image_len: u64,
    skip: u64,
    through: usize,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<Span, String> {
    card.seek(SeekFrom::Start(0)).map_err(|e| format!("Seeking on the card: {e}"))?;
    let card_head = read_head(card)?;
    let image_head = read_head(&mut *open().map_err(|e| format!("Opening the image: {e}"))?)?;
    let span = plan_update(&image_head, image_len, &card_head, skip, through)?;
    write_span(card, open, span.from, span.to, true, progress, cancelled)?;
    Ok(span)
}

/// A fresh install: the whole image, a blank table first and the real one
/// last (an MBR's sector, or a GPT's 34, fitted to the card's `card_bytes`),
/// with the games partition made here. `image_len` must be a whole number
/// of sectors. `verify`: the image and the games partition read back and
/// compared once written (the player's Verify data); the tables always are.
#[allow(clippy::too_many_arguments)]
pub fn fresh(
    card: &mut dyn Card,
    open: OpenImage,
    image_len: u64,
    card_bytes: u64,
    seed: Option<&crate::seed::Seed>,
    verify: bool,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<(), String> {
    write_fresh(card, open, image_len, card_bytes, true, seed, verify, progress, cancelled)
}

/// The room for games a fresh install leaves on a card of `card_bytes`
/// from the image `open` (`image_len` bytes): its games partition's free
/// clusters' bytes once formatted with ZyperOS's own files on it (`seed`),
/// as write_fresh makes it. None for an image that makes no games partition
pub fn games_room(open: OpenImage, image_len: u64, card_bytes: u64, seed: Option<&crate::seed::Seed>) -> Result<Option<u64>, String> {
    let head = read_head(&mut *open().map_err(|e| format!("Opening the image: {e}"))?)?;
    table_of(&head).ok_or("The image has no partition table")?;
    if card_bytes < image_len {
        return Err("This card is too small for ZyperOS.".into());
    }
    let Some(g) = games_place(&head, card_bytes)? else { return Ok(None) };
    let v = crate::exfat::Volume::new(g.part.start, g.part.sectors, 0, 0, seed.map_or(&[], |s| &s.nodes))?;
    Ok(Some((u64::from(v.clusters) - v.used) * crate::exfat::CLUSTER))
}

/// A fresh install that leaves the card's setup to the handheld, as it was
/// before the installer made the games partition: the image alone, its
/// table fitted to the card, and no games partition, which the handheld's
/// first start adds over the rest of the card and fills with ZyperOS
/// (plastron's datapart and zyperos.init). Faster; no games can go on
/// before then.
pub fn fresh_system_only(
    card: &mut dyn Card,
    open: OpenImage,
    image_len: u64,
    card_bytes: u64,
    verify: bool,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<(), String> {
    write_fresh(card, open, image_len, card_bytes, false, None, verify, progress, cancelled)
}

#[allow(clippy::too_many_arguments)]
fn write_fresh(
    card: &mut dyn Card,
    open: OpenImage,
    image_len: u64,
    card_bytes: u64,
    with_games: bool,
    seed: Option<&crate::seed::Seed>,
    verify: bool,
    progress: &mut dyn FnMut(Progress),
    cancelled: &dyn Fn() -> bool,
) -> Result<(), String> {
    if image_len < HEAD as u64 || image_len % SECTOR != 0 {
        return Err(format!("The image ({image_len} bytes) is not a whole number of sectors"));
    }
    let mut head = read_head(&mut *open().map_err(|e| format!("Opening the image: {e}"))?)?;
    table_of(&head).ok_or("The image has no partition table")?;
    let gpt = is_gpt(&head);
    let table = if gpt { HEAD } else { SECTOR as usize };
    head.truncate(table);
    if card_bytes < image_len {
        return Err("This card is too small for ZyperOS.".into());
    }
    // The games partition, into the table and formatted, worked out before
    // anything is written: a card it doesn't fit on is too small
    let games = if with_games { games_place(&head, card_bytes)? } else { None };
    if let Some(g) = &games {
        add_games(&mut head, g);
    }
    let volume = match &games {
        Some(g) => Some(crate::exfat::Volume::new(
            g.part.start,
            g.part.sectors,
            crate::exfat::new_serial(),
            std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0),
            seed.map_or(&[], |s| &s.nodes),
        )?),
        None => None,
    };
    let fitted = if gpt { Some(fit_gpt(&head, card_bytes)?) } else { None };
    // From here the card is changed: the screen hears so first
    progress(Progress::Writing { done: 0, total: image_len - table as u64 });
    card.seek(SeekFrom::Start(0)).map_err(|e| format!("Seeking on the card: {e}"))?;
    let mut empty = vec![0u8; table];
    empty[510..512].copy_from_slice(&[0x55, 0xAA]);
    card.write_all(&empty).map_err(|e| format!("Clearing the card's table: {e}"))?;
    card.sync().map_err(|e| format!("Flushing the card: {e}"))?;
    write_span(card, open, table as u64, image_len, verify, progress, cancelled)?;
    if let Some((fitted_head, tail_at, tail, old_backup)) = fitted {
        // The image's own second header goes, the card's is written at its
        // end, and the primary last
        if old_backup + SECTOR <= image_len && old_backup < tail_at {
            put_checked(card, old_backup, &[0u8; SECTOR as usize])?;
        }
        // The games partition, which may start over where that copy was
        if let (Some(g), Some(v)) = (&games, &volume) {
            write_volume(card, g.part.start * SECTOR, v, seed, open, verify, progress, cancelled)?;
        }
        put_checked(card, tail_at, &tail)?;
        head = fitted_head;
    } else if let (Some(g), Some(v)) = (&games, &volume) {
        write_volume(card, g.part.start * SECTOR, v, seed, open, verify, progress, cancelled)?;
    }
    put_checked(card, 0, &head)
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;
    use std::io::Cursor;

    // A small card in the Pixel's shape, in sectors: the table, a gap, the
    // bootloader from 4 KB, boot and root, then the games partition
    const SKIP: u64 = 4096;
    const BOOT: Partition = Partition { kind: 0x0C, start: 16, sectors: 32 };
    const ROOT: Partition = Partition { kind: 0x83, start: 48, sectors: 80 };
    const GAMES: Partition = Partition { kind: 0x07, start: 128, sectors: 128 };
    const SYSTEM_END: usize = 128 * 512;
    const CARD_LEN: usize = 256 * 512;

    fn table(parts: &[Option<Partition>]) -> [u8; 512] {
        let mut s = [0u8; 512];
        for (i, p) in parts.iter().enumerate() {
            if let Some(p) = p {
                let e = &mut s[446 + 16 * i..462 + 16 * i];
                e[4] = p.kind;
                e[8..12].copy_from_slice(&(p.start as u32).to_le_bytes());
                e[12..16].copy_from_slice(&(p.sectors as u32).to_le_bytes());
            }
        }
        s[510] = 0x55;
        s[511] = 0xAA;
        s
    }

    /// An image whose bytes all differ from another seed's.
    fn image(parts: &[Option<Partition>], seed: u8) -> Vec<u8> {
        let end = parts.iter().flatten().map(|p| p.end()).max().unwrap() as usize * 512;
        let mut v: Vec<u8> = (0..end).map(|i| (i as u8).wrapping_mul(7).wrapping_add(seed)).collect();
        v[..512].copy_from_slice(&table(parts));
        v[512..SKIP as usize].fill(0);
        v
    }

    /// A card as the Pixel leaves it after its first boot.
    fn booted(old: &[u8]) -> Vec<u8> {
        let mut c = vec![0xEE; CARD_LEN];
        c[..old.len()].copy_from_slice(old);
        c[..512].copy_from_slice(&table(&[Some(BOOT), Some(ROOT), Some(GAMES)]));
        c[1000] = 0x42; // in the gap before the bootloader
        c
    }

    struct FileCard {
        data: Cursor<Vec<u8>>,
        /// Flips this byte as it is written: a card that lies
        corrupt_at: Option<u64>,
        /// Fails writes past this offset: a card pulled out
        fail_after: Option<u64>,
    }
    impl Read for FileCard {
        fn read(&mut self, b: &mut [u8]) -> io::Result<usize> { self.data.read(b) }
    }
    impl Write for FileCard {
        fn write(&mut self, b: &[u8]) -> io::Result<usize> {
            let at = self.data.position();
            // Pulled out: nothing past the cutoff, even partway through a write
            let b = match self.fail_after {
                Some(f) if at >= f => return Err(io::Error::other("pulled out")),
                Some(f) => &b[..b.len().min((f - at) as usize)],
                None => b,
            };
            let n = self.data.write(b)?;
            if let Some(bad) = self.corrupt_at.filter(|&x| x >= at && x < at + n as u64) {
                self.data.get_mut()[bad as usize] ^= 0xFF;
            }
            Ok(n)
        }
        fn flush(&mut self) -> io::Result<()> { Ok(()) }
    }
    impl Seek for FileCard {
        fn seek(&mut self, p: SeekFrom) -> io::Result<u64> { self.data.seek(p) }
    }
    impl Card for FileCard {
        fn sync(&mut self) -> io::Result<()> { Ok(()) }
    }

    fn card(data: Vec<u8>) -> FileCard {
        FileCard { data: Cursor::new(data), corrupt_at: None, fail_after: None }
    }

    fn opener(img: &[u8]) -> impl Fn() -> io::Result<Box<dyn Read + Send>> {
        let owned = img.to_vec();
        move || Ok(Box::new(Cursor::new(owned.clone())) as Box<dyn Read + Send>)
    }

    fn run_update(c: &mut FileCard, img: &[u8]) -> Result<Span, String> {
        update(c, &opener(img), img.len() as u64, SKIP, 2, &mut |_| {}, &|| false)
    }

    #[test]
    fn an_update_writes_the_system_and_nothing_else() {
        let parts = [Some(BOOT), Some(ROOT)];
        let before = booted(&image(&parts, 1));
        let new = image(&parts, 2);
        let mut c = card(before.clone());
        assert_eq!(run_update(&mut c, &new).unwrap(), Span { from: SKIP, to: SYSTEM_END as u64 });
        let after = c.data.into_inner();
        assert_eq!(after[..SKIP as usize], before[..SKIP as usize], "table and gap untouched");
        assert_eq!(after[SKIP as usize..SYSTEM_END], new[SKIP as usize..], "system written");
        assert_eq!(after[SYSTEM_END..], before[SYSTEM_END..], "games untouched");
    }

    #[test]
    fn a_card_never_booted_updates_too() {
        let parts = [Some(BOOT), Some(ROOT)];
        let mut c = card(image(&parts, 1));
        let new = image(&parts, 2);
        run_update(&mut c, &new).unwrap();
        assert_eq!(c.data.into_inner()[SKIP as usize..], new[SKIP as usize..]);
    }

    fn refused(before: Vec<u8>, img: &[u8], says: &str) {
        let mut c = card(before.clone());
        let err = run_update(&mut c, img).unwrap_err();
        assert!(err.contains(says), "{err:?} should say {says:?}");
        assert!(c.data.into_inner() == before, "a refusal wrote to the card");
    }

    #[test]
    fn a_bigger_root_partition_is_refused() {
        refused(booted(&image(&[Some(BOOT), Some(ROOT)], 1)),
                &image(&[Some(BOOT), Some(Partition { sectors: 96, ..ROOT })], 2), "partition 2");
    }

    #[test]
    fn a_games_partition_inside_the_system_is_refused() {
        let mut before = booted(&image(&[Some(BOOT), Some(ROOT)], 1));
        before[..512].copy_from_slice(&table(&[Some(BOOT), Some(ROOT), Some(Partition { start: 100, ..GAMES })]));
        refused(before, &image(&[Some(BOOT), Some(ROOT)], 2), "inside the system");
    }

    #[test]
    fn a_card_from_something_else_is_refused() {
        let mut other = vec![0x11; CARD_LEN];
        other[..512].copy_from_slice(&table(&[Some(Partition { kind: 0x0C, start: 2048, sectors: 4096 })]));
        refused(other, &image(&[Some(BOOT), Some(ROOT)], 2), "partition 1");
        refused(vec![0; CARD_LEN], &image(&[Some(BOOT), Some(ROOT)], 2), "no partition table");
    }

    #[test]
    fn a_card_that_reads_back_wrong_fails() {
        let parts = [Some(BOOT), Some(ROOT)];
        let mut c = card(booted(&image(&parts, 1)));
        c.corrupt_at = Some(50_000);
        assert!(run_update(&mut c, &image(&parts, 2)).unwrap_err().contains("at byte 50000"));
    }

    /// A card with room for the games partition after the image: 4 MiB
    /// boundaries, so 8192 sectors and the partition's, and an odd few more
    const FRESH_LEN: usize = (2 * 8192 + 77) * 512;

    fn fresh_card(old: &[u8]) -> FileCard {
        let mut c = booted(old);
        c.resize(FRESH_LEN, 0xEE);
        card(c)
    }

    /// A formatted games partition's boot sector, at `start`, for `sectors`
    fn assert_exfat(after: &[u8], start: u64, sectors: u64) {
        let b = &after[(start * 512) as usize..];
        assert_eq!(&b[3..11], b"EXFAT   ");
        assert_eq!(u64::from_le_bytes(b[64..72].try_into().unwrap()), start, "the volume's offset");
        assert_eq!(u64::from_le_bytes(b[72..80].try_into().unwrap()), sectors, "the volume's length");
        assert_eq!(b[..12 * 512], b[12 * 512..24 * 512], "the boot region's copy");
    }

    #[test]
    fn the_room_for_games_is_the_free_room_the_written_games_partition_has() {
        let parts = [Some(BOOT), Some(ROOT)];
        let new = image(&parts, 3);
        let room = games_room(&opener(&new), new.len() as u64, FRESH_LEN as u64, None).unwrap().unwrap();
        let mut c = fresh_card(&image(&parts, 1));
        fresh(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, None, true, &mut |_| {}, &|| false).unwrap();
        let after = c.data.into_inner();
        // The volume as written: its clusters, less those its bitmap (at the
        // heap's start) has in use
        let b = &after[8192 * 512..];
        let heap = u32::from_le_bytes(b[88..92].try_into().unwrap()) as usize * 512;
        let clusters = u32::from_le_bytes(b[92..96].try_into().unwrap()) as u64;
        let bitmap = &b[heap..heap + clusters.div_ceil(8) as usize];
        let used: u64 = bitmap.iter().map(|x| u64::from(x.count_ones())).sum();
        assert!(used > 0);
        assert_eq!(room, (clusters - used) * crate::exfat::CLUSTER);
    }

    #[test]
    fn a_fresh_install_writes_the_whole_image_table_last() {
        let parts = [Some(BOOT), Some(ROOT)];
        let new = image(&parts, 3);
        let mut c = fresh_card(&image(&parts, 1));
        let mut seen = Vec::new();
        fresh(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, None, true, &mut |p| seen.push(p), &|| false).unwrap();
        let after = c.data.into_inner();
        assert_eq!(after[512..new.len()], new[512..], "the whole image");
        assert_eq!(after[..446 + 32], new[..446 + 32], "its table's first two entries");
        assert_eq!(after[446 + 48..512], new[446 + 48..512], "and its fourth");
        assert!(matches!(seen.last(), Some(Progress::Formatting { done, total }) if done == total));
        assert!(seen.iter().any(|p| matches!(p, Progress::Checking { done, total } if done == total)));
    }

    #[test]
    fn verify_data_off_writes_the_same_card_and_reads_nothing_back() {
        let parts = [Some(BOOT), Some(ROOT)];
        let new = image(&parts, 3);
        let mut on = fresh_card(&image(&parts, 1));
        fresh(&mut on, &opener(&new), new.len() as u64, FRESH_LEN as u64, None, true, &mut |_| {}, &|| false).unwrap();
        let mut off = fresh_card(&image(&parts, 1));
        let mut seen = Vec::new();
        fresh(&mut off, &opener(&new), new.len() as u64, FRESH_LEN as u64, None, false, &mut |p| seen.push(p), &|| false).unwrap();
        let (on, off) = (on.data.into_inner(), off.data.into_inner());
        // (the games partition's serial and time are each install's own)
        assert_eq!(on[..8192 * 512], off[..8192 * 512], "the same table and image");
        assert!(!seen.iter().any(|p| matches!(p, Progress::Checking { .. })), "no read-back");
        assert!(matches!(seen.last(), Some(Progress::Formatting { done, total }) if done == total));
    }

    #[test]
    fn a_fresh_install_adds_the_games_partition_as_datapart_would() {
        let parts = [Some(BOOT), Some(ROOT)];
        let new = image(&parts, 3);
        let mut c = fresh_card(&image(&parts, 1));
        fresh(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, None, true, &mut |_| {}, &|| false).unwrap();
        let after = c.data.into_inner();
        // Entry 3, after root on a 4 MiB boundary, to the card's last sector
        let total = (FRESH_LEN / 512) as u64;
        let games = Partition { kind: 0x07, start: 8192, sectors: total - 8192 };
        assert_eq!(partitions(&after[..512]).unwrap(), [Some(BOOT), Some(ROOT), Some(games), None]);
        // CHS as sfdisk writes it: sector 8192 is head 130, sector 3, and
        // the end inside cylinder 1
        assert_eq!(after[446 + 32 + 1..446 + 32 + 4], [130, 3, 0]);
        assert_exfat(&after, 8192, total - 8192);
    }

    /// The Pixel's image with seed.sqfs as its system: ZyperOS's card folder
    fn seeded_image(seed: u8) -> Vec<u8> {
        let fs = crate::squashfs::tests::fixture("seed.sqfs");
        let mut new = image(&[Some(BOOT), Some(ROOT)], seed);
        let at = (ROOT.start * 512) as usize;
        new[at..at + fs.len()].copy_from_slice(&fs);
        new
    }

    #[test]
    fn a_fresh_install_puts_zyperos_on_the_games_partition() {
        let new = seeded_image(3);
        let seed = crate::seed::read(&opener(&new), &mut |_, _| {}, &|| false).unwrap().unwrap();
        let mut c = fresh_card(&image(&[Some(BOOT), Some(ROOT)], 1));
        let mut seen = Vec::new();
        fresh(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, Some(&seed), true, &mut |p| seen.push(p), &|| false).unwrap();
        let after = c.data.into_inner();
        assert_exfat(&after, 8192, (FRESH_LEN / 512) as u64 - 8192);
        // Each file at a cluster's start in the games partition
        let at = |needle: &[u8]| {
            (8192 * 512..after.len()).step_by(crate::exfat::CLUSTER as usize).find(|&o| after[o..].starts_with(needle))
        };
        assert!(at(b"#!/bin/sh\necho launch\n").is_some(), "launch.sh");
        let elf: Vec<u8> = (0..300_000).map(|i| (i % 251) as u8).collect();
        assert!(at(&elf).is_some(), "the launcher, over several blocks and a fragment");
        let same: Vec<u8> = (0..200_000).map(|i| ((i * 7) % 256) as u8).collect();
        let first = at(&same).unwrap();
        assert!((first + crate::exfat::CLUSTER as usize..after.len()).step_by(crate::exfat::CLUSTER as usize).any(|o| after[o..].starts_with(&same)), "both copies");
        assert!(at(b"state").is_none(), ".userdata stays off");
        assert!(matches!(seen.last(), Some(Progress::Formatting { done, total }) if done == total));
    }

    #[test]
    fn a_card_that_reads_back_wrong_in_zyperos_files_is_said() {
        let new = seeded_image(3);
        let seed = crate::seed::read(&opener(&new), &mut |_, _| {}, &|| false).unwrap().unwrap();
        // A byte in the launcher's clusters, past the folders
        let mut c = fresh_card(&image(&[Some(BOOT), Some(ROOT)], 1));
        let mut probe = fresh_card(&image(&[Some(BOOT), Some(ROOT)], 1));
        fresh(&mut probe, &opener(&new), new.len() as u64, FRESH_LEN as u64, Some(&seed), true, &mut |_| {}, &|| false).unwrap();
        let after = probe.data.into_inner();
        let elf: Vec<u8> = (0..300_000).map(|i| (i % 251) as u8).collect();
        let o = (8192 * 512..after.len()).step_by(32768).find(|&o| after[o..].starts_with(&elf)).unwrap();
        c.corrupt_at = Some(o as u64 + 1000);
        let err = fresh(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, Some(&seed), true, &mut |_| {}, &|| false).unwrap_err();
        assert!(err.contains("did not read back"), "{err}");
        assert_eq!(partitions(&c.data.into_inner()[..512]), Some([None; 4]), "no table");
    }

    #[test]
    fn system_only_leaves_the_games_partition_to_the_handheld() {
        // The image's table as it is: boot and root, no third entry, so the
        // handheld's first start adds it
        let new = image(&[Some(BOOT), Some(ROOT), None, None], 3);
        let mut c = card(vec![0xEE; FRESH_LEN]);
        fresh_system_only(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, true, &mut |_| {}, &|| false).unwrap();
        let after = c.data.into_inner();
        let parts = partitions(&after[..512]).unwrap();
        assert_eq!(parts[0], Some(BOOT));
        assert_eq!(parts[1], Some(ROOT));
        assert_eq!(parts[2], None);
        assert_eq!(&after[512..new.len()], &new[512..]);
    }

    #[test]
    fn root_b_comes_before_the_games_partition() {
        // A card with slots: root B in entry 4, after root
        let root_b = Partition { kind: 0x83, start: 128, sectors: 8100 };
        let parts = [Some(BOOT), Some(ROOT), None, Some(root_b)];
        let new = image(&parts, 3);
        let len = FRESH_LEN + 8192 * 512;
        let mut c = card(vec![0xEE; len]);
        fresh(&mut c, &opener(&new), new.len() as u64, len as u64, None, true, &mut |_| {}, &|| false).unwrap();
        let after = c.data.into_inner();
        let total = (len / 512) as u64;
        assert_eq!(partitions(&after[..512]).unwrap()[2], Some(Partition { kind: 0x07, start: 16384, sectors: total - 16384 }));
    }

    #[test]
    fn an_image_with_a_third_partition_is_refused_before_anything_is_written() {
        let third = Partition { kind: 0x0C, start: 200, sectors: 20 };
        let new = image(&[Some(BOOT), Some(ROOT), Some(third)], 3);
        let mut c = fresh_card(&image(&[Some(BOOT), Some(ROOT)], 1));
        let before = c.data.get_ref().clone();
        let err = fresh(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, None, true, &mut |_| {}, &|| false).unwrap_err();
        assert!(err.contains("is not laid out"), "{err}");
        assert!(c.data.into_inner() == before, "a refusal wrote to the card");
    }

    #[test]
    fn a_card_with_no_room_for_games_is_refused_before_anything_is_written() {
        let parts = [Some(BOOT), Some(ROOT)];
        let new = image(&parts, 3);
        let mut c = card(booted(&image(&parts, 1)));
        let before = c.data.get_ref().clone();
        let err = fresh(&mut c, &opener(&new), new.len() as u64, CARD_LEN as u64, None, true, &mut |_| {}, &|| false).unwrap_err();
        assert!(err.contains("too small"), "{err}");
        assert!(c.data.into_inner() == before, "a refusal wrote to the card");
    }

    #[test]
    fn a_fresh_install_cut_short_leaves_no_table() {
        let parts = [Some(BOOT), Some(ROOT)];
        let new = image(&parts, 3);
        let mut c = fresh_card(&image(&parts, 1));
        c.fail_after = Some(40_000);
        assert!(fresh(&mut c, &opener(&new), new.len() as u64, FRESH_LEN as u64, None, true, &mut |_| {}, &|| false).is_err());
        let after = c.data.into_inner();
        assert_eq!(partitions(&after[..512]), Some([None; 4]), "an empty table, not a half system");
    }

    #[test]
    fn a_cancel_leaves_the_update_table() {
        let parts = [Some(BOOT), Some(ROOT)];
        let before = booted(&image(&parts, 1));
        let new = image(&parts, 2);
        let mut c = card(before.clone());
        let err = update(&mut c, &opener(&new), new.len() as u64, SKIP, 2, &mut |_| {}, &|| true).unwrap_err();
        assert_eq!(err, "cancelled");
        assert_eq!(c.data.into_inner()[..512], before[..512]);
    }

    /// The Pixel's layout as older cards have it (images from v1.3.0): the
    /// bootloader at 32 KB, boot at 16 MiB for 64 MiB, root after it for
    /// 256 MiB, and the games partition the first boot adds right after root.
    #[test]
    fn the_pixels_real_layout() {
        let boot = Partition { kind: 0x0C, start: 32768, sectors: 131072 };
        let root = Partition { kind: 0x83, start: 163840, sectors: 524288 };
        let games = Partition { kind: 0x07, start: 688128, sectors: 120_000_000 };
        assert_eq!(plan_update(&table(&[Some(boot), Some(root)]), 352_321_536,
                               &table(&[Some(boot), Some(root), Some(games)]), 32 * 1024, 2).unwrap(),
                   Span { from: 32 * 1024, to: 352_321_536 });
    }

    /// The Pixel's card with two system slots (docs/updates.md): root B in
    /// the table's fourth entry, after root A, and the games partition, the
    /// third, after root B. An update writes boot and root A, and goes on
    /// cards with either layout.
    #[test]
    fn an_image_with_two_slots_updates_either_card() {
        let boot = Partition { kind: 0x0C, start: 32768, sectors: 131072 };
        let root = Partition { kind: 0x83, start: 163840, sectors: 524288 };
        let root_b = Partition { kind: 0x83, start: 688128, sectors: 524288 };
        let image = table(&[Some(boot), Some(root), None, Some(root_b)]);
        let image_len = 620_756_992;
        let to = Span { from: 32 * 1024, to: 352_321_536 };
        // A card from before the slots: games right after root A
        let old_games = Partition { kind: 0x07, start: 688128, sectors: 120_000_000 };
        assert_eq!(plan_update(&image, image_len, &table(&[Some(boot), Some(root), Some(old_games)]),
                               32 * 1024, 2).unwrap(), to);
        // A card with the slots: games after root B
        let games = Partition { kind: 0x07, start: 1_212_416, sectors: 120_000_000 };
        assert_eq!(plan_update(&image, image_len, &table(&[Some(boot), Some(root), Some(games), Some(root_b)]),
                               32 * 1024, 2).unwrap(), to);
        // A card whose root B is elsewhere is not this layout
        let moved = Partition { start: 700_000, ..root_b };
        assert!(plan_update(&image, image_len, &table(&[Some(boot), Some(root), Some(games), Some(moved)]),
                            32 * 1024, 2).unwrap_err().contains("partition 4"));
        // nor one with its games partition inside root B
        let inside = Partition { start: 700_000, ..games };
        assert!(plan_update(&image, image_len, &table(&[Some(boot), Some(root), Some(inside), Some(root_b)]),
                            32 * 1024, 2).unwrap_err().contains("inside the system"));
    }

    /// The slots at 512 MB (2026-11-06: the root outgrew 256 MB): an update
    /// goes on a card laid out with them, and a card laid out before, with
    /// 256 MB slots or a single 256 MB root, is told a fresh install is what
    /// works, since its root A is too small for the image's.
    #[test]
    fn slots_of_512_mb_update_only_their_own_layout() {
        let boot = Partition { kind: 0x0C, start: 32768, sectors: 131072 };
        let root = Partition { kind: 0x83, start: 163840, sectors: 1_048_576 };
        let root_b = Partition { kind: 0x83, start: 1_212_416, sectors: 1_048_576 };
        let image = table(&[Some(boot), Some(root), None, Some(root_b)]);
        let image_len = 1_157_627_904;
        let games = Partition { kind: 0x07, start: 2_260_992, sectors: 60_000_000 };
        assert_eq!(plan_update(&image, image_len, &table(&[Some(boot), Some(root), Some(games), Some(root_b)]),
                               32 * 1024, 2).unwrap(),
                   Span { from: 32 * 1024, to: 620_756_992 });
        // A card with 256 MB slots
        let root_256 = Partition { sectors: 524_288, ..root };
        let root_b_256 = Partition { kind: 0x83, start: 688_128, sectors: 524_288 };
        let games_256 = Partition { start: 1_212_416, ..games };
        let err = plan_update(&image, image_len, &table(&[Some(boot), Some(root_256), Some(games_256), Some(root_b_256)]),
                              32 * 1024, 2).unwrap_err();
        assert!(err.contains("partition 2") && err.contains("fresh install"), "{err}");
        // A card from before the slots
        let old_games = Partition { start: 688_128, ..games };
        let err = plan_update(&image, image_len, &table(&[Some(boot), Some(root_256), Some(old_games)]),
                              32 * 1024, 2).unwrap_err();
        assert!(err.contains("partition 2") && err.contains("fresh install"), "{err}");
    }

    // A small card in the Brick's shape, in sectors: the GPT's 34, the
    // bootloader from 32 KB, boot, root and state, the image's GPT copy at its
    // end, then the games partition the first boot adds
    const G_SKIP: u64 = 64 * 512;
    const G_BOOT: Partition = Partition { kind: 0, start: 128, sectors: 32 };
    const G_ROOT: Partition = Partition { kind: 0, start: 160, sectors: 80 };
    const G_STATE: Partition = Partition { kind: 0, start: 240, sectors: 16 };
    const G_GAMES: Partition = Partition { kind: 0, start: 296, sectors: 200 };
    const G_ROOT_END: usize = 240 * 512;
    const G_IMAGE_LEN: usize = 289 * 512;
    const G_CARD_LEN: usize = 512 * 512;

    /// A GPT's first sectors as genimage writes them: the protective MBR, the
    /// header, 128 entries from sector 2.
    fn gpt(parts: &[Option<Partition>]) -> Vec<u8> {
        let mut h = vec![0u8; 34 * 512];
        h[..512].copy_from_slice(&table(&[Some(Partition { kind: 0xEE, start: 1, sectors: 0xFFFF_FFFF })]));
        h[512..520].copy_from_slice(b"EFI PART");
        h[512 + 8..512 + 12].copy_from_slice(&0x0001_0000u32.to_le_bytes());
        h[512 + 12..512 + 16].copy_from_slice(&92u32.to_le_bytes());
        h[512 + 24..512 + 32].copy_from_slice(&1u64.to_le_bytes());
        // The second copy at the image's end, as genimage puts it
        h[512 + 32..512 + 40].copy_from_slice(&((G_IMAGE_LEN / 512 - 1) as u64).to_le_bytes());
        h[512 + 40..512 + 48].copy_from_slice(&64u64.to_le_bytes());
        h[512 + 48..512 + 56].copy_from_slice(&((G_IMAGE_LEN / 512 - 34) as u64).to_le_bytes());
        h[512 + 72..512 + 80].copy_from_slice(&2u64.to_le_bytes());
        h[512 + 80..512 + 84].copy_from_slice(&128u32.to_le_bytes());
        h[512 + 84..512 + 88].copy_from_slice(&128u32.to_le_bytes());
        for (i, p) in parts.iter().enumerate() {
            if let Some(p) = p {
                let e = &mut h[1024 + 128 * i..1024 + 128 * (i + 1)];
                e[..16].fill(0x11);
                e[16..32].fill(i as u8 + 1);
                e[32..40].copy_from_slice(&p.start.to_le_bytes());
                e[40..48].copy_from_slice(&(p.end() - 1).to_le_bytes());
            }
        }
        h
    }

    /// A GPT's first sectors with partitions at (start, sectors), for
    /// closed.rs's tests
    pub(crate) fn gpt_with(parts: &[(u64, u64)]) -> Vec<u8> {
        let p: Vec<Option<Partition>> =
            parts.iter().map(|&(start, sectors)| Some(Partition { kind: 0, start, sectors })).collect();
        gpt(&p)
    }

    fn gpt_image(seed: u8) -> Vec<u8> {
        let mut v: Vec<u8> = (0..G_IMAGE_LEN).map(|i| (i as u8).wrapping_mul(7).wrapping_add(seed)).collect();
        v[..34 * 512].copy_from_slice(&gpt(&[Some(G_BOOT), Some(G_ROOT), Some(G_STATE)]));
        v[34 * 512..G_SKIP as usize].fill(0);
        v
    }

    /// A card as the Brick leaves it after its first boot: its games
    /// partition added, and the state partition written since.
    fn gpt_booted(old: &[u8]) -> Vec<u8> {
        let mut c = vec![0xEE; G_CARD_LEN];
        c[..old.len()].copy_from_slice(old);
        c[..34 * 512].copy_from_slice(&gpt(&[Some(G_BOOT), Some(G_ROOT), Some(G_STATE), Some(G_GAMES)]));
        c[G_ROOT_END..G_ROOT_END + 512].fill(0x5A); // a pairing
        c
    }

    fn run_brick_update(c: &mut FileCard, img: &[u8]) -> Result<Span, String> {
        update(c, &opener(img), img.len() as u64, G_SKIP, 2, &mut |_| {}, &|| false)
    }

    #[test]
    fn reads_a_gpt() {
        let parts = gpt_partitions(&gpt(&[Some(G_BOOT), Some(G_ROOT), None, Some(G_GAMES)])).unwrap();
        assert_eq!(parts, vec![Some(G_BOOT), Some(G_ROOT), None, Some(G_GAMES)]);
        assert!(gpt_partitions(&vec![0u8; 34 * 512]).is_none());
    }

    #[test]
    fn a_brick_update_writes_through_the_root_and_nothing_else() {
        let before = gpt_booted(&gpt_image(1));
        let new = gpt_image(2);
        let mut c = card(before.clone());
        assert_eq!(run_brick_update(&mut c, &new).unwrap(), Span { from: G_SKIP, to: G_ROOT_END as u64 });
        let after = c.data.into_inner();
        assert_eq!(after[..G_SKIP as usize], before[..G_SKIP as usize], "tables untouched");
        assert_eq!(after[G_SKIP as usize..G_ROOT_END], new[G_SKIP as usize..G_ROOT_END], "boot and root written");
        assert_eq!(after[G_ROOT_END..], before[G_ROOT_END..], "state, the GPT's copy and games untouched");
    }

    #[test]
    fn a_brick_card_never_booted_updates_too() {
        let mut c = card(gpt_image(1));
        let new = gpt_image(2);
        run_brick_update(&mut c, &new).unwrap();
        assert_eq!(c.data.into_inner()[G_SKIP as usize..G_ROOT_END], new[G_SKIP as usize..G_ROOT_END]);
    }

    fn brick_refused(before: Vec<u8>, img: &[u8], says: &str) {
        let mut c = card(before.clone());
        let err = run_brick_update(&mut c, img).unwrap_err();
        assert!(err.contains(says), "{err:?} should say {says:?}");
        assert!(c.data.into_inner() == before, "a refusal wrote to the card");
    }

    #[test]
    fn a_moved_state_partition_is_refused() {
        let mut before = gpt_booted(&gpt_image(1));
        let moved = Partition { start: 248, ..G_STATE };
        before[..34 * 512].copy_from_slice(&gpt(&[Some(G_BOOT), Some(G_ROOT), Some(moved), Some(G_GAMES)]));
        brick_refused(before, &gpt_image(2), "partition 3");
    }

    #[test]
    fn a_card_with_another_kind_of_table_is_refused() {
        // A Brick card on TrimUI's firmware: one FAT32 partition in an MBR
        let mut trimui = vec![0x11; G_CARD_LEN];
        trimui[..512].copy_from_slice(&table(&[Some(Partition { kind: 0x0C, start: 64, sectors: 400 })]));
        brick_refused(trimui, &gpt_image(2), "another kind");
        // And the Pixel's image onto the Brick's card
        let mut c = card(gpt_booted(&gpt_image(1)));
        let pixel = image(&[Some(BOOT), Some(ROOT)], 2);
        assert!(run_update(&mut c, &pixel).unwrap_err().contains("another kind"));
    }

    /// A GPT header's checksum, recomputed
    fn header_ok(h: &[u8]) -> bool {
        let size = u32::from_le_bytes(h[12..16].try_into().unwrap()) as usize;
        let mut c = h[..size].to_vec();
        let want = u32::from_le_bytes(c[16..20].try_into().unwrap());
        c[16..20].fill(0);
        crc32(&c) == want
    }

    #[test]
    fn a_brick_fresh_install_fits_the_gpt_to_the_card() {
        let new = gpt_image(3);
        let mut c = card(gpt_booted(&gpt_image(1)));
        fresh(&mut c, &opener(&new), new.len() as u64, G_CARD_LEN as u64, None, true, &mut |_| {}, &|| false).unwrap();
        let after = c.data.into_inner();
        let last = (G_CARD_LEN / 512 - 1) as u64;
        let u64_at = |o: usize| u64::from_le_bytes(after[o..o + 8].try_into().unwrap());
        assert_eq!(after[34 * 512..G_IMAGE_LEN - 512], new[34 * 512..G_IMAGE_LEN - 512], "the image between");
        assert_eq!(gpt_partitions(&after[..34 * 512]).unwrap(), vec![Some(G_BOOT), Some(G_ROOT), Some(G_STATE)]);
        assert!(header_ok(&after[512..]), "the primary's checksum");
        assert_eq!((u64_at(512 + 32), u64_at(512 + 48), u64_at(512 + 72)), (last, last - 33, 2));
        assert_eq!(u32::from_le_bytes(after[458..462].try_into().unwrap()), last as u32, "the protective MBR covers the card");
        let backup = (last as usize) * 512;
        assert_eq!(&after[backup..backup + 8], b"EFI PART");
        assert!(header_ok(&after[backup..]), "the second copy's checksum");
        assert_eq!((u64_at(backup + 24), u64_at(backup + 32), u64_at(backup + 72)), (last, 1, last - 32));
        assert_eq!(after[(last as usize - 32) * 512..backup], after[1024..34 * 512], "the same list at the end");
        assert_eq!(after[G_IMAGE_LEN - 512..G_IMAGE_LEN], [0u8; 512], "the image's own second header cleared");
    }

    /// The Brick's image as plastron builds it: root B named in entry 4
    fn gpt_image_b(seed: u8) -> Vec<u8> {
        let mut v = gpt_image(seed);
        let mut h = gpt(&[Some(G_BOOT), Some(G_ROOT), Some(G_STATE), Some(G_ROOT_B)]);
        for (i, c) in "plastron-root-b".encode_utf16().enumerate() {
            h[1024 + 128 * 3 + 56 + 2 * i..1024 + 128 * 3 + 58 + 2 * i].copy_from_slice(&c.to_le_bytes());
        }
        v[..34 * 512].copy_from_slice(&h);
        v
    }
    const G_ROOT_B: Partition = Partition { kind: 0, start: 256, sectors: 32 };
    const G_FRESH_LEN: usize = (2 * 8192 + 4077) * 512;

    #[test]
    fn a_brick_fresh_install_adds_the_games_partition_as_datapart_would() {
        let new = gpt_image_b(3);
        let mut c = card(gpt_booted(&gpt_image(1)));
        c.data.get_mut().resize(G_FRESH_LEN, 0xEE);
        fresh(&mut c, &opener(&new), new.len() as u64, G_FRESH_LEN as u64, None, true, &mut |_| {}, &|| false).unwrap();
        let after = c.data.into_inner();
        // Entry 5, after root B on a 4 MiB boundary, to the last 1 MiB
        // boundary before the second copy (sfdisk --append)
        let last = (G_FRESH_LEN / 512 - 1) as u64;
        let end = (last - 33 + 1) / 2048 * 2048;
        let games = Partition { kind: 0, start: 8192, sectors: end - 8192 };
        assert_eq!(gpt_partitions(&after[..34 * 512]).unwrap(), vec![Some(G_BOOT), Some(G_ROOT), Some(G_STATE), Some(G_ROOT_B), Some(games)]);
        let e = &after[1024 + 128 * 4..1024 + 128 * 5];
        assert_eq!(e[..16], GAMES_GUID, "Microsoft basic data");
        assert_eq!(gpt_name(e), "zyperos");
        assert_eq!(e[16 + 7] >> 4, 4, "a version 4 GUID");
        assert!(header_ok(&after[512..]), "the primary's checksum");
        let list_crc = u32::from_le_bytes(after[512 + 88..512 + 92].try_into().unwrap());
        assert_eq!(list_crc, crc32(&after[1024..34 * 512]), "the list's checksum, with the new entry");
        let backup = (last as usize) * 512;
        assert!(header_ok(&after[backup..]), "the second copy's checksum");
        assert_eq!(after[(last as usize - 32) * 512..backup], after[1024..34 * 512], "the same list at the end");
        assert_exfat(&after, 8192, end - 8192);
    }

    /// Two whole cards from a fresh install, an MBR's and a GPT's, for real
    /// tools to check (sfdisk, fsck.exfat, Linux's mount):
    /// EXFAT_FRESH_DIR=<dir> cargo test writer::tests::fresh_cards -- --ignored
    #[test]
    #[ignore]
    fn fresh_cards() {
        let dir = std::path::PathBuf::from(std::env::var("EXFAT_FRESH_DIR").expect("EXFAT_FRESH_DIR"));
        let len = 64 << 20;
        let new = seeded_image(3);
        let seed = crate::seed::read(&opener(&new), &mut |_, _| {}, &|| false).unwrap().unwrap();
        let mut c = card(vec![0; len]);
        fresh(&mut c, &opener(&new), new.len() as u64, len as u64, Some(&seed), true, &mut |_| {}, &|| false).unwrap();
        std::fs::write(dir.join("mbr.img"), c.data.into_inner()).unwrap();
        let new = gpt_image_b(3);
        let mut c = card(vec![0; len]);
        fresh(&mut c, &opener(&new), new.len() as u64, len as u64, None, true, &mut |_| {}, &|| false).unwrap();
        std::fs::write(dir.join("gpt.img"), c.data.into_inner()).unwrap();
    }

    impl Card for std::fs::File {
        fn sync(&mut self) -> io::Result<()> {
            self.sync_data()
        }
    }

    /// A fresh install of a real image onto a card that is a file, for real
    /// tools to check: ZYPEROS_IMAGE=<an .img> ZYPEROS_CARD=<file> [CARD_GB=8]
    /// cargo test writer::tests::a_real_image -- --ignored --nocapture
    #[test]
    #[ignore]
    fn a_real_image() {
        let img = std::env::var("ZYPEROS_IMAGE").expect("ZYPEROS_IMAGE");
        let out = std::env::var("ZYPEROS_CARD").expect("ZYPEROS_CARD");
        let gb: u64 = std::env::var("CARD_GB").ok().and_then(|g| g.parse().ok()).unwrap_or(8);
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(io::BufReader::new(std::fs::File::open(&img)?))) };
        let len = std::fs::metadata(&img).unwrap().len();
        let t = std::time::Instant::now();
        let seed = crate::seed::read(&open, &mut |_, _| {}, &|| false).unwrap();
        println!("seed: {:?} files, {} bytes, read in {:?}", seed.as_ref().map(|s| s.nodes.len()), seed.as_ref().map_or(0, |s| s.bytes), t.elapsed());
        let mut card = std::fs::OpenOptions::new().read(true).write(true).create(true).truncate(true).open(&out).unwrap();
        card.set_len(gb << 30).unwrap();
        let t = std::time::Instant::now();
        fresh(&mut card, &open, len, gb << 30, seed.as_ref(), true, &mut |_| {}, &|| false).unwrap();
        println!("written in {:?}", t.elapsed());
    }

    /// An update of the card a_real_image made, its games partition (SKIP's the partitions left alone) the same
    /// bytes after: ZYPEROS_IMAGE=<an .img> ZYPEROS_CARD=<that file> cargo test writer::tests::a_real_update -- --ignored
    #[test]
    #[ignore]
    fn a_real_update() {
        let img = std::env::var("ZYPEROS_IMAGE").expect("ZYPEROS_IMAGE");
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(io::BufReader::new(std::fs::File::open(&img)?))) };
        let len = std::fs::metadata(&img).unwrap().len();
        let mut card = std::fs::OpenOptions::new().read(true).write(true).open(std::env::var("ZYPEROS_CARD").expect("ZYPEROS_CARD")).unwrap();
        let games = |card: &mut std::fs::File| {
            let mut head = [0u8; 512];
            card.seek(SeekFrom::Start(0)).unwrap();
            card.read_exact(&mut head).unwrap();
            let last = partitions(&head).unwrap().into_iter().flatten().max_by_key(|p| p.start).unwrap();
            card.seek(SeekFrom::Start(last.start * 512)).unwrap();
            let mut left = card.take(40 << 20);
            let (mut crc, mut buf) = (0u32, vec![0u8; 1 << 20]);
            while let Ok(n @ 1..) = left.read(&mut buf) {
                crc = crc32(&[&crc.to_le_bytes()[..], &buf[..n]].concat());
            }
            (last.start, crc)
        };
        let before = games(&mut card);
        let t = std::time::Instant::now();
        update(&mut card, &open, len, crate::install::update_skip(std::path::Path::new(&img)).unwrap(), crate::install::UPDATE_ROOT, &mut |_| {}, &|| false).unwrap();
        println!("updated in {:?}; games partition {before:?}", t.elapsed());
        assert_eq!(games(&mut card), before, "the games partition changed");
    }

    #[test]
    fn crc32_is_the_gpts() {
        assert_eq!(crc32(b"123456789"), 0xCBF4_3926);
    }

    #[test]
    fn a_card_smaller_than_the_image_is_refused_before_anything_is_written() {
        let new = gpt_image(3);
        let before = gpt_booted(&gpt_image(1));
        let mut c = card(before.clone());
        assert!(fresh(&mut c, &opener(&new), new.len() as u64, 200 * 512, None, true, &mut |_| {}, &|| false).unwrap_err().contains("too small"));
        assert!(c.data.into_inner() == before);
    }

    #[test]
    fn a_brick_fresh_install_cut_short_leaves_no_table() {
        let new = gpt_image(3);
        let mut c = card(gpt_booted(&gpt_image(1)));
        c.fail_after = Some(60_000);
        assert!(fresh(&mut c, &opener(&new), new.len() as u64, G_CARD_LEN as u64, None, true, &mut |_| {}, &|| false).is_err());
        let after = c.data.into_inner();
        assert_eq!(partitions(&after[..512]), Some([None; 4]), "an empty MBR");
        assert!(gpt_partitions(&after[..34 * 512]).is_none(), "and no GPT header");
    }

    /// The Brick's layout as plastron's image has it (2026-10-24): the
    /// bootloader at 128 KB, boot at 4 MiB for 64 MiB, root after it for 256
    /// MiB, state for 16 MiB, the GPT's copy in the image's last 33 sectors,
    /// and the games partition the first boot adds on the next 4 MiB.
    #[test]
    fn the_bricks_real_layout() {
        let boot = Partition { kind: 0, start: 8192, sectors: 131072 };
        let root = Partition { kind: 0, start: 139264, sectors: 524288 };
        let state = Partition { kind: 0, start: 663552, sectors: 32768 };
        let games = Partition { kind: 0, start: 696320, sectors: 120_000_000 };
        assert_eq!(plan_update(&gpt(&[Some(boot), Some(root), Some(state)]), 356_536_320,
                               &gpt(&[Some(boot), Some(root), Some(state), Some(games)]), 128 * 1024, 2).unwrap(),
                   Span { from: 128 * 1024, to: 663552 * 512 });
    }
}
