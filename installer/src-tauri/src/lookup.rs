//! What the online lookups share (tmdb.rs, albumart.rs): one HTTP agent
//! that names the installer, and the download of a picture into the app's
//! own cache folder.

use std::io::Write;
use std::path::{Path, PathBuf};
use std::time::Duration;

/// How the installer names itself to the lookup services. MusicBrainz asks
/// for an application name, version and a contact URL, and no more
/// (https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting)
pub const USER_AGENT: &str =
    concat!("ZyperOS-Installer/", env!("CARGO_PKG_VERSION"), " ( https://github.com/tarikbc/ZyperOS )");

/// The agent for the lookups: release.rs's connect timeout, and the whole
/// answer bounded too, as each is one small JSON or one picture that the
/// person waits on
pub fn agent() -> ureq::Agent {
    ureq::Agent::config_builder()
        .user_agent(USER_AGENT)
        .timeout_connect(Some(Duration::from_secs(15)))
        .timeout_global(Some(Duration::from_secs(60)))
        .build()
        .into()
}

/// A picture's kind from its first bytes: the extension it is saved with
pub fn image_kind(bytes: &[u8]) -> Option<&'static str> {
    if bytes.starts_with(&[0xFF, 0xD8, 0xFF]) {
        Some("jpg")
    } else if bytes.starts_with(b"\x89PNG\r\n\x1a\n") {
        Some("png")
    } else {
        None
    }
}

/// A file name for a picture's URL in the cache: its host and path, with
/// anything but letters, digits, '-' and '.' made '_', so each URL has a name
/// of its own and nothing leaves the folder
pub fn cache_name(url: &str) -> String {
    let rest = url.split_once("://").map_or(url, |(_, r)| r);
    let rest = rest.split(['?', '#']).next().unwrap_or(rest);
    let name: String = rest
        .chars()
        .map(|c| if c.is_ascii_alphanumeric() || c == '-' || c == '.' { c } else { '_' })
        .collect();
    // no extension of its own: the picture's kind gives it on saving
    match name.rsplit_once('.') {
        Some((stem, ext)) if matches!(ext, "jpg" | "jpeg" | "png") => stem.to_string(),
        _ => name,
    }
}

/// Downloads the picture at `url` to `dest`, or, with no `dest`, to the
/// cache folder `cache` under its cache_name. A picture already in the cache
/// is not downloaded again. Says `service` in its errors ("TMDB")
pub fn save_image(
    url: &str,
    cache: &Path,
    dest: Option<&Path>,
    service: &str,
    status: &dyn Fn(u16) -> String,
) -> Result<PathBuf, String> {
    if dest.is_none() {
        let stem = cache.join(cache_name(url));
        for ext in ["jpg", "png"] {
            let path = stem.with_extension(ext);
            if path.is_file() {
                return Ok(path);
            }
        }
    }
    let mut response = agent().get(url).call().map_err(|e| match e {
        ureq::Error::StatusCode(code) => status(code),
        e => format!("Could not reach {service}: {e}"),
    })?;
    let bytes = response
        .body_mut()
        .read_to_vec()
        .map_err(|e| format!("Downloading the picture from {service}: {e}"))?;
    let ext = image_kind(&bytes).ok_or_else(|| format!("{service} sent something that is not a picture."))?;
    let path = match dest {
        Some(d) => d.to_path_buf(),
        None => cache.join(cache_name(url)).with_extension(ext),
    };
    let dir = path.parent().ok_or_else(|| format!("{} has no folder.", path.display()))?;
    std::fs::create_dir_all(dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    // written beside it and renamed, so a picture in the cache is whole
    let part = path.with_extension(format!("{ext}.part"));
    let written = (|| {
        let mut file = std::fs::File::create(&part)?;
        file.write_all(&bytes)?;
        file.sync_all()?;
        std::fs::rename(&part, &path)
    })();
    if let Err(e) = written {
        // the half-written file is removed; the error said is the write's
        let _ = std::fs::remove_file(&part);
        return Err(format!("Saving {}: {e}", path.display()));
    }
    Ok(path)
}

/// One line of text: runs of spaces and line breaks made one space
pub fn one_line(text: &str) -> String {
    text.split_whitespace().collect::<Vec<_>>().join(" ")
}

/// The year at the front of a date ("2016-11-10", "2008"), if it has one
pub fn year_of(date: &str) -> Option<u32> {
    date.get(..4).and_then(|y| y.parse().ok()).filter(|&y| y > 0)
}

/// A name compared loosely: lower case, letters and digits only, "&" as "and"
pub fn loose(text: &str) -> String {
    text.to_lowercase()
        .replace('&', " and ")
        .chars()
        .filter(|c| c.is_alphanumeric())
        .collect()
}

/// The cache folder the pictures go to: the app's own
pub fn cache(app: &tauri::AppHandle) -> Result<PathBuf, String> {
    use tauri::Manager;
    app.path().app_cache_dir().map(|d| d.join("lookups")).map_err(|e| format!("No cache folder: {e}"))
}

pub async fn blocking<T: Send + 'static>(f: impl FnOnce() -> Result<T, String> + Send + 'static) -> Result<T, String> {
    tauri::async_runtime::spawn_blocking(f).await.map_err(|e| e.to_string())?
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_a_cached_picture_by_its_url() {
        assert_eq!(
            cache_name("https://image.tmdb.org/t/p/w342/pEzNVQfdzYDzVK0XqxERIw2x2se.jpg"),
            "image.tmdb.org_t_p_w342_pEzNVQfdzYDzVK0XqxERIw2x2se"
        );
        assert_eq!(
            cache_name("https://coverartarchive.org/release/e1e5386a-5616-460b-bb79-0d366537b7fb/front-500"),
            "coverartarchive.org_release_e1e5386a-5616-460b-bb79-0d366537b7fb_front-500"
        );
        assert_eq!(
            cache_name("https://covers.openlibrary.org/b/id/11481354-L.jpg?default=false"),
            "covers.openlibrary.org_b_id_11481354-L"
        );
        assert!(!cache_name("https://x/../../etc/passwd").contains('/'));
    }

    #[test]
    fn knows_a_picture_by_its_first_bytes() {
        assert_eq!(image_kind(&[0xFF, 0xD8, 0xFF, 0xE0]), Some("jpg"));
        assert_eq!(image_kind(b"\x89PNG\r\n\x1a\nrest"), Some("png"));
        assert_eq!(image_kind(b"GIF89a"), None);
        assert_eq!(image_kind(b"<html>"), None);
    }

    #[test]
    fn reads_years_and_lines() {
        assert_eq!(year_of("2016-11-10"), Some(2016));
        assert_eq!(year_of("2008"), Some(2008));
        assert_eq!(year_of(""), None);
        assert_eq!(one_line(" a\n\nb   c "), "a b c");
        assert_eq!(loose("Simon & Garfunkel"), loose("simon and garfunkel"));
    }
}

/// A picture downloaded to the cache, read for the page to show (its
/// pictures are data: URLs only, tauri.conf.json's img-src). Only files in
/// the cache folder, by the name save_image gave them
#[tauri::command]
pub async fn lookup_picture(app: tauri::AppHandle, path: String) -> Result<tauri::ipc::Response, String> {
    let dir = cache(&app)?;
    blocking(move || {
        let p = PathBuf::from(&path);
        let inside = p.parent().is_some_and(|d| d == dir) && p.file_name().is_some_and(|n| !n.to_string_lossy().starts_with('.'));
        if !inside {
            return Err("That picture is not one the installer downloaded.".to_string());
        }
        let bytes = std::fs::read(&p).map_err(|e| format!("Reading the picture: {e}"))?;
        image_kind(&bytes).ok_or("That file is not a picture.")?;
        Ok(tauri::ipc::Response::new(bytes))
    })
    .await
}

/// A video on the computer or the card, let through the asset protocol for
/// the info pane to stream (a film is too big to read whole, as audio_bytes
/// does a song). Only that file, and only a video
#[tauri::command]
pub fn video_allow(app: tauri::AppHandle, path: String) -> Result<(), String> {
    use tauri::Manager;
    let p = PathBuf::from(&path);
    let ext = p.extension().map(|e| e.to_string_lossy().to_lowercase()).unwrap_or_default();
    if crate::audio::av_of(&ext) != Some(true) || !p.is_file() {
        return Err("That is not a video.".to_string());
    }
    app.asset_protocol_scope().allow_file(&p).map_err(|e| format!("Opening the video: {e}"))
}

/// An audio or video file, or the folder it's in, shown in the computer's
/// file manager, selected (as show_game does a game's)
#[tauri::command]
pub fn show_av(path: String) -> Result<(), String> {
    let p = PathBuf::from(&path);
    let ext = p.extension().map(|e| e.to_string_lossy().to_lowercase()).unwrap_or_default();
    if !(p.is_dir() || (p.is_file() && crate::audio::av_of(&ext).is_some())) {
        return Err("That file is not there anymore.".to_string());
    }
    #[cfg(target_os = "macos")]
    let r = std::process::Command::new("open").arg("-R").arg(&p).spawn();
    #[cfg(windows)]
    let r = std::process::Command::new("explorer").arg(format!("/select,{}", p.display())).spawn();
    #[cfg(target_os = "linux")]
    let r = std::process::Command::new("xdg-open").arg(p.parent().unwrap_or(&p)).spawn();
    r.map(|_| ()).map_err(|e| e.to_string())
}

/// A picture chosen on the computer for an album's or book's cover: its path
/// (put in the copy's tags at the copy) and a data: URL to show it
#[derive(serde::Serialize)]
pub struct CoverPick {
    pub path: String,
    pub data: String,
}

#[tauri::command]
pub async fn pick_cover_file(app: tauri::AppHandle) -> Result<Option<CoverPick>, String> {
    use tauri_plugin_dialog::DialogExt;
    blocking(move || {
        let picked = crate::pickers::start(&app, crate::pickers::ART, app.dialog().file().set_title("Choose the cover").add_filter("Pictures", &["png", "jpg", "jpeg"])).blocking_pick_file();
        let Some(p) = picked.map(|p| p.into_path().map_err(|e| format!("Opening that: {e}"))).transpose()? else { return Ok(None) };
        if let Some(d) = p.parent() {
            crate::pickers::keep(&app, crate::pickers::ART, d);
        }
        let bytes = std::fs::read(&p).map_err(|e| format!("Reading the picture: {e}"))?;
        let kind = image_kind(&bytes).ok_or("That file is not a picture.")?;
        let mime = if kind == "png" { "image/png" } else { "image/jpeg" };
        Ok(Some(CoverPick { path: p.to_string_lossy().into_owned(), data: format!("data:{mime};base64,{}", crate::audioconv::base64(&bytes)) }))
    })
    .await
}
