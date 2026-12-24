//! A game's Saves section's changes, made at Save to Card: a save file
//! added, a state added to a slot, a backup restored. Nothing is lost: what
//! a change takes the place of is kept beside it as a backup (<name>.bak,
//! then .bak2..., as the Migration Assistant keeps the older of two saves,
//! migcopy.rs), which the handheld never reads (src/storage.c reads only
//! <base>.<slot>.state and .bmp), and a restore swaps a file with its
//! backup, so restoring again undoes it. A state's picture
//! (<base>.<slot>.bmp, src/gamedel.c) goes with it, with the same ending.

use std::path::Path;

use crate::cardinfo::{self, picture_of, STATES};

/// A path below the card the page names, checked: a save's or a state's,
/// nothing outside Saves/ and the states folder, no "..", no absolute path
fn below(rel: &str) -> Result<&str, String> {
    let ok = (rel.starts_with("Saves/") || rel.starts_with(&format!("{STATES}/")))
        && !rel.split('/').any(|p| p.is_empty() || p == "." || p == "..")
        && !rel.contains('\\');
    if ok { Ok(rel) } else { Err(format!("Not a save's place: {rel}")) }
}

/// A free backup ending for every one of `names` in `dir`: .bak, then .bak2...
fn free_end(dir: &Path, names: &[&str]) -> String {
    let free = |end: &str| names.iter().all(|n| !dir.join(format!("{n}{end}")).exists());
    if free(".bak") {
        return ".bak".into();
    }
    (2..).map(|n| format!(".bak{n}")).find(|e| free(e)).expect("a free name")
}

/// `from` copied to `to` through a .part beside it, its size checked, then put in place
fn put(from: &Path, to: &Path) -> Result<(), String> {
    let part = to.with_file_name(format!("{}.part", to.file_name().unwrap().to_string_lossy()));
    let r = (|| {
        let n = std::fs::copy(from, &part).map_err(|e| format!("{}: {e}", from.display()))?;
        let want = std::fs::metadata(from).map_err(|e| e.to_string())?.len();
        if n != want {
            return Err(format!("{}: {n} of {want} bytes copied", to.display()));
        }
        std::fs::File::open(&part).and_then(|f| f.sync_all()).map_err(|e| e.to_string())?;
        std::fs::rename(&part, to).map_err(|e| format!("{}: {e}", to.display()))
    })();
    if r.is_err() {
        let _ = std::fs::remove_file(&part);
    }
    r
}

/// The files at `rels` (below `volume`, in one folder) kept as backups, all with one ending; those not there skipped
fn keep_as_backups(volume: &Path, rels: &[String]) -> Result<(), String> {
    let there: Vec<&String> = rels.iter().filter(|r| volume.join(r).is_file()).collect();
    let Some(first) = there.first() else { return Ok(()) };
    let dir = volume.join(first.rsplit_once('/').map_or("", |(d, _)| d));
    let names: Vec<&str> = there.iter().map(|r| r.rsplit('/').next().unwrap()).collect();
    let end = free_end(&dir, &names);
    for n in names {
        std::fs::rename(dir.join(n), dir.join(format!("{n}{end}"))).map_err(|e| format!("{n}: {e}"))?;
    }
    Ok(())
}

/// Where a game's battery save goes: where it has one (the handheld reads Saves/<console>/ first, then Saves/:
/// src/syncd.c, syncd_save_dir), else flat in Saves/ by its stem, where the handheld writes a game's first save
/// (src/dsv.h), a DS game's .dsv as DraStic's
fn save_place(volume: &Path, folder: &str, file: &str, from: &Path) -> String {
    // (its save, never the cartridge clock beside it, .rtc; the console's folder's first, as the handheld reads)
    let have: Vec<String> = cardinfo::saves_of(volume, folder, file, "", false).into_iter()
        .filter(|s| s.kind == "battery" && !s.path.ends_with(".rtc")).map(|s| s.path).collect();
    if let Some(p) = have.iter().find(|p| p.starts_with(&format!("Saves/{folder}/"))).or(have.first()) {
        return p.clone();
    }
    let stem = cardinfo::stem(cardinfo::base(file));
    let dsv = from.extension().is_some_and(|e| e.eq_ignore_ascii_case("dsv"));
    format!("Saves/{stem}.{}", if dsv { "dsv" } else { "srm" })
}

/// A save file added to a game: the one it has kept as a backup. Its path below the card
pub fn add_save(volume: &Path, folder: &str, file: &str, from: &Path) -> Result<String, String> {
    let rel = save_place(volume, folder, file, from);
    let to = volume.join(&rel);
    std::fs::create_dir_all(to.parent().unwrap()).map_err(|e| e.to_string())?;
    keep_as_backups(volume, std::slice::from_ref(&rel))?;
    put(from, &to)?;
    Ok(rel)
}

/// A state added to a game's slot (auto, 1-6), with its picture when one is given (a .bmp as it is, a .png or
/// .jpg made a .bmp, as the handheld reads it): the state there, and its picture, kept as backups
#[allow(clippy::too_many_arguments)]
pub fn add_state(volume: &Path, folder: &str, file: &str, name: &str, hooked: bool, slot: &str, from: &Path,
                 picture: Option<&Path>) -> Result<String, String> {
    if !matches!(slot, "auto" | "1" | "2" | "3" | "4" | "5" | "6") {
        return Err(format!("Not a state slot: {slot}"));
    }
    let base = cardinfo::state_base(file, name, hooked);
    let rel = format!("{STATES}/{folder}/{base}.{slot}.state");
    let pic = picture_of(&rel).unwrap();
    let to = volume.join(&rel);
    std::fs::create_dir_all(to.parent().unwrap()).map_err(|e| e.to_string())?;
    keep_as_backups(volume, &[rel.clone(), pic.clone()])?;
    put(from, &to)?;
    if let Some(p) = picture {
        let bmp = p.extension().is_some_and(|e| e.eq_ignore_ascii_case("bmp"));
        if bmp {
            put(p, &volume.join(&pic))?;
        } else {
            let img = image::open(p).map_err(|e| format!("{}: {e}", p.display()))?;
            let part = volume.join(format!("{pic}.part"));
            img.to_rgb8().save_with_format(&part, image::ImageFormat::Bmp).map_err(|e| format!("{}: {e}", p.display()))?;
            std::fs::rename(&part, volume.join(&pic)).map_err(|e| e.to_string())?;
        }
    }
    Ok(rel)
}

/// Where a save or state named for the game's file `was` is now the game's file is `file` (a rename made first
/// at the same Save to Card moves them, cardrn.rs): the same place, its name's start the game's new one
pub fn moved(path: &str, was: &str, file: &str, name: &str, hooked: bool) -> Result<String, String> {
    if was == file {
        return Ok(path.to_string());
    }
    let key = |f: &str| if path.starts_with("Saves/") { cardinfo::stem(cardinfo::base(f)).to_string() } else { cardinfo::state_base(f, name, hooked).to_string() };
    let (dir, last) = path.rsplit_once('/').ok_or_else(|| format!("Not a save's place: {path}"))?;
    let rest = last.strip_prefix(&key(was)).ok_or_else(|| format!("{path} is not {was}'s"))?;
    Ok(format!("{dir}/{}{rest}", key(file)))
}

/// A save or state swapped with its backup `backup` (<path>.bak...), its picture with it: restoring again undoes it
pub fn restore(volume: &Path, path: &str, backup: &str) -> Result<(), String> {
    let path = below(path)?;
    let backup = below(backup)?;
    let end = backup.strip_prefix(path).filter(|e| *e == ".bak" || e.strip_prefix(".bak").is_some_and(|n| n.parse::<u32>().is_ok_and(|n| n >= 2)))
        .ok_or_else(|| format!("{backup} is not a backup of {path}"))?;
    let swap = |a: &str, b: &str| -> Result<(), String> {
        let (pa, pb) = (volume.join(a), volume.join(b));
        match (pa.is_file(), pb.is_file()) {
            (true, true) => {
                let tmp = volume.join(format!("{a}.swap"));
                std::fs::rename(&pa, &tmp).map_err(|e| format!("{a}: {e}"))?;
                std::fs::rename(&pb, &pa).map_err(|e| format!("{b}: {e}"))?;
                std::fs::rename(&tmp, &pb).map_err(|e| format!("{a}: {e}"))
            }
            (true, false) => std::fs::rename(&pa, &pb).map_err(|e| format!("{a}: {e}")),
            (false, true) => std::fs::rename(&pb, &pa).map_err(|e| format!("{b}: {e}")),
            (false, false) => Ok(()),
        }
    };
    if !volume.join(backup).is_file() {
        return Err(format!("{backup} is not on the card"));
    }
    swap(path, backup)?;
    if let Some(pic) = picture_of(path) {
        swap(&pic, &format!("{pic}{end}"))?;
    }
    Ok(())
}

/// A state's picture on the card, made a PNG for the page
pub fn picture_png(volume: &Path, rel: &str) -> Result<Vec<u8>, String> {
    let rel = below(rel)?;
    if !rel.contains(".bmp") {
        return Err(format!("Not a state's picture: {rel}"));
    }
    png_of(&volume.join(rel))
}

/// A picture on this computer (a .bmp, .png or .jpg), as a PNG for the page
pub fn png_of(p: &Path) -> Result<Vec<u8>, String> {
    let img = image::ImageReader::open(p).map_err(|e| format!("{}: {e}", p.display()))?
        .with_guessed_format().map_err(|e| e.to_string())?
        .decode().map_err(|e| format!("{}: {e}", p.display()))?;
    let mut out = std::io::Cursor::new(Vec::new());
    img.write_to(&mut out, image::ImageFormat::Png).map_err(|e| e.to_string())?;
    Ok(out.into_inner())
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A card of its own for each test, emptied first, gone when dropped
    struct Card(std::path::PathBuf);
    impl Card {
        fn path(&self) -> &Path {
            &self.0
        }
    }
    impl Drop for Card {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }
    fn card(name: &str) -> Card {
        let d = std::env::temp_dir().join(format!("zyperos-cardsaves-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        Card(d)
    }
    fn write(v: &Path, rel: &str, b: &[u8]) {
        let p = v.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, b).unwrap();
    }
    fn read(v: &Path, rel: &str) -> Vec<u8> {
        std::fs::read(v.join(rel)).unwrap()
    }

    #[test]
    fn a_save_added_keeps_the_one_there() {
        let t = card("savethere");
        let v = t.path();
        write(v, "Roms/Game Boy Advance (GBA)/Golden Sun.gba", b"rom");
        write(v, "Saves/Game Boy Advance (GBA)/Golden Sun.srm", b"old");
        write(v, "Saves/Game Boy Advance (GBA)/Golden Sun.srm.bak", b"older");
        let from = v.join("picked.sav");
        std::fs::write(&from, b"new").unwrap();
        let rel = add_save(v, "Game Boy Advance (GBA)", "Golden Sun.gba", &from).unwrap();
        assert_eq!(rel, "Saves/Game Boy Advance (GBA)/Golden Sun.srm");
        assert_eq!(read(v, &rel), b"new");
        assert_eq!(read(v, "Saves/Game Boy Advance (GBA)/Golden Sun.srm.bak"), b"older");
        assert_eq!(read(v, "Saves/Game Boy Advance (GBA)/Golden Sun.srm.bak2"), b"old");
        // restored: the backup in its place, and back again
        restore(v, &rel, "Saves/Game Boy Advance (GBA)/Golden Sun.srm.bak2").unwrap();
        assert_eq!(read(v, &rel), b"old");
        assert_eq!(read(v, "Saves/Game Boy Advance (GBA)/Golden Sun.srm.bak2"), b"new");
        restore(v, &rel, "Saves/Game Boy Advance (GBA)/Golden Sun.srm.bak2").unwrap();
        assert_eq!(read(v, &rel), b"new");
        // the section lists both backups, oldest name first
        let s = cardinfo::saves_of(v, "Game Boy Advance (GBA)", "Golden Sun.gba", "Golden Sun", false);
        let names: Vec<_> = s[0].backups.iter().map(|b| b.path.rsplit('/').next().unwrap().to_string()).collect();
        assert_eq!(names, ["Golden Sun.srm.bak", "Golden Sun.srm.bak2"]);
    }

    #[test]
    fn a_game_with_no_save_gets_one_flat_in_saves() {
        let t = card("gamefolder");
        let v = t.path();
        let from = v.join("x.srm");
        std::fs::write(&from, b"s").unwrap();
        // a clock alone isn't its save
        write(v, "Saves/Super Nintendo (SFC)/Chrono Trigger.rtc", b"clock");
        assert_eq!(add_save(v, "Super Nintendo (SFC)", "Chrono Trigger.sfc", &from).unwrap(), "Saves/Chrono Trigger.srm");
        assert_eq!(read(v, "Saves/Super Nintendo (SFC)/Chrono Trigger.rtc"), b"clock");
        // one in the console's folder too: that one, which the handheld reads
        write(v, "Saves/Super Nintendo (SFC)/Chrono Trigger.srm", b"synced");
        assert_eq!(add_save(v, "Super Nintendo (SFC)", "Chrono Trigger.sfc", &from).unwrap(), "Saves/Super Nintendo (SFC)/Chrono Trigger.srm");
    }

    #[test]
    fn a_state_added_keeps_the_one_there_with_its_picture() {
        let t = card("statepicture");
        let v = t.path();
        let dir = format!("{STATES}/Super Nintendo (SFC)");
        write(v, &format!("{dir}/Chrono Trigger.sfc.1.state"), b"old state");
        write(v, &format!("{dir}/Chrono Trigger.sfc.1.bmp"), b"old picture");
        let from = v.join("x.state");
        std::fs::write(&from, b"new state").unwrap();
        let png = v.join("x.png");
        image::RgbImage::new(4, 3).save(&png).unwrap();
        let rel = add_state(v, "Super Nintendo (SFC)", "Chrono Trigger.sfc", "Chrono Trigger", false, "1", &from, Some(&png)).unwrap();
        assert_eq!(rel, format!("{dir}/Chrono Trigger.sfc.1.state"));
        assert_eq!(read(v, &rel), b"new state");
        assert_eq!(read(v, &format!("{dir}/Chrono Trigger.sfc.1.state.bak")), b"old state");
        assert_eq!(read(v, &format!("{dir}/Chrono Trigger.sfc.1.bmp.bak")), b"old picture");
        // the new picture a BMP the handheld reads, the page shown a PNG of it
        assert_eq!(&read(v, &format!("{dir}/Chrono Trigger.sfc.1.bmp"))[..2], b"BM");
        assert_eq!(&picture_png(v, &format!("{dir}/Chrono Trigger.sfc.1.bmp")).unwrap()[1..4], b"PNG");
        // listed with its picture and its backup's
        let s = cardinfo::saves_of(v, "Super Nintendo (SFC)", "Chrono Trigger.sfc", "Chrono Trigger", false);
        let one = s.iter().find(|s| s.kind == "1").unwrap();
        assert_eq!(one.picture.as_deref(), Some(format!("{dir}/Chrono Trigger.sfc.1.bmp").as_str()));
        assert_eq!(one.backups[0].picture.as_deref(), Some(format!("{dir}/Chrono Trigger.sfc.1.bmp.bak").as_str()));
        // restored: both swap back
        restore(v, &rel, &format!("{rel}.bak")).unwrap();
        assert_eq!(read(v, &rel), b"old state");
        assert_eq!(read(v, &format!("{dir}/Chrono Trigger.sfc.1.bmp")), b"old picture");
    }

    #[test]
    fn nothing_outside_the_saves_is_touched() {
        let t = card("outsidetouched");
        let v = t.path();
        assert!(restore(v, "Roms/x.sfc", "Roms/x.sfc.bak").is_err());
        assert!(restore(v, "Saves/../Roms/x", "Saves/../Roms/x.bak").is_err());
        assert!(restore(v, "Saves/x.srm", "Saves/y.srm").is_err());
        assert!(add_state(v, "SNES", "x.sfc", "x", false, "undo", &v.join("a"), None).is_err());
        assert!(picture_png(v, "Saves/x.srm").is_err());
    }

    #[test]
    fn a_rename_first_moves_what_is_restored() {
        assert_eq!(moved("Saves/GBA/Old.srm.bak", "Old.gba", "New.gba", "New", false).unwrap(), "Saves/GBA/New.srm.bak");
        assert_eq!(moved(&format!("{STATES}/SNES/Old.sfc.2.state"), "Old.sfc", "New.sfc", "New", false).unwrap(),
                   format!("{STATES}/SNES/New.sfc.2.state"));
        assert_eq!(moved("Saves/GBA/Old.srm", "Old.gba", "Old.gba", "Old", false).unwrap(), "Saves/GBA/Old.srm");
        assert!(moved("Saves/GBA/Other.srm", "Old.gba", "New.gba", "New", false).is_err());
    }
}
