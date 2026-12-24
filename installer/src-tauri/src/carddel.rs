//! Delete Game from the computer: a card's game and everything the handheld
//! keeps of it, as its own Delete Game takes them (src/gamedel.c's
//! gd_plan_make, gd_plan_run and gd_forget_with, and what
//! src/gamedel_screen.c does after: the game's lines in the collections and
//! where its art came from). A port is never one: the installer lists none.

use std::path::{Path, PathBuf};

use rusqlite::{params, Connection, OpenFlags};
use serde::Serialize;

use crate::cardgames::{sheet_is, sheet_read, sheet_sides};

/// gamedel.h's GD_MAX and GD_PATH: a plan longer, or a path longer, is
/// refused as the handheld refuses it
const MAX: usize = 192;
const PATH: usize = 1200;

/// The boards' own sets, never deleted from a shelf (gamedel.c, BIOS_SETS)
const BIOS_SETS: &[&str] = &[
    "acpsx", "airlbios", "atpsx", "awbios", "bubsys", "cchip", "channelf", "coleco", "cpzn1", "cpzn2", "cvs", "decocass",
    "f355bios", "f355dlx", "fdsbios", "galgbios", "hng64", "hod2bios", "isgsm", "konamigx", "megaplay", "megatech",
    "midssio", "msx_msx", "namcoc69", "namcoc70", "namcoc75", "naomi", "naomi2", "naomigd", "neocdz", "neogeo", "ngp",
    "nmk004", "nss", "pgm", "playch10", "psarc95", "skns", "spec128", "spec1282a", "spectrum", "stvbios", "sys573",
    "taitofx1", "taitogn", "tps", "ym2608",
];

const SLOTS: &[&str] = &["auto", "1", "2", "3", "4", "5", "6", "undo"];
const MEDIA: &[&str] = &["png", "mp4", "png.part", "mp4.part", "mp4.snap", "mp4.snap.part", "png.sgdb", "png.tmp", "png.pick", "png.swap"];

/// The card's folders (gamedel.h, gd_card)
pub struct Card {
    pub roms: PathBuf,
    pub saves: PathBuf,
    pub states: PathBuf,
    pub cheats: Option<PathBuf>,
    /// Sync on: its saves and states stay (DESIGN.md 11.83)
    pub keep_saves: bool,
}

impl Card {
    /// A card's, as gamedel_screen.c names them
    pub fn of(volume: &Path, keep_saves: bool) -> Card {
        Card {
            roms: volume.join("Roms"),
            saves: volume.join("Saves"),
            states: volume.join(".userdata/shared/.zyperos"),
            cheats: Some(volume.join("Cheats")),
            keep_saves,
        }
    }
}

/// The game (gd_game), and every other game on the card (gd_other)
pub struct Game<'a> {
    pub folder: &'a str,
    pub tag: &'a str,
    pub core: &'a str,
    pub file: &'a str,
    pub name: &'a str,
    pub dir: usize,
    pub hooked: bool,
}

pub struct Other {
    pub folder: String,
    pub file: String,
    pub name: String,
    pub hooked: bool,
    pub dir: usize,
}

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Kind {
    File,
    Tree,
    EmptyDir,
}

#[derive(Debug)]
pub struct Plan {
    pub paths: Vec<(PathBuf, Kind)>,
    /// Paths another game shares, left
    pub kept: usize,
}

/// Why the handheld would refuse it
#[derive(Debug, PartialEq)]
pub enum Refused {
    Bios,
    Outside(String),
    TooMany,
}

fn ext_of(name: &str) -> Option<&str> {
    let base = base_of(name);
    match base.rfind('.') {
        Some(i) if i > 0 => Some(&base[i + 1..]),
        _ => None,
    }
}
fn ext_is(name: &str, ext: &str) -> bool {
    ext_of(name).is_some_and(|e| e.eq_ignore_ascii_case(ext))
}
fn base_of(path: &str) -> &str {
    path.rsplit('/').next().unwrap_or(path)
}
/// The base without its last extension, as Diatom names a save
fn stem_of(path: &str) -> &str {
    let b = base_of(path);
    match b.rfind('.') {
        Some(i) if i > 0 => &b[..i],
        _ => b,
    }
}

pub fn is_bios(file: &str) -> bool {
    !file.contains('/') && (ext_is(file, "zip") || ext_is(file, "7z")) && BIOS_SETS.iter().any(|b| stem_of(file).eq_ignore_ascii_case(b))
}

fn part_ok(s: &str) -> bool {
    !s.is_empty() && !s.starts_with('.') && !s.contains(['/', '\\', '\0'])
}

/// The launch path: one part, or a folder and the disc in it, after `dir`
/// bytes of the folders of games it is kept in (gamedel.c, file_ok). `disc`:
/// a playlist's disc, whose folder can be hidden from the library (".FF")
fn file_ok(f: &str, dir: usize, disc: bool) -> bool {
    if f.is_empty() || dir >= f.len() || (dir > 0 && f.as_bytes()[dir] != b'/') {
        return false;
    }
    let hidden = |s: &str| disc && s.strip_prefix('.').is_some_and(part_ok);
    if dir > 0 && !f[..dir].split('/').all(|s| part_ok(s) || hidden(s)) {
        return false;
    }
    let own = &f[if dir > 0 { dir + 1 } else { 0 }..];
    match own.find('/') {
        None => part_ok(own),
        Some(i) => part_ok(&own[..i]) && !own[i + 1..].contains('/') && part_ok(&own[i + 1..]),
    }
}

/// What the states folder calls a game (gamedel.c, state_base)
pub fn state_base<'a>(file: &'a str, name: &'a str, hooked: bool) -> &'a str {
    let base = base_of(file);
    if base.len() != file.len() && (hooked || base.eq_ignore_ascii_case("EBOOT.PBP")) {
        name
    } else {
        base
    }
}

struct Builder {
    paths: Vec<(PathBuf, Kind)>,
    kept: usize,
    bad: Option<Refused>,
}

impl Builder {
    fn add(&mut self, kind: Kind, path: PathBuf) {
        if self.bad.is_some() {
            return;
        }
        if self.paths.len() >= MAX || path.as_os_str().len() >= PATH {
            self.bad = Some(Refused::TooMany);
            return;
        }
        if !self.paths.iter().any(|(p, _)| *p == path) {
            self.paths.push((path, kind));
        }
    }
    /// A save, a state or its picture, and the older ones kept beside it (<name>.bak, .bak2...: the Migration
    /// Assistant's and a game's Saves section's, cardsaves.rs)
    fn save(&mut self, path: PathBuf) {
        let dir = path.parent().map(Path::to_path_buf);
        let baks = crate::cardinfo::backups_beside(&path);
        self.add(Kind::File, path);
        if let Some(dir) = dir {
            for (n, _) in baks {
                self.add(Kind::File, dir.join(n));
            }
        }
    }
}

/// The plan of what goes with it (gamedel.c, gd_plan_make)
pub fn plan(card: &Card, g: &Game, others: &[Other]) -> Result<Plan, Refused> {
    plan_of(card, g, others, false)
}

/// The game's own files alone, without what another game shares: step 1
/// of Delete's plan, for Compress's old files
pub fn game_files(card: &Card, g: &Game, others: &[Other]) -> Result<Plan, Refused> {
    plan_of(card, g, others, true)
}

fn plan_of(card: &Card, g: &Game, others: &[Other], only_game: bool) -> Result<Plan, Refused> {
    if !part_ok(g.folder) || !file_ok(g.file, g.dir, only_game) || !part_ok(g.name) {
        return Err(Refused::Outside(g.file.to_string()));
    }
    if is_bios(g.file) {
        return Err(Refused::Bios);
    }
    let romdir = card.roms.join(g.folder);
    let own_at = if g.dir > 0 { g.dir + 1 } else { 0 };
    let slash = g.file[own_at..].find('/').map(|i| own_at + i);
    let stem = stem_of(g.file);
    let sbase = state_base(g.file, g.name, g.hooked);
    let arcade_set = slash.is_none() && (ext_is(g.file, "zip") || ext_is(g.file, "7z"));
    let mut b = Builder { paths: Vec::new(), kept: 0, bad: None };

    let same = |a: &str, x: &str| a.eq_ignore_ascii_case(x);
    let shares_stem = |s: &str| others.iter().any(|o| same(stem_of(&o.file), s));
    let shares_name = |n: &str| others.iter().any(|o| o.folder == g.folder && same(&o.name, n));
    let shares_stem_in = |s: &str| others.iter().any(|o| o.folder == g.folder && same(stem_of(&o.file), s));
    let shares_state = |s: &str| others.iter().any(|o| o.folder == g.folder && same(state_base(&o.file, &o.name, o.hooked), s));
    let shares_file = |rel: &str| others.iter().any(|o| o.folder == g.folder && same(&o.file, rel));
    let mut ds_image: Option<PathBuf> = None;

    // 1. The game: a folder of its own whole; a file with what its sheet
    // names and what its format keeps beside it
    if let Some(slash) = slash {
        b.add(Kind::Tree, romdir.join(&g.file[..slash]));
    } else {
        b.add(Kind::File, romdir.join(g.file));
        let mut mine = Vec::new();
        let mut shared = Vec::new();
        if sheet_is(g.file) {
            if sheet_read(&romdir, g.file, &mut mine, 0) {
                return Err(Refused::Outside(g.file.to_string()));
            }
            // what each other loose sheet in the same folder of games names
            for o in others {
                let of = &o.file;
                let at = if g.dir > 0 { g.dir + 1 } else { 0 };
                if o.folder != g.folder || o.dir != g.dir || !of.starts_with(&g.file[..g.dir]) || of.len() < at || of[at..].contains('/') || !sheet_is(of) {
                    continue;
                }
                let mut theirs = Vec::new();
                sheet_read(&romdir, of, &mut theirs, 0);
                shared.extend(theirs);
            }
        }
        for m in &mine {
            if same(m, g.file) {
                continue;
            }
            if shared.iter().any(|t| same(t, m)) || shares_file(m) {
                b.kept += 1;
            } else {
                b.add(Kind::File, romdir.join(m));
            }
        }
        for with in sheet_sides(g.file) {
            let rel = format!("{}{}{stem}.{with}", &g.file[..g.dir], if g.dir > 0 { "/" } else { "" });
            if shares_file(&rel) {
                b.kept += 1;
            } else {
                b.add(Kind::File, romdir.join(&rel));
            }
        }
        // a NAOMI or Atomiswave set's folder of its name, holding the CHD
        if arcade_set && g.core.starts_with("flycast") {
            let dir = romdir.join(format!("{}{}{stem}", &g.file[..g.dir], if g.dir > 0 { "/" } else { "" }));
            if std::fs::symlink_metadata(&dir).is_ok_and(|m| m.is_dir()) && !shares_name(stem) {
                b.add(Kind::Tree, dir);
            }
        }
        // a zipped DS game's copy DSperate unpacked (src/dscache.h)
        if g.tag == "NDS" {
            if let Some(img) = ds_image_of(&romdir, g.file) {
                let theirs = others.iter().any(|o| o.folder == g.folder && ds_image_of(&romdir, &o.file).is_some_and(|x| x.to_string_lossy().eq_ignore_ascii_case(&img.to_string_lossy())));
                if theirs {
                    b.kept += 1;
                } else {
                    let s = img.display().to_string();
                    b.add(Kind::File, img.clone());
                    b.add(Kind::File, PathBuf::from(format!("{s}.tag")));
                    b.add(Kind::File, PathBuf::from(format!("{s}.part")));
                    ds_image = Some(img);
                }
            }
        }
    }

    if only_game {
        if let Some(bad) = b.bad {
            return Err(bad);
        }
        hold(&mut b.paths, card, &romdir)?;
        return Ok(Plan { paths: b.paths, kept: b.kept });
    }

    // 2. Its saves, flat in Saves/ by the stem, and the cores' own
    if card.keep_saves {
    } else if shares_stem(stem) {
        b.kept += 1;
    } else {
        for e in ["srm", "sav", "dsv"] {
            b.save(card.saves.join(format!("{stem}.{e}")));
        }
        for e in ["srm", "rtc"] {
            b.save(card.saves.join(g.folder).join(format!("{stem}.{e}")));
        }
        if g.core == "fbneo" {
            for e in ["nv", "hi", "fs", "memcard"] {
                b.add(Kind::File, card.saves.join("fbneo").join(format!("{stem}.{e}")));
            }
        }
        if g.core == "mame2003_plus" {
            for (d, e) in [("nvram", "nv"), ("hi", "hi"), ("cfg", "cfg"), ("diff", "dif")] {
                b.add(Kind::File, card.saves.join("mame2003-plus").join(d).join(format!("{stem}.{e}")));
            }
        }
        if arcade_set && g.core.starts_with("flycast") {
            for e in ["eeprom", "nvmem", "nvmem2"] {
                b.add(Kind::File, card.saves.join("reicast").join(format!("{}.{e}", g.file)));
            }
        }
        if ext_is(g.file, "pak") && g.core.contains("OpenBOR") {
            for e in ["sav", "hi", "scr", "cfg", "inp", "controls"] {
                b.add(Kind::File, card.saves.join("openbor/Saves").join(format!("{stem}.{e}")));
            }
        }
    }

    // 3. Its states and their pictures, and a DS game's Auto language
    let states = card.states.join(g.folder);
    if card.keep_saves {
    } else if shares_state(sbase) {
        b.kept += 1;
    } else {
        for s in SLOTS {
            b.save(states.join(format!("{sbase}.{s}.state")));
            b.save(states.join(format!("{sbase}.{s}.bmp")));
        }
        b.add(Kind::File, states.join(format!("{sbase}.auto.lang")));
    }

    // 4. Its cover, video and what a fetch left; 5. its achievement set
    let media = romdir.join(".media");
    let cheevos = romdir.join(".cheevos");
    if shares_name(g.name) {
        b.kept += 1;
    } else {
        for m in MEDIA {
            b.add(Kind::File, media.join(format!("{}.{m}", g.name)));
        }
        b.add(Kind::File, media.join(".before").join(format!("{}.png", g.name)));
        for e in ["set", "set.part", "none"] {
            b.add(Kind::File, cheevos.join(format!("{}.{e}", g.name)));
        }
    }
    // 6. Its cheats
    if let Some(cheats) = &card.cheats {
        let c = cheats.join(g.folder);
        if shares_stem_in(stem) {
            b.kept += 1;
        } else {
            b.add(Kind::File, c.join(format!("{stem}.cht")));
            b.add(Kind::Tree, c.join(".libretro").join(stem));
        }
        b.add(Kind::File, c.join(format!("{}.cht", base_of(g.file))));
        b.add(Kind::EmptyDir, c.join(".libretro"));
        b.add(Kind::EmptyDir, c);
    }
    b.add(Kind::EmptyDir, media.join(".before"));
    b.add(Kind::EmptyDir, media);
    b.add(Kind::EmptyDir, cheevos);
    b.add(Kind::EmptyDir, states);
    if ds_image.is_some() {
        if let Some(d) = ds_dir(&romdir, g.file) {
            b.add(Kind::EmptyDir, d);
        }
    }
    if let Some(bad) = b.bad {
        return Err(bad);
    }
    hold(&mut b.paths, card, &romdir)?;
    Ok(Plan { paths: b.paths, kept: b.kept })
}

/// DSperate's folder for a zip: beside it (dscache.h, dsc_dir)
fn ds_dir(romdir: &Path, file: &str) -> Option<PathBuf> {
    if !ext_is(file, "zip") {
        return None;
    }
    Some(match file.rfind('/') {
        Some(i) => romdir.join(&file[..i]).join(".dsperate"),
        None => romdir.join(".dsperate"),
    })
}
fn ds_image_of(romdir: &Path, file: &str) -> Option<PathBuf> {
    Some(ds_dir(romdir, file)?.join(format!("{}.nds", stem_of(file))))
}

enum In {
    Yes,
    Nothing,
    No,
}

/// Is `path` inside `root`, lexically and where links really go
/// (gamedel.c, inside)
fn inside(root: &Path, path: &Path, tree: bool) -> In {
    let Ok(rel) = path.strip_prefix(root) else { return In::No };
    if rel.as_os_str().is_empty() || rel.components().any(|c| !matches!(c, std::path::Component::Normal(_))) {
        return In::No;
    }
    let Ok(rr) = std::fs::canonicalize(root) else { return In::Nothing };
    if tree {
        let Ok(m) = std::fs::symlink_metadata(path) else { return In::Nothing };
        if !m.is_dir() {
            return In::No;
        }
        return match std::fs::canonicalize(path) {
            Ok(p) if p.starts_with(&rr) && p != rr => In::Yes,
            Ok(_) => In::No,
            Err(_) => In::Nothing,
        };
    }
    match path.parent().map(std::fs::canonicalize) {
        Some(Ok(p)) if p.starts_with(&rr) => In::Yes,
        Some(Ok(_)) => In::No,
        _ => In::Nothing,
    }
}

/// Every path held to its root, and the ones with nothing behind them
/// dropped but the game's own (gamedel.c, plan_hold)
fn hold(paths: &mut Vec<(PathBuf, Kind)>, card: &Card, romdir: &Path) -> Result<(), Refused> {
    let mut keep = Vec::new();
    for (i, (p, k)) in paths.drain(..).enumerate() {
        let root = [Some(romdir), Some(card.states.as_path()), Some(card.saves.as_path()), card.cheats.as_deref()]
            .into_iter()
            .flatten()
            .find(|r| p.starts_with(r) && p != *r);
        let r = root.map_or(In::No, |r| inside(r, &p, k == Kind::Tree));
        match r {
            In::No => return Err(Refused::Outside(p.display().to_string())),
            In::Nothing if i > 0 => {}
            _ => keep.push((p, k)),
        }
    }
    *paths = keep;
    Ok(())
}

/// What a delete did (gd_done)
#[derive(Serialize, Debug, Default)]
pub struct Done {
    pub game_gone: bool,
    pub files: usize,
    pub folders: usize,
    pub bytes: u64,
    pub failed: usize,
    pub kept: usize,
    /// The first that stayed, and why
    pub why: Option<String>,
}

impl Done {
    fn stayed(&mut self, p: &Path, e: &std::io::Error) {
        self.why.get_or_insert_with(|| format!("{}: {e}", p.display()));
    }
}

/// gamedel.c's TREE_DEPTH
const TREE_DEPTH: usize = 12;

fn tree_delete(dir: &Path, depth: usize, d: &mut Done) -> bool {
    if depth > TREE_DEPTH {
        return false;
    }
    let Ok(rd) = std::fs::read_dir(dir) else { return false };
    let mut ok = true;
    for e in rd.flatten() {
        let p = e.path();
        let Ok(m) = std::fs::symlink_metadata(&p) else { continue };
        if m.is_dir() {
            ok = tree_delete(&p, depth + 1, d) && ok;
        } else if let Err(e) = crate::unlink::file(&p) {
            d.stayed(&p, &e);
            ok = false;
        } else {
            d.files += 1;
            d.bytes += m.len();
        }
    }
    if let Err(e) = crate::unlink::dir(dir) {
        d.stayed(dir, &e);
        return false;
    }
    d.folders += 1;
    ok
}

#[derive(PartialEq)]
enum Went {
    NotThere,
    Went,
    Stayed,
}

fn run_one(path: &Path, kind: Kind, d: &mut Done) -> Went {
    let m = match std::fs::symlink_metadata(path) {
        Ok(m) => m,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Went::NotThere,
        Err(_) => return Went::Stayed,
    };
    match kind {
        Kind::Tree => {
            if m.is_dir() && tree_delete(path, 0, d) {
                Went::Went
            } else {
                Went::Stayed
            }
        }
        // one with something left in it stays, as it should
        Kind::EmptyDir => {
            if m.is_dir() && crate::unlink::dir(path).is_ok() {
                d.folders += 1;
                Went::Went
            } else {
                Went::NotThere
            }
        }
        Kind::File => {
            if m.is_dir() {
                Went::Stayed
            } else if let Err(e) = crate::unlink::file(path) {
                d.stayed(path, &e);
                Went::Stayed
            } else {
                d.files += 1;
                d.bytes += m.len();
                Went::Went
            }
        }
    }
}

/// The plan carried out: the game first, and nothing else if it stays
/// (gamedel.c, gd_plan_run)
pub fn run(p: &Plan) -> Done {
    let mut d = Done { kept: p.kept, ..Done::default() };
    let Some((first, kind)) = p.paths.first() else { return d };
    d.game_gone = run_one(first, *kind, &mut d) != Went::Stayed;
    if !d.game_gone {
        d.failed = 1;
        return d;
    }
    for (path, kind) in &p.paths[1..] {
        if run_one(path, *kind, &mut d) == Went::Stayed {
            d.failed += 1;
        }
    }
    d
}

/// The library's rows of it (gamedel.c, gd_forget_with): its row, its own
/// buttons, hotkeys, rumble, stick and cheats, and unless `keep_play` its
/// favorite and play sessions; and where its art came from (artsrc_forget)
pub fn forget(lib: &Connection, folder: &str, tag: &str, file: &str, name: &str, keep_play: bool) -> rusqlite::Result<usize> {
    let mut n = lib.execute("DELETE FROM games WHERE folder=?1 AND file=?2", params![folder, file])?;
    // and the player's name for it (db.c, db_game_del's user_title_drop)
    if has_table(lib, "user_titles")? {
        lib.execute("DELETE FROM user_titles WHERE folder=?1 AND file=?2", params![folder, file])?;
    }
    let del = |key: String| lib.execute("DELETE FROM settings WHERE key=?1", params![key]);
    for pre in ["map", "stick", "hotkeys", "rumble", "lstick", "cheats", "cheats-asked", "cheats-crash"] {
        n += del(format!("{pre}.{tag}.{file}"))?;
    }
    if !keep_play {
        n += del(format!("fav.{tag}\t{file}"))?;
        // sess.<start>.<t0>.<tag>\t<file>, for this tag and file exactly
        let mut st = lib.prepare("SELECT key FROM settings WHERE key LIKE 'sess.%'")?;
        let keys: Vec<String> = st.query_map([], |r| r.get(0))?.collect::<Result<_, _>>()?;
        for k in keys {
            let mut parts = k["sess.".len()..].splitn(3, '.');
            let (Some(_), Some(_), Some(rest)) = (parts.next(), parts.next(), parts.next()) else { continue };
            if rest.split_once('\t') == Some((tag, file)) {
                n += del(k)?;
            }
        }
    }
    for pre in ["artsrc", "artbefore"] {
        n += del(format!("{pre}.{folder}/{name}"))?;
    }
    Ok(n)
}

fn has_table(c: &Connection, t: &str) -> rusqlite::Result<bool> {
    c.query_row("SELECT count(*) FROM sqlite_master WHERE type='table' AND name=?1", params![t], |r| r.get::<_, i64>(0)).map(|n| n > 0)
}

/// The card's library, to change
pub fn open_library(volume: &Path) -> rusqlite::Result<Connection> {
    Connection::open_with_flags(volume.join(".userdata/shared/.zyperos/library.db"), OpenFlags::SQLITE_OPEN_READ_WRITE)
}

/// A collection's line names the game: its folder in any case, its path
/// as it is (collect.c, coll_parse and line_is); the folder as the line
/// writes it
pub fn line_folder(line: &str, folder: &str, file: &str) -> Option<String> {
    let l = line.trim_start_matches([' ', '\t']);
    if l.is_empty() || l.starts_with('#') {
        return None;
    }
    let l = l.trim_end_matches([' ', '\t']).replace('\\', "/");
    let p = if let Some(r) = l.strip_prefix("/Roms/") {
        r
    } else if let Some(r) = l.strip_prefix("Roms/") {
        r
    } else if let Some(i) = l.find("/Roms/") {
        &l[i + 6..]
    } else {
        &l
    };
    let p = p.trim_start_matches('/');
    match p.find('/') {
        Some(i) if i > 0 && i + 1 < p.len() && p[..i].eq_ignore_ascii_case(folder) && &p[i + 1..] == file => Some(p[..i].to_string()),
        _ => None,
    }
}

fn line_is(line: &str, folder: &str, file: &str) -> bool {
    line_folder(line, folder, file).is_some()
}

/// The game's lines taken out of every collection, each list written whole
/// beside itself and renamed into place (collect.c, coll_forget); how many
/// lists changed
pub fn forget_collections(volume: &Path, folder: &str, file: &str) -> usize {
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
        let mut lines: Vec<&str> = text.split('\n').map(|l| l.trim_end_matches('\r')).collect();
        while lines.last() == Some(&"") {
            lines.pop();
        }
        let before = lines.len();
        lines.retain(|l| !line_is(l, folder, file));
        if lines.len() == before {
            continue;
        }
        let tmp = e.path().with_extension("txt.zyperos-tmp");
        let mut out = lines.join("\n");
        if !lines.is_empty() {
            out.push('\n');
        }
        if std::fs::write(&tmp, out).is_ok() && std::fs::rename(&tmp, e.path()).is_ok() {
            changed += 1;
        } else {
            let _ = std::fs::remove_file(&tmp);
        }
    }
    changed
}

/// Sync on (sync.on), and Favorites and Play Time with it (sync.lists, on
/// unless turned off), in the handheld's own database on the card
/// (.userdata/<handheld>/zyperos.db): any handheld of the card's
pub fn sync_of(volume: &Path) -> (bool, bool) {
    let (mut on, mut lists) = (false, false);
    let Ok(rd) = std::fs::read_dir(volume.join(".userdata")) else { return (false, false) };
    for e in rd.flatten() {
        if e.file_name() == "shared" {
            continue;
        }
        let db = e.path().join("zyperos.db");
        let Ok(c) = Connection::open_with_flags(&db, OpenFlags::SQLITE_OPEN_READ_ONLY) else { continue };
        let int = |k: &str, def: i64| -> i64 {
            c.query_row("SELECT value FROM settings WHERE key=?1", params![k], |r| r.get::<_, String>(0))
                .ok()
                .and_then(|v| v.trim().parse().ok())
                .unwrap_or(def)
        };
        if int("sync.on", 0) == 1 {
            on = true;
            lists |= int("sync.lists", 1) != 0;
        }
    }
    (on, lists)
}

/// What Delete took of a card's game
#[derive(Serialize, Debug)]
pub struct Deleted {
    pub done: Done,
    /// Rows of the library, and collections, that named it
    pub rows: usize,
    pub lists: usize,
}

/// Delete Game on a card at `volume`: the game the card lists by its tag,
/// folder and launch path, held against every other game on it, then its
/// rows in the library and its collection lines (gamedel_screen.c)
pub fn delete(volume: &Path, tag: &str, folder: &str, file: &str) -> Result<Deleted, String> {
    let all = crate::cardgames::list(volume);
    let me = all.iter().find(|g| g.tag == tag && g.folder == folder && g.file == file).ok_or("That game is not on the card anymore.")?;
    let hooked_of = |f: &str| crate::games::SHELVES.iter().any(|s| s.folder == f && s.exts.contains(&"scummvm"));
    let others: Vec<Other> = all
        .iter()
        .filter(|g| !(g.folder == me.folder && g.file == me.file))
        .map(|g| Other { folder: g.folder.to_string(), file: g.file.clone(), name: g.name.clone(), hooked: hooked_of(g.folder), dir: g.dir() })
        .collect();
    let (sync, lists) = sync_of(volume);
    let core = crate::games::shelf_core(me.tag);
    let g = Game { folder: me.folder, tag: me.tag, core: &core, file: &me.file, name: &me.name, dir: me.dir(), hooked: hooked_of(me.folder) };
    let plan = plan(&Card::of(volume, sync), &g, &others).map_err(|r| match r {
        Refused::Bios => format!("{} is a BIOS set the other games need. It stays.", me.name),
        Refused::Outside(_) => "This game names files outside its folder. Delete it on the handheld.".to_string(),
        Refused::TooMany => "This game has too many files to delete here. Delete it on the handheld.".to_string(),
    })?;
    let done = run(&plan);
    if !done.game_gone {
        return Err(format!("The game cannot be deleted. {}", done.why.unwrap_or_default()).trim_end().to_string());
    }
    // a card the handheld hasn't started from has no library yet
    let rows = match open_library(volume) {
        Ok(lib) => forget(&lib, me.folder, me.tag, &me.file, &me.name, sync && lists).map_err(|e| e.to_string())?,
        Err(_) => 0,
    };
    let lists = forget_collections(volume, me.folder, &me.file);
    Ok(Deleted { done, rows, lists })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn other(folder: &str, file: &str, name: &str) -> Other {
        Other { folder: folder.into(), file: file.into(), name: name.into(), hooked: false, dir: file.rfind('/').unwrap_or(0) }
    }

    fn touch(p: &Path) {
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, b"x").unwrap();
    }

    /// A disc game's sheet, its tracks, saves, states, media and set go; a
    /// track another sheet names and a save another game's stem shares stay
    #[test]
    fn a_games_files_go_and_what_others_share_stays() {
        let v = std::env::temp_dir().join(format!("zyperos-carddel-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        let ps = v.join("Roms/PS");
        std::fs::create_dir_all(&ps).unwrap();
        std::fs::write(ps.join("A.cue"), "FILE \"A (Track 1).bin\" BINARY\nFILE \"shared.bin\" BINARY\n").unwrap();
        std::fs::write(ps.join("B.cue"), "FILE \"shared.bin\" BINARY\n").unwrap();
        for f in ["A (Track 1).bin", "shared.bin", ".media/A.png", ".media/A.mp4", ".cheevos/A.set", "A.sbi"] {
            touch(&ps.join(f));
        }
        for f in ["Saves/A.srm", "Saves/A.srm.bak", "Saves/A.srm.bak2", "Saves/PS/A.rtc", ".userdata/shared/.zyperos/PS/A.cue.1.state",
                  ".userdata/shared/.zyperos/PS/A.cue.1.state.bak", ".userdata/shared/.zyperos/PS/A.cue.1.bmp.bak", ".userdata/shared/.zyperos/PS/A.cue.auto.state"] {
            touch(&v.join(f));
        }
        let card = Card::of(&v, false);
        let g = Game { folder: "PS", tag: "PS", core: "pcsx_rearmed", file: "A.cue", name: "A", dir: 0, hooked: false };
        let others = vec![other("PS", "B.cue", "B")];
        let p = plan(&card, &g, &others).unwrap();
        let rel: Vec<String> = p.paths.iter().map(|(x, _)| x.strip_prefix(&v).unwrap().display().to_string()).collect();
        assert_eq!(rel[0], "Roms/PS/A.cue");
        assert!(rel.contains(&"Roms/PS/A (Track 1).bin".into()) && !rel.contains(&"Roms/PS/shared.bin".into()), "{rel:?}");
        assert!(rel.contains(&"Roms/PS/A.sbi".into()) && rel.contains(&"Saves/A.srm".into()) && rel.contains(&"Saves/PS/A.rtc".into()));
        assert!(rel.contains(&".userdata/shared/.zyperos/PS/A.cue.1.state".into()) && rel.contains(&"Roms/PS/.cheevos/A.set".into()));
        // with the older saves and states kept beside them
        for f in ["Saves/A.srm.bak", "Saves/A.srm.bak2", ".userdata/shared/.zyperos/PS/A.cue.1.state.bak", ".userdata/shared/.zyperos/PS/A.cue.1.bmp.bak"] {
            assert!(rel.contains(&f.to_string()), "{f}: {rel:?}");
        }
        // a path whose folder isn't there is no part of the plan (no
        // Cheats/ here); one whose folder is stays, gone or not
        assert!(!rel.iter().any(|r| r.starts_with("Cheats")) && rel.contains(&"Saves/A.sav".into()));
        assert_eq!(p.kept, 1);
        let d = run(&p);
        assert!(d.game_gone && d.failed == 0, "{d:?}");
        assert!(!ps.join("A.cue").exists() && !ps.join("A (Track 1).bin").exists() && ps.join("shared.bin").exists());
        assert!(!ps.join(".media").exists() && !v.join("Saves/A.srm").exists() && !v.join(".userdata/shared/.zyperos/PS").exists());
        assert!(ps.join("B.cue").exists());
        // Sync on: saves and states stay
        touch(&ps.join("C.gb"));
        touch(&v.join("Saves/C.srm"));
        let g = Game { folder: "PS", tag: "PS", core: "", file: "C.gb", name: "C", dir: 0, hooked: false };
        let p = plan(&Card::of(&v, true), &g, &[]).unwrap();
        run(&p);
        assert!(!ps.join("C.gb").exists() && v.join("Saves/C.srm").exists());
        let _ = std::fs::remove_dir_all(&v);
    }

    /// A folder that is the game goes whole; a BIOS set, a sheet leading
    /// out of its folder, and a hidden name are refused
    #[test]
    fn a_folder_goes_whole_and_refusals_hold() {
        let v = std::env::temp_dir().join(format!("zyperos-carddel-r-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        let ps = v.join("Roms/PS");
        touch(&ps.join("RPGs/FF7/ff7.cue"));
        touch(&ps.join("RPGs/FF7/ff7.bin"));
        let card = Card::of(&v, false);
        let g = Game { folder: "PS", tag: "PS", core: "", file: "RPGs/FF7/ff7.cue", name: "FF7", dir: 4, hooked: false };
        let p = plan(&card, &g, &[]).unwrap();
        assert_eq!(p.paths[0], (ps.join("RPGs/FF7"), Kind::Tree));
        let d = run(&p);
        assert!(d.game_gone && !ps.join("RPGs/FF7").exists() && ps.join("RPGs").exists());
        let arc = Game { folder: "ARCADE", tag: "ARCADE", core: "fbneo", file: "neogeo.zip", name: "neogeo", dir: 0, hooked: false };
        assert_eq!(plan(&card, &arc, &[]).unwrap_err(), Refused::Bios);
        std::fs::write(ps.join("X.cue"), "FILE \"../../evil.bin\" BINARY\n").unwrap();
        let x = Game { folder: "PS", tag: "PS", core: "", file: "X.cue", name: "X", dir: 0, hooked: false };
        assert!(matches!(plan(&card, &x, &[]), Err(Refused::Outside(_))));
        let h = Game { folder: "PS", tag: "PS", core: "", file: ".x.cue", name: ".x", dir: 0, hooked: false };
        assert!(matches!(plan(&card, &h, &[]), Err(Refused::Outside(_))));
        // a playlist's disc in a hidden folder: its own files, never by Delete, and never out of the shelf
        touch(&ps.join(".FF/FF (Disc 1).chd"));
        let k = Game { folder: "PS", tag: "PS", core: "", file: ".FF/FF (Disc 1).chd", name: "FF (Disc 1)", dir: 3, hooked: false };
        assert_eq!(game_files(&card, &k, &[]).unwrap().paths, [(ps.join(".FF/FF (Disc 1).chd"), Kind::File)]);
        assert!(matches!(plan(&card, &k, &[]), Err(Refused::Outside(_))));
        for (file, dir) in [("../x.cue", 2), ("./x.cue", 1), (".../x.cue", 3)] {
            let o = Game { folder: "PS", tag: "PS", core: "", file, name: "x", dir, hooked: false };
            assert!(matches!(game_files(&card, &o, &[]), Err(Refused::Outside(_))), "{file}");
        }
        let _ = std::fs::remove_dir_all(&v);
    }

    /// Delete on a card: the game, its save and its row go, the other game
    /// and its row stay
    #[test]
    fn a_game_deleted_from_a_card() {
        let v = std::env::temp_dir().join(format!("zyperos-carddel-v-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        touch(&v.join("Roms/Game Boy/a.gb"));
        touch(&v.join("Roms/Game Boy/b.gb"));
        touch(&v.join("Saves/a.srm"));
        touch(&v.join("Saves/b.srm"));
        std::fs::create_dir_all(v.join(".userdata/shared/.zyperos")).unwrap();
        let c = Connection::open(v.join(".userdata/shared/.zyperos/library.db")).unwrap();
        c.execute_batch("CREATE TABLE settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL); CREATE TABLE games(folder TEXT NOT NULL, file TEXT NOT NULL, title TEXT NOT NULL DEFAULT '', PRIMARY KEY(folder, file)); INSERT INTO games(folder,file) VALUES('Game Boy','a.gb'),('Game Boy','b.gb');").unwrap();
        drop(c);
        let d = delete(&v, "GB", "Game Boy", "a.gb").unwrap();
        assert!(d.done.game_gone && d.rows == 1, "{d:?}");
        assert!(!v.join("Roms/Game Boy/a.gb").exists() && !v.join("Saves/a.srm").exists());
        assert!(v.join("Roms/Game Boy/b.gb").exists() && v.join("Saves/b.srm").exists());
        assert!(delete(&v, "GB", "Game Boy", "a.gb").is_err());
        let _ = std::fs::remove_dir_all(&v);
    }

    /// Its rows in the library go, its play history with them unless Sync
    /// keeps Favorites and Play Time; its collection lines go
    #[test]
    fn its_library_rows_and_collection_lines_go() {
        let c = Connection::open_in_memory().unwrap();
        c.execute_batch("CREATE TABLE games(folder TEXT, file TEXT); CREATE TABLE settings(key TEXT PRIMARY KEY, value TEXT);").unwrap();
        c.execute("INSERT INTO games VALUES('GB','a.gb'),('GB','b.gb')", []).unwrap();
        for k in ["map.GB.a.gb", "rumble.GB.a.gb", "fav.GB\ta.gb", "sess.100.5.GB\ta.gb", "sess.100.5.GB\ta.gbc", "artsrc.GB/a", "map.GB.b.gb"] {
            c.execute("INSERT INTO settings VALUES(?1,'1')", params![k]).unwrap();
        }
        assert_eq!(forget(&c, "GB", "GB", "a.gb", "a", true).unwrap(), 4);
        let left: Vec<String> = c.prepare("SELECT key FROM settings ORDER BY key").unwrap().query_map([], |r| r.get(0)).unwrap().map(|x| x.unwrap()).collect();
        assert_eq!(left, vec!["fav.GB\ta.gb", "map.GB.b.gb", "sess.100.5.GB\ta.gb", "sess.100.5.GB\ta.gbc"]);
        assert_eq!(forget(&c, "GB", "GB", "a.gb", "a", false).unwrap(), 2);

        let v = std::env::temp_dir().join(format!("zyperos-carddel-c-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&v);
        std::fs::create_dir_all(v.join("Collections")).unwrap();
        std::fs::write(v.join("Collections/RPGs.txt"), "\u{feff}/Roms/gb/a.gb\r\n# a note\n/Roms/GB/b.gb\n").unwrap();
        std::fs::write(v.join("Collections/Other.txt"), "/Roms/GB/b.gb\n").unwrap();
        assert_eq!(forget_collections(&v, "GB", "a.gb"), 1);
        assert_eq!(std::fs::read_to_string(v.join("Collections/RPGs.txt")).unwrap(), "# a note\n/Roms/GB/b.gb\n");
        let _ = std::fs::remove_dir_all(&v);
    }
}
