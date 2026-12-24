//! Films and TV shows looked up on TMDB (https://developer.themoviedb.org):
//! a search by name and year, a match's details, a show's season with its
//! episode titles, and a poster. The key is the build's own, compiled in
//! from TMDB_API_KEY; a build without one says TMDB isn't set up. The key is
//! never printed, logged or put in an error.

use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};

use crate::lookup;

pub const NOT_SET_UP: &str = "TMDB is not set up in this build.";
const API: &str = "https://api.themoviedb.org/3";
const IMAGES: &str = "https://image.tmdb.org/t/p/";
/// The poster size the matches and the card take
const POSTER_SIZE: &str = "w342";

fn key() -> Result<&'static str, String> {
    option_env!("TMDB_API_KEY").filter(|k| !k.is_empty()).ok_or_else(|| NOT_SET_UP.to_string())
}

/// A match from the search
#[derive(Serialize, Debug, Clone, PartialEq)]
pub struct Match {
    pub id: u64,
    /// "movie" or "tv"
    pub kind: String,
    pub title: String,
    pub year: Option<u32>,
    /// The plot, on one line
    pub overview: String,
    pub poster_url: Option<String>,
    /// The director or the show's creator or network. TMDB's search doesn't
    /// give it, and a call for each match is too many, so it is None here:
    /// tmdb_details has it
    pub maker: Option<String>,
}

/// A season of a show, as the details list them
#[derive(Serialize, Debug, Clone, PartialEq)]
pub struct Season {
    pub number: u32,
    pub name: String,
    pub episodes: u32,
    pub year: Option<u32>,
}

/// A match's details
#[derive(Serialize, Debug, Clone, PartialEq)]
pub struct Details {
    pub id: u64,
    pub kind: String,
    pub title: String,
    pub year: Option<u32>,
    pub genres: Vec<String>,
    pub plot: String,
    pub poster_url: Option<String>,
    /// A film's director(s); a show's creator(s), or its network when it
    /// names none
    pub maker: Option<String>,
    /// A show's seasons, specials (number 0) included; empty for a film
    pub seasons: Vec<Season>,
}

/// An episode of a season
#[derive(Serialize, Debug, Clone, PartialEq)]
pub struct Episode {
    pub number: u32,
    pub title: String,
    pub plot: String,
}

/// A season with its episodes
#[derive(Serialize, Debug, Clone, PartialEq)]
pub struct SeasonDetails {
    pub number: u32,
    pub name: String,
    pub episodes: Vec<Episode>,
}

/// A name for the search and the year in it: "Arrival (2016)" is "Arrival"
/// and 2016. Only a year in brackets is taken, so "Blade Runner 2049" keeps
/// its number
pub fn split_year(name: &str) -> (String, Option<u32>) {
    let t = name.trim();
    for (open, close) in [('(', ')'), ('[', ']')] {
        if let Some(inner) = t.strip_suffix(close) {
            if let Some((head, y)) = inner.rsplit_once(open) {
                if y.len() == 4 && y.bytes().all(|b| b.is_ascii_digit()) {
                    let head = head.trim_end();
                    if !head.is_empty() {
                        return (head.to_string(), y.parse().ok());
                    }
                }
            }
        }
    }
    (t.to_string(), None)
}

fn poster(path: &Option<String>) -> Option<String> {
    path.as_deref().filter(|p| !p.is_empty()).map(|p| format!("{IMAGES}{POSTER_SIZE}{p}"))
}

#[derive(Deserialize)]
struct Page {
    results: Vec<Result_>,
}

#[derive(Deserialize)]
struct Result_ {
    id: u64,
    media_type: Option<String>,
    title: Option<String>,
    name: Option<String>,
    release_date: Option<String>,
    first_air_date: Option<String>,
    overview: Option<String>,
    poster_path: Option<String>,
}

/// The matches in a search's answer. `kind` is the search's own ("movie",
/// "tv") or None for a multi search, whose results say theirs and include
/// people, left out. With a year, the matches from that year come first,
/// the rest after them in TMDB's order
fn parse_search(json: &str, kind: Option<&str>, year: Option<u32>) -> Result<Vec<Match>, String> {
    let page: Page = serde_json::from_str(json).map_err(|e| format!("TMDB's answer did not read: {e}"))?;
    let mut out: Vec<Match> = page
        .results
        .into_iter()
        .filter_map(|r| {
            let kind = kind.map(str::to_string).or(r.media_type)?;
            let (title, date) = match kind.as_str() {
                "movie" => (r.title?, r.release_date),
                "tv" => (r.name?, r.first_air_date),
                _ => return None,
            };
            Some(Match {
                id: r.id,
                kind,
                title,
                year: date.as_deref().and_then(lookup::year_of),
                overview: lookup::one_line(r.overview.as_deref().unwrap_or("")),
                poster_url: poster(&r.poster_path),
                maker: None,
            })
        })
        .collect();
    if let Some(y) = year {
        // a stable sort: TMDB's order kept within each
        out.sort_by_key(|m| m.year != Some(y));
    }
    Ok(out)
}

#[derive(Deserialize)]
struct Named {
    name: String,
}

#[derive(Deserialize)]
struct Crew {
    job: String,
    name: String,
}

#[derive(Deserialize)]
struct Credits {
    #[serde(default)]
    crew: Vec<Crew>,
}

#[derive(Deserialize)]
struct RawSeason {
    season_number: u32,
    name: String,
    #[serde(default)]
    episode_count: u32,
    air_date: Option<String>,
}

#[derive(Deserialize)]
struct RawDetails {
    id: u64,
    title: Option<String>,
    name: Option<String>,
    release_date: Option<String>,
    first_air_date: Option<String>,
    #[serde(default)]
    genres: Vec<Named>,
    overview: Option<String>,
    poster_path: Option<String>,
    credits: Option<Credits>,
    #[serde(default)]
    created_by: Vec<Named>,
    #[serde(default)]
    networks: Vec<Named>,
    #[serde(default)]
    seasons: Vec<RawSeason>,
}

fn joined(names: impl Iterator<Item = String>) -> Option<String> {
    let names: Vec<String> = names.collect();
    (!names.is_empty()).then(|| names.join(", "))
}

fn parse_details(json: &str, kind: &str) -> Result<Details, String> {
    let r: RawDetails = serde_json::from_str(json).map_err(|e| format!("TMDB's answer did not read: {e}"))?;
    let (title, date, maker) = if kind == "tv" {
        let maker = joined(r.created_by.into_iter().map(|c| c.name))
            .or_else(|| r.networks.into_iter().next().map(|n| n.name));
        (r.name, r.first_air_date, maker)
    } else {
        let directors = r.credits.map(|c| c.crew).unwrap_or_default().into_iter().filter(|c| c.job == "Director");
        (r.title, r.release_date, joined(directors.map(|c| c.name)))
    };
    Ok(Details {
        id: r.id,
        kind: kind.to_string(),
        title: title.unwrap_or_default(),
        year: date.as_deref().and_then(lookup::year_of),
        genres: r.genres.into_iter().map(|g| g.name).collect(),
        plot: r.overview.unwrap_or_default().trim().to_string(),
        poster_url: poster(&r.poster_path),
        maker,
        seasons: r
            .seasons
            .into_iter()
            .map(|s| Season {
                number: s.season_number,
                name: s.name,
                episodes: s.episode_count,
                year: s.air_date.as_deref().and_then(lookup::year_of),
            })
            .collect(),
    })
}

#[derive(Deserialize)]
struct RawEpisode {
    episode_number: u32,
    name: Option<String>,
    overview: Option<String>,
}

#[derive(Deserialize)]
struct RawSeasonDetails {
    season_number: u32,
    name: Option<String>,
    #[serde(default)]
    episodes: Vec<RawEpisode>,
}

fn parse_season(json: &str) -> Result<SeasonDetails, String> {
    let r: RawSeasonDetails = serde_json::from_str(json).map_err(|e| format!("TMDB's answer did not read: {e}"))?;
    Ok(SeasonDetails {
        number: r.season_number,
        name: r.name.unwrap_or_default(),
        episodes: r
            .episodes
            .into_iter()
            .map(|e| Episode {
                number: e.episode_number,
                title: e.name.unwrap_or_default(),
                plot: e.overview.unwrap_or_default().trim().to_string(),
            })
            .collect(),
    })
}

/// What TMDB's answer codes say on the screen
fn status(code: u16) -> String {
    match code {
        401 => "TMDB did not accept this build's key.".into(),
        404 => "TMDB has nothing there.".into(),
        429 => "TMDB is asking for a break: too many lookups for now. Try again in a while.".into(),
        code => format!("TMDB answered {code}. Try again in a while."),
    }
}

/// A GET from TMDB's API, the key added. An error never carries the key:
/// a transport error's text has it taken out, whatever it says
fn get(path: &str, query: &[(&str, &str)]) -> Result<String, String> {
    let key = key()?;
    let mut request = lookup::agent().get(format!("{API}{path}")).query("api_key", key);
    for (k, v) in query {
        request = request.query(*k, *v);
    }
    let hide = |text: String| text.replace(key, "…");
    let mut response = request.call().map_err(|e| match e {
        ureq::Error::StatusCode(code) => status(code),
        e => hide(format!("Could not reach TMDB: {e}")),
    })?;
    response.body_mut().read_to_string().map_err(|e| hide(format!("Reading TMDB's answer: {e}")))
}

fn check_kind(kind: &str) -> Result<&str, String> {
    match kind {
        "movie" | "tv" => Ok(kind),
        k => Err(format!("TMDB has no kind “{k}”: movie or tv.")),
    }
}

pub fn search(query: &str, year: Option<u32>, kind: Option<&str>) -> Result<Vec<Match>, String> {
    key()?;
    let (name, in_name) = split_year(query);
    let year = year.or(in_name);
    if name.is_empty() {
        return Ok(Vec::new());
    }
    let kind = kind.map(check_kind).transpose()?;
    // The year orders the matches rather than filtering them, as a file's
    // year can be a re-release's: one call either way
    let path = match kind {
        Some("movie") => "/search/movie",
        Some(_) => "/search/tv",
        None => "/search/multi",
    };
    parse_search(&get(path, &[("query", &name), ("include_adult", "false")])?, kind, year)
}

pub fn details(kind: &str, id: u64) -> Result<Details, String> {
    let kind = check_kind(kind)?;
    let json = if kind == "movie" {
        get(&format!("/movie/{id}"), &[("append_to_response", "credits")])?
    } else {
        get(&format!("/tv/{id}"), &[])?
    };
    parse_details(&json, kind)
}

pub fn season(id: u64, season: u32) -> Result<SeasonDetails, String> {
    parse_season(&get(&format!("/tv/{id}/season/{season}"), &[])?)
}

/// Downloads a poster from TMDB's image server (only there) to `dest`, or
/// with none to the cache folder; the path it went to
pub fn poster_to(url: &str, cache: &Path, dest: Option<&Path>) -> Result<PathBuf, String> {
    key()?;
    if !url.starts_with(IMAGES) {
        return Err("That is not a TMDB poster.".into());
    }
    lookup::save_image(url, cache, dest, "TMDB", &status)
}

// ---- The commands the window calls

/// Films and shows matching a name ("Arrival (2016)": the year is taken out
/// and orders the matches). `kind` "movie" or "tv" searches only those
#[tauri::command]
pub async fn tmdb_search(query: String, year: Option<u32>, kind: Option<String>) -> Result<Vec<Match>, String> {
    lookup::blocking(move || search(&query, year, kind.as_deref())).await
}

/// A film's or show's details; a show's seasons without their episodes
#[tauri::command]
pub async fn tmdb_details(kind: String, id: u64) -> Result<Details, String> {
    lookup::blocking(move || details(&kind, id)).await
}

/// A show's season with its episodes' titles
#[tauri::command]
pub async fn tmdb_season(id: u64, season: u32) -> Result<SeasonDetails, String> {
    lookup::blocking(move || self::season(id, season)).await
}

/// Downloads a match's poster_url to `dest`, or with none to the app's cache
/// folder; the path it went to
#[tauri::command]
pub async fn tmdb_poster(app: tauri::AppHandle, url: String, dest: Option<String>) -> Result<String, String> {
    let cache = lookup::cache(&app)?;
    lookup::blocking(move || poster_to(&url, &cache, dest.as_deref().map(Path::new)))
        .await
        .map(|p| p.to_string_lossy().into_owned())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn fixture(name: &str) -> String {
        std::fs::read_to_string(format!("{}/testdata/lookups/{name}", env!("CARGO_MANIFEST_DIR"))).unwrap()
    }

    #[test]
    fn takes_the_year_out_of_a_name() {
        assert_eq!(split_year("Arrival (2016)"), ("Arrival".into(), Some(2016)));
        assert_eq!(split_year("  Arrival [2016] "), ("Arrival".into(), Some(2016)));
        assert_eq!(split_year("Blade Runner 2049"), ("Blade Runner 2049".into(), None));
        assert_eq!(split_year("Arrival"), ("Arrival".into(), None));
        assert_eq!(split_year("(2016)"), ("(2016)".into(), None), "a name that is only a year");
        assert_eq!(split_year("Hackers (Director's Cut)"), ("Hackers (Director's Cut)".into(), None));
    }

    #[test]
    fn reads_a_multi_search_without_people() {
        let found = parse_search(&fixture("tmdb-search-multi-arrival.json"), None, None).unwrap();
        assert!(found.iter().all(|m| m.kind == "movie" || m.kind == "tv"));
        let first = &found[0];
        assert_eq!(first.id, 329865);
        assert_eq!(first.kind, "movie");
        assert_eq!(first.title, "Arrival");
        assert_eq!(first.year, Some(2016));
        assert_eq!(first.poster_url.as_deref(), Some("https://image.tmdb.org/t/p/w342/pEzNVQfdzYDzVK0XqxERIw2x2se.jpg"));
        assert!(!first.overview.contains('\n') && !first.overview.is_empty());
        assert_eq!(first.maker, None);
    }

    #[test]
    fn puts_the_names_year_first() {
        let found = parse_search(&fixture("tmdb-search-multi-arrival.json"), None, Some(1996)).unwrap();
        assert_eq!((found[0].id, found[0].year), (10547, Some(1996)));
        assert_eq!(found[1].id, 329865, "the rest in TMDB's order");
    }

    #[test]
    fn reads_a_films_details_and_director() {
        let d = parse_details(&fixture("tmdb-movie-329865.json"), "movie").unwrap();
        assert_eq!(d.title, "Arrival");
        assert_eq!(d.year, Some(2016));
        assert_eq!(d.maker.as_deref(), Some("Denis Villeneuve"));
        assert!(d.genres.contains(&"Science Fiction".to_string()), "{:?}", d.genres);
        assert!(!d.plot.is_empty());
        assert!(d.seasons.is_empty());
    }

    #[test]
    fn reads_a_shows_details_and_seasons() {
        let d = parse_details(&fixture("tmdb-tv-1396.json"), "tv").unwrap();
        assert_eq!(d.title, "Breaking Bad");
        assert_eq!(d.year, Some(2008));
        assert_eq!(d.maker.as_deref(), Some("Vince Gilligan"));
        assert_eq!(d.seasons[1], Season { number: 1, name: "Season 1".into(), episodes: 7, year: Some(2008) });
    }

    #[test]
    fn reads_a_seasons_episodes() {
        let s = parse_season(&fixture("tmdb-tv-1396-season-1.json")).unwrap();
        assert_eq!(s.number, 1);
        assert_eq!(s.episodes[0].number, 1);
        assert_eq!(s.episodes[0].title, "Pilot");
        assert_eq!(s.episodes[1].title, "Cat's in the Bag...");
    }

    #[test]
    fn takes_only_tmdbs_posters() {
        if key().is_ok() {
            let dir = std::env::temp_dir();
            assert!(poster_to("https://example.com/x.jpg", &dir, None).is_err());
        } else {
            assert_eq!(search("Arrival", None, None), Err(NOT_SET_UP.to_string()));
        }
    }

    /// TMDB itself, with the build's key: `cargo test -- --ignored`
    #[test]
    #[ignore]
    fn finds_arrival_on_tmdb() {
        let found = search("Arrival (2016)", None, Some("movie")).unwrap();
        assert_eq!(found[0].id, 329865);
        let d = details("movie", 329865).unwrap();
        assert_eq!(d.maker.as_deref(), Some("Denis Villeneuve"));
        let dir = std::env::temp_dir().join(format!("zyperos-tmdb-{}", std::process::id()));
        let path = poster_to(found[0].poster_url.as_deref().unwrap(), &dir, None).unwrap();
        assert_eq!(path.extension().unwrap(), "jpg");
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
