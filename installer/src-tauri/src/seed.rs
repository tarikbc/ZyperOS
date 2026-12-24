// ZyperOS's own files for the card, from the image being written: the folder
// the handheld's first start copies onto a card with no ZyperOS
// (plastron's package/zyperos/zyperos.init, seed(): /usr/share/zyperos/card
// in its system), put on a fresh install's games partition here instead
// (exfat.rs, writer.rs), so that start finds ZyperOS there and copies
// nothing. The same files: the image's own, ZyperOS/VERSION with them, so
// zyperos.init, which copies only when the card has no launch.sh, no
// launcher or an older version than the image's, leaves them as they are.
//
// As seed() takes them: everything under the folder, at any depth, but the
// names at its top that start with a dot, which its `"$SEED/"*` leaves out;
// so never a .userdata, whose absence is what makes the handheld's first
// start its first (the tutorial, sd/zyperos/launch.sh's FIRST_START).
//
// An image from before the folder has none: its card gets an empty games
// partition, and the handheld's first start copies ZyperOS as it always did.
//
// With them, the copies in Bios/ that sd/zyperos/launch.sh makes from
// ZyperOS/ for the cores that look there (ScummVM's data, PrBoom's base
// settings, PPSSPP's assets, FreeJ2ME-Plus's app and runtime), each set with
// the .pin launch.sh compares, so its first start finds them made and copies
// nothing: about 150 MB, some 12 s of a first start's splash on the R36S
// Plus (2026-12-18). The same bytes from the same pass over the image: a
// file the card has twice is written twice as it streams. launch.sh still
// decides; a set it would not copy (no .pin in ZyperOS/) isn't made here.

use crate::squashfs::{Node, Open, Tree};

/// Where the folder is in the image's system
pub const FOLDER: [&str; 4] = ["usr", "share", "zyperos", "card"];

/// The folder's files and folders, as they go on the card
pub struct Seed {
    tree: Tree,
    /// What goes on the card, parents first (exfat.rs's tree)
    pub nodes: Vec<Node>,
    /// Each of the tree's nodes' places in `nodes`: none for one left out,
    /// two for a file with a copy in Bios/ (bios_copies)
    place: Vec<Vec<usize>>,
    /// The files' bytes, all of them
    pub bytes: u64,
}

/// The image's seed, read from its system's tables: one pass over the image,
/// to the end of its system's squashfs. None for an image without one.
pub fn read(open: Open, progress: &mut dyn FnMut(u64, u64), cancelled: &dyn Fn() -> bool) -> Result<Option<Seed>, String> {
    let (at, len) = crate::closed::span(&mut *open().map_err(|e| format!("Opening the image: {e}"))?, crate::closed::ROOT, "system")?;
    let Some(tree) = crate::squashfs::tree(open, at, len, &FOLDER, progress, cancelled)? else { return Ok(None) };
    Ok(Some(of(tree)))
}

fn of(tree: Tree) -> Seed {
    let mut nodes = Vec::new();
    let mut place = Vec::with_capacity(tree.nodes.len());
    let mut bytes = 0;
    for node in &tree.nodes {
        let path = match node {
            Node::Dir(p) | Node::File(p, _) => p,
        };
        if path[0].starts_with('.') {
            place.push(Vec::new());
            continue;
        }
        if let Node::File(_, len) = node {
            bytes += len;
        }
        place.push(vec![nodes.len()]);
        nodes.push(node.clone());
    }
    for (copy, from) in bios_copies(&tree.nodes) {
        if let (Node::File(_, len), Some(i)) = (&copy, from) {
            bytes += len;
            place[i].push(nodes.len());
        }
        nodes.push(copy);
    }
    Seed { tree, nodes, place, bytes }
}

fn path_of(node: &Node) -> &[String] {
    match node {
        Node::Dir(p) | Node::File(p, _) => p,
    }
}

/// launch.sh's copies into Bios/, as it makes them on a card with none, in
/// the order exfat.rs takes (parents first): each a node, and for a file the
/// index in `tree` of the file it is a copy of. A folder the tree has
/// already (Bios/ itself, from the seed) isn't made again.
///
/// - Bios/scummvm/: ZyperOS/scummvm's extra/ and theme/, and its .pin
/// - Bios/prboom/prboom.cfg: ZyperOS/prboom/prboom.cfg
/// - Bios/PPSSPP/: everything in ZyperOS/ppsspp, its .pin with it
/// - Bios/: FreeJ2ME-Plus's jar and runtime from ZyperOS/freej2me, its .pin
///   as Bios/freej2me_plus.pin
fn bios_copies(tree: &[Node]) -> Vec<(Node, Option<usize>)> {
    let s = |v: &[&str]| v.iter().map(|x| x.to_string()).collect::<Vec<String>>();
    let has = |p: &[String]| tree.iter().any(|n| matches!(n, Node::File(q, _) if q == p));
    // (what in ZyperOS/, where in Bios/), whole folders or single files
    let mut map: Vec<(Vec<String>, Vec<String>)> = Vec::new();
    if has(&s(&["ZyperOS", "scummvm", ".pin"])) {
        for x in ["extra", "theme", ".pin"] {
            map.push((s(&["ZyperOS", "scummvm", x]), s(&["Bios", "scummvm", x])));
        }
    }
    map.push((s(&["ZyperOS", "prboom", "prboom.cfg"]), s(&["Bios", "prboom", "prboom.cfg"])));
    if has(&s(&["ZyperOS", "ppsspp", ".pin"])) {
        map.push((s(&["ZyperOS", "ppsspp"]), s(&["Bios", "PPSSPP"])));
    }
    if has(&s(&["ZyperOS", "freej2me", ".pin"])) {
        for x in ["freej2me_plus-lr.jar", "freej2me_plus_runtime_linux-arm64.tar.gz"] {
            map.push((s(&["ZyperOS", "freej2me", x]), s(&["Bios", x])));
        }
        map.push((s(&["ZyperOS", "freej2me", ".pin"]), s(&["Bios", "freej2me_plus.pin"])));
    }
    let mut out: Vec<(Node, Option<usize>)> = Vec::new();
    let mut dirs: std::collections::HashSet<Vec<String>> =
        tree.iter().filter_map(|n| if let Node::Dir(p) = n { Some(p.clone()) } else { None }).collect();
    let mut dir = |p: &[String], out: &mut Vec<(Node, Option<usize>)>| {
        for k in 1..=p.len() {
            if dirs.insert(p[..k].to_vec()) {
                out.push((Node::Dir(p[..k].to_vec()), None));
            }
        }
    };
    for (from, to) in &map {
        for (i, n) in tree.iter().enumerate() {
            let p = path_of(n);
            if !p.starts_with(from) {
                continue;
            }
            let at = [to.as_slice(), &p[from.len()..]].concat();
            match n {
                Node::Dir(_) => dir(&at, &mut out),
                Node::File(_, len) => {
                    dir(&at[..at.len() - 1], &mut out);
                    out.push((Node::File(at, *len), Some(i)));
                }
            }
        }
    }
    out
}

impl Seed {
    /// Every file's bytes as `sink(its index in nodes, offset in it, bytes)`,
    /// in the image's order: one pass over the image (squashfs.rs's stream)
    pub fn stream(
        &self,
        open: Open,
        sink: crate::squashfs::Sink,
        progress: &mut dyn FnMut(u64, u64),
        cancelled: &dyn Fn() -> bool,
    ) -> Result<(), String> {
        self.tree.stream(
            open,
            &mut |node, at, piece| self.place[node].iter().try_for_each(|&n| sink(n, at, piece)),
            progress,
            cancelled,
        )
    }

    /// Each file's index in `nodes`, by its path
    #[cfg(test)]
    pub fn index(&self) -> std::collections::HashMap<Vec<String>, usize> {
        self.nodes
            .iter()
            .enumerate()
            .filter_map(|(i, n)| match n {
                Node::File(p, _) => Some((p.clone(), i)),
                Node::Dir(_) => None,
            })
            .collect()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::HashMap;

    /// The squashfs fixture with a seed: usr/share/zyperos/card as an image
    /// has it, with a dot-folder at its top that stays off the card
    #[test]
    fn the_seed_as_seed_takes_it() {
        let fs = crate::squashfs::tests::fixture("seed.sqfs");
        let image = crate::closed::tests::image_with(&fs);
        let open = || -> std::io::Result<Box<dyn std::io::Read + Send>> { Ok(Box::new(std::io::Cursor::new(image.clone()))) };
        let seed = read(&open, &mut |_, _| {}, &|| false).unwrap().unwrap();
        let names: Vec<String> = seed
            .nodes
            .iter()
            .map(|n| match n {
                Node::Dir(p) => p.join("/") + "/",
                Node::File(p, _) => p.join("/"),
            })
            .collect();
        assert!(names.contains(&"ZyperOS/launch.sh".to_string()), "{names:?}");
        assert!(names.contains(&"ZyperOS/.hidden".to_string()), "dot-files inside ZyperOS/ come: {names:?}");
        assert!(names.contains(&"Roms/GB/".to_string()), "{names:?}");
        assert!(!names.iter().any(|n| n.starts_with(".userdata")), "{names:?}");
        let index = seed.index();
        let mut got: HashMap<usize, Vec<u8>> = HashMap::new();
        seed.stream(
            &open,
            &mut |n, at, piece| {
                let v = got.entry(n).or_default();
                v.resize(v.len().max((at as usize) + piece.len()), 0);
                v[at as usize..at as usize + piece.len()].copy_from_slice(piece);
                Ok(())
            },
            &mut |_, _| {},
            &|| false,
        )
        .unwrap();
        let launch = &got[&index[&vec!["ZyperOS".to_string(), "launch.sh".to_string()]]];
        assert_eq!(launch, b"#!/bin/sh\necho launch\n");
        let big = &got[&index[&vec!["ZyperOS".to_string(), "zyperos.elf".to_string()]]];
        assert_eq!(big.len(), 300_000);
        assert!(big.iter().enumerate().all(|(i, &b)| b == (i % 251) as u8));
        assert_eq!(seed.bytes, seed.nodes.iter().map(|n| if let Node::File(_, l) = n { *l } else { 0 }).sum::<u64>());
        // The fixture has none of the cores' sets, so nothing for Bios/
        assert!(!names.iter().any(|n| n.starts_with("Bios/") && n != "Bios/"), "{names:?}");
        // No seed: an image from before it
        let old = crate::closed::tests::image_with(&crate::squashfs::tests::fixture("v111.sqfs"));
        let open = || -> std::io::Result<Box<dyn std::io::Read + Send>> { Ok(Box::new(std::io::Cursor::new(old.clone()))) };
        assert!(read(&open, &mut |_, _| {}, &|| false).unwrap().is_none());
    }

    fn f(p: &str, len: u64) -> Node {
        Node::File(p.split('/').map(String::from).collect(), len)
    }
    fn d(p: &str) -> Node {
        Node::Dir(p.split('/').map(String::from).collect())
    }
    fn show(n: &Node) -> String {
        match n {
            Node::Dir(p) => p.join("/") + "/",
            Node::File(p, l) => format!("{} {l}", p.join("/")),
        }
    }

    /// Bios/ as launch.sh fills it on a first start: each set only with its
    /// .pin, PPSSPP's dot-files with it, folders made once and before what is
    /// in them, each copy pointing at its file
    #[test]
    fn bios_copies_as_launch_sh_makes_them() {
        let tree = vec![
            d("Bios"),
            d("ZyperOS"),
            d("ZyperOS/scummvm"),
            f("ZyperOS/scummvm/.pin", 41),
            d("ZyperOS/scummvm/extra"),
            f("ZyperOS/scummvm/extra/a.dat", 10),
            d("ZyperOS/scummvm/extra/sub"),
            f("ZyperOS/scummvm/extra/sub/b.dat", 11),
            d("ZyperOS/scummvm/theme"),
            f("ZyperOS/scummvm/theme/t.zip", 12),
            f("ZyperOS/scummvm/other.txt", 13),
            d("ZyperOS/scummvm/extras"),
            f("ZyperOS/scummvm/extras/no.dat", 14),
            d("ZyperOS/prboom"),
            f("ZyperOS/prboom/prboom.cfg", 15),
            d("ZyperOS/ppsspp"),
            f("ZyperOS/ppsspp/.pin", 16),
            d("ZyperOS/ppsspp/flash0"),
            f("ZyperOS/ppsspp/flash0/font.pgf", 17),
            d("ZyperOS/freej2me"),
            f("ZyperOS/freej2me/.pin", 18),
            f("ZyperOS/freej2me/freej2me_plus-lr.jar", 19),
            f("ZyperOS/freej2me/freej2me_plus_runtime_linux-arm64.tar.gz", 20),
        ];
        let out = bios_copies(&tree);
        let got: Vec<String> = out.iter().map(|(n, _)| show(n)).collect();
        assert_eq!(
            got,
            [
                "Bios/scummvm/", "Bios/scummvm/extra/", "Bios/scummvm/extra/a.dat 10", "Bios/scummvm/extra/sub/",
                "Bios/scummvm/extra/sub/b.dat 11", "Bios/scummvm/theme/", "Bios/scummvm/theme/t.zip 12",
                "Bios/scummvm/.pin 41", "Bios/prboom/", "Bios/prboom/prboom.cfg 15", "Bios/PPSSPP/", "Bios/PPSSPP/.pin 16",
                "Bios/PPSSPP/flash0/", "Bios/PPSSPP/flash0/font.pgf 17", "Bios/freej2me_plus-lr.jar 19",
                "Bios/freej2me_plus_runtime_linux-arm64.tar.gz 20", "Bios/freej2me_plus.pin 18",
            ]
        );
        for (n, from) in &out {
            match n {
                Node::File(_, l) => assert!(matches!(tree[from.unwrap()], Node::File(_, m) if m == *l)),
                Node::Dir(_) => assert!(from.is_none()),
            }
        }
        // A set with no .pin: launch.sh copies none of it, and neither does this
        let bare: Vec<Node> = tree.iter().filter(|n| !show(n).contains(".pin")).cloned().collect();
        let got: Vec<String> = bios_copies(&bare).iter().map(|(n, _)| show(n)).collect();
        assert_eq!(got, ["Bios/prboom/", "Bios/prboom/prboom.cfg 15"]);
    }
}
