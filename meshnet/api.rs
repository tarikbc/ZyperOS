// SPDX-License-Identifier: GPL-3.0-only
//! The four things asked of Nord's service, as Nord's own Linux client asks
//! them (nordvpn-linux, core/mesh.go). One try each: when to ask again is
//! main.rs's.

use base64::prelude::{Engine, BASE64_STANDARD};
use reqwest::{
    blocking::{Client, RequestBuilder},
    header::AUTHORIZATION,
    StatusCode,
};
use serde::Deserialize;
use serde_json::json;
use std::time::Duration;

pub const NORD: &str = "https://api.nordvpn.com/v1";

const TIMEOUT: Duration = Duration::from_secs(20);

// nordvpn-linux, core/errors.go
const MACHINES_FULL: i64 = 101120;
const PEERS_FULL: i64 = 101121;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ApiError {
    /// The token is wrong, or it ended
    Token,
    /// The account has as many devices as Nord allows
    Full,
    /// Nord does not know this machine: the player took it off their network
    Gone,
    /// No answer
    Offline,
    /// Any other answer
    Service,
}

pub struct Api {
    base: String,
    client: Client,
}

impl Api {
    pub fn new(base: &str) -> Api {
        Api {
            base: base.to_owned(),
            client: Client::builder()
                .timeout(TIMEOUT)
                .build()
                .unwrap_or_default(),
        }
    }

    /// This handheld on the player's network: its name for the later requests
    pub fn register(&self, token: &str, name: &str, public_key: &str) -> Result<String, ApiError> {
        #[derive(Deserialize)]
        struct Machine {
            identifier: String,
        }
        let ask = self
            .client
            .post(format!("{}/meshnet/machines", self.base))
            .json(&json!({
                "public_key": public_key,
                "hardware_identifier": format!("{public_key}.{name}"),
                "os": "linux",
                "os_version": "ZyperOS",
                "endpoints": [],
                "traffic_routing_supported": false,
            }));
        let answer = send(token, ask)?;
        serde_json::from_str::<Machine>(&answer)
            .map(|m| m.identifier)
            .map_err(|_| ApiError::Service)
    }

    /// The name the player's other devices show for it
    pub fn rename(&self, token: &str, id: &str, name: &str) -> Result<(), ApiError> {
        let ask = self.client.patch(self.machine(id)).json(&json!({
            "nickname": name,
            "endpoints": [],
            "traffic_routing_supported": false,
        }));
        send(token, ask).map(|_| ())
    }

    /// The player's devices, as libtelio reads them
    pub fn map(&self, token: &str, id: &str) -> Result<String, ApiError> {
        send(token, self.client.get(format!("{}/map", self.machine(id))))
    }

    pub fn unregister(&self, token: &str, id: &str) -> Result<(), ApiError> {
        send(token, self.client.delete(self.machine(id))).map(|_| ())
    }

    fn machine(&self, id: &str) -> String {
        format!("{}/meshnet/machines/{id}", self.base)
    }
}

fn send(token: &str, ask: RequestBuilder) -> Result<String, ApiError> {
    let auth = format!("Basic {}", BASE64_STANDARD.encode(format!("token:{token}")));
    let answer = ask
        .header(AUTHORIZATION, auth)
        .send()
        .map_err(|_| ApiError::Offline)?;
    let status = answer.status();
    let body = answer.text().map_err(|_| ApiError::Offline)?;
    if status.is_success() {
        return Ok(body);
    }
    Err(match status {
        StatusCode::UNAUTHORIZED => ApiError::Token,
        StatusCode::NOT_FOUND => ApiError::Gone,
        _ if matches!(code(&body), Some(MACHINES_FULL | PEERS_FULL)) => ApiError::Full,
        _ => ApiError::Service,
    })
}

fn code(body: &str) -> Option<i64> {
    serde_json::from_str::<serde_json::Value>(body).ok()?["errors"]["code"].as_i64()
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::Value;
    use std::{
        io::{BufRead, BufReader},
        net::TcpListener,
        process::{Child, Command, Stdio},
    };

    struct Fake(Child, String);

    impl Drop for Fake {
        fn drop(&mut self) {
            let _ = self.0.kill();
            let _ = self.0.wait();
        }
    }

    impl Fake {
        fn new() -> Fake {
            let mut child = Command::new("python3")
                .arg(concat!(
                    env!("CARGO_MANIFEST_DIR"),
                    "/../tools/nord-fake.py"
                ))
                .stdout(Stdio::piped())
                .spawn()
                .unwrap();
            let mut port = String::new();
            BufReader::new(child.stdout.take().unwrap())
                .read_line(&mut port)
                .unwrap();
            Fake(child, format!("http://127.0.0.1:{}", port.trim()))
        }

        fn api(&self) -> Api {
            Api::new(&format!("{}/v1", self.1))
        }

        fn asked(&self) -> Vec<Value> {
            reqwest::blocking::get(format!("{}/asked", self.1))
                .unwrap()
                .json()
                .unwrap()
        }
    }

    fn token(kind: &str) -> String {
        kind.repeat(64)
    }

    #[test]
    fn a_machine_joins_reads_its_list_and_leaves() {
        let fake = Fake::new();
        let api = fake.api();
        let id = api.register(&token("a"), "pixel-2", "cHVibGlj").unwrap();
        api.rename(&token("a"), &id, "pixel-2-7f2a").unwrap();
        let map: Value = serde_json::from_str(&api.map(&token("a"), &id).unwrap()).unwrap();
        assert_eq!(map["identifier"], id.as_str());
        assert_eq!(map["nickname"], "pixel-2-7f2a");
        assert_eq!(map["peers"].as_array().unwrap().len(), 2);
        api.unregister(&token("a"), &id).unwrap();
        assert_eq!(api.map(&token("a"), &id), Err(ApiError::Gone));

        let asked = fake.asked();
        let what: Vec<String> = asked
            .iter()
            .map(|a| {
                format!(
                    "{} {}",
                    a["method"].as_str().unwrap(),
                    a["path"].as_str().unwrap()
                )
                .replace(&id, "ID")
            })
            .collect();
        assert_eq!(
            what,
            [
                "POST /v1/meshnet/machines",
                "PATCH /v1/meshnet/machines/ID",
                "GET /v1/meshnet/machines/ID/map",
                "DELETE /v1/meshnet/machines/ID",
                "GET /v1/meshnet/machines/ID/map"
            ]
        );
        // Nord's own form of the header, written out here and not made by the code under test
        let auth = format!("Basic dG9rZW46{}", "YWFh".repeat(21) + "YQ==");
        assert!(
            asked.iter().all(|a| a["auth"] == auth.as_str()),
            "{:?}",
            asked
        );
        assert_eq!(asked[0]["body"]["public_key"], "cHVibGlj");
        assert_eq!(asked[0]["body"]["os"], "linux");
        assert_eq!(asked[0]["body"]["os_version"], "ZyperOS");
        assert_eq!(asked[0]["body"]["traffic_routing_supported"], false);
    }

    #[test]
    fn each_refusal_is_told_apart() {
        let fake = Fake::new();
        let api = fake.api();
        assert_eq!(api.register(&token("b"), "n", "k"), Err(ApiError::Token));
        assert_eq!(api.register(&token("c"), "n", "k"), Err(ApiError::Full));
        assert_eq!(api.register(&token("d"), "n", "k"), Err(ApiError::Service));
        assert_eq!(api.map(&token("a"), "no-such-id"), Err(ApiError::Gone));
    }

    #[test]
    fn nobody_there_is_offline() {
        let port = TcpListener::bind("127.0.0.1:0")
            .unwrap()
            .local_addr()
            .unwrap()
            .port();
        let api = Api::new(&format!("http://127.0.0.1:{port}/v1"));
        assert_eq!(api.register(&token("a"), "n", "k"), Err(ApiError::Offline));
    }
}
