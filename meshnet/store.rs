// SPDX-License-Identifier: GPL-3.0-only
//! What this handheld keeps between two starts, one file in its own folder on
//! the card (.userdata/<handheld>/mesh). The key and the last device list are
//! enough to connect again; the token is for a new list.

use serde::{Deserialize, Serialize};
use std::{
    collections::BTreeMap,
    fmt,
    fs::{self, OpenOptions},
    io::{self, Write},
    os::unix::fs::OpenOptionsExt,
    path::{Path, PathBuf},
};

#[derive(Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Store {
    /// The player's Nord access token, empty once it ended
    pub token: String,
    /// This handheld's own key, in base64
    pub secret_key: String,
    /// This handheld's name for Nord's service
    pub id: String,
    /// The last device list, as Nord wrote it
    pub map: String,
    /// A device's public key, and when it was last connected
    pub seen: BTreeMap<String, i64>,
}

/// Never what is in it: it is all secret or the player's own
impl fmt::Debug for Store {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str("Store")
    }
}

fn beside(path: &Path) -> PathBuf {
    let mut p = path.as_os_str().to_owned();
    p.push(".tmp");
    p.into()
}

impl Store {
    /// One that is not there, or not whole, is an empty one: the page then asks
    /// for a sign-in
    pub fn load(path: &Path) -> Store {
        fs::read(path)
            .ok()
            .and_then(|b| serde_json::from_slice(&b).ok())
            .unwrap_or_default()
    }

    /// Written beside it, on the card, then in its place: a cut leaves the old
    /// one whole
    pub fn save(&self, path: &Path) -> io::Result<()> {
        let tmp = beside(path);
        if let Some(dir) = path.parent() {
            fs::create_dir_all(dir)?;
        }
        let mut f = OpenOptions::new()
            .write(true)
            .create(true)
            .truncate(true)
            .mode(0o600)
            .open(&tmp)?;
        f.write_all(&serde_json::to_vec(self)?)?;
        f.sync_all()?;
        fs::rename(&tmp, path)
    }

    pub fn forget(path: &Path) -> io::Result<()> {
        for p in [beside(path), path.to_owned()] {
            match fs::remove_file(p) {
                Err(e) if e.kind() != io::ErrorKind::NotFound => return Err(e),
                _ => {}
            }
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::{fs, os::unix::fs::PermissionsExt, path::PathBuf};

    fn dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("zyper-meshnet-{}-{name}", std::process::id()));
        let _ = fs::remove_dir_all(&d);
        fs::create_dir_all(&d).unwrap();
        d
    }

    fn sample() -> Store {
        Store {
            token: "ab".repeat(32),
            secret_key: "c2VjcmV0".into(),
            id: "ff422477-ce42".into(),
            map: r#"{"identifier":"ff422477-ce42"}"#.into(),
            seen: [("key1".to_string(), 1797990000)].into(),
        }
    }

    #[test]
    fn comes_back_as_it_went() {
        let f = dir("round").join("meshnet.json");
        sample().save(&f).unwrap();
        assert_eq!(Store::load(&f), sample());
        assert_eq!(
            fs::metadata(&f).unwrap().permissions().mode() & 0o777,
            0o600
        );
    }

    #[test]
    fn makes_its_folder() {
        let f = dir("folder").join("a/b/meshnet.json");
        sample().save(&f).unwrap();
        assert_eq!(Store::load(&f), sample());
    }

    #[test]
    fn none_or_a_cut_one_is_a_new_start() {
        let f = dir("cut").join("meshnet.json");
        assert_eq!(Store::load(&f), Store::default());
        sample().save(&f).unwrap();
        let whole = fs::read(&f).unwrap();
        for n in 0..whole.len() {
            fs::write(&f, &whole[..n]).unwrap();
            assert_eq!(Store::load(&f), Store::default(), "cut at {n}");
        }
    }

    #[test]
    fn a_write_cut_short_keeps_the_old_one() {
        let d = dir("tmp");
        let f = d.join("meshnet.json");
        sample().save(&f).unwrap();
        fs::write(d.join("meshnet.json.tmp"), b"{\"tok").unwrap();
        assert_eq!(Store::load(&f), sample());
        let mut next = sample();
        next.id = "other".into();
        next.save(&f).unwrap();
        assert_eq!(Store::load(&f), next);
        assert!(!d.join("meshnet.json.tmp").exists());
    }

    #[test]
    fn a_debug_line_shows_no_secret() {
        let s = format!("{:?}", sample());
        for secret in [
            &sample().token,
            &sample().secret_key,
            &sample().id,
            &sample().map,
        ] {
            assert!(!s.contains(secret.as_str()), "{}", s);
        }
    }

    #[test]
    fn a_forgotten_one_leaves_nothing() {
        let f = dir("forget").join("meshnet.json");
        sample().save(&f).unwrap();
        Store::forget(&f).unwrap();
        assert!(!f.exists());
        Store::forget(&f).unwrap();
        assert_eq!(Store::load(&f), Store::default());
    }
}
