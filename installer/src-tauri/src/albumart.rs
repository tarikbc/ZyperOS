//! Album art for music and audiobooks: an album's releases from MusicBrainz
//! with each one's front cover at 500 px from the Cover Art Archive, and a
//! book's covers from Open Library. Every release or book with a cover is a
//! candidate: more than one, and the person picks.

use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::{Duration, Instant};

use crate::lookup::{self, loose};

const MUSICBRAINZ: &str = "https://musicbrainz.org/ws/2";
const COVER_ART: &str = "https://coverartarchive.org/";
const OPEN_LIBRARY: &str = "https://openlibrary.org";
const COVERS: &str = "https://covers.openlibrary.org/";

/// A cover to choose
#[derive(Serialize, Debug, Clone, PartialEq)]
pub struct Candidate {
    /// The MusicBrainz release's id, or the Open Library work's ("OL893414W")
    pub id: String,
    pub title: String,
    pub artist: String,
    pub year: Option<u32>,
    /// What tells it from the others: "CD · Island · 11 tracks"
    pub what: String,
    pub image_url: String,
    /// "Cover Art Archive" or "Open Library"
    pub source: String,
}

/// MusicBrainz allows one request a second from each application
/// (https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting): the wait
/// before the next, from when the last one went
fn wait_after(last: Option<Instant>, now: Instant) -> Duration {
    last.map_or(Duration::ZERO, |l| (l + Duration::from_secs(1)).saturating_duration_since(now))
}

static LAST_MUSICBRAINZ: Mutex<Option<Instant>> = Mutex::new(None);

/// Waits until MusicBrainz's rate allows the next request and marks it
/// sent. The lock is held through the wait, so lookups from several threads
/// go one a second
fn musicbrainz_turn() {
    let mut last = LAST_MUSICBRAINZ.lock().unwrap_or_else(|e| e.into_inner());
    std::thread::sleep(wait_after(*last, Instant::now()));
    *last = Some(Instant::now());
}

/// A value in a MusicBrainz (Lucene) query, quoted
fn quoted(value: &str) -> String {
    format!("\"{}\"", value.replace('\\', "\\\\").replace('"', "\\\""))
}

#[derive(Deserialize)]
struct Releases {
    #[serde(default)]
    releases: Vec<Release>,
}

#[derive(Deserialize)]
struct Release {
    id: String,
    title: String,
    status: Option<String>,
    date: Option<String>,
    disambiguation: Option<String>,
    #[serde(rename = "artist-credit", default)]
    artist_credit: Vec<Credit>,
    #[serde(rename = "release-group")]
    release_group: Option<Group>,
    #[serde(rename = "label-info", default)]
    label_info: Vec<LabelInfo>,
    #[serde(rename = "track-count")]
    track_count: Option<u32>,
    #[serde(default)]
    media: Vec<Medium>,
}

#[derive(Deserialize)]
struct Credit {
    name: String,
    #[serde(default)]
    joinphrase: String,
}

#[derive(Deserialize)]
struct Group {
    #[serde(rename = "primary-type")]
    primary_type: Option<String>,
}

#[derive(Deserialize)]
struct LabelInfo {
    label: Option<Label>,
}

#[derive(Deserialize)]
struct Label {
    name: String,
}

#[derive(Deserialize)]
struct Medium {
    format: Option<String>,
}

/// A release's media as a line: "CD", "2 × 12\" Vinyl", "USB Flash Drive +
/// 3 × 12\" Vinyl"
fn formats(media: &[Medium]) -> String {
    let mut runs: Vec<(&str, usize)> = Vec::new();
    for f in media.iter().filter_map(|m| m.format.as_deref()) {
        match runs.last_mut() {
            Some((last, n)) if *last == f => *n += 1,
            _ => runs.push((f, 1)),
        }
    }
    runs.iter()
        .map(|(f, n)| if *n > 1 { format!("{n} × {f}") } else { f.to_string() })
        .collect::<Vec<_>>()
        .join(" + ")
}

/// The releases in MusicBrainz's answer that could be the album, before
/// their covers are checked: those whose title and artist match (all, in
/// MusicBrainz's order, when none does), with the track count's first when
/// it is known, and one of each look (title, media, label, tracks), as those
/// alike share a cover
fn parse_releases(json: &str, artist: &str, album: &str, tracks: Option<u32>) -> Result<Vec<Candidate>, String> {
    let found: Releases =
        serde_json::from_str(json).map_err(|e| format!("MusicBrainz's answer did not read: {e}"))?;
    let credit = |r: &Release| r.artist_credit.iter().map(|c| format!("{}{}", c.name, c.joinphrase)).collect::<String>();
    let all = found.releases;
    let matching = |r: &&Release| loose(&r.title) == loose(album) && loose(&credit(r)) == loose(artist);
    let mut picked: Vec<&Release> = if all.iter().any(|r| matching(&r)) {
        all.iter().filter(matching).collect()
    } else {
        all.iter().collect()
    };
    if let Some(t) = tracks {
        picked.sort_by_key(|r| r.track_count != Some(t));
    }
    let mut seen = Vec::new();
    let mut out = Vec::new();
    for r in picked {
        let label = r.label_info.iter().find_map(|l| l.label.as_ref().map(|l| l.name.clone()));
        let media = formats(&r.media);
        let look = (loose(&r.title), media.clone(), label.clone(), r.track_count);
        if seen.contains(&look) {
            continue;
        }
        seen.push(look);
        let mut what = Vec::new();
        if let Some(t) = r.release_group.as_ref().and_then(|g| g.primary_type.as_deref()).filter(|t| *t != "Album") {
            what.push(t.to_string());
        }
        what.extend((!media.is_empty()).then_some(media));
        what.extend(label);
        what.extend(r.track_count.map(|n| format!("{n} track{}", if n == 1 { "" } else { "s" })));
        what.extend(r.status.clone().filter(|s| s != "Official"));
        what.extend(r.disambiguation.clone().filter(|d| !d.is_empty()));
        out.push(Candidate {
            id: r.id.clone(),
            title: r.title.clone(),
            artist: credit(r),
            year: r.date.as_deref().and_then(lookup::year_of),
            what: what.join(" · "),
            image_url: format!("{COVER_ART}release/{}/front-500", r.id),
            source: "Cover Art Archive".into(),
        });
    }
    Ok(out)
}

#[derive(Deserialize)]
struct CoverList {
    #[serde(default)]
    images: Vec<Image>,
}

#[derive(Deserialize)]
struct Image {
    #[serde(default)]
    front: bool,
}

/// Whether the Cover Art Archive's list for a release has a front cover
fn has_front(json: &str) -> Result<bool, String> {
    let list: CoverList =
        serde_json::from_str(json).map_err(|e| format!("The Cover Art Archive's answer did not read: {e}"))?;
    Ok(list.images.iter().any(|i| i.front))
}

fn musicbrainz_status(code: u16) -> String {
    match code {
        // MusicBrainz answers 503 both over its rate and when it is busy
        503 => "MusicBrainz is busy right now. Try again in a while.".into(),
        code => format!("MusicBrainz answered {code}. Try again in a while."),
    }
}

fn picture_status(code: u16) -> String {
    match code {
        404 => "There's no picture there.".into(),
        code => format!("The picture's server answered {code}. Try again in a while."),
    }
}

fn read(response: Result<ureq::http::Response<ureq::Body>, ureq::Error>, service: &str, status: &dyn Fn(u16) -> String) -> Result<String, String> {
    let mut response = response.map_err(|e| match e {
        ureq::Error::StatusCode(code) => status(code),
        e => format!("Could not reach {service}: {e}"),
    })?;
    response.body_mut().read_to_string().map_err(|e| format!("Reading {service}'s answer: {e}"))
}

/// An album's releases with a front cover
pub fn albums(artist: &str, album: &str, tracks: Option<u32>) -> Result<Vec<Candidate>, String> {
    let query = format!("release:{} AND artist:{}", quoted(album), quoted(artist));
    musicbrainz_turn();
    let json = read(
        lookup::agent()
            .get(format!("{MUSICBRAINZ}/release/"))
            .query("query", &query)
            .query("fmt", "json")
            .query("limit", "25")
            .call(),
        "MusicBrainz",
        &musicbrainz_status,
    )?;
    let mut out = Vec::new();
    for c in parse_releases(&json, artist, album, tracks)? {
        // the Cover Art Archive is its own service, outside MusicBrainz's
        // rate; a 404 is a release with no pictures
        let list = lookup::agent().get(format!("{COVER_ART}release/{}", c.id)).call();
        let front = match list {
            Err(ureq::Error::StatusCode(404)) => false,
            list => has_front(&read(list, "the Cover Art Archive", &picture_status)?)?,
        };
        if front {
            out.push(c);
        }
    }
    Ok(out)
}

#[derive(Deserialize)]
struct Books {
    #[serde(default)]
    docs: Vec<Book>,
}

#[derive(Deserialize)]
struct Book {
    key: String,
    title: String,
    #[serde(default)]
    author_name: Vec<String>,
    first_publish_year: Option<u32>,
    cover_i: Option<i64>,
    edition_count: Option<u32>,
}

/// The books in Open Library's answer with a cover: those whose title
/// matches (all, in its order, when none does)
fn parse_books(json: &str, title: &str) -> Result<Vec<Candidate>, String> {
    let found: Books = serde_json::from_str(json).map_err(|e| format!("Open Library's answer did not read: {e}"))?;
    let with_cover: Vec<Book> = found.docs.into_iter().filter(|b| b.cover_i.is_some_and(|c| c > 0)).collect();
    let matching = |b: &Book| loose(&b.title) == loose(title);
    let any = with_cover.iter().any(matching);
    Ok(with_cover
        .into_iter()
        .filter(|b| !any || matching(b))
        .map(|b| {
            let mut what = vec!["Book".to_string()];
            what.extend(b.edition_count.map(|n| format!("{n} edition{}", if n == 1 { "" } else { "s" })));
            Candidate {
                id: b.key.trim_start_matches("/works/").to_string(),
                title: b.title,
                artist: b.author_name.join(", "),
                year: b.first_publish_year,
                what: what.join(" · "),
                image_url: format!("{COVERS}b/id/{}-L.jpg?default=false", b.cover_i.unwrap_or_default()),
                source: "Open Library".into(),
            }
        })
        .collect())
}

/// A book's covers
pub fn books(author: &str, title: &str) -> Result<Vec<Candidate>, String> {
    let mut request = lookup::agent()
        .get(format!("{OPEN_LIBRARY}/search.json"))
        .query("title", title)
        .query("fields", "key,title,author_name,first_publish_year,cover_i,edition_count")
        .query("limit", "20");
    if !author.trim().is_empty() {
        request = request.query("author", author);
    }
    let json = read(request.call(), "Open Library", &|code| format!("Open Library answered {code}. Try again in a while."))?;
    parse_books(&json, title)
}

pub fn find(kind: &str, artist: &str, title: &str, tracks: Option<u32>) -> Result<Vec<Candidate>, String> {
    if title.trim().is_empty() {
        return Ok(Vec::new());
    }
    match kind {
        "album" => albums(artist.trim(), title.trim(), tracks),
        "book" => books(artist.trim(), title.trim()),
        k => Err(format!("No album art for “{k}”: album or book.")),
    }
}

/// Downloads a cover from the Cover Art Archive or Open Library (only
/// there) to the cache folder; the path it went to
pub fn get(url: &str, cache: &Path) -> Result<PathBuf, String> {
    let service = if url.starts_with(COVER_ART) {
        "the Cover Art Archive"
    } else if url.starts_with(COVERS) {
        "Open Library"
    } else {
        return Err("That is not a Cover Art Archive or Open Library cover.".into());
    };
    lookup::save_image(url, cache, None, service, &picture_status)
}

// ---- The commands the window calls

/// The covers an album ("album": artist and album, and its track count when
/// known) or an audiobook ("book": author and title) could have
#[tauri::command]
pub async fn album_art_find(
    kind: String,
    artist: String,
    album_or_title: String,
    tracks: Option<u32>,
) -> Result<Vec<Candidate>, String> {
    lookup::blocking(move || find(&kind, &artist, &album_or_title, tracks)).await
}

/// Downloads a candidate's image_url to the app's cache folder; the path
#[tauri::command]
pub async fn album_art_get(app: tauri::AppHandle, url: String) -> Result<String, String> {
    let cache = lookup::cache(&app)?;
    lookup::blocking(move || get(&url, &cache)).await.map(|p| p.to_string_lossy().into_owned())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn fixture(name: &str) -> String {
        std::fs::read_to_string(format!("{}/testdata/lookups/{name}", env!("CARGO_MANIFEST_DIR"))).unwrap()
    }

    #[test]
    fn waits_a_second_between_musicbrainz_requests() {
        let now = Instant::now();
        assert_eq!(wait_after(None, now), Duration::ZERO);
        assert_eq!(wait_after(Some(now), now), Duration::from_secs(1));
        assert_eq!(wait_after(Some(now), now + Duration::from_millis(400)), Duration::from_millis(600));
        assert_eq!(wait_after(Some(now), now + Duration::from_secs(5)), Duration::ZERO);
    }

    #[test]
    fn quotes_a_query_value() {
        assert_eq!(quoted("Third"), "\"Third\"");
        assert_eq!(quoted("12\" Mix"), "\"12\\\" Mix\"");
    }

    #[test]
    fn names_a_releases_media() {
        let m = |f: &[&str]| f.iter().map(|f| Medium { format: Some(f.to_string()) }).collect::<Vec<_>>();
        assert_eq!(formats(&m(&["CD"])), "CD");
        assert_eq!(formats(&m(&["12\" Vinyl", "12\" Vinyl"])), "2 × 12\" Vinyl");
        assert_eq!(formats(&m(&["USB Flash Drive", "12\" Vinyl", "12\" Vinyl", "12\" Vinyl"])), "USB Flash Drive + 3 × 12\" Vinyl");
        assert_eq!(formats(&[]), "");
    }

    #[test]
    fn offers_one_of_each_release() {
        let c = parse_releases(&fixture("musicbrainz-portishead-third.json"), "Portishead", "Third", None).unwrap();
        assert!(c.len() > 1 && c.len() < 17, "17 releases, fewer looks: {}", c.len());
        assert_eq!(c[0].id, "d68e178c-4c97-4a03-98df-d9faf26e2236");
        assert_eq!(c[0].what, "CD · Mercury Records · 11 tracks");
        assert_eq!(c[0].year, Some(2008));
        assert_eq!(c[0].artist, "Portishead");
        assert_eq!(c[0].source, "Cover Art Archive");
        assert_eq!(c[0].image_url, "https://coverartarchive.org/release/d68e178c-4c97-4a03-98df-d9faf26e2236/front-500");
        assert!(c.iter().any(|c| c.what == "Enhanced CD · Island · 12 tracks"));
        assert!(c.iter().any(|c| c.what == "2 × 12\" Vinyl · Mercury Records · 11 tracks"));
        let mut looks: Vec<&str> = c.iter().map(|c| c.what.as_str()).collect();
        looks.dedup();
        assert_eq!(looks.len(), c.len(), "no two alike");
    }

    #[test]
    fn puts_the_track_count_first() {
        let c = parse_releases(&fixture("musicbrainz-portishead-third.json"), "Portishead", "Third", Some(12)).unwrap();
        assert_eq!(c[0].what, "Enhanced CD · Island · 12 tracks");
    }

    #[test]
    fn reads_whether_a_release_has_a_front_cover() {
        assert!(has_front(&fixture("coverartarchive-release.json")).unwrap());
        assert!(!has_front(r#"{"images":[{"front":false}]}"#).unwrap());
        assert!(!has_front(r#"{"images":[]}"#).unwrap());
    }

    #[test]
    fn offers_the_book_by_its_title() {
        let c = parse_books(&fixture("openlibrary-dune.json"), "Dune").unwrap();
        assert_eq!(c.len(), 3, "each work titled Dune, the graphic novels too: {c:?}");
        assert_eq!(c[0].id, "OL893414W");
        assert_eq!(c[0].artist, "Frank Herbert");
        assert_eq!(c[0].year, Some(1965));
        assert_eq!(c[0].what, "Book · 156 editions");
        assert_eq!(c[0].image_url, "https://covers.openlibrary.org/b/id/11481354-L.jpg?default=false");
        assert_eq!(c[0].source, "Open Library");
        let all = parse_books(&fixture("openlibrary-dune.json"), "Dune Saga").unwrap();
        assert!(all.len() > 1, "no title matches: every book with a cover");
    }

    #[test]
    fn takes_only_their_covers() {
        assert!(get("https://example.com/front-500", &std::env::temp_dir()).is_err());
    }

    /// MusicBrainz, the Cover Art Archive and Open Library themselves:
    /// `cargo test -- --ignored`
    #[test]
    #[ignore]
    fn finds_covers_online() {
        let c = find("album", "Portishead", "Third", Some(11)).unwrap();
        assert!(!c.is_empty());
        let dir = std::env::temp_dir().join(format!("zyperos-art-{}", std::process::id()));
        let path = get(&c[0].image_url, &dir).unwrap();
        assert_eq!(path.extension().unwrap(), "jpg");
        let b = find("book", "Frank Herbert", "Dune", None).unwrap();
        assert_eq!(b[0].id, "OL893414W");
        get(&b[0].image_url, &dir).unwrap();
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
