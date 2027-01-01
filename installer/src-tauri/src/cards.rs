// The cards in this computer, and what is on each.
//
// A card is a whole disk that is removable media: an SD card in a reader, or
// a flash drive. Fixed disks are never offered, external ones included, so a
// backup drive can't be picked by mistake. On a Mac that means asking for
// "removable media", not "external": the built-in SD reader calls itself
// internal, and a listing of external disks misses the card in it. And the
// disk the computer runs from is never offered, removable or not: a Mac or a
// PC can start from a USB drive, a Linux live stick is removable media.
//
// What is on a card decides what the installer offers. A card with ZyperOS's
// own system on it is known by its boot partition: PX2BOOT on the GKD Pixel
// 2's, BRICKBOOT on the Brick's, each device's own (DEVICES). Its games partition is ZYPEROS, made by its
// first start (TORTOS on a card from before ZyperOS, which updates in place).
// ZyperOS/VERSION there says which ZyperOS (TortOS/VERSION, which TortOS).
//
// A handheld's Flash Drive is removable media too, and it is no card: the
// handheld shares one partition of its card, ZYPEROS, as a disk of its own,
// with no partition table and no system around it. A card image written
// there lands inside ZYPEROS, and the card no longer starts. It is known by
// what the drive itself says it is (FLASH_DRIVE_VENDOR), listed so the page
// can say what it is, and never chosen or written.

use serde::Serialize;
use std::fs;
use std::path::Path;

/// What the installer knows of one handheld. A row in DEVICES is all a new
/// handheld needs here: nothing else in the installer names a device. Its
/// facts are its own in ZyperOS (a test holds each row to them): `name` and
/// `boot_label` its profile's (src/device/<id>_profile.c), `boot_loader_at`
/// its card layout's (plastron's board/<board>/genimage.cfg), `closed` and
/// `ports` its image's build (plastron's configs/<board>_defconfig,
/// config/device/<id>.mk). The page's own copy of the words is app.js's
/// DEVICES, held to this table by a test too.
#[derive(Debug)]
pub struct Spec {
    /// Its id, as ZyperOS names it (config/devices, the release's
    /// ZyperOS-v<version>-<id>.img.xz, the page's data-value)
    pub id: &'static str,
    /// Its name, as its profile and the page say it
    pub name: &'static str,
    /// Its name in a sentence: "This card is for the R36S."
    pub the: &'static str,
    /// Its boot partition's FAT label, which says a card or an image is its
    pub boot_label: &'static str,
    /// The variable that names a card image to use instead of downloading
    /// one, for trying a build before it is published: its device is offered
    /// even when the release has no image for it
    pub image_var: &'static str,
    /// Where its card's boot loader starts, in bytes (the u-boot partition's
    /// offset in its image's genimage.cfg): an update writes from there
    /// through the root, and the table before it is the card's own and
    /// stays (install.rs): 32 KiB on the Pixel 2's layout (MBR), 128 KiB on
    /// the Brick's (GPT)
    pub boot_loader_at: u64,
    /// Its images list closed files its card needs, in their system
    /// (closed.rs): a package of its image's build writes a list in
    /// /usr/share/zyperos/closed. For such a card the installer reads the
    /// image's own lists and puts exactly the files they name in closed/ on
    /// the boot partition; for any other, it reads nothing more of the image
    pub closed: bool,
    /// The boards picked on the page, each with the panel its card drives
    /// (r36s.rs); empty where a card is the same for every board
    pub boards: &'static [crate::r36s::Board],
    /// The screen panels its units come with, picked on the page, and the
    /// file at its boot partition's top whose zy_panel= line picks one
    /// (panels.rs); None where the card drives the one panel every unit has
    pub panels: Option<&'static crate::panels::Panels>,
    /// The installer offers offline PortMaster and its Ports systems step.
    /// That is a promise about supported cards, not just the build's helpers.
    pub ports: bool,
    /// Its firmware carries ports helpers but checks the running root and
    /// card together; offline provisioning is not supported by the installer.
    pub ports_runtime_gated: bool,
    /// The handheld whose card image carries it, on that one's system with
    /// a board of its own (config/handhelds: "id image"), "" for one with an
    /// image of its own: the TrimUI Brick Pro's is the Brick's, the Powkiddy
    /// RGB20S's the R36S's. Its card is that image with its lines (carried.rs:
    /// a line naming it, or its own board's on an image whose boards are
    /// picked), and its boot label, build and image file that handheld's
    pub carried_by: &'static str,
}

impl Spec {
    /// Offline provisioning must not be offered on a runtime-gated image:
    /// this installer cannot attest the active root and its card together.
    pub fn offers_offline_portmaster(&self) -> bool {
        self.ports && !self.ports_runtime_gated
    }

    pub fn require_offline_portmaster(&self) -> Result<(), String> {
        if self.offers_offline_portmaster() {
            return Ok(());
        }
        if self.ports_runtime_gated {
            return Err(format!("{} checks Ports on the running system; offline PortMaster is not offered for its cards yet.", self.the));
        }
        Err(format!("{} runs no ports, so PortMaster is not offered for it.", self.the))
    }
}

/// Every handheld this installer knows, in the order the page shows them.
/// A test handheld is here too: the page offers it as In testing, and its
/// card is written only from an image file that is for it, until a release
/// carries its image (config/devices).
pub static DEVICES: [Spec; 10] = [
    Spec {
        id: "pixel2",
        name: "GKD Pixel 2",
        the: "the GKD Pixel 2",
        boot_label: "PX2BOOT",
        // The first device, before there were others to tell apart
        image_var: "ZYPEROS_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &[],
        panels: None,
        ports: true,
        ports_runtime_gated: false,
        carried_by: "",
    },
    Spec {
        id: "brick",
        name: "TrimUI Brick",
        the: "the TrimUI Brick",
        boot_label: "BRICKBOOT",
        image_var: "ZYPEROS_BRICK_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        ports_runtime_gated: false,
        carried_by: "",
    },
    // The TrimUI Smart Pro runs the Brick's system: its card is the Brick's
    // layout, with the same closed files, and it runs ports as the Brick does
    Spec {
        id: "smartpro",
        name: "TrimUI Smart Pro",
        the: "the TrimUI Smart Pro",
        boot_label: "SMARTBOOT",
        image_var: "ZYPEROS_SMARTPRO_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        ports_runtime_gated: false,
        carried_by: "",
    },
    // The R36S, on the Pixel 2's system and card layout with its own boot
    // partition (plastron's board/r36s). Its board's panel is picked on the
    // page (r36s.rs), and it runs ports as the Pixel 2 does
    Spec {
        id: "r36s",
        name: "R36S",
        the: "the R36S",
        boot_label: "R36SBOOT",
        image_var: "ZYPEROS_R36S_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &crate::r36s::BOARDS,
        panels: None,
        ports: true,
        ports_runtime_gated: false,
        carried_by: "",
    },
    // The TrimUI Brick Pro (TG4040), on the Brick's image with a board of its
    // own: its card is the Brick's, with brick-boot.txt naming it
    // (carried.rs). Only the TG4040: TrimUI's TG4070, the Brick Pro U, is
    // another chip in the same body, which ZyperOS doesn't run on
    Spec {
        id: "brickpro",
        name: "TrimUI Brick Pro",
        the: "the TrimUI Brick Pro",
        boot_label: "BRICKBOOT",
        image_var: "ZYPEROS_BRICK_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        ports_runtime_gated: false,
        carried_by: "brick",
    },
    // The BatleXP G350, on the RK3326 card layout with its own boot partition
    // (plastron's board/g350) and PortMaster support. Its units come with one
    // of two panels, picked on the page (panels.rs)
    Spec {
        id: "g350",
        name: "BatleXP G350",
        the: "the BatleXP G350",
        boot_label: "G350BOOT",
        image_var: "ZYPEROS_G350_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &[],
        panels: Some(&crate::panels::G350),
        ports: true,
        ports_runtime_gated: false,
        carried_by: "",
    },
    // The TrimUI Smart Pro S (TrimUI's TG5050, Allwinner A523): an image of
    // its own (plastron's board/smartpros) on the Brick's card layout, so the
    // Brick's update, closed files of its own: ARM's Mali-G57 library
    // (plastron's package/mali-g57, its list in the image), and ports, which
    // its system runs on that library
    Spec {
        id: "smartpros",
        name: "TrimUI Smart Pro S",
        the: "the TrimUI Smart Pro S",
        boot_label: "SMARTSBOOT",
        image_var: "ZYPEROS_SMARTPROS_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        ports_runtime_gated: false,
        carried_by: "",
    },
    // The Powkiddy RGB20S, on the R36S's image with a board of its own: its
    // card is the R36S's, with its board's lines in r36s-boot.txt (its panel
    // and its motor, carried.rs), so no Board step for it
    Spec {
        id: "rgb20s",
        name: "Powkiddy RGB20S",
        the: "the Powkiddy RGB20S",
        boot_label: "R36SBOOT",
        image_var: "ZYPEROS_R36S_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &[],
        panels: None,
        ports: true,
        ports_runtime_gated: false,
        carried_by: "r36s",
    },
    // The Anbernic RG35XX SP (Allwinner H700): an image of its own
    // (plastron's board/rg35xxsp) on an MBR card whose boot loader starts at
    // 8 KiB, where the H700's boot ROM reads it; no closed files and no
    // ports. Its units come with one of two panels, picked on the page
    // (panels.rs)
    Spec {
        id: "rg35xxsp",
        name: "Anbernic RG35XX SP",
        the: "the Anbernic RG35XX SP",
        boot_label: "RG35XXSP",
        image_var: "ZYPEROS_RG35XXSP_IMAGE",
        boot_loader_at: 8 * 1024,
        closed: false,
        boards: &[],
        panels: Some(&crate::panels::RG35XXSP),
        ports: false,
        ports_runtime_gated: true,
        carried_by: "",
    },
    Spec {
        id: "rg35xxplus",
        name: "Anbernic RG35XX Plus",
        the: "the Anbernic RG35XX Plus",
        boot_label: "RG35XXSP",
        image_var: "ZYPEROS_RG35XXSP_IMAGE",
        boot_loader_at: 8 * 1024,
        closed: false,
        boards: &[],
        panels: None,
        ports: false,
        ports_runtime_gated: true,
        carried_by: "rg35xxsp",
    },
];

/// What the page sends for an update with no board or panel picked: the
/// write reads the card's own boot file on the card itself (cardfile.rs) and
/// keeps its board's lines (r36s.rs's keep_into_boot) or its panel
/// (panels.rs), whether or not this computer mounted its boot partition
pub const KEEP: &str = "keep";
/// The same, with a rumble motor added to the R36S since (r36s::WITH_MOTOR)
pub const KEEP_MOTOR: &str = "keep+motor";

/// The row of a device's Board step its card's own boot file picks, on its
/// boot partition mounted at `root`: its panel (panels.rs), or its board by
/// the id the file names (r36s.rs). None for a device with neither, and for
/// a file that names none
fn board_on(root: &Path, d: Device) -> Option<String> {
    if d.spec().panels.is_some() {
        crate::panels::on_card(root, d)
    } else if !d.spec().boards.is_empty() {
        crate::r36s::on_card(root)
    } else {
        None
    }
}

/// The boards a card with `d`'s system fits by its own boot file, on its
/// boot partition mounted at `boot` (Card::fits)
fn fits_on(boot: Option<&str>, d: Device) -> Option<(Vec<&'static str>, bool)> {
    if d.spec().boards.is_empty() {
        return Some((Vec::new(), false));
    }
    crate::cardfile::lines_on_volume(Path::new(boot?), crate::r36s::BOOT_TXT).map(|text| crate::r36s::fits(&text))
}

/// A card with `system`'s system whose boot partition, mounted at `boot`,
/// names a handheld that image carries in its brick-boot.txt (carried.rs):
/// the card is that one's. A Brick Pro's card is then picked as the Brick
/// Pro's on the page, and its update writes the line again; read as the
/// Brick's, the update wrote the Brick's boot partition over it, and the
/// Brick Pro started with the Brick's keys and tree
fn named_on_boot(card: &mut Card, boot: Option<&str>, system: Device) {
    if let Some(d) = boot.and_then(|m| crate::carried::on_volume(Path::new(m), system)) {
        card.device = Some(d);
    }
}

/// A handheld this installer knows: a row of DEVICES. The page gets its id.
#[derive(Clone, Copy)]
pub struct Device(&'static Spec);

impl PartialEq for Device {
    fn eq(&self, other: &Self) -> bool {
        self.0.id == other.0.id
    }
}

impl Eq for Device {}

impl std::fmt::Debug for Device {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(self.0.id)
    }
}

impl Serialize for Device {
    fn serialize<S: serde::Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        s.serialize_str(self.0.id)
    }
}

impl Device {
    /// Every device this installer knows, in the order the page shows them
    pub fn all() -> impl Iterator<Item = Device> {
        DEVICES.iter().map(Device)
    }

    /// Its facts (Spec)
    pub fn spec(self) -> &'static Spec {
        self.0
    }

    /// Its id, as ZyperOS names it (Spec::id)
    pub fn id(self) -> &'static str {
        self.0.id
    }

    /// The handheld whose card image it is written with: its own, or the
    /// one that carries it (Spec::carried_by)
    pub fn image(self) -> Device {
        Device::from_id(self.0.carried_by).unwrap_or(self)
    }

    /// Whether another's image carries it (Spec::carried_by)
    pub fn carried(self) -> bool {
        self.image() != self
    }

    pub fn from_id(id: &str) -> Option<Device> {
        Device::all().find(|d| d.id() == id)
    }
}

/// A device by its id, for the tests
#[cfg(test)]
pub fn dev(id: &str) -> Device {
    Device::from_id(id).unwrap_or_else(|| panic!("no device {id}"))
}

/// The installers' shared data, as the Android app reads it from its assets:
/// tools/installer-data.py writes it from this repository's sources, these
/// tables among them, and each module's tests hold its part to its own
/// tables, so the two installers cannot drift
#[cfg(test)]
pub(crate) fn installer_data() -> serde_json::Value {
    serde_json::from_str(include_str!("../../../android/app/src/main/assets/installer-data.json"))
        .expect("installer-data.json is JSON")
}

#[derive(Serialize, Clone, Debug)]
pub struct Card {
    /// How this system names the disk: disk4 on a Mac, /dev/sdb on Linux,
    /// \\.\PhysicalDrive2 on Windows
    pub id: String,
    /// The volume's label where there is one, else the reader's name
    pub name: String,
    pub size_bytes: u64,
    /// Which card it is, by the ids on it (its partitions' and volumes',
    /// card_key): a reader keeps its name while its card is changed, and two
    /// cards can have one size. "" for a card with none, a blank one. A card
    /// written keeps its id until then, mounted or not
    pub key: String,
    /// The reader or drive, as the system names it
    pub reader: String,
    /// Which device's system is on it, if any: or the handheld that
    /// system's image carries that its boot partition's brick-boot.txt
    /// names, where it is mounted (named_on_boot: a Brick Pro's card)
    pub device: Option<Device>,
    /// "ZyperOS", or "TortOS" for a card from before ZyperOS: whose folder
    /// the games partition has. None until the games partition can be read
    pub os: Option<String>,
    /// The version from ZyperOS/VERSION (or TortOS/VERSION)
    pub version: Option<String>,
    pub games: u32,
    pub songs: u32,
    pub books: u32,
    /// Where its games partition is mounted, if it is
    pub volume: Option<String>,
    /// Whether the system refuses to let the installer read that volume:
    /// its counts are not known then (refused)
    pub blocked: bool,
    /// The free bytes on that partition, as this computer's system says,
    /// for the card's bar on the Card step; None when it isn't mounted or
    /// the system doesn't say
    pub free_bytes: Option<u64>,
    /// The bytes taken on that partition: what a backup of the card copies
    /// (its other partitions, the system's, are not in one)
    pub used_bytes: Option<u64>,
    /// Read-only media: an SD card with its lock switch down
    pub locked: bool,
    /// A ZyperOS handheld's Flash Drive (FLASH_DRIVE_VENDOR): only the
    /// ZYPEROS partition of the card in it, not the card. Shown, never
    /// chosen, never written (writable)
    pub flash_drive: bool,
    /// A disk that looks fixed (Linux): a USB one that says its medium doesn't
    /// come out, or one that says it does on a hard drive's own bus. A hard
    /// drive or an SSD, or a card in a reader that looks like one. Nothing
    /// tells the two apart, so it is listed for the page to say why, never
    /// read, mounted, chosen or written
    pub fixed: bool,
    /// Its ids couldn't be read (Windows: the disk's table or a volume's
    /// first sector), so nothing tells it from another card: its key is "",
    /// as a blank one's, but it is never chosen or written (writable)
    pub unread: bool,
    /// False for a card with ZyperOS's own system that has never been
    /// started: its games partition is made by its first start, and until
    /// then there is no ZyperOS/ and no version to read
    pub started: bool,
    /// The player's PICO-8 in Bios/PICO-8 on its games partition: its
    /// version, "" when its version.txt doesn't say (put there by hand), None
    /// when there is none (pico8.rs)
    pub pico8: Option<String>,
    /// PortMaster's own full installer in Roms/Ports/PortMaster-offline on
    /// its games partition. File presence only; it is not the offline offer.
    pub portmaster: bool,
    /// On a Flash Drive: what the handheld says of itself in its note at
    /// the drive's root (drive.rs), for Update over Flash Drive. None
    /// before a ZyperOS that writes it, and on every card
    pub handheld: Option<crate::drive::Handheld>,
    /// Its games partition's own id, as the system gives it (diskutil's
    /// VolumeUUID, lsblk's UUID, Windows's volume serial number): the same
    /// card known again once it is back in, for an Add games session
    /// resumed. New only when the partition is formatted again. None when
    /// there is none to read
    pub volume_id: Option<String>,
    /// Its partitions' names, as this computer's system reads them (none
    /// for a partition it can't read, an ext4 one on a Mac): the Migration
    /// Assistant names an old card's system by them (otheros.rs)
    pub labels: Vec<String>,
    /// The row of its Board step its boot partition's own file picks, by
    /// the page's value for it (board_on): its screen panel, or the R36S's
    /// board its file names. The page's update starts on it; the write keeps
    /// what the card has whether or not this is known (KEEP). None when the
    /// file names none, and while the boot partition isn't mounted
    pub board: Option<String>,
    /// The boards its boot partition's r36s-boot.txt fits, and whether it
    /// names one (r36s::fits), for Read That Card: none on a ZyperOS card of
    /// a handheld with no boards. None while that file can't be read, and
    /// for a card with no ZyperOS system
    #[serde(skip)]
    pub fits: Option<(Vec<&'static str>, bool)>,
    /// Where the volumes of a card with no ZyperOS system are mounted: where
    /// "Read my stock card" looks for the card the R36S came with
    /// (stocktree.rs). Empty on every other
    #[serde(skip)]
    pub roots: Vec<String>,
}

/// A Flash Drive mounted at `root`: its volume, and the handheld's note on it
fn read_flash_drive(card: &mut Card, root: &str) {
    card.volume = Some(root.to_string());
    card.handheld = crate::drive::read(Path::new(root));
}

/// The device whose system a boot partition's label names (Spec::boot_label):
/// PX2BOOT the GKD Pixel 2's, BRICKBOOT the Brick's, and so on; a handheld
/// another's image carries has that one's label, which names that one. None
/// for any other label.
pub fn system_of(label: &str) -> Option<Device> {
    Device::all().find(|d| !d.carried() && d.0.boot_label == label)
}

/// The games partition's label: ZYPEROS, or TORTOS on a card made before
/// ZyperOS
fn is_games(label: &str) -> bool {
    matches!(label, "ZYPEROS" | "TORTOS")
}

/// The vendor a ZyperOS handheld's Flash Drive gives the computer in its
/// SCSI inquiry (plastron's package/usbdrive/src/inquiry.h, held to this by
/// a test): ZyperOS on every handheld, and in every ZyperOS that has Flash
/// Drive, the ones that named the drive "ZyperOS <handheld> card" included.
/// No card reader and no flash drive says it. By the drive's own word, not
/// by what is on it: a card in a reader has ZYPEROS too, and a flash drive
/// formatted with no partition table is a disk like this one.
pub const FLASH_DRIVE_VENDOR: &str = "ZyperOS";

/// Whether a disk's vendor, as the system read it from the drive, is a
/// ZyperOS handheld's Flash Drive's. SCSI pads it with spaces to 8
/// characters, and a system may pass them on.
fn flash_drive_vendor(vendor: &str) -> bool {
    vendor.trim() == FLASH_DRIVE_VENDOR
}

/// What the page says of a handheld's Flash Drive (app.js's FLASH_DRIVE,
/// held to this by a test)
pub const FLASH_DRIVE: &str =
    "This is the handheld's Flash Drive, which shows only the card's ZYPEROS partition. To install or update, insert the card in a card reader.";

/// The system gave no whole list of its disks: which cards are in is not known
pub const NO_LIST: &str = "This computer did not list its disks.";

const AUDIO: &[&str] = &["mp3", "m4a", "m4b", "aac", "flac", "ogg", "opus", "wav"];

fn visible(name: &str) -> bool {
    !name.starts_with('.')
}

fn entries(dir: &Path) -> Vec<fs::DirEntry> {
    fs::read_dir(dir)
        .map(|it| {
            it.flatten()
                .filter(|e| visible(&e.file_name().to_string_lossy()))
                .collect()
        })
        .unwrap_or_default()
}

/// Whether the system refuses to let the installer read the volume at
/// `root` (macOS, until Removable Volumes is on for it): what is on it is
/// not known then, which is not the same as nothing
fn refused(root: &Path) -> bool {
    fs::read_dir(root).is_err_and(|e| e.kind() == std::io::ErrorKind::PermissionDenied)
}

/// Songs: every audio file anywhere under Music/.
fn count_songs(dir: &Path) -> u32 {
    entries(dir)
        .iter()
        .map(|e| {
            let p = e.path();
            if p.is_dir() {
                count_songs(&p)
            } else {
                let ext = p.extension().map(|x| x.to_string_lossy().to_lowercase());
                u32::from(ext.is_some_and(|x| AUDIO.contains(&x.as_str())))
            }
        })
        .sum()
}

/// Audiobooks: each folder or audio file straight in Audiobooks/ is one book,
/// however many chapter files it holds.
fn count_books(root: &Path) -> u32 {
    entries(&root.join("Audiobooks"))
        .iter()
        .filter(|e| {
            let p = e.path();
            p.is_dir()
                || p.extension()
                    .map(|x| x.to_string_lossy().to_lowercase())
                    .is_some_and(|x| AUDIO.contains(&x.as_str()))
        })
        .count() as u32
}

fn read_version(folder: &Path) -> Option<String> {
    let v = fs::read_to_string(folder.join("VERSION")).ok()?;
    let v = v.trim();
    (!v.is_empty()).then(|| v.to_string())
}

/// Fills in what a mounted volume holds. `system` is the device whose boot
/// partition the disk carries, if any (system_of).
fn read_contents(card: &mut Card, root: &Path, system: Option<Device>) {
    card.volume = Some(root.to_string_lossy().into_owned());
    if let Some((free, all)) = crate::portmaster::space(root) {
        card.free_bytes = Some(free);
        card.used_bytes = Some(all.saturating_sub(free));
    }
    card.device = system;
    for os in ["ZyperOS", "TortOS"] {
        let folder = root.join(os);
        if system.is_some() && folder.is_dir() {
            card.os = Some(os.to_string());
            card.version = read_version(&folder);
            break;
        }
    }
    card.blocked = refused(root);
    card.games = crate::cardgames::count(root);
    card.songs = count_songs(&root.join("Music"));
    card.books = count_books(root);
    card.pico8 = system.and_then(|_| crate::pico8::on_card(root));
    card.portmaster = system.is_some() && crate::portmaster::on_card(root);
}

#[cfg(target_os = "macos")]
mod system {
    use super::*;
    use plist::Value;
    use std::process::Command;

    fn diskutil(args: &[&str]) -> Option<Value> {
        let out = Command::new("diskutil").args(args).output().map_err(|e| log_line!("diskutil {}: {e}", args.join(" "))).ok()?;
        let read = out.status.success().then(|| Value::from_reader_xml(&out.stdout[..]).ok()).flatten();
        if read.is_none() {
            log_line!("diskutil {}: {}, {}", args.join(" "), out.status, String::from_utf8_lossy(if out.stderr.is_empty() { &out.stdout } else { &out.stderr }).trim().chars().take(300).collect::<String>());
        }
        read
    }

    /// The whole disks `diskutil list` gave
    fn disks_in(all: &Value) -> Vec<&plist::Dictionary> {
        all.as_dictionary().and_then(|d| d.get("AllDisksAndPartitions")).and_then(Value::as_array)
            .map(|a| a.iter().filter_map(Value::as_dictionary).collect()).unwrap_or_default()
    }

    /// Whether a list of every disk is whole: the disk the system runs from
    /// is always one of them. diskutil can end well with none, before the
    /// disk service answered it (2 lists of 259, 2026-12-25), which says
    /// nothing about the cards
    pub(super) fn whole_list(all: &Value, system: &[String]) -> bool {
        disks_in(all).iter().any(|d| system.contains(&text(d, "DeviceIdentifier")))
    }

    fn text(d: &plist::Dictionary, key: &str) -> String {
        d.get(key).and_then(Value::as_string).unwrap_or("").to_string()
    }

    fn flag(d: &plist::Dictionary, key: &str) -> bool {
        d.get(key).and_then(Value::as_boolean).unwrap_or(false)
    }

    /// The whole disk a disk or partition identifier is on: disk0 for
    /// disk0s2
    pub(crate) fn whole(id: &str) -> String {
        let digits = id.strip_prefix("disk").map_or(0, |r| r.bytes().take_while(u8::is_ascii_digit).count());
        id[..("disk".len() + digits).min(id.len())].to_string()
    }

    /// The disks the running system is on: the whole disk under the volume
    /// at /, and for APFS the physical stores of its container, which is how
    /// a Mac started from an external drive names that drive.
    fn system_disks() -> Vec<String> {
        let Some(root) = diskutil(&["info", "-plist", "/"]) else { return Vec::new() };
        let Some(root) = root.as_dictionary() else { return Vec::new() };
        let mut disks = vec![whole(&text(root, "ParentWholeDisk"))];
        for store in root.get("APFSPhysicalStores").and_then(Value::as_array).into_iter().flatten() {
            if let Some(s) = store.as_dictionary() {
                disks.push(whole(&text(s, "APFSPhysicalStore")));
            }
        }
        disks.retain(|d| d.len() > "disk".len());
        disks
    }

    /// The disk's size and key now (card_key), whatever is mounted; None when
    /// it isn't there
    pub fn identity(id: &str) -> Option<(u64, String)> {
        let all = diskutil(&["list", "-plist", id])?;
        let disk = all.as_dictionary()?.get("AllDisksAndPartitions")?.as_array()?.iter()
            .filter_map(Value::as_dictionary).find(|d| text(d, "DeviceIdentifier") == id)?;
        let info = diskutil(&["info", "-plist", id])?;
        Some((info.as_dictionary()?.get("TotalSize").and_then(Value::as_unsigned_integer).unwrap_or(0), key_of(disk)))
    }

    /// card_key, from the disk's entry in `diskutil list -plist`: a GPT
    /// partition's own id, and the id macOS makes from its volume's, which
    /// stay when the volumes are unmounted
    pub(super) fn key_of(disk: &plist::Dictionary) -> String {
        let parts = disk.get("Partitions").and_then(Value::as_array).into_iter().flatten().filter_map(Value::as_dictionary);
        card_key(std::iter::once(disk).chain(parts).map(|p| {
            let size = p.get("Size").and_then(Value::as_unsigned_integer).unwrap_or(0);
            (size, vec![text(p, "DiskUUID"), text(p, "VolumeUUID")])
        }))
    }

    pub fn open_games(id: &str) -> Result<(), String> {
        let all = diskutil(&["list", "-plist", id]).ok_or("The card is not there anymore.")?;
        let parts: Vec<plist::Dictionary> = all
            .as_dictionary()
            .and_then(|d| d.get("AllDisksAndPartitions"))
            .and_then(Value::as_array)
            .and_then(|a| a.first())
            .and_then(Value::as_dictionary)
            .and_then(|d| d.get("Partitions"))
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(Value::as_dictionary).cloned().collect())
            .unwrap_or_default();
        let games = parts
            .iter()
            .find(|p| is_games(&text(p, "VolumeName")))
            .ok_or("This computer cannot see the card's ZYPEROS partition. Remove the card, insert it again, and choose Add or manage games.")?;
        if !text(games, "MountPoint").is_empty() {
            return Ok(());
        }
        let part = text(games, "DeviceIdentifier");
        let out = Command::new("diskutil")
            .args(["mount", &part])
            .output()
            .map_err(|e| format!("Opening the card's ZYPEROS partition: {e}"))?;
        if out.status.success() {
            Ok(())
        } else {
            Err(format!(
                "This computer could not open the card's ZYPEROS partition: {}",
                String::from_utf8_lossy(&out.stderr).trim()
            ))
        }
    }

    pub fn look() -> Result<Vec<Card>, String> {
        let all = diskutil(&["list", "-plist"]).ok_or(NO_LIST)?;
        // Without an answer, no disk is offered at all
        let system = system_disks();
        if !whole_list(&all, &system) {
            log_line!("diskutil list: {} disks, none of them the system's ({})", disks_in(&all).len(), system.join(" "));
            return Err(NO_LIST.into());
        }
        Ok(disks_in(&all).into_iter().filter_map(|d| card_at(d, &system)).collect())
    }

    /// The card `id`, asked about by itself: what a list of every disk says
    /// does not matter to it
    pub fn by_id(id: &str) -> Option<Card> {
        let system = system_disks();
        if system.is_empty() {
            return None;
        }
        let all = diskutil(&["list", "-plist", id])?;
        disks_in(&all).into_iter().find(|d| text(d, "DeviceIdentifier") == id).and_then(|d| card_at(d, &system))
    }

    fn card_at(disk: &plist::Dictionary, system: &[String]) -> Option<Card> {
        let id = text(disk, "DeviceIdentifier");
        if system.contains(&id) {
            return None;
        }
        let info = diskutil(&["info", "-plist", &id])?;
        card_of(disk, info.as_dictionary()?)
    }

    /// A ZyperOS handheld's Flash Drive, by the name macOS gives the medium:
    /// "<vendor> <product> Media", which IOBlockStorageDriver::acceptNewMedia
    /// makes from the drive's own inquiry (IOStorageFamily), so "ZyperOS
    /// Games partition Media", and "ZyperOS R36S card Media" from a handheld
    /// that named its drive so
    pub(super) fn flash_drive_media(name: &str) -> bool {
        name.strip_prefix(FLASH_DRIVE_VENDOR).is_some_and(|rest| rest.starts_with(' '))
    }

    /// The card a whole disk is, from its entry in `diskutil list -plist`
    /// and its `diskutil info -plist`; None for a disk that is no card
    pub(super) fn card_of(disk: &plist::Dictionary, info: &plist::Dictionary) -> Option<Card> {
        // A card: removable media, a real device, not a disk image
        if !flag(info, "RemovableMedia")
            || text(info, "VirtualOrPhysical") == "Virtual"
            || text(info, "BusProtocol") == "Disk Image"
        {
            return None;
        }
        let partitions: Vec<&plist::Dictionary> = disk
            .get("Partitions")
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(Value::as_dictionary).collect())
            .unwrap_or_default();
        let system = partitions.iter().find_map(|p| system_of(&text(p, "VolumeName")));
        let started = system.is_none() || partitions.iter().any(|p| is_games(&text(p, "VolumeName")));
        let size = info.get("TotalSize").and_then(Value::as_unsigned_integer).unwrap_or(0);
        let labels: Vec<String> =
            partitions.iter().map(|p| text(p, "VolumeName")).filter(|n| !n.is_empty()).collect();
        let mut card = Card {
            labels,
            id: text(disk, "DeviceIdentifier"),
            name: text(info, "MediaName"),
            size_bytes: size,
            key: key_of(disk),
            reader: text(info, "MediaName"),
            // An SD card's lock switch, down
            locked: info.get("WritableMedia").and_then(Value::as_boolean) == Some(false),
            flash_drive: false,
            fixed: false,
            unread: false,
            device: None,
            os: None,
            version: None,
            games: 0,
            songs: 0,
            books: 0,
            volume: None,
            blocked: false,
            free_bytes: None,
            used_bytes: None,
            started,
            pico8: None,
            portmaster: false,
            handheld: None,
            volume_id: None,
            board: None,
            fits: None,
            roots: Vec::new(),
        };
        // A handheld's Flash Drive: the whole disk is its ZYPEROS, with no
        // partition table, which macOS mounts as the disk itself. Nothing of
        // a card to read on it
        if flash_drive_media(&text(info, "IORegistryEntryName")) {
            card.flash_drive = true;
            if let Some(name) = Some(text(disk, "VolumeName")).filter(|n| !n.is_empty()) {
                card.name = name;
            }
            if let Some(m) = Some(text(info, "MountPoint")).filter(|m| !m.is_empty()) {
                read_flash_drive(&mut card, &m);
            }
            return Some(card);
        }
        // Where the games are: ZYPEROS on a card with ZyperOS's own system
        // (on a Brick card not started yet the largest is its root), else
        // the largest partition
        let main = if system.is_some() {
            partitions.iter().find(|p| is_games(&text(p, "VolumeName")))
        } else {
            partitions
                .iter()
                .max_by_key(|p| p.get("Size").and_then(Value::as_unsigned_integer).unwrap_or(0))
        };
        if let Some(name) = main.map(|p| text(p, "VolumeName")).filter(|n| !n.is_empty()) {
            card.name = name;
        }
        card.volume_id = main.map(|p| text(p, "VolumeUUID")).filter(|u| !u.is_empty());
        match main.map(|p| text(p, "MountPoint")).filter(|m| !m.is_empty()) {
            Some(m) => read_contents(&mut card, Path::new(&m), system),
            None => card.device = system,
        }
        // The row its boot partition's own file picks, where it is mounted,
        // and the handheld its brick-boot.txt names (carried.rs)
        if let Some(d) = system {
            let boot = partitions
                .iter()
                .find(|p| text(p, "VolumeName") == d.spec().boot_label)
                .map(|p| text(p, "MountPoint"))
                .filter(|m| !m.is_empty());
            card.board = boot.as_deref().and_then(|m| board_on(Path::new(m), d));
            card.fits = fits_on(boot.as_deref(), d);
            named_on_boot(&mut card, boot.as_deref(), d);
        } else {
            card.roots = partitions.iter().map(|p| text(p, "MountPoint")).filter(|m| !m.is_empty()).collect();
        }
        Some(card)
    }
}

/// Linux: lsblk, which every distribution has, for disks and their
/// partitions' labels and mount points. A card shows as the Pixel 2's or the
/// Brick's from its boot partition's label even before the desktop mounts it;
/// what is on it can only be read once it is mounted. A desktop mounts a
/// card's partitions by itself, or only once one is clicked (Ubuntu 26.04's
/// live session, 2026-10-24): a card's FAT and exFAT partitions not mounted
/// are mounted here, once each time it goes in, through udisks, as the desktop
/// would, without a password, tried again over the next polls while one is
/// still not mounted (right after a card goes in, lsblk can know a partition a
/// moment before udisks does, and the first try fails). The installer reads
/// what is on a card through them, and a move and a restore copy files through
/// them.
#[cfg(target_os = "linux")]
mod system {
    use super::*;
    use serde_json::Value;
    use std::process::Command;

    pub(super) fn lsblk() -> Option<String> {
        let out = Command::new("lsblk")
            .args(["-J", "-b", "-o", "NAME,PATH,SIZE,RM,TRAN,RO,TYPE,VENDOR,MODEL,LABEL,FSTYPE,MOUNTPOINT,MOUNTPOINTS,UUID,PARTUUID"])
            .output()
            .ok()?;
        out.status.success().then(|| String::from_utf8_lossy(&out.stdout).into_owned())
    }

    /// The disk's size and key now (card_key), whatever is mounted; None when
    /// it isn't there. Mounts nothing: the helper asks it too, as root. After
    /// settle, else the ids may be another card's
    pub fn identity(id: &str) -> Option<(u64, String)> {
        parse(&lsblk()?).into_iter().find(|c| c.id == id).map(|c| (c.size_bytes, c.key))
    }

    /// lsblk has the ids from udev, which reads a card put in a moment after
    /// the kernel has it: asked before they count (super::settled)
    pub fn settle() -> Result<(), String> {
        super::settled(Command::new("udevadm").args(["settle", "--timeout=10"]).status())
    }

    /// card_key, from the disk's entry in lsblk's JSON: each partition's id
    /// (an MBR's has the disk's signature in it) and its volume's
    fn key_of(disk: &Value) -> String {
        let parts = disk.get("children").and_then(Value::as_array).into_iter().flatten();
        card_key(std::iter::once(disk).chain(parts).map(|p| {
            (number(p.get("size")), vec![text(p, "partuuid").to_string(), text(p, "uuid").to_string()])
        }))
    }

    /// How many polls have tried to mount a card's partitions since it went
    /// in, up to TRIES: a card taken out comes off it
    static MOUNTED: std::sync::Mutex<Vec<(String, u32)>> = std::sync::Mutex::new(Vec::new());
    const TRIES: u32 = 5;

    pub fn look() -> Result<Vec<Card>, String> {
        lsblk().map(cards_of).ok_or_else(|| NO_LIST.into())
    }

    fn cards_of(mut json: String) -> Vec<Card> {
        let cards = parse(&json);
        let mut mounted = MOUNTED.lock().unwrap();
        mounted.retain(|(d, _)| cards.iter().any(|c| &c.id == d));
        let mut tried = Vec::new();
        for (disk, part) in unmounted(&json) {
            let n = mounted.iter().find(|(d, _)| *d == disk).map_or(0, |(_, n)| *n);
            if n >= TRIES {
                continue;
            }
            let _ = Command::new("udisksctl").args(["mount", "-b", &part, "--no-user-interaction"]).output();
            if !tried.contains(&disk) {
                tried.push(disk);
            }
        }
        for disk in &tried {
            match mounted.iter_mut().find(|(d, _)| d == disk) {
                Some((_, n)) => *n += 1,
                None => mounted.push((disk.clone(), 1)),
            }
        }
        let tried = !tried.is_empty();
        if tried {
            json = lsblk().unwrap_or(json);
        }
        parse(&json)
    }

    /// The FAT and exFAT partitions of the cards parse lists that have no
    /// mount point: (the card, the partition)
    pub(super) fn unmounted(json: &str) -> Vec<(String, String)> {
        let Ok(root) = serde_json::from_str::<Value>(json) else { return Vec::new() };
        let ids: Vec<String> = parse(json).into_iter().filter(|c| !c.fixed).map(|c| c.id).collect();
        let mut out = Vec::new();
        for d in root.get("blockdevices").and_then(Value::as_array).into_iter().flatten() {
            let path = text(d, "path");
            if !ids.iter().any(|i| i == path) {
                continue;
            }
            for p in d.get("children").and_then(Value::as_array).into_iter().flatten() {
                if text(p, "mountpoint").is_empty() && matches!(text(p, "fstype"), "vfat" | "exfat") {
                    out.push((path.to_string(), text(p, "path").to_string()));
                }
            }
        }
        out
    }

    // lsblk's JSON changed over the years: flags and sizes were strings
    // ("1", "64021856256") before util-linux 2.33 and are true and numbers since
    fn truthy(v: Option<&Value>) -> bool {
        match v {
            Some(Value::Bool(b)) => *b,
            Some(Value::String(s)) => s == "1",
            Some(Value::Number(n)) => n.as_u64() == Some(1),
            _ => false,
        }
    }

    fn number(v: Option<&Value>) -> u64 {
        match v {
            Some(Value::Number(n)) => n.as_u64().unwrap_or(0),
            Some(Value::String(s)) => s.parse().unwrap_or(0),
            _ => 0,
        }
    }

    fn text<'a>(v: &'a Value, key: &str) -> &'a str {
        v.get(key).and_then(Value::as_str).unwrap_or("").trim()
    }

    /// The running system's own disk is never a card: on a Raspberry Pi it is
    /// an SD card too, and a live USB stick's (Ubuntu's, 2026-10-24) is
    /// removable and mounted at /cdrom and under /var. A disk with anything
    /// mounted outside where desktops put removable drives is the system's:
    /// a partition, the whole disk, or what is inside a partition (an
    /// encrypted one, LVM's volumes), which lsblk has as its children.
    fn holds_the_system(d: &Value) -> bool {
        // MOUNTPOINT is one mount of a partition's, MOUNTPOINTS all of them: a
        // system on btrfs can have its root's disk at a folder in /mnt too
        let all = d.get("mountpoints").and_then(Value::as_array).into_iter().flatten().filter_map(Value::as_str);
        all.chain([text(d, "mountpoint")]).any(|m| {
            !m.is_empty() && m != "/mnt" && !["/media/", "/run/media/", "/mnt/"].iter().any(|r| m.starts_with(r))
        }) || d.get("children").and_then(Value::as_array).into_iter().flatten().any(holds_the_system)
    }

    /// An SD card in a slot of the computer's own. The other mmcblk disks are
    /// eMMC, soldered in: a fixed disk, and often the system's
    fn is_sd(name: &str) -> bool {
        fs::read_to_string(format!("/sys/block/{name}/device/type")).is_ok_and(|t| t.trim() == "SD")
    }

    pub(super) fn parse(json: &str) -> Vec<Card> {
        cards_in(json, &is_sd)
    }

    /// The cards in lsblk's JSON, by what each disk says of itself: RM, its
    /// medium comes out (a card in a reader, a flash drive), or an SD card in
    /// the computer's own slot, which has no RM. Not by HOTPLUG: that is the
    /// USB port's word, and a backup drive is on a USB port too. RM counts on
    /// USB alone: some kernels give it to an internal disk on a SATA port that
    /// takes a disk while the computer runs, and lsblk names no bus at all for
    /// some controllers' disks
    pub(super) fn cards_in(json: &str, is_sd: &dyn Fn(&str) -> bool) -> Vec<Card> {
        let Ok(root) = serde_json::from_str::<Value>(json) else { return Vec::new() };
        let Some(devices) = root.get("blockdevices").and_then(Value::as_array) else {
            return Vec::new();
        };
        let mut cards = Vec::new();
        for d in devices {
            let name = text(d, "name");
            let (rm, tran) = (truthy(d.get("rm")), text(d, "tran"));
            let removable = (rm && tran == "usb") || (name.starts_with("mmcblk") && is_sd(name));
            let fixed = !removable && (rm || tran == "usb");
            let size = number(d.get("size"));
            if text(d, "type") != "disk" || !(removable || fixed) || size == 0 {
                continue;
            }
            let parts: Vec<Value> = d.get("children").and_then(Value::as_array).cloned().unwrap_or_default();
            if holds_the_system(d) {
                continue;
            }
            let system = parts.iter().find_map(|p| system_of(text(p, "label")));
            let started = system.is_none() || parts.iter().any(|p| is_games(text(p, "label")));
            let model = text(d, "model");
            let mut card = Card {
                labels: parts.iter().map(|p| text(p, "label").to_string()).filter(|n| !n.is_empty()).collect(),
                id: text(d, "path").to_string(),
                name: if model.is_empty() { name.to_string() } else { model.to_string() },
                size_bytes: size,
                key: key_of(d),
                reader: model.to_string(),
                locked: truthy(d.get("ro")),
                flash_drive: false,
                fixed: false,
                unread: false,
                device: None,
                os: None,
                version: None,
                games: 0,
                songs: 0,
                books: 0,
                volume: None,
                blocked: false,
                free_bytes: None,
                used_bytes: None,
                started,
                pico8: None,
                portmaster: false,
                handheld: None,
                volume_id: None,
                board: None,
                fits: None,
                roots: Vec::new(),
            };
            // A handheld's Flash Drive, by its vendor (lsblk's VENDOR, the
            // drive's inquiry as the kernel keeps it in the disk's
            // device/vendor): the whole disk is its ZYPEROS, with no partition
            // table. Nothing of a card to read on it
            if flash_drive_vendor(text(d, "vendor")) {
                card.flash_drive = true;
                if let Some(l) = Some(text(d, "label")).filter(|l| !l.is_empty()) {
                    card.name = l.to_string();
                }
                if let Some(m) = Some(text(d, "mountpoint")).filter(|m| !m.is_empty()) {
                    read_flash_drive(&mut card, m);
                }
                cards.push(card);
                continue;
            }
            if fixed {
                card.fixed = true;
                cards.push(card);
                continue;
            }
            // Where the games are: ZYPEROS on a card with ZyperOS's own system,
            // never its root, which a desktop may mount too (and whose label,
            // rootfs, once named the card); else the largest partition
            let main = if system.is_some() {
                parts.iter().find(|p| is_games(text(p, "label")))
            } else {
                parts.iter().max_by_key(|p| number(p.get("size")))
            };
            if let Some(l) = main.map(|p| text(p, "label")).filter(|l| !l.is_empty()) {
                card.name = l.to_string();
            }
            card.volume_id = main.map(|p| text(p, "uuid")).filter(|u| !u.is_empty()).map(str::to_string);
            match main.map(|p| text(p, "mountpoint")).filter(|m| !m.is_empty()) {
                Some(m) => read_contents(&mut card, Path::new(m), system),
                None => card.device = system,
            }
            // The row its boot partition's own file picks, where it is mounted,
            // and the handheld its brick-boot.txt names (carried.rs)
            if let Some(d) = system {
                let boot = parts
                    .iter()
                    .find(|p| text(p, "label") == d.spec().boot_label)
                    .map(|p| text(p, "mountpoint"))
                    .filter(|m| !m.is_empty());
                card.board = boot.and_then(|m| board_on(Path::new(m), d));
                card.fits = fits_on(boot, d);
                named_on_boot(&mut card, boot, d);
            } else {
                card.roots = parts.iter().map(|p| text(p, "mountpoint").to_string()).filter(|m| !m.is_empty()).collect();
            }
            cards.push(card);
        }
        cards
    }
}

/// Windows: the disks whose media is removable (a card in a reader; never a
/// hard drive, internal or external), each with the drive letters on it, so a
/// card with ZyperOS's own system (PX2BOOT or BRICKBOOT, and ZYPEROS) shows once.
/// The disk Windows runs from is never offered, removable or not (Windows To
/// Go, a PC started from a USB drive).
/// By disk, not by letter: Windows doesn't always mount a card's partitions
/// (seen 2026-10-24, on a machine where it had before), and a blank card, or
/// one an interrupted install left without a table, has no readable volume at
/// all. Either way the card is still listed. A card whose data partitions have
/// no letters gets them, tried over the first polls after it goes in, as
/// Windows would have given them: the installer reads what is on a card through its letters.
#[cfg(windows)]
mod system {
    use super::*;
    use std::collections::BTreeMap;
    use windows::core::PCWSTR;
    use windows::Win32::Foundation::{CloseHandle, HANDLE};
    use windows::Win32::Storage::FileSystem::{
        CreateFileW, GetLogicalDrives, GetVolumeInformationW, FILE_FLAGS_AND_ATTRIBUTES,
        FILE_SHARE_READ, FILE_SHARE_WRITE, OPEN_EXISTING,
    };
    use windows::Win32::System::Ioctl::{IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, IOCTL_STORAGE_GET_DEVICE_NUMBER};
    use windows::Win32::System::IO::DeviceIoControl;

    /// CTL_CODE(IOCTL_STORAGE_BASE 0x2d, 0x500, METHOD_BUFFERED,
    /// FILE_ANY_ACCESS): winioctl.h's value
    const IOCTL_STORAGE_QUERY_PROPERTY: u32 = 0x002D_1400;

    fn wide(s: &str) -> Vec<u16> {
        s.encode_utf16().chain(Some(0)).collect()
    }

    /// Opened with no access at all: enough to ask questions, never to write.
    fn open(path: &str) -> Option<HANDLE> {
        let w = wide(path);
        unsafe {
            CreateFileW(PCWSTR(w.as_ptr()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING,
                        FILE_FLAGS_AND_ATTRIBUTES(0), None)
        }
        .ok()
    }

    fn disk_number(letter: char) -> Option<u32> {
        let h = open(&format!("\\\\.\\{letter}:"))?;
        // STORAGE_DEVICE_NUMBER: type, number, partition
        let mut out = [0u32; 3];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, None, 0, Some(out.as_mut_ptr() as *mut _),
                            std::mem::size_of_val(&out) as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        ok.then_some(out[1])
    }

    /// The disk's size, 0 when there is no medium. The geometry request, as
    /// it needs no access to the disk: asking for its length needs read
    /// access, which takes an administrator, and quietly gave 0 without one
    /// (2026-10-07). An empty slot in a reader refuses it, or says 0.
    fn disk_size(disk: u32) -> u64 {
        let Some(h) = open(&format!("\\\\.\\PhysicalDrive{disk}")) else { return 0 };
        // DISK_GEOMETRY_EX: a 24-byte DISK_GEOMETRY, then the size; u64s for
        // the alignment, and room for the partition and detection data after
        let mut out = [0u64; 32];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, None, 0, Some(out.as_mut_ptr() as *mut _),
                            std::mem::size_of_val(&out) as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        if ok && n >= 32 { out[3] } else { 0 }
    }

    /// The disk's key (layout_key); "" for one with nothing on it to tell by,
    /// None when its table or a volume's first sector couldn't be read
    fn disk_key(disk: u32) -> Option<String> {
        let h = open(&format!("\\\\.\\PhysicalDrive{disk}"))?;
        // Room for the head and 128 partitions, in u64s for the alignment
        let mut out = [0u64; (48 + 128 * 144) / 8];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, None, 0, Some(out.as_mut_ptr() as *mut _),
                            std::mem::size_of_val(&out) as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        if !ok {
            return None;
        }
        let bytes: Vec<u8> = out.iter().flat_map(|w| w.to_le_bytes()).take(n as usize).collect();
        layout_key(&bytes, |at| {
            // Read from the disk itself, not through a drive letter: letters
            // come late, and the card's volumes are locked for the write
            use std::io::{Read, Seek, SeekFrom};
            let mut sector = vec![0u8; HEAD_READ];
            std::fs::File::open(format!("\\\\.\\PhysicalDrive{disk}"))
                .and_then(|mut f| f.seek(SeekFrom::Start(at)).and_then(|_| f.read_exact(&mut sector)))
                .ok()
                .map(|()| sector)
        })
    }

    /// The disk's size and key now, whatever is mounted; None when it isn't
    /// there. Gives no letters: it is asked while the card is being written
    pub fn identity(id: &str) -> Option<(u64, String)> {
        let disk = id.strip_prefix("\\\\.\\PhysicalDrive")?.parse().ok()?;
        Some((disk_size(disk), disk_key(disk)?)).filter(|(size, _)| *size > 0)
    }

    /// The volume's label, or None when there is no volume to read: an empty
    /// card reader slot.
    fn label(letter: char) -> Option<String> {
        let root = wide(&format!("{letter}:\\"));
        let mut name = [0u16; 261];
        unsafe { GetVolumeInformationW(PCWSTR(root.as_ptr()), Some(&mut name), None, None, None, None) }.ok()?;
        let len = name.iter().position(|&c| c == 0).unwrap_or(name.len());
        Some(String::from_utf16_lossy(&name[..len]))
    }

    /// A volume's serial number, set when it was formatted
    fn serial(letter: char) -> Option<String> {
        let root = wide(&format!("{letter}:\\"));
        let mut serial = 0u32;
        unsafe { GetVolumeInformationW(PCWSTR(root.as_ptr()), None, Some(&mut serial), None, None, None) }.ok()?;
        Some(format!("{:04X}-{:04X}", serial >> 16, serial & 0xFFFF))
    }

    /// What the disk says of itself (Described): STORAGE_DEVICE_DESCRIPTOR,
    /// asked with no access to the disk
    fn describe(disk: u32) -> Option<Described> {
        let h = open(&format!("\\\\.\\PhysicalDrive{disk}"))?;
        // STORAGE_PROPERTY_QUERY: StorageDeviceProperty, PropertyStandardQuery
        let query = [0u8; 12];
        let mut out = [0u8; 1024];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, Some(query.as_ptr().cast()), 12,
                            Some(out.as_mut_ptr().cast()), out.len() as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        if !ok {
            return None;
        }
        described(&out[..(n as usize).min(out.len())])
    }

    /// How many polls have given letters to a disk's partitions since its card
    /// went in, up to TRIES: a disk with no card, or gone, comes off it
    static MOUNTED: std::sync::Mutex<Vec<(u32, u32)>> = std::sync::Mutex::new(Vec::new());
    const TRIES: u32 = 3;

    /// Letters for the card's data partitions that have none, through
    /// Windows' own storage commands (what Disk Management does): FAT and
    /// exFAT ones, never the Linux system partitions.
    fn mount_unlettered(disk: u32) {
        use std::os::windows::process::CommandExt;
        const CREATE_NO_WINDOW: u32 = 0x0800_0000;
        let script = format!(
            "Get-Partition -DiskNumber {disk} | Where-Object {{ -not $_.DriveLetter -and \
             $_.Type -match 'Basic|IFS|FAT' }} | Add-PartitionAccessPath -AssignDriveLetter"
        );
        let _ = std::process::Command::new("powershell")
            .args(["-NoProfile", "-NonInteractive", "-Command", &script])
            .creation_flags(CREATE_NO_WINDOW)
            .output();
    }

    /// Every drive letter, by the disk it is on, with its label: None for a
    /// letter with no readable volume behind it (an unformatted card)
    fn letters() -> BTreeMap<u32, Vec<(char, Option<String>)>> {
        let bits = unsafe { GetLogicalDrives() };
        let mut disks: BTreeMap<u32, Vec<(char, Option<String>)>> = BTreeMap::new();
        for i in 0..26u8 {
            if bits & (1 << i) == 0 {
                continue;
            }
            let letter = (b'A' + i) as char;
            if let Some(disk) = disk_number(letter) {
                disks.entry(disk).or_default().push((letter, label(letter)));
            }
        }
        disks
    }

    /// The disk Windows runs from: the one under %SystemDrive% (C:), and
    /// under the Windows folder's drive if that is another
    fn system_disks() -> Vec<u32> {
        let mut letters: Vec<char> = Vec::new();
        for var in ["SystemDrive", "windir"] {
            if let Some(c) = std::env::var(var).ok().and_then(|v| v.chars().next()) {
                letters.push(c.to_ascii_uppercase());
            }
        }
        if letters.is_empty() {
            letters.push('C');
        }
        letters.into_iter().filter_map(disk_number).collect()
    }

    pub fn look() -> Result<Vec<Card>, String> {
        Ok(cards_in())
    }

    fn cards_in() -> Vec<Card> {
        let mut letters = letters();
        let system_disks = system_disks();
        let mut mounted = MOUNTED.lock().unwrap();
        let mut cards = Vec::new();
        for disk in 0..32u32 {
            if system_disks.contains(&disk) {
                continue;
            }
            let Some(Described { removable, vendor, product }) = describe(disk) else {
                mounted.retain(|&(d, _)| d != disk);
                continue;
            };
            // A handheld's Flash Drive, by its vendor: the whole disk is its
            // ZYPEROS, with no partition table. Nothing of a card to read on
            // it, and no letters to give it here
            let flash_drive = flash_drive_vendor(&vendor);
            // An empty slot in a reader answers, but has no size: no card
            let size = disk_size(disk);
            if !removable || size == 0 {
                mounted.retain(|&(d, _)| d != disk);
                continue;
            }
            // Tried again over the next polls while it has no readable letter:
            // right after a card goes in, Windows may not have its partitions
            // ready for the first try
            let named: Vec<&str> =
                letters.get(&disk).into_iter().flatten().filter_map(|(_, l)| l.as_deref()).collect();
            let games_missing = named.iter().any(|l| system_of(l).is_some()) && !named.iter().any(|l| is_games(l));
            let n = mounted.iter().find(|(d, _)| *d == disk).map_or(0, |(_, n)| *n);
            if !flash_drive && (named.is_empty() || games_missing) && n < TRIES {
                mount_unlettered(disk);
                letters = self::letters();
                match mounted.iter_mut().find(|(d, _)| *d == disk) {
                    Some((_, n)) => *n += 1,
                    None => mounted.push((disk, 1)),
                }
            }
            let volumes: Vec<(char, String)> = letters
                .get(&disk)
                .map(|v| v.iter().filter_map(|(l, name)| Some((*l, name.clone()?))).collect())
                .unwrap_or_default();
            let system = volumes.iter().find_map(|(_, l)| system_of(l));
            let started = system.is_none() || volumes.iter().any(|(_, l)| is_games(l));
            let games = volumes.iter().find(|(_, l)| system.is_none() || is_games(l)).cloned();
            let roots = volumes.iter().map(|(letter, _)| format!("{letter}:\\")).collect();
            let reader = if product.is_empty() { format!("Removable drive {disk}") } else { product };
            let key = disk_key(disk);
            let mut card = Card {
                labels: volumes.iter().map(|(_, l)| l.clone()).filter(|n| !n.is_empty()).collect(),
                id: format!("\\\\.\\PhysicalDrive{disk}"),
                name: reader.clone(),
                size_bytes: size,
                key: key.clone().unwrap_or_default(),
                reader,
                locked: false,
                flash_drive,
                fixed: false,
                unread: key.is_none(),
                device: None,
                os: None,
                version: None,
                games: 0,
                songs: 0,
                books: 0,
                volume: None,
                blocked: false,
                free_bytes: None,
                used_bytes: None,
                started,
                pico8: None,
                portmaster: false,
                handheld: None,
                volume_id: None,
                board: None,
                fits: None,
                roots: Vec::new(),
            };
            if flash_drive {
                if let Some((_, l)) = volumes.iter().find(|(_, l)| !l.is_empty()) {
                    card.name = l.clone();
                }
                if let Some((letter, _)) = volumes.first() {
                    read_flash_drive(&mut card, &format!("{letter}:\\"));
                }
                cards.push(card);
                continue;
            }
            match games {
                Some((letter, l)) => {
                    card.name = if l.is_empty() { format!("{letter}:") } else { l };
                    card.volume_id = serial(letter);
                    read_contents(&mut card, Path::new(&format!("{letter}:\\")), system);
                }
                // Not started yet, or nothing readable on it: what its boot
                // partition says, if anything
                None => card.device = system,
            }
            // The row its boot partition's own file picks, where it has a
            // letter, and the handheld its brick-boot.txt names (carried.rs)
            if let Some(d) = system {
                let boot = volumes
                    .iter()
                    .find(|(_, l)| l == d.spec().boot_label)
                    .map(|(letter, _)| format!("{letter}:\\"));
                card.board = boot.as_deref().and_then(|m| board_on(Path::new(m), d));
                card.fits = fits_on(boot.as_deref(), d);
                named_on_boot(&mut card, boot.as_deref(), d);
            } else {
                card.roots = roots;
            }
            cards.push(card);
        }
        cards
    }
}

/// What a disk says of itself on Windows, from STORAGE_DEVICE_DESCRIPTOR:
/// whether its media is removable (a card reader says so; a USB hard drive
/// doesn't), and its vendor and product as the drive gave them in its
/// inquiry, for a card the reader's
#[cfg_attr(not(windows), allow(dead_code))]
#[derive(Debug, PartialEq)]
struct Described {
    removable: bool,
    vendor: String,
    product: String,
}

/// STORAGE_DEVICE_DESCRIPTOR's bytes as Windows returns them: RemovableMedia
/// at byte 10, the offsets of the vendor's and the product's strings at 12
/// and 16 (0 for none), each ended by a zero, within the 36-byte head and
/// what follows it. None when it is too short to be one.
#[cfg_attr(not(windows), allow(dead_code))]
fn described(out: &[u8]) -> Option<Described> {
    if out.len() < 36 {
        return None;
    }
    let string = |offset_at: usize| -> String {
        let at = u32::from_le_bytes(out[offset_at..offset_at + 4].try_into().unwrap()) as usize;
        match out.get(at..) {
            Some(rest) if at > 0 => {
                let end = rest.iter().position(|&b| b == 0).unwrap_or(rest.len());
                String::from_utf8_lossy(&rest[..end]).trim().to_string()
            }
            _ => String::new(),
        }
    };
    Some(Described { removable: out[10] != 0, vendor: string(12), product: string(16) })
}

/// Card's key, from the size and the ids of the disk and of each of its
/// partitions; "" for a card with no partition and no id, a blank one
fn card_key(parts: impl Iterator<Item = (u64, Vec<String>)>) -> String {
    let parts: Vec<(u64, String)> = parts.map(|(size, ids)| (size, ids.join("/"))).collect();
    if parts.len() < 2 && parts.iter().all(|(_, ids)| ids.trim_matches('/').is_empty()) {
        return String::new();
    }
    parts.iter().map(|(size, ids)| format!("{size}/{ids}")).collect::<Vec<_>>().join(" ")
}

/// Card's key on Windows, from DRIVE_LAYOUT_INFORMATION_EX's bytes: the kind
/// of table (0 an MBR, 1 a GPT) at 0 and the number of partitions at 4, the
/// disk's own id at 8 (an MBR's signature, a GPT's GUID), then from 48 each
/// partition's 144 bytes: its start at 8, its length at 16 and, for a GPT, its
/// own GUID at 48. `sector` gives the disk's HEAD_READ bytes from one of its
/// bytes, None when they can't be read: the serial number of the last
/// volume (volume_serial) is in the key, as two started cards made from one
/// image have the same table and signature, and the games partition each
/// one's first start makes is the last. A card with no table may come as one
/// partition from byte 0, with nothing of its own (head_key). None when
/// anything couldn't be read: a card is never taken for a blank one then
#[cfg_attr(not(windows), allow(dead_code))]
fn layout_key(out: &[u8], sector: impl Fn(u64) -> Option<Vec<u8>>) -> Option<String> {
    if out.len() < 48 {
        return None;
    }
    let hex = |b: &[u8]| b.iter().map(|x| format!("{x:02x}")).collect::<String>();
    let long = |b: &[u8]| u64::from_le_bytes(b.try_into().unwrap());
    let id = |b: &[u8]| if b.iter().all(|&x| x == 0) { String::new() } else { hex(b) };
    let gpt = match u32::from_le_bytes(out[..4].try_into().unwrap()) {
        0 => false,
        1 => true,
        // No table: a card formatted whole, or a blank one
        _ => return Some(head_key(&sector(0)?)),
    };
    let count = u32::from_le_bytes(out[4..8].try_into().unwrap()) as usize;
    // An MBR's four are always there, the empty ones with no length
    let parts: Vec<&[u8]> = out[48..].chunks_exact(144).take(count)
        .filter(|p| long(&p[16..24]) > 0 && long(&p[8..16]) > 0).collect();
    let Some(last) = parts.iter().map(|p| long(&p[8..16])).max() else { return Some(head_key(&sector(0)?)) };
    let disk = (0, vec![id(&out[8..if gpt { 24 } else { 12 }]), volume_serial(&sector(last)?)]);
    Some(card_key(std::iter::once(disk).chain(parts.iter().map(|p| {
        (long(&p[16..24]), vec![long(&p[8..16]).to_string(), if gpt { id(&p[48..64]) } else { String::new() }])
    }))))
}

/// How much of a volume layout_key and still_read read: its first sector,
/// and room for a superblock at 1024 (ext4's) or a header at 0 (LUKS's),
/// each with its id
const HEAD_READ: usize = 4096;

/// The key of a card with no table, from its first HEAD_READ bytes: its one
/// volume's serial; "" for a blank card, its bytes all 0 but for a cleared
/// table's signature; else their sum, as a volume this system can't name
/// (ext4, LUKS) is not a blank card, and its own id is among them
#[cfg_attr(not(windows), allow(dead_code))]
fn head_key(head: &[u8]) -> String {
    let serial = volume_serial(head);
    if !serial.is_empty() {
        return serial;
    }
    let signature = 510..512;
    if head.iter().enumerate().all(|(i, &b)| b == 0 || (signature.contains(&i) && head[signature.clone()] == [0x55, 0xaa])) {
        return String::new();
    }
    use sha2::{Digest, Sha256};
    let sum = Sha256::digest(head);
    format!("head/{}", sum[..8].iter().map(|x| format!("{x:02x}")).collect::<String>())
}

/// The serial number in a volume's first sector, the one its format gave it
/// (exFAT, NTFS, FAT32, FAT16); "" for any other
#[cfg_attr(not(windows), allow(dead_code))]
fn volume_serial(sector: &[u8]) -> String {
    if sector.len() < 512 || sector[510..512] != [0x55, 0xaa] {
        return String::new();
    }
    let at = match &sector[3..11] {
        b"EXFAT   " => 100..104,
        b"NTFS    " => 0x48..0x50,
        _ if sector[0x42] == 0x29 && &sector[0x52..0x5a] == b"FAT32   " => 0x43..0x47,
        _ if sector[0x26] == 0x29 => 0x27..0x2b,
        _ => return String::new(),
    };
    sector[at].iter().map(|x| format!("{x:02x}")).collect()
}

/// The cards in this computer. An error where the system did not say which
/// are in: never the same as none in
pub fn look() -> Result<Vec<Card>, String> {
    let all = system::look()?;
    crate::kept::cards(&all);
    Ok(all)
}

/// The card `id`, asked for by itself where the system can be
pub fn by_id(id: &str) -> Option<Card> {
    #[cfg(target_os = "macos")]
    return system::by_id(id);
    #[cfg(not(target_os = "macos"))]
    look().ok()?.into_iter().find(|c| c.id == id)
}

/// A card just written here with its games partition (Add games now):
/// that partition mounted, for its games, where this computer does not
/// mount it by itself. A Mac mounts only the games partition, never the
/// boot partition, which macOS would write its own folders to. Linux's
/// list() mounts it (udisksctl), and Windows gives it a letter itself
pub fn open_games(id: &str) -> Result<(), String> {
    #[cfg(target_os = "macos")]
    return system::open_games(id);
    #[cfg(not(target_os = "macos"))]
    {
        let _ = id;
        Ok(())
    }
}

/// What a card that is another one than the player chose says
pub const CHANGED: &str = "The card in that reader changed. Choose it again.";

/// Whether the disk `id` is still the card chosen, by its size and its key:
/// asked once more with the card open and nothing written yet, as the
/// system's password prompt can wait for minutes before the disk is opened,
/// and the card in the reader be changed meanwhile. From then on a card taken
/// out ends the write
pub fn still(id: &str, size: u64, key: &str) -> Result<(), String> {
    still_after(udev_settled, || while_open(system::identity(id), key), size, key)
}

/// What the system says of the disk while the write has it open. macOS takes
/// every partition of a disk off its list as soon as the whole disk is open
/// for writing, and puts them back when it is closed: a list with none says
/// nothing of which card it is, and only the size counts. The media's number
/// (same_media) and the card's own table and volumes, read through the disk
/// open (still_on), tell it then
fn while_open(now: Option<(u64, String)>, key: &str) -> Option<(u64, String)> {
    #[cfg(target_os = "macos")]
    let now = now.map(|(size, listed)| (size, if listed.is_empty() { key.to_string() } else { listed }));
    #[cfg(not(target_os = "macos"))]
    let _ = key;
    now
}

/// Whether the media in the reader is still the one listed as the card
/// chosen, by its number before and after the disk was opened
/// (device::media_id). A number not known is not the same
#[cfg(target_os = "macos")]
pub(crate) fn same_media(listed: Option<u64>, now: Option<u64>) -> Result<(), String> {
    match (listed, now) {
        (Some(a), Some(b)) if a == b => Ok(()),
        _ => Err(format!("{CHANGED} Nothing was written.")),
    }
}

/// What a check waits for before it asks the system: on Linux, udev to have
/// handled every disk put in (settled); elsewhere the system's answer is the
/// card's as it is
#[cfg(target_os = "linux")]
fn udev_settled() -> Result<(), String> {
    system::settle()
}
#[cfg(not(target_os = "linux"))]
fn udev_settled() -> Result<(), String> {
    Ok(())
}

/// still, once `settle` let it ask the system for the card's size and key now
fn still_after(
    settle: impl FnOnce() -> Result<(), String>,
    now: impl FnOnce() -> Option<(u64, String)>,
    size: u64,
    key: &str,
) -> Result<(), String> {
    settle()?;
    still_in(now(), size, key)
}

/// Whether udev has handled every disk put in, as `udevadm settle` said: on
/// Linux the ids lsblk gives are udev's, and until it has they may still be
/// those of the card that was in the reader before, which would match the
/// card chosen. Not settled, or no udevadm to ask: no write
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn settled(status: std::io::Result<std::process::ExitStatus>) -> Result<(), String> {
    match status {
        Ok(s) if s.success() => Ok(()),
        Ok(_) => Err("This computer is still reading the cards in it. Try again in a moment. Nothing was written.".into()),
        Err(e) => Err(format!("Couldn't ask udevadm whether this computer has read the card: {e}. Nothing was written.")),
    }
}

/// still, of the disk's size and key as they are now
pub(crate) fn still_in(now: Option<(u64, String)>, size: u64, key: &str) -> Result<(), String> {
    match now {
        Some((s, k)) if s == size && k == key => Ok(()),
        _ => Err(format!("{CHANGED} Nothing was written.")),
    }
}

/// Which system listed the cards, and so made their keys (key_of): macOS's
/// diskutil, or lsblk with udev's ids on Linux
#[derive(Clone, Copy, PartialEq, Debug)]
pub(crate) enum Lister {
    Diskutil,
    Lsblk,
}

/// still, of the card itself, read through the disk the write opened. The
/// system's list (still) has the card it last saw in that reader, and a
/// reader that doesn't say its card changed leaves it the one that was
/// there before; the write would go to the card in it now. Windows' list
/// reads the card itself (disk_key)
pub fn still_on(card: &mut impl crate::writer::Card, size: u64, key: &str) -> Result<(), String> {
    #[cfg(target_os = "macos")]
    return still_read(card, Lister::Diskutil, size, key);
    #[cfg(target_os = "linux")]
    return still_read(card, Lister::Lsblk, size, key);
    #[cfg(not(any(target_os = "macos", target_os = "linux")))]
    {
        let _ = (card, size, key);
        Ok(())
    }
}

/// Whether the card open has `key`: its table and its volumes' ids as
/// `lister` lists them (listed), read from it. It refuses only a card that
/// is surely another one; where it can't be sure, it says nothing (Unsure),
/// and the write goes on as the system's list allows. Left at its start
pub(crate) fn still_read(card: &mut impl crate::writer::Card, lister: Lister, size: u64, key: &str) -> Result<(), String> {
    let verdict = verdict(card, lister, size, key);
    card.seek(std::io::SeekFrom::Start(0))
        .map_err(|e| format!("Couldn't read the card to check it is the one chosen: {e}. Nothing was written."))?;
    match verdict {
        Verdict::Other => Err(format!("{CHANGED} Nothing was written.")),
        Verdict::Same | Verdict::Unsure => Ok(()),
    }
}

/// What a card's own bytes say of the card chosen
#[derive(Debug, PartialEq)]
enum Verdict {
    /// Its table and ids are the key's
    Same,
    /// Surely another card: a table and ids made exactly as the system
    /// makes them, and not the key's
    Other,
    /// Nothing sure: a layout or an id this can't make exactly as the
    /// system does, or a read that failed (a card gone fails the write)
    Unsure,
}

/// A layout or a read this can't be sure of (Verdict::Unsure)
#[derive(Debug)]
struct Unsure;

fn verdict(card: &mut impl crate::writer::Card, lister: Lister, size: u64, key: &str) -> Verdict {
    use std::io::SeekFrom;
    // On Linux from the card, not from the system's cache of the one before;
    // and a table counted in 512-byte sectors, as both systems count it on
    // a card of 512-byte blocks only
    if card.drop_cache().is_err() || card.block_size().map_or(true, |b| b != SECTOR) {
        return Verdict::Unsure;
    }
    let way = listed(
        &mut |at, len| {
            if at.checked_add(len as u64).is_none_or(|end| end > size) {
                return Err(Unsure);
            }
            card.seek(SeekFrom::Start(at)).map_err(|_| Unsure)?;
            let mut bytes = vec![0; len];
            card.read_exact(&mut bytes).map_err(|_| Unsure)?;
            Ok(bytes)
        },
        size,
        lister,
    );
    match way {
        Err(Unsure) => Verdict::Unsure,
        Ok(way) if same(&way, key) => Verdict::Same,
        Ok(_) => Verdict::Other,
    }
}

/// One way a system can list a card: each of its disk and partitions as
/// key_of has it, (size, ids), None for an id this can't tell, which any id
/// fits
type Listed = Vec<(u64, Vec<Option<String>>)>;

/// Bytes of the card, from where, how many
type ReadAt<'a> = dyn FnMut(u64, usize) -> Result<Vec<u8>, Unsure> + 'a;

const SECTOR: u64 = 512;

/// A partition of a card's table: where it is and how long, its number in
/// the system's names (disk4s5, sdb5), its GPT id, whether it holds the
/// logical ones
struct Part {
    start: u64,
    len: u64,
    number: u32,
    guid: Option<[u8; 16]>,
    extended: bool,
}

/// How `lister` lists a card with these bytes: by its table, or, with no
/// table or one with no partition, as one volume on the whole card. The
/// disk itself by its size only
fn listed(read: &mut ReadAt, size: u64, lister: Lister) -> Result<Listed, Unsure> {
    let head = read(0, HEAD_READ.min(size as usize))?;
    match table(read, &head, size, lister)? {
        Some((signature, parts)) if !parts.is_empty() => {
            let mut way: Listed = vec![(size, vec![None, None])];
            for p in &parts {
                if p.extended {
                    // Linux lists the extended partition as its first 1024
                    // bytes; macOS doesn't list it
                    if lister == Lister::Lsblk {
                        way.push((p.len.min(2 * SECTOR), vec![part_id(lister, signature, p), None]));
                    }
                    continue;
                }
                let volume = read(p.start, HEAD_READ.min(p.len as usize))?;
                way.push((p.len, vec![part_id(lister, signature, p), volume_id(lister, &volume)]));
            }
            Ok(way)
        }
        // diskutil lists no id for a volume on the whole card
        _ => Ok(vec![(size, vec![None, if lister == Lister::Lsblk { volume_id(lister, &head) } else { None }])]),
    }
}

/// An MBR's entry: its boot flag, its kind, its start and length in sectors
struct MbrEntry {
    boot: u8,
    kind: u8,
    start: u64,
    len: u64,
}

fn mbr_entries(sector: &[u8]) -> Vec<MbrEntry> {
    (0..4)
        .map(|i| {
            let e = &sector[446 + 16 * i..462 + 16 * i];
            let long = |at: usize| u32::from_le_bytes(e[at..at + 4].try_into().unwrap()) as u64;
            MbrEntry { boot: e[0], kind: e[4], start: long(8), len: long(12) }
        })
        .collect()
}

fn is_extended(kind: u8) -> bool {
    matches!(kind, 0x05 | 0x0F | 0x85)
}

/// Whether two of these partitions share a sector
fn overlap(parts: &[Part]) -> bool {
    let mut spans: Vec<(u64, u64)> = parts.iter().map(|p| (p.start, p.start + p.len)).collect();
    spans.sort();
    spans.windows(2).any(|w| w[0].1 > w[1].0)
}

/// A card's table: an MBR's signature (none for a GPT), and its partitions
type Table = (Option<u32>, Vec<Part>);

/// The card's table from its first sector `head`, as `lister`'s system
/// reads it: a GPT behind a protective entry (whose boot flag neither
/// reads), else an MBR's partitions and the logical ones, with its
/// signature. None for no table: no 0x55AA, or on Linux a boot flag that is
/// neither 0 nor 0x80 in any entry (msdos.c: a volume's boot code there).
/// Unsure where the two systems' ways aren't both known to be this one
fn table(read: &mut ReadAt, head: &[u8], size: u64, lister: Lister) -> Result<Option<Table>, Unsure> {
    // An Apple partition map: its driver map's "ER", or "PM" in sector 1.
    // macOS lists it with no 0x55AA, or over an MBR when its driver map is
    // there (IOApplePartitionScheme); Linux on kernels that read it (mac.c)
    if head.starts_with(b"ER") || head.get(512..514) == Some(b"PM") {
        return Err(Unsure);
    }
    if head.len() < 512 || head[510..512] != [0x55, 0xAA] {
        return Ok(None);
    }
    let mbr = mbr_entries(head);
    if mbr.iter().any(|e| e.kind == 0xEE) {
        // Linux takes it for a GPT only when the entry starts at sector 1
        // (efi.c, pmbr_part_valid)
        // macOS reads a second one as an MBR (IOGUIDPartitionScheme)
        if !mbr.iter().any(|e| e.kind == 0xEE && e.start == 1)
            || (lister == Lister::Diskutil && mbr.iter().filter(|e| e.kind == 0xEE).count() > 1)
        {
            return Err(Unsure);
        }
        return gpt(read, size, lister).map(|parts| Some((None, parts)));
    }
    // macOS checks the flag of the entries in use only
    // (IOFDiskPartitionScheme, isPartitionCorrupt), and what it lists then
    // isn't known
    match lister {
        Lister::Lsblk if !mbr.iter().all(flag) => return Ok(None),
        Lister::Diskutil if !mbr.iter().filter(|e| in_use(e)).all(flag) => return Err(Unsure),
        _ => {}
    }
    let sectors = size / SECTOR;
    let mut parts = Vec::new();
    let mut extended = None;
    for (i, e) in mbr.iter().enumerate() {
        if e.len == 0 {
            // Linux skips it; macOS may take an entry of a kind for one in use
            if lister == Lister::Diskutil && e.kind != 0 {
                return Err(Unsure);
            }
            continue;
        }
        // Not listed alike or not known: an entry of kind 0 with a length
        // (Linux lists it), one at the table's own sector (macOS skips it), a
        // second extended one, one past the card's end, and on macOS an
        // extended one of a kind other than 0x05. On Linux, a kind whose
        // partition it reads a label of its own in: Windows' dynamic disks
        // (ldm.c), and BSD's, Minix's, UnixWare's and Solaris' (msdos.c)
        if e.kind == 0 || e.start == 0
            || (is_extended(e.kind) && (extended.is_some() || e.start + e.len > sectors || (lister == Lister::Diskutil && e.kind != 0x05)))
            || (lister == Lister::Lsblk && (matches!(e.kind, 0x42 | 0x63 | 0x81 | 0xA5 | 0xA6 | 0xA9 | 0xBF) || (e.kind == 0x82 && solaris(read, e.start, sectors)?)))
        {
            return Err(Unsure);
        }
        // Both systems skip a partition that starts past the card's end, and
        // cut one that runs past it at the end (IOFDiskPartitionScheme's
        // instantiateMediaObject, blk_add_partition)
        if e.start >= sectors {
            continue;
        }
        if is_extended(e.kind) {
            extended = Some((e.start, e.len));
        }
        let len = e.len.min(sectors - e.start);
        parts.push(Part { start: e.start * SECTOR, len: len * SECTOR, number: i as u32 + 1, guid: None, extended: is_extended(e.kind) });
    }
    if overlap(&parts) {
        return Err(Unsure);
    }
    if let Some((first, len)) = extended {
        parts.extend(logicals(read, first, len, lister)?);
    }
    Ok(Some((Some(u32::from_le_bytes(head[440..444].try_into().unwrap())), parts)))
}

/// A boot flag both systems read as one: 0, or 0x80 for the partition
/// started
fn flag(e: &MbrEntry) -> bool {
    e.boot == 0 || e.boot == 0x80
}

/// Whether an entry may be one in use for macOS: anything in it
fn in_use(e: &MbrEntry) -> bool {
    e.kind != 0 || e.start != 0 || e.len > 0
}

/// Whether a partition of kind 0x82 at sector `start` holds Solaris' label,
/// which Linux reads partitions in (msdos.c, parse_solaris_x86): its
/// sanity word in the next sector
fn solaris(read: &mut ReadAt, start: u64, sectors: u64) -> Result<bool, Unsure> {
    if start + 1 >= sectors {
        return Ok(false);
    }
    let label = read((start + 1) * SECTOR, SECTOR as usize)?;
    Ok(label[12..16] == 0x600D_DEEE_u32.to_le_bytes())
}

/// The logical partitions in the extended one at sector `first`, `len`
/// long, by its chain of boot records as tools write it: each with its
/// partition in its first entry, inside the extended one, and the link to
/// the next in its second, past that partition. Numbered from 5, as both systems
/// name them. Another chain (more entries, an empty record, a link back or
/// out, no 0x55AA, more than 64 records, on macOS a flag, a link of
/// another kind than 0x05, or an entry of an extended kind with no length,
/// which it follows by its kind): Unsure
fn logicals(read: &mut ReadAt, first: u64, len: u64, lister: Lister) -> Result<Vec<Part>, Unsure> {
    let inside = |start: u64, n: u64| start >= first && start + n <= first + len;
    let mut parts = Vec::new();
    let mut at = first;
    loop {
        let record = read(at * SECTOR, SECTOR as usize)?;
        let e = mbr_entries(&record);
        let data = &e[0];
        if record[510..512] != [0x55, 0xAA] || e[2].len > 0 || e[3].len > 0 || parts.len() == 64
            || data.len == 0 || data.kind == 0 || is_extended(data.kind) || data.start == 0 || !inside(at + data.start, data.len)
            || (lister == Lister::Diskutil
                && (!e.iter().filter(|e| in_use(e)).all(flag) || (e[1].len > 0 && e[1].kind != 0x05) || e.iter().any(|e| e.len == 0 && is_extended(e.kind))))
        {
            return Err(Unsure);
        }
        parts.push(Part { start: (at + data.start) * SECTOR, len: data.len * SECTOR, number: 5 + parts.len() as u32, guid: None, extended: false });
        let link = &e[1];
        if link.len == 0 {
            return Ok(parts);
        }
        // The next record comes after this one's partition, as tools write
        // it. One out of the extended partition has its own partition out of
        // it too, which the next round refuses
        let next = first + link.start;
        if !is_extended(link.kind) || next < at + data.start + data.len {
            return Err(Unsure);
        }
        at = next;
    }
}

/// The CRC32 a GPT keeps of its header and of its entries (IEEE 802.3)
fn crc32(bytes: &[u8]) -> u32 {
    !bytes.iter().fold(!0u32, |crc, &b| (0..8).fold(crc ^ b as u32, |c, _| if c & 1 == 1 { (c >> 1) ^ 0xEDB8_8320 } else { c >> 1 }))
}

/// A GPT's partitions, numbered by their place, from its header in sector 1
/// as both systems check it (efi.c's is_gpt_valid, IOGUIDPartitionScheme):
/// its signature, size and CRC32, that it is where it says, 128-byte
/// entries and their CRC32. Unsure when it fails one (macOS then lists the
/// protective entry as a partition, Linux nothing: it reads the copy at the
/// end only when started with "gpt"), for an entry out of the usable
/// sectors or over another one, and on macOS for one a sector long, which
/// it skips as a placeholder (IOGUIDPartitionScheme) and Linux lists
fn gpt(read: &mut ReadAt, size: u64, lister: Lister) -> Result<Vec<Part>, Unsure> {
    let h = read(SECTOR, SECTOR as usize)?;
    let long = |b: &[u8], at: usize| u64::from_le_bytes(b[at..at + 8].try_into().unwrap());
    let word = |b: &[u8], at: usize| u32::from_le_bytes(b[at..at + 4].try_into().unwrap());
    let header = word(&h, 12) as usize;
    // macOS may refuse a revision other than 1.0, Linux doesn't read it
    if &h[..8] != b"EFI PART" || word(&h, 8) != 0x0001_0000 || !(92..=512).contains(&header) || long(&h, 24) != 1 {
        return Err(Unsure);
    }
    let mut zeroed = h[..header].to_vec();
    zeroed[16..20].fill(0);
    let (first, last, count, each) = (long(&h, 40), long(&h, 48), word(&h, 80) as usize, word(&h, 84) as usize);
    if crc32(&zeroed) != word(&h, 16) || each != 128 || count == 0 || count > 128 || first > last || last >= size / SECTOR {
        return Err(Unsure);
    }
    let at = long(&h, 72).checked_mul(SECTOR).ok_or(Unsure)?;
    let listed = read(at, (count * each).div_ceil(SECTOR as usize) * SECTOR as usize)?;
    if crc32(&listed[..count * each]) != word(&h, 88) {
        return Err(Unsure);
    }
    let mut parts = Vec::new();
    // An entry of no kind is unused, and neither system lists it
    for (i, e) in listed.chunks_exact(each).take(count).enumerate().filter(|(_, e)| e[..16].iter().any(|&b| b != 0)) {
        let (start, end) = (long(e, 32), long(e, 40));
        if start < first || end > last || end < start || (lister == Lister::Diskutil && end == start) {
            return Err(Unsure);
        }
        parts.push(Part { start: start * SECTOR, len: (end - start + 1) * SECTOR, number: i as u32 + 1, guid: Some(e[16..32].try_into().unwrap()), extended: false });
    }
    if overlap(&parts) {
        return Err(Unsure);
    }
    Ok(parts)
}

/// A partition's own id as `lister` lists it: a GPT's, diskutil's in
/// capitals; on Linux an MBR's is libblkid's, its table's signature and its
/// number. diskutil lists none for an MBR's, and a signature of 0 gives
/// libblkid none
fn part_id(lister: Lister, signature: Option<u32>, p: &Part) -> Option<String> {
    match (p.guid, signature) {
        (Some(g), _) => {
            // A GPT's GUID: its first three fields little-endian
            let bytes = [g[3], g[2], g[1], g[0], g[5], g[4], g[7], g[6], g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]];
            Some(uuid_text(&bytes, lister == Lister::Diskutil))
        }
        (None, Some(s)) if lister == Lister::Lsblk && s != 0 => Some(format!("{s:08x}-{:02x}", p.number)),
        _ => None,
    }
}

/// A UUID's 16 bytes as text, in capitals or not
fn uuid_text(b: &[u8], capitals: bool) -> String {
    let hex = |r: std::ops::Range<usize>| b[r].iter().map(|x| format!("{x:02x}")).collect::<String>();
    let text = format!("{}-{}-{}-{}-{}", hex(0..4), hex(4..6), hex(6..8), hex(8..10), hex(10..16));
    if capitals { text.to_uppercase() } else { text }
}

/// macOS's id for a volume from `data`, its own: an MD5 UUID (version 3) in
/// the namespace its file systems use, kFSUUIDNamespaceSHA1 (msdosfs's
/// msdosfs_generate_volume_uuid)
fn apple_uuid(data: &[u8]) -> String {
    use md5::Digest;
    const NAMESPACE: [u8; 16] = [0xB3, 0xE2, 0x0F, 0x39, 0xF2, 0x92, 0x11, 0xD6, 0x97, 0xA4, 0x00, 0x30, 0x65, 0x43, 0xEC, 0xAC];
    let mut sum: [u8; 16] = md5::Md5::new().chain_update(NAMESPACE).chain_update(data).finalize().into();
    sum[6] = (sum[6] & 0x0F) | 0x30;
    sum[8] = (sum[8] & 0x3F) | 0x80;
    uuid_text(&sum, true)
}

/// A FAT boot sector, by the checks macOS's msdosfs makes of one
/// (valid_boot_sector): its total sectors
fn fat_sectors(b: &[u8]) -> Option<u32> {
    if b.len() < 512 || !matches!(b[0], 0xE9 | 0xEB) {
        return None;
    }
    let short = |at: usize| u16::from_le_bytes([b[at], b[at + 1]]);
    let long = |at: usize| u32::from_le_bytes(b[at..at + 4].try_into().unwrap());
    let sectors = match short(19) {
        0 => long(32),
        n => n as u32,
    };
    let (bytes, cluster) = (short(11), b[13]);
    let ok = (512..=4096).contains(&bytes) && bytes.is_power_of_two() && cluster.is_power_of_two() && b[16] > 0
        && sectors > 0 && (short(17) > 0 || long(44) > 0);
    ok.then_some(sectors)
}

/// A FAT volume's serial, in its extended boot record (FAT32's at 64,
/// FAT12's and FAT16's at 36) after the signature 0x29. None with no
/// signature or a serial of 0: macOS gives no id then
fn fat_serial(b: &[u8], fat32: bool) -> Option<[u8; 4]> {
    let at = if fat32 { 64 } else { 36 };
    let serial: [u8; 4] = b[at + 3..at + 7].try_into().unwrap();
    (b[at + 2] == 0x29 && serial != [0; 4]).then_some(serial)
}

/// A FAT's or exFAT's serial as libblkid writes it
fn serial_text(s: [u8; 4]) -> String {
    format!("{:02X}{:02X}-{:02X}{:02X}", s[3], s[2], s[1], s[0])
}

/// The id `lister` gives the volume whose first HEAD_READ bytes are `head`:
/// FAT's and exFAT's on both, ext4's on Linux (macOS lists none for it).
/// None for one this doesn't know (NTFS, HFS+, APFS, and btrfs or ZFS,
/// whose first bytes are 0), or with an id it can't tell: an id this can't
/// make exactly as the system does is never compared
fn volume_id(lister: Lister, head: &[u8]) -> Option<String> {
    if head.len() >= 512 && &head[3..11] == b"EXFAT   " {
        let serial: [u8; 4] = head[100..104].try_into().unwrap();
        return (serial != [0; 4]).then(|| if lister == Lister::Diskutil { apple_uuid(&serial) } else { serial_text(serial) });
    }
    if let Some(sectors) = fat_sectors(head) {
        let short = |at: usize| u16::from_le_bytes([head[at], head[at + 1]]);
        return match lister {
            // msdosfs: FAT32 has no root directory entries; the UUID is of
            // the serial and the total sectors
            Lister::Diskutil => fat_serial(head, short(17) == 0).map(|s| apple_uuid(&[s, sectors.to_le_bytes()].concat())),
            // libblkid: FAT32 has no 16-bit FAT length
            Lister::Lsblk => fat_serial(head, short(22) == 0).filter(|_| head[510..512] == [0x55, 0xAA]).map(serial_text),
        };
    }
    // ext2, 3 and 4: the superblock at 1024, its magic at 56, its UUID at 104
    if lister == Lister::Lsblk && head.len() >= 1024 + 120 && head[1024 + 56..1024 + 58] == [0x53, 0xEF] {
        return Some(uuid_text(&head[1024 + 104..1024 + 120], false));
    }
    None
}

/// Whether a card listed this way has `key` (card_key): the disk first,
/// then its partitions in any order, each once, as the systems name them
/// in orders of their own. An id compared is one both have: the system
/// listed it, and this made it
fn same(way: &Listed, key: &str) -> bool {
    if key.is_empty() {
        return way.len() < 2;
    }
    let Some(keyed) = key
        .split(' ')
        .map(|part| {
            let mut f = part.split('/');
            Some((f.next()?.parse::<u64>().ok()?, f.collect::<Vec<_>>()))
        })
        .collect::<Option<Vec<_>>>()
    else {
        return false;
    };
    let fits = |(size, ids): &(u64, Vec<Option<String>>), (s, k): &(u64, Vec<&str>)| {
        size == s && ids.len() == k.len() && ids.iter().zip(k).all(|(id, k)| k.is_empty() || id.as_deref().is_none_or(|id| id == *k))
    };
    way.len() == keyed.len()
        && fits(&way[0], &keyed[0])
        && matched(&way[1..], &keyed[1..], &mut vec![false; way.len() - 1], &fits)
}

/// Whether each of `keyed` fits one of `parts`, a part used once
fn matched<A, B>(parts: &[A], keyed: &[B], used: &mut [bool], fits: &impl Fn(&A, &B) -> bool) -> bool {
    let Some((first, rest)) = keyed.split_first() else { return true };
    for i in 0..parts.len() {
        if !used[i] && fits(&parts[i], first) {
            used[i] = true;
            if matched(parts, rest, used, fits) {
                return true;
            }
            used[i] = false;
        }
    }
    false
}

/// Whether `id` is the card of `size` bytes and `key` this computer has now, one that can
/// be written: asked again right before a disk is opened for writing, so
/// nothing but a card from the list, the one the player confirmed, is ever
/// written, and never a handheld's Flash Drive. On Linux this runs in the
/// helper, as root: lsblk alone, mounting nothing. Else why not.
pub fn writable(id: &str, size: u64, key: &str) -> Result<(), String> {
    #[cfg(target_os = "linux")]
    let cards = || system::lsblk().map(|json| system::parse(&json)).ok_or_else(|| NO_LIST.to_string());
    #[cfg(not(target_os = "linux"))]
    let cards = system::look;
    writable_after(udev_settled, cards, id, size, key)
}

/// writable, once `settle` let it ask the system for the cards
fn writable_after(
    settle: impl FnOnce() -> Result<(), String>,
    cards: impl FnOnce() -> Result<Vec<Card>, String>,
    id: &str,
    size: u64,
    key: &str,
) -> Result<(), String> {
    settle()?;
    writable_in(&cards().map_err(|e| format!("{e} Nothing was written."))?, id, size, key)
}

/// writable, of the cards listed
fn writable_in(cards: &[Card], id: &str, size: u64, key: &str) -> Result<(), String> {
    match cards.iter().find(|c| c.id == id && c.size_bytes == size) {
        Some(c) if c.flash_drive => Err(flash_drive_refused()),
        Some(c) if c.fixed => Err(FIXED_REFUSED.into()),
        Some(c) if c.unread => Err(UNREAD.into()),
        Some(c) if c.key != key => Err(CHANGED.into()),
        Some(c) if !c.locked => alone(cards, c),
        _ => Err("That card is not there anymore, or it changed. Choose it again.".into()),
    }
}

/// Refused while another card here is like this one in all a card is known
/// by: which of the two a disk's name means could change unseen, as they are
/// plugged in again
pub fn alone(cards: &[Card], card: &Card) -> Result<(), String> {
    if cards.iter().any(|c| c.id != card.id && c.size_bytes == card.size_bytes && c.key == card.key && !c.flash_drive) {
        return Err("Two cards in this computer look the same. Take the other one out, and try again. Nothing was written.".into());
    }
    Ok(())
}

/// Read That Card: the card the handheld came with, among the cards in this
/// computer (stocktree::on_cards). With none, a ZyperOS card is what was
/// read: what its own file says of its board (Card::fits), or "unread" where
/// that file couldn't be read, so that it is never said to name none
pub fn read_stock(cards: &[Card]) -> crate::stocktree::Stock {
    use crate::stocktree::Stock;
    let volumes: Vec<(String, String)> = cards.iter().flat_map(|c| c.roots.iter().map(move |r| (c.id.clone(), r.clone()))).collect();
    let mut stock = crate::stocktree::on_cards(&volumes);
    if stock.found == "no-card" {
        let ours: Vec<&Card> = cards.iter().filter(|c| c.device.is_some() && !c.flash_drive && !c.fixed).collect();
        stock = match ours[..] {
            [] => stock,
            [c] => match c.fits.clone() {
                Some((boards, named)) => Stock { boards, named, card: Some(c.id.clone()), ..Stock::no("zyperos") },
                None => Stock { card: Some(c.id.clone()), ..Stock::no("unread") },
            },
            _ => Stock::no("several-zyperos"),
        };
    }
    stock_keyed(stock, cards)
}

/// The stock card found (stocktree::on_cards), with its ids as the list has
/// them: the page knows it by them again once it was out, in any reader.
/// Ids that couldn't be read yet: "unread", with no board taken from it,
/// known by its reader while it is in, and read again
pub fn stock_keyed(mut stock: crate::stocktree::Stock, cards: &[Card]) -> crate::stocktree::Stock {
    let card = stock.card.as_ref().and_then(|id| cards.iter().find(|c| &c.id == id));
    if card.is_some_and(|c| c.unread) {
        return crate::stocktree::Stock { card: stock.card, ..crate::stocktree::Stock::no("unread") };
    }
    stock.key = card.map(|c| c.key.clone());
    stock
}

/// What a write asked of a card whose ids couldn't be read says
pub const UNREAD: &str = "This computer could not read that card's partition table, so it cannot be told from another card. Take it out, put it in again, and choose it again. Nothing was written.";

/// What a write asked of a fixed disk says
pub const FIXED_REFUSED: &str = "This looks like a fixed disk, as a hard drive is. Put the card in another card reader. Nothing was written.";

/// Each handheld's screen as it is held, width by height, from its panel
/// in its profile (src/device/<id>_profile.c's panel_w and panel_h, the
/// two swapped where the panel is turned a quarter): Audio and Video's
/// "Fit the screen". Held to the profiles by a test
const SCREENS: &[(&str, u32, u32)] = &[
    ("pixel2", 640, 480), ("brick", 1024, 768), ("smartpro", 1280, 720), ("r36s", 640, 480), ("g350", 640, 480),
    ("smartpros", 1280, 720), ("r36splus", 720, 720), ("r36h", 640, 480), ("rgb20s", 640, 480), ("brickpro", 1024, 768),
    ("r46h", 1024, 768), ("r36hpromax", 1024, 768), ("r36ultrax", 1024, 768), ("rg35xxsp", 640, 480),
    ("rg35xxplus", 640, 480),
];

/// The screen of the handheld `id` (one of config/handhelds)
pub fn screen(id: &str) -> Option<(u32, u32)> {
    SCREENS.iter().find(|s| s.0 == id).map(|s| (s.1, s.2))
}

/// What a write asked of a handheld's Flash Drive says
pub fn flash_drive_refused() -> String {
    format!("{FLASH_DRIVE} Nothing was written.")
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs::{create_dir_all, write};

    fn card() -> Card {
        Card { id: "t".into(), name: String::new(), size_bytes: 0, key: String::new(), reader: String::new(), locked: false,
               flash_drive: false, fixed: false, unread: false, device: None, os: None, version: None, games: 0, songs: 0, books: 0, volume: None, blocked: false, free_bytes: None, used_bytes: None, started: true,
               pico8: None, portmaster: false, handheld: None, volume_id: None, labels: Vec::new(), board: None, fits: None, roots: Vec::new() }
    }

    /// A check that udev hasn't settled for asks the system nothing, and
    /// lets nothing be written
    #[test]
    fn no_check_before_udev_settled() {
        let refused = || Err::<(), String>("still reading".into());
        let asked = std::cell::Cell::new(false);
        let mine = Card { id: "disk4".into(), size_bytes: 64, key: "mine".into(), ..card() };
        let now = || {
            asked.set(true);
            Some((64, "mine".to_string()))
        };
        assert_eq!(still_after(refused, now, 64, "mine"), Err("still reading".into()));
        assert_eq!(writable_after(refused, || { asked.set(true); Ok(vec![mine.clone()]) }, "disk4", 64, "mine"),
                   Err("still reading".into()));
        assert!(!asked.get(), "the system was asked before udev settled");
        assert_eq!(still_after(|| Ok(()), now, 64, "mine"), Ok(()));
        assert_eq!(writable_after(|| Ok(()), || Ok(vec![mine.clone()]), "disk4", 64, "mine"), Ok(()));
    }

    /// The checks before a write as they run (still, writable): they ask the
    /// system's own tools, and on Linux only once udev has settled. Run again
    /// as a child with a diskutil, or a udevadm and an lsblk, of its own first
    /// on its PATH; the test changes their answers through the files they read
    #[cfg(any(target_os = "macos", target_os = "linux"))]
    #[test]
    fn the_checks_ask_the_system() {
        use std::os::unix::fs::PermissionsExt;
        const NAME: &str = "cards::tests::the_checks_ask_the_system";
        let Ok(dir) = std::env::var("ZYPEROS_FAKE_DISKS") else {
            let dir = std::env::temp_dir().join(format!("zyperos-fake-disks-{}", std::process::id()));
            create_dir_all(&dir).unwrap();
            for (tool, body) in fake::tools(&dir) {
                let script = format!("#!/bin/sh\necho \"$*\" >> '{}/{tool}.asked'\n{body}\n", dir.display());
                write(dir.join(tool), script).unwrap();
                fs::set_permissions(dir.join(tool), fs::Permissions::from_mode(0o755)).unwrap();
            }
            let child = std::process::Command::new(std::env::current_exe().unwrap())
                .args(["--exact", NAME, "--nocapture"])
                .env("PATH", format!("{}:/bin", dir.display()))
                .env("ZYPEROS_FAKE_DISKS", &dir)
                .output()
                .unwrap();
            let _ = fs::remove_dir_all(&dir);
            let out = format!("{}{}", String::from_utf8_lossy(&child.stdout), String::from_utf8_lossy(&child.stderr));
            assert!(child.status.success() && out.contains("1 passed"), "{out}");
            return;
        };
        let dir = Path::new(&dir);
        let size = 62_534_975_488;
        let (one, other) = fake::VOLUMES;
        let key = fake::key(one);
        let changed = format!("{CHANGED} Nothing was written.");
        fake::card(dir, one, false, false);
        // The card chosen, as the system lists it
        assert_eq!(still(fake::ID, size, &key), Ok(()));
        assert_eq!(writable(fake::ID, size, &key), Ok(()));
        // Another size, or a disk that isn't there
        assert_eq!(still(fake::ID, size + 512, &key), Err(changed.clone()));
        assert!(writable(fake::ID, size + 512, &key).is_err());
        assert_eq!(still(fake::GONE, size, &key), Err(changed.clone()));
        assert!(writable(fake::GONE, size, &key).is_err());
        // Another card in that reader, with other ids
        fake::card(dir, other, false, false);
        assert_eq!(still(fake::ID, size, &key), Err(changed.clone()));
        assert_eq!(writable(fake::ID, size, &key), Err(CHANGED.into()));
        // A twin of it in another reader, or its lock switch down
        fake::card(dir, one, true, false);
        assert!(writable(fake::ID, size, &key).is_err_and(|e| e.starts_with("Two cards in this computer look the same")));
        fake::card(dir, one, false, true);
        assert!(writable(fake::ID, size, &key).is_err());
        // Linux: a removable disk that isn't on USB is no card, though it has
        // the chosen card's own ids
        #[cfg(target_os = "linux")]
        {
            fake::card(dir, one, false, false);
            let json = fs::read_to_string(dir.join("lsblk.json")).unwrap();
            for bus in ["null", r#""sata""#] {
                write(dir.join("lsblk.json"), json.replace(r#""tran":"usb""#, &format!(r#""tran":{bus}"#))).unwrap();
                assert_eq!(writable(fake::ID, size, &key), Err(FIXED_REFUSED.into()), "{bus}");
            }
        }
        // Reader's last check reads the card open too: the list has the card
        // chosen, and the disk has another one's bytes. On Linux a file has no
        // block cache to drop, so the check says nothing of it
        fake::card(dir, one, false, false);
        std::fs::write(dir.join("other.img"), &listed_cards()[0].1).unwrap();
        let mut other = crate::device::DeviceCard::of_file(std::fs::File::open(dir.join("other.img")).unwrap());
        let read = crate::install::reader_still(&mut other, None, fake::ID, size, &key);
        #[cfg(target_os = "macos")]
        assert_eq!(read, Err(changed.clone()));
        #[cfg(target_os = "linux")]
        assert_eq!(read, Ok(()));
        // Linux: until udev has settled, nothing is written and lsblk isn't asked
        #[cfg(target_os = "linux")]
        {
            fake::card(dir, one, false, false);
            write(dir.join("settle"), "1").unwrap();
            let asked = |tool: &str| fs::read_to_string(dir.join(format!("{tool}.asked"))).unwrap_or_default();
            let lsblk = asked("lsblk").lines().count();
            let busy = "This computer is still reading the cards in it. Try again in a moment. Nothing was written.";
            assert_eq!(still(fake::ID, size, &key), Err(busy.into()));
            assert_eq!(writable(fake::ID, size, &key), Err(busy.into()));
            assert_eq!(asked("lsblk").lines().count(), lsblk, "lsblk was asked before udev settled");
            assert!(asked("udevadm").lines().all(|l| l == "settle --timeout=10"));
        }
    }

    /// macOS lists a disk open for writing with no partitions: its size
    /// counts then, and the card itself is read. An id it does list counts
    #[cfg(target_os = "macos")]
    #[test]
    fn a_list_with_no_partitions_says_nothing() {
        let is = |now: Option<(u64, &str)>| still_in(while_open(now.map(|(s, k)| (s, k.to_string())), "mine"), 64, "mine").is_ok();
        assert!(is(Some((64, ""))) && is(Some((64, "mine"))));
        assert!(!is(Some((64, "another's"))) && !is(Some((128, ""))) && !is(None));
    }

    #[cfg(target_os = "macos")]
    #[test]
    fn other_media_is_not_the_card_chosen() {
        assert!(same_media(Some(7), Some(7)).is_ok());
        for (listed, now) in [(Some(7), Some(8)), (Some(7), None), (None, Some(7)), (None, None)] {
            assert_eq!(same_media(listed, now), Err(format!("{CHANGED} Nothing was written.")));
        }
    }

    /// The last check as it runs on a Mac, with a real disk open for writing:
    /// a card's image attached as one. Its key is the one listed before it is
    /// opened. The card chosen passes, and another card's key does not
    #[cfg(target_os = "macos")]
    #[test]
    fn a_disk_open_for_writing_is_the_card_chosen() {
        struct Attached(String);
        impl Drop for Attached {
            fn drop(&mut self) {
                let _ = std::process::Command::new("hdiutil").args(["detach", "-force", &self.0]).output();
            }
        }
        let dir = std::env::temp_dir().join(format!("zyperos-open-disk-{}", std::process::id()));
        create_dir_all(&dir).unwrap();
        let changed = Err(format!("{CHANGED} Nothing was written."));
        // An extended partition of a kind whose list on macOS isn't known
        let mut odd = base_mbr();
        put_mbr(&mut odd, 0, &[(0, 0x0C, 64, 960), (0, 0x0F, 1024, 3072)]);
        put_mbr(&mut odd, 1024, &[(0, 0x83, 1, 511)]);
        let mut cards: Vec<(&str, &[u8], Option<&str>)> =
            listed_cards().iter().filter(|c| c.0 != "whole").map(|c| (c.0, &c.1[..], Some(c.2))).collect();
        cards.push(("odd", &odd, None));
        let mut media_ids = Vec::new();
        for (name, bytes, mac) in cards {
            let image = dir.join(format!("{name}.img"));
            write(&image, bytes).unwrap();
            let out = std::process::Command::new("hdiutil")
                .args(["attach", "-imagekey", "diskimage-class=CRawDiskImage", "-nomount"])
                .arg(&image)
                .output()
                .unwrap();
            let said = String::from_utf8_lossy(&out.stdout).into_owned();
            let dev = said.split_whitespace().next().unwrap_or_else(|| panic!("{name} not attached: {out:?}")).to_string();
            let disk = Attached(dev.clone());
            let id = dev.trim_start_matches("/dev/");
            let (size, key) = system::identity(id).unwrap();
            assert_eq!(size, bytes.len() as u64, "{name}");
            assert!(!key.is_empty() && mac.is_none_or(|mac| mac == key), "{name}, before it is opened: {key}");
            let media = crate::device::media_id(id);
            assert!(media.is_some());
            let file = fs::OpenOptions::new().read(true).write(true).open(format!("/dev/r{id}")).unwrap();
            let mut card = crate::device::DeviceCard::of_file(file);
            assert_eq!(system::identity(id).unwrap(), (size, String::new()), "{name}, macOS lists its partitions while it is open");
            assert_eq!(crate::device::media_id(id), media, "{name}, its number while it is open");
            let want = if name == "odd" { Verdict::Unsure } else { Verdict::Same };
            assert_eq!(verdict(&mut card, Lister::Diskutil, size, &key), want, "{name}");
            assert_eq!(crate::install::reader_still(&mut card, media, id, size, &key), Ok(()), "{name}, the card chosen");
            for another in [None, media.map(|m| m + 1)] {
                assert_eq!(crate::install::reader_still(&mut card, another, id, size, &key), changed, "{name}, other media");
            }
            media_ids.push(media);
            let other = LISTED.iter().find(|l| l.0 != name && l.0 != "whole").unwrap().2;
            if name != "odd" {
                assert_eq!(crate::install::reader_still(&mut card, media, id, size, other), changed, "{name}, another card's key");
            }
            assert_eq!(crate::install::reader_still(&mut card, media, id, size + 512, &key), changed, "{name}, another size");
            drop(card);
            drop(disk);
        }
        let all = media_ids.len();
        media_ids.sort();
        media_ids.dedup();
        assert_eq!(media_ids.len(), all, "each disk put in has a number of its own");
        assert_eq!(crate::device::media_id("disk9999"), None);
        let _ = fs::remove_dir_all(&dir);
    }

    /// the_checks_ask_the_system's diskutil, and the card it lists
    #[cfg(target_os = "macos")]
    mod fake {
        use std::path::Path;
        pub const ID: &str = "disk5";
        pub const GONE: &str = "disk9";
        pub const VOLUMES: (&str, &str) = ("8CEFC36F-DE1E-324B-9431-C6141CEAF6EE", "E20D30D3-723B-35BA-AAD0-2CB0459B008A");
        pub fn key(volume: &str) -> String {
            format!("62534975488// 62533926912//{volume}")
        }
        pub fn tools(dir: &Path) -> Vec<(&'static str, String)> {
            let d = dir.display();
            let answers = format!(
                "case \"$*\" in\n\"list -plist\"|\"list -plist disk5\") cat '{d}/list.plist' ;;\n\"info -plist /\") cat '{d}/root.plist' ;;\n\"info -plist disk5\"|\"info -plist disk6\") cat '{d}/card.plist' ;;\n*) exit 1 ;;\nesac"
            );
            vec![("diskutil", answers)]
        }
        pub fn card(dir: &Path, volume: &str, twin: bool, locked: bool) {
            let plist = |body: String| format!("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>{body}</dict></plist>\n");
            let disk = |id: &str| format!(
                "<dict><key>DeviceIdentifier</key><string>{id}</string><key>Size</key><integer>62534975488</integer><key>Partitions</key><array><dict><key>DeviceIdentifier</key><string>{id}s1</string><key>Size</key><integer>62533926912</integer><key>VolumeName</key><string>NO NAME</string><key>VolumeUUID</key><string>{volume}</string></dict></array></dict>"
            );
            let system = "<dict><key>DeviceIdentifier</key><string>disk0</string><key>Size</key><integer>500107862016</integer></dict>";
            let disks = [system.to_string(), disk("disk5"), if twin { disk("disk6") } else { String::new() }].concat();
            std::fs::write(dir.join("list.plist"), plist(format!("<key>AllDisksAndPartitions</key><array>{disks}</array>"))).unwrap();
            std::fs::write(dir.join("root.plist"), plist("<key>ParentWholeDisk</key><string>disk0</string>".into())).unwrap();
            let writable = if locked { "<false/>" } else { "<true/>" };
            std::fs::write(dir.join("card.plist"), plist(format!(
                "<key>RemovableMedia</key><true/><key>VirtualOrPhysical</key><string>Physical</string><key>BusProtocol</key><string>USB</string><key>TotalSize</key><integer>62534975488</integer><key>MediaName</key><string>SD Card Reader</string><key>IORegistryEntryName</key><string>SD Card Reader Media</string><key>WritableMedia</key>{writable}"
            ))).unwrap();
        }
    }

    /// the_checks_ask_the_system's udevadm and lsblk, and the card lsblk lists
    #[cfg(target_os = "linux")]
    mod fake {
        use std::path::Path;
        pub const ID: &str = "/dev/sdc";
        pub const GONE: &str = "/dev/sdx";
        pub const VOLUMES: (&str, &str) = ("6B2F-F6A9", "8B22-15FB");
        pub fn key(volume: &str) -> String {
            format!("62534975488// 62533926912/5ca1ab1e-01/{volume}")
        }
        pub fn tools(dir: &Path) -> Vec<(&'static str, String)> {
            let d = dir.display();
            let lsblk = "-J -b -o NAME,PATH,SIZE,RM,TRAN,RO,TYPE,VENDOR,MODEL,LABEL,FSTYPE,MOUNTPOINT,MOUNTPOINTS,UUID,PARTUUID";
            vec![
                ("udevadm", format!("[ \"$*\" = 'settle --timeout=10' ] || exit 64\nexit $(cat '{d}/settle')")),
                ("lsblk", format!("[ \"$*\" = '{lsblk}' ] || exit 64\ncat '{d}/lsblk.json'")),
            ]
        }
        pub fn card(dir: &Path, volume: &str, twin: bool, locked: bool) {
            let disk = |name: &str| format!(
                r#"{{"name":"{name}","path":"/dev/{name}","size":62534975488,"rm":true,"tran":"usb","ro":{locked},"type":"disk","vendor":"Generic-","model":"SD/MMC","label":null,"fstype":null,"mountpoint":null,"mountpoints":[null],"uuid":null,"partuuid":null,"children":[{{"name":"{name}1","path":"/dev/{name}1","size":62533926912,"rm":true,"tran":null,"ro":{locked},"type":"part","vendor":null,"model":null,"label":"NO NAME","fstype":"exfat","mountpoint":null,"mountpoints":[null],"uuid":"{volume}","partuuid":"5ca1ab1e-01"}}]}}"#
            );
            let disks = if twin { format!("{},{}", disk("sdc"), disk("sdd")) } else { disk("sdc") };
            std::fs::write(dir.join("lsblk.json"), format!(r#"{{"blockdevices":[{disks}]}}"#)).unwrap();
            std::fs::write(dir.join("settle"), "0").unwrap();
        }
    }

    /// The stock card read, known by its ids; one whose ids couldn't be read
    /// yet is known by its reader while it is in, with no board taken from
    /// it, and read again
    #[test]
    fn the_stock_card_is_known_by_its_ids() {
        let stock = || crate::stocktree::Stock { card: Some("disk5".into()), boards: vec!["r36s-panel4"], ..crate::stocktree::Stock::no("read") };
        let read = Card { id: "disk5".into(), key: "a1b2/c3".into(), ..card() };
        assert_eq!(stock_keyed(stock(), &[card(), read.clone()]).key, Some("a1b2/c3".to_string()));
        let unread = stock_keyed(stock(), &[Card { unread: true, key: String::new(), ..read }]);
        assert_eq!((unread.found, unread.card.as_deref(), unread.key, unread.boards.len()), ("unread", Some("disk5"), None, 0),
                   "a stock card whose ids couldn't be read");
        let file = crate::stocktree::Stock::no("read");
        assert_eq!(stock_keyed(file, &[card()]).key, None, "a tree from a file is on no card");
    }

    /// Read That Card with a ZyperOS card in the reader says what that card says of its board, not that no card is there
    #[test]
    fn a_zyperos_card_is_read_for_its_board() {
        let ours = |fits| Card { id: "disk5".into(), key: "k".into(), device: Device::from_id("r36s"), fits, ..card() };
        let named = read_stock(&[card(), ours(Some((vec!["v21"], true)))]);
        assert_eq!((named.found, &named.boards[..], named.named, named.card.as_deref(), named.key.as_deref()),
                   ("zyperos", &["v21"][..], true, Some("disk5"), Some("k")));
        let none = read_stock(&[ours(Some((vec![], false)))]);
        assert_eq!((none.found, none.boards.len(), none.named), ("zyperos", 0, false));
        assert_eq!(read_stock(&[ours(None)]).found, "unread", "a boot file that couldn't be read names nothing");
        let two = [ours(None), Card { id: "disk6".into(), ..ours(None) }];
        assert_eq!(read_stock(&two).found, "several-zyperos");
        assert_eq!(read_stock(&[card()]).found, "no-card");
        assert_eq!(read_stock(&[Card { flash_drive: true, ..ours(None) }]).found, "no-card");
        assert_eq!(fits_on(None, Device::from_id("brick").unwrap()), Some((vec![], false)));
        assert_eq!(fits_on(None, Device::from_id("r36s").unwrap()), None);
    }

    /// Four cards made on macOS (newfs_msdos, newfs_exfat, hdiutil's GPT,
    /// mke2fs's ext4), with the key diskutil's list gave each, and the one
    /// from the ids libblkid gave each on Linux (udev's, lsblk's): a stock
    /// card's three partitions, logical ones in an extended partition, a
    /// card formatted whole, and a GPT card
    const LISTED: [(&str, &[u8], &str, &str); 4] = [
        ("stock", include_bytes!("../testdata/cards/stock.img.xz"),
         "134217728// 41943040//8CEFC36F-DE1E-324B-9431-C6141CEAF6EE 31457280// 59768832//E20D30D3-723B-35BA-AAD0-2CB0459B008A",
         "134217728// 41943040/5ca1ab1e-01/8B22-15FB 31457280/5ca1ab1e-02/c956305e-1f22-44fe-b85b-00da86594a16 59768832/5ca1ab1e-03/6B2F-F6A9"),
        ("logical", include_bytes!("../testdata/cards/logical.img.xz"),
         "67108864// 10485760//74DBF6F7-D6EF-301B-89FF-044C6CBBD541 9437184// 44040192//1999C96B-5106-3BFE-A729-C55CFCA0D57C",
         "67108864// 10485760/00ddba11-01/ABB6-15FB 1024/00ddba11-02/ 9437184/00ddba11-05/a7354deb-9554-42a3-9310-d71aa1e9b8f0 44040192/00ddba11-06/6B2F-F6AA"),
        ("whole", include_bytes!("../testdata/cards/whole.img.xz"), "", "16777216//2AF1-15FB"),
        ("gpt", include_bytes!("../testdata/cards/gpt.img.xz"),
         "41943040// 39845888/D417469E-7721-4620-BF1B-336C5E114842/1999C96B-5106-3BFE-A729-C55CFCA0D57C",
         "41943040// 39845888/d417469e-7721-4620-bf1b-336c5e114842/6B2F-F6AA"),
    ];

    /// A card of LISTED, unpacked: its name, bytes, macOS's key, Linux's
    type ListedCard = (&'static str, Vec<u8>, &'static str, &'static str);

    /// LISTED's cards, unpacked once
    fn listed_cards() -> &'static [ListedCard] {
        static CARDS: std::sync::OnceLock<Vec<ListedCard>> = std::sync::OnceLock::new();
        CARDS.get_or_init(|| {
            LISTED.iter().map(|&(name, xz, mac, linux)| {
                let mut bytes = Vec::new();
                std::io::Read::read_to_end(&mut lzma_rust2::XzReader::new(xz, true), &mut bytes).unwrap();
                (name, bytes, mac, linux)
            }).collect()
        })
    }

    /// A card in memory, as the write opens it, which still_read only reads
    struct Opened<'a>(std::io::Cursor<&'a [u8]>);
    impl std::io::Read for Opened<'_> {
        fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> { self.0.read(b) }
    }
    impl std::io::Write for Opened<'_> {
        fn write(&mut self, _: &[u8]) -> std::io::Result<usize> { Err(std::io::Error::other("written")) }
        fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
    }
    impl std::io::Seek for Opened<'_> {
        fn seek(&mut self, to: std::io::SeekFrom) -> std::io::Result<u64> { self.0.seek(to) }
    }
    impl crate::writer::Card for Opened<'_> {
        fn sync(&mut self) -> std::io::Result<()> { Ok(()) }
    }

    /// still_read of these bytes, open, as the card chosen of `size` and
    /// `key`: left where the writer starts
    fn read_as(bytes: &[u8], size: u64, lister: Lister, key: &str) -> Result<(), String> {
        let mut card = Opened(std::io::Cursor::new(bytes));
        card.0.set_position(4096);
        let still = still_read(&mut card, lister, size, key);
        assert_eq!(card.0.position(), 0);
        still
    }

    /// The card open is the one each system listed, by its table and its
    /// volumes' ids, read from it
    #[test]
    fn the_card_open_is_the_card_listed() {
        for (name, bytes, mac, linux) in listed_cards() {
            assert_eq!(read_as(bytes, bytes.len() as u64, Lister::Diskutil, mac), Ok(()), "{name}, macOS");
            assert_eq!(read_as(bytes, bytes.len() as u64, Lister::Lsblk, linux), Ok(()), "{name}, Linux");
            assert_eq!(judged(bytes, bytes.len() as u64, Lister::Diskutil, mac), Verdict::Same, "{name}, macOS");
            assert_eq!(judged(bytes, bytes.len() as u64, Lister::Lsblk, linux), Verdict::Same, "{name}, Linux");
        }
        for lister in [Lister::Diskutil, Lister::Lsblk] {
            assert_eq!(judged(&[0; 1 << 20], 1 << 20, lister, ""), Verdict::Same, "a blank card");
        }
        let cards = listed_cards();
        // Partitions listed in another order
        let (stock, linux) = (&cards[0].1, cards[0].3);
        let mut parts: Vec<&str> = linux.split(' ').collect();
        parts[1..].reverse();
        assert_eq!(judged(stock, stock.len() as u64, Lister::Lsblk, &parts.join(" ")), Verdict::Same);
        // A card formatted whole whose boot code has a table's valid entry:
        // both systems list that partition, and not the volume
        let whole = &cards[2].1;
        let mut like = whole.clone();
        like[446 + 4] = 0x0C;
        like[446 + 8] = 1;
        like[446 + 12] = 64;
        for lister in [Lister::Diskutil, Lister::Lsblk] {
            assert_eq!(judged(&like, whole.len() as u64, lister, "16777216// 32768//"), Verdict::Same, "{lister:?}");
            assert_eq!(judged(&like, whole.len() as u64, lister, ""), Verdict::Other, "{lister:?}");
        }
        // A table made here, as both systems list it, and other keys for it
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        assert_eq!(judged(&base_mbr(), 1 << 21, Lister::Diskutil, &mac), Verdict::Same);
        assert_eq!(judged(&base_mbr(), 1 << 21, Lister::Lsblk, &linux), Verdict::Same);
        let (mac, linux) = mbr_keys(&[(491520, 1), (524800, 2)]);
        assert_eq!(judged(&base_mbr(), 1 << 21, Lister::Diskutil, &mac), Verdict::Other);
        assert_eq!(judged(&base_mbr(), 1 << 21, Lister::Lsblk, &linux), Verdict::Other);
        let gpt = gpt_card(1, 128, &[(64, 1087)]);
        let id = "01010101-0101-0101-0101-010101010101";
        assert_eq!(judged(&gpt, 1 << 21, Lister::Diskutil, &format!("2097152// 524288/{id}/")), Verdict::Same);
        assert_eq!(judged(&gpt, 1 << 21, Lister::Lsblk, &format!("2097152// 524288/{id}/")), Verdict::Same);
        assert_eq!(judged(&gpt, 1 << 21, Lister::Lsblk, "2097152// 524288/02020202-0202-0202-0202-020202020202/"), Verdict::Other);
        // A protective entry's boot flag, which neither system reads
        let mut flagged = gpt.clone();
        flagged[446] = 0x01;
        assert_eq!(judged(&flagged, 1 << 21, Lister::Diskutil, &format!("2097152// 524288/{id}/")), Verdict::Same);
        assert_eq!(judged(&flagged, 1 << 21, Lister::Lsblk, &format!("2097152// 524288/{id}/")), Verdict::Same);
        // An entry not in use: macOS doesn't read its flag; Linux reads no
        // table then
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        let mut unused = base_mbr();
        unused[446 + 48] = 0x01;
        assert_eq!(judged(&unused, 1 << 21, Lister::Diskutil, &mac), Verdict::Same);
        assert_eq!(judged(&unused, 1 << 21, Lister::Lsblk, &linux), Verdict::Other);
        // Linux reads 0x0F as an extended partition
        let mut lba = base_mbr();
        put_mbr(&mut lba, 0, &[(0, 0x0C, 64, 960), (0, 0x0F, 1024, 3072)]);
        put_mbr(&mut lba, 1024, &[(0, 0x83, 1, 511)]);
        assert_eq!(judged(&lba, 1 << 21, Lister::Lsblk, "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 261632/5ca1ab1e-05/"), Verdict::Same);
    }

    /// Another card than the one listed is in the reader, as with one that
    /// didn't tell the system it changed: not written, whatever the list says
    #[test]
    fn another_card_open_is_not_the_card_listed() {
        let changed = Err(format!("{CHANGED} Nothing was written."));
        let cards = listed_cards();
        // Of the size of the card chosen: the table and the volumes tell them
        // apart. A bigger card's extended partition or GPT that runs past the
        // end of a smaller one chosen says nothing: neither system's way with
        // those is known
        let unsure = [("logical", "whole"), ("logical", "gpt"), ("gpt", "whole")];
        for (a, bytes, _, _) in cards {
            for (b, chosen, mac, linux) in cards {
                if a != b {
                    let size = chosen.len() as u64;
                    let want = if unsure.contains(&(*a, *b)) { Verdict::Unsure } else { Verdict::Other };
                    assert_eq!(judged(bytes, size, Lister::Diskutil, mac), want, "{a} for {b}, macOS");
                    assert_eq!(judged(bytes, size, Lister::Lsblk, linux), want, "{a} for {b}, Linux");
                    if want == Verdict::Other {
                        assert_eq!(read_as(bytes, size, Lister::Lsblk, linux), changed, "{a} for {b}, Linux");
                    }
                }
            }
        }
        let (stock, mac, linux) = (&cards[0].1, cards[0].2, cards[0].3);
        let size = stock.len() as u64;
        let with = |at: usize| {
            let mut other = stock.clone();
            other[at] ^= 0xFF;
            other
        };
        // A blank card, for the stock card; the stock card, for a blank one
        assert_eq!(read_as(&vec![0; stock.len()], size, Lister::Diskutil, mac), changed);
        assert_eq!(read_as(&vec![0; stock.len()], size, Lister::Lsblk, linux), changed);
        assert_eq!(read_as(stock, size, Lister::Diskutil, ""), changed, "a card with a table, for a blank one");
        assert_eq!(read_as(stock, size, Lister::Lsblk, ""), changed);
        // Its games partition formatted again: another serial
        let games = 145408 * 512 + 100;
        assert_eq!(read_as(&with(games), size, Lister::Diskutil, mac), changed);
        assert_eq!(read_as(&with(games), size, Lister::Lsblk, linux), changed);
        // Its boot partition's serial, or its table's signature: macOS lists
        // no id from the signature, so tells only the first
        let boot = 2048 * 512 + 0x43;
        assert_eq!(read_as(&with(boot), size, Lister::Diskutil, mac), changed);
        assert_eq!(read_as(&with(boot), size, Lister::Lsblk, linux), changed);
        assert_eq!(read_as(&with(440), size, Lister::Lsblk, linux), changed);
        assert_eq!(read_as(&with(440), size, Lister::Diskutil, mac), Ok(()));
        // Its ext4's id: macOS lists none for ext4
        let root = 83968 * 512 + 1024 + 104;
        assert_eq!(read_as(&with(root), size, Lister::Lsblk, linux), changed);
        assert_eq!(read_as(&with(root), size, Lister::Diskutil, mac), Ok(()));
        // The GPT card's partition id
        let (gpt, mac, linux) = (&cards[3].1, cards[3].2, cards[3].3);
        let mut other = gpt.clone();
        other[1024 + 16] ^= 0xFF;
        fix_gpt(&mut other);
        assert_eq!(read_as(&other, gpt.len() as u64, Lister::Diskutil, mac), changed);
        assert_eq!(read_as(&other, gpt.len() as u64, Lister::Lsblk, linux), changed);
        // A card with a table of one empty partition, for a blank one: macOS
        // lists a partition with no id too, which a blank card hasn't
        let mut one = vec![0u8; 1 << 20];
        one[446 + 4] = 0x83;
        one[446 + 8] = 64;
        one[446 + 12] = 64;
        one[510..512].copy_from_slice(&[0x55, 0xAA]);
        assert_eq!(read_as(&one, 1 << 20, Lister::Diskutil, ""), changed);
        assert_eq!(read_as(&one, 1 << 20, Lister::Lsblk, ""), changed);
        // and no table, as Linux's msdos parser reads it, when a boot flag is
        // neither 0 nor 0x80: a blank card with boot code
        one[446] = 0x33;
        assert_eq!(read_as(&one, 1 << 20, Lister::Lsblk, ""), Ok(()));
    }

    #[test]
    fn reads_a_pixel_card() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-pixel");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        write(root.join("ZyperOS/VERSION"), "0.1.0\n").unwrap();
        create_dir_all(root.join("Roms/NES/.media")).unwrap();
        write(root.join("Roms/NES/Contra (USA).nes"), "").unwrap();
        write(root.join("Roms/NES/.hidden"), "").unwrap();
        // (a game's folder is one game, and a folder with no game in it none)
        create_dir_all(root.join("Roms/PlayStation/Final Fantasy VII")).unwrap();
        write(root.join("Roms/PlayStation/Final Fantasy VII/Final Fantasy VII (Disc 1).chd"), "").unwrap();
        create_dir_all(root.join("Roms/PlayStation/Empty")).unwrap();
        create_dir_all(root.join("Music/Band/Album/.media")).unwrap();
        write(root.join("Music/Band/Album/01 Song.flac"), "").unwrap();
        write(root.join("Music/Band/Album/cover.jpg"), "").unwrap();
        write(root.join("Music/Singles.MP3"), "").unwrap();
        create_dir_all(root.join("Audiobooks/A Book")).unwrap();
        write(root.join("Audiobooks/Another.m4b"), "").unwrap();
        write(root.join("Audiobooks/notes.txt"), "").unwrap();

        let mut c = card();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert_eq!(c.device, Some(dev("pixel2")));
        assert_eq!((c.os.as_deref(), c.version.as_deref()), (Some("ZyperOS"), Some("0.1.0")));
        assert_eq!((c.games, c.songs, c.books), (2, 2, 2));
        assert_eq!(c.pico8, None);
        // The player's PICO-8, with its version.txt
        create_dir_all(root.join("Bios/PICO-8")).unwrap();
        write(root.join("Bios/PICO-8/pico8_64"), "").unwrap();
        write(root.join("Bios/PICO-8/version.txt"), "0.2.7\n").unwrap();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert_eq!(c.pico8.as_deref(), Some("0.2.7"));
        // PortMaster's full installer, for an install with no Wi-Fi: on a
        // card of a device that runs ports
        assert!(!c.portmaster);
        create_dir_all(root.join("Roms/Ports/PortMaster-offline")).unwrap();
        write(root.join("Roms/Ports/PortMaster-offline/Install.Full.PortMaster.sh"), "#!/bin/sh\n").unwrap();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert!(c.portmaster);
        read_contents(&mut c, &root, Some(dev("r36s")));
        assert!(c.portmaster, "the R36S runs ports too");
        // A stale offline installer and VERSION on an SP card do not attest
        // which root it will boot, even if the host knows the model. Show the
        // file and games it has, without offering another offline install.
        write(root.join("ZyperOS/VERSION"), "1.1.2\n").unwrap();
        let port = root.join("Roms/Ports/KeepMe.sh");
        write(&port, "#!/bin/sh\n").unwrap();
        read_contents(&mut c, &root, Some(dev("rg35xxsp")));
        assert!(c.portmaster);
        // (its ports are PortMaster's, not games the page counts)
        assert_eq!(c.games, 2);
        assert_eq!(fs::read_to_string(&port).unwrap(), "#!/bin/sh\n");
        assert_eq!(c.version.as_deref(), Some("1.1.2"));
        assert!(dev("rg35xxsp").spec().require_offline_portmaster().is_err());
        assert!(dev("r36s").spec().require_offline_portmaster().is_ok());
        // A card with no ZyperOS isn't asked
        let mut other = card();
        read_contents(&mut other, &root, None);
        assert_eq!(other.pico8, None);
        assert!(!other.portmaster);
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn reads_a_card_from_before_zyperos() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-tortos");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("TortOS")).unwrap();
        write(root.join("TortOS/VERSION"), "2.1.1\n").unwrap();
        let mut c = card();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert_eq!((c.os.as_deref(), c.version.as_deref()), (Some("TortOS"), Some("2.1.1")));
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn reads_a_native_brick_card() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-native-brick");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        write(root.join("ZyperOS/VERSION"), "0.1.0\n").unwrap();
        create_dir_all(root.join("Roms/NES")).unwrap();
        write(root.join("Roms/NES/Contra (USA).nes"), "").unwrap();
        let mut c = card();
        read_contents(&mut c, &root, Some(dev("brick")));
        assert_eq!(c.device, Some(dev("brick")));
        assert_eq!(c.version.as_deref(), Some("0.1.0"));
        assert_eq!(c.games, 1);
        let _ = fs::remove_dir_all(&root);
    }

    /// lsblk as Ubuntu 22.04 prints it, with a Pixel 2's card in a USB reader
    /// (TORTOS mounted by the desktop), the system's own disk, and an empty
    /// reader slot.
    #[cfg(target_os = "linux")]
    #[test]
    fn reads_lsblk() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":512110190592,"rm":false,"hotplug":false,"type":"disk","model":"Samsung SSD","label":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":512109142016,"rm":false,"hotplug":false,"type":"part","model":null,"label":null,"mountpoint":"/"}]},
          {"name":"sdb","path":"/dev/sdb","size":62534975488,"rm":true,"hotplug":true,"tran":"usb","type":"disk","model":"USB3.0 CRW -SD","label":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"PX2BOOT","mountpoint":null},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":"rootfs","mountpoint":"/media/user/rootfs"},
                       {"name":"sdb3","path":"/dev/sdb3","size":62199431168,"rm":true,"hotplug":true,"type":"part","model":null,"label":"ZYPEROS","mountpoint":"/media/nonexistent/ZYPEROS"}]},
          {"name":"sdc","path":"/dev/sdc","size":0,"rm":true,"hotplug":true,"tran":"usb","type":"disk","model":"Card Reader","label":null,"mountpoint":null}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.len(), 1, "only the card: not the system disk, not the empty slot");
        assert_eq!(cards[0].id, "/dev/sdb");
        assert_eq!(cards[0].name, "ZYPEROS");
        assert_eq!(cards[0].device, Some(dev("pixel2")));
        assert!(!cards[0].locked);
        let locked = json.replace(r#""size":62534975488,"rm":true,"#, r#""size":62534975488,"rm":true,"ro":true,"#);
        assert!(system::parse(&locked)[0].locked, "a card with its lock switch down");
        // And the strings older lsblk printed
        let old = json.replace("\"rm\":true", "\"rm\":\"1\"").replace("\"size\":62534975488", "\"size\":\"62534975488\"");
        assert_eq!(system::parse(&old).len(), 1);
    }

    /// A Brick card with its own system, started (TORTOS made by its first
    /// start) and not, with the desktop mounting its squashfs root as well.
    #[cfg(target_os = "linux")]
    #[test]
    fn reads_lsblk_brick() {
        let started = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":63864569856,"rm":true,"hotplug":true,"tran":"usb","type":"disk","model":"USB3.0 CRW -SD","label":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"BRICKBOOT","mountpoint":"/media/user/BRICKBOOT"},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"mountpoint":"/media/user/disk"},
                       {"name":"sdb3","path":"/dev/sdb3","size":16777216,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"mountpoint":null},
                       {"name":"sdb4","path":"/dev/sdb4","size":63508054016,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","mountpoint":"/media/nonexistent/TORTOS"}]}
        ]}"#;
        let cards = system::parse(started);
        assert_eq!(cards.len(), 1);
        assert_eq!((cards[0].name.as_str(), cards[0].started), ("TORTOS", true));
        assert_eq!(cards[0].device, Some(dev("brick")));
        assert_eq!(cards[0].volume.as_deref(), Some("/media/nonexistent/TORTOS"), "the games partition, not the root");

        let fresh = started.replace(r#",
                       {"name":"sdb4","path":"/dev/sdb4","size":63508054016,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","mountpoint":"/media/nonexistent/TORTOS"}"#, "");
        let cards = system::parse(&fresh);
        assert_eq!((cards[0].started, cards[0].volume.as_deref()), (false, None), "never the root");
        assert_eq!(cards[0].device, Some(dev("brick")));
    }

    /// A Brick card whose games partition the desktop hasn't mounted: that one
    /// is to be mounted, never its Linux system partitions, never another disk
    #[cfg(target_os = "linux")]
    #[test]
    fn finds_partitions_to_mount() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":512110190592,"rm":false,"hotplug":false,"type":"disk","model":"SSD","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":512109142016,"rm":false,"hotplug":false,"type":"part","model":null,"label":null,"fstype":"vfat","mountpoint":null}]},
          {"name":"sdb","path":"/dev/sdb","size":126437294080,"rm":true,"hotplug":true,"tran":"usb","type":"disk","model":"USB3.0 CRW -SD","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"BRICKBOOT","fstype":"vfat","mountpoint":"/media/ubuntu/BRICKBOOT"},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"fstype":"squashfs","mountpoint":null},
                       {"name":"sdb3","path":"/dev/sdb3","size":16777216,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"fstype":"ext4","mountpoint":null},
                       {"name":"sdb4","path":"/dev/sdb4","size":126084972544,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","fstype":"exfat","mountpoint":null}]}
        ]}"#;
        assert_eq!(system::unmounted(json), vec![("/dev/sdb".to_string(), "/dev/sdb4".to_string())]);
    }

    /// Every kind of disk at once, as util-linux 2.41.5's lsblk printed them
    /// on Linux 6.12 with each one on QEMU's USB, SD and eMMC controllers and
    /// a two-slot reader from Linux's own mass storage gadget
    #[cfg(target_os = "linux")]
    const EVERY_KIND: &str = include_str!("../testdata/lsblk/every-kind.json");

    #[cfg(target_os = "linux")]
    #[test]
    fn a_fixed_disk_is_never_a_card() {
        let disks = |json: &str| {
            let cards = system::cards_in(json, &|name| name == "mmcblk0");
            for c in &cards {
                let written = writable_in(&cards, &c.id, c.size_bytes, &c.key);
                match c.id.as_str() {
                    _ if c.fixed => assert_eq!(written, Err(FIXED_REFUSED.into()), "{c:?}"),
                    // Two blank 64 GiB cards, in a reader and in the slot:
                    // twins, so neither is written (alone)
                    "/dev/sdc" | "/dev/mmcblk0" => {
                        assert!(written.is_err(), "{c:?}");
                        assert_eq!(written, alone(&cards, c));
                    }
                    _ => assert_eq!(written, Ok(()), "{c:?}"),
                }
            }
            let ids = |fixed| cards.iter().filter(|c| c.fixed == fixed).map(|c| c.id.clone()).collect::<Vec<_>>();
            (ids(false), ids(true))
        };
        let (cards, fixed) = disks(EVERY_KIND);
        assert_eq!(cards, ["/dev/sdb", "/dev/sdc", "/dev/sde", "/dev/mmcblk0"],
                   "a stick, a card in a reader, the full slot of two, a card in the computer's own slot");
        assert_eq!(fixed, ["/dev/sda", "/dev/sdd"], "a USB SSD and a USB hard drive, said so and never written");
        // Not there at all: the soldered eMMC (mmcblk1), the reader's empty
        // slot (sdf) and the system's own disk (vda)

        // On a USB port the computer marks as one things come out of, HOTPLUG
        // is 1 for all that is on it
        let hot = EVERY_KIND.replace(r#""hotplug": false"#, r#""hotplug": true"#);
        assert_eq!(disks(&hot), (cards.clone(), fixed.clone()));
        // The strings lsblk printed before util-linux 2.33
        let old = EVERY_KIND.replace(": true", r#": "1""#).replace(": false", r#": "0""#);
        let mut old: serde_json::Value = serde_json::from_str(&old).unwrap();
        for d in old["blockdevices"].as_array_mut().unwrap() {
            d["size"] = d["size"].to_string().into();
        }
        assert_eq!(disks(&old.to_string()), (cards, fixed));
    }

    /// A fixed USB disk is listed for the page to say why, and nothing of it
    /// is mounted
    #[cfg(target_os = "linux")]
    #[test]
    fn mounts_nothing_of_a_fixed_disk() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":2000398934016,"rm":false,"tran":"usb","ro":false,"type":"disk","vendor":"WD","model":"Elements","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":2000397868544,"rm":false,"tran":null,"ro":false,"type":"part","vendor":null,"model":null,"label":"BACKUP","fstype":"exfat","mountpoint":null}]}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!((cards.len(), cards[0].fixed, cards[0].volume.as_deref()), (1, true, None));
        assert_eq!(writable_in(&cards, "/dev/sdb", 2000398934016, &cards[0].key), Err(FIXED_REFUSED.into()));
        assert!(system::unmounted(json).is_empty());
    }

    /// An internal disk on a SATA port that takes a disk while the computer
    /// runs, which some kernels call removable
    #[cfg(target_os = "linux")]
    #[test]
    fn an_internal_disk_called_removable_is_no_card() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":250059350016,"rm":true,"tran":"BUS","ro":false,"type":"disk","vendor":"ATA","model":"Samsung SSD 860","label":null,"fstype":null,"mountpoint":null,"mountpoints":[null]}
        ]}"#;
        for bus in ["\"sata\"", "\"ata\"", "\"sas\"", "\"nvme\"", "\"spi\"", "\"iscsi\"", "\"\"", "null"] {
            let cards = system::parse(&json.replace("\"BUS\"", bus));
            assert_eq!(writable_in(&cards, "/dev/sdb", 250059350016, &cards[0].key), Err(FIXED_REFUSED.into()), "{bus}");
        }
        let usb = system::parse(&json.replace("BUS", "usb"));
        assert_eq!(writable_in(&usb, "/dev/sdb", 250059350016, &usb[0].key), Ok(()));
    }

    /// One disk of each kind, alone on the list: which may be written, which is
    /// shown as fixed and never written, and which is not there at all
    #[cfg(target_os = "linux")]
    #[test]
    fn each_kind_of_disk_alone() {
        #[derive(Debug, PartialEq)]
        enum Is { Card, Fixed, NotThere }
        let disk = |name: &str, rm: bool, tran: &str| format!(
            r#"{{"blockdevices": [{{"name":"{name}","path":"/dev/{name}","size":62534975488,"rm":{rm},"tran":{tran},"ro":false,"type":"disk","vendor":null,"model":"A disk","label":null,"fstype":null,"mountpoint":null,"mountpoints":[null]}}]}}"#);
        for (what, name, rm, tran, sd, want) in [
            ("a card in a USB reader", "sdb", true, r#""usb""#, false, Is::Card),
            // The kernel says RM 0 for these: the card is known by its type
            ("a card in the computer's own slot", "mmcblk0", false, r#""mmc""#, true, Is::Card),
            ("the same, on an lsblk with no name for that bus", "mmcblk0", false, "null", true, Is::Card),
            ("soldered eMMC", "mmcblk0", false, r#""mmc""#, false, Is::NotThere),
            ("a USB hard drive", "sdb", false, r#""usb""#, false, Is::Fixed),
            ("a removable disk with no bus name", "sdb", true, "null", false, Is::Fixed),
            ("a removable SATA disk", "sdb", true, r#""sata""#, false, Is::Fixed),
            ("a removable SAS disk", "sdb", true, r#""sas""#, false, Is::Fixed),
            ("a removable NVMe disk", "nvme1n1", true, r#""nvme""#, false, Is::Fixed),
            ("a disk with no bus name", "sdb", false, "null", false, Is::NotThere),
            ("a SATA disk", "sdb", false, r#""sata""#, false, Is::NotThere),
            ("a SAS disk", "sdb", false, r#""sas""#, false, Is::NotThere),
            ("an NVMe disk", "nvme1n1", false, r#""nvme""#, false, Is::NotThere),
        ] {
            let cards = system::cards_in(&disk(name, rm, tran), &|_| sd);
            let is = match cards.as_slice() {
                [] => Is::NotThere,
                [c] if c.fixed => Is::Fixed,
                _ => Is::Card,
            };
            assert_eq!(is, want, "{what}");
            let key = cards.first().map_or("", |c| c.key.as_str());
            assert_eq!(writable_in(&cards, &format!("/dev/{name}"), 62534975488, key).is_ok(), want == Is::Card, "{what}");
        }
        for none in [r#"{"blockdevices": []}"#, "{}", ""] {
            assert!(system::cards_in(none, &|_| true).is_empty(), "{none:?}");
        }
    }

    /// A system on btrfs whose whole disk is at a folder in /mnt too, the one
    /// mount lsblk's MOUNTPOINT names; and a card mounted at /mnt by hand
    #[cfg(target_os = "linux")]
    #[test]
    fn knows_the_system_by_any_of_its_mounts() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":62534975488,"rm":true,"tran":"usb","ro":false,"type":"disk","vendor":"SanDisk","model":"Ultra","label":null,"fstype":null,"mountpoint":null,"mountpoints":[null],
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":62533926912,"rm":true,"tran":null,"ro":false,"type":"part","vendor":null,"model":null,"label":null,"fstype":"btrfs","mountpoint":"/mnt/whole","mountpoints":["/mnt/whole","ALSO"]}]}
        ]}"#;
        assert!(system::parse(&json.replace("ALSO", "/")).is_empty());
        assert_eq!(system::parse(&json.replace("ALSO", "/mnt")).len(), 1);
    }

    /// A USB stick with an encrypted Linux the computer runs from: its root is
    /// inside a partition, not on it
    #[cfg(target_os = "linux")]
    #[test]
    fn never_offers_an_encrypted_system_stick() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":62534975488,"rm":true,"tran":"usb","ro":false,"type":"disk","vendor":"SanDisk","model":"Ultra","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":62533926912,"rm":true,"tran":null,"ro":false,"type":"part","vendor":null,"model":null,"label":null,"fstype":"crypto_LUKS","mountpoint":null,
            "children":[{"name":"root","path":"/dev/mapper/root","size":62517149696,"rm":false,"tran":null,"ro":false,"type":"crypt","vendor":null,"model":null,"label":null,"fstype":"ext4","mountpoint":"MOUNT"}]}]}
        ]}"#;
        assert!(system::parse(&json.replace("MOUNT", "/")).is_empty());
        assert_eq!(system::parse(&json.replace("MOUNT", "/media/user/private")).len(), 1);
    }

    /// A live USB stick the system runs from is never offered, removable as
    /// it is; a card and a flash drive mounted where desktops mount them are
    #[cfg(target_os = "linux")]
    #[test]
    fn never_offers_a_live_stick() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":128043712512,"rm":true,"hotplug":true,"tran":"usb","type":"disk","model":"USB stick","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":6442450944,"rm":true,"hotplug":true,"type":"part","model":null,"label":"Ubuntu 26.04.1 LTS amd64","fstype":"iso9660","mountpoint":"/cdrom"},
                       {"name":"sda2","path":"/dev/sda2","size":5242880,"rm":true,"hotplug":true,"type":"part","model":null,"label":"ESP","fstype":"vfat","mountpoint":"/run/media/ubuntu/ESP"},
                       {"name":"sda4","path":"/dev/sda4","size":121000000000,"rm":true,"hotplug":true,"type":"part","model":null,"label":"writable","fstype":"ext4","mountpoint":"/var/crash"}]},
          {"name":"sdb","path":"/dev/sdb","size":2021654016,"rm":true,"hotplug":true,"tran":"usb","type":"disk","model":"Flash","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":2019229696,"rm":true,"hotplug":true,"type":"part","model":null,"label":"SYSTEMS","fstype":"exfat","mountpoint":"/run/media/ubuntu/SYSTEMS"}]}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.iter().map(|c| c.id.as_str()).collect::<Vec<_>>(), vec!["/dev/sdb"]);
        assert!(system::unmounted(json).is_empty(), "nothing of the live stick's is mounted by the installer");
    }

    /// The second card's drive's product, as usbdrive gives it (inquiry.h's
    /// INQUIRY_SECOND_PRODUCT, held to it by refuses_the_second_card_drive_too)
    const SECOND_CARD_PRODUCT: &str = "Second card";

    /// A handheld's Flash Drive beside a card in a reader: the drive is the
    /// whole disk's ZYPEROS (exFAT, no partition table, mounted as the disk
    /// itself), and lsblk's VENDOR is the drive's inquiry vendor, padded to
    /// its 8 characters (sysfs device/vendor). Listed, never writable; and
    /// one from a handheld that named its drive "ZyperOS R36S card" too
    #[cfg(target_os = "linux")]
    #[test]
    fn knows_a_flash_drive_lsblk() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":59861106688,"rm":true,"hotplug":true,"tran":"usb","ro":false,"type":"disk","vendor":"ZyperOS ","model":"Games partition","label":"ZYPEROS","fstype":"exfat","mountpoint":"/media/user/ZYPEROS"},
          {"name":"sdc","path":"/dev/sdc","size":62534975488,"rm":true,"hotplug":true,"tran":"usb","ro":false,"type":"disk","vendor":"Generic-","model":"SD/MMC","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdc1","path":"/dev/sdc1","size":62533926912,"rm":true,"hotplug":true,"ro":false,"type":"part","vendor":null,"model":null,"label":"ZYPEROS","fstype":"exfat","mountpoint":"/media/user/ZYPEROS1"}]}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.len(), 2, "both listed: the page says what the Flash Drive is");
        assert!(cards[0].flash_drive, "{:?}", cards[0]);
        // Its volume, for the handheld's note on it (drive.rs), as on macOS
        assert_eq!((cards[0].name.as_str(), cards[0].device, cards[0].volume.as_deref()),
                   ("ZYPEROS", None, Some("/media/user/ZYPEROS")));
        assert!(!cards[1].flash_drive, "a card in a reader with a ZYPEROS partition is a card");
        assert_eq!(writable_in(&cards, "/dev/sdb", 59861106688, &cards[0].key), Err(flash_drive_refused()));
        assert_eq!(writable_in(&cards, "/dev/sdc", 62534975488, &cards[1].key), Ok(()));
        assert!(system::unmounted(json).is_empty(), "nothing of the Flash Drive's is mounted by the installer");
        // A handheld from before, whose drive said it was the card
        let old = json.replace(r#""model":"Games partition""#, r#""model":"R36S card""#);
        assert!(system::parse(&old)[0].flash_drive);
        // And with no VENDOR at all (a column lsblk had empty), not one
        let none = json.replace(r#""vendor":"ZyperOS ""#, r#""vendor":null"#);
        assert!(!system::parse(&none)[0].flash_drive);
        // A handheld with a second card slot: its second card as a second
        // drive of the same Flash Drive, its own label and product
        let two = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":59861106688,"rm":true,"hotplug":true,"tran":"usb","ro":false,"type":"disk","vendor":"ZyperOS ","model":"Games partition","label":"ZYPEROS","fstype":"exfat","mountpoint":"/media/user/ZYPEROS"},
          {"name":"sdd","path":"/dev/sdd","size":255869321216,"rm":true,"hotplug":true,"tran":"usb","ro":false,"type":"disk","vendor":"ZyperOS ","model":"MODEL","label":"GAMES","fstype":"exfat","mountpoint":"/media/user/GAMES"}
        ]}"#
        .replace("MODEL", SECOND_CARD_PRODUCT);
        let cards = system::parse(&two);
        assert_eq!(cards.len(), 2, "both drives listed");
        assert!(cards[1].flash_drive, "the second card's drive taken for a card: {:?}", cards[1]);
        assert_eq!(writable_in(&cards, "/dev/sdd", 255869321216, ""), Err(flash_drive_refused()));
        assert!(system::unmounted(&two).is_empty(), "nothing of the second card's drive is mounted by the installer");
    }

    /// lsblk output captured on a real machine, parsed: LSBLK_JSON=file
    /// cargo test lsblk_file -- --ignored --nocapture
    #[cfg(target_os = "linux")]
    #[test]
    #[ignore]
    fn lsblk_file() {
        let json = fs::read_to_string(std::env::var("LSBLK_JSON").expect("LSBLK_JSON")).unwrap();
        for c in system::parse(&json) {
            println!("{c:?}");
        }
    }

    /// The verdict on these bytes, open, as the card chosen of `size` and `key`
    fn judged(bytes: &[u8], size: u64, lister: Lister, key: &str) -> Verdict {
        verdict(&mut Opened(std::io::Cursor::new(bytes)), lister, size, key)
    }

    /// A boot record's entries (boot flag, kind, start, length) at sector
    /// `at`, with its 0x55AA
    fn put_mbr(card: &mut [u8], at: usize, entries: &[(u8, u8, u32, u32)]) {
        let b = at * 512;
        card[b + 446..b + 510].fill(0);
        for (i, &(boot, kind, start, len)) in entries.iter().enumerate() {
            let e = b + 446 + 16 * i;
            card[e] = boot;
            card[e + 4] = kind;
            card[e + 8..e + 12].copy_from_slice(&start.to_le_bytes());
            card[e + 12..e + 16].copy_from_slice(&len.to_le_bytes());
        }
        card[b + 510..b + 512].copy_from_slice(&[0x55, 0xAA]);
    }

    /// A 2 MiB card with the signature 0x5ca1ab1e and two partitions: 960
    /// sectors at 64, and 1024 at 1024; its volumes empty
    fn base_mbr() -> Vec<u8> {
        let mut card = vec![0u8; 1 << 21];
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x83, 1024, 1024)]);
        card[440..444].copy_from_slice(&0x5ca1_ab1e_u32.to_le_bytes());
        card
    }

    /// The keys macOS and Linux give a 2 MiB card of base_mbr's signature
    /// with these partitions (bytes, number), their volumes with no id
    fn mbr_keys(parts: &[(u64, u32)]) -> (String, String) {
        let mac: String = parts.iter().map(|(len, _)| format!(" {len}//")).collect();
        let linux: String = parts.iter().map(|(len, n)| format!(" {len}/5ca1ab1e-{n:02x}/")).collect();
        (format!("2097152//{mac}"), format!("2097152//{linux}"))
    }

    /// A GPT's two CRC32s made again, after a change to its entries
    fn fix_gpt(card: &mut [u8]) {
        let word = |c: &[u8], at: usize| u32::from_le_bytes(c[at..at + 4].try_into().unwrap()) as usize;
        let (count, each) = (word(card, 512 + 80), word(card, 512 + 84));
        let entries = crc32(&card[1024..1024 + count * each]);
        card[512 + 88..512 + 92].copy_from_slice(&entries.to_le_bytes());
        card[512 + 16..512 + 20].fill(0);
        let header = crc32(&card[512..512 + 92]);
        card[512 + 16..512 + 20].copy_from_slice(&header.to_le_bytes());
    }

    /// A 2 MiB GPT card: its protective entry at `protective`, 128 entries of
    /// `each` bytes from sector 2, `parts` (first, last sector) of the kind
    /// 0xAF.. and the id 0x0N.. for the Nth, the CRCs made, and the header's
    /// copy in the last sector
    fn gpt_card(protective: u32, each: u32, parts: &[(u64, u64)]) -> Vec<u8> {
        let mut card = vec![0u8; 1 << 21];
        put_mbr(&mut card, 0, &[(0, 0xEE, protective, 4095)]);
        for (i, &(first, last)) in parts.iter().enumerate() {
            let e = 1024 + i * each as usize;
            card[e..e + 16].fill(0xAF);
            card[e + 16..e + 32].fill(i as u8 + 1);
            card[e + 32..e + 40].copy_from_slice(&first.to_le_bytes());
            card[e + 40..e + 48].copy_from_slice(&last.to_le_bytes());
        }
        let h = 512;
        card[h..h + 8].copy_from_slice(b"EFI PART");
        card[h + 8..h + 12].copy_from_slice(&0x0001_0000_u32.to_le_bytes());
        card[h + 12..h + 16].copy_from_slice(&92u32.to_le_bytes());
        card[h + 24..h + 32].copy_from_slice(&1u64.to_le_bytes());
        card[h + 32..h + 40].copy_from_slice(&4095u64.to_le_bytes());
        card[h + 40..h + 48].copy_from_slice(&34u64.to_le_bytes());
        card[h + 48..h + 56].copy_from_slice(&4062u64.to_le_bytes());
        card[h + 56..h + 72].fill(0x5A);
        card[h + 72..h + 80].copy_from_slice(&2u64.to_le_bytes());
        card[h + 80..h + 84].copy_from_slice(&128u32.to_le_bytes());
        card[h + 84..h + 88].copy_from_slice(&each.to_le_bytes());
        fix_gpt(&mut card);
        let copy: Vec<u8> = card[512..1024].to_vec();
        card[(1 << 21) - 512..].copy_from_slice(&copy);
        card
    }

    /// The card says nothing for each key: Unsure, and not refused
    fn unsure(card: &[u8], keys: &[(Lister, &str)]) {
        for (lister, key) in keys {
            assert_eq!(judged(card, card.len() as u64, *lister, key), Verdict::Unsure, "{lister:?}, {key}");
            assert_eq!(read_as(card, card.len() as u64, *lister, key), Ok(()), "{lister:?}, {key}");
        }
    }

    // Each layout or id whose reading isn't exactly the system's says
    // nothing, so a good card is never refused for it. The keys are ones a
    // system can list for the card, which the rule would refuse without it

    #[test]
    fn an_entry_of_kind_0_with_a_length_says_nothing() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x83, 1024, 1024), (0, 0, 2048, 512)]);
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2), (262144, 3)]);
        unsure(&card, &[(Lister::Diskutil, &mac), (Lister::Lsblk, &linux)]);
    }

    /// A partition past the card's end is cut at it, and one that starts past
    /// it isn't there, as both systems list them
    #[test]
    fn a_partition_past_the_card_end_is_cut_there() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x83, 1024, 4000), (0, 0x83, 5000, 100)]);
        let (mac, linux) = mbr_keys(&[(491520, 1), (1572864, 2)]);
        assert_eq!(judged(&card, 1 << 21, Lister::Diskutil, &mac), Verdict::Same);
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, &linux), Verdict::Same);
        let (mac, linux) = mbr_keys(&[(491520, 1), (2048000, 2)]);
        assert_eq!(judged(&card, 1 << 21, Lister::Diskutil, &mac), Verdict::Other);
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, &linux), Verdict::Other);
        // An extended one past the end: not known
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x05, 1024, 4000)]);
        put_mbr(&mut card, 1024, &[(0, 0x83, 1, 511)]);
        unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 261632//")]);
    }

    #[test]
    fn partitions_over_each_other_say_nothing() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x83, 1024, 1024), (0, 0x83, 1500, 100)]);
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        unsure(&card, &[(Lister::Diskutil, &mac), (Lister::Lsblk, &linux)]);
    }

    #[test]
    fn a_partition_at_the_table_says_nothing() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x83, 1024, 1024), (0, 0x0C, 0, 32)]);
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        unsure(&card, &[(Lister::Diskutil, &mac), (Lister::Lsblk, &linux)]);
    }

    #[test]
    fn an_extended_partition_macos_may_not_read_says_nothing() {
        for kind in [0x0F, 0x85] {
            let mut card = base_mbr();
            put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, kind, 1024, 3072)]);
            put_mbr(&mut card, 1024, &[(0, 0x83, 1, 511)]);
            unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 1572864//")]);
        }
    }

    #[test]
    fn two_extended_partitions_say_nothing() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x05, 1024, 1024), (0, 0x05, 2048, 2048)]);
        put_mbr(&mut card, 1024, &[(0, 0x83, 1, 511)]);
        put_mbr(&mut card, 2048, &[(0, 0x83, 1, 1023)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 1024/5ca1ab1e-03/ 261632/5ca1ab1e-05/ 523776/5ca1ab1e-06/";
        unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 261632// 523776//"), (Lister::Lsblk, linux)]);
    }

    /// An extended partition of base_mbr's card, sectors 1024 to 4095
    fn extended() -> Vec<u8> {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x05, 1024, 3072)]);
        card
    }

    #[test]
    fn a_logical_record_with_more_entries_says_nothing() {
        let mut card = extended();
        put_mbr(&mut card, 1024, &[(0, 0x83, 1, 511), (0, 0, 0, 0), (0, 0x83, 513, 511)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 261632/5ca1ab1e-05/ 261632/5ca1ab1e-06/";
        unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 261632// 261632//"), (Lister::Lsblk, linux)]);
    }

    #[test]
    fn a_logical_record_with_no_partition_says_nothing() {
        let mut card = extended();
        put_mbr(&mut card, 1024, &[(0, 0, 0, 0), (0, 0x05, 1024, 2048)]);
        put_mbr(&mut card, 2048, &[(0, 0x83, 1, 511)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 261632/5ca1ab1e-06/";
        unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 261632//"), (Lister::Lsblk, linux)]);
    }

    #[test]
    fn a_logical_record_with_no_signature_says_nothing() {
        let mut card = extended();
        put_mbr(&mut card, 1024, &[(0, 0x83, 1, 511)]);
        card[1024 * 512 + 510..1024 * 512 + 512].fill(0);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/";
        unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 1572864//"), (Lister::Lsblk, linux)]);
    }

    /// A link back to a record before, or into the partition of its own
    /// record, both to records Linux reads: macOS's way with them isn't known
    #[test]
    fn a_logical_chain_that_links_back_says_nothing() {
        let mut back = extended();
        put_mbr(&mut back, 1024, &[(0, 0x83, 1, 511), (0, 0x05, 1024, 512)]);
        put_mbr(&mut back, 2048, &[(0, 0x83, 1, 511), (0, 0x05, 512, 512)]);
        put_mbr(&mut back, 1536, &[(0, 0x83, 1, 255)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 261632/5ca1ab1e-05/ 261632/5ca1ab1e-06/ 130560/5ca1ab1e-07/";
        unsure(&back, &[(Lister::Diskutil, "2097152// 491520// 261632// 261632// 130560//"), (Lister::Lsblk, linux)]);
        let mut into = extended();
        put_mbr(&mut into, 1024, &[(0, 0x83, 1, 1000), (0, 0x05, 512, 512)]);
        put_mbr(&mut into, 1536, &[(0, 0x83, 1, 100)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 512000/5ca1ab1e-05/ 51200/5ca1ab1e-06/";
        unsure(&into, &[(Lister::Diskutil, "2097152// 491520// 512000// 51200//"), (Lister::Lsblk, linux)]);
    }

    #[test]
    fn a_logical_partition_out_of_its_extended_one_says_nothing() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x05, 1024, 1024)]);
        put_mbr(&mut card, 1024, &[(0, 0x83, 1, 2000)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 1024000/5ca1ab1e-05/";
        unsure(&card, &[(Lister::Diskutil, "2097152// 491520//"), (Lister::Lsblk, linux)]);
    }

    #[test]
    fn a_boot_flag_macos_may_read_otherwise_says_nothing() {
        let mut card = base_mbr();
        card[446] = 0x33;
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        unsure(&card, &[(Lister::Diskutil, &mac)]);
        // Linux's msdos parser reads no table then: surely not that card
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, &linux), Verdict::Other);
    }

    #[test]
    fn an_entry_of_a_kind_with_no_length_says_nothing_on_macos() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x83, 1024, 1024), (0, 0x83, 2048, 0)]);
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        unsure(&card, &[(Lister::Diskutil, &mac)]);
        // Linux skips it
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, &linux), Verdict::Same);
    }

    /// Linux reads partitions in a label inside these; macOS lists them as
    /// they are
    #[test]
    fn a_partition_linux_reads_a_label_in_says_nothing_on_linux() {
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        for kind in [0x42, 0x63, 0x81, 0xA5, 0xA6, 0xA9, 0xBF] {
            let mut card = base_mbr();
            put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, kind, 1024, 1024)]);
            unsure(&card, &[(Lister::Lsblk, &linux)]);
            assert_eq!(judged(&card, 1 << 21, Lister::Diskutil, &mac), Verdict::Same, "{kind:#x}");
        }
        // 0x82 is Linux's swap too: Solaris' only with its label
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x82, 1024, 1024)]);
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, &linux), Verdict::Same);
        card[1025 * 512 + 12..1025 * 512 + 16].copy_from_slice(&0x600D_DEEE_u32.to_le_bytes());
        unsure(&card, &[(Lister::Lsblk, &linux)]);
    }

    #[test]
    fn a_gpt_of_another_revision_says_nothing() {
        let mut card = gpt_card(1, 128, &[(64, 1087)]);
        card[512 + 8..512 + 12].copy_from_slice(&0x0002_0000_u32.to_le_bytes());
        fix_gpt(&mut card);
        let id = "01010101-0101-0101-0101-010101010101";
        unsure(&card, &[(Lister::Diskutil, &format!("2097152// 524288/{id}/")), (Lister::Lsblk, &format!("2097152// 524288/{id}/"))]);
    }

    /// Logical records not as tools write them, each one way: the systems'
    /// ways with them differ, or aren't known
    #[test]
    fn logical_records_of_another_shape_say_nothing() {
        let both = [Lister::Diskutil, Lister::Lsblk];
        // What a row is, the systems it's read as, and the first record's entries
        type Row<'a> = (&'a str, &'a [Lister], &'a [(u8, u8, u32, u32)]);
        let rows: [Row; 9] = [
            ("a fourth entry", &both, &[(0, 0x83, 1, 511), (0, 0, 0, 0), (0, 0, 0, 0), (0, 0x83, 513, 511)]),
            ("a kind 0 with a length", &both, &[(0, 0, 1, 511)]),
            ("a partition of no length", &both, &[(0, 0x83, 1, 0), (0, 0x05, 512, 512)]),
            ("a link first", &both, &[(0, 0x05, 512, 512)]),
            ("a partition at its record", &both, &[(0, 0x83, 0, 511)]),
            ("a link of a partition's kind", &both, &[(0, 0x83, 1, 511), (0, 0x83, 512, 512)]),
            ("a link of kind 0x0F, on macOS", &[Lister::Diskutil], &[(0, 0x83, 1, 511), (0, 0x0F, 512, 512)]),
            ("a flag, on macOS", &[Lister::Diskutil], &[(0x33, 0x83, 1, 511)]),
            ("a flag in a link, on macOS", &[Lister::Diskutil], &[(0, 0x83, 1, 511), (0x01, 0x05, 512, 512)]),
        ];
        for (name, listers, record) in rows {
            let mut card = extended();
            put_mbr(&mut card, 1024, record);
            put_mbr(&mut card, 1536, &[(0, 0x83, 1, 511)]);
            for &lister in listers {
                assert_eq!(judged(&card, 1 << 21, lister, "2097152// 491520// 261632// 261632//"), Verdict::Unsure, "{name}, {lister:?}");
            }
        }
        // Linux reads 0x0F as a link, and no flag in a record
        for record in [&[(0, 0x83, 1, 511), (0, 0x0F, 512, 512)], &[(0x33, 0x83, 1, 511), (0, 0x05, 512, 512)]] {
            let mut card = extended();
            put_mbr(&mut card, 1024, record);
            put_mbr(&mut card, 1536, &[(0, 0x83, 1, 511)]);
            let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 261632/5ca1ab1e-05/ 261632/5ca1ab1e-06/";
            assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, linux), Verdict::Same, "{record:?}");
        }
    }

    /// A link to a record on the card but out of the extended partition,
    /// which Linux reads
    #[test]
    fn a_logical_link_out_of_the_extended_one_says_nothing() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x05, 1024, 1024)]);
        put_mbr(&mut card, 1024, &[(0, 0x83, 1, 255), (0, 0x05, 1024, 512)]);
        put_mbr(&mut card, 2048, &[(0, 0x83, 1, 255)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 130560/5ca1ab1e-05/ 130560/5ca1ab1e-06/";
        unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 130560// 130560//"), (Lister::Lsblk, linux)]);
    }

    /// A logical record's link of an extended kind with no length, in its
    /// second entry or a later one: macOS follows it by its kind
    /// (IOFDiskPartitionScheme), Linux ends the chain there
    #[test]
    fn a_logical_link_of_no_length_says_nothing_on_macos() {
        let linux = "2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/ 130560/5ca1ab1e-05/";
        for links in [[(0, 0x05, 512, 0), (0, 0, 0, 0)], [(0, 0, 0, 0), (0, 0x05, 512, 0)]] {
            let mut card = extended();
            put_mbr(&mut card, 1024, &[(0, 0x83, 1, 255), links[0], links[1]]);
            put_mbr(&mut card, 1536, &[(0, 0x83, 1, 255)]);
            unsure(&card, &[(Lister::Diskutil, "2097152// 491520// 130560// 130560//")]);
            assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, linux), Verdict::Same, "{links:?}");
        }
    }

    #[test]
    fn more_than_64_logical_records_say_nothing() {
        let chain = |records: u32| {
            let mut card = extended();
            for n in 0..records {
                let link = if n + 1 < records { (0, 0x05, 2 * (n + 1), 2) } else { (0, 0, 0, 0) };
                put_mbr(&mut card, 1024 + 2 * n as usize, &[(0, 0x83, 1, 1), link]);
            }
            card
        };
        let key = |records: u32| {
            let parts: String = (0..records).map(|n| format!(" 512/5ca1ab1e-{:02x}/", n + 5)).collect();
            format!("2097152// 491520/5ca1ab1e-01/ 1024/5ca1ab1e-02/{parts}")
        };
        assert_eq!(judged(&chain(64), 1 << 21, Lister::Lsblk, &key(64)), Verdict::Same);
        unsure(&chain(65), &[(Lister::Lsblk, &key(65))]);
    }

    /// A volume on the whole card, with an MBR of no partition: Linux lists
    /// its id on the disk, macOS none (diskutil gives a blank key for it)
    #[test]
    fn a_volume_on_the_whole_card_has_its_id_on_linux_only() {
        let whole = &listed_cards()[2].1;
        let size = whole.len() as u64;
        assert_eq!(judged(whole, size, Lister::Lsblk, "16777216//2AF1-15FB"), Verdict::Same);
        assert_eq!(judged(whole, size, Lister::Lsblk, "16777216//2AF1-15FC"), Verdict::Other);
        assert_eq!(judged(whole, size, Lister::Diskutil, "16777216//2AF1-15FC"), Verdict::Same);
    }

    /// With no 0x55AA neither system reads a table: the card is one volume
    #[test]
    fn a_table_with_no_signature_is_no_table() {
        let mut card = base_mbr();
        card[510..512].fill(0);
        let (mac, linux) = mbr_keys(&[(491520, 1), (524288, 2)]);
        assert_eq!(judged(&card, 1 << 21, Lister::Diskutil, &mac), Verdict::Other);
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, &linux), Verdict::Other);
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, ""), Verdict::Same);
    }

    /// A GPT header either system may refuse, its CRC made again
    #[test]
    fn gpt_headers_of_another_shape_say_nothing() {
        let id = "01010101-0101-0101-0101-010101010101";
        let key = format!("2097152// 524288/{id}/");
        let header = |at: usize, bytes: &[u8]| {
            let mut card = gpt_card(1, 128, &[(64, 1087)]);
            card[512 + at..512 + at + bytes.len()].copy_from_slice(bytes);
            fix_gpt(&mut card);
            card
        };
        let rows: [(&str, Vec<u8>); 7] = [
            ("another signature", header(0, b"EFI PARX")),
            ("a header longer than its sector", header(12, &600u32.to_le_bytes())),
            ("a header elsewhere", header(24, &2u64.to_le_bytes())),
            ("no entries", header(80, &0u32.to_le_bytes())),
            ("more than 128 entries", header(80, &129u32.to_le_bytes())),
            ("the usable sectors the wrong way", header(40, &5000u64.to_le_bytes())),
            ("usable sectors past the card", header(48, &4096u64.to_le_bytes())),
        ];
        for (name, card) in rows {
            for lister in [Lister::Diskutil, Lister::Lsblk] {
                assert_eq!(judged(&card, 1 << 21, lister, &key), Verdict::Unsure, "{name}, {lister:?}");
            }
        }
        // Usable sectors the wrong way, with no partition to stop on
        let mut none = gpt_card(1, 128, &[]);
        none[512 + 40..512 + 48].copy_from_slice(&3000u64.to_le_bytes());
        none[512 + 48..512 + 56].copy_from_slice(&2000u64.to_le_bytes());
        fix_gpt(&mut none);
        for lister in [Lister::Diskutil, Lister::Lsblk] {
            assert_eq!(judged(&none, 1 << 21, lister, ""), Verdict::Unsure, "{lister:?}");
        }
        // Entries out of order: one that starts before the usable sectors,
        // one that ends before it starts
        for part in [(10, 1000), (1000, 500)] {
            unsure(&gpt_card(1, 128, &[part]), &[(Lister::Diskutil, &key), (Lister::Lsblk, &key)]);
        }
    }

    /// The card is read up to the size of the card chosen only: a bigger one
    /// open says nothing for what is past it
    #[test]
    fn nothing_past_the_card_chosen_is_read() {
        let mut card = gpt_card(1, 128, &[(64, 1087)]);
        card.resize(1 << 22, 0);
        let entries = card[1024..1024 + 128 * 128].to_vec();
        card[4200 * 512..4200 * 512 + entries.len()].copy_from_slice(&entries);
        card[512 + 72..512 + 80].copy_from_slice(&4200u64.to_le_bytes());
        fix_gpt(&mut card);
        let key = "2097152// 524288/01010101-0101-0101-0101-010101010101/";
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, key), Verdict::Unsure);
    }

    #[test]
    fn a_protective_entry_not_at_sector_1_says_nothing() {
        let card = gpt_card(2, 128, &[(64, 1087)]);
        unsure(&card, &[(Lister::Diskutil, "2097152// 2096640//"), (Lister::Lsblk, "")]);
    }

    #[test]
    fn a_gpt_header_whose_crc_fails_says_nothing() {
        let mut card = gpt_card(1, 128, &[(64, 1087)]);
        card[512 + 56] ^= 0xFF;
        unsure(&card, &[(Lister::Diskutil, "2097152// 2096640//"), (Lister::Lsblk, "")]);
    }

    #[test]
    fn a_gpt_with_only_its_copy_says_nothing() {
        let mut card = gpt_card(1, 128, &[(64, 1087)]);
        card[512..1024].fill(0);
        unsure(&card, &[(Lister::Diskutil, "2097152// 2096640//"), (Lister::Lsblk, "")]);
    }

    #[test]
    fn gpt_entries_of_another_size_say_nothing() {
        let card = gpt_card(1, 256, &[(80, 1103)]);
        unsure(&card, &[(Lister::Diskutil, "2097152// 2096640//"), (Lister::Lsblk, "")]);
    }

    #[test]
    fn gpt_entries_whose_crc_fails_say_nothing() {
        let mut card = gpt_card(1, 128, &[(64, 1087)]);
        card[1024 + 100 * 128 + 50] ^= 0xFF;
        unsure(&card, &[(Lister::Diskutil, "2097152// 2096640//"), (Lister::Lsblk, "")]);
    }

    #[test]
    fn a_gpt_entry_out_of_the_usable_sectors_says_nothing() {
        let card = gpt_card(1, 128, &[(64, 5000)]);
        unsure(&card, &[(Lister::Diskutil, "2097152//"), (Lister::Lsblk, "")]);
    }

    /// A second protective entry: macOS then lists the MBR's entries, not
    /// the GPT (IOGUIDPartitionScheme), Linux the GPT behind the first one
    #[test]
    fn two_protective_entries_say_nothing_on_macos() {
        let mut card = gpt_card(1, 128, &[(64, 1000)]);
        put_mbr(&mut card, 0, &[(0, 0xEE, 1, 4095), (0, 0xEE, 2, 1)]);
        unsure(&card, &[(Lister::Diskutil, "2097152// 2096640// 512//")]);
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, "2097152// 479744/01010101-0101-0101-0101-010101010101/"), Verdict::Same);
    }

    /// A GPT entry one sector long: macOS skips it as a placeholder
    /// (IOGUIDPartitionScheme), Linux lists it
    #[test]
    fn a_gpt_entry_one_sector_long_says_nothing_on_macos() {
        let card = gpt_card(1, 128, &[(64, 1000), (2000, 2000)]);
        unsure(&card, &[(Lister::Diskutil, "2097152// 479744/01010101-0101-0101-0101-010101010101/")]);
        let linux = "2097152// 479744/01010101-0101-0101-0101-010101010101/ 512/02020202-0202-0202-0202-020202020202/";
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, linux), Verdict::Same);
    }

    /// An Apple partition map, with its driver map or not, and with an MBR
    /// in the same sector or not: macOS lists the map when it has no 0x55AA
    /// or its driver map outscores the MBR (IOApplePartitionScheme), Linux
    /// on kernels that read it (mac.c)
    #[test]
    fn an_apple_partition_map_says_nothing() {
        let keys = [(Lister::Diskutil, "2097152// 32256// 2064896//"), (Lister::Lsblk, "2097152// 32256// 2064896//")];
        let mut apm = vec![0u8; 1 << 21];
        apm[..2].copy_from_slice(b"ER");
        apm[512..514].copy_from_slice(b"PM");
        unsure(&apm, &keys);
        put_mbr(&mut apm, 0, &[(0, 0xAF, 64, 4032)]);
        unsure(&apm, &keys);
        let mut map = vec![0u8; 1 << 21];
        map[512..514].copy_from_slice(b"PM");
        unsure(&map, &keys);
        // A driver map of 2048-byte blocks, its map in the next one, with an
        // MBR, as hybrid disc images have
        let mut hybrid = vec![0u8; 1 << 21];
        hybrid[..4].copy_from_slice(&[b'E', b'R', 0x08, 0x00]);
        hybrid[2048..2050].copy_from_slice(b"PM");
        put_mbr(&mut hybrid, 0, &[(0, 0xAF, 64, 4032)]);
        unsure(&hybrid, &keys);
    }

    /// A partition in the card's last sector: Linux reads no Solaris label
    /// past the card for its kind 0x82, and both read its volume inside it
    #[test]
    fn a_partition_in_the_last_sector_is_read_inside_the_card() {
        let mut card = base_mbr();
        put_mbr(&mut card, 0, &[(0, 0x0C, 64, 960), (0, 0x83, 1024, 3071), (0, 0x82, 4095, 1)]);
        let linux = "2097152// 491520/5ca1ab1e-01/ 1572352/5ca1ab1e-02/ 512/5ca1ab1e-03/";
        assert_eq!(judged(&card, 1 << 21, Lister::Lsblk, linux), Verdict::Same);
        assert_eq!(judged(&card, 1 << 21, Lister::Diskutil, "2097152// 491520// 1572352// 512//"), Verdict::Same);
    }

    /// A disk of 4096-byte blocks: Linux counts its table's sectors in them
    /// (msdos.c, efi.c), and this reads them as 512 bytes. And one whose
    /// block size can't be asked
    #[test]
    fn a_disk_of_other_blocks_says_nothing() {
        struct Blocks<'a>(std::io::Cursor<&'a [u8]>, Option<u64>);
        impl std::io::Read for Blocks<'_> {
            fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> { self.0.read(b) }
        }
        impl std::io::Write for Blocks<'_> {
            fn write(&mut self, _: &[u8]) -> std::io::Result<usize> { Err(std::io::Error::other("written")) }
            fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
        }
        impl std::io::Seek for Blocks<'_> {
            fn seek(&mut self, to: std::io::SeekFrom) -> std::io::Result<u64> { self.0.seek(to) }
        }
        impl crate::writer::Card for Blocks<'_> {
            fn sync(&mut self) -> std::io::Result<()> { Ok(()) }
            fn block_size(&mut self) -> std::io::Result<u64> { self.1.ok_or_else(|| std::io::Error::other("no size")) }
        }
        let (stock, linux) = (&listed_cards()[0].1, listed_cards()[0].3);
        assert_eq!(verdict(&mut Blocks(std::io::Cursor::new(&stock[..]), Some(512)), Lister::Lsblk, stock.len() as u64, linux), Verdict::Same);
        for blocks in [Some(4096), None] {
            assert_eq!(verdict(&mut Blocks(std::io::Cursor::new(&stock[..]), blocks), Lister::Lsblk, stock.len() as u64, linux), Verdict::Unsure, "{blocks:?}");
        }
    }

    #[test]
    fn gpt_entries_over_each_other_say_nothing() {
        let card = gpt_card(1, 128, &[(64, 1000), (500, 1500)]);
        unsure(&card, &[(Lister::Diskutil, "2097152//"), (Lister::Lsblk, "")]);
    }

    #[test]
    fn a_card_that_cant_be_read_says_nothing() {
        let (stock, mac, linux) = (&listed_cards()[0].1, listed_cards()[0].2, listed_cards()[0].3);
        let size = stock.len() as u64;
        for (lister, key) in [(Lister::Diskutil, mac), (Lister::Lsblk, linux)] {
            assert_eq!(judged(&stock[..1 << 20], size, lister, key), Verdict::Unsure);
            assert_eq!(read_as(&stock[..1 << 20], size, lister, key), Ok(()));
        }
    }

    /// A card in memory whose cache drop answers `dropped`, and which notes
    /// a read before it
    struct Watched<'a>(std::io::Cursor<&'a [u8]>, std::io::Result<()>, bool, bool);
    impl std::io::Read for Watched<'_> {
        fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> {
            self.3 |= !self.2;
            self.0.read(b)
        }
    }
    impl std::io::Write for Watched<'_> {
        fn write(&mut self, _: &[u8]) -> std::io::Result<usize> { Err(std::io::Error::other("written")) }
        fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
    }
    impl std::io::Seek for Watched<'_> {
        fn seek(&mut self, to: std::io::SeekFrom) -> std::io::Result<u64> { self.0.seek(to) }
    }
    impl crate::writer::Card for Watched<'_> {
        fn sync(&mut self) -> std::io::Result<()> { Ok(()) }
        fn drop_cache(&mut self) -> std::io::Result<()> {
            self.2 = true;
            std::mem::replace(&mut self.1, Ok(()))
        }
    }

    /// The system's cache of the card is dropped before the card is read;
    /// where it can't be, the card says nothing, as its bytes may be the
    /// cache's
    #[test]
    fn the_cache_is_dropped_before_the_card_is_read() {
        let (stock, linux) = (&listed_cards()[0].1, listed_cards()[0].3);
        let mut card = Watched(std::io::Cursor::new(&stock[..]), Ok(()), false, false);
        assert_eq!(verdict(&mut card, Lister::Lsblk, stock.len() as u64, linux), Verdict::Same);
        assert!(card.2 && !card.3, "read before the cache was dropped");
        let blank = vec![0u8; stock.len()];
        let mut card = Watched(std::io::Cursor::new(&blank[..]), Err(std::io::Error::other("no cache")), false, false);
        assert_eq!(verdict(&mut card, Lister::Lsblk, stock.len() as u64, linux), Verdict::Unsure);
    }

    /// An id the system listed none for, or one of a volume this can't make
    /// the id of (NTFS, HFS+ and APFS on macOS, btrfs or ZFS whose first
    /// bytes are 0), is not compared
    #[test]
    fn ids_not_made_exactly_are_not_compared() {
        let (stock, mac, linux) = (&listed_cards()[0].1, listed_cards()[0].2, listed_cards()[0].3);
        let size = stock.len() as u64;
        // The system listed no id for its games volume
        let no_id = |key: &str, id: &str| key.replace(id, "");
        assert_eq!(judged(stock, size, Lister::Diskutil, &no_id(mac, "E20D30D3-723B-35BA-AAD0-2CB0459B008A")), Verdict::Same);
        assert_eq!(judged(stock, size, Lister::Lsblk, &no_id(linux, "6B2F-F6A9")), Verdict::Same);
        // Its games volume, as volumes this can't make the id of
        let games = 145408 * 512;
        let with = |at: usize, bytes: &[u8]| {
            let mut card = stock.clone();
            card[games..games + 4096].fill(0);
            card[games + at..games + at + bytes.len()].copy_from_slice(bytes);
            card
        };
        let btrfs = with(0, &[]);
        let ntfs = with(0, b"\xEB\x52\x90NTFS    ");
        let hfs = with(1024, b"H+\x00\x04");
        let apfs = with(32, b"NXSB");
        for (name, card) in [("btrfs", &btrfs), ("NTFS", &ntfs), ("HFS+", &hfs), ("APFS", &apfs)] {
            assert_eq!(judged(card, size, Lister::Diskutil, mac), Verdict::Same, "{name}, macOS");
        }
        assert_eq!(judged(&btrfs, size, Lister::Lsblk, linux), Verdict::Same, "btrfs, Linux");
    }

    /// Each system's build reads the card as that system lists it
    #[cfg(any(target_os = "macos", target_os = "linux"))]
    #[test]
    fn still_on_reads_as_this_system_lists() {
        let (stock, mac, linux) = (&listed_cards()[0].1, listed_cards()[0].2, listed_cards()[0].3);
        let (this, other) = if cfg!(target_os = "macos") { (mac, linux) } else { (linux, mac) };
        let size = stock.len() as u64;
        assert_eq!(still_on(&mut Opened(std::io::Cursor::new(&stock[..])), size, this), Ok(()));
        assert_eq!(still_on(&mut Opened(std::io::Cursor::new(&stock[..])), size, other), Err(format!("{CHANGED} Nothing was written.")));
    }

    /// What the card's image, or a disk read as root, says of the key a system
    /// listed (verdict), printed: CARD_FILE; CARD_LISTER diskutil or lsblk;
    /// CARD_KEY, or on macOS CARD_LIST, the disk's `diskutil list -plist`, to
    /// make the key as the Installer does. `cargo test card_file --
    /// --ignored --nocapture`. Reads only
    #[test]
    #[ignore]
    fn card_file() {
        struct File(std::fs::File);
        impl std::io::Read for File {
            fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> { self.0.read(b) }
        }
        impl std::io::Write for File {
            fn write(&mut self, _: &[u8]) -> std::io::Result<usize> { Err(std::io::Error::other("read only")) }
            fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
        }
        impl std::io::Seek for File {
            fn seek(&mut self, to: std::io::SeekFrom) -> std::io::Result<u64> { self.0.seek(to) }
        }
        impl crate::writer::Card for File {
            fn sync(&mut self) -> std::io::Result<()> { Ok(()) }
        }
        let var = |name| std::env::var(name).expect(name);
        let mut card = File(std::fs::File::open(var("CARD_FILE")).unwrap());
        let size = std::io::Seek::seek(&mut card.0, std::io::SeekFrom::End(0)).unwrap();
        let lister = if var("CARD_LISTER") == "lsblk" { Lister::Lsblk } else { Lister::Diskutil };
        #[cfg(target_os = "macos")]
        let key = match std::env::var("CARD_LIST") {
            Ok(list) => {
                let list = plist::Value::from_file(list).unwrap();
                let disks = list.as_dictionary().and_then(|d| d.get("AllDisksAndPartitions")).and_then(plist::Value::as_array).unwrap();
                super::system::key_of(disks[0].as_dictionary().unwrap())
            }
            Err(_) => var("CARD_KEY"),
        };
        #[cfg(not(target_os = "macos"))]
        let key = var("CARD_KEY");
        let found = verdict(&mut card, lister, size, &key);
        println!("card key {key}\ncard verdict {found:?}");
        assert_ne!(found, Verdict::Other);
        assert_eq!(still_read(&mut card, lister, size, &key), Ok(()));
    }

    /// The card open on a real Linux block device, as the helper has it: its
    /// cache dropped and its block size asked of the kernel, then read as
    /// the key. Run as root on a loop device: `CARD_FILE=/dev/loop0
    /// CARD_KEY=... cargo test card_device -- --ignored --nocapture`.
    /// Prints what it found.
    #[cfg(target_os = "linux")]
    #[test]
    #[ignore]
    fn card_device() {
        use crate::writer::Card;
        let var = |name| std::env::var(name).expect(name);
        let mut card = crate::device::DeviceCard::of_file(std::fs::File::open(var("CARD_FILE")).unwrap());
        let size = std::io::Seek::seek(&mut card, std::io::SeekFrom::End(0)).unwrap();
        println!("card cache {:?}", card.drop_cache().map_err(|e| e.to_string()));
        println!("card blocks {:?}", card.block_size().map_err(|e| e.to_string()));
        println!("card verdict {:?}", verdict(&mut card, Lister::Lsblk, size, &var("CARD_KEY")));
    }

    /// What this computer's cards are, printed: `cargo test print_cards --
    /// --ignored --nocapture`. Reads only.
    #[test]
    #[ignore]
    fn print_cards() {
        for c in look().unwrap() {
            println!("{c:?}");
        }
    }

    /// Windows' STORAGE_DEVICE_DESCRIPTOR for a handheld's Flash Drive, as
    /// USBSTOR fills it from the drive's inquiry: removable, its vendor and
    /// product at the offsets the head gives
    #[test]
    fn reads_the_windows_descriptor() {
        let mut out = vec![0u8; 36];
        out[10] = 1;
        let at = |out: &mut Vec<u8>, field: usize, s: &str| {
            let offset = out.len() as u32;
            out[field..field + 4].copy_from_slice(&offset.to_le_bytes());
            out.extend_from_slice(s.as_bytes());
            out.push(0);
        };
        at(&mut out, 12, "ZyperOS ");
        at(&mut out, 16, "Games partition ");
        let d = described(&out).unwrap();
        assert_eq!(d, Described { removable: true, vendor: "ZyperOS".into(), product: "Games partition".into() });
        assert!(flash_drive_vendor(&d.vendor));
        // A card reader's: no vendor string at all (offset 0)
        out[12..16].copy_from_slice(&0u32.to_le_bytes());
        assert_eq!(described(&out).unwrap().vendor, "");
        assert!(!flash_drive_vendor(""));
        assert_eq!(described(&out[..20]), None, "too short to be one");
    }

    /// Nothing but a card, there now at the size confirmed and not locked,
    /// is written; a handheld's Flash Drive never, and the reason is its own
    #[test]
    fn writes_only_a_card() {
        let mut flash = card();
        flash.flash_drive = true;
        flash.size_bytes = 8;
        let mut locked = card();
        locked.id = "l".into();
        locked.key = "another card".into();
        locked.locked = true;
        let mut ok = card();
        ok.id = "c".into();
        let cards = [flash, locked, ok];
        assert_eq!(writable_in(&cards, "c", 0, ""), Ok(()));
        assert_eq!(writable_in(&cards, "t", 8, ""), Err(flash_drive_refused()));
        assert!(flash_drive_refused().starts_with("This is the handheld's Flash Drive, which shows only the card's ZYPEROS partition."));
        assert!(flash_drive_refused().ends_with("Nothing was written."));
        assert!(writable_in(&cards, "l", 0, "").is_err());
        assert!(writable_in(&cards, "c", 1, "").is_err(), "another size: another card");
        assert!(writable_in(&cards, "x", 0, "").is_err());
    }

    /// The stock card, read in the reader the chosen card was in, is never
    /// the card written: the same name and even the same size, another key
    #[test]
    fn never_writes_a_card_put_in_the_chosen_ones_place() {
        let mut chosen = card();
        chosen.key = card_key([(0, vec![String::new()]), (64, vec!["1c2d-01".into(), "AAAA-0001".into()])].into_iter());
        let mut stock = card();
        stock.key = card_key([(0, vec![String::new()]), (64, vec!["9e8f-01".into(), "BBBB-0002".into()])].into_iter());
        let mut blank = card();
        blank.key = card_key([(0, vec![String::new()])].into_iter());
        assert_eq!(blank.key, "", "a card with no ids has no key");
        assert_eq!(writable_in(&[chosen.clone()], "t", 0, &chosen.key), Ok(()));
        assert_eq!(writable_in(&[stock], "t", 0, &chosen.key), Err(CHANGED.into()));
        assert_eq!(writable_in(&[blank], "t", 0, &chosen.key), Err(CHANGED.into()));
        // Its twin in a second reader: neither is written until one is out
        let twin = Card { id: "u".into(), ..chosen.clone() };
        assert!(writable_in(&[chosen.clone(), twin.clone()], "t", 0, &chosen.key).unwrap_err().starts_with("Two cards"));
        assert_eq!(writable_in(&[chosen.clone(), Card { size_bytes: 1, ..twin }], "t", 0, &chosen.key), Ok(()));
        assert_eq!(writable_in(&[chosen.clone()], "t", 0, ""), Err(CHANGED.into()), "and none in a blank one's");
        // A card whose ids couldn't be read: never taken for a blank one
        let unread = Card { key: String::new(), unread: true, ..chosen.clone() };
        assert_eq!(writable_in(&[unread], "t", 0, ""), Err(UNREAD.into()));
        assert!(still("no-such-disk", 0, "").is_err(), "a card that can't be asked is not the one chosen");
        let now = |size, key: &str| Some((size, key.to_string()));
        assert_eq!(still_in(now(64, "a"), 64, "a"), Ok(()));
        for other in [now(64, "b"), now(64, ""), now(32, "a"), None] {
            assert!(still_in(other, 64, "a").is_err());
        }
        // Partitions with no ids are still not a blank card
        let bare = card_key([(64, vec![String::new()]), (32, vec![String::new()])].into_iter());
        assert_eq!(bare, "64/ 32/");
    }

    /// Linux's ids come from udev: a write is refused while udev hasn't
    /// handled every card put in (udevadm settle fails, or isn't there), as
    /// lsblk may then still give the ids of the card that was in the reader
    #[cfg(unix)]
    #[test]
    fn a_write_waits_for_udev() {
        use std::os::unix::process::ExitStatusExt;
        assert_eq!(settled(Ok(std::process::ExitStatus::from_raw(0))), Ok(()));
        for failed in [Ok(std::process::ExitStatus::from_raw(1 << 8)), Err(std::io::Error::from(std::io::ErrorKind::NotFound))] {
            assert!(settled(failed).unwrap_err().ends_with("Nothing was written."));
        }
    }

    /// The bytes Windows gives for a disk's table, laid out as winioctl.h's
    /// DRIVE_LAYOUT_INFORMATION_EX
    #[test]
    fn keys_a_windows_disk_by_its_table() {
        let mbr = |signature: u32, length: u64| {
            let mut b = vec![0u8; 48 + 4 * 144];
            b[4..8].copy_from_slice(&4u32.to_le_bytes());
            b[8..12].copy_from_slice(&signature.to_le_bytes());
            b[48 + 8..48 + 16].copy_from_slice(&(1u64 << 24).to_le_bytes());
            b[48 + 16..48 + 24].copy_from_slice(&length.to_le_bytes());
            b
        };
        // A volume's first sector: exFAT, with this serial
        let exfat = |serial: [u8; 4]| {
            let mut b = vec![0u8; 4096];
            b[510..512].copy_from_slice(&[0x55, 0xaa]);
            b[3..11].copy_from_slice(b"EXFAT   ");
            b[100..104].copy_from_slice(&serial);
            b
        };
        let one = |_: u64| Some(exfat([0x5e, 0x71, 0xa1, 0]));
        let layout_key = |b: &[u8]| super::layout_key(b, one).unwrap();
        let key = layout_key(&mbr(0x1c2d_3e4f, 1 << 30));
        assert_eq!(key, "0/4f3e2d1c/5e71a100 1073741824/16777216/");
        let twin = super::layout_key(&mbr(0x1c2d_3e4f, 1 << 30), |_| Some(exfat([0x5e, 0x71, 0xa2, 0]))).unwrap();
        assert_ne!(key, twin, "one image on two cards, each with a games partition of its own");
        // The serial asked for is the last partition's
        super::layout_key(&mbr(1, 1 << 30), |at| { assert_eq!(at, 1 << 24); Some(vec![0; 4096]) });
        assert_ne!(key, layout_key(&mbr(0x1c2d_3e50, 1 << 30)), "another signature");
        assert_ne!(key, layout_key(&mbr(0x1c2d_3e4f, 1 << 31)), "another partition");
        let mut gpt = mbr(0, 1 << 30);
        gpt[..8].copy_from_slice(&[1, 0, 0, 0, 1, 0, 0, 0]);
        gpt[8..24].fill(0xab);
        gpt[48 + 48..48 + 64].fill(0xcd);
        assert_eq!(layout_key(&gpt), format!("0/{}/5e71a100 1073741824/16777216/{}", "ab".repeat(16), "cd".repeat(16)));
        let mut raw = mbr(1, 0);
        raw[0] = 2;
        assert_eq!(layout_key(&raw), "5e71a100", "a disk with no table, known by its one volume");
        // What couldn't be read is never a blank card: no key at all
        assert_eq!(super::layout_key(&[0; 47], one), None, "a table that couldn't be read");
        assert_eq!(super::layout_key(&mbr(1, 1 << 30), |_| None), None, "a volume that couldn't be read");
        assert_eq!(super::layout_key(&raw, |_| None), None);
        // No partition, or one from byte 0: the whole card is a volume, or
        // blank whatever signature Windows gives for it
        let mut whole = mbr(1, 1 << 30);
        whole[48 + 8..48 + 16].fill(0);
        // ext4's superblock at 1024, with its own id: a volume Windows can't name
        let ext4 = |id: u8| {
            let mut b = vec![0u8; 4096];
            b[1024 + 0x38..1024 + 0x3a].copy_from_slice(&[0x53, 0xef]);
            b[1024 + 0x68..1024 + 0x78].fill(id);
            b
        };
        for b in [mbr(1, 0), whole] {
            assert_eq!(layout_key(&b), "5e71a100");
            // Its first sectors empty, but for the table's signature (a table
            // cleared): a blank card
            let mut cleared = vec![0u8; 4096];
            cleared[510..512].copy_from_slice(&[0x55, 0xaa]);
            assert_eq!(super::layout_key(&b, |_| Some(cleared.clone())), Some(String::new()));
            assert_eq!(super::layout_key(&b, |_| Some(vec![0; 4096])), Some(String::new()));
            // Anything else on them is not blank, and tells one card from another
            let a = super::layout_key(&b, |_| Some(ext4(1))).unwrap();
            assert!(!a.is_empty(), "a card formatted whole as ext4 is not a blank card");
            assert_ne!(a, super::layout_key(&b, |_| Some(ext4(2))).unwrap());
        }
    }

    #[test]
    fn reads_a_volumes_serial() {
        let sector = |at: usize, name: &[u8], serial: usize| {
            let mut b = vec![0u8; 4096];
            b[510..512].copy_from_slice(&[0x55, 0xaa]);
            b[at..at + name.len()].copy_from_slice(name);
            b[serial..serial + 4].copy_from_slice(&[1, 2, 3, 0xab]);
            b
        };
        assert_eq!(volume_serial(&sector(3, b"EXFAT   ", 100)), "010203ab");
        assert_eq!(volume_serial(&sector(3, b"NTFS    ", 0x48)), "010203ab00000000");
        let mut fat32 = sector(0x52, b"FAT32   ", 0x43);
        fat32[0x42] = 0x29;
        assert_eq!(volume_serial(&fat32), "010203ab");
        let mut fat16 = sector(0x36, b"FAT16   ", 0x27);
        fat16[0x26] = 0x29;
        assert_eq!(volume_serial(&fat16), "010203ab");
        assert_eq!(volume_serial(&sector(0, b"", 0)), "", "an ext4's, or nothing");
        assert_eq!(volume_serial(&[0; 100]), "");
    }

    /// diskutil's entry for a card with an MBR, as macOS 27 gives it, mounted
    /// and not: the same key
    #[cfg(target_os = "macos")]
    #[test]
    fn keys_a_card_diskutil() {
        let disk = |mounted: &str, uuid: &str| {
            system::key_of(&dict(&format!(r#"<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>
                <key>Content</key><string>FDisk_partition_scheme</string><key>DeviceIdentifier</key><string>disk8</string>
                <key>Partitions</key><array><dict><key>Content</key><string>DOS_FAT_32</string>
                <key>DeviceIdentifier</key><string>disk8s1</string>{mounted}<key>Size</key><integer>41942528</integer>
                <key>VolumeName</key><string>AAA</string><key>VolumeUUID</key><string>{uuid}</string></dict></array>
                <key>Size</key><integer>41943040</integer></dict></plist>"#)))
        };
        let a = "7077E991-4EC5-388F-AB1E-175C644BA174";
        let key = disk("<key>MountPoint</key><string>/Volumes/AAA</string>", a);
        assert_eq!(key, format!("41943040// 41942528//{a}"));
        assert_eq!(key, disk("", a), "unmounted, for the write");
        assert_ne!(key, disk("", "7077E991-4EC5-388F-AB1E-175C644BA175"));
    }

    /// lsblk's ids are in a card's key, and none of a blank one's
    #[cfg(target_os = "linux")]
    #[test]
    fn keys_a_card_lsblk() {
        let json = |uuid: &str| format!(r#"{{"blockdevices": [
          {{"name":"sdc","path":"/dev/sdc","size":64,"rm":true,"hotplug":true,"tran":"usb","ro":false,"type":"disk","uuid":null,"partuuid":null,"mountpoint":null,
           "children":[{{"name":"sdc1","path":"/dev/sdc1","size":32,"type":"part","label":"A","fstype":"vfat","mountpoint":null,"uuid":{uuid},"partuuid":"1c2d3e4f-01"}}]}},
          {{"name":"sdd","path":"/dev/sdd","size":64,"rm":true,"hotplug":true,"tran":"usb","ro":false,"type":"disk","uuid":null,"partuuid":null,"mountpoint":null}}]}}"#);
        let cards = system::parse(&json("\"AAAA-0001\""));
        assert_eq!(cards[0].key, "64// 32/1c2d3e4f-01/AAAA-0001");
        assert_eq!(cards[1].key, "");
        assert_ne!(cards[0].key, system::parse(&json("\"BBBB-0002\""))[0].key);
    }

    /// The page says what the installer says of a Flash Drive (app.js's
    /// FLASH_DRIVE)
    #[test]
    fn the_page_says_what_a_flash_drive_is() {
        let js = include_str!("../../ui/app.js");
        assert!(js.contains(&format!("const FLASH_DRIVE = {};", serde_json::to_string(FLASH_DRIVE).unwrap())),
                "app.js's FLASH_DRIVE is not cards.rs's");
    }

    /// One of usbdrive's inquiries (plastron's package/usbdrive/src/
    /// inquiry.h, `#define NAME "..."`), split as f_mass_storage answers
    /// INQUIRY with it: its first 8 characters the vendor, the next 16 the
    /// product, each with its padding off
    fn usbdrive_inquiry(name: &str) -> (String, String) {
        let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
        let header = fs::read_to_string(repo.join("plastron/buildroot/package/usbdrive/src/inquiry.h")).unwrap();
        let inquiry = header
            .lines()
            .find_map(|l| l.trim().strip_prefix(&format!("#define {name} ")).map(str::trim))
            .and_then(|v| v.strip_prefix('"')?.strip_suffix('"'))
            .unwrap_or_else(|| panic!("inquiry.h's {name}"));
        let padded: String = format!("{inquiry:<28}");
        (padded[..8].trim_end().to_string(), padded[8..24].trim_end().to_string())
    }

    /// The vendor the installer knows a Flash Drive by is the one a handheld
    /// gives it: usbdrive's inquiry (plastron's package/usbdrive/src/
    /// inquiry.h), as f_mass_storage splits it, its first 8 characters
    #[test]
    fn knows_the_flash_drive_by_what_usbdrive_says() {
        let (vendor, _) = usbdrive_inquiry("INQUIRY");
        assert!(flash_drive_vendor(&vendor), "usbdrive's vendor is {vendor:?}, not {FLASH_DRIVE_VENDOR}");
    }

    /// A handheld with a second card slot gives the computer its second card
    /// too, as a second drive of the same Flash Drive (usbdrive's lun.1,
    /// inquiry.h's INQUIRY_SECOND): its partition with no partition table,
    /// where a card image would land inside the card's own files. The same
    /// vendor, so it is refused as the first drive is, whatever its product;
    /// here as Windows reads it (USBSTOR's descriptor), and as every system
    /// lists it (the tests of lsblk and diskutil, each on its own system)
    #[test]
    fn refuses_the_second_card_drive_too() {
        let (vendor, product) = usbdrive_inquiry("INQUIRY_SECOND");
        let (_, games) = usbdrive_inquiry("INQUIRY");
        assert!(flash_drive_vendor(&vendor), "the second card's drive says {vendor:?}, not {FLASH_DRIVE_VENDOR}");
        assert!(!product.is_empty() && product != games, "the second card's drive is {product:?}, as the first");
        assert_eq!(product, SECOND_CARD_PRODUCT, "inquiry.h's second product is not the one the tests list");
        let mut out = vec![0u8; 36];
        out[10] = 1;
        let at = |out: &mut Vec<u8>, field: usize, s: &str| {
            let offset = out.len() as u32;
            out[field..field + 4].copy_from_slice(&offset.to_le_bytes());
            out.extend_from_slice(s.as_bytes());
            out.push(0);
        };
        at(&mut out, 12, &format!("{vendor:<8}"));
        at(&mut out, 16, &format!("{product:<16}"));
        let d = described(&out).unwrap();
        assert_eq!(d, Described { removable: true, vendor: vendor.clone(), product: product.clone() });
        assert!(flash_drive_vendor(&d.vendor), "Windows' descriptor of the second card's drive not refused");
        let mut second = card();
        second.flash_drive = flash_drive_vendor(&d.vendor);
        second.size_bytes = 255869321216;
        assert_eq!(writable_in(&[second], "t", 255869321216, ""), Err(flash_drive_refused()));
    }

    #[test]
    fn a_blank_card_is_no_device() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-blank");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        let mut c = card();
        read_contents(&mut c, &root, None);
        assert_eq!((c.device, c.os.as_deref()), (None, None), "a folder alone, without a boot partition, is not a system");
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn knows_the_games_partition() {
        assert!(is_games("ZYPEROS") && is_games("TORTOS"));
        assert!(!is_games("PX2BOOT") && !is_games("rootfs") && !is_games(""));
        assert_eq!(system_of("PX2BOOT"), Some(dev("pixel2")));
        assert_eq!(system_of("BRICKBOOT"), Some(dev("brick")));
        assert_eq!(system_of("SMARTBOOT"), Some(dev("smartpro")));
        assert_eq!(system_of("R36SBOOT"), Some(dev("r36s")));
        assert_eq!(system_of("G350BOOT"), Some(dev("g350")));
        assert_eq!(system_of("SMARTSBOOT"), Some(dev("smartpros")));
        assert_eq!(system_of("RG35XXSP"), Some(dev("rg35xxsp")));
        assert_eq!(system_of("EMUELEC"), None);
    }

    /// The card layout (where an update starts) and the closed files are
    /// each a fact of their own: the Smart Pro S has the Brick's layout and
    /// update on an image of its own, whose closed files are what its own
    /// build lists
    #[test]
    fn the_layout_and_the_closed_files_are_each_its_own() {
        let at = |id| dev(id).spec().boot_loader_at;
        // The Brick's layout, and so its update
        for id in ["brick", "smartpro", "brickpro", "smartpros"] {
            assert_eq!(at(id), 128 * 1024, "{id}");
        }
        // The Pixel 2's
        for id in ["pixel2", "r36s", "g350", "rgb20s"] {
            assert_eq!(at(id), 32 * 1024, "{id}");
        }
        // The H700's: its boot ROM reads 8 KiB in
        assert_eq!(at("rg35xxsp"), 8 * 1024);
        // The Brick's system's closed files, which the Pixel 2's has none of
        assert!(dev("brick").spec().closed && dev("smartpro").spec().closed && dev("brickpro").spec().closed);
        assert!(!dev("pixel2").spec().closed && !dev("r36s").spec().closed && !dev("g350").spec().closed && !dev("rgb20s").spec().closed);
        // The Smart Pro S's image is its own, not the Brick's
        assert!(!dev("smartpros").carried() && dev("smartpros").image() == dev("smartpros"));
    }

    /// The page offers the devices this installer's release carries from the
    /// start (app.js's CARRIED): config/devices, the list tools/release.sh
    /// builds an image for each of, every one a device this installer knows
    #[test]
    fn the_page_offers_the_devices_its_release_carries() {
        let config = include_str!("../../../config/devices");
        let carried: Vec<&str> =
            config.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#')).collect();
        assert!(carried.contains(&"pixel2"), "config/devices: {carried:?}");
        for id in &carried {
            assert!(Device::from_id(id).is_some(), "config/devices names {id}, which this installer does not know");
        }
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* carried-devices */").expect("app.js's CARRIED") + "/* carried-devices */".len();
        let end = js.find("/* /carried-devices */").expect("its end");
        let page: Vec<String> = serde_json::from_str(&js[start..end]).unwrap();
        assert_eq!(page, carried, "app.js's CARRIED is not config/devices");
    }

    /// A function written twice in the same place of a page's script: the later one takes the earlier one's calls and
    /// nothing says so (play.js's `leave`, which left the finished page's buttons dead)
    #[test]
    fn no_function_of_the_page_is_written_twice() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../ui");
        let mut looked = 0;
        for f in std::fs::read_dir(dir).unwrap().map(|f| f.unwrap().path()) {
            if f.extension().is_none_or(|e| e != "js") { continue; }
            looked += 1;
            // (at the file's own level, or its one enclosing function's: deeper ones can share a name in two places)
            let mut had = std::collections::HashSet::new();
            for l in std::fs::read_to_string(&f).unwrap().lines() {
                let deep = l.starts_with('\t');
                let l = l.strip_prefix('\t').unwrap_or(l);
                let l = l.strip_prefix("async ").unwrap_or(l);
                let Some(l) = l.strip_prefix("function* ").or_else(|| l.strip_prefix("function ")) else { continue };
                let name = l.split('(').next().unwrap().to_string();
                assert!(had.insert((deep, name.clone())), "{} has two functions named {name}", f.display());
            }
        }
        assert!(looked > 10, "only {looked} scripts looked at");
    }

    #[test]
    fn names_each_device_as_zyperos_does() {
        for d in Device::all() {
            assert_eq!(Device::from_id(d.id()), Some(d));
            // The page gets the same word from serde as from id()
            assert_eq!(serde_json::to_string(&d).unwrap(), format!("\"{}\"", d.id()));
        }
        assert_eq!(Device::from_id("pixel2"), Some(dev("pixel2")));
        assert_eq!(Device::from_id("brick"), Some(dev("brick")));
        assert_eq!(Device::from_id("Pixel2"), None);
        assert_eq!(Device::from_id("brickpro"), Some(dev("brickpro")));
        assert_eq!(Device::from_id("tg4070"), None);
    }

    /// Each device's facts as the installer had them when each was its own
    /// match arm: its order on the page, its name, its boot label, its test
    /// image's variable, where its card's boot loader starts (its update),
    /// whether its images list closed files, and whether its board is picked
    #[test]
    fn each_devices_facts_are_as_they_were() {
        let rows: Vec<_> = Device::all()
            .map(|d| {
                let s = d.spec();
                (s.id, s.name, s.the, s.boot_label, s.image_var, s.boot_loader_at >> 10, s.closed, !s.boards.is_empty())
            })
            .collect();
        assert_eq!(
            rows,
            [
                ("pixel2", "GKD Pixel 2", "the GKD Pixel 2", "PX2BOOT", "ZYPEROS_IMAGE", 32, false, false),
                ("brick", "TrimUI Brick", "the TrimUI Brick", "BRICKBOOT", "ZYPEROS_BRICK_IMAGE", 128, true, false),
                ("smartpro", "TrimUI Smart Pro", "the TrimUI Smart Pro", "SMARTBOOT", "ZYPEROS_SMARTPRO_IMAGE", 128, true, false),
                ("r36s", "R36S", "the R36S", "R36SBOOT", "ZYPEROS_R36S_IMAGE", 32, false, true),
                ("brickpro", "TrimUI Brick Pro", "the TrimUI Brick Pro", "BRICKBOOT", "ZYPEROS_BRICK_IMAGE", 128, true, false),
                ("g350", "BatleXP G350", "the BatleXP G350", "G350BOOT", "ZYPEROS_G350_IMAGE", 32, false, false),
                ("smartpros", "TrimUI Smart Pro S", "the TrimUI Smart Pro S", "SMARTSBOOT", "ZYPEROS_SMARTPROS_IMAGE", 128, true, false),
                ("rgb20s", "Powkiddy RGB20S", "the Powkiddy RGB20S", "R36SBOOT", "ZYPEROS_R36S_IMAGE", 32, false, false),
                ("rg35xxsp", "Anbernic RG35XX SP", "the Anbernic RG35XX SP", "RG35XXSP", "ZYPEROS_RG35XXSP_IMAGE", 8, false, false),
                ("rg35xxplus", "Anbernic RG35XX Plus", "the Anbernic RG35XX Plus", "RG35XXSP", "ZYPEROS_RG35XXSP_IMAGE", 8, false, false),
            ]
        );
        assert_eq!(dev("r36s").spec().boards, &crate::r36s::BOARDS[..]);
    }

    /// The Brick Pro on the Brick's image, the RGB20S on the R36S's, and the
    /// RG35XX Plus on the RG35XX SP's
    #[test]
    fn the_carried_handhelds_are_on_their_images() {
        let pro = dev("brickpro");
        assert!(pro.carried() && pro.image() == dev("brick"));
        let rgb = dev("rgb20s");
        assert!(rgb.carried() && rgb.image() == dev("r36s"));
        let plus = dev("rg35xxplus");
        assert!(plus.carried() && plus.image() == dev("rg35xxsp"));
        for d in Device::all().filter(|&d| d != pro && d != rgb && d != plus) {
            assert!(!d.carried() && d.image() == d, "{d:?}");
        }
        assert_eq!(system_of("BRICKBOOT"), Some(dev("brick")), "a BRICKBOOT card is the Brick's system");
        assert_eq!(system_of("R36SBOOT"), Some(dev("r36s")), "an R36SBOOT card is the R36S's system");
    }

    /// The plastron flavor that builds handheld `id`'s image
    /// (board/<board>/<flavor>.flavor whose DEVICE is `id`, as plastron's
    /// scripts/flavor.sh finds it): its board's folder, and its Buildroot
    /// config as the build merges it, the defconfig then each fragment
    fn flavor_of(repo: &Path, id: &str) -> (std::path::PathBuf, String) {
        let boards = repo.join("plastron/buildroot/board");
        let mut found = Vec::new();
        for board in fs::read_dir(&boards).unwrap().flatten() {
            for f in fs::read_dir(board.path()).unwrap().flatten() {
                let name = f.file_name().to_string_lossy().to_string();
                if !name.ends_with(".flavor") {
                    continue;
                }
                let text = fs::read_to_string(f.path()).unwrap();
                let get = |key: &str| text.lines().find_map(|l| l.strip_prefix(&format!("{key}="))).unwrap_or("").to_string();
                if get("DEVICE") == id {
                    let mut config = fs::read_to_string(repo.join("plastron/buildroot/configs").join(get("DEFCONFIG"))).unwrap();
                    for fragment in get("FRAGMENTS").split_whitespace() {
                        config += &fs::read_to_string(boards.join(fragment)).unwrap();
                    }
                    found.push((board.path(), config));
                }
            }
        }
        assert_eq!(found.len(), 1, "{id}: the flavors that build it");
        found.pop().unwrap()
    }

    /// Where a board's card has its boot loader: the u-boot partition's
    /// offset in its genimage.cfg, in bytes
    fn boot_loader_offset(genimage: &str) -> Option<u64> {
        let block = &genimage[genimage.find("partition u-boot {")?..];
        let block = &block[..block.find('}')?];
        let offset = block.lines().find_map(|l| l.trim().strip_prefix("offset = "))?;
        offset.strip_suffix('K')?.parse::<u64>().ok().map(|k| k * 1024)
    }

    /// Whether a Buildroot config builds one of plastron's own packages that
    /// writes a list of the image's closed files in /usr/share/zyperos/closed
    /// (as pvr-ge8300 and xr829-firmware do from board/brick's
    /// closed-files.txt), the lists closed.rs reads out of the image
    fn lists_closed_files(repo: &Path, config: &str) -> bool {
        let packages = repo.join("plastron/buildroot/package");
        fs::read_dir(&packages).unwrap().flatten().any(|p| {
            let name = p.file_name().to_string_lossy().to_string();
            let symbol = format!("BR2_PACKAGE_{}", name.to_uppercase().replace('-', "_"));
            // The last word on it wins, as kconfig merges them
            let on = config.lines().fold(false, |on, l| {
                if l.trim() == format!("{symbol}=y") {
                    true
                } else if l.trim() == format!("# {symbol} is not set") {
                    false
                } else {
                    on
                }
            });
            on && fs::read_to_string(p.path().join(format!("{name}.mk")))
                .is_ok_and(|mk| mk.contains("usr/share/zyperos/closed/"))
        })
    }

    /// Each row says what ZyperOS says of the handheld: its name and boot
    /// label as its profile has them (src/device/<id>_profile.c), its boot
    /// loader where its image's card layout has it (plastron's genimage.cfg),
    /// closed files where its image's build lists them, ports where its build
    /// runs them (config/device/<id>.mk), and no two rows with the same id,
    /// label or variable
    #[test]
    fn each_device_is_as_its_profile_and_build_say() {
        let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
        let field = |text: &str, name: &str| -> Option<String> {
            text.lines().find_map(|l| {
                let rest = l.trim().strip_prefix(&format!(".{name} = \""))?;
                Some(rest[..rest.find('"')?].to_string())
            })
        };
        let handhelds = fs::read_to_string(repo.join("config/handhelds")).unwrap();
        // Every handheld's screen, as its profile's panel is held
        for id in handhelds.lines().filter(|l| !l.trim().is_empty() && !l.starts_with('#')).filter_map(|l| l.split_whitespace().next()) {
            let profile = fs::read_to_string(repo.join(format!("src/device/{id}_profile.c"))).unwrap();
            let num = |k: &str| -> u32 {
                let at = profile.find(&format!(".{k} = ")).unwrap_or_else(|| panic!("{id}: no {k}")) + k.len() + 4;
                profile[at..].chars().take_while(|c| c.is_ascii_digit()).collect::<String>().parse().unwrap()
            };
            let (w, h) = (num("panel_w"), num("panel_h"));
            let turned = matches!(num("turn"), 90 | 270);
            assert_eq!(screen(id), Some(if turned { (h, w) } else { (w, h) }), "{id}'s screen");
        }
        for d in Device::all() {
            let s = d.spec();
            assert!(!s.id.is_empty() && s.id.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit()), "{}", s.id);
            let profile = fs::read_to_string(repo.join(format!("src/device/{}_profile.c", s.id)))
                .unwrap_or_else(|e| panic!("{}'s profile: {e}", s.id));
            assert_eq!(field(&profile, "name").as_deref(), Some(s.name), "{}'s name", s.id);
            assert_eq!(field(&profile, "boot_label").as_deref(), Some(s.boot_label), "{}'s boot label", s.id);
            assert_eq!(s.the, format!("the {}", s.name));
            // Carried where config/handhelds says so ("id image"), and then
            // its image's handheld's build, boot label and image file
            let line = handhelds.lines().find(|l| l.split_whitespace().next() == Some(s.id));
            let carrier = line.and_then(|l| l.split_whitespace().nth(1)).unwrap_or("");
            assert_eq!(s.carried_by, carrier, "{}: config/handhelds' line {line:?}", s.id);
            let i = d.image().spec();
            assert!(!d.carried() || (s.boot_label == i.boot_label && s.image_var == i.image_var), "{}", s.id);
            let build = fs::read_to_string(repo.join(format!("config/device/{}.mk", i.id)))
                .unwrap_or_else(|e| panic!("{}'s build: {e}", s.id));
            // Its image's card layout and build: plastron's flavor for that
            // handheld
            let (board, config) = flavor_of(&repo, i.id);
            let genimage = fs::read_to_string(board.join("genimage.cfg")).unwrap();
            assert_eq!(Some(s.boot_loader_at), boot_loader_offset(&genimage), "{}: {}", s.id, board.display());
            assert_eq!(s.closed, lists_closed_files(&repo, &config), "{}: its image's build's closed-file lists", s.id);
            // The payload needs the ports helpers for either supported route.
            // Only an ungated installer route offers offline provisioning.
            let helpers = build.lines().find_map(|l| l.strip_prefix("ZYDEV_HELPERS = ")).unwrap_or("");
            assert_eq!(s.ports || s.ports_runtime_gated, helpers.split_whitespace().any(|h| h == "ports"), "{}: ZYDEV_HELPERS {helpers}", s.id);
            assert_eq!(s.ports_runtime_gated, d.image().id() == "rg35xxsp", "{}: runtime-gated ports", s.id);
            assert!(!(s.ports && s.ports_runtime_gated), "{}: contradictory provisioning", s.id);
            assert_eq!(s.ports, s.offers_offline_portmaster(), "{}: installer/UI contract", s.id);
            assert_eq!(system_of(s.boot_label), Some(d.image()));
            for o in Device::all().filter(|&o| o != d && !o.carried() && !d.carried()) {
                let t = o.spec();
                assert!(t.boot_label != s.boot_label && t.image_var != s.image_var, "{} and {}", s.id, t.id);
            }
        }
    }

    /// The Android app's copy of the devices (installer-data.json) is this
    /// table's, in its order, with the ones a release carries the image of
    /// (config/devices) marked and the image that carries each, and the
    /// Flash Drive's vendor is this one
    #[test]
    fn the_android_app_has_the_same_devices() {
        let data = installer_data();
        let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
        let released = fs::read_to_string(repo.join("config/devices")).unwrap();
        let released: Vec<&str> =
            released.lines().map(|l| l.split('#').next().unwrap().trim()).filter(|l| !l.is_empty()).collect();
        let rows = data["handhelds"].as_array().expect("handhelds");
        assert_eq!(rows.len(), DEVICES.len());
        for (row, d) in rows.iter().zip(Device::all()) {
            let s = d.spec();
            assert_eq!(row["id"], s.id);
            assert_eq!(row["name"], s.name, "{}", s.id);
            assert_eq!(row["boot_label"], s.boot_label, "{}", s.id);
            assert_eq!(row["closed"], s.closed, "{}", s.id);
            assert_eq!(row["ports"], s.offers_offline_portmaster(), "{}", s.id);
            assert_eq!(row["update_skip"], s.boot_loader_at, "{}", s.id);
            assert_eq!(row["boards"], !s.boards.is_empty(), "{}", s.id);
            assert_eq!(row["carried_by"], s.carried_by, "{}", s.id);
            assert_eq!(row["board"], serde_json::json!(crate::carried::board_of(d).map(|b| b.id)), "{}", s.id);
            assert_eq!(row["released"], released.contains(&d.image().id()), "{}", s.id);
        }
        assert_eq!(data["flash_drive_vendor"], FLASH_DRIVE_VENDOR);
    }

    /// The page's copy of the devices (app.js's DEVICES, which it draws its
    /// device buttons and names from) is this table's, and the line under a
    /// name is the page's own: the Brick Pro's says the TG4040, as TrimUI's
    /// TG4070 (the Brick Pro U) is another chip in the same body
    #[test]
    fn the_page_has_the_same_devices() {
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* devices */").expect("app.js's DEVICES") + "/* devices */".len();
        let end = js.find("/* /devices */").expect("its end");
        let page: serde_json::Value = serde_json::from_str(&js[start..end]).unwrap();
        let want: Vec<serde_json::Value> = Device::all()
            .map(|d| {
                let s = d.spec();
                let note = if s.id == "brickpro" { "TG4040 only" } else { "" };
                serde_json::json!({ "id": s.id, "name": s.name, "the": s.the, "boards": !s.boards.is_empty(),
                "panels": s.panels.is_some(), "ports": s.offers_offline_portmaster(), "closed": s.closed, "image": d.image().id(),
                "note": note })
            })
            .collect();
        assert_eq!(page, serde_json::Value::from(want), "app.js's DEVICES is not cards.rs's DEVICES");
    }

    /// diskutil's two plists for one whole disk, as XML
    #[cfg(target_os = "macos")]
    fn dict(xml: &str) -> plist::Dictionary {
        plist::Value::from_reader_xml(xml.as_bytes()).unwrap().into_dictionary().unwrap()
    }

    /// A handheld's Flash Drive on a Mac: a whole disk whose ZYPEROS is the
    /// disk itself, with no Partitions and its volume on the disk's own
    /// entry, as diskutil lists such a disk (captured 2026-12-09 from an
    /// exFAT image made with no partition table, disk13). Its medium is named
    /// "<vendor> <product> Media" from the drive's inquiry
    /// (IOBlockStorageDriver::acceptNewMedia); the image's was "Apple
    /// read/write Media", a USB drive's bus and kind are a USB drive's.
    #[cfg(target_os = "macos")]
    #[test]
    fn a_list_without_the_systems_disk_is_not_whole() {
        let list = |ids: &[&str]| plist::Value::from_reader_xml(format!(
            r#"<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>AllDisksAndPartitions</key><array>{}</array></dict></plist>"#,
            ids.iter().map(|i| format!("<dict><key>DeviceIdentifier</key><string>{i}</string></dict>")).collect::<String>()).as_bytes()).unwrap();
        let system = ["disk3".to_string(), "disk0".to_string()];
        assert!(system::whole_list(&list(&["disk0", "disk3", "disk4"]), &system));
        assert!(!system::whole_list(&list(&[]), &system) && !system::whole_list(&list(&["disk4"]), &system));
        assert!(!system::whole_list(&list(&["disk0"]), &[]), "the system's disk not known");
    }

    /// The card in a reader (ZYPEROS_COUNT_CARD=/Volumes/ZYPEROS), read only
    #[test]
    #[ignore]
    fn counts_a_real_card() {
        let Ok(at) = std::env::var("ZYPEROS_COUNT_CARD") else { return };
        for _ in 0..3 {
            let t = std::time::Instant::now();
            println!("{} games in {:?}", crate::cardgames::count(Path::new(&at)), t.elapsed());
        }
        println!("{} listed", crate::cardgames::list(Path::new(&at)).len());
    }

    #[cfg(target_os = "macos")]
    #[test]
    fn knows_a_flash_drive_diskutil() {
        let disk = dict(r#"<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>
            <key>Content</key><string></string><key>DeviceIdentifier</key><string>disk13</string>
            <key>MountPoint</key><string>/Volumes/ZYPEROS</string><key>OSInternal</key><false/>
            <key>Size</key><integer>59861106688</integer><key>VolumeName</key><string>ZYPEROS</string>
            </dict></plist>"#);
        let info = |name: &str| {
            dict(&format!(r#"<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>
                <key>BusProtocol</key><string>USB</string><key>Content</key><string></string>
                <key>DeviceIdentifier</key><string>disk13</string><key>FilesystemType</key><string>exfat</string>
                <key>IORegistryEntryName</key><string>{name}</string><key>MediaName</key><string>{name}</string>
                <key>MountPoint</key><string>/Volumes/ZYPEROS</string><key>RemovableMedia</key><true/>
                <key>TotalSize</key><integer>59861106688</integer><key>VirtualOrPhysical</key><string>Physical</string>
                <key>VolumeName</key><string>ZYPEROS</string><key>WholeDisk</key><true/>
                <key>WritableMedia</key><true/></dict></plist>"#))
        };
        let flash = system::card_of(&disk, &info("ZyperOS Games partition Media")).unwrap();
        assert!(flash.flash_drive, "{flash:?}");
        // Its volume, for the handheld's note on it (drive.rs)
        assert_eq!((flash.name.as_str(), flash.device, flash.volume.as_deref()), ("ZYPEROS", None, Some("/Volumes/ZYPEROS")));
        assert_eq!(writable_in(&[flash], "disk13", 59861106688, ""), Err(flash_drive_refused()));
        // A handheld from before, whose drive said it was the card
        assert!(system::card_of(&disk, &info("ZyperOS R36S card Media")).unwrap().flash_drive);
        // The second card's drive, from a handheld with a second card slot
        let second = system::card_of(&disk, &info(&format!("ZyperOS {SECOND_CARD_PRODUCT} Media"))).unwrap();
        assert!(second.flash_drive, "the second card's drive taken for a card: {second:?}");
        assert_eq!(writable_in(&[second], "disk13", 59861106688, ""), Err(flash_drive_refused()));
        // The same disk from another drive: a flash drive formatted with no
        // partition table, which the installer may erase
        let stick = system::card_of(&disk, &info("SanDisk Cruzer Blade Media")).unwrap();
        assert!(!stick.flash_drive);
        assert_eq!(writable_in(&[stick], "disk13", 59861106688, ""), Ok(()));
        assert!(system::flash_drive_media("ZyperOS Games partition Media"));
        assert!(!system::flash_drive_media("ZyperOSX Media") && !system::flash_drive_media("Generic ZyperOS Media"));
    }

    #[cfg(target_os = "macos")]
    #[test]
    fn names_the_whole_disk() {
        assert_eq!(system::whole("disk0s2"), "disk0");
        assert_eq!(system::whole("disk28"), "disk28");
        assert_eq!(system::whole("disk3s1s1"), "disk3");
        assert_eq!(system::whole(""), "");
    }
}
