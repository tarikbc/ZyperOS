// The installer's log: what it used to say on stderr only, and its panics,
// kept in a file the player can send. A bundled app's stderr goes nowhere
// (a Mac app opened from Finder has it on /dev/null), so build 19's lines,
// its copy's times among them, were lost. Each run writes its own file in the
// app's log folder (Tauri's app_log_dir: ~/Library/Logs/<identifier> on a
// Mac); the last few runs are kept, each held to a small size.
//
// Lines said before the window is up (the log folder is known only then) wait
// in memory and go in first.

use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::{Instant, SystemTime, UNIX_EPOCH};

/// The runs kept: this one's file and the ones before it
pub const KEEP: usize = 5;
/// One run's file at most; past it one line says so and the rest is left out
pub const CAP: u64 = 8 << 20;
/// This run's file's name; those before it are installer.1.log and on
pub const NAME: &str = "installer.log";

struct Log {
    file: Option<std::fs::File>,
    path: Option<PathBuf>,
    /// Lines said before the file was opened
    early: Vec<String>,
    written: u64,
    full: bool,
}

static LOG: Mutex<Log> = Mutex::new(Log { file: None, path: None, early: Vec::new(), written: 0, full: false });
static START: std::sync::OnceLock<Instant> = std::sync::OnceLock::new();

/// Says `line` on stderr (as before, for a run from a terminal) and in the
/// log, with the time since the installer started
pub fn line(line: &str) {
    eprintln!("{line}");
    let at = START.get_or_init(Instant::now).elapsed();
    let text = format!("[{:>9.3}s] {line}\n", at.as_secs_f64());
    // (a panic while the lock was held leaves it poisoned: the log still
    // takes the lines after it)
    let mut log = LOG.lock().unwrap_or_else(|p| p.into_inner());
    if log.file.is_none() {
        log.early.push(text);
        return;
    }
    log.write(&text);
}

impl Log {
    fn write(&mut self, text: &str) {
        if self.full {
            return;
        }
        let Some(file) = self.file.as_mut() else { return };
        let (text, full) = if self.written + text.len() as u64 > CAP {
            ("[the log is full: the rest of this run is left out]\n", true)
        } else {
            (text, false)
        };
        // stderr has said it already; a log that can't be written has
        // nowhere else to say so
        match file.write_all(text.as_bytes()) {
            Ok(()) => self.written += text.len() as u64,
            Err(e) => {
                eprintln!("the log {}: {e}", self.path.as_deref().unwrap_or(Path::new("")).display());
                self.file = None;
                self.full = true;
                return;
            }
        }
        self.full = full;
    }
}

/// The log opened in `dir`: the runs before moved along (the oldest gone),
/// this run's file started, and the lines said so far written in it
pub fn open(dir: &Path) -> Result<PathBuf, String> {
    START.get_or_init(Instant::now);
    std::fs::create_dir_all(dir).map_err(|e| format!("Making {}: {e}", dir.display()))?;
    rotate(dir)?;
    let path = dir.join(NAME);
    let file = std::fs::File::create(&path).map_err(|e| format!("Making {}: {e}", path.display()))?;
    let mut log = LOG.lock().unwrap_or_else(|p| p.into_inner());
    log.file = Some(file);
    log.path = Some(path.clone());
    let since = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
    let head = format!("ZyperOS Installer {} on {} {}, started at {since} (seconds since 1970, UTC)\n",
                       env!("CARGO_PKG_VERSION"), std::env::consts::OS, std::env::consts::ARCH);
    log.write(&head);
    for text in std::mem::take(&mut log.early) {
        log.write(&text);
    }
    Ok(path)
}

/// installer.log becomes installer.1.log, and on; the KEEP-th goes
fn rotate(dir: &Path) -> Result<(), String> {
    let name = |n: usize| if n == 0 { dir.join(NAME) } else { dir.join(format!("installer.{n}.log")) };
    let oldest = name(KEEP - 1);
    match std::fs::remove_file(&oldest) {
        Ok(()) => {}
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
        Err(e) => return Err(format!("Removing {}: {e}", oldest.display())),
    }
    for n in (0..KEEP - 1).rev() {
        let (from, to) = (name(n), name(n + 1));
        match std::fs::rename(&from, &to) {
            Ok(()) => {}
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
            Err(e) => return Err(format!("Moving {} to {}: {e}", from.display(), to.display())),
        }
    }
    Ok(())
}

/// This run's log file, once it is open
pub fn path() -> Option<PathBuf> {
    LOG.lock().unwrap_or_else(|p| p.into_inner()).path.clone()
}

/// A panic's message, as Rust's own hook words it
pub fn panic_text(payload: &(dyn std::any::Any + Send)) -> String {
    payload.downcast_ref::<&str>().map(|s| s.to_string())
        .or_else(|| payload.downcast_ref::<String>().cloned())
        .unwrap_or_else(|| "(no message)".into())
}

/// Every panic, on any thread, in the log with where it happened and on
/// which thread, before Rust's own hook says it on stderr as before
pub fn hook_panics() {
    let before = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        let at = info.location().map(|l| format!("{}:{}:{}", l.file(), l.line(), l.column())).unwrap_or_else(|| "?".into());
        let thread = std::thread::current();
        let text = format!("panic on thread {} at {at}: {}", thread.name().unwrap_or("(unnamed)"), panic_text(info.payload()));
        let since = START.get_or_init(Instant::now).elapsed();
        let mut log = LOG.lock().unwrap_or_else(|p| p.into_inner());
        let line = format!("[{:>9.3}s] {text}\n", since.as_secs_f64());
        if log.file.is_none() {
            log.early.push(line);
        } else {
            log.write(&line);
        }
        drop(log);
        before(info);
    }));
}

/// Says a line in the installer's log (applog.rs), and on stderr
macro_rules! log_line {
    ($($arg:tt)*) => { $crate::applog::line(&format!($($arg)*)) };
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn rotation_keeps_the_last_runs() {
        let dir = std::env::temp_dir().join(format!("zyperos-applog-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        for run in 0..KEEP + 2 {
            rotate(&dir).unwrap();
            std::fs::write(dir.join(NAME), format!("run {run}")).unwrap();
        }
        let mut names: Vec<String> = std::fs::read_dir(&dir).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().into_owned()).collect();
        names.sort();
        assert_eq!(names.len(), KEEP);
        assert_eq!(std::fs::read_to_string(dir.join(NAME)).unwrap(), format!("run {}", KEEP + 1));
        assert_eq!(std::fs::read_to_string(dir.join(format!("installer.{}.log", KEEP - 1))).unwrap(), "run 2");
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
