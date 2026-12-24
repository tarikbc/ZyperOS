//! The player's Add games session, kept as they go so a quit or a crash
//! loses nothing: what the page chose (its handheld, its card, the folders,
//! the games selected, the BIOS picks, the compress and send choices) and
//! whether a send of it was left unfinished. The page writes it whole, as
//! its own JSON; this keeps it in `session.json` in the installer's
//! settings folder, written beside and renamed over, so a crash mid-write
//! leaves the last whole one. Read at launch for Resume, gone on Start
//! fresh with the compressed games the cache still holds.

use std::path::PathBuf;
use tauri::{AppHandle, Manager};

fn file(app: &AppHandle) -> Result<PathBuf, String> {
    app.path().app_config_dir().map(|d| d.join("session.json")).map_err(|e| format!("No settings folder: {e}"))
}

/// The session as the page saved it last, if there is one
#[tauri::command]
pub fn session_load(app: AppHandle) -> Result<Option<String>, String> {
    let path = file(&app)?;
    match std::fs::read_to_string(&path) {
        Ok(text) => Ok(Some(text)),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(None),
        Err(e) => Err(format!("Reading {}: {e}", path.display())),
    }
}

/// The session kept, whole: written beside and renamed over the last
#[tauri::command]
pub fn session_save(app: AppHandle, text: String) -> Result<(), String> {
    let path = file(&app)?;
    if let Some(d) = path.parent() {
        std::fs::create_dir_all(d).map_err(|e| format!("Making {}: {e}", d.display()))?;
    }
    let part = path.with_extension("json.part");
    std::fs::write(&part, text).map_err(|e| format!("Writing {}: {e}", part.display()))?;
    std::fs::rename(&part, &path).map_err(|e| format!("Keeping {}: {e}", path.display()))
}

/// Start fresh: the session gone, and with `made` the games compressed
/// into the cache for it (never a folder the player chose to keep them in)
#[tauri::command]
pub fn session_clear(app: AppHandle, made: bool) -> Result<(), String> {
    let path = file(&app)?;
    match std::fs::remove_file(&path) {
        Ok(()) => {}
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
        Err(e) => return Err(format!("Removing {}: {e}", path.display())),
    }
    if made {
        made_clear(app)?;
    }
    Ok(())
}

/// The games compressed into the cache and kept for a resume: how much
/// room they take (0 with none). Shown where the last session is offered,
/// with a way to delete them
#[tauri::command]
pub fn made_kept(app: AppHandle) -> Result<u64, String> {
    bytes(&crate::made_cache(&app)?)
}

/// Those games deleted, the session kept: a resume compresses them again
#[tauri::command]
pub fn made_clear(app: AppHandle) -> Result<(), String> {
    let work = crate::made_cache(&app)?;
    match std::fs::remove_dir_all(&work) {
        Ok(()) => Ok(()),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(()),
        Err(e) => Err(format!("Removing {}: {e}", work.display())),
    }
}

/// A folder's files' sizes, all the way down; a missing folder has none
fn bytes(dir: &std::path::Path) -> Result<u64, String> {
    let entries = match std::fs::read_dir(dir) {
        Ok(e) => e,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(0),
        Err(e) => return Err(format!("Reading {}: {e}", dir.display())),
    };
    let mut n = 0;
    for entry in entries {
        let entry = entry.map_err(|e| format!("Reading {}: {e}", dir.display()))?;
        let kind = entry.file_type().map_err(|e| format!("Reading {}: {e}", entry.path().display()))?;
        if kind.is_dir() {
            n += bytes(&entry.path())?;
        } else if kind.is_file() {
            n += entry.metadata().map_err(|e| format!("Reading {}: {e}", entry.path().display()))?.len();
        }
    }
    Ok(n)
}

#[cfg(test)]
mod tests {
    use super::bytes;

    #[test]
    fn a_folders_size_counts_its_folders_and_none_is_nothing() {
        let dir = std::env::temp_dir().join(format!("zyperos-kept-{}", std::process::id()));
        assert_eq!(bytes(&dir).unwrap(), 0);
        std::fs::create_dir_all(dir.join("snes")).unwrap();
        std::fs::write(dir.join("a.chd"), vec![0u8; 300]).unwrap();
        std::fs::write(dir.join("snes").join("b.hive"), vec![0u8; 45]).unwrap();
        assert_eq!(bytes(&dir).unwrap(), 345);
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
