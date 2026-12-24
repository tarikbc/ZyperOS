// Several files opened at once: over a network share each open waits on the
// server, so one at a time a look is mostly waiting (games.rs, audio.rs).

use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::mpsc;
use std::time::Duration;

/// How many files are opened at once
pub const AT_ONCE: usize = 8;

/// `work` done on each of `items`, AT_ONCE at a time, by threads of their
/// own (never rayon's, which compress). `done` hears of each as it ends, on
/// this thread. The results in the items' order: None for those not begun
/// when `stop` said so
pub fn each<T: Sync, R: Send>(items: &[T], stop: &dyn Fn() -> bool, work: impl Fn(&T) -> R + Sync, mut done: impl FnMut(&T)) -> Vec<Option<R>> {
    let mut out: Vec<Option<R>> = items.iter().map(|_| None).collect();
    let (next, stopped) = (AtomicUsize::new(0), AtomicBool::new(false));
    let kept = crate::kept::store();
    std::thread::scope(|s| {
        let (tell, told) = mpsc::channel();
        for _ in 0..at_once().min(items.len()) {
            let (tell, next, stopped, work, kept) = (tell.clone(), &next, &stopped, &work, kept.clone());
            s.spawn(move || {
                crate::kept::use_store(kept);
                while !stopped.load(Ordering::Relaxed) {
                    let i = next.fetch_add(1, Ordering::Relaxed);
                    let Some(item) = items.get(i) else { break };
                    if tell.send((i, work(item))).is_err() {
                        break;
                    }
                }
            });
        }
        drop(tell);
        loop {
            match told.recv_timeout(Duration::from_millis(50)) {
                Ok((i, r)) => {
                    out[i] = Some(r);
                    done(&items[i]);
                }
                Err(mpsc::RecvTimeoutError::Timeout) => {}
                // (each thread ended: all done, stopped, or one panicked, which the scope passes on)
                Err(mpsc::RecvTimeoutError::Disconnected) => break,
            }
            if stop() {
                stopped.store(true, Ordering::Relaxed);
            }
        }
    });
    out
}

#[cfg(not(test))]
fn at_once() -> usize {
    AT_ONCE
}

/// (a real share timed with another number: ZYPEROS_AT_ONCE)
#[cfg(test)]
fn at_once() -> usize {
    std::env::var("ZYPEROS_AT_ONCE").ok().and_then(|n| n.parse().ok()).unwrap_or(AT_ONCE)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn in_order_and_stopped() {
        let items: Vec<usize> = (0..200).collect();
        let mut n = 0;
        let r = each(&items, &|| false, |i| i * 2, |_| n += 1);
        assert_eq!(n, 200);
        assert!(r.iter().enumerate().all(|(i, v)| *v == Some(i * 2)));
        // stopped after the first is heard of: some never begun, none half done
        let heard = std::cell::Cell::new(0);
        let r = each(&items, &|| heard.get() > 0, |i| { std::thread::sleep(Duration::from_millis(5)); *i }, |_| heard.set(heard.get() + 1));
        assert!(r.iter().any(|v| v.is_none()));
        assert_eq!(r.iter().filter(|v| v.is_some()).count(), heard.get());
        assert!(each(&Vec::<u8>::new(), &|| false, |i| *i, |_| ()).is_empty());
    }
}
