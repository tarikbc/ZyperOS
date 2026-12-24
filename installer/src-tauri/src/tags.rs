//! Tags read and written for Audio and Video's info pane, through lofty: an
//! MP3's ID3v2 tag, an MP4's (M4A, M4B, MP4, M4V, MOV) ilst atoms, and the
//! Vorbis comments of Ogg Vorbis, Opus and FLAC, each with its front cover.
//!
//! Each field is the same key in each format, named here and nowhere else
//! (the handheld's Music app reads "title", "artist" and "album" through
//! FFmpeg, src/mp4c.c, which maps these keys to those names):
//!
//! | field        | ID3v2         | MP4      | Vorbis comment |
//! |--------------|---------------|----------|----------------|
//! | title        | TIT2          | ©nam     | TITLE          |
//! | artist       | TPE1          | ©ART     | ARTIST         |
//! | author       | TPE1          | ©ART     | ARTIST         |
//! | album        | TALB          | ©alb     | ALBUM          |
//! | album_artist | TPE2          | aART     | ALBUMARTIST    |
//! | track        | TRCK          | trkn     | TRACKNUMBER (/TRACKTOTAL) |
//! | disc         | TPOS          | disk     | DISCNUMBER (/DISCTOTAL)   |
//! | year         | TDRC (v2.3: TYER, TDAT) | ©day | DATE      |
//! | genre        | TCON          | ©gen     | GENRE          |
//! | narrator     | TXXX:NARRATOR | ©nrt     | NARRATOR       |
//! | show         |               | tvsh     |                |
//! | season       |               | tvsn     |                |
//! | episode      |               | tves     |                |
//! | plot         |               | desc     |                |
//!
//! An audiobook's author is its artist, as Apple Books and Audiobookshelf
//! read it. A narrator is only a narrator's own key, never the composer.
//! A file is written in place (lofty rewrites the tag where it is, or the
//! file where the tag grows), then read back and compared.

use std::borrow::Cow;
use std::collections::BTreeMap;
use std::fs::File;
use std::path::Path;
use std::str::FromStr;

use lofty::config::{ParseOptions, WriteOptions};
use lofty::file::{AudioFile, FileType};
use lofty::flac::FlacFile;
use lofty::id3::v2::{AttachedPictureFrame, Frame, FrameId, Id3v2Tag, Id3v2Version, TextInformationFrame, TimestampFrame};
use lofty::mp4::{Atom, AtomData, AtomIdent, DataType, Ilst, Mp4File};
use lofty::ogg::tag::VorbisComments;
use lofty::ogg::{OggPictureStorage, OpusFile, VorbisFile};
use lofty::picture::{Picture, PictureType};
use lofty::tag::items::Timestamp;
use lofty::tag::{Accessor, TagExt};
use lofty::TextEncoding;
use serde::{Deserialize, Serialize};

/// The fields the info pane shows (None: not there, or not in this format)
#[derive(Serialize, Deserialize, Default, Clone, Debug, PartialEq)]
pub struct Fields {
    pub title: Option<String>,
    pub artist: Option<String>,
    pub album: Option<String>,
    pub album_artist: Option<String>,
    pub track: Option<String>,
    pub disc: Option<String>,
    pub year: Option<String>,
    pub genre: Option<String>,
    pub author: Option<String>,
    pub narrator: Option<String>,
    pub show: Option<String>,
    pub season: Option<String>,
    pub episode: Option<String>,
    pub plot: Option<String>,
}

const NAMES: [&str; 14] = [
    "title", "artist", "album", "album_artist", "track", "disc", "year", "genre", "author", "narrator", "show", "season", "episode", "plot",
];

impl Fields {
    fn get(&self, f: &str) -> Option<&String> {
        match f {
            "title" => self.title.as_ref(),
            "artist" => self.artist.as_ref(),
            "album" => self.album.as_ref(),
            "album_artist" => self.album_artist.as_ref(),
            "track" => self.track.as_ref(),
            "disc" => self.disc.as_ref(),
            "year" => self.year.as_ref(),
            "genre" => self.genre.as_ref(),
            "author" => self.author.as_ref(),
            "narrator" => self.narrator.as_ref(),
            "show" => self.show.as_ref(),
            "season" => self.season.as_ref(),
            "episode" => self.episode.as_ref(),
            "plot" => self.plot.as_ref(),
            _ => None,
        }
    }
}

/// What tags_read gives the page
#[derive(Serialize, Debug, PartialEq)]
pub struct TagsRead {
    pub fields: Fields,
    pub has_cover: bool,
    pub cover_mime: Option<String>,
    pub writable: bool,
    /// Why it can't be written, where it can't
    pub reason: Option<String>,
}

/// A cover for tags_write: a picture's path, or none to remove it
#[derive(Deserialize, Debug, Clone, Default)]
pub struct CoverSet {
    pub path: Option<String>,
}

/// The tag formats written
#[derive(Clone, Copy, Debug, PartialEq)]
enum Kind {
    Id3,
    Mp4,
    Flac,
    Vorbis,
    Opus,
}

impl Kind {
    fn name(self) -> &'static str {
        match self {
            Kind::Id3 => "MP3",
            Kind::Mp4 => "MP4",
            Kind::Flac => "FLAC",
            Kind::Vorbis => "Ogg",
            Kind::Opus => "Opus",
        }
    }
}

fn ext_of(p: &Path) -> String {
    p.extension().map(|e| e.to_string_lossy().to_lowercase()).unwrap_or_default()
}

/// What a file's tags are, or why they can't be written: MIDI files have
/// none; MKV and AVI tags aren't written here; any other file what lofty
/// finds in its first bytes
fn kind_of(path: &Path) -> Result<Result<Kind, String>, String> {
    let ext = ext_of(path);
    match ext.as_str() {
        "mid" | "midi" => return Ok(Err("MIDI files have no tags".into())),
        "mkv" | "avi" => return Ok(Err("Tags cannot be written to MKV or AVI files".into())),
        _ => {}
    }
    let probe = lofty::probe::Probe::open(path)
        .and_then(|p| p.guess_file_type().map_err(Into::into))
        .map_err(|e| format!("Reading {}: {e}", path.display()))?;
    Ok(match probe.file_type() {
        Some(FileType::Mpeg) => Ok(Kind::Id3),
        Some(FileType::Mp4) => Ok(Kind::Mp4),
        Some(FileType::Flac) => Ok(Kind::Flac),
        Some(FileType::Vorbis) => Ok(Kind::Vorbis),
        Some(FileType::Opus) => Ok(Kind::Opus),
        _ => Err(format!("Tags cannot be written to {} files", if ext.is_empty() { "these".to_string() } else { ext.to_uppercase() })),
    })
}

fn open(path: &Path) -> Result<File, String> {
    File::open(path).map_err(|e| format!("Reading {}: {e}", path.display()))
}

fn parse_opts() -> ParseOptions {
    ParseOptions::new().read_properties(false)
}

// ---- ID3v2

fn fid(id: &'static str) -> FrameId<'static> {
    FrameId::Valid(Cow::Borrowed(id))
}

/// (field, its text frame)
const ID3_TEXT: [(&str, &str); 7] = [
    ("title", "TIT2"), ("artist", "TPE1"), ("album", "TALB"), ("album_artist", "TPE2"), ("track", "TRCK"), ("disc", "TPOS"), ("genre", "TCON"),
];
const ID3_NARRATOR: &str = "NARRATOR";

fn id3_read(t: &Id3v2Tag) -> Fields {
    let text = |id: &'static str| t.get_text(&fid(id)).map(str::to_string);
    let year = match t.get(&fid("TDRC")) {
        Some(Frame::Timestamp(f)) => Some(f.timestamp.to_string()),
        Some(Frame::Text(f)) => Some(f.value.to_string()),
        _ => None,
    };
    Fields {
        title: text("TIT2"),
        artist: text("TPE1"),
        author: text("TPE1"),
        album: text("TALB"),
        album_artist: text("TPE2"),
        track: text("TRCK"),
        disc: text("TPOS"),
        year,
        // (TCON's "(17)" and "17" as ID3v1's genre names: lofty's reading)
        genre: t.genre().map(|g| g.into_owned()),
        narrator: t.get_user_text(ID3_NARRATOR).map(str::to_string),
        ..Fields::default()
    }
}

fn id3_set(t: &mut Id3v2Tag, field: &str, v: Option<&str>) -> Result<(), String> {
    let frame = if field == "author" { Some("TPE1") } else { ID3_TEXT.iter().find(|(f, _)| *f == field).map(|(_, id)| *id) };
    if let Some(id) = frame {
        t.remove(&fid(id)).for_each(drop);
        if let Some(v) = v {
            let v = if matches!(field, "track" | "disc") { number_pair(field, v)? } else { v.to_string() };
            t.insert(Frame::Text(TextInformationFrame::new(fid(id), TextEncoding::UTF16, v)));
        }
        return Ok(());
    }
    match field {
        "year" => {
            t.remove(&fid("TDRC")).for_each(drop);
            if let Some(v) = v {
                t.insert(Frame::Timestamp(TimestampFrame::new(fid("TDRC"), TextEncoding::UTF16, timestamp(v)?)));
            }
        }
        "narrator" => {
            t.remove_user_text(ID3_NARRATOR);
            if let Some(v) = v {
                t.insert_user_text(ID3_NARRATOR.into(), v.into());
            }
        }
        _ => return unsupported(field, v, Kind::Id3),
    }
    Ok(())
}

fn id3_cover(t: &Id3v2Tag) -> Option<Picture> {
    let pics: Vec<&Picture> = t.iter().filter_map(|f| match f { Frame::Picture(p) => Some(&*p.picture), _ => None }).collect();
    front(pics)
}

// ---- MP4

const fn four(id: &[u8; 4]) -> AtomIdent<'static> {
    AtomIdent::Fourcc(*id)
}

/// (field, its text atom)
const MP4_TEXT: [(&str, &[u8; 4]); 10] = [
    ("title", b"\xa9nam"), ("artist", b"\xa9ART"), ("author", b"\xa9ART"), ("album", b"\xa9alb"), ("album_artist", b"aART"),
    ("year", b"\xa9day"), ("genre", b"\xa9gen"), ("narrator", b"\xa9nrt"), ("show", b"tvsh"), ("plot", b"desc"),
];
/// (field, its integer atom)
const MP4_INT: [(&str, &[u8; 4]); 2] = [("season", b"tvsn"), ("episode", b"tves")];
/// (field, its number-pair atom, the pair's bytes): iTunes' trkn has two
/// more after the pair, its disk none
const MP4_PAIR: [(&str, &[u8; 4], usize); 2] = [("track", b"trkn", 8), ("disc", b"disk", 6)];

fn mp4_read(t: &Ilst) -> Fields {
    let text = |id: &[u8; 4]| match t.get(&four(id)).and_then(|a| a.data().next()) {
        Some(AtomData::UTF8(s) | AtomData::UTF16(s)) => Some(s.clone()),
        _ => None,
    };
    let int = |id: &[u8; 4]| match t.get(&four(id)).and_then(|a| a.data().next()) {
        Some(AtomData::SignedInteger(n)) => Some(n.to_string()),
        Some(AtomData::UnsignedInteger(n)) => Some(n.to_string()),
        Some(AtomData::Unknown { data, .. }) if (1..=8).contains(&data.len()) => Some(data.iter().fold(0u64, |a, b| a << 8 | *b as u64).to_string()),
        _ => None,
    };
    let pair = |id: &[u8; 4]| match t.get(&four(id)).and_then(|a| a.data().next()) {
        Some(AtomData::Unknown { data, .. }) if data.len() >= 6 => {
            let (n, of) = (u16::from_be_bytes([data[2], data[3]]), u16::from_be_bytes([data[4], data[5]]));
            match (n, of) {
                (0, _) => None,
                (n, 0) => Some(n.to_string()),
                (n, of) => Some(format!("{n}/{of}")),
            }
        }
        _ => None,
    };
    Fields {
        title: text(b"\xa9nam"),
        artist: text(b"\xa9ART"),
        author: text(b"\xa9ART"),
        album: text(b"\xa9alb"),
        album_artist: text(b"aART"),
        track: pair(b"trkn"),
        disc: pair(b"disk"),
        year: text(b"\xa9day"),
        genre: text(b"\xa9gen"),
        narrator: text(b"\xa9nrt"),
        show: text(b"tvsh"),
        season: int(b"tvsn"),
        episode: int(b"tves"),
        plot: text(b"desc"),
    }
}

fn mp4_set(t: &mut Ilst, field: &str, v: Option<&str>) -> Result<(), String> {
    if let Some((_, id)) = MP4_TEXT.iter().find(|(f, _)| *f == field) {
        t.remove(&four(id)).for_each(drop);
        if let Some(v) = v {
            t.insert(Atom::new(four(id), AtomData::UTF8(v.to_string())));
        }
    } else if let Some((_, id)) = MP4_INT.iter().find(|(f, _)| *f == field) {
        t.remove(&four(id)).for_each(drop);
        if let Some(v) = v {
            let n: i32 = v.trim().parse().map_err(|_| format!("{} must be a number.", label(field)))?;
            t.insert(Atom::new(four(id), AtomData::SignedInteger(n)));
        }
    } else if let Some((_, id, len)) = MP4_PAIR.iter().find(|(f, _, _)| *f == field) {
        t.remove(&four(id)).for_each(drop);
        if let Some(v) = v {
            let (n, of) = pair_of(field, v)?;
            let mut data = vec![0, 0];
            data.extend_from_slice(&n.to_be_bytes());
            data.extend_from_slice(&of.unwrap_or(0).to_be_bytes());
            data.resize(*len, 0);
            t.insert(Atom::new(four(id), AtomData::Unknown { code: DataType::Reserved, data }));
        }
    } else {
        return unsupported(field, v, Kind::Mp4);
    }
    Ok(())
}

fn mp4_cover(t: &Ilst) -> Option<Picture> {
    t.pictures().and_then(|mut p| p.next()).cloned()
}

// ---- Vorbis comments

/// (field, its comment)
const VORBIS_TEXT: [(&str, &str); 8] = [
    ("title", "TITLE"), ("artist", "ARTIST"), ("author", "ARTIST"), ("album", "ALBUM"), ("album_artist", "ALBUMARTIST"),
    ("year", "DATE"), ("genre", "GENRE"), ("narrator", "NARRATOR"),
];
/// (field, its number's comment, its total's)
const VORBIS_PAIR: [(&str, &str, &str); 2] = [("track", "TRACKNUMBER", "TRACKTOTAL"), ("disc", "DISCNUMBER", "DISCTOTAL")];

fn vorbis_read(t: &VorbisComments) -> Fields {
    let text = |k: &str| t.get(k).map(str::to_string);
    let pair = |n: &str, of: &str| {
        let n = t.get(n)?;
        Some(match t.get(of) {
            Some(of) if !n.contains('/') => format!("{n}/{of}"),
            _ => n.to_string(),
        })
    };
    Fields {
        title: text("TITLE"),
        artist: text("ARTIST"),
        author: text("ARTIST"),
        album: text("ALBUM"),
        album_artist: text("ALBUMARTIST"),
        track: pair("TRACKNUMBER", "TRACKTOTAL"),
        disc: pair("DISCNUMBER", "DISCTOTAL"),
        year: text("DATE"),
        genre: text("GENRE"),
        narrator: text("NARRATOR"),
        ..Fields::default()
    }
}

/// Every comment named `key`, any case (a Vorbis comment's name is)
fn vorbis_remove(t: &mut VorbisComments, key: &str) {
    let named: Vec<String> = t.items().filter(|(k, _)| k.eq_ignore_ascii_case(key)).map(|(k, _)| k.to_string()).collect();
    for k in named {
        t.remove(&k).for_each(drop);
    }
}

fn vorbis_set(t: &mut VorbisComments, field: &str, v: Option<&str>, kind: Kind) -> Result<(), String> {
    if let Some((_, key)) = VORBIS_TEXT.iter().find(|(f, _)| *f == field) {
        vorbis_remove(t, key);
        if let Some(v) = v {
            t.insert(key.to_string(), v.to_string());
        }
    } else if let Some((_, key, total)) = VORBIS_PAIR.iter().find(|(f, _, _)| *f == field) {
        vorbis_remove(t, key);
        vorbis_remove(t, total);
        if let Some(v) = v {
            let (n, of) = pair_of(field, v)?;
            t.insert(key.to_string(), n.to_string());
            if let Some(of) = of {
                t.insert(total.to_string(), of.to_string());
            }
        }
    } else {
        return unsupported(field, v, kind);
    }
    Ok(())
}

fn vorbis_cover(t: &VorbisComments) -> Option<Picture> {
    front(t.pictures().iter().map(|(p, _)| p).collect())
}

// ---- shared

fn label(field: &str) -> String {
    let mut s = field.replace('_', " ");
    if let Some(c) = s.get_mut(0..1) {
        c.make_ascii_uppercase();
    }
    s
}

/// A field this format has no key for: nothing to remove, an error to set
fn unsupported(field: &str, v: Option<&str>, kind: Kind) -> Result<(), String> {
    match v {
        None => Ok(()),
        Some(_) => Err(format!("{} cannot be written to {} files.", label(field), kind.name())),
    }
}

/// "3", "3/12" or "3 of 12": the number and its total
fn pair_of(field: &str, v: &str) -> Result<(u16, Option<u16>), String> {
    let bad = || format!("{} must be a number, or a number and a total (3/12).", label(field));
    let v = v.trim();
    let (n, of) = match v.split_once('/').or_else(|| v.split_once(" of ")) {
        Some((a, b)) => (a.trim(), Some(b.trim())),
        None => (v, None),
    };
    let n: u16 = n.parse().map_err(|_| bad())?;
    let of = of.map(|o| o.parse::<u16>().map_err(|_| bad())).transpose()?;
    Ok((n, of))
}

fn number_pair(field: &str, v: &str) -> Result<String, String> {
    Ok(match pair_of(field, v)? {
        (n, Some(of)) => format!("{n}/{of}"),
        (n, None) => n.to_string(),
    })
}

fn timestamp(v: &str) -> Result<Timestamp, String> {
    Timestamp::from_str(v.trim()).map_err(|_| "Year must be a year (2014) or a date (2014-02-21).".to_string())
}

/// The front cover, else the first picture
fn front(pics: Vec<&Picture>) -> Option<Picture> {
    pics.iter().find(|p| p.pic_type() == PictureType::CoverFront).or(pics.first()).map(|p| (*p).clone())
}

fn mime_of(p: &Picture) -> String {
    match p.mime_type() {
        Some(m) => m.as_str().to_string(),
        None => {
            let d = p.data();
            if d.starts_with(b"\x89PNG") { "image/png" } else if d.starts_with(b"\xff\xd8") { "image/jpeg" } else { "application/octet-stream" }.to_string()
        }
    }
}

/// A file's tags as they are: its kind's tag read, or none
enum Read {
    Id3(Option<Id3v2Tag>),
    Mp4(Option<Ilst>),
    /// (a FLAC's pictures are blocks of their own, merged in here, as lofty
    /// writes them back from its Vorbis comments)
    Vorbis(Option<VorbisComments>),
}

fn read_kind(path: &Path, kind: Kind) -> Result<Read, String> {
    let err = |e: lofty::error::FileParseError| format!("Reading the tags of {}: {e}", path.display());
    let mut f = open(path)?;
    Ok(match kind {
        Kind::Id3 => Read::Id3(lofty::mpeg::MpegFile::read_from(&mut f, parse_opts()).map_err(err)?.id3v2().cloned()),
        Kind::Mp4 => Read::Mp4(Mp4File::read_from(&mut f, parse_opts()).map_err(err)?.ilst().cloned()),
        Kind::Flac => {
            let file = FlacFile::read_from(&mut f, parse_opts()).map_err(err)?;
            let mut vc = file.vorbis_comments().cloned();
            if !file.pictures().is_empty() {
                let vc = vc.get_or_insert_with(VorbisComments::default);
                for (p, info) in file.pictures() {
                    vc.insert_picture(p.clone(), Some(*info)).map_err(|e| format!("Reading the cover of {}: {e}", path.display()))?;
                }
            }
            Read::Vorbis(vc)
        }
        Kind::Vorbis => Read::Vorbis(Some(VorbisFile::read_from(&mut f, parse_opts()).map_err(err)?.vorbis_comments().clone())),
        Kind::Opus => Read::Vorbis(Some(OpusFile::read_from(&mut f, parse_opts()).map_err(err)?.vorbis_comments().clone())),
    })
}

fn fields_and_cover(r: &Read) -> (Fields, Option<Picture>) {
    match r {
        Read::Id3(t) => t.as_ref().map_or_else(Default::default, |t| (id3_read(t), id3_cover(t))),
        Read::Mp4(t) => t.as_ref().map_or_else(Default::default, |t| (mp4_read(t), mp4_cover(t))),
        Read::Vorbis(t) => t.as_ref().map_or_else(Default::default, |t| (vorbis_read(t), vorbis_cover(t))),
    }
}

/// A file's tags, and whether they can be written
pub fn read(path: &Path) -> Result<TagsRead, String> {
    let kind = match kind_of(path)? {
        Ok(k) => k,
        Err(reason) => return Ok(TagsRead { fields: Fields::default(), has_cover: false, cover_mime: None, writable: false, reason: Some(reason) }),
    };
    let (fields, cover) = fields_and_cover(&read_kind(path, kind)?);
    Ok(TagsRead { fields, has_cover: cover.is_some(), cover_mime: cover.as_ref().map(mime_of), writable: true, reason: None })
}

/// A file's cover: its media type and bytes
pub fn cover(path: &Path) -> Result<Option<(String, Vec<u8>)>, String> {
    let Ok(kind) = kind_of(path)? else { return Ok(None) };
    Ok(fields_and_cover(&read_kind(path, kind)?).1.map(|p| (mime_of(&p), p.data().to_vec())))
}

/// The picture at `path`, as a front cover
fn picture_at(path: &Path) -> Result<Picture, String> {
    let b = std::fs::read(path).map_err(|e| format!("Reading {}: {e}", path.display()))?;
    let mut p = Picture::from_reader(&mut &b[..]).map_err(|_| format!("{} is not a picture this can put in a file (PNG or JPEG).", path.display()))?;
    p.set_pic_type(PictureType::CoverFront);
    Ok(p)
}

/// What each field set reads back as: a track's "3 of 12" as "3/12", a
/// season's " 2" as "2", a year as its timestamp; the rest as written
fn expected(kind: Kind, field: &str, v: &str, id3v23: bool) -> Result<String, String> {
    Ok(match field {
        "track" | "disc" => number_pair(field, v)?,
        "season" | "episode" if kind == Kind::Mp4 => v.trim().parse::<i32>().map_err(|_| format!("{} must be a number.", label(field)))?.to_string(),
        "year" if kind == Kind::Id3 => {
            let mut t = timestamp(v)?;
            if id3v23 {
                // ID3v2.3 keeps a year (TYER), a day (TDAT) and hours and
                // minutes (TIME), no seconds
                t.second = None;
                if t.minute.is_none() {
                    t.hour = None;
                }
                if t.day.is_none() {
                    t.month = None;
                }
            }
            t.to_string()
        }
        _ => v.to_string(),
    })
}

/// `set` (None: removed) and `cover` (a picture's path, or none to remove
/// it; absent: unchanged) written into the file at `path`, in place, then
/// read back and compared
pub fn write(path: &Path, set: &BTreeMap<String, Option<String>>, cover: Option<&CoverSet>) -> Result<(), String> {
    if let Some(k) = set.keys().find(|k| !NAMES.contains(&k.as_str())) {
        return Err(format!("{k} is not a tag this writes."));
    }
    // an audiobook's author is its artist: both set must agree
    if let (Some(a), Some(b)) = (set.get("artist"), set.get("author")) {
        if a != b {
            return Err("Artist and author are the same tag: set one.".into());
        }
    }
    let kind = kind_of(path)?.map_err(|r| format!("{r}."))?;
    let picture = match cover {
        Some(CoverSet { path: Some(p) }) => Some(Some(picture_at(Path::new(p))?)),
        Some(CoverSet { path: None }) => Some(None),
        None => None,
    };
    let werr = |e: lofty::error::FileEncodingError| format!("Writing the tags of {}: {e}", path.display());
    let mut id3v23 = false;
    match read_kind(path, kind)? {
        Read::Id3(t) => {
            id3v23 = t.as_ref().is_some_and(|t| t.original_version() == Id3v2Version::V3);
            let mut t = t.unwrap_or_default();
            for (k, v) in set {
                id3_set(&mut t, k, v.as_deref())?;
            }
            if let Some(pic) = picture.clone() {
                t.remove(&fid("APIC")).for_each(drop);
                if let Some(p) = pic {
                    t.insert(Frame::Picture(AttachedPictureFrame::new(TextEncoding::UTF16, p)));
                }
            }
            t.save_to_path(path, WriteOptions::new().use_id3v23(id3v23)).map_err(werr)?;
        }
        Read::Mp4(t) => {
            let mut t = t.unwrap_or_default();
            for (k, v) in set {
                mp4_set(&mut t, k, v.as_deref())?;
            }
            if let Some(pic) = picture.clone() {
                t.remove_pictures();
                if let Some(p) = pic {
                    t.insert_picture(p);
                }
            }
            t.save_to_path(path, WriteOptions::new()).map_err(werr)?;
        }
        Read::Vorbis(t) => {
            let mut t = t.unwrap_or_default();
            for (k, v) in set {
                vorbis_set(&mut t, k, v.as_deref(), kind)?;
            }
            if let Some(pic) = picture.clone() {
                t.remove_pictures();
                if let Some(p) = pic {
                    t.insert_picture(p, None).map_err(|e| format!("Writing the cover of {}: {e}", path.display()))?;
                }
            }
            t.save_to_path(path, WriteOptions::new()).map_err(werr)?;
        }
    }
    // read back
    let (fields, got) = fields_and_cover(&read_kind(path, kind)?);
    for (k, v) in set {
        let want = v.as_deref().map(|v| expected(kind, k, v, id3v23)).transpose()?;
        if fields.get(k) != want.as_ref() {
            return Err(format!("{} did not read back as it was written ({}).", path.display(), label(k)));
        }
    }
    if let Some(pic) = picture {
        if got.as_ref().map(|p| p.data()) != pic.as_ref().map(|p| p.data()) {
            return Err(format!("{} did not read back as it was written (its cover).", path.display()));
        }
    }
    Ok(())
}

/// A file's tags (read) for the info pane
#[tauri::command]
pub async fn tags_read(path: String) -> Result<TagsRead, String> {
    tauri::async_runtime::spawn_blocking(move || read(Path::new(&path))).await.map_err(|e| e.to_string())?
}

/// A file's cover as a data: URL, or None
#[tauri::command]
pub async fn tags_cover(path: String) -> Result<Option<String>, String> {
    tauri::async_runtime::spawn_blocking(move || {
        Ok(cover(Path::new(&path))?.map(|(mime, b)| format!("data:{mime};base64,{}", crate::audioconv::base64(&b))))
    })
    .await
    .map_err(|e| e.to_string())?
}

/// Tags written into a file (write): after a copy, into the copy on the
/// card; on Review, into the card's own file
#[tauri::command]
pub async fn tags_write(path: String, set: BTreeMap<String, Option<String>>, cover: Option<CoverSet>) -> Result<(), String> {
    tauri::async_runtime::spawn_blocking(move || write(Path::new(&path), &set, cover.as_ref())).await.map_err(|e| e.to_string())?
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;

    fn folder(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-tags-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// A second of a tone as a WAV, for audioconv to make an MP3 or Ogg of
    fn wav(path: &Path) {
        let (rate, n) = (44100u32, 44100u32);
        let data = n * 2;
        let mut b = Vec::new();
        b.extend_from_slice(b"RIFF");
        b.extend_from_slice(&(36 + data).to_le_bytes());
        b.extend_from_slice(b"WAVEfmt ");
        b.extend_from_slice(&16u32.to_le_bytes());
        b.extend_from_slice(&1u16.to_le_bytes());
        b.extend_from_slice(&1u16.to_le_bytes());
        b.extend_from_slice(&rate.to_le_bytes());
        b.extend_from_slice(&(rate * 2).to_le_bytes());
        b.extend_from_slice(&2u16.to_le_bytes());
        b.extend_from_slice(&16u16.to_le_bytes());
        b.extend_from_slice(b"data");
        b.extend_from_slice(&data.to_le_bytes());
        for i in 0..n {
            let v = ((i as f32 / rate as f32 * 440.0 * std::f32::consts::TAU).sin() * 8000.0) as i16;
            b.extend_from_slice(&v.to_le_bytes());
        }
        std::fs::write(path, b).unwrap();
    }

    fn made(d: &Path, fmt: crate::audioconv::Fmt) -> PathBuf {
        let src = d.join("tone.wav");
        wav(&src);
        let out = d.join(format!("song.{}", fmt.ext()));
        crate::audioconv::convert(&src, crate::audioconv::Target { fmt, kbps: 128 }, &out, &|| false).unwrap();
        out
    }

    /// A FLAC of no frames: its marker and a STREAMINFO (44.1 kHz, stereo,
    /// 16 bits), the smallest file lofty reads as FLAC
    fn flac(path: &Path) {
        let mut b = b"fLaC".to_vec();
        b.extend_from_slice(&[0x80, 0, 0, 34]);
        b.extend_from_slice(&4096u16.to_be_bytes());
        b.extend_from_slice(&4096u16.to_be_bytes());
        b.extend_from_slice(&[0; 6]);
        let packed: u64 = (44100u64 << 44) | (1 << 41) | (15 << 36);
        b.extend_from_slice(&packed.to_be_bytes());
        b.extend_from_slice(&[0; 16]);
        std::fs::write(path, b).unwrap();
    }

    /// A 2x2 PNG
    fn png(path: &Path, shade: u8) -> Vec<u8> {
        let img = image::RgbImage::from_pixel(2, 2, image::Rgb([shade, 0, 0]));
        let mut out = std::io::Cursor::new(Vec::new());
        img.write_to(&mut out, image::ImageFormat::Png).unwrap();
        std::fs::write(path, out.get_ref()).unwrap();
        out.into_inner()
    }

    fn set(pairs: &[(&str, Option<&str>)]) -> BTreeMap<String, Option<String>> {
        pairs.iter().map(|(k, v)| (k.to_string(), v.map(str::to_string))).collect()
    }

    fn has(hay: &[u8], needle: &[u8]) -> bool {
        hay.windows(needle.len()).any(|w| w == needle)
    }

    #[test]
    fn an_mp3s_tags_go_in_their_id3_frames_and_read_back() {
        use id3::TagLike;
        let d = folder("mp3");
        let p = made(&d, crate::audioconv::Fmt::Mp3);
        let cover = png(&d.join("cover.png"), 200);
        let fields = set(&[
            ("title", Some("Morning")), ("artist", Some("Beck")), ("album", Some("Morning Phase")), ("album_artist", Some("Beck")),
            ("track", Some("3 of 12")), ("disc", Some("1/2")), ("year", Some("2014")), ("genre", Some("Rock")), ("narrator", Some("Ann Reader")),
        ]);
        write(&p, &fields, Some(&CoverSet { path: Some(d.join("cover.png").to_string_lossy().into_owned()) })).unwrap();
        let r = read(&p).unwrap();
        assert!(r.writable && r.reason.is_none() && r.has_cover);
        assert_eq!(r.cover_mime.as_deref(), Some("image/png"));
        assert_eq!(r.fields, Fields {
            title: Some("Morning".into()), artist: Some("Beck".into()), author: Some("Beck".into()), album: Some("Morning Phase".into()),
            album_artist: Some("Beck".into()), track: Some("3/12".into()), disc: Some("1/2".into()), year: Some("2014".into()),
            genre: Some("Rock".into()), narrator: Some("Ann Reader".into()), ..Fields::default()
        });
        // the frames themselves, read by another library: TIT2 TPE1 TALB
        // TPE2 TRCK TPOS TDRC TCON, TXXX:NARRATOR, an APIC front cover
        let t = id3::Tag::read_from_path(&p).unwrap();
        let text = |id: &str| t.get(id).and_then(|f| f.content().text()).map(str::to_string);
        assert_eq!(text("TIT2").as_deref(), Some("Morning"));
        assert_eq!(text("TPE1").as_deref(), Some("Beck"));
        assert_eq!(text("TALB").as_deref(), Some("Morning Phase"));
        assert_eq!(text("TPE2").as_deref(), Some("Beck"));
        assert_eq!(text("TRCK").as_deref(), Some("3/12"));
        assert_eq!(text("TPOS").as_deref(), Some("1/2"));
        assert_eq!(text("TDRC").as_deref(), Some("2014"));
        assert_eq!(text("TCON").as_deref(), Some("Rock"));
        assert_eq!(t.extended_texts().find(|x| x.description == "NARRATOR").map(|x| x.value.clone()).as_deref(), Some("Ann Reader"));
        let pic = t.pictures().next().unwrap();
        assert_eq!((pic.picture_type, pic.data.clone()), (id3::frame::PictureType::CoverFront, cover.clone()));
        let (mime, bytes) = super::cover(&p).unwrap().unwrap();
        assert_eq!((mime.as_str(), bytes), ("image/png", cover));

        // removed: the frame gone, the rest kept; the cover removed
        write(&p, &set(&[("artist", None), ("narrator", None)]), Some(&CoverSet { path: None })).unwrap();
        let r = read(&p).unwrap();
        assert_eq!((r.fields.artist, r.fields.narrator, r.fields.title.as_deref(), r.has_cover), (None, None, Some("Morning"), false));
        let t = id3::Tag::read_from_path(&p).unwrap();
        assert!(t.get("TPE1").is_none() && t.pictures().next().is_none());
        // the audio still plays
        assert!(crate::audioconv::probe(&p).decodes);
        // video fields aren't ID3's
        assert!(write(&p, &set(&[("show", Some("A show"))]), None).unwrap_err().contains("cannot be written to MP3"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn an_id3v23_tag_stays_id3v23_its_year_in_tyer() {
        use id3::TagLike;
        let d = folder("v23");
        let p = made(&d, crate::audioconv::Fmt::Mp3);
        let mut t = id3::Tag::new();
        t.set_title("Old");
        t.set_year(1999);
        t.write_to_path(&p, id3::Version::Id3v23).unwrap();
        assert_eq!(read(&p).unwrap().fields.year.as_deref(), Some("1999"));
        write(&p, &set(&[("title", Some("New")), ("year", Some("2014-02-21"))]), None).unwrap();
        let t = id3::Tag::read_from_path(&p).unwrap();
        assert_eq!(t.version(), id3::Version::Id3v23);
        assert_eq!((t.title(), t.get("TYER").and_then(|f| f.content().text())), (Some("New"), Some("2014")));
        assert_eq!(read(&p).unwrap().fields.year.as_deref(), Some("2014-02-21"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn an_mp4s_tags_go_in_their_atoms_the_video_untouched() {
        let d = folder("mp4");
        let p = d.join("Episode.mp4");
        let before = crate::soundfix::tests::mp3_mp4();
        std::fs::write(&p, &before).unwrap();
        let r = read(&p).unwrap();
        assert!(r.writable && !r.has_cover && r.fields == Fields::default(), "{r:?}");
        let cover = png(&d.join("c.png"), 10);
        let fields = set(&[
            ("title", Some("Pilot")), ("show", Some("The Show")), ("season", Some("2")), ("episode", Some(" 5")), ("plot", Some("It starts.")),
            ("year", Some("2014")), ("genre", Some("Drama")), ("track", Some("4/10")), ("disc", Some("1")), ("album", Some("Season 2")),
            ("album_artist", Some("Studio")), ("narrator", Some("Ann Reader")), ("author", Some("Writer")),
        ]);
        write(&p, &fields, Some(&CoverSet { path: Some(d.join("c.png").to_string_lossy().into_owned()) })).unwrap();
        let r = read(&p).unwrap();
        assert_eq!(r.fields, Fields {
            title: Some("Pilot".into()), artist: Some("Writer".into()), author: Some("Writer".into()), album: Some("Season 2".into()),
            album_artist: Some("Studio".into()), track: Some("4/10".into()), disc: Some("1".into()), year: Some("2014".into()),
            genre: Some("Drama".into()), narrator: Some("Ann Reader".into()), show: Some("The Show".into()), season: Some("2".into()),
            episode: Some("5".into()), plot: Some("It starts.".into()),
        });
        assert_eq!(r.cover_mime.as_deref(), Some("image/png"));
        assert_eq!(super::cover(&p).unwrap().map(|c| c.1), Some(cover));
        // each atom by its name, its value in its data atom
        let b = std::fs::read(&p).unwrap();
        for (id, v) in [(&b"\xa9nam"[..], &b"Pilot"[..]), (b"tvsh", b"The Show"), (b"desc", b"It starts."), (b"\xa9day", b"2014"),
            (b"\xa9gen", b"Drama"), (b"\xa9alb", b"Season 2"), (b"aART", b"Studio"), (b"\xa9nrt", b"Ann Reader"), (b"\xa9ART", b"Writer")] {
            let mut want = id.to_vec();
            want.extend_from_slice(&((16 + v.len()) as u32).to_be_bytes());
            want.extend_from_slice(b"data");
            assert!(has(&b, &want), "{}", String::from_utf8_lossy(id));
            assert!(has(&b, v));
        }
        assert!(has(&b, b"tvsn") && has(&b, b"tves") && has(&b, b"trkn") && has(&b, b"disk") && has(&b, b"covr"));
        assert!(has(&b, &[0, 0, 0, 4, 0, 10, 0, 0]), "trkn: 4 of 10, iTunes' 8 bytes");
        // the movie's own boxes are as they were: its sound still found
        // (and relabeled) by soundfix, its media data kept
        assert!(crate::soundfix::check(&p).unwrap());
        assert!(has(&b, b"mp4a mp4a mp4a"));
        // removed
        write(&p, &set(&[("show", None), ("season", None), ("plot", None)]), Some(&CoverSet { path: None })).unwrap();
        let r = read(&p).unwrap();
        assert_eq!((r.fields.show, r.fields.season, r.fields.plot, r.has_cover, r.fields.title.as_deref()), (None, None, None, false, Some("Pilot")));
        assert!(write(&p, &set(&[("season", Some("two"))]), None).unwrap_err().contains("must be a number"));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn ogg_and_flac_tags_go_in_vorbis_comments() {
        let d = folder("vorbis");
        let ogg = made(&d, crate::audioconv::Fmt::Ogg);
        let fl = d.join("song.flac");
        flac(&fl);
        let cover = png(&d.join("c.png"), 77);
        for p in [&ogg, &fl] {
            let fields = set(&[
                ("title", Some("Morning")), ("author", Some("Beck")), ("album", Some("Morning Phase")), ("album_artist", Some("Various")),
                ("track", Some("3/12")), ("disc", Some("2")), ("year", Some("2014")), ("genre", Some("Rock")), ("narrator", Some("Ann Reader")),
            ]);
            write(p, &fields, Some(&CoverSet { path: Some(d.join("c.png").to_string_lossy().into_owned()) })).unwrap();
            let r = read(p).unwrap();
            assert_eq!(r.fields, Fields {
                title: Some("Morning".into()), artist: Some("Beck".into()), author: Some("Beck".into()), album: Some("Morning Phase".into()),
                album_artist: Some("Various".into()), track: Some("3/12".into()), disc: Some("2".into()), year: Some("2014".into()),
                genre: Some("Rock".into()), narrator: Some("Ann Reader".into()), ..Fields::default()
            }, "{}", p.display());
            assert_eq!(super::cover(p).unwrap().map(|c| c.1), Some(cover.clone()));
            // the comments as written: NAME=value
            let b = std::fs::read(p).unwrap();
            for c in ["TITLE=Morning", "ARTIST=Beck", "ALBUM=Morning Phase", "ALBUMARTIST=Various", "TRACKNUMBER=3", "TRACKTOTAL=12",
                "DISCNUMBER=2", "DATE=2014", "GENRE=Rock", "NARRATOR=Ann Reader"] {
                assert!(has(&b, c.as_bytes()), "{c} in {}", p.display());
            }
            assert!(!has(&b, b"DISCTOTAL"));
            write(p, &set(&[("track", None), ("narrator", None)]), Some(&CoverSet { path: None })).unwrap();
            let r = read(p).unwrap();
            assert_eq!((r.fields.track, r.fields.narrator, r.has_cover), (None, None, false));
            let b = std::fs::read(p).unwrap();
            assert!(!has(&b, b"TRACKTOTAL") && !has(&b, b"NARRATOR"));
            assert!(write(p, &set(&[("episode", Some("1"))]), None).unwrap_err().contains("cannot be written"));
        }
        // a FLAC's cover is a PICTURE block of its own (type 6), lofty's way
        write(&fl, &BTreeMap::new(), Some(&CoverSet { path: Some(d.join("c.png").to_string_lossy().into_owned()) })).unwrap();
        let b = std::fs::read(&fl).unwrap();
        assert!(!has(&b, b"METADATA_BLOCK_PICTURE") && has(&b, &cover));
        assert!(crate::audioconv::probe(&ogg).decodes);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn midi_mkv_and_avi_are_read_only_with_a_reason() {
        let d = folder("ro");
        for (name, reason) in [("a.mid", "MIDI files have no tags"), ("b.MIDI", "MIDI files have no tags"),
            ("c.mkv", "Tags cannot be written to MKV or AVI files"), ("d.avi", "Tags cannot be written to MKV or AVI files")] {
            let p = d.join(name);
            std::fs::write(&p, b"not much").unwrap();
            let r = read(&p).unwrap();
            assert_eq!((r.writable, r.reason.as_deref(), r.has_cover), (false, Some(reason), false));
            assert!(write(&p, &set(&[("title", Some("x"))]), None).is_err());
            assert_eq!(super::cover(&p).unwrap(), None);
        }
        let p = d.join("e.wav");
        wav(&p);
        assert_eq!(read(&p).unwrap().reason.as_deref(), Some("Tags cannot be written to WAV files"));
        // a field this doesn't know, artist and author apart, a track not a number
        let mp3 = made(&d, crate::audioconv::Fmt::Mp3);
        assert!(write(&mp3, &set(&[("composer", Some("x"))]), None).is_err());
        assert!(write(&mp3, &set(&[("artist", Some("a")), ("author", Some("b"))]), None).is_err());
        assert!(write(&mp3, &set(&[("track", Some("three"))]), None).is_err());
        assert!(write(&mp3, &BTreeMap::new(), Some(&CoverSet { path: Some(p.to_string_lossy().into_owned()) })).unwrap_err().contains("is not a picture"));
        assert_eq!(pair_of("track", "3 of 12").unwrap(), (3, Some(12)));
        std::fs::remove_dir_all(&d).unwrap();
    }
}
