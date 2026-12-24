//! Every Card feature on a real ZyperOS card, through the code the app's
//! commands call: a test game copied on, read, changed, renamed, replaced,
//! compressed, given box art, copied to this computer, deleted. Nothing of
//! the card's own games is touched. Run by hand with the card in:
//!
//!   CARD=/Volumes/ZYPEROS HIVE_A=<a .hive> HIVE_B=<another .hive>
//!   CHD=<a Sega CD .chd> cargo test -- --ignored --nocapture a_real_cards_features

use std::path::{Path, PathBuf};
use std::sync::atomic::AtomicBool;

use crate::{art, cardbak, carddel, cardcomp, cardgames, cardinfo, cardrep, cardrn, cardset};

const TAG: &str = "SEGACD";

/// The details Edit keeps as they were
mod cardlib_details {
    pub struct D { pub developer: String, pub players: String, pub genres: String, pub synopsis: String, pub es: String }
}
const FOLDER: &str = "Sega CD";

fn var(k: &str) -> PathBuf {
    PathBuf::from(std::env::var(k).unwrap_or_else(|_| panic!("{k}")))
}

fn find(v: &Path, file: &str) -> Option<cardgames::CardGame> {
    cardgames::list(v).into_iter().find(|g| g.folder == FOLDER && g.file == file)
}

fn step(what: &str) {
    println!("--- {what}");
}

#[test]
#[ignore]
fn a_real_cards_features() {
    let v = var("CARD");
    let stop = AtomicBool::new(false);
    let shelf = v.join("Roms").join(FOLDER);
    let tag = crate::games::SHELVES.iter().find(|s| s.folder == FOLDER).map(|s| s.tag).expect("Sega CD's tag");
    assert_eq!(tag, TAG, "the shelf's tag");
    let file = "ZZ Card Test (USA).hive";
    let _ = std::fs::remove_file(shelf.join(file));

    step("a test game on the card");
    std::fs::copy(var("HIVE_A"), shelf.join(file)).unwrap();
    let g = find(&v, file).expect("listed");
    println!("listed: {} · {} bytes · {} files", g.name, g.bytes, g.files);

    step("the Card table's facts");
    let mut one = vec![g.clone()];
    cardinfo::facts(&v, &mut one);
    println!("art {:?} · video {:?} · saves {} · favorite {}", one[0].art, one[0].video, one[0].saves, one[0].favorite);

    step("the sheet");
    let info = cardinfo::read(&v, TAG, FOLDER, file, &g.name, false, false).unwrap();
    println!("files {:?} · record {} · hand core {:?}", info.files.iter().map(|f| &f.name).collect::<Vec<_>>(), info.record.is_some(), info.hand.core);
    let tracks = cardinfo::tracks(&shelf.join(file)).unwrap();
    println!("music: {} tracks", tracks.len());
    let checked = cardinfo::check(&shelf.join(file)).unwrap();
    println!("check: {} tracks, {}, {} bytes", checked.tracks, checked.codec, checked.bytes);
    let sha = cardinfo::sha1(&shelf.join(file)).unwrap();
    println!("SHA-1 {sha}");

    step("On the handheld: favorite on and off");
    cardset::change(&v, TAG, FOLDER, file, cardset::Change::Favorite(true)).unwrap();
    let mut one = vec![find(&v, file).unwrap()];
    cardinfo::facts(&v, &mut one);
    assert!(one[0].favorite, "a favorite now");
    cardset::change(&v, TAG, FOLDER, file, cardset::Change::Favorite(false)).unwrap();

    edit_details(&v);

    step("box art downloaded for a card game, put beside it");
    let cache = std::env::temp_dir().join(format!("zyperos-realcard-cache-{}", std::process::id()));
    let pic = art::fetch_cover(&cache, FOLDER, "Sonic CD (USA)").unwrap().expect("libretro has Sonic CD");
    let put = |d: &Path, n: &str, f: &Path| crate::games::put_file(d, n, f, true);
    let got = art::place(&v, FOLDER, &[file.to_string()], &pic, &put, false).unwrap();
    println!("placed: {got:?}");
    let mut one = vec![find(&v, file).unwrap()];
    cardinfo::facts(&v, &mut one);
    assert!(one[0].art.is_some(), "box art on the card now");
    let again = art::place(&v, FOLDER, &[file.to_string()], &pic, &put, false).unwrap();
    assert_eq!(again, art::Cover::Had, "Keep leaves it");
    let replaced = art::place(&v, FOLDER, &[file.to_string()], &pic, &put, true).unwrap();
    println!("replaced: {replaced:?}");

    step("Copy to Mac");
    let info = cardinfo::read(&v, TAG, FOLDER, file, &g.name, false, false).unwrap();
    let rels = cardbak::paths(&v, &info, FOLDER, &g.name, cardbak::What { game: true, art: true, video: true, cheevos: true, saves: true });
    let dest = std::env::temp_dir().join(format!("zyperos-realcard-bak-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dest);
    std::fs::create_dir_all(&dest).unwrap();
    let b = cardbak::backup(&v, &rels, &dest, &g.name, &|_, _| {}, &stop).unwrap();
    println!("copied {} files, {} bytes, to {}", b.files, b.bytes, b.dir);
    assert!(b.files >= 2, "the game and its box art");

    step("Rename");
    let r = cardrn::rename(&v, TAG, FOLDER, file, "ZZ Card Test Renamed (USA)").unwrap();
    println!("renamed to {} ({} rows, list {})", r.new_file, r.rows, r.done.es_list);
    let file = r.new_file.clone();
    let g = find(&v, &file).expect("listed by its new name");
    let mut one = vec![g.clone()];
    cardinfo::facts(&v, &mut one);
    assert!(one[0].art.is_some(), "its box art followed it");

    step("Replace with another .hive");
    let pv = cardrep::preview(&v, TAG, FOLDER, &file, &var("HIVE_B")).unwrap();
    println!("preview: {} · {} → {} bytes", pv.new_file, pv.old_bytes, pv.bytes);
    let rp = cardrep::replace(&v, TAG, FOLDER, &file, &var("HIVE_B"), &|_| {}, &stop).unwrap();
    println!("replaced: {} · {} → {} bytes · failed {}", rp.new_file, rp.old_bytes, rp.bytes, rp.failed);
    let file = rp.new_file.clone();
    assert!(find(&v, &file).is_some());

    step("Delete");
    let g = find(&v, &file).unwrap();
    let del = carddel::delete(&v, TAG, FOLDER, &file).unwrap();
    println!("deleted: {} bytes, {} rows, {} failed", del.done.bytes, del.rows, del.done.failed);
    assert!(find(&v, &file).is_none());
    assert!(!shelf.join(".media").join(format!("{}.png", g.name)).exists(), "its own box art went");

    step("Compress a .chd to a .hive");
    let chd = "ZZ Compress Test (USA).chd";
    let _ = std::fs::remove_file(shelf.join(chd));
    std::fs::copy(var("CHD"), shelf.join(chd)).unwrap();
    let o = cardcomp::offer(&v, TAG, FOLDER, chd, true).unwrap();
    println!("offer: {:?} · {} bytes · hive {:?}", o.makes, o.bytes, o.hive);
    let make = *o.makes.iter().find(|m| format!("{m:?}").to_lowercase().contains("hive")).expect("a .hive offered");
    let c = cardcomp::compress(&v, TAG, FOLDER, chd, make, beehive::pack::Preset::Handheld, &|_, _| {}, &stop).unwrap();
    println!("compressed: {} · {} → {} bytes · failed {}", c.new_file, c.before, c.after, c.failed);
    let made = c.new_file.clone();
    assert!(find(&v, &made).is_some() && find(&v, chd).is_none());
    println!("check: {:?}", cardinfo::check(&shelf.join(&made)).map(|k| (k.tracks, k.codec)));
    carddel::delete(&v, TAG, FOLDER, &made).unwrap();
    assert!(find(&v, &made).is_none());

    step("Compress a .cue and its tracks to a .chd (Saturn)");
    let cue = var("CUE");
    let sat = v.join("Roms").join("Saturn");
    let from = cue.parent().unwrap();
    let mut copied = Vec::new();
    for e in std::fs::read_dir(from).unwrap().flatten() {
        let n = e.file_name().to_string_lossy().into_owned();
        if n.starts_with('.') { continue; }
        std::fs::copy(e.path(), sat.join(&n)).unwrap();
        copied.push(n);
    }
    let cue_name = cue.file_name().unwrap().to_string_lossy().into_owned();
    let sat_tag = crate::games::SHELVES.iter().find(|s| s.folder == "Saturn").map(|s| s.tag).unwrap();
    let listed = cardgames::list(&v).into_iter().find(|g| g.folder == "Saturn" && g.file == cue_name).expect("the .cue listed");
    println!("listed: {} · {} files · {} bytes", listed.name, listed.files, listed.bytes);
    let o = cardcomp::offer(&v, sat_tag, "Saturn", &cue_name, true).unwrap();
    println!("offer: {:?} · {} bytes · chd {}", o.makes, o.bytes, o.chd);
    let make = *o.makes.iter().find(|m| format!("{m:?}").to_lowercase().contains("chd")).expect("a .chd offered");
    let c = cardcomp::compress(&v, sat_tag, "Saturn", &cue_name, make, beehive::pack::Preset::Handheld, &|_, _| {}, &stop).unwrap();
    println!("compressed: {} · {} → {} bytes · failed {}", c.new_file, c.before, c.after, c.failed);
    for n in &copied {
        assert!(!sat.join(n).exists(), "{n} went");
    }
    let made = c.new_file.clone();
    println!("check: {:?}", cardinfo::check(&sat.join(&made)).map(|k| (k.tracks, k.codec)));
    carddel::delete(&v, sat_tag, "Saturn", &made).unwrap();
    assert!(!sat.join(&made).exists());

    let _ = std::fs::remove_dir_all(&cache);
    let _ = std::fs::remove_dir_all(&dest);
    step("done: the card as it was");
}

#[test]
#[ignore]
fn a_real_cards_compress_estimate() {
    let v = var("CARD");
    let shelf = v.join("Roms").join(FOLDER);
    let chd = "ZZ Estimate Test (USA).chd";
    std::fs::copy(var("CHD"), shelf.join(chd)).unwrap();
    let t = std::time::Instant::now();
    let o = cardcomp::offer(&v, TAG, FOLDER, chd, true);
    println!("offer in {:?}: {:?}", t.elapsed(), o.as_ref().map(|o| (&o.makes, &o.hive)));
    std::fs::remove_file(shelf.join(chd)).unwrap();
    o.unwrap();
}

/// Edit on the first Sega CD game with details, then put back as it was
fn edit_details(v: &Path) {
    let v = v.to_path_buf();
    step("Edit details, on a card game that has them, then put back");
    let had = cardgames::list(&v).into_iter().filter(|x| x.folder == FOLDER && !x.file.starts_with("ZZ ")).find_map(|x| {
        let i = cardinfo::read(&v, TAG, FOLDER, &x.file, &x.name, false, false).ok()?;
        Some((x.file.clone(), x.name.clone(), i.record?.details?))
    });
    match had {
        None => println!("no Sega CD game has details yet: skipped (the sheet offers no Edit then)"),
        Some((f, n, d0)) => {
            let edit = |y: &str, p: &str, d: &cardlib_details::D| cardset::Edit {
                year: y.into(), publisher: p.into(), developer: d.developer.clone(), players: d.players.clone(),
                genres: d.genres.clone(), synopsis: d.synopsis.clone(), es: Some(d.es.clone()),
            };
            let d = cardlib_details::D { developer: d0.developer.clone(), players: d0.players.clone(), genres: d0.genres.clone(), synopsis: d0.synopsis.clone(), es: d0.es.clone() };
            cardset::details_set(&v, FOLDER, &f, edit("1999", "Card Test Pub", &d)).unwrap();
            let now = cardinfo::read(&v, TAG, FOLDER, &f, &n, false, false).unwrap().record.unwrap().details.unwrap();
            println!("{f}: {} · {} (was {} · {})", now.year, now.publisher, d0.year, d0.publisher);
            assert_eq!((now.year.as_str(), now.publisher.as_str()), ("1999", "Card Test Pub"));
            cardset::details_set(&v, FOLDER, &f, edit(&d0.year, &d0.publisher, &d)).unwrap();
            let back = cardinfo::read(&v, TAG, FOLDER, &f, &n, false, false).unwrap().record.unwrap().details.unwrap();
            assert_eq!((back.year, back.publisher, back.es), (d0.year.clone(), d0.publisher.clone(), d0.es.clone()), "put back");
        }
    }

}

#[test]
#[ignore]
fn a_real_cards_edit() {
    edit_details(&var("CARD"));
}

#[test]
#[ignore]
fn a_real_cards_missing_track() {
    let v = var("CARD");
    let cue = var("CUE");
    let from = cue.parent().unwrap();
    let sat = v.join("Roms").join("Saturn");
    let name = cue.file_name().unwrap().to_string_lossy().into_owned();
    let t1 = name.replace(".cue", " (Track 1).bin");
    let t2 = name.replace(".cue", " (Track 2).bin");
    std::fs::copy(&cue, sat.join(&name)).unwrap();
    std::fs::copy(from.join(&t1), sat.join(&t1)).unwrap();
    let mut gs: Vec<_> = cardgames::list(&v).into_iter().filter(|g| g.folder == "Saturn" && g.file == name).collect();
    cardinfo::facts(&v, &mut gs);
    println!("found: {:?}", gs[0].missing);
    assert_eq!(gs[0].missing, vec![t2.clone()]);
    crate::cardprob::add_missing(&v, "Saturn", &name, &t2, &from.join(&t2)).unwrap();
    let mut gs: Vec<_> = cardgames::list(&v).into_iter().filter(|g| g.folder == "Saturn" && g.file == name).collect();
    cardinfo::facts(&v, &mut gs);
    println!("after: {:?} · {} files", gs[0].missing, gs[0].files);
    assert!(gs[0].missing.is_empty());
    println!("check: {:?}", crate::cardcomp::offer(&v, "SATURN", "Saturn", &name, false).map(|o| o.bytes));
    for n in [&name, &t1, &t2] {
        std::fs::remove_file(sat.join(n)).unwrap();
    }
}

#[test]
#[ignore]
fn a_real_cards_shelf_name() {
    let v = var("CARD");
    let g = cardgames::list(&v).into_iter().find(|g| g.folder == FOLDER).expect("a Sega CD game");
    let lib = crate::carddel::open_library(&v).unwrap();
    crate::cardrn::shown_set(&lib, FOLDER, &g.file, &g.name, "  Card  Test Name ").unwrap();
    let r = cardinfo::read(&v, TAG, FOLDER, &g.file, &g.name, false, false).unwrap().record.unwrap();
    println!("{}: {:?}", g.file, r.user_title);
    assert_eq!(r.user_title.as_deref(), Some("Card Test Name"));
    crate::cardrn::shown_set(&lib, FOLDER, &g.file, &g.name, "").unwrap();
    let r = cardinfo::read(&v, TAG, FOLDER, &g.file, &g.name, false, false).unwrap().record.unwrap();
    assert_eq!(r.user_title, None);
}

#[test]
#[ignore]
fn a_real_cards_box_art_in_the_sheet() {
    // A game on a shelf with no gamelist.xml: its box art goes to .media
    let v = var("CARD");
    let shelf = v.join("Roms").join("Genesis");
    let file = "Sonic The Hedgehog (USA, Europe).md";
    std::fs::write(shelf.join(file), vec![0u8; 512 * 1024]).unwrap();
    let cache = std::env::temp_dir().join(format!("zyperos-realcard-art-{}", std::process::id()));
    let put = |d: &Path, n: &str, f: &Path| crate::games::put_file(d, n, f, true);
    let name = "Sonic The Hedgehog (USA, Europe)";
    // Download, as card_art_put does
    let pic = art::fetch_cover(&cache, "Genesis", name).unwrap().expect("libretro has Sonic");
    art::place(&v, "Genesis", &[file.to_string()], &pic, &put, true).unwrap();
    let own = shelf.join(".media").join(format!("{name}.png"));
    let (a, _) = cardinfo::game_media(&v, "Genesis", file, name, None);
    println!("downloaded: {:?} · {} bytes", a, std::fs::metadata(&own).unwrap().len());
    assert_eq!(a.as_deref(), Some(own.as_path()));
    // From a file: a JPEG, made a PNG
    let jpg = cache.join("pick.jpg");
    assert!(std::process::Command::new("sips").args(["-s", "format", "jpeg"]).arg(&pic).arg("--out").arg(&jpg).output().unwrap().status.success());
    let png = crate::shrink::cover(&jpg, crate::shrink::CoverLevel::Lossless, &cache).unwrap();
    art::place(&v, "Genesis", &[file.to_string()], &png, &put, true).unwrap();
    let head = std::fs::read(&own).unwrap();
    println!("from a JPEG: {} bytes, PNG {}", head.len(), head.starts_with(b"\x89PNG"));
    assert!(head.starts_with(b"\x89PNG"));
    // Remove
    std::fs::remove_file(&own).unwrap();
    assert_eq!(cardinfo::game_media(&v, "Genesis", file, name, None).0, None);
    std::fs::remove_file(shelf.join(file)).unwrap();
    let _ = std::fs::remove_dir(shelf.join(".media"));
    let _ = std::fs::remove_dir_all(&cache);
}

#[test]
#[ignore]
fn a_hives_parts_and_music() {
    let hive = var("HIVE_A");
    for p in cardinfo::hive_parts(&hive).unwrap().iter().take(5) {
        println!("{} · {} · {} · {:?}", p.label, p.entry, p.bytes, p.original);
    }
    let dest = std::env::temp_dir().join(format!("zyperos-music-{}", std::process::id()));
    let dir = cardinfo::save_music(&hive, "Robo Aleste (USA)", &dest).unwrap();
    let mut files: Vec<_> = std::fs::read_dir(&dir).unwrap().flatten().map(|e| e.file_name().to_string_lossy().into_owned()).collect();
    files.sort();
    println!("{} files: {:?} … {:?}", files.len(), files.first(), files.last());
    assert!(files.iter().any(|f| f.ends_with(".m3u8")));
    let again = cardinfo::save_music(&hive, "Robo Aleste (USA)", &dest).unwrap();
    assert!(again.ends_with("Robo Aleste (USA) (2)"), "never over the first");
    std::fs::remove_dir_all(&dest).unwrap();
}

#[test]
#[ignore]
fn a_real_lists_details() {
    let text = std::fs::read_to_string(var("LIST")).unwrap();
    let entries = crate::esmedia::parse(&text).expect("a list");
    let mut with = 0;
    for e in &entries {
        let stem = e.field("path").unwrap_or("").rsplit('/').next().unwrap_or("").rsplit_once('.').map(|x| x.0.to_string()).unwrap_or_default();
        if let Some(d) = crate::esmedia::details(e, &stem) {
            if with < 3 {
                println!("{stem}: {:?} · {} · {} · {} · score {:?} · {} chars", d.title, d.year, d.developer, d.genres, d.score, d.synopsis.len());
            }
            with += 1;
        }
    }
    println!("{with} of {} entries with details", entries.len());
}

#[test]
#[ignore]
fn a_real_cards_bios_and_video() {
    // BIOS Delete, as card_bios_delete does: the file gone, then put back
    let v = var("CARD");
    let bin = v.join("Bios").join("bios_CD_U.bin");
    let keep = std::fs::read(&bin).expect("bios_CD_U.bin on the card");
    assert!(crate::bios::on_card(&crate::cardindex::CardIndex::read(&v)).iter().any(|b| b.0 == "SEGACD-disc"));
    crate::bios::delete_on_card(&v, "SEGACD-disc").unwrap();
    assert!(!bin.exists());
    assert!(!crate::bios::on_card(&crate::cardindex::CardIndex::read(&v)).iter().any(|b| b.0 == "SEGACD-disc"));
    assert!(crate::bios::delete_on_card(&v, "SEGACD-disc").is_err());
    std::fs::write(&bin, &keep).unwrap();
    println!("BIOS deleted and put back: {} bytes", keep.len());
    // A video chosen, as card_video_put does, then deleted as card_video_remove does
    let shelf = v.join("Roms").join("Genesis");
    let file = "Sonic The Hedgehog (USA, Europe).md";
    let name = "Sonic The Hedgehog (USA, Europe)";
    std::fs::write(shelf.join(file), vec![0u8; 512 * 1024]).unwrap();
    let dir = shelf.join(".media");
    std::fs::create_dir_all(&dir).unwrap();
    crate::games::put_file(&dir, &format!("{name}.mp4"), &var("VIDEO"), true).unwrap();
    let (_, vid) = cardinfo::game_media(&v, "Genesis", file, name, None);
    println!("video: {:?}", vid);
    assert_eq!(vid.as_deref(), Some(dir.join(format!("{name}.mp4")).as_path()));
    std::fs::remove_file(dir.join(format!("{name}.mp4"))).unwrap();
    assert_eq!(cardinfo::game_media(&v, "Genesis", file, name, None).1, None);
    std::fs::remove_file(shelf.join(file)).unwrap();
    let _ = std::fs::remove_dir(&dir);
}

/// A game with an accent in its name, stored as handhelds and Windows store it (one letter, not a letter and its
/// accent), deleted by the name this computer lists it by, and one copied over first: CARD=/Volumes/ZYPEROS
#[test]
#[ignore]
fn a_real_cards_accented_names() {
    let v = var("CARD");
    let shelf = v.join("Roms").join("Game Boy");
    let again = std::env::temp_dir().join("zyperos-accent.gb");
    std::fs::write(&again, vec![8u8; 50_000]).unwrap();
    let all = || std::fs::read_dir(&shelf).unwrap().flatten().filter(|e| e.file_name().to_string_lossy().starts_with("ZZ Card T"))
        .map(|e| (e.file_name(), e.metadata().unwrap().len())).collect::<Vec<_>>();
    for over in [false, true] {
        std::fs::write(shelf.join("ZZ Card T\u{e9}st (USA).gb"), vec![7u8; 40_000]).unwrap();
        let g = cardgames::list(&v).into_iter().find(|g| g.folder == "Game Boy" && g.file.starts_with("ZZ Card T")).expect("listed");
        if over {
            crate::games::put_file(&shelf, &g.file, &again, true).unwrap();
        }
        println!("copied over {over}: {:?}", all());
        println!("deleted: {:?}", carddel::delete(&v, "GB", "Game Boy", &g.file).map(|d| format!("{d:?}")));
        assert!(all().is_empty(), "{:?}", all());
    }
}
