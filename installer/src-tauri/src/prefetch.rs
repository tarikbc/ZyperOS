//! The ZyperOS image downloaded and checked while the player is still
//! choosing: started once the handheld is picked (the page's `prefetch`), so
//! a write that comes later finds it ready, or waits for the rest of it, and
//! doesn't begin with the download (main.rs, source).
//!
//! One download at a time, for one image (`Device::image`: handhelds an image
//! carries share it). A pick of another handheld, an image file chosen
//! instead, or the installer quitting stops it, and its folder goes with
//! it: nothing is kept between runs. A write that takes it owns its folder
//! from then on, and removes it after, as it does its own download's.

use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Condvar, Mutex};

use serde::Serialize;

use crate::cards::Device;
use crate::writer::Progress;

/// What the page shows for it, in its status line ("prefetch" events)
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Status {
    /// The image's handheld ("brick")
    pub image: &'static str,
    /// ZyperOS's version, once GitHub said it ("1.1.1"); empty before
    pub version: String,
    pub done: u64,
    pub total: u64,
    /// Downloaded, and it matched its checksum
    pub ready: bool,
    /// Why it stopped, if it did by itself (not stopped by a pick)
    pub error: Option<String>,
}

/// How a download is made (main.rs: release::download into `dir`): told
/// the version once known, then how far it got; returns the image's path.
/// Its own `cancelled` says when to give up
pub type Fetch = Box<dyn FnOnce(&Path, &dyn Fn(&str), &dyn Fn(u64, u64), &dyn Fn() -> bool) -> Result<PathBuf, String> + Send>;
/// The page told of a change
pub type Report = Arc<dyn Fn(Status) + Send + Sync>;

#[derive(Default)]
pub struct Prefetch {
    job: Mutex<Option<Job>>,
    /// The version of the image a write last took, for give_back
    taken: Mutex<String>,
    /// Stopped downloads' threads, for a test to wait for
    #[cfg(test)]
    stopped: Mutex<Vec<std::thread::JoinHandle<()>>>,
}

struct Job {
    image: Device,
    dir: PathBuf,
    shared: Arc<Shared>,
    thread: std::thread::JoinHandle<()>,
}

struct Shared {
    state: Mutex<State>,
    /// Each step of the download, and its end, for a write waiting on it
    changed: Condvar,
    cancel: AtomicBool,
}

#[derive(Default)]
struct State {
    version: String,
    done: u64,
    total: u64,
    outcome: Option<Result<PathBuf, String>>,
}

fn status(image: Device, st: &State) -> Status {
    Status {
        image: image.id(),
        version: st.version.clone(),
        done: st.done,
        total: st.total,
        ready: matches!(st.outcome, Some(Ok(_))),
        error: match &st.outcome {
            Some(Err(e)) => Some(e.clone()),
            _ => None,
        },
    }
}

impl Prefetch {
    /// Starts the download of `image` into `dir` (a fresh private folder,
    /// main.rs's private_dir), unless that one is already coming or here:
    /// then the page is told where it stands. Another image's stops first.
    /// One that failed is begun again
    pub fn start(&self, image: Device, dir: impl FnOnce() -> Result<PathBuf, String>, fetch: Fetch, report: Report) -> Result<(), String> {
        let mut job = self.job.lock().unwrap();
        if let Some(j) = job.as_ref().filter(|j| j.image == image) {
            let st = j.shared.state.lock().unwrap();
            if !matches!(st.outcome, Some(Err(_))) {
                report(status(image, &st));
                return Ok(());
            }
        }
        if let Some(old) = job.take() {
            self.end(old);
        }
        let dir = dir()?;
        let shared = Arc::new(Shared { state: Mutex::new(State::default()), changed: Condvar::new(), cancel: AtomicBool::new(false) });
        let (mine, folder) = (shared.clone(), dir.clone());
        let thread = std::thread::spawn(move || {
            let (shared, dir) = (mine, folder);
            // To the page five times a second, and at once at a change of state
            let last = Mutex::new(None::<std::time::Instant>);
            let tell = |st: &State, now: bool| {
                let mut l = last.lock().unwrap();
                if now || l.is_none_or(|t| t.elapsed().as_millis() >= 200) {
                    report(status(image, st));
                    *l = Some(std::time::Instant::now());
                }
            };
            let version = |v: &str| {
                let mut st = shared.state.lock().unwrap();
                st.version = v.to_string();
                tell(&st, true);
            };
            let progress = |done: u64, total: u64| {
                let mut st = shared.state.lock().unwrap();
                st.done = done;
                st.total = total;
                shared.changed.notify_all();
                tell(&st, false);
            };
            let cancelled = || shared.cancel.load(Ordering::Relaxed);
            let got = fetch(&dir, &version, &progress, &cancelled);
            // Its folder removed here, once nothing writes in it any more,
            // when it was stopped or failed; else a stop removes it (stop),
            // or the write that takes it does. The outcome set under the
            // lock a stop takes, so one of the two removes it, never both
            let mut st = shared.state.lock().unwrap();
            if shared.cancel.load(Ordering::Relaxed) {
                remove(&dir);
                st.outcome = Some(Err("cancelled".into()));
            } else {
                if got.is_err() {
                    remove(&dir);
                }
                st.outcome = Some(got);
                tell(&st, true);
            }
            shared.changed.notify_all();
        });
        *job = Some(Job { image, dir, shared, thread });
        Ok(())
    }

    /// Stops the download, if there is one; its folder goes, now if it had
    /// finished, else as its thread ends
    pub fn stop(&self) {
        if let Some(job) = self.job.lock().unwrap().take() {
            self.end(job);
        }
    }

    /// The installer quitting: stopped, and its folder removed now, as the
    /// thread may not get to it before the process ends
    pub fn quit(&self) {
        if let Some(job) = self.job.lock().unwrap().take() {
            let dir = job.dir.clone();
            self.end(job);
            remove(&dir);
        }
    }

    fn end(&self, job: Job) {
        {
            let st = job.shared.state.lock().unwrap();
            job.shared.cancel.store(true, Ordering::Relaxed);
            job.shared.changed.notify_all();
            // finished (or failed, already removed): nothing writes in it
            if matches!(st.outcome, Some(Ok(_))) {
                remove(&job.dir);
            }
        }
        #[cfg(test)]
        self.stopped.lock().unwrap().push(job.thread);
        #[cfg(not(test))]
        drop(job.thread);
    }

    /// Every stopped download's thread ended
    #[cfg(test)]
    fn settle(&self) {
        for t in self.stopped.lock().unwrap().drain(..) {
            t.join().unwrap();
        }
    }

    /// A write stopped (main.rs, cancel): one waiting here (take) sees it
    pub fn wake(&self) {
        if let Some(j) = self.job.lock().unwrap().as_ref() {
            let _held = j.shared.state.lock().unwrap();
            j.shared.changed.notify_all();
        }
    }

    /// `image`'s download's file, once it is downloaded and checked, left
    /// for the write: None before then, or for another image
    pub fn ready(&self, image: Device) -> Option<PathBuf> {
        let job = self.job.lock().unwrap();
        let j = job.as_ref().filter(|j| j.image == image)?;
        let st = j.shared.state.lock().unwrap();
        match &st.outcome {
            Some(Ok(p)) => Some(p.clone()),
            _ => None,
        }
    }

    /// The image for a write: `image`'s download, waited for if it is still
    /// coming (its progress the write's own), then the write's, with its
    /// folder (path, folder). None when there is none for that image, or it
    /// failed: the write downloads it itself. A write stopped while waiting
    /// stops the download too
    pub fn take(&self, image: Device, progress: &mut dyn FnMut(Progress), cancel: &AtomicBool) -> Option<Result<(PathBuf, PathBuf), String>> {
        let (shared, dir) = match self.job.lock().unwrap().as_ref() {
            Some(j) if j.image == image => (j.shared.clone(), j.dir.clone()),
            _ => return None,
        };
        let mut st = shared.state.lock().unwrap();
        loop {
            match &st.outcome {
                Some(Err(_)) => return None,
                Some(Ok(_)) => break,
                None => {}
            }
            if cancel.load(Ordering::Relaxed) {
                drop(st);
                self.stop();
                return Some(Err("cancelled".into()));
            }
            progress(Progress::Downloading { done: st.done, total: st.total });
            st = shared.changed.wait(st).unwrap();
        }
        let Some(Ok(path)) = st.outcome.take() else { unreachable!("an outcome, checked above") };
        *self.taken.lock().unwrap() = st.version.clone();
        drop(st);
        // The write's now: forgotten here, so no stop removes its folder
        let mut job = self.job.lock().unwrap();
        if job.as_ref().is_some_and(|j| Arc::ptr_eq(&j.shared, &shared)) {
            *job = None;
        }
        Some(Ok((path, dir)))
    }
}

impl Prefetch {
    /// A write that took `image`'s download and failed gives it back,
    /// downloaded and checked still, for the next try (a New Install goes
    /// back to Review then): ready at once, as if just downloaded. Unless
    /// another download has begun since: then its folder goes
    pub fn give_back(&self, image: Device, path: PathBuf, dir: PathBuf) {
        let mut job = self.job.lock().unwrap();
        if job.is_some() {
            remove(&dir);
            return;
        }
        let bytes = std::fs::metadata(&path).map(|m| m.len()).unwrap_or(0);
        let version = self.taken.lock().unwrap().clone();
        let state = State { version, done: bytes, total: bytes, outcome: Some(Ok(path)) };
        let shared = Arc::new(Shared { state: Mutex::new(state), changed: Condvar::new(), cancel: AtomicBool::new(false) });
        *job = Some(Job { image, dir, shared, thread: std::thread::spawn(|| {}) });
    }
}

/// PortMaster's full installer, downloaded into the installer's cache
/// folder from the moment it is selected (the page's `pm_prefetch`), as the
/// image is from the handheld's pick: the same download a job makes
/// (portmaster::fetch), which keeps the file and goes on from what one cut
/// off left. Deselected, it stops, what came kept for the next. One
/// download at a time: a job waits for one going (wait) before its own
/// fetch, which then finds the file whole, or goes on from where it ended
pub static PORTMASTER: PmPrefetch = PmPrefetch { job: Mutex::new(None) };

pub struct PmPrefetch {
    job: Mutex<Option<Arc<PmShared>>>,
}

struct PmShared {
    state: Mutex<PmState>,
    changed: Condvar,
    cancel: AtomicBool,
}

#[derive(Default)]
struct PmState {
    version: String,
    done: u64,
    total: u64,
    /// Ended: Ok, or why not
    outcome: Option<Result<(), String>>,
}

/// What the page shows for it ("pm-prefetch" events)
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct PmStatus {
    pub version: String,
    pub done: u64,
    pub total: u64,
    pub ready: bool,
    pub error: Option<String>,
}

fn pm_status(st: &PmState) -> PmStatus {
    PmStatus {
        version: st.version.clone(),
        done: st.done,
        total: st.total,
        ready: matches!(st.outcome, Some(Ok(()))),
        error: match &st.outcome {
            Some(Err(e)) if e != "cancelled" => Some(e.clone()),
            _ => None,
        },
    }
}

/// How PortMaster is downloaded (main.rs: portmaster::latest, then fetch):
/// told the version once known, then how far it got
pub type PmFetch = Box<dyn FnOnce(&dyn Fn(&str), &dyn Fn(u64, u64), &dyn Fn() -> bool) -> Result<(), String> + Send>;
pub type PmReport = Arc<dyn Fn(PmStatus) + Send + Sync>;

impl PmPrefetch {
    /// Starts it, unless it is coming or here already: then the page is
    /// told where it stands. One stopped and not yet ended is waited for
    /// first, so two never write the same file; one that failed is begun
    /// again
    pub fn start(&self, fetch: PmFetch, report: PmReport) {
        let mut job = self.job.lock().unwrap();
        if let Some(j) = job.as_ref() {
            let mut st = j.state.lock().unwrap();
            if !j.cancel.load(Ordering::SeqCst) && !matches!(st.outcome, Some(Err(_))) {
                report(pm_status(&st));
                return;
            }
            while st.outcome.is_none() {
                st = j.changed.wait(st).unwrap();
            }
        }
        let shared = Arc::new(PmShared { state: Mutex::new(PmState::default()), changed: Condvar::new(), cancel: AtomicBool::new(false) });
        let mine = shared.clone();
        std::thread::spawn(move || {
            let shared = mine;
            let last = Mutex::new(None::<std::time::Instant>);
            let tell = |st: &PmState, now: bool| {
                let mut l = last.lock().unwrap();
                if now || l.is_none_or(|t| t.elapsed().as_millis() >= 200) {
                    report(pm_status(st));
                    *l = Some(std::time::Instant::now());
                }
            };
            let version = |v: &str| {
                let mut st = shared.state.lock().unwrap();
                st.version = v.to_string();
                tell(&st, true);
            };
            let progress = |done: u64, total: u64| {
                let mut st = shared.state.lock().unwrap();
                st.done = done;
                st.total = total;
                shared.changed.notify_all();
                tell(&st, false);
            };
            let cancelled = || shared.cancel.load(Ordering::Relaxed);
            let got = fetch(&version, &progress, &cancelled);
            let mut st = shared.state.lock().unwrap();
            st.outcome = Some(if shared.cancel.load(Ordering::Relaxed) { Err("cancelled".into()) } else { got });
            tell(&st, true);
            shared.changed.notify_all();
        });
        *job = Some(shared);
    }

    /// Deselected: it stops at its next piece, what came kept
    pub fn stop(&self) {
        if let Some(j) = self.job.lock().unwrap().as_ref() {
            let _held = j.state.lock().unwrap();
            j.cancel.store(true, Ordering::SeqCst);
            j.changed.notify_all();
        }
    }

    /// A job's own fetch about to begin: one going waited for, its progress
    /// the job's. The job stopped while waiting stops it too
    pub fn wait(&self, progress: &mut dyn FnMut(Progress), cancel: &AtomicBool) -> Result<(), String> {
        let Some(j) = self.job.lock().unwrap().clone() else { return Ok(()) };
        let mut st = j.state.lock().unwrap();
        while st.outcome.is_none() {
            if cancel.load(Ordering::Relaxed) {
                j.cancel.store(true, Ordering::SeqCst);
                while st.outcome.is_none() {
                    st = j.changed.wait(st).unwrap();
                }
                return Err("cancelled".into());
            }
            progress(Progress::PortMaster { done: st.done, total: st.total });
            st = j.changed.wait(st).unwrap();
        }
        Ok(())
    }

    /// A job stopped (main.rs, cancel): one waiting here sees it
    pub fn wake(&self) {
        if let Some(j) = self.job.lock().unwrap().as_ref() {
            let _held = j.state.lock().unwrap();
            j.changed.notify_all();
        }
    }
}

/// A download's folder removed. One already gone (a failed download
/// removes its own file) is not an error; another is said, as nothing can
/// be done about it here
fn remove(dir: &Path) {
    if let Err(e) = std::fs::remove_dir_all(dir) {
        if e.kind() != std::io::ErrorKind::NotFound {
            log_line!("removing the download {}: {e}", dir.display());
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::cards::dev;
    use std::sync::mpsc;

    fn folder(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyperos-prefetch-test-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn quiet() -> Report {
        Arc::new(|_| {})
    }

    /// A download that goes as far as the test says: each message a step,
    /// None the end
    fn stepped(steps: mpsc::Receiver<Option<u64>>) -> Fetch {
        Box::new(move |dir, version, progress, cancelled| {
            version("1.1.1");
            let path = dir.join("zyperos.img.xz");
            std::fs::write(&path, b"image").unwrap();
            while let Ok(Some(done)) = steps.recv() {
                if cancelled() {
                    return Err("cancelled".into());
                }
                progress(done, 100);
            }
            if cancelled() { Err("cancelled".into()) } else { Ok(path) }
        })
    }

    #[test]
    fn a_write_waits_for_the_rest_and_takes_the_folder() {
        let p = Prefetch::default();
        let dir = folder("wait");
        let (tx, rx) = mpsc::channel();
        p.start(dev("brick"), || Ok(dir.clone()), stepped(rx), quiet()).unwrap();
        let feed = std::thread::spawn(move || {
            for d in [10, 60, 100] {
                tx.send(Some(d)).unwrap();
            }
            tx.send(None).unwrap();
        });
        let mut seen = Vec::new();
        let got = p.take(dev("brick"), &mut |pr| if let Progress::Downloading { done, .. } = pr { seen.push(done) }, &AtomicBool::new(false));
        feed.join().unwrap();
        let (path, d) = got.expect("there is one").expect("it finished");
        assert_eq!(d, dir);
        assert!(path.is_file(), "the image is there for the write");
        assert!(seen.windows(2).all(|w| w[0] <= w[1]), "the write's progress counts up: {seen:?}");
        // the write's now: a stop leaves it
        p.stop();
        assert!(dir.is_dir(), "a stop after the take does not remove the write's folder");
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn another_handheld_or_a_stop_removes_it() {
        let p = Prefetch::default();
        let a = folder("a");
        let (tx, rx) = mpsc::channel();
        p.start(dev("brick"), || Ok(a.clone()), stepped(rx), quiet()).unwrap();
        tx.send(Some(5)).unwrap();
        // another image: the first stops, its folder goes
        let b = folder("b");
        let (tx2, rx2) = mpsc::channel::<Option<u64>>();
        p.start(dev("pixel2"), || Ok(b.clone()), stepped(rx2), quiet()).unwrap();
        drop(tx);
        p.settle();
        assert!(!a.exists(), "the first handheld's download was removed");
        assert!(p.take(dev("brick"), &mut |_| {}, &AtomicBool::new(false)).is_none(), "none for the first handheld now");
        p.stop();
        drop(tx2);
        p.settle();
        assert!(!b.exists(), "a stop removes the folder");
    }

    #[test]
    fn a_failed_write_gives_it_back_ready_for_the_next() {
        let p = Prefetch::default();
        let dir = folder("back");
        let (tx, rx) = mpsc::channel();
        p.start(dev("brick"), || Ok(dir.clone()), stepped(rx), quiet()).unwrap();
        tx.send(None).unwrap();
        let (path, d) = p.take(dev("brick"), &mut |_| {}, &AtomicBool::new(false)).unwrap().unwrap();
        p.give_back(dev("brick"), path.clone(), d);
        // the page asks again: told it's ready, with its version, and no
        // download begun
        let told = Arc::new(Mutex::new(Vec::new()));
        let t = told.clone();
        p.start(dev("brick"), || panic!("no new folder"), Box::new(|_, _, _, _| panic!("no new download")), Arc::new(move |s| t.lock().unwrap().push(s))).unwrap();
        let told = told.lock().unwrap();
        assert!(told.len() == 1 && told[0].ready && told[0].version == "1.1.1", "ready at once: {told:?}");
        assert_eq!(p.ready(dev("brick")), Some(path.clone()));
        // the next write takes it, without waiting
        let (again, d) = p.take(dev("brick"), &mut |_| {}, &AtomicBool::new(false)).unwrap().unwrap();
        assert_eq!(again, path);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn given_back_after_another_began_it_goes() {
        let p = Prefetch::default();
        let a = folder("back-a");
        let (tx, rx) = mpsc::channel();
        p.start(dev("brick"), || Ok(a.clone()), stepped(rx), quiet()).unwrap();
        tx.send(None).unwrap();
        let (path, d) = p.take(dev("brick"), &mut |_| {}, &AtomicBool::new(false)).unwrap().unwrap();
        let b = folder("back-b");
        let (tx2, rx2) = mpsc::channel::<Option<u64>>();
        p.start(dev("pixel2"), || Ok(b.clone()), stepped(rx2), quiet()).unwrap();
        p.give_back(dev("brick"), path, d);
        assert!(!a.exists(), "the old one's folder is removed");
        assert!(p.ready(dev("brick")).is_none());
        p.stop();
        drop(tx2);
        p.settle();
    }

    #[test]
    fn a_failed_one_leaves_the_write_to_download() {
        let p = Prefetch::default();
        let dir = folder("fail");
        let (tx, rx) = mpsc::channel();
        p.start(dev("brick"), || Ok(dir.clone()), Box::new(move |_, _, _, _| { rx.recv().unwrap(); Err("GitHub did not answer.".into()) }), quiet()).unwrap();
        tx.send(()).unwrap();
        // the write waits until it ended, then downloads it itself
        assert!(p.take(dev("brick"), &mut |_| {}, &AtomicBool::new(false)).is_none(), "the write downloads it itself");
        assert!(!dir.exists(), "a failed download's folder is removed");
    }

    #[test]
    fn a_write_stopped_while_waiting_stops_the_download() {
        let p = Arc::new(Prefetch::default());
        let dir = folder("cancel");
        let (tx, rx) = mpsc::channel();
        p.start(dev("brick"), || Ok(dir.clone()), stepped(rx), quiet()).unwrap();
        let cancel = Arc::new(AtomicBool::new(false));
        let (p2, c2) = (p.clone(), cancel.clone());
        let (waiting_tx, waiting_rx) = mpsc::channel();
        let waiter = std::thread::spawn(move || p2.take(dev("brick"), &mut |_| { let _ = waiting_tx.send(()); }, &c2));
        // the write is waiting (it said how far the download got), then stopped
        waiting_rx.recv().unwrap();
        cancel.store(true, Ordering::Relaxed);
        p.wake();
        let got = waiter.join().unwrap();
        assert_eq!(got, Some(Err("cancelled".into())));
        // the download sees the stop at its next step
        let _ = tx.send(Some(50));
        drop(tx);
        p.settle();
        assert!(!dir.exists(), "the download stopped with the write, its folder gone");
    }

    #[test]
    fn asked_again_for_the_same_one_it_goes_on() {
        let p = Prefetch::default();
        let dir = folder("again");
        let (tx, rx) = mpsc::channel();
        p.start(dev("brick"), || Ok(dir.clone()), stepped(rx), quiet()).unwrap();
        let told = Arc::new(Mutex::new(Vec::new()));
        let t = told.clone();
        // a second ask starts nothing: its folder is never made
        p.start(dev("brick"), || panic!("no second folder"), Box::new(|_, _, _, _| panic!("no second download")), Arc::new(move |s| t.lock().unwrap().push(s))).unwrap();
        assert_eq!(told.lock().unwrap().len(), 1, "the page is told where it stands");
        p.stop();
        drop(tx);
        p.settle();
        assert!(!dir.exists(), "a stopped download's folder goes when its thread ends");
    }
}
