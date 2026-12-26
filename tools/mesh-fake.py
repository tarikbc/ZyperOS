#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stands in for a private network's program (meshnet/main.rs) in
tools/meshd-check.c: its arguments, its lines, no network at all.

What it does is in the token's first letter:
  a  joins and is up; b  refused; e  a second and a half to join;
  d  joins, then answers nothing: not the sign-out, not the end of its socket;
  r  joins, and at a refresh is taken off the player's network;
  x  joins, and at a refresh ends by itself.

MESH_FAKE_LOG is a file it writes what it was given to: its arguments, then
each line, with the token's letters after the first left out, and "heard" when
what it prints goes anywhere."""
import json
import os
import socket
import sys
import time

args = dict(zip(sys.argv[1::2], sys.argv[2::2]))
state = args["--state"]


def log(text):
    with open(os.environ["MESH_FAKE_LOG"], "a") as f:
        f.write(text + "\n")


def say(word, why="", devices=()):
    s.sendall((json.dumps({"state": word, "why": why,
                           "self": {"name": "pixel-2", "addr": "100.101.7.42"} if devices else {"name": "", "addr": ""},
                           "devices": list(devices)}, separators=(",", ":")) + "\n").encode())


def up():
    say("up", devices=[{"name": "den-pc", "addr": "100.88.14.3", "os": "macos", "online": True, "seen": 1797990000}])


def keep(token):
    os.makedirs(os.path.dirname(state), exist_ok=True)
    # Beside it, then in its place, as the program does: killed at any moment,
    # it leaves the whole sign-in before or the whole one after
    with open(state + ".tmp", "w") as f:
        f.write(token)
    os.replace(state + ".tmp", state)


log("args " + " ".join(sys.argv[1:]))
if not os.path.samestat(os.fstat(1), os.stat(os.devnull)):
    log("heard")
s = socket.socket(socket.AF_UNIX)
s.connect(args["--socket"])
token = open(state).read() if os.path.exists(state) else ""
if token:
    up()
else:
    say("need_token")
for line in s.makefile("r"):
    cmd = json.loads(line)
    do = cmd["do"]
    log(do + (" " + cmd["token"][0] if do == "token" else ""))
    if do == "token":
        token = cmd["token"]
        keep(token)
        say("joining")
        if token[0] == "b":
            say("need_token", "token")
            continue
        if token[0] == "e":
            time.sleep(1.5)
        up()
    elif token[:1] == "d":
        continue
    elif do == "signout":
        if os.path.exists(state):
            os.remove(state)
        say("need_token")
        log("left")
        sys.exit()
    elif do == "quit":
        break
    elif do == "refresh" and token[0] == "x":
        sys.exit(3)
    elif do == "refresh" and token[0] == "r":
        os.remove(state)
        say("need_token", "removed")
while token[:1] == "d":
    time.sleep(1)
log("quit")
