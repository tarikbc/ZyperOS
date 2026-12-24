// EmulationStation's game lists and media beside the player's games, onto
// the card: each system folder's gamelist.xml (names, details, favorites,
// and where its covers and videos are) and the covers and video snaps it
// names, so ZyperOS shows them at its first start without scraping on the
// handheld. ZyperOS reads them as ES writes them (src/esmedia.c, guide.md's
// "What ZyperOS reads"): a cover from <thumbnail>, <image> or <marquee>, else
// by the game's name in images/, media/box2dfront/, media/images/, boxart/,
// downloaded_images/, media/marquees/, media/wheel/; a video from <video>,
// else videos/, media/videos/, downloaded_videos/. Here they are found the
// same way, and only those: manuals and screenshots stay behind, as ZyperOS
// shows neither.
//
// On the card, a game's entry goes into its shelf's gamelist.xml with its
// <path> as the game is there (a game compressed to a .chd or .hive has its
// new name), merged field by field into an entry the card has already for
// it; its media keep their paths from the list's folder, into the shelf's.

use std::collections::HashMap;
use std::path::{Path, PathBuf};

/// A gamelist.xml larger than this is not read, as src/esmedia.c's
/// ES_LIST_MAX: some fifty thousand games with their synopses
const LIST_MAX: u64 = 64 * 1024 * 1024;

/// Covers by a game's name in the media folders, in src/esmedia.c's order
const COVER_NAMES: [(&str, &str); 16] = [
    ("images", "-thumb.png"), ("images", "-thumb.jpg"), ("images", "-image.png"), ("images", "-image.jpg"),
    ("images", ".png"), ("images", ".jpg"), ("media/box2dfront", ".png"), ("media/box2dfront", ".jpg"),
    ("media/images", ".png"), ("media/images", ".jpg"), ("boxart", ".png"), ("boxart", ".jpg"),
    ("downloaded_images", ".png"), ("downloaded_images", ".jpg"), ("images", "-marquee.png"), ("media/marquees", ".png"),
];
const VIDEO_NAMES: [(&str, &str); 4] = [
    ("videos", "-video.mp4"), ("videos", ".mp4"), ("media/videos", ".mp4"), ("downloaded_videos", ".mp4"),
];

/// An entry's tags that name a cover ZyperOS shows, and its video's
const COVER_TAGS: [&str; 3] = ["thumbnail", "image", "marquee"];
const VIDEO_TAG: &str = "video";
/// An entry's tags naming files that stay behind (ZyperOS shows none of
/// them): dropped from the entry on the card, so it names nothing missing
const DROPPED_TAGS: [&str; 12] = [
    "manual", "screenshot", "titleshot", "fanart", "boxback", "map", "bezel", "cartridge", "mix", "wheel", "magazine", "thumb",
];

/// A game list read: its folder and its entries, and the covers and videos
/// its entries name, once the look has found them (`named`)
#[derive(Clone, Debug)]
pub struct List {
    pub dir: PathBuf,
    pub entries: Vec<Entry>,
    pub named: Option<Named>,
}

/// The covers and videos a list's entries name that are there, each once,
/// its size and whether it is a video; `covers`, `videos`: which were looked
/// for
#[derive(Clone, Debug, Default)]
pub struct Named {
    pub files: Vec<(PathBuf, u64, bool)>,
    pub covers: bool,
    pub videos: bool,
}

/// One <game> of a list: its <game ...> tag's attributes, and its fields in
/// order, as written (escaped)
#[derive(Clone, Debug, PartialEq)]
pub struct Entry {
    pub attrs: String,
    pub fields: Vec<(String, String)>,
}

impl Entry {
    pub fn field(&self, tag: &str) -> Option<&str> {
        self.fields.iter().find(|(t, _)| t == tag).map(|(_, v)| v.as_str())
    }
    fn set(&mut self, tag: &str, value: String) {
        match self.fields.iter_mut().find(|(t, _)| t == tag) {
            Some(f) => f.1 = value,
            None => self.fields.push((tag.to_string(), value)),
        }
    }
    fn drop_tag(&mut self, tag: &str) {
        self.fields.retain(|(t, _)| t != tag);
    }
    fn write(&self, out: &mut String) {
        out.push_str("\t<game");
        out.push_str(&self.attrs);
        out.push_str(">\n");
        for (t, v) in &self.fields {
            out.push_str(&format!("\t\t<{t}>{v}</{t}>\n"));
        }
        out.push_str("\t</game>\n");
    }
}

/// A game's details in a list, as the handheld reads them (esmedia.c,
/// details_of): `name` its file's stem, whose own name in the list is no
/// title of its own; the year from any date ES writes, 1970 none; the
/// rating out of 20
#[derive(serde::Serialize, Debug, Default, PartialEq)]
pub struct EsDetails {
    pub title: String,
    pub synopsis: String,
    pub year: String,
    pub genres: String,
    pub players: String,
    pub developer: String,
    pub publisher: String,
    pub score: Option<u32>,
}

pub fn details(e: &Entry, name: &str) -> Option<EsDetails> {
    let f = |tag: &str| e.field(tag).map(|v| unescape(v).trim_matches([' ', '\t', '\n', '\r']).to_string()).unwrap_or_default();
    let title = f("name");
    let date = f("releasedate");
    let year = if date.len() >= 4 && date.bytes().take(4).all(|b| b.is_ascii_digit()) && &date[..4] != "1970" { date[..4].to_string() } else { String::new() };
    let score = f("rating").parse::<f64>().ok().filter(|r| *r > 0.0 && *r <= 1.0).map(|r| (r * 20.0 + 0.5) as u32);
    let d = EsDetails {
        title: if title != name { crate::cardrn::title_text(&title) } else { String::new() },
        synopsis: f("desc"),
        year,
        genres: f("genre"),
        players: f("players"),
        developer: f("developer"),
        publisher: f("publisher"),
        score,
    };
    (d != EsDetails::default()).then_some(d)
}

fn unescape(s: &str) -> String {
    s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&")
}

fn escape(s: &str) -> String {
    s.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;")
}

/// The <game> entries of a list's text: None for text with no <gameList>
pub fn parse(text: &str) -> Option<Vec<Entry>> {
    text.find("<gameList")?;
    let mut out = Vec::new();
    let mut from = 0;
    while let Some(i) = text[from..].find("<game").map(|i| from + i) {
        let open_end = match text[i..].find('>') { Some(e) => i + e, None => break };
        let after = text.as_bytes().get(i + 5).copied();
        if !matches!(after, Some(b'>') | Some(b' ') | Some(b'\t') | Some(b'\n') | Some(b'\r') | Some(b'/')) {
            from = i + 5;
            continue;
        }
        if text[..open_end].ends_with('/') {
            from = open_end + 1;
            continue;
        }
        let attrs = text[i + 5..open_end].to_string();
        let Some(close) = text[open_end..].find("</game>").map(|e| open_end + e) else { break };
        out.push(Entry { attrs, fields: fields(&text[open_end + 1..close]) });
        from = close + 7;
    }
    Some(out)
}

/// An entry's fields: each <tag>text</tag> in it, a tag with none left out
fn fields(body: &str) -> Vec<(String, String)> {
    let mut out = Vec::new();
    let mut at = 0;
    while let Some(lt) = body[at..].find('<').map(|i| at + i) {
        let Some(gt) = body[lt..].find('>').map(|i| lt + i) else { break };
        let head = &body[lt + 1..gt];
        if head.starts_with('/') || head.starts_with('!') || head.starts_with('?') || head.ends_with('/') {
            at = gt + 1;
            continue;
        }
        let name = head.split_whitespace().next().unwrap_or("").to_string();
        let end = format!("</{name}>");
        match body[gt + 1..].find(&end) {
            Some(e) => {
                let value = body[gt + 1..gt + 1 + e].trim().to_string();
                if !name.is_empty() && !value.is_empty() {
                    out.push((name, value));
                }
                at = gt + 1 + e + end.len();
            }
            None => at = gt + 1,
        }
    }
    out
}

/// The list at `path`, read: None for one too big, unreadable or no list
pub fn read(path: &Path) -> Option<List> {
    if std::fs::metadata(path).ok()?.len() > LIST_MAX {
        return None;
    }
    let bytes = std::fs::read(path).ok()?;
    let text = String::from_utf8_lossy(&bytes);
    Some(List { dir: path.parent()?.to_path_buf(), entries: parse(&text)?, named: None })
}

/// A path as an entry names it ("./images/x.png", or a whole path from the
/// computer ES ran on), as a file under the list's folder: a whole path by
/// its end, as much of it as is there. None for one outside the folder, one
/// not there, or one in a folder that stays behind
fn resolve(dir: &Path, named: &str) -> Option<PathBuf> {
    let named = unescape(named);
    let parts: Vec<&str> = named.split(['/', '\\']).filter(|p| !p.is_empty() && *p != ".").collect();
    if parts.contains(&"..") || parts.is_empty() {
        return None;
    }
    let whole = named.starts_with('/') || named.starts_with('~') || named.get(1..2) == Some(":");
    let found = if whole {
        // its last two parts first (images/x.png), then more of it
        (2..=parts.len().min(4)).map(|k| parts[parts.len() - k..].iter().fold(dir.to_path_buf(), |p, n| p.join(n)))
            .find(|p| crate::shareindex::is_file(p))?
    } else {
        let p = parts.iter().fold(dir.to_path_buf(), |p, n| p.join(n));
        if !crate::shareindex::is_file(&p) {
            return None;
        }
        p
    };
    let rel = found.strip_prefix(dir).ok()?;
    let first = rel.components().next()?.as_os_str().to_string_lossy().to_lowercase();
    if ["manuals", "manual", "screenshots", "screenshot"].contains(&first.as_str()) {
        return None;
    }
    Some(found)
}

/// A game's media in a list: its entry, and its covers and videos, each with
/// its bytes
#[derive(Clone, Debug, Default)]
pub struct GameMedia {
    pub list: usize,
    pub entry: Option<usize>,
    pub covers: Vec<(PathBuf, u64)>,
    pub videos: Vec<(PathBuf, u64)>,
}

impl GameMedia {
    pub fn cover_bytes(&self) -> u64 { self.covers.iter().map(|c| c.1).sum() }
    pub fn video_bytes(&self) -> u64 { self.videos.iter().map(|c| c.1).sum() }
}

fn bytes(p: &Path) -> u64 {
    crate::shareindex::size(p)
}

/// Game `rels` (its main files' paths from the list's folder, any of which
/// its entry may name) in list `li`: its entry by <path> (any case, a whole
/// path by its end, as src/esmedia.c matches), its covers and video from the
/// entry, else by the name of its first file in the media folders. Covers
/// and videos only when asked for: one not wanted is never looked at
pub fn find(list: &List, li: usize, rels: &[Vec<String>], covers: bool, videos: bool) -> GameMedia {
    find_by(list, &ByPath::of(list), li, rels, covers, videos)
}

/// A list's entries by the file their <path> ends in, lower case, each with
/// that whole path: for a look, which finds every game of a list in it
pub struct ByPath(HashMap<String, Vec<(usize, String)>>);

impl ByPath {
    pub fn of(list: &List) -> ByPath {
        let mut by: HashMap<String, Vec<(usize, String)>> = HashMap::new();
        for (i, e) in list.entries.iter().enumerate() {
            let Some(p) = e.field("path") else { continue };
            let p = unescape(p).replace('\\', "/").to_lowercase();
            let p = p.trim_start_matches("./");
            by.entry(p.rsplit('/').next().unwrap_or(p).to_string()).or_default().push((i, p.to_string()));
        }
        ByPath(by)
    }

    /// The first entry for any of `want`, whole or by its path's end
    fn entry(&self, want: &[String]) -> Option<usize> {
        want.iter().filter_map(|w| {
            let same = self.0.get(w.rsplit('/').next().unwrap_or(w))?;
            same.iter().find(|(_, p)| p == w || p.ends_with(&format!("/{w}"))).map(|(i, _)| *i)
        }).min()
    }
}

/// find, in a list whose entries are laid out by their paths already
pub fn find_by(list: &List, by: &ByPath, li: usize, rels: &[Vec<String>], covers: bool, videos: bool) -> GameMedia {
    let want: Vec<String> = rels.iter().map(|r| r.join("/").to_lowercase()).collect();
    let entry = by.entry(&want);
    let mut m = GameMedia { list: li, entry, ..Default::default() };
    let add = |v: &mut Vec<(PathBuf, u64)>, p: PathBuf| {
        if !v.iter().any(|(q, _)| *q == p) {
            let n = bytes(&p);
            v.push((p, n));
        }
    };
    if let Some(e) = entry.map(|i| &list.entries[i]) {
        for t in COVER_TAGS.iter().filter(|_| covers) {
            if let Some(p) = e.field(t).and_then(|v| resolve(&list.dir, v)) {
                add(&mut m.covers, p);
            }
        }
        if let Some(p) = e.field(VIDEO_TAG).filter(|_| videos).and_then(|v| resolve(&list.dir, v)) {
            add(&mut m.videos, p);
        }
    }
    let stem = rels.first().and_then(|r| r.last()).map(|n| match n.rsplit_once('.') { Some((s, _)) => s.to_string(), None => n.clone() });
    if let Some(stem) = stem {
        if covers && m.covers.is_empty() {
            if let Some(p) = COVER_NAMES.iter().map(|(d, s)| list.dir.join(d).join(format!("{stem}{s}"))).find(|p| crate::shareindex::is_file(p)) {
                add(&mut m.covers, p);
            }
        }
        if videos && m.videos.is_empty() {
            if let Some(p) = VIDEO_NAMES.iter().map(|(d, s)| list.dir.join(d).join(format!("{stem}{s}"))).find(|p| crate::shareindex::is_file(p)) {
                add(&mut m.videos, p);
            }
        }
    }
    m
}

/// Every cover and video a list's entries name that is there: each once,
/// its size, and whether it is a video, only of the kinds asked for. The
/// look's (`List::named`) when it found those kinds; else looked for now
pub fn named(list: &List, covers: bool, videos: bool) -> Vec<(PathBuf, u64, bool)> {
    let found = match &list.named {
        Some(n) if (n.covers || !covers) && (n.videos || !videos) => std::borrow::Cow::Borrowed(n),
        _ => std::borrow::Cow::Owned(look_named(list, covers, videos)),
    };
    found.files.iter().filter(|f| if f.2 { videos } else { covers }).cloned().collect()
}

/// The covers and videos of the games of list `li` (`media`, each game's),
/// each once: what the list brings when all its games go
pub fn of_games(li: usize, media: &[Option<GameMedia>], covers: bool, videos: bool) -> Named {
    let mut files: Vec<(PathBuf, u64, bool)> = media.iter().flatten().filter(|m| m.list == li)
        .flat_map(|m| m.covers.iter().map(|c| (c.0.clone(), c.1, false)).chain(m.videos.iter().map(|v| (v.0.clone(), v.1, true)))).collect();
    files.sort();
    files.dedup();
    Named { files, covers, videos }
}

/// Which files of a list's media folders are its games': `media`, their
/// paths from the list's folder, and `games`, its games' files' paths; the
/// same way as a look finds them (`find_by`): those the entry of a game that
/// is there names, else one named for the game
pub fn games_files(entries: &[Entry], games: &[String], media: &[String]) -> std::collections::HashSet<String> {
    let low = |s: &str| s.replace('\\', "/").trim_start_matches("./").to_lowercase();
    let there: HashMap<String, &String> = media.iter().map(|m| (low(m), m)).collect();
    // (a path as an entry has it, or a whole one from another computer by its end)
    let at = |v: &str| {
        let v = low(&unescape(v));
        there.get(&v).copied().or_else(|| {
            let parts: Vec<&str> = v.split('/').filter(|p| !p.is_empty()).collect();
            (2..=parts.len().min(4)).find_map(|k| there.get(&parts[parts.len() - k..].join("/")).copied())
        })
    };
    // (a game's entry can name its folder)
    let mut by: HashMap<String, usize> = HashMap::new();
    for (i, e) in entries.iter().enumerate() {
        if let Some(p) = e.field("path") {
            by.entry(low(&unescape(p))).or_insert(i);
        }
    }
    let mut out = std::collections::HashSet::new();
    for g in games {
        let g = low(g);
        let entry = std::iter::successors(Some(g.as_str()), |p| p.rsplit_once('/').map(|(d, _)| d)).find_map(|p| by.get(p)).map(|i| &entries[*i]);
        let named = |tag: &str| entry.and_then(|e| e.field(tag)).and_then(at);
        let mut covers: Vec<&String> = COVER_TAGS.iter().filter_map(|t| named(t)).collect();
        let mut video = named(VIDEO_TAG);
        let file = g.rsplit('/').next().unwrap_or(&g);
        let stem = file.rsplit_once('.').map_or(file, |(s, _)| s);
        let by_name = |names: &[(&str, &str)]| names.iter().find_map(|(d, s)| there.get(&format!("{d}/{stem}{s}")).copied());
        if covers.is_empty() {
            covers.extend(by_name(&COVER_NAMES));
        }
        video = video.or_else(|| by_name(&VIDEO_NAMES));
        out.extend(covers.into_iter().chain(video).cloned());
    }
    out
}

/// The covers and videos (those asked for) a list's entries name that are
/// there: for a list no look found the files of
pub fn look_named(list: &List, covers: bool, videos: bool) -> Named {
    let mut files: Vec<(PathBuf, u64, bool)> = Vec::new();
    let mut seen = std::collections::HashSet::new();
    for e in &list.entries {
        let tags = COVER_TAGS.iter().filter(|_| covers).map(|t| (*t, false)).chain(std::iter::once((VIDEO_TAG, true)).filter(|_| videos));
        for (tag, video) in tags {
            if let Some(p) = e.field(tag).and_then(|v| resolve(&list.dir, v)) {
                if seen.insert(p.clone()) {
                    let n = bytes(&p);
                    files.push((p, n, video));
                }
            }
        }
    }
    files.sort();
    Named { files, covers, videos }
}

/// What goes onto one shelf from one list: the games added (their entries,
/// each as its launch file on the card is named)
pub struct ShelfMedia<'a> {
    pub list: &'a List,
    pub folder: &'static str,
    /// Each game: its entry in the list, if any, and its launch file's path
    /// on the shelf
    pub games: Vec<(Option<usize>, Vec<String>)>,
    /// Every entry of the list, its games all added (a whole folder)
    pub whole: bool,
}

/// What to bring: details (names, synopses and the rest), covers, videos
#[derive(Clone, Copy, Debug, serde::Deserialize, Default)]
pub struct Bring {
    pub details: bool,
    pub covers: bool,
    pub videos: bool,
    /// Box art made smaller on the way (shrink.rs), None to copy it as it is
    #[serde(default, rename = "coverLevel")]
    pub cover_level: Option<crate::shrink::CoverLevel>,
    /// Videos made smaller on the way, None to copy them as they are
    #[serde(default, rename = "videoLevel")]
    pub video_level: Option<crate::shrink::VideoLevel>,
    /// Box art downloaded (art.rs) for every game copied that has none found
    /// beside it nor on the card, as compressed games always get theirs:
    /// Basic's "Download missing box art"
    #[serde(default, rename = "downloadArt")]
    pub download_art: bool,
}

#[derive(Default, Debug, Clone, PartialEq, serde::Serialize)]
pub struct Brought {
    pub entries: usize,
    pub covers: usize,
    pub videos: usize,
    pub failed: Vec<(String, String)>,
    /// Pictures and videos that couldn't be made smaller, so copied as they
    /// were: each, and why
    #[serde(rename = "asTheyWere")]
    pub as_they_were: Vec<(String, String)>,
    /// What the media made smaller were, and what went
    #[serde(rename = "bytesBefore")]
    pub bytes_before: u64,
    #[serde(rename = "bytesAfter")]
    pub bytes_after: u64,
}

/// One list's media `files` and entries onto shelf `s.folder` of the card
/// at `volume`, all at once, as a send does them in turn: each picture and
/// video (send_file), then the entries merged into the shelf's
/// gamelist.xml (write_entries)
#[cfg(test)]
#[allow(clippy::too_many_arguments)]
pub fn bring(
    volume: &Path,
    s: &ShelfMedia,
    files: &[(PathBuf, bool)],
    want: Bring,
    put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>,
    make: &dyn Fn(&Path, bool) -> Result<PathBuf, String>,
    each: &dyn Fn(usize, usize),
    cancelled: &dyn Fn() -> bool,
    out: &mut Brought,
) -> Result<(), String> {
    let mut placed: HashMap<PathBuf, String> = HashMap::new();
    let wanted: Vec<&(PathBuf, bool)> = files.iter().filter(|(_, v)| wanted(want, *v)).collect();
    for (k, (p, video)) in wanted.iter().map(|m| (&m.0, &m.1)).enumerate() {
        if cancelled() {
            return Ok(());
        }
        each(k, wanted.len());
        if let Some(to) = send_file(volume, s.list, s.folder, p, *video, want, put, make, out) {
            placed.insert(p.clone(), to);
        }
    }
    if cancelled() {
        return Ok(());
    }
    write_entries(volume, s, want, &placed, out)
}

/// Whether a picture (or with `video`, a video) is wanted
pub fn wanted(want: Bring, video: bool) -> bool {
    if video { want.videos } else { want.covers }
}

/// One picture or video `p` of `list` onto shelf `folder` of the card at
/// `volume`, through `put` (read back and compared; `make` may give a
/// smaller copy to send in its place), into the same path from the shelf as
/// from the list's folder; a JPEG cover named .png, as `make` makes it a
/// PNG (shrink.rs: ZyperOS draws PNG covers). Returns that path as an
/// entry names it ("./media/…"); None when it isn't wanted, or couldn't go
/// (said in `out`)
#[allow(clippy::too_many_arguments)]
pub fn send_file(
    volume: &Path,
    list: &List,
    folder: &str,
    p: &Path,
    video: bool,
    want: Bring,
    put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>,
    make: &dyn Fn(&Path, bool) -> Result<PathBuf, String>,
    out: &mut Brought,
) -> Option<String> {
    if !wanted(want, video) {
        return None;
    }
    let (dir, name, entry) = match target(volume, list, folder, p, video)? {
        Ok(t) => t,
        Err(e) => {
            out.failed.push((p.display().to_string(), e));
            return None;
        }
    };
    let sent = make(p, video).and_then(|from| {
        std::fs::create_dir_all(&dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
        put(&dir, &name, &from)
    });
    match sent {
        Ok(()) => {
            if video { out.videos += 1 } else { out.covers += 1 }
            Some(entry)
        }
        Err(e) => {
            out.failed.push((p.display().to_string(), e));
            None
        }
    }
}

/// Covers and videos go onto the card in batches of at most this many
/// files and bytes (main.rs): one flush of the card for each batch, where
/// each file had one; read ahead one batch, so at most two in memory; and
/// a batch is what a stop or a card taken out mid-way leaves unfinished
pub const BATCH_FILES: usize = 64;
pub const BATCH_BYTES: u64 = 32 << 20;

/// A cover or video read and ready to go onto the card: the folder it goes
/// in, its name, its path as an entry names it, and its bytes
pub struct Ready {
    pub dir: PathBuf,
    pub name: String,
    pub entry: String,
    pub bytes: Vec<u8>,
}

/// Where cover or video `p` of `list` goes on shelf `folder`: into the
/// same path from the shelf as from the list's folder, a JPEG cover named
/// .png (as `make` makes it one): its folder, name and path as an entry
/// names it. None when it isn't in the list's folder
fn target(volume: &Path, list: &List, folder: &str, p: &Path, video: bool) -> Option<Result<(PathBuf, String, String), String>> {
    let shelf = volume.join("Roms").join(folder);
    let rel = p.strip_prefix(&list.dir).ok()?;
    let mut parts: Vec<String> = rel.components().map(|c| c.as_os_str().to_string_lossy().into_owned()).collect();
    if !video && crate::shrink::is_jpeg(p) {
        let last = parts.last_mut()?;
        let stem = last.rsplit_once('.').map(|(a, _)| a.to_string())?;
        *last = stem + ".png";
    }
    let (name, dirs) = parts.split_last()?;
    if !parts.iter().all(|n| crate::games::card_name(n)) {
        return Some(Err("has a name the card cannot take".into()));
    }
    let dir = dirs.iter().fold(shelf, |d, n| d.join(n));
    Some(Ok((dir, name.clone(), format!("./{}", parts.join("/")))))
}

/// The covers and videos `files` (`list`'s, for shelf `folder`) one for
/// each file they make on the card: two that would take the same name there
/// (a JPEG cover and a PNG one of the same name, as `target` names a JPEG
/// .png; or names apart only in case, which the card doesn't tell apart)
/// can't both go. The PNG one, or else the first, goes; each other one is
/// returned with the one put in its place, for its entry to name
pub fn one_each(volume: &Path, list: &List, folder: &str, files: Vec<(PathBuf, bool)>) -> (Vec<(PathBuf, bool)>, Vec<(PathBuf, PathBuf)>) {
    let mut at: HashMap<String, usize> = HashMap::new();
    let mut out: Vec<(PathBuf, bool)> = Vec::new();
    let mut instead = Vec::new();
    for (p, video) in files {
        let key = match target(volume, list, folder, &p, video) {
            Some(Ok((dir, name, _))) => dir.join(name).to_string_lossy().to_lowercase(),
            _ => {
                out.push((p, video));
                continue;
            }
        };
        match at.get(&key) {
            None => {
                at.insert(key, out.len());
                out.push((p, video));
            }
            Some(&i) => {
                // (a PNG one goes as it is, rather than a JPEG one made into a PNG)
                if !video && crate::shrink::is_jpeg(&out[i].0) && !crate::shrink::is_jpeg(&p) {
                    instead.push((std::mem::replace(&mut out[i].0, p.clone()), p));
                } else {
                    instead.push((p, out[i].0.clone()));
                }
            }
        }
    }
    // (one put in the place of one that was itself put in another's place: the last)
    for k in 0..instead.len() {
        while let Some(j) = instead.iter().position(|(a, _)| *a == instead[k].1) {
            if j == k { break; }
            instead[k].1 = instead[j].1.clone();
        }
    }
    (out, instead)
}

/// Cover or video `p` made (`make`, as send_file) and read, ready for the
/// card; None when it isn't in the list's folder
pub fn ready(volume: &Path, list: &List, folder: &str, p: &Path, video: bool, make: &(dyn Fn(&Path, bool) -> Result<PathBuf, String> + Sync)) -> Option<Result<Ready, String>> {
    let to = target(volume, list, folder, p, video)?;
    Some(to.and_then(|(dir, name, entry)| {
        let from = make(p, video)?;
        let bytes = std::fs::read(&from).map_err(|e| format!("Reading {}: {e}", from.display()))?;
        Ok(Ready { dir, name, entry, bytes })
    }))
}

/// The entries of the games `s.games` (and with `s.whole` every entry of
/// the list) merged into shelf `s.folder`'s gamelist.xml: each game's as it
/// is on the card, its media named where `placed` put them (a list's path
/// to each, by its file on this computer)
pub fn write_entries(volume: &Path, s: &ShelfMedia, want: Bring, placed: &HashMap<PathBuf, String>, out: &mut Brought)
    -> Result<(), String> {
    let shelf = volume.join("Roms").join(s.folder);
    // The entries: each game's as it is on the card
    let mut entries = Vec::new();
    let mut named: Vec<Option<usize>> = s.games.iter().map(|g| g.0).collect();
    if s.whole {
        // a whole folder: its other entries too, as they are
        for i in 0..s.list.entries.len() {
            if !named.contains(&Some(i)) {
                named.push(Some(i));
            }
        }
    }
    for (k, idx) in named.iter().enumerate() {
        let launch = s.games.get(k).map(|g| &g.1);
        let mut e = match idx {
            Some(i) => s.list.entries[*i].clone(),
            None => Entry { attrs: String::new(), fields: Vec::new() },
        };
        if let Some(l) = launch {
            e.set("path", escape(&format!("./{}", l.join("/"))));
        }
        for t in COVER_TAGS.iter().chain(std::iter::once(&VIDEO_TAG)) {
            let to = e.field(t).and_then(|v| resolve(&s.list.dir, v)).and_then(|p| placed.get(&p).cloned());
            match to {
                Some(to) => e.set(t, escape(&to)),
                None => e.drop_tag(t),
            }
        }
        // a game with no entry, or no media named in it: its media found by
        // name, named in its entry
        if idx.is_none() || (e.field("image").is_none() && e.field("thumbnail").is_none() && e.field("video").is_none()) {
            if let Some(l) = launch {
                let stem = l.last().map(|n| n.rsplit_once('.').map(|(a, _)| a.to_string()).unwrap_or(n.clone())).unwrap_or_default();
                for (p, to) in placed {
                    let file = p.file_name().map(|f| f.to_string_lossy().to_lowercase()).unwrap_or_default();
                    if !file.starts_with(&stem.to_lowercase()) {
                        continue;
                    }
                    let tag = if file.ends_with(".mp4") { "video" } else { "image" };
                    if e.field(tag).is_none() {
                        e.set(tag, escape(to));
                    }
                }
            }
        }
        for t in DROPPED_TAGS {
            e.drop_tag(t);
        }
        if !want.details {
            e.fields.retain(|(t, _)| t == "path" || COVER_TAGS.contains(&t.as_str()) || t == VIDEO_TAG);
            e.attrs.clear();
        }
        if e.fields.len() > 1 {
            entries.push(e);
        }
    }
    if entries.is_empty() {
        return Ok(());
    }
    std::fs::create_dir_all(&shelf).map_err(|e| format!("Making {}: {e}", shelf.display()))?;
    let list = shelf.join("gamelist.xml");
    let had = if list.is_file() {
        Some(std::fs::read_to_string(&list).map_err(|e| format!("Reading {}: {e}", list.display()))?)
    } else {
        None
    };
    let text = merge(had.as_deref(), &entries).ok_or_else(|| format!("{} is not a game list this can read", list.display()))?;
    let part = shelf.join(".gamelist.xml.part");
    std::fs::write(&part, text).map_err(|e| format!("Writing {}: {e}", list.display()))?;
    std::fs::rename(&part, &list).map_err(|e| format!("Writing {}: {e}", list.display()))?;
    out.entries += entries.len();
    Ok(())
}

/// The card's list (`had`, None for none yet) with `new` merged in: an entry
/// for the same <path> (any case) takes each of the new one's fields and
/// keeps its own others; the rest added at its end. None for a list on the
/// card that isn't one
pub fn merge(had: Option<&str>, new: &[Entry]) -> Option<String> {
    let mut entries = match had { Some(t) => parse(t)?, None => Vec::new() };
    let key = |e: &Entry| e.field("path").map(|p| unescape(p).trim_start_matches("./").to_lowercase());
    for n in new {
        let k = key(n);
        match entries.iter_mut().find(|e| k.is_some() && key(e) == k) {
            Some(e) => {
                for (t, v) in &n.fields {
                    e.set(t, v.clone());
                }
                if e.attrs.trim().is_empty() {
                    e.attrs = n.attrs.clone();
                }
            }
            None => entries.push(n.clone()),
        }
    }
    let mut out = String::from("<?xml version=\"1.0\"?>\n<gameList>\n");
    for e in &entries {
        e.write(&mut out);
    }
    out.push_str("</gameList>\n");
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-esmedia-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    #[test]
    fn a_list_is_read_as_es_writes_it() {
        let text = "<?xml version=\"1.0\"?>\n<gameList>\n\t<game id=\"3\" source=\"ScreenScraper.fr\">\n\t\t<path>./Sonic &amp; Knuckles.md</path>\n\t\t<name>Sonic &amp; Knuckles</name>\n\t\t<image>./media/images/Sonic &amp; Knuckles.png</image>\n\t\t<desc>Go.</desc>\n\t\t<rating/>\n\t</game>\n\t<folder><path>./x</path></folder>\n</gameList>";
        let e = parse(text).unwrap();
        assert_eq!(e.len(), 1);
        assert_eq!(e[0].attrs, " id=\"3\" source=\"ScreenScraper.fr\"");
        assert_eq!(e[0].field("path"), Some("./Sonic &amp; Knuckles.md"));
        assert_eq!(e[0].field("rating"), None);
        let d = details(&e[0], "Sonic & Knuckles").expect("a desc");
        assert_eq!((d.title.as_str(), d.synopsis.as_str(), d.score), ("", "Go.", None), "its stem is no title of its own");
        let e = parse("<gameList><game><path>./a.md</path><name>Alpha &amp; Co</name><releasedate>19961121T000000</releasedate><rating>0.9</rating><players>1-2</players></game><game><path>./b.md</path><releasedate>19700101T000000</releasedate></game></gameList>").unwrap();
        let d = details(&e[0], "a").unwrap();
        assert_eq!((d.title.as_str(), d.year.as_str(), d.score, d.players.as_str()), ("Alpha & Co", "1996", Some(18), "1-2"));
        assert_eq!(details(&e[1], "b"), None, "1970 is ES's no date");
        assert!(parse("<html></html>").is_none());
    }

    #[test]
    fn a_games_media_is_found_by_its_entry_then_by_its_name() {
        let d = dir("find");
        for f in ["media/images/Odd Name.png", "videos/Sonic-video.mp4", "images/Columns-thumb.png", "manuals/Sonic.pdf", "screenshots/Columns.png"] {
            let p = d.join(f);
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, b"12345").unwrap();
        }
        let text = "<gameList><game><path>/home/pi/roms/megadrive/USA/Sonic.md</path><image>/home/pi/roms/megadrive/media/images/Odd Name.png</image><manual>./manuals/Sonic.pdf</manual></game><game><path>./Columns.md</path><image>./screenshots/Columns.png</image></game></gameList>";
        let list = List { dir: d.clone(), entries: parse(text).unwrap(), named: None };
        // its entry by the end of a whole path; its cover by the entry, a
        // whole path by its end; its video by its name
        let m = find(&list, 0, &[vec!["USA".into(), "Sonic.md".into()]], true, true);
        assert_eq!(m.entry, Some(0));
        assert_eq!(m.covers, vec![(d.join("media/images/Odd Name.png"), 5)]);
        assert_eq!(m.videos, vec![(d.join("videos/Sonic-video.mp4"), 5)]);
        // a screenshot stays behind: its cover by its name instead
        let m = find(&list, 0, &[vec!["Columns.md".into()]], true, true);
        assert_eq!(m.entry, Some(1));
        assert_eq!(m.covers, vec![(d.join("images/Columns-thumb.png"), 5)]);
        assert!(m.videos.is_empty());
        // all the list's: only what its entries name, a screenshot not
        let all = named(&list, true, true);
        assert_eq!(all, vec![(d.join("media/images/Odd Name.png"), 5, false)]);
        std::fs::remove_dir_all(d).unwrap();
    }

    #[test]
    fn two_covers_of_one_name_on_the_card_go_as_one() {
        // as on a card's NES list: a game's two entries, one naming its
        // -image.png and one its -image.jpg (made a .png on the card); and
        // two names apart only in case
        let d = dir("one-each");
        let card = dir("one-each-card");
        let jpg = d.join("images/Demon World Village [n]-image.jpg");
        let png = d.join("images/Demon World Village [n]-image.png");
        let (a, b, c) = (d.join("images/Alpha.png"), d.join("images/alpha.PNG"), d.join("images/Beta.png"));
        let list = List { dir: d.clone(), entries: Vec::new(), named: None };
        let (go, instead) = one_each(&card, &list, "NES",
            vec![(jpg.clone(), false), (a.clone(), false), (png.clone(), false), (b.clone(), false), (c.clone(), false)]);
        // the PNG one goes, in the JPEG one's place in the order; the first of the two in case
        assert_eq!(go, vec![(png.clone(), false), (a.clone(), false), (c.clone(), false)]);
        assert_eq!(instead, vec![(jpg, png), (b, a)]);
        std::fs::remove_dir_all(d).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }

    #[test]
    fn a_cover_is_made_ready_for_its_shelf_as_send_file_would_put_it() {
        let src = dir("ready");
        let p = src.join("images/Contra.jpg");
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(&p, [0xFF, 0xD8, 0xFF, 0xE0]).unwrap();
        let list = List { dir: src.clone(), entries: Vec::new(), named: None };
        let made = src.join("made.png");
        std::fs::write(&made, b"png").unwrap();
        let make = |_: &Path, _: bool| -> Result<PathBuf, String> { Ok(made.clone()) };
        let r = ready(Path::new("/card"), &list, "NES", &p, false, &make).unwrap().unwrap();
        // a JPEG cover goes as the PNG made of it, under the same path
        assert_eq!(r.dir, Path::new("/card/Roms/NES/images"));
        assert_eq!(r.name, "Contra.png");
        assert_eq!(r.entry, "./images/Contra.png");
        assert_eq!(r.bytes, b"png");
        // one from outside the list's folder isn't the list's
        assert!(ready(Path::new("/card"), &list, "NES", Path::new("/elsewhere/x.png"), false, &make).is_none());
        std::fs::remove_dir_all(src).unwrap();
    }

    #[test]
    fn entries_go_onto_the_card_merged_with_their_new_names() {
        let src = dir("src");
        let card = dir("card");
        for f in ["images/Sonic CD.png", "videos/Sonic CD.mp4", "manuals/Sonic CD.pdf"] {
            let p = src.join(f);
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, b"pic").unwrap();
        }
        let text = "<gameList><game id=\"9\"><path>./Sonic CD.cue</path><name>Sonic CD</name><desc>Time travel.</desc><image>./images/Sonic CD.png</image><video>./videos/Sonic CD.mp4</video><manual>./manuals/Sonic CD.pdf</manual><favorite>true</favorite></game></gameList>";
        let list = List { dir: src.clone(), entries: parse(text).unwrap(), named: None };
        let shelf = card.join("Roms").join("SEGACD");
        std::fs::create_dir_all(&shelf).unwrap();
        // the card's own list: the game with a cover fetched and a rating
        std::fs::write(shelf.join("gamelist.xml"), "<gameList>\n<game><path>./Sonic CD.chd</path><image>./.media/Sonic CD.png</image><rating>0.9</rating></game>\n<game><path>./Other.chd</path><name>Other</name></game>\n</gameList>").unwrap();
        let s = ShelfMedia {
            list: &list, folder: "SEGACD", games: vec![(Some(0), vec!["Sonic CD.chd".into()])], whole: false,
        };
        let put = |dir: &Path, name: &str, from: &Path| std::fs::copy(from, dir.join(name)).map(|_| ()).map_err(|e| e.to_string());
        let mut out = Brought::default();
        bring(&card, &s, &[(src.join("images/Sonic CD.png"), false), (src.join("videos/Sonic CD.mp4"), true)], Bring { details: true, covers: true, videos: false, ..Default::default() }, &put, &|p, _| Ok(p.to_path_buf()), &|_, _| {}, &|| false, &mut out).unwrap();
        assert_eq!((out.entries, out.covers, out.videos), (1, 1, 0));
        assert!(shelf.join("images/Sonic CD.png").is_file());
        assert!(!shelf.join("videos").exists());
        let e = parse(&std::fs::read_to_string(shelf.join("gamelist.xml")).unwrap()).unwrap();
        assert_eq!(e.len(), 2);
        let g = &e[0];
        assert_eq!(g.field("path"), Some("./Sonic CD.chd"));
        assert_eq!(g.field("image"), Some("./images/Sonic CD.png"));
        assert_eq!(g.field("rating"), Some("0.9"), "the card's own fields kept");
        assert_eq!(g.field("desc"), Some("Time travel."));
        assert_eq!(g.field("video"), None, "videos not brought: not named");
        assert_eq!(g.field("manual"), None, "manuals stay behind");
        assert_eq!(g.attrs, " id=\"9\"");
        assert_eq!(e[1].field("name"), Some("Other"));
        std::fs::remove_dir_all(src).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }

    #[test]
    fn a_smaller_copy_goes_under_the_lists_own_name() {
        let src = dir("small-src");
        let card = dir("small-card");
        std::fs::create_dir_all(src.join("images")).unwrap();
        std::fs::write(src.join("images/Tetris.png"), vec![7u8; 5000]).unwrap();
        std::fs::write(src.join("smaller.bin"), b"tiny").unwrap();
        let list = List { dir: src.clone(), entries: parse("<gameList><game><path>./Tetris.gb</path><image>./images/Tetris.png</image></game></gameList>").unwrap(), named: None };
        let s = ShelfMedia { list: &list, folder: "GB", games: vec![(Some(0), vec!["Tetris.gb".into()])], whole: false };
        let put = |dir: &Path, name: &str, from: &Path| std::fs::copy(from, dir.join(name)).map(|_| ()).map_err(|e| e.to_string());
        let small = src.join("smaller.bin");
        let mut out = Brought::default();
        bring(&card, &s, &[(src.join("images/Tetris.png"), false)], Bring { details: true, covers: true, videos: true, ..Default::default() }, &put, &|_, _| Ok(small.clone()), &|_, _| {}, &|| false, &mut out).unwrap();
        assert_eq!(std::fs::read(card.join("Roms/GB/images/Tetris.png")).unwrap(), b"tiny");
        let e = parse(&std::fs::read_to_string(card.join("Roms/GB/gamelist.xml")).unwrap()).unwrap();
        assert_eq!(e[0].field("image"), Some("./images/Tetris.png"));
        std::fs::remove_dir_all(src).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }

    #[test]
    fn a_jpeg_cover_goes_on_as_a_png_named_so_in_its_entry() {
        let src = dir("jpg-src");
        let card = dir("jpg-card");
        std::fs::create_dir_all(src.join("images")).unwrap();
        std::fs::write(src.join("images/Contra-image.JPG"), b"jpeg").unwrap();
        std::fs::write(src.join("made.png"), b"png").unwrap();
        let list = List { dir: src.clone(), entries: parse("<gameList><game><path>./Contra.nes</path><image>./images/Contra-image.JPG</image></game></gameList>").unwrap(), named: None };
        let s = ShelfMedia { list: &list, folder: "NES", games: vec![(Some(0), vec!["Contra.nes".into()])], whole: false };
        let put = |dir: &Path, name: &str, from: &Path| std::fs::copy(from, dir.join(name)).map(|_| ()).map_err(|e| e.to_string());
        let made = src.join("made.png");
        let mut out = Brought::default();
        bring(&card, &s, &[(src.join("images/Contra-image.JPG"), false)], Bring { details: true, covers: true, videos: true, ..Default::default() }, &put, &|_, _| Ok(made.clone()), &|_, _| {}, &|| false, &mut out).unwrap();
        assert_eq!(std::fs::read(card.join("Roms/NES/images/Contra-image.png")).unwrap(), b"png");
        assert!(!card.join("Roms/NES/images/Contra-image.JPG").exists());
        let e = parse(&std::fs::read_to_string(card.join("Roms/NES/gamelist.xml")).unwrap()).unwrap();
        assert_eq!(e[0].field("image"), Some("./images/Contra-image.png"));
        std::fs::remove_dir_all(src).unwrap();
        std::fs::remove_dir_all(card).unwrap();
    }
}
