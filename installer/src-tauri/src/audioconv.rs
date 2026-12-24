//! Audio made smaller, or into a format its part plays (Menu Music plays MP3
//! and Ogg, src/bgm.c's bgm_is_track): decoded by Symphonia a packet at a
//! time (a ten-hour audiobook never sits in memory whole), its sample rate
//! brought down to 48 kHz or under where it is above, more than two channels
//! mixed to two, then encoded to Ogg Vorbis (vorbis_rs, as Beehive's packager
//! encodes a .hive's music) or MP3 (LAME), at an average bitrate.
//!
//! A song's tags and its front cover go with it: the handheld's Music app
//! sorts by artist and album and shows the cover (src/mp4c.c reads "title",
//! "artist" and "album"). Ogg as Vorbis comments, the cover as a
//! METADATA_BLOCK_PICTURE; MP3 as an ID3v2.3 tag, the cover an APIC frame.
//!
//! What is made is kept in a folder of the computer's cache, named by the
//! file (its path, size and time) and what it was made into, so Compress now
//! and the copy after make each file once.

use std::fs::File;
use std::io::{BufWriter, Seek, SeekFrom, Write};
use std::num::{NonZeroU32, NonZeroU8};
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use symphonia::core::audio::{SampleBuffer, SignalSpec};
use symphonia::core::codecs::{DecoderOptions, CODEC_TYPE_ALAC, CODEC_TYPE_FLAC, CODEC_TYPE_NULL};
use symphonia::core::errors::Error as SymError;
use symphonia::core::formats::{FormatOptions, FormatReader};
use symphonia::core::io::MediaSourceStream;
use symphonia::core::meta::{MetadataOptions, MetadataRevision, StandardTagKey, StandardVisualKey};
use symphonia::core::probe::Hint;

/// What a file is made into
#[derive(Serialize, Deserialize, Clone, Copy, Debug, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum Fmt {
    Mp3,
    Ogg,
}

impl Fmt {
    pub fn ext(self) -> &'static str {
        match self {
            Fmt::Mp3 => "mp3",
            Fmt::Ogg => "ogg",
        }
    }
}

#[derive(Serialize, Deserialize, Clone, Copy, Debug, PartialEq, Eq)]
pub struct Target {
    pub fmt: Fmt,
    pub kbps: u32,
}

/// The bitrates LAME takes (its Bitrate), each a choice can name
const MP3_RATES: [u32; 9] = [32, 48, 64, 96, 128, 160, 192, 256, 320];

/// A file looked at: its average bitrate where its length is known, whether
/// it is lossless (FLAC, ALAC, WAV), whether Symphonia decodes it (Opus and
/// WMA it doesn't: those can only be copied as they are)
#[derive(Serialize, serde::Deserialize, Clone, Copy, Debug, Default, PartialEq)]
pub struct Probe {
    pub kbps: Option<u32>,
    /// Its length, where its header says it
    pub secs: Option<f64>,
    pub lossless: bool,
    pub decodes: bool,
}

fn ext_of(p: &Path) -> String {
    p.extension().map(|e| e.to_string_lossy().to_lowercase()).unwrap_or_default()
}

fn open(path: &Path) -> Result<symphonia::core::probe::ProbeResult, String> {
    let file = File::open(path).map_err(|e| format!("Reading {}: {e}", path.display()))?;
    let mss = MediaSourceStream::new(Box::new(file), Default::default());
    let mut hint = Hint::new();
    hint.with_extension(&ext_of(path));
    symphonia::default::get_probe()
        .format(&hint, mss, &FormatOptions { enable_gapless: true, ..Default::default() }, &MetadataOptions::default())
        .map_err(|e| format!("{} cannot be read as audio: {e}", name_of(path)))
}

fn name_of(p: &Path) -> String {
    p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default()
}

/// Its bitrate, lossless or not, and whether it decodes: from its header,
/// or for a stream that doesn't say how long it is (an MP3 with no Xing
/// header), from its first packets
pub fn probe(path: &Path) -> Probe {
    let ext = ext_of(path);
    let bytes = std::fs::metadata(path).map(|m| m.len()).unwrap_or(0);
    let Ok(mut p) = open(path) else { return Probe::default() };
    let Some(track) = p.format.tracks().iter().find(|t| t.codec_params.codec != CODEC_TYPE_NULL).cloned() else { return Probe::default() };
    let cp = &track.codec_params;
    let lossless = cp.codec == CODEC_TYPE_FLAC || cp.codec == CODEC_TYPE_ALAC || ext == "wav";
    let decodes = symphonia::default::get_codecs().make(cp, &DecoderOptions::default()).is_ok();
    let secs = match (cp.n_frames, cp.sample_rate) {
        (Some(n), Some(r)) if n > 0 && r > 0 => Some(n as f64 / r as f64),
        _ => None,
    };
    let kbps = match secs {
        Some(s) if s > 0.5 => Some((bytes as f64 * 8.0 / s / 1000.0).round() as u32),
        // its first packets' bytes over their length
        _ => {
            let (tb, mut n, mut dur) = (cp.time_base, 0u64, 0u64);
            for _ in 0..200 {
                match p.format.next_packet() {
                    Ok(pk) if pk.track_id() == track.id => { n += pk.data.len() as u64; dur += pk.dur; }
                    Ok(_) => {}
                    Err(_) => break,
                }
            }
            match tb {
                Some(tb) if dur > 0 => {
                    let t = tb.calc_time(dur);
                    let s = t.seconds as f64 + t.frac;
                    (s > 0.0).then(|| (n as f64 * 8.0 / s / 1000.0).round() as u32)
                }
                _ => None,
            }
        }
    };
    Probe { kbps, secs, lossless, decodes }
}

/// The tags kept: (Vorbis comment name, ID3v2.3 frame) for each
const TAGS: &[(StandardTagKey, &str, &str)] = &[
    (StandardTagKey::TrackTitle, "TITLE", "TIT2"),
    (StandardTagKey::Artist, "ARTIST", "TPE1"),
    (StandardTagKey::Album, "ALBUM", "TALB"),
    (StandardTagKey::AlbumArtist, "ALBUMARTIST", "TPE2"),
    (StandardTagKey::TrackNumber, "TRACKNUMBER", "TRCK"),
    (StandardTagKey::DiscNumber, "DISCNUMBER", "TPOS"),
    (StandardTagKey::Date, "DATE", "TYER"),
    (StandardTagKey::Genre, "GENRE", "TCON"),
    (StandardTagKey::Composer, "COMPOSER", "TCOM"),
];

#[derive(Default, Debug, PartialEq)]
struct Tags {
    text: Vec<(StandardTagKey, String)>,
    /// The front cover (or the first picture): its media type and bytes
    cover: Option<(String, Vec<u8>)>,
}

fn take_tags(rev: &MetadataRevision, into: &mut Tags) {
    for t in rev.tags() {
        let Some(k) = t.std_key else { continue };
        if TAGS.iter().any(|(x, _, _)| *x == k) && !into.text.iter().any(|(x, _)| *x == k) {
            let v = t.value.to_string();
            if !v.trim().is_empty() {
                into.text.push((k, v));
            }
        }
    }
    if into.cover.is_none() {
        let vs = rev.visuals();
        if let Some(v) = vs.iter().find(|v| v.usage == Some(StandardVisualKey::FrontCover)).or(vs.first()) {
            into.cover = Some((v.media_type.clone(), v.data.to_vec()));
        }
    }
}

/// A sample rate above 48 kHz brought down by a whole factor (88.2 and
/// 176.4 kHz to 44.1, 96 and 192 kHz to 48), through a windowed-sinc
/// low-pass, a channel at a time, its history kept between blocks
struct Down {
    m: usize,
    taps: Vec<f32>,
    hist: Vec<Vec<f32>>,
    phase: usize,
}

impl Down {
    fn new(m: usize, channels: usize) -> Down {
        let n = 32 * m + 1;
        let fc = 0.45 / m as f64;
        let mid = (n / 2) as f64;
        let taps: Vec<f64> = (0..n)
            .map(|i| {
                let x = i as f64 - mid;
                let sinc = if x == 0.0 { 2.0 * fc } else { (2.0 * std::f64::consts::PI * fc * x).sin() / (std::f64::consts::PI * x) };
                let w = 0.42 - 0.5 * (2.0 * std::f64::consts::PI * i as f64 / (n - 1) as f64).cos()
                    + 0.08 * (4.0 * std::f64::consts::PI * i as f64 / (n - 1) as f64).cos();
                sinc * w
            })
            .collect();
        let sum: f64 = taps.iter().sum();
        Down { m, taps: taps.iter().map(|t| (t / sum) as f32).collect(), hist: vec![vec![0.0; n - 1]; channels], phase: 0 }
    }

    /// `planar` in, at the full rate; out, one sample in m
    fn run(&mut self, planar: &[Vec<f32>]) -> Vec<Vec<f32>> {
        let n = self.taps.len();
        let mut out = vec![Vec::new(); planar.len()];
        let len = planar.first().map_or(0, |c| c.len());
        for (c, input) in planar.iter().enumerate() {
            let mut buf = std::mem::take(&mut self.hist[c]);
            buf.extend_from_slice(input);
            let mut i = self.phase;
            while i < len {
                // the output sample at input i: taps over buf[i .. i + n]
                let s: f32 = self.taps.iter().zip(&buf[i..i + n]).map(|(t, x)| t * x).sum();
                out[c].push(s);
                i += self.m;
            }
            self.hist[c] = buf[len..].to_vec();
        }
        self.phase = (self.phase + self.m - len % self.m) % self.m;
        out
    }
}

/// The rate it is encoded at, and the factor down to it
fn rate_for(rate: u32) -> Result<(u32, usize), String> {
    if rate <= 48000 {
        return Ok((rate, 1));
    }
    for base in [48000, 44100] {
        if rate.is_multiple_of(base) {
            return Ok((base, (rate / base) as usize));
        }
    }
    Err(format!("Its sample rate, {rate} Hz, is not one this can bring down."))
}

/// Interleaved samples into one or two planar channels: more than two
/// mixed down (front left and right, the centre and the rest half each, as
/// ITU-R BS.775 mixes 5.1 to stereo, scaled so it doesn't clip)
fn planar(interleaved: &[f32], channels: usize) -> Vec<Vec<f32>> {
    let frames = interleaved.len() / channels.max(1);
    match channels {
        1 => vec![interleaved.to_vec()],
        2 => {
            let (mut l, mut r) = (Vec::with_capacity(frames), Vec::with_capacity(frames));
            for f in interleaved.as_chunks::<2>().0 {
                l.push(f[0]);
                r.push(f[1]);
            }
            vec![l, r]
        }
        _ => {
            let (mut l, mut r) = (Vec::with_capacity(frames), Vec::with_capacity(frames));
            let k = 0.707_f32;
            for f in interleaved.chunks_exact(channels) {
                let c = if channels > 2 { f[2] } else { 0.0 };
                let (sl, sr) = if channels >= 6 { (f[4], f[5]) } else if channels >= 5 { (f[3], f[4]) } else { (0.0, 0.0) };
                l.push((f[0] + k * c + k * sl) / (1.0 + 2.0 * k));
                r.push((f[1] + k * c + k * sr) / (1.0 + 2.0 * k));
            }
            vec![l, r]
        }
    }
}

enum Enc {
    Ogg(Box<vorbis_rs::VorbisEncoder<BufWriter<File>>>),
    Mp3 { enc: mp3lame_encoder::Encoder, out: BufWriter<File>, buf: Vec<u8>, tag_at: u64, lame_at: u64 },
}

impl Enc {
    fn block(&mut self, p: &[Vec<f32>]) -> Result<(), String> {
        if p.first().is_none_or(|c| c.is_empty()) {
            return Ok(());
        }
        match self {
            Enc::Ogg(e) => e.encode_audio_block(p).map_err(|e| format!("Encoding Ogg: {e}")),
            Enc::Mp3 { enc, out, buf, .. } => {
                // (the crate writes into the Vec's room, and LAME takes a
                // buffer of no size as one without a limit: room first, as
                // much as LAME's docs say it may need)
                buf.clear();
                buf.reserve(mp3lame_encoder::max_required_buffer_size(p[0].len()));
                let r = if p.len() == 1 {
                    enc.encode_to_vec(mp3lame_encoder::MonoPcm(&p[0][..]), buf)
                } else {
                    enc.encode_to_vec(mp3lame_encoder::DualPcm { left: &p[0][..], right: &p[1][..] }, buf)
                };
                r.map_err(|e| format!("Encoding MP3: {e:?}"))?;
                out.write_all(buf).map_err(|e| format!("Writing: {e}"))
            }
        }
    }

    fn finish(self) -> Result<(), String> {
        match self {
            Enc::Ogg(e) => {
                let mut w = e.finish().map_err(|e| format!("Encoding Ogg: {e}"))?;
                w.flush().map_err(|e| format!("Writing: {e}"))
            }
            Enc::Mp3 { mut enc, mut out, mut buf, tag_at, lame_at } => {
                buf.clear();
                buf.reserve(7200);
                enc.flush_to_vec::<mp3lame_encoder::FlushNoGap>(&mut buf).map_err(|e| format!("Encoding MP3: {e:?}"))?;
                out.write_all(&buf).map_err(|e| format!("Writing: {e}"))?;
                // LAME's Info frame, in the place it kept for it: the
                // song's length and its gapless padding for players
                if enc.lame_tag_size() > 0 {
                    let mut tag = Vec::with_capacity(enc.lame_tag_size());
                    if enc.lame_tag_encode_to_vec(&mut tag).is_some() {
                        out.seek(SeekFrom::Start(tag_at + lame_at)).map_err(|e| format!("Writing: {e}"))?;
                        out.write_all(&tag).map_err(|e| format!("Writing: {e}"))?;
                    }
                }
                out.flush().map_err(|e| format!("Writing: {e}"))
            }
        }
    }
}

/// A FLAC picture block's bytes, base64'd, as a METADATA_BLOCK_PICTURE
/// comment carries a cover in an Ogg Vorbis file
fn picture_block(mime: &str, data: &[u8]) -> String {
    let mut b = Vec::with_capacity(data.len() + 64);
    b.extend_from_slice(&3u32.to_be_bytes()); // front cover
    b.extend_from_slice(&(mime.len() as u32).to_be_bytes());
    b.extend_from_slice(mime.as_bytes());
    b.extend_from_slice(&0u32.to_be_bytes()); // no description
    for _ in 0..4 {
        b.extend_from_slice(&0u32.to_be_bytes()); // width, height, depth, colours: unknown
    }
    b.extend_from_slice(&(data.len() as u32).to_be_bytes());
    b.extend_from_slice(data);
    base64(&b)
}

pub(crate) fn base64(b: &[u8]) -> String {
    const A: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut s = String::with_capacity(b.len().div_ceil(3) * 4);
    for c in b.chunks(3) {
        let n = (c[0] as u32) << 16 | (*c.get(1).unwrap_or(&0) as u32) << 8 | *c.get(2).unwrap_or(&0) as u32;
        for i in 0..4 {
            s.push(if i <= c.len() { A[(n >> (18 - 6 * i) & 63) as usize] as char } else { '=' });
        }
    }
    s
}

fn id3_tag(tags: &Tags) -> Result<Vec<u8>, String> {
    use id3::TagLike;
    let mut t = id3::Tag::new();
    for (k, v) in &tags.text {
        if let Some((_, _, frame)) = TAGS.iter().find(|(x, _, _)| x == k) {
            t.set_text(*frame, v.clone());
        }
    }
    if let Some((mime, data)) = &tags.cover {
        t.add_frame(id3::frame::Picture { mime_type: mime.clone(), picture_type: id3::frame::PictureType::CoverFront, description: String::new(), data: data.clone() });
    }
    let mut out = Vec::new();
    if !tags.text.is_empty() || tags.cover.is_some() {
        t.write_to(&mut out, id3::Version::Id3v23).map_err(|e| format!("Writing its tags: {e}"))?;
    }
    Ok(out)
}

/// `src` made into `to` at `out`. `cancelled` is asked between packets
pub fn convert(src: &Path, to: Target, out: &Path, cancelled: &dyn Fn() -> bool) -> Result<(), String> {
    let mut p = open(src)?;
    let track = p.format.tracks().iter().find(|t| t.codec_params.codec != CODEC_TYPE_NULL).cloned()
        .ok_or_else(|| format!("{} has no sound in it.", name_of(src)))?;
    let mut dec = symphonia::default::get_codecs().make(&track.codec_params, &DecoderOptions::default())
        .map_err(|e| format!("{} cannot be decoded here: {e}", name_of(src)))?;
    let mut tags = Tags::default();
    if let Some(m) = p.metadata.get() {
        if let Some(r) = m.current() {
            take_tags(r, &mut tags);
        }
    }
    let format: &mut Box<dyn FormatReader> = &mut p.format;
    if let Some(r) = format.metadata().current() {
        take_tags(r, &mut tags);
    }
    let rate = track.codec_params.sample_rate.ok_or_else(|| format!("{} does not say its sample rate.", name_of(src)))?;
    let (out_rate, m) = rate_for(rate)?;
    let in_ch = track.codec_params.channels.map(|c| c.count()).unwrap_or(2);
    let ch = in_ch.min(2);
    let mut down = (m > 1).then(|| Down::new(m, ch));

    let file = File::create(out).map_err(|e| format!("Writing {}: {e}", out.display()))?;
    let mut w = BufWriter::new(file);
    let mut enc = match to.fmt {
        Fmt::Ogg => {
            let mut b = vorbis_rs::VorbisEncoderBuilder::new_with_serial(
                NonZeroU32::new(out_rate).ok_or("no rate")?, NonZeroU8::new(ch as u8).ok_or("no channels")?, w, 0x5A59_5045);
            b.bitrate_management_strategy(vorbis_rs::VorbisBitrateManagementStrategy::Abr {
                average_bitrate: NonZeroU32::new(to.kbps * 1000).ok_or("no bitrate")?,
            });
            for (k, v) in &tags.text {
                if let Some((_, name, _)) = TAGS.iter().find(|(x, _, _)| x == k) {
                    b.comment_tag(*name, v.as_str()).map_err(|e| format!("Writing its tags: {e}"))?;
                }
            }
            if let Some((mime, data)) = &tags.cover {
                b.comment_tag("METADATA_BLOCK_PICTURE", picture_block(mime, data)).map_err(|e| format!("Writing its cover: {e}"))?;
            }
            Enc::Ogg(Box::new(b.build().map_err(|e| format!("Starting the Ogg encoder: {e}"))?))
        }
        Fmt::Mp3 => {
            use mp3lame_encoder::{Bitrate::*, Builder, Quality};
            let br = match to.kbps {
                ..=32 => Kbps32, 33..=48 => Kbps48, 49..=64 => Kbps64, 65..=96 => Kbps96, 97..=128 => Kbps128,
                129..=160 => Kbps160, 161..=192 => Kbps192, 193..=256 => Kbps256, _ => Kbps320,
            };
            let mut b = Builder::new().ok_or("LAME could not start.")?;
            b.set_num_channels(ch as u8).map_err(|e| format!("LAME: {e:?}"))?;
            b.set_sample_rate(out_rate).map_err(|e| format!("LAME: {e:?}"))?;
            b.set_brate(br).map_err(|e| format!("LAME: {e:?}"))?;
            b.set_quality(Quality::Good).map_err(|e| format!("LAME: {e:?}"))?;
            b.set_to_write_vbr_tag(true).map_err(|e| format!("LAME: {e:?}"))?;
            let enc = b.build().map_err(|e| format!("LAME could not start: {e:?}"))?;
            let tag = id3_tag(&tags)?;
            w.write_all(&tag).map_err(|e| format!("Writing: {e}"))?;
            // (LAME keeps the first frame's room for its Info frame)
            Enc::Mp3 { enc, out: w, buf: Vec::new(), tag_at: tag.len() as u64, lame_at: 0 }
        }
    };

    let mut sb: Option<(SampleBuffer<f32>, SignalSpec)> = None;
    loop {
        if cancelled() {
            return Err("cancelled".into());
        }
        let pk = match p.format.next_packet() {
            Ok(pk) => pk,
            Err(SymError::IoError(e)) if e.kind() == std::io::ErrorKind::UnexpectedEof => break,
            Err(SymError::ResetRequired) => break,
            Err(e) => return Err(format!("Reading {}: {e}", name_of(src))),
        };
        if pk.track_id() != track.id {
            continue;
        }
        let buf = match dec.decode(&pk) {
            Ok(b) => b,
            // a damaged packet: skipped, as players skip it
            Err(SymError::DecodeError(_)) => continue,
            Err(e) => return Err(format!("Decoding {}: {e}", name_of(src))),
        };
        let spec = *buf.spec();
        let cap = buf.capacity() as u64;
        if sb.as_ref().is_none_or(|(s, sp)| s.capacity() < cap as usize * sp.channels.count() || *sp != spec) {
            sb = Some((SampleBuffer::<f32>::new(cap, spec), spec));
        }
        let (s, _) = sb.as_mut().unwrap();
        s.copy_interleaved_ref(buf);
        let pl = planar(s.samples(), spec.channels.count());
        let pl = match down.as_mut() { Some(d) => d.run(&pl), None => pl };
        enc.block(&pl)?;
    }
    enc.finish()
}

/// Where what `src` is made into is kept: named by the file and the target
fn kept(cache: &Path, src: &Path, to: Target) -> Result<PathBuf, String> {
    let m = std::fs::metadata(src).map_err(|e| format!("Reading {}: {e}", src.display()))?;
    let t = m.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map_or(0, |d| d.as_secs());
    let mut h = Sha256::new();
    h.update(src.to_string_lossy().as_bytes());
    h.update(m.len().to_le_bytes());
    h.update(t.to_le_bytes());
    h.update(format!("{:?}-{}", to.fmt, to.kbps).as_bytes());
    let key: String = h.finalize().iter().take(12).map(|b| format!("{b:02x}")).collect();
    Ok(cache.join("audio-made").join(format!("{key}.{}", to.fmt.ext())))
}

/// What `src` goes to the card as, made into `to`: None when it is kept as
/// it is (its own bitrate no higher than asked, or what's made no smaller).
/// `must`: its part can't play it as it is (Menu Music), so it is made
/// whatever its size, at no more than its own bitrate
pub fn make(src: &Path, to: Target, must: bool, cache: &Path, cancelled: &dyn Fn() -> bool) -> Result<Option<PathBuf>, String> {
    let pr = probe(src);
    if !pr.decodes {
        return if must { Err(format!("{} cannot be decoded here, so it cannot be converted.", name_of(src))) } else { Ok(None) };
    }
    let mut to = to;
    if let Some(own) = pr.kbps {
        if !must && own <= to.kbps {
            return Ok(None);
        }
        // never above what the file has
        if must && own < to.kbps {
            to.kbps = match to.fmt {
                Fmt::Mp3 => MP3_RATES.iter().rev().copied().find(|r| *r <= own.max(MP3_RATES[0])).unwrap_or(MP3_RATES[0]),
                Fmt::Ogg => own.max(48),
            };
        }
    }
    let at = kept(cache, src, to)?;
    if at.is_file() {
        return Ok(Some(at));
    }
    let same = at.with_extension("same");
    if !must && same.is_file() {
        return Ok(None);
    }
    let dir = at.parent().ok_or("no folder")?;
    std::fs::create_dir_all(dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    let part = at.with_extension(format!("part.{}", to.fmt.ext()));
    let r = convert(src, to, &part, cancelled);
    if let Err(e) = r {
        let _ = std::fs::remove_file(&part);
        return Err(e);
    }
    let len = |p: &Path| std::fs::metadata(p).map(|m| m.len()).unwrap_or(0);
    if !must && len(&part) >= len(src) {
        let _ = std::fs::remove_file(&part);
        std::fs::write(&same, b"").map_err(|e| format!("Writing {}: {e}", same.display()))?;
        return Ok(None);
    }
    std::fs::rename(&part, &at).map_err(|e| format!("Writing {}: {e}", at.display()))?;
    Ok(Some(at))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn folder(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-audioconv-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// A WAV of `secs` of a 440 Hz tone at `rate`, `ch` channels
    fn wav(path: &Path, rate: u32, ch: u16, secs: f32) {
        let n = (rate as f32 * secs) as u32;
        let mut b = Vec::new();
        let data = n * ch as u32 * 2;
        b.extend_from_slice(b"RIFF");
        b.extend_from_slice(&(36 + data).to_le_bytes());
        b.extend_from_slice(b"WAVEfmt ");
        b.extend_from_slice(&16u32.to_le_bytes());
        b.extend_from_slice(&1u16.to_le_bytes());
        b.extend_from_slice(&ch.to_le_bytes());
        b.extend_from_slice(&rate.to_le_bytes());
        b.extend_from_slice(&(rate * ch as u32 * 2).to_le_bytes());
        b.extend_from_slice(&(ch * 2).to_le_bytes());
        b.extend_from_slice(&16u16.to_le_bytes());
        b.extend_from_slice(b"data");
        b.extend_from_slice(&data.to_le_bytes());
        for i in 0..n {
            let v = ((i as f32 / rate as f32 * 440.0 * std::f32::consts::TAU).sin() * 8000.0) as i16;
            for _ in 0..ch {
                b.extend_from_slice(&v.to_le_bytes());
            }
        }
        std::fs::write(path, b).unwrap();
    }

    fn secs_of(path: &Path) -> f64 {
        // decoded whole, its frames counted
        let mut p = open(path).unwrap();
        let t = p.format.default_track().unwrap().clone();
        let mut dec = symphonia::default::get_codecs().make(&t.codec_params, &DecoderOptions::default()).unwrap();
        let (mut frames, mut rate) = (0u64, 0u32);
        while let Ok(pk) = p.format.next_packet() {
            if let Ok(b) = dec.decode(&pk) {
                frames += b.frames() as u64;
                rate = b.spec().rate;
            }
        }
        frames as f64 / rate as f64
    }

    #[test]
    fn a_wav_made_into_ogg_and_mp3_plays_as_long_and_is_smaller() {
        let d = folder("both");
        let src = d.join("tone.wav");
        wav(&src, 44100, 2, 3.0);
        let pr = probe(&src);
        assert!(pr.lossless && pr.decodes && pr.kbps.unwrap() > 1300, "{pr:?}");
        for fmt in [Fmt::Ogg, Fmt::Mp3] {
            let out = d.join(format!("tone.{}", fmt.ext()));
            convert(&src, Target { fmt, kbps: 128 }, &out, &|| false).unwrap();
            let len = std::fs::metadata(&out).unwrap().len();
            assert!(len < std::fs::metadata(&src).unwrap().len() / 5, "{fmt:?} {len}");
            let s = secs_of(&out);
            assert!((s - 3.0).abs() < 0.1, "{fmt:?} plays {s} s");
            let p = probe(&out);
            assert!(p.decodes && !p.lossless, "{fmt:?} {p:?}");
        }
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_96_khz_file_comes_down_to_48_and_more_than_two_channels_to_two() {
        let d = folder("down");
        let src = d.join("hi.wav");
        wav(&src, 96000, 6, 1.0);
        let out = d.join("hi.ogg");
        convert(&src, Target { fmt: Fmt::Ogg, kbps: 96 }, &out, &|| false).unwrap();
        let p = open(&out).unwrap();
        let cp = &p.format.default_track().unwrap().codec_params;
        assert_eq!((cp.sample_rate, cp.channels.unwrap().count()), (Some(48000), 2));
        assert!((secs_of(&out) - 1.0).abs() < 0.05);
        assert!(rate_for(50000).is_err());
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn its_tags_and_cover_go_with_it() {
        use id3::TagLike;
        let d = folder("tags");
        let wavf = d.join("a.wav");
        wav(&wavf, 44100, 2, 1.0);
        let mp3 = d.join("a.mp3");
        convert(&wavf, Target { fmt: Fmt::Mp3, kbps: 192 }, &mp3, &|| false).unwrap();
        // tags put on the MP3, then it made into Ogg
        let mut t = id3::Tag::new();
        t.set_title("Morning");
        t.set_artist("Beck");
        t.set_album("Morning Phase");
        t.set_track(2);
        t.add_frame(id3::frame::Picture { mime_type: "image/png".into(), picture_type: id3::frame::PictureType::CoverFront, description: String::new(), data: vec![1, 2, 3] });
        t.write_to_path(&mp3, id3::Version::Id3v23).unwrap();
        let ogg = d.join("a.ogg");
        convert(&mp3, Target { fmt: Fmt::Ogg, kbps: 96 }, &ogg, &|| false).unwrap();
        let mut p = open(&ogg).unwrap();
        let mut got = Tags::default();
        if let Some(r) = p.format.metadata().current() {
            take_tags(r, &mut got);
        }
        let text = |k| got.text.iter().find(|(x, _)| *x == k).map(|(_, v)| v.clone());
        assert_eq!(text(StandardTagKey::TrackTitle).as_deref(), Some("Morning"));
        assert_eq!(text(StandardTagKey::Artist).as_deref(), Some("Beck"));
        assert_eq!(text(StandardTagKey::Album).as_deref(), Some("Morning Phase"));
        assert_eq!(got.cover, Some(("image/png".to_string(), vec![1, 2, 3])));
        // and back to MP3: an ID3 tag with them
        let back = d.join("b.mp3");
        convert(&ogg, Target { fmt: Fmt::Mp3, kbps: 128 }, &back, &|| false).unwrap();
        let t = id3::Tag::read_from_path(&back).unwrap();
        assert_eq!((t.title(), t.artist(), t.album(), t.track()), (Some("Morning"), Some("Beck"), Some("Morning Phase"), Some(2)));
        assert_eq!(t.pictures().next().map(|p| p.data.clone()), Some(vec![1, 2, 3]));
        assert!((secs_of(&back) - 1.0).abs() < 0.1);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_file_already_small_is_kept_and_one_that_must_change_is_made() {
        let d = folder("make");
        let src = d.join("t.wav");
        wav(&src, 44100, 2, 2.0);
        let cache = d.join("cache");
        let made = make(&src, Target { fmt: Fmt::Ogg, kbps: 96 }, false, &cache, &|| false).unwrap().unwrap();
        assert!(made.starts_with(cache.join("audio-made")) && made.extension().unwrap() == "ogg");
        // made once: the second asks finds it
        let t0 = std::fs::metadata(&made).unwrap().modified().unwrap();
        let again = make(&src, Target { fmt: Fmt::Ogg, kbps: 96 }, false, &cache, &|| false).unwrap().unwrap();
        assert_eq!((again.clone(), std::fs::metadata(&again).unwrap().modified().unwrap()), (made.clone(), t0));
        // an MP3 at 128 kbps asked for 192: kept; Menu Music's must, capped at its own
        let mp3 = d.join("t.mp3");
        convert(&src, Target { fmt: Fmt::Mp3, kbps: 128 }, &mp3, &|| false).unwrap();
        assert_eq!(make(&mp3, Target { fmt: Fmt::Mp3, kbps: 192 }, false, &cache, &|| false).unwrap(), None);
        let ogg = make(&mp3, Target { fmt: Fmt::Ogg, kbps: 192 }, true, &cache, &|| false).unwrap().unwrap();
        assert!(std::fs::metadata(&ogg).unwrap().len() < std::fs::metadata(&mp3).unwrap().len() * 3 / 2);
        assert!(make(&src, Target { fmt: Fmt::Ogg, kbps: 96 }, false, &d.join("c2"), &|| true).is_err(), "stopped");
        assert_eq!(base64(b"Man"), "TWFu");
        assert_eq!(base64(b"Ma"), "TWE=");
        std::fs::remove_dir_all(&d).unwrap();
    }
}
