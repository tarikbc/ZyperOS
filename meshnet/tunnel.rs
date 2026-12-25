// SPDX-License-Identifier: GPL-3.0-only
//! mesh0, by Nord's own library (libtelio). It carries the player's devices
//! only: each has a route of its own, and the default route and the name
//! server stay as they are.

use crate::session::{Net, Peer};
use base64::prelude::{Engine, BASE64_STANDARD};
use std::process::{Command, Stdio};
use telio::{
    crypto::SecretKey,
    device::{Device, DeviceConfig},
    telio_model::{
        config::Config,
        features::{Features, PathType},
        mesh::NodeState,
    },
    telio_wg::AdapterType,
};

const NAME: &str = "mesh0";
const MTU: &str = "1420";
/// Where the library asks, through a relay's end of the tunnel, how the other
/// devices see this one (telio-wg, uapi.rs). It asks as any program does, so
/// with no way there no device is ever connected directly.
const STUN: &str = "100.64.0.4";
/// Straight from device to device where the networks allow it, and none of the
/// library's statistics (nurse and lana)
const FEATURES: &str = r#"{"direct":{},"nurse":null,"lana":null,"hide_user_data":true}"#;

pub struct Tunnel {
    device: Option<Device>,
}

impl Tunnel {
    pub fn new(news: Box<dyn Fn() + Send>) -> Tunnel {
        let device = serde_json::from_str::<Features>(FEATURES)
            .ok()
            .and_then(|features| Device::new(features, move |_| news(), None).ok());
        Tunnel { device }
    }
}

fn ip(args: &[&str]) -> bool {
    Command::new("ip")
        .args(args)
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()
        .is_ok_and(|s| s.success())
}

/// This one address into the tunnel, or no more
fn way(addr: &str, on: bool) -> bool {
    let what = if on { "replace" } else { "del" };
    ip(&["route", what, &format!("{addr}/32"), "dev", NAME])
}

impl Net for Tunnel {
    fn new_key(&mut self) -> String {
        BASE64_STANDARD.encode(SecretKey::gen().as_bytes())
    }

    fn public_of(&self, secret: &str) -> Option<String> {
        Some(secret.parse::<SecretKey>().ok()?.public().to_string())
    }

    fn up(&mut self, secret: &str, addr: &str) -> bool {
        let (Some(device), Ok(private_key)) = (self.device.as_mut(), secret.parse()) else {
            return false;
        };
        let config = DeviceConfig {
            private_key,
            adapter: AdapterType::NepTUN,
            name: Some(NAME.to_owned()),
            ..Default::default()
        };
        if device.start(config).is_err() {
            return false;
        }
        let up = ip(&["addr", "add", &format!("{addr}/32"), "dev", NAME])
            && ip(&["link", "set", NAME, "mtu", MTU, "up"])
            && way(STUN, true);
        if !up {
            device.stop();
        }
        up
    }

    fn set_map(&mut self, map: &str) -> bool {
        let (Some(device), Ok(config)) =
            (self.device.as_ref(), serde_json::from_str::<Config>(map))
        else {
            return false;
        };
        device.set_config(&Some(config)).is_ok()
    }

    fn route(&mut self, addr: &str, on: bool) -> bool {
        way(addr, on)
    }

    fn connected(&self) -> Vec<Peer> {
        self.device
            .as_ref()
            .and_then(|d| d.external_nodes().ok())
            .unwrap_or_default()
            .into_iter()
            .filter(|n| n.state == NodeState::Connected)
            .map(|n| Peer {
                key: n.public_key.to_string(),
                direct: n.path == PathType::Direct,
            })
            .collect()
    }

    fn network_changed(&mut self) {
        if let Some(device) = &self.device {
            let _ = device.notify_network_change();
        }
    }

    fn down(&mut self) {
        if let Some(device) = &mut self.device {
            device.stop();
        }
    }
}
