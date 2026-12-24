//! Audio and Video: music, menu music, audiobooks and videos, looked through
//! on the computer (scan) and copied into the card's own folders at its top
//! (copy), beside Roms: `Music`, `Menu Music`, `Audiobooks` and `Videos`, as
//! docs/guide.md has the player put them there over File Transfer. The card's
//! side is listed (on_card) and deleted from (delete) for the page's Card view.
//!
//! What plays where is the handheld's own: src/mp4lib.c's AUDIO and VIDEO for
//! MP4's Music, Audiobooks and Videos, src/bgm.c's bgm_is_track for Menu Music
//! (MP3 and Ogg), BGM_DEPTH (src/bgm.h) folders deep. A file that wouldn't
//! play in its part is listed, marked so, and never copied.
//!
//! An added folder is laid out as the player has it: a folder whose files are
//! loose in it is one album, book or series, under its own name; a folder of
//! such folders gives each its own, its loose files going straight into the
//! card's folder ("Singles"). A file added alone goes straight in too.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

/// src/mp4lib.c's AUDIO: what the handheld's FFmpeg was measured playing
const AUDIO: &[&str] = &["mp3", "m4a", "m4b", "mp4", "aac", "flac", "ogg", "oga", "opus", "wav"];
/// src/mp4lib.c's VIDEO
const VIDEO: &[&str] = &["mp4", "m4v", "mov", "mkv", "webm", "avi", "mpg", "mpeg", "ts"];
/// src/bgm.c's bgm_is_track
const MENU: &[&str] = &["mp3", "ogg"];
/// src/bgm.h's BGM_DEPTH: the folders below Menu Music its tracks are read in
const MENU_DEPTH: usize = 2;
/// Folders below an added folder looked into, at most: an album's discs,
/// a series' seasons
pub(crate) const DEPTH: usize = 4;

#[derive(Serialize, Deserialize, Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[serde(rename_all = "lowercase")]
pub enum Kind {
    Music,
    Menu,
    Books,
    Videos,
}

impl Kind {
    pub const ALL: [Kind; 4] = [Kind::Music, Kind::Menu, Kind::Books, Kind::Videos];

    /// Its folder at the card's top
    pub fn folder(self) -> &'static str {
        match self {
            Kind::Music => "Music",
            Kind::Menu => "Menu Music",
            Kind::Books => "Audiobooks",
            Kind::Videos => "Videos",
        }
    }

    pub(crate) fn name(self) -> &'static str {
        match self {
            Kind::Music => "Music",
            Kind::Menu => "Menu Music",
            Kind::Books => "Audiobooks",
            Kind::Videos => "Videos",
        }
    }

    /// The files this part takes at all: those that are its kind, played or not
    pub(crate) fn takes(self, ext: &str) -> bool {
        match self {
            Kind::Videos => VIDEO.contains(&ext),
            // (an .mp4 under Music is the same container as an .m4a)
            _ => AUDIO.contains(&ext) || ext == "wma" || ext == "alac" || ext == "aiff" || ext == "aif",
        }
    }

    /// Why a file of `ext` wouldn't play here, `depth` folders below the
    /// card's folder; None when it would
    pub(crate) fn wont_play(self, ext: &str, depth: usize) -> Option<String> {
        match self {
            Kind::Menu if !MENU.contains(&ext) => Some(format!("Menu Music plays MP3 and Ogg, not {}.", ext.to_uppercase())),
            Kind::Menu if depth > MENU_DEPTH => Some(format!("Menu Music plays tracks at most {MENU_DEPTH} folders deep.")),
            Kind::Videos => None,
            _ if !AUDIO.contains(&ext) => Some(format!("{} does not play {}.", self.name(), ext.to_uppercase())),
            _ => None,
        }
    }
}

pub(crate) fn ext_of(p: &Path) -> Option<String> {
    p.extension().map(|e| e.to_string_lossy().to_lowercase())
}

pub(crate) fn hidden(p: &Path) -> bool {
    p.file_name().is_some_and(|n| n.to_string_lossy().starts_with('.'))
}

/// One file: its path on the computer, where it goes under its item's
/// folder ("Disc 1/01 Song.mp3"), its bytes and type, and why it wouldn't
/// play there, if it wouldn't
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Track {
    pub path: String,
    pub rel: String,
    pub bytes: u64,
    pub ext: String,
    pub wont: Option<String>,
    /// On the card already, the same size
    pub there: bool,
    /// Its average bitrate, whether it is lossless, and whether it can be
    /// made into another format here (audioconv.rs's probe; a video's are
    /// not looked at)
    pub kbps: Option<u32>,
    pub lossless: bool,
    pub decodes: bool,
    /// It won't play where it is only for its format, and would once
    /// converted (an M4A in Menu Music)
    pub converts: bool,
    /// On an old card's Linux partition, not read yet (unread): its length
    /// and bitrate not known, and so its size made smaller
    pub unread: bool,
}

/// An album, a book, a series or the loose files of an added folder: its
/// name, the folder it goes into under the part's folder ("" for none), the
/// path it was added as, and its files
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Item {
    pub kind: Kind,
    pub name: String,
    pub dest: String,
    pub source: String,
    pub tracks: Vec<Track>,
}

/// What is in `dir`, none hidden, by name, and whether each is a folder; a
/// network share's from what is kept of it (shareindex.rs)
fn listing(dir: &Path) -> Vec<(PathBuf, bool)> {
    let mut all: Vec<(PathBuf, bool)> = crate::shareindex::kinds(dir).into_iter().filter(|(p, _, _)| !hidden(p))
        // (a link is followed)
        .map(|(p, file, dir)| { let d = dir || (!file && p.is_dir()); (p, d) }).collect();
    all.sort_by_key(|(p, _)| p.file_name().map(|n| n.to_string_lossy().to_lowercase()));
    all
}

/// The files under `dir` this part takes, to `DEPTH` folders, by name
fn files(kind: Kind, dir: &Path, depth: usize, out: &mut Vec<PathBuf>) {
    for (p, is_dir) in listing(dir) {
        if is_dir {
            if depth < DEPTH {
                files(kind, &p, depth + 1, out);
            }
        } else if ext_of(&p).is_some_and(|e| kind.takes(&e)) {
            out.push(p);
        }
    }
}

/// An MKV's or a WebM's length: its Segment's Info, Duration in
/// TimecodeScale's nanoseconds (1,000,000 where it doesn't say), as
/// Matroska's specification lays them out (EBML: each element an ID and a
/// size, each a variable-length number). Info comes before the first
/// Cluster, so the file's start holds it
pub(crate) fn ebml_secs(path: &Path) -> Option<f64> {
    use std::io::Read;
    let mut buf = Vec::new();
    std::fs::File::open(path).ok()?.take(1 << 20).read_to_end(&mut buf).ok()?;
    // a variable-length number at `at`: its value (the length marker kept
    // for an ID, dropped for a size) and its length; a size of all ones is
    // unknown
    let vint = |at: usize, id: bool| -> Option<(u64, usize)> {
        let first = *buf.get(at)?;
        let len = first.leading_zeros() as usize + 1;
        if len > 8 {
            return None;
        }
        let mut v = if id { first as u64 } else { (first as u64) & (0xFF >> len) };
        for i in 1..len {
            v = (v << 8) | *buf.get(at + i)? as u64;
        }
        Some((v, len))
    };
    let unknown = |v: u64, len: usize| v == (1u64 << (7 * len)) - 1;
    // the children of the element whose data is `from..to`: (id, data start, data end)
    let children = |from: usize, to: usize| -> Vec<(u64, usize, usize)> {
        let mut out = Vec::new();
        let mut at = from;
        while at < to.min(buf.len()) {
            let Some((id, il)) = vint(at, true) else { break };
            let Some((sz, sl)) = vint(at + il, false) else { break };
            let start = at + il + sl;
            let end = if unknown(sz, sl) { buf.len() } else { start.saturating_add(sz as usize) };
            out.push((id, start, end));
            at = end;
        }
        out
    };
    let (_, seg_start, seg_end) = children(0, buf.len()).into_iter().find(|c| c.0 == 0x1853_8067)?;
    for (id, start, end) in children(seg_start, seg_end) {
        if id == 0x1F43_B675 {
            return None; // a Cluster before any Info
        }
        if id != 0x1549_A966 {
            continue;
        }
        let (mut scale, mut dur) = (1_000_000f64, None);
        for (cid, s, e) in children(start, end) {
            let bytes = buf.get(s..e)?;
            match cid {
                0x2A_D7B1 => scale = bytes.iter().fold(0u64, |v, b| (v << 8) | *b as u64) as f64,
                0x4489 if bytes.len() == 4 => dur = Some(f32::from_be_bytes(bytes.try_into().ok()?) as f64),
                0x4489 if bytes.len() == 8 => dur = Some(f64::from_be_bytes(bytes.try_into().ok()?)),
                _ => {}
            }
        }
        return dur.map(|d| d * scale / 1e9);
    }
    None
}

/// audioconv.rs's probe, kept with what other files hold (kept.rs), so a
/// song isn't opened again each look. One no part of which could be read
/// isn't kept
fn probed(path: &Path) -> crate::audioconv::Probe {
    use std::io::Read;
    crate::kept::of("song", &[path], || {
        let p = crate::audioconv::probe(path);
        let reads = || std::fs::File::open(path).and_then(|mut f| f.read_exact(&mut [0])).is_ok();
        (p != Default::default() || reads()).then_some(p)
    }).unwrap_or_default()
}

/// Each of `files` as a track, several opened at once (several.rs); `rel`:
/// its place in the item
fn tracks(kind: Kind, files: &[PathBuf], rel: impl Fn(&Path) -> String + Sync, card: Option<&Path>, dest: &str) -> Vec<Track> {
    crate::several::each(files, &|| false, |f| track(kind, f, rel(f), card, dest), |_| ()).into_iter().flatten().collect()
}

fn track(kind: Kind, path: &Path, rel: String, card: Option<&Path>, dest: &str) -> Track {
    let ext = ext_of(path).unwrap_or_default();
    let bytes = crate::shareindex::size(path);
    // folders below the card's folder: the item's own, then those in rel
    let depth = usize::from(!dest.is_empty()) + rel.matches('/').count();
    let there = card.is_some_and(|c| {
        let mut to = c.join(kind.folder());
        if !dest.is_empty() {
            to.push(dest);
        }
        std::fs::metadata(to.join(&rel)).is_ok_and(|m| m.len() == bytes)
    });
    let mut pr = probed(path);
    // a video: its whole bitrate, picture and sound, from its length (its
    // sound track's, the one Symphonia reads; the packets' guess is the
    // sound's alone), for the page's estimate of it made smaller
    if kind == Kind::Videos {
        let secs = if matches!(ext.as_str(), "mkv" | "webm") {
            crate::kept::of("video", &[path], || std::fs::File::open(path).ok().map(|_| ebml_secs(path))).flatten()
        } else {
            pr.secs
        };
        let kbps = secs.filter(|s| *s > 0.5).map(|s| (bytes as f64 * 8.0 / s / 1000.0).round() as u32);
        // (decodes: this computer can make it smaller, shrink.rs)
        pr = crate::audioconv::Probe { kbps, decodes: crate::shrink::film_reads(path), ..Default::default() };
    }
    let wont = kind.wont_play(&ext, depth);
    let converts = wont.is_some() && pr.decodes && kind.wont_play(crate::audioconv::Fmt::Mp3.ext(), depth).is_none();
    Track { path: path.display().to_string(), rel, bytes, wont, ext: ext.to_uppercase(), there, kbps: pr.kbps, lossless: pr.lossless, decodes: pr.decodes, converts, unread: false }
}

/// A video on an old card's Linux partition, not read (games.rs's from_card):
/// by its name and size, its length and bitrate not known; made smaller where
/// this computer can make videos smaller, once it is read for its copy
fn unread(kind: Kind, path: &Path, rel: String, bytes: u64, card: Option<&Path>, dest: &str) -> Track {
    let ext = ext_of(path).unwrap_or_default();
    let depth = usize::from(!dest.is_empty()) + rel.matches('/').count();
    let there = card.is_some_and(|c| {
        let mut to = c.join(kind.folder());
        if !dest.is_empty() {
            to.push(dest);
        }
        std::fs::metadata(to.join(&rel)).is_ok_and(|m| m.len() == bytes)
    });
    let wont = kind.wont_play(&ext, depth);
    Track { path: path.display().to_string(), rel, bytes, wont, ext: ext.to_uppercase(), there, kbps: None, lossless: false,
            decodes: crate::shrink::video_encoder().is_some(), converts: false, unread: true }
}

/// An old card's videos under `root` (its place here; games.rs's from_card),
/// from the card's listing of them (`files`, each its place here and size),
/// laid out as scan lays out a folder's
pub fn listed(kind: Kind, source: &str, root: &Path, files: &[(PathBuf, u64)], card: Option<&Path>) -> Vec<Item> {
    let name = |p: &Path| p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let mut subs: BTreeMap<String, (PathBuf, Vec<(PathBuf, u64)>)> = BTreeMap::new();
    let mut loose = Vec::new();
    for (f, b) in files.iter().filter(|(f, _)| ext_of(f).is_some_and(|e| kind.takes(&e))) {
        match f.strip_prefix(root).ok().and_then(|r| r.components().next()).filter(|_| f.parent() != Some(root)) {
            Some(first) => {
                let s = root.join(first.as_os_str());
                subs.entry(name(&s).to_lowercase()).or_insert_with(|| (s, Vec::new())).1.push((f.clone(), *b));
            }
            None => loose.push((f.clone(), *b)),
        }
    }
    let mut out = Vec::new();
    if subs.is_empty() {
        if !loose.is_empty() {
            let dest = name(root);
            let tracks = loose.iter().map(|(f, b)| unread(kind, f, name(f), *b, card, &dest)).collect();
            out.push(Item { kind, name: dest.clone(), dest, source: source.to_string(), tracks });
        }
        return out;
    }
    for (_, (s, fs)) in subs {
        let dest = name(&s);
        let tracks = fs.iter().map(|(f, b)| unread(kind, f, rel_of(f, &s), *b, card, &dest)).collect();
        out.push(Item { kind, name: dest.clone(), dest, source: source.to_string(), tracks });
    }
    if !loose.is_empty() {
        let tracks = loose.iter().map(|(f, b)| unread(kind, f, name(f), *b, card, "")).collect();
        out.push(Item { kind, name: "Singles".into(), dest: String::new(), source: source.to_string(), tracks });
    }
    out
}

fn rel_of(path: &Path, under: &Path) -> String {
    path.strip_prefix(under).unwrap_or(path).components().map(|c| c.as_os_str().to_string_lossy().into_owned()).collect::<Vec<_>>().join("/")
}

/// The items in what was added for one part, in the order added; `card`:
/// the card's volume, for the files it has already
pub fn scan(kind: Kind, paths: &[String], card: Option<&Path>) -> Vec<Item> {
    let mut out = Vec::new();
    for source in paths {
        let p = Path::new(source);
        let name = |p: &Path| p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
        if p.is_file() {
            if ext_of(p).is_some_and(|e| kind.takes(&e)) {
                let rel = name(p);
                out.push(Item { kind, name: rel.clone(), dest: String::new(), source: source.clone(), tracks: vec![track(kind, p, rel, card, "")] });
            }
            continue;
        }
        crate::shareindex::ahead(p, &|| false);
        let (subs, loose): (Vec<_>, Vec<_>) = listing(p).into_iter().partition(|(_, dir)| *dir);
        let subs: Vec<(PathBuf, Vec<PathBuf>)> = subs.into_iter().map(|(s, _)| {
            let mut f = Vec::new();
            files(kind, &s, 1, &mut f);
            (s, f)
        }).filter(|(_, f)| !f.is_empty()).collect();
        let loose: Vec<PathBuf> = loose.into_iter().map(|(q, _)| q).filter(|q| ext_of(q).is_some_and(|e| kind.takes(&e))).collect();
        // Its files loose and no folders of them: one album, book or series
        if subs.is_empty() {
            if loose.is_empty() {
                continue;
            }
            let dest = name(p);
            let tracks = tracks(kind, &loose, name, card, &dest);
            out.push(Item { kind, name: dest.clone(), dest, source: source.clone(), tracks });
            continue;
        }
        for (s, f) in subs {
            let dest = name(&s);
            let tracks = tracks(kind, &f, |t| rel_of(t, &s), card, &dest);
            out.push(Item { kind, name: dest.clone(), dest, source: source.clone(), tracks });
        }
        if !loose.is_empty() {
            let tracks = tracks(kind, &loose, name, card, "");
            out.push(Item { kind, name: "Singles".into(), dest: String::new(), source: source.clone(), tracks });
        }
    }
    out
}

/// One file to copy, as the page sends it: its part, its path on the
/// computer, the item's folder and its place in it
#[derive(Deserialize, Clone, Debug)]
pub struct Pick {
    pub kind: Kind,
    pub path: String,
    pub dest: String,
    pub rel: String,
    /// Audio: made into this first (audioconv.rs), where that makes it
    /// smaller, or where its part can't play it as it is
    #[serde(default)]
    pub to: Option<crate::audioconv::Target>,
    /// A video: made to fit this box first (shrink.rs's film)
    #[serde(default)]
    pub fit: Option<(u32, u32)>,
    /// Tags changed in the info pane, written into the card's copy once it's
    /// there (tags.rs's write); the computer's file is never changed. A field
    /// set to null is removed
    #[serde(default)]
    pub tags: Option<std::collections::BTreeMap<String, Option<String>>>,
    /// A picture for the copy's tags (album art), as tags_write takes it
    #[serde(default)]
    pub cover: Option<crate::tags::CoverSet>,
    /// A video's poster, a picture on the computer: put beside a film as
    /// `<its name>.jpg`, or in a show's folder as cover.jpg, where ZyperOS
    /// looks for them
    #[serde(default)]
    pub poster: Option<String>,
}

impl Pick {
    /// Its part plays it only once converted
    pub fn must_convert(&self) -> bool {
        let ext = ext_of(Path::new(&self.path)).unwrap_or_default();
        self.kind != Kind::Videos && self.kind.wont_play(&ext, 0).is_some()
    }
}

/// A name the page sent, as folders under the card's: plain names only,
/// never up or out of it
pub(crate) fn safe(rel: &str) -> Option<Vec<&str>> {
    if rel.is_empty() {
        return Some(Vec::new());
    }
    let parts: Vec<&str> = rel.split('/').collect();
    parts.iter().all(|s| !s.is_empty() && *s != "." && *s != ".." && !s.contains('\\') && !s.contains(':')).then_some(parts)
}

/// Where `pick` goes on the card mounted at `volume`: its folder and name
pub fn place(volume: &Path, pick: &Pick) -> Result<(PathBuf, String), String> {
    let bad = || format!("{} has a name the card cannot take.", pick.path);
    let dest = safe(&pick.dest).ok_or_else(bad)?;
    let mut rel = safe(&pick.rel).ok_or_else(bad)?;
    let name = rel.pop().ok_or_else(bad)?.to_string();
    let mut dir = volume.join(pick.kind.folder());
    for d in dest.iter().chain(rel.iter()) {
        dir.push(d);
    }
    Ok((dir, name))
}

/// Whether `pick` would play where it goes (the page sends only those, but
/// the card is the handheld's: checked again)
pub fn plays(pick: &Pick) -> Result<(), String> {
    let own = ext_of(Path::new(&pick.path)).unwrap_or_default();
    // what goes on the card: what it is made into, where it's made into one
    let ext = match pick.to {
        Some(to) if pick.kind != Kind::Videos && pick.must_convert() => to.fmt.ext().to_string(),
        _ => own,
    };
    let depth = usize::from(!pick.dest.is_empty()) + pick.rel.matches('/').count();
    match pick.kind.wont_play(&ext, depth) {
        Some(why) => Err(why),
        None if !pick.kind.takes(&ext) => Err(format!("{} is not one of {}'s files.", pick.path, pick.kind.name())),
        None => Ok(()),
    }
}

/// What the card has, for the Card view: each folder or file straight in a
/// part's folder, with its files and bytes
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct OnCard {
    pub kind: Kind,
    pub name: String,
    /// A folder (an album, a book, a series), not a file alone
    pub dir: bool,
    pub files: u64,
    pub bytes: u64,
}

fn walk(kind: Kind, p: &Path, files: &mut u64, bytes: &mut u64) {
    if p.is_dir() {
        for e in std::fs::read_dir(p).into_iter().flatten().flatten() {
            if !hidden(&e.path()) {
                walk(kind, &e.path(), files, bytes);
            }
        }
    } else if ext_of(p).is_some_and(|e| kind.takes(&e)) {
        *files += 1;
        *bytes += std::fs::metadata(p).map(|m| m.len()).unwrap_or(0);
    }
}

pub fn on_card(volume: &Path) -> Vec<OnCard> {
    let mut out = Vec::new();
    for kind in Kind::ALL {
        let Ok(rd) = std::fs::read_dir(volume.join(kind.folder())) else { continue };
        let mut all: Vec<PathBuf> = rd.flatten().map(|e| e.path()).filter(|p| !hidden(p)).collect();
        all.sort_by_key(|p| p.file_name().map(|n| n.to_string_lossy().to_lowercase()));
        for p in all {
            let (mut files, mut bytes) = (0, 0);
            walk(kind, &p, &mut files, &mut bytes);
            if files > 0 {
                out.push(OnCard { kind, name: p.file_name().unwrap().to_string_lossy().into_owned(), dir: p.is_dir(), files, bytes });
            }
        }
    }
    out
}

/// Each of `names` (a part and a name straight in its folder, as on_card
/// lists them) deleted from the card, folder and all. Returns the bytes freed
pub fn delete(volume: &Path, names: &[(Kind, String)]) -> Result<u64, String> {
    let mut freed = 0;
    for (kind, name) in names {
        if safe(name).is_none_or(|p| p.len() != 1) {
            return Err(format!("{name} is not a name in {}.", kind.folder()));
        }
        let p = volume.join(kind.folder()).join(name);
        let (mut files, mut bytes) = (0, 0);
        walk(*kind, &p, &mut files, &mut bytes);
        let r = if p.is_dir() { crate::unlink::tree(&p) } else { crate::unlink::file(&p) };
        r.map_err(|e| format!("Deleting {}: {e}", p.display()))?;
        freed += bytes;
    }
    Ok(freed)
}

/// Whether a file of `ext` is a song (Some(false)) or a video (Some(true))
/// Audio and Video can copy, or neither: Easy sorts what no game claimed by it
pub fn av_of(ext: &str) -> Option<bool> {
    if Kind::Videos.takes(ext) {
        Some(true)
    } else if Kind::Music.takes(ext) {
        Some(false)
    } else {
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs::{create_dir_all, write};

    fn folder(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-audio-test-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        create_dir_all(&d).unwrap();
        d
    }

    #[test]
    fn a_folder_of_songs_is_one_album_and_a_folder_of_albums_each_its_own() {
        let d = folder("layout");
        create_dir_all(d.join("Album/Disc 1")).unwrap();
        write(d.join("Album/Disc 1/01 A.mp3"), "a").unwrap();
        write(d.join("Album/cover.jpg"), "").unwrap();
        write(d.join("Loose.flac"), "bb").unwrap();
        write(d.join(".hidden.mp3"), "").unwrap();
        let items = scan(Kind::Music, &[d.display().to_string()], None);
        assert_eq!(items.iter().map(|i| (i.name.as_str(), i.dest.as_str())).collect::<Vec<_>>(), [("Album", "Album"), ("Singles", "")]);
        assert_eq!(items[0].tracks[0].rel, "Disc 1/01 A.mp3");
        assert_eq!(items[1].tracks[0].ext, "FLAC");
        // the album alone: its own folder
        let one = scan(Kind::Music, &[d.join("Album/Disc 1").display().to_string()], None);
        assert_eq!((one[0].name.as_str(), one[0].dest.as_str(), one[0].tracks.len()), ("Disc 1", "Disc 1", 1));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn menu_music_plays_mp3_and_ogg_two_folders_deep() {
        let d = folder("menu");
        create_dir_all(d.join("Album/Disc 1/Extra")).unwrap();
        write(d.join("Album/a.mp3"), "").unwrap();
        write(d.join("Album/b.m4a"), "").unwrap();
        write(d.join("Album/Disc 1/c.ogg"), "").unwrap();
        write(d.join("Album/Disc 1/Extra/d.mp3"), "").unwrap();
        let items = scan(Kind::Menu, &[d.display().to_string()], None);
        let wont: Vec<(&str, bool)> = items[0].tracks.iter().map(|t| (t.rel.as_str(), t.wont.is_some())).collect();
        assert_eq!(wont, [("a.mp3", false), ("b.m4a", true), ("Disc 1/c.ogg", false), ("Disc 1/Extra/d.mp3", true)]);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn what_the_card_has_is_seen_and_a_copy_goes_in_its_folder() {
        let d = folder("card");
        let card = d.join("card");
        create_dir_all(card.join("Music/Album")).unwrap();
        write(card.join("Music/Album/01.mp3"), "abc").unwrap();
        create_dir_all(d.join("src/Album")).unwrap();
        write(d.join("src/Album/01.mp3"), "abc").unwrap();
        write(d.join("src/Album/02.mp3"), "x").unwrap();
        let items = scan(Kind::Music, &[d.join("src/Album").display().to_string()], Some(&card));
        assert_eq!(items[0].tracks.iter().map(|t| t.there).collect::<Vec<_>>(), [true, false]);
        let pick = Pick { kind: Kind::Music, path: items[0].tracks[1].path.clone(), dest: "Album".into(), rel: "02.mp3".into(), to: None, fit: None, tags: None, cover: None, poster: None };
        assert_eq!(place(&card, &pick).unwrap(), (card.join("Music/Album"), "02.mp3".to_string()));
        assert!(place(&card, &Pick { rel: "../x.mp3".into(), ..pick.clone() }).is_err());
        assert!(plays(&pick).is_ok());
        let listed = on_card(&card);
        assert_eq!(listed, [OnCard { kind: Kind::Music, name: "Album".into(), dir: true, files: 1, bytes: 3 }]);
        assert_eq!(delete(&card, &[(Kind::Music, "Album".into())]).unwrap(), 3);
        assert!(!card.join("Music/Album").exists());
        assert!(delete(&card, &[(Kind::Music, "../Roms".into())]).is_err());
        std::fs::remove_dir_all(&d).unwrap();
    }
}

