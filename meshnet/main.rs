// SPDX-License-Identifier: GPL-3.0-only
//! zyper-meshnet: this handheld on the player's own NordVPN Meshnet.
//!
//!     zyper-meshnet --socket PATH --state FILE --name NAME [--api URL]
//!
//! ZyperOS listens on PATH before it starts this program; the lines on it are
//! proto.rs's. Its log has how many devices are connected and which way, never
//! a name, an address or a key.
//! libtelio prints its tasks' names, and ZyperOS sends them nowhere.
//! --api is a stand-in for Nord's service (tools/nord-fake.py).

mod api;
mod proto;
mod run;
mod session;
mod store;
mod tunnel;

use std::{os::unix::net::UnixStream, path::Path, process::ExitCode};

fn main() -> ExitCode {
    std::panic::set_hook(Box::new(|p| {
        if let Some(at) = p.location() {
            eprintln!("zyper-meshnet: ended at {}:{}", at.file(), at.line());
        }
    }));
    let args: Vec<String> = std::env::args().skip(1).collect();
    let arg = |name: &str| {
        args.chunks_exact(2)
            .find(|a| a[0] == name)
            .map(|a| a[1].as_str())
    };
    let (Some(socket), Some(state), Some(name)) = (arg("--socket"), arg("--state"), arg("--name"))
    else {
        eprintln!("usage: zyper-meshnet --socket PATH --state FILE --name NAME [--api URL]");
        return ExitCode::from(2);
    };
    let Ok(stream) = UnixStream::connect(socket) else {
        eprintln!("zyper-meshnet: no socket");
        return ExitCode::FAILURE;
    };
    let api = api::Api::new(arg("--api").unwrap_or(api::NORD));
    run::run(stream, api, name, |news| {
        session::Session::new(tunnel::Tunnel::new(news), Path::new(state))
    });
    ExitCode::SUCCESS
}
