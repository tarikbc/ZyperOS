use std::path::PathBuf;

fn main() {
    // The installer's ffmpeg (shrink.rs), built by installer/tools/ffmpeg.sh
    // for the target, goes inside its program: none on Android
    let target = std::env::var("TARGET").unwrap();
    if !target.contains("android") {
        let exe = if target.contains("windows") { "ffmpeg.exe" } else { "ffmpeg" };
        let manifest = PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").unwrap());
        let ff = manifest.join("ffmpeg").join(&target).join(exe);
        if !ff.is_file() {
            panic!("{} isn't built: run installer/tools/ffmpeg.sh {target}", ff.display());
        }
        println!("cargo:rerun-if-changed={}", ff.display());
        println!("cargo:rustc-env=ZYPEROS_FFMPEG={}", ff.display());
    }
    // Windows runs the installer as administrator: see windows-app.manifest
    let windows = tauri_build::WindowsAttributes::new().app_manifest(include_str!("windows-app.manifest"));
    tauri_build::try_build(tauri_build::Attributes::new().windows_attributes(windows))
        .expect("tauri build step failed");
}
