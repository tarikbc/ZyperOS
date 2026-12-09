// The Brick's closed files (closed.rs): their names on the card, where they
// are published and their sums, from plastron's one list of them
// (buildroot/board/brick/closed-files.txt), so the installer fetches and
// checks exactly what plastron's build checks, make brick-fetch fetches and
// System Update fetches. A line: package, path in the package's folder,
// SHA-256, name on the card, URL.
fn closed_list() {
    use std::fmt::Write as _;
    const LIST: &str = "../../plastron/buildroot/board/brick/closed-files.txt";
    println!("cargo:rerun-if-changed={LIST}");
    let text = std::fs::read_to_string(LIST).unwrap_or_else(|e| panic!("reading {LIST}: {e}"));
    let mut out = String::from("pub const LIST: &[ClosedFile] = &[\n");
    for line in text.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#')) {
        let f: Vec<&str> = line.split_whitespace().collect();
        let [_package, path, sum, name, url] = f[..] else { panic!("{LIST}: not five fields: {line}") };
        let own = path.rsplit('/').next().expect("a name");
        // The name on the card is the sum's first 16 digits and the file's
        // own name (plastron's closed-files.sh verify says the same)
        assert!(sum.len() == 64 && sum.bytes().all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b)), "{LIST}: not a SHA-256: {line}");
        assert_eq!(name, format!("{}-{own}", &sum[..16]), "{LIST}: the name on the card: {line}");
        assert!(url.starts_with("https://"), "{LIST}: not an https URL: {line}");
        writeln!(out, "    ClosedFile {{ name: {name:?}, url: {url:?}, sha256: {sum:?} }},").unwrap();
    }
    out.push_str("];\n");
    let dest = std::path::Path::new(&std::env::var("OUT_DIR").unwrap()).join("closed_list.rs");
    std::fs::write(dest, out).unwrap();
}

fn main() {
    closed_list();
    // Windows runs the installer as administrator: see windows-app.manifest
    let windows = tauri_build::WindowsAttributes::new().app_manifest(include_str!("windows-app.manifest"));
    tauri_build::try_build(tauri_build::Attributes::new().windows_attributes(windows))
        .expect("tauri build step failed");
}
