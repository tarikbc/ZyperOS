//! Each file chooser's last folder, kept between runs, as Beehive keeps its
//! own: the games' chooser opens where games were last chosen, the BIOS
//! panel's where BIOS files were, and so on, never where another section's
//! chooser was last. One small file in the installer's settings folder,
//! `pickers.json`: { section: folder }.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use tauri::{AppHandle, Manager};
use tauri_plugin_dialog::FileDialogBuilder;

/// The sections, each with a folder of its own
pub const GAMES: &str = "games";
pub const BIOS: &str = "bios";
pub const IMAGE: &str = "image";
pub const PICO8: &str = "pico8";
pub const BACKUP: &str = "backup";
pub const BACKUP_TO: &str = "backup-to";
pub const REPLACE: &str = "replace";
pub const MISSING: &str = "missing";
pub const ART: &str = "art";
pub const VIDEO: &str = "video";
pub const AV_MUSIC: &str = "av-music";
pub const AV_MENU: &str = "av-menu";
pub const AV_BOOKS: &str = "av-books";
pub const AV_VIDEOS: &str = "av-videos";
pub const SAVES: &str = "saves";

fn file(app: &AppHandle) -> Option<PathBuf> {
    match app.path().app_config_dir() {
        Ok(d) => Some(d.join("pickers.json")),
        Err(e) => {
            log_line!("pickers: no settings folder: {e}");
            None
        }
    }
}

fn all(app: &AppHandle) -> BTreeMap<String, String> {
    let Some(path) = file(app) else { return BTreeMap::new() };
    match std::fs::read(&path) {
        Ok(bytes) => serde_json::from_slice(&bytes).unwrap_or_else(|e| {
            log_line!("pickers: {} unreadable, started afresh: {e}", path.display());
            BTreeMap::new()
        }),
        // none kept yet
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => BTreeMap::new(),
        Err(e) => {
            log_line!("pickers: reading {}: {e}", path.display());
            BTreeMap::new()
        }
    }
}

/// `dialog` opening in `section`'s last folder, when it is still there
/// The folder last chosen for `section`, while it is there
pub fn last(app: &AppHandle, section: &str) -> Option<PathBuf> {
    all(app).remove(section).map(PathBuf::from).filter(|p| p.is_dir())
}

pub fn start(app: &AppHandle, section: &str, dialog: FileDialogBuilder<tauri::Wry>) -> FileDialogBuilder<tauri::Wry> {
    match all(app).remove(section).map(PathBuf::from).filter(|p| p.is_dir()) {
        Some(dir) => dialog.set_directory(dir),
        None => dialog,
    }
}

/// `folder` kept as `section`'s last. A failure to keep it is said in the
/// log: the chooser then opens where the system puts it
pub fn keep(app: &AppHandle, section: &str, folder: &Path) {
    let Some(path) = file(app) else { return };
    let mut map = all(app);
    map.insert(section.to_string(), folder.to_string_lossy().into_owned());
    let written = path
        .parent()
        .map_or(Ok(()), std::fs::create_dir_all)
        .and_then(|()| std::fs::write(&path, serde_json::to_vec_pretty(&map).expect("a map of strings")));
    if let Err(e) = written {
        log_line!("pickers: keeping {}: {e}", path.display());
    }
}

/// The folder to open next time after `picked`: a file's folder; a folder
/// read from, the one it is in, so it is there to choose again beside its
/// neighbours
pub fn around(picked: &Path) -> Option<&Path> {
    picked.parent()
}
