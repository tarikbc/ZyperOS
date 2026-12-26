// The R36S's board, read from the card it came with: "Read my stock card" on
// the Board step, for a player who can't open the handheld or finds no name
// on its board.
//
// A stock card's boot partition holds the device tree its own system runs
// on, and that tree names the board's screen panel (the commands it is
// started with), the lines its reset and power are on, the volume keys, the
// sticks and the speaker's amplifier. ZyperOS's own overlays, made from such
// trees, name the same for every board the card can drive
// (stock-boards.json, which tools/stock_boards.py writes from them). A stock
// tree that says what one of those says is that board, or one of the few
// that share all of it; one that differs in anything is none this knows, and
// the page says so. It is never the nearest one: a wrong board's lines are
// another board's power lines.
//
// The tree is a file from the player's card, so its reader takes nothing in
// it as given: every offset and size is held to the file, the nodes to a
// depth, and what doesn't read is no tree.

use serde::{Deserialize, Serialize};
use std::collections::HashMap;
use std::fs;
use std::io::Read;
use std::path::Path;
use std::sync::LazyLock;

/// The most a tree is read of. The stock trees are 60 to 130 KB
pub const MAX_TREE: u64 = 1 << 20;

/// The deepest a tree's nodes go, as the kernel reads one (drivers/of/fdt.c,
/// FDT_MAX_DEPTH)
const MAX_DEPTH: usize = 64;

/// The file a stock card's boot loader runs, whose "load ... NAME.dtb" line
/// names the tree in use: these cards hold several (the boot loader's own,
/// other handhelds')
const BOOT_INI: &str = "boot.ini";

// ---- the boards' facts ------------------------------------------------------

/// What the tree of one board, or of the few that share it, says. Lines are
/// written as "gpio3 PC0 low"; None is not compared (a board's sound the
/// stock trees disagree on), "none" is the tree naming none
#[derive(Deserialize, Debug)]
pub struct Row {
    /// The page's values for its boards (r36s.rs, BOARDS)
    pub boards: Vec<String>,
    /// The panel's commands: a SHA-256 of each one's length and bytes, the
    /// waits left out
    init: String,
    volume: String,
    reset: String,
    power: Option<String>,
    enable: String,
    sticks: String,
    sound: Option<String>,
    /// The panel's mode, and whether it is the tree's native one or the one
    /// nearest 60 Hz: told apart by it only where the rest is the same
    mode: Option<String>,
    native: bool,
    jack: Option<String>,
}

#[derive(Deserialize)]
struct Table {
    rows: Vec<Row>,
}

pub static ROWS: LazyLock<Vec<Row>> = LazyLock::new(|| {
    serde_json::from_str::<Table>(include_str!("stock-boards.json")).expect("stock-boards.json is the boards' facts").rows
});

// ---- the flattened tree -----------------------------------------------------

struct Node<'a> {
    name: &'a [u8],
    parent: Option<usize>,
    props: HashMap<&'a [u8], &'a [u8]>,
}

struct Tree<'a> {
    nodes: Vec<Node<'a>>,
    by_phandle: HashMap<u32, usize>,
}

fn be32(b: &[u8], at: usize) -> Option<u32> {
    Some(u32::from_be_bytes(b.get(at..at.checked_add(4)?)?.try_into().ok()?))
}

/// The string at `at`, up to its nul, which must be there
fn string(b: &[u8], at: usize) -> Option<&[u8]> {
    let rest = b.get(at..)?;
    Some(&rest[..rest.iter().position(|&c| c == 0)?])
}

impl<'a> Tree<'a> {
    /// The flattened tree's own format (the Devicetree Specification, 5): a
    /// head, its structure block's tokens and its names. None for anything
    /// that isn't a whole one
    fn read(b: &'a [u8]) -> Option<Tree<'a>> {
        if b.len() as u64 > MAX_TREE || be32(b, 0)? != 0xd00d_feed {
            return None;
        }
        let total = be32(b, 4)? as usize;
        let b = b.get(..total)?;
        let (structure, names, version) = (be32(b, 8)? as usize, be32(b, 12)? as usize, be32(b, 20)?);
        // 16 and 17 are the only versions in use, and have this layout
        if !(16..=17).contains(&version) || structure < 40 || structure % 4 != 0 {
            return None;
        }
        let names = b.get(names..)?;
        let mut tree = Tree { nodes: Vec::new(), by_phandle: HashMap::new() };
        let mut open: Vec<usize> = Vec::new();
        let mut at = structure;
        loop {
            let token = be32(b, at)?;
            at += 4;
            match token {
                // A node: its name, padded to 4 bytes
                1 => {
                    if open.len() == MAX_DEPTH || (open.is_empty() && !tree.nodes.is_empty()) {
                        return None;
                    }
                    let name = string(b, at)?;
                    at = (at + name.len() + 1).next_multiple_of(4);
                    tree.nodes.push(Node { name, parent: open.last().copied(), props: HashMap::new() });
                    open.push(tree.nodes.len() - 1);
                }
                2 => {
                    open.pop()?;
                }
                // A property: its size, its name's place, its bytes
                3 => {
                    let (size, name) = (be32(b, at)? as usize, be32(b, at + 4)? as usize);
                    at += 8;
                    let end = at.checked_add(size)?;
                    let value = b.get(at..end)?;
                    let name = string(names, name)?;
                    let node = *open.last()?;
                    tree.nodes[node].props.insert(name, value);
                    if name == b"phandle" {
                        tree.by_phandle.insert(be32(value, 0)?, node);
                    }
                    at = end.next_multiple_of(4);
                }
                4 => {}
                9 if open.is_empty() && !tree.nodes.is_empty() => return Some(tree),
                _ => return None,
            }
        }
    }

    fn prop(&self, node: usize, name: &str) -> Option<&'a [u8]> {
        self.nodes[node].props.get(name.as_bytes()).copied()
    }

    fn number(&self, node: usize, name: &str) -> Option<u32> {
        be32(self.prop(node, name)?, 0)
    }

    /// Whether its compatible list names one of `any`
    fn is(&self, node: usize, any: &[&str]) -> bool {
        self.prop(node, "compatible").is_some_and(|v| v.split(|&c| c == 0).any(|c| any.iter().any(|a| a.as_bytes() == c)))
    }

    /// Whether the kernel runs it: neither it nor a node it is in is off
    fn on(&self, node: usize) -> bool {
        let mut at = Some(node);
        while let Some(n) = at {
            if !matches!(self.prop(n, "status"), None | Some(b"okay\0" | b"ok\0")) {
                return false;
            }
            at = self.nodes[n].parent;
        }
        true
    }

    /// The nodes in use that `test` takes
    fn all(&self, test: impl Fn(usize) -> bool) -> Vec<usize> {
        (0..self.nodes.len()).filter(|&n| test(n) && self.on(n)).collect()
    }

    fn kids(&self, node: usize) -> impl Iterator<Item = usize> + '_ {
        (node + 1..self.nodes.len()).filter(move |&n| self.nodes[n].parent == Some(node))
    }

    /// A property's one GPIO as a row writes it, "gpio3 PC0 low", or None: a
    /// line of a bank of the RK3326's own, which its address tells
    fn line(&self, node: usize, name: &str) -> Option<String> {
        let v = self.prop(node, name).filter(|v| v.len() == 12)?;
        let bank = *self.by_phandle.get(&be32(v, 0)?)?;
        self.prop(bank, "gpio-controller")?;
        let bank = match self.nodes[bank].name.rsplit(|&c| c == b'@').next()? {
            b"ff040000" => 0,
            b"ff250000" => 1,
            b"ff260000" => 2,
            b"ff270000" => 3,
            _ => return None,
        };
        let pin = be32(v, 4)?;
        if pin > 31 {
            return None;
        }
        let level = if be32(v, 8)? & 1 == 1 { "low" } else { "high" };
        Some(format!("gpio{bank} P{}{} {level}", ["A", "B", "C", "D"][pin as usize / 8], pin % 8))
    }

    fn line_or_none(&self, node: usize, name: &str) -> Option<String> {
        match self.prop(node, name) {
            None => Some("none".into()),
            Some(_) => self.line(node, name),
        }
    }
}

// ---- what a stock tree says ---------------------------------------------------

#[derive(Debug, PartialEq)]
struct Facts {
    init: String,
    volume: String,
    reset: String,
    power: String,
    enable: String,
    sticks: String,
    sound: String,
    near_60: Option<String>,
    native: Option<String>,
    jack: Option<String>,
}

/// The panel's commands as a row has them. The stock kernel's
/// panel-init-sequence is, for each, its type, the wait after it, its length
/// and its bytes
fn init_sum(seq: &[u8]) -> Option<String> {
    use sha2::{Digest, Sha256};
    let mut sum = Sha256::new();
    let mut at = 0;
    while at < seq.len() {
        let (kind, len) = (seq[at], *seq.get(at + 2)?);
        if !matches!(kind, 0x03 | 0x05 | 0x13 | 0x15 | 0x23 | 0x29 | 0x39) {
            return None;
        }
        let next = at + 3 + len as usize;
        sum.update([len]);
        sum.update(seq.get(at + 3..next)?);
        at = next;
    }
    (at > 0).then(|| sum.finalize().iter().map(|b| format!("{b:02x}")).collect())
}

/// A panel's mode as a row writes it, and its picture rate
fn mode(tree: &Tree, node: usize) -> (String, Option<f64>) {
    let get = |k: &str| tree.number(node, k).unwrap_or(0);
    let h = ["hactive", "hfront-porch", "hsync-len", "hback-porch"].map(get);
    let v = ["vactive", "vfront-porch", "vsync-len", "vback-porch"].map(get);
    let clock = get("clock-frequency") / 1000;
    let whole = |n: [u32; 4]| n.iter().map(|&x| x as f64).sum::<f64>();
    let size = whole(h) * whole(v);
    let write = |n: [u32; 4]| n.map(|x| x.to_string()).join(",");
    (format!("{clock} {} {}", write(h), write(v)), (size > 0.0).then(|| clock as f64 * 1000.0 / size))
}

impl Facts {
    fn of(tree: &Tree) -> Option<Facts> {
        let one = |v: Vec<usize>| if let [n] = v[..] { Some(n) } else { None };
        let first = |v: Vec<usize>| v.first().copied();

        // One panel in use, on four lanes: every board of the list has it so
        let panel = one(tree.all(|n| tree.prop(n, "panel-init-sequence").is_some()))?;
        if tree.number(panel, "dsi,lanes")? != 4 {
            return None;
        }
        let init = init_sum(tree.prop(panel, "panel-init-sequence")?)?;
        let reset = tree.line(panel, "reset-gpios")?;
        let mut enable = tree.line_or_none(panel, "enable-gpios")?;
        // Its power: a rail of the RK817's, by its name there, or a switch on
        // a GPIO that is on while high. Some trees name the switch's line as
        // the panel's own enable line in place of a supply: the same line
        let power = match tree.number(panel, "power-supply") {
            Some(p) => {
                let supply = *tree.by_phandle.get(&p)?;
                if tree.is(supply, &["regulator-fixed"]) {
                    tree.prop(supply, "enable-active-high")?;
                    tree.line(supply, "gpio")?
                } else {
                    String::from_utf8_lossy(tree.nodes[supply].name).into_owned()
                }
            }
            None if enable.ends_with(" high") => std::mem::replace(&mut enable, "none".into()),
            None => "none".into(),
        };

        // The modes: the one nearest 60 Hz, the first of two as near, and the
        // tree's native one
        let timings = tree.kids(panel).find(|&n| tree.nodes[n].name == b"display-timings")?;
        let modes: Vec<usize> = tree.kids(timings).collect();
        if modes.is_empty() {
            return None;
        }
        let mut near: Option<(f64, String)> = None;
        for &m in &modes {
            if let (text, Some(rate)) = mode(tree, m) {
                let off = (rate - 60.0).abs();
                if near.as_ref().is_none_or(|(o, _)| off < *o) {
                    near = Some((off, text));
                }
            }
        }
        let handle = tree.number(timings, "native-mode");
        let native = modes.iter().find(|&&m| handle.is_some() && tree.number(m, "phandle") == handle).map(|&m| mode(tree, m).0);

        // The volume keys: up and down on GPIOs, or both on the ADC
        let keys: Vec<usize> = tree.all(|n| tree.is(n, &["gpio-keys"])).iter().flat_map(|&n| tree.kids(n)).collect();
        let key = |code: u32| {
            keys.iter().find(|&&k| tree.number(k, "linux,code") == Some(code)).and_then(|&k| tree.line(k, "gpios"))
        };
        let adc = !tree.all(|n| tree.is(n, &["adc-keys", "rockchip,key"])).is_empty();
        let volume = match (key(115), key(114), adc) {
            (Some(up), Some(down), false) => format!("{up}, {down}"),
            (None, None, true) => "ADC".into(),
            _ => return None,
        };

        // The joypad, by the names the trees for ArkOS give it and by the
        // vendors' own (plastron's scripts/r36s-panel.py, NAMED_PADS and
        // VENDOR_PADS), whose rocker0 is the sticks' enable line
        let pad = one(tree.all(|n| {
            tree.is(n, &["odroidgo3-joypad", "rocknix-singleadc-joypad", "play_joystick", "micro,gamepad"])
        }))?;
        let sticks = tree.line(pad, "amux-en-gpios").or_else(|| tree.line(pad, "rocker0-gpios"))?;

        // The speaker: its amplifier's line, on the sound card or the codec,
        // and whether it is fed from the headphone output
        let codec = first(tree.all(|n| tree.is(n, &["rockchip,rk817-codec"])));
        let card = first(tree.all(|n| tree.nodes[n].name == b"rk817-sound"));
        let amp = card
            .and_then(|n| tree.line(n, "spk-con-gpio"))
            .or_else(|| codec.and_then(|n| tree.line(n, "spk-ctl-gpios")))
            .unwrap_or_else(|| "none".into());
        let output = codec.is_some_and(|n| tree.prop(n, "use-ext-amplifier").is_some());
        let sound = if output { amp + ", headphone output" } else { amp };
        let headset = first(tree.all(|n| tree.is(n, &["rockchip_headset"])));
        let jack = card
            .and_then(|n| tree.line(n, "simple-audio-card,hp-det-gpio"))
            .or_else(|| headset.and_then(|n| tree.line(n, "headset_gpio")));
        Some(Facts { init, volume, reset, power, enable, sticks, sound, near_60: near.map(|n| n.1), native, jack })
    }

    /// The row's board has this panel on these lines
    fn fits(&self, r: &Row) -> bool {
        self.init == r.init
            && self.volume == r.volume
            && self.reset == r.reset
            && r.power.as_ref().is_none_or(|p| *p == self.power)
            && self.enable == r.enable
            && self.sticks == r.sticks
            && r.sound.as_ref().is_none_or(|s| *s == self.sound)
    }
}

/// The boards a stock tree is the tree of, by the page's values: one, the
/// few that share all it says, or none for one this doesn't know and for a
/// file that is no tree
pub fn boards_of(tree: &[u8]) -> Vec<&'static str> {
    let Some(facts) = Tree::read(tree).as_ref().and_then(Facts::of) else { return Vec::new() };
    let mut rows: Vec<&Row> = ROWS.iter().filter(|r| facts.fits(r)).collect();
    // Boards alike in all of that differ in the panel's mode (the R36 Ultra's
    // two) or in the headphone jack's level (two of the Y3506's): the ones
    // the tree agrees with, where it agrees with any
    let mut narrow = |same: &dyn Fn(&Row) -> bool| {
        if rows.iter().any(|r| same(r)) {
            rows.retain(|r| same(r));
        }
    };
    narrow(&|r| r.mode.is_some() && r.mode == if r.native { facts.native.clone() } else { facts.near_60.clone() });
    narrow(&|r| r.jack.is_some() && r.jack == facts.jack);
    rows.iter().flat_map(|r| r.boards.iter().map(String::as_str)).collect()
}

// ---- the card -----------------------------------------------------------------

/// What "Read my stock card" found, for the page
#[derive(Serialize, Debug, PartialEq)]
pub struct Stock {
    /// "read", or why there is no tree to read: "no-card", "several" stock
    /// cards, "unclear" which of the card's trees is in use, "unreadable",
    /// "unread" (cards::stock_keyed)
    pub found: &'static str,
    /// The boards the tree is the tree of (boards_of)
    pub boards: Vec<&'static str>,
    /// The tree's file, by its name
    pub file: String,
    /// The card it was on (Card::id): with one reader the stock card takes
    /// the chosen card's place, and the page then asks for that one back
    pub card: Option<String>,
    /// Which card that is (Card's key), so that the chosen card, back in the
    /// same reader, isn't taken for it
    pub key: Option<String>,
}

impl Stock {
    pub(crate) fn no(found: &'static str) -> Stock {
        Stock { found, boards: Vec::new(), file: String::new(), card: None, key: None }
    }

    fn read(path: &Path) -> Stock {
        let file = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        match bytes(path) {
            Some(tree) => Stock { found: "read", boards: boards_of(&tree), file, card: None, key: None },
            None => Stock { file, ..Stock::no("unreadable") },
        }
    }
}

/// A whole file, held to MAX_TREE
fn bytes(path: &Path) -> Option<Vec<u8>> {
    let file = fs::File::open(path).ok()?;
    if !file.metadata().ok()?.is_file() {
        return None;
    }
    let mut out = Vec::new();
    file.take(MAX_TREE + 1).read_to_end(&mut out).ok()?;
    (out.len() as u64 <= MAX_TREE).then_some(out)
}

/// The trees boot.ini loads: the names its "load" lines end with
/// ("load mmc 1:1 ${dtb_loadaddr} rk3326-r36s-linux.dtb"), each once
fn loaded(boot_ini: &str) -> Vec<&str> {
    let mut out: Vec<&str> = Vec::new();
    for line in boot_ini.lines().map(str::trim) {
        let mut words = line.split_whitespace();
        if !matches!(words.next(), Some("load" | "fatload")) {
            continue;
        }
        let Some(name) = words.next_back().filter(|n| is_tree(n)) else { continue };
        if !out.iter().any(|o| o.eq_ignore_ascii_case(name)) {
            out.push(name);
        }
    }
    out
}

fn is_tree(name: &str) -> bool {
    name.len() > 4 && name.as_bytes()[name.len() - 4..].eq_ignore_ascii_case(b".dtb")
}

/// The tree in use on the volume mounted at `root`: the one boot.ini loads,
/// or the only one there is when it names none. None for a volume with no
/// tree at its top, Err for one with several and nothing to tell which
fn in_use(root: &Path) -> Option<Result<std::path::PathBuf, ()>> {
    let trees: Vec<_> = fs::read_dir(root).ok()?.take(4096).flatten()
        .filter(|e| e.file_type().is_ok_and(|t| t.is_file()))
        // Not the "._" files macOS leaves beside each one
        .filter(|e| e.file_name().to_str().is_some_and(|n| is_tree(n) && !n.starts_with('.')))
        .collect();
    if trees.is_empty() {
        return None;
    }
    let ini = root.join(BOOT_INI);
    let text = match ini.exists() {
        true => match crate::cardfile::on_volume(root, BOOT_INI) {
            Some(t) => t,
            None => return Some(Err(())),
        },
        false => String::new(),
    };
    Some(match (&loaded(&text)[..], &trees[..]) {
        // By the name in the folder's own list, so a path in it leads nowhere
        ([name], _) => trees.iter().find(|e| e.file_name().to_str().is_some_and(|n| n.eq_ignore_ascii_case(name)))
            .map(|e| e.path()).ok_or(()),
        ([], [only]) => Ok(only.path()),
        _ => Err(()),
    })
}

/// The stock card among the cards mounted, each by its id and one of its
/// volumes' folders, read
pub fn on_cards<P: AsRef<Path>>(volumes: &[(String, P)]) -> Stock {
    let found: Vec<_> = volumes.iter().filter_map(|(id, root)| Some((id, in_use(root.as_ref())?))).collect();
    let (id, stock) = match &found[..] {
        [] => return Stock::no("no-card"),
        [(id, Ok(tree))] => (id, Stock::read(tree)),
        [(id, Err(()))] => (id, Stock::no("unclear")),
        // Two volumes of one card with trees: nothing says which it starts
        [(id, _), rest @ ..] if rest.iter().all(|(other, _)| other == id) => (id, Stock::no("unclear")),
        _ => return Stock::no("several"),
    };
    Stock { card: Some(id.to_string()), ..stock }
}

/// A tree the player still has as a file, read
pub fn in_file(path: &Path) -> Stock {
    Stock::read(path)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[derive(Deserialize)]
    struct Vector {
        name: String,
        boards: Vec<String>,
        tree: String,
    }

    /// The test trees (tools/stock_boards.py), which the Android app's reader
    /// is held to as well
    fn vectors() -> Vec<(String, Vec<String>, Vec<u8>)> {
        #[derive(Deserialize)]
        struct File {
            trees: Vec<Vector>,
        }
        serde_json::from_str::<File>(include_str!("../testdata/stock-trees.json")).unwrap().trees.into_iter()
            .map(|v| {
                let tree = (0..v.tree.len()).step_by(2).map(|i| u8::from_str_radix(&v.tree[i..i + 2], 16).unwrap()).collect();
                (v.name, v.boards, tree)
            })
            .collect()
    }

    /// Every board's own tree is that board, or the boards that share it; an
    /// unknown tree, a 2-lane one, a cut one and a made-up one are none
    #[test]
    fn each_tree_is_its_boards() {
        for (name, boards, tree) in vectors() {
            assert_eq!(boards_of(&tree), boards, "{name}");
        }
    }

    /// Every board of the page has a line of facts but "Not sure", each once,
    /// and each line has a test tree
    #[test]
    fn every_board_has_its_facts() {
        let mut have: Vec<&str> = ROWS.iter().flat_map(|r| r.boards.iter().map(String::as_str)).collect();
        let mut want: Vec<&str> = crate::r36s::BOARDS.iter().map(|b| b.id).filter(|id| *id != crate::r36s::NOT_SURE).collect();
        have.sort();
        want.sort();
        assert_eq!(have, want);
        let trees = vectors();
        for r in ROWS.iter() {
            assert!(trees.iter().any(|(_, b, _)| *b == r.boards), "{:?} has no test tree", r.boards);
        }
    }

    /// The Android app's copy (installer-data.json) is this one
    #[test]
    fn the_android_app_has_the_same_facts() {
        let mine: serde_json::Value = serde_json::from_str(include_str!("stock-boards.json")).unwrap();
        assert_eq!(crate::cards::installer_data()["r36s"]["stock"], mine["rows"]);
    }

    /// No file makes the reader fail: a good tree cut at every length, and
    /// with every byte of it changed, reads as something or as nothing
    #[test]
    fn takes_any_file() {
        let (_, _, good) = vectors().into_iter().find(|(n, _, _)| n == "ssp2").unwrap();
        for n in 0..good.len() {
            assert!(boards_of(&good[..n]).is_empty(), "cut at {n}");
        }
        for at in 0..good.len() {
            for v in [0x00, 0x01, 0x7f, 0x80, 0xff] {
                let mut b = good.clone();
                b[at] = v;
                boards_of(&b);
            }
        }
        assert!(boards_of(&vec![0u8; MAX_TREE as usize + 1]).is_empty());
    }

    /// A volume's folder with `files` at its top, gone when it is dropped
    struct Volume(std::path::PathBuf);

    impl Volume {
        fn path(&self) -> &Path {
            &self.0
        }
    }

    impl Drop for Volume {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }

    fn volume(files: &[(&str, &[u8])]) -> Volume {
        static N: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);
        let n = N.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
        let dir = std::env::temp_dir().join(format!("zyperos-installer-stock-{}-{n}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        for (name, data) in files {
            fs::write(dir.join(name), data).unwrap();
        }
        Volume(dir)
    }

    fn tree(board: &str) -> Vec<u8> {
        vectors().into_iter().find(|(n, _, _)| n == board).unwrap().2
    }

    /// The tree boot.ini loads is the one read, whatever else is on the card
    #[test]
    fn reads_the_tree_the_card_starts() {
        let ini = b"odroidgoa-uboot-config\n\n# load mmc 1:1 ${dtb_loadaddr} old.dtb\nload mmc 1:1 ${loadaddr} Image\n  load mmc 1:1 ${dtb_loadaddr} rk3326-R36S-linux.dtb\r\nbooti\n";
        let (v21, k36) = (tree("panel-2"), tree("eep4"));
        let stock = |found, boards: &[&'static str], file: &str| Stock {
            found,
            boards: boards.to_vec(),
            file: file.into(),
            card: (!matches!(found, "no-card" | "several")).then(|| "disk4".into()),
            key: None,
        };
        let cards = |ids: &[&str], roots: &[&Path]| {
            on_cards(&ids.iter().zip(roots).map(|(id, r)| (id.to_string(), *r)).collect::<Vec<_>>())
        };
        let on_cards = |roots: &[&Path]| cards(&["disk4"; 2], roots);
        let card = volume(&[("boot.ini", ini), ("rk3326-r36s-linux.dtb", &v21), ("other.dtb", &k36), ("._other.dtb", b"x"), ("old.dtb", &k36)]);
        let read = stock("read", &["panel-2"], "rk3326-r36s-linux.dtb");
        assert_eq!(on_cards(&[card.path()]), read);
        // Beside a volume with no tree, and with another stock card
        let games = volume(&[("game.gba", b"x")]);
        assert_eq!(on_cards(&[games.path(), card.path()]), read);
        assert_eq!(cards(&["disk4", "disk5"], &[card.path(), card.path()]), stock("several", &[], ""));
        assert_eq!(on_cards(&[card.path(), card.path()]), stock("unclear", &[], ""));
        assert_eq!(on_cards(&[games.path()]), stock("no-card", &[], ""));
        assert_eq!(on_cards(&[]), stock("no-card", &[], ""));

        // One tree and nothing that names it; several, and nothing does
        assert_eq!(on_cards(&[volume(&[("a.dtb", &k36)]).path()]), stock("read", &["eep4", "k36p4"], "a.dtb"));
        assert_eq!(on_cards(&[volume(&[("a.dtb", &k36), ("b.dtb", &v21)]).path()]), stock("unclear", &[], ""));
        // It names two, one that isn't there, one by a path out of the card,
        // or can't be read as text
        let two = b"load mmc 1:1 0x1 a.dtb\nload mmc 1:1 0x1 b.dtb\n";
        assert_eq!(on_cards(&[volume(&[("boot.ini", two), ("a.dtb", &k36), ("b.dtb", &v21)]).path()]), stock("unclear", &[], ""));
        assert_eq!(on_cards(&[volume(&[("boot.ini", b"load mmc 1:1 0x1 c.dtb"), ("a.dtb", &k36)]).path()]), stock("unclear", &[], ""));
        assert_eq!(on_cards(&[volume(&[("boot.ini", b"load mmc 1:1 0x1 ../a.dtb"), ("a.dtb", &k36)]).path()]), stock("unclear", &[], ""));
        assert_eq!(on_cards(&[volume(&[("boot.ini", b"\xff\xfe"), ("a.dtb", &k36)]).path()]), stock("unclear", &[], ""));
        // A tree of no board's, and one far too large
        assert_eq!(on_cards(&[volume(&[("a.dtb", b"no tree")]).path()]), stock("read", &[], "a.dtb"));
        assert_eq!(on_cards(&[volume(&[("a.dtb", &vec![0; MAX_TREE as usize + 1])]).path()]), stock("unreadable", &[], "a.dtb"));
    }

    /// The boards of every .dtb under a folder of stock trees, printed:
    /// STOCK_TREES=DIR cargo test stock_trees -- --ignored --nocapture
    #[test]
    #[ignore]
    fn stock_trees() {
        fn walk(dir: &Path) {
            let mut all: Vec<_> = fs::read_dir(dir).unwrap().flatten().map(|e| e.path()).collect();
            all.sort();
            for p in all {
                if p.is_dir() {
                    walk(&p);
                } else if p.extension().is_some_and(|e| e == "dtb") {
                    println!("{} | {}", p.display(), bytes(&p).map(|b| boards_of(&b).join(" ")).unwrap_or_default());
                }
            }
        }
        for dir in std::env::split_paths(&std::env::var_os("STOCK_TREES").expect("STOCK_TREES=DIR")) {
            walk(&dir);
        }
    }
}
