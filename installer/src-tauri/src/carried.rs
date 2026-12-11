// A handheld another's card image carries (ZyperOS's config/handhelds: a line
// "id image"): its own board on that one's chip and system. The TrimUI Brick
// Pro is on the Brick's image: the image has its device tree beside the
// Brick's in each slot (a/brickpro.dtb), and the card boots it when the
// card's brick-boot.txt, at the top of its boot partition, says
// zy_handheld=brickpro (plastron's board/brick/boot-prelude.cmd takes that one
// line, board/brick/boot-slot.cmd boots the slot's brickpro.dtb). A card with
// no such file is the Brick's.
//
// The line goes in at the top of the image's boot partition, in memory on the
// way to the card, as the R36S's panel goes (r36s.rs), on an erase and on an
// update alike: an update writes the boot partition too. An image from before
// the Brick Pro has no a/brickpro.dtb, and is refused: its card would boot
// the Brick's tree, and a Brick Pro's screen stays white on it.

use std::io::{self, Cursor, Read, Seek, SeekFrom, Write};

/// The card's file that names the handheld on the Brick's system
pub const BRICK_BOOT_TXT: &str = "brick-boot.txt";

/// Its one line's key, as boot-prelude.cmd imports it
const KEY: &str = "zy_handheld=";

/// The file in an image's boot partition that says it carries handheld
/// `id`: its device tree in the first slot, beside the Brick's a/brick.dtb
pub fn tree(id: &str) -> String {
    format!("a/{id}.dtb")
}

/// brick-boot.txt for handheld `id`
pub fn text(id: &str) -> String {
    format!("{KEY}{id}\n")
}

/// The handheld a brick-boot.txt names: its last zy_handheld= line, as
/// U-Boot's env import takes it; None for none
pub fn named_in(text: &str) -> Option<&str> {
    text.lines().filter_map(|l| l.trim().strip_prefix(KEY)).next_back().map(str::trim)
}

fn fat(e: impl std::fmt::Display) -> String {
    format!("Reading the image's boot partition: {e}")
}

/// Whether a boot partition's FAT (its whole bytes) has `file`
pub fn has(boot: &[u8], file: &str) -> Result<bool, String> {
    let mut disk = Cursor::new(boot.to_vec());
    let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
    let found = fs.root_dir().open_file(file).is_ok();
    Ok(found)
}

/// brick-boot.txt from a boot partition's FAT, None where it has none
pub fn boot_txt(boot: &[u8]) -> Result<Option<String>, String> {
    let mut disk = Cursor::new(boot.to_vec());
    let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
    let Ok(mut file) = fs.root_dir().open_file(BRICK_BOOT_TXT) else { return Ok(None) };
    let mut text = String::new();
    file.read_to_string(&mut text).map_err(fat)?;
    Ok(Some(text))
}

/// A boot partition's FAT (its whole bytes) with brick-boot.txt naming
/// handheld `id`, then read back from the FAT written: refused, with nothing
/// written, when the image has no device tree for it (an image from before
/// it), or the file doesn't read back as written.
pub fn into_boot(boot: Vec<u8>, id: &str) -> Result<Vec<u8>, String> {
    let dtb = tree(id);
    if !has(&boot, &dtb)? {
        return Err(format!("This image is older than this handheld: it has no {dtb}. Choose a newer image. Nothing was written."));
    }
    let want = text(id);
    let mut disk = Cursor::new(boot);
    {
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
        {
            let put = |e: io::Error| format!("Naming the handheld in {BRICK_BOOT_TXT}: {e}");
            let mut file = fs.root_dir().create_file(BRICK_BOOT_TXT).map_err(put)?;
            file.seek(SeekFrom::Start(0)).map_err(put)?;
            file.truncate().map_err(put)?;
            file.write_all(want.as_bytes()).map_err(put)?;
            file.flush().map_err(put)?;
        }
        fs.unmount().map_err(|e| format!("Finishing the boot partition: {e}"))?;
    }
    let boot = disk.into_inner();
    // Read back from the FAT just written, before it goes on the card
    let back = boot_txt(&boot)?.unwrap_or_default();
    if back != want || named_in(&back) != Some(id) {
        return Err(format!("{BRICK_BOOT_TXT} didn't read back as written. Nothing was written."));
    }
    Ok(boot)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A FAT boot partition as the Brick's image has it: the Brick's tree,
    /// and the Brick Pro's where `pro` (an image from before it has none)
    pub(crate) fn brick_boot(pro: bool) -> Vec<u8> {
        let mut disk = Cursor::new(vec![0u8; 8 << 20]);
        fatfs::format_volume(&mut disk, fatfs::FormatVolumeOptions::new().volume_label(*b"BRICKBOOT  ")).unwrap();
        {
            let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
            let root = fs.root_dir();
            let a = root.create_dir("a").unwrap();
            a.create_file("brick.dtb").unwrap().write_all(b"brick").unwrap();
            if pro {
                a.create_file("brickpro.dtb").unwrap().write_all(b"brickpro").unwrap();
            }
            root.create_file("boot.scr").unwrap().write_all(b"script").unwrap();
        }
        disk.into_inner()
    }

    /// The line plastron's boot-prelude.cmd imports: zy_handheld=ID, the one
    /// variable it takes from the file
    /// The Android app names a carried handheld the same way
    /// (installer-data.json): the same file, key and device tree
    #[test]
    fn the_android_app_names_it_the_same_way() {
        let data = crate::cards::installer_data();
        let c = &data["carried"];
        assert_eq!(c["boot_txt"], BRICK_BOOT_TXT);
        assert_eq!(format!("{}=", c["key"].as_str().unwrap()), KEY);
        assert_eq!(c["tree"].as_str().unwrap().replace("{id}", "brickpro"), tree("brickpro"));
    }

    #[test]
    fn the_line_is_the_boots() {
        let prelude = include_str!("../../../plastron/buildroot/board/brick/boot-prelude.cmd");
        assert!(prelude.contains(&format!("load ${{devtype}} ${{devnum}}:${{distro_bootpart}} ${{kernel_addr_r}} /{BRICK_BOOT_TXT}")));
        assert!(prelude.contains("env import -t ${kernel_addr_r} ${filesize} zy_handheld"));
        assert_eq!(text("brickpro"), "zy_handheld=brickpro\n");
        assert_eq!(named_in("zy_handheld=brickpro\n"), Some("brickpro"));
        assert_eq!(named_in("zy_handheld=brick\nzy_handheld=brickpro\n"), Some("brickpro"), "the last, as env import");
        assert_eq!(named_in("# zy_handheld=brickpro\n"), None);
        // The image carries the Brick Pro's tree as plastron lays the card out
        let image = include_str!("../../../plastron/buildroot/board/brick/genimage.cfg");
        assert!(image.contains(&format!("file {} {{ image = \"brickpro.dtb\" }}", tree("brickpro"))));
    }

    #[test]
    fn names_the_handheld_in_the_boot_partition_and_reads_it_back() {
        let boot = brick_boot(true);
        let size = boot.len();
        assert!(has(&boot, &tree("brickpro")).unwrap());
        assert_eq!(boot_txt(&boot).unwrap(), None, "a Brick card's has no file");
        let out = into_boot(boot, "brickpro").unwrap();
        assert_eq!(out.len(), size, "the partition keeps its size");
        assert_eq!(boot_txt(&out).unwrap().as_deref(), Some("zy_handheld=brickpro\n"));
        // The rest of the partition as it was
        let fs = fatfs::FileSystem::new(Cursor::new(out.clone()), fatfs::FsOptions::new()).unwrap();
        let mut s = String::new();
        fs.root_dir().open_file("boot.scr").unwrap().read_to_string(&mut s).unwrap();
        assert_eq!(s, "script");
        s.clear();
        fs.root_dir().open_file("a/brick.dtb").unwrap().read_to_string(&mut s).unwrap();
        assert_eq!(s, "brick");
        drop(fs);
        // Written again over a partition that has it: still one line
        let twice = into_boot(out, "brickpro").unwrap();
        assert_eq!(boot_txt(&twice).unwrap().as_deref(), Some("zy_handheld=brickpro\n"));
    }

    /// An image from before the Brick Pro: refused, nothing written
    #[test]
    fn refuses_an_image_without_the_handhelds_tree() {
        let boot = brick_boot(false);
        assert!(!has(&boot, &tree("brickpro")).unwrap());
        let e = into_boot(boot, "brickpro").unwrap_err();
        assert!(e.contains("a/brickpro.dtb") && e.contains("Nothing was written"), "{e}");
    }

    /// A card image with `boot` as its first partition, MBR, 1 MB in
    fn image_with(boot: &[u8]) -> Vec<u8> {
        let mut image = vec![0u8; (1 << 20) + boot.len() + (1 << 20)];
        let e = 446;
        image[e + 4] = 0x0C;
        image[e + 8..e + 12].copy_from_slice(&2048u32.to_le_bytes());
        image[e + 12..e + 16].copy_from_slice(&((boot.len() / 512) as u32).to_le_bytes());
        image[510] = 0x55;
        image[511] = 0xAA;
        image[1 << 20..(1 << 20) + boot.len()].copy_from_slice(boot);
        let tail = image.len() - 512;
        image[tail..].copy_from_slice(&[0xA5; 512]);
        image
    }

    /// A Brick image says it carries the Brick Pro where it has its tree
    /// (image::carries), and no other image is read for one
    #[test]
    fn a_brick_image_carries_the_brick_pro_from_its_tree() {
        use crate::cards::dev;
        let dir = std::env::temp_dir().join(format!("zyperos-carried-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let p = dir.join("brick.img");
        std::fs::write(&p, image_with(&brick_boot(true))).unwrap();
        assert_eq!(crate::image::device_of(&p).unwrap(), Some(dev("brick")));
        assert_eq!(crate::image::carries(&p, dev("brick")).unwrap(), vec![dev("brickpro")]);
        std::fs::write(&p, image_with(&brick_boot(false))).unwrap();
        assert_eq!(crate::image::carries(&p, dev("brick")).unwrap(), vec![], "an image from before it");
        assert_eq!(crate::image::carries(&p, dev("pixel2")).unwrap(), vec![], "nothing carried by the Pixel 2's");
        std::fs::remove_dir_all(&dir).unwrap();
    }

    /// The write's own path (install::write_here): the image's boot
    /// partition read out, the handheld named in it, and the image as the
    /// writer reads it, twice (writing, then comparing the card), with the
    /// new boot partition in place and the rest the image's own
    #[test]
    fn the_image_goes_on_the_card_naming_the_handheld() {
        let boot = brick_boot(true);
        let image = image_with(&boot);
        let img = image.clone();
        let open = move || Ok(Box::new(Cursor::new(img.clone())) as Box<dyn Read + Send>);
        let (at, part) = crate::closed::boot_of(&open).unwrap();
        assert_eq!((at, part.len()), (1 << 20, boot.len()));
        let part = std::sync::Arc::new(into_boot(part, "brickpro").unwrap());
        let read = || {
            let mut v = Vec::new();
            crate::closed::Overlay::new(Cursor::new(image.clone()), at, part.clone()).read_to_end(&mut v).unwrap();
            v
        };
        let written = read();
        assert_eq!(written, read(), "the check reads what the write wrote");
        assert_eq!(written[..1 << 20], image[..1 << 20]);
        assert_eq!(written[(1 << 20) + boot.len()..], image[(1 << 20) + boot.len()..]);
        let on_card = boot_txt(&written[1 << 20..(1 << 20) + boot.len()]).unwrap();
        assert_eq!(on_card.as_deref().and_then(named_in), Some("brickpro"));
    }
}
