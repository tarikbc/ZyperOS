// ZyperOS Installer: the window, and the commands its page calls. Run with
// `--write` it is the helper instead, with no window (install.rs).
//
// Built on TortOS Installer by Eric Reinsmidt, from its MIT-licensed versions
// (LICENSES/MIT-TortOS-Installer.txt): the writer, the cards and the way each
// system opens a disk are his, adapted for ZyperOS; the page is ZyperOS's own.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

#[macro_use]
mod applog;
mod art;
mod cardclean;
mod audio;
mod audioconv;
#[cfg(test)]
mod realcard;
mod bios;
mod albumart;
mod cards;
mod cardscumm;
mod cardindex;
mod cardbak;
mod cardprob;
mod cardav;
mod cardm3u;
mod cardcomp;
mod carddel;
mod cardgames;
mod cardrep;
mod cardrn;
mod cardset;
mod cardinfo;
mod cardsaves;
mod cardlib;
mod cardfile;
mod carried;
mod closed;
mod device;
mod drive;
mod esmedia;
mod exfat;
mod convert;
mod games;
mod home;
mod kept;
mod image;
mod install;
mod lookup;
mod exfatcard;
mod ext4card;
mod migbackup;
mod migcopy;
mod migplan;
mod vmu;
mod psmc;
mod migsource;
mod otheros;
mod pico8;
mod prefetch;
mod pickers;
mod session;
mod portmaster;
mod panels;
mod r36s;
mod release;
mod sameas;
mod seed;
mod selfupdate;
mod several;
mod shareindex;
mod shrink;
mod soundfix;
mod squashfs;
mod tags;
mod tmdb;
mod unlink;
mod writer;

use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use tauri::{AppHandle, Emitter, Manager, State};

/// Windows' AutoPlay held off while a card is written. Blanking a card's table
/// makes Windows mount it as one unformatted volume, and AutoPlay then offered
/// to format it, or opened it and said "The directory name is invalid", in the
/// middle of an install (seen 2026-10-24). Windows asks the window in front
/// with the "QueryCancelAutoPlay" message before it shows anything, and an
/// answer of 1 cancels it: the installer's window answers so while it writes.
#[cfg(windows)]
mod autoplay {
    use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
    use windows::core::w;
    use windows::Win32::Foundation::{HWND, LPARAM, LRESULT, WPARAM};
    use windows::Win32::UI::Shell::{DefSubclassProc, SetWindowSubclass};
    use windows::Win32::UI::WindowsAndMessaging::RegisterWindowMessageW;

    pub static HOLD: AtomicBool = AtomicBool::new(false);
    static QUERY: AtomicU32 = AtomicU32::new(0);

    unsafe extern "system" fn answer(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM, _id: usize, _data: usize) -> LRESULT {
        if msg != 0 && msg == QUERY.load(Ordering::Relaxed) && HOLD.load(Ordering::Relaxed) {
            return LRESULT(1);
        }
        DefSubclassProc(hwnd, msg, wp, lp)
    }

    /// The window to answer from: called on its own thread
    pub fn watch(hwnd: isize) {
        unsafe {
            QUERY.store(RegisterWindowMessageW(w!("QueryCancelAutoPlay")), Ordering::Relaxed);
            let _ = SetWindowSubclass(HWND(hwnd as _), Some(answer), 1, 0);
        }
    }
}

/// The write under way, if any: its cancel flag.
#[derive(Default)]
struct Running(Mutex<Option<Arc<AtomicBool>>>);

/// Add games (games.rs): the last look through the player's folders, whose
/// games start's picks name by their ids, and the stop for the look
/// running. A look asked for while another runs stops that one, and only
/// the last asked for is kept: a look that ends after a newer one began is
/// the page's no longer, and its ids name other games (each look is
/// numbered, and the page names the look its picks are from)
/// The card's files, read once (cardindex.rs) and watched: each look and
/// the BIOS panel compare against them, not the card
#[derive(Default)]
struct CardFiles {
    index: Mutex<Option<Arc<cardindex::CardIndex>>>,
    /// One read at a time: a look that needs the index while it's read
    /// waits for that read
    reading: Mutex<()>,
    /// The watch on the card read, and its volume
    watch: Mutex<Option<(PathBuf, notify::RecommendedWatcher)>>,
    /// A job writing the card: what the watch sees is the installer's own
    writing: AtomicBool,
    /// "Files have changed on the card" told already for this index
    told: AtomicBool,
}

/// The card at `volume`'s files: the index read before, or read now (`again`:
/// read now whatever was read before, the player's Check it again)
fn card_index(app: &AppHandle, volume: &Path, again: bool) -> Arc<cardindex::CardIndex> {
    let cf = app.state::<CardFiles>();
    let _one = cf.reading.lock().unwrap();
    if !again {
        if let Some(i) = cf.index.lock().unwrap().as_ref().filter(|i| i.volume == volume) {
            return i.clone();
        }
    }
    let i = Arc::new(cardindex::CardIndex::read(volume));
    *cf.index.lock().unwrap() = Some(i.clone());
    cf.told.store(false, Ordering::SeqCst);
    watch_card(app, volume);
    i
}

/// A job wrote the card: its index goes, read again when next needed (and
/// each folder's look checked against that), and the watch speaks again
fn card_written(app: &AppHandle) {
    let cf = app.state::<CardFiles>();
    {
        let _one = cf.reading.lock().unwrap();
        *cf.index.lock().unwrap() = None;
    }
    cf.writing.store(false, Ordering::SeqCst);
}

/// Watches the card at `volume`'s Roms and Bios: a file there that isn't as
/// the index has it (the player's Finder, another app; not a job's own,
/// nor one the index read since) tells the page "card-changed", once until
/// the card is read again
fn watch_card(app: &AppHandle, volume: &Path) {
    use notify::Watcher;
    let cf = app.state::<CardFiles>();
    let mut w = cf.watch.lock().unwrap();
    if w.as_ref().is_some_and(|(v, _)| v == volume) {
        return;
    }
    *w = None;
    let a = app.clone();
    let watched = [volume.join("Roms"), volume.join("Bios")];
    let made = notify::recommended_watcher(move |r: notify::Result<notify::Event>| {
        let e = match r {
            Ok(e) => e,
            Err(e) => return log_line!("the card's watch: {e}"),
        };
        let cf = a.state::<CardFiles>();
        if cf.writing.load(Ordering::SeqCst) || cf.told.load(Ordering::SeqCst) {
            return;
        }
        let Some(i) = cf.index.lock().unwrap().clone() else { return };
        let changed = e.paths.iter()
            .filter(|p| watched.iter().any(|t| p.starts_with(t)))
            .any(|p| !i.agrees(p));
        if changed && !cf.told.swap(true, Ordering::SeqCst) {
            let _ = a.emit("card-changed", ());
        }
    });
    match made {
        Ok(mut watcher) => {
            // The volume, for Roms or Bios made after the watch began
            match watcher.watch(volume, notify::RecursiveMode::Recursive) {
                Ok(()) => *w = Some((volume.to_path_buf(), watcher)),
                Err(e) => log_line!("the card's watch on {}: {e}", volume.display()),
            }
        }
        Err(e) => log_line!("the card's watch: {e}"),
    }
}

/// Reads the card's files for Add Files (cardindex.rs), as it opens or the
/// card changes, before any folder needs them; `again`: the player's
/// Check it again. The number of files read
/// The test build this is, if it is one: the number ZYPEROS_TEST_BUILD held when it was
/// built, to tell test builds of one version apart (ZyperOS's version is the release's,
/// tools/check-version.sh). A release build has none.
/// Which handheld system the card or backup folder at `path` comes from
/// (otheros.rs): its folders' names only, read away from the page
#[tauri::command]
/// `labels`: the names of the card's partitions, where the page knows the card
async fn import_detect(path: String, labels: Option<Vec<String>>) -> Result<otheros::Detection, String> {
    tauri::async_runtime::spawn_blocking(move || otheros::detect(Path::new(&path), &labels.unwrap_or_default()))
        .await
        .map_err(|e| e.to_string())
}

/// The partitions on a card the installer reads itself (migsource.rs): ext4,
/// and exFAT the computer didn't mount; read by the installer itself on a Mac
/// (the first asks for the password) and Windows, mounted read-only on Linux
#[tauri::command]
async fn import_card_parts(card: String) -> Result<Vec<migsource::CardPart>, String> {
    tauri::async_runtime::spawn_blocking(move || migsource::card_parts(&card)).await.map_err(|e| e.to_string())?
}

/// Which system a source comes from, as import_detect does, for any source:
/// a folder or a card's ext4 partition
#[tauri::command]
async fn import_detect_in(source: migsource::Source, labels: Option<Vec<String>>) -> Result<otheros::Detection, String> {
    tauri::async_runtime::spawn_blocking(move || otheros::detect_in(&source, &labels.unwrap_or_default()))
        .await
        .map_err(|e| e.to_string())?
}

/// What the Migration Assistant makes of a source (migplan.rs): each file
/// that comes over and where, each that doesn't and why, and the summary's
/// rows. `games`: the detection's games folder, from the source's top
#[tauri::command]
async fn import_plan(app: AppHandle, source: migsource::Source, os: Option<otheros::Os>, games: String) -> Result<migplan::Plan, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let r = migsource::Reader::open(&source)?;
        let top = migsource::top(&source);
        let games = std::path::Path::new(&games).strip_prefix(&top).map(|g| g.to_string_lossy().into_owned()).unwrap_or(games);
        // The files found so far, to the page five times a second ("import-reading")
        let mut last = std::time::Instant::now();
        let say = move |files: usize| {
            if last.elapsed().as_millis() >= 200 {
                let _ = app.emit("import-reading", files);
                last = std::time::Instant::now();
            }
        };
        Ok(migsource::counting(say, || migplan::plan(&r, os, &games)))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// An old card's music, menu music and video folders on its Linux partition,
/// for the Audio and Video tab (import_card_av): by the folder here standing
/// for each, the card and that folder on it
static OLD_AV: Mutex<Vec<(PathBuf, games::Fetch, String)>> = Mutex::new(Vec::new());

/// An old card's folder `dir` (from its top), as the folder here its files
/// are read into: from a partition the installer reads itself (ext4, an
/// exFAT one the computer didn't mount, a split card's games side)
fn old_card_place(app: &AppHandle, source: &migsource::Source, dir: &str) -> Result<(games::Fetch, String, PathBuf), String> {
    let Some((card, slot)) = migsource::card_part(source) else { return Err("That card's files are in a folder: add it as one.".into()) };
    let cache = app.path().app_cache_dir().map_err(|_| "This computer has no folder for the installer's own files.".to_string())?;
    // (one copy for each card and partition, by its name: a card's disk name)
    let name: String = format!("{card}-{slot}").chars().map(|c| if c.is_ascii_alphanumeric() || c == '-' { c } else { '_' }).collect();
    let fetch = games::Fetch { src: source.clone(), mirror: cache.join("old-card").join(name) };
    let top = migsource::top(source);
    let dir = Path::new(dir).strip_prefix(&top).map(|g| g.to_string_lossy().into_owned()).unwrap_or(dir.to_string());
    let dir = dir.trim_matches('/').to_string();
    let at = fetch.here(&dir);
    std::fs::create_dir_all(&at).map_err(|e| format!("{}: {e}", at.display()))?;
    Ok((fetch, dir, at))
}

/// An old card's music, menu music or video folder on its Linux partition,
/// for the Audio and Video tab: the folder here it is looked through in
/// (its songs read into it as they're listed, its videos when copied)
#[tauri::command]
fn import_card_av(app: AppHandle, source: migsource::Source, dir: String) -> Result<String, String> {
    let (fetch, dir, at) = old_card_place(&app, &source, &dir)?;
    let mut all = OLD_AV.lock().unwrap();
    all.retain(|(p, _, _)| *p != at);
    all.push((at.clone(), fetch, dir));
    Ok(at.to_string_lossy().into_owned())
}

/// A song or video from an old card's Linux partition (import_card_av), read
/// from it into its place here before it's made smaller or copied (a song
/// read already, when listed; one let go after an earlier copy, again): let
/// go when the guard goes, unless it's kept for the copy (the compressing
/// ahead's), as a game's are (games.rs's let_go)
struct OldAv(Option<PathBuf>);
impl Drop for OldAv {
    fn drop(&mut self) {
        if let Some(p) = &self.0 {
            let _ = std::fs::remove_file(p);
        }
    }
}
fn old_av_read(pick: &audio::Pick) -> Result<OldAv, String> {
    let p = PathBuf::from(&pick.path);
    let found = OLD_AV.lock().unwrap().iter().find(|(root, _, _)| p.starts_with(root)).map(|(_, f, _)| f.clone());
    let Some(fetch) = found else { return Ok(OldAv(None)) };
    let r = migsource::Reader::open(&fetch.src)?;
    fetch.get_one(&r, &p)?;
    Ok(OldAv(Some(p)))
}

/// An old card's games folder on its Linux partition, for the Games tab: the
/// folder here its games are looked through in, as a folder picked is (its
/// sheets, lists and box art read into it; games::scan_card)
#[tauri::command]
fn import_card_games(app: AppHandle, source: migsource::Source, games: String) -> Result<String, String> {
    let (fetch, games, at) = old_card_place(&app, &source, &games)?;
    app.state::<Games>().old_cards.lock().unwrap().insert(at.clone(), (fetch, games));
    Ok(at.to_string_lossy().into_owned())
}

/// The Migration Assistant's Card Backup (migbackup.rs): the source copied
/// whole to a new folder `name` in `parent`, each file checked, progress as
/// "migration-backup-progress" { done, total } in bytes (card_backup's
/// "backup-progress" is a game's). Stopped by import_backup_stop
#[tauri::command]
async fn import_backup(app: AppHandle, source: migsource::Source, parent: String, name: String)
                       -> Result<migbackup::Backup, String> {
    let stop = app.state::<BackupStop>().0.clone();
    stop.store(false, Ordering::SeqCst);
    tauri::async_runtime::spawn_blocking(move || {
        // (a card can take hours: the computer sleeping would stop it)
        let _awake = Awake::hold();
        let mut last = std::time::Instant::now();
        migbackup::backup(&source, Path::new(&parent), &name, &mut |done, total| {
            if done == total || last.elapsed().as_millis() >= 200 {
                let _ = app.emit("migration-backup-progress", serde_json::json!({ "done": done, "total": total }));
                last = std::time::Instant::now();
            }
        }, &stop)
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Where Card Backup puts a card: Documents/ZyperOS Backups, and the free
/// bytes for it. Not made here: only a backup makes it (migbackup.rs). Or
/// `folder`, chosen instead (import_backup_pick), while it is there
#[tauri::command]
fn import_backup_parent(app: AppHandle, folder: Option<String>) -> Result<(String, Option<u64>), String> {
    if let Some(f) = folder {
        let free = Path::new(&f).is_dir().then(|| migbackup::free_for(Path::new(&f)));
        return free.map(|free| (f, free)).ok_or_else(|| "gone".into());
    }
    let d = app.path().document_dir().map_err(|e| e.to_string())?.join("ZyperOS Backups");
    let free = migbackup::free_for(&d);
    Ok((d.to_string_lossy().into_owned(), free))
}

/// Where to save `source`'s backup, chosen: a folder on this computer, a
/// drive or a share, with its free bytes; not one on the card itself
#[tauri::command]
async fn import_backup_pick(app: AppHandle, source: Option<migsource::Source>) -> Result<Option<(String, Option<u64>)>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let dialog = app.dialog().file().set_title("Choose where to save the backup");
        let Some(p) = pickers::start(&app, pickers::BACKUP_TO, dialog).blocking_pick_folder() else { return Ok(None) };
        let p = p.into_path().map_err(|e| format!("Opening that: {e}"))?;
        if source.is_some_and(|s| migbackup::on_source(&s, &p)) {
            return Err(migbackup::ON_SOURCE.into());
        }
        pickers::keep(&app, pickers::BACKUP_TO, &p);
        let free = migbackup::free_for(&p);
        Ok(Some((p.to_string_lossy().into_owned(), free)))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A card's backup folder on this computer, to migrate from
#[tauri::command]
async fn import_pick_folder(app: AppHandle) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let picked = pickers::start(&app, pickers::BACKUP, app.dialog().file().set_title("Choose the card's backup")).blocking_pick_folder();
        let picked = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()?;
        Ok(picked.map(|p| p.to_string_lossy().into_owned()))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// How small a source's box art gets at each level, from a sample of
/// `files` (as import_plan names them): shrink::cover_shares
#[tauri::command]
async fn import_art_shares(source: migsource::Source, files: Vec<String>) -> Result<shrink::CoverShares, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let r = migsource::Reader::open(&source)?;
        Ok(shrink::cover_shares(&files, &|p| r.read(p)))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// How small the box art of look `scan`'s lists gets at each level, or with
/// `videos`, their videos, from a sample of them (shrink.rs). Empty where
/// none of them are here to read (an old card's videos, read as they're
/// copied)
#[tauri::command]
async fn media_shares(app: AppHandle, scan: u64, videos: bool) -> Result<std::collections::BTreeMap<&'static str, f64>, String> {
    let cache = app.path().app_cache_dir().map_err(|_| "This computer has no folder for the installer's own files.".to_string())?;
    let list: Vec<(PathBuf, u64)> = {
        let state = app.state::<Games>();
        let scan = scan_named(&state, scan)?;
        scan.as_ref().expect("named").media_files(videos)
    };
    tauri::async_runtime::spawn_blocking(move || if videos { shrink::video_shares(&list, &cache) } else { shrink::covers_share(&list) })
        .await
        .map_err(|e| e.to_string())
}

/// Stops a Card Backup: what it copied is deleted
#[derive(Default)]
struct BackupStop(Arc<AtomicBool>);

#[tauri::command]
fn import_backup_stop(stop: State<BackupStop>) {
    stop.0.store(true, Ordering::SeqCst);
}

/// A Card Backup deleted, once read: only a folder it made
#[tauri::command]
async fn import_backup_delete(path: String) -> Result<(), String> {
    tauri::async_runtime::spawn_blocking(move || migbackup::delete(Path::new(&path))).await.map_err(|e| e.to_string())?
}

#[tauri::command]
fn test_build() -> Option<&'static str> {
    option_env!("ZYPEROS_TEST_BUILD").filter(|n| !n.is_empty())
}

#[tauri::command]
async fn index_card(app: AppHandle, card: Option<String>, again: Option<bool>) -> Result<usize, String> {
    let volume = card.and_then(|id| cards::list().into_iter().find(|c| c.id == id)).and_then(|c| c.volume).ok_or(NOT_MOUNTED)?;
    tauri::async_runtime::spawn_blocking(move || card_index(&app, Path::new(&volume), again.unwrap_or(false)).len())
        .await
        .map_err(|e| e.to_string())
}

#[derive(Default)]
struct Games {
    scan: Mutex<Option<games::Scan>>,
    /// Each folder's own look, and the card it was last checked against
    /// (its volume): a folder added is looked through alone, the others'
    /// looks taken from here, joined in the page's order (games::merge).
    /// Kept until the app closes: a folder taken off the list keeps its
    /// look for when it is added again, and a look is kept across cards,
    /// only checked against the card in now (Scan::recheck)
    looked: Mutex<Vec<(PathBuf, Option<PathBuf>, games::Scan)>>,
    /// A watch on each folder looked through (watch_folder): its flag set
    /// when anything in it changes on disk, so its kept look is not used
    /// again, and the folder is looked through anew
    watched: Mutex<std::collections::HashMap<PathBuf, (Arc<AtomicBool>, notify::RecommendedWatcher)>>,
    stop: Mutex<Arc<AtomicBool>>,
    asked: std::sync::atomic::AtomicU64,
    /// The old cards whose games are on a Linux partition (games.rs,
    /// from_card): by the folder here that stands for their games folder,
    /// the card and that folder on it (import_card_games)
    old_cards: Mutex<std::collections::HashMap<PathBuf, (games::Fetch, String)>>,
}

/// Folder `p`'s change flag: set by a watch on it (FSEvents on a Mac,
/// inotify, ReadDirectoryChangesW) whenever anything in it changes on disk,
/// as the card's own watch does (watch_card). Started the first time the
/// folder is looked through, set until then. None when the folder can't be
/// watched (the log says why): its kept look is never trusted then
fn watch_folder(games: &Games, p: &Path) -> Option<Arc<AtomicBool>> {
    use notify::Watcher;
    let mut w = games.watched.lock().unwrap();
    if let Some((flag, _)) = w.get(p) {
        return Some(flag.clone());
    }
    let flag = Arc::new(AtomicBool::new(true));
    let f = flag.clone();
    let at = p.to_path_buf();
    let made = notify::recommended_watcher(move |r: notify::Result<notify::Event>| match r {
        // (an access is no change: reading the folder for a look reports
        // some on Linux)
        Ok(e) if matches!(e.kind, notify::EventKind::Access(_)) => {}
        Ok(_) => f.store(true, Ordering::SeqCst),
        Err(e) => {
            log_line!("the watch on {}: {e}", at.display());
            f.store(true, Ordering::SeqCst);
        }
    });
    let mut watcher = match made {
        Ok(w) => w,
        Err(e) => {
            log_line!("the watch on {}: {e}", p.display());
            return None;
        }
    };
    let mode = if p.is_dir() { notify::RecursiveMode::Recursive } else { notify::RecursiveMode::NonRecursive };
    if let Err(e) = watcher.watch(p, mode) {
        log_line!("the watch on {}: {e}", p.display());
        return None;
    }
    w.insert(p.to_path_buf(), (flag.clone(), watcher));
    Some(flag)
}

/// The last look, when it is the one the page names (`scan`, its number)
fn scan_named<'a>(games: &'a Games, scan: u64) -> Result<std::sync::MutexGuard<'a, Option<games::Scan>>, String> {
    let s = games.scan.lock().unwrap();
    match s.as_ref() {
        None => Err("Look through your folders first.".into()),
        Some(x) if x.id != scan => Err("The games found changed since this list was made. Look through your folders again.".into()),
        Some(_) => Ok(s),
    }
}

/// The EmulationStation lists over the games picked (esmedia.rs), how many
/// of the look's games each is over, and what of them to bring
struct MediaPlan {
    lists: Vec<esmedia::List>,
    games_in: Vec<usize>,
    want: esmedia::Bring,
}

/// Add games: game `index` of `total` (`name`) starts being made into
/// something ("make"), sent ("send") or given its cover ("art"), for the
/// bees on the page; `job`, its place in the picks, for the page's queue.
/// "bios": the BIOS files picked, copied after the games
/// "made": a game made into a .hive with music, for the page's player
/// "sent" / "unsent": game `job`'s copy over, on the card or not
/// "media": file `index` of `total` of an EmulationStation list's covers
/// and videos onto the shelf whose tag is `name`, after the games.
/// "side": while the copy waits for the compressing, file `index` of
/// `total` of game `name`'s covers and videos; "side-art": game `name`'s
/// box art
#[derive(serde::Serialize, Clone)]
struct GamesStep {
    stage: &'static str,
    index: usize,
    total: usize,
    name: String,
    job: Option<usize>,
    #[serde(skip_serializing_if = "Option::is_none")]
    music: Option<Music>,
    /// A game just compressed ("sized"): its files' bytes before, and what
    /// it was made into after, as they are on disk
    #[serde(skip_serializing_if = "Option::is_none")]
    sizes: Option<(u64, u64)>,
    /// A game starting to copy ("send"): its bytes, for its own bar
    #[serde(skip_serializing_if = "Option::is_none")]
    bytes: Option<u64>,
    /// Covers and videos ("media"): which of the shelves' lists this is, of
    /// how many, for the copy's bar after the games
    #[serde(skip_serializing_if = "Option::is_none")]
    of: Option<(usize, usize)>,
    /// A game copied ("sent"): where each of its files went on the card,
    /// from the file it was copied from, so the page's player plays its
    /// music from the card once the cache it was made in goes
    #[serde(skip_serializing_if = "Option::is_none")]
    to: Option<Vec<(PathBuf, PathBuf)>>,
}

/// What the compressing hands the copy: a game made, to copy; or one that
/// failed, whose room in the copy's total goes
enum Made {
    Item(games::Item),
    Failed(usize),
}

/// What the copy does in its spare time (add_games): the covers and videos
/// of each game on the card, and a compressed game's box art, queued as each
/// game is copied; what went where, for the game lists written at the end
#[derive(Default)]
struct Side {
    queue: std::collections::VecDeque<SideJob>,
    /// Each list's (by its place in the plan) files sent onto a shelf: where
    /// each went, as an entry names it, or None (not wanted, or failed)
    placed: std::collections::HashMap<(usize, &'static str), std::collections::HashMap<PathBuf, Option<String>>>,
    /// The items whose box art has been seen to
    arted: std::collections::HashSet<usize>,
}

enum SideJob {
    /// A picture or video of list `list`, onto shelf `folder`, for game
    /// `name`: file `n` of its `of`. `whole`: one of the list's every
    /// file, sent once all its games are copied (`name` the shelf's tag)
    Media { list: usize, folder: &'static str, path: PathBuf, video: bool, name: String, n: usize, of: usize, whole: bool },
    /// Item `k`'s box art
    Art(usize),
}

/// What the compressing did, joined into the send's report after
#[derive(Default)]
struct MadeReport {
    made: usize,
    failed: Vec<(String, String)>,
    no_cover: Vec<(String, String)>,
}

/// This thread's work as macOS's "utility" work while held: compressing and
/// making videos smaller, long work the player waits on but needn't watch.
/// The window, its scenes and its music come first, so a slower computer
/// still answers; with nothing else to do it runs as fast as before (Apple's
/// Energy Efficiency Guide, "Prioritize Work with Quality of Service
/// Classes"). Its class before, given back when dropped. Elsewhere nothing
pub(crate) struct Background {
    #[cfg(target_os = "macos")]
    was: Option<libc::qos_class_t>,
}

impl Background {
    pub(crate) fn now() -> Background {
        #[cfg(target_os = "macos")]
        {
            let mut was = libc::qos_class_t::QOS_CLASS_UNSPECIFIED;
            let mut prio = 0;
            // SAFETY: this thread's own class read into locals, then set
            let read = unsafe { libc::pthread_get_qos_class_np(libc::pthread_self(), &mut was, &mut prio) } == 0;
            let set = unsafe { libc::pthread_set_qos_class_self_np(libc::qos_class_t::QOS_CLASS_UTILITY, 0) };
            if set != 0 {
                log_line!("background priority: {}", std::io::Error::from_raw_os_error(set));
            }
            Background { was: (read && set == 0 && !matches!(was, libc::qos_class_t::QOS_CLASS_UNSPECIFIED)).then_some(was) }
        }
        #[cfg(not(target_os = "macos"))]
        Background {}
    }
}

impl Drop for Background {
    fn drop(&mut self) {
        #[cfg(target_os = "macos")]
        if let Some(was) = self.was {
            // SAFETY: this thread's own class set back
            let r = unsafe { libc::pthread_set_qos_class_self_np(was, 0) };
            if r != 0 {
                log_line!("background priority back: {}", std::io::Error::from_raw_os_error(r));
            }
        }
    }
}

/// The computer kept from sleeping while held (its display may still turn
/// off): macOS's caffeinate, "-i", for as long as the installer lives at
/// most, stopped when dropped. Elsewhere nothing yet
struct Awake(Option<std::process::Child>);

impl Awake {
    fn hold() -> Awake {
        #[cfg(target_os = "macos")]
        {
            match std::process::Command::new("/usr/bin/caffeinate").args(["-i", "-w", &std::process::id().to_string()]).spawn() {
                Ok(c) => return Awake(Some(c)),
                Err(e) => log_line!("caffeinate: {e}: the computer may sleep during this"),
            }
        }
        Awake(None)
    }
}

impl Drop for Awake {
    fn drop(&mut self) {
        if let Some(c) = &mut self.0 {
            if let Err(e) = c.kill().and_then(|_| c.wait().map(|_| ())) {
                log_line!("caffeinate: {e}");
            }
        }
    }
}

/// A .hive just made, whose music the page's player can play while the
/// rest are compressed, as Beehive's Music Player plays a pack's: its
/// tracks (MSU-1 number, seconds) and its box art
#[derive(serde::Serialize, Clone)]
struct Music {
    path: PathBuf,
    cover: Option<PathBuf>,
    tracks: Vec<(u16, f64)>,
}

impl Music {
    fn of(hive: &Path, cover: Option<&Path>) -> Option<Music> {
        let m = beehive::hive::manifest(hive).ok()?;
        // A PC Engine CD's track 1 is its spoken warning not to play the
        // disc in a CD player: left out, as no music
        let warning = |n: u16| m.system == beehive::manifest::System::Pcecd && n == 1;
        let tracks: Vec<(u16, f64)> = m.tracks.iter().filter(|t| !warning(t.number))
            .map(|t| (t.number, t.samples as f64 / 44_100.0)).collect();
        (!tracks.is_empty()).then(|| Music { path: hive.to_path_buf(), cover: cover.map(Path::to_path_buf), tracks })
    }
}

/// The player's tracks open, by the number each was opened as (Beehive's
/// track_open, track_read and track_close)
#[derive(Default)]
struct Streams {
    next: std::sync::atomic::AtomicU32,
    open: Mutex<std::collections::HashMap<u32, Arc<Mutex<PlayStream>>>>,
}

/// A track the player has open: from a .hive, or CD audio from a .chd
/// (Beehive's PlayStream)
enum PlayStream {
    Hive(beehive::hive::TrackStream),
    Chd(beehive::chd_info::ChdAudioStream),
}

impl PlayStream {
    fn open(path: &Path, number: u16) -> Result<PlayStream, String> {
        Ok(if path.extension().is_some_and(|x| x.eq_ignore_ascii_case("chd")) {
            PlayStream::Chd(beehive::chd_info::ChdAudioStream::open(path, number).map_err(|e| format!("{e:#}"))?)
        } else {
            PlayStream::Hive(beehive::hive::TrackStream::open(path, number).map_err(|e| format!("{e:#}"))?)
        })
    }
    fn frames(&self) -> u64 {
        match self {
            PlayStream::Hive(s) => s.frames(),
            PlayStream::Chd(s) => s.frames(),
        }
    }
    fn read(&mut self, max: usize) -> Result<Vec<f32>, String> {
        match self {
            PlayStream::Hive(s) => s.read(max),
            PlayStream::Chd(s) => s.read(max),
        }
        .map_err(|e| format!("{e:#}"))
    }
}

#[derive(serde::Serialize)]
struct OpenedTrack {
    id: u32,
    /// Its length in sample frames, at 44.1 kHz
    frames: u64,
}

/// Opens one track of a .hive (or a .chd's CD audio) for the player, which
/// reads it a piece at a time with track_read, so it starts at once, and
/// closes it
#[tauri::command]
async fn track_open(streams: State<'_, Streams>, path: PathBuf, number: u16) -> Result<OpenedTrack, String> {
    let stream = tauri::async_runtime::spawn_blocking(move || PlayStream::open(&path, number))
        .await
        .map_err(|e| e.to_string())??;
    let frames = stream.frames();
    let id = streams.next.fetch_add(1, Ordering::Relaxed);
    streams.open.lock().unwrap().insert(id, Arc::new(Mutex::new(stream)));
    Ok(OpenedTrack { id, frames })
}

/// The next (up to) `frames` frames of an opened track, as little-endian
/// 32-bit floats: the left channel's, then the right's. Empty at its end
#[tauri::command]
async fn track_read(streams: State<'_, Streams>, id: u32, frames: usize) -> Result<tauri::ipc::Response, String> {
    let stream = streams.open.lock().unwrap().get(&id).cloned().ok_or("that track was closed")?;
    tauri::async_runtime::spawn_blocking(move || {
        let samples = stream.lock().unwrap().read(frames.min(441_000))?;
        Ok(tauri::ipc::Response::new(samples.iter().flat_map(|v| v.to_le_bytes()).collect::<Vec<u8>>()))
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
fn track_close(streams: State<'_, Streams>, id: u32) {
    streams.open.lock().unwrap().remove(&id);
}

/// The player's box art: the picture's bytes, only one fetched for a game
/// being added (art.rs puts them in the app's cache)
/// The encoder this computer has for making videos smaller (shrink.rs):
/// "AVFoundation" on a Mac, ffmpeg's path elsewhere, None where there is none
#[tauri::command]
fn video_encoder() -> Option<String> {
    shrink::video_encoder()
}

/// Audio and Video: what was added for one part, laid out as it goes on
/// the card (audio.rs), the card's files seen
#[tauri::command]
async fn scan_audio(kind: audio::Kind, paths: Vec<String>, card: Option<String>) -> Result<Vec<audio::Item>, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let volume = card.and_then(|id| cards::list().into_iter().find(|c| c.id == id)).and_then(|c| c.volume).map(PathBuf::from);
        // each in its order: an old card's folder (import_card_av) from the card, its songs read in as they're listed,
        // its videos listed unread; any other as it is
        let old = OLD_AV.lock().unwrap().clone();
        let mut out = Vec::new();
        for p in &paths {
            let Some((root, fetch, dir)) = old.iter().find(|(root, _, _)| root.as_os_str() == p.as_str()) else {
                out.extend(audio::scan(kind, std::slice::from_ref(p), volume.as_deref()));
                continue;
            };
            let r = migsource::Reader::open(&fetch.src)?;
            let files: Vec<(PathBuf, u64)> = fetch.files_under(&r, dir, audio::DEPTH).into_iter()
                .filter(|(f, _)| audio::ext_of(f).is_some_and(|e| kind.takes(&e))).collect();
            if kind == audio::Kind::Videos {
                out.extend(audio::listed(kind, p, root, &files, volume.as_deref()));
            } else {
                for (f, b) in &files {
                    fetch.get(&r, f, *b)?;
                }
                out.extend(audio::scan(kind, std::slice::from_ref(p), volume.as_deref()));
            }
        }
        Ok(out)
    })
    .await
    .map_err(|e| e.to_string())?
}

/// The card's music, menu music, audiobooks and videos, for the Card view
#[tauri::command]
async fn card_audio(card: String) -> Result<Vec<audio::OnCard>, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let c = cards::list().into_iter().find(|c| c.id == card).ok_or("The card is not there anymore.")?;
        let volume = c.volume.ok_or("The card's ZYPEROS volume is not mounted.")?;
        Ok(audio::on_card(Path::new(&volume)))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Folders and files the Card view's Delete took off the card: the bytes freed
#[tauri::command]
async fn card_audio_delete(card: String, names: Vec<(audio::Kind, String)>) -> Result<u64, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let c = cards::list().into_iter().find(|c| c.id == card).ok_or("The card is not there anymore.")?;
        let volume = c.volume.ok_or("The card's ZYPEROS volume is not mounted.")?;
        audio::delete(Path::new(&volume), &names)
    })
    .await
    .map_err(|e| e.to_string())?
}

/// The files of one of the card's Audio and Video folders (cardav.rs):
/// `kind` "music", "menu", "books" or "videos"; `folder` a path under its
/// folder, "" for the folder itself
#[tauri::command]
async fn card_av_files(card: String, kind: audio::Kind, folder: String) -> Result<Vec<cardav::AvFile>, String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || cardav::files(&volume, kind, &folder)).await.map_err(|e| e.to_string())?
}

/// The SD card changes staged in the Card view (renames, moves, new
/// folders, deletes), made in order when Save to Card starts, before the
/// copy (cardav::apply); "card-changes" events say how far it got
#[tauri::command]
async fn card_apply_changes(app: AppHandle, card: String, ops: Vec<cardav::Op>) -> Result<Vec<cardav::Applied>, String> {
    let volume = card_volume(&card)?;
    log_line!("card changes: {}", ops.len());
    let done = tauri::async_runtime::spawn_blocking(move || cardav::apply(&volume, &ops, &mut |p| { let _ = app.emit("card-changes", p); }))
        .await
        .map_err(|e| e.to_string())?;
    for a in done.iter().filter(|a| !a.done) {
        log_line!("card change not made: {}: {}", a.what, a.error.as_deref().unwrap_or("(no reason given)"));
    }
    Ok(done)
}

/// Make .m3u on the card (cardm3u.rs): `discs`, launch files in the
/// shelf's folder of `system` (its tag or folder), made one game `name`
#[tauri::command]
async fn card_make_m3u(app: AppHandle, card: String, system: String, name: String, discs: Vec<String>) -> Result<cardm3u::Made, String> {
    let volume = card_volume(&card)?;
    app.state::<CardFiles>().writing.store(true, Ordering::SeqCst);
    let a = app.clone();
    let r = tauri::async_runtime::spawn_blocking(move || cardm3u::make(&volume, &system, &name, &discs)).await.map_err(|e| e.to_string());
    card_written(&a);
    r?
}

/// The playlist the copy would write for discs on this computer, in
/// order, as one game (games::m3u_plan): nothing is written
#[tauri::command]
async fn m3u_plan(paths: Vec<String>, name: Option<String>) -> Result<games::M3uPlan, String> {
    let paths: Vec<PathBuf> = paths.into_iter().map(PathBuf::from).collect();
    tauri::async_runtime::spawn_blocking(move || games::m3u_plan(&paths, name.as_deref())).await.map_err(|e| e.to_string())?
}

/// The screen of the handheld a card is for (its board's own where the
/// board names another handheld): Audio and Video's "Fit the screen"
#[tauri::command]
fn handheld_screen(device: String, board: Option<String>) -> Option<(u32, u32)> {
    let d = cards::Device::from_id(&device)?;
    let carried = board.as_deref().filter(|b| !b.is_empty()).and_then(r36s::pick).and_then(|(b, _)| b.handheld);
    cards::screen(carried.unwrap_or(d.spec().id))
}

/// A song's bytes, for the list's ▶ (its own audio files only)
#[tauri::command]
async fn audio_bytes(path: PathBuf) -> Result<tauri::ipc::Response, String> {
    let ext = path.extension().map(|e| e.to_string_lossy().to_lowercase()).unwrap_or_default();
    if !["mp3", "m4a", "m4b", "mp4", "aac", "flac", "ogg", "oga", "opus", "wav"].contains(&ext.as_str()) {
        return Err("Not a song.".into());
    }
    tauri::async_runtime::spawn_blocking(move || {
        let mut b = std::fs::read(&path).map_err(|e| e.to_string())?;
        // MP3 sound in an MP4 relabeled so it plays here (soundfix.rs), in
        // this copy only
        soundfix::fix_bytes(&mut b);
        Ok(tauri::ipc::Response::new(b))
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
fn cover_bytes(app: AppHandle, path: PathBuf) -> Result<tauri::ipc::Response, String> {
    let cache = app.path().app_cache_dir().map_err(|e| e.to_string())?;
    if !path.starts_with(&cache) {
        return Err("Not a cover the installer fetched.".into());
    }
    std::fs::read(&path).map(tauri::ipc::Response::new).map_err(|e| e.to_string())
}

/// Add games, before it starts: for each pick, whether it is on the card
/// already and whether what it is made into is in the folder kept already
/// (both asked about), and about how many bytes it needs; the card's free
/// bytes
#[derive(serde::Serialize)]
#[serde(rename_all = "camelCase")]
struct GamesCheck {
    /// Each pick that can't be sent, and why (None for one that can): the
    /// page takes it out and lists it with the games that can't be added
    refused: Vec<Option<String>>,
    on_card: Vec<bool>,
    /// The bytes each one replaced takes off the card
    there: Vec<u64>,
    made_there: Vec<bool>,
    bytes: Vec<u64>,
    free: Option<u64>,
}

#[derive(serde::Serialize, Clone)]
struct ProgressEvent {
    phase: &'static str,
    done: u64,
    total: u64,
}

#[derive(serde::Serialize, Clone)]
struct FinishedEvent {
    ok: bool,
    cancelled: bool,
    message: String,
}

/// The cards in this computer and what is on each. Asks the system for its
/// disks, which takes a moment, so it runs off the window's thread.
#[tauri::command]
async fn list_cards() -> Vec<cards::Card> {
    let cards = tauri::async_runtime::spawn_blocking(cards::list).await.unwrap_or_default();
    // (an old card read directly, migsource.rs, let go once it's out)
    migsource::keep_only(&cards.iter().map(|c| c.id.clone()).collect::<Vec<_>>());
    cards
}

/// What the release row installs: for the screen to say which ZyperOS, and to
/// offer the devices it has an image for.
#[derive(serde::Serialize, Clone, Debug, PartialEq)]
struct Latest {
    /// "1.0.5", or "from <file>" with a local image in place of the download
    version: String,
    /// The devices the newest release has a card image for, and those with a
    /// local image: one with neither is In testing on the page, and its card
    /// comes from an image file
    devices: Vec<cards::Device>,
}

/// ZyperOS's latest version and its devices.
#[tauri::command]
async fn latest_zyperos() -> Result<Latest, String> {
    tauri::async_runtime::spawn_blocking(latest).await.map_err(|e| e.to_string())?
}

fn latest() -> Result<Latest, String> {
    // A carried handheld's variable is its image's: offered where that
    // image carries it
    let local: Vec<(cards::Device, PathBuf)> = cards::Device::all()
        .filter_map(|d| local_release(d).map(|p| (d, p)))
        .filter(|(d, p)| !d.carried() || image::carries(p, d.image()).is_ok_and(|c| c.contains(d)))
        .collect();
    let Some((_, path)) = local.first() else {
        let r = release::latest()?;
        return Ok(Latest { version: r.version().to_string(), devices: r.devices() });
    };
    // A local image installs its own device whatever the release has; the
    // others still download, where GitHub answers
    let released = release::latest().map(|r| r.devices()).unwrap_or_default();
    Ok(Latest {
        version: format!("from {}", path.file_name().unwrap_or_default().to_string_lossy()),
        devices: with_local(&released, &local.iter().map(|(d, _)| *d).collect::<Vec<_>>()),
    })
}

/// The released devices and the local ones together, in the page's order
fn with_local(released: &[cards::Device], local: &[cards::Device]) -> Vec<cards::Device> {
    cards::Device::all().filter(|d| released.contains(d) || local.contains(d)).collect()
}

/// The ZyperOS a handheld takes on its Update Channel (release::for_handheld),
/// for Update over Flash Drive's review: "1.2.0"
#[tauri::command]
async fn handheld_release(device: String, test: bool) -> Result<String, String> {
    tauri::async_runtime::spawn_blocking(move || release::for_handheld(&device, test).map(|r| r.version().to_string()))
        .await
        .map_err(|e| e.to_string())?
}

/// A newer installer, if one is out, and whether this one can put it in its
/// own place (selfupdate.rs). Says nothing when GitHub can't be asked: this
/// is only ever a notice.
#[tauri::command]
async fn installer_update(app: AppHandle) -> Option<selfupdate::Offer> {
    let pending = app.state::<selfupdate::Pending>();
    let why = match selfupdate::way(&pending.exe, pending.original()) {
        selfupdate::Way::InPlace => {
            // Tauri's updater first; when its look doesn't work (no
            // latest.json in the latest release, as up to 1.0.5), the
            // releases' look below
            #[cfg(any(target_os = "macos", windows))]
            if let Ok(offer) = selfupdate::check(&app, &pending).await {
                return offer;
            }
            None
        }
        selfupdate::Way::Page(why) => why,
    };
    let version = tauri::async_runtime::spawn_blocking(release::newer_installer).await.ok().flatten()?;
    Some(selfupdate::Offer { version, in_place: false, why: why.map(String::from) })
}

#[cfg(any(target_os = "macos", windows))]
#[derive(serde::Serialize, Clone)]
struct UpdateProgress {
    done: u64,
    /// 0 when the server didn't say
    total: u64,
}

/// Downloads the newer installer installer_update found and checks its
/// signature; its progress arrives as "update-progress" events. It doesn't
/// touch any card, so it may go on during a write.
#[tauri::command]
async fn download_update(app: AppHandle) -> Result<(), String> {
    #[cfg(any(target_os = "macos", windows))]
    {
        let pending = app.state::<selfupdate::Pending>();
        let mut last: Option<std::time::Instant> = None;
        selfupdate::download(&pending, |done, total| {
            if last.is_none_or(|t| t.elapsed().as_millis() >= 100) || Some(done) == total {
                let _ = app.emit("update-progress", UpdateProgress { done, total: total.unwrap_or(0) });
                last = Some(std::time::Instant::now());
            }
        })
        .await
    }
    #[cfg(not(any(target_os = "macos", windows)))]
    {
        let _ = app;
        Err("This installer cannot update itself on this system.".into())
    }
}

/// What restart_to_update says during a write; the page keeps offering it
const BEING_WRITTEN: &str = "A card is being written. Restart when it is done.";

/// Puts the downloaded installer in this one's place and opens it. Never
/// during a write; and no write starts while it goes in place.
#[tauri::command]
async fn restart_to_update(app: AppHandle) -> Result<(), String> {
    #[cfg(any(target_os = "macos", windows))]
    {
        let pending = app.state::<selfupdate::Pending>();
        {
            // Under the write's lock: start() looks at installing under it too
            let running = app.state::<Running>();
            let slot = running.0.lock().unwrap();
            if slot.is_some() {
                return Err(BEING_WRITTEN.into());
            }
            pending.installing.store(true, Ordering::SeqCst);
        }
        let handle = app.clone();
        let installed = tauri::async_runtime::spawn_blocking(move || {
            selfupdate::install(&handle.state::<selfupdate::Pending>())
        })
        .await
        .map_err(|e| e.to_string())
        .and_then(|r| r);
        match installed {
            Ok(()) => selfupdate::restart(&app, &pending),
            Err(e) => {
                pending.installing.store(false, Ordering::SeqCst);
                Err(e)
            }
        }
    }
    #[cfg(not(any(target_os = "macos", windows)))]
    {
        let _ = (app, BEING_WRITTEN);
        Err("This installer cannot update itself on this system.".into())
    }
}

/// Debug builds only: with ZYPEROS_INSTALLER_SELFUPDATE_TEST naming a file,
/// the window updates the installer as soon as it opens, with no click, and
/// writes each step to that file: for trying an update end to end on this
/// computer with a test key and a local latest.json (installer/README.md).
#[cfg(all(debug_assertions, any(target_os = "macos", windows)))]
async fn selfupdate_test(app: AppHandle, log: PathBuf) {
    use std::io::Write;
    let say = |line: String| {
        if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(&log) {
            let _ = writeln!(f, "{line}");
        }
    };
    let pending = app.state::<selfupdate::Pending>();
    say(format!("running {} from {}", app.package_info().version, pending.exe.display()));
    match selfupdate::check(&app, &pending).await {
        Ok(Some(offer)) => say(format!("offered {}", offer.version)),
        Ok(None) => return say("up to date".into()),
        Err(e) => return say(format!("check failed: {e}")),
    }
    let mut seen = 0;
    if let Err(e) = selfupdate::download(&pending, |done, _| seen = done).await {
        return say(format!("download failed: {e}"));
    }
    say(format!("downloaded and checked {seen} bytes"));
    if let Err(e) = selfupdate::install(&pending) {
        return say(format!("install failed: {e}"));
    }
    say("installed, restarting".into());
    selfupdate::restart(&app, &pending);
}

/// The installer's releases page, in the browser. A fixed address: nothing
/// from the page goes into the command.
#[tauri::command]
fn open_installer_releases() {
    let url = release::INSTALLER_RELEASES;
    #[cfg(target_os = "macos")]
    let opener = "open";
    #[cfg(windows)]
    let opener = "explorer";
    #[cfg(target_os = "linux")]
    let opener = "xdg-open";
    let _ = std::process::Command::new(opener).arg(url).spawn();
}

/// A card image on this computer, chosen instead of a download: what the
/// screen shows of it before anything is written.
#[derive(serde::Serialize, Clone)]
struct LocalImage {
    path: String,
    name: String,
    /// The file's size, and the image's once unpacked
    file_bytes: u64,
    image_bytes: u64,
    device: cards::Device,
    /// The handhelds another's image carries that this one has the files
    /// for (image::carries): the Brick Pro in a Brick image from after it
    carries: Vec<cards::Device>,
    /// Whether a SHA256SUMS beside it names it: then it is checked against
    /// that before it is written. Without one, an .xz still checks itself as
    /// it unpacks (each block has its own check), a plain .img nothing
    checksum: bool,
}

/// A local image looked at: it must be ZyperOS's, for either device, a
/// whole number of sectors once unpacked. Reads it, never writes it.
fn inspect(path: &Path) -> Result<LocalImage, String> {
    let name = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
    let lower = name.to_ascii_lowercase();
    if !(lower.ends_with(".img") || lower.ends_with(".img.xz")) {
        return Err(format!("{name} is not a card image. Choose an .img.xz or .img file."));
    }
    let meta = std::fs::metadata(path).map_err(|e| format!("Reading {name}: {e}"))?;
    if !meta.is_file() {
        return Err(format!("{name} is not a file."));
    }
    let image_bytes = image::size(path).map_err(|e| format!("Reading {name}: {e}"))?;
    if image_bytes == 0 || image_bytes % writer::SECTOR != 0 {
        return Err(format!("{name} is not a complete card image. It may have been cut short."));
    }
    let device = image::device_of(path)
        .map_err(|e| format!("Reading {name}: {e}"))?
        .ok_or_else(|| format!("ZyperOS was not found in “{name}”."))?;
    let carries = image::carries(path, device).map_err(|e| format!("Reading {name}: {e}"))?;
    Ok(LocalImage {
        path: path.to_string_lossy().into_owned(),
        name,
        file_bytes: meta.len(),
        image_bytes,
        device,
        carries,
        checksum: release::local_sum(path).is_some(),
    })
}

/// A local image, from a path the page has: one dropped on the window.
#[tauri::command]
async fn check_image(path: String) -> Result<LocalImage, String> {
    tauri::async_runtime::spawn_blocking(move || inspect(Path::new(&path)))
        .await
        .map_err(|e| e.to_string())?
}

/// A folder of the player's looked through, its folders too, for the BIOS
/// files the installer knows by name (bios.rs): read for their sizes, never
/// kept. None when the dialog is closed without one.
#[tauri::command]
async fn find_bios(app: AppHandle) -> Result<Option<Vec<bios::Found>>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let dialog = pickers::start(&app, pickers::BIOS, app.dialog().file().set_title("Choose a folder to look for BIOS files in"));
        match dialog.blocking_pick_folder().map(|p| p.into_path()) {
            None => Ok(None),
            Some(Ok(dir)) => {
                if let Some(d) = pickers::around(&dir) {
                    pickers::keep(&app, pickers::BIOS, d);
                }
                Ok(Some(bios::look(&dir, games::MAX_DEPTH, &|| false).iter().filter_map(|p| bios::found(p)).collect()))
            }
            Some(Err(e)) => Err(format!("Opening that folder: {e}")),
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

/// BIOS files chosen by hand, one or several, from anywhere: those known by name (their system with them), and the names of
/// those that aren't. None when the dialog is closed without any.
#[tauri::command]
async fn add_bios(app: AppHandle) -> Result<Option<(Vec<bios::Found>, Vec<String>)>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let Some(files) = pickers::start(&app, pickers::BIOS, app.dialog().file().set_title("Choose BIOS files")).blocking_pick_files() else { return Ok(None) };
        let paths = files.into_iter().map(|p| p.into_path()).collect::<Result<Vec<_>, _>>().map_err(|e| format!("Opening that file: {e}"))?;
        if let Some(d) = paths.first().and_then(|p| pickers::around(p)) {
            pickers::keep(&app, pickers::BIOS, d);
        }
        let (mut known, mut other) = (Vec::new(), Vec::new());
        for p in &paths {
            match bios::found(p) {
                Some(f) => known.push(f),
                None => other.push(p.file_name().unwrap_or_default().to_string_lossy().into_owned()),
            }
        }
        Ok(Some((known, other)))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// The player's own copy of a BIOS, for the BIOS panel: read for its size,
/// never kept. None when the dialog is closed without one.
#[tauri::command]
async fn pick_bios(app: AppHandle, key: String) -> Result<Option<bios::Found>, String> {
    use tauri_plugin_dialog::DialogExt;
    let what = bios::ALL.iter().find(|b| b.key == key).ok_or("Unknown BIOS")?;
    let title = format!("Choose your {}", what.names[0].rsplit('/').next().unwrap_or(what.names[0]));
    tauri::async_runtime::spawn_blocking(move || {
        match pickers::start(&app, pickers::BIOS, app.dialog().file().set_title(title)).blocking_pick_file().map(|p| p.into_path()) {
            None => Ok(None),
            Some(Ok(path)) => {
                if let Some(d) = pickers::around(&path) {
                    pickers::keep(&app, pickers::BIOS, d);
                }
                bios::chosen(&key, &path).map(Some)
            }
            Some(Err(e)) => Err(format!("Opening that file: {e}")),
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

/// The system's own file chooser, for a card image: its path, for
/// check_image next (the page says it is reading it meanwhile, as
/// pick_pico8's zip). None when it is closed without one.
#[tauri::command]
async fn pick_image(app: AppHandle) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let picked = pickers::start(&app, pickers::IMAGE, app.dialog().file())
            .set_title("Choose a ZyperOS card image")
            .add_filter("ZyperOS card image", &["xz", "img"])
            .blocking_pick_file();
        match picked.map(|p| p.into_path()) {
            None => Ok(None),
            Some(Ok(path)) => {
                if let Some(d) = pickers::around(&path) {
                    pickers::keep(&app, pickers::IMAGE, d);
                }
                Ok(Some(path.to_string_lossy().into_owned()))
            }
            Some(Err(e)) => Err(format!("Opening that file: {e}")),
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

/// The player's PICO-8 zip, from a path the page has: one dropped on the
/// window. Reads it, never keeps it.
#[tauri::command]
async fn check_pico8(path: String) -> Result<pico8::Chosen, String> {
    tauri::async_runtime::spawn_blocking(move || pico8::look(Path::new(&path)))
        .await
        .map_err(|e| e.to_string())
}

/// PortMaster's latest release and the size of its full installer, for the
/// PortMaster row (portmaster.rs): what "PortMaster for use without Wi-Fi"
/// downloads.
#[tauri::command]
async fn portmaster_latest() -> Result<portmaster::Release, String> {
    tauri::async_runtime::spawn_blocking(portmaster::latest).await.map_err(|e| e.to_string())?
}

/// The system's own file chooser, for the player's PICO-8 zip: its path,
/// for check_pico8 next (the page says "Checking the zip" meanwhile). None
/// when it is closed without one.
#[tauri::command]
async fn pick_pico8(app: AppHandle) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let picked = pickers::start(&app, pickers::PICO8, app.dialog().file())
            .set_title("Choose your PICO-8 for Raspberry Pi zip")
            .add_filter("PICO-8 for Raspberry Pi", &["zip"])
            .blocking_pick_file();
        match picked.map(|p| p.into_path()) {
            None => Ok(None),
            Some(Ok(path)) => {
                if let Some(d) = pickers::around(&path) {
                    pickers::keep(&app, pickers::PICO8, d);
                }
                Ok(Some(path.to_string_lossy().into_owned()))
            }
            Some(Err(e)) => Err(format!("Opening that file: {e}")),
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Add games: the system's own chooser, for folders with games in them
/// (`folders`) or game files: their paths, none when it is closed
#[tauri::command]
async fn pick_games(app: AppHandle, folders: bool) -> Result<Vec<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let dialog = pickers::start(&app, pickers::GAMES, app.dialog().file());
        let picked = if folders {
            dialog.set_title("Choose folders with your games").blocking_pick_folders()
        } else {
            dialog.set_title("Choose your games").blocking_pick_files()
        }
        .unwrap_or_default();
        if let Some(d) = picked.first().and_then(|p| p.as_path()).and_then(pickers::around) {
            pickers::keep(&app, pickers::GAMES, d);
        }
        picked
            .into_iter()
            .map(|p| p.into_path().map(|p| p.to_string_lossy().into_owned()).map_err(|e| format!("Opening that: {e}")))
            .collect()
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Audio and Video: folders or files for one part, its own last folder
/// remembered (pickers.rs)
#[tauri::command]
async fn pick_av(app: AppHandle, kind: audio::Kind, folders: bool) -> Result<Vec<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    let (key, what) = match kind {
        audio::Kind::Music => (pickers::AV_MUSIC, "music"),
        audio::Kind::Menu => (pickers::AV_MENU, "menu music"),
        audio::Kind::Books => (pickers::AV_BOOKS, "audiobooks"),
        audio::Kind::Videos => (pickers::AV_VIDEOS, "videos"),
    };
    tauri::async_runtime::spawn_blocking(move || {
        let dialog = pickers::start(&app, key, app.dialog().file());
        let picked = if folders {
            dialog.set_title(format!("Choose folders with your {what}")).blocking_pick_folders()
        } else {
            dialog.set_title(format!("Choose your {what}")).blocking_pick_files()
        }
        .unwrap_or_default();
        if let Some(d) = picked.first().and_then(|p| p.as_path()).and_then(pickers::around) {
            pickers::keep(&app, key, d);
        }
        picked
            .into_iter()
            .map(|p| p.into_path().map(|p| p.to_string_lossy().into_owned()).map_err(|e| format!("Opening that: {e}")))
            .collect()
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Add games, before it starts: what Beehive's Send to Device asks about
/// first (games on the card already, compressed games already in the
/// folder kept, the room)
#[tauri::command]
async fn games_check(app: AppHandle, scan: u64, picks: Vec<games::Pick>, card: String, keep: Option<String>, erased: Option<bool>)
    -> Result<GamesCheck, String> {
    let jobs = {
        let state = app.state::<Games>();
        let scan = scan_named(&state, scan)?;
        let scan = scan.as_ref().expect("named");
        picks.iter().map(|p| scan.job(p)).collect::<Vec<_>>()
    };
    tauri::async_runtime::spawn_blocking(move || {
        // A card about to be erased (Add games now): nothing on it
        let volume = if erased.unwrap_or(false) {
            None
        } else {
            Some(PathBuf::from(cards::list().into_iter().find(|c| c.id == card).and_then(|c| c.volume).ok_or(NOT_MOUNTED)?))
        };
        let keep = keep.map(PathBuf::from);
        Ok(GamesCheck {
            refused: jobs.iter().map(|j| j.as_ref().err().cloned()).collect(),
            on_card: jobs.iter().map(|j| volume.as_deref().is_some_and(|v| j.as_ref().is_ok_and(|j| j.on_card(v)))).collect(),
            there: jobs.iter().map(|j| volume.as_deref().map_or(0, |v| j.as_ref().map_or(0, |j| j.there_bytes(v)))).collect(),
            made_there: jobs.iter().map(|j| j.as_ref().is_ok_and(|j| keep.as_deref().is_some_and(|k| j.made_there(k)))).collect(),
            bytes: jobs.iter().map(|j| j.as_ref().map_or(0, games::Job::bytes)).collect(),
            free: volume.as_deref().and_then(portmaster::free_bytes),
        })
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Compress: game `id` of look `scan` measured from samples of its own
/// music and data, as Beehive's Compress page measures one, a second or so
/// each (convert::measure): what it can be made into, its .hive sizes from
/// that
#[tauri::command]
async fn measure_game(app: AppHandle, scan: u64, id: usize) -> Result<convert::Info, String> {
    let units = {
        let state = app.state::<Games>();
        let scan = scan_named(&state, scan)?;
        scan.as_ref().expect("named").units(id).ok_or("That game is not in the list anymore. Look through the folders again.")?
    };
    tauri::async_runtime::spawn_blocking(move || {
        let measured = convert::measure(&units);
        convert::info_measured(&units, &measured)
    })
    .await
    .map_err(|e| e.to_string())
}

/// The games on the card `card`, as its shelves list them (cardgames.rs)
#[tauri::command]
async fn card_games(card: String) -> Result<Vec<cardgames::CardGame>, String> {
    let volume = cards::list()
        .into_iter()
        .find(|c| c.id == card)
        .and_then(|c| c.volume)
        .map(PathBuf::from)
        .ok_or("That card is not connected anymore.")?;
    tauri::async_runtime::spawn_blocking(move || {
        let mut list = cardgames::list(&volume);
        cardinfo::facts(&volume, &mut list);
        list
    })
    .await
    .map_err(|e| e.to_string())
}

/// A game's box art (its shelf by its tag) downloaded now from
/// libretro-thumbnails into the cache (art.rs), for the copy to put on the card: the picture and its bytes,
/// or None where there is none that fits
#[tauri::command]
async fn art_fetch(app: AppHandle, tag: String, name: String) -> Result<Option<(String, u64)>, String> {
    let cache = app.path().app_cache_dir().map_err(|_| "This computer has no folder for the installer's own files.".to_string())?;
    let folder = games::SHELVES.iter().find(|s| s.tag == tag).map(|s| s.folder).ok_or("That shelf is not known.")?;
    tauri::async_runtime::spawn_blocking(move || {
        let got = art::fetch_cover(&cache, &folder, &name)?;
        Ok(got.map(|p| {
            let bytes = std::fs::metadata(&p).map(|m| m.len()).unwrap_or(0);
            (p.display().to_string(), bytes)
        }))
    })
    .await
    .map_err(|e| e.to_string())?
}

// Every picture and video chosen in the pickers this session: a card change made at Save to Card
// names the one it puts (card_art_put, card_video_put), and only one chosen here is taken
static ART_PICK: std::sync::Mutex<Vec<PathBuf>> = std::sync::Mutex::new(Vec::new());

/// Box art for a card's game chosen on this computer: a PNG or a JPEG
#[tauri::command]
async fn pick_art_file(app: AppHandle) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let picked = pickers::start(&app, pickers::ART, app.dialog().file().set_title("Choose the box art").add_filter("Pictures", &["png", "jpg", "jpeg"])).blocking_pick_file();
        let picked = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()?;
        if let Some(d) = picked.as_ref().and_then(|p| p.parent()) {
            pickers::keep(&app, pickers::ART, d);
        }
        if let Some(p) = &picked {
            ART_PICK.lock().unwrap().push(p.clone());
        }
        Ok(picked.map(|p| p.to_string_lossy().into_owned()))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A card's game given box art, replacing what it had, where the handheld
/// looks first (art::place): `download`, from the free box art library;
/// else the file chosen (pick_art_file), a JPEG made a PNG as Install
/// makes one (shrink::cover). Its bytes on the card
#[tauri::command]
async fn card_art_put(app: AppHandle, card: String, tag: String, folder: String, file: String, name: String, download: bool, from: Option<String>) -> Result<u64, String> {
    let volume = card_volume(&card)?;
    let cache = app.path().app_cache_dir().map_err(|_| "This computer has no folder for the installer's own files.".to_string())?;
    let picked = if download { None } else { Some(chosen(&ART_PICK, from).ok_or("Choose a picture first.")?) };
    tauri::async_runtime::spawn_blocking(move || {
        let shelf = games::SHELVES.iter().find(|s| s.tag == tag && s.folder == folder).ok_or("That shelf is not known.")?;
        let pic = match picked {
            None => art::fetch_cover(&cache, shelf.folder, &name)?.ok_or("The free box art library has none for this game.")?,
            Some(p) => shrink::cover(&p, shrink::CoverLevel::Lossless, &cache)?,
        };
        let rel: Vec<String> = file.split('/').map(str::to_string).collect();
        let put = |d: &Path, n: &str, f: &Path| games::put_file(d, n, f, true);
        let placed = art::place(&volume, shelf.folder, &rel, &pic, &put, true);
        sweep_folder(&volume, shelf.folder);
        placed?;
        let (art, _) = cardinfo::game_media(&volume, shelf.folder, &file, &name, cardinfo::shelf_list(&volume, shelf.folder).as_ref());
        Ok(art.and_then(|p| std::fs::metadata(p).ok()).map(|m| m.len()).unwrap_or(0))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A card's game's box art in ZyperOS's own .media deleted, as the
/// handheld's Delete Game deletes it (gamedel.c): only there
#[tauri::command]
async fn card_art_remove(card: String, folder: String, name: String) -> Result<(), String> {
    let volume = card_volume(&card)?;
    let p = volume.join("Roms").join(&folder).join(".media").join(format!("{name}.png"));
    unlink::file(&p).map_err(|e| format!("Deleting {}: {e}", p.display()))
}

static VIDEO_PICK: std::sync::Mutex<Vec<PathBuf>> = std::sync::Mutex::new(Vec::new());

/// The file named, if it is one chosen in that picker this session
/// The videos a send's games take in place of their own: each one picked
/// with pick_video_file, as card_video_put takes only those
fn picked_videos(picks: &[games::Pick]) -> Result<(), String> {
    for v in picks.iter().filter_map(|p| p.video.as_ref()) {
        chosen(&VIDEO_PICK, Some(v.display().to_string())).ok_or("Choose the video again: that one was not picked here.")?;
    }
    Ok(())
}

fn chosen(picks: &std::sync::Mutex<Vec<PathBuf>>, from: Option<String>) -> Option<PathBuf> {
    let from = PathBuf::from(from?);
    picks.lock().unwrap().iter().find(|p| **p == from).cloned()
}

/// A video for a card's game chosen on this computer: an MP4
#[tauri::command]
async fn pick_video_file(app: AppHandle) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let picked = pickers::start(&app, pickers::VIDEO, app.dialog().file().set_title("Choose the video").add_filter("MP4 videos", &["mp4"])).blocking_pick_file();
        let picked = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()?;
        if let Some(d) = picked.as_ref().and_then(|p| p.parent()) {
            pickers::keep(&app, pickers::VIDEO, d);
        }
        if let Some(p) = &picked {
            VIDEO_PICK.lock().unwrap().push(p.clone());
        }
        Ok(picked.map(|p| p.to_string_lossy().into_owned()))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A card's game given the video chosen (pick_video_file), as it is, in
/// ZyperOS's own .media, where the handheld looks first
/// (cardinfo::game_media), replacing what it had there. Its bytes
#[tauri::command]
async fn card_video_put(card: String, folder: String, name: String, from: Option<String>) -> Result<u64, String> {
    let volume = card_volume(&card)?;
    let picked = chosen(&VIDEO_PICK, from).ok_or("Choose a video first.")?;
    tauri::async_runtime::spawn_blocking(move || {
        let dir = volume.join("Roms").join(&folder).join(".media");
        std::fs::create_dir_all(&dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
        let to = format!("{name}.mp4");
        let put = games::put_file(&dir, &to, &picked, true);
        sweep_folder(&volume, &folder);
        put?;
        Ok(std::fs::metadata(dir.join(&to)).map(|m| m.len()).unwrap_or(0))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A card's game's video in ZyperOS's own .media deleted, as
/// card_art_remove deletes its box art: only there
#[tauri::command]
async fn card_video_remove(card: String, folder: String, name: String) -> Result<(), String> {
    let volume = card_volume(&card)?;
    let p = volume.join("Roms").join(&folder).join(".media").join(format!("{name}.mp4"));
    unlink::file(&p).map_err(|e| format!("Deleting {}: {e}", p.display()))
}

/// A BIOS file deleted from the card's Bios folder (bios::delete_on_card)
#[tauri::command]
async fn card_bios_delete(card: String, key: String) -> Result<(), String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || bios::delete_on_card(&volume, &key)).await.map_err(|e| e.to_string())?
}

/// The downloads kept on this computer, in bytes
#[tauri::command]
async fn art_kept(app: AppHandle) -> Result<u64, String> {
    let cache = app.path().app_cache_dir().map_err(|e| e.to_string())?;
    tauri::async_runtime::spawn_blocking(move || art::kept_bytes(&cache)).await.map_err(|e| e.to_string())
}

/// The downloads kept, deleted
#[tauri::command]
async fn art_forget(app: AppHandle) -> Result<(), String> {
    let cache = app.path().app_cache_dir().map_err(|e| e.to_string())?;
    tauri::async_runtime::spawn_blocking(move || art::forget_kept(&cache)).await.map_err(|e| e.to_string())?
}

/// The card `card`'s volume, while it is connected
fn card_volume(card: &str) -> Result<PathBuf, String> {
    cards::list()
        .into_iter()
        .find(|c| c.id == card)
        .and_then(|c| c.volume)
        .map(PathBuf::from)
        .ok_or_else(|| "That card is not connected anymore.".to_string())
}

/// What the info sheet shows of a game on the card (cardinfo.rs)
#[tauri::command]
async fn card_game_info(card: String, tag: String, folder: String, file: String, name: String, own: bool) -> Result<cardinfo::Info, String> {
    let volume = card_volume(&card)?;
    let hooked = games::SHELVES.iter().any(|s| s.folder == folder && s.exts.contains(&"scummvm"));
    tauri::async_runtime::spawn_blocking(move || cardinfo::read(&volume, &tag, &folder, &file, &name, own, hooked))
        .await
        .map_err(|e| e.to_string())?
}

/// A game's Saves section (cardsaves.rs), each made at Save to Card: a save file added, the one there kept as
/// a backup
#[tauri::command]
async fn card_add_save(card: String, folder: String, file: String, from: String) -> Result<String, String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || cardsaves::add_save(&volume, &folder, &file, Path::new(&from)))
        .await
        .map_err(|e| e.to_string())?
}

/// A state added to a game's slot, with its picture when one was picked; the one there kept as a backup
#[tauri::command]
#[allow(clippy::too_many_arguments)]
async fn card_add_state(card: String, folder: String, file: String, name: String, slot: String, from: String,
                        picture: Option<String>) -> Result<String, String> {
    let volume = card_volume(&card)?;
    let hooked = games::SHELVES.iter().any(|s| s.folder == folder && s.exts.contains(&"scummvm"));
    tauri::async_runtime::spawn_blocking(move || {
        cardsaves::add_state(&volume, &folder, &file, &name, hooked, &slot, Path::new(&from), picture.as_deref().map(Path::new))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A save or state swapped with its backup (restoring again undoes it). `path` and `backup` were named for the
/// game's file `was`; `file` is its file now, after a rename made first at the same Save to Card
#[tauri::command]
#[allow(clippy::too_many_arguments)]
async fn card_restore_save(card: String, folder: String, file: String, was: String, name: String, path: String,
                           backup: String) -> Result<(), String> {
    let volume = card_volume(&card)?;
    let hooked = games::SHELVES.iter().any(|s| s.folder == folder && s.exts.contains(&"scummvm"));
    tauri::async_runtime::spawn_blocking(move || {
        let path = cardsaves::moved(&path, &was, &file, &name, hooked)?;
        let backup = cardsaves::moved(&backup, &was, &file, &name, hooked)?;
        cardsaves::restore(&volume, &path, &backup)
    })
        .await
        .map_err(|e| e.to_string())?
}

/// A state's picture on the card, as a PNG
#[tauri::command]
async fn card_state_picture(card: String, path: String) -> Result<tauri::ipc::Response, String> {
    let volume = card_volume(&card)?;
    let b = tauri::async_runtime::spawn_blocking(move || cardsaves::picture_png(&volume, &path))
        .await
        .map_err(|e| e.to_string())??;
    Ok(tauri::ipc::Response::new(b))
}

/// A picture picked on this computer for a state, as a PNG, to show before it's copied
#[tauri::command]
async fn picked_picture(path: String) -> Result<tauri::ipc::Response, String> {
    let b = tauri::async_runtime::spawn_blocking(move || cardsaves::png_of(Path::new(&path)))
        .await
        .map_err(|e| e.to_string())??;
    Ok(tauri::ipc::Response::new(b))
}

/// A save file to add to a game (.srm, .sav, .dsv)
#[tauri::command]
async fn pick_save_file(app: AppHandle) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let d = app.dialog().file().set_title("Choose a save file").add_filter("Save files", &["srm", "sav", "dsv"]);
        let picked = pickers::start(&app, pickers::SAVES, d).blocking_pick_file();
        let picked = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()?;
        if let Some(p) = &picked {
            pickers::keep(&app, pickers::SAVES, p.parent().unwrap_or(p));
        }
        Ok(picked.map(|p| p.to_string_lossy().into_owned()))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A state to add to a game, and its picture if one is picked with it (a .state, and a .bmp, .png or .jpg)
#[tauri::command]
async fn pick_state_files(app: AppHandle) -> Result<Vec<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let d = app.dialog().file().set_title("Choose a state, and its picture")
            .add_filter("States and pictures", &["state", "bmp", "png", "jpg", "jpeg"]);
        let picked = pickers::start(&app, pickers::SAVES, d).blocking_pick_files().unwrap_or_default();
        let picked: Vec<PathBuf> = picked.into_iter().map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).collect::<Result<_, _>>()?;
        if let Some(p) = picked.first() {
            pickers::keep(&app, pickers::SAVES, p.parent().unwrap_or(p));
        }
        Ok(picked.into_iter().map(|p| p.to_string_lossy().into_owned()).collect())
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A game's box art (a .png) or video (an .mp4) on the card, its bytes
#[tauri::command]
async fn card_media(card: String, folder: String, file: String, name: String, video: bool) -> Result<tauri::ipc::Response, String> {
    let volume = card_volume(&card)?;
    let bytes = tauri::async_runtime::spawn_blocking(move || {
        let path = cardinfo::media_path(&volume, &folder, &file, &name, video)?;
        let mut b = std::fs::read(&path).map_err(|e| e.to_string())?;
        // (a video's MP3 sound relabeled so it plays here: soundfix.rs)
        if video {
            soundfix::fix_bytes(&mut b);
        }
        Ok::<_, String>(b)
    })
        .await
        .map_err(|e| e.to_string())??;
    Ok(tauri::ipc::Response::new(bytes))
}

/// An achievement's badge from the card, a .png's bytes
#[tauri::command]
async fn card_badge(card: String, folder: String, name: String, badge: String) -> Result<tauri::ipc::Response, String> {
    let volume = card_volume(&card)?;
    let bytes = tauri::async_runtime::spawn_blocking(move || cardlib::badge(&volume, &folder, &name, &badge))
        .await
        .map_err(|e| e.to_string())?
        .ok_or("No badge.")?;
    Ok(tauri::ipc::Response::new(bytes))
}

/// A game's file the sheet asks about: one on the card (`card`, the path
/// below its volume), or one a look through the computer's folders found
fn sheet_path(app: &AppHandle, card: Option<String>, path: String) -> Result<PathBuf, String> {
    let p = PathBuf::from(&path);
    match card {
        Some(card) => {
            let volume = card_volume(&card)?;
            if !p.starts_with(&volume) || p.components().any(|c| matches!(c, std::path::Component::ParentDir)) {
                return Err("Not a file on the card.".into());
            }
        }
        None => {
            let state = app.state::<Games>();
            let scan = state.scan.lock().unwrap();
            if !scan.as_ref().is_some_and(|s| s.games.iter().any(|g| g.path == path)) {
                return Err("Not a game the look found.".into());
            }
        }
    }
    Ok(p)
}

/// The SHA-1 of a game's file
#[tauri::command]
async fn game_sha1(app: AppHandle, card: Option<String>, path: String) -> Result<String, String> {
    let path = sheet_path(&app, card, path)?;
    tauri::async_runtime::spawn_blocking(move || cardinfo::sha1(&path)).await.map_err(|e| e.to_string())?
}

/// A .hive's or .chd's music: (track number, seconds) each
#[tauri::command]
async fn game_tracks(app: AppHandle, card: Option<String>, path: String) -> Result<Vec<(u16, f64)>, String> {
    let path = sheet_path(&app, card, path)?;
    tauri::async_runtime::spawn_blocking(move || cardinfo::tracks(&path)).await.map_err(|e| e.to_string())?
}

/// Beehive's Check this file, for a .hive, a .chd, or a .m3u of them
#[tauri::command]
async fn game_check(app: AppHandle, card: Option<String>, path: String) -> Result<cardinfo::Checked, String> {
    let path = sheet_path(&app, card, path)?;
    tauri::async_runtime::spawn_blocking(move || cardinfo::check(&path)).await.map_err(|e| e.to_string())?
}

/// Delete Game, as the handheld's (carddel.rs): the game and everything
/// it keeps of it, held against every other game on the card
#[tauri::command]
async fn card_delete(card: String, tag: String, folder: String, file: String) -> Result<carddel::Deleted, String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || swept(&volume, &folder, carddel::delete(&volume, &tag, &folder, &file)))
        .await
        .map_err(|e| e.to_string())?
}

/// The name the shelf shows for a card's game, its file keeping its own;
/// "" for the file's (cardrn::shown_set, the handheld's gr_shown_set)
#[tauri::command]
async fn card_title(card: String, tag: String, folder: String, file: String, name: String) -> Result<(), String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || {
        let r = (|| {
            let lib = carddel::open_library(&volume).map_err(|_| "The card has no library yet. Start the handheld from it once.".to_string())?;
            let me = cardgames::list(&volume).into_iter().find(|g| g.tag == tag && g.folder == folder && g.file == file).ok_or("The game is not on the card anymore.")?;
            cardrn::shown_set(&lib, &folder, &file, &me.name, &name).map_err(|w| match w {
                cardrn::Why::Same => "That's its name already.".to_string(),
                _ => "The card could not be written.".to_string(),
            })
        })();
        swept(&volume, &folder, r)
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Rename, as the handheld's (cardrn.rs): a game whose file keeps its
/// name takes `name` as the name it shows; any other is renamed with
/// everything it keeps by its name
#[tauri::command]
async fn card_rename(card: String, tag: String, folder: String, file: String, name: String) -> Result<cardrn::Renamed, String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || {
        let r = cardrn::rename(&volume, &tag, &folder, &file, &name);
        swept(&volume, &folder, r).map_err(|w| match w {
            cardrn::Why::BadName => "That name cannot be a file's: no / \\ : * ? \" < > |, and no dot first or last.".to_string(),
            cardrn::Why::Same => "That's its name already.".to_string(),
            cardrn::Why::Taken(_) => "Another game, or one of its files, has that name.".to_string(),
            cardrn::Why::KeepsName => "Its file keeps its name.".to_string(),
            cardrn::Why::Gone => "The game is not on the card anymore.".to_string(),
            cardrn::Why::TooMany => "This game has too many files to rename here. Rename it on the handheld.".to_string(),
            cardrn::Why::NotSaved => "The card's library could not be written. Is the card locked?".to_string(),
        })
    })
    .await
    .map_err(|e| e.to_string())?
}

/// One of a card's game's settings on the handheld changed (cardset.rs)
#[tauri::command]
async fn card_set(card: String, tag: String, folder: String, file: String, change: cardset::Change) -> Result<(), String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || swept(&volume, &folder, cardset::change(&volume, &tag, &folder, &file, change))).await.map_err(|e| e.to_string())?
}

/// A card's game's details as the player writes them (cardset.rs)
#[tauri::command]
async fn card_details(card: String, folder: String, file: String, details: cardset::Edit) -> Result<(), String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || swept(&volume, &folder, cardset::details_set(&volume, &folder, &file, details))).await.map_err(|e| e.to_string())?
}

/// Copy to Mac: Stop's flag, and the folders it made, the only ones
/// show_backup opens
static BACKUP_STOP: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);
static BACKED: Mutex<Vec<PathBuf>> = Mutex::new(Vec::new());

#[derive(Clone, serde::Serialize)]
struct BackupProgress {
    done: u64,
    total: u64,
}

/// Where Copy to Mac puts a game: the folder last chosen, else the
/// Documents folder's "ZyperOS backups"
#[tauri::command]
fn backup_folder(app: AppHandle) -> Option<String> {
    pickers::last(&app, pickers::BACKUP)
        .or_else(|| app.path().document_dir().ok().map(|d| d.join("ZyperOS backups")))
        .map(|p| p.to_string_lossy().into_owned())
}

#[tauri::command]
async fn pick_backup_folder(app: AppHandle) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    tauri::async_runtime::spawn_blocking(move || {
        let picked = pickers::start(&app, pickers::BACKUP, app.dialog().file().set_title("Choose where to copy the game")).blocking_pick_folder();
        let picked = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()?;
        if let Some(d) = &picked {
            pickers::keep(&app, pickers::BACKUP, d);
        }
        Ok(picked.map(|p| p.to_string_lossy().into_owned()))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// A card's game copied to the computer (cardbak.rs), "backup-progress"
/// telling how far
#[tauri::command]
#[allow(clippy::too_many_arguments)]
async fn card_backup(app: AppHandle, card: String, tag: String, folder: String, file: String, name: String, own: bool, what: cardbak::What, dest: String) -> Result<cardbak::Backed, String> {
    let volume = card_volume(&card)?;
    let hooked = games::SHELVES.iter().any(|s| s.folder == folder && s.exts.contains(&"scummvm"));
    BACKUP_STOP.store(false, std::sync::atomic::Ordering::Relaxed);
    let b = tauri::async_runtime::spawn_blocking(move || {
        let info = cardinfo::read(&volume, &tag, &folder, &file, &name, own, hooked)?;
        let rels = cardbak::paths(&volume, &info, &folder, &name, what);
        // told ten times a second at most, and at the end
        let last = std::cell::Cell::new(std::time::Instant::now());
        let progress = |done: u64, total: u64| {
            if done == total || last.get().elapsed().as_millis() >= 100 {
                last.set(std::time::Instant::now());
                let _ = app.emit("backup-progress", BackupProgress { done, total });
            }
        };
        cardbak::backup(&volume, &rels, Path::new(&dest), &name, &progress, &BACKUP_STOP)
    })
    .await
    .map_err(|e| e.to_string())??;
    BACKED.lock().unwrap().push(PathBuf::from(&b.dir));
    Ok(b)
}

#[tauri::command]
fn card_backup_stop() {
    BACKUP_STOP.store(true, std::sync::atomic::Ordering::Relaxed);
}

/// Files inside a .hive, as Beehive lists them (cardinfo::hive_parts)
#[tauri::command]
async fn game_parts(app: AppHandle, card: Option<String>, path: String) -> Result<Vec<cardinfo::HivePart>, String> {
    let path = sheet_path(&app, card, path)?;
    tauri::async_runtime::spawn_blocking(move || cardinfo::hive_parts(&path)).await.map_err(|e| e.to_string())?
}

/// A game's music saved into a new folder in `dest`, as Beehive saves a
/// playlist's (cardinfo::save_music); the folder, for Show in Finder
#[tauri::command]
async fn game_save_music(app: AppHandle, card: Option<String>, path: String, game: String, dest: String) -> Result<String, String> {
    let path = sheet_path(&app, card, path)?;
    let dir = tauri::async_runtime::spawn_blocking(move || cardinfo::save_music(&path, &game, Path::new(&dest))).await.map_err(|e| e.to_string())??;
    BACKED.lock().unwrap().push(dir.clone());
    Ok(dir.to_string_lossy().into_owned())
}

/// A folder Copy to Mac made, shown in the file manager
#[tauri::command]
fn show_backup(dir: String) -> Result<(), String> {
    let dir = PathBuf::from(dir);
    if !BACKED.lock().unwrap().contains(&dir) {
        return Err("Not a folder this installer made.".into());
    }
    #[cfg(target_os = "macos")]
    let r = std::process::Command::new("open").arg("-R").arg(&dir).spawn();
    #[cfg(windows)]
    let r = std::process::Command::new("explorer").arg(format!("/select,{}", dir.display())).spawn();
    #[cfg(target_os = "linux")]
    let r = std::process::Command::new("xdg-open").arg(&dir).spawn();
    r.map(|_| ()).map_err(|e| e.to_string())
}

/// Whether each of the player's music files is there (a game's .hive or
/// .chd): a game whose file wasn't found comes back in the music list once
/// it is (the card put back in)
#[tauri::command]
async fn music_there(paths: Vec<PathBuf>) -> Vec<bool> {
    tauri::async_runtime::spawn_blocking(move || paths.iter().map(|p| p.is_file()).collect())
        .await
        .unwrap_or_else(|e| {
            log_line!("music_there: {e}");
            Vec::new()
        })
}

/// This run's log file (applog.rs), for the page to name: the file to send
/// when something went wrong
#[tauri::command]
fn log_path() -> Result<String, String> {
    applog::path().map(|p| p.to_string_lossy().into_owned()).ok_or_else(|| "The installer has no log file this time.".into())
}

/// A line from the page in the log: its errors, and each command that
/// failed (app.js). Held to 4 KB, a line at a time
#[tauri::command]
fn log_page(line: String) {
    let mut line: String = line.chars().filter(|c| *c != '\r').take(4096).collect();
    line = line.replace('\n', " | ");
    log_line!("page: {line}");
}

/// This run's log file shown in the file manager, as show_backup does
#[tauri::command]
fn show_log() -> Result<(), String> {
    let path = applog::path().ok_or("The installer has no log file this time.")?;
    #[cfg(target_os = "macos")]
    let r = std::process::Command::new("open").arg("-R").arg(&path).spawn();
    #[cfg(windows)]
    let r = std::process::Command::new("explorer").arg(format!("/select,{}", path.display())).spawn();
    #[cfg(target_os = "linux")]
    let r = std::process::Command::new("xdg-open").arg(path.parent().unwrap_or(&path)).spawn();
    r.map(|_| ()).map_err(|e| e.to_string())
}

static COMPRESS_STOP: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

#[derive(Clone, serde::Serialize)]
struct CompressProgress {
    step: &'static str,
    done: f64,
}

/// What Compress offers for a card's game (cardcomp.rs)
#[tauri::command]
async fn card_compress_offer(card: String, tag: String, folder: String, file: String, measure: Option<bool>) -> Result<cardcomp::Offer, String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || cardcomp::offer(&volume, &tag, &folder, &file, measure.unwrap_or(false))).await.map_err(|e| e.to_string())?
}

/// A card's game compressed, "compress-progress" telling how far
#[tauri::command]
async fn card_compress(app: AppHandle, card: String, tag: String, folder: String, file: String, make: convert::Make, preset: beehive::pack::Preset) -> Result<cardcomp::Compressed, String> {
    let volume = card_volume(&card)?;
    COMPRESS_STOP.store(false, std::sync::atomic::Ordering::Relaxed);
    tauri::async_runtime::spawn_blocking(move || {
        // told ten times a second at most
        let last = Mutex::new(std::time::Instant::now());
        let progress = |step: &str, done: f64| {
            let mut l = last.lock().unwrap();
            if l.elapsed().as_millis() >= 100 {
                *l = std::time::Instant::now();
                let step = if step == "make" { "make" } else { "copy" };
                let _ = app.emit("compress-progress", CompressProgress { step, done });
            }
        };
        swept(&volume, &folder, cardcomp::compress(&volume, &tag, &folder, &file, make, preset, &progress, &COMPRESS_STOP))
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
fn card_compress_stop() {
    COMPRESS_STOP.store(true, std::sync::atomic::Ordering::Relaxed);
}

/// Replace: the file last chosen for it, the only one it copies
/// Every file Replace's dialog gave: SD card changes wait for Save to Card, so
/// several games can each have theirs before any is copied. Only these are
/// copied (card_replace names one)
static REPLACE_PICK: Mutex<std::collections::BTreeSet<PathBuf>> = Mutex::new(std::collections::BTreeSet::new());
static REPLACE_STOP: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

/// Replace's file chosen, among the kinds its shelf takes
#[tauri::command]
async fn pick_replace_file(app: AppHandle, tag: String) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    let exts: Vec<&'static str> = games::SHELVES.iter().find(|s| s.tag == tag).map(|s| s.exts.iter().copied().filter(|e| *e != "m3u").collect()).unwrap_or_default();
    tauri::async_runtime::spawn_blocking(move || {
        let picked = pickers::start(&app, pickers::REPLACE, app.dialog().file().set_title("Choose the new game file").add_filter("Game files", &exts)).blocking_pick_file();
        let picked = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()?;
        if let Some(d) = picked.as_ref().and_then(|p| p.parent()) {
            pickers::keep(&app, pickers::REPLACE, d);
        }
        if let Some(p) = &picked {
            REPLACE_PICK.lock().unwrap().insert(p.clone());
        }
        Ok(picked.map(|p| p.to_string_lossy().into_owned()))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// (one for each missing file named, by its name: SD card changes wait for
/// Save to Card, so several can be chosen before any is copied)
static MISSING_PICK: std::sync::Mutex<std::collections::BTreeMap<String, PathBuf>> = std::sync::Mutex::new(std::collections::BTreeMap::new());

/// A file a card game's sheet names and the card hasn't, chosen on this
/// computer: its kind only
#[tauri::command]
async fn pick_missing_file(app: AppHandle, name: String) -> Result<Option<String>, String> {
    use tauri_plugin_dialog::DialogExt;
    let ext = Path::new(&name).extension().map(|e| e.to_string_lossy().into_owned()).unwrap_or_default();
    tauri::async_runtime::spawn_blocking(move || {
        let title = format!("Choose {}", Path::new(&name).file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default());
        let picked = pickers::start(&app, pickers::MISSING, app.dialog().file().set_title(title).add_filter(&ext, &[ext.as_str()])).blocking_pick_file();
        let picked = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()?;
        if let Some(d) = picked.as_ref().and_then(|p| p.parent()) {
            pickers::keep(&app, pickers::MISSING, d);
        }
        if let Some(p) = &picked {
            MISSING_PICK.lock().unwrap().insert(name.clone(), p.clone());
        }
        Ok(picked.map(|p| p.to_string_lossy().into_owned()))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// The file chosen copied to the card under the name the sheet gives it
#[tauri::command]
async fn card_add_missing(card: String, folder: String, file: String, name: String) -> Result<(), String> {
    let volume = card_volume(&card)?;
    let picked = MISSING_PICK.lock().unwrap().remove(&name).ok_or_else(|| "Choose a file first.".to_string())?;
    tauri::async_runtime::spawn_blocking(move || swept(&volume, &folder, cardprob::add_missing(&volume, &folder, &file, &name, &picked))).await.map_err(|e| e.to_string())?
}

/// A ScummVM game on the computer: its files as they go on the card, and
/// its .scummvm's text (games.rs, Scan::scummvm)
#[tauri::command]
async fn scummvm_info(app: AppHandle, scan: u64, id: usize) -> Result<games::Scumm, String> {
    let state = app.state::<Games>();
    let scan = scan_named(&state, scan)?;
    scan.as_ref().expect("named").scummvm(id).ok_or_else(|| "That game is not in the list anymore. Look through the folders again.".to_string())
}

/// A ScummVM game on the card: its folder's files, and its .scummvm's text
/// (cardscumm.rs)
#[tauri::command]
async fn card_scummvm(card: String, file: String) -> Result<games::Scumm, String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || cardscumm::read(&volume, &file)).await.map_err(|e| e.to_string())?
}

/// A ScummVM game's .scummvm on the card written as `text`, at Save to Card
#[tauri::command]
async fn card_scummvm_save(card: String, file: String, text: String) -> Result<(), String> {
    let volume = card_volume(&card)?;
    tauri::async_runtime::spawn_blocking(move || swept(&volume, "ScummVM", cardscumm::save(&volume, &file, &text))).await.map_err(|e| e.to_string())?
}

/// `picked`, if Replace's dialog gave it
fn replace_pick(picked: &str) -> Result<PathBuf, String> {
    let p = PathBuf::from(picked);
    if REPLACE_PICK.lock().unwrap().contains(&p) { Ok(p) } else { Err("Choose a file first.".to_string()) }
}

#[tauri::command]
async fn card_replace_preview(card: String, tag: String, folder: String, file: String, picked: String) -> Result<cardrep::Preview, String> {
    let volume = card_volume(&card)?;
    let picked = replace_pick(&picked)?;
    tauri::async_runtime::spawn_blocking(move || cardrep::preview(&volume, &tag, &folder, &file, &picked)).await.map_err(|e| e.to_string())?
}

/// A card's game's file replaced by the one chosen, "replace-progress"
/// telling how far
#[tauri::command]
async fn card_replace(app: AppHandle, card: String, tag: String, folder: String, file: String, picked: String) -> Result<cardrep::Replaced, String> {
    let volume = card_volume(&card)?;
    let picked = replace_pick(&picked)?;
    REPLACE_STOP.store(false, std::sync::atomic::Ordering::Relaxed);
    tauri::async_runtime::spawn_blocking(move || {
        let last = Mutex::new(std::time::Instant::now());
        let progress = |done: f64| {
            let mut l = last.lock().unwrap();
            if l.elapsed().as_millis() >= 100 {
                *l = std::time::Instant::now();
                let _ = app.emit("replace-progress", done);
            }
        };
        swept(&volume, &folder, cardrep::replace(&volume, &tag, &folder, &file, &picked, &progress, &REPLACE_STOP))
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
fn card_replace_stop() {
    REPLACE_STOP.store(true, std::sync::atomic::Ordering::Relaxed);
}

/// A game's file shown in the computer's file manager, selected
#[tauri::command]
fn show_game(app: AppHandle, card: Option<String>, path: String) -> Result<(), String> {
    let path = sheet_path(&app, card, path)?;
    #[cfg(target_os = "macos")]
    let r = std::process::Command::new("open").arg("-R").arg(&path).spawn();
    #[cfg(windows)]
    let r = std::process::Command::new("explorer").arg(format!("/select,{}", path.display())).spawn();
    #[cfg(target_os = "linux")]
    let r = std::process::Command::new("xdg-open").arg(path.parent().unwrap_or(&path)).spawn();
    r.map(|_| ()).map_err(|e| e.to_string())
}

/// A computer's game's box art or video from its EmulationStation list's
/// media (its first), the bytes
#[tauri::command]
async fn scan_media(app: AppHandle, scan: u64, id: usize, video: bool) -> Result<tauri::ipc::Response, String> {
    let path = {
        let games = app.state::<Games>();
        let s = scan_named(&games, scan)?;
        let m = s.as_ref().expect("named").media.get(id).cloned().flatten().ok_or("No media.")?;
        (if video { m.videos } else { m.covers }).into_iter().next().ok_or("No media.")?.0
    };
    let bytes = tauri::async_runtime::spawn_blocking(move || {
        let mut b = std::fs::read(&path).map_err(|e| e.to_string())?;
        // (a video's MP3 sound relabeled so it plays here: soundfix.rs)
        if video {
            soundfix::fix_bytes(&mut b);
        }
        Ok::<_, String>(b)
    })
        .await
        .map_err(|e| e.to_string())??;
    Ok(tauri::ipc::Response::new(bytes))
}

/// Game `id`'s details in its folder's gamelist.xml, as the handheld would
/// import them (esmedia::details); None where it has none
#[tauri::command]
fn scan_details(app: AppHandle, scan: u64, id: usize) -> Result<Option<esmedia::EsDetails>, String> {
    let games = app.state::<Games>();
    let s = scan_named(&games, scan)?;
    let s = s.as_ref().expect("named");
    let Some(m) = s.media.get(id).cloned().flatten() else { return Ok(None) };
    let (Some(list), Some(at)) = (s.es.get(m.list), m.entry) else { return Ok(None) };
    let g = s.games.get(id).ok_or("No such game.")?;
    Ok(list.entries.get(at).and_then(|e| esmedia::details(e, &g.name)))
}

/// Add games: the player's folders and files looked through for games
/// (games.rs), and which of them the card (`card`, by its id) has already.
/// "scanning" events say how far it got; stop_scan stops it
#[tauri::command]
/// `groups`: discs the player put together as one game, each made one
/// after the folders' looks are joined (games::regroup)
async fn scan_games(app: AppHandle, paths: Vec<String>, card: Option<String>, media: Option<games::MediaLook>, groups: Option<Vec<games::DiscGroup>>) -> Result<games::Scan, String> {
    log_line!("look: {} folders: {}", paths.len(), paths.join(" | "));
    let began = std::time::Instant::now();
    // what of the games' lists and media to read: the Covers and videos
    // switches on
    let want = media.unwrap_or(games::MediaLook::ALL);
    let volume = card
        .and_then(|id| cards::list().into_iter().find(|c| c.id == id))
        .and_then(|c| c.volume)
        .map(PathBuf::from);
    let paths: Vec<PathBuf> = paths.into_iter().map(PathBuf::from).collect();
    let state = app.state::<Games>();
    let me = state.asked.fetch_add(1, Ordering::SeqCst) + 1;
    // The look before, if it still runs, stopped: this one is the page's
    let stop = Arc::new(AtomicBool::new(false));
    std::mem::replace(&mut *state.stop.lock().unwrap(), stop.clone()).store(true, Ordering::Relaxed);
    let kept = state.looked.lock().unwrap().clone();
    // Each folder's change flag (watch_folder), its watch started now if
    // this is its first look
    // (an old card's games aren't watched: the card isn't written while it's migrated from, and its copy here
    // changes only as games are read for copying; its look is kept once made)
    let old_cards = state.old_cards.lock().unwrap().clone();
    let flags: Vec<Option<Arc<AtomicBool>>> = paths.iter()
        .map(|p| if old_cards.contains_key(p) { Some(Arc::new(AtomicBool::new(false))) } else { watch_folder(&state, p) })
        .collect();
    let a = app.clone();
    let scan = tauri::async_runtime::spawn_blocking(move || {
        // To the page five times a second, and at once when a stage starts
        let mut last = std::time::Instant::now();
        let mut stage = std::mem::discriminant(&games::ScanProgress::Looking { files: 0 });
        let mut seen = |p: games::ScanProgress| {
            let now = std::mem::discriminant(&p);
            if now != stage || last.elapsed().as_millis() >= 200 {
                let _ = a.emit("scanning", p);
                last = std::time::Instant::now();
                stage = now;
            }
        };
        // Each folder: its look kept from before, whatever card it was
        // against, when nothing in it changed on disk since (its watch's
        // flag), else looked through now. One stopped part way is not kept.
        // A kept one that didn't read media now switched on reads that only:
        // its lists and media again, not its games. A kept look of a folder
        // on the card in now (or holding it) is not used: a look leaves
        // those out
        // The card's files, read once (cardindex.rs): every folder's games
        // looked for in them; a kept look checked against them again when
        // the card was read since (after a send, or Check it again)
        let card = volume.as_deref().map(|v| card_index(&a, v, false));
        let mut looked = Vec::new();
        // The folders still to look through, counted down on the page
        let real = |p: &Path| p.canonicalize().ok();
        let card_real = volume.as_deref().and_then(real);
        let on_card = |p: &Path| card_real.as_ref().is_some_and(|c| real(p).is_some_and(|r| r.starts_with(c) || c.starts_with(&r)));
        let unchanged = |i: usize| flags[i].as_ref().is_some_and(|f| !f.load(Ordering::SeqCst));
        let had: Vec<Option<&(PathBuf, Option<PathBuf>, games::Scan)>> = paths.iter().enumerate()
            .map(|(i, p)| kept.iter().find(|(at, _, _)| at == p).filter(|_| unchanged(i) && !on_card(p)))
            .collect();
        let had_of = |i: usize| had[i];
        let mut left = (0..paths.len()).filter(|&i| had_of(i).is_none_or(|(_, _, s)| !s.looked.has(want))).count();
        for (i, p) in paths.iter().enumerate() {
            let had = had_of(i);
            // Looked at from here: a change from now on is a change since
            if had.is_none() {
                if let Some(f) = &flags[i] {
                    f.store(false, Ordering::SeqCst);
                }
            }
            if had.is_none_or(|(_, _, s)| !s.looked.has(want)) {
                let _ = a.emit("scan-folders", left);
                left -= 1;
            }
            let mut s = match had {
                Some((_, _, s)) if s.looked.has(want) => s.clone(),
                Some((_, _, s)) => {
                    let mut s = s.clone();
                    let look = s.looked.or(want);
                    games::look_media(&mut s, std::slice::from_ref(p), look, &mut seen);
                    s
                }
                None => match old_cards.get(p) {
                    Some((fetch, dir)) => match migsource::Reader::open(&fetch.src) {
                        Ok(r) => games::scan_card(&r, fetch, dir, card.as_deref(), want, &mut seen, &|| stop.load(Ordering::Relaxed)),
                        Err(why) => {
                            let mut s = games::Scan::default();
                            s.left_out.push(games::LeftOut { path: dir.clone(), why: format!("could not be read: {why}") });
                            s
                        }
                    },
                    None => games::scan_with(std::slice::from_ref(p), card.as_deref(), want, &mut seen, &|| stop.load(Ordering::Relaxed)),
                },
            };
            // Checked against the card in now (none: no game on a card), when
            // it wasn't against this reading of it
            if s.card_read != card.as_ref().map_or(0, |c| c.read) {
                s.recheck(card.as_deref());
            }
            if stop.load(Ordering::Relaxed) {
                break;
            }
            looked.push((p.clone(), volume.clone(), s));
        }
        let all = stop.load(Ordering::Relaxed);
        let mut joined = games::merge(looked.iter().map(|(_, _, s)| s.clone()).collect());
        games::regroup(&mut joined, &paths, &groups.unwrap_or_default(), card.as_deref());
        (joined, looked, all)
    })
    .await
    .map_err(|e| e.to_string())?;
    let (mut scan, looked, stopped) = scan;
    scan.id = me;
    let state = app.state::<Games>();
    let mut kept = state.scan.lock().unwrap();
    if state.asked.load(Ordering::SeqCst) != me {
        return Err("A newer look began.".into());
    }
    // the folders now picked, as far as the look got, in place of their
    // looks before; every other folder's kept, for the rest of the session
    if !stopped {
        let mut all = state.looked.lock().unwrap();
        all.retain(|(p, _, _)| !looked.iter().any(|(q, _, _)| q == p));
        all.extend(looked);
    }
    *kept = Some(scan.clone());
    log_scan(&scan, stopped, began.elapsed());
    Ok(scan)
}

/// A look in the log: its games by shelf, and each file left out with why
fn log_scan(scan: &games::Scan, stopped: bool, took: std::time::Duration) {
    let mut by: std::collections::BTreeMap<&str, usize> = Default::default();
    for g in &scan.games {
        *by.entry(g.tag.as_deref().unwrap_or("no shelf")).or_default() += 1;
    }
    let shelves: Vec<String> = by.iter().map(|(t, n)| format!("{t} {n}")).collect();
    log_line!("look: {} games{} in {:.1} s ({}); {} left out", scan.games.len(), if stopped { ", stopped part way" } else { "" }, took.as_secs_f64(),
              shelves.join(", "), scan.left_out.len());
    for l in &scan.left_out {
        log_line!("left out: {}: {}", l.path, l.why);
    }
}

/// Every BIOS the installer knows, and which the card (`card`, by its id)
/// has in its Bios folder: for the BIOS panel, which works with no game
/// folder looked through
#[derive(serde::Serialize)]
struct BiosInfo {
    known: &'static [bios::Bios],
    on_card: Vec<(&'static str, &'static str, bool, u64)>,
}

#[tauri::command]
async fn bios_info(app: AppHandle, card: Option<String>) -> Result<BiosInfo, String> {
    let volume = card.and_then(|id| cards::list().into_iter().find(|c| c.id == id)).and_then(|c| c.volume);
    tauri::async_runtime::spawn_blocking(move || BiosInfo {
        known: bios::ALL,
        on_card: volume.map(|v| bios::on_card(&card_index(&app, Path::new(&v), false))).unwrap_or_default(),
    })
    .await
    .map_err(|e| e.to_string())
}

/// What fills the card (`card`, by its id), by system, for the Card step's
/// bar: each shelf's bytes in Roms (by its tag; a folder no shelf has is
/// "other"), and the Bios folder's. From the card's index, read as the
/// games' look reads it
#[derive(serde::Serialize)]
struct CardUsage {
    systems: Vec<(String, u64)>,
    bios: u64,
}

#[tauri::command]
async fn card_usage(app: AppHandle, card: String) -> Result<CardUsage, String> {
    let volume = cards::list().into_iter().find(|c| c.id == card).and_then(|c| c.volume).ok_or(NOT_MOUNTED)?;
    tauri::async_runtime::spawn_blocking(move || {
        let (roms, bios) = card_index(&app, Path::new(&volume), false).usage();
        let mut systems: Vec<(String, u64)> = Vec::new();
        for (folder, bytes) in roms {
            let tag = games::SHELVES.iter().find(|s| s.folder.to_lowercase() == folder).map_or("other", |s| s.tag);
            match systems.iter_mut().find(|(t, _)| t == tag) {
                Some((_, b)) => *b += bytes,
                None => systems.push((tag.to_string(), bytes)),
            }
        }
        systems.sort_by_key(|s| std::cmp::Reverse(s.1));
        CardUsage { systems, bios }
    })
    .await
    .map_err(|e| e.to_string())
}

/// The cache's folder games are compressed in, when they aren't kept
const MADE: &str = "games";
pub(crate) fn made_cache(app: &AppHandle) -> Result<PathBuf, String> {
    app.path().app_cache_dir().map(|c| c.join(MADE)).map_err(|e| format!("No cache folder: {e}"))
}

/// Stops a look through the player's folders
#[tauri::command]
fn stop_scan(games: State<Games>) {
    games.stop.lock().unwrap().store(true, Ordering::Relaxed);
}

/// Whether game `id` of the last look is on the card (`card`, by its id)
/// on shelf `tag`: for a game whose shelf the player chooses
#[tauri::command]
fn game_on_card(app: AppHandle, games: State<Games>, scan: u64, id: usize, tag: String, card: String) -> Result<games::OnCard, String> {
    let volume = cards::list().into_iter().find(|c| c.id == card).and_then(|c| c.volume).ok_or(NOT_MOUNTED)?;
    scan_named(&games, scan)?.as_ref().expect("named").on_card(id, &tag, &card_index(&app, Path::new(&volume), false))
}

/// A card image to use instead of downloading one, for trying out a build
/// before it is published: the device's own variable (cards::Spec's
/// image_var), ZYPEROS_IMAGE for the Pixel, ZYPEROS_BRICK_IMAGE for the Brick
/// and so on. Its device is released for the page even when the release
/// has no image for it.
fn local_release(device: cards::Device) -> Option<PathBuf> {
    std::env::var_os(device.spec().image_var).map(PathBuf::from)
}

fn find(card_id: &str, size: u64) -> Result<cards::Card, String> {
    let card = cards::list()
        .into_iter()
        .find(|c| c.id == card_id)
        .ok_or("The card is not there anymore. Put it back in and choose it again.")?;
    // The one confirmed, not another card given the same name by the system
    // since: a card swapped in the same reader gets the same disk
    if card.size_bytes != size {
        return Err("The card in that reader changed. Choose it again.".into());
    }
    // Only the ZYPEROS part of a card, which no update, erase or Add is for
    if card.flash_drive {
        return Err(cards::flash_drive_refused());
    }
    if card.locked {
        return Err("This card is locked: slide the lock switch on its side up, reinsert the card, and try again.".into());
    }
    Ok(card)
}

/// A new folder for a download, made fresh with a name nobody can guess and
/// open only to this user: nothing else on the computer can have made it
/// first or put its own file in place of the one that was checked, before
/// the write reads it (as root, through the helper, on Linux). Removed with
/// what is in it after the write.
///
/// It is in the app's own cache folder (`cache`, where the closed files are
/// kept), on the disk, and only without one in the temporary folder. On
/// Linux that is /tmp, often a tmpfs in memory with a quota for each user:
/// an image of a few hundred megabytes saved there stopped at "Disk quota
/// exceeded" (1.1.2-rc.2), while the same image chosen as a file wrote.
fn private_dir(cache: Option<&Path>) -> Result<PathBuf, String> {
    use std::hash::{BuildHasher, Hasher};
    let random = std::collections::hash_map::RandomState::new().build_hasher().finish();
    let base = match cache {
        Some(c) => {
            let d = c.join("downloads");
            std::fs::create_dir_all(&d).map_err(|e| format!("Making a folder for the download: {e}"))?;
            d
        }
        None => std::env::temp_dir(),
    };
    let dir = base.join(format!("zyperos-installer-{}-{random:016x}", std::process::id()));
    let mut builder = std::fs::DirBuilder::new();
    #[cfg(unix)]
    std::os::unix::fs::DirBuilderExt::mode(&mut builder, 0o700);
    // Fails if anything is there already: never someone else's folder
    builder.create(&dir).map_err(|e| format!("Making a folder for the download: {e}"))?;
    Ok(dir)
}

/// The lock this installer holds while it runs, beside its download folders:
/// held, they are a running installer's; free, their installer has quit
static DOWNLOADS_HELD: std::sync::OnceLock<std::fs::File> = std::sync::OnceLock::new();

fn downloads_lock(dir: &Path, pid: u32) -> PathBuf {
    dir.join(format!("zyperos-installer-{pid}.lock"))
}

/// The download folders left by installers that stopped before they could
/// remove them (quit mid-download, a crash, a restart), removed as this one
/// starts; this one's own lock taken first, so the next does the same for
/// it. A folder is kept while its installer's lock is held, and a lock is
/// let go by the system as its process ends, however it ends. A folder from
/// an installer before the lock (none beside it) is left over too.
fn clear_left_downloads(cache: &Path) {
    let dir = cache.join("downloads");
    if let Err(e) = std::fs::create_dir_all(&dir) {
        log_line!("downloads folder {}: {e}", dir.display());
        return;
    }
    let me = std::process::id();
    match std::fs::OpenOptions::new().create(true).truncate(false).write(true).open(downloads_lock(&dir, me)) {
        Ok(f) => match f.try_lock() {
            Ok(()) => { let _ = DOWNLOADS_HELD.set(f); }
            Err(e) => log_line!("downloads lock: {e}"),
        },
        Err(e) => log_line!("downloads lock: {e}"),
    }
    let Ok(list) = std::fs::read_dir(&dir) else { return };
    // each installer's folders and lock, by its process id
    let mut by: std::collections::BTreeMap<u32, (Vec<PathBuf>, bool)> = Default::default();
    for e in list.flatten() {
        let name = e.file_name().to_string_lossy().into_owned();
        let Some(rest) = name.strip_prefix("zyperos-installer-") else { continue };
        if let Some(pid) = rest.strip_suffix(".lock").and_then(|p| p.parse::<u32>().ok()) {
            by.entry(pid).or_default().1 = true;
        } else if let Some(pid) = rest.split('-').next().and_then(|p| p.parse::<u32>().ok()) {
            if e.file_type().is_ok_and(|t| t.is_dir()) {
                by.entry(pid).or_default().0.push(e.path());
            }
        }
    }
    for (pid, (folders, locked)) in by {
        if pid == me {
            continue;
        }
        let lock = downloads_lock(&dir, pid);
        if locked {
            let free = std::fs::OpenOptions::new().write(true).open(&lock).map(|f| f.try_lock().is_ok());
            match free {
                Ok(true) => {}
                Ok(false) => continue,
                Err(e) => { log_line!("{}: {e}", lock.display()); continue; }
            }
        }
        for f in folders {
            if let Err(e) = std::fs::remove_dir_all(&f) {
                log_line!("left download {}: {e}", f.display());
            }
        }
        if locked {
            if let Err(e) = std::fs::remove_file(&lock) {
                log_line!("{}: {e}", lock.display());
            }
        }
    }
}

/// The image to write, ready: downloaded and checked, or the local file
/// checked against the SHA256SUMS beside it. Returns its path and, for a
/// download, the folder it is in, to be removed after.
fn source(
    device: cards::Device,
    local: Option<PathBuf>,
    cache: Option<&Path>,
    prefetched: Option<&prefetch::Prefetch>,
    progress: &mut dyn FnMut(writer::Progress),
    cancel: &AtomicBool,
) -> Result<(PathBuf, Option<PathBuf>), String> {
    let cancelled = || cancel.load(Ordering::Relaxed);
    let (path, folder) = match local.or_else(|| local_release(device)) {
        Some(path) => {
            let image = inspect(&path)?;
            if image.device != device.image() {
                return Err(format!("{} is for {}, not {}.", image.name, device_name(image.device), device_name(device)));
            }
            if device.carried() && !image.carries.contains(&device) {
                return Err(older(&image.name, device));
            }
            if let Some(want) = release::local_sum(&path) {
                release::check_local(&path, &want, progress, &cancelled)?;
            }
            (path, None)
        }
        // Downloaded while the player chose (prefetch.rs): taken, or waited
        // for; else, or if that failed, downloaded now
        None => match prefetched.and_then(|p| p.take(device.image(), progress, cancel)) {
            Some(got) => {
                let (path, dir) = got?;
                (path, Some(dir))
            }
            None => {
            let latest = release::latest()?;
            let asset = latest.asset(device)?;
            let dir = private_dir(cache)?;
            match release::download(&latest, asset, &dir, progress, &cancelled) {
                Ok(path) => (path, Some(dir)),
                Err(e) => {
                    let _ = std::fs::remove_dir_all(&dir);
                    return Err(e);
                }
            }
            }
        },
    };
    // A release for the wrong device, or not ZyperOS's at all, never goes on,
    // nor one from before a handheld it is to carry
    if let Some(dir) = &folder {
        if image::device_of(&path).ok().flatten() != Some(device.image()) {
            let _ = std::fs::remove_dir_all(dir);
            return Err(format!("The download is not ZyperOS for {}. Nothing was written.", device_name(device)));
        }
        if device.carried() && !image::carries(&path, device.image()).is_ok_and(|c| c.contains(&device)) {
            let _ = std::fs::remove_dir_all(dir);
            return Err(older("The download", device));
        }
    }
    Ok((path, folder))
}

fn device_name(d: cards::Device) -> &'static str {
    d.spec().the
}

/// An image from before a handheld another's image carries: it has no files
/// for it (carried.rs)
fn older(what: &str, device: cards::Device) -> String {
    format!("{what} is older than {}: it has no {}. Choose a newer image. Nothing was written.", device_name(device),
            carried::files(device).join(" or "))
}

/// What the PICO-8 row says when the card's games partition can't be
/// copied to
const NOT_MOUNTED: &str = "The card's ZYPEROS volume is not mounted.";

/// Where a started card's PICO-8 goes: its mounted games partition
/// The installer's own ._ files on card `card_id`'s volume deleted
/// (cardclean.rs, a workaround): none where the app has no tag, or the card
/// has no volume mounted (a write that wrote only the system partition, or
/// a card taken out), which the log says
fn sweep_card(card_id: &str, size: u64) {
    if cardclean::own_tag().is_none() {
        return;
    }
    match find(card_id, size).and_then(|c| games_volume(&c)) {
        Ok(v) => cardclean::sweep_own(&v),
        Err(e) => log_line!("._ files: not looked for: {e}"),
    }
}

/// The installer's own ._ files in a system's folder on the card deleted,
/// after a Card tab edit there (cardclean.rs, a workaround)
fn sweep_folder(volume: &Path, folder: &str) {
    if games::SHELVES.iter().any(|s| s.folder == folder) {
        cardclean::sweep_own(&volume.join("Roms").join(folder));
    }
}

/// `r`, an edit's result, once the system's folder it was in is swept
/// (sweep_folder), whether it went well or not: a failed edit may have
/// written some
fn swept<T>(volume: &Path, folder: &str, r: T) -> T {
    sweep_folder(volume, folder);
    r
}

fn games_volume(card: &cards::Card) -> Result<PathBuf, String> {
    card.volume.as_ref().map(PathBuf::from).ok_or_else(|| format!("{NOT_MOUNTED} Nothing was written."))
}

/// What PortMaster for use without Wi-Fi says when the card can't take it
const PM_NOT_STARTED: &str =
    "This card has no ZYPEROS volume for PortMaster's file yet: start it in the handheld once. Nothing was written.";

/// PortMaster's full installer, from PortMaster's latest release into the
/// installer's cache folder (portmaster.rs): before anything is written
fn portmaster_file(
    cache: Option<&Path>,
    progress: &mut dyn FnMut(writer::Progress),
    cancel: &AtomicBool,
) -> Result<PathBuf, String> {
    let cache = cache.ok_or("This computer has no folder for the installer's own files. Nothing was written.")?;
    // (the download begun when it was selected, waited for: it and this
    // one never write the same file at once)
    prefetch::PORTMASTER.wait(progress, cancel)?;
    let release = portmaster::latest()?;
    portmaster::fetch(&release, cache, progress, &|| cancel.load(Ordering::Relaxed))
}

/// The write, once the card is found again: it must still be there, the
/// size the player confirmed, and an update must be onto that device's
/// system. The player's PICO-8 zip is checked first, so a zip that changed
/// writes nothing. PortMaster's file (`portmaster`: an update of a started
/// card, of a device that runs ports) is downloaded next, then the image,
/// then for a device whose images list closed files those its own lists name
/// (closed.rs), into `cache`, so a failed download writes nothing; then the
/// image is written, with PICO-8 and PortMaster's file copied to a
/// started card's games partition just before it (the system write unmounts
/// it), or PICO-8 riding along in the image's boot partition for a card that
/// never started, as every fresh install is; a download is removed after,
/// with its folder. `board` is the R36S's board, whose lines go in its
/// r36s-boot.txt (r36s.rs), None for every other device; `home_off` the systems an erase leaves off
/// the home, for its zyperos-home.txt (home.rs).
#[allow(clippy::too_many_arguments)]
fn write(
    card_id: &str,
    card_size: u64,
    device: cards::Device,
    action: install::Action,
    local: Option<PathBuf>,
    zip: Option<PathBuf>,
    portmaster: bool,
    board: Option<&str>,
    home_off: &[String],
    verify: bool,
    cache: Option<&Path>,
    prefetched: Option<&prefetch::Prefetch>,
    progress: &mut dyn FnMut(writer::Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    let card = find(card_id, card_size)?;
    // A carried handheld's card is its image's handheld's system, or names
    // it (cards.rs's named_on_boot): a Brick card can be made a Brick Pro's,
    // and a card that names the Brick Pro is never updated as a Brick's
    if action == install::Action::Update && card.device != Some(device) && card.device != Some(device.image()) {
        if let Some(d) = card.device.filter(|d| d.image() == device.image()) {
            return Err(format!("This card is for {}: go back to Handheld to choose it. Nothing was written.", d.spec().the));
        }
        return Err(format!("This card does not have ZyperOS for {} on it to update.", device_name(device)));
    }
    let p8 = zip.as_deref().map(pico8::load).transpose()?;
    // A started card being updated keeps its games partition: PICO-8 goes
    // there. Everything else is a card whose first start is still to come
    let into_volume = p8.is_some() && action == install::Action::Update && card.started;
    if into_volume {
        games_volume(&card)?;
    }
    // PortMaster's file only onto a started card's games partition, of a
    // device that runs ports: the page offers it for nothing else
    if portmaster {
        if !device.spec().ports {
            return Err(format!("{} runs no ports, so PortMaster is not offered for it.", device_name(device)));
        }
        if action != install::Action::Update || !card.started {
            return Err(PM_NOT_STARTED.into());
        }
        games_volume(&card)?;
    }
    let pm_file = portmaster.then(|| portmaster_file(cache, progress, cancel)).transpose()?;
    let (path, folder) = source(device, local, cache, prefetched, progress, cancel)?;
    let result = closed_files(device, &path, cache, progress, cancel).and_then(|closed| {
        // Found again after the download, which can take minutes: still
        // there, still the same card
        let card = find(card_id, card_size)?;
        let cancelled = || cancel.load(Ordering::Relaxed);
        let rides = match &p8 {
            Some(p) if into_volume => {
                pico8::copy_to(&games_volume(&card)?, p, progress, &cancelled)?;
                None
            }
            Some(_) => zip.as_deref(),
            None => None,
        };
        if let Some(file) = &pm_file {
            portmaster::copy_to(&games_volume(&card)?, file, progress, &cancelled)?;
        }
        // A handheld another's image carries is named in its card's file
        let handheld = device.carried().then(|| device.id());
        install::run(card_id, action, &path, card_size, &closed, rides, board, handheld, home_off, verify, progress, cancel)
    });
    // A download goes once written; a write that failed gives it back to
    // the prefetch, so trying again doesn't download it again
    match (folder, prefetched) {
        (Some(dir), Some(p)) if result.is_err() => p.give_back(device.image(), path, dir),
        (Some(dir), _) => {
            let _ = std::fs::remove_dir_all(dir);
        }
        (None, _) => {}
    }
    result
}

/// The closed files the image at `path` needs, for a device whose images
/// list them (Spec::closed): its own lists, read from the image, and each
/// file they name fetched into the installer's cache and checked (closed.rs).
/// Nothing for every other device, whose images need none.
fn closed_files(
    device: cards::Device,
    path: &Path,
    cache: Option<&Path>,
    progress: &mut dyn FnMut(writer::Progress),
    cancel: &AtomicBool,
) -> Result<closed::Fetched, String> {
    if !device.spec().closed {
        return Ok(closed::Fetched::default());
    }
    // A Cell, as both progress closures below tell the one `progress`
    let progress = std::cell::RefCell::new(progress);
    closed::for_image(
        &|| image::open(path),
        cache.map(|c| c.join("brick-closed")).as_deref(),
        &closed::http_get,
        &mut |done, total| (*progress.borrow_mut())(writer::Progress::Reading { done, total }),
        &mut |done, total| (*progress.borrow_mut())(writer::Progress::Fetching { done, total }),
        &|| cancel.load(Ordering::Relaxed),
    )
}

/// Box art downloaded for a game already on the card, to put beside it: its
/// shelf's folder, its launch path there, its name, the picture
#[derive(serde::Deserialize, Clone)]
struct CardArt {
    folder: String,
    file: String,
    name: String,
    cover: PathBuf,
    #[serde(default)]
    replace: bool,
}

/// A compressed game's cover on the card (art.rs), where libretro has one:
/// a .hive's the one put inside it. One whose own list brings its cover
/// has it already. What happened, in `sent`
#[allow(clippy::too_many_arguments)]
fn game_art(volume: &Path, it: &games::Item, job: &games::Job, want: esmedia::Bring, cache: Option<&Path>,
            put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>, sent: &mut games::Sent) {
    let rel = games::launch_of(&it.placed);
    // A video chosen on its sheet: in ZyperOS's own .media, by its file's name, as card_video_put puts one
    if let Some(vid) = &job.video {
        let stem = rel.last().and_then(|l| Path::new(l).file_stem()).map(|s| s.to_string_lossy().into_owned()).unwrap_or_default();
        let dir = volume.join("Roms").join(it.placed.folder).join(".media");
        match std::fs::create_dir_all(&dir).map_err(|e| format!("Making {}: {e}", dir.display())).and_then(|_| put(&dir, &format!("{stem}.mp4"), vid)) {
            Ok(()) => sent.media.videos += 1,
            Err(e) => sent.media.failed.push((format!("{} (video)", it.name), e)),
        }
    }
    // Its box art removed on its sheet: none put there
    if job.no_cover {
        return;
    }
    // Box art downloaded for it on the page: that, over its list's with Replace
    if let Some(pic) = &job.cover {
        match art::place(volume, it.placed.folder, &rel, pic, put, job.replace_cover) {
            Ok(art::Cover::Put(_)) => sent.covers += 1,
            Ok(_) => {}
            Err(e) => sent.no_cover.push((it.name.clone(), e)),
        }
        return;
    }
    let Some(cache) = cache else { return };
    if want.covers && job.media.as_ref().is_some_and(|m| !m.covers.is_empty()) {
        return;
    }
    let r = match &it.cover {
        Some(pic) => art::place(volume, it.placed.folder, &rel, pic, put, false),
        // A .hive with none found has said so already
        None if it.placed.files.first().is_some_and(|f| f.0.extension().is_some_and(|e| e == "hive")) => return,
        None => art::cover(volume, it.placed.folder, &rel, &it.name, cache, put),
    };
    match r {
        Ok(art::Cover::Put(_)) => sent.covers += 1,
        Ok(art::Cover::Had | art::Cover::NoCollection) => {}
        Ok(art::Cover::NoMatch) => sent.no_cover.push((it.name.clone(), "libretro-thumbnails has no box art that fits it".into())),
        Err(e) => sent.no_cover.push((it.name.clone(), e)),
    }
}

/// Games compressed before the send that copies them: Compress now, and a
/// new install's games, chosen while ZyperOS installs. Made in turn, on a
/// thread of their own, into the folder the send makes them in, which takes
/// each one made as it is (a resumed session's way: convert.rs names a file
/// only once it is whole). The page gives the list again whenever it
/// changes (compress_ahead): a game added joins the queue, one taken off it
/// is dropped, the one under way stopped if it is. The send tells it to
/// stop after the game it is on, and waits for that game only when it
/// comes to it (ahead_handover)
struct Ahead {
    /// The games to make, as the page last gave them
    queue: Arc<Mutex<Vec<games::Job>>>,
    /// Stop after the game under way: the send began
    stop: Arc<AtomicBool>,
    /// Stop now (what is made is kept)
    abort: Arc<AtomicBool>,
    /// The game under way, by its key, and its own stop: set when it is
    /// taken off the list
    current: Arc<Mutex<Option<(String, Arc<AtomicBool>)>>>,
    thread: std::thread::JoinHandle<()>,
}
static AHEAD: Mutex<Option<Ahead>> = Mutex::new(None);
/// Each game made ahead, by the file it was made into, and its key: one
/// found made at another quality is made again
static AHEAD_MADE: Mutex<Option<std::collections::HashMap<PathBuf, String>>> = Mutex::new(None);

/// What the compressing ahead is doing, for the page's line at the top
/// left: the game under way, how far, which of how many
#[derive(serde::Serialize, Clone)]
#[serde(rename_all = "camelCase")]
struct AheadNow {
    /// Games made of the list's
    done: usize,
    total: usize,
    /// The one under way and its share made; none once the list is done
    name: Option<String>,
    part: f64,
}

/// The list's games still to make, in its order, and which of them `key`
/// is: for the page's counts
fn ahead_place(queue: &[games::Job], key: &str) -> (usize, usize) {
    let to_make: Vec<&games::Job> = queue.iter().filter(|j| j.make != convert::Make::Same).collect();
    (to_make.iter().position(|j| j.key() == key).unwrap_or(0), to_make.len())
}

/// The games `jobs` to make ahead, into `work`: the list replaced, the
/// thread started if it isn't running. `fresh`: the folder emptied first,
/// and anything under way stopped
fn ahead_set(app: &AppHandle, jobs: Vec<games::Job>, work: PathBuf, fresh: bool) {
    if fresh {
        ahead_abort();
        let _ = std::fs::remove_dir_all(&work);
        *AHEAD_MADE.lock().unwrap() = Some(Default::default());
    }
    // One made here before at another quality is made again: its files,
    // each recorded with the key it was made for, go
    if let Some(made) = AHEAD_MADE.lock().unwrap().as_ref() {
        for j in &jobs {
            for f in j.made_files(&work) {
                if made.get(&f).is_some_and(|k| *k != j.key()) {
                    let _ = std::fs::remove_file(&f);
                }
            }
        }
    }
    let mut slot = AHEAD.lock().unwrap();
    if let Some(a) = slot.as_ref().filter(|a| !a.thread.is_finished() && !a.stop.load(Ordering::SeqCst)) {
        *a.queue.lock().unwrap() = jobs.clone();
        // The game under way: stopped if it's off the list now, else told
        // to the page again at its place in this one
        if let Some((key, cut)) = a.current.lock().unwrap().as_ref() {
            match jobs.iter().position(|j| j.key() == *key) {
                None => cut.store(true, Ordering::SeqCst),
                Some(i) => {
                    let (k, n) = ahead_place(&jobs, key);
                    let _ = app.emit("games-step", GamesStep { stage: "make", index: k, total: n, name: jobs[i].name().to_string(), job: Some(i), music: None, sizes: None, bytes: None, of: None, to: None });
                }
            }
        }
        return;
    }
    if let Some(old) = slot.take() {
        old.abort.store(true, Ordering::SeqCst);
        if let Some((_, cut)) = old.current.lock().unwrap().as_ref() {
            cut.store(true, Ordering::SeqCst);
        }
        let _ = old.thread.join();
    }
    let queue = Arc::new(Mutex::new(jobs));
    let stop = Arc::new(AtomicBool::new(false));
    let abort = Arc::new(AtomicBool::new(false));
    let current: Arc<Mutex<Option<(String, Arc<AtomicBool>)>>> = Arc::new(Mutex::new(None));
    let (q, s, a, cur, app) = (queue.clone(), stop.clone(), abort.clone(), current.clone(), app.clone());
    let thread = std::thread::spawn(move || {
        let _bg = Background::now();
        // Those made, or that couldn't be (the send makes them again, and
        // says why), by key
        let mut tried: std::collections::HashSet<String> = Default::default();
        loop {
            if s.load(Ordering::SeqCst) || a.load(Ordering::SeqCst) {
                break;
            }
            let next = {
                let list = q.lock().unwrap();
                list.iter().enumerate().find(|(_, j)| j.make != convert::Make::Same && !tried.contains(&j.key()) && !j.made_there(&work))
                    .map(|(i, j)| (i, j.clone(), ahead_place(&list, &j.key())))
            };
            let tell = |q: &[games::Job], name: Option<String>, part: f64| {
                let done = q.iter().filter(|j| j.make != convert::Make::Same && j.made_there(&work)).count();
                let total = q.iter().filter(|j| j.make != convert::Make::Same).count();
                let _ = app.emit("ahead", AheadNow { done, total, name, part });
            };
            let Some((i, job, (k, n))) = next else {
                tell(&q.lock().unwrap(), None, 0.0);
                break;
            };
            let key = job.key();
            let cut = Arc::new(AtomicBool::new(false));
            *cur.lock().unwrap() = Some((key.clone(), cut.clone()));
            let mut job = job;
            job.reuse = true;
            let step = |stage: &'static str, sizes: Option<(u64, u64)>, music: Option<Music>| {
                let _ = app.emit("games-step", GamesStep { stage, index: k, total: n, name: job.name().to_string(), job: Some(i), music, sizes, bytes: None, of: None, to: None });
            };
            step("make", None, None);
            tell(&q.lock().unwrap(), Some(job.name().to_string()), 0.0);
            let last = Mutex::new(std::time::Instant::now());
            let report = |f: f64| {
                let mut l = last.lock().unwrap();
                if l.elapsed().as_millis() >= 250 {
                    *l = std::time::Instant::now();
                    let _ = app.emit("progress", ProgressEvent { phase: "gamemake", done: k as u64 * 1000 + (f.clamp(0.0, 1.0) * 1000.0) as u64, total: n as u64 * 1000 });
                    tell(&q.lock().unwrap(), Some(job.name().to_string()), f);
                }
                if a.load(Ordering::SeqCst) {
                    cut.store(true, Ordering::SeqCst);
                }
                pause_point(&cut);
            };
            let made = job.prepare(&work, &report, &cut);
            *cur.lock().unwrap() = None;
            // Taken off the list while it was made: dropped, not tried
            if cut.load(Ordering::SeqCst) {
                continue;
            }
            tried.insert(key.clone());
            // A game that couldn't be made is made again by the send,
            // which says why
            if let Ok(placed) = made {
                if let Some(m) = AHEAD_MADE.lock().unwrap().as_mut() {
                    for f in &placed.files {
                        m.insert(f.0.clone(), key.clone());
                    }
                }
                let after = placed.files.iter().filter_map(|f| std::fs::metadata(&f.0).ok()).map(|m| m.len()).sum();
                if matches!(job.make, convert::Make::Hive | convert::Make::Chd) {
                    step("sized", Some((job.source_bytes(), after)), None);
                }
                // Its music, to the page's player now, as Add games gives it
                // once a .hive is made: no cover yet (the send puts the
                // pictures in, art::into_hive, and gives the player the cover
                // then)
                if job.make == convert::Make::Hive {
                    if let Some(music) = placed.files.first().and_then(|f| Music::of(&f.0, None)) {
                        step("made", None, Some(music));
                    }
                }
            }
            let _ = app.emit("progress", ProgressEvent { phase: "gamemake", done: k as u64 * 1000 + 1000, total: n as u64 * 1000 });
        }
    });
    *slot = Some(Ahead { queue, stop, abort, current, thread });
}

/// The games compressed ahead stopped now, what is made kept
fn ahead_abort() {
    let Some(a) = AHEAD.lock().unwrap().take() else { return };
    a.abort.store(true, Ordering::SeqCst);
    if let Some((_, cut)) = a.current.lock().unwrap().as_ref() {
        cut.store(true, Ordering::SeqCst);
    }
    // (a pause holding it, woken to stop)
    {
        let _held = PAUSED.lock().unwrap();
        RESUME.notify_all();
    }
    let _ = a.thread.join();
}

/// The send about to make `job`: the compressing ahead told to stop after
/// the game it is on, and waited for if that is this one, so it is made once
fn ahead_handover(job: &games::Job) {
    let mut slot = AHEAD.lock().unwrap();
    let Some(a) = slot.as_ref() else { return };
    a.stop.store(true, Ordering::SeqCst);
    let on_it = a.current.lock().unwrap().as_ref().is_some_and(|(k, _)| *k == job.key());
    if !on_it {
        return;
    }
    let a = slot.take().expect("there");
    drop(slot);
    let _ = a.thread.join();
}

/// The page's list of games to compress ahead (Compress now, and a new
/// install's games chosen while ZyperOS installs), given again whenever it
/// changes: none stops it. `fresh`: a new session's, the folder emptied
/// first
#[tauri::command]
fn compress_ahead(app: AppHandle, games: Vec<games::Pick>, scan: Option<u64>, keep: Option<String>, fresh: bool) -> Result<(), String> {
    let keep = keep.filter(|k| !k.is_empty()).map(PathBuf::from);
    let cache = app.path().app_cache_dir().ok();
    let work = keep.clone().or_else(|| cache.map(|c| c.join(MADE))).ok_or("The installer has no cache folder to compress the games in.")?;
    let jobs: Vec<games::Job> = if games.is_empty() {
        Vec::new()
    } else {
        let state = app.state::<Games>();
        let scan = scan_named(&state, scan.ok_or("Look through your folders first.")?)?;
        let scan = scan.as_ref().expect("named");
        picked_videos(&games)?;
        games.iter().map(|p| scan.job(p)).collect::<Result<_, _>>()?
    };
    ahead_set(&app, jobs, work, fresh && keep.is_none());
    Ok(())
}

/// Audio and video made ahead (Compress now): each file the page sends
/// made into what it asks, in turn, into the cache the copy takes them from
/// (audioconv.rs's make, shrink.rs's film), so the copy finds them made.
/// The page gives the list again whenever it changes; none stops it. The
/// copy stops it before its own audio (av_ahead_stop), the file under way
/// finished, so none is made twice at once
struct AvAhead {
    queue: Arc<Mutex<Vec<audio::Pick>>>,
    stop: Arc<AtomicBool>,
    thread: std::thread::JoinHandle<()>,
}
static AV_AHEAD: Mutex<Option<AvAhead>> = Mutex::new(None);

/// For the page's ring: files made of those to make, and the one under way
#[derive(serde::Serialize, Clone)]
struct AvAheadNow {
    done: usize,
    total: usize,
    name: Option<String>,
}

/// One file made as the copy will make it: Some where it made a file
/// What goes with an audio or video file once its copy is on the card: the
/// tags changed in the info pane and its picture (tags.rs's write, read back
/// there), and a video's poster
fn av_extras(volume: &Path, pick: &audio::Pick, dir: &Path, file: &str, put: &dyn Fn(&Path, &str, &Path) -> Result<(), String>) -> Result<(), String> {
    let none = std::collections::BTreeMap::new();
    let set = pick.tags.as_ref().unwrap_or(&none);
    if !set.is_empty() || pick.cover.is_some() {
        tags::write(&dir.join(file), set, pick.cover.as_ref()).map_err(|e| format!("{file}: {e}"))?;
    }
    if let Some(poster) = &pick.poster {
        let (at, name) = if pick.dest.is_empty() {
            (dir.to_path_buf(), format!("{}.jpg", Path::new(file).file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default()))
        } else {
            (volume.join(pick.kind.folder()).join(&pick.dest), "cover.jpg".to_string())
        };
        put(&at, &name, Path::new(poster))?;
    }
    Ok(())
}

fn av_make(pick: &audio::Pick, cache: &Path, cancelled: &dyn Fn() -> bool) -> Result<bool, String> {
    // (an old card's song or video: read here first, kept for its copy, which lets it go)
    std::mem::forget(old_av_read(pick)?);
    let src = Path::new(&pick.path);
    match (pick.kind, pick.to, pick.fit) {
        (audio::Kind::Videos, _, Some((w, h))) => shrink::film(src, w, h, cache).map(|p| p != src),
        (audio::Kind::Videos, ..) => Ok(false),
        (_, Some(to), _) => audioconv::make(src, to, pick.must_convert(), cache, cancelled).map(|p| p.is_some()),
        _ => Ok(false),
    }
}

fn av_ahead_stop() {
    let Some(a) = AV_AHEAD.lock().unwrap().take() else { return };
    a.stop.store(true, Ordering::SeqCst);
    {
        let _held = PAUSED.lock().unwrap();
        RESUME.notify_all();
    }
    let _ = a.thread.join();
}

#[tauri::command]
fn compress_ahead_av(app: AppHandle, av: Vec<audio::Pick>) -> Result<(), String> {
    let cache = app.path().app_cache_dir().map_err(|_| "The installer has no cache folder to compress in.".to_string())?;
    let av: Vec<audio::Pick> = av.into_iter().filter(|p| p.to.is_some() || p.fit.is_some()).collect();
    let mut slot = AV_AHEAD.lock().unwrap();
    if let Some(a) = slot.as_ref().filter(|a| !a.thread.is_finished() && !a.stop.load(Ordering::SeqCst)) {
        if av.is_empty() {
            a.stop.store(true, Ordering::SeqCst);
        } else {
            *a.queue.lock().unwrap() = av;
        }
        return Ok(());
    }
    if let Some(old) = slot.take() {
        old.stop.store(true, Ordering::SeqCst);
        let _ = old.thread.join();
    }
    if av.is_empty() {
        let _ = app.emit("ahead-av", AvAheadNow { done: 0, total: 0, name: None });
        return Ok(());
    }
    let queue = Arc::new(Mutex::new(av));
    let stop = Arc::new(AtomicBool::new(false));
    let (q, st) = (queue.clone(), stop.clone());
    let thread = std::thread::spawn(move || {
        let _bg = Background::now();
        // by path and what it's made into: those made, or that couldn't be
        // (the copy makes them again, and says why)
        let mut tried: std::collections::HashSet<String> = Default::default();
        let key = |p: &audio::Pick| format!("{}|{:?}|{:?}", p.path, p.to, p.fit);
        loop {
            pause_point(&st);
            if st.load(Ordering::SeqCst) {
                break;
            }
            let (next, total) = {
                let list = q.lock().unwrap();
                (list.iter().find(|p| !tried.contains(&key(p))).cloned(), list.len())
            };
            let done = q.lock().unwrap().iter().filter(|p| tried.contains(&key(p))).count();
            let Some(pick) = next else {
                let _ = app.emit("ahead-av", AvAheadNow { done, total, name: None });
                break;
            };
            let name = Path::new(&pick.path).file_name().map(|n| n.to_string_lossy().into_owned());
            let _ = app.emit("ahead-av", AvAheadNow { done, total, name });
            let cancelled = || {
                pause_point(&st);
                st.load(Ordering::SeqCst)
            };
            // one that can't be made: the copy makes it again, and says why
            let made = av_make(&pick, &cache, &cancelled);
            if made.as_ref().is_err_and(|e| e == "cancelled") {
                break;
            }
            tried.insert(key(&pick));
        }
    });
    *slot = Some(AvAhead { queue, stop, thread });
    Ok(())
}

/// Add games (games.rs): the games picked onto the card's ZYPEROS volume,
/// once the card is found again, still the one chosen. A handheld's Flash
/// Drive takes them too, as its own volume (drive::volume): only files under
/// Roms/ are written, never its system. As Beehive does it: the games to
/// make into something are made first (convert.rs), into `keep` or, to be
/// deleted after, the app's cache; then sent, one at a time
#[allow(clippy::too_many_arguments)]
fn add_games(
    card_id: &str,
    size: u64,
    jobs: &[games::Job],
    bios: &[bios::Pick],
    card_art: &[CardArt],
    av: &[audio::Pick],
    keep: Option<&Path>,
    cache: Option<&Path>,
    media: &MediaPlan,
    check: bool,
    resume: bool,
    progress: &mut (dyn FnMut(writer::Progress) + Send),
    step: &(dyn Fn(GamesStep) + Sync),
    cancel: &AtomicBool,
) -> Result<games::Sent, String> {
    // Each file read back and compared after it's written, as the Review
    // page's switch says (off: Beehive's Send doesn't)
    let put = |d: &Path, n: &str, f: &Path| games::put_file(d, n, f, check);
    // The log: what was chosen, by shelf and what each is made into
    {
        let mut by: std::collections::BTreeMap<(&str, String), usize> = Default::default();
        for j in jobs {
            *by.entry((j.tag, format!("{:?}", j.make).to_lowercase())).or_default() += 1;
        }
        let shelves: Vec<String> = by.iter().map(|((t, m), n)| format!("{t} {n} as {m}")).collect();
        log_line!("copy: {} games ({}); {} BIOS files; {} audio and video files; read back: {check}; resume: {resume}",
                  jobs.len(), shelves.join(", "), bios.len(), av.len());
    }
    let card = cards::list()
        .into_iter()
        .find(|c| c.id == card_id)
        .ok_or("The card is not there anymore. Put it back in and choose it again.")?;
    if card.size_bytes != size {
        return Err("The card in that reader changed. Choose it again.".into());
    }
    if card.locked {
        return Err("This card is locked: slide the lock switch on its side up, reinsert the card, and try again.".into());
    }
    // A card in a reader: ZyperOS's, its ZYPEROS made. A Flash Drive: one
    // whose handheld left its note on it, so ZyperOS's
    let zyperos = if card.flash_drive {
        card.handheld.is_some()
    } else {
        card.device.is_some() && card.started && card.os.as_deref() == Some("ZyperOS")
    };
    if !zyperos {
        return Err("This card has no ZYPEROS volume with ZyperOS on it for games yet. Nothing was written.".into());
    }
    let volume = games_volume(&card)?;
    if card.flash_drive {
        drive::volume(&volume)?;
    }
    let stopped = || cancel.load(Ordering::Relaxed);
    let mut sent = games::Sent::default();
    // Made into something first: in the folder kept, or a folder of the
    // app's cache that goes when the games are on the card
    let work = match keep {
        Some(k) => k.to_path_buf(),
        None => cache.ok_or("The installer has no cache folder to compress the games in.")?.join(MADE),
    };
    // A session resumed keeps what it compressed before it stopped, and
    // sends each finished one as it is: Beehive and convert.rs give a file
    // its name only once it is whole and checked (".partial" till then).
    // Any other send starts the cache's folder afresh
    let resumed: Vec<games::Job>;
    let jobs = if resume {
        // (games compressed ahead, finished or not: each taken as it is
        // once made, ahead_handover)
        let ahead = AHEAD.lock().unwrap().as_ref().inspect(|a| a.stop.store(true, Ordering::SeqCst)).is_some();
        resumed = jobs.iter().cloned().map(|mut j| {
            j.reuse = j.reuse || ahead || j.made_there(&work);
            j
        }).collect();
        &resumed[..]
    } else {
        ahead_abort();
        if keep.is_none() {
            let _ = std::fs::remove_dir_all(&work);
        }
        jobs
    };
    // A pause left from a job before is not this one's
    *PAUSED.lock().unwrap() = false;
    // The Mac kept from sleeping while the games go on (not its display)
    let _awake = Awake::hold();
    // Where the copying's time goes, said in the log at the end
    games::TIMES.reset();
    // A game to make that the card has and the player said to skip isn't
    // made at all: the send would only leave it out after (games::send_one
    // looks by the same names)
    let skipped: Vec<bool> = jobs.iter().map(|j| j.skipped(&volume)).collect();
    for (i, job) in jobs.iter().enumerate().filter(|(i, _)| skipped[*i]) {
        sent.already_there += 1;
        step(GamesStep { stage: "skipped", index: i, total: jobs.len(), name: job.name().to_string(), job: Some(i), music: None, sizes: None, bytes: None, of: None, to: None });
    }
    let to_make: Vec<usize> = (0..jobs.len()).filter(|i| jobs[*i].make != convert::Make::Same && !skipped[*i]).collect();
    let as_is: Vec<usize> = (0..jobs.len()).filter(|i| jobs[*i].make == convert::Make::Same && !skipped[*i]).collect();
    let total_make = to_make.len() as u64 * 1000;
    // Two queues at once: compressing, one game at a time, on its own
    // thread; copying on this one, the games copied as they are first,
    // then each made one as it is ready. Pause holds both; the card gone or
    // full stops both (the stop flag, the reason in `sent`)
    let progress = Mutex::new(progress);
    let tell = |p: writer::Progress| (progress.lock().unwrap())(p);
    let held = || {
        pause_point(cancel);
        stopped()
    };
    let (tx, rx) = std::sync::mpsc::channel::<Made>();
    let mut items: Vec<games::Item> = Vec::new();
    let want = media.want;
    // Each cover and video made smaller first where asked (shrink.rs), kept
    // in the cache; one that can't be goes as it is, and is reported
    // (shared with the thread that reads covers and videos ahead of the
    // card at the end, below)
    let unshrunk = std::sync::Mutex::new(Vec::new());
    let sizes = std::sync::Mutex::new((0u64, 0u64));
    let make = |p: &Path, video: bool| -> Result<PathBuf, String> {
        // A JPEG cover goes as a PNG, made smaller or not (shrink.rs): one
        // that can't be made one doesn't go
        let jpeg = !video && shrink::is_jpeg(p);
        let made = match (cache, video, want.cover_level, want.video_level) {
            (Some(c), false, Some(l), _) => Some(shrink::cover(p, l, c)),
            (Some(c), false, None, _) if jpeg => Some(shrink::cover(p, shrink::CoverLevel::Lossless, c)),
            (None, false, _, _) if jpeg => return Err("The installer has no cache folder to make this cover a PNG in.".into()),
            (Some(c), true, _, Some(l)) => {
                // (made behind the window; the copy around it isn't)
                let _bg = Background::now();
                Some(shrink::video(p, l, c))
            }
            _ => None,
        };
        let Some(made) = made else { return Ok(p.to_path_buf()) };
        let to = match made {
            Ok(to) => to,
            Err(e) if jpeg => return Err(format!("Making it a PNG: {e}")),
            Err(e) => {
                unshrunk.lock().unwrap().push((p.display().to_string(), e));
                p.to_path_buf()
            }
        };
        let len = |f: &Path| std::fs::metadata(f).map(|m| m.len()).unwrap_or(0);
        let mut s = sizes.lock().unwrap();
        *s = (s.0 + len(p), s.1 + len(&to));
        Ok(to)
    };
    // The copy's spare time: whenever it waits for the next game to be
    // compressed, the covers and videos of the games on the card already,
    // and each compressed one's box art, go on, one file at a time (Side);
    // the game lists are written at the end, with what is left
    let mut side = Side::default();
    let made_report = std::thread::scope(|sc| {
        let maker = sc.spawn(|| {
            // Compressing behind the window (Beehive's own threads are
            // rayon's, made background as they start: main)
            let _bg = Background::now();
            let mut out = MadeReport::default();
            for (k, &i) in to_make.iter().enumerate() {
                if stopped() {
                    break;
                }
                let job = &jobs[i];
                step(GamesStep { stage: "make", index: k, total: to_make.len(), name: job.name().to_string(), job: Some(i), music: None, sizes: None, bytes: None, of: None, to: None });
                let base = k as u64 * 1000;
                let at = std::sync::Mutex::new(0u64);
                let mut shown = None;
                let report = |f: f64| {
                    *at.lock().unwrap() = base + (f.clamp(0.0, 1.0) * 1000.0) as u64;
                    pause_point(cancel);
                };
                ahead_handover(job);
                let made = std::thread::scope(|s| {
                    let h = s.spawn(|| {
                        let _bg = Background::now();
                        job.prepare(&work, &report, cancel)
                    });
                    // The share made, to the page, from this thread: as the
                    // game's packing moves it
                    while !h.is_finished() {
                        let now = *at.lock().unwrap();
                        if shown != Some(now) {
                            tell(writer::Progress::GameMake { done: now, total: total_make });
                            shown = Some(now);
                        }
                        std::thread::park_timeout(std::time::Duration::from_millis(100));
                    }
                    h.join().unwrap_or_else(|_| Err("the compressing stopped unexpectedly".into()))
                });
                tell(writer::Progress::GameMake { done: base + 1000, total: total_make });
                let placed = match made {
                    Ok(p) => p,
                    Err(_) if stopped() => break,
                    Err(e) => {
                        out.failed.push((job.name().to_string(), e));
                        // (the copy's room for it, given back; a copy that
                        // stopped has nothing to hear)
                        let _ = tx.send(Made::Failed(i));
                        continue;
                    }
                };
                out.made += 1;
                let compressed = matches!(job.make, convert::Make::Hive | convert::Make::Chd);
                // A .hive gets its pictures inside, as Beehive's packs have
                // them (art.rs), before it goes on the card
                let mut cover = None;
                if job.make == convert::Make::Hive {
                    if let Some(cache) = cache {
                        match placed.files.first().map(|f| art::into_hive(&f.0, placed.folder, job.name(), cache)) {
                            Some(Ok(Ok(pic))) => cover = Some(pic),
                            Some(Ok(Err(art::Cover::NoMatch))) => out.no_cover.push((job.name().to_string(), "libretro-thumbnails has no box art that fits it".into())),
                            Some(Ok(Err(_))) | None => {}
                            Some(Err(e)) => out.no_cover.push((job.name().to_string(), e)),
                        }
                    }
                }
                // Its pictures went inside it, so it is a new size: what the
                // copy is checked against (and a .chd measured too, for the
                // page's savings)
                let mut placed = placed;
                if compressed {
                    let measured: Result<(), String> = placed.files.iter_mut().try_for_each(|f| {
                        f.2 = std::fs::metadata(&f.0).map_err(|e| format!("Reading {}: {e}", f.0.display()))?.len();
                        Ok(())
                    });
                    if let Err(e) = measured {
                        out.failed.push((job.name().to_string(), e));
                        let _ = tx.send(Made::Failed(i));
                        continue;
                    }
                    let after = placed.files.iter().map(|f| f.2).sum();
                    step(GamesStep { stage: "sized", index: k, total: to_make.len(), name: job.name().to_string(), job: Some(i), music: None,
                                     sizes: Some((job.source_bytes(), after)), bytes: None, of: None, to: None });
                }
                if job.make == convert::Make::Hive {
                    if let Some(music) = placed.files.first().and_then(|f| Music::of(&f.0, cover.as_deref())) {
                        step(GamesStep { stage: "made", index: k, total: to_make.len(), name: job.name().to_string(), job: Some(i), music: Some(music), sizes: None, bytes: None, of: None, to: None });
                    }
                }
                let _ = tx.send(Made::Item(games::Item { index: i, name: job.name().to_string(), placed, overwrite: job.overwrite, compressed, cover }));
            }
            drop(tx);
            out
        });
        // The copy: its bytes, the made games as about their size until
        // each is made
        let est = |i: usize| -> u64 { if jobs[i].make == convert::Make::Same { jobs[i].source_bytes() } else { jobs[i].bytes() } };
        let mut total: u64 = as_is.iter().chain(&to_make).map(|&i| est(i)).sum();
        let mut done = 0u64;
        let resolved: std::cell::RefCell<std::collections::HashSet<usize>> = Default::default();
        let mut copied_n = 0usize;
        tell(writer::Progress::GameCopy { done, total });
        // (the log: each shelf as its first game starts)
        let mut shelf_now: Option<&'static str> = None;
        // One game onto the card; false: the copy stops (the card gone or
        // full, or stopped)
        let mut copy = |it: games::Item, total: u64, done: &mut u64, sent: &mut games::Sent, items: &mut Vec<games::Item>| -> bool {
            let bytes: u64 = it.placed.files.iter().map(|f| f.2).sum();
            let i = it.index;
            // Room for it on the card, looked at before it's copied
            let need: u64 = it.placed.files.iter().map(|f| games::on_disk(f.2)).sum();
            if let Some(free) = portmaster::free_bytes(&volume).filter(|&free| free < need) {
                log_line!("copy: {} needs {} MB; the card has {} MB free", it.name, need / 1_000_000, free / 1_000_000);
                return false;
            }
            if shelf_now != Some(it.placed.folder) {
                shelf_now = Some(it.placed.folder);
                log_line!("copy: Roms/{} ({} of {} games started)", it.placed.folder, copied_n, jobs.len());
            }
            step(GamesStep { stage: "send", index: copied_n, total: jobs.len(), name: it.name.clone(), job: Some(i), music: None, sizes: None, bytes: Some(bytes), of: None, to: None });
            copied_n += 1;
            let base = *done;
            let old = if it.overwrite { jobs[i].old(&volume) } else { Default::default() };
            let r = games::send_one(&volume, &it, &mut |c| tell(writer::Progress::GameCopy { done: base + c, total }), &held, check);
            *done = base + bytes;
            tell(writer::Progress::GameCopy { done: *done, total });
            resolved.borrow_mut().insert(i);
            // Its copy over, read back if asked: to the page's count now
            // ("sent", or "unsent" when it couldn't be), not once the next
            // game starts
            if matches!(r, games::Sending::Copied | games::Sending::There | games::Sending::Failed(_)) {
                let failed = matches!(r, games::Sending::Failed(_));
                let stage = if failed { "unsent" } else { "sent" };
                let to = (!failed).then(|| games::card_paths(&volume, &it.placed));
                step(GamesStep { stage, index: copied_n - 1, total: jobs.len(), name: it.name.clone(), job: Some(i), music: None, sizes: None, bytes: None, of: None, to });
            }
            match r {
                games::Sending::Copied => {
                    sent.copied += 1;
                    sent.bytes += bytes;
                    sent.copied_items.push(items.len());
                    // (its copy there in another format goes, now this one is whole on the card)
                    if let Err(e) = jobs[i].clear_old(&volume, &old, &it.placed) {
                        log_line!("copy: {}: its older copy: {e}", it.name);
                        sent.failed.push((it.name.clone(), format!("Copied, but its older copy on the card cannot be deleted ({e})")));
                    }
                }
                games::Sending::There => sent.already_there += 1,
                games::Sending::Failed(e) => sent.failed.push((it.name.clone(), e)),
                games::Sending::Stopped => return false,
                games::Sending::CardGone => {
                    resolved.borrow_mut().remove(&i);
                    sent.card_removed = Some(Vec::new());
                    return false;
                }
            }
            items.push(it);
            true
        };
        // A game just copied: its covers and videos, and a compressed one's
        // box art, queued for the copy's spare time
        // How many of the games picked are in list `li`
        let picked_in = |li: usize| jobs.iter().filter(|j| j.media.as_ref().is_some_and(|m| m.list == li)).count();
        let queue_side = |side: &mut Side, sent: &games::Sent, items: &[games::Item]| {
            let k = items.len() - 1;
            if sent.copied_items.last() != Some(&k) {
                return;
            }
            let it = &items[k];
            if let Some(m) = &jobs[it.index].media {
                let files: Vec<(PathBuf, bool)> = m.covers.iter().map(|c| (c.0.clone(), false))
                    .chain(m.videos.iter().map(|c| (c.0.clone(), true)))
                    .filter(|(_, v)| esmedia::wanted(want, *v)).collect();
                let of = files.len();
                for (n, (path, video)) in files.into_iter().enumerate() {
                    side.queue.push_back(SideJob::Media { list: m.list, folder: it.placed.folder, path, video, name: it.name.clone(), n, of, whole: false });
                }
                // This game the last of its list's: every game of the list
                // picked and now on the card, so every cover and video its
                // entries name goes (as the end does for it, below), now in
                // the copy's spare time. Not before: a game of it that
                // failed would leave them there for nothing
                let on_shelf = sent.copied_items.iter()
                    .filter(|&&c| jobs[items[c].index].media.as_ref().is_some_and(|x| x.list == m.list) && items[c].placed.folder == it.placed.folder)
                    .count();
                let whole = picked_in(m.list) == media.games_in.get(m.list).copied().unwrap_or(usize::MAX) && on_shelf == picked_in(m.list);
                if let Some(l) = media.lists.get(m.list).filter(|_| whole) {
                    // (but what a game's sheet took off)
                    let off: std::collections::HashSet<&PathBuf> = jobs.iter().flat_map(|j| &j.dropped).collect();
                    let rest: Vec<(PathBuf, bool)> = esmedia::named(l, want.covers, want.videos).into_iter()
                        .map(|(p, _, v)| (p, v)).filter(|(p, v)| esmedia::wanted(want, *v) && !off.contains(p)).collect();
                    let of = rest.len();
                    for (n, (path, video)) in rest.into_iter().enumerate() {
                        side.queue.push_back(SideJob::Media { list: m.list, folder: it.placed.folder, path, video, name: jobs[it.index].tag.to_string(), n, of, whole: true });
                    }
                }
            }
            if (it.compressed || want.download_art) && cache.is_some() {
                side.queue.push_back(SideJob::Art(k));
            }
        };
        // One thing of the spare time's done
        let side_step = |side: &mut Side, sent: &mut games::Sent, items: &[games::Item]| {
            let Some(job) = side.queue.pop_front() else { return };
            match job {
                SideJob::Media { list, folder, path, video, name, n, of, whole } => {
                    let Some(l) = media.lists.get(list) else { return };
                    let done = side.placed.entry((list, folder)).or_default();
                    if done.contains_key(&path) {
                        return;
                    }
                    step(GamesStep { stage: if whole { "side-list" } else { "side" }, index: n, total: of, name, job: None, music: None, sizes: None, bytes: None, of: None, to: None });
                    let to = esmedia::send_file(&volume, l, folder, &path, video, want, &put, &make, &mut sent.media);
                    side.placed.entry((list, folder)).or_default().insert(path, to);
                }
                SideJob::Art(k) => {
                    side.arted.insert(k);
                    step(GamesStep { stage: "side-art", index: 0, total: 1, name: items[k].name.clone(), job: None, music: None, sizes: None, bytes: None, of: None, to: None });
                    game_art(&volume, &items[k], &jobs[items[k].index], want, cache, &put, sent);
                }
            }
        };
        let mut going = true;
        for &i in &as_is {
            if held() {
                going = false;
                break;
            }
            match jobs[i].prepare(&work, &|_| {}, cancel) {
                Ok(placed) => {
                    let it = games::Item { index: i, name: jobs[i].name().to_string(), placed, overwrite: jobs[i].overwrite, compressed: false, cover: None };
                    let went = copy(it, total, &mut done, &mut sent, &mut items);
                    // (an old card's game, read here for its copy: let go once copied)
                    jobs[i].let_go();
                    if !went {
                        going = false;
                        break;
                    }
                    queue_side(&mut side, &sent, &items);
                }
                Err(e) => {
                    jobs[i].let_go();
                    resolved.borrow_mut().insert(i);
                    sent.failed.push((jobs[i].name().to_string(), e));
                }
            }
        }
        if going {
            loop {
                // Nothing ready to copy: the page says the copy waits for
                // the compressing
                let m = match rx.try_recv() {
                    Ok(m) => m,
                    Err(std::sync::mpsc::TryRecvError::Disconnected) => break,
                    Err(std::sync::mpsc::TryRecvError::Empty) => {
                        // Spare time: one thing of it, then look again
                        if !side.queue.is_empty() {
                            if held() {
                                going = false;
                                break;
                            }
                            side_step(&mut side, &mut sent, &items);
                            continue;
                        }
                        step(GamesStep { stage: "wait", index: 0, total: 0, name: String::new(), job: None, music: None, sizes: None, bytes: None, of: None, to: None });
                        match rx.recv() {
                            Ok(m) => m,
                            Err(_) => break,
                        }
                    }
                };
                match m {
                    Made::Failed(i) => {
                        resolved.borrow_mut().insert(i);
                        total -= est(i).min(total);
                    }
                    Made::Item(it) => {
                        let real: u64 = it.placed.files.iter().map(|f| f.2).sum();
                        total = total - est(it.index).min(total) + real;
                        if held() || !copy(it, total, &mut done, &mut sent, &mut items) {
                            going = false;
                            break;
                        }
                        queue_side(&mut side, &sent, &items);
                    }
                }
            }
        }
        // Stopped short, not by the player: the card gone or full. The rest
        // not sent, named, and the compressing stopped too
        if !going && !stopped() {
            let rest: Vec<usize> = as_is.iter().chain(&to_make).copied().filter(|i| !resolved.borrow().contains(i)).collect();
            match sent.card_removed {
                Some(_) => sent.card_removed = Some(rest),
                None => sent.card_full = Some(rest),
            }
            cancel.store(true, Ordering::Relaxed);
        }
        tell(writer::Progress::GameCopy { done: total.max(done), total });
        maker.join().unwrap_or_default()
    });
    log_line!("{}", games::TIMES.report());
    sent.made += made_report.made;
    sent.failed.extend(made_report.failed);
    sent.no_cover.extend(made_report.no_cover);
    // The card gone or full stopped it: that's what the page says, not a stop
    let halted = sent.card_removed.is_some() || sent.card_full.is_some();
    if stopped() && !halted {
        sent.stopped = true;
    } else if !halted {
        // What the games copied were before they were made into anything:
        // the room compressing saved
        sent.source_bytes = sent.copied_items.iter().map(|&k| jobs[items[k].index].source_bytes()).sum();
        // Each EmulationStation list over the games copied, onto their
        // shelves (esmedia.rs): their covers and videos not sent in the
        // copy's spare time, then their entries, as each game is named on
        // the card; every cover and video a list's entries name, and every
        // entry, when all its games were picked and copied
        if !stopped() && (want.details || want.covers || want.videos) {
            let mut shelves: std::collections::BTreeMap<(usize, &'static str), Vec<usize>> = Default::default();
            for &k in &sent.copied_items {
                if let Some(m) = &jobs[items[k].index].media {
                    shelves.entry((m.list, items[k].placed.folder)).or_default().push(k);
                }
            }
            let picked_in = |li: usize| jobs.iter().filter(|j| j.media.as_ref().is_some_and(|m| m.list == li)).count();
            let lists = shelves.len();
            for (n, ((li, folder), ks)) in shelves.iter().enumerate() {
                if stopped() {
                    break;
                }
                let Some(list) = media.lists.get(*li) else { continue };
                let whole = picked_in(*li) == media.games_in.get(*li).copied().unwrap_or(usize::MAX) && ks.len() == picked_in(*li);
                // (a whole list's: every cover and video its entries name,
                // with each game's own found by its name)
                let files: Vec<(PathBuf, bool)> = {
                    let mut f: Vec<(PathBuf, bool)> = if whole {
                        // (but what a game's sheet took off)
                        let off: std::collections::HashSet<&PathBuf> = ks.iter().flat_map(|&k| &jobs[items[k].index].dropped).collect();
                        esmedia::named(list, want.covers, want.videos).into_iter().map(|(p, _, v)| (p, v)).filter(|(p, _)| !off.contains(p)).collect()
                    } else {
                        Vec::new()
                    };
                    let mut seen: std::collections::HashSet<PathBuf> = f.iter().map(|(p, _)| p.clone()).collect();
                    for &k in ks {
                        let m = jobs[items[k].index].media.as_ref().expect("grouped by its media");
                        for (p, v) in m.covers.iter().map(|c| (&c.0, false)).chain(m.videos.iter().map(|c| (&c.0, true))) {
                            if seen.insert(p.clone()) {
                                f.push((p.clone(), v));
                            }
                        }
                    }
                    f
                };
                let done = side.placed.remove(&(*li, *folder)).unwrap_or_default();
                let left: Vec<(PathBuf, bool)> = files.into_iter().filter(|(p, v)| esmedia::wanted(want, *v) && !done.contains_key(p)).collect();
                // one for each file on the card: two of one name there can't both go (esmedia::one_each)
                let (left, instead) = esmedia::one_each(&volume, list, folder, left);
                let tag = jobs[items[ks[0]].index].tag;
                let mut placed: std::collections::HashMap<PathBuf, String> = done.into_iter().filter_map(|(p, to)| Some((p, to?))).collect();
                // Read (and made smaller) ahead of the card on a thread of
                // their own, a batch at a time, while the batch before is
                // written: a slow source's wait and the card's overlap. Each
                // batch onto the card as a game's files go, with one flush
                // for all of it (games::put_many), not one for each file
                step(GamesStep { stage: "media", index: 0, total: left.len(), name: tag.to_string(), job: None, music: None, sizes: None, bytes: None, of: Some((n, lists)), to: None });
                std::thread::scope(|sc| {
                    let (to_card, batches) = std::sync::mpsc::sync_channel::<Vec<(PathBuf, bool, Result<esmedia::Ready, String>)>>(1);
                    let (left, make, volume, stopped) = (&left, &make, &volume, &stopped);
                    sc.spawn(move || {
                        let mut batch = Vec::new();
                        let mut bytes = 0u64;
                        for (p, video) in left {
                            if stopped() {
                                return;
                            }
                            let Some(r) = esmedia::ready(volume, list, folder, p, *video, make) else { continue };
                            bytes += r.as_ref().map(|r| r.bytes.len() as u64).unwrap_or(0);
                            batch.push((p.clone(), *video, r));
                            if batch.len() >= esmedia::BATCH_FILES || bytes >= esmedia::BATCH_BYTES {
                                bytes = 0;
                                if to_card.send(std::mem::take(&mut batch)).is_err() {
                                    return;
                                }
                            }
                        }
                        if !batch.is_empty() {
                            let _ = to_card.send(batch);
                        }
                    });
                    let mut k = 0usize;
                    for batch in batches {
                        if stopped() {
                            break;
                        }
                        let mut go: Vec<(PathBuf, bool, esmedia::Ready)> = Vec::new();
                        for (p, video, r) in batch {
                            match r {
                                Ok(r) => go.push((p, video, r)),
                                Err(e) => {
                                    sent.media.failed.push((p.display().to_string(), e));
                                    k += 1;
                                }
                            }
                        }
                        let made = go.iter().try_for_each(|(_, _, r)| std::fs::create_dir_all(&r.dir).map_err(|e| format!("Making {}: {e}", r.dir.display())));
                        let files: Vec<(PathBuf, String, &[u8])> = go.iter().map(|(_, _, r)| (r.dir.clone(), r.name.clone(), r.bytes.as_slice())).collect();
                        let sizes: Vec<u64> = files.iter().map(|f| f.2.len() as u64).collect();
                        let at = k;
                        let mut shown = at;
                        let mut progress = |b: u64| {
                            // the file the bytes are in, as the page counts them
                            let mut sum = 0u64;
                            let i = sizes.iter().take_while(|&&n| { sum += n; sum <= b }).count();
                            if at + i != shown {
                                shown = at + i;
                                step(GamesStep { stage: "media", index: shown, total: left.len(), name: tag.to_string(), job: None, music: None, sizes: None, bytes: None, of: Some((n, lists)), to: None });
                            }
                        };
                        let put = made.and_then(|_| games::put_many(&files, &mut progress, &stopped, check));
                        let count = files.len();
                        drop(files);
                        match put {
                            Ok(()) => {
                                for (p, video, r) in go {
                                    if video { sent.media.videos += 1 } else { sent.media.covers += 1 }
                                    placed.insert(p, r.entry);
                                }
                            }
                            Err(e) if stopped() => {
                                let _ = e;
                                break;
                            }
                            Err(e) => {
                                for (p, ..) in &go {
                                    sent.media.failed.push((p.display().to_string(), e.clone()));
                                }
                            }
                        }
                        k += count;
                    }
                });
                if stopped() {
                    break;
                }
                // each one left out named as the one put in its place
                for (p, to) in &instead {
                    if let Some(at) = placed.get(to).cloned() {
                        placed.insert(p.clone(), at);
                    }
                }
                let s = esmedia::ShelfMedia {
                    list,
                    folder,
                    games: ks.iter().map(|&k| (jobs[items[k].index].media.as_ref().and_then(|m| m.entry), games::launch_of(&items[k].placed))).collect(),
                    whole,
                };
                if let Err(e) = esmedia::write_entries(&volume, &s, want, &placed, &mut sent.media) {
                    sent.media.failed.push((list.dir.join("gamelist.xml").display().to_string(), e));
                }
            }
        }
        // Each compressed game copied gets its cover on the card (art.rs),
        // where libretro has one, those not seen to in the copy's spare time;
        // every game, with Download missing box art
        if cache.is_some() || jobs.iter().any(|j| j.cover.is_some()) {
            let copied: Vec<usize> = std::mem::take(&mut sent.copied_items).into_iter()
                .filter(|&k| (items[k].compressed || jobs[items[k].index].cover.is_some() || want.download_art) && !side.arted.contains(&k)).collect();
            let total = copied.len() as u64;
            for (done, &k) in copied.iter().enumerate() {
                if stopped() {
                    break;
                }
                tell(writer::Progress::GameArt { done: done as u64, total });
                step(GamesStep { stage: "art", index: done, total: copied.len(), name: items[k].name.clone(), job: Some(items[k].index), music: None, sizes: None, bytes: None, of: None, to: None });
                game_art(&volume, &items[k], &jobs[items[k].index], want, cache, &put, &mut sent);
            }
            tell(writer::Progress::GameArt { done: total, total });
        }
        sent.media.as_they_were.append(&mut unshrunk.lock().unwrap());
        let (a, b) = *sizes.lock().unwrap();
        sent.media.bytes_before += a;
        sent.media.bytes_after += b;
        // The BIOS files picked, into Bios/ (bios.rs)
        if !stopped() && !bios.is_empty() {
            step(GamesStep { stage: "bios", index: 0, total: bios.len(), name: String::new(), job: None, music: None, sizes: None, bytes: None, of: None, to: None });
            (sent.bios, sent.bios_failed) = bios::copy(&volume, bios, &put);
        }
        // Music, menu music, audiobooks and videos, into the card's own
        // folders (audio.rs): one on the card already, the same size, stays.
        // What Compress now made is in the cache; it stops first
        if !av.is_empty() {
            av_ahead_stop();
        }
        for (k, pick) in av.iter().enumerate() {
            if stopped() {
                break;
            }
            let name = Path::new(&pick.path).file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
            // (an old card's song or video, read here for its copy: let go once copied)
            let held = old_av_read(pick);
            let r = held.as_ref().map(|_| ()).map_err(Clone::clone).and_then(|()| audio::plays(pick)).and_then(|()| audio::place(&volume, pick)).and_then(|(dir, file)| {
                let src = Path::new(&pick.path);
                let bytes = std::fs::metadata(src).map_err(|e| format!("Reading {}: {e}", pick.path))?.len();
                step(GamesStep { stage: "audio", index: k, total: av.len(), name: name.clone(), job: None, music: None, sizes: None, bytes: Some(bytes), of: None, to: None });
                // Made smaller or converted first where asked, kept in the
                // cache: one that can't be goes as it is, and is reported,
                // unless its part can't play it as it is
                let must = pick.must_convert();
                let made: Option<PathBuf> = match (pick.kind, pick.to, pick.fit, cache) {
                    (audio::Kind::Videos, _, Some((w, h)), Some(c)) => {
                        let _bg = Background::now();
                        match shrink::film(src, w, h, c) {
                            Ok(p) if p != src => Some(p),
                            Ok(_) => None,
                            Err(e) => {
                                sent.audio_as_they_were.push((name.clone(), e));
                                None
                            }
                        }
                    }
                    (audio::Kind::Videos, ..) => None,
                    (_, Some(to), _, Some(c)) => {
                        let _bg = Background::now();
                        match audioconv::make(src, to, must, c, &stopped) {
                            Ok(p) => p,
                            Err(e) if e == "cancelled" || must => return Err(e),
                            Err(e) => {
                                sent.audio_as_they_were.push((name.clone(), e));
                                None
                            }
                        }
                    }
                    (_, Some(_), _, None) if must => return Err("The installer has no cache folder to convert it in.".into()),
                    _ => None,
                };
                let (from, file) = match &made {
                    Some(m) => {
                        let ext = m.extension().map(|e| e.to_string_lossy().into_owned()).unwrap_or_default();
                        (m.as_path(), Path::new(&file).with_extension(ext).to_string_lossy().into_owned())
                    }
                    None => (src, file),
                };
                let out = std::fs::metadata(from).map_err(|e| format!("Reading {}: {e}", from.display()))?.len();
                if std::fs::metadata(dir.join(&file)).is_ok_and(|m| m.len() == out) {
                    // (made for nothing: the card has it; its tags and
                    // poster as asked still)
                    av_extras(&volume, pick, &dir, &file, &put)?;
                    if let Some(m) = &made {
                        std::fs::remove_file(m).map_err(|e| format!("Deleting {}: {e}", m.display()))?;
                    }
                    return Ok(false);
                }
                if portmaster::free_bytes(&volume).is_some_and(|free| free < games::on_disk(out)) {
                    return Err("The card is full.".into());
                }
                std::fs::create_dir_all(&dir).map_err(|e| format!("Making {} on the card: {e}", dir.display()))?;
                put(&dir, &file, from)?;
                av_extras(&volume, pick, &dir, &file, &put)?;
                if let Some(m) = &made {
                    sent.audio_made += 1;
                    sent.audio_bytes_before += bytes;
                    sent.audio_bytes_after += out;
                    // The compressed copy, as After they're on the card
                    // says: kept in the folder chosen, laid out as on the
                    // card, or deleted
                    if let Some(k) = keep {
                        let to = k.join(dir.strip_prefix(&volume).unwrap_or(&dir));
                        std::fs::create_dir_all(&to)
                            .and_then(|()| std::fs::copy(m, to.join(&file)))
                            .map_err(|e| format!("Keeping it in {}: {e}", to.display()))?;
                    }
                    std::fs::remove_file(m).map_err(|e| format!("Deleting {}: {e}", m.display()))?;
                }
                Ok(true)
            });
            match r {
                Ok(true) => sent.audio += 1,
                Ok(false) => sent.audio_there += 1,
                Err(e) if e == "cancelled" => break,
                Err(e) => {
                    let full = e == "The card is full.";
                    sent.audio_failed.push((name, e));
                    if full {
                        break;
                    }
                }
            }
        }
        if !av.is_empty() {
            step(GamesStep { stage: "audio", index: av.len(), total: av.len(), name: String::new(), job: None, music: None, sizes: None, bytes: None, of: None, to: None });
        }
        // Box art downloaded for games already on the card: that alone
        // goes on, beside each (art.rs, place)
        let total = card_art.len() as u64;
        for (done, a) in card_art.iter().enumerate() {
            if stopped() {
                break;
            }
            tell(writer::Progress::GameArt { done: done as u64, total });
            step(GamesStep { stage: "art", index: done, total: card_art.len(), name: a.name.clone(), job: None, music: None, sizes: None, bytes: None, of: None, to: None });
            let rel: Vec<String> = a.file.split('/').map(str::to_string).collect();
            match art::place(&volume, &a.folder, &rel, &a.cover, &put, a.replace) {
                Ok(art::Cover::Put(_)) => sent.covers += 1,
                Ok(_) => {}
                Err(e) => sent.no_cover.push((a.name.clone(), e)),
            }
        }
        if total > 0 {
            tell(writer::Progress::GameArt { done: total, total });
        }
    }
    if keep.is_none() {
        let _ = std::fs::remove_dir_all(&work);
    }
    sent.log();
    Ok(sent)
}

/// Update over Flash Drive (drive.rs): the release the handheld takes on its
/// Update Channel, its System Update files put in one folder on the card the
/// handheld's Flash Drive is. Only a Flash Drive, never a card in a reader
/// (find() and cards::writable keep refusing a Flash Drive every other job);
/// nothing but that folder is written, and no password is asked
fn update_over_drive(
    card_id: &str,
    size: u64,
    device: cards::Device,
    cache: Option<&Path>,
    progress: &mut dyn FnMut(writer::Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    let card = cards::list()
        .into_iter()
        .find(|c| c.id == card_id)
        .ok_or("The handheld's Flash Drive is not there anymore. Start Flash Drive on it again, and choose it again.")?;
    if card.size_bytes != size {
        return Err("The drive changed. Choose it again.".into());
    }
    if !card.flash_drive {
        return Err("Only a handheld's Flash Drive takes an update this way. Nothing was written.".into());
    }
    let root = card.volume.ok_or("The Flash Drive's ZYPEROS volume is not mounted.")?;
    drive::volume(Path::new(&root))?;
    let handheld = card.handheld.ok_or(
        "The handheld says nothing of itself on its Flash Drive: its ZyperOS is older than Update over Flash Drive. \
         Put its card in a card reader and choose Update.",
    )?;
    if handheld.device != device.id() {
        return Err(format!("This Flash Drive is {}'s. Go back to Handheld to choose it.",
                           cards::Device::from_id(&handheld.device).map_or("another handheld", |d| d.spec().the)));
    }
    let release = release::for_handheld(&handheld.device, handheld.test)?;
    let sums = release::sums(&release)?;
    let cancelled = || cancel.load(Ordering::Relaxed);
    drive::stage(
        Path::new(&root),
        &handheld,
        &release,
        &sums,
        &mut |asset, dir, progress| release::download_against(&release, &sums, asset, dir, progress, &cancelled),
        &closed::http_get,
        cache,
        &portmaster::free_bytes,
        progress,
        &cancelled,
    )
    .map(|_| ())
}

/// What start does: a write (update, fresh), Add alone (PICO-8,
/// PortMaster's file, or both), or Update over Flash Drive
#[derive(Clone, Copy, PartialEq)]
enum Job {
    Write(install::Action),
    Drive,
    Games,
}

/// Starts a job; progress and the end arrive as "progress" and "finished"
/// events. `action` is update, fresh, games (Add games and files: games, BIOS
/// files, PICO-8 and PortMaster's file, no system) or drive (Update over
/// Flash Drive); `size` is the card's size as the player confirmed it;
/// `image` a local card image, or none to download the latest release;
/// `pico8` the player's PICO-8 zip, to go on the card too; `portmaster`
/// PortMaster for use without Wi-Fi, onto a started card (portmaster.rs);
/// `board` the device's board (cards::Spec's boards, the R36S's), whose
/// lines (its panel or clone board, and a handheld it names) go in its
/// r36s-boot.txt, and nothing for a device with no boards to pick; `systems_off` the tags of the systems an erase leaves off the
/// home (home.rs), and nothing for every system on.
#[allow(clippy::too_many_arguments)]
#[tauri::command]
fn start(app: AppHandle, running: State<Running>, card: String, size: u64, device: String, action: String,
         image: Option<String>, pico8: Option<String>, portmaster: Option<bool>, board: Option<String>,
         systems_off: Option<Vec<String>>, games: Option<Vec<games::Pick>>, keep: Option<String>,
         bios: Option<Vec<bios::Pick>>, scan: Option<u64>, media: Option<esmedia::Bring>, check: Option<bool>,
         resume: Option<bool>, card_art: Option<Vec<CardArt>>, audio: Option<Vec<audio::Pick>>,
         migration: Option<migcopy::Migration>, verify: Option<bool>)
         -> Result<(), String> {
    // Verify data: on unless the player turned it off (a fresh install's only)
    let verify = verify.unwrap_or(true);
    let zip = pico8;
    let portmaster = portmaster.unwrap_or(false);
    let device = cards::Device::from_id(&device).ok_or("Unknown device")?;
    let r36s_board = board_for(device, board.as_deref())?;
    let job = match (action.as_str(), install::Action::parse(&action)) {
        ("drive", _) => Job::Drive,
        ("games", _) => Job::Games,
        (_, Some(a)) => Job::Write(a),
        _ => return Err("Unknown action".into()),
    };
    if r36s_board.as_deref().is_some_and(|b| b == cards::KEEP || b == cards::KEEP_MOTOR) && job != Job::Write(install::Action::Update) {
        return Err("Only an update keeps the card's board".into());
    }
    let local = image.filter(|p| !p.is_empty()).map(PathBuf::from);
    let zip = zip.filter(|p| !p.is_empty()).map(PathBuf::from);
    log_line!("start: {action} on a {} GB card for the {}; image: {}; PICO-8: {}; PortMaster: {portmaster}; games: {}; BIOS: {}; audio and video: {}",
              size / 1_000_000_000, device.id(), local.as_ref().map(|p| p.display().to_string()).unwrap_or_else(|| "the release".into()),
              zip.is_some(), games.as_ref().map_or(0, |g| g.len()), bios.as_ref().map_or(0, |b| b.len()), audio.as_ref().map_or(0, |a| a.len()));
    // The home's systems, for an erase only (the page's Systems step), and
    // checked before anything is downloaded
    let home_off = match job {
        Job::Write(install::Action::Fresh | install::Action::FreshLater) => systems_off.unwrap_or_default(),
        _ => Vec::new(),
    };
    home::text(&home_off)?;
    let bios = bios.unwrap_or_default();
    let card_art = card_art.unwrap_or_default();
    let av = audio.unwrap_or_default();
    // Add games: each game picked, on its shelf, from the last look, and
    // the EmulationStation lists over them
    let mut plan = MediaPlan { lists: Vec::new(), games_in: Vec::new(), want: media.unwrap_or_default() };
    // Add games now, and Update card with games, the games chosen before:
    // compressed while ZyperOS is written (ahead_set), into the folder the
    // send after makes them in
    let ahead = matches!(job, Job::Write(install::Action::Fresh | install::Action::Update))
        && games.as_ref().is_some_and(|g| !g.is_empty());
    let jobs: Vec<games::Job> = if job == Job::Games || ahead {
        let picks = games.unwrap_or_default();
        if picks.is_empty() && bios.is_empty() && av.is_empty() && card_art.is_empty() && !ahead && zip.is_none() && !portmaster
            && migration.as_ref().is_none_or(|m| m.items.is_empty())
        {
            return Err("Choose the games to add first.".into());
        }
        // (BIOS files only: no look needed, none may have been made)
        if picks.is_empty() {
            Vec::new()
        } else {
            let state = app.state::<Games>();
            let scan = scan_named(&state, scan.ok_or("Look through your folders first.")?)?;
            let scan = scan.as_ref().expect("named");
            plan.lists = scan.es.clone();
            plan.games_in = (0..scan.es.len()).map(|li| scan.media.iter().flatten().filter(|m| m.list == li).count()).collect();
            picked_videos(&picks)?;
            picks.iter().map(|p| scan.job(p)).collect::<Result<_, _>>()?
        }
    } else {
        Vec::new()
    };
    let cancel = Arc::new(AtomicBool::new(false));
    {
        let mut slot = running.0.lock().unwrap();
        if slot.is_some() {
            return Err("A card is already being written.".into());
        }
        // The new installer going in place, just before it restarts
        if app.state::<selfupdate::Pending>().installing.load(Ordering::SeqCst) {
            return Err("The installer is updating itself, and opens again in a moment.".into());
        }
        *slot = Some(cancel.clone());
    }
    std::thread::spawn(move || {
        // What the job writes on the card is its own: the watch says nothing
        app.state::<CardFiles>().writing.store(true, Ordering::SeqCst);
        // When each stage last told the page: compressing and copying run
        // at once, each told four times a second
        let mut last: std::collections::HashMap<&'static str, std::time::Instant> = Default::default();
        let mut progress = |p: writer::Progress| {
            // A new install's Pause (the page's, with its games' compressing)
            // holds the write between its blocks. The Linux helper writes in
            // its own process, which reads no pause: there it goes on
            if matches!(p, writer::Progress::Writing { .. } | writer::Progress::Checking { .. }
                | writer::Progress::Formatting { .. } | writer::Progress::Seed { .. }) {
                pause_point(&cancel);
            }
            let (phase, done, total) = match p {
                writer::Progress::Downloading { done, total } => ("downloading", done, total),
                writer::Progress::Verifying { done, total } => ("verifying", done, total),
                writer::Progress::Reading { done, total } => ("reading", done, total),
                writer::Progress::Fetching { done, total } => ("fetching", done, total),
                writer::Progress::Writing { done, total } => ("writing", done, total),
                writer::Progress::Checking { done, total } => ("checking", done, total),
                writer::Progress::Pico8 { done, total } => ("pico8", done, total),
                writer::Progress::Pico8Check { done, total } => ("pico8check", done, total),
                writer::Progress::PortMaster { done, total } => ("pmdownload", done, total),
                writer::Progress::PortMasterCopy { done, total } => ("pmcopy", done, total),
                writer::Progress::PortMasterCheck { done, total } => ("pmcheck", done, total),
                writer::Progress::Formatting { done, total } => ("formatting", done, total),
                writer::Progress::Seed { done, total } => ("seed", done, total),
                writer::Progress::GameCopy { done, total } => ("gamecopy", done, total),
                writer::Progress::GameMake { done, total } => ("gamemake", done, total),
                writer::Progress::GameArt { done, total } => ("gameart", done, total),
                writer::Progress::Migrating { done, total } => ("migrating", done, total),
            };
            // A stage's first word always gets through: the screen tells a
            // stop before anything was written from one after
            if last.get(phase).is_none_or(|t| t.elapsed().as_millis() >= 250) || done == total {
                let _ = app.emit("progress", ProgressEvent { phase, done, total });
                last.insert(phase, std::time::Instant::now());
            }
        };
        #[cfg(windows)]
        autoplay::HOLD.store(true, Ordering::Relaxed);
        // The closed files and PortMaster's file are kept between
        // installs in the app's own cache folder, so a second card needs no
        // download; never a shared one
        let cache = app.path().app_cache_dir().ok();
        // Add games now: the games compressed from now, beside the write
        // (into a cache folder of their own afresh, unless resumed)
        if ahead {
            let keep = keep.as_deref().filter(|k| !k.is_empty()).map(PathBuf::from);
            let work = keep.clone().or_else(|| cache.as_ref().map(|c| c.join(MADE)));
            if let Some(work) = work {
                ahead_set(&app, jobs.clone(), work, keep.is_none() && !resume.unwrap_or(false));
            }
        }
        // A panic in the job is told as its failure: the page always hears
        // "finished" and moves on, and what follows here (the Running slot
        // freed, the compressing ahead stopped) still runs. Caught on this
        // thread, which owns everything the end needs; no one joins it
        // (build 19 stayed on "Adding your files" when it ended without a
        // word). The panic itself is in the log, with where (applog.rs)
        let result = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| match job {
                Job::Drive => update_over_drive(&card, size, device, cache.as_deref(), &mut progress, &cancel),
                Job::Games => {
                    let keep = keep.as_deref().filter(|k| !k.is_empty()).map(Path::new);
                    let step = |s: GamesStep| {
                        let _ = app.emit("games-step", s);
                    };
                    // The player's PICO-8 zip read, and PortMaster's file
                    // downloaded (or the one kept), before anything is written,
                    // as Add did them; copied after the games
                    let extras = (|| -> Result<_, String> {
                        if portmaster && !device.spec().ports {
                            return Err("This card's handheld runs no ports, so PortMaster is not offered for it.".into());
                        }
                        let p8 = zip.as_deref().map(pico8::load).transpose()?;
                        let pm = portmaster.then(|| portmaster_file(cache.as_deref(), &mut progress, &cancel)).transpose()?;
                        Ok((p8, pm))
                    })();
                    extras.and_then(|(p8, pm)| {
                    add_games(&card, size, &jobs, &bios, &card_art, &av, keep, cache.as_deref(), &plan, check.unwrap_or(false), resume.unwrap_or(false), &mut progress, &step, &cancel).and_then(|sent| {
                        let _ = app.emit("games-copied", &sent);
                        // Stopped, or the card gone: not finished, nothing to eject
                        if sent.stopped {
                            Err("cancelled".into())
                        } else if sent.card_removed.is_some() {
                            Err("The card was taken out before every game was on it.".into())
                        } else if sent.card_full.is_some() {
                            Err("The card is full: not every game fit on it.".into())
                        } else {
                            Ok(())
                        }
                    })
                    .and_then(|()| {
                        if p8.is_none() && pm.is_none() && migration.is_none() {
                            return Ok(());
                        }
                        let volume = games_volume(&find(&card, size)?)?;
                        let cancelled = || cancel.load(Ordering::Relaxed);
                        // the old card's saves, art, music and the rest, after its games (migcopy.rs)
                        if let Some(m) = &migration {
                            let scratch = cache.clone().unwrap_or_else(std::env::temp_dir);
                            let sent = migcopy::write(&volume, m, &scratch, check.unwrap_or(false),
                                &mut |done, all| progress(writer::Progress::Migrating { done: done as u64, total: all as u64 }),
                                &cancelled)?;
                            log_line!("migration: {} files copied, {} saves kept as backups, {} left as the card had them",
                                      sent.copied, sent.backups, sent.left.len());
                            let _ = app.emit("migration-copied", &sent);
                        }
                        if let Some(p8) = &p8 {
                            pico8::copy_to(&volume, p8, &mut progress, &cancelled)?;
                        }
                        if let Some(file) = &pm {
                            portmaster::copy_to(&volume, file, &mut progress, &cancelled)?;
                        }
                        Ok(())
                    })
                    })
                }
                Job::Write(action) => {
                    // An erase with Add games now, or Update card with games:
                    // PortMaster's file downloaded first, so a failed download
                    // writes nothing; it is copied with the games, after
                    // (Job::Games takes the one kept)
                    let pm_first = matches!(action, install::Action::Fresh | install::Action::Update) && portmaster;
                    let first = if pm_first { portmaster_file(cache.as_deref(), &mut progress, &cancel).map(|_| ()) } else { Ok(()) };
                    first.and_then(|()| write(&card, size, device, action, local, zip, portmaster && !pm_first, r36s_board.as_deref(), &home_off,
                                              verify, cache.as_deref(), app.try_state::<prefetch::Prefetch>().as_deref(), &mut progress, &cancel))
                }
            }))
        .unwrap_or_else(|p| Err(format!("The installer stopped unexpectedly ({}). Its log has the details.", applog::panic_text(&*p))));
        // The write failed or stopped: the games compressed ahead stop too,
        // and what was made is kept for the next try
        if ahead && result.is_err() {
            ahead_abort();
            av_ahead_stop();
        }
        // The card stays in: the finished page's Eject ejects it
        // (eject_card), when the player says so, as Beehive leaves it
        card_written(&app);
        #[cfg(windows)]
        autoplay::HOLD.store(false, Ordering::Relaxed);
        if let Some(r) = app.try_state::<Running>() {
            *r.0.lock().unwrap() = None;
        }
        // The installer's own ._ files on the card, once it's done writing
        // (cardclean.rs, a workaround)
        sweep_card(&card, size);
        let cancelled = matches!(&result, Err(e) if e == "cancelled");
        match &result {
            Ok(()) => log_line!("{action}: done"),
            Err(_) if cancelled => log_line!("{action}: stopped"),
            Err(e) => log_line!("{action}: failed: {e}"),
        }
        let (ok, message) = match result {
            Ok(()) => (true, String::new()),
            Err(e) => (false, e),
        };
        let _ = app.emit("finished", FinishedEvent { ok, cancelled, message });
    });
    Ok(())
}

/// A device's boards, for the page's board choice (cards::Spec's boards, the
/// R36S's from r36s.rs): none for a device whose card is the same on every
/// board, and for an id this installer doesn't know
#[tauri::command]
fn boards(device: String) -> Vec<r36s::Board> {
    cards::Device::from_id(&device).map(|d| d.spec().boards.to_vec()).unwrap_or_default()
}

/// A device's screen panels, for the page's panel choice (cards::Spec's
/// panels, panels.rs): none for a device whose units all have one panel,
/// and for an id this installer doesn't know
#[tauri::command]
fn panels(device: String) -> Vec<panels::Panel> {
    cards::Device::from_id(&device).and_then(|d| d.spec().panels).map(|p| p.rows.to_vec()).unwrap_or_default()
}

/// The board a write puts the lines of in r36s-boot.txt (r36s::into_boot:
/// its panel or clone board, a handheld it names, and its parts or the
/// motor the player ticked): what the page sent, the board's id with
/// r36s::WITH_MOTOR when the motor is ticked (r36s::pick); None for the
/// default with nothing ticked (the card's own panel 4) and for every
/// device with no boards to pick, whatever the page sends. For a device
/// whose panel is picked, the panel's id, whose line goes in its own boot
/// file (panels::into_boot); None for its card's own default
fn board_for(device: cards::Device, board: Option<&str>) -> Result<Option<String>, String> {
    if let Some(p) = device.spec().panels {
        return match board {
            None | Some("") => Ok(None),
            // An update with none picked: the card's own, read from it
            Some(cards::KEEP) => Ok(Some(cards::KEEP.to_string())),
            Some(id) => match p.rows.iter().find(|r| r.id == id) {
                Some(r) => Ok(r.panel.map(|_| id.to_string())),
                None => Err(format!("Unknown {} panel", device.spec().name)),
            },
        };
    }
    let boards = device.spec().boards;
    if boards.is_empty() {
        return Ok(None);
    }
    match board {
        None | Some("") => Ok(None),
        // An update with none picked: the card's own lines, read from it
        Some(keep @ (cards::KEEP | cards::KEEP_MOTOR)) => Ok(Some(keep.to_string())),
        Some(value) => {
            let ours = r36s::pick(value).is_some_and(|(b, _)| boards.iter().any(|o| o.id == b.id));
            if !ours {
                return Err(format!("Unknown {} board", device.spec().name));
            }
            Ok(r36s::writes(value).then(|| value.to_string()))
        }
    }
}

/// The games partition of a card just set up here (Add games now), opened
/// for Add games where this computer doesn't open it itself. Never while a
/// job runs: a card being written has its volumes unmounted for that, and one
/// mounted again keeps the card from being opened to write
#[tauri::command]
async fn open_games(running: State<'_, Running>, card: String) -> Result<(), String> {
    if running.0.lock().unwrap().is_some() {
        return Err("A card is being written.".into());
    }
    tauri::async_runtime::spawn_blocking(move || cards::open_games(&card)).await.map_err(|e| e.to_string())?
}

/// The room for games an erase leaves on a card of `size` bytes for
/// `device` (writer::games_room), from the image the write will take: the
/// player's image file (`image`), the handheld's set to use instead
/// (local_release), or the one downloaded while the player chose. None
/// while there is none of those yet (the page says "about" till then).
/// Each image's answer kept, as reading ZyperOS's files from it takes a
/// moment
#[tauri::command]
async fn games_room(app: AppHandle, device: String, size: u64, image: Option<String>) -> Result<Option<u64>, String> {
    static ROOMS: Mutex<Vec<((PathBuf, u64), u64)>> = Mutex::new(Vec::new());
    let device = cards::Device::from_id(&device).ok_or("Unknown device")?;
    let path = image.filter(|p| !p.is_empty()).map(PathBuf::from)
        .or_else(|| local_release(device))
        .or_else(|| app.state::<prefetch::Prefetch>().ready(device.image()));
    let Some(path) = path else { return Ok(None) };
    let key = (path.clone(), size);
    if let Some(r) = ROOMS.lock().unwrap().iter().find(|(k, _)| *k == key) {
        return Ok(Some(r.1));
    }
    let room = tauri::async_runtime::spawn_blocking(move || -> Result<Option<u64>, String> {
        let open = || -> std::io::Result<Box<dyn std::io::Read + Send>> { image::open(&path) };
        let len = image::size(&path).map_err(|e| format!("Reading {}: {e}", path.display()))?;
        let never = AtomicBool::new(false);
        let seed = seed::read(&open, &mut |_, _| {}, &|| never.load(Ordering::Relaxed))?;
        writer::games_room(&open, len, size, seed.as_ref())
    })
    .await
    .map_err(|e| e.to_string())??;
    if let Some(r) = room {
        ROOMS.lock().unwrap().push((key, r));
    }
    Ok(room)
}

/// The card ejected for taking out: the finished page's Eject, the only
/// eject there is
#[tauri::command]
async fn eject_card(card: String) -> Result<(), String> {
    tauri::async_runtime::spawn_blocking(move || device::eject(&card)).await.map_err(|e| e.to_string())?
}

/// Stops the job at the next chunk; a compressing paused wakes to stop.
#[tauri::command]
fn cancel(running: State<Running>, prefetched: State<prefetch::Prefetch>) {
    if let Some(c) = running.0.lock().unwrap().as_ref() {
        // Under the pause's lock, so a pause about to wait sees it
        let _held = PAUSED.lock().unwrap();
        c.store(true, Ordering::Relaxed);
        RESUME.notify_all();
    }
    // a write waiting for the download begun while the player chose
    prefetched.wake();
    prefetch::PORTMASTER.wake();
}

/// The handheld picked: its ZyperOS image downloaded and checked from now
/// on, while the player chooses the rest (prefetch.rs), told to the page as
/// "prefetch". None with an image of the handheld's set to use instead
/// (local_release): the write takes that
#[tauri::command]
fn prefetch(app: AppHandle, device: String) -> Result<(), String> {
    let device = cards::Device::from_id(&device).ok_or("Unknown device")?;
    if local_release(device).is_some() {
        return Ok(());
    }
    let image = device.image();
    let cache = app.path().app_cache_dir().ok();
    let a = app.clone();
    app.state::<prefetch::Prefetch>().start(
        image,
        || private_dir(cache.as_deref()),
        Box::new(move |dir, version, progress, cancelled| {
            let latest = release::latest()?;
            let asset = latest.asset(image)?;
            version(latest.version());
            release::download(&latest, asset, dir, &mut |p| {
                if let writer::Progress::Downloading { done, total } = p {
                    progress(done, total);
                }
            }, cancelled)
        }),
        std::sync::Arc::new(move |s| {
            if s.ready {
                log_line!("prefetch: ZyperOS {} for the {} is ready, {} bytes", s.version, s.image, s.total);
            } else if let Some(e) = &s.error {
                log_line!("prefetch: stopped: {e}");
            }
            let _ = a.emit("prefetch", s);
        }),
    )
}

/// PortMaster selected: its full installer downloaded into the cache folder
/// from now on (prefetch::PORTMASTER), told to the page as "pm-prefetch"
#[tauri::command]
async fn pm_prefetch(app: AppHandle) -> Result<(), String> {
    let cache = app.path().app_cache_dir().map_err(|_| "This computer has no folder for the installer's own files.".to_string())?;
    let a = app.clone();
    tauri::async_runtime::spawn_blocking(move || {
        prefetch::PORTMASTER.start(
            Box::new(move |version, progress, cancelled| {
                let release = portmaster::latest()?;
                version(&release.version);
                portmaster::fetch(&release, &cache, &mut |p| {
                    if let writer::Progress::PortMaster { done, total } = p {
                        progress(done, total);
                    }
                }, cancelled).map(|_| ())
            }),
            std::sync::Arc::new(move |s| {
                let _ = a.emit("pm-prefetch", s);
            }),
        )
    })
    .await
    .map_err(|e| e.to_string())
}

/// PortMaster deselected: its download stops, what came kept
#[tauri::command]
fn pm_prefetch_stop() {
    prefetch::PORTMASTER.stop();
}

/// An image file chosen instead, or the release left: the download stops,
/// and its folder goes
#[tauri::command]
fn prefetch_stop(prefetched: State<prefetch::Prefetch>) {
    prefetched.stop();
}

/// Add games' compressing and copying, and New Install's write where it is
/// done here (install.rs, write_here), paused (the page's Pause) or going
/// on: each stops at its next pause point
static PAUSED: Mutex<bool> = Mutex::new(false);
static RESUME: std::sync::Condvar = std::sync::Condvar::new();

#[tauri::command]
fn pause_compressing(paused: bool) {
    *PAUSED.lock().unwrap() = paused;
    RESUME.notify_all();
}

/// Waits here while compressing is paused, until it goes on or is stopped
fn pause_point(cancel: &AtomicBool) {
    let mut paused = PAUSED.lock().unwrap();
    while *paused && !cancel.load(Ordering::Relaxed) {
        paused = RESUME.wait(paused).unwrap();
    }
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.get(1).map(String::as_str) == Some("--write") {
        std::process::exit(install::helper(&args[2..]));
    }
    // The cards the window would offer, as JSON, and nothing else: reads
    // only. For checking on a new system (and in CI) that no fixed or system
    // disk is ever listed.
    if args.get(1).map(String::as_str) == Some("--list") {
        println!("{}", serde_json::to_string_pretty(&cards::list()).unwrap_or_default());
        return;
    }
    // Every panic in the log, with where it happened (applog.rs)
    applog::hook_panics();
    // Read now: an update on Windows renames this exe before it restarts
    let exe = std::env::current_exe().unwrap_or_default();
    #[cfg(windows)]
    selfupdate::remove_kept_aside(&exe);
    // Beehive compresses on rayon's shared threads: each one background
    // work for its life (Background), the window first. Made before any
    // compressing asks for them. Two of the computer's cores are left out
    // of them (the maintainer's choice), so the window, its scenes, the
    // music and the copy keep cores of their own however long it runs
    let cores = std::thread::available_parallelism().map_or(1, |n| n.get());
    if let Err(e) = rayon::ThreadPoolBuilder::new()
        .num_threads(cores.saturating_sub(2).max(1))
        .start_handler(|_| std::mem::forget(Background::now()))
        .build_global()
    {
        log_line!("compressing threads: {e}");
    }
    let builder = tauri::Builder::default().plugin(tauri_plugin_dialog::init());
    #[cfg(any(target_os = "macos", windows))]
    let builder = builder.plugin(tauri_plugin_updater::Builder::new().build());
    builder
        .manage(Running::default())
        .manage(BackupStop::default())
        .manage(prefetch::Prefetch::default())
        .manage(Games::default())
        .manage(CardFiles::default())
        .manage(Streams::default())
        .manage(selfupdate::Pending::new(exe))
        .setup(|_app| {
            // The log, in the app's log folder: the lines said so far, then
            // the rest of the run (applog.rs)
            match _app.path().app_log_dir() {
                Ok(dir) => if let Err(e) = applog::open(&dir) { log_line!("the log: {e}") },
                Err(e) => log_line!("the log: no log folder: {e}"),
            }
            // what installers that stopped short left in the cache
            if let Ok(cache) = _app.path().app_cache_dir() {
                shareindex::open(cache.join("shares"));
                kept::open(&cache.join("looked.jsonl"));
                std::thread::spawn(move || clear_left_downloads(&cache));
            }
            #[cfg(windows)]
            if let Some(Ok(hwnd)) = _app.get_webview_window("main").map(|w| w.hwnd()) {
                autoplay::watch(hwnd.0 as isize);
            }
            #[cfg(all(debug_assertions, any(target_os = "macos", windows)))]
            if let Some(log) = std::env::var_os("ZYPEROS_INSTALLER_SELFUPDATE_TEST") {
                tauri::async_runtime::spawn(selfupdate_test(_app.handle().clone(), log.into()));
            }
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![test_build, import_detect, import_detect_in, import_card_parts, import_card_games, import_card_av, import_plan, import_backup, import_backup_pick, import_backup_stop, import_art_shares, media_shares, import_backup_delete, import_backup_parent, import_pick_folder, card_add_save, card_add_state, card_restore_save, card_state_picture, picked_picture, pick_save_file, pick_state_files, list_cards, latest_zyperos, installer_update, download_update,
                                                 restart_to_update, open_installer_releases, log_path, show_log, log_page, music_there, check_image, pick_image, pick_bios, find_bios, add_bios, card_bios_delete, bios_info, card_usage, index_card, session::session_load, session::session_save, session::session_clear, games_room, measure_game, pm_prefetch, pm_prefetch_stop, session::made_kept, session::made_clear, pause_compressing, compress_ahead, track_open, track_read, track_close, cover_bytes, handheld_screen, compress_ahead_av, pick_av, scan_audio, card_audio, card_audio_delete, audio_bytes, video_encoder, open_games, eject_card, card_av_files, card_apply_changes, card_make_m3u, m3u_plan,
                                                 check_pico8, pick_pico8, portmaster_latest, boards, panels, start,
                                                 cancel, prefetch, prefetch_stop, handheld_release, pick_games, scan_games, card_games, art_fetch, art_kept, art_forget, pick_art_file, card_art_put, card_art_remove, pick_video_file, card_video_put, card_video_remove, card_game_info, card_media, card_badge, game_sha1, game_tracks, game_check, show_game, scan_media, scan_details, card_delete, card_rename, card_title, card_set, card_details, backup_folder, pick_backup_folder, card_backup, card_backup_stop, show_backup, game_parts, game_save_music, card_compress_offer, card_compress, card_compress_stop, pick_replace_file, card_replace_preview, card_replace, card_replace_stop, pick_missing_file, card_add_missing, scummvm_info, card_scummvm, card_scummvm_save, stop_scan,
            tags::tags_read, tags::tags_cover, tags::tags_write, soundfix::video_sound_check, soundfix::video_sound_fix, soundfix::card_sound_check, soundfix::card_sound_fix,
            games_check,
                                                 game_on_card,
                                                 tmdb::tmdb_search, tmdb::tmdb_details, tmdb::tmdb_season,
                                                 tmdb::tmdb_poster, albumart::album_art_find, albumart::album_art_get, lookup::lookup_picture, lookup::video_allow, lookup::show_av, lookup::pick_cover_file])
        .build(tauri::generate_context!())
        .expect("ZyperOS Installer could not start")
        .run(|app, event| {
            // Quitting: the image downloaded while the player chose goes too
            if let tauri::RunEvent::Exit = event {
                app.state::<prefetch::Prefetch>().quit();
            }
        });
}

#[cfg(test)]
mod left_downloads_tests {
    use super::*;

    #[test]
    fn only_a_quit_installers_downloads_go() {
        let cache = std::env::temp_dir().join(format!("zyperos-left-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&cache);
        let dir = cache.join("downloads");
        std::fs::create_dir_all(&dir).unwrap();
        // one running (its lock held), one that quit (its lock free), one
        // from before the lock, and someone else's folder
        let running = dir.join("zyperos-installer-11-00aa");
        let quit = dir.join("zyperos-installer-22-00bb");
        let old = dir.join("zyperos-installer-33-00cc");
        let other = dir.join("something-else");
        for d in [&running, &quit, &old, &other] {
            std::fs::create_dir_all(d.join("x")).unwrap();
            std::fs::write(d.join("x/image.img.xz"), b"part").unwrap();
        }
        let held = std::fs::File::create(downloads_lock(&dir, 11)).unwrap();
        held.lock().unwrap();
        std::fs::File::create(downloads_lock(&dir, 22)).unwrap();
        clear_left_downloads(&cache);
        assert!(running.exists() && downloads_lock(&dir, 11).exists(), "a running installer's stays");
        assert!(!quit.exists() && !downloads_lock(&dir, 22).exists(), "a quit installer's goes");
        assert!(!old.exists(), "one from before the lock goes");
        assert!(other.exists(), "nothing else is touched");
        assert!(downloads_lock(&dir, std::process::id()).exists(), "this one's lock is taken");
        drop(held);
        std::fs::remove_dir_all(&cache).unwrap();
    }
}

#[cfg(test)]
mod tests {
    use super::cards::dev;

    /// Add games as the page runs it, on a real card (all it has may be
    /// written over): compressing and copying at once, the copy not read
    /// back unless SEND_CHECK=1. Each queue's start and end said, to show
    /// they overlap:
    ///   SEND_FROM=<folder>[=same]:... SEND_EACH=3 SEND_WORK=<empty folder> SEND_TO=/Volumes/<card>
    ///   cargo test --release tests::a_real_add_games -- --ignored --nocapture
    #[test]
    #[ignore]
    fn a_real_add_games() {
        use std::path::PathBuf;
        use std::sync::atomic::AtomicBool;
        use std::sync::Mutex;
        use std::time::Instant;
        let var = |k: &str| std::env::var(k).unwrap_or_else(|_| panic!("{k}"));
        let to = var("SEND_TO");
        let card = super::cards::list().into_iter().find(|c| c.volume.as_deref() == Some(to.as_str())).expect("the card in SEND_TO");
        let jobs = super::games::speed_jobs(&var("SEND_FROM"), var("SEND_EACH").parse().unwrap(), false);
        let plan = super::MediaPlan { lists: Vec::new(), games_in: Vec::new(), want: Default::default() };
        let check = std::env::var("SEND_CHECK").is_ok_and(|v| v == "1");
        let t = Instant::now();
        let at = |what: &str| println!("{:7.1} s  {what}", t.elapsed().as_secs_f64());
        let first: Mutex<std::collections::HashMap<&'static str, f64>> = Default::default();
        let mut progress = |p: super::writer::Progress| {
            let phase = match p {
                super::writer::Progress::GameMake { .. } => "compressing",
                super::writer::Progress::GameCopy { .. } => "copying",
                _ => return,
            };
            first.lock().unwrap().entry(phase).or_insert_with(|| t.elapsed().as_secs_f64());
        };
        let step = |s: super::GamesStep| match s.stage {
            "make" | "send" | "wait" | "sized" => at(&format!("{} {}", s.stage, s.name)),
            _ => {}
        };
        let cancel = AtomicBool::new(false);
        let work = PathBuf::from(var("SEND_WORK"));
        let sent = super::add_games(&card.id, card.size_bytes, &jobs, &[], &[], &[], Some(&work), None, &plan, check, false, &mut progress, &step, &cancel).unwrap();
        at(&format!("done: {} copied, {} made, {} failed {:?}, {} MB on the card, card full {:?}",
                    sent.copied, sent.made, sent.failed.len(), sent.failed, sent.bytes / 1_000_000, sent.card_full));
        println!("first progress: {:?}", first.lock().unwrap());
    }

    /// A local image's device is offered beside the release's, in the page's
    /// order: a Brick image to try is offered when the release has the Pixel
    /// 2 only
    #[test]
    fn offers_a_local_images_device_too() {
        use super::with_local;
        assert_eq!(with_local(&[dev("pixel2")], &[]), vec![dev("pixel2")]);
        assert_eq!(with_local(&[dev("pixel2")], &[dev("brick")]), vec![dev("pixel2"), dev("brick")]);
        assert_eq!(with_local(&[], &[dev("brick")]), vec![dev("brick")], "GitHub not answering");
        assert_eq!(with_local(&[dev("brick"), dev("pixel2")], &[dev("pixel2")]), vec![dev("pixel2"), dev("brick")]);
    }

    /// Only the R36S gets a board, and only one it knows
    #[test]
    fn only_the_r36s_gets_a_board() {
        use super::board_for;
        let some = |v: &str| Ok(Some(v.to_string()));
        assert_eq!(board_for(dev("r36s"), Some("v22")), some("v22"));
        assert_eq!(board_for(dev("r36s"), Some("v12-panel0")), some("v12-panel0"));
        assert_eq!(board_for(dev("r36s"), Some("v2p1")), some("v2p1"), "a clone board");
        assert_eq!(board_for(dev("r36s"), Some("hl-r36h-v21")), some("hl-r36h-v21"), "the R36H's");
        assert_eq!(board_for(dev("r36s"), Some("not-sure")), Ok(None), "the card's own default");
        assert_eq!(board_for(dev("r36s"), None), Ok(None));
        // The motor ticked: on a genuine board, and on Not sure, whose card
        // then gets the motor's line alone; never on a clone board, the
        // RGB20S, the R36XX or the R36H
        assert_eq!(board_for(dev("r36s"), Some("v22+motor")), some("v22+motor"));
        assert_eq!(board_for(dev("r36s"), Some("not-sure+motor")), some("not-sure+motor"));
        for no in ["v2p1+motor", "rgb20s+motor", "r36xx-v21+motor", "hl-r36h-v21+motor", "v22+motor+motor"] {
            assert!(board_for(dev("r36s"), Some(no)).is_err(), "{no}");
        }
        assert!(board_for(dev("r36s"), Some("panel-9")).is_err());
        for d in [dev("pixel2"), dev("brick"), dev("smartpro"), dev("smartpros")] {
            assert_eq!(board_for(d, Some("v22")), Ok(None), "{d:?}");
            assert_eq!(board_for(d, Some("v22+motor")), Ok(None), "{d:?}");
            assert_eq!(board_for(d, None), Ok(None), "{d:?}");
        }
    }

    /// The G350 and the RG35XX SP get their own panels only: the card's own
    /// default writes nothing, another panel its id
    #[test]
    fn the_g350_and_the_sp_get_their_panel() {
        use super::board_for;
        let some = |v: &str| Ok(Some(v.to_string()));
        assert_eq!(board_for(dev("g350"), Some("g350-panel1")), some("g350-panel1"));
        assert_eq!(board_for(dev("g350"), Some("g350-panel0")), Ok(None));
        assert_eq!(board_for(dev("g350"), None), Ok(None));
        assert_eq!(board_for(dev("rg35xxsp"), Some("rg35xxsp-v2")), some("rg35xxsp-v2"));
        assert_eq!(board_for(dev("rg35xxsp"), Some("rg35xxsp-plus")), Ok(None));
        assert_eq!(board_for(dev("g350"), Some("keep")), some("keep"), "an update keeps the card's");
        assert_eq!(board_for(dev("r36s"), Some("keep")), some("keep"), "the R36S's board lines too");
        assert_eq!(board_for(dev("pixel2"), Some("keep")), Ok(None), "nothing to keep on the Pixel 2");
        for (d, no) in [("g350", "rg35xxsp-v2"), ("rg35xxsp", "g350-panel1"), ("g350", "v22"), ("rg35xxsp", "not-sure")] {
            assert!(board_for(dev(d), Some(no)).is_err(), "{d} {no}");
        }
        assert!(board_for(dev("r36s"), Some("g350-panel1")).is_err(), "never on the R36S");
        assert_eq!(super::panels("g350".into()).len(), 2);
        assert!(super::panels("r36s".into()).is_empty());
    }

    #[test]
    fn a_download_folder_is_new_and_private() {
        let a = super::private_dir(None).unwrap();
        let b = super::private_dir(None).unwrap();
        assert_ne!(a, b, "a name of its own each time");
        #[cfg(unix)]
        {
            use std::os::unix::fs::PermissionsExt;
            assert_eq!(std::fs::metadata(&a).unwrap().permissions().mode() & 0o777, 0o700);
        }
        std::fs::remove_dir(&a).unwrap();
        std::fs::remove_dir(&b).unwrap();
    }

    /// The download goes into the app's cache folder, on the disk, never the
    /// temporary folder when there is a cache: Linux's /tmp is often memory
    /// with a quota, which a download outgrew (1.1.2-rc.2)
    #[test]
    fn a_download_goes_into_the_apps_cache() {
        let cache = std::env::temp_dir().join(format!("zyperos-installer-cache-test-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&cache);
        let a = super::private_dir(Some(&cache)).unwrap();
        let b = super::private_dir(Some(&cache)).unwrap();
        assert_eq!(a.parent(), Some(cache.join("downloads").as_path()), "in the cache, not {}", a.display());
        assert_ne!(a, b, "a name of its own each time");
        #[cfg(unix)]
        {
            use std::os::unix::fs::PermissionsExt;
            assert_eq!(std::fs::metadata(&a).unwrap().permissions().mode() & 0o777, 0o700);
        }
        std::fs::remove_dir_all(&cache).unwrap();
    }
}
