// A squashfs's files, read from a stream: a card image's system, for the
// lists of the closed files it checks the card against at every start
// (closed.rs). The image is read from its first byte each time (image.rs
// unpacks an .img.xz on the way), and a squashfs keeps its tables after its
// files' bytes: so a first pass reads the superblock and the tables, which
// say where each file's bytes are, and a second pass, only as far as the last
// of them, reads those. Only what that needs: squashfs 4.0, its blocks LZ4
// (as Buildroot's BR2_TARGET_ROOTFS_SQUASHFS4_LZ4 makes the Brick's root) or
// not compressed, folders and regular files by name. An image is a file from
// anywhere, so every number in it is checked before it is used.

use std::collections::BTreeMap;
use std::io::{self, Read};

/// The image, from its first byte, as many times as asked
pub type Open<'a> = &'a dyn Fn() -> io::Result<Box<dyn Read + Send>>;

/// "hsqs", a squashfs's first four bytes
const MAGIC: u32 = 0x7371_7368;
const LZ4: u16 = 5;
/// A metadata block, unpacked, is at most this
const METADATA: usize = 8192;
/// A system's tables (inodes, folders, fragments, ids) are about 150 KB on
/// the Brick's root; more than this is not one
const MAX_TABLES: u64 = 64 << 20;
/// A file read whole: a list is a few KB
const MAX_FILE: u64 = 1 << 20;
/// All the files read from one folder
const MAX_TOTAL: u64 = 16 << 20;
/// A regular file with no tail in a fragment
const NO_FRAGMENT: u32 = 0xFFFF_FFFF;
/// A data block's or fragment's size word: stored as it is
const STORED: u32 = 1 << 24;
/// A metadata block's header: stored as it is
const STORED_META: u16 = 0x8000;

fn bad(what: &str) -> String {
    format!("The image's system is not a squashfs this installer can read ({what}).")
}

fn field<const N: usize>(b: &[u8], at: usize) -> Result<[u8; N], String> {
    b.get(at..at + N).and_then(|s| s.try_into().ok()).ok_or_else(|| bad("a table ends early"))
}
fn u16_at(b: &[u8], at: usize) -> Result<u16, String> {
    field::<2>(b, at).map(u16::from_le_bytes)
}
fn u32_at(b: &[u8], at: usize) -> Result<u32, String> {
    field::<4>(b, at).map(u32::from_le_bytes)
}
fn u64_at(b: &[u8], at: usize) -> Result<u64, String> {
    field::<8>(b, at).map(u64::from_le_bytes)
}

/// The superblock's numbers this reads by; positions are from the
/// squashfs's first byte
#[derive(Debug)]
struct Super {
    block_size: u32,
    fragments: u32,
    compression: u16,
    root: u64,
    bytes_used: u64,
    inode_table: u64,
    dir_table: u64,
    fragment_table: u64,
}

/// The superblock, its first 96 bytes, of a squashfs `len` bytes long at most
fn superblock(b: &[u8], len: u64) -> Result<Super, String> {
    if u32_at(b, 0)? != MAGIC {
        return Err(bad("no squashfs at the start of its partition"));
    }
    if (u16_at(b, 28)?, u16_at(b, 30)?) != (4, 0) {
        return Err(bad("not squashfs 4.0"));
    }
    let block_size = u32_at(b, 12)?;
    if !block_size.is_power_of_two() || !(4096..=1 << 20).contains(&block_size)
        || u32::from(u16_at(b, 22)?) != block_size.trailing_zeros()
    {
        return Err(bad("its block size"));
    }
    let s = Super {
        block_size,
        fragments: u32_at(b, 16)?,
        compression: u16_at(b, 20)?,
        root: u64_at(b, 32)?,
        bytes_used: u64_at(b, 40)?,
        inode_table: u64_at(b, 64)?,
        dir_table: u64_at(b, 72)?,
        fragment_table: u64_at(b, 80)?,
    };
    if s.bytes_used > len {
        return Err(bad("it is bigger than its partition"));
    }
    if !(96 <= s.inode_table && s.inode_table < s.dir_table && s.dir_table < s.bytes_used) {
        return Err(bad("where its tables are"));
    }
    if s.bytes_used - s.inode_table > MAX_TABLES {
        return Err(bad("its tables are too big"));
    }
    if s.fragments > 0 {
        let index = u64::from(s.fragments.div_ceil(512)) * 8;
        if s.fragment_table < s.dir_table || s.fragment_table.saturating_add(index) > s.bytes_used {
            return Err(bad("where its fragment table is"));
        }
    }
    Ok(s)
}

/// An LZ4 block, no frame around it, as squashfs's LZ4 writes each block: at
/// most `max` bytes once unpacked
fn lz4(src: &[u8], max: usize) -> Result<Vec<u8>, String> {
    let broken = || bad("a block does not unpack");
    // A length's 255s, then the byte that ends it
    let more = |i: &mut usize, mut n: usize| -> Result<usize, String> {
        loop {
            let b = *src.get(*i).ok_or_else(broken)?;
            *i += 1;
            n += usize::from(b);
            if b != 255 {
                return Ok(n);
            }
        }
    };
    let mut out = Vec::with_capacity(max);
    let mut i = 0;
    loop {
        let token = *src.get(i).ok_or_else(broken)?;
        i += 1;
        let mut lit = usize::from(token >> 4);
        if lit == 15 {
            lit = more(&mut i, lit)?;
        }
        let end = i.checked_add(lit).filter(|&e| e <= src.len()).ok_or_else(broken)?;
        if out.len() + lit > max {
            return Err(broken());
        }
        out.extend_from_slice(&src[i..end]);
        i = end;
        // The last sequence is literals alone
        if i == src.len() {
            return Ok(out);
        }
        let back = usize::from(u16::from_le_bytes(field::<2>(src, i).map_err(|_| broken())?));
        i += 2;
        if back == 0 || back > out.len() {
            return Err(broken());
        }
        let mut len = usize::from(token & 15);
        if len == 15 {
            len = more(&mut i, len)?;
        }
        len += 4;
        if out.len() + len > max {
            return Err(broken());
        }
        // Byte by byte: a match may overlap what it copies
        let from = out.len() - back;
        for k in 0..len {
            let b = out[from + k];
            out.push(b);
        }
    }
}

/// An inode, as much of it as this reads
enum Inode {
    Dir { block: u64, offset: usize, size: u64 },
    File(Place),
    Other,
}

/// Where a regular file's bytes are: its blocks one after the other from
/// `start`, each its size word, then its tail in a fragment
struct Place {
    size: u64,
    start: u64,
    blocks: Vec<u32>,
    fragment: Option<(u32, u32)>,
}

/// The tables, from the inode table to the end, and the superblock
struct Tables {
    s: Super,
    bytes: Vec<u8>,
}

impl Tables {
    fn unpack(&self, raw: &[u8], max: usize) -> Result<Vec<u8>, String> {
        if self.s.compression != LZ4 {
            let name = match self.s.compression {
                1 => "gzip",
                2 => "lzma",
                3 => "lzo",
                4 => "xz",
                6 => "zstd",
                _ => "unknown",
            };
            return Err(bad(&format!("{name}, not LZ4")));
        }
        lz4(raw, max)
    }

    /// `len` bytes of the metadata that starts in the block at `at`, from
    /// `offset` in it unpacked, across the blocks after it as needed
    fn meta(&self, at: u64, offset: usize, len: usize) -> Result<Vec<u8>, String> {
        let mut pos = at
            .checked_sub(self.s.inode_table)
            .and_then(|p| usize::try_from(p).ok())
            .filter(|&p| p < self.bytes.len())
            .ok_or_else(|| bad("a reference outside its tables"))?;
        let mut out = Vec::new();
        while out.len() < offset + len {
            let head = u16_at(&self.bytes, pos)?;
            let size = usize::from(head & !STORED_META);
            let raw = self.bytes.get(pos + 2..pos + 2 + size).ok_or_else(|| bad("a table ends early"))?;
            if size == 0 || size > METADATA {
                return Err(bad("a table's block"));
            }
            if head & STORED_META != 0 {
                out.extend_from_slice(raw);
            } else {
                out.extend(self.unpack(raw, METADATA)?);
            }
            pos += 2 + size;
        }
        Ok(out[offset..offset + len].to_vec())
    }

    fn inode(&self, reference: u64) -> Result<Inode, String> {
        self.inode_up_to(reference, MAX_FILE)
    }

    /// An inode, a regular file only up to `max_file` bytes (Other past it)
    fn inode_up_to(&self, reference: u64, max_file: u64) -> Result<Inode, String> {
        let at = self.s.inode_table + (reference >> 16);
        let off = (reference & 0xFFFF) as usize;
        if off >= METADATA || at >= self.s.dir_table {
            return Err(bad("an inode outside the inode table"));
        }
        let kind = u16_at(&self.meta(at, off, 16)?, 0)?;
        Ok(match kind {
            // A folder: where its listing is in the folder table, and its
            // size, 3 more than the listing's
            1 => {
                let d = self.meta(at, off, 32)?;
                Inode::Dir { block: u32_at(&d, 16)?.into(), size: u16_at(&d, 24)?.into(), offset: u16_at(&d, 26)?.into() }
            }
            8 => {
                let d = self.meta(at, off, 40)?;
                Inode::Dir { size: u32_at(&d, 20)?.into(), block: u32_at(&d, 24)?.into(), offset: u16_at(&d, 34)?.into() }
            }
            // A regular file: where its blocks start, its fragment, its size,
            // then each block's size word
            2 | 9 => {
                let (d, head) = if kind == 2 { (self.meta(at, off, 32)?, 32) } else { (self.meta(at, off, 56)?, 56) };
                let (start, fragment, frag_offset, size) = if kind == 2 {
                    (u32_at(&d, 16)?.into(), u32_at(&d, 20)?, u32_at(&d, 24)?, u32_at(&d, 28)?.into())
                } else {
                    (u64_at(&d, 16)?, u32_at(&d, 44)?, u32_at(&d, 48)?, u64_at(&d, 24)?)
                };
                if size > max_file {
                    return Ok(Inode::Other);
                }
                let bs = u64::from(self.s.block_size);
                let count = if fragment == NO_FRAGMENT { size.div_ceil(bs) } else { size / bs } as usize;
                let words = self.meta(at, off + head, count * 4)?;
                let blocks = words.chunks_exact(4).map(|w| u32::from_le_bytes(w.try_into().unwrap())).collect();
                Inode::File(Place { size, start, blocks, fragment: (fragment != NO_FRAGMENT).then_some((fragment, frag_offset)) })
            }
            _ => Inode::Other,
        })
    }

    /// A folder's names, each with its inode's reference
    fn entries(&self, block: u64, offset: usize, size: u64) -> Result<Vec<(Vec<u8>, u64)>, String> {
        let len = usize::try_from(size.checked_sub(3).ok_or_else(|| bad("a folder's size"))?)
            .ok()
            .filter(|&l| l <= MAX_TABLES as usize)
            .ok_or_else(|| bad("a folder's size"))?;
        if len == 0 {
            return Ok(Vec::new());
        }
        if offset >= METADATA {
            return Err(bad("a folder's listing"));
        }
        let data = self.meta(self.s.dir_table + block, offset, len)?;
        let mut out = Vec::new();
        let mut p = 0;
        // Runs of names whose inodes share a metadata block: a header, then
        // each name's offset in that block, its type and its name
        while p < data.len() {
            let count = u32_at(&data, p)? as usize + 1;
            let start = u64::from(u32_at(&data, p + 4)?);
            p += 12;
            if count > 256 {
                return Err(bad("a folder's listing"));
            }
            for _ in 0..count {
                let offset = u64::from(u16_at(&data, p)?);
                let name_len = usize::from(u16_at(&data, p + 6)?) + 1;
                let name = data.get(p + 8..p + 8 + name_len).ok_or_else(|| bad("a folder's listing"))?;
                out.push((name.to_vec(), (start << 16) | offset));
                p += 8 + name_len;
            }
        }
        Ok(out)
    }

    /// The folder at `path` from the root: its entries, or None when a name
    /// on the way isn't there
    fn folder(&self, path: &[&str]) -> Result<Option<Vec<(Vec<u8>, u64)>>, String> {
        let mut reference = self.s.root;
        for (i, name) in path.iter().enumerate() {
            let Inode::Dir { block, offset, size } = self.inode(reference)? else {
                return Err(bad(&format!("/{} is not a folder", path[..i].join("/"))));
            };
            match self.entries(block, offset, size)?.into_iter().find(|(n, _)| n == name.as_bytes()) {
                Some((_, r)) => reference = r,
                None => return Ok(None),
            }
        }
        let Inode::Dir { block, offset, size } = self.inode(reference)? else {
            return Err(bad(&format!("/{} is not a folder", path.join("/"))));
        };
        self.entries(block, offset, size).map(Some)
    }

    /// The fragment `index`: where it starts, and its size word
    fn fragment(&self, index: u32) -> Result<(u64, u32), String> {
        if index >= self.s.fragments {
            return Err(bad("a fragment that is not in its table"));
        }
        let at = (self.s.fragment_table - self.s.inode_table) as usize + (index / 512) as usize * 8;
        let block = u64_at(&self.bytes, at)?;
        let e = self.meta(block, (index % 512) as usize * 16, 16)?;
        Ok((u64_at(&e, 0)?, u32_at(&e, 8)?))
    }
}

/// `n` bytes of `r` read past, `cancelled` asked and `progress` told between
/// pieces: `pos` is where `r` is, and goes on
fn skip(
    r: &mut dyn Read,
    pos: &mut u64,
    to: u64,
    total: u64,
    progress: &mut dyn FnMut(u64, u64),
    cancelled: &dyn Fn() -> bool,
) -> Result<(), String> {
    let mut buf = vec![0u8; 1 << 20];
    while *pos < to {
        if cancelled() {
            return Err("cancelled".into());
        }
        let want = (to - *pos).min(buf.len() as u64) as usize;
        let n = r.read(&mut buf[..want]).map_err(|e| format!("Reading the image: {e}"))?;
        if n == 0 {
            return Err("The image ended early.".into());
        }
        *pos += n as u64;
        progress(*pos, total);
    }
    Ok(())
}

fn take(r: &mut dyn Read, pos: &mut u64, n: u64) -> Result<Vec<u8>, String> {
    let mut v = vec![0u8; n as usize];
    r.read_exact(&mut v).map_err(|e| match e.kind() {
        io::ErrorKind::UnexpectedEof => "The image ended early.".to_string(),
        _ => format!("Reading the image: {e}"),
    })?;
    *pos += n;
    Ok(v)
}

/// The files in the folder at `path` whose names end with `suffix`, each
/// with its bytes, in the folder's order; None when there is no such folder.
/// The squashfs is at byte `at` of what `open` reads, and `len` bytes at
/// most (its partition's). `progress` hears the bytes read in each pass and
/// how far that pass goes.
pub fn files_in(
    open: Open,
    at: u64,
    len: u64,
    path: &[&str],
    suffix: &str,
    progress: &mut dyn FnMut(u64, u64),
    cancelled: &dyn Fn() -> bool,
) -> Result<Option<Vec<(String, Vec<u8>)>>, String> {
    // The first pass: the superblock, then the tables at the end
    let mut r = open().map_err(|e| format!("Opening the image: {e}"))?;
    let mut pos = 0;
    skip(&mut *r, &mut pos, at, at + 96, progress, cancelled)?;
    let s = superblock(&take(&mut *r, &mut pos, 96)?, len)?;
    let end = at + s.bytes_used;
    skip(&mut *r, &mut pos, at + s.inode_table, end, progress, cancelled)?;
    let bytes = take(&mut *r, &mut pos, s.bytes_used - s.inode_table)?;
    progress(end, end);
    drop(r);
    let t = Tables { s, bytes };

    let Some(entries) = t.folder(path)? else { return Ok(None) };
    let mut files = Vec::new();
    let mut total = 0;
    for (name, reference) in entries {
        if !name.ends_with(suffix.as_bytes()) {
            continue;
        }
        let name = String::from_utf8(name).map_err(|_| bad("a name that is not UTF-8"))?;
        match t.inode(reference)? {
            Inode::File(place) => {
                total += place.size;
                files.push((name, place));
            }
            _ => return Err(bad(&format!("/{}/{name} is not a file this installer can read", path.join("/")))),
        }
        if total > MAX_TOTAL {
            return Err(bad("its files are too big"));
        }
    }

    // Where each one's bytes are: its blocks, and its fragment's block
    let mut wanted: BTreeMap<u64, u32> = BTreeMap::new();
    let mut fragments = Vec::new();
    let outside = || bad("a block outside its data");
    for (_, place) in &files {
        let mut start = place.start;
        for &word in &place.blocks {
            let size = word & (STORED - 1);
            if size > 0 {
                wanted.insert(start, size);
            }
            start = start.checked_add(u64::from(size)).ok_or_else(outside)?;
        }
        let fragment = place.fragment.map(|(index, offset)| t.fragment(index).map(|f| (f, offset))).transpose()?;
        if let Some(((start, word), _)) = fragment {
            wanted.insert(start, word & (STORED - 1));
        }
        fragments.push(fragment);
    }
    for (&start, &size) in &wanted {
        let end = start.checked_add(u64::from(size)).ok_or_else(outside)?;
        if size == 0 || size > t.s.block_size || start < 96 || end > t.s.inode_table {
            return Err(outside());
        }
    }

    // The second pass, as far as the last of them
    let last = wanted.iter().next_back().map_or(0, |(&s, &n)| at + s + u64::from(n));
    let mut raw: BTreeMap<u64, Vec<u8>> = BTreeMap::new();
    if !wanted.is_empty() {
        let mut r = open().map_err(|e| format!("Opening the image: {e}"))?;
        let mut pos = 0;
        let mut prev_end = 0;
        for (&start, &size) in &wanted {
            // Two blocks never overlap
            if start < prev_end {
                return Err(bad("blocks that overlap"));
            }
            skip(&mut *r, &mut pos, at + start, last, progress, cancelled)?;
            raw.insert(start, take(&mut *r, &mut pos, u64::from(size))?);
            prev_end = start + u64::from(size);
        }
        progress(last, last);
    }

    // Each file's bytes: its blocks unpacked, then its tail from its fragment
    let bs = u64::from(t.s.block_size);
    let block_of = |start: u64, word: u32, want: u64| -> Result<Vec<u8>, String> {
        let size = word & (STORED - 1);
        if size == 0 {
            return Ok(vec![0; want as usize]);
        }
        let stored = &raw[&start];
        let out = if word & STORED != 0 { stored.clone() } else { t.unpack(stored, t.s.block_size as usize)? };
        Ok(out)
    };
    let mut out = Vec::new();
    for ((name, place), fragment) in files.into_iter().zip(fragments) {
        let mut bytes = Vec::with_capacity(place.size as usize);
        let mut start = place.start;
        for &word in &place.blocks {
            let want = (place.size - bytes.len() as u64).min(bs);
            let block = block_of(start, word, want)?;
            if block.len() as u64 != want {
                return Err(bad(&format!("{name}'s blocks")));
            }
            bytes.extend(block);
            start = start.saturating_add(u64::from(word & (STORED - 1)));
        }
        if let Some(((start, word), offset)) = fragment {
            let tail = place.size - bytes.len() as u64;
            let block = block_of(start, word, 0)?;
            let piece = block
                .get(offset as usize..(offset as u64 + tail) as usize)
                .ok_or_else(|| bad(&format!("{name}'s fragment")))?;
            bytes.extend_from_slice(piece);
        }
        if bytes.len() as u64 != place.size {
            return Err(bad(&format!("{name}'s size")));
        }
        out.push((name, bytes));
    }
    Ok(Some(out))
}

/// A file this large or more in a folder read whole as a tree is no
/// card's: a system's biggest are a few MB
const MAX_TREE_FILE: u64 = 1 << 32;
/// A tree's names at most: ZyperOS's card folder holds about 800
const MAX_TREE_NODES: usize = 100_000;

/// What a folder read whole holds, parents before what is in them, each
/// folder's names in its order: paths from that folder
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Node {
    Dir(Vec<String>),
    File(Vec<String>, u64),
}

/// Where a tree's files' bytes go: (its node, offset in it, bytes)
pub type Sink<'a> = &'a mut dyn FnMut(usize, u64, &[u8]) -> Result<(), String>;

/// A folder's whole tree, read from the image's tables, with where each
/// file's bytes are; `stream` reads them.
pub struct Tree {
    t: Tables,
    at: u64,
    pub nodes: Vec<Node>,
    places: Vec<Option<Place>>,
}

/// The folder at `path` in the squashfs at byte `at` of what `open` reads
/// (`len` bytes at most, its partition's), and everything in it, at any
/// depth: folders and regular files, and nothing else, which a card's exFAT
/// couldn't hold. None when there is no such folder. One pass, to the end of
/// the squashfs's tables; `progress` hears it.
pub fn tree(
    open: Open,
    at: u64,
    len: u64,
    path: &[&str],
    progress: &mut dyn FnMut(u64, u64),
    cancelled: &dyn Fn() -> bool,
) -> Result<Option<Tree>, String> {
    let mut r = open().map_err(|e| format!("Opening the image: {e}"))?;
    let mut pos = 0;
    skip(&mut *r, &mut pos, at, at + 96, progress, cancelled)?;
    let s = superblock(&take(&mut *r, &mut pos, 96)?, len)?;
    let end = at + s.bytes_used;
    skip(&mut *r, &mut pos, at + s.inode_table, end, progress, cancelled)?;
    let bytes = take(&mut *r, &mut pos, s.bytes_used - s.inode_table)?;
    progress(end, end);
    drop(r);
    let t = Tables { s, bytes };
    let Some(top) = t.folder(path)? else { return Ok(None) };

    let mut nodes = Vec::new();
    let mut places = Vec::new();
    // Depth first, each folder's names in its order: a stack of what is
    // left of each folder on the way down
    type Left = std::vec::IntoIter<(Vec<u8>, u64)>;
    let mut stack: Vec<(Vec<String>, Left)> = vec![(Vec::new(), top.into_iter())];
    while let Some((dir, rest)) = stack.last_mut() {
        let Some((name, reference)) = rest.next() else {
            stack.pop();
            continue;
        };
        let name = String::from_utf8(name).map_err(|_| bad("a name that is not UTF-8"))?;
        let mut path = dir.clone();
        path.push(name);
        if nodes.len() >= MAX_TREE_NODES {
            return Err(bad("a folder with too many files"));
        }
        match t.inode_up_to(reference, MAX_TREE_FILE)? {
            Inode::Dir { block, offset, size } => {
                nodes.push(Node::Dir(path.clone()));
                places.push(None);
                let inner = t.entries(block, offset, size)?;
                stack.push((path, inner.into_iter()));
            }
            Inode::File(place) => {
                nodes.push(Node::File(path, place.size));
                places.push(Some(place));
            }
            Inode::Other => {
                return Err(bad(&format!("{} is not a folder or a file", path.join("/"))));
            }
        }
    }
    Ok(Some(Tree { t, at, nodes, places }))
}

impl Tree {
    /// Every file's bytes, block by block in the order they are in the
    /// image, as `sink(node, offset in the file, bytes)`: a block whole, or
    /// a file's tail from its fragment; zeros for a sparse block. One pass
    /// over the image, as far as the last block; `progress` hears it.
    pub fn stream(
        &self,
        open: Open,
        sink: Sink,
        progress: &mut dyn FnMut(u64, u64),
        cancelled: &dyn Fn() -> bool,
    ) -> Result<(), String> {
        let t = &self.t;
        let bs = u64::from(t.s.block_size);
        let outside = || bad("a block outside its data");
        // Each block's start: its size word, and who takes what of it (a
        // block two files share, as mksquashfs keeps duplicates, goes to both)
        struct Take {
            node: usize,
            at: u64,
            from: usize,
            len: usize,
        }
        let mut wanted: BTreeMap<u64, (u32, Vec<Take>)> = BTreeMap::new();
        let mut want = |start: u64, word: u32, take: Take| -> Result<(), String> {
            let e = wanted.entry(start).or_insert((word, Vec::new()));
            if e.0 != word {
                return Err(bad("blocks that overlap"));
            }
            e.1.push(take);
            Ok(())
        };
        for (node, place) in self.places.iter().enumerate() {
            let Some(place) = place else { continue };
            let mut start = place.start;
            let mut done = 0u64;
            for &word in &place.blocks {
                let len = (place.size - done).min(bs);
                let size = word & (STORED - 1);
                if size == 0 {
                    sink(node, done, &vec![0u8; len as usize])?;
                } else {
                    want(start, word, Take { node, at: done, from: 0, len: len as usize })?;
                }
                start = start.checked_add(u64::from(size)).ok_or_else(outside)?;
                done += len;
            }
            if let Some((index, offset)) = place.fragment {
                let (start, word) = t.fragment(index)?;
                let len = (place.size - done) as usize;
                want(start, word, Take { node, at: done, from: offset as usize, len })?;
                done += len as u64;
            }
            if done != place.size {
                return Err(bad("a file's blocks"));
            }
        }
        let mut prev_end = 0;
        for (&start, &(word, _)) in &wanted {
            let size = word & (STORED - 1);
            let end = start.checked_add(u64::from(size)).ok_or_else(outside)?;
            if size == 0 || size > t.s.block_size || start < 96 || end > t.s.inode_table || start < prev_end {
                return Err(outside());
            }
            prev_end = end;
        }
        let Some((&last_start, &(last_word, _))) = wanted.iter().next_back() else { return Ok(()) };
        let last = self.at + last_start + u64::from(last_word & (STORED - 1));
        let mut r = open().map_err(|e| format!("Opening the image: {e}"))?;
        let mut pos = 0;
        for (&start, (word, takes)) in &wanted {
            skip(&mut *r, &mut pos, self.at + start, last, progress, cancelled)?;
            let raw = take(&mut *r, &mut pos, u64::from(word & (STORED - 1)))?;
            let block = if word & STORED != 0 { raw } else { t.unpack(&raw, t.s.block_size as usize)? };
            for k in takes {
                let piece = block.get(k.from..k.from + k.len).ok_or_else(|| bad("a block shorter than its file says"))?;
                sink(k.node, k.at, piece)?;
            }
        }
        progress(last, last);
        Ok(())
    }
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;
    use std::io::Cursor;

    /// A squashfs from testdata/squashfs (its make.sh says how each was
    /// made, with the mksquashfs the Brick's image is made with)
    pub(crate) fn fixture(name: &str) -> Vec<u8> {
        std::fs::read(format!("{}/testdata/squashfs/{name}", env!("CARGO_MANIFEST_DIR"))).unwrap()
    }

    fn read(fs: &[u8], path: &[&str], suffix: &str) -> Result<Option<Vec<(String, Vec<u8>)>>, String> {
        // At an offset in a bigger stream, as a partition is in an image
        let mut image = vec![0x5Au8; 3 << 20];
        image.extend_from_slice(fs);
        image.extend(vec![0u8; 1 << 20]);
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(image.clone()))) };
        files_in(&open, 3 << 20, (fs.len() + (1 << 20)) as u64, path, suffix, &mut |_, _| {}, &|| false)
    }

    const LISTS: [&str; 4] = ["usr", "share", "zyperos", "closed"];

    fn text(files: &[(String, Vec<u8>)]) -> Vec<(String, String)> {
        files.iter().map(|(n, b)| (n.clone(), String::from_utf8(b.clone()).unwrap())).collect()
    }

    #[test]
    fn reads_the_lists_as_the_image_has_them() {
        for f in ["v111.sqfs", "v111-nofrag.sqfs", "v111-plain.sqfs"] {
            let lists = text(&read(&fixture(f), &LISTS, ".list").unwrap().unwrap());
            let names: Vec<&str> = lists.iter().map(|(n, _)| n.as_str()).collect();
            assert_eq!(names, ["pvr-ge8300.list", "xr829-firmware.list"], "{f}");
            assert_eq!(lists[0].1.len(), 2387, "{f}");
            assert_eq!(lists[1].1.len(), 1027, "{f}");
            assert!(lists[0].1.starts_with("8984 09aad21b26c0fefe-libEGL.so 09aad21b26c0fefe35cc"), "{f}");
            assert!(lists[1].1.ends_with("/board/allwinner/a133/fsoverlay/lib/firmware/fw_xr829.bin\n"), "{f}");
        }
        let old = text(&read(&fixture("v110.sqfs"), &LISTS, ".list").unwrap().unwrap());
        assert_eq!(old[1], ("xr829-firmware.list".into(), "2184 boot_xr829.bin\n174624 fw_xr829.bin\n744 sdd_xr829.bin\n312944 fw_xr829_bt.bin\n".into()));
    }

    #[test]
    fn a_file_over_several_blocks_and_a_big_folder() {
        // 400 lines of 40 bytes: four 4 KB blocks and a tail, in a fragment
        // or a short last block; and the folder of 700 is an extended one,
        // its listing over more than one metadata block
        let want: String = (0..400).map(|i| format!("line {i:04} of a file over several blocks\n")).collect();
        for f in ["v111.sqfs", "v111-nofrag.sqfs", "v111-plain.sqfs"] {
            let got = read(&fixture(f), &["usr", "bin"], ".txt").unwrap().unwrap();
            assert_eq!(text(&got), vec![("big.txt".to_string(), want.clone())], "{f}");
            let filler = read(&fixture(f), &["usr", "lib", "filler"], "").unwrap().unwrap();
            assert_eq!(filler.len(), 700, "{f}");
            assert_eq!(text(&filler[699..]), vec![("f699".to_string(), "filler 699\n".to_string())], "{f}");
        }
    }

    /// A tree read whole, and its files' bytes put together from stream
    fn whole(fs: &[u8], path: &[&str]) -> Result<Option<(Vec<Node>, Vec<Vec<u8>>)>, String> {
        let mut image = vec![0x5Au8; 3 << 20];
        image.extend_from_slice(fs);
        image.extend(vec![0u8; 1 << 20]);
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(image.clone()))) };
        let Some(tree) = tree(&open, 3 << 20, (fs.len() + (1 << 20)) as u64, path, &mut |_, _| {}, &|| false)? else {
            return Ok(None);
        };
        let mut bytes: Vec<Vec<u8>> = tree
            .nodes
            .iter()
            .map(|n| match n {
                Node::File(_, size) => vec![0xEE; *size as usize],
                Node::Dir(_) => Vec::new(),
            })
            .collect();
        let mut seen = vec![0u64; bytes.len()];
        tree.stream(
            &open,
            &mut |node, at, piece| {
                bytes[node][at as usize..at as usize + piece.len()].copy_from_slice(piece);
                seen[node] += piece.len() as u64;
                Ok(())
            },
            &mut |_, _| {},
            &|| false,
        )?;
        for (n, node) in tree.nodes.iter().enumerate() {
            if let Node::File(p, size) = node {
                assert_eq!(seen[n], *size, "{p:?} given whole, once");
            }
        }
        Ok(Some((tree.nodes, bytes)))
    }

    #[test]
    fn a_folder_read_whole() {
        let want: String = (0..400).map(|i| format!("line {i:04} of a file over several blocks\n")).collect();
        for f in ["v111.sqfs", "v111-nofrag.sqfs", "v111-plain.sqfs"] {
            let (nodes, bytes) = whole(&fixture(f), &["usr"]).unwrap().unwrap();
            let s = |p: &[&str]| p.iter().map(|x| x.to_string()).collect::<Vec<_>>();
            // Parents first, each folder in its order
            assert_eq!(nodes[0], Node::Dir(s(&["bin"])), "{f}");
            assert_eq!(nodes[1], Node::File(s(&["bin", "big.txt"]), want.len() as u64), "{f}");
            assert_eq!(bytes[1], want.as_bytes(), "{f}");
            let filler = nodes.iter().position(|n| *n == Node::Dir(s(&["lib", "filler"]))).unwrap();
            assert!(nodes.iter().position(|n| *n == Node::Dir(s(&["lib"]))).unwrap() < filler, "{f}");
            assert_eq!(nodes[filler + 700], Node::File(s(&["lib", "filler", "f699"]), 11), "{f}");
            assert_eq!(bytes[filler + 700], b"filler 699\n", "{f}");
            // Every file as files_in reads it
            let lists = read(&fixture(f), &LISTS, ".list").unwrap().unwrap();
            let (n2, b2) = whole(&fixture(f), &LISTS).unwrap().unwrap();
            assert_eq!(n2.len(), lists.len(), "{f}");
            for ((name, b), (node, got)) in lists.iter().zip(n2.iter().zip(b2)) {
                assert_eq!(node, &Node::File(vec![name.clone()], b.len() as u64), "{f}");
                assert_eq!(&got, b, "{f}");
            }
        }
        assert!(whole(&fixture("v111.sqfs"), &["no", "such"]).unwrap().is_none());
        assert!(whole(&fixture("v111-gzip.sqfs"), &["usr"]).unwrap_err().contains("gzip"));
    }

    #[test]
    fn no_folder_is_none() {
        assert_eq!(read(&fixture("v105.sqfs"), &LISTS, ".list").unwrap(), None);
        assert_eq!(read(&fixture("v111.sqfs"), &["usr", "nothing"], "").unwrap(), None);
        // A file on the way is not a folder
        let e = read(&fixture("v111.sqfs"), &["etc", "zyperos", "system", "x"], "").unwrap_err();
        assert!(e.contains("is not a folder"), "{e}");
    }

    #[test]
    fn says_what_it_cannot_read() {
        let e = read(&fixture("v111-gzip.sqfs"), &LISTS, ".list").unwrap_err();
        assert!(e.contains("gzip, not LZ4"), "{e}");
        let e = read(&[0u8; 4096], &LISTS, ".list").unwrap_err();
        assert!(e.contains("no squashfs"), "{e}");
        // Bigger than its partition, as an image cut short would be
        let fs = fixture("v111.sqfs");
        let image = fs.clone();
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(image.clone()))) };
        let e = files_in(&open, 0, fs.len() as u64 - 1, &LISTS, ".list", &mut |_, _| {}, &|| false).unwrap_err();
        assert!(e.contains("bigger than its partition"), "{e}");
        // A stream that ends inside it
        let short = fs[..fs.len() - 100].to_vec();
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(short.clone()))) };
        let e = files_in(&open, 0, fs.len() as u64, &LISTS, ".list", &mut |_, _| {}, &|| false).unwrap_err();
        assert!(e.contains("ended early"), "{e}");
    }

    #[test]
    fn any_damage_is_an_error_never_a_panic() {
        // Every byte of the superblock, and every 5th of the tables, changed
        // in turn: some still read (a time, a name's case), none panics or
        // reads past its stream
        let fs = fixture("v111.sqfs");
        let s = superblock(&fs[..96], fs.len() as u64).unwrap();
        for at in (0..96).chain((s.inode_table as usize..fs.len()).step_by(5)) {
            for x in [0x01u8, 0xFF] {
                let mut damaged = fs.clone();
                damaged[at] ^= x;
                let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(damaged.clone()))) };
                let _ = files_in(&open, 0, fs.len() as u64, &LISTS, ".list", &mut |_, _| {}, &|| false);
            }
        }
    }

    #[test]
    fn cancelled_stops_it() {
        let fs = fixture("v111.sqfs");
        let mut image = vec![0u8; 8 << 20];
        image.extend_from_slice(&fs);
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(image.clone()))) };
        let e = files_in(&open, 8 << 20, fs.len() as u64, &LISTS, ".list", &mut |_, _| {}, &|| true).unwrap_err();
        assert_eq!(e, "cancelled");
    }

    #[test]
    fn progress_goes_to_each_passs_end() {
        let fs = fixture("v111.sqfs");
        let mut image = vec![0u8; 3 << 20];
        image.extend_from_slice(&fs);
        let open = || -> io::Result<Box<dyn Read + Send>> { Ok(Box::new(Cursor::new(image.clone()))) };
        let mut seen = Vec::new();
        files_in(&open, 3 << 20, fs.len() as u64, &LISTS, ".list", &mut |d, t| seen.push((d, t)), &|| false).unwrap();
        // The first pass ends at the squashfs's end, the second at the lists'
        // fragment, before its tables; neither goes past where it says
        let end = (3 << 20) + superblock(&fs[..96], fs.len() as u64).unwrap().bytes_used;
        let tables = (3 << 20) + superblock(&fs[..96], fs.len() as u64).unwrap().inode_table;
        assert!(seen.iter().all(|&(d, t)| d <= t));
        let ends: Vec<_> = seen.iter().filter(|(d, t)| d == t).map(|&(_, t)| t).collect();
        assert_eq!(ends.first(), Some(&end));
        assert!(ends.len() == 2 && ends[1] <= tables, "{ends:?}");
    }

    #[test]
    fn lz4_blocks() {
        // Literals alone
        assert_eq!(lz4(&[0x30, b'a', b'b', b'c'], 16).unwrap(), b"abc");
        // "ab" then a match 2 back for 6: it overlaps what it copies
        assert_eq!(lz4(&[0x22, b'a', b'b', 2, 0, 0x00], 16).unwrap(), b"abababab");
        // Long lengths: 15 + 255 + 3 literals
        let mut src = vec![0xF0, 255, 3];
        src.extend(vec![b'x'; 273]);
        assert_eq!(lz4(&src, 300).unwrap(), vec![b'x'; 273]);
        // Back before the start, back 0, more than allowed, cut short
        assert!(lz4(&[0x12, b'a', 2, 0, 0x00], 16).is_err());
        assert!(lz4(&[0x12, b'a', 0, 0, 0x00], 16).is_err());
        assert!(lz4(&[0x30, b'a', b'b', b'c'], 2).is_err());
        assert!(lz4(&[0x50, b'a'], 16).is_err());
        assert!(lz4(&[], 16).is_err());
    }
}
