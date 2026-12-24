//! What the info sheet shows of a game on the card, read only: what the
//! handheld keeps of it in its library (cardlib.rs), its achievement list,
//! its files, its box art and video, and its saves and states. Every path is
//! built from the game's own key as the handheld builds it (src/gamedel.c):
//! nothing is found by a pattern.

use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::cardgames::{game_parts, Part};
use crate::cardlib::{self, Library, Record, Set};

/// The states folder, a folder for each console (src/gamedel.h, gd_card)
pub(crate) const STATES: &str = ".userdata/shared/.zyperos";
/// Its state slots (gamedel.c, SLOTS)
const SLOTS: &[&str] = &["auto", "1", "2", "3", "4", "5", "6", "undo"];

#[derive(Serialize, Debug, PartialEq)]
pub struct Save {
    /// Its path below the card
    pub path: String,
    /// battery, or the state slot: auto, 1-6, undo
    pub kind: String,
    pub bytes: u64,
    /// When it was written, seconds since 1970
    pub modified: Option<i64>,
    /// A state's picture beside it (<base>.<slot>.bmp, gamedel.c), its path below the card
    pub picture: Option<String>,
    /// The older ones kept beside it (<name>.bak, .bak2...: migcopy.rs, cardsaves.rs), oldest name first
    pub backups: Vec<Backup>,
}

#[derive(Serialize, Debug, PartialEq)]
pub struct Backup {
    pub path: String,
    pub bytes: u64,
    pub modified: Option<i64>,
    /// A state backup's picture, kept with the same ending (<base>.<slot>.bmp.bak2)
    pub picture: Option<String>,
}

/// A state's picture's path beside it: <base>.<slot>.bmp for <base>.<slot>.state
pub(crate) fn picture_of(state: &str) -> Option<String> {
    state.strip_suffix(".state").map(|b| format!("{b}.bmp"))
}

/// The backups of `rel` (below `volume`): <name>.bak, <name>.bak2... as its folder has them, each with its ending
pub(crate) fn backups_of(volume: &Path, rel: &str) -> Vec<(String, String)> {
    let (dir, _) = rel.rsplit_once('/').unwrap_or(("", rel));
    backups_beside(&volume.join(rel)).into_iter()
        .map(|(n, end)| (format!("{dir}/{n}"), end))
        .collect()
}

/// The backups beside a save or state at `path` (migcopy.rs, cardsaves.rs): their names, oldest name first,
/// each with its ending (.bak, .bak2...)
pub(crate) fn backups_beside(path: &Path) -> Vec<(String, String)> {
    let (Some(dir), Some(name)) = (path.parent(), path.file_name().map(|n| n.to_string_lossy().into_owned())) else { return Vec::new() };
    let mut out: Vec<(u32, String, String)> = std::fs::read_dir(dir).into_iter().flatten().flatten()
        .filter_map(|e| {
            let n = e.file_name().to_string_lossy().into_owned();
            let end = n.strip_prefix(name.as_str())?.strip_prefix(".bak")?;
            let k = if end.is_empty() { 1 } else { end.parse::<u32>().ok().filter(|k| *k >= 2)? };
            Some((k, n.clone(), format!(".bak{end}")))
        })
        .collect();
    out.sort();
    out.into_iter().map(|(_, n, end)| (n, end)).collect()
}

#[derive(Serialize, Debug)]
pub struct Info {
    /// None for a card with no library yet
    pub record: Option<Record>,
    pub set: Option<Set>,
    /// Its own files, in its console's folder
    pub files: Vec<Part>,
    /// Its box art's and video's sizes, when the card has them
    pub art: Option<u64>,
    pub video: Option<u64>,
    /// Where they are, from the card's top ("Roms/NES/images/x-image.png"):
    /// ZyperOS's own .media, or EmulationStation's (game_media)
    pub art_at: Option<String>,
    pub video_at: Option<String>,
    /// The free box art library has a collection for its shelf (art.rs):
    /// Download is offered only then (PICO-8, OpenBOR and J2ME have none)
    pub art_library: bool,
    /// Its achievement list's and badges' sizes
    pub set_bytes: Option<u64>,
    pub pack_bytes: Option<u64>,
    pub saves: Vec<Save>,
    /// Its settings kept per handheld, and the Core row's choices
    pub hand: crate::cardset::Hand,
}

pub(crate) fn stem(name: &str) -> &str {
    match name.rfind('.') {
        Some(i) if i > 0 => &name[..i],
        _ => name,
    }
}

pub(crate) fn base(file: &str) -> &str {
    file.rsplit('/').next().unwrap_or(file)
}

fn meta(p: &Path) -> Option<(u64, Option<i64>)> {
    let m = std::fs::metadata(p).ok().filter(|m| m.is_file())?;
    let t = m.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map(|d| d.as_secs() as i64);
    Some((m.len(), t))
}

/// What the states folder calls a game: its launch file's base, or on a
/// hooked shelf its folder's name, and a PSP game's for its EBOOT.PBP
/// (gamedel.c, state_base)
pub(crate) fn state_base<'a>(file: &'a str, name: &'a str, hooked: bool) -> &'a str {
    let b = base(file);
    if b.len() != file.len() && (hooked || b.eq_ignore_ascii_case("EBOOT.PBP")) { name } else { b }
}

/// Its saves, flat in Saves/ by its stem and in its console's folder there,
/// and its states (gamedel.c, steps 2 and 3)
pub(crate) fn saves_of(volume: &Path, folder: &str, file: &str, name: &str, hooked: bool) -> Vec<Save> {
    let st = stem(base(file));
    let mut out = Vec::new();
    let mut add = |rel: String, kind: &str| {
        if let Some((bytes, modified)) = meta(&volume.join(&rel)) {
            let pic = |p: &str| picture_of(p).filter(|b| volume.join(b).is_file());
            let picture = pic(&rel);
            let backups = backups_of(volume, &rel).into_iter().filter_map(|(path, end)| {
                let (bytes, modified) = meta(&volume.join(&path))?;
                let picture = picture_of(&rel).map(|b| format!("{b}{end}")).filter(|b| volume.join(b).is_file());
                Some(Backup { path, bytes, modified, picture })
            }).collect();
            out.push(Save { path: rel, kind: kind.to_string(), bytes, modified, picture, backups });
        }
    };
    for ext in ["srm", "sav", "dsv"] {
        add(format!("Saves/{st}.{ext}"), "battery");
    }
    for ext in ["srm", "rtc"] {
        add(format!("Saves/{folder}/{st}.{ext}"), "battery");
    }
    let sb = state_base(file, name, hooked);
    for slot in SLOTS {
        add(format!("{STATES}/{folder}/{sb}.{slot}.state"), slot);
    }
    out
}

/// A game's box art and video on the card, found as the handheld finds them
/// (src/esmedia.h): ZyperOS's own .media/<name>.png and .mp4 first, then
/// what the shelf's gamelist.xml names for it (`list`, read once a shelf),
/// then by its name in EmulationStation's media folders (esmedia.rs, find)
pub fn game_media(volume: &Path, folder: &str, file: &str, name: &str, list: Option<&crate::esmedia::List>) -> (Option<PathBuf>, Option<PathBuf>) {
    let root = volume.join("Roms").join(folder);
    let own = |ext: &str| Some(root.join(".media").join(format!("{name}.{ext}"))).filter(|p| p.is_file());
    let (mut art, mut video) = (own("png"), own("mp4"));
    if art.is_none() || video.is_none() {
        let empty = crate::esmedia::List { dir: root.clone(), entries: Vec::new(), named: None };
        let rel: Vec<String> = file.split('/').map(str::to_string).collect();
        let m = crate::esmedia::find(list.unwrap_or(&empty), 0, &[rel], art.is_none(), video.is_none());
        art = art.or_else(|| m.covers.into_iter().next().map(|c| c.0));
        video = video.or_else(|| m.videos.into_iter().next().map(|c| c.0));
    }
    (art, video)
}

/// A path's last part, any case, as a list's <path> or a launch path ends:
/// the key a list's entries are found by
fn last_name(p: &str) -> String {
    let p = p.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&");
    p.rsplit(['/', '\\']).next().unwrap_or(&p).to_lowercase()
}

/// A shelf's gamelist.xml, read, where it has one
pub fn shelf_list(volume: &Path, folder: &str) -> Option<crate::esmedia::List> {
    crate::esmedia::read(&volume.join("Roms").join(folder).join("gamelist.xml"))
}

/// What the card list shows beside each game: its box art's and video's
/// bytes, how many saves and states it has, and whether it's a favorite,
/// found as `read` finds them for one game, each folder read once
pub fn facts(volume: &Path, games: &mut [crate::cardgames::CardGame]) {
    use std::collections::HashMap;
    fn files(dir: &Path) -> HashMap<String, u64> {
        std::fs::read_dir(dir).into_iter().flatten().flatten()
            .filter_map(|e| { let m = e.metadata().ok().filter(|m| m.is_file())?; Some((e.file_name().to_string_lossy().into_owned(), m.len())) })
            .collect()
    }
    let flat = files(&volume.join("Saves"));
    let mut dirs: HashMap<String, HashMap<String, u64>> = HashMap::new();
    let mut at = |rel: String| -> HashMap<String, u64> { dirs.entry(rel.clone()).or_insert_with(|| files(&volume.join(&rel))).clone() };
    // each shelf's list once, its entries by their file's name, so a game
    // is looked for among its few namesakes and not the whole list
    type Indexed = (crate::esmedia::List, HashMap<String, Vec<usize>>);
    let mut lists: HashMap<&'static str, Option<Indexed>> = HashMap::new();
    let favs = Library::open(volume).ok().flatten().map(|l| l.favorites()).unwrap_or_default();
    crate::cardprob::find(volume, games);
    for g in games.iter_mut() {
        g.missing = crate::cardprob::missing(volume, g.folder, &g.file);
        let hooked = crate::games::SHELVES.iter().any(|s| s.folder == g.folder && s.exts.contains(&"scummvm"));
        let media = at(format!("Roms/{}/.media", g.folder));
        g.art = media.get(&format!("{}.png", g.name)).copied();
        g.video = media.get(&format!("{}.mp4", g.name)).copied();
        // else EmulationStation's, as the handheld falls back to them
        if g.art.is_none() || g.video.is_none() {
            let shelf = lists.entry(g.folder).or_insert_with(|| shelf_list(volume, g.folder).map(|l| {
                let mut by: HashMap<String, Vec<usize>> = HashMap::new();
                for (i, e) in l.entries.iter().enumerate() {
                    if let Some(p) = e.field("path") {
                        by.entry(last_name(p)).or_default().push(i);
                    }
                }
                (l, by)
            }));
            let few = shelf.as_ref().map(|(l, by)| crate::esmedia::List {
                dir: l.dir.clone(),
                entries: by.get(&last_name(&g.file)).into_iter().flatten().map(|&i| l.entries[i].clone()).collect(),
                named: None,
            });
            let (a, v) = game_media(volume, g.folder, &g.file, &g.name, few.as_ref());
            let len = |p: Option<PathBuf>| p.and_then(|p| std::fs::metadata(p).ok()).map(|m| m.len());
            g.art = g.art.or_else(|| len(a));
            g.video = g.video.or_else(|| len(v));
        }
        let st = stem(base(&g.file)).to_string();
        let own = at(format!("Saves/{}", g.folder));
        let states = at(format!("{STATES}/{}", g.folder));
        let sb = state_base(&g.file, &g.name, hooked).to_string();
        g.saves = ["srm", "sav", "dsv"].iter().filter(|e| flat.contains_key(&format!("{st}.{e}"))).count()
            + ["srm", "rtc"].iter().filter(|e| own.contains_key(&format!("{st}.{e}"))).count()
            + SLOTS.iter().filter(|s| states.contains_key(&format!("{sb}.{s}.state"))).count();
        g.favorite = favs.contains(&format!("{}\t{}", g.tag, g.file));
    }
}

/// What the sheet shows of the game `file` (its launch path) named `name`
/// on the `folder` shelf tagged `tag`
pub fn read(volume: &Path, tag: &str, folder: &str, file: &str, name: &str, own: bool, hooked: bool) -> Result<Info, String> {
    let lib = Library::open(volume)?;
    let root = volume.join("Roms").join(folder);
    let (art, video) = game_media(volume, folder, file, name, shelf_list(volume, folder).as_ref());
    let badges = root.join(".cheevos").join("badges");
    Ok(Info {
        record: lib.as_ref().map(|l| l.record(folder, tag, file)),
        set: cardlib::read_set(volume, folder, name, lib.as_ref()),
        files: game_parts(&root, file, name, own),
        art: art.as_deref().and_then(meta).map(|m| m.0),
        video: video.as_deref().and_then(meta).map(|m| m.0),
        art_at: art.as_deref().and_then(|p| p.strip_prefix(volume).ok()).map(|p| p.to_string_lossy().replace('\\', "/")),
        video_at: video.as_deref().and_then(|p| p.strip_prefix(volume).ok()).map(|p| p.to_string_lossy().replace('\\', "/")),
        art_library: !crate::art::collections(folder).is_empty(),
        set_bytes: meta(&cardlib::set_path(volume, folder, name)).map(|m| m.0),
        pack_bytes: meta(&badges.join(format!("{name}.pack"))).map(|m| m.0),
        saves: saves_of(volume, folder, file, name, hooked),
        hand: crate::cardset::hand(volume, tag, folder, file),
    })
}

/// A file of the card's for the page to show: its box art or video, by the
/// game's name, nothing else
pub fn media_path(volume: &Path, folder: &str, file: &str, name: &str, video: bool) -> Result<PathBuf, String> {
    if [folder, name].iter().any(|s| s.is_empty() || s.contains(['/', '\\']) || *s == "..")
        || file.is_empty() || file.split('/').any(|p| p.is_empty() || p == "..") {
        return Err("Not a game's name.".into());
    }
    let (art, vid) = game_media(volume, folder, file, name, shelf_list(volume, folder).as_ref());
    (if video { vid } else { art }).ok_or_else(|| "None on the card.".to_string())
}

/// The SHA-1 of the file at `path`, as hex
pub fn sha1(path: &Path) -> Result<String, String> {
    use sha1::{Digest, Sha1};
    use std::io::Read;
    let mut f = std::fs::File::open(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut h = Sha1::new();
    let mut buf = vec![0u8; 1 << 20];
    loop {
        let n = f.read(&mut buf).map_err(|e| format!("{}: {e}", path.display()))?;
        if n == 0 {
            break;
        }
        h.update(&buf[..n]);
    }
    Ok(h.finalize().iter().map(|b| format!("{b:02x}")).collect())
}

/// A game file's music, as Beehive's Info panel lists it: a .hive's tracks
/// (a PC Engine CD's spoken warning, track 1, left out, as the player does)
/// or a .chd's audio tracks; (number, seconds). None for any other file
pub fn tracks(path: &Path) -> Result<Vec<(u16, f64)>, String> {
    let ext = path.extension().and_then(|x| x.to_str()).unwrap_or("").to_ascii_lowercase();
    match ext.as_str() {
        "hive" => {
            let m = beehive::hive::manifest(path).map_err(|e| format!("{e:#}"))?;
            let warning = |n: u16| m.system == beehive::manifest::System::Pcecd && n == 1;
            Ok(m.tracks.iter().filter(|t| !warning(t.number)).map(|t| (t.number, t.samples as f64 / 44_100.0)).collect())
        }
        "chd" => {
            let d = beehive::chd_info::read_disc(path).map_err(|e| format!("{e:#}"))?;
            Ok(d.tracks.iter().filter(|t| t.is_audio()).map(|t| (t.number as u16, t.seconds())).collect())
        }
        _ => Ok(Vec::new()),
    }
}

/// One part stored in a .hive, as Beehive's info lists it (its hive_info's
/// parts): what it is, its entry, its bytes stored and as it was
#[derive(Serialize, Debug)]
pub struct HivePart {
    pub label: String,
    pub entry: String,
    pub bytes: u64,
    pub original: Option<u64>,
}

/// Files inside a .hive, as Beehive lists them; a .m3u's first disc
pub fn hive_parts(path: &Path) -> Result<Vec<HivePart>, String> {
    fn err<E: std::fmt::Display>(e: E) -> String { format!("{e:#}") }
    if beehive::multidisc::is_m3u(path) {
        let first = beehive::multidisc::read_m3u(path).map_err(err)?.into_iter().next().ok_or("The .m3u lists no discs.")?;
        return hive_parts(&first);
    }
    if !path.extension().is_some_and(|e| e.eq_ignore_ascii_case("hive")) {
        return Ok(Vec::new());
    }
    let m = beehive::hive::manifest(path).map_err(err)?;
    let sizes: std::collections::HashMap<String, u64> = beehive::hive::entry_sizes(path).map_err(err)?.into_iter().collect();
    let entry = |e: &str| sizes.get(e).copied().unwrap_or(0);
    let part = |label: String, e: &str, original: Option<u64>| HivePart { label, entry: e.to_string(), bytes: entry(e), original };
    let mut parts = vec![part("Table of contents".into(), beehive::manifest::MANIFEST_PATH, None)];
    if let Some(r) = &m.rom {
        parts.push(part("ROM".into(), &r.path, None));
    }
    if let Some(d) = &m.data {
        parts.push(part("MSU-1 data".into(), &d.path, Some(d.size)));
    }
    if let Some(disc) = &m.disc {
        if let Some(d) = &disc.data {
            let n = disc.toc.iter().filter(|t| t.kind == beehive::manifest::TocTrackType::Data).count();
            parts.push(part(if n == 1 { "Disc data track".into() } else { format!("Disc data ({n} tracks)") }, &d.path, Some(d.sectors * u64::from(d.sector_size))));
            if let Some(x) = &d.exceptions {
                parts.push(part("Disc sectors kept whole".into(), &x.path, None));
            }
        }
    }
    for t in &m.tracks {
        parts.push(part(format!("Track {}", t.number), &t.path, Some(t.samples * 4)));
    }
    Ok(parts)
}

/// A game's music saved into a new folder `<dest>/<game>`, as Beehive's
/// export_tracks writes a playlist's: each track as stored (Ogg Vorbis or
/// FLAC; uncompressed ones as WAV), "NN - Game - Track N", and an .m3u8 of
/// them in order. A .m3u's discs, one after another. The folder made
pub fn save_music(path: &Path, game: &str, dest: &Path) -> Result<PathBuf, String> {
    fn err<E: std::fmt::Display>(e: E) -> String { format!("{e:#}") }
    let hives = if beehive::multidisc::is_m3u(path) { beehive::multidisc::read_m3u(path).map_err(err)? } else { vec![path.to_path_buf()] };
    let safe = |s: &str| s.chars().map(|c| if "/\\:*?\"<>|".contains(c) || c.is_control() { '_' } else { c }).collect::<String>().trim().to_string();
    let name = safe(game);
    let mut folder = dest.join(&name);
    let mut n = 2;
    while folder.exists() {
        folder = dest.join(format!("{name} ({n})"));
        n += 1;
    }
    let mut m3u = String::from("#EXTM3U\n");
    let mut i = 0;
    for (d, hive) in hives.iter().enumerate() {
        let (mut zip, m) = beehive::verify::open(hive).map_err(err)?;
        let warning = |n: u16| m.system == beehive::manifest::System::Pcecd && n == 1;
        for t in m.tracks.iter().filter(|t| !warning(t.number)) {
            if i == 0 {
                std::fs::create_dir_all(&folder).map_err(|e| format!("Making {}: {e}", folder.display()))?;
            }
            i += 1;
            let bytes = beehive::verify::read_entry(&mut zip, &t.path).map_err(err)?;
            let (bytes, ext) = match t.codec {
                beehive::manifest::AudioCodec::Pcm => (beehive::hive::wav(&beehive::hive::decode(&bytes, t.codec).map_err(err)?), "wav"),
                c => (bytes, c.extension()),
            };
            let track = if hives.len() > 1 { format!("Disc {} Track {}", d + 1, t.number) } else { format!("Track {}", t.number) };
            let file = format!("{i:02} - {name} - {track}.{ext}");
            std::fs::write(folder.join(&file), bytes).map_err(|e| format!("Writing {file}: {e}"))?;
            m3u.push_str(&format!("#EXTINF:{},{game} - {track}\n{file}\n", t.samples / 44_100));
        }
    }
    if i == 0 {
        return Err("The game has no music to save.".into());
    }
    std::fs::write(folder.join(format!("{name}.m3u8")), m3u).map_err(|e| format!("Writing the playlist: {e}"))?;
    Ok(folder)
}

/// What a check of a .hive or .chd found, as Beehive's Check this file
#[derive(Serialize, Debug)]
pub struct Checked {
    pub tracks: usize,
    pub codec: String,
    pub bytes: u64,
}

/// Beehive's "Check this file" (its check_file): a .hive read back whole
/// and every hash compared (beehive verify), a .chd's every hunk read and
/// its SHA-1 compared (chdman verify), a .m3u's discs each
pub fn check(path: &Path) -> Result<Checked, String> {
    if beehive::multidisc::is_m3u(path) {
        let list = beehive::multidisc::read_m3u(path).map_err(|e| format!("{e:#}"))?;
        let mut sum = Checked { tracks: 0, codec: String::new(), bytes: 0 };
        for (i, d) in list.iter().enumerate() {
            let r = check(d).map_err(|e| format!("disc {}: {e}", i + 1))?;
            if i == 0 {
                sum.codec = r.codec;
            }
            sum.tracks += r.tracks;
            sum.bytes += r.bytes;
        }
        return Ok(sum);
    }
    check_as(path, &path.extension().and_then(|x| x.to_str()).unwrap_or("").to_ascii_lowercase())
}

/// The same for a file whose name doesn't say its kind yet (a .part):
/// `ext` "chd" for a .chd, anything else a .hive
pub fn check_as(path: &Path, ext: &str) -> Result<Checked, String> {
    let bytes = std::fs::metadata(path).map(|m| m.len()).unwrap_or(0);
    if ext == "chd" {
        let disc = beehive::chd_info::read_disc(path).map_err(|e| format!("{e:#}"))?;
        beehive::chd_info::verify(path, &std::sync::atomic::AtomicBool::new(false)).map_err(|e| format!("{e:#}"))?;
        return Ok(Checked { tracks: disc.tracks.iter().filter(|t| t.is_audio()).count(), codec: "cd".into(), bytes });
    }
    let m = beehive::verify::verify(path).map_err(|e| format!("{e:#}"))?;
    let mut codecs: Vec<&str> = m.tracks.iter().map(|t| t.codec.extension()).collect();
    codecs.sort();
    codecs.dedup();
    Ok(Checked { tracks: m.tracks.len(), codec: codecs.join(", "), bytes })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn put(d: &Path, rel: &str, body: &[u8]) {
        let p = d.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, body).unwrap();
    }

    #[test]
    fn a_games_saves_and_media_are_found_by_its_key() {
        let d = std::env::temp_dir().join(format!("zyperos-cardinfo-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        put(&d, "Roms/SNES/Zelda.sfc", b"rom");
        put(&d, "Roms/SNES/.media/Zelda.png", b"png!");
        put(&d, "Saves/Zelda.srm", b"save");
        put(&d, "Saves/SNES/Zelda.rtc", b"rtc");
        put(&d, ".userdata/shared/.zyperos/SNES/Zelda.sfc.2.state", b"state");
        // another game's, which only looks like it
        put(&d, "Saves/Zelda (Rev 1).srm", b"other");
        let i = read(&d, "SFC", "SNES", "Zelda.sfc", "Zelda", false, false).unwrap();
        assert!(i.record.is_none() && i.set.is_none() && i.video.is_none());
        assert_eq!(i.art, Some(4));
        assert_eq!(i.files, vec![Part { name: "Zelda.sfc".into(), bytes: Some(3) }]);
        let s: Vec<_> = i.saves.iter().map(|s| (s.path.as_str(), s.kind.as_str(), s.bytes)).collect();
        assert_eq!(s, vec![
            ("Saves/Zelda.srm", "battery", 4),
            ("Saves/SNES/Zelda.rtc", "battery", 3),
            (".userdata/shared/.zyperos/SNES/Zelda.sfc.2.state", "2", 5),
        ]);
        assert!(media_path(&d, "SNES", "Zelda.sfc", "../x", false).is_err());
        assert_eq!(media_path(&d, "SNES", "Zelda.sfc", "Zelda", false).unwrap(), d.join("Roms/SNES/.media/Zelda.png"));
        // the same, for the card list: every game's at once
        put(&d, "Roms/SNES/Zelda (Rev 1).sfc", b"rom2");
        let mut list = crate::cardgames::list(&d);
        list.sort_by(|a, b| a.file.cmp(&b.file));
        facts(&d, &mut list);
        let got: Vec<_> = list.iter().map(|g| (g.file.as_str(), g.art, g.video, g.saves, g.favorite)).collect();
        assert_eq!(got, vec![("Zelda (Rev 1).sfc", None, None, 1, false), ("Zelda.sfc", Some(4), None, 3, false)]);
        // A shelf another system scraped: its list's <image> for one game,
        // images/<name>-image.png by name for another, its <video> too
        put(&d, "Roms/NES/a.zip", b"a");
        put(&d, "Roms/NES/b.zip", b"b");
        put(&d, "Roms/NES/c & d.zip", b"c");
        put(&d, "Roms/NES/images/cd.png", b"art-cd");
        put(&d, "Roms/NES/gamelist.xml", b"<gameList><game><path>./c &amp; d.zip</path><image>./images/cd.png</image></game><game><path>./a.zip</path><image>./images/a-image.png</image><video>./videos/a-video.mp4</video></game></gameList>");
        put(&d, "Roms/NES/images/a-image.png", b"art-a");
        put(&d, "Roms/NES/videos/a-video.mp4", b"vid");
        put(&d, "Roms/NES/images/b-image.png", b"art-bb");
        let mut list = crate::cardgames::list(&d);
        list.retain(|g| g.folder == "NES");
        list.sort_by(|a, b| a.file.cmp(&b.file));
        facts(&d, &mut list);
        let got: Vec<_> = list.iter().map(|g| (g.file.as_str(), g.art, g.video)).collect();
        assert_eq!(got, vec![("a.zip", Some(5), Some(3)), ("b.zip", Some(6), None), ("c & d.zip", Some(6), None)]);
        assert_eq!(media_path(&d, "NES", "a.zip", "a", false).unwrap(), d.join("Roms/NES/images/a-image.png"));
        let i = read(&d, "NES", "NES", "b.zip", "b", false, false).unwrap();
        assert_eq!((i.art, i.art_at.as_deref()), (Some(6), Some("Roms/NES/images/b-image.png")));
        // ZyperOS's own first, as the handheld takes it
        put(&d, "Roms/NES/.media/a.png", b"own");
        assert_eq!(media_path(&d, "NES", "a.zip", "a", false).unwrap(), d.join("Roms/NES/.media/a.png"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// The card in CARD (its volume), read only: how many games have box art
    /// and videos, and how long it takes. `CARD=/Volumes/ZYPEROS cargo test
    /// -- --ignored --nocapture a_real_cards_facts`
    #[test]
    #[ignore]
    fn a_real_cards_facts() {
        let v = PathBuf::from(std::env::var("CARD").expect("CARD"));
        let t = std::time::Instant::now();
        let mut list = crate::cardgames::list(&v);
        let listed = t.elapsed();
        facts(&v, &mut list);
        let mut by: std::collections::BTreeMap<&str, (usize, usize, usize)> = Default::default();
        for g in &list {
            let e = by.entry(g.folder).or_default();
            e.0 += 1;
            e.1 += g.art.is_some() as usize;
            e.2 += g.video.is_some() as usize;
        }
        for (f, (n, a, vi)) in &by {
            println!("{f}: {n} games, {a} with box art, {vi} with a video");
        }
        println!("listed in {listed:?}, facts in {:?}", t.elapsed() - listed);
    }

    #[test]
    fn sha1_is_the_known_one() {
        let d = std::env::temp_dir().join(format!("zyperos-sha1-{}", std::process::id()));
        std::fs::write(&d, b"abc").unwrap();
        assert_eq!(sha1(&d).unwrap(), "a9993e364706816aba3e25717850c26c9cd0d89d");
        std::fs::remove_file(&d).unwrap();
    }

    /// A .hive's music listed and its check passed, as Beehive lists and
    /// checks it; a file that isn't one has no tracks, and a damaged one fails
    #[test]
    fn a_hives_tracks_and_check() {
        let dir = std::env::temp_dir().join(format!("zyperos-cardinfo-hive-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        beehive::testpack::generate(&dir.join("src")).unwrap();
        let msu = dir.join("src").join(format!("{}.msu", beehive::testpack::BASE_NAME));
        let game = beehive::game::Game::open(&msu).unwrap();
        let hive = dir.join("a.hive");
        let opts = beehive::pack::PackOptions {
            preset: beehive::pack::Preset::Smallest,
            audio: None,
            data: beehive::manifest::DataCodec::ZstdSeekable,
            zstd_level: 3,
            title: None,
        };
        game.make(&hive, beehive::pack::OutputFormat::Hive, &opts, &|_| {}, &std::sync::atomic::AtomicBool::new(false)).unwrap();
        let m = beehive::hive::manifest(&hive).unwrap();
        let t = tracks(&hive).unwrap();
        assert_eq!(t.len(), m.tracks.len());
        assert!(!t.is_empty() && t.iter().all(|(_, s)| *s > 0.0), "{t:?}");
        let c = check(&hive).unwrap();
        assert_eq!((c.tracks, c.bytes), (m.tracks.len(), std::fs::metadata(&hive).unwrap().len()));
        assert!(tracks(&msu).unwrap().is_empty());
        // a byte in its middle changed: the check finds it
        let mut b = std::fs::read(&hive).unwrap();
        let mid = b.len() / 2;
        b[mid] ^= 0xff;
        std::fs::write(&hive, b).unwrap();
        assert!(check(&hive).is_err());
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// A .chd's CD audio listed and its check passed, as Beehive lists and
    /// checks one: a disc of a data track and two audio tracks
    #[test]
    fn a_chds_tracks_and_check() {
        let dir = std::env::temp_dir().join(format!("zyperos-cardinfo-chd-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        // 300 sectors of data, then 150 (2 s) and 225 (3 s) of audio
        let mut bin = vec![0u8; 300 * 2352];
        bin.extend((0..(375 * 2352)).map(|i| (i % 251) as u8));
        std::fs::write(dir.join("d.bin"), bin).unwrap();
        std::fs::write(dir.join("d.cue"), "FILE \"d.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    INDEX 01 00:04:00\n  TRACK 03 AUDIO\n    INDEX 01 00:06:00\n").unwrap();
        let toc = beehive::disc::read_image(&dir.join("d.cue")).unwrap();
        let chd = dir.join("d.chd");
        beehive::chd_write::write_chd(&toc, &chd, &|_| {}, &std::sync::atomic::AtomicBool::new(false)).unwrap();
        let t = tracks(&chd).unwrap();
        assert_eq!(t.iter().map(|x| x.0).collect::<Vec<_>>(), vec![2, 3]);
        assert!((t[0].1 - 2.0).abs() < 0.01 && (t[1].1 - 3.0).abs() < 0.01, "{t:?}");
        let c = check(&chd).unwrap();
        assert_eq!((c.tracks, c.codec.as_str()), (2, "cd"));
        let _ = std::fs::remove_dir_all(&dir);
    }
}
