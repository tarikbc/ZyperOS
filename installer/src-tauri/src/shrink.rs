// Box art and video snaps from the player's game lists (esmedia.rs) made
// smaller on their way to the card, as the player's own scripts did with
// ImageMagick, pngquant and ffmpeg.
//
// Box art: shrunk to the size ZyperOS ever draws a cover at, its longest
// edge 512 (src/artshrink.c's ART_MAX_PX: the shelf card is 332x461, and a
// landscape cover can be drawn 464 wide), by averaging each area of pixels as
// artshrink.c does (image's thumbnail), never made larger; then a PNG's
// colours cut to a palette of 256 by imagequant, pngquant's own library, at
// the quality the level asks (pngquant's --quality min-max: one it can't
// reach that low keeps its colours, as pngquant leaves such a file alone).
// A copy no smaller than the file it came from is not used: the file goes
// as it is.
//
// A JPEG is always made a PNG so, whatever its size, and whether it comes
// out smaller or not: ZyperOS draws PNG covers (src/main.c starts its
// picture loader for PNG alone), so a .jpg on the card shows nothing.
//
// A PNG drawn at its own size already (512 or less on its longest edge)
// and of 256 colours already goes as it is, not tried: there is nothing
// left to take out of it. On a collection of those, trying them saved
// almost nothing (2 of 63 smaller, by 4.6 KB in all), while each over 512
// was a tenth to two fifths smaller. A small one of full colour is tried:
// the palette alone takes much of it.
//
// Each is made once: kept in the installer's cache by its path, size, time
// and level, so a second card takes them from there; and one that came out
// no smaller is remembered so (its `.same` beside where the copy would be),
// so it is not tried again.

use std::path::{Path, PathBuf};

use sha2::{Digest, Sha256};

/// The longest edge ZyperOS draws a cover at (src/artshrink.c, ART_MAX_PX)
pub const COVER_EDGE: u32 = 512;

/// How far box art is made smaller
#[derive(Clone, Copy, Debug, PartialEq, Eq, serde::Deserialize, serde::Serialize)]
#[serde(rename_all = "lowercase")]
pub enum CoverLevel {
    /// Shrunk to the size it is drawn at, every colour kept
    Lossless,
    /// And a palette, pngquant's quality 70-95
    Sharp,
    /// The player's own script's: pngquant's quality 40-60
    Balanced,
    /// pngquant's quality 20-45
    Smallest,
}

impl CoverLevel {
    /// pngquant's --quality min-max, None to keep every colour
    fn quality(self) -> Option<(u8, u8)> {
        match self {
            CoverLevel::Lossless => None,
            CoverLevel::Sharp => Some((70, 95)),
            CoverLevel::Balanced => Some((40, 60)),
            CoverLevel::Smallest => Some((20, 45)),
        }
    }
    fn name(self) -> &'static str {
        match self {
            CoverLevel::Lossless => "lossless",
            CoverLevel::Sharp => "sharp",
            CoverLevel::Balanced => "balanced",
            CoverLevel::Smallest => "smallest",
        }
    }
}

/// The name a made copy is kept under in `cache`: from the file's path, size
/// and time, and how it is made
fn kept(cache: &Path, src: &Path, how: &str, ext: &str) -> Result<PathBuf, String> {
    let m = std::fs::metadata(src).map_err(|e| format!("Reading {}: {e}", src.display()))?;
    let when = m.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map(|d| d.as_nanos()).unwrap_or(0);
    let mut h = Sha256::new();
    h.update(src.to_string_lossy().as_bytes());
    h.update(m.len().to_le_bytes());
    h.update(when.to_le_bytes());
    h.update(how.as_bytes());
    let hex: String = h.finalize().iter().take(16).map(|b| format!("{b:02x}")).collect();
    Ok(cache.join("media").join(format!("{hex}.{ext}")))
}

/// Where a made copy that came out no smaller is remembered: an empty file
/// beside where the copy would have been kept
fn same(to: &Path) -> PathBuf {
    to.with_extension("same")
}

/// That `to`'s copy came out no smaller, remembered
fn remember_same(to: &Path) -> Result<(), String> {
    keep(&same(to), &[])
}

/// A file's size
fn len(path: &Path) -> Result<u64, String> {
    std::fs::metadata(path).map(|m| m.len()).map_err(|e| format!("Reading {}: {e}", path.display()))
}

/// Writes `bytes` to `to` through a part file, so a stop half way leaves no
/// half a copy in the cache
fn keep(to: &Path, bytes: &[u8]) -> Result<(), String> {
    let dir = to.parent().ok_or("no folder")?;
    std::fs::create_dir_all(dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    let part = to.with_extension("part");
    std::fs::write(&part, bytes).map_err(|e| format!("Writing {}: {e}", part.display()))?;
    std::fs::rename(&part, to).map_err(|e| format!("Writing {}: {e}", to.display()))
}

/// Whether `p` is a JPEG by its name: a cover that goes on the card as a PNG
pub fn is_jpeg(p: &Path) -> bool {
    p.extension().map(|e| e.to_string_lossy().to_lowercase()).is_some_and(|e| e == "jpg" || e == "jpeg")
}

/// Box art `src` made smaller at `level`, kept in `cache`: the file to send
/// (`src` itself where no copy is smaller). A JPEG always a PNG
pub fn cover(src: &Path, level: CoverLevel, cache: &Path) -> Result<PathBuf, String> {
    let jpeg = is_jpeg(src);
    if !jpeg && !src.extension().is_some_and(|e| e.eq_ignore_ascii_case("png")) {
        return Ok(src.to_path_buf());
    }
    // Drawn at its own size and of 256 colours already: as it is (its
    // header only, read)
    if !jpeg && done_already(src)? {
        return Ok(src.to_path_buf());
    }
    let to = kept(cache, src, &format!("cover-{}", level.name()), "png")?;
    if to.is_file() {
        return Ok(to);
    }
    if !jpeg && same(&to).is_file() {
        return Ok(src.to_path_buf());
    }
    let made = cover_bytes(src, level)?;
    if !jpeg && made.len() as u64 >= len(src)? {
        remember_same(&to)?;
        return Ok(src.to_path_buf());
    }
    keep(&to, &made)?;
    Ok(to)
}

/// Whether PNG `src` is drawn at its own size (COVER_EDGE or less on its
/// longest edge) and of a palette already, by its header (IHDR: its width,
/// height and colour type, 3 for a palette's)
fn done_already(src: &Path) -> Result<bool, String> {
    use std::io::Read;
    let mut head = [0u8; 26];
    std::fs::File::open(src)
        .and_then(|mut f| f.read_exact(&mut head))
        .map_err(|e| format!("Reading {}: {e}", src.display()))?;
    if !png_head(&head) {
        return Err(format!("{} is not a PNG this can read", src.display()));
    }
    Ok(small_already(&head))
}

fn png_head(b: &[u8]) -> bool {
    b.len() >= 26 && b[..8] == *b"\x89PNG\r\n\x1a\n" && b[12..16] == *b"IHDR"
}

/// done_already, of a PNG's bytes (its header's are enough)
fn small_already(b: &[u8]) -> bool {
    let edge = |at: usize| u32::from_be_bytes(b[at..at + 4].try_into().unwrap());
    png_head(b) && edge(16).max(edge(20)) <= COVER_EDGE && b[25] == 3
}

/// The share of their size box art is left at, at each level (and
/// "original": none chosen, a JPEG a PNG all the same), PNGs and JPEGs
/// apart: from up to SAMPLE pictures of each, spread through all of them,
/// made as a copy would make them. A kind there is none of has none
#[derive(serde::Serialize, Clone, Debug, Default)]
pub struct CoverShares {
    pub png: std::collections::BTreeMap<&'static str, f64>,
    pub jpeg: std::collections::BTreeMap<&'static str, f64>,
}

const SAMPLE: usize = 24;

/// `list`: each picture as the source names it; `read` gives its bytes. One
/// that can't be read or drawn counts for nothing
pub fn cover_shares(list: &[String], read: &dyn Fn(&str) -> Result<Vec<u8>, String>) -> CoverShares {
    use rayon::prelude::*;
    let one = |jpeg: bool| {
        let all: Vec<&String> = list.iter().filter(|p| is_jpeg(Path::new(p)) == jpeg).collect();
        let n = all.len().min(SAMPLE);
        // (read in turn, a card being slowest read in several places at once; made side by side)
        let bytes: Vec<Vec<u8>> = (0..n).map(|i| all[(i * all.len() + all.len() / 2) / n]).filter_map(|p| read(p).ok()).collect();
        let levels = [None, Some(CoverLevel::Lossless), Some(CoverLevel::Sharp), Some(CoverLevel::Balanced), Some(CoverLevel::Smallest)];
        let made: Vec<(usize, Vec<usize>)> = bytes.par_iter().filter_map(|b| {
            let sizes: Result<Vec<usize>, String> = levels.iter().map(|l| Ok(cover_from(b, jpeg, *l)?.map_or(b.len(), |m| m.len()))).collect();
            sizes.ok().map(|s| (b.len(), s))
        }).collect();
        let raw: usize = made.iter().map(|m| m.0).sum();
        if raw == 0 {
            return Default::default();
        }
        levels.iter().enumerate()
            .map(|(k, l)| (l.map_or("original", CoverLevel::name), made.iter().map(|m| m.1[k]).sum::<usize>() as f64 / raw as f64)).collect()
    };
    CoverShares { png: one(false), jpeg: one(true) }
}

/// cover_shares' of the pictures `list` (each with its bytes), PNGs and
/// JPEGs as one, by how many bytes of each there are
pub fn covers_share(list: &[(PathBuf, u64)]) -> std::collections::BTreeMap<&'static str, f64> {
    let names: Vec<String> = list.iter().map(|f| f.0.to_string_lossy().into_owned()).collect();
    let s = cover_shares(&names, &|p| std::fs::read(p).map_err(|e| e.to_string()));
    let bytes = |jpeg: bool| list.iter().filter(|f| is_jpeg(&f.0) == jpeg).map(|f| f.1).sum::<u64>() as f64;
    let (png, jpeg) = (bytes(false), bytes(true));
    let mut out = std::collections::BTreeMap::new();
    for l in s.png.keys().chain(s.jpeg.keys()) {
        // (a kind that couldn't be read at all: as it is)
        out.insert(*l, (png * s.png.get(l).unwrap_or(&1.0) + jpeg * s.jpeg.get(l).unwrap_or(&1.0)) / (png + jpeg).max(1.0));
    }
    out
}

/// The size a picture of `w` by `h` is drawn at, at most: its longest edge
/// COVER_EDGE, never larger than it is
fn drawn(w: u32, h: u32) -> (u32, u32) {
    let long = w.max(h);
    if long <= COVER_EDGE {
        return (w, h);
    }
    let k = COVER_EDGE as f64 / long as f64;
    (((w as f64 * k).round() as u32).max(1), ((h as f64 * k).round() as u32).max(1))
}

fn cover_bytes(src: &Path, level: CoverLevel) -> Result<Vec<u8>, String> {
    let bytes = std::fs::read(src).map_err(|e| format!("Reading {}: {e}", src.display()))?;
    made_cover(&bytes, level).map_err(|e| format!("{}: {e}", src.display()))
}

/// Box art's `bytes` as the card is to have them, as `cover` has a file's:
/// made smaller at `level` (a JPEG always a PNG, at `Lossless` without a
/// level); None where they go as they are
pub fn cover_from(bytes: &[u8], jpeg: bool, level: Option<CoverLevel>) -> Result<Option<Vec<u8>>, String> {
    let Some(level) = level.or(jpeg.then_some(CoverLevel::Lossless)) else { return Ok(None) };
    if !jpeg && small_already(bytes) {
        return Ok(None);
    }
    let made = made_cover(bytes, level)?;
    Ok((jpeg || made.len() < bytes.len()).then_some(made))
}

fn made_cover(bytes: &[u8], level: CoverLevel) -> Result<Vec<u8>, String> {
    let img = image::load_from_memory(bytes).map_err(|e| format!("not a picture this can read: {e}"))?;
    let rgba = img.to_rgba8();
    let (w, h) = drawn(rgba.width(), rgba.height());
    let rgba = if (w, h) == rgba.dimensions() { rgba } else { image::imageops::thumbnail(&rgba, w, h) };
    let mut out = Vec::new();
    if let Some((min, max)) = level.quality() {
        if let Some(png) = paletted(&rgba, min, max)? {
            return Ok(png);
        }
    }
    let enc = image::codecs::png::PngEncoder::new_with_quality(&mut out, image::codecs::png::CompressionType::Best, image::codecs::png::FilterType::Adaptive);
    image::ImageEncoder::write_image(enc, rgba.as_raw(), w, h, image::ExtendedColorType::Rgba8)
        .map_err(|e| e.to_string())?;
    Ok(out)
}

/// A picture as a PNG of 256 colours or fewer, by imagequant at quality
/// min-max; None where it can't be made that good (pngquant's exit 99)
fn paletted(rgba: &image::RgbaImage, min: u8, max: u8) -> Result<Option<Vec<u8>>, String> {
    let (w, h) = rgba.dimensions();
    let px: Vec<imagequant::RGBA> = rgba.pixels().map(|p| imagequant::RGBA::new(p[0], p[1], p[2], p[3])).collect();
    let mut liq = imagequant::new();
    liq.set_quality(min, max).map_err(|e| e.to_string())?;
    let mut img = liq.new_image(&px[..], w as usize, h as usize, 0.0).map_err(|e| e.to_string())?;
    let mut res = match liq.quantize(&mut img) {
        Ok(r) => r,
        Err(imagequant::Error::QualityTooLow) => return Ok(None),
        Err(e) => return Err(e.to_string()),
    };
    res.set_dithering_level(1.0).map_err(|e| e.to_string())?;
    let (palette, indices) = res.remapped(&mut img).map_err(|e| e.to_string())?;
    let mut out = Vec::new();
    {
        let mut enc = png::Encoder::new(&mut out, w, h);
        enc.set_color(png::ColorType::Indexed);
        enc.set_depth(png::BitDepth::Eight);
        enc.set_compression(png::Compression::High);
        enc.set_palette(palette.iter().flat_map(|c| [c.r, c.g, c.b]).collect::<Vec<u8>>());
        let alpha: Vec<u8> = palette.iter().map(|c| c.a).collect();
        let keep = alpha.iter().rposition(|a| *a != 255).map(|i| i + 1).unwrap_or(0);
        if keep > 0 {
            enc.set_trns(alpha[..keep].to_vec());
        }
        let mut wr = enc.write_header().map_err(|e| e.to_string())?;
        wr.write_image_data(&indices).map_err(|e| e.to_string())?;
    }
    Ok(Some(out))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-shrink-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// A picture of flat areas, hard edges and a soft sky, as a cover has
    fn picture(w: u32, h: u32) -> image::RgbaImage {
        const INKS: [[u8; 3]; 6] = [[230, 40, 50], [20, 60, 190], [250, 210, 30], [255, 255, 255], [10, 10, 10], [40, 170, 80]];
        image::RgbaImage::from_fn(w, h, |x, y| {
            if y < h / 4 {
                return image::Rgba([90, 150, (200 + y * 55 / (h / 4)) as u8, 255]);
            }
            let c = INKS[((x / 61) + (y / 43) * 3) as usize % INKS.len()];
            image::Rgba([c[0], c[1], c[2], 255])
        })
    }

    #[test]
    fn a_cover_is_drawn_at_most_512_on_its_longest_edge() {
        assert_eq!(drawn(512, 731), (359, 512));
        assert_eq!(drawn(1000, 700), (512, 358));
        assert_eq!(drawn(300, 400), (300, 400), "never made larger");
    }

    #[test]
    fn a_png_cover_is_shrunk_paletted_and_kept() {
        let d = dir("png");
        let src = d.join("Sonic.png");
        picture(1000, 1400).save(&src).unwrap();
        let cache = d.join("cache");
        let made = cover(&src, CoverLevel::Balanced, &cache).unwrap();
        assert!(made.starts_with(&cache));
        let back = image::open(&made).unwrap();
        assert_eq!((back.width(), back.height()), (366, 512));
        assert!(std::fs::metadata(&made).unwrap().len() < std::fs::metadata(&src).unwrap().len());
        let dec = png::Decoder::new(std::io::BufReader::new(std::fs::File::open(&made).unwrap()));
        assert_eq!(dec.read_info().unwrap().info().color_type, png::ColorType::Indexed);
        // kept: the same file the second time
        assert_eq!(cover(&src, CoverLevel::Balanced, &cache).unwrap(), made);
        // Lossless: every colour kept, still the drawn size
        let full = cover(&src, CoverLevel::Lossless, &cache).unwrap();
        let dec = png::Decoder::new(std::io::BufReader::new(std::fs::File::open(&full).unwrap()));
        assert_eq!(dec.read_info().unwrap().info().color_type, png::ColorType::Rgba);
        std::fs::remove_dir_all(d).unwrap();
    }

    #[test]
    fn a_small_cover_of_256_colours_goes_as_it_is_untried_and_one_of_full_colour_is_paletted() {
        let d = dir("own");
        // a palette's already, from a cover made smaller before
        let full = d.join("Full.png");
        picture(400, 512).save(&full).unwrap();
        let once = cover(&full, CoverLevel::Balanced, &d.join("cache")).unwrap();
        assert_ne!(once, full, "full colour at its own size: paletted");
        assert!(std::fs::metadata(&once).unwrap().len() < std::fs::metadata(&full).unwrap().len());
        let src = d.join("Contra.png");
        std::fs::copy(&once, &src).unwrap();
        let cache = d.join("cache2");
        assert_eq!(cover(&src, CoverLevel::Smallest, &cache).unwrap(), src);
        assert!(!cache.exists(), "nothing made for it");
        std::fs::remove_dir_all(d).unwrap();
    }

    #[test]
    fn how_small_box_art_gets_is_told_from_a_sample() {
        let mut png = std::io::Cursor::new(Vec::new());
        picture(700, 900).write_to(&mut png, image::ImageFormat::Png).unwrap();
        let png = png.into_inner();
        let mut jpg = std::io::Cursor::new(Vec::new());
        image::DynamicImage::from(picture(300, 400)).to_rgb8().write_to(&mut jpg, image::ImageFormat::Jpeg).unwrap();
        let jpg = jpg.into_inner();
        let list: Vec<String> = (0..60).map(|i| format!("Imgs/{i}.{}", if i % 2 == 0 { "png" } else { "jpg" })).chain(["Imgs/bad.png".into()]).collect();
        let asked = std::cell::RefCell::new(0);
        let s = cover_shares(&list, &|p| {
            *asked.borrow_mut() += 1;
            if p.contains("bad") { Err("gone".into()) } else if p.ends_with("png") { Ok(png.clone()) } else { Ok(jpg.clone()) }
        });
        assert!(asked.into_inner() <= 2 * SAMPLE);
        // a PNG as it is without a level, and never larger; a JPEG is made a PNG all the same
        assert_eq!(s.png["original"], 1.0);
        // each level's share is what a copy at that level leaves of the picture
        for l in [CoverLevel::Lossless, CoverLevel::Sharp, CoverLevel::Balanced, CoverLevel::Smallest] {
            let left = cover_from(&png, false, Some(l)).unwrap().map_or(png.len(), |m| m.len());
            assert!((s.png[l.name()] - left as f64 / png.len() as f64).abs() < 1e-6 && s.png[l.name()] <= 1.0, "{s:?}");
        }
        assert_eq!(s.jpeg["original"], s.jpeg["lossless"]);
        let made = cover_from(&jpg, true, None).unwrap().unwrap();
        assert!((s.jpeg["original"] - made.len() as f64 / jpg.len() as f64).abs() < 1e-6);
        assert!(cover_shares(&[], &|_| Err("none".into())).png.is_empty());
    }

    #[test]
    fn a_cover_no_smaller_is_remembered_and_not_tried_again() {
        let d = dir("same");
        // 600 by 600 of 256 colours, every pixel any of them: shrunk,
        // Lossless keeps every colour the averaging makes, far more bytes
        let src = d.join("Noise.png");
        let mut seed = 7u32;
        let mut next = || {
            seed = seed.wrapping_mul(1_103_515_245).wrapping_add(12_345);
            (seed >> 16) as u8
        };
        let palette: Vec<u8> = (0..256 * 3).map(|_| next()).collect();
        let pixels: Vec<u8> = (0..600 * 600).map(|_| next()).collect();
        let mut enc = png::Encoder::new(std::io::BufWriter::new(std::fs::File::create(&src).unwrap()), 600, 600);
        enc.set_color(png::ColorType::Indexed);
        enc.set_palette(palette);
        enc.write_header().unwrap().write_image_data(&pixels).unwrap();
        let cache = d.join("cache");
        assert_eq!(cover(&src, CoverLevel::Lossless, &cache).unwrap(), src);
        let to = kept(&cache, &src, "cover-lossless", "png").unwrap();
        assert!(same(&to).is_file(), "remembered");
        assert!(!to.exists());
        // remembered: not made again (a copy kept there would be taken)
        std::fs::remove_file(same(&to)).unwrap();
        keep(&same(&to), &[]).unwrap();
        let before = std::fs::metadata(same(&to)).unwrap().modified().unwrap();
        assert_eq!(cover(&src, CoverLevel::Lossless, &cache).unwrap(), src);
        assert_eq!(std::fs::metadata(same(&to)).unwrap().modified().unwrap(), before);
        std::fs::remove_dir_all(d).unwrap();
    }

    #[test]
    fn a_jpeg_is_always_made_a_png_and_one_no_smaller_goes_as_it_is() {
        let d = dir("jpg");
        let src = d.join("Columns.jpg");
        image::DynamicImage::ImageRgba8(picture(900, 1200)).to_rgb8().save(&src).unwrap();
        let made = cover(&src, CoverLevel::Smallest, &d.join("cache")).unwrap();
        assert_eq!(made.extension().unwrap(), "png");
        assert_eq!(image::open(&made).unwrap().height(), 512);
        // small already, and a PNG no smaller than it: a PNG all the same
        let small = d.join("Tiny.jpg");
        let rgb = image::DynamicImage::ImageRgba8(picture(200, 280)).to_rgb8();
        let mut out = Vec::new();
        image::codecs::jpeg::JpegEncoder::new_with_quality(&mut out, 10).encode_image(&rgb).unwrap();
        std::fs::write(&small, out).unwrap();
        let png_of = cover(&small, CoverLevel::Lossless, &d.join("cache")).unwrap();
        assert_ne!(png_of, small);
        assert_eq!(image::ImageFormat::from_path(&png_of).unwrap(), image::ImageFormat::Png);
        assert_eq!(image::open(&png_of).unwrap().height(), 280);
        // one made already: no copy of it is smaller, so it goes as it is
        let png = d.join("Sonic.png");
        picture(900, 1200).save(&png).unwrap();
        let once = cover(&png, CoverLevel::Lossless, &d.join("cache")).unwrap();
        let again = d.join("Again.png");
        std::fs::copy(&once, &again).unwrap();
        assert_eq!(cover(&again, CoverLevel::Lossless, &d.join("cache2")).unwrap(), again);
        std::fs::remove_dir_all(d).unwrap();
    }
}

// ---- Video snaps ------------------------------------------------------------
//
// ZyperOS draws a snap at its own shape, its pixel aspect counted, in a
// texture of up to 640x480 (src/gamegrid.c's snap(), src/snapview.c's
// snapv_texture): so a snap is made to fit inside the level's box at the
// shape it is shown at, never stretched, padded or made larger; at 30 frames
// a second at most (a 60 fps snap's every other frame), H.264 with AAC
// sound, its index at the front so it starts at once.
//
// By ffmpeg with x264, the same on every computer: the installer carries
// its own (installer/tools/ffmpeg.sh, put inside the program by build.rs and
// unpacked once to the cache). A level asks x264 for a quality (its crf, as
// the player's own script did), not a size, so a snap that is small already
// stays small; and never for more bits a second than the original has, its
// picture's (x264's -maxrate) or its sound's (the player, 2026-12-18: "never
// recompress at a higher bitrate"). A copy no smaller than the original is
// not used: the original goes as it is.

/// How far videos are made smaller: the box each fits inside, x264's crf,
/// and its sound's bits a second
#[derive(Clone, Copy, Debug, PartialEq, Eq, serde::Deserialize, serde::Serialize)]
#[serde(rename_all = "lowercase")]
pub enum VideoLevel {
    Light,
    Balanced,
    Small,
    Smallest,
}

impl VideoLevel {
    pub fn how(self) -> How {
        let (bw, bh, crf, abr) = match self {
            VideoLevel::Light => (640, 480, 23, 128),
            VideoLevel::Balanced => (640, 480, 26, 96),
            VideoLevel::Small => (480, 360, 28, 96),
            // The player's own script's: 320x240, crf 28, 96k
            VideoLevel::Smallest => (320, 240, 28, 96),
        };
        How { bw, bh, crf, vmax: None, abr }
    }
    fn name(self) -> &'static str {
        match self {
            VideoLevel::Light => "light",
            VideoLevel::Balanced => "balanced",
            VideoLevel::Small => "small",
            VideoLevel::Smallest => "smallest",
        }
    }
}

/// How a video is made: the box it fits inside, x264's crf, the most bits a
/// second its picture may have (kbit/s, before the original's own), and its
/// sound's (kbit/s, at most the original's)
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct How {
    pub bw: u32,
    pub bh: u32,
    pub crf: u32,
    pub vmax: Option<u32>,
    pub abr: u32,
}

/// A picture of `w` by `h` (as shown) fitted inside `bw` by `bh`: never made
/// larger, each side even, as H.264 takes (the filter encode() gives ffmpeg
/// does the same)
#[cfg(test)]
fn fit(w: f64, h: f64, bw: u32, bh: u32) -> (u32, u32) {
    let k = (bw as f64 / w).min(bh as f64 / h).min(1.0);
    let even = |v: f64| ((v * k / 2.0).round() as u32 * 2).max(2);
    (even(w), even(h))
}

/// The installer's ffmpeg, put in its program by build.rs (none on Android)
#[cfg(not(target_os = "android"))]
const FFMPEG: &[u8] = include_bytes!(env!("ZYPEROS_FFMPEG"));

/// The encoder for videos, for the page: the installer's own ffmpeg
pub fn video_encoder() -> Option<String> {
    if cfg!(target_os = "android") {
        return None;
    }
    Some("ffmpeg".into())
}

/// A video the installer's ffmpeg reads, by its container (installer/tools/
/// ffmpeg.sh's demuxers): none on Android
pub fn film_reads(src: &Path) -> bool {
    const READS: &[&str] = &["mp4", "m4v", "mov", "3gp", "mkv", "webm", "avi", "divx", "ts", "m2ts", "mts", "mpg", "mpeg", "vob", "flv", "ogv", "ogm", "wmv", "asf"];
    !cfg!(target_os = "android") && src.extension().is_some_and(|e| READS.iter().any(|r| e.eq_ignore_ascii_case(r)))
}

/// The installer's ffmpeg, unpacked to `cache` once (named by its own hash,
/// so a new installer's is a new file)
#[cfg(not(target_os = "android"))]
fn ffmpeg(cache: &Path) -> Result<PathBuf, String> {
    // (one thread at a time: the copy's threads each make videos)
    static ONE: std::sync::Mutex<()> = std::sync::Mutex::new(());
    let _one = ONE.lock().map_err(|_| "ffmpeg's unpacking stopped halfway")?;
    let hex: String = Sha256::digest(FFMPEG)[..8].iter().map(|b| format!("{b:02x}")).collect();
    let name = if cfg!(windows) { "ffmpeg.exe" } else { "ffmpeg" };
    let to = cache.join("ffmpeg").join(hex).join(name);
    if to.is_file() && len(&to)? == FFMPEG.len() as u64 {
        return Ok(to);
    }
    let dir = to.parent().ok_or("no folder")?;
    std::fs::create_dir_all(dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    let part = dir.join(format!("{name}.part"));
    std::fs::write(&part, FFMPEG).map_err(|e| format!("Writing {}: {e}", part.display()))?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(&part, std::fs::Permissions::from_mode(0o755)).map_err(|e| format!("Making {} runnable: {e}", part.display()))?;
    }
    std::fs::rename(&part, &to).map_err(|e| format!("Writing {}: {e}", to.display()))?;
    Ok(to)
}

#[cfg(target_os = "android")]
fn ffmpeg(_cache: &Path) -> Result<PathBuf, String> {
    Err("Videos are not made smaller on Android".into())
}

/// What ffmpeg says of a video's first picture and first sound
#[derive(Debug, Default, PartialEq)]
struct Streams {
    /// The picture's bits a second (kbit/s), where the file gives them
    video_kbps: Option<u32>,
    /// The sound's bits a second (kbit/s), where the file gives them
    audio_kbps: Option<u32>,
    /// The sound is one channel
    mono: bool,
}

/// Streams from ffmpeg's report of its input (`ffmpeg -i`, on stderr): its
/// "Stream #0:n...: Video: ..., 80 kb/s" and "Audio: ..., mono, ..., 64
/// kb/s" lines, the first of each
fn streams(report: &str) -> Streams {
    let mut s = Streams::default();
    let kbps = |line: &str| {
        // ("80 kb/s", or "64 kb/s (default)" where the stream is marked)
        line.split(',').filter_map(|f| f.split_once(" kb/s")?.0.trim().parse::<u32>().ok()).next()
    };
    let (mut video, mut audio) = (false, false);
    for line in report.lines().map(str::trim).filter(|l| l.starts_with("Stream #")) {
        if !video && line.contains(": Video: ") && !line.contains("(attached pic)") {
            video = true;
            s.video_kbps = kbps(line);
        } else if !audio && line.contains(": Audio: ") {
            audio = true;
            s.audio_kbps = kbps(line);
            s.mono = line.split(',').any(|f| f.trim() == "mono");
        }
    }
    s
}

/// Video `src` made smaller at `level`, kept in `cache`: the file to send
/// (`src` itself where the copy is no smaller)
pub fn video(src: &Path, level: VideoLevel, cache: &Path) -> Result<PathBuf, String> {
    made(src, level.how(), &format!("x264-{}", level.name()), cache)
}

/// A film or an episode for the Videos part, made to fit inside `bw` by
/// `bh` (720p, 480p, or the handheld's screen): x264's crf 23, Light's, its
/// picture at most 900 kbit/s at 640x480 by its area, from 700 to 2,500
/// (720p); its sound at 128 kbit/s, as Light's
pub fn film(src: &Path, bw: u32, bh: u32, cache: &Path) -> Result<PathBuf, String> {
    let vmax = ((900.0 * (bw * bh) as f64 / (640.0 * 480.0)) as u32).clamp(700, 2500);
    made(src, How { bw, bh, crf: 23, vmax: Some(vmax), abr: 128 }, &format!("x264-film-{bw}x{bh}"), cache)
}

/// How many videos video_shares makes, to know the rest by
const VIDEO_SAMPLE: usize = 24;

/// The share of their size box art videos are left at, at each level: from
/// up to VIDEO_SAMPLE of `list` (each with its bytes), taken evenly through
/// their bytes, so a big one counts as much as its size, and made as a copy
/// would make them. Each one's kept (kept.rs). None where none could be made
pub fn video_shares(list: &[(PathBuf, u64)], cache: &Path) -> std::collections::BTreeMap<&'static str, f64> {
    use rayon::prelude::*;
    let levels = [VideoLevel::Light, VideoLevel::Balanced, VideoLevel::Small, VideoLevel::Smallest];
    let sample = by_bytes(list, VIDEO_SAMPLE);
    let made: Vec<(Vec<f64>, usize)> = sample.par_iter().filter_map(|(i, times)| {
        let (src, bytes) = &list[*i];
        crate::kept::of("video shares", &[src], || match levels.iter().map(|l| sample_share(src, *bytes, *l, cache)).collect::<Result<Vec<f64>, String>>() {
            Ok(s) => Some(s),
            Err(e) => {
                log_line!("a video's size made smaller: {}: {e}", src.display());
                None
            }
        }).filter(|s| s.len() == levels.len()).map(|s| (s, *times))
    }).collect();
    let n: usize = made.iter().map(|m| m.1).sum();
    if n == 0 {
        return Default::default();
    }
    levels.iter().enumerate().map(|(k, l)| (l.name(), made.iter().map(|(s, times)| s[k] * *times as f64).sum::<f64>() / n as f64)).collect()
}

/// `n` places taken evenly through the bytes of `list`, or every file where
/// there are no more: which file each is in, and how many are in it
fn by_bytes(list: &[(PathBuf, u64)], n: usize) -> Vec<(usize, usize)> {
    let total: u64 = list.iter().map(|f| f.1).sum();
    let mut out: Vec<(usize, usize)> = Vec::new();
    let (mut i, mut end) = (0, list.first().map_or(0, |f| f.1));
    for k in (0..n as u64).filter(|_| total > 0) {
        let at = total * (2 * k + 1) / (2 * n as u64);
        while at >= end {
            i += 1;
            end += list[i].1;
        }
        match out.last_mut() {
            Some((j, times)) if *j == i => *times += 1,
            _ => out.push((i, 1)),
        }
    }
    out
}

/// What a copy of `src` at `level` leaves of its `bytes`: made, looked at
/// and deleted; all of them where it comes out no smaller (made keeps `src`)
fn sample_share(src: &Path, bytes: u64, level: VideoLevel, cache: &Path) -> Result<f64, String> {
    let dir = cache.join("samples");
    std::fs::create_dir_all(&dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    let name: String = Sha256::digest(src.to_string_lossy().as_bytes())[..8].iter().map(|b| format!("{b:02x}")).collect();
    let to = dir.join(format!("{name}-{}.mp4", level.name()));
    let left = encode(src, &to, level.how(), cache).and_then(|_| len(&to));
    if to.exists() {
        std::fs::remove_file(&to).map_err(|e| format!("Removing {}: {e}", to.display()))?;
    }
    Ok((left? as f64 / bytes.max(1) as f64).min(1.0))
}

fn made(src: &Path, how: How, tag: &str, cache: &Path) -> Result<PathBuf, String> {
    let to = kept(cache, src, tag, "mp4")?;
    if to.is_file() {
        return Ok(to);
    }
    if same(&to).is_file() {
        return Ok(src.to_path_buf());
    }
    let dir = to.parent().ok_or("no folder")?;
    std::fs::create_dir_all(dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    let part = to.with_extension("part.mp4");
    if part.exists() {
        std::fs::remove_file(&part).map_err(|e| format!("Removing {}: {e}", part.display()))?;
    }
    if let Err(e) = encode(src, &part, how, cache) {
        if part.exists() {
            std::fs::remove_file(&part).map_err(|r| format!("{e}; removing {}: {r}", part.display()))?;
        }
        return Err(e);
    }
    if len(&part)? >= len(src)? {
        std::fs::remove_file(&part).map_err(|e| format!("Removing {}: {e}", part.display()))?;
        remember_same(&to)?;
        return Ok(src.to_path_buf());
    }
    std::fs::rename(&part, &to).map_err(|e| format!("Writing {}: {e}", to.display()))?;
    Ok(to)
}

/// ffmpeg without a console window of its own on Windows
fn command(ff: &Path) -> std::process::Command {
    #[allow(unused_mut)]
    let mut c = std::process::Command::new(ff);
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        c.creation_flags(0x0800_0000); // CREATE_NO_WINDOW
    }
    c
}

fn encode(src: &Path, out: &Path, how: How, cache: &Path) -> Result<(), String> {
    let ff = ffmpeg(cache)?;
    // What the original has: ffmpeg reports its input and, given no output,
    // says so and stops. Its first picture is its first video stream that is
    // no cover (0:V, as Streams reads it)
    let o = command(&ff).args(["-nostdin", "-hide_banner", "-i"]).arg(src).output().map_err(|e| format!("Running ffmpeg: {e}"))?;
    let had = streams(&String::from_utf8_lossy(&o.stderr));
    let How { bw, bh, crf, vmax, abr } = how;
    let vmax = match (vmax, had.video_kbps) {
        (Some(a), Some(b)) => Some(a.min(b)),
        (a, b) => a.or(b),
    };
    let abr = had.audio_kbps.map_or(abr, |k| abr.min(k)).max(8);
    let k = format!("min(1,min({bw}/(iw*sar),{bh}/ih))");
    let scale = format!("scale=w='max(2,trunc(iw*sar*{k}/2)*2)':h='max(2,trunc(ih*{k}/2)*2)',setsar=1,fps='min(30,source_fps)'");
    let mut c = command(&ff);
    c.args(["-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i"])
        .arg(src)
        .args(["-map", "0:V:0", "-map", "0:a:0?", "-sn", "-dn", "-vf", &scale, "-c:v", "libx264", "-preset", "medium", "-crf", &crf.to_string(), "-pix_fmt", "yuv420p"]);
    if let Some(v) = vmax {
        c.args(["-maxrate", &format!("{v}k"), "-bufsize", &format!("{}k", v * 2)]);
    }
    c.args(["-c:a", "aac", "-b:a", &format!("{abr}k"), "-ac", if had.mono { "1" } else { "2" }, "-movflags", "+faststart", "-f", "mp4"]).arg(out);
    let o = c.output().map_err(|e| format!("Running ffmpeg: {e}"))?;
    if !o.status.success() {
        let err = String::from_utf8_lossy(&o.stderr);
        return Err(format!("ffmpeg could not make it smaller: {}", err.lines().last().unwrap_or("")));
    }
    Ok(())
}

#[cfg(test)]
mod video_tests {
    use super::*;

    #[test]
    fn a_sample_taken_by_bytes() {
        let l = |b: &[u64]| b.iter().map(|n| (PathBuf::from("v"), *n)).collect::<Vec<_>>();
        assert_eq!(by_bytes(&l(&[10, 10, 10, 10]), 4), [(0, 1), (1, 1), (2, 1), (3, 1)]);
        // (one of half of all the bytes is half of the sample; one of none is never in it)
        assert_eq!(by_bytes(&l(&[0, 20, 10, 10]), 4), [(1, 2), (2, 1), (3, 1)]);
        assert_eq!(by_bytes(&l(&[5]), 3), [(0, 3)]);
        assert!(by_bytes(&l(&[]), 3).is_empty() && by_bytes(&l(&[0, 0]), 3).is_empty());
    }

    /// The videos in the folder ZYPEROS_TEST_VIDEOS names, by the sample
    #[test]
    #[ignore]
    fn real_videos_shares() {
        let dir = PathBuf::from(std::env::var("ZYPEROS_TEST_VIDEOS").expect("ZYPEROS_TEST_VIDEOS"));
        let mut list: Vec<(PathBuf, u64)> = std::fs::read_dir(&dir).unwrap().flatten().filter(|e| e.path().extension().is_some_and(|x| x == "mp4"))
            .map(|e| (e.path(), e.metadata().unwrap().len())).collect();
        list.sort();
        let t = std::time::Instant::now();
        let cache = std::env::temp_dir().join(format!("zyperos-video-shares-{}", std::process::id()));
        println!("{} videos: {:?} in {:.1?}", list.len(), video_shares(&list, &cache), t.elapsed());
        std::fs::remove_dir_all(&cache).unwrap();
    }

    #[test]
    fn a_video_fits_its_box_at_its_own_shape() {
        assert_eq!(fit(640.0, 480.0, 640, 480), (640, 480));
        assert_eq!(fit(480.0, 640.0, 640, 480), (360, 480), "3:4 stands upright in it");
        assert_eq!(fit(720.0, 480.0, 640, 480), (640, 426), "3:2 as wide and shorter");
        assert_eq!(fit(640.0, 480.0, 320, 240), (320, 240));
        assert_eq!(fit(256.0, 224.0, 640, 480), (256, 224), "never made larger");
    }

    #[test]
    fn ffmpegs_report_gives_each_streams_bits_a_second() {
        let report = "Input #0, mov,mp4,m4a,3gp,3g2,mj2, from 'a.mp4':\n  Duration: 00:00:30.03, start: 0.000000, bitrate: 151 kb/s\n  \
            Stream #0:0[0x1](und): Video: h264 (High) (avc1 / 0x31637661), yuv420p(progressive), 640x480 [SAR 1:1 DAR 4:3], 80 kb/s, 30 fps, 30 tbr, 15360 tbn (default)\n  \
            Stream #0:1[0x2](und): Audio: mp3 (mp3float) (mp4a / 0x6134706D), 44100 Hz, stereo, fltp, 64 kb/s (default)\n";
        assert_eq!(streams(report), Streams { video_kbps: Some(80), audio_kbps: Some(64), mono: false });
        // An MKV gives no stream's bits a second; a cover picture is no video
        let mkv = "  Stream #0:0: Video: mjpeg (Baseline), yuvj420p, 300x300, 90k tbr (attached pic)\n  \
            Stream #0:1(eng): Video: hevc (Main), yuv420p(tv), 1920x1080, SAR 1:1 DAR 16:9, 23.98 fps (default)\n  \
            Stream #0:2(eng): Audio: ac3, 48000 Hz, 5.1(side), fltp, 640 kb/s (default)\n  Stream #0:3(jpn): Audio: aac (LC), 48000 Hz, mono, fltp\n";
        assert_eq!(streams(mkv), Streams { video_kbps: None, audio_kbps: Some(640), mono: false });
        assert!(streams("  Stream #0:0: Audio: aac (LC), 22050 Hz, mono, fltp, 32 kb/s\n").mono);
    }

    #[cfg(not(target_os = "android"))]
    #[test]
    fn the_installers_ffmpeg_unpacks_once_and_runs() {
        let cache = std::env::temp_dir().join(format!("zyperos-ffmpeg-test-{}", std::process::id()));
        let ff = ffmpeg(&cache).unwrap();
        let when = std::fs::metadata(&ff).unwrap().modified().unwrap();
        assert_eq!(ffmpeg(&cache).unwrap(), ff);
        assert_eq!(std::fs::metadata(&ff).unwrap().modified().unwrap(), when, "unpacked once");
        let o = command(&ff).args(["-hide_banner", "-encoders"]).output().unwrap();
        let text = String::from_utf8_lossy(&o.stdout);
        assert!(text.contains("libx264") && text.contains(" aac "), "{text}");
        std::fs::remove_dir_all(&cache).unwrap();
    }

    /// A film in the folder ZYPEROS_TEST_VIDEOS names (film.mp4, 1280x720,
    /// and film.mkv, the same in an MKV) made to fit a 640x480 screen, its
    /// length kept; and each one's bitrate read for the page's estimate
    /// (audio.rs's scan)
    #[test]
    #[ignore]
    fn a_film_is_made_to_fit_the_screen() {
        let dir = PathBuf::from(std::env::var("ZYPEROS_TEST_VIDEOS").expect("ZYPEROS_TEST_VIDEOS"));
        let cache = dir.join("cache-film");
        let _ = std::fs::remove_dir_all(&cache);
        for name in ["film.mp4", "film.mkv"] {
            let src = dir.join(name);
            let made = film(&src, 640, 480, &cache).unwrap();
            assert_ne!(made, src);
            let (a, b) = (std::fs::metadata(&src).unwrap().len(), std::fs::metadata(&made).unwrap().len());
            assert!(b < a / 3, "{name}: {a} -> {b}");
            let line = std::process::Command::new("ffprobe")
                .args(["-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height:format=duration", "-of", "csv=p=0"])
                .arg(&made).output().unwrap();
            let text = String::from_utf8_lossy(&line.stdout);
            assert!(text.starts_with("640,360"), "{name}: {text}");
            let secs: f64 = text.lines().last().unwrap().trim().parse().unwrap();
            assert!((secs - 8.0).abs() < 0.2, "{name}: {secs}");
        }
        let items = crate::audio::scan(crate::audio::Kind::Videos, &[dir.join("film.mp4").display().to_string(), dir.join("film.mkv").display().to_string()], None);
        for it in &items {
            let t = &it.tracks[0];
            // 8 MB over 8 seconds: about 8,000 kbit/s
            assert!(t.kbps.is_some_and(|k| (7500..8500).contains(&k)), "{}: {:?}", t.rel, t.kbps);
        }
        assert_eq!(items.len(), 2);
        let _ = std::fs::remove_dir_all(&cache);
    }

    /// Snaps in the folder ZYPEROS_TEST_VIDEOS names (wide.mp4, 640x480 at
    /// 60 fps; upright.mp4, 480x640; sar.mp4, 720x480 at 8:9) made smaller,
    /// each to its shape, at most 30 fps
    #[test]
    #[ignore]
    fn videos_are_made_smaller_each_at_its_shape() {
        let dir = PathBuf::from(std::env::var("ZYPEROS_TEST_VIDEOS").expect("ZYPEROS_TEST_VIDEOS"));
        let cache = dir.join("cache");
        let _ = std::fs::remove_dir_all(&cache);
        for (name, level, want) in [("wide.mp4", VideoLevel::Balanced, (640, 480)), ("upright.mp4", VideoLevel::Balanced, (360, 480)),
                                    ("sar.mp4", VideoLevel::Balanced, (640, 480)), ("wide.mp4", VideoLevel::Smallest, (320, 240))] {
            let src = dir.join(name);
            let t = std::time::Instant::now();
            let made = video(&src, level, &cache).unwrap();
            assert_ne!(made, src, "{name} made smaller");
            let probe = std::process::Command::new("ffprobe")
                .args(["-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height,avg_frame_rate,sample_aspect_ratio,profile", "-of", "csv=p=0"])
                .arg(&made).output().unwrap();
            let line = String::from_utf8_lossy(&probe.stdout).trim().to_string();
            let a = std::fs::metadata(&src).unwrap().len();
            let b = std::fs::metadata(&made).unwrap().len();
            log_line!("{name} {level:?}: {line}, {a} -> {b} bytes in {:?}", t.elapsed());
            let f: Vec<&str> = line.split(',').collect();
            assert_eq!((f[1].parse::<u32>().unwrap(), f[2].parse::<u32>().unwrap()), want, "{name}");
            let fps: Vec<f64> = f[4].split('/').map(|x| x.parse().unwrap()).collect();
            assert!(fps[0] / fps[1] <= 30.5, "{name}: {}", f[4]);
        }
    }

    /// A box-art snap of few bits a second already (ZYPEROS_TEST_LOW_VIDEO:
    /// 640x480, about 80 kbit/s of picture and 64 of sound, as a list's
    /// snaps often are) made smaller at every level, its picture and its
    /// sound each at no more bits a second than the original's
    #[test]
    #[ignore]
    fn a_small_snap_is_made_smaller_never_at_more_bits_a_second() {
        let src = PathBuf::from(std::env::var("ZYPEROS_TEST_LOW_VIDEO").expect("ZYPEROS_TEST_LOW_VIDEO"));
        let rates = |p: &Path| {
            let o = std::process::Command::new("ffprobe").args(["-v", "error", "-show_entries", "stream=codec_type,bit_rate", "-of", "csv=p=0"]).arg(p).output().unwrap();
            let t = String::from_utf8_lossy(&o.stdout).to_string();
            let of = |k: &str| t.lines().find(|l| l.starts_with(k)).and_then(|l| l.split(',').nth(1)?.trim().parse::<u64>().ok()).unwrap();
            (of("video"), of("audio"))
        };
        let (v0, a0) = rates(&src);
        for level in [VideoLevel::Light, VideoLevel::Balanced, VideoLevel::Small, VideoLevel::Smallest] {
            let cache = std::env::temp_dir().join(format!("zyperos-low-video-{level:?}"));
            let _ = std::fs::remove_dir_all(&cache);
            let t = std::time::Instant::now();
            let made = video(&src, level, &cache).unwrap();
            let (a, b) = (std::fs::metadata(&src).unwrap().len(), std::fs::metadata(&made).unwrap().len());
            let (v, au) = rates(&made);
            log_line!("{level:?}: {a} -> {b} bytes, picture {v0} -> {v}, sound {a0} -> {au}, in {:?}", t.elapsed());
            assert_ne!(made, src, "{level:?} made it smaller");
            assert!(v <= v0 * 105 / 100 && au <= a0 * 105 / 100, "{level:?}: picture {v0} -> {v}, sound {a0} -> {au}");
            let _ = std::fs::remove_dir_all(&cache);
        }
    }
}
