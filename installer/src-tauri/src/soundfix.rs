//! MP3 sound in MP4 videos, relabeled so it plays. An MP4 whose sound is MP3
//! often labels that track's sample entry 'mp4a' (the MPEG-4 way: its esds
//! says MP3, objectTypeIndication 0x6B, MPEG-1 Audio, or 0x69, MPEG-2
//! Audio); the player knows MP3 there only by QuickTime's '.mp3' label
//! (proven on a card's 490 NES videos, 2026-12-19). FFmpeg, the handhelds',
//! reads both. Only those 4 bytes change: same size, nothing moved.
//!
//! The boxes walked: moov/trak/mdia/minf/stbl/stsd, 64-bit sizes and a size
//! of 0 (to the end) as ISO/IEC 14496-12 has them; in each stsd, every
//! 'mp4a' entry (its version 0, 1 or 2 sound fields skipped, as QuickTime's
//! sound description has them), its esds direct or in a QuickTime 'wave'.
//!
//! Done three ways: to what the page plays (fix_bytes, files unchanged); as a
//! video is copied to the card (games.rs, in the written copy, never the
//! source: copy_offsets); and over a card's videos (card_fix), each file
//! read once, kept in a record by its path, size and time.

use std::collections::HashMap;
use std::fs::File;
use std::io::{Cursor, Read, Seek, SeekFrom, Write};
use std::path::{Path, PathBuf};

use serde::Serialize;
use tauri::{AppHandle, Emitter, Manager};

const CONTAINERS: [&[u8; 4]; 5] = [b"moov", b"trak", b"mdia", b"minf", b"stbl"];
/// esds objectTypeIndication: MPEG-1 Audio (ISO/IEC 11172-3) and MPEG-2
/// Audio (13818-3), MP3's two
const MP3_TYPES: [u8; 2] = [0x6B, 0x69];
const FROM: &[u8; 4] = b"mp4a";
const TO: &[u8; 4] = b".mp3";

/// The videos this looks at: MP4 and QuickTime, as the card's video folders
/// hold them
pub fn is_video(name: &str) -> bool {
    let ext = name.rsplit_once('.').map(|(_, e)| e.to_ascii_lowercase()).unwrap_or_default();
    matches!(ext.as_str(), "mp4" | "m4v" | "mov")
}

/// A box: its offset, header length, size and type
type Box4 = (u64, u64, u64, [u8; 4]);

/// The boxes in [start, end). Stops where a box doesn't fit (a damaged or
/// cut-short file: nothing past it)
fn boxes<R: Read + Seek>(r: &mut R, start: u64, end: u64) -> std::io::Result<Vec<Box4>> {
    let mut out = Vec::new();
    let mut at = start;
    while at + 8 <= end {
        r.seek(SeekFrom::Start(at))?;
        let mut head = [0u8; 8];
        r.read_exact(&mut head)?;
        let kind = [head[4], head[5], head[6], head[7]];
        let (size, hdr) = match u32::from_be_bytes([head[0], head[1], head[2], head[3]]) {
            1 => {
                if at + 16 > end {
                    break;
                }
                let mut big = [0u8; 8];
                r.read_exact(&mut big)?;
                (u64::from_be_bytes(big), 16)
            }
            0 => (end - at, 8),
            n => (n as u64, 8),
        };
        if size < hdr || at.checked_add(size).is_none_or(|e| e > end) {
            break;
        }
        out.push((at, hdr, size, kind));
        at += size;
    }
    Ok(out)
}

/// A descriptor's length (ISO/IEC 14496-1's expandable size: up to four
/// bytes, seven bits each) at `i`: the length and where its body starts
fn desc_len(b: &[u8], mut i: usize) -> Option<(usize, usize)> {
    let mut n = 0usize;
    for _ in 0..4 {
        let x = *b.get(i)?;
        i += 1;
        n = (n << 7) | (x & 0x7F) as usize;
        if x & 0x80 == 0 {
            break;
        }
    }
    Some((n, i))
}

/// Whether an esds box's body (after its 8-byte header) says MP3: its
/// ES_Descriptor's DecoderConfigDescriptor's objectTypeIndication
fn esds_is_mp3(b: &[u8]) -> bool {
    let at = || -> Option<bool> {
        let mut i = 4; // version and flags
        if *b.get(i)? != 0x03 {
            return Some(false);
        }
        i = desc_len(b, i + 1)?.1;
        let flags = *b.get(i + 2)?;
        i += 3; // ES_ID, flags
        if flags & 0x80 != 0 {
            i += 2; // dependsOn_ES_ID
        }
        if flags & 0x40 != 0 {
            i += 1 + *b.get(i)? as usize; // URL
        }
        if flags & 0x20 != 0 {
            i += 2; // OCR_ES_Id
        }
        if *b.get(i)? != 0x04 {
            return Some(false);
        }
        i = desc_len(b, i + 1)?.1;
        Some(MP3_TYPES.contains(b.get(i)?))
    };
    at().unwrap_or(false)
}

/// Whether the boxes in [start, end) hold an esds saying MP3 (directly, or
/// in a QuickTime 'wave')
fn has_mp3_esds<R: Read + Seek>(r: &mut R, start: u64, end: u64) -> std::io::Result<bool> {
    for (at, hdr, size, kind) in boxes(r, start, end)? {
        if &kind == b"esds" {
            r.seek(SeekFrom::Start(at + hdr))?;
            let mut body = vec![0u8; (size - hdr).min(256) as usize];
            r.read_exact(&mut body)?;
            if esds_is_mp3(&body) {
                return Ok(true);
            }
        } else if &kind == b"wave" && has_mp3_esds(r, at + hdr, at + size)? {
            return Ok(true);
        }
    }
    Ok(false)
}

/// Where each 'mp4a' sample entry whose esds says MP3 has its type: the
/// offsets of the 4 bytes to relabel. `len`: the file's length
pub fn mp3_entries<R: Read + Seek>(r: &mut R, len: u64) -> std::io::Result<Vec<u64>> {
    let mut found = Vec::new();
    walk(r, 0, len, &mut found)?;
    Ok(found)
}

fn walk<R: Read + Seek>(r: &mut R, start: u64, end: u64, found: &mut Vec<u64>) -> std::io::Result<()> {
    for (at, hdr, size, kind) in boxes(r, start, end)? {
        if CONTAINERS.contains(&&kind) {
            walk(r, at + hdr, at + size, found)?;
        } else if &kind == b"stsd" && size >= hdr + 8 {
            // version and flags, then the entry count, then the entries
            for (e, ehdr, esize, etype) in boxes(r, at + hdr + 8, at + size)? {
                if &etype != FROM || esize < ehdr + 20 {
                    continue;
                }
                // 6 reserved, the data reference index, then the sound
                // description's version: 20 bytes of fields for version 0,
                // 16 more for 1, 36 more for 2
                r.seek(SeekFrom::Start(e + ehdr + 8))?;
                let mut v = [0u8; 2];
                r.read_exact(&mut v)?;
                let more = match u16::from_be_bytes(v) { 1 => 16, 2 => 36, _ => 0 };
                let kids = e + ehdr + 28 + more;
                if kids <= e + esize && has_mp3_esds(r, kids, e + esize)? {
                    found.push(e + 4);
                }
            }
        }
    }
    Ok(())
}

/// An MP4 in memory relabeled, for the page to play: how many entries
pub fn fix_bytes(b: &mut [u8]) -> usize {
    let len = b.len() as u64;
    // (reading a slice fails only past its end, which boxes never asks)
    let offs = mp3_entries(&mut Cursor::new(&*b), len).unwrap_or_default();
    for &o in &offs {
        b[o as usize..o as usize + 4].copy_from_slice(TO);
    }
    offs.len()
}

/// Bytes `buf`, which sit at `pos` in a file being copied, relabeled where
/// `offs` (mp3_entries of that file) fall in them, a label split between two
/// pieces included
pub fn patch(buf: &mut [u8], pos: u64, offs: &[u64]) {
    let end = pos + buf.len() as u64;
    for &o in offs {
        for (j, &c) in TO.iter().enumerate() {
            let at = o + j as u64;
            if at >= pos && at < end {
                buf[(at - pos) as usize] = c;
            }
        }
    }
}

/// What to relabel in a file copied as `name`: none for one that isn't a
/// video. `bytes`: the file read already, else it is read from `path`
pub fn copy_offsets(name: &str, path: Option<&Path>, bytes: Option<&[u8]>) -> Result<Vec<u64>, String> {
    if !is_video(name) {
        return Ok(Vec::new());
    }
    match (bytes, path) {
        (Some(b), _) => mp3_entries(&mut Cursor::new(b), b.len() as u64).map_err(|e| format!("Reading {name}: {e}")),
        (None, Some(p)) => {
            let mut f = File::open(p).map_err(|e| format!("Reading {}: {e}", p.display()))?;
            let len = f.metadata().map_err(|e| format!("Reading {}: {e}", p.display()))?.len();
            mp3_entries(&mut f, len).map_err(|e| format!("Reading {}: {e}", p.display()))
        }
        (None, None) => Ok(Vec::new()),
    }
}

/// Whether the file at `path` has MP3 sound labeled 'mp4a'
pub fn check(path: &Path) -> Result<bool, String> {
    let mut f = File::open(path).map_err(|e| format!("Reading {}: {e}", path.display()))?;
    let len = f.metadata().map_err(|e| format!("Reading {}: {e}", path.display()))?.len();
    Ok(!mp3_entries(&mut f, len).map_err(|e| format!("Reading {}: {e}", path.display()))?.is_empty())
}

/// The file at `path` relabeled in place: those 4 bytes of each entry, handed
/// to the disk, then read back. Whether anything changed
pub fn fix(path: &Path) -> Result<bool, String> {
    let err = |e: std::io::Error| format!("Fixing the sound of {}: {e}", path.display());
    let mut f = std::fs::OpenOptions::new().read(true).write(true).open(path).map_err(err)?;
    let len = f.metadata().map_err(err)?.len();
    let offs = mp3_entries(&mut f, len).map_err(err)?;
    if offs.is_empty() {
        return Ok(false);
    }
    for &o in &offs {
        f.seek(SeekFrom::Start(o)).map_err(err)?;
        f.write_all(TO).map_err(err)?;
    }
    f.sync_all().map_err(err)?;
    drop(f);
    // read back: each label now '.mp3', and none left to do
    let mut f = File::open(path).map_err(err)?;
    for &o in &offs {
        let mut got = [0u8; 4];
        f.seek(SeekFrom::Start(o)).map_err(err)?;
        f.read_exact(&mut got).map_err(err)?;
        if &got != TO {
            return Err(format!("{} did not read back as it was written.", path.display()));
        }
    }
    if f.metadata().map_err(err)?.len() != len || !mp3_entries(&mut f, len).map_err(err)?.is_empty() {
        return Err(format!("{} did not read back as it was written.", path.display()));
    }
    Ok(true)
}

/// The videos card_fix looks at: every MP4 under Roms' system folders (a
/// game's own in .media, or its EmulationStation list's videos/ and
/// media/videos/) and under Videos, each with the system it's for ("Videos"
/// for the Videos folder)
pub fn card_videos(root: &Path) -> Result<Vec<(PathBuf, String)>, String> {
    fn under(dir: &Path, depth: usize, system: &str, out: &mut Vec<(PathBuf, String)>) -> Result<(), String> {
        let rd = match std::fs::read_dir(dir) {
            Ok(rd) => rd,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(()),
            Err(e) => return Err(format!("Reading {}: {e}", dir.display())),
        };
        for e in rd {
            let e = e.map_err(|e| format!("Reading {}: {e}", dir.display()))?;
            let name = e.file_name().to_string_lossy().into_owned();
            // macOS's ._ files beside each file on exFAT aren't videos
            if name.starts_with("._") {
                continue;
            }
            let t = e.file_type().map_err(|err| format!("Reading {}: {err}", e.path().display()))?;
            if t.is_dir() && depth > 0 {
                under(&e.path(), depth - 1, system, out)?;
            } else if t.is_file() && is_video(&name) {
                out.push((e.path(), system.to_string()));
            }
        }
        Ok(())
    }
    let mut out = Vec::new();
    let roms = root.join("Roms");
    match std::fs::read_dir(&roms) {
        Ok(rd) => {
            let mut systems: Vec<(PathBuf, String)> = Vec::new();
            for e in rd {
                let e = e.map_err(|e| format!("Reading {}: {e}", roms.display()))?;
                if e.file_type().map_err(|e| format!("Reading {}: {e}", roms.display()))?.is_dir() {
                    systems.push((e.path(), e.file_name().to_string_lossy().into_owned()));
                }
            }
            systems.sort();
            for (dir, name) in systems {
                under(&dir, 3, &name, &mut out)?;
            }
        }
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
        Err(e) => return Err(format!("Reading {}: {e}", roms.display())),
    }
    under(&root.join("Videos"), 6, "Videos", &mut out)?;
    Ok(out)
}

/// The record of videos checked: path, size and time (seconds) of each when
/// it was last read, so a card's videos are read once
#[derive(Default, Debug, PartialEq)]
pub struct Checked(HashMap<String, (u64, u64)>);

fn stamp(p: &Path) -> Result<(u64, u64), String> {
    let m = std::fs::metadata(p).map_err(|e| format!("Reading {}: {e}", p.display()))?;
    let t = m.modified().map_err(|e| format!("Reading {}: {e}", p.display()))?
        .duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    Ok((m.len(), t))
}

impl Checked {
    /// Read from `file`; none there is an empty record
    pub fn load(file: &Path) -> Result<Checked, String> {
        let text = match std::fs::read_to_string(file) {
            Ok(t) => t,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(Checked::default()),
            Err(e) => return Err(format!("Reading {}: {e}", file.display())),
        };
        let mut map = HashMap::new();
        for line in text.lines() {
            let mut it = line.splitn(3, '\t');
            if let (Some(n), Some(t), Some(p)) = (it.next(), it.next(), it.next()) {
                if let (Ok(n), Ok(t)) = (n.parse(), t.parse()) {
                    map.insert(p.to_string(), (n, t));
                }
            }
        }
        Ok(Checked(map))
    }

    /// Written to `file`, through a new file renamed over it
    pub fn save(&self, file: &Path) -> Result<(), String> {
        let mut lines: Vec<String> = self.0.iter().map(|(p, (n, t))| format!("{n}\t{t}\t{p}")).collect();
        lines.sort();
        let dir = file.parent().ok_or("no folder")?;
        std::fs::create_dir_all(dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
        let part = file.with_extension("part");
        std::fs::write(&part, lines.join("\n")).map_err(|e| format!("Writing {}: {e}", part.display()))?;
        std::fs::rename(&part, file).map_err(|e| format!("Writing {}: {e}", file.display()))
    }

    fn seen(&self, p: &Path) -> Result<bool, String> {
        Ok(self.0.get(&p.to_string_lossy().into_owned()) == Some(&stamp(p)?))
    }

    fn mark(&mut self, p: &Path) -> Result<(), String> {
        self.0.insert(p.to_string_lossy().into_owned(), stamp(p)?);
        Ok(())
    }
}

/// What card_fix did: the videos relabeled, the systems they're in (as
/// their folders are named; "Videos" for the Videos folder), and each video
/// that couldn't be read or written, with why
#[derive(Serialize, Debug, Default, PartialEq)]
pub struct CardFixed {
    pub fixed: usize,
    pub systems: Vec<String>,
    pub failed: Vec<(String, String)>,
}

/// What card_check found: each video whose sound needs relabeling, with
/// the system it's for, and each that couldn't be read, with why
#[derive(Serialize, Debug, Default, PartialEq)]
pub struct CardCheck {
    pub needs: Vec<(String, String)>,
    pub failed: Vec<(String, String)>,
}

/// Every video on the card at `root` read, nothing written: those that need
/// their sound relabeled listed, the rest marked in `record` (those there
/// unchanged since skipped). `progress(done, all)` after each. The card is
/// written only at Save to Card (fix_listed)
pub fn card_check(root: &Path, record: &mut Checked, progress: &mut dyn FnMut(usize, usize)) -> Result<CardCheck, String> {
    let videos = card_videos(root)?;
    let all = videos.len();
    let mut out = CardCheck::default();
    for (i, (p, system)) in videos.iter().enumerate() {
        match record.seen(p).and_then(|seen| if seen { Ok(false) } else { check(p) }) {
            Ok(true) => out.needs.push((p.display().to_string(), system.clone())),
            Ok(false) => {
                if let Err(e) = record.mark(p) {
                    out.failed.push((p.display().to_string(), e));
                }
            }
            Err(e) => out.failed.push((p.display().to_string(), e)),
        }
        progress(i + 1, all);
    }
    Ok(out)
}

/// The videos card_check listed relabeled, each then marked in `record`
pub fn fix_listed(videos: &[(String, String)], record: &mut Checked, progress: &mut dyn FnMut(usize, usize)) -> CardFixed {
    let mut out = CardFixed::default();
    for (i, (p, system)) in videos.iter().enumerate() {
        let p = Path::new(p);
        match fix(p).and_then(|fixed| record.mark(p).map(|()| fixed)) {
            Ok(true) => {
                out.fixed += 1;
                if !out.systems.contains(system) {
                    out.systems.push(system.clone());
                }
            }
            Ok(false) => {}
            Err(e) => out.failed.push((p.display().to_string(), e)),
        }
        progress(i + 1, videos.len());
    }
    out
}

/// card_check, then fix_listed of what it found
#[cfg(test)]
pub fn card_fix(root: &Path, record: &mut Checked, progress: &mut dyn FnMut(usize, usize)) -> Result<CardFixed, String> {
    let found = card_check(root, record, progress)?;
    let mut out = fix_listed(&found.needs, record, &mut |_, _| {});
    out.failed.extend(found.failed);
    Ok(out)
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SoundCheck {
    needs_fix: bool,
}

#[derive(Serialize)]
pub struct SoundFixed {
    fixed: bool,
}

#[derive(Serialize, Clone)]
struct SoundFixProgress {
    done: usize,
    all: usize,
}

/// Whether a video has MP3 sound labeled so the player won't play it
#[tauri::command]
pub async fn video_sound_check(path: String) -> Result<SoundCheck, String> {
    tauri::async_runtime::spawn_blocking(move || check(Path::new(&path)).map(|needs_fix| SoundCheck { needs_fix }))
        .await
        .map_err(|e| e.to_string())?
}

/// A video's sound relabeled in place (fix)
#[tauri::command]
pub async fn video_sound_fix(path: String) -> Result<SoundFixed, String> {
    tauri::async_runtime::spawn_blocking(move || fix(Path::new(&path)).map(|fixed| SoundFixed { fixed }))
        .await
        .map_err(|e| e.to_string())?
}

/// The card at `card_root`, mounted and not locked, and the record of the
/// videos checked, in the app's data folder
fn sound_card(app: &AppHandle, card_root: &str) -> Result<(PathBuf, PathBuf), String> {
    let root = PathBuf::from(card_root);
    if !root.is_dir() {
        return Err("The card's ZYPEROS volume is not mounted.".into());
    }
    if crate::cards::list().iter().any(|c| c.locked && c.volume.as_deref() == Some(card_root)) {
        return Err("This card is locked.".into());
    }
    let file = app.path().app_data_dir().map_err(|_| "This computer has no folder for the installer's own files.".to_string())?.join("sound-checked.tsv");
    Ok((root, file))
}

/// A ZyperOS card's videos read when Add Files opens it (card_check), the
/// card not written: "sound-fix" events {done, all} as it goes; the videos
/// to fix, for Save to Card (card_sound_fix)
#[tauri::command]
pub async fn card_sound_check(app: AppHandle, card_root: String) -> Result<CardCheck, String> {
    let (root, file) = sound_card(&app, &card_root)?;
    let a = app.clone();
    tauri::async_runtime::spawn_blocking(move || {
        let mut record = Checked::load(&file)?;
        let r = card_check(&root, &mut record, &mut |done, all| {
            let _ = a.emit("sound-fix", SoundFixProgress { done, all });
        });
        record.save(&file)?;
        r
    })
    .await
    .map_err(|e| e.to_string())?
}

/// At Save to Card: the videos card_sound_check found relabeled (fix_listed)
#[tauri::command]
pub async fn card_sound_fix(app: AppHandle, card_root: String, videos: Vec<(String, String)>) -> Result<CardFixed, String> {
    let (root, file) = sound_card(&app, &card_root)?;
    // (only videos on this card)
    if let Some((p, _)) = videos.iter().find(|(p, _)| !Path::new(p).starts_with(&root)) {
        return Err(format!("{p} is not on this card."));
    }
    let out = tauri::async_runtime::spawn_blocking(move || {
        let mut record = Checked::load(&file)?;
        let r = fix_listed(&videos, &mut record, &mut |_, _| {});
        record.save(&file)?;
        Ok::<_, String>(r)
    })
    .await
    .map_err(|e| e.to_string())??;
    let _ = app.emit("sound-fixed", &out);
    Ok(out)
}

#[cfg(test)]
pub mod tests {
    use super::*;

    fn bx(kind: &[u8; 4], body: &[u8]) -> Vec<u8> {
        let mut b = ((body.len() + 8) as u32).to_be_bytes().to_vec();
        b.extend_from_slice(kind);
        b.extend_from_slice(body);
        b
    }

    /// An esds whose DecoderConfigDescriptor names `oti`
    fn esds(oti: u8) -> Vec<u8> {
        let mut dcd = vec![oti, 0x15, 0, 0, 0, 0, 0, 0x01, 0xF4, 0, 0, 0x01, 0xF4, 0];
        dcd.truncate(13);
        let mut es = vec![0x00, 0x01, 0x00]; // ES_ID 1, no flags
        es.push(0x04);
        es.push(dcd.len() as u8);
        es.extend_from_slice(&dcd);
        es.extend_from_slice(&[0x06, 0x01, 0x02]); // SLConfigDescriptor
        let mut body = vec![0, 0, 0, 0, 0x03, es.len() as u8];
        body.extend_from_slice(&es);
        bx(b"esds", &body)
    }

    /// A sound sample entry `kind` (version `ver`) holding `kids`
    fn entry(kind: &[u8; 4], ver: u16, kids: &[u8]) -> Vec<u8> {
        let mut b = vec![0u8; 6];
        b.extend_from_slice(&1u16.to_be_bytes());
        b.extend_from_slice(&ver.to_be_bytes());
        b.extend_from_slice(&[0u8; 18]);
        b.extend_from_slice(&vec![0u8; match ver { 1 => 16, 2 => 36, _ => 0 }]);
        b.extend_from_slice(kids);
        bx(kind, &b)
    }

    /// A minimal MP4: ftyp, a moov with one track whose stsd holds
    /// `entries`, then an mdat. With `big`, the moov's size is 64-bit
    pub fn mp4(entries: &[Vec<u8>], big: bool) -> Vec<u8> {
        let mut stsd = vec![0, 0, 0, 0];
        stsd.extend_from_slice(&(entries.len() as u32).to_be_bytes());
        for e in entries {
            stsd.extend_from_slice(e);
        }
        let stbl = bx(b"stbl", &bx(b"stsd", &stsd));
        let minf = bx(b"minf", &[bx(b"smhd", &[0; 8]), stbl].concat());
        let mdia = bx(b"mdia", &[bx(b"mdhd", &[0; 24]), minf].concat());
        let trak = bx(b"trak", &[bx(b"tkhd", &[0; 84]), mdia].concat());
        let inner = [bx(b"mvhd", &[0; 100]), trak].concat();
        let moov = if big {
            let mut m = 1u32.to_be_bytes().to_vec();
            m.extend_from_slice(b"moov");
            m.extend_from_slice(&((inner.len() + 16) as u64).to_be_bytes());
            m.extend_from_slice(&inner);
            m
        } else {
            bx(b"moov", &inner)
        };
        // mp4a in the mdat too: data, never relabeled
        [bx(b"ftyp", b"isom\0\0\x02\0isommp41"), moov, bx(b"mdat", b"mp4a mp4a mp4a")].concat()
    }

    pub fn mp3_mp4() -> Vec<u8> {
        mp4(&[entry(b"mp4a", 0, &esds(0x6B))], false)
    }

    fn folder(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-soundfix-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn diff(a: &[u8], b: &[u8]) -> Vec<usize> {
        a.iter().zip(b).enumerate().filter(|(_, (x, y))| x != y).map(|(i, _)| i).collect()
    }

    #[test]
    fn only_an_mp4a_entry_whose_esds_says_mp3_is_relabeled() {
        for (oti, want) in [(0x6B, true), (0x69, true), (0x40, false)] {
            for big in [false, true] {
                let before = mp4(&[entry(b"mp4a", 0, &esds(oti))], big);
                let mut b = before.clone();
                assert_eq!(fix_bytes(&mut b), want as usize, "{oti:#x} big {big}");
                let d = diff(&before, &b);
                if want {
                    assert_eq!(d.len(), 4, "only the label changes");
                    assert_eq!(&b[d[0]..d[0] + 4], b".mp3");
                    assert_eq!(&before[d[0]..d[0] + 4], b"mp4a");
                    assert_eq!(b.len(), before.len());
                    // done: nothing left
                    assert_eq!(fix_bytes(&mut b), 0);
                } else {
                    assert!(d.is_empty());
                }
            }
        }
        // versions 1 and 2, and an esds in a QuickTime wave
        for ver in [1, 2] {
            let mut b = mp4(&[entry(b"mp4a", ver, &esds(0x6B))], false);
            assert_eq!(fix_bytes(&mut b), 1, "version {ver}");
        }
        let mut b = mp4(&[entry(b"mp4a", 1, &bx(b"wave", &[bx(b"frma", b"mp4a"), esds(0x6B)].concat()))], false);
        assert_eq!(fix_bytes(&mut b), 1, "wave");
        // a second entry, AAC, stays; an entry already .mp3 isn't touched
        let mut b = mp4(&[entry(b"mp4a", 0, &esds(0x40)), entry(b"mp4a", 0, &esds(0x6B)), entry(b".mp3", 0, &[])], false);
        assert_eq!(fix_bytes(&mut b), 1);
        let mut b = mp4(&[entry(b".mp3", 0, &[])], false);
        assert_eq!(fix_bytes(&mut b), 0);
        // cut short, or not an MP4 at all: nothing
        let mut cut = mp3_mp4();
        cut.truncate(200);
        assert_eq!(fix_bytes(&mut cut), 0);
        assert_eq!(fix_bytes(&mut b"not a video at all".to_vec()), 0);
        assert!(!esds_is_mp3(&[0, 0, 0, 0, 0x03]));
    }

    #[test]
    fn a_label_is_patched_across_two_pieces_of_a_copy() {
        let src = mp3_mp4();
        let offs = copy_offsets("a.mp4", None, Some(&src)).unwrap();
        assert_eq!(offs.len(), 1);
        assert!(copy_offsets("a.png", None, Some(&src)).unwrap().is_empty());
        let mut want = src.clone();
        fix_bytes(&mut want);
        for split in [offs[0] as usize + 1, offs[0] as usize + 2, 10, src.len() - 3] {
            let mut out = Vec::new();
            for (pos, piece) in [(0, &src[..split]), (split, &src[split..])] {
                let mut p = piece.to_vec();
                patch(&mut p, pos as u64, &offs);
                out.extend_from_slice(&p);
            }
            assert_eq!(out, want, "split at {split}");
        }
    }

    #[test]
    fn a_video_copied_to_the_card_is_relabeled_in_the_copy_only() {
        let d = folder("copy");
        let src = d.join("src.mp4");
        std::fs::write(&src, mp3_mp4()).unwrap();
        let to = d.join("card");
        std::fs::create_dir_all(&to).unwrap();
        let mut want = mp3_mp4();
        fix_bytes(&mut want);
        crate::games::put_file(&to, "Game.mp4", &src, true).unwrap();
        assert_eq!(std::fs::read(to.join("Game.mp4")).unwrap(), want);
        assert_eq!(std::fs::read(&src).unwrap(), mp3_mp4(), "the source never changes");
        let bytes = mp3_mp4();
        crate::games::put_many(&[(to.clone(), "Other.MP4".into(), &bytes[..]), (to.clone(), "Game.bin".into(), &bytes[..])], &mut |_| {}, &|| false, true).unwrap();
        assert_eq!(std::fs::read(to.join("Other.MP4")).unwrap(), want);
        assert_eq!(std::fs::read(to.join("Game.bin")).unwrap(), bytes, "only videos");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_file_is_fixed_in_place_and_a_card_once() {
        let d = folder("card");
        let card = d.join("card");
        let nes = card.join("Roms/NES/videos");
        std::fs::create_dir_all(&nes).unwrap();
        std::fs::create_dir_all(card.join("Roms/SNES/.media")).unwrap();
        std::fs::create_dir_all(card.join("Videos/Show/Season 1")).unwrap();
        std::fs::write(nes.join("Mario.mp4"), mp3_mp4()).unwrap();
        std::fs::write(nes.join("._Mario.mp4"), b"resource fork").unwrap();
        std::fs::write(nes.join("Zelda.mp4"), mp4(&[entry(b"mp4a", 0, &esds(0x40))], false)).unwrap();
        std::fs::write(card.join("Roms/SNES/.media/F-Zero.mp4"), mp4(&[entry(b"mp4a", 0, &esds(0x40))], false)).unwrap();
        std::fs::write(card.join("Videos/Show/Season 1/E1.m4v"), mp3_mp4()).unwrap();
        std::fs::write(card.join("Roms/NES/Mario.nes"), b"rom").unwrap();

        let p = nes.join("Mario.mp4");
        assert!(check(&p).unwrap());
        // checked alone: listed, the card unchanged
        let before = std::fs::read(&p).unwrap();
        let found = card_check(&card, &mut Checked::default(), &mut |_, _| {}).unwrap();
        assert_eq!(found.needs.iter().map(|(_, s)| s.as_str()).collect::<Vec<_>>(), ["NES", "Videos"]);
        assert_eq!(std::fs::read(&p).unwrap(), before, "the check writes nothing");
        let mut record = Checked::default();
        let mut seen = Vec::new();
        let r = card_fix(&card, &mut record, &mut |done, all| seen.push((done, all))).unwrap();
        assert_eq!(r, CardFixed { fixed: 2, systems: vec!["NES".into(), "Videos".into()], failed: vec![] });
        assert_eq!(seen, vec![(1, 4), (2, 4), (3, 4), (4, 4)]);
        assert!(!check(&p).unwrap());
        let mut want = mp3_mp4();
        fix_bytes(&mut want);
        assert_eq!(std::fs::read(&p).unwrap(), want);
        assert!(!fix(&p).unwrap(), "nothing left to do");

        // the record kept and read again: nothing read the second time
        let file = d.join("data/sound-checked.tsv");
        record.save(&file).unwrap();
        let mut again = Checked::load(&file).unwrap();
        assert_eq!(again, record);
        // a file put back as it was, its time another: read again
        std::fs::write(&p, mp3_mp4()).unwrap();
        File::options().write(true).open(&p).unwrap()
            .set_modified(std::time::UNIX_EPOCH + std::time::Duration::from_secs(1_000_000)).unwrap();
        let r = card_fix(&card, &mut again, &mut |_, _| {}).unwrap();
        assert_eq!((r.fixed, r.systems), (1, vec!["NES".to_string()]));
        let r = card_fix(&card, &mut again, &mut |_, _| {}).unwrap();
        assert_eq!(r.fixed, 0);
        assert_eq!(Checked::load(&d.join("none")).unwrap(), Checked::default());
        std::fs::remove_dir_all(&d).unwrap();
    }
}
