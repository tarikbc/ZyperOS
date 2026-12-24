// Box art for the games Add games copies, where ZyperOS looks for a game's
// cover first: Roms/<folder>/.media/<name>.png beside the game, named as its
// file with .png for its extension (src/esmedia.h, src/artscrape.c). And
// where the shelf's folder has a gamelist.xml, another system's list, its
// entry for the game names that picture, so the list and the card agree.
//
// The pictures are libretro-thumbnails' (github.com/libretro-thumbnails, one
// repository a collection): its list of a collection's box-art names, the
// name that best matches the game's, and the picture, each kept in the
// installer's cache folder so it is fetched once. As Beehive does it (its
// gui/src/art.rs, MIT, the same matching and the same tests): titles rarely
// match libretro's No-Intro names exactly, so the words of the name without
// its bracketed tags are compared, and the tags (region, revision) choose
// among equals. Which collections a shelf's covers are in is ZyperOS's own
// table (src/artscrape.c's MAP: a TurboGrafx-16's CD games are in the PC
// Engine CD's, a Genesis's MSU-MD packs in the Sega CD's).

use std::collections::HashSet;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::time::{Duration, SystemTime};

const API: &str = "https://api.github.com/repos/libretro-thumbnails";
const RAW: &str = "https://raw.githubusercontent.com/libretro-thumbnails";
/// A collection's list of names is fetched again after this long: one
/// GitHub API call a collection a month, inside its 60 an hour
const INDEX_AGE: Duration = Duration::from_secs(30 * 24 * 3600);
/// A cover bigger than this is not one
const MOST: u64 = 16 << 20;

/// Each shelf's folder (config/systems.cfg) and libretro's collections for
/// it, in the order they are asked: src/artscrape.c's MAP. A shelf with none
/// has no covers there (PICO-8, Ports)
const COLLECTIONS: &[(&str, &[&str])] = &[
    ("NES", &["Nintendo - Nintendo Entertainment System", "Nintendo - Family Computer Disk System"]),
    ("SNES", &["Nintendo - Super Nintendo Entertainment System"]),
    ("Game Boy", &["Nintendo - Game Boy"]),
    ("Game Boy Color", &["Nintendo - Game Boy Color"]),
    ("Game Boy Advance", &["Nintendo - Game Boy Advance"]),
    ("Nintendo DS", &["Nintendo - Nintendo DS"]),
    ("Genesis", &["Sega - Mega Drive - Genesis", "Sega - Mega-CD - Sega CD"]),
    ("Master System", &["Sega - Master System - Mark III"]),
    ("Game Gear", &["Sega - Game Gear"]),
    ("TurboGrafx-16", &["NEC - PC Engine - TurboGrafx 16", "NEC - PC Engine CD - TurboGrafx-CD"]),
    ("PlayStation", &["Sony - PlayStation"]),
    ("Neo Geo Pocket", &["SNK - Neo Geo Pocket"]),
    ("Neo Geo Pocket Color", &["SNK - Neo Geo Pocket Color"]),
    ("Dreamcast", &["Sega - Dreamcast"]),
    ("Atari 2600", &["Atari - 2600"]),
    ("Atari 7800", &["Atari - 7800"]),
    ("Game & Watch", &["Handheld Electronic Game"]),
    ("Arcade", &["FBNeo - Arcade Games"]),
    ("Neo Geo", &["SNK - Neo Geo", "FBNeo - Arcade Games"]),
    ("Sega CD", &["Sega - Mega-CD - Sega CD"]),
    ("32X", &["Sega - 32X"]),
    ("Neo Geo CD", &["SNK - Neo Geo CD"]),
    ("Atari 5200", &["Atari - 5200"]),
    ("Vectrex", &["GCE - Vectrex"]),
    ("MSX2", &["Microsoft - MSX2"]),
    ("Atari Lynx", &["Atari - Lynx"]),
    ("3DO", &["The 3DO Company - 3DO"]),
    ("Virtual Boy", &["Nintendo - Virtual Boy"]),
    ("Nintendo 64", &["Nintendo - Nintendo 64"]),
    ("WonderSwan", &["Bandai - WonderSwan"]),
    ("WonderSwan Color", &["Bandai - WonderSwan Color"]),
    ("Pokemon Mini", &["Nintendo - Pokemon Mini"]),
    ("MAME", &["MAME"]),
    ("NAOMI", &["Sega - Naomi"]),
    ("Atomiswave", &["Atomiswave"]),
    ("ScummVM", &["ScummVM"]),
    ("Saturn", &["Sega - Saturn"]),
    ("PSP", &["Sony - PlayStation Portable"]),
    ("ColecoVision", &["Coleco - ColecoVision"]),
    ("Doom", &["DOOM"]),
    ("TIC-80", &["TIC-80"]),
    ("SG-1000", &["Sega - SG-1000"]),
];

/// A shelf's collections, by its folder
pub fn collections(folder: &str) -> &'static [&'static str] {
    COLLECTIONS.iter().find(|(f, _)| *f == folder).map_or(&[], |(_, c)| c)
}

/// A collection's repository: its name with its spaces as underscores
fn repo(collection: &str) -> String {
    collection.replace(' ', "_")
}

/// libretro's file names replace these characters with `_`
fn file_name(name: &str) -> String {
    name.chars().map(|c| if "&*/:`<>?\\|\"".contains(c) { '_' } else { c }).collect()
}

fn encode(s: &str) -> String {
    s.bytes()
        .map(|b| match b {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' => (b as char).to_string(),
            _ => format!("%{b:02X}"),
        })
        .collect()
}

/// The three pictures libretro-thumbnails has for a game, each in a folder
/// of its own under the same names, as Beehive puts them in a pack
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Kind {
    Boxart,
    Title,
    Snap,
}

impl Kind {
    fn folder(self) -> &'static str {
        match self {
            Kind::Boxart => "Named_Boxarts",
            Kind::Title => "Named_Titles",
            Kind::Snap => "Named_Snaps",
        }
    }
}

fn picture_url(repo: &str, kind: Kind, file: &str) -> String {
    format!("{RAW}/{repo}/master/{}/{}", kind.folder(), encode(file))
}

fn agent() -> ureq::Agent {
    ureq::Agent::config_builder()
        .user_agent(concat!("zyperos-installer/", env!("CARGO_PKG_VERSION")))
        .timeout_connect(Some(Duration::from_secs(15)))
        .timeout_global(Some(Duration::from_secs(60)))
        // The answer's headers are read for a refusal: GitHub's limit says
        // when it resets
        .http_status_as_error(false)
        .build()
        .into()
}

fn fetch(url: &str, accept: &str) -> Result<Vec<u8>, String> {
    let mut r = agent()
        .get(url)
        .header("Accept", accept)
        .call()
        .map_err(|e| format!("could not reach libretro-thumbnails on GitHub: {e}"))?;
    let status = r.status().as_u16();
    if status != 200 {
        let header = |k: &str| r.headers().get(k).and_then(|v| v.to_str().ok()).map(str::to_string);
        // GitHub's 60 requests an hour for a computer with no account, used
        // up: when they come back
        if header("x-ratelimit-remaining").as_deref() == Some("0") {
            let reset = header("x-ratelimit-reset").and_then(|t| t.parse::<u64>().ok());
            let now = SystemTime::now().duration_since(SystemTime::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
            let mins = reset.map(|t| t.saturating_sub(now).div_ceil(60).max(1));
            return Err(match mins {
                Some(m) => format!("GitHub's limit of 60 requests an hour from this computer is used up: it resets in {m} min"),
                None => "GitHub's limit of 60 requests an hour from this computer is used up".into(),
            });
        }
        return Err(format!("libretro-thumbnails on GitHub answered {status} for {url}"));
    }
    let mut out = Vec::new();
    r.body_mut().as_reader().take(MOST + 1).read_to_end(&mut out).map_err(|e| format!("reading from GitHub: {e}"))?;
    if out.len() as u64 > MOST {
        return Err("GitHub sent a file larger than any cover".into());
    }
    Ok(out)
}

/// The box-art names (without `.png`) in a collection: from the cache, or
/// fetched
fn index(cache: &Path, collection: &str) -> Result<Vec<String>, String> {
    let repo = repo(collection);
    let file = cache.join(format!("{repo}-names.json"));
    let fresh = std::fs::metadata(&file)
        .and_then(|m| m.modified())
        .is_ok_and(|t| SystemTime::now().duration_since(t).unwrap_or_default() < INDEX_AGE);
    if fresh {
        if let Ok(names) = serde_json::from_slice::<Vec<String>>(&std::fs::read(&file).unwrap_or_default()) {
            return Ok(names);
        }
    }
    let json = fetch(&format!("{API}/{repo}/git/trees/master:Named_Boxarts"), "application/vnd.github+json")?;
    let names = parse_tree(&String::from_utf8_lossy(&json))?;
    std::fs::create_dir_all(cache).map_err(|e| format!("keeping libretro's list: {e}"))?;
    std::fs::write(&file, serde_json::to_vec(&names).unwrap_or_default())
        .map_err(|e| format!("keeping libretro's list: {e}"))?;
    Ok(names)
}

/// The `.png` names in a GitHub tree listing (files and links alike)
fn parse_tree(json: &str) -> Result<Vec<String>, String> {
    #[derive(serde::Deserialize)]
    struct Tree {
        tree: Vec<Entry>,
    }
    #[derive(serde::Deserialize)]
    struct Entry {
        path: String,
        #[serde(rename = "type")]
        kind: String,
    }
    let t: Tree = serde_json::from_str(json).map_err(|_| "GitHub's list of box art made no sense".to_string())?;
    let mut names: Vec<String> = t
        .tree
        .into_iter()
        .filter(|e| e.kind == "blob")
        .filter_map(|e| e.path.strip_suffix(".png").map(str::to_string))
        .collect();
    names.sort();
    names.dedup();
    Ok(names)
}

/// The picture of `kind` for `name` in a collection: from the cache, or
/// fetched
fn picture(cache: &Path, collection: &str, kind: Kind, name: &str) -> Result<PathBuf, String> {
    let repo = repo(collection);
    let path = cache.join(&repo).join(kind.folder()).join(format!("{}.png", file_name(name)));
    if path.is_file() {
        return Ok(path);
    }
    let mut file = format!("{}.png", file_name(name));
    let mut bytes = Vec::new();
    // Some names are links to another name's picture: the file holds that
    // name. Three at most, as Beehive follows them
    for _ in 0..3 {
        bytes = fetch(&picture_url(&repo, kind, &file), "*/*")?;
        match link_target(&bytes) {
            Some(target) => file = target,
            None => break,
        }
    }
    if !bytes.starts_with(b"\x89PNG") {
        return Err(format!("libretro-thumbnails sent something that is not a picture for {name}"));
    }
    let dir = path.parent().expect("a folder");
    std::fs::create_dir_all(dir).map_err(|e| format!("keeping the cover: {e}"))?;
    let part = path.with_extension("png.part");
    std::fs::write(&part, &bytes).map_err(|e| format!("keeping the cover: {e}"))?;
    std::fs::rename(&part, &path).map_err(|e| format!("keeping the cover: {e}"))?;
    Ok(path)
}

/// The picture a link entry points to (its contents are just that file's
/// name, in the same folder)
fn link_target(bytes: &[u8]) -> Option<String> {
    if bytes.len() > 400 || bytes.starts_with(b"\x89PNG") {
        return None;
    }
    let text = std::str::from_utf8(bytes).ok()?.trim();
    let name = text.rsplit('/').next()?;
    name.ends_with(".png").then(|| name.to_string())
}

/// Words that say nothing about which game it is
const NOISE: &[&str] = &["the", "a", "msu", "msu1", "msumd", "md", "cd", "hack", "patched"];

/// A name's words (lower case, letters and digits, `&` as "and", noise
/// dropped) and its bracketed tags ("usa", "rev 1", ...)
fn words_and_tags(name: &str) -> (Vec<String>, Vec<String>) {
    let mut base = String::new();
    let mut tags = Vec::new();
    let mut depth = 0;
    let mut tag = String::new();
    for c in name.chars() {
        match c {
            '(' | '[' => {
                depth += 1;
                tag.clear();
            }
            ')' | ']' => {
                depth = (depth - 1i32).max(0);
                for t in tag.split(',') {
                    let t = t.trim().to_lowercase();
                    if !t.is_empty() {
                        tags.push(t);
                    }
                }
                tag.clear();
            }
            _ if depth > 0 => tag.push(c),
            _ => base.push(c),
        }
    }
    let base = base.to_lowercase().replace('&', " and ").replace("msu-1", "msu").replace("msu-md", "msu");
    let words = base
        .split(|c: char| !c.is_alphanumeric())
        .filter(|w| !w.is_empty() && !NOISE.contains(w))
        .map(|w| roman(w).unwrap_or(w).to_string())
        .collect();
    (words, tags)
}

/// "ii" → "2" and so on, so "Golden Axe II" matches "Golden Axe 2"
fn roman(w: &str) -> Option<&'static str> {
    Some(match w {
        "ii" => "2",
        "iii" => "3",
        "iv" => "4",
        "v" => "5",
        "vi" => "6",
        _ => return None,
    })
}

/// How well `candidate` (a libretro name) fits `title`: 0 is no match
fn score(title: &(Vec<String>, Vec<String>), candidate: &str) -> f64 {
    let (tw, tt) = title;
    let (cw, ct) = words_and_tags(candidate);
    if tw.is_empty() || cw.is_empty() {
        return 0.0;
    }
    let base = if *tw == cw {
        100.0
    } else {
        let a: HashSet<&String> = tw.iter().collect();
        let b: HashSet<&String> = cw.iter().collect();
        let shared = a.intersection(&b).count() as f64;
        let jaccard = shared / a.union(&b).count() as f64;
        // "Sonic CD" for "Sonic CD - ...": every word of the title, in
        // order, at the start
        let prefix = cw.len() > tw.len() && cw[..tw.len()] == tw[..];
        let s = if prefix { 70.0 + 10.0 * jaccard } else { 75.0 * jaccard };
        if s < 45.0 {
            return 0.0;
        }
        s
    };
    let mut s = base;
    for t in &ct {
        if tt.contains(t) {
            s += 4.0;
        } else if matches!(t.as_str(), "usa" | "world") {
            s += 2.0;
        } else if t == "europe" {
            s += 1.0;
        } else if ["switch online", "virtual console", "collection", "classic mini", "evercade", "nintendo power"]
            .iter()
            .any(|x| t.contains(x))
        {
            s -= 3.0;
        } else if ["beta", "proto", "demo", "sample", "pirate", "unl", "aftermarket", "program"]
            .iter()
            .any(|x| t.starts_with(x))
        {
            s -= 8.0;
        } else {
            s -= 0.5;
        }
    }
    s
}

/// The best name for a title, if any fits
fn best_match(names: &[String], title: &str) -> Option<String> {
    let t = words_and_tags(title);
    names
        .iter()
        .map(|c| (score(&t, c), c))
        .filter(|(s, _)| *s > 0.0)
        .max_by(|a, b| a.0.total_cmp(&b.0).then_with(|| b.1.cmp(a.1)))
        .map(|(_, c)| c.clone())
}

/// What happened to one game's cover
#[derive(Debug, PartialEq)]
pub enum Cover {
    /// Put on the card, at this path from the shelf's folder
    Put(String),
    /// It had one already, left as it was
    Had,
    /// None of its shelf's collections has one that fits
    NoMatch,
    /// Its shelf has no collection
    NoCollection,
}

/// The collection and libretro name of `title`'s pictures, on shelf
/// `folder`: the first of its collections with a name that fits
fn find(cache: &Path, folder: &str, title: &str) -> Result<Option<(&'static str, String)>, String> {
    for c in collections(folder) {
        let names = index(&cache.join("art"), c)?;
        if let Some(name) = best_match(&names, title) {
            return Ok(Some((c, name)));
        }
    }
    Ok(None)
}

/// A .hive just made, given its pictures as Beehive gives a pack them (its
/// Find pictures): box art, title screen and screenshot under the name that
/// fits `title`, with that name, its tags and where they came from, into the
/// pack's media (beehive::media::update_media). The box art's file, for the
/// card, when there is one; NoMatch or NoCollection when there are none
pub fn into_hive(hive: &Path, folder: &str, title: &str, cache: &Path) -> Result<Result<PathBuf, Cover>, String> {
    use beehive::manifest::MediaKind;
    if collections(folder).is_empty() {
        return Ok(Err(Cover::NoCollection));
    }
    let Some((c, name)) = find(cache, folder, title)? else { return Ok(Err(Cover::NoMatch)) };
    let mut pictures = Vec::new();
    let mut boxart = None;
    for (kind, from) in [(MediaKind::Boxart, Kind::Boxart), (MediaKind::TitleScreen, Kind::Title), (MediaKind::Screenshot, Kind::Snap)] {
        // A collection without a title screen or a screenshot for the game
        // leaves that one out of the pack, as Beehive does; the box art is
        // the one the card needs
        let file = match picture(&cache.join("art"), c, from, &name) {
            Ok(f) => f,
            Err(e) if from == Kind::Boxart => return Err(e),
            Err(_) => continue,
        };
        if from == Kind::Boxart {
            boxart = Some(file.clone());
        }
        let bytes = std::fs::read(&file).map_err(|e| format!("Reading {}: {e}", file.display()))?;
        let url = picture_url(&repo(c), from, &format!("{}.png", file_name(&name)));
        pictures.push(beehive::media::Picture { kind, bytes, source: Some(url) });
    }
    let change = beehive::media::MediaChange {
        pictures,
        remove: Vec::new(),
        tags: Some(beehive::media::name_tags(&name)),
        name: Some(name),
        source: Some("libretro-thumbnails".into()),
    };
    beehive::media::update_media(hive, &change).map_err(|e| format!("Putting the pictures in {}: {e}", hive.display()))?;
    Ok(boxart.ok_or(Cover::NoMatch))
}

/// A compressed game's cover: its box art fetched (a .chd, which has no
/// pictures inside), then onto the card as place() puts it
pub fn cover(
    volume: &Path,
    folder: &str,
    rel: &[String],
    title: &str,
    cache: &Path,
    put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>,
) -> Result<Cover, String> {
    if collections(folder).is_empty() {
        return Ok(Cover::NoCollection);
    }
    let Some((c, name)) = find(cache, folder, title)? else { return Ok(Cover::NoMatch) };
    let pic = picture(&cache.join("art"), c, Kind::Boxart, &name)?;
    place(volume, folder, rel, &pic, put, false)
}

/// A game's box art downloaded into the cache now, to be put on the card
/// later (the page's Download): its picture, or None where its shelf's
/// collections have none that fits
pub fn fetch_cover(cache: &Path, folder: &str, title: &str) -> Result<Option<PathBuf>, String> {
    if collections(folder).is_empty() {
        return Ok(None);
    }
    let Some((c, name)) = find(cache, folder, title)? else { return Ok(None) };
    picture(&cache.join("art"), c, Kind::Boxart, &name).map(Some)
}

/// The pictures downloaded and kept, in bytes
pub fn kept_bytes(cache: &Path) -> u64 {
    fn walk(d: &Path) -> u64 {
        std::fs::read_dir(d).into_iter().flatten().flatten().map(|e| match e.file_type() {
            Ok(t) if t.is_dir() => walk(&e.path()),
            Ok(t) if t.is_file() => e.metadata().map(|m| m.len()).unwrap_or(0),
            _ => 0,
        }).sum()
    }
    walk(&cache.join("art"))
}

/// The pictures kept, deleted: they download again when needed
pub fn forget_kept(cache: &Path) -> Result<(), String> {
    match std::fs::remove_dir_all(cache.join("art")) {
        Ok(()) => Ok(()),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(()),
        Err(e) => Err(format!("The downloads could not be deleted: {e}")),
    }
}

/// The folder an existing gamelist.xml keeps its pictures in, from the
/// shelf's folder ("images", "media/images"), as its <image> entries name
/// them: the first entry's folder. None for a list with no pictures, or one
/// whose pictures sit beside the games
fn list_folder(text: &str) -> Option<String> {
    let mut from = 0;
    while let Some(a) = text[from..].find("<image>").map(|a| from + a + 7) {
        let b = text[a..].find("</image>").map(|b| a + b)?;
        let path = xml_unescape(text[a..b].trim());
        from = b;
        let path = path.trim_start_matches("./");
        if path.is_empty() || path.starts_with('/') || path.split('/').any(|p| p == "..") {
            continue;
        }
        return path.rsplit_once('/').map(|(dir, _)| dir.to_string());
    }
    None
}

/// A cover onto the card: `folder` its shelf's, `rel` its launch file from
/// there (its playlist for a multi-disc game), `pic` the picture. Named as
/// the launch file with .png; in the folder the shelf's gamelist.xml keeps
/// its pictures in, where it has one, else in .media beside the launch file
/// (src/esmedia.h), through `put` (read back and compared); then into that
/// gamelist.xml, where there is one
pub fn place(
    volume: &Path,
    folder: &str,
    rel: &[String],
    pic: &Path,
    put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>,
    replace: bool,
) -> Result<Cover, String> {
    let shelf = volume.join("Roms").join(folder);
    let (launch, parents) = rel.split_last().ok_or("a game with no file")?;
    let stem = Path::new(launch).file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default();
    let png = format!("{stem}.png");
    let list = shelf.join("gamelist.xml");
    let text = if list.is_file() {
        Some(std::fs::read_to_string(&list).map_err(|e| format!("Reading {}: {e}", list.display()))?)
    } else {
        None
    };
    let mut at: Vec<String> = match text.as_deref().and_then(list_folder) {
        Some(dir) => dir.split('/').map(str::to_string).collect(),
        None => parents.iter().cloned().chain(std::iter::once(".media".to_string())).collect(),
    };
    let dir = at.iter().fold(shelf.clone(), |p, n| p.join(n));
    if dir.join(&png).is_file() && !replace {
        return Ok(Cover::Had);
    }
    std::fs::create_dir_all(&dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    put(&dir, &png, pic)?;
    at.push(png);
    let image = format!("./{}", at.join("/"));
    if let Some(text) = text {
        let game = format!("./{}", rel.join("/"));
        let new = with_image(&text, &game, &image).ok_or_else(|| format!("{} is not a game list this can read", list.display()))?;
        let part = shelf.join(".gamelist.xml.part");
        std::fs::write(&part, new).map_err(|e| format!("Writing {}: {e}", list.display()))?;
        std::fs::rename(&part, &list).map_err(|e| format!("Writing {}: {e}", list.display()))?;
    }
    Ok(Cover::Put(image))
}

fn xml_escape(s: &str) -> String {
    s.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;")
}

fn xml_unescape(s: &str) -> String {
    s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&")
}

/// A game list (EmulationStation's gamelist.xml) with `game`'s <image> as
/// `image`: its entry found by its <path> as ES writes it ("./x.chd", any
/// case, as src/esmedia.c finds one), its <image> replaced or added; a game
/// with no entry gets one with its path and picture alone. None for a file
/// with no <gameList>
fn with_image(text: &str, game: &str, image: &str) -> Option<String> {
    let close = text.rfind("</gameList>")?;
    let want = game.to_lowercase();
    let mut from = 0;
    while let Some(i) = text[from..].find("<game").map(|i| from + i) {
        let after = text.as_bytes().get(i + 5).copied();
        if !matches!(after, Some(b'>') | Some(b' ') | Some(b'\t') | Some(b'\n') | Some(b'\r')) {
            from = i + 5;
            continue;
        }
        let end = text[i..].find("</game>").map(|e| i + e)?;
        let entry = &text[i..end];
        let path = entry.find("<path>").and_then(|p| {
            let s = p + 6;
            entry[s..].find("</path>").map(|e| xml_unescape(entry[s..s + e].trim()))
        });
        if path.is_some_and(|p| p.to_lowercase() == want || format!("./{}", p.trim_start_matches("./")).to_lowercase() == want) {
            let tag = format!("<image>{}</image>", xml_escape(image));
            let new_entry = match (entry.find("<image>"), entry.find("</image>")) {
                (Some(a), Some(b)) if b > a => format!("{}{tag}{}", &entry[..a], &entry[b + 8..]),
                _ => match entry.find("<image/>") {
                    Some(a) => format!("{}{tag}{}", &entry[..a], &entry[a + 8..]),
                    None => format!("{entry}\t{tag}\n\t"),
                },
            };
            return Some(format!("{}{new_entry}{}", &text[..i], &text[end..]));
        }
        from = end;
    }
    let add = format!(
        "\t<game>\n\t\t<path>{}</path>\n\t\t<image>{}</image>\n\t</game>\n",
        xml_escape(game),
        xml_escape(image)
    );
    Some(format!("{}{add}{}", &text[..close], &text[close..]))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn names() -> Vec<String> {
        [
            "Chrono Trigger (USA)",
            "Chrono Trigger (Japan)",
            "Chrono Trigger (USA) (Beta)",
            "Sonic CD (USA)",
            "Sonic CD (Europe)",
            "Golden Axe II (World)",
            "Legend of Zelda, The - A Link to the Past (USA)",
            "Super Metroid (Japan, USA) (En,Ja)",
            "Lunar - The Silver Star (USA)",
            "Lunar - Eternal Blue (USA)",
            "Castlevania - Bloodlines (USA)",
            "Akumajou Dracula X - Chi no Rondo (Japan)",
        ]
        .iter()
        .map(|s| s.to_string())
        .collect()
    }

    // Beehive's own cases (gui/src/art.rs), and a TurboGrafx-CD one
    #[test]
    fn titles_find_their_box_art() {
        let best = |t: &str| best_match(&names(), t);
        assert_eq!(best("Chrono Trigger MSU").as_deref(), Some("Chrono Trigger (USA)"));
        assert_eq!(best("Chrono Trigger (Japan) (MSU-1)").as_deref(), Some("Chrono Trigger (Japan)"));
        assert_eq!(best("Sonic CD (Europe)").as_deref(), Some("Sonic CD (Europe)"));
        assert_eq!(best("Golden Axe 2 (World) (MSU-MD)").as_deref(), Some("Golden Axe II (World)"));
        assert_eq!(
            best("The Legend of Zelda - A Link to the Past").as_deref(),
            Some("Legend of Zelda, The - A Link to the Past (USA)")
        );
        assert_eq!(best("Super Metroid").as_deref(), Some("Super Metroid (Japan, USA) (En,Ja)"));
        assert_eq!(best("Lunar - Eternal Blue (USA) (Disc 1)").as_deref(), Some("Lunar - Eternal Blue (USA)"));
        assert_eq!(best("Castlevania - Bloodlines (USA) (MSU-MD)").as_deref(), Some("Castlevania - Bloodlines (USA)"));
        assert_eq!(
            best("Akumajou Dracula X - Chi no Rondo (Japan)").as_deref(),
            Some("Akumajou Dracula X - Chi no Rondo (Japan)")
        );
        assert_eq!(best("Totally Unknown Game"), None);
    }

    #[test]
    fn names_come_out_of_a_github_listing() {
        let json = r#"{"sha":"x","tree":[
            {"path":"Chrono Trigger (USA).png","mode":"100644","type":"blob"},
            {"path":"Chrono Trigger (Japan) (Sample).png","mode":"120000","type":"blob"},
            {"path":"Rock _ Roll Racing (USA).png","mode":"100644","type":"blob"},
            {"path":"Old","mode":"040000","type":"tree"},
            {"path":"readme.txt","mode":"100644","type":"blob"}],"truncated":false}"#;
        assert_eq!(
            parse_tree(json).unwrap(),
            ["Chrono Trigger (Japan) (Sample)", "Chrono Trigger (USA)", "Rock _ Roll Racing (USA)"]
        );
        assert_eq!(file_name("Rock & Roll Racing (USA)"), "Rock _ Roll Racing (USA)");
        assert_eq!(
            picture_url(&repo("Sega - Mega-CD - Sega CD"), Kind::Boxart, "Sonic CD (USA).png"),
            "https://raw.githubusercontent.com/libretro-thumbnails/Sega_-_Mega-CD_-_Sega_CD/master/Named_Boxarts/Sonic%20CD%20%28USA%29.png"
        );
        assert_eq!(link_target(b"3-jigen Kakutou Ballz (Japan).png").as_deref(), Some("3-jigen Kakutou Ballz (Japan).png"));
        assert_eq!(link_target(b"\x89PNG\r\n"), None);
    }

    /// Every shelf in config/systems.cfg but those libretro has no
    /// collection for has its collections here, as src/artscrape.c has them
    #[test]
    fn every_shelf_has_its_collections() {
        for s in crate::games::SHELVES.iter() {
            let none = matches!(s.folder, "PICO-8" | "OpenBOR" | "J2ME");
            assert_eq!(collections(s.folder).is_empty(), none, "{}", s.folder);
        }
        for (f, _) in COLLECTIONS {
            assert!(crate::games::SHELVES.iter().any(|s| s.folder == *f), "{f} is no shelf's folder");
        }
    }

    #[test]
    fn a_lists_picture_folder() {
        assert_eq!(list_folder("<gameList><game><image>./images/x.png</image></game></gameList>").as_deref(), Some("images"));
        assert_eq!(list_folder("<image>./media/images/x.png</image>").as_deref(), Some("media/images"));
        assert_eq!(list_folder("<image>./x.png</image>"), None, "beside the games");
        assert_eq!(list_folder("<image>../x/y.png</image><image>./covers/y.png</image>").as_deref(), Some("covers"));
        assert_eq!(list_folder("<gameList></gameList>"), None);
    }

    #[test]
    fn a_game_list_names_the_cover() {
        let list = "<?xml version=\"1.0\"?>\n<gameList>\n\t<game>\n\t\t<path>./Sonic CD (USA).chd</path>\n\t\t<name>Sonic CD</name>\n\t\t<image>./images/old.png</image>\n\t</game>\n\t<gameList-x/>\n</gameList>\n";
        let new = with_image(list, "./sonic cd (usa).chd", "./.media/Sonic CD (USA).png").unwrap();
        assert!(new.contains("<image>./.media/Sonic CD (USA).png</image>"));
        assert!(!new.contains("old.png"));
        assert!(new.contains("<name>Sonic CD</name>"));
        // A game with no entry gets one
        let new = with_image(list, "./Rock & Roll.zip", "./.media/Rock & Roll.png").unwrap();
        assert!(new.contains("<path>./Rock &amp; Roll.zip</path>\n\t\t<image>./.media/Rock &amp; Roll.png</image>"));
        assert!(new.ends_with("</game>\n</gameList>\n"));
        // An entry with no <image> gets one
        let list = "<gameList><game><path>./a.zip</path></game></gameList>";
        assert_eq!(
            with_image(list, "./a.zip", "./.media/a.png").unwrap(),
            "<gameList><game><path>./a.zip</path>\t<image>./.media/a.png</image>\n\t</game></gameList>"
        );
        assert_eq!(with_image("not a list", "./a.zip", "./.media/a.png"), None);
    }

    #[test]
    fn a_cover_goes_beside_its_game_named_as_it() {
        let dir = std::env::temp_dir().join(format!("zyperos-art-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let volume = dir.join("card");
        let cache = dir.join("cache");
        // The collection's list and the picture already in the cache, so
        // nothing is fetched
        std::fs::create_dir_all(cache.join("art").join("NEC_-_PC_Engine_CD_-_TurboGrafx-CD").join("Named_Boxarts")).unwrap();
        std::fs::create_dir_all(cache.join("art")).unwrap();
        std::fs::write(cache.join("art").join("NEC_-_PC_Engine_-_TurboGrafx_16-names.json"), "[]").unwrap();
        std::fs::write(
            cache.join("art").join("NEC_-_PC_Engine_CD_-_TurboGrafx-CD-names.json"),
            r#"["Akumajou Dracula X - Chi no Rondo (Japan)"]"#,
        )
        .unwrap();
        std::fs::write(
            cache.join("art").join("NEC_-_PC_Engine_CD_-_TurboGrafx-CD").join("Named_Boxarts").join("Akumajou Dracula X - Chi no Rondo (Japan).png"),
            b"\x89PNG picture",
        )
        .unwrap();
        let shelf = volume.join("Roms").join("TurboGrafx-16");
        std::fs::create_dir_all(&shelf).unwrap();
        std::fs::write(shelf.join("gamelist.xml"), "<gameList>\n</gameList>\n").unwrap();
        let copy = |dir: &Path, name: &str, from: &Path| std::fs::copy(from, dir.join(name)).map(|_| ()).map_err(|e| e.to_string());
        let rel = ["Akumajou Dracula X - Chi no Rondo (Japan).hive".to_string()];
        let got = cover(&volume, "TurboGrafx-16", &rel, "Akumajou Dracula X - Chi no Rondo (Japan)", &cache, &copy).unwrap();
        assert_eq!(got, Cover::Put("./.media/Akumajou Dracula X - Chi no Rondo (Japan).png".into()));
        assert_eq!(
            std::fs::read(shelf.join(".media").join("Akumajou Dracula X - Chi no Rondo (Japan).png")).unwrap(),
            b"\x89PNG picture"
        );
        let list = std::fs::read_to_string(shelf.join("gamelist.xml")).unwrap();
        assert!(list.contains("<path>./Akumajou Dracula X - Chi no Rondo (Japan).hive</path>"));
        assert!(list.contains("<image>./.media/Akumajou Dracula X - Chi no Rondo (Japan).png</image>"));
        // A shelf whose list keeps its pictures in images/: there
        let sat = volume.join("Roms").join("Saturn");
        std::fs::create_dir_all(&sat).unwrap();
        std::fs::write(sat.join("gamelist.xml"), "<gameList><game><path>./a.chd</path><image>./images/a.png</image></game></gameList>").unwrap();
        let pic = cache.join("art").join("NEC_-_PC_Engine_CD_-_TurboGrafx-CD").join("Named_Boxarts").join("Akumajou Dracula X - Chi no Rondo (Japan).png");
        let got = place(&volume, "Saturn", &["Nights (USA).hive".into()], &pic, &copy, false).unwrap();
        assert_eq!(got, Cover::Put("./images/Nights (USA).png".into()));
        assert!(sat.join("images").join("Nights (USA).png").is_file());
        assert!(std::fs::read_to_string(sat.join("gamelist.xml")).unwrap().contains("<path>./Nights (USA).hive</path>\n\t\t<image>./images/Nights (USA).png</image>"));
        // Asked again: it has one now
        assert_eq!(cover(&volume, "TurboGrafx-16", &rel, "Akumajou Dracula X - Chi no Rondo (Japan)", &cache, &copy).unwrap(), Cover::Had);
        assert_eq!(cover(&volume, "PICO-8", &["a.p8.png".into()], "a", &cache, &copy).unwrap(), Cover::NoCollection);
        // A download (the page's): kept, then put over the one it had only
        // when told to replace it
        let got = fetch_cover(&cache, "TurboGrafx-16", "Akumajou Dracula X - Chi no Rondo (Japan)").unwrap().unwrap();
        assert_eq!(got, cache.join("art").join("NEC_-_PC_Engine_CD_-_TurboGrafx-CD").join("Named_Boxarts").join("Akumajou Dracula X - Chi no Rondo (Japan).png"));
        assert_eq!(fetch_cover(&cache, "PICO-8", "a").unwrap(), None);
        let nights = sat.join("images").join("Nights (USA).png");
        std::fs::write(&nights, b"old").unwrap();
        assert_eq!(place(&volume, "Saturn", &["Nights (USA).hive".into()], &got, &copy, false).unwrap(), Cover::Had);
        assert_eq!(std::fs::read(&nights).unwrap(), b"old");
        assert_eq!(place(&volume, "Saturn", &["Nights (USA).hive".into()], &got, &copy, true).unwrap(), Cover::Put("./images/Nights (USA).png".into()));
        assert_eq!(std::fs::read(&nights).unwrap(), b"\x89PNG picture");
        assert!(kept_bytes(&cache) >= 13);
        forget_kept(&cache).unwrap();
        assert_eq!(kept_bytes(&cache), 0);
        forget_kept(&cache).unwrap();
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// A .hive given its pictures from GitHub for real, as Beehive's packs
    /// have them: `cargo test -- --ignored live_pictures_in_a_hive`
    #[test]
    #[ignore]
    fn live_pictures_in_a_hive() {
        let dir = std::env::temp_dir().join(format!("zyperos-art-hive-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        beehive::testpack::generate(&dir.join("src")).unwrap();
        let msu = dir.join("src").join(format!("{}.msu", beehive::testpack::BASE_NAME));
        let game = beehive::game::Game::open(&msu).unwrap();
        let hive = dir.join("Chrono Trigger (USA).hive");
        let opts = beehive::pack::PackOptions {
            preset: beehive::pack::Preset::Smallest,
            audio: None,
            data: beehive::manifest::DataCodec::ZstdSeekable,
            zstd_level: 3,
            title: None,
        };
        game.make(&hive, beehive::pack::OutputFormat::Hive, &opts, &|_| {}, &std::sync::atomic::AtomicBool::new(false)).unwrap();
        let boxart = into_hive(&hive, "SNES", "Chrono Trigger (USA)", &dir.join("cache")).unwrap().unwrap();
        assert!(std::fs::read(&boxart).unwrap().starts_with(b"\x89PNG"));
        let m = beehive::hive::manifest(&hive).unwrap();
        let kinds: Vec<_> = m.media.files().map(|(k, _)| k).collect();
        assert!(kinds.contains(&beehive::manifest::MediaKind::Boxart), "{kinds:?}");
        assert_eq!(m.media.name.as_deref(), Some("Chrono Trigger (USA)"));
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// Fetches from GitHub for real: `cargo test -- --ignored live_box_art`
    #[test]
    #[ignore]
    fn live_box_art() {
        let dir = std::env::temp_dir().join(format!("zyperos-art-live-{}", std::process::id()));
        let names = index(&dir, "NEC - PC Engine CD - TurboGrafx-CD").unwrap();
        assert!(names.len() > 100, "{}", names.len());
        let best = best_match(&names, "Akumajou Dracula X - Chi no Rondo (Japan)").unwrap();
        let pic = picture(&dir, "NEC - PC Engine CD - TurboGrafx-CD", Kind::Boxart, &best).unwrap();
        assert!(std::fs::read(&pic).unwrap().starts_with(b"\x89PNG"));
        let _ = std::fs::remove_dir_all(&dir);
    }
}
