// Putting ZyperOS on a card: the steps between the button and the writer.
// Both devices' ZyperOS is a card image, written whole for a fresh install or
// its system part for an update (writer.rs).
//
// On macOS and Windows the card is opened here (device.rs). On Linux the
// window isn't root, so the same work runs in a helper the installer starts
// through pkexec: this program again, with `--write` and no window, printing
// its progress a line at a time for the window to read.

use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};

use crate::writer::Progress;

#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Action {
    /// The system part: from the card's boot loader through its root, where
    /// the image's handheld has them (update_skip)
    Update,
    /// A fresh install: the image says which table it has
    Fresh,
}

impl Action {
    pub fn parse(s: &str) -> Option<Action> {
        match s {
            "update" => Some(Action::Update),
            "fresh" => Some(Action::Fresh),
            _ => None,
        }
    }
    #[cfg_attr(not(target_os = "linux"), allow(dead_code))]
    fn word(self) -> &'static str {
        match self {
            Action::Update => "update",
            Action::Fresh => "fresh",
        }
    }
}

/// The partition an update ends with, the root: what follows it stays (the
/// Brick's layout's state partition, and every card's games partition)
const ROOT: usize = 2;

/// Where an update of a card for the image at `source` starts: its handheld's
/// boot loader (cards::Spec's boot_loader_at), the table before it being the
/// card's own, which stays. From the image itself, which says whose it is by
/// its boot partition's label, never the caller's word: the helper runs this
/// as root.
fn update_skip(source: &Path) -> Result<u64, String> {
    let device = crate::image::device_of(source).map_err(|e| format!("Reading the image: {e}"))?;
    let device = device.ok_or("This image isn't ZyperOS for a handheld this installer knows. Nothing was written.")?;
    Ok(device.spec().boot_loader_at)
}

/// The image's boot partition as it goes on the card: where it starts, and
/// its bytes with what the write puts in it
type BootOver = (u64, std::sync::Arc<Vec<u8>>);

/// The write itself, with the card opened here. What the helper runs, and
/// what macOS and Windows run in the window's process. `source` is the card
/// image; `card_bytes` the card's size, which a GPT is fitted to; `card_key`
/// which card the player chose (cards::Card's key); `closed`
/// the closed files the image's own lists name (closed.rs), fetched and
/// checked already, which go into the image's boot partition on its way to
/// the card (none for an image that needs none, the Pixel 2's and the
/// R36S's); `pico8` the player's PICO-8 zip, for a card that never started,
/// whose PICO-8 rides along in the same boot partition (pico8.rs); `board`
/// the R36S's board, whose lines (its panel or clone board, and a handheld
/// it names) go in that partition's r36s-boot.txt (r36s.rs), or the panel
/// of a handheld whose panel is picked, for its own boot file (panels.rs;
/// None for every other device, and for a card left to its own default); `handheld`
/// a handheld the image carries (the Brick Pro on the Brick's, the RGB20S on
/// the R36S's), named in that partition's brick-boot.txt or given its board's
/// lines in its r36s-boot.txt (carried.rs; None for every other); `home_off`
/// the systems an erase leaves
/// off the home, which go in that partition's zyperos-home.txt (home.rs;
/// none for every system on, and never for an update).
#[allow(clippy::too_many_arguments)]
pub fn write_here(
    card_id: &str,
    action: Action,
    source: &Path,
    card_bytes: u64,
    card_key: &str,
    closed: &crate::closed::Fetched,
    pico8: Option<&Path>,
    board: Option<&str>,
    handheld: Option<&str>,
    home_off: &[String],
    progress: &mut dyn FnMut(Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    write_on(&Reader, card_id, action, source, card_bytes, card_key, closed, pico8, board, handheld, home_off, progress, cancel)
}

/// How the write reaches the card: this computer's own disks (Reader), or a
/// test's, which can change the card at any step
trait Reach {
    type Card: crate::writer::Card;
    fn writable(&self, id: &str, size: u64, key: &str) -> Result<(), String>;
    fn open(&self, id: &str) -> Result<Self::Card, String>;
    /// The card open is still the card chosen: by the system's list, and by
    /// the card's own table and volumes, read through it
    fn still(&self, card: &mut Self::Card, id: &str, size: u64, key: &str) -> Result<(), String>;
    fn close(&self, card: Self::Card, id: &str);
}

struct Reader;

impl Reach for Reader {
    type Card = crate::device::DeviceCard;
    fn writable(&self, id: &str, size: u64, key: &str) -> Result<(), String> {
        crate::cards::writable(id, size, key)
    }
    fn open(&self, id: &str) -> Result<Self::Card, String> {
        crate::device::open(id)
    }
    fn still(&self, card: &mut Self::Card, id: &str, size: u64, key: &str) -> Result<(), String> {
        crate::cards::still(id, size, key)?;
        crate::cards::still_on(card, size, key)
    }
    fn close(&self, card: Self::Card, id: &str) {
        crate::device::close(card, id)
    }
}

/// write_here, on the card `reach` opens
#[allow(clippy::too_many_arguments)]
fn write_on<R: Reach>(
    reach: &R,
    card_id: &str,
    action: Action,
    source: &Path,
    card_bytes: u64,
    card_key: &str,
    closed: &crate::closed::Fetched,
    pico8: Option<&Path>,
    board: Option<&str>,
    handheld: Option<&str>,
    home_off: &[String],
    progress: &mut dyn FnMut(Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    let cancelled = || cancel.load(Ordering::Relaxed);
    reach.writable(card_id, card_bytes, card_key)?;
    let len = crate::image::size(source).map_err(|e| format!("Reading the image: {e}"))?;
    let plain = || crate::image::open(source);
    // Checked again here, which is root on Linux: exactly these bytes go on
    // the card
    let checked = crate::closed::load_checked(&closed.list, &closed.files)?;
    let p8 = pico8.map(crate::pico8::load).transpose()?;
    // An erase only: an update keeps the started card's own home
    let home = match action {
        Action::Fresh => crate::home::text(home_off)?,
        _ => None,
    };
    let mut folders: Vec<(&str, &crate::closed::Files)> = Vec::new();
    if !checked.is_empty() {
        folders.push((crate::closed::FOLDER, &checked));
    }
    if let Some(p) = &p8 {
        folders.push((crate::pico8::FOLDER, &p.files));
    }
    // An update with no board or panel picked keeps the card's own: the
    // card is opened first and its boot file read on it (cardfile.rs), and
    // the boot partition is made with that panel's line, or the R36S's board
    // lines the card has (r36s.rs, keep_into_boot)
    let keep = board == Some(crate::cards::KEEP);
    if keep && action != Action::Update {
        return Err("Only an update keeps the card's board. Nothing was written.".into());
    }
    // `board` the page's pick, `kept` the card's own r36s-boot.txt to keep
    let mut build = |board: Option<&str>, kept: Option<&str>| -> Result<Option<BootOver>, String> {
        Ok(if folders.is_empty() && board.is_none() && kept.is_none() && handheld.is_none() && home.is_none() {
            None
        } else {
            if p8.is_some() {
                progress(Progress::Pico8 { done: 0, total: 2 });
            }
            let (at, mut boot) = crate::closed::boot_of(&plain)?;
            if !folders.is_empty() {
                boot = crate::closed::into_boot(boot, &folders)?;
            }
            if p8.is_some() {
                progress(Progress::Pico8 { done: 2, total: 2 });
            }
            // The R36S's board's lines in its r36s-boot.txt, or a handheld's
            // panel in its own boot file (panels.rs), read back from the FAT
            // before the card is opened; the writer then compares the card with
            // these bytes, as with every other
            if let Some(board) = board {
                boot = match crate::panels::find(board) {
                    Some(_) => crate::panels::into_boot(boot, board)?,
                    None => crate::r36s::into_boot(boot, board)?,
                };
            }
            if let Some(card) = kept {
                boot = crate::r36s::keep_into_boot(boot, card)?;
            }
            // The handheld the image carries, named in its brick-boot.txt, or
            // its board's lines in r36s-boot.txt (carried.rs), read back the same
            // way: refused for an image from before it
            if let Some(d) = handheld.and_then(crate::cards::Device::from_id) {
                boot = crate::carried::into_card(boot, d)?;
            }
            // The home's systems, read back the same way
            if let Some(home) = &home {
                boot = crate::home::into_boot(boot, home)?;
            }
            Some((at, std::sync::Arc::new(boot)))
        })
    };
    // An update's start, from the image, before the card is opened
    let skip = match action {
        Action::Update => Some(update_skip(source)?),
        Action::Fresh => None,
    };
    let (over, mut card) = if keep {
        let device = crate::image::device_of(source)
            .ok()
            .flatten()
            .filter(|d| d.spec().panels.is_some() || !d.spec().boards.is_empty())
            .ok_or("This image's handheld has no board to keep. Nothing was written.")?;
        let mut card = reach.open(card_id)?;
        let over = match device.spec().panels {
            Some(panels) => crate::panels::on_device(&mut card, panels)
                .and_then(|row| build(row.filter(|r| r.panel.is_some()).map(|r| r.id), None)),
            None => crate::cardfile::on_device(&mut card, crate::r36s::BOOT_TXT)
                .and_then(|text| build(None, text.as_deref())),
        };
        match over {
            Ok(over) => (over, card),
            Err(e) => {
                reach.close(card, card_id);
                return Err(e);
            }
        }
    } else {
        let over = build(board, None)?;
        let mut card = reach.open(card_id)?;
        // An update for the image's own handheld of a card whose
        // brick-boot.txt names one the image carries (a Brick Pro's card
        // chosen as a Brick's, where this computer didn't mount its boot
        // partition for the page to read it): refused, read in place on the
        // card, as the update would write the image's boot partition without
        // the line and the handheld would start as the other
        if action == Action::Update && handheld.is_none() {
            let named = match crate::image::device_of(source) {
                Ok(Some(system)) => crate::carried::on_device(&mut card, system),
                _ => Ok(None),
            };
            match named {
                Ok(None) => {}
                Ok(Some(d)) => {
                    reach.close(card, card_id);
                    return Err(format!("This card is for {}: go back to Handheld to choose it. Nothing was written.", d.spec().the));
                }
                Err(e) => {
                    reach.close(card, card_id);
                    return Err(e);
                }
            }
        }
        (over, card)
    };
    // The disk now open is the card chosen, not one put in its reader while
    // the system asked for the password
    if let Err(e) = reach.still(&mut card, card_id, card_bytes, card_key) {
        reach.close(card, card_id);
        return Err(e);
    }
    // Cancel pressed while the system asked for the password: the card is
    // left as it was, before its table is cleared
    if cancelled() {
        reach.close(card, card_id);
        return Err("cancelled".into());
    }
    let open = || -> std::io::Result<Box<dyn std::io::Read + Send>> {
        let image = crate::image::open(source)?;
        Ok(match &over {
            Some((at, boot)) => Box::new(crate::closed::Overlay::new(image, *at, boot.clone())),
            None => image,
        })
    };
    let result = match skip {
        Some(skip) => crate::writer::update(&mut card, &open, len, skip, ROOT, progress, &cancelled).map(|_| ()),
        None => crate::writer::fresh(&mut card, &open, len, card_bytes, progress, &cancelled),
    };
    reach.close(card, card_id);
    result
}

/// The write, wherever it has to run: here, or on Linux in the helper.
#[allow(clippy::too_many_arguments)]
pub fn run(
    card_id: &str,
    action: Action,
    source: &Path,
    card_bytes: u64,
    card_key: &str,
    closed: &crate::closed::Fetched,
    pico8: Option<&Path>,
    board: Option<&str>,
    handheld: Option<&str>,
    home_off: &[String],
    progress: &mut dyn FnMut(Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    #[cfg(target_os = "linux")]
    return run_helper(card_id, action, source, card_bytes, card_key, closed, pico8, board, handheld, home_off, progress, cancel);
    #[cfg(not(target_os = "linux"))]
    return write_here(card_id, action, source, card_bytes, card_key, closed, pico8, board, handheld, home_off, progress, cancel);
}

/// No key, in the helper's arguments (a blank card); no PICO-8 zip; no board; no carried handheld;
/// and no system off the home
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_KEY: &str = "-";
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_PICO8: &str = "-";
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_BOARD: &str = "-";
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_HANDHELD: &str = "-";
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_HOME: &str = "-";

/// The systems off the home as the helper's argument: their tags with
/// commas, or NO_HOME; and back
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn home_arg(off: &[String]) -> String {
    if off.is_empty() { NO_HOME.to_string() } else { off.join(",") }
}
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn home_from_arg(arg: &str) -> Vec<String> {
    if arg == NO_HOME { Vec::new() } else { arg.split(',').map(str::to_string).collect() }
}

/// The helper's stdin while it runs (Linux): Cancel closes it, and the
/// helper stops (stop_on), as a window may not end a process that runs as
/// root
#[cfg(target_os = "linux")]
static HELPER_STDIN: std::sync::Mutex<Option<std::process::ChildStdin>> = std::sync::Mutex::new(None);

/// Cancel, for the helper's write on Linux: its stdin closed. Nothing on
/// other systems, where the write runs in this process and hears the cancel
/// flag itself
pub fn stop_helper() {
    #[cfg(target_os = "linux")]
    drop(HELPER_STDIN.lock().unwrap().take());
}

/// The helper's stdin, kept for Cancel, which closes it (stop_helper), also
/// while the password is asked: the helper then stops before it changes the
/// card, and says "cancelled". Closed at once when Cancel came first
#[cfg(target_os = "linux")]
fn hear_cancel(stdin: Option<std::process::ChildStdin>, cancel: &AtomicBool) {
    *HELPER_STDIN.lock().unwrap() = stdin;
    if cancel.load(Ordering::Relaxed) {
        stop_helper();
    }
}

/// Linux: pkexec runs this program again as root with `--write`, which asks
/// for the password through the desktop's own prompt.
#[cfg(target_os = "linux")]
#[allow(clippy::too_many_arguments)]
fn run_helper(
    card_id: &str,
    action: Action,
    source: &Path,
    card_bytes: u64,
    card_key: &str,
    closed: &crate::closed::Fetched,
    pico8: Option<&Path>,
    board: Option<&str>,
    handheld: Option<&str>,
    home_off: &[String],
    progress: &mut dyn FnMut(Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    use std::io::{BufRead, BufReader};
    use std::process::{Command, Stdio};
    let me = std::env::current_exe().map_err(|e| format!("Finding the installer: {e}"))?;
    let mut child = Command::new("pkexec")
        .arg(&me)
        .args(["--write", action.word(), card_id])
        .arg(source)
        .arg(card_bytes.to_string())
        .arg(if card_key.is_empty() { NO_KEY } else { card_key })
        .arg(pico8.map_or_else(|| std::ffi::OsString::from(NO_PICO8), |p| p.as_os_str().to_owned()))
        .arg(board.unwrap_or(NO_BOARD))
        .arg(handheld.unwrap_or(NO_HANDHELD))
        .arg(home_arg(home_off))
        .args(&closed.files)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("Couldn't run pkexec, which asks for the password: {e}"))?;
    let out = child.stdout.take().expect("piped");
    hear_cancel(child.stdin.take(), cancel);
    let mut last = None;
    for line in BufReader::new(out).lines().map_while(Result::ok) {
        match parse_line(&line) {
            Some(Line::Progress(p)) => progress(p),
            Some(Line::Done(r)) => last = Some(r),
            None => {}
        }
    }
    stop_helper();
    let status = child.wait().map_err(|e| format!("The helper: {e}"))?;
    match (last, status.code()) {
        (Some(r), _) => r,
        // pkexec's own: 126 the password was dismissed, 127 not authorized
        (None, Some(126)) | (None, Some(127)) => {
            Err("The card wasn't opened: the password was cancelled or not accepted.".into())
        }
        (None, _) => Err("The helper stopped without saying why.".into()),
    }
}

/// The helper's stop: a line from the window on its stdin, or its end (the
/// window gone) or a failed read, sets `flag`, which the write asks before it
/// changes the card and between its steps
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn stop_on(mut from: impl std::io::BufRead, flag: &AtomicBool) {
    let _ = from.read_line(&mut String::new());
    flag.store(true, Ordering::Relaxed);
}

#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
/// The helper's lines: `reading DONE TOTAL` while it reads the image's lists
/// of its closed files, `pico8 DONE TOTAL` while PICO-8 goes into the
/// image's boot partition, `writing DONE TOTAL`, `checking DONE TOTAL`, then
/// `ok` or `error MESSAGE`.
enum Line {
    Progress(Progress),
    Done(Result<(), String>),
}

#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn parse_line(line: &str) -> Option<Line> {
    let mut f = line.splitn(3, ' ');
    let word = f.next()?;
    let num = |s: Option<&str>| s.and_then(|x| x.parse::<u64>().ok());
    match word {
        "writing" | "checking" | "pico8" | "reading" => {
            let (done, total) = (num(f.next())?, num(f.next())?);
            Some(Line::Progress(match word {
                "writing" => Progress::Writing { done, total },
                "checking" => Progress::Checking { done, total },
                "reading" => Progress::Reading { done, total },
                _ => Progress::Pico8 { done, total },
            }))
        }
        "ok" => Some(Line::Done(Ok(()))),
        "error" => Some(Line::Done(Err(line["error ".len().min(line.len())..].to_string()))),
        _ => None,
    }
}

/// The helper: `--write update|fresh CARD SOURCE CARD_BYTES
/// PICO8 BOARD HANDHELD HOME [CLOSED...]`, run as root on Linux; PICO8 the
/// player's PICO-8 zip for a card that never started, or `-`, BOARD the
/// R36S's board whose lines go in its r36s-boot.txt (r36s::writes) or a
/// handheld's panel for its own boot file (panels::writes), or `-`,
/// HANDHELD a handheld the image carries, for its brick-boot.txt
/// (carried.rs), or `-`, HOME the tags of the
/// systems an erase leaves off the home, with commas (home.rs), or `-`, and
/// CLOSED the closed files the window fetched and checked. It reads the
/// image's lists of them itself, and checks each against them again.
/// Prints progress at most every few hundred milliseconds.
pub fn helper(args: &[String]) -> i32 {
    let usage = "usage: zyperos-installer --write update|fresh CARD SOURCE CARD_BYTES KEY|- PICO8|- BOARD|- HANDHELD|- HOME|- [CLOSED...]";
    let (Some(action), Some(card), Some(source), Some(card_bytes), Some(key), Some(pico8), Some(board), Some(handheld), Some(home)) = (
        args.first().and_then(|a| Action::parse(a)),
        args.get(1),
        args.get(2).map(PathBuf::from),
        args.get(3).and_then(|n| n.parse::<u64>().ok()),
        args.get(4).map(String::as_str),
        args.get(5),
        args.get(6).map(String::as_str),
        args.get(7).map(String::as_str),
        args.get(8).map(|a| home_from_arg(a)),
    ) else {
        eprintln!("{usage}");
        return 2;
    };
    let key = if key == NO_KEY { "" } else { key };
    let pico8 = (pico8 != NO_PICO8).then(|| PathBuf::from(pico8));
    let board = (board != NO_BOARD).then_some(board);
    if board.is_some_and(|b| !crate::r36s::writes(b) && !crate::panels::writes(b) && b != crate::cards::KEEP) {
        eprintln!("{usage}");
        return 2;
    }
    let handheld = (handheld != NO_HANDHELD).then_some(handheld);
    if handheld.is_some_and(|h| !crate::cards::Device::from_id(h).is_some_and(crate::cards::Device::carried)) {
        eprintln!("{usage}");
        return 2;
    }
    let files: Vec<PathBuf> = args.iter().skip(9).map(PathBuf::from).collect();
    let mut last = std::time::Instant::now();
    let mut last_word = "";
    let mut progress = |p: Progress| {
        let (word, done, total) = match p {
            // The window downloads, and checks a local image, before the
            // helper starts, and copies PICO-8 and PortMaster's file to a
            // started card itself
            Progress::Downloading { .. }
            | Progress::Verifying { .. }
            | Progress::Fetching { .. }
            | Progress::Pico8Check { .. }
            | Progress::PortMaster { .. }
            | Progress::PortMasterCopy { .. }
            | Progress::PortMasterCheck { .. } => return,
            Progress::Reading { done, total } => ("reading", done, total),
            Progress::Pico8 { done, total } => ("pico8", done, total),
            Progress::Writing { done, total } => ("writing", done, total),
            Progress::Checking { done, total } => ("checking", done, total),
        };
        if word != last_word || done == total || last.elapsed().as_millis() >= 200 {
            println!("{word} {done} {total}");
            last = std::time::Instant::now();
            last_word = word;
        }
    };
    // The window's Cancel: its stdin closed (stop_helper)
    let stop = std::sync::Arc::new(AtomicBool::new(false));
    {
        let stop = stop.clone();
        std::thread::spawn(move || stop_on(std::io::stdin().lock(), &stop));
    }
    // The list from the image itself, never the window's word: the files the
    // window gives are each checked against it
    let closed = needed_by(&source, &mut |done, total| progress(Progress::Reading { done, total }), &|| stop.load(Ordering::Relaxed))
        .map(|list| crate::closed::Fetched { list, files });
    match closed.and_then(|closed| {
        write_here(card, action, &source, card_bytes, key, &closed, pico8.as_deref(), board, handheld, &home, &mut progress, &stop)
    }) {
        Ok(()) => {
            println!("ok");
            0
        }
        Err(e) => {
            println!("error {e}");
            1
        }
    }
}

/// The closed files the image at `source` needs (closed.rs): its own lists,
/// for an image of a device whose images list them (cards::Spec's closed);
/// nothing for any other
fn needed_by(source: &Path, progress: &mut dyn FnMut(u64, u64), cancelled: &dyn Fn() -> bool) -> Result<Vec<crate::closed::ClosedFile>, String> {
    let device = crate::image::device_of(source).map_err(|e| format!("Reading the image: {e}"))?;
    if !device.is_some_and(|d| d.spec().closed) {
        return Ok(Vec::new());
    }
    crate::closed::of_image(&|| crate::image::open(source), progress, cancelled)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_the_helpers_lines() {
        assert!(matches!(parse_line("writing 10 20"), Some(Line::Progress(Progress::Writing { done: 10, total: 20 }))));
        assert!(matches!(parse_line("checking 20 20"), Some(Line::Progress(Progress::Checking { done: 20, total: 20 }))));
        assert!(matches!(parse_line("pico8 0 2"), Some(Line::Progress(Progress::Pico8 { done: 0, total: 2 }))));
        assert!(matches!(parse_line("ok"), Some(Line::Done(Ok(())))));
        match parse_line("error This card's partitions aren't where") {
            Some(Line::Done(Err(e))) => assert_eq!(e, "This card's partitions aren't where"),
            _ => panic!(),
        }
        assert!(parse_line("something else").is_none());
        assert_eq!(Action::parse("fresh").map(Action::word), Some("fresh"));
        assert_eq!(Action::parse("update").map(Action::word), Some("update"));
    }

    /// A reader whose card is changed for another at one step of the write
    struct Swapped {
        cards: [Memory; 2],
        there: std::cell::Cell<usize>,
        at: &'static str,
        closed: std::cell::Cell<bool>,
    }

    #[derive(Clone)]
    struct Memory(std::rc::Rc<std::cell::RefCell<std::io::Cursor<Vec<u8>>>>);
    impl std::io::Read for Memory {
        fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> { self.0.borrow_mut().read(b) }
    }
    impl std::io::Write for Memory {
        fn write(&mut self, b: &[u8]) -> std::io::Result<usize> { self.0.borrow_mut().write(b) }
        fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
    }
    impl std::io::Seek for Memory {
        fn seek(&mut self, p: std::io::SeekFrom) -> std::io::Result<u64> { self.0.borrow_mut().seek(p) }
    }
    impl crate::writer::Card for Memory {
        fn sync(&mut self) -> std::io::Result<()> { Ok(()) }
    }

    const CARD: usize = 128 * 512;

    impl Swapped {
        fn swap(&self, step: &str) {
            if self.at == step {
                self.there.set(1);
            }
        }
        fn is(&self, size: u64, key: &str) -> Result<(), String> {
            let now = ["mine", "another"][self.there.get()];
            crate::cards::still_in(Some((CARD as u64, now.to_string())), size, key)
        }
        fn bytes(&self, card: usize) -> Vec<u8> {
            self.cards[card].0.borrow().get_ref().clone()
        }
    }
    impl Reach for Swapped {
        type Card = Memory;
        fn writable(&self, _: &str, size: u64, key: &str) -> Result<(), String> { self.is(size, key) }
        fn open(&self, _: &str) -> Result<Memory, String> {
            self.swap("before the open");
            let card = self.cards[self.there.get()].clone();
            self.swap("after the open");
            Ok(card)
        }
        fn still(&self, _: &mut Memory, _: &str, size: u64, key: &str) -> Result<(), String> { self.is(size, key) }
        fn close(&self, _: Memory, _: &str) { self.closed.set(true) }
    }

    /// The card chosen is in the reader when it is checked, and another when
    /// it is opened (the password prompt was up) or right after: neither is
    /// written, as an erase would have
    #[test]
    fn a_card_changed_after_the_check_is_not_written() {
        let mut image = vec![7u8; 64 * 512];
        image[..34 * 512].fill(0);
        image[446 + 4] = 0x0C;
        image[446 + 8] = 40;
        image[446 + 12] = 24;
        image[510..512].copy_from_slice(&[0x55, 0xAA]);
        let source = std::env::temp_dir().join(format!("zyperos-changed-card-{}", std::process::id()));
        std::fs::write(&source, &image).unwrap();
        let run = |at: &'static str| {
            let reach = Swapped {
                cards: [1u8, 2].map(|b| Memory(std::rc::Rc::new(std::cell::RefCell::new(std::io::Cursor::new(vec![b; CARD]))))),
                there: std::cell::Cell::new(0),
                at,
                closed: std::cell::Cell::new(false),
            };
            let result = write_on(&reach, "disk4", Action::Fresh, &source, CARD as u64, "mine", &Default::default(), None, None,
                                  None, &[], &mut |_| {}, &AtomicBool::new(false));
            assert!(reach.closed.get(), "{at}: the card is let go");
            (result, reach)
        };
        for at in ["before the open", "after the open"] {
            let (result, reach) = run(at);
            assert!(result.unwrap_err().ends_with("Nothing was written."), "{at}");
            assert!(reach.bytes(0) == vec![1; CARD] && reach.bytes(1) == vec![2; CARD], "{at}: a card was written");
        }
        // The same write, with the card left in its reader
        let (result, reach) = run("never");
        std::fs::remove_file(&source).unwrap();
        assert_eq!(result, Ok(()));
        assert!(reach.bytes(0)[..image.len()] == image[..]);
        assert!(reach.bytes(1) == vec![2; CARD]);
    }

    /// The system's list still has the card chosen, but the reader didn't
    /// say it changed, and another card is in it: the card open is read, and
    /// is not written. The card chosen, read the same way, is
    #[test]
    fn a_card_changed_unseen_is_not_written() {
        struct Unseen(Memory);
        impl Reach for Unseen {
            type Card = Memory;
            fn writable(&self, _: &str, _: u64, _: &str) -> Result<(), String> { Ok(()) }
            fn open(&self, _: &str) -> Result<Memory, String> { Ok(self.0.clone()) }
            fn still(&self, card: &mut Memory, _: &str, size: u64, key: &str) -> Result<(), String> {
                crate::cards::still_read(card, crate::cards::Lister::Lsblk, size, key)
            }
            fn close(&self, _: Memory, _: &str) {}
        }
        // A card of one partition, with its table's signature
        let card = |signature: u32| {
            let mut card = vec![0u8; CARD];
            card[440..444].copy_from_slice(&signature.to_le_bytes());
            card[446 + 4] = 0x83;
            card[446 + 8] = 64;
            card[446 + 12] = 32;
            card[510..512].copy_from_slice(&[0x55, 0xAA]);
            Memory(std::rc::Rc::new(std::cell::RefCell::new(std::io::Cursor::new(card))))
        };
        let chosen = format!("{CARD}// {}/a1b2c3d4-01/", 32 * 512);
        let (image, source) = test_image("unseen");
        let write = |reach: &Unseen| write_on(reach, "/dev/sdb", Action::Fresh, &source, CARD as u64, &chosen, &Default::default(),
                                               None, None, None, &[], &mut |_| {}, &AtomicBool::new(false));
        let another = Unseen(card(0x0bad_cafe));
        let before = another.0.0.borrow().get_ref().clone();
        let refused = write(&another);
        assert!(refused.as_ref().unwrap_err().ends_with("Nothing was written."), "{refused:?}");
        assert!(another.0.0.borrow().get_ref() == &before, "another card was written");
        let mine = Unseen(card(0xa1b2_c3d4));
        assert_eq!(write(&mine), Ok(()));
        std::fs::remove_file(&source).unwrap();
        assert!(mine.0.0.borrow().get_ref()[..image.len()] == image[..]);
    }

    /// A small image with one partition, written to a file of its own for the test `name`
    fn test_image(name: &str) -> (Vec<u8>, PathBuf) {
        let mut image = vec![7u8; 64 * 512];
        image[..34 * 512].fill(0);
        image[446 + 4] = 0x0C;
        image[446 + 8] = 40;
        image[446 + 12] = 24;
        image[510..512].copy_from_slice(&[0x55, 0xAA]);
        let source = std::env::temp_dir().join(format!("zyperos-{name}-{}", std::process::id()));
        std::fs::write(&source, &image).unwrap();
        (image, source)
    }

    /// The card chosen, in its reader all along, with Cancel pressed while
    /// the system asked for the password (the open): it is left as it was
    #[test]
    fn cancel_while_the_card_is_opened_writes_nothing() {
        struct CancelAtOpen<'a> {
            card: Memory,
            cancel: &'a AtomicBool,
        }
        impl Reach for CancelAtOpen<'_> {
            type Card = Memory;
            fn writable(&self, _: &str, size: u64, key: &str) -> Result<(), String> {
                crate::cards::still_in(Some((CARD as u64, "mine".into())), size, key)
            }
            fn open(&self, _: &str) -> Result<Memory, String> {
                self.cancel.store(true, Ordering::Relaxed);
                Ok(self.card.clone())
            }
            fn still(&self, _: &mut Memory, _: &str, size: u64, key: &str) -> Result<(), String> { self.writable("", size, key) }
            fn close(&self, _: Memory, _: &str) {}
        }
        let (_, source) = test_image("cancel-at-open");
        let cancel = AtomicBool::new(false);
        let reach = CancelAtOpen { card: Memory(std::rc::Rc::new(std::cell::RefCell::new(std::io::Cursor::new(vec![1u8; CARD])))), cancel: &cancel };
        let result = write_on(&reach, "disk4", Action::Fresh, &source, CARD as u64, "mine", &Default::default(), None, None,
                              None, &[], &mut |_| {}, &cancel);
        std::fs::remove_file(&source).unwrap();
        assert_eq!(result, Err("cancelled".to_string()));
        assert!(reach.card.0.borrow().get_ref() == &vec![1u8; CARD], "the card was written");
    }

    /// Cancel reaches the helper: its stdin is kept, and Cancel closes it,
    /// which ends a program reading it, here cat. Cancel before: closed at once
    #[cfg(target_os = "linux")]
    #[test]
    fn cancel_closes_the_helpers_stdin() {
        use std::process::{Command, Stdio};
        let cat = || Command::new("cat").stdin(Stdio::piped()).stdout(Stdio::null()).spawn().unwrap();
        let mut child = cat();
        hear_cancel(child.stdin.take(), &AtomicBool::new(false));
        assert!(HELPER_STDIN.lock().unwrap().is_some(), "the helper's stdin was not kept");
        stop_helper();
        assert!(HELPER_STDIN.lock().unwrap().is_none(), "Cancel left the helper's stdin open");
        assert!(child.wait().unwrap().success());
        let mut child = cat();
        hear_cancel(child.stdin.take(), &AtomicBool::new(true));
        assert!(HELPER_STDIN.lock().unwrap().is_none(), "Cancel before the helper started left its stdin open");
        assert!(child.wait().unwrap().success());
    }

    /// The card chosen, in its reader all along, but one the list says must
    /// not be written (locked, fixed, a Flash Drive, or with a twin in
    /// another reader): refused before it is opened, and left as it was,
    /// though it is still the card chosen when it is opened
    #[test]
    fn a_card_the_list_refuses_is_not_written() {
        struct Refused(Memory, std::cell::Cell<bool>);
        impl Reach for Refused {
            type Card = Memory;
            fn writable(&self, _: &str, _: u64, _: &str) -> Result<(), String> {
                Err(crate::cards::FIXED_REFUSED.into())
            }
            fn open(&self, _: &str) -> Result<Memory, String> {
                self.1.set(true);
                Ok(self.0.clone())
            }
            fn still(&self, _: &mut Memory, _: &str, size: u64, key: &str) -> Result<(), String> {
                crate::cards::still_in(Some((CARD as u64, "mine".into())), size, key)
            }
            fn close(&self, _: Memory, _: &str) {}
        }
        let (_, source) = test_image("refused");
        let reach = Refused(Memory(std::rc::Rc::new(std::cell::RefCell::new(std::io::Cursor::new(vec![1u8; CARD])))), Default::default());
        let result = write_on(&reach, "disk4", Action::Fresh, &source, CARD as u64, "mine", &Default::default(), None, None,
                              None, &[], &mut |_| {}, &AtomicBool::new(false));
        std::fs::remove_file(&source).unwrap();
        assert_eq!(result, Err(crate::cards::FIXED_REFUSED.to_string()));
        assert!(!reach.1.get(), "the card was opened");
        assert!(reach.0.0.borrow().get_ref() == &vec![1u8; CARD], "the card was written");
    }

    /// What stops the helper's write: the window's stop line on its stdin,
    /// or the end of it, the window gone
    #[test]
    fn the_helper_hears_a_stop() {
        for input in ["stop\n", ""] {
            let flag = AtomicBool::new(false);
            stop_on(std::io::Cursor::new(input), &flag);
            assert!(flag.load(Ordering::Relaxed), "{input:?}");
        }
    }

    /// The Android app's update (installer-data.json) starts where this one
    /// does for each device, and ends with the same partition
    #[test]
    fn the_android_app_updates_the_same_span() {
        let data = crate::cards::installer_data();
        assert_eq!(data["update_through"], ROOT);
        for (row, d) in data["handhelds"].as_array().unwrap().iter().zip(crate::cards::Device::all()) {
            assert_eq!(row["update_skip"], d.image().spec().boot_loader_at, "{}", d.id());
        }
    }

    #[test]
    fn the_homes_systems_go_to_the_helper_and_back() {
        for off in [vec![], vec!["N64".to_string()], vec!["N64".to_string(), "DC".to_string(), "PRT".to_string()]] {
            assert_eq!(home_from_arg(&home_arg(&off)), off);
        }
        assert_eq!(home_arg(&[]), NO_HOME);
    }
}
