// What the folders on a network share hold, kept from one run to the next.
// macOS asks the server about each file in a folder as it lists it
// (measured on an SMB share: about 1.3 answers and 2.4 ms a file, for the
// names alone as for their sizes, and hardly faster several folders at a
// time), so a backup of tens of thousands of files takes minutes to list
// and nothing here can make that listing itself quicker.
//
// A folder's date changes when a file in it is added, deleted or renamed, so
// a folder whose date is the one kept is not listed again: one question for
// the folder instead of one for each file. A file written over in place
// leaves its folder's date alone: those a player's system writes in place
// (saves, settings, game lists) are asked for again each time (LIVE).
//
// Each folder is written down as soon as it is listed, a line of JSON each,
// so a reading stopped part way goes on from there. One file a share, in the
// installer's cache folder.

use std::collections::HashMap;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant, UNIX_EPOCH};

use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};

use crate::migsource::Entry;

/// Types written over in place, so never taken from what was kept
const LIVE: &[&str] = &[
    "srm", "sav", "dsv", "rtc", "eep", "mpk", "fla", "sra", "mcd", "mcr", "mc", "bkr", "vmu", "nv", "hi", "fs", "db", "xml", "cfg",
    "conf", "ini", "json", "txt",
];

/// Folders of saves: every file in one is LIVE (a PSP save's are of any type)
const SAVED_IN: &[&str] = &["saves", "savedata", "savefiles", "states", "savestates", ".userdata"];

/// A name in a folder, and whether it is a link
pub type Named = (Entry, bool);

#[derive(Serialize, Deserialize, Clone)]
struct Kept {
    /// The folder, from the share's top
    d: String,
    /// Its date, in nanoseconds since 1970
    m: i64,
    /// Each name in it: name, what it is (FILE, DIR, LINK), bytes, date
    e: Vec<(String, u8, u64, i64)>,
}

const FILE: u8 = 0;
const DIR: u8 = 1;
const LINK: u8 = 2;

/// One share's folders
struct Share {
    file: std::fs::File,
    kept: HashMap<String, Kept>,
    /// The folders single files are looked for in (file): when each was last checked, and its files by their names
    /// in lower case with their sizes and dates, none for a folder that isn't there
    looked: HashMap<String, (Instant, HashMap<String, (u64, i64)>)>,
    /// Folders checked ahead of a look, each used once (ahead)
    ahead: HashMap<String, (Instant, Vec<Named>)>,
}

/// How long a folder's files are looked for in what was checked, before its date is asked for again
const FRESH: Duration = Duration::from_secs(60);

pub struct Index {
    /// The folder the shares' files are in
    at: PathBuf,
    /// By the share's name: None where its file can't be used
    shares: Mutex<HashMap<String, Option<Arc<Mutex<Share>>>>>,
}

static INDEX: Mutex<Option<Arc<Index>>> = Mutex::new(None);

/// Keep them in `at` from now on (main.rs, as the installer starts)
pub fn open(at: PathBuf) {
    *INDEX.lock().unwrap() = Some(Arc::new(Index::new(at)));
}

/// A folder's names, when it is on a network share; None when it isn't, for
/// the caller to list
pub fn list(dir: &Path) -> Option<io::Result<Vec<Named>>> {
    let index = INDEX.lock().unwrap().clone()?;
    let (top, share) = share_of(dir)?;
    let rel = dir.strip_prefix(&top).ok()?.to_string_lossy().into_owned();
    Some(index.list(dir, &share, &rel))
}

/// The kept folders under `dir`, on a network share, each checked for
/// changes several at a time, before a look goes through them one by one:
/// each check is one short wait on the server (measured: 21.7 s for 2,192
/// folders one at a time). One that changed is listed when the look is there
pub fn ahead(dir: &Path, stop: &dyn Fn() -> bool) {
    let Some(index) = INDEX.lock().unwrap().clone() else { return };
    let Some((top, share)) = share_of(dir) else { return };
    let Ok(rel) = dir.strip_prefix(&top) else { return };
    index.ahead(&top, &share, &rel.to_string_lossy(), stop);
}

/// What each name in a folder is, hidden ones too: its path, whether it is a
/// file, whether a folder; neither for a link. A share's from what is kept
/// of it. None in a folder that can't be read
pub fn kinds(dir: &Path) -> Vec<(PathBuf, bool, bool)> {
    match list(dir) {
        Some(l) => l.unwrap_or_default().into_iter().map(|(e, link)| (dir.join(&e.name), !e.dir && !link, e.dir)).collect(),
        None => std::fs::read_dir(dir).into_iter().flatten().flatten()
            .filter_map(|e| e.file_type().ok().map(|t| (e.path(), t.is_file(), t.is_dir()))).collect(),
    }
}

/// Whether `p` is a file on a network share, and its size: Some(None) for one that isn't there, from its folder's
/// names, one question for the folder rather than for each file. None to look at it itself: not on a share, or one
/// written over in place
pub fn file(p: &Path) -> Option<Option<u64>> {
    found(p).map(|f| f.map(|(bytes, _)| bytes))
}

/// A file's bytes and date (seconds since 1970), a share's from what is kept of it; None for one that isn't there
pub fn stamp(p: &Path) -> Option<(u64, i64)> {
    found(p).unwrap_or_else(|| {
        let m = std::fs::metadata(p).ok().filter(|m| m.is_file())?;
        Some((m.len(), named(String::new(), &m).0.modified))
    })
}

fn found(p: &Path) -> Option<Option<(u64, i64)>> {
    let index = INDEX.lock().unwrap().clone()?;
    let dir = p.parent()?;
    let (top, share) = share_of(dir)?;
    let rel = dir.strip_prefix(&top).ok()?.to_string_lossy().into_owned();
    index.file(dir, &share, &rel, &p.file_name()?.to_string_lossy())
}

/// `p.is_file()`, a share's from what is kept of it
pub fn is_file(p: &Path) -> bool {
    file(p).map_or_else(|| p.is_file(), |f| f.is_some())
}

/// A file's bytes, 0 for one that isn't there, a share's from what is kept of it
pub fn size(p: &Path) -> u64 {
    file(p).map_or_else(|| std::fs::metadata(p).map(|m| m.len()).unwrap_or(0), |f| f.unwrap_or(0))
}

/// A folder's names as they are now, and whether every one could be looked at
pub fn read(dir: &Path) -> io::Result<(Vec<Named>, bool)> {
    let (mut out, mut whole) = (Vec::new(), true);
    for e in std::fs::read_dir(dir)? {
        match e.and_then(|e| e.metadata().map(|m| (e, m))) {
            Ok((e, m)) => out.push(named(e.file_name().to_string_lossy().into_owned(), &m)),
            Err(_) => whole = false,
        }
    }
    Ok((out, whole))
}

fn named(name: String, m: &std::fs::Metadata) -> Named {
    let modified = m.modified().ok().and_then(|t| t.duration_since(UNIX_EPOCH).ok()).map_or(0, |d| d.as_secs() as i64);
    (Entry { name, dir: m.is_dir(), bytes: m.len(), modified }, m.file_type().is_symlink())
}

fn date(dir: &Path) -> io::Result<i64> {
    let t = std::fs::metadata(dir)?.modified()?;
    Ok(t.duration_since(UNIX_EPOCH).map_or(0, |d| d.as_nanos() as i64))
}

/// Whether a file, by its folder and name, may be written over in place
fn live(dir: &str, name: &str) -> bool {
    let low = name.to_lowercase();
    let e = low.rsplit_once('.').map_or("", |(_, e)| e);
    LIVE.contains(&e) || e.starts_with("state") || low.starts_with("vmu_save_")
        || dir.split(['/', '\\']).any(|d| SAVED_IN.contains(&d.to_lowercase().as_str()))
}

impl Index {
    pub fn new(at: PathBuf) -> Index {
        Index { at, shares: Mutex::new(HashMap::new()) }
    }

    fn share(&self, name: &str) -> Option<Arc<Mutex<Share>>> {
        self.shares
            .lock()
            .unwrap()
            .entry(name.to_string())
            .or_insert_with(|| match Share::open(&self.at, name) {
                Ok(s) => Some(Arc::new(Mutex::new(s))),
                Err(e) => {
                    log_line!("the share's index cannot be kept: {e}");
                    None
                }
            })
            .clone()
    }

    pub fn file(&self, dir: &Path, share: &str, rel: &str, name: &str) -> Option<Option<(u64, i64)>> {
        if live(rel, name) {
            return None;
        }
        let at = self.share(share)?;
        // (a share's file names are found in any case, as this computer's own volumes find them)
        let low = name.to_lowercase();
        if let Some((_, files)) = at.lock().unwrap().looked.get(rel).filter(|(t, _)| t.elapsed() < FRESH) {
            return Some(files.get(&low).copied());
        }
        let files: HashMap<String, (u64, i64)> = match self.list(dir, share, rel) {
            Ok(l) => files_of(&l),
            Err(e) if matches!(e.kind(), io::ErrorKind::NotFound | io::ErrorKind::NotADirectory) => HashMap::new(),
            Err(_) => return None,
        };
        let found = files.get(&low).copied();
        at.lock().unwrap().looked.insert(rel.to_string(), (Instant::now(), files));
        Some(found)
    }

    fn ahead(&self, top: &Path, share: &str, rel: &str, stop: &dyn Fn() -> bool) {
        let Some(at) = self.share(share) else { return };
        let under: Vec<String> = {
            let mut s = at.lock().unwrap();
            s.ahead.clear();
            s.kept.keys().filter(|d| Path::new(d).starts_with(rel)).cloned().collect()
        };
        let got = crate::several::each(&under, stop, |d| unchanged(&at, &top.join(d), d).ok().flatten().map(|l| (Instant::now(), l)), |_| ());
        at.lock().unwrap().ahead.extend(under.into_iter().zip(got).filter_map(|(d, l)| Some((d, l.flatten()?))));
    }

    pub fn list(&self, dir: &Path, share: &str, rel: &str) -> io::Result<Vec<Named>> {
        let Some(share) = self.share(share) else { return read(dir).map(|r| r.0) };
        let checked = share.lock().unwrap().ahead.remove(rel).filter(|(t, _)| t.elapsed() < FRESH);
        if let Some((t, l)) = checked {
            // (its files looked for one by one next: not checked again for that)
            share.lock().unwrap().looked.insert(rel.to_string(), (t, files_of(&l)));
            return Ok(l);
        }
        if let Some(l) = unchanged(&share, dir, rel)? {
            return Ok(l);
        }
        let before = date(dir)?;
        let (out, whole) = read(dir)?;
        // (one changed while it was read isn't kept, nor one with a name that couldn't be looked at)
        if whole && date(dir)? == before {
            let k = Kept { d: rel.to_string(), m: before, e: out.iter().map(|(e, link)| (e.name.clone(), if *link { LINK } else if e.dir { DIR } else { FILE }, e.bytes, e.modified)).collect() };
            let mut s = share.lock().unwrap();
            let mut line = serde_json::to_vec(&k)?;
            line.push(b'\n');
            if let Err(e) = s.file.write_all(&line) {
                log_line!("the share's index: {e}");
            }
            s.kept.insert(k.d.clone(), k);
        }
        Ok(out)
    }
}

/// A folder's files, by their names in lower case
fn files_of(l: &[Named]) -> HashMap<String, (u64, i64)> {
    l.iter().filter(|(e, link)| !e.dir && !link).map(|(e, _)| (e.name.to_lowercase(), (e.bytes, e.modified))).collect()
}

/// A folder's names as they are kept, when its date is the one kept; those
/// written over in place looked at now
fn unchanged(share: &Mutex<Share>, dir: &Path, rel: &str) -> io::Result<Option<Vec<Named>>> {
    let before = date(dir)?;
    let Some(k) = share.lock().unwrap().kept.get(rel).filter(|k| k.m == before).cloned() else { return Ok(None) };
    let mut out = Vec::with_capacity(k.e.len());
    for (name, what, bytes, modified) in k.e {
        if what == FILE && live(rel, &name) {
            let m = std::fs::symlink_metadata(dir.join(&name))?;
            out.push(named(name, &m));
        } else {
            out.push((Entry { name, dir: what == DIR, bytes, modified }, what == LINK));
        }
    }
    Ok(Some(out))
}

impl Share {
    /// The share's file, read: a folder's last line is the one that counts,
    /// and a line cut short (the installer quit as it wrote it) is left
    /// out. Written anew when it holds either
    fn open(at: &Path, name: &str) -> io::Result<Share> {
        std::fs::create_dir_all(at)?;
        let path = at.join(format!("{}.jsonl", Sha256::digest(name.as_bytes())[..8].iter().map(|b| format!("{b:02x}")).collect::<String>()));
        let text = match std::fs::read(&path) {
            Ok(b) => b,
            Err(e) if e.kind() == io::ErrorKind::NotFound => Vec::new(),
            Err(e) => return Err(e),
        };
        let mut kept: HashMap<String, Kept> = HashMap::new();
        let mut lines = 0;
        for l in text.split(|b| *b == b'\n').filter(|l| !l.is_empty()) {
            lines += 1;
            if let Ok(k) = serde_json::from_slice::<Kept>(l) {
                kept.insert(k.d.clone(), k);
            }
        }
        if lines > kept.len() {
            let part = path.with_extension("part");
            let mut f = io::BufWriter::new(std::fs::File::create(&part)?);
            for k in kept.values() {
                serde_json::to_writer(&mut f, k)?;
                f.write_all(b"\n")?;
            }
            f.into_inner().map_err(|e| e.into_error())?.sync_all()?;
            std::fs::rename(&part, &path)?;
        }
        Ok(Share { file: std::fs::OpenOptions::new().create(true).append(true).open(&path)?, kept, looked: HashMap::new(), ahead: HashMap::new() })
    }
}

/// The share `p` is on: where it is mounted here, and its name on the
/// network, without the user's; None for one of this computer's own disks
#[cfg(target_os = "macos")]
fn share_of(p: &Path) -> Option<(PathBuf, String)> {
    use std::ffi::CStr;
    let mut list: *mut libc::statfs = std::ptr::null_mut();
    // SAFETY: getmntinfo_r_np gives a list of n of them, freed below
    let n = unsafe { getmntinfo_r_np(&mut list, libc::MNT_NOWAIT) };
    if n <= 0 || list.is_null() {
        return None;
    }
    let all = unsafe { std::slice::from_raw_parts(list, n as usize) };
    let text = |c: &[libc::c_char]| unsafe { CStr::from_ptr(c.as_ptr()) }.to_string_lossy().into_owned();
    let best = all
        .iter()
        .map(|m| (PathBuf::from(text(&m.f_mntonname)), m))
        .filter(|(on, _)| p.starts_with(on))
        .max_by_key(|(on, _)| on.components().count())
        .filter(|(_, m)| m.f_flags & libc::MNT_LOCAL as u32 == 0)
        .map(|(on, m)| (on, nameless(&text(&m.f_mntfromname))));
    unsafe { libc::free(list.cast()) };
    best
}

#[cfg(target_os = "macos")]
extern "C" {
    #[cfg_attr(target_arch = "x86_64", link_name = "getmntinfo_r_np$INODE64")]
    fn getmntinfo_r_np(mntbufp: *mut *mut libc::statfs, flags: libc::c_int) -> libc::c_int;
}

/// (measured on a Mac only: elsewhere every folder is listed each time, as before)
#[cfg(not(target_os = "macos"))]
fn share_of(_: &Path) -> Option<(PathBuf, String)> {
    None
}

/// "//me@nas/Games" without who is signed in
#[cfg(any(target_os = "macos", test))]
fn nameless(from: &str) -> String {
    let t = from.trim_start_matches('/');
    let (host, rest) = t.split_once('/').unwrap_or((t, ""));
    format!("{}/{rest}", host.rsplit_once('@').map_or(host, |(_, h)| h))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-shareindex-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(d.join("s")).unwrap();
        d
    }

    fn names(l: &[Named]) -> Vec<String> {
        let mut n: Vec<String> = l.iter().map(|(e, _)| format!("{} {}", e.name, e.bytes)).collect();
        n.sort();
        n
    }

    /// Kept over a restart, listed again once its date changes, a save written in place seen, and a last line cut
    /// short left out
    #[test]
    fn a_folder_kept() {
        let at = dir("kept");
        let s = at.join("s");
        std::fs::write(s.join("A.zip"), b"1234").unwrap();
        std::fs::write(s.join("A.srm"), b"12").unwrap();
        let ix = || Index::new(at.join("ix"));
        assert_eq!(names(&ix().list(&s, "nas/x", "s").unwrap()), ["A.srm 2", "A.zip 4"]);
        // what is kept is used: a game written over in place, its folder's date as it was, isn't looked at...
        std::fs::write(s.join("A.zip"), b"123456").unwrap();
        // ...and a save is
        std::fs::write(s.join("A.srm"), b"123").unwrap();
        assert_eq!(names(&ix().list(&s, "nas/x", "s").unwrap()), ["A.srm 3", "A.zip 4"]);
        // one file at a time: there in any case, not there, in no folder, and a save looked at itself
        let one = ix();
        assert_eq!(one.file(&s, "nas/x", "s", "a.ZIP").flatten().map(|f| f.0), Some(4));
        assert_eq!(one.file(&s, "nas/x", "s", "C.zip"), Some(None));
        assert_eq!(one.file(&at.join("no"), "nas/x", "no", "C.zip"), Some(None));
        assert_eq!(one.file(&s, "nas/x", "s", "A.srm"), None);
        // a file more: the folder's date is another
        std::fs::write(s.join("B.zip"), b"1").unwrap();
        assert_eq!(names(&ix().list(&s, "nas/x", "s").unwrap()), ["A.srm 3", "A.zip 6", "B.zip 1"]);
        // cut short
        let f = std::fs::read_dir(at.join("ix")).unwrap().next().unwrap().unwrap().path();
        let text = std::fs::read(&f).unwrap();
        std::fs::write(&f, &text[..text.len() - 9]).unwrap();
        assert_eq!(names(&ix().list(&s, "nas/x", "s").unwrap()), ["A.srm 3", "A.zip 6", "B.zip 1"]);
        assert_eq!(std::fs::read_to_string(&f).unwrap().lines().filter(|l| serde_json::from_str::<Kept>(l).is_err()).count(), 0);
        std::fs::remove_dir_all(&at).unwrap();
    }

    /// A real share (ZYPEROS_SHARE, a folder on it; ZYPEROS_SHARE_INDEX, where to keep it): how long the plan of
    /// what is there takes, and where it goes. Run with --ignored --nocapture
    #[test]
    #[ignore]
    fn a_real_share() {
        let (Ok(path), Ok(at)) = (std::env::var("ZYPEROS_SHARE"), std::env::var("ZYPEROS_SHARE_INDEX")) else { return };
        open(at.into());
        let src = crate::migsource::Source::Folder { path: path.clone().into() };
        let t = std::time::Instant::now();
        let d = crate::otheros::detect_in(&src, &[]).unwrap();
        println!("system read in {:.1} s", t.elapsed().as_secs_f64());
        let games = d.games.as_ref().and_then(|g| g.strip_prefix(&path).ok()).map(|g| g.to_string_lossy().into_owned()).unwrap_or_default();
        let r = crate::migsource::Reader::open(&src).unwrap();
        let mut last = std::time::Instant::now();
        let say = move |n: usize| if last.elapsed().as_secs() >= 5 {
            println!("{n} files in {:.0} s", t.elapsed().as_secs_f64());
            last = std::time::Instant::now();
        };
        let p = crate::migsource::counting(say, || crate::migplan::plan(&r, d.candidates.first().map(|c| c.os), &games));
        println!("{} items, {:.1} s", p.items.len(), t.elapsed().as_secs_f64());
        // Add Files' look through the same games, stage by stage
        if std::env::var_os("ZYPEROS_SHARE_LOOK").is_none() {
            return;
        }
        let t = std::time::Instant::now();
        let mut said = (String::new(), std::time::Instant::now());
        let scan = crate::games::scan(&[PathBuf::from(&path).join(&games)], None, &mut |p| {
            let text = format!("{p:?}");
            let stage = text.split([' ', '{']).next().unwrap_or("").to_string();
            if stage != said.0 || said.1.elapsed().as_secs() >= 5 {
                println!("{:.0} s: {text}", t.elapsed().as_secs_f64());
                said = (stage, std::time::Instant::now());
            }
        }, &|| false);
        println!("{} games, {:.1} s", scan.games.len(), t.elapsed().as_secs_f64());
    }

    /// Folders checked ahead are used once, then asked about again; one that changed isn't taken from what was kept
    #[test]
    fn folders_checked_ahead() {
        let at = dir("ahead");
        let s = at.join("s");
        std::fs::create_dir(s.join("in")).unwrap();
        std::fs::write(s.join("A.zip"), b"1").unwrap();
        std::fs::write(s.join("in/B.zip"), b"1").unwrap();
        let ix = Index::new(at.join("ix"));
        ix.list(&s, "nas/x", "s").unwrap();
        ix.list(&s.join("in"), "nas/x", "s/in").unwrap();
        std::fs::write(s.join("C.zip"), b"1").unwrap();
        ix.ahead(&at, "nas/x", "s", &|| false);
        let ready = |ix: &Index| { let mut k: Vec<String> = ix.share("nas/x").unwrap().lock().unwrap().ahead.keys().cloned().collect(); k.sort(); k };
        assert_eq!(ready(&ix), ["s/in"]);
        assert_eq!(names(&ix.list(&s, "nas/x", "s").unwrap()), ["A.zip 1", "C.zip 1", "in ".to_string().as_str()].map(|n| if n == "in " { format!("in {}", std::fs::metadata(s.join("in")).unwrap().len()) } else { n.to_string() }));
        assert_eq!(names(&ix.list(&s.join("in"), "nas/x", "s/in").unwrap()), ["B.zip 1"]);
        assert!(ready(&ix).is_empty());
        // (a file added after is seen by the next look)
        std::fs::write(s.join("in/D.zip"), b"1").unwrap();
        assert_eq!(names(&ix.list(&s.join("in"), "nas/x", "s/in").unwrap()), ["B.zip 1", "D.zip 1"]);
        std::fs::remove_dir_all(&at).unwrap();
    }

    #[test]
    fn a_share_without_its_user() {
        assert_eq!(nameless("//me@10.0.0.2/Games"), "10.0.0.2/Games");
        assert_eq!(nameless("//nas/My%20Games"), "nas/My%20Games");
        assert_eq!(nameless("nas:/export"), "nas:/export");
        assert!(share_of(&std::env::temp_dir()).is_none());
    }
}
