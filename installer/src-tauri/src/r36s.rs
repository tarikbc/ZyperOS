// The R36S's board, picked on the page: which panel its card drives, or
// which clone board it is.
//
// R36S units come with different panels, and no firmware found tells which
// one a unit has (ZyperOS's docs/devices/r36s.md, "Picking a panel on the
// card"). The card's boot partition (R36SBOOT) holds an overlay for each
// known panel, overlays/panel-NAME.dtbo, and the line zy_panel=NAME in its
// r36s-boot.txt picks one (plastron's board/r36s/boot-prelude.cmd). With no
// line the card drives panel 4. A clone board, its buttons and power wired
// otherwise, boots the card's clone device tree with its own overlay,
// overlays/clone-ID.dtbo, which the line zy_clone=ID picks. The player picks
// the name printed on the board, under the back cover, as dArkOSen-R36S has
// them pick it, and the installer writes the line for that board into the
// image's boot partition on its way to the card, in memory as the Brick's
// closed files go (closed.rs): no card is mounted. The writer then reads the
// whole card back and compares it, that line included.

use serde::Serialize;
use std::io::{self, Cursor, Read, Seek, SeekFrom, Write};

/// The file the boot script reads, at the boot partition's top
pub const BOOT_TXT: &str = "r36s-boot.txt";

/// The panels the card has an overlay for (plastron's
/// board/r36s/overlays/README says where each comes from): the only values
/// zy_panel= is ever given here. "plus" is the R36S Plus's 720x720 panel,
/// which also tells the system it runs on a Plus (boot-prelude.cmd)
pub const PANELS: [&str; 7] = ["0", "1", "2", "3", "4", "4v22", "plus"];

/// The clone boards the card has an overlay for (plastron's
/// board/r36s/overlays/README, and its scripts/r36s-clone-check.py's
/// BOARDS): the only values zy_clone= is ever given here. None of them is
/// one of PANELS, so a value says which line it goes on.
pub const CLONES: [&str; 8] = ["v1p3a", "v1p8a", "v2p1", "v2p1a", "v3p3", "v3pa", "g80p8", "g80p9"];

/// The card's own panel when r36s-boot.txt names none (boot-prelude.cmd's
/// zy_panel_default): the page's "Not sure", checked against the card's
/// boot script in the tests
#[cfg_attr(not(test), allow(dead_code))]
pub const DEFAULT_PANEL: &str = "4";

#[derive(Serialize, Clone, Copy, Debug, PartialEq)]
pub struct Board {
    /// The page's value for it
    pub id: &'static str,
    /// What the page shows: the name printed on the board
    pub name: &'static str,
    /// Where the page lists it: "common" (first), "other", "clone" for a
    /// clone board, or "panel" for a panel picked by its own name
    pub group: &'static str,
    /// The zy_panel= value it gets, or None for the card's own default,
    /// with nothing written, and for a clone board
    pub panel: Option<&'static str>,
    /// A clone board's zy_clone= value (one of CLONES)
    #[serde(skip_serializing_if = "Option::is_none")]
    pub clone: Option<&'static str>,
    /// A clone board that dArkOSRE's list marks tested with dArkOS, by a
    /// tester of its own: its stock tree, which the overlay is made from,
    /// runs on that board
    #[serde(skip_serializing_if = "is_false")]
    pub tested: bool,
}

fn is_false(b: &bool) -> bool {
    !*b
}

const fn board(id: &'static str, name: &'static str, group: &'static str, panel: &'static str) -> Board {
    Board { id, name, group, panel: Some(panel), clone: None, tested: false }
}

const fn clone(id: &'static str, name: &'static str, tested: bool) -> Board {
    Board { id, name, group: "clone", panel: None, clone: Some(id), tested }
}

/// The default: nothing written, so the card drives DEFAULT_PANEL, panel 4
pub const NOT_SURE: &str = "not-sure";

/// The boards, in the page's order: the default first, then the most common
/// boards (V12, V21, V22, V30), the rest, the clone boards, and each panel
/// by its own name.
///
/// Each board's panel is the overlay whose init sequence its stock device
/// tree has, command by command (the waits aside): its panel-init-sequence
/// as plastron/scripts/r36s-panel.py reads it, against the I lines of
/// plastron's board/r36s/overlays/panel-*.dts. The trees are dArkOSen-R36S's
/// (https://github.com/djparentx/dArkOSen-R36S at
/// 28f5427f7ae953ee6e813618705baf569fef0f27, boot/dtb/r36s/<board>/
/// rk3326-r36s-linux.dtb, rk3326-r36h-linux.dtb for the HL-R36H), its
/// "r36s" variant in boot/dtb/r36_devices.ini: the genuine boards. Read as
/// data, nothing copied from them. R36S-Plus-V20 is the R36S Plus, the
/// R36S's board with a 720x720 panel, whose own overlay (panel-plus, made
/// from arkos4clone's stock tree for it) also names the handheld on the
/// kernel's line, so the system lays out its square screen (boot-prelude.cmd).
/// Left out: its other handhelds (HL-R40PRO-MAX, HL-R45H, HL-R46H, HL-R50H,
/// HL-R50S).
///
/// The clone boards are its variant "clone" in the same file: the six
/// printed R36S-V12 2023-08-18, as the genuine V12 is (dArkOS calls them
/// Variant 1 to 3), and the G80C-MB and G80CA-MB, whose stock trees give the
/// same overlay for each of their two panels. Each clone board's overlay is
/// made from its stock tree (plastron's scripts/r36s-panel.py --clone).
/// Tested: as dArkOSRE's list marks them (southoz/dArkOSRE-R36 at
/// 3f372c85aa53a26b265c3dc0c2661ec0fae5faf0, README.md, "Supported Systems":
/// "completed" with a tester), with dArkOS; none has run ZyperOS yet. Left
/// out for now: its G80D-MB, GR36S-MB, R36 MAX and R36S-V20 2025-05-18
/// clones, and its variant "soysauce".
pub const BOARDS: [Board; 28] = [
    Board { id: NOT_SURE, name: "Not sure", group: "common", panel: None, clone: None, tested: false },
    // R36S-V12 2023-08-18 Panel 4: panel 4, as on Sylver's unit, the board
    // ZyperOS's R36S card was first started on (docs/devices/r36s.md)
    board("v12-panel4", "R36S-V12 · panel 4", "common", "4"),
    // R36S-V12 2023-08-18 Panel 0: panel 0, the ST7703
    board("v12-panel0", "R36S-V12 · panel 0", "common", "0"),
    // R36S-V21 2024-12-18 2503, 2529, 2544, 2550, 2551, 2552, 2602 and 2604:
    // panel 4v22 (8 of its 10 trees)
    board("v21", "R36S-V21", "common", "4v22"),
    // R36S-V21 2024-12-18 2537 and 2547: panel 4
    board("v21-2537", "R36S-V21 2537 or 2547", "common", "4"),
    // R36S-V22 2024-12-18, and its 2534, 2535, 2545 and 2548: panel 4v22
    board("v22", "R36S-V22", "common", "4v22"),
    // R36S-V30 2025-18-11 2603: panel 4v22
    board("v30", "R36S-V30", "common", "4v22"),
    // R36S Plus-V20 2025-03-18 (2551): the R36S Plus, its 720x720 ST7703
    // panel the same in dArkOSen-R36S's, dArkOSRE-R36's and arkos4clone's
    // trees for it
    board("plus-v20", "R36S Plus-V20", "common", "plus"),
    // HL-R36H-V20 2024-05-18: panel 4
    board("hl-r36h-v20", "HL-R36H-V20", "other", "4"),
    // HL-R36H-V21 2024-11-18: panel 4v22
    board("hl-r36h-v21", "HL-R36H-V21", "other", "4v22"),
    // R36S-Y02 2024-12-18: none exactly. Panel 0 is the nearest: the same
    // ST7703 commands and timings, with two values of its own (B6, its VCOM,
    // 82 82 for 7F 7F; and C1's power settings)
    board("y02", "R36S-Y02", "other", "0"),
    // R36XX-V21 2024-12-18: panel 4v22
    board("r36xx-v21", "R36XX-V21", "other", "4v22"),
    // RK3326-D3: panel 4
    board("rk3326-d3", "RK3326-D3", "other", "4"),
    // The clone boards, by dArkOSen-R36S's names for them (boot/dtb/clone/)
    clone("v1p3a", "R36S-V12 Variant 1 · Panel 3 A", false),
    clone("v1p8a", "R36S-V12 Variant 1 · Panel 8 A", false),
    // Tested by jawblade662
    clone("v2p1", "R36S-V12 Variant 2 · Panel 1", true),
    clone("v2p1a", "R36S-V12 Variant 2 · Panel 1 A", false),
    // Tested by dnmnhat
    clone("v3p3", "R36S-V12 Variant 3 · Panel 3", true),
    // Tested by southoz
    clone("v3pa", "R36S-V12 Variant 3 · Panel A", true),
    // G80CA-MB V1.2-20250422 and 20250423 and V1.3-20251212 Panel 8 tested
    // (by southoz, 66dude and Robadel), G80C-MB V1.1-20250319 Panel 8 not
    clone("g80p8", "G80C-MB or G80CA-MB · Panel 8", true),
    clone("g80p9", "G80C-MB or G80CA-MB · Panel 9", false),
    // Each overlay by its own name, for a player who knows the panel, or is
    // trying them in r36s-boot.txt's order (0, 4v22, 2, 3, 1). Where each
    // one's init sequence comes from: overlays/README (lcdyk0517/arkos4clone
    // at 94d5431f, boot/dArkOS/consoles/)
    board("panel-0", "Panel 0", "panel", "0"),
    board("panel-1", "Panel 1", "panel", "1"),
    board("panel-2", "Panel 2", "panel", "2"),
    board("panel-3", "Panel 3", "panel", "3"),
    board("panel-4", "Panel 4", "panel", "4"),
    board("panel-4v22", "Panel 4v22", "panel", "4v22"),
    board("panel-plus", "Panel Plus (720x720)", "panel", "plus"),
];

/// A board by the page's value for it
#[cfg_attr(not(test), allow(dead_code))]
pub fn find(id: &str) -> Option<&'static Board> {
    BOARDS.iter().find(|b| b.id == id)
}

/// Whether a value is one a write may put in r36s-boot.txt: a panel the
/// card has an overlay for, or a clone board's
pub fn known(value: &str) -> bool {
    PANELS.contains(&value) || CLONES.contains(&value)
}

/// The line a value goes on: zy_clone for a clone board's, zy_panel for a
/// panel's
fn key_of(value: &str) -> &'static str {
    if CLONES.contains(&value) {
        "zy_clone"
    } else {
        "zy_panel"
    }
}

/// Whether a line sets `key`: KEY= at its start, not after a #
fn sets(line: &str, key: &str) -> bool {
    line.trim_start().strip_prefix(key).is_some_and(|r| r.starts_with('='))
}

/// The value r36s-boot.txt gives `key`, as U-Boot's env import reads it: the
/// last KEY= line not commented out, or None
fn value_in<'a>(text: &'a str, key: &str) -> Option<&'a str> {
    text.lines()
        .rfind(|l| sets(l, key))
        .map(|l| l.trim_start()[key.len() + 1..].trim())
}

/// The panel r36s-boot.txt picks: its last zy_panel= line, or None
pub fn panel_in(text: &str) -> Option<&str> {
    value_in(text, "zy_panel")
}

/// The clone board r36s-boot.txt picks: its last zy_clone= line, or None
pub fn clone_in(text: &str) -> Option<&str> {
    value_in(text, "zy_clone")
}

/// r36s-boot.txt picking `value`, a panel or a clone board: its own
/// zy_panel= and zy_clone= lines taken out (a board is one or the other),
/// and one with `value` put after the commented-out example of its line
/// (#zy_panel= or #zy_clone=), where its help says to set it, or at its end.
/// Everything else as it was, the file's own line ends kept.
pub fn with_board(text: &str, value: &str) -> String {
    let key = key_of(value);
    let example = format!("#{key}=");
    let mut out = String::with_capacity(text.len() + 32);
    let mut placed = false;
    for line in text.split_inclusive('\n') {
        let bare = line.trim_end_matches(['\n', '\r']);
        if sets(bare, "zy_panel") || sets(bare, "zy_clone") {
            continue;
        }
        out.push_str(line);
        if !placed && bare.trim_start().starts_with(&example) {
            if !line.ends_with('\n') {
                out.push('\n');
            }
            let end = if line.ends_with("\r\n") { "\r\n" } else { "\n" };
            out.push_str(&format!("{key}={value}{end}"));
            placed = true;
        }
    }
    if !placed {
        if !out.is_empty() && !out.ends_with('\n') {
            out.push('\n');
        }
        out.push_str(&format!("{key}={value}\n"));
    }
    out
}

fn fat(e: impl std::fmt::Display) -> String {
    format!("Reading the image's boot partition: {e}")
}

/// r36s-boot.txt from a boot partition's FAT (its whole bytes; fatfs opens
/// only what it may write, so a copy)
pub fn boot_txt(boot: &[u8]) -> Result<String, String> {
    let mut disk = Cursor::new(boot.to_vec());
    let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
    let mut file = fs
        .root_dir()
        .open_file(BOOT_TXT)
        .map_err(|_| format!("This image's boot partition has no {BOOT_TXT}: it isn't the R36S's. Nothing was written."))?;
    let mut text = String::new();
    file.read_to_string(&mut text).map_err(fat)?;
    Ok(text)
}

/// A boot partition's FAT (its whole bytes) with r36s-boot.txt picking
/// `value`, a panel or a clone board, then read back from the FAT written:
/// refused, with nothing written, when the image has no overlay for it (an
/// image older than the clone boards has none of theirs), no r36s-boot.txt,
/// or the file doesn't read back as written.
pub fn into_boot(boot: Vec<u8>, value: &str) -> Result<Vec<u8>, String> {
    if !known(value) {
        return Err(format!("There is no panel {value}. Nothing was written."));
    }
    let clone = CLONES.contains(&value);
    let (overlay, what) = if clone {
        (format!("overlays/clone-{value}.dtbo"), "this clone board")
    } else {
        (format!("overlays/panel-{value}.dtbo"), "this panel")
    };
    let want = with_board(&boot_txt(&boot)?, value);
    let mut disk = Cursor::new(boot);
    {
        let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).map_err(fat)?;
        {
            let root = fs.root_dir();
            root.open_file(&overlay)
                .map_err(|_| format!("This image has no {overlay} for {what}. Nothing was written."))?;
            let put = |e: io::Error| format!("Putting the board in {BOOT_TXT}: {e}");
            let mut file = root.open_file(BOOT_TXT).map_err(put)?;
            file.seek(SeekFrom::Start(0)).map_err(put)?;
            file.truncate().map_err(put)?;
            file.write_all(want.as_bytes()).map_err(put)?;
            file.flush().map_err(put)?;
        }
        fs.unmount().map_err(|e| format!("Finishing the boot partition: {e}"))?;
    }
    let boot = disk.into_inner();
    // Read back from the FAT just written, before it goes on the card
    let back = boot_txt(&boot)?;
    let picked = if clone { clone_in(&back) } else { panel_in(&back) };
    if back != want || picked != Some(value) {
        return Err(format!("{BOOT_TXT} didn't read back as written. Nothing was written."));
    }
    Ok(boot)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The card's own r36s-boot.txt, as plastron's build puts it on R36SBOOT
    const CARDS: &str = include_str!("../../../plastron/buildroot/board/r36s/r36s-boot.txt");

    #[test]
    fn each_board_has_a_panel_the_card_has() {
        let mut ids = std::collections::HashSet::new();
        for b in BOARDS {
            assert!(ids.insert(b.id), "{} twice", b.id);
            assert!(matches!(b.group, "common" | "other" | "clone" | "panel"), "{}", b.id);
            if let Some(p) = b.panel {
                assert!(PANELS.contains(&p), "{}: panel {p}", b.id);
            }
            // A clone board writes its own id, never a panel; only a clone
            // board is marked tested
            assert_eq!(b.group == "clone", b.clone.is_some(), "{}", b.id);
            if let Some(c) = b.clone {
                assert!(CLONES.contains(&c) && b.panel.is_none() && c == b.id, "{}", b.id);
            }
            assert!(!b.tested || b.clone.is_some(), "{}", b.id);
        }
        // Every clone board the card has an overlay for can be picked, once
        for c in CLONES {
            assert_eq!(BOARDS.iter().filter(|b| b.clone == Some(c)).count(), 1, "clone {c}");
            assert!(!PANELS.contains(&c), "{c} is a panel's name too");
        }
        // The default first, and it is the card's own
        assert_eq!(BOARDS[0].id, NOT_SURE);
        assert_eq!(BOARDS[0].panel, None);
        // The common boards before the rest, and the panels last
        let groups: Vec<&str> = BOARDS.iter().map(|b| b.group).collect();
        let mut sorted = groups.clone();
        sorted.sort_by_key(|g| ["common", "other", "clone", "panel"].iter().position(|x| x == g));
        assert_eq!(groups, sorted);
        // Every overlay the card has can be picked by its name
        for p in PANELS {
            assert!(BOARDS.iter().any(|b| b.group == "panel" && b.panel == Some(p)), "panel {p}");
        }
        // And every overlay the build puts on the card is one of PANELS
        let cfg = include_str!("../../../plastron/buildroot/board/r36s/genimage.cfg");
        let built: Vec<&str> = cfg
            .split("file overlays/panel-")
            .skip(1)
            .map(|s| s.split(".dtbo").next().unwrap())
            .collect();
        assert_eq!(built, PANELS.to_vec());
        // And every clone board's, CLONES in the same order
        let built: Vec<&str> = cfg
            .split("file overlays/clone-")
            .skip(1)
            .map(|s| s.split(".dtbo").next().unwrap())
            .collect();
        assert_eq!(built, CLONES.to_vec());
        // The card's default is panel 4, as boot-prelude.cmd says (line by
        // line: a Windows checkout ends its lines with CRLF)
        let prelude = include_str!("../../../plastron/buildroot/board/r36s/boot-prelude.cmd");
        let want = format!("setenv zy_panel_default {DEFAULT_PANEL}");
        assert!(prelude.lines().any(|l| l.trim_end() == want));
        // And it boots a zy_clone= board's overlay, on the clone tree
        let lines: Vec<&str> = prelude.lines().map(str::trim_end).collect();
        let at = lines.iter().position(|l| *l == "if test -n \"${zy_clone}\"; then").expect("zy_clone");
        assert_eq!(lines[at + 1], "\tsetenv zy_dtb rk3326-gameconsole-r36s-clone-zyperos.dtb");
        assert_eq!(lines[at + 2], "\tsetenv zy_overlay overlays/clone-${zy_clone}.dtbo");
        // A card's zy_handheld= is kept; with none, the Plus's panel names
        // the handheld; a clone board, last, never keeps one; and the tail
        // makes the kernel's word from it, whichever handheld it is
        let at = lines.iter().position(|l| *l == "\tif test \"${zy_panel}\" = \"plus\"; then").expect("zy_panel=plus");
        assert_eq!(lines[at - 1], "if test -z \"${zy_handheld}\"; then");
        assert_eq!(lines[at + 1], "\t\tsetenv zy_handheld r36splus");
        let clone = lines.iter().position(|l| *l == "if test -n \"${zy_clone}\"; then").unwrap();
        assert!(clone > at && lines[clone..].iter().take_while(|l| **l != "fi").any(|l| *l == "\tsetenv zy_handheld"));
        let tail = include_str!("../../../plastron/buildroot/board/r36s/boot-slots.cmd");
        let word = "if test -n \"${zy_handheld}\"; then setenv zy_handheld_arg zyperos.handheld=${zy_handheld}; fi";
        assert!(tail.lines().any(|l| l.trim_end() == word));
        assert!(tail.lines().any(|l| l.starts_with("setenv bootargs ") && l.contains(" ${zy_handheld_arg}")));
    }

    #[test]
    fn maps_the_boards_as_their_stock_trees_say() {
        let panel = |id: &str| find(id).unwrap().panel;
        assert_eq!(panel(NOT_SURE), None);
        assert_eq!(panel("v12-panel4"), Some("4"));
        assert_eq!(panel("v12-panel0"), Some("0"));
        assert_eq!(panel("v21"), Some("4v22"));
        assert_eq!(panel("v21-2537"), Some("4"));
        assert_eq!(panel("v22"), Some("4v22"));
        assert_eq!(panel("v30"), Some("4v22"));
        assert_eq!(panel("plus-v20"), Some("plus"));
        assert_eq!(panel("hl-r36h-v20"), Some("4"));
        assert_eq!(panel("hl-r36h-v21"), Some("4v22"));
        assert_eq!(panel("y02"), Some("0"));
        assert_eq!(panel("r36xx-v21"), Some("4v22"));
        assert_eq!(panel("rk3326-d3"), Some("4"));
        assert_eq!(panel("panel-1"), Some("1"));
        assert_eq!(panel("panel-4v22"), Some("4v22"));
        assert!(find("g80ca").is_none() && find("").is_none());
        let clone = |id: &str| find(id).unwrap().clone;
        assert_eq!(clone("v2p1"), Some("v2p1"));
        assert_eq!(clone("g80p8"), Some("g80p8"));
        assert_eq!(find("v2p1").unwrap().panel, None);
        // dArkOSRE's list: V2 Panel 1, V3 Panel 3 and Panel A, G80CA Panel 8
        let tested: Vec<&str> = BOARDS.iter().filter(|b| b.tested).map(|b| b.id).collect();
        assert_eq!(tested, ["v2p1", "v3p3", "v3pa", "g80p8"]);
    }

    /// The page's demo (a plain browser, no app) lists the same boards
    #[test]
    fn the_pages_demo_has_the_same_boards() {
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* r36s-boards */").expect("the demo's boards") + "/* r36s-boards */".len();
        let end = js.find("/* /r36s-boards */").expect("their end");
        let demo: serde_json::Value = serde_json::from_str(&js[start..end]).unwrap();
        assert_eq!(demo, serde_json::to_value(BOARDS).unwrap());
    }

    #[test]
    fn writes_the_panel_where_the_help_says() {
        assert_eq!(panel_in(CARDS), None, "the card as built picks none");
        let text = with_board(CARDS, "4v22");
        assert_eq!(panel_in(&text), Some("4v22"));
        // One line more, right under the example, and nothing else changed
        let lines: Vec<&str> = text.lines().collect();
        let at = lines.iter().position(|l| *l == "#zy_panel=0").unwrap();
        assert_eq!(lines[at + 1], "zy_panel=4v22");
        let mut without = lines.clone();
        without.remove(at + 1);
        assert_eq!(without, CARDS.lines().collect::<Vec<_>>());
        // Picked again: the line replaced, never two
        let again = with_board(&text, "0");
        assert_eq!(panel_in(&again), Some("0"));
        assert_eq!(again.matches("\nzy_panel=").count(), 1);
        assert_eq!(again, with_board(CARDS, "0"));
    }

    #[test]
    fn writes_a_clone_board_where_the_help_says() {
        assert_eq!(clone_in(CARDS), None, "the card as built picks none");
        let text = with_board(CARDS, "v3pa");
        assert_eq!((clone_in(&text), panel_in(&text)), (Some("v3pa"), None));
        let lines: Vec<&str> = text.lines().collect();
        let at = lines.iter().position(|l| l.starts_with("#zy_clone=")).unwrap();
        assert_eq!(lines[at + 1], "zy_clone=v3pa");
        let mut without = lines.clone();
        without.remove(at + 1);
        assert_eq!(without, CARDS.lines().collect::<Vec<_>>());
        // A board is a panel or a clone: picking one takes the other out
        let panel = with_board(&text, "4");
        assert_eq!((clone_in(&panel), panel_in(&panel)), (None, Some("4")));
        assert_eq!(panel, with_board(CARDS, "4"));
        let back = with_board(&panel, "g80p9");
        assert_eq!((clone_in(&back), panel_in(&back)), (Some("g80p9"), None));
        assert_eq!(back, with_board(CARDS, "g80p9"));
        // Not fooled by a longer key, nor by a comment
        assert_eq!(clone_in("zy_clones=v2p1\n#zy_clone=v2p1\n"), None);
        assert_eq!(with_board("zy_clone=v1p3a\nzy_panel=0\n", "v2p1"), "zy_clone=v2p1\n");
    }

    #[test]
    fn writes_the_panel_in_any_file() {
        assert_eq!(with_board("", "2"), "zy_panel=2\n");
        assert_eq!(with_board("zy_dtb=x.dtb", "2"), "zy_dtb=x.dtb\nzy_panel=2\n");
        assert_eq!(with_board("zy_panel=1\nzy_audio=SPK\n", "3"), "zy_audio=SPK\nzy_panel=3\n");
        assert_eq!(with_board("# a\r\n#zy_panel=0\r\nzy_panel=1\r\n", "4"), "# a\r\n#zy_panel=0\r\nzy_panel=4\r\n");
        assert_eq!(with_board("#zy_panel=0", "4"), "#zy_panel=0\nzy_panel=4\n");
        assert_eq!(panel_in("zy_panel=1\n  zy_panel=4v22 \n#zy_panel=0\n"), Some("4v22"), "the last one, as env import");
        assert_eq!(panel_in("#zy_panel=1\n # zy_panel=2\n"), None);
    }

    /// A FAT boot partition as the R36S's image has it: r36s-boot.txt at the
    /// top and the panels' overlays in overlays/, and the clone boards' when
    /// `clones` (an image older than them has none)
    pub(crate) fn r36s_boot(panels: &[&str]) -> Vec<u8> {
        r36s_boot_with(panels, &CLONES)
    }

    pub(crate) fn r36s_boot_with(panels: &[&str], clones: &[&str]) -> Vec<u8> {
        let mut disk = Cursor::new(vec![0u8; 8 << 20]);
        fatfs::format_volume(&mut disk, fatfs::FormatVolumeOptions::new().volume_label(*b"R36SBOOT   ")).unwrap();
        {
            let fs = fatfs::FileSystem::new(&mut disk, fatfs::FsOptions::new()).unwrap();
            let root = fs.root_dir();
            root.create_file(BOOT_TXT).unwrap().write_all(CARDS.as_bytes()).unwrap();
            let dir = root.create_dir("overlays").unwrap();
            for p in panels {
                dir.create_file(&format!("panel-{p}.dtbo")).unwrap().write_all(p.as_bytes()).unwrap();
            }
            for c in clones {
                dir.create_file(&format!("clone-{c}.dtbo")).unwrap().write_all(c.as_bytes()).unwrap();
            }
            root.create_file("boot.scr").unwrap().write_all(b"script").unwrap();
        }
        disk.into_inner()
    }

    #[test]
    fn writes_the_panel_into_the_boot_partition_and_reads_it_back() {
        let boot = r36s_boot(&PANELS);
        let size = boot.len();
        let out = into_boot(boot, "4v22").unwrap();
        assert_eq!(out.len(), size, "the partition keeps its size");
        let text = boot_txt(&out).unwrap();
        assert_eq!(text, with_board(CARDS, "4v22"));
        assert_eq!(panel_in(&text), Some("4v22"));
        // The rest of the partition as it was
        let fs = fatfs::FileSystem::new(Cursor::new(out.clone()), fatfs::FsOptions::new()).unwrap();
        let mut s = String::new();
        fs.root_dir().open_file("boot.scr").unwrap().read_to_string(&mut s).unwrap();
        assert_eq!(s, "script");
        s.clear();
        fs.root_dir().open_file("overlays/panel-4v22.dtbo").unwrap().read_to_string(&mut s).unwrap();
        assert_eq!(s, "4v22");
        // Picked again over a card image that has one already: still one line
        drop(fs);
        let twice = into_boot(out, "0").unwrap();
        assert_eq!(boot_txt(&twice).unwrap(), with_board(CARDS, "0"));
    }

    /// The write's own path (install::write_here): the image's boot
    /// partition read out, the panel put in, and the image as the writer
    /// reads it, twice (writing, then comparing the card), with the new
    /// boot partition in place and the rest the image's own
    #[test]
    fn the_image_goes_on_the_card_with_the_panel() {
        let boot = r36s_boot(&PANELS);
        let mut image = vec![0u8; (1 << 20) + boot.len() + (1 << 20)];
        let e = 446;
        image[e + 4] = 0x0C;
        image[e + 8..e + 12].copy_from_slice(&2048u32.to_le_bytes());
        image[e + 12..e + 16].copy_from_slice(&((boot.len() / 512) as u32).to_le_bytes());
        image[510] = 0x55;
        image[511] = 0xAA;
        image[1 << 20..(1 << 20) + boot.len()].copy_from_slice(&boot);
        let tail = image.len() - 512;
        image[tail..].copy_from_slice(&[0xA5; 512]);
        let img = image.clone();
        let open = move || Ok(Box::new(Cursor::new(img.clone())) as Box<dyn Read + Send>);
        let (at, part) = crate::closed::boot_of(&open).unwrap();
        assert_eq!((at, part.len()), (1 << 20, boot.len()));
        let part = std::sync::Arc::new(into_boot(part, "4v22").unwrap());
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
        assert_eq!(panel_in(&on_card), Some("4v22"));
        let dir = std::env::temp_dir().join(format!("zyperos-r36s-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("written.img"), &written).unwrap();
        assert_eq!(crate::image::device_of(&dir.join("written.img")).unwrap(), Some(crate::cards::dev("r36s")));
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn writes_a_clone_board_into_the_boot_partition_and_reads_it_back() {
        let out = into_boot(r36s_boot(&PANELS), "v2p1").unwrap();
        let text = boot_txt(&out).unwrap();
        assert_eq!(text, with_board(CARDS, "v2p1"));
        assert_eq!((clone_in(&text), panel_in(&text)), (Some("v2p1"), None));
        // Picked again as a panel: the clone's line gone
        let again = into_boot(out, "0").unwrap();
        assert_eq!(boot_txt(&again).unwrap(), with_board(CARDS, "0"));
    }

    #[test]
    fn refuses_a_panel_the_image_has_no_overlay_for() {
        let e = into_boot(r36s_boot(&["0", "4"]), "4v22").unwrap_err();
        assert!(e.contains("overlays/panel-4v22.dtbo"), "{e}");
        let e = into_boot(r36s_boot(&PANELS), "5").unwrap_err();
        assert!(e.contains("no panel 5"), "{e}");
        // A clone board on an image older than the clone boards
        let e = into_boot(r36s_boot_with(&PANELS, &[]), "v2p1").unwrap_err();
        assert!(e.contains("overlays/clone-v2p1.dtbo"), "{e}");
        // A boot partition that isn't the R36S's
        let mut disk = Cursor::new(vec![0u8; 8 << 20]);
        fatfs::format_volume(&mut disk, fatfs::FormatVolumeOptions::new()).unwrap();
        let e = into_boot(disk.into_inner(), "4").unwrap_err();
        assert!(e.contains("no r36s-boot.txt"), "{e}");
    }
}
