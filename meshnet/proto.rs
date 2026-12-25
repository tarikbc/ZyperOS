// SPDX-License-Identifier: GPL-3.0-only
//! The lines between ZyperOS and this program: one JSON object a line, on the
//! socket ZyperOS gave it. ZyperOS sends what the player did; this program
//! answers with its whole status, at each change.

use serde::{Deserialize, Serialize};

/// The longest line read. A token is 64 characters.
pub const LINE_MAX: usize = 4096;

#[derive(Debug, PartialEq, Eq)]
pub enum Cmd {
    /// The player gave a token: join with it
    Token(String),
    /// Ask for the device list now
    Refresh,
    /// The handheld changed its network
    Network,
    /// Leave the player's network and forget it
    SignOut,
    Quit,
    Bad,
}

pub fn command(line: &str) -> Cmd {
    #[derive(Deserialize)]
    #[serde(tag = "do", rename_all = "lowercase")]
    enum Line {
        Token { token: String },
        Refresh,
        Network,
        SignOut,
        Quit,
    }
    if line.len() > LINE_MAX {
        return Cmd::Bad;
    }
    match serde_json::from_str(line) {
        Ok(Line::Token { token }) => Cmd::Token(token),
        Ok(Line::Refresh) => Cmd::Refresh,
        Ok(Line::Network) => Cmd::Network,
        Ok(Line::SignOut) => Cmd::SignOut,
        Ok(Line::Quit) => Cmd::Quit,
        Err(_) => Cmd::Bad,
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum State {
    /// Not signed in, or the token was refused before the first join
    #[default]
    NeedToken,
    Joining,
    Up,
    /// The token ended: the devices of the last list still connect
    KnownOnly,
    Failed,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum Why {
    #[default]
    #[serde(rename = "")]
    None,
    /// Nord refused the token
    Token,
    /// Nord did not answer
    Offline,
    /// Nord answered with an error
    Service,
    /// The kernel gave no tunnel
    Tunnel,
    /// The account has as many devices as Nord allows
    Full,
    /// The player took this handheld off their network in Nord's app
    Removed,
}

#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize)]
pub struct Me {
    pub name: String,
    pub addr: String,
}

#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize)]
pub struct Device {
    pub name: String,
    pub addr: String,
    pub os: String,
    pub online: bool,
    /// When this handheld last had it connected (unix time), 0 never
    pub seen: i64,
}

#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize)]
pub struct Status {
    pub state: State,
    pub why: Why,
    #[serde(rename = "self")]
    pub me: Me,
    pub devices: Vec<Device>,
}

/// The status as its line, without the line's end
pub fn status(s: &Status) -> String {
    serde_json::to_string(s).unwrap_or_default()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_each_command() {
        assert_eq!(
            command(r#"{"do":"token","token":"ab12"}"#),
            Cmd::Token("ab12".into())
        );
        assert_eq!(command(r#"{"do":"refresh"}"#), Cmd::Refresh);
        assert_eq!(command(r#"{"do":"network"}"#), Cmd::Network);
        assert_eq!(command(r#"{"do":"signout"}"#), Cmd::SignOut);
        assert_eq!(command(r#"{"do":"quit"}"#), Cmd::Quit);
    }

    #[test]
    fn refuses_what_is_no_command() {
        for bad in [
            "",
            "nonsense",
            "{}",
            "[]",
            r#"{"do":"x"}"#,
            r#"{"do":"token"}"#,
            r#"{"do":"token","token":7}"#,
        ] {
            assert_eq!(command(bad), Cmd::Bad, "{bad}");
        }
        let long = format!(r#"{{"do":"token","token":"{}"}}"#, "a".repeat(LINE_MAX));
        assert_eq!(command(&long), Cmd::Bad);
    }

    #[test]
    fn a_status_is_one_line() {
        let s = Status {
            state: State::Up,
            why: Why::None,
            me: Me {
                name: "pixel-2".into(),
                addr: "100.101.7.42".into(),
            },
            devices: vec![Device {
                name: "den\npc \"x\"".into(),
                addr: "100.88.14.3".into(),
                os: "macos".into(),
                online: true,
                seen: 1797990000,
            }],
        };
        assert_eq!(
            status(&s),
            concat!(
                r#"{"state":"up","why":"","self":{"name":"pixel-2","addr":"100.101.7.42"},"#,
                r#""devices":[{"name":"den\npc \"x\"","addr":"100.88.14.3","os":"macos","online":true,"seen":1797990000}]}"#
            )
        );
    }

    #[test]
    fn each_state_and_reason_has_its_word() {
        let word = |state, why| {
            let v: serde_json::Value = serde_json::from_str(&status(&Status {
                state,
                why,
                ..Default::default()
            }))
            .unwrap();
            format!(
                "{} {}",
                v["state"].as_str().unwrap(),
                v["why"].as_str().unwrap()
            )
        };
        assert_eq!(word(State::NeedToken, Why::Token), "need_token token");
        assert_eq!(word(State::Joining, Why::Offline), "joining offline");
        assert_eq!(word(State::KnownOnly, Why::Token), "known_only token");
        assert_eq!(word(State::Failed, Why::Service), "failed service");
        assert_eq!(word(State::Failed, Why::Tunnel), "failed tunnel");
        assert_eq!(word(State::Failed, Why::Full), "failed full");
        assert_eq!(word(State::NeedToken, Why::Removed), "need_token removed");
    }
}
