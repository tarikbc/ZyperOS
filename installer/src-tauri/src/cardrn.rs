//! Rename from the computer: a card's game and everything the handheld
//! keeps of it by its name, as its own Rename takes them (src/gamern.c's
//! gr_plan_make, gr_plan_run and gr_follow, src/esmedia.c's es_files and
//! es_list_rename, and src/gamern_screen.c's order: the files, then the
//! library, then the collections). A game whose file keeps its name (an
//! arcade set, a BIOS set) takes a name to show instead (gr_shown_set).

use std::io::Write as _;
use std::path::{Path, PathBuf};

use rusqlite::{params, Connection, OptionalExtension};
use serde::Serialize;

use crate::carddel::{is_bios, state_base, Card, Other};

/// gamern.h's GR_NAME_MAX, GR_MAX, GR_ES; esmedia.h's ES_PATH
const NAME_MAX: usize = 160;
const MAX: usize = 96;
const ES_MAX: usize = 24;
const PATH: usize = 1200;
/// db.h's GAME_TITLE_MAX
const TITLE_MAX: usize = 256;
/// esmedia.c's ES_LIST_MAX
const LIST_MAX: u64 = 64 * 1024 * 1024;

/// Why a name was refused (gr_why)
#[derive(Debug, PartialEq, Serialize)]
pub enum Why {
    BadName,
    Same,
    Taken(String),
    KeepsName,
    Gone,
    TooMany,
    NotSaved,
}

fn base_of(path: &str) -> &str {
    path.rsplit('/').next().unwrap_or(path)
}
/// The last part's: a dot in a folder of games' name is no extension
fn ext_of(name: &str) -> Option<&str> {
    let b = base_of(name);
    match b.rfind('.') {
        Some(i) if i > 0 => Some(&b[i + 1..]),
        _ => None,
    }
}
fn ext_is(name: &str, ext: &str) -> bool {
    ext_of(name).is_some_and(|e| e.eq_ignore_ascii_case(ext))
}
fn stem_of(path: &str) -> &str {
    let b = base_of(path);
    match b.rfind('.') {
        Some(i) if i > 0 => &b[..i],
        _ => b,
    }
}

/// The launch path past the folders of games it is kept in (own_part):
/// None for a `dir` that is not a run of whole folder names in front of it
fn own_part(file: &str, dir: usize) -> Option<&str> {
    if dir == 0 {
        return Some(file);
    }
    let b = file.as_bytes();
    if dir >= b.len() || b[dir] != b'/' || b[dir - 1] == b'/' {
        return None;
    }
    if file[..dir].split('/').any(|p| p.is_empty() || p == "." || p == "..") {
        return None;
    }
    Some(&file[dir + 1..])
}

/// A name the player typed, as a file's: spaces off its ends, not empty,
/// no longer than GR_NAME_MAX, no dot first or last, none of the names FAT
/// refuses, whole UTF-8 (gr_name_ok)
pub fn name_ok(typed: &str) -> Option<String> {
    let t = typed.trim_matches(' ');
    if t.is_empty() || t.len() > NAME_MAX || t.starts_with('.') || t.ends_with('.') {
        return None;
    }
    if t.chars().any(|c| (c as u32) < 0x20 || c == '\u{7f}' || "/\\:*?\"<>|".contains(c)) {
        return None;
    }
    Some(t.to_string())
}

/// Its file takes a new name: not a port, a BIOS set, or an arcade set,
/// whose name is the game to its core (gr_renames)
pub fn renames(core: &str, file: &str, dir: usize) -> bool {
    let Some(own) = own_part(file, dir) else { return false };
    if core == "port" || is_bios(own) || core == "fbneo" || core.starts_with("mame") {
        return false;
    }
    !(core.starts_with("flycast") && !own.contains('/') && (ext_is(own, "zip") || ext_is(own, "7z")))
}

/// A game whose file keeps its name, which takes a name to show instead
/// (gr_shown_only)
pub fn shown_only(core: &str, file: &str, dir: usize) -> bool {
    !file.is_empty() && own_part(file, dir).is_some() && !renames(core, file, dir)
}

/// A title as every screen shows one: runs of white space and control
/// characters one space, none at its ends, within TITLE_MAX bytes; empty
/// for one that isn't whole UTF-8 (titletext.h, title_text)
pub fn title_text(src: &str) -> String {
    let mut out = String::new();
    let mut space = false;
    for c in src.chars() {
        if (c as u32) <= 0x20 || c == '\u{7f}' {
            space = !out.is_empty();
            continue;
        }
        if out.len() + usize::from(space) + c.len_utf8() >= TITLE_MAX {
            break;
        }
        if space {
            out.push(' ');
        }
        out.push(c);
        space = false;
    }
    out
}

/// "Legend of Zelda, The - X" as "The Legend of Zelda - X" (library.c,
/// article_front)
fn article_front(s: &str) -> String {
    let base = s.find(" - ").unwrap_or(s.len());
    for art in ["The", "An", "A"] {
        let al = art.len();
        if base <= al + 2 || &s[base - al - 2..base - al] != ", " || &s[base - al..base] != art {
            continue;
        }
        return format!("{art} {}{}", &s[..base - al - 2], &s[base..]);
    }
    s.to_string()
}

/// The title a name shows as: up to its first bracket (never one it opens
/// with), its article to the front (library.c, lib_title)
pub fn lib_title(name: &str) -> String {
    let mut cut = name.char_indices().skip(1).find(|(_, c)| *c == '(' || *c == '[').map(|(i, _)| i);
    if let Some(c) = cut {
        let t = name[..c].trim_end_matches([' ', '\t']).len();
        cut = (t > 0).then_some(t);
    }
    title_text(&article_front(&name[..cut.unwrap_or(name.len())]))
}

fn has_table(c: &Connection, t: &str) -> rusqlite::Result<bool> {
    c.query_row("SELECT count(*) FROM sqlite_master WHERE type='table' AND name=?1", params![t], |r| r.get::<_, i64>(0)).map(|n| n > 0)
}

fn user_title(lib: &Connection, folder: &str, file: &str) -> rusqlite::Result<String> {
    if !has_table(lib, "user_titles")? {
        return Ok(String::new());
    }
    Ok(lib.query_row("SELECT title FROM user_titles WHERE folder=?1 AND file=?2", params![folder, file], |r| r.get(0)).optional()?.unwrap_or_default())
}

/// What a game shows with no name of the player's: its title in the
/// library, else its name's (gr_shown_plain)
pub fn shown_plain(lib: &Connection, folder: &str, file: &str, name: &str) -> String {
    lib.query_row("SELECT title FROM games WHERE folder=?1 AND file=?2", params![folder, file], |r| r.get::<_, String>(0))
        .ok()
        .filter(|t| !t.is_empty())
        .unwrap_or_else(|| lib_title(name))
}

/// The name every screen shows for a game whose file keeps its name: an
/// empty one, or the one it shows anyway, is its own back (gr_shown_set)
pub fn shown_set(lib: &Connection, folder: &str, file: &str, name: &str, typed: &str) -> Result<(), Why> {
    let mut want = title_text(typed);
    // typed and nothing kept: not whole UTF-8 (a str always is) or only
    // white space, which is an empty name
    let plain = shown_plain(lib, folder, file, name);
    if want == plain {
        want.clear();
    }
    let had = user_title(lib, folder, file).map_err(|_| Why::NotSaved)?;
    if want == had {
        return Err(Why::Same);
    }
    let r = if want.is_empty() {
        lib.execute("DELETE FROM user_titles WHERE folder=?1 AND file=?2", params![folder, file])
    } else {
        lib.execute_batch("CREATE TABLE IF NOT EXISTS user_titles(folder TEXT NOT NULL, file TEXT NOT NULL, title TEXT NOT NULL, PRIMARY KEY(folder, file));")
            .and_then(|_| lib.execute("INSERT OR REPLACE INTO user_titles(folder,file,title) VALUES(?1,?2,?3)", params![folder, file, want]))
    };
    r.map(|_| ()).map_err(|_| Why::NotSaved)
}

/// The game (gd_game), with the shelf's core
pub struct Game<'a> {
    pub folder: &'a str,
    pub tag: &'a str,
    pub core: &'a str,
    pub file: &'a str,
    pub name: &'a str,
    pub dir: usize,
    pub hooked: bool,
}

/// The plan of a rename (gr_plan)
#[derive(Debug)]
pub struct Plan {
    /// from, to, copied (another game shares it) rather than moved
    pub pairs: Vec<(PathBuf, PathBuf, bool)>,
    /// The DS copy's tag, by its place in `pairs`
    pub ds_tag: Option<usize>,
    pub roms: PathBuf,
    pub folder: String,
    pub file: String,
    pub name: String,
    pub new_file: String,
    pub new_name: String,
    /// gamelist.xml's files that go with it, in the folder: from, to
    pub es: Vec<(String, String)>,
}

fn exists(p: &Path) -> bool {
    std::fs::symlink_metadata(p).is_ok()
}

/// The same file under two names: a change of case on a card that
/// ignores case
fn same_file(a: &Path, b: &Path) -> bool {
    #[cfg(unix)]
    {
        use std::os::unix::fs::MetadataExt;
        match (std::fs::metadata(a), std::fs::metadata(b)) {
            (Ok(x), Ok(y)) => x.dev() == y.dev() && x.ino() == y.ino(),
            _ => false,
        }
    }
    #[cfg(not(unix))]
    {
        match (std::fs::canonicalize(a), std::fs::canonicalize(b)) {
            (Ok(x), Ok(y)) => x.to_string_lossy().eq_ignore_ascii_case(&y.to_string_lossy()),
            _ => false,
        }
    }
}

struct Builder {
    pairs: Vec<(PathBuf, PathBuf, bool)>,
    bad: Option<Why>,
}

impl Builder {
    fn pair(&mut self, from: PathBuf, to: PathBuf, copy: bool, must: bool) {
        if self.bad.is_some() || self.pairs.iter().any(|p| p.0 == from) {
            return;
        }
        if from.as_os_str().len() >= PATH || to.as_os_str().len() >= PATH {
            self.bad = Some(Why::TooMany);
            return;
        }
        if !exists(&from) {
            if must {
                self.bad = Some(Why::Gone);
            }
            return;
        }
        if exists(&to) && !same_file(&from, &to) {
            self.bad = Some(Why::Taken(to.display().to_string()));
            return;
        }
        if self.pairs.len() >= MAX {
            self.bad = Some(Why::TooMany);
            return;
        }
        self.pairs.push((from, to, copy));
    }
    /// A save, a state or its picture, and the older ones kept beside it (<name>.bak, .bak2...: the Migration
    /// Assistant's and a game's Saves section's, cardsaves.rs), each with its ending
    fn save(&mut self, from: PathBuf, to: PathBuf, copy: bool) {
        let baks = crate::cardinfo::backups_beside(&from);
        for (n, end) in baks {
            let into = PathBuf::from(format!("{}{end}", to.display()));
            self.pair(from.with_file_name(n), into, copy, false);
        }
        self.pair(from, to, copy, false);
    }
}

/// The plan of renaming `g` to `typed` (gr_plan_make)
pub fn plan(card: &Card, g: &Game, others: &[Other], typed: &str) -> Result<Plan, Why> {
    const SLOTS: &[&str] = &["auto", "1", "2", "3", "4", "5", "6", "undo"];
    let to = name_ok(typed).ok_or(Why::BadName)?;
    let own = own_part(g.file, g.dir).ok_or(Why::TooMany)?;
    if to == g.name {
        return Err(Why::Same);
    }
    if !renames(g.core, g.file, g.dir) {
        return Err(Why::KeepsName);
    }
    let romdir = card.roms.join(g.folder);
    // the folder of games it is kept in stays: only its own part renames
    let pre = &g.file[..g.file.len() - own.len()];
    let slash = own.find('/').map(|i| g.file.len() - own.len() + i);
    // another game on the shelf by that name, any case
    if let Some(o) = others.iter().find(|o| o.folder == g.folder && o.name.eq_ignore_ascii_case(&to)) {
        return Err(Why::Taken(o.file.clone()));
    }
    let same = |a: &str, b: &str| a.eq_ignore_ascii_case(b);
    let mut b = Builder { pairs: Vec::new(), bad: None };

    // 1. The game: its file, its extension kept, or the folder that is it
    let new_file = match slash {
        Some(s) => {
            let nf = format!("{pre}{to}{}", &g.file[s..]);
            b.pair(romdir.join(&g.file[..s]), romdir.join(format!("{pre}{to}")), false, true);
            nf
        }
        None => {
            let nf = match ext_of(own) {
                Some(e) => format!("{pre}{to}.{e}"),
                None => format!("{pre}{to}"),
            };
            b.pair(romdir.join(g.file), romdir.join(&nf), false, true);
            nf
        }
    };
    if let Some(w) = b.bad.take() {
        return Err(w);
    }

    // 2. A file of its own: what its format keeps beside it, its saves
    // by its stem, OpenBOR's under its own
    let stem = stem_of(g.file);
    if slash.is_none() {
        let shared = others.iter().any(|o| same(stem_of(&o.file), stem));
        for (ext, with) in [("ccd", &["img", "sub"][..]), ("mds", &["mdf"][..]), ("mdf", &["mds"][..]), ("cue", &["sbi"][..])] {
            if !ext_is(g.file, ext) {
                continue;
            }
            for w in with {
                let rel = format!("{pre}{stem}.{w}");
                let copy = others.iter().any(|o| o.folder == g.folder && same(&o.file, &rel));
                b.pair(romdir.join(&rel), romdir.join(format!("{pre}{to}.{w}")), copy, false);
            }
        }
        for e in ["srm", "sav", "dsv"] {
            b.save(card.saves.join(format!("{stem}.{e}")), card.saves.join(format!("{to}.{e}")), shared);
        }
        if ext_is(g.file, "pak") && g.core.contains("OpenBOR") {
            let ob = card.saves.join("openbor/Saves");
            for e in ["sav", "hi", "scr", "cfg", "inp", "controls"] {
                b.pair(ob.join(format!("{stem}.{e}")), ob.join(format!("{to}.{e}")), shared, false);
            }
        }
    }

    // 2b. A zipped DS game's unpacked copy and its tag: only a cache, so
    // a file under the new name leaves this one behind
    let mut ds_tag = None;
    if slash.is_none() && g.tag == "NDS" && ext_is(g.file, "zip") {
        let img = |f: &str| match f.rfind('/') {
            Some(i) => romdir.join(&f[..i]).join(".dsperate"),
            None => romdir.join(".dsperate"),
        }
        .join(format!("{}.nds", stem_of(f)));
        let (a, bb) = (img(g.file), img(&new_file));
        let (ta, tb) = (PathBuf::from(format!("{}.tag", a.display())), PathBuf::from(format!("{}.tag", bb.display())));
        if b.bad.is_none()
            && exists(&a)
            && (!exists(&bb) || same_file(&a, &bb))
            && (!exists(&tb) || same_file(&ta, &tb))
            && b.pairs.len() + 2 <= MAX
        {
            b.pairs.push((a, bb, false));
            if exists(&ta) {
                ds_tag = Some(b.pairs.len());
                b.pairs.push((ta, tb, false));
            }
        }
    }

    // 3. Its states and their pictures, and a DS game's Auto language
    let ob = state_base(g.file, g.name, g.hooked).to_string();
    let nb = state_base(&new_file, &to, g.hooked).to_string();
    if ob != nb {
        let shared = others.iter().any(|o| o.folder == g.folder && same(state_base(&o.file, &o.name, o.hooked), &ob));
        let d = card.states.join(g.folder);
        for s in SLOTS {
            for e in ["state", "bmp"] {
                b.save(d.join(format!("{ob}.{s}.{e}")), d.join(format!("{nb}.{s}.{e}")), shared);
            }
        }
        b.pair(d.join(format!("{ob}.auto.lang")), d.join(format!("{nb}.auto.lang")), shared, false);
    }

    // 4. Its cover, video, Before's cover and achievement set by its name;
    // 5. EmulationStation's pictures and video named after it
    let shared = others.iter().any(|o| o.folder == g.folder && same(&o.name, g.name));
    for m in ["png", "mp4"] {
        b.pair(romdir.join(".media").join(format!("{}.{m}", g.name)), romdir.join(".media").join(format!("{to}.{m}")), shared, false);
    }
    b.pair(romdir.join(".media/.before").join(format!("{}.png", g.name)), romdir.join(".media/.before").join(format!("{to}.png")), shared, false);
    b.pair(romdir.join(".cheevos").join(format!("{}.set", g.name)), romdir.join(".cheevos").join(format!("{to}.set")), shared, false);
    let es = es_files(&card.roms, g.folder, g.file, g.name, &to);
    for (from, into) in &es {
        b.pair(romdir.join(from), romdir.join(into), shared, false);
    }

    // 6. Its cheats, for a file of its own
    if let (Some(cheats), None) = (&card.cheats, slash) {
        let c = cheats.join(g.folder);
        let shared = others.iter().any(|o| o.folder == g.folder && same(stem_of(&o.file), stem));
        b.pair(c.join(format!("{stem}.cht")), c.join(format!("{to}.cht")), shared, false);
        b.pair(c.join(format!("{}.cht", base_of(g.file))), c.join(format!("{}.cht", base_of(&new_file))), false, false);
        if !shared {
            b.pair(c.join(".libretro").join(stem), c.join(".libretro").join(&to), false, false);
        }
    }
    if let Some(w) = b.bad {
        return Err(w);
    }
    Ok(Plan {
        pairs: b.pairs,
        ds_tag,
        roms: card.roms.clone(),
        folder: g.folder.to_string(),
        file: g.file.to_string(),
        name: g.name.to_string(),
        new_file,
        new_name: to,
        es,
    })
}

// ---- gamelist.xml (esmedia.c) ------------------------------------------------

/// The media folders ES's scrapers fill, by bit (esmedia.c, DIRS)
const ES_DIRS: &[&str] = &["images", "media/box2dfront", "media/images", "boxart", "downloaded_images", "media/marquees", "media/wheel", "videos", "media/videos", "downloaded_videos"];
/// The names looked for in them: cover, logo and video (COVER_NAMES,
/// LOGO_NAMES, VIDEO_NAMES), by ES_DIRS' place
const ES_NAMES: &[(usize, &str)] = &[
    (0, "-thumb.png"), (0, "-thumb.jpg"), (0, "-image.png"), (0, "-image.jpg"), (0, ".png"), (0, ".jpg"),
    (1, ".png"), (1, ".jpg"), (2, ".png"), (2, ".jpg"), (3, ".png"), (3, ".jpg"), (4, ".png"), (4, ".jpg"),
    (0, "-marquee.png"), (0, "-marquee.jpg"), (5, ".png"), (6, ".png"),
    (7, "-video.mp4"), (7, ".mp4"), (8, ".mp4"), (9, ".mp4"),
];
/// Every media tag Rename moves with the game (ALL_MEDIA_TAGS)
const ALL_MEDIA_TAGS: &[&str] = &["thumbnail", "image", "marquee", "video", "manual", "fanart", "boxback", "titleshot", "map", "bezel", "cartridge", "boxart", "wheel", "mix", "magazine"];
/// The folders a gamelist's media may be moved from (library.c,
/// lib_es_media_dir)
const MEDIA_DIRS: &[&str] = &[
    "images", "videos", "media", "manuals", "downloaded_images", "downloaded_videos", "downloaded_media", "boxart", "box2dfront", "box3d",
    "covers", "marquees", "wheel", "snap", "snaps", "screenshots", "titles", "titleshots", "fanart", "thumbnails", "mixart",
];

fn find(h: &[u8], at: usize, end: usize, needle: &[u8]) -> Option<usize> {
    if at > end || end - at < needle.len() {
        return None;
    }
    h[at..end].windows(needle.len()).position(|w| w == needle).map(|i| at + i)
}

/// XML's escapes, CDATA and numbered characters undone (unescape); false
/// for none here: a str holds whole UTF-8
fn unescape(v: &[u8]) -> String {
    let mut out = Vec::new();
    let (mut p, e) = (0, v.len());
    while p < e {
        if v[p..].starts_with(b"<![CDATA[") {
            let c = p + 9;
            let x = find(v, c, e, b"]]>").unwrap_or(e);
            out.extend_from_slice(&v[c..x.min(e)]);
            p = (x + 3).min(e);
            continue;
        }
        if v[p] == b'&' {
            if let Some(semi) = v[p..].iter().position(|&b| b == b';').map(|i| p + i) {
                let ent = &v[p..semi];
                if ent.len() <= 10 {
                    let r: Option<&[u8]> = match ent {
                        b"&amp" => Some(b"&"),
                        b"&lt" => Some(b"<"),
                        b"&gt" => Some(b">"),
                        b"&quot" => Some(b"\""),
                        b"&apos" => Some(b"'"),
                        _ => None,
                    };
                    if let Some(r) = r {
                        out.extend_from_slice(r);
                        p = semi + 1;
                        continue;
                    }
                    if ent.len() > 2 && ent[1] == b'#' {
                        let s = String::from_utf8_lossy(&ent[2..]);
                        let n = if s.starts_with(['x', 'X']) { u32::from_str_radix(s[1..].trim_end_matches(|c: char| !c.is_ascii_hexdigit()), 16).ok() } else { s.parse().ok() };
                        if let Some(c) = n.filter(|n| *n != 0).and_then(char::from_u32) {
                            out.extend_from_slice(c.to_string().as_bytes());
                        }
                        p = semi + 1;
                        continue;
                    }
                }
            }
        }
        out.push(v[p]);
        p += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

/// `tag`'s value in a body [b, e): its first <tag> or <tag attr>, skipping
/// comments and CDATA (field_at)
fn field_at(h: &[u8], b: usize, e: usize, tag: &str) -> Option<(usize, usize)> {
    let t = tag.as_bytes();
    let mut p = b;
    while p < e {
        p += h[p..e].iter().position(|&c| c == b'<')?;
        if h[p..e].starts_with(b"<!--") {
            p = find(h, p + 4, e, b"-->")? + 3;
            continue;
        }
        if h[p..e].starts_with(b"<![CDATA[") {
            p = find(h, p + 9, e, b"]]>")? + 3;
            continue;
        }
        if e - p < t.len() + 2 || &h[p + 1..p + 1 + t.len()] != t {
            p += 1;
            continue;
        }
        let after = h[p + 1 + t.len()];
        if !matches!(after, b'>' | b' ' | b'\t' | b'/' | b'\n' | b'\r') {
            p += 1;
            continue;
        }
        let gt = p + h[p..e].iter().position(|&c| c == b'>')?;
        if h[gt - 1] == b'/' {
            return Some((gt + 1, gt + 1));
        }
        let mut close = gt + 1;
        loop {
            if close >= e {
                return None;
            }
            close += h[close..e].iter().position(|&c| c == b'<')?;
            if close + 2 + t.len() < e && h[close + 1] == b'/' && &h[close + 2..close + 2 + t.len()] == t && h[close + 2 + t.len()] == b'>' {
                return Some((gt + 1, close));
            }
            if h[close..e].starts_with(b"<![CDATA[") {
                let mut x = close + 9;
                while x + 2 < e && &h[x..x + 3] != b"]]>" {
                    x += 1;
                }
                close = x + 2;
            }
            close += 1;
        }
    }
    None
}

/// A path-like value, white space off its ends (field_path)
fn field_path(h: &[u8], b: usize, e: usize, tag: &str) -> Option<String> {
    let (vb, ve) = field_at(h, b, e, tag)?;
    let v = unescape(&h[vb..ve]);
    let v = v.trim_matches([' ', '\t', '\n', '\r']).to_string();
    (v.len() < PATH).then_some(v)
}

/// The next <game> element at or after `p`: start, end past </game>, body
fn next_game(h: &[u8], mut p: usize, e: usize) -> Option<(usize, usize, usize, usize)> {
    while p < e {
        p = find(h, p, e, b"<game")?;
        let c = h.get(p + 5).copied().unwrap_or(0);
        if !matches!(c, b'>' | b' ' | b'\t' | b'\n' | b'\r') {
            p += 5;
            continue;
        }
        let gt = p + h[p..e].iter().position(|&c| c == b'>')?;
        if h[gt - 1] == b'/' {
            p = gt + 1;
            continue;
        }
        let close = find(h, gt, e, b"</game>")?;
        return Some((p, close + 7, gt + 1, close));
    }
    None
}

/// A path as gamelist.xml writes it, relative to the console's folder
/// (rel_of); None for one that names nothing in it or climbs out
fn rel_of(path: &str, folder: &str) -> Option<String> {
    let p = path.replace('\\', "/");
    let mut r: &str = &p;
    while let Some(x) = r.strip_prefix("./") {
        r = x;
    }
    let b = r.as_bytes();
    if r.starts_with('/') || r.starts_with('~') || (b.len() > 1 && b[0].is_ascii_alphabetic() && b[1] == b':') {
        let low = r.to_ascii_lowercase();
        let f = format!("/{}/", folder.to_ascii_lowercase());
        if let Some(i) = low.find(&f) {
            r = &r[i + f.len()..];
        } else if let Some(i) = low.find("/roms/").filter(|i| low[i + 6..].contains('/')) {
            let j = i + 6 + low[i + 6..].find('/').unwrap();
            r = &r[j + 1..];
        } else {
            return None;
        }
    }
    while let Some(x) = r.strip_prefix("./") {
        r = x;
    }
    if r.is_empty() || r.split('/').any(|s| s.is_empty() || s == "." || s == "..") || r.len() >= PATH {
        return None;
    }
    Some(r.to_string())
}

/// The name a game is found by: its path's first part, less its extension
/// when that part is the file, lowercased (stem_of)
fn es_stem(rel: &str) -> String {
    let first = rel.split('/').next().unwrap_or(rel);
    let s = if !rel.contains('/') {
        match first.rfind('.') {
            Some(i) if i > 0 => &first[..i],
            _ => first,
        }
    } else {
        first
    };
    s.to_ascii_lowercase()
}

/// gamelist.xml whole (list_read)
fn list_read(roms: &Path, folder: &str) -> Option<Vec<u8>> {
    let p = roms.join(folder).join("gamelist.xml");
    let m = std::fs::symlink_metadata(&p).ok()?;
    if !m.is_file() || m.len() == 0 || m.len() > LIST_MAX {
        return None;
    }
    std::fs::read(p).ok()
}

/// The game's entry: by its path, else by its name, the first of either
/// (index_make, entry_of); its element's start and end, and its body
fn locate(h: &[u8], folder: &str, file: &str, name: &str) -> Option<(usize, usize, usize, usize)> {
    let (key, stem) = (file.to_ascii_lowercase(), name.to_ascii_lowercase());
    let mut by_stem = None;
    let mut at = 0;
    while let Some(g) = next_game(h, at, h.len()) {
        at = g.1;
        let Some(rel) = field_path(h, g.2, g.3, "path").and_then(|v| rel_of(&v, folder)) else { continue };
        if rel.to_ascii_lowercase() == key {
            return Some(g);
        }
        if by_stem.is_none() && es_stem(&rel) == stem {
            by_stem = Some(g);
        }
    }
    by_stem
}

fn is_file(p: &Path) -> bool {
    std::fs::metadata(p).is_ok_and(|m| m.is_file() && m.len() > 0)
}

/// Inside one of ES's media folders of the console's folder, where it
/// really is too (in_media_dir)
fn in_media_dir(roms: &Path, folder: &str, rel: &str) -> bool {
    let Some((first, _)) = rel.split_once('/') else { return false };
    if !MEDIA_DIRS.iter().any(|d| d.eq_ignore_ascii_case(first)) {
        return false;
    }
    let sys = roms.join(folder);
    let (Ok(rs), Ok(rd), Ok(rf)) = (std::fs::canonicalize(&sys), std::fs::canonicalize(sys.join(first)), std::fs::canonicalize(sys.join(rel))) else {
        return false;
    };
    rd.parent() == Some(rs.as_path()) && rf.starts_with(&rd) && rf != rd
}

/// `rel` with the game's name at the front of its last part changed to
/// `to` (renamed)
fn renamed(rel: &str, name: &str, to: &str) -> Option<String> {
    let at = rel.rfind('/').map_or(0, |i| i + 1);
    let base = &rel[at..];
    (base.starts_with(name) && base.len() > name.len()).then(|| format!("{}{to}{}", &rel[..at], &base[name.len()..]))
}

/// The game's own ES files, relative to the folder: each its entry names
/// in ES's media folders, and each named after it there, with what each
/// becomes (es_files)
pub fn es_files(roms: &Path, folder: &str, file: &str, name: &str, to: &str) -> Vec<(String, String)> {
    let mut out: Vec<(String, String)> = Vec::new();
    let mut add = |r: &str| {
        if out.len() >= ES_MAX || out.iter().any(|o| o.0 == r) {
            return;
        }
        if let Some(t) = renamed(r, name, to) {
            out.push((r.to_string(), t));
        }
    };
    let sys = roms.join(folder);
    if let Some(h) = list_read(roms, folder) {
        if let Some((_, _, bb, be)) = locate(&h, folder, file, name) {
            for t in ALL_MEDIA_TAGS {
                if let Some(r) = field_path(&h, bb, be, t).filter(|v| !v.is_empty()).and_then(|v| rel_of(&v, folder)) {
                    if in_media_dir(roms, folder, &r) && is_file(&sys.join(&r)) {
                        add(&r);
                    }
                }
            }
        }
    }
    for (d, suffix) in ES_NAMES {
        if !std::fs::metadata(sys.join(ES_DIRS[*d])).is_ok_and(|m| m.is_dir()) {
            continue;
        }
        let r = format!("{}/{name}{suffix}", ES_DIRS[*d]);
        if is_file(&sys.join(&r)) {
            add(&r);
        }
    }
    out
}

/// XML's own escapes, for a value written back (escape)
fn escape(s: &str) -> String {
    s.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;")
}

/// gamelist.xml with the game's entry following it: its <path>, and each
/// media path it names that moved, written whole through a temporary file
/// (es_list_rename). True when it had an entry and was written
pub fn es_list_rename(roms: &Path, folder: &str, file: &str, name: &str, new_file: &str, moved: &[(String, String)]) -> bool {
    let Some(h) = list_read(roms, folder) else { return false };
    let Some((gs, ge, bb, be)) = locate(&h, folder, file, name) else { return false };
    let mut ed: Vec<(usize, usize, String)> = Vec::new();
    if let Some((vb, ve)) = field_at(&h, bb, be, "path") {
        ed.push((vb, ve, escape(&format!("./{new_file}"))));
    }
    for t in ALL_MEDIA_TAGS {
        let Some((vb, ve)) = field_at(&h, bb, be, t) else { continue };
        let v = unescape(&h[vb..ve]);
        let Some(r) = rel_of(&v, folder) else { continue };
        if let Some((_, into)) = moved.iter().find(|m| m.0 == r) {
            let base_to = into.rsplit('/').next().unwrap_or(into);
            let keep = v.rfind(['/', '\\']).map_or(0, |i| i + 1);
            ed.push((vb, ve, escape(&format!("{}{base_to}", &v[..keep]))));
        }
    }
    ed.sort_by_key(|e| e.0);
    // each value its own stretch of the element, in order
    for (i, e) in ed.iter().enumerate() {
        if e.1 < e.0 || e.0 < gs || e.1 > ge || (i > 0 && e.0 < ed[i - 1].1) {
            return false;
        }
    }
    let p = roms.join(folder).join("gamelist.xml");
    let tmp = roms.join(folder).join("gamelist.xml.part");
    let write = || -> std::io::Result<()> {
        let mut f = std::fs::File::create(&tmp)?;
        let mut at = 0;
        for (vb, ve, to) in &ed {
            f.write_all(&h[at..*vb])?;
            f.write_all(to.as_bytes())?;
            at = *ve;
        }
        f.write_all(&h[at..])?;
        f.sync_all()?;
        drop(f);
        std::fs::rename(&tmp, &p)
    };
    if write().is_ok() {
        true
    } else {
        let _ = std::fs::remove_file(&tmp);
        false
    }
}

// ---- running it ----------------------------------------------------------------

fn copy_file(from: &Path, to: &Path) -> bool {
    let tmp = PathBuf::from(format!("{}.part", to.display()));
    let ok = (|| -> std::io::Result<()> {
        let mut i = std::fs::File::open(from)?;
        let mut o = std::fs::File::create(&tmp)?;
        std::io::copy(&mut i, &mut o)?;
        o.sync_all()
    })()
    .is_ok()
        && !exists(to)
        && std::fs::rename(&tmp, to).is_ok();
    if !ok {
        let _ = std::fs::remove_file(&tmp);
    }
    ok
}

/// `from` to `to`, never over another file; a change of case alone goes
/// through a name of its own (move)
pub(crate) fn move_to(from: &Path, to: &Path) -> bool {
    if same_file(from, to) {
        if from == to {
            return true;
        }
        let tmp = PathBuf::from(format!("{}.zyperos-rn", from.display()));
        if exists(&tmp) || std::fs::rename(from, &tmp).is_err() {
            return false;
        }
        if std::fs::rename(&tmp, to).is_ok() {
            return true;
        }
        let _ = std::fs::rename(&tmp, from);
        return false;
    }
    !exists(to) && std::fs::rename(from, to).is_ok()
}

/// The DS copy's tag's "archive " line naming the zip by its whole path,
/// as DSperate writes it (retag)
fn retag(tag: &Path, zip: &Path) {
    let Ok(buf) = std::fs::read(tag) else { return };
    let text = String::from_utf8_lossy(&buf[..buf.len().min(8191)]).into_owned();
    let Some(at) = text.find("\narchive ").map(|i| i + "\narchive ".len()) else { return };
    let Some(end) = text[at..].find('\n').map(|i| at + i) else { return };
    let real = std::fs::canonicalize(zip).unwrap_or_else(|_| zip.to_path_buf());
    let out = format!("{}{}{}", &text[..at], real.display(), &text[end..]);
    let tmp = PathBuf::from(format!("{}.zyperos-rn", tag.display()));
    if std::fs::write(&tmp, out).is_err() || std::fs::rename(&tmp, tag).is_err() {
        let _ = std::fs::remove_file(&tmp);
    }
}

/// What a rename did (gr_done)
#[derive(Serialize, Debug, Default)]
pub struct Done {
    pub game_moved: bool,
    pub moved: usize,
    pub copied: usize,
    pub failed: usize,
    pub es_list: bool,
}

/// The plan carried out: the game first, and nothing else if it stays
/// (gr_plan_run)
pub fn run(p: &Plan) -> Done {
    let mut d = Done::default();
    let Some((from, to, _)) = p.pairs.first() else { return d };
    d.game_moved = move_to(from, to);
    if !d.game_moved {
        d.failed = 1;
        return d;
    }
    for (from, to, copy) in &p.pairs[1..] {
        if let Some(dir) = to.parent() {
            let _ = std::fs::create_dir(dir);
        }
        let ok = if *copy { copy_file(from, to) } else { move_to(from, to) };
        match (ok, copy) {
            (false, _) => d.failed += 1,
            (true, true) => d.copied += 1,
            (true, false) => d.moved += 1,
        }
    }
    if let Some(i) = p.ds_tag {
        retag(&p.pairs[i].1, &p.pairs[0].1);
    }
    d.es_list = es_list_rename(&p.roms, &p.folder, &p.file, &p.name, &p.new_file, &p.es);
    d
}

/// The library following the game to its new file and name (gr_follow):
/// its row, favorite, own settings, art sources and play sessions
pub fn follow(lib: &Connection, folder: &str, tag: &str, file: &str, name: &str, new_file: &str, new_name: &str) -> rusqlite::Result<usize> {
    let n = lib.execute("UPDATE OR REPLACE games SET file=?1, title='', renamed=1, es=NULL WHERE folder=?2 AND file=?3", params![new_file, folder, file])?;
    // a file renamed shows its new name: no player's name, under either
    if has_table(lib, "user_titles")? {
        lib.execute("DELETE FROM user_titles WHERE folder=?1 AND file IN (?2, ?3)", params![folder, file, new_file])?;
    }
    Ok(n + move_keys(lib, folder, tag, file, name, new_file, new_name)?)
}

/// The library following a game whose file alone changed, its name kept
/// (Compress: a .cue made a .chd): its row and the player's name for it
/// as they are, its settings, favorite, art sources and sessions
pub fn refile(lib: &Connection, folder: &str, tag: &str, file: &str, name: &str, new_file: &str) -> rusqlite::Result<usize> {
    let n = lib.execute("UPDATE OR REPLACE games SET file=?1 WHERE folder=?2 AND file=?3", params![new_file, folder, file])?;
    if has_table(lib, "user_titles")? {
        lib.execute("UPDATE OR REPLACE user_titles SET file=?1 WHERE folder=?2 AND file=?3", params![new_file, folder, file])?;
    }
    Ok(n + move_keys(lib, folder, tag, file, name, new_file, name)?)
}

/// The settings keys a game keeps by its file and name, moved
fn move_keys(lib: &Connection, folder: &str, tag: &str, file: &str, name: &str, new_file: &str, new_name: &str) -> rusqlite::Result<usize> {
    let mv = |a: String, b: String| if a == b { Ok(0) } else { lib.execute("UPDATE OR REPLACE settings SET key=?1 WHERE key=?2", params![b, a]) };
    let mut n = mv(format!("fav.{tag}\t{file}"), format!("fav.{tag}\t{new_file}"))?;
    for pre in ["pak", "map", "stick", "hotkeys", "rumble", "lstick", "cheats", "cheats-asked", "cheats-crash"] {
        n += mv(format!("{pre}.{tag}.{file}"), format!("{pre}.{tag}.{new_file}"))?;
    }
    for pre in ["artsrc", "artbefore"] {
        n += mv(format!("{pre}.{folder}/{name}"), format!("{pre}.{folder}/{new_name}"))?;
    }
    // sess.<start>.<t0>.<tag>\t<file>, collected first, then moved
    let keys: Vec<String> = lib.prepare("SELECT key FROM settings WHERE key LIKE 'sess.%'")?.query_map([], |r| r.get(0))?.collect::<Result<_, _>>()?;
    for k in keys {
        let mut parts = k["sess.".len()..].splitn(3, '.');
        let (Some(_), Some(_), Some(rest)) = (parts.next(), parts.next(), parts.next()) else { continue };
        if rest.split_once('\t') == Some((tag, file)) {
            let keep = k.len() - file.len();
            n += mv(k.clone(), format!("{}{new_file}", &k[..keep]))?;
        }
    }
    Ok(n)
}

/// Each collection's line naming the game following it to `new_file`
/// (collect.c, coll_follow); how many lists changed
pub fn follow_collections(volume: &Path, folder: &str, file: &str, new_file: &str) -> usize {
    if file == new_file {
        return 0;
    }
    let dir = volume.join("Collections");
    let Ok(rd) = std::fs::read_dir(&dir) else { return 0 };
    let mut changed = 0;
    for e in rd.flatten() {
        let n = e.file_name().to_string_lossy().into_owned();
        if n.starts_with('.') || n.len() <= 4 || !n[n.len() - 4..].eq_ignore_ascii_case(".txt") {
            continue;
        }
        let Ok(bytes) = std::fs::read(e.path()) else { continue };
        let text = String::from_utf8_lossy(&bytes);
        let text = text.strip_prefix('\u{feff}').unwrap_or(&text);
        let mut lines: Vec<String> = text.split('\n').map(|l| l.trim_end_matches('\r').to_string()).collect();
        while lines.last().is_some_and(|l| l.is_empty()) {
            lines.pop();
        }
        let mut any = false;
        for l in lines.iter_mut() {
            if let Some(f) = crate::carddel::line_folder(l, folder, file) {
                *l = format!("/Roms/{f}/{new_file}");
                any = true;
            }
        }
        if !any {
            continue;
        }
        let tmp = e.path().with_extension("txt.zyperos-tmp");
        let out: String = lines.iter().map(|l| format!("{l}\n")).collect();
        if std::fs::write(&tmp, out).is_ok() && std::fs::rename(&tmp, e.path()).is_ok() {
            changed += 1;
        } else {
            let _ = std::fs::remove_file(&tmp);
        }
    }
    changed
}

/// What Rename did to a card's game
#[derive(Serialize, Debug)]
pub struct Renamed {
    pub done: Done,
    pub new_file: String,
    pub new_name: String,
    pub rows: usize,
    pub lists: usize,
    /// It took a name to show, its file as it was
    pub shown: bool,
}

/// Rename on a card at `volume` (gamern_screen.c, game_rename): a game
/// whose file keeps its name takes `typed` as the name it shows; any other
/// is renamed with everything the handheld keeps of it, then its library
/// rows and collection lines follow
pub fn rename(volume: &Path, tag: &str, folder: &str, file: &str, typed: &str) -> Result<Renamed, Why> {
    let all = crate::cardgames::list(volume);
    let me = all.iter().find(|g| g.tag == tag && g.folder == folder && g.file == file).ok_or(Why::Gone)?;
    let core = crate::games::shelf_core(me.tag);
    let lib = crate::carddel::open_library(volume).ok();
    if shown_only(&core, &me.file, me.dir()) {
        let lib = lib.ok_or(Why::NotSaved)?;
        shown_set(&lib, me.folder, &me.file, &me.name, typed)?;
        return Ok(Renamed { done: Done::default(), new_file: me.file.clone(), new_name: me.name.clone(), rows: 1, lists: 0, shown: true });
    }
    let hooked_of = |f: &str| crate::games::SHELVES.iter().any(|s| s.folder == f && s.exts.contains(&"scummvm"));
    let others: Vec<Other> = all
        .iter()
        .filter(|g| !(g.folder == me.folder && g.file == me.file))
        .map(|g| Other { folder: g.folder.to_string(), file: g.file.clone(), name: g.name.clone(), hooked: hooked_of(g.folder), dir: g.dir() })
        .collect();
    let g = Game { folder: me.folder, tag: me.tag, core: &core, file: &me.file, name: &me.name, dir: me.dir(), hooked: hooked_of(me.folder) };
    let p = plan(&Card::of(volume, false), &g, &others, typed)?;
    let done = run(&p);
    if !done.game_moved {
        return Err(Why::Gone);
    }
    let rows = lib.map_or(Ok(0), |l| follow(&l, me.folder, me.tag, &me.file, &me.name, &p.new_file, &p.new_name)).unwrap_or(0);
    let lists = follow_collections(volume, me.folder, &me.file, &p.new_file);
    Ok(Renamed { done, new_file: p.new_file, new_name: p.new_name, rows, lists, shown: false })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn touch(p: &Path) {
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, b"x").unwrap();
    }

    #[test]
    fn names_as_the_handheld_takes_them() {
        assert_eq!(name_ok("  Chrono Trigger  ").as_deref(), Some("Chrono Trigger"));
        for bad in ["", "   ", ".hidden", "end.", "a/b", "a:b", "a?b", "a\u{1}b"] {
            assert_eq!(name_ok(bad), None, "{bad:?}");
        }
        assert_eq!(name_ok(&"x".repeat(161)), None);
        assert!(!renames("fbneo", "mslug.zip", 0) && !renames("mame2003_plus", "a.zip", 0) && !renames("flycast2021", "a.zip", 0));
        assert!(renames("flycast2021", "a.chd", 0) && renames("snes9x", "a.sfc", 0) && !renames("snes9x", "neogeo.zip", 0));
        assert!(shown_only("fbneo", "mslug.zip", 0) && !shown_only("snes9x", "a.sfc", 0));
        assert_eq!(lib_title("Legend of Zelda, The - A Link (USA) [!]"), "The Legend of Zelda - A Link");
        assert_eq!(lib_title("(Disc 1)"), "(Disc 1)");
        assert_eq!(title_text("  a \t b\n"), "a b");
    }

    /// A disc game's file, sheet-side file, save, state, media, set and ES
    /// picture move; its gamelist entry follows; a save another game's stem
    /// shares is copied
    #[test]
    fn a_game_renamed_with_what_it_keeps() {
        let v = std::env::temp_dir().join(format!("zyperos-cardrn-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        let ps = v.join("Roms/PS");
        for f in ["A.cue", "A.sbi", ".media/A.png", ".cheevos/A.set", "images/A-image.png", "images/other.png"] {
            touch(&ps.join(f));
        }
        for f in ["Saves/A.srm", "Saves/A.srm.bak2", ".userdata/shared/.zyperos/PS/A.cue.1.state", ".userdata/shared/.zyperos/PS/A.cue.1.state.bak"] {
            touch(&v.join(f));
        }
        std::fs::write(ps.join("gamelist.xml"), "<gameList>\n<game><path>./A.cue</path><image>./images/A-image.png</image><thumbnail>./images/other.png</thumbnail></game>\n<game><path>./B.cue</path></game>\n</gameList>\n").unwrap();
        let card = Card::of(&v, false);
        let g = Game { folder: "PS", tag: "PS", core: "pcsx_rearmed", file: "A.cue", name: "A", dir: 0, hooked: false };
        let others = vec![Other { folder: "PS".into(), file: "B.cue".into(), name: "B".into(), hooked: false, dir: 0 }];
        assert!(matches!(plan(&card, &g, &others, "B"), Err(Why::Taken(_))));
        assert_eq!(plan(&card, &g, &others, "A").unwrap_err(), Why::Same);
        assert_eq!(plan(&card, &g, &others, "a/b").unwrap_err(), Why::BadName);
        let p = plan(&card, &g, &others, "Alpha").unwrap();
        assert_eq!(p.new_file, "Alpha.cue");
        let d = run(&p);
        assert!(d.game_moved && d.failed == 0 && d.es_list, "{d:?}");
        for f in ["Alpha.cue", "Alpha.sbi", ".media/Alpha.png", ".cheevos/Alpha.set", "images/Alpha-image.png", "images/other.png"] {
            assert!(ps.join(f).exists(), "{f}");
        }
        assert!(!ps.join("A.cue").exists() && v.join("Saves/Alpha.srm").exists() && !v.join("Saves/A.srm").exists());
        assert!(v.join(".userdata/shared/.zyperos/PS/Alpha.cue.1.state").exists());
        // the older ones kept beside them, with them
        assert!(v.join("Saves/Alpha.srm.bak2").exists() && !v.join("Saves/A.srm.bak2").exists());
        assert!(v.join(".userdata/shared/.zyperos/PS/Alpha.cue.1.state.bak").exists());
        assert_eq!(
            std::fs::read_to_string(ps.join("gamelist.xml")).unwrap(),
            "<gameList>\n<game><path>./Alpha.cue</path><image>./images/Alpha-image.png</image><thumbnail>./images/other.png</thumbnail></game>\n<game><path>./B.cue</path></game>\n</gameList>\n"
        );
        let _ = std::fs::remove_dir_all(&v);
    }

    /// Its row, favorite, settings and sessions follow; a game whose file
    /// keeps its name takes a name to show, and its own back when emptied
    #[test]
    fn the_library_follows() {
        let c = Connection::open_in_memory().unwrap();
        c.execute_batch("CREATE TABLE games(folder TEXT, file TEXT, title TEXT NOT NULL DEFAULT '', renamed INTEGER, es TEXT, PRIMARY KEY(folder,file)); CREATE TABLE settings(key TEXT PRIMARY KEY, value TEXT); CREATE TABLE user_titles(folder TEXT, file TEXT, title TEXT, PRIMARY KEY(folder,file));").unwrap();
        c.execute("INSERT INTO games(folder,file,title) VALUES('GB','a.gb','A'),('ARC','ms.zip','Metal Slug')", []).unwrap();
        for k in ["fav.GB\ta.gb", "map.GB.a.gb", "sess.1.2.GB\ta.gb", "sess.1.2.GB\ta.gbc", "artsrc.GB/a"] {
            c.execute("INSERT INTO settings VALUES(?1,'1')", params![k]).unwrap();
        }
        assert_eq!(follow(&c, "GB", "GB", "a.gb", "a", "b.gb", "b").unwrap(), 5);
        let keys: Vec<String> = c.prepare("SELECT key FROM settings ORDER BY key").unwrap().query_map([], |r| r.get(0)).unwrap().map(|x| x.unwrap()).collect();
        assert_eq!(keys, vec!["artsrc.GB/b", "fav.GB\tb.gb", "map.GB.b.gb", "sess.1.2.GB\ta.gbc", "sess.1.2.GB\tb.gb"]);
        let (file, title): (String, String) = c.query_row("SELECT file, title FROM games WHERE folder='GB'", [], |r| Ok((r.get(0)?, r.get(1)?))).unwrap();
        assert_eq!((file.as_str(), title.as_str()), ("b.gb", ""));

        shown_set(&c, "ARC", "ms.zip", "ms", "Metal Slug X").unwrap();
        assert_eq!(user_title(&c, "ARC", "ms.zip").unwrap(), "Metal Slug X");
        assert_eq!(shown_set(&c, "ARC", "ms.zip", "ms", "Metal Slug X"), Err(Why::Same));
        shown_set(&c, "ARC", "ms.zip", "ms", "Metal Slug").unwrap();
        assert_eq!(user_title(&c, "ARC", "ms.zip").unwrap(), "");

        let v = std::env::temp_dir().join(format!("zyperos-cardrn-c-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        std::fs::create_dir_all(v.join("Collections")).unwrap();
        std::fs::write(v.join("Collections/X.txt"), "/Roms/gb/a.gb\n/Roms/GB/c.gb\n").unwrap();
        assert_eq!(follow_collections(&v, "GB", "a.gb", "b.gb"), 1);
        assert_eq!(std::fs::read_to_string(v.join("Collections/X.txt")).unwrap(), "/Roms/gb/b.gb\n/Roms/GB/c.gb\n");
        let _ = std::fs::remove_dir_all(&v);
    }
}
