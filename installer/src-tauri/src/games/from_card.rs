// An old card's games where this computer can't read them: on its Linux
// (ext4) partition, read by the installer itself (migsource.rs). Beehive
// reads a disc only from a file on this computer, so the games are listed by
// what the card says of them without reading their big files: the system
// folder each is in (the card's system sorted it there), their sizes, and
// the small files read from the card: cue, gdi and m3u sheets (which discs
// are one game), gamelists and their box art. These go into a copy of the
// card here (`Fetch::mirror`), each at its own path, as the folder look
// reads them; a game's big files go there too only when it is copied
// (Job::prepare), and are read and made into a .hive or .chd there then.
// What a disc can be made into is likely, by its system and type
// (convert::Unit::guess), and how big it would be isn't known before.

use super::*;
use crate::migsource::{Reader, Source};

/// An old card's Linux partition, and the copy of it here its files are
/// read into
#[derive(Clone, Debug)]
pub struct Fetch {
    pub src: Source,
    pub mirror: PathBuf,
}

/// Read from the card when the games are looked through: the sheets and
/// lists that say what a game is, and its box art
const SMALL: &[&str] = &["cue", "gdi", "ccd", "mds", "m3u", "scummvm"];
const PICTURES: &[&str] = &["png", "jpg", "jpeg", "webp", "gif"];
/// The folders of games' art a gamelist names pictures in (of NOT_GAMES)
const ART: &[&str] = &["media", "images", "imgs", "boxart", "snaps"];

impl Fetch {
    /// The files under `dir` on the card, to `depth` folders, none hidden:
    /// each its place here and size
    pub fn files_under(&self, r: &Reader, dir: &str, depth: usize) -> Vec<(PathBuf, u64)> {
        let mut out = Vec::new();
        let mut stack = vec![(dir.trim_matches('/').to_string(), 0)];
        while let Some((d, n)) = stack.pop() {
            for e in r.list(&d).into_iter().filter(|e| !e.name.starts_with('.')) {
                let at = if d.is_empty() { e.name.clone() } else { format!("{d}/{}", e.name) };
                if e.dir {
                    if n < depth {
                        stack.push((at, n + 1));
                    }
                } else {
                    out.push((self.here(&at), e.bytes));
                }
            }
        }
        out.sort();
        out
    }

    /// One file here read from the card, its size as the card lists it
    pub fn get_one(&self, r: &Reader, p: &Path) -> Result<(), String> {
        let from = self.there(p).ok_or_else(|| format!("{} isn't on the old card", p.display()))?;
        let (dir, name) = from.rsplit_once('/').unwrap_or(("", from.as_str()));
        let bytes = r.list(dir).into_iter().find(|e| e.name == name && !e.dir).map(|e| e.bytes)
            .ok_or_else(|| format!("{from} isn't on the old card anymore"))?;
        self.get(r, p, bytes)
    }

    /// `path` on the card (from its top, "/"-separated): its place here
    pub fn here(&self, path: &str) -> PathBuf {
        path.split('/').filter(|n| !n.is_empty()).fold(self.mirror.clone(), |p, n| p.join(n))
    }

    /// A place here: its path on the card
    fn there(&self, p: &Path) -> Option<String> {
        rel_from(&self.mirror, p).map(|r| r.join("/"))
    }

    /// `p`, a place here, read from the card, where it isn't here already
    /// at `bytes`: through a temporary name beside it, renamed once whole
    pub fn get(&self, r: &Reader, p: &Path, bytes: u64) -> Result<(), String> {
        if std::fs::metadata(p).is_ok_and(|m| m.is_file() && m.len() == bytes) {
            return Ok(());
        }
        let from = self.there(p).ok_or_else(|| format!("{} isn't on the old card", p.display()))?;
        let dir = p.parent().unwrap_or(Path::new(""));
        std::fs::create_dir_all(dir).map_err(|e| format!("{}: {e}", dir.display()))?;
        let tmp = dir.join(format!(".{}.part", file_name(p)));
        let mut f = std::fs::File::create(&tmp).map_err(|e| format!("{}: {e}", tmp.display()))?;
        let got = r.copy(&from, &mut f).and_then(|n| f.sync_all().map(|_| n).map_err(|e| format!("{}: {e}", tmp.display())));
        match got {
            Ok(n) if n == bytes => std::fs::rename(&tmp, p).map_err(|e| format!("{}: {e}", p.display())),
            Ok(n) => {
                let _ = std::fs::remove_file(&tmp);
                Err(format!("{from} read {n} bytes from the card, not {bytes}"))
            }
            Err(e) => {
                let _ = std::fs::remove_file(&tmp);
                Err(e)
            }
        }
    }
}

impl Fetch {
    /// A game's files read from the card into their places here, each
    /// checked by its size; with `read`, its discs read here then, as the
    /// folder look reads them (convert::unit)
    pub(super) fn fetch_game(&self, units: &[Unit], read: bool) -> Result<Option<Vec<convert::Unit>>, String> {
        let r = Reader::open(&self.src)?;
        for (p, _, bytes) in units.iter().flat_map(|u| &u.files) {
            self.get(&r, p, *bytes)?;
        }
        Ok(read.then(|| units.iter().map(|u| {
            let files: Vec<PathBuf> = u.files.iter().map(|f| f.0.clone()).collect();
            convert::unit(&u.main, &files)
        }).collect()))
    }

    /// A game's big files read for its copy, gone from here again
    pub(super) fn let_go(&self, units: &[Unit]) {
        for (p, _, _) in units.iter().flat_map(|u| &u.files) {
            let e = ext(p);
            if !SMALL.contains(&e.as_str()) && !PICTURES.contains(&e.as_str()) && p.starts_with(&self.mirror) {
                let _ = std::fs::remove_file(p);
            }
        }
    }
}

/// What a disc can likely be made into on shelf `tag`, by its type, as
/// Beehive's formats() would say once it reads it: a Sega CD, PC Engine CD or
/// Saturn disc a .hive, and a .chd where it isn't one; a PlayStation,
/// Dreamcast or PSP disc a .chd where it isn't one
fn guess(tag: Option<&str>, main: &Path) -> Vec<Make> {
    let e = ext(main);
    let disc = matches!(e.as_str(), "cue" | "iso" | "gdi" | "chd");
    let chd = disc && e != "chd";
    match tag {
        Some("SEGACD" | "PCE" | "SATURN") if disc => [Some(Make::Hive), chd.then_some(Make::Chd)].into_iter().flatten().collect(),
        Some("PS1" | "DC") if chd => vec![Make::Chd],
        Some("PSP") if e == "iso" => vec![Make::Chd],
        _ => Vec::new(),
    }
}

/// The shelf of a game on an old card: by its folders (the card's system
/// put it there), else by its extension; an MSU-MD ROM with its disc
fn decide_on_card(main: &Path, ancestors: &[String], msu_md: bool) -> Result<(Option<&'static str>, Vec<&'static str>, String), String> {
    let takers = takers(main);
    let e = ext(main);
    if msu_md {
        return Ok((Some("MD"), takers, "an MSU-MD game: a Genesis ROM with its disc".into()));
    }
    for name in ancestors {
        match folder_shelf(name) {
            Some(t) if takers.contains(&t) => return Ok((Some(t), takers, format!("by folder: {name}"))),
            Some(t) if e == "zip" => {
                let folder = shelf_of(t).map_or(t, |s| s.folder);
                return Err(format!("is a .{e}, and the {folder} shelf doesn't take .{e} files: unpack it first"));
            }
            _ => {}
        }
    }
    if let Some(t) = by_extension(main, &takers) {
        return Ok((Some(t), takers, format!("by extension: .{e}")));
    }
    Ok((None, takers, String::new()))
}

/// The old card's games under `games` (from its top), as a look through a
/// folder gives them; `r` the card read, its files read into `fetch.mirror`
pub fn scan_card(r: &Reader, fetch: &Fetch, games: &str, card: Option<&CardIndex>, look: MediaLook,
                 progress: &mut dyn FnMut(ScanProgress), cancelled: &dyn Fn() -> bool) -> Scan {
    let mut out = Scan::default();
    let root = fetch.here(games);
    out.folders = vec![root.to_string_lossy().into_owned()];
    out.bios_on_card = card.map(crate::bios::on_card).unwrap_or_default();
    out.card_read = card.map_or(0, |c| c.read);
    out.bios_known = crate::bios::ALL;
    let shared = std::sync::Arc::new(fetch.clone());

    // Every file, its place here and size, as the folder look's walk takes them
    let mut files: Vec<PathBuf> = Vec::new();
    let mut have: HashMap<PathBuf, u64> = HashMap::new();
    // (a folder of no games, its media's among them: its pictures read, as a
    // gamelist names them; none of its files a game)
    let mut pictures: Vec<(PathBuf, u64)> = Vec::new();
    let mut stack: Vec<(String, usize, bool)> = vec![(games.trim_matches('/').to_string(), 0, false)];
    while let Some((dir, depth, media)) = stack.pop() {
        if cancelled() || files.len() >= MAX_FILES {
            out.cut = files.len() >= MAX_FILES;
            break;
        }
        let mut kids = r.list(&dir);
        kids.retain(|e| !e.name.starts_with('.'));
        for e in kids.into_iter().rev() {
            let at = if dir.is_empty() { e.name.clone() } else { format!("{dir}/{}", e.name) };
            if e.dir {
                let k = key(&e.name);
                let art = ART.contains(&k.as_str());
                if depth < MAX_DEPTH && !bios_folder(&e.name) && (art || !NOT_GAMES.contains(&k.as_str())) {
                    stack.push((at, depth + 1, media || art));
                }
            } else if media {
                if PICTURES.contains(&ext(Path::new(&e.name)).as_str()) {
                    pictures.push((fetch.here(&at), e.bytes));
                }
            } else {
                let p = fetch.here(&at);
                have.insert(p.clone(), e.bytes);
                files.push(p);
                progress(ScanProgress::Looking { files: files.len() });
            }
        }
    }
    files.sort();
    // the sheets, lists and box art read from the card now
    let small = |f: &Path| {
        let e = ext(f);
        SMALL.contains(&e.as_str()) || PICTURES.contains(&e.as_str()) || file_name(f).eq_ignore_ascii_case("gamelist.xml")
    };
    let wanted: Vec<(&PathBuf, u64)> = files.iter().filter(|f| small(f)).map(|f| (f, have[f]))
        .chain(pictures.iter().filter(|_| look.covers).map(|(p, b)| (p, *b))).collect();
    for (f, bytes) in wanted {
        if cancelled() {
            break;
        }
        if let Err(why) = fetch.get(r, f, bytes) {
            out.left_out.push(LeftOut { path: fetch.there(f).unwrap_or_default(), why: format!("couldn't be read from the card: {why}") });
        }
    }
    let there = |p: &Path| fetch.there(p).unwrap_or_else(|| p.display().to_string());
    let ancestors = |f: &Path| -> Vec<String> {
        let mut names = Vec::new();
        let mut at = f.parent();
        while let Some(d) = at {
            names.push(file_name(d));
            if d == root || !d.starts_with(&root) {
                break;
            }
            at = d.parent();
        }
        names
    };
    // A unit, its files by their path from `dir`, sized as the card lists them
    let unit_here = |dir: &Path, main: &Path, extra: &[PathBuf]| -> Result<Unit, String> {
        let mut out_files = Vec::new();
        let mut seen = HashSet::new();
        for f in std::iter::once(main).chain(extra.iter().map(PathBuf::as_path)) {
            if !seen.insert(f.to_path_buf()) {
                continue;
            }
            let bytes = *have.get(f).ok_or_else(|| format!("names {}, which isn't there", file_name(f)))?;
            let rel = rel_from(dir, f).ok_or_else(|| format!("names {}, outside its folder", f.display()))?;
            if let Some(bad) = rel.iter().find(|n| !card_name(n)) {
                return Err(format!("has a name the card cannot take: {bad}"));
            }
            out_files.push((f.to_path_buf(), rel, bytes));
        }
        Ok(Unit { main: main.to_path_buf(), files: out_files })
    };
    // The files a sheet names, each on the card
    let sheet = |main: &Path| -> Result<Vec<PathBuf>, String> {
        let dir = main.parent().unwrap_or(Path::new(""));
        let named = match ext(main).as_str() {
            "cue" => beehive::disc::cue_files(main),
            "gdi" => beehive::disc::gdi_files(main),
            "ccd" => ["img", "sub"].iter().map(|e| dir.join(format!("{}.{e}", stem(main)))).filter(|p| have.contains_key(p)).collect(),
            "mds" => vec![dir.join(format!("{}.mdf", stem(main)))],
            _ => Vec::new(),
        };
        if matches!(ext(main).as_str(), "cue" | "gdi") && named.is_empty() {
            return Err("names no track files".into());
        }
        if let Some(f) = named.iter().find(|f| !have.contains_key(*f)) {
            return Err(format!("names {}, which isn't there", file_name(f)));
        }
        Ok(named)
    };
    let disc_unit = |f: &Path| sheet(f).and_then(|named| unit_here(f.parent().unwrap_or(Path::new("")), f, &named));
    let left = |out: &mut Scan, f: &Path, why: String| out.left_out.push(LeftOut { path: there(f), why });
    let mut found: Vec<Found> = Vec::new();
    let mut claimed: HashSet<PathBuf> = HashSet::new();
    let new = |name: String, units: Vec<Unit>, title: Option<String>, d: (Option<&'static str>, Vec<&'static str>, String), whole: bool| Found {
        name, units, title, tag: d.0, choices: d.1, why: d.2, fds: None, whole, fetch: Some(shared.clone()),
    };

    // ScummVM folders whole, each folder in one a game, as the folder look has them
    let mut scumm: BTreeMap<PathBuf, (PathBuf, Vec<PathBuf>)> = BTreeMap::new();
    files.retain(|f| {
        let mut at = f.parent();
        let mut child: Option<&Path> = None;
        for name in ancestors(f) {
            let Some(d) = at else { break };
            if folder_shelf(&name) == Some("SCUMMVM") {
                scumm.entry(child.unwrap_or(d).to_path_buf()).or_insert_with(|| (d.to_path_buf(), Vec::new())).1.push(f.clone());
                return false;
            }
            child = Some(d);
            at = d.parent();
        }
        true
    });
    for (game, (dir, mut in_it)) in scumm {
        in_it.sort();
        let main = in_it.iter().find(|f| ext(f) == "scummvm").unwrap_or(&in_it[0]).clone();
        let loose = game == dir;
        match unit_here(&dir, &main, &in_it) {
            Ok(u) => found.push(new(if loose { format!("{} (loose files)", file_name(&dir)) } else { file_name(&game) }, vec![u], None,
                (Some("SCUMMVM"), vec!["SCUMMVM"], "by folder: a ScummVM game, copied whole".into()), true)),
            Err(why) => left(&mut out, &game, why),
        }
    }
    // a BIOS file by its name is no game: added in the BIOS panel
    files.retain(|f| crate::bios::by_name(&file_name(f)).is_none());
    let by_lower: HashMap<String, PathBuf> = files.iter().map(|f| (f.to_string_lossy().to_lowercase(), f.clone())).collect();
    let sibling = |f: &Path, e: &str| -> Option<PathBuf> {
        by_lower.get(&f.with_file_name(format!("{}.{e}", stem(f))).to_string_lossy().to_lowercase()).cloned()
    };

    // 1. Playlists, with their discs
    for f in files.iter().filter(|f| ext(f) == "m3u") {
        if cancelled() {
            break;
        }
        claimed.insert(f.clone());
        let units: Result<Vec<Unit>, String> = beehive::multidisc::read_m3u(f).map_err(|e| format!("{e:#}")).and_then(|discs| {
            if discs.is_empty() {
                return Err("lists no discs".into());
            }
            discs.iter().map(|d| if have.contains_key(d) { disc_unit(d) } else { Err(format!("lists {}, which isn't there", file_name(d))) }).collect()
        });
        let units = match units {
            Ok(u) => u,
            Err(why) => {
                left(&mut out, f, why);
                continue;
            }
        };
        for u in &units {
            claimed.extend(u.files.iter().map(|(p, _, _)| p.clone()));
        }
        let (tag, choices, why) = match decide_on_card(&units[0].main, &ancestors(&units[0].main), false) {
            Ok(d) => d,
            Err(why) => {
                left(&mut out, f, why);
                continue;
            }
        };
        let tag = tag.filter(|t| units.iter().all(|u| takers(&u.main).contains(t)));
        let title = stem(f);
        if !card_name(&format!(".{title}")) || !card_name(&format!("{title}.m3u")) {
            left(&mut out, f, format!("has a name the card cannot take: {title}"));
            continue;
        }
        found.push(new(title.clone(), units, Some(title), (tag, choices, why), false));
    }
    // 2. An MSU-MD ROM claims its disc; an MSU-1 ROM its .msu and tracks
    let mut msu_md: HashSet<PathBuf> = HashSet::new();
    let mut extras: HashMap<PathBuf, Vec<PathBuf>> = HashMap::new();
    for f in &files {
        if claimed.contains(f) {
            continue;
        }
        match ext(f).as_str() {
            "md" | "gen" | "bin" | "smd" => {
                if let Some(disc) = sibling(f, "cue").or_else(|| sibling(f, "chd")).filter(|d| !claimed.contains(d)) {
                    let mut with = vec![disc.clone()];
                    if ext(&disc) == "cue" {
                        with.extend(sheet(&disc).unwrap_or_default());
                    }
                    if with.contains(f) {
                        continue;
                    }
                    claimed.extend(with.iter().cloned());
                    msu_md.insert(f.clone());
                    extras.insert(f.clone(), with);
                }
            }
            "sfc" | "smc" => {
                if let Some(msu) = sibling(f, "msu") {
                    let s = stem(f).to_lowercase();
                    let mut with = vec![msu];
                    with.extend(files.iter().filter(|g| {
                        g.parent() == f.parent() && ext(g) == "pcm" && {
                            let gs = stem(g).to_lowercase();
                            gs.strip_prefix(&s).and_then(|r| r.strip_prefix('-')).is_some_and(|n| !n.is_empty() && n.bytes().all(|b| b.is_ascii_digit()))
                        }
                    }).cloned());
                    claimed.extend(with.iter().cloned());
                    extras.insert(f.clone(), with);
                }
            }
            _ => {}
        }
    }
    // 3. Sheets claim their tracks
    for f in &files {
        if !claimed.contains(f) && matches!(ext(f).as_str(), "cue" | "gdi" | "ccd" | "mds") {
            if let Ok(named) = sheet(f) {
                claimed.extend(named.into_iter().filter(|n| n != f));
            }
        }
    }
    // 4. Every other file a shelf takes is a game (a .md only in a Genesis
    // folder or with its MSU-MD disc: elsewhere most are notes)
    let notes = |f: &Path| ext(f) == "md" && !msu_md.contains(f) && !ancestors(f).iter().any(|n| folder_shelf(n) == Some("MD"));
    let total = files.iter().filter(|f| !claimed.contains(*f) && !takers(f).is_empty() && !notes(f)).count();
    let mut done = 0;
    for f in &files {
        if cancelled() {
            break;
        }
        if claimed.contains(f) {
            continue;
        }
        if takers(f).is_empty() || notes(f) {
            out.other += 1;
            continue;
        }
        progress(ScanProgress::Reading { done, total, name: stem(f), system: ancestors(f).iter().find_map(|n| folder_shelf(n)) });
        done += 1;
        let u = match extras.get(f) {
            Some(with) => unit_here(f.parent().unwrap_or(Path::new("")), f, with),
            None => disc_unit(f),
        };
        match u.and_then(|u| decide_on_card(f, &ancestors(f), msu_md.contains(f)).map(|d| (u, d))) {
            Ok((u, d)) => found.push(new(stem(f), vec![u], None, d, false)),
            Err(why) => left(&mut out, f, why),
        }
    }
    // What each disc can likely be made into, unread
    let convs: HashMap<PathBuf, convert::Unit> = found.iter().flat_map(|g| g.units.iter().map(move |u| {
        (u.main.clone(), convert::Unit::guessed(if g.whole { Vec::new() } else { guess(g.tag, &u.main) }))
    })).collect();
    finish(&mut out, found, convs, card, std::slice::from_ref(&root), look, progress);
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-fromcard-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn put(at: &Path, rel: &str, bytes: &[u8]) {
        let p = at.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, bytes).unwrap();
    }

    fn pick(id: usize, tag: &str, make: Make) -> Pick {
        Pick { id, tag: tag.into(), make, preset: handheld(), overwrite: false, reuse: false, cover: None, replace_cover: false, no_cover: false, no_video: false, video: None, scummvm: None }
    }

    /// A card's games listed from what the card says (a folder stands in
    /// for its Linux partition: the Reader reads both alike): its sheets,
    /// lists and box art read here, its big files only when copied, and let go after
    #[test]
    fn an_old_cards_games() {
        let old = temp("old");
        let here = temp("here");
        let work = temp("work");
        put(&old, "roms/gba/Pokemon.gba", &[7u8; 300]);
        put(&old, "roms/gba/gamelist.xml", b"<gameList><game><path>./Pokemon.gba</path><name>Pokemon Ruby</name><image>./images/Pokemon.png</image></game></gameList>");
        put(&old, "roms/gba/images/Pokemon.png", b"png");
        for d in 1..=2 {
            put(&old, &format!("roms/psx/FF (Disc {d}).cue"), format!("FILE \"FF (Disc {d}).bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n").as_bytes());
            put(&old, &format!("roms/psx/FF (Disc {d}).bin"), &[0u8; 2352]);
        }
        put(&old, "roms/segacd/Sonic.cue", b"FILE \"Sonic.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        put(&old, "roms/segacd/Sonic.bin", &[0u8; 4704]);
        put(&old, "roms/segacd/Lost.cue", b"FILE \"Gone.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        let src = Source::Folder { path: old.clone() };
        let r = Reader::open(&src).unwrap();
        let fetch = Fetch { src, mirror: here.clone() };
        let scan = scan_card(&r, &fetch, "roms", None, MediaLook::ALL, &mut |_| {}, &|| false);
        let got: Vec<(&str, Option<&str>, usize, u64)> = scan.games.iter().map(|g| (g.name.as_str(), g.tag.as_deref(), g.discs, g.bytes)).collect();
        let sheet = |p: &str| std::fs::metadata(old.join(p)).unwrap().len();
        let ff = 2 * 2352 + sheet("roms/psx/FF (Disc 1).cue") + sheet("roms/psx/FF (Disc 2).cue");
        assert_eq!(got, [("FF", Some("PS1"), 2, ff), ("Pokemon", Some("GBA"), 1, 300), ("Sonic", Some("SEGACD"), 1, 4704 + sheet("roms/segacd/Sonic.cue"))]);
        assert!(scan.left_out.iter().any(|l| l.path == "roms/segacd/Lost.cue" && l.why.contains("Gone.bin")), "{:?}", scan.left_out);
        // compression offered by system and type, its size not known
        let ff = &scan.games[0];
        assert_eq!(ff.makes["PS1"], [Make::Same, Make::Chd]);
        assert!(ff.info.unknown);
        assert!(scan.games[2].makes["SEGACD"].contains(&Make::Hive));
        assert_eq!(scan.games[1].makes["GBA"], [Make::Same]);
        // the sheets, list and picture read here; no game file
        assert!(here.join("roms/psx/FF (Disc 1).cue").is_file() && here.join("roms/gba/images/Pokemon.png").is_file());
        assert!(!here.join("roms/gba/Pokemon.gba").exists() && !here.join("roms/segacd/Sonic.bin").exists());
        assert!(scan.games[1].media.as_ref().is_some_and(|m| m.entry && m.covers > 0), "{:?}", scan.games[1].media);
        // copied as it is: read here, the same bytes, let go once copied
        let job = scan.job(&pick(1, "GBA", Make::Same)).unwrap();
        let no = AtomicBool::new(false);
        let placed = job.prepare(&work, &|_| {}, &no).unwrap();
        assert_eq!(std::fs::read(&placed.files[0].0).unwrap(), [7u8; 300]);
        job.let_go();
        assert!(!placed.files[0].0.exists());
        // made into a .chd: its disc read here, and one Beehive can't read
        // said so, what was read for it let go
        let job = scan.job(&pick(2, "SEGACD", Make::Chd)).unwrap();
        let e = job.prepare(&work, &|_| {}, &no).unwrap_err();
        assert!(e.starts_with("Sonic cannot be made into a .chd"), "{e}");
        assert!(!here.join("roms/segacd/Sonic.bin").exists() && here.join("roms/segacd/Sonic.cue").exists());
        for d in [old, here, work] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    /// An old card's videos listed by the card's listing, unread, laid out
    /// as a folder's are; one read here when asked for, the same bytes
    #[test]
    fn an_old_cards_videos() {
        let old = temp("av");
        let here = temp("av-here");
        put(&old, "mplayer/Show/S01/e1.mp4", &[1u8; 50]);
        put(&old, "mplayer/Show/e2.mp4", &[2u8; 60]);
        put(&old, "mplayer/Film.mkv", &[3u8; 70]);
        put(&old, "mplayer/notes.txt", b"x");
        let src = Source::Folder { path: old.clone() };
        let r = Reader::open(&src).unwrap();
        let fetch = Fetch { src, mirror: here.clone() };
        let root = fetch.here("mplayer");
        let files = fetch.files_under(&r, "mplayer", crate::audio::DEPTH);
        let items = crate::audio::listed(crate::audio::Kind::Videos, "old", &root, &files, None);
        let got: Vec<(&str, &str, Vec<(&str, u64)>)> = items.iter()
            .map(|i| (i.name.as_str(), i.dest.as_str(), i.tracks.iter().map(|t| (t.rel.as_str(), t.bytes)).collect())).collect();
        assert_eq!(got, [("Show", "Show", vec![("S01/e1.mp4", 50), ("e2.mp4", 60)]), ("Singles", "", vec![("Film.mkv", 70)])]);
        assert!(items[0].tracks.iter().all(|t| t.kbps.is_none()) && !root.join("Film.mkv").exists());
        fetch.get_one(&r, &root.join("Film.mkv")).unwrap();
        assert_eq!(std::fs::read(root.join("Film.mkv")).unwrap(), [3u8; 70]);
        for d in [old, here] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }

    /// From an ext4 card image (ext4card.rs's a_made_card): its games
    /// listed, one copied off the partition, the same bytes
    #[test]
    #[ignore]
    fn from_an_ext4_card() {
        let Ok(dir) = std::env::var("ZYPEROS_EXT4_TEST_CARD") else { return };
        crate::migsource::open_as_card("test-games", std::fs::File::open(Path::new(&dir).join("card.img")).unwrap());
        let src = Source::Ext4 { card: "test-games".into(), slot: 0 };
        let here = temp("ext4");
        let work = temp("ext4-work");
        let fetch = Fetch { src: src.clone(), mirror: here.clone() };
        let scan = scan_card(&Reader::open(&src).unwrap(), &fetch, "roms", None, MediaLook::ALL, &mut |_| {}, &|| false);
        assert_eq!(scan.games.iter().filter(|g| g.tag.as_deref() == Some("SFC")).count(), 400);
        let id = scan.games.iter().position(|g| g.name == "Pokemon").unwrap();
        let job = scan.job(&pick(id, "GBA", Make::Same)).unwrap();
        let placed = job.prepare(&work, &|_| {}, &AtomicBool::new(false)).unwrap();
        assert_eq!(std::fs::read(&placed.files[0].0).unwrap(), std::fs::read(Path::new(&dir).join("Pokemon.gba")).unwrap());
        job.let_go();
        crate::migsource::forget("test-games");
        for d in [here, work] {
            std::fs::remove_dir_all(d).unwrap();
        }
    }
}
