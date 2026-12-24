// What reading a player's file said (a zip's names, a disc's tracks, a
// game's measured sizes), kept from one run to the next, so the same file
// isn't opened again: over a network share each open waits on the server
// (measured: 496 s to look through a 215 GB backup's games, its folders
// already known).
//
// Kept by the file's path, size and date: one of another size or date is
// read again. A file on a card is kept by the card's own id and its place on
// it, so the card is known again under another name or on another drive
// letter, and another card of the same name isn't taken for it. What is kept
// is what the file holds, never what the installer made of it, so a newer
// installer's own rules still apply; what Beehive read is kept by its way of
// reading too (beehive).
//
// A line of JSON for each, added as soon as it is known, in the installer's
// cache folder.

use std::collections::HashMap;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};

use serde::{de::DeserializeOwned, Deserialize, Serialize};
use sha2::{Digest, Sha256};

#[derive(Serialize, Deserialize)]
struct Line {
    k: String,
    v: serde_json::Value,
}

pub struct Store {
    file: std::fs::File,
    kept: HashMap<String, serde_json::Value>,
}

#[cfg_attr(test, allow(dead_code))]
static STORE: Mutex<Option<Arc<Mutex<Store>>>> = Mutex::new(None);

/// Where they are kept now; for the threads that open files (several.rs)
pub fn store() -> Option<Arc<Mutex<Store>>> {
    #[cfg(test)]
    return MINE.with(|m| m.borrow().clone());
    #[cfg(not(test))]
    STORE.lock().unwrap().clone()
}

/// This thread keeps them in `s`: a test's threads in that test's own
pub fn use_store(s: Option<Arc<Mutex<Store>>>) {
    #[cfg(test)]
    MINE.with(|m| *m.borrow_mut() = s);
    #[cfg(not(test))]
    let _ = s;
}

// (each test its own: they write files of one name and size within a second)
#[cfg(test)]
thread_local!(pub static MINE: std::cell::RefCell<Option<Arc<Mutex<Store>>>> = const { std::cell::RefCell::new(None) });

/// Keep them in the file `at` from now on (main.rs, as the installer starts)
pub fn open(at: &Path) {
    match Store::open(at) {
        Ok(s) => *STORE.lock().unwrap() = Some(Arc::new(Mutex::new(s))),
        Err(e) => log_line!("what files hold cannot be kept: {e}"),
    }
}

/// What `make` says of `files`, from what was kept where they are as they
/// were. None from `make` (it couldn't be read) isn't kept: it is asked
/// again. A "no" that was read (a disc no .hive is made of) is an answer to
/// keep, not a None: `T` an Option of its own, Some(None)
pub fn of<T: Serialize + DeserializeOwned>(what: &str, files: &[&Path], make: impl FnOnce() -> Option<T>) -> Option<T> {
    let Some((store, k)) = store().and_then(|s| Some((s, key(what, files)?))) else { return make() };
    if let Some(v) = store.lock().unwrap().get(&k) {
        return Some(v);
    }
    let v = make()?;
    store.lock().unwrap().put(k, &v);
    Some(v)
}

/// The files a sheet or a playlist in `dir` names, kept as they are from
/// `dir`: a card's folder may be somewhere else the next time
pub fn named(what: &str, list: &Path, make: impl FnOnce() -> Option<Vec<PathBuf>>) -> Option<Vec<PathBuf>> {
    let dir = list.parent().unwrap_or(Path::new(""));
    // (a whole path kept by an installer before this joins as itself)
    of(what, &[list], || Some(make()?.into_iter().map(|p| p.strip_prefix(dir).map(Path::to_path_buf).unwrap_or(p)).collect::<Vec<_>>()))
        .map(|l| l.into_iter().map(|p| dir.join(p)).collect())
}

/// The part of `what` that says whose reading it is: the Beehive commit that
/// what is kept was first read by. It moves only when Beehive reads a game
/// another way (another makes, seconds, bytes or measured size of the same
/// file), so what was read of a player's games outlives an update that
/// doesn't. READ_ALIKE has every commit since that reads them the same
pub fn beehive() -> &'static str {
    READ_ALIKE[0]
}

/// The Beehive commits whose reading of a game is the same, the first the
/// one kept by. Pinning another (Cargo.toml), look at what changed in its
/// packager/src between: add it here when a game reads the same, or put it
/// here alone when it doesn't
const READ_ALIKE: &[&str] = &[
    "f1e0bb2b9a484daa535e1dd546454ac0b1256fab",
    // (an MSU-1 game's folder listed once: the same files found)
    "d898ef8dea09de3f6ba58f887438b9d3829b73eb",
];

/// Where each card is mounted, and its id (cards.rs, volume_id)
static CARDS: Mutex<Vec<(PathBuf, String)>> = Mutex::new(Vec::new());

/// The cards in now (cards::list, each time they're listed)
pub fn cards(all: &[crate::cards::Card]) {
    *CARDS.lock().unwrap() = all.iter().filter_map(|c| Some((PathBuf::from(c.volume.as_ref()?), c.volume_id.clone()?))).collect();
}

/// The place `f` is kept by: on one of `cards`, the card's id and its path
/// from the card's top; else its whole path
fn place(cards: &[(PathBuf, String)], f: &Path) -> String {
    cards.iter().find_map(|(at, id)| Some(format!("card {id}\n{}", f.strip_prefix(at).ok()?.to_string_lossy())))
        .unwrap_or_else(|| f.to_string_lossy().into_owned())
}

/// None when one of them isn't there
fn key(what: &str, files: &[&Path]) -> Option<String> {
    let mut h = Sha256::new();
    h.update(what.as_bytes());
    let cards = CARDS.lock().unwrap().clone();
    for f in files {
        let (bytes, date) = crate::shareindex::stamp(f)?;
        h.update([0]);
        h.update(place(&cards, f).as_bytes());
        h.update([0]);
        h.update(bytes.to_le_bytes());
        h.update(date.to_le_bytes());
    }
    Some(h.finalize()[..16].iter().map(|b| format!("{b:02x}")).collect())
}

impl Store {
    /// A line cut short (the installer quit as it wrote it) is left out, and
    /// the file written anew without it
    pub fn open(at: &Path) -> io::Result<Store> {
        let text = match std::fs::read(at) {
            Ok(b) => b,
            Err(e) if e.kind() == io::ErrorKind::NotFound => Vec::new(),
            Err(e) => return Err(e),
        };
        let mut kept = HashMap::new();
        let mut lines = 0;
        for l in text.split(|b| *b == b'\n').filter(|l| !l.is_empty()) {
            lines += 1;
            if let Ok(l) = serde_json::from_slice::<Line>(l) {
                kept.insert(l.k, l.v);
            }
        }
        if lines > kept.len() {
            let part: PathBuf = at.with_extension("part");
            let mut f = io::BufWriter::new(std::fs::File::create(&part)?);
            for (k, v) in &kept {
                serde_json::to_writer(&mut f, &serde_json::json!({ "k": k, "v": v }))?;
                f.write_all(b"\n")?;
            }
            f.into_inner().map_err(|e| e.into_error())?.sync_all()?;
            std::fs::rename(&part, at)?;
        }
        Ok(Store { file: std::fs::OpenOptions::new().create(true).append(true).open(at)?, kept })
    }

    fn get<T: DeserializeOwned>(&self, k: &str) -> Option<T> {
        self.kept.get(k).and_then(|v| T::deserialize(v).ok())
    }

    fn put<T: Serialize>(&mut self, k: String, v: &T) {
        let Ok(v) = serde_json::to_value(v) else { return };
        let mut line = serde_json::json!({ "k": k, "v": v }).to_string().into_bytes();
        line.push(b'\n');
        if let Err(e) = self.file.write_all(&line) {
            log_line!("what files hold: {e}");
        }
        self.kept.insert(k, v);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Kept over a restart, a last line cut short left out
    #[test]
    fn kept_and_read_back() {
        let at = std::env::temp_dir().join(format!("zyperos-kept-{}.jsonl", std::process::id()));
        let _ = std::fs::remove_file(&at);
        let mut s = Store::open(&at).unwrap();
        s.put("a".into(), &vec!["Game.nes".to_string()]);
        s.put("b".into(), &0.123456789012345f64);
        drop(s);
        std::fs::OpenOptions::new().append(true).open(&at).unwrap().write_all(b"{\"k\":\"c\",\"v\":[1").unwrap();
        for _ in 0..2 {
            let s = Store::open(&at).unwrap();
            assert_eq!(s.get::<Vec<String>>("a").unwrap(), ["Game.nes"]);
            assert_eq!(s.get::<f64>("b"), Some(0.123456789012345));
            assert_eq!(s.get::<Vec<u8>>("c"), None);
        }
        assert_eq!(std::fs::read_to_string(&at).unwrap().lines().count(), 2);
        std::fs::remove_file(&at).unwrap();
    }

    /// A second look opens nothing: every file's bytes gone, its size and date as they were, the games are the same
    #[test]
    fn a_look_again_opens_nothing() {
        let d = std::env::temp_dir().join(format!("zyperos-kept-look-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(d.join("g/any")).unwrap();
        let z = d.join("g/any/Game.zip");
        let mut w = zip::ZipWriter::new(std::fs::File::create(&z).unwrap());
        w.start_file("Game.nes", zip::write::SimpleFileOptions::default()).unwrap();
        w.write_all(b"game").unwrap();
        w.finish().unwrap();
        std::fs::copy(Path::new(env!("CARGO_MANIFEST_DIR")).join("testdata/sevenz/game.7z"), d.join("g/any/Other.7z")).unwrap();
        let look = || {
            MINE.with(|m| *m.borrow_mut() = Some(Arc::new(Mutex::new(Store::open(&d.join("kept.jsonl")).unwrap()))));
            crate::games::scan(&[d.join("g")], None, &mut |_| {}, &|| false).games.iter()
                .map(|g| format!("{} {:?} {:?} {}", g.name, g.tag, g.makes, g.why)).collect::<Vec<_>>()
        };
        let one = look();
        assert_eq!(one.len(), 2, "{one:?}");
        assert!(one[0].contains("\"FC\"") || one[0].contains("NES"), "{one:?}");
        for f in ["Game.zip", "Other.7z"] {
            let f = d.join("g/any").join(f);
            let m = std::fs::metadata(&f).unwrap();
            std::fs::write(&f, vec![0; m.len() as usize]).unwrap();
            std::fs::File::options().write(true).open(&f).unwrap().set_modified(m.modified().unwrap()).unwrap();
        }
        assert_eq!(look(), one);
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// A card by its id, whatever its name; a file anywhere else by its path
    #[test]
    fn a_card_known_by_its_id() {
        let at = |v: &str, id: &str| vec![(PathBuf::from(v), id.to_string())];
        let one = place(&at("/Volumes/ROMS", "A1"), Path::new("/Volumes/ROMS/Roms/x.zip"));
        assert_eq!(place(&at("/Volumes/NEXTUI", "A1"), Path::new("/Volumes/NEXTUI/Roms/x.zip")), one);
        assert_ne!(place(&at("/Volumes/ROMS", "B2"), Path::new("/Volumes/ROMS/Roms/x.zip")), one);
        // (a name that only begins the same is no folder of it)
        assert_eq!(place(&at("/Volumes/ROMS", "A1"), Path::new("/Volumes/ROMS 1/x.zip")), "/Volumes/ROMS 1/x.zip");
    }

    /// The Beehive pinned reads games as the one the kept ones were read by: a new pin has to be looked at (READ_ALIKE)
    #[test]
    fn the_pinned_beehive_reads_alike() {
        let t = include_str!("../Cargo.toml");
        let pin = t.lines().find(|l| l.starts_with("beehive = ")).and_then(|l| l.split("rev = \"").nth(1)).and_then(|r| r.split('"').next()).unwrap();
        assert!(READ_ALIKE.contains(&pin), "{pin} is not in kept.rs's READ_ALIKE");
    }

    /// A no that was read is kept; a file that couldn't be read is asked again
    #[test]
    fn a_no_is_kept_a_failure_is_not() {
        let d = std::env::temp_dir().join(format!("zyperos-kept-no-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        let f = d.join("a.chd");
        std::fs::write(&f, b"1").unwrap();
        MINE.with(|m| *m.borrow_mut() = Some(Arc::new(Mutex::new(Store::open(&d.join("kept.jsonl")).unwrap()))));
        assert_eq!(of::<Option<u8>>("t", &[&f], || None), None);
        assert_eq!(of("t", &[&f], || Some(None::<u8>)), Some(None));
        assert_eq!(of::<Option<u8>>("t", &[&f], || panic!("asked again")), Some(None));
        // (and one kept as a plain answer, by an installer before this, still reads)
        assert_eq!(of("u", &[&f], || Some(7u8)), Some(7));
        assert_eq!(of::<Option<u8>>("u", &[&f], || panic!("asked again")), Some(Some(7)));
        std::fs::remove_dir_all(&d).unwrap();
    }

    /// Another size or date, another key; and none for a file that isn't there
    #[test]
    fn keyed_by_size_and_date() {
        let f = std::env::temp_dir().join(format!("zyperos-kept-key-{}.zip", std::process::id()));
        std::fs::write(&f, b"1").unwrap();
        let one = key("zip", &[&f]).unwrap();
        assert_eq!(key("zip", &[&f]).unwrap(), one);
        assert_ne!(key("7z", &[&f]).unwrap(), one);
        std::fs::write(&f, b"12").unwrap();
        let two = key("zip", &[&f]).unwrap();
        assert_ne!(two, one);
        std::fs::File::options().write(true).open(&f).unwrap().set_modified(std::time::UNIX_EPOCH).unwrap();
        assert_ne!(key("zip", &[&f]).unwrap(), two);
        std::fs::remove_file(&f).unwrap();
        assert_eq!(key("zip", &[&f]), None);
        assert_eq!(beehive().len(), 40);
    }
}
