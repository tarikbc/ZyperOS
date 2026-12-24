//! The games on the card, as its shelves list them: each shelf's folder under
//! Roms read by the handheld's own rules (src/library.c, lib_scan_listing),
//! so the Card list holds what the handheld shows and nothing else. A file of
//! a type the shelf takes is a game; a folder is a game of its own when it is
//! one (a disc set, a ScummVM game), else a folder of games read the same
//! way; EmulationStation's picture folders are never looked in; the discs a
//! loose .m3u names are that .m3u's, not games of their own (src/sheet.c).
//!
//! Each game's size is its files as Delete Game takes them (src/gamedel.c):
//! a game that is a folder, the folder; a sheet, the files it names too; and
//! the files kept beside one by its stem (src/sheet.c, sheet_sides).

use std::path::Path;

use serde::Serialize;

use crate::games::SHELVES;

/// How deep folders in folders are read (library.h, LIB_DEPTH)
const DEPTH: usize = 8;

/// A folder's disc images, in launch preference (library.c, SET_EXTS)
const SET_EXTS: &[&str] = &["m3u", "chd", "cue", "gdi", "cdi", "ccd", "toc", "iso", "img", "pbp", "mdf", "cbn", "bin", "mds"];
/// The sheets: files naming the others of their set (SHEET_EXTS)
const SHEET_EXTS: &[&str] = &["m3u", "cue", "gdi", "ccd", "toc", "mds"];
/// What only a disc is (shelf_discs)
const DISC_ONLY: &[&str] = &["m3u", "chd", "cue", "gdi", "cdi", "ccd", "toc", "iso", "pbp", "mdf", "cbn", "mds"];
/// A hook: a file that names its folder's game for the core (HOOK_EXTS)
const HOOK_EXTS: &[&str] = &["scummvm"];
/// What EmulationStation and MinUI keep pictures in (lib_es_media_dir, art_folder)
const ART_DIRS: &[&str] = &[
    "images", "videos", "media", "manuals", "downloaded_images", "downloaded_videos", "downloaded_media", "boxart",
    "box2dfront", "box3d", "covers", "marquees", "wheel", "snap", "snaps", "screenshots", "titles", "titleshots",
    "fanart", "thumbnails", "mixart", "imgs",
];
/// A sheet is read this far (sheet.h, SHEET_MAX)
const SHEET_MAX: u64 = 64 * 1024;

/// A game on the card
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct CardGame {
    /// Its shelf's tag and Roms folder
    pub tag: &'static str,
    pub folder: &'static str,
    /// Its launch path under Roms/<folder>, "/" between its parts: the key
    /// the handheld keeps everything of it by
    pub file: String,
    /// Its name: the file's stem, or its folder's for a game that is one
    pub name: String,
    /// Its launch file on the card
    pub path: String,
    /// Its files' bytes, and how many
    pub bytes: u64,
    pub files: usize,
    /// Discs, for a game of more than one
    pub discs: usize,
    /// It is a folder of its own (a disc set, a ScummVM game)
    pub own: bool,
    /// When it came onto the card, seconds since 1970: its file's date, or
    /// its folder's for a game that is one, as Recently Added has it
    /// (library.c, lib_added)
    pub added: Option<i64>,
    /// Beside it, for the card list (cardinfo::facts): its box art's and
    /// video's bytes, its saves and states, and whether it's a favorite
    pub art: Option<u64>,
    pub video: Option<u64>,
    pub saves: usize,
    pub favorite: bool,
    /// The files its sheet names that aren't on the card (cardprob)
    pub missing: Vec<String>,
    /// Its other problems, with what their fixes need (cardprob::Problem)
    pub problems: Vec<crate::cardprob::Problem>,
}

impl CardGame {
    /// The length of the folders of games it is kept in, before its own
    /// part (the handheld's game_entry.dir): "RPGs" of "RPGs/FF7.chd", and
    /// of "RPGs/FF7/ff7.cue" for a game that is its folder; 0 at the top
    pub fn dir(&self) -> usize {
        let parent = |f: &str| f.rfind('/').map_or("", |i| &f[..i]).to_string();
        let kept = if self.own { parent(&parent(&self.file)) } else { parent(&self.file) };
        kept.len()
    }
}

fn ext_of(name: &str) -> Option<&str> {
    let base = name.rsplit('/').next().unwrap_or(name);
    match base.rfind('.') {
        Some(i) if i > 0 => Some(&base[i + 1..]),
        _ => None,
    }
}

fn ext_index(name: &str, list: &[&str]) -> Option<usize> {
    let e = ext_of(name)?;
    list.iter().position(|x| x.eq_ignore_ascii_case(e))
}

fn allowed(name: &str, exts: &[&str]) -> bool {
    exts.is_empty() || ext_of(name).is_some_and(|e| exts.iter().any(|x| x.eq_ignore_ascii_case(e)))
}

fn stem(name: &str) -> &str {
    match name.rfind('.') {
        Some(i) if i > 0 => &name[..i],
        _ => name,
    }
}

/// A folder's entries in the listing's order, none hidden: name, a folder
#[derive(Default)]
struct DirList {
    names: Vec<String>,
    dirs: Vec<Option<bool>>,
}

fn dir_read(path: &Path) -> Option<DirList> {
    let mut l = DirList::default();
    for e in std::fs::read_dir(path).ok()?.flatten() {
        let name = e.file_name().to_string_lossy().into_owned();
        if name.starts_with('.') {
            continue;
        }
        // a link is what it leads to, as stat has it (library.c, entry_type)
        let kind = e.file_type().ok().and_then(|t| {
            if t.is_symlink() { std::fs::metadata(e.path()).ok().map(|m| m.file_type()) } else { Some(t) }
        });
        l.dirs.push(kind.and_then(|t| if t.is_dir() { Some(true) } else if t.is_file() { Some(false) } else { None }));
        l.names.push(name);
    }
    Some(l)
}

/// What a disc image says it is a disc of (library.c, set_key)
fn set_key(name: &str) -> String {
    let end = stem(name);
    let mut out = String::new();
    for (i, c) in end.char_indices() {
        if i > 0 && (c == '(' || c == '[') {
            break;
        }
        let c = c.to_ascii_lowercase();
        if c.is_ascii_lowercase() || c.is_ascii_digit() || !c.is_ascii() {
            out.push(c);
        }
    }
    let digits = out.trim_end_matches(|c: char| c.is_ascii_digit()).len();
    if digits == out.len() {
        return out;
    }
    for m in ["disc", "disk", "cd", "track", "side"] {
        if out[..digits].ends_with(m) {
            out.truncate(digits - m.len());
            return out;
        }
    }
    out
}

/// A folder's disc images (library.c, set_info)
#[derive(Default)]
struct SetInfo {
    pick: String,
    games: usize,
    m3u: bool,
    eboot: bool,
    tracks: bool,
    images: usize,
    key: String,
}

fn key_add(keys: &mut Vec<String>, n: &mut usize, key: &str) {
    if *n > 2 {
        return;
    }
    if keys.iter().any(|k| k == key) {
        return;
    }
    if *n < 2 {
        keys.push(key.to_string());
        *n += 1;
    } else {
        *n = 3;
    }
}

fn set_read(l: &DirList) -> SetInfo {
    let mut s = SetInfo::default();
    let (mut strong, mut weak) = (Vec::new(), Vec::new());
    let (mut ns, mut nw, mut best, mut nstrong, mut nweak) = (0, 0, usize::MAX, 0, 0);
    let mut sheet = false;
    for (i, name) in l.names.iter().enumerate() {
        let Some(r) = ext_index(name, SET_EXTS) else { continue };
        if l.dirs[i] != Some(false) {
            continue;
        }
        if r < best || (r == best && name.to_lowercase() < s.pick.to_lowercase()) {
            best = r;
            s.pick = name.clone();
        }
        if ext_index(name, SHEET_EXTS).is_some() {
            sheet = true;
        }
        if SET_EXTS[r] == "m3u" {
            s.m3u = true;
        }
        if name.eq_ignore_ascii_case("EBOOT.PBP") {
            s.eboot = true;
        }
        let key = set_key(name);
        if SET_EXTS[r] == "bin" || SET_EXTS[r] == "img" {
            key_add(&mut weak, &mut nw, &key);
            nweak += 1;
        } else {
            key_add(&mut strong, &mut ns, &key);
            nstrong += 1;
        }
    }
    if !sheet {
        for k in weak.iter().take(2) {
            key_add(&mut strong, &mut ns, k);
        }
        if nw > 2 {
            ns = 3;
        }
    }
    s.games = ns.min(2);
    s.tracks = sheet && nweak > 0;
    s.images = nstrong + if sheet { 0 } else { nweak };
    if s.games == 1 {
        s.key = strong[0].clone();
    }
    s
}

/// Whether a folder of disc images is that game's own (set_is_game)
fn set_is_game(s: &SetInfo, folder: &str) -> bool {
    if s.pick.is_empty() {
        return false;
    }
    if s.m3u || s.eboot {
        return true;
    }
    if s.games != 1 {
        return false;
    }
    if s.images >= 2 || s.tracks {
        return true;
    }
    set_key(folder) == s.key
}

/// A ScummVM game folder's launch file: its hook, else its first file (hook_pick)
fn hook_pick(l: &DirList) -> Option<String> {
    let (mut hook, mut first): (Option<&String>, Option<&String>) = (None, None);
    for (i, name) in l.names.iter().enumerate() {
        if l.dirs[i] != Some(false) {
            continue;
        }
        let pick = if ext_index(name, HOOK_EXTS).is_some() { &mut hook } else { &mut first };
        if pick.is_none_or(|p| name.to_lowercase() < p.to_lowercase()) {
            *pick = Some(name);
        }
    }
    hook.or(first).cloned()
}

struct Walk<'a> {
    exts: &'a [&'a str],
    hooked: bool,
    scripts: bool,
    discs: bool,
    /// Each game: its launch path, its name, and whether it is a folder
    out: Vec<(String, String, bool)>,
}

fn join(rel: &str, name: &str) -> String {
    if rel.is_empty() { name.to_string() } else { format!("{rel}/{name}") }
}

/// One folder of a shelf, read (walk_folder): how many games it holds
fn walk_folder(w: &mut Walk, abs: &Path, rel: &str, l: &DirList, depth: usize) -> usize {
    let first = w.out.len();
    let mut added = 0;
    for (i, name) in l.names.iter().enumerate() {
        if l.dirs[i] != Some(false) || !allowed(name, w.exts) {
            continue;
        }
        w.out.push((join(rel, name), stem(name).to_string(), false));
        added += 1;
    }
    let files_n = w.out.len();
    for (i, name) in l.names.iter().enumerate() {
        if l.dirs[i] != Some(true) || ART_DIRS.iter().any(|d| d.eq_ignore_ascii_case(name)) {
            continue;
        }
        let full = abs.join(name);
        let sub = join(rel, name);
        let Some(inside) = dir_read(&full) else { continue };
        // a folder with a game file of its own name beside it is that game's
        let shadowed = w.out[first..files_n].iter().any(|(_, n, _)| n.eq_ignore_ascii_case(name));
        let game = if w.hooked {
            hook_pick(&inside)
        } else {
            let s = set_read(&inside);
            let game = !s.pick.is_empty() && if w.scripts || !w.discs { w.scripts } else { set_is_game(&s, name) };
            game.then_some(s.pick)
        };
        if let Some(launch) = game {
            if !shadowed {
                w.out.push((join(rel, &format!("{name}/{launch}")), name.clone(), true));
                added += 1;
            }
        } else if !w.scripts && depth < DEPTH {
            added += walk_folder(w, &full, &sub, &inside, depth + 1);
        }
    }
    added
}

/// A name a sheet gives, against the sheet's folder: the path in the
/// console's folder, or none for one that leaves it (sheet.c, sheet_join)
fn sheet_join(dir: &str, name: &str) -> Option<String> {
    let b = name.as_bytes();
    if name.is_empty() || b[0] == b'/' || b[0] == b'\\' || (b.len() > 1 && b[0].is_ascii_alphabetic() && b[1] == b':') {
        return None;
    }
    let whole = join(dir, name).replace('\\', "/");
    let mut parts = Vec::new();
    for p in whole.split('/') {
        match p {
            "" | "." => {}
            ".." => return None,
            p => parts.push(p),
        }
    }
    (!parts.is_empty()).then(|| parts.join("/"))
}

/// The quoted string at the front of `p`, or its run up to whitespace, and
/// what is after it (sheet.c, token)
fn token(p: &str) -> (String, &str) {
    let p = p.trim_start_matches([' ', '\t']);
    if let Some(q) = p.strip_prefix('"') {
        match q.find('"') {
            Some(e) => (q[..e].to_string(), &q[e + 1..]),
            None => (q.to_string(), ""),
        }
    } else {
        let e = p.find([' ', '\t']).unwrap_or(p.len());
        (p[..e].to_string(), &p[e..])
    }
}

fn ext_is(name: &str, ext: &str) -> bool {
    ext_of(name).is_some_and(|e| e.eq_ignore_ascii_case(ext))
}

pub(crate) fn sheet_is(name: &str) -> bool {
    ["cue", "gdi", "toc", "m3u"].iter().any(|e| ext_is(name, e))
}

/// What the sheet at `rel` in the console's folder `root` names, as paths in
/// that folder, an .m3u's sheets read for their tracks too at `depth` 0
/// (sheet.c, sheet_read). True when a name leads out of the folder, which
/// Delete Game refuses (its sheet_names.outside)
pub(crate) fn sheet_read(root: &Path, rel: &str, names: &mut Vec<String>, depth: usize) -> bool {
    let mut outside = false;
    use std::io::Read;
    let dir = rel.rfind('/').map_or("", |i| &rel[..i]);
    let (m3u, gdi) = (ext_is(rel, "m3u"), ext_is(rel, "gdi"));
    let mut buf = Vec::new();
    let Ok(f) = std::fs::File::open(root.join(rel)) else { return false };
    if f.take(SHEET_MAX).read_to_end(&mut buf).is_err() {
        return false;
    }
    let text = String::from_utf8_lossy(&buf);
    let mut add = |raw: &str| match sheet_join(dir, raw) {
        Some(r) => {
            if !names.iter().any(|n| n.eq_ignore_ascii_case(&r)) {
                names.push(r);
            }
        }
        None => outside = true,
    };
    for (i, line) in text.split(['\r', '\n']).filter(|l| !l.is_empty()).enumerate() {
        let mut p = line.trim_start_matches([' ', '\t']);
        if i == 0 {
            p = p.strip_prefix('\u{feff}').unwrap_or(p);
        }
        if p.is_empty() {
            continue;
        }
        if m3u {
            if !p.starts_with('#') {
                let w = p.trim_end_matches([' ', '\t']);
                if !w.is_empty() {
                    add(w);
                }
            }
            continue;
        }
        if gdi {
            let (mut rest, mut word, mut k) = (p, String::new(), 0);
            while k < 5 && !rest.is_empty() {
                (word, rest) = token(rest);
                rest = rest.trim_start_matches([' ', '\t']);
                k += 1;
            }
            if k == 5 && !word.is_empty() {
                add(&word);
            }
            continue;
        }
        let up = p.to_ascii_uppercase();
        let after = ["FILE", "DATAFILE", "AUDIOFILE"].iter().find_map(|k| {
            up.starts_with(k).then(|| &p[k.len()..]).filter(|r| r.starts_with([' ', '\t']))
        });
        let Some(after) = after else { continue };
        let after = after.trim_start_matches([' ', '\t']);
        let word = if after.starts_with('"') {
            token(after).0
        } else {
            // unquoted: the line less its last word, the type
            let w = after.trim_end_matches([' ', '\t']);
            match w.rfind([' ', '\t']) {
                Some(i) => w[..i].trim_end_matches([' ', '\t']).to_string(),
                None => w.to_string(),
            }
        };
        if !word.is_empty() {
            add(&word);
        }
    }
    if m3u && depth == 0 {
        let n = names.len();
        for i in 0..n {
            if sheet_is(&names[i]) && !ext_is(&names[i], "m3u") {
                let r = names[i].clone();
                outside |= sheet_read(root, &r, names, depth + 1);
            }
        }
    }
    outside
}

/// The lines of the .m3u at `rel` in the console's folder `root` that name
/// a disc, read as sheet_read reads them: each as written, and its path in
/// that folder, none for one that leads out of it (sheet_join). None for an
/// .m3u that can't be read
pub(crate) fn m3u_lines(root: &Path, rel: &str) -> Option<Vec<(String, Option<String>)>> {
    use std::io::Read;
    let dir = rel.rfind('/').map_or("", |i| &rel[..i]);
    let mut buf = Vec::new();
    std::fs::File::open(root.join(rel)).ok()?.take(SHEET_MAX).read_to_end(&mut buf).ok()?;
    let text = String::from_utf8_lossy(&buf);
    let mut out = Vec::new();
    for (i, line) in text.split(['\r', '\n']).filter(|l| !l.is_empty()).enumerate() {
        let mut p = line.trim_start_matches([' ', '\t']);
        if i == 0 {
            p = p.strip_prefix('\u{feff}').unwrap_or(p);
        }
        if p.is_empty() || p.starts_with('#') {
            continue;
        }
        let w = p.trim_end_matches([' ', '\t']);
        if !w.is_empty() {
            out.push((w.to_string(), sheet_join(dir, w)));
        }
    }
    Some(out)
}

/// The files kept beside a game's file by its stem (sheet.c, sheet_sides)
pub(crate) fn sheet_sides(file: &str) -> &'static [&'static str] {
    for (ext, with) in [("ccd", &["img", "sub"][..]), ("mds", &["mdf"][..]), ("mdf", &["mds"][..]), ("cue", &["sbi"][..])] {
        if ext_is(file, ext) {
            return with;
        }
    }
    &[]
}

/// A launch path whose loose .m3u is at the top of its folder of games
fn loose_m3u(file: &str, dir: usize) -> bool {
    let own = if dir > 0 { &file[dir + 1..] } else { file };
    !own.contains('/') && ext_index(own, SET_EXTS) == Some(0)
}

/// One shelf's games, as the handheld lists them
pub fn shelf(volume: &Path, tag: &'static str, folder: &'static str, exts: &[&str]) -> Vec<CardGame> {
    let root = volume.join("Roms").join(folder);
    let Some(top) = dir_read(&root) else { return Vec::new() };
    let mut w = Walk {
        exts,
        hooked: HOOK_EXTS.iter().any(|h| allowed(&format!("x.{h}"), exts)) && !exts.is_empty(),
        scripts: !exts.is_empty() && allowed("x.sh", exts),
        discs: exts.is_empty() || DISC_ONLY.iter().any(|d| allowed(&format!("x.{d}"), exts)),
        out: Vec::new(),
    };
    walk_folder(&mut w, &root, "", &top, 0);
    // the discs a loose .m3u names are its own (hide_m3u_discs)
    let mut claimed: Vec<String> = Vec::new();
    let mut m3u_discs = std::collections::HashMap::new();
    if allowed("x.m3u", exts) {
        for (file, _, _) in &w.out {
            let dir = file.rfind('/').unwrap_or(0);
            if !loose_m3u(file, dir) {
                continue;
            }
            let mut names = Vec::new();
            sheet_read(&root, file, &mut names, 1);
            m3u_discs.insert(file.clone(), names.len());
            claimed.extend(names.into_iter().map(|n| n.to_lowercase()));
        }
    }
    w.out
        .into_iter()
        .filter(|(file, _, _)| !(ext_index(file, SET_EXTS).is_some_and(|r| r > 0) && claimed.contains(&file.to_lowercase())))
        .map(|(file, name, own_folder)| {
            let path = root.join(&file);
            let (files, bytes) = game_files(&root, &file, &name, own_folder);
            let discs = m3u_discs.get(&file).copied().unwrap_or(1);
            let first = if own_folder { path.parent().unwrap_or(&path).to_path_buf() } else { path.clone() };
            let added = std::fs::metadata(&first)
                .and_then(|m| m.modified())
                .ok()
                .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
                .map(|d| d.as_secs() as i64);
            CardGame { tag, folder, path: path.display().to_string(), file, name, bytes, files, discs, own: own_folder, added, art: None, video: None, saves: 0, favorite: false, missing: Vec::new(), problems: Vec::new() }
        })
        .collect()
}

/// One of a game's files: its path in the console's folder, and its size,
/// none for one its sheet names that isn't there
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Part {
    pub name: String,
    pub bytes: Option<u64>,
}

/// Every file under `rel` in `root`, by its path there
fn tree_parts(root: &Path, rel: &str, depth: usize, out: &mut Vec<Part>) {
    let Ok(list) = std::fs::read_dir(root.join(rel)) else { return };
    let mut list: Vec<_> = list.flatten().collect();
    list.sort_by_key(|e| e.file_name().to_string_lossy().to_lowercase());
    for e in list {
        // (a computer's own files beside the game's: a Mac's "._" ones on exFAT)
        if e.file_name().to_string_lossy().starts_with("._") || e.file_name() == ".DS_Store" {
            continue;
        }
        let Ok(m) = e.metadata() else { continue };
        let name = join(rel, &e.file_name().to_string_lossy());
        if m.is_dir() && depth < DEPTH {
            tree_parts(root, &name, depth + 1, out);
        } else if m.is_file() {
            out.push(Part { name, bytes: Some(m.len()) });
        }
    }
}

/// A game's files, as Delete Game takes them: a game that is a folder, the
/// folder's; else its file, what its sheet names (there or not), and what
/// is kept beside it by its stem
pub fn game_parts(root: &Path, file: &str, name: &str, own_folder: bool) -> Vec<Part> {
    let mut out = Vec::new();
    if own_folder {
        if let Some((dir, _)) = file.rsplit_once('/') {
            tree_parts(root, dir, 0, &mut out);
            return out;
        }
    }
    let mut named = vec![file.to_string()];
    if sheet_is(file) {
        sheet_read(root, file, &mut named, 0);
    }
    let dir = file.rfind('/').map_or(String::new(), |i| file[..=i].to_string());
    let sides: Vec<String> = sheet_sides(file).iter().map(|side| format!("{dir}{name}.{side}")).collect();
    let mut seen = std::collections::HashSet::new();
    for p in named.iter().chain(&sides) {
        if !seen.insert(p.to_lowercase()) {
            continue;
        }
        let bytes = std::fs::metadata(root.join(p)).ok().filter(|m| m.is_file()).map(|m| m.len());
        // a side file is the game's only when it is there
        if bytes.is_some() || !sides.contains(p) {
            out.push(Part { name: p.clone(), bytes });
        }
    }
    out
}

fn game_files(root: &Path, file: &str, name: &str, own_folder: bool) -> (usize, u64) {
    game_parts(root, file, name, own_folder).iter().filter_map(|p| p.bytes).fold((0, 0), |(n, b), x| (n + 1, b + x))
}

/// Every shelf's games on the card at `volume`
pub fn list(volume: &Path) -> Vec<CardGame> {
    SHELVES.iter().flat_map(|s| shelf(volume, s.tag, s.folder, s.exts)).collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;

    fn card(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-cardgames-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        d
    }

    fn put(d: &Path, rel: &str, body: &[u8]) {
        let p = d.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, body).unwrap();
    }

    #[test]
    fn a_shelf_lists_as_the_handheld_does() {
        let d = card("ps1");
        let ps1 = &["cue", "chd", "pbp", "m3u", "ccd", "toc", "iso", "mdf", "cbn", "exe"][..];
        // a loose game, its sheet and track
        put(&d, "Roms/PlayStation/Tomba (USA).cue", b"FILE \"Tomba (USA).bin\" BINARY\n");
        put(&d, "Roms/PlayStation/Tomba (USA).bin", b"0123456789");
        // a playlist and the discs it names: one game
        put(&d, "Roms/PlayStation/FF7.m3u", b"#EXTM3U\r\nFF7 (Disc 1).chd\r\nFF7 (Disc 2).chd\r\n");
        put(&d, "Roms/PlayStation/FF7 (Disc 1).chd", b"aa");
        put(&d, "Roms/PlayStation/FF7 (Disc 2).chd", b"bb");
        // a disc set in a folder of its own: one game, launched by its best
        put(&d, "Roms/PlayStation/Parasite Eve/Parasite Eve (Disc 1).chd", b"111");
        put(&d, "Roms/PlayStation/Parasite Eve/Parasite Eve (Disc 2).chd", b"2222");
        // a folder of games, a folder of pictures, a save, a hidden file
        put(&d, "Roms/PlayStation/RPGs/Xenogears.chd", b"x");
        put(&d, "Roms/PlayStation/images/Tomba (USA).png", b"png");
        put(&d, "Roms/PlayStation/Tomba (USA).srm", b"save");
        put(&d, "Roms/PlayStation/._Tomba (USA).cue", b"mac");
        let mut got = shelf(&d, "PS1", "PlayStation", ps1);
        got.sort_by(|a, b| a.file.cmp(&b.file));
        fn row(g: &CardGame) -> (&str, &str, usize, u64, usize) {
            (g.file.as_str(), g.name.as_str(), g.files, g.bytes, g.discs)
        }
        assert_eq!(got.iter().map(row).collect::<Vec<_>>(), vec![
            ("FF7.m3u", "FF7", 3, 49, 2),
            ("Parasite Eve/Parasite Eve (Disc 1).chd", "Parasite Eve", 2, 7, 1),
            ("RPGs/Xenogears.chd", "Xenogears", 1, 1, 1),
            ("Tomba (USA).cue", "Tomba (USA)", 2, 40, 1),
        ]);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn scummvm_games_are_folders() {
        let d = card("scumm");
        put(&d, "Roms/ScummVM/Sky/sky.scummvm", b"sky");
        put(&d, "Roms/ScummVM/Sky/sky.dnr", b"data");
        let got = shelf(&d, "SCUMMVM", "ScummVM", &["scummvm"]);
        assert_eq!(got.len(), 1);
        assert_eq!((got[0].file.as_str(), got[0].name.as_str(), got[0].files, got[0].bytes), ("Sky/sky.scummvm", "Sky", 2, 7));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn sheets_read_as_the_handheld_reads_them() {
        assert_eq!(set_key("Final Fantasy VII (USA) (Disc 2).chd"), "finalfantasyvii");
        assert_eq!(set_key("ff7 cd1.bin"), "ff7");
        assert_eq!(set_key("megaman2.nes"), "megaman2");
        assert_eq!(sheet_join("", "..\\x.bin"), None);
        assert_eq!(sheet_join("Sub", ".\\a\\b.bin").as_deref(), Some("Sub/a/b.bin"));
        assert_eq!(sheet_join("", "C:\\x.bin"), None);
    }
}
