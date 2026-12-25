#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A stand-in for the part of Nord's service that Meshnet asks: on 127.0.0.1,
with no account and no network. zyper-meshnet's tests and the virtual machine
use it (meshnet/api.rs, --api).

The token decides the answer: 64 times "a" works, "b" is refused (401), "c"
finds the account full (400, 101120), "d" gets a broken service (500). Any
other header than Basic base64("token:<token>") is refused as Nord does (400,
100106). GET /asked lists the requests so far, GET /peers/N gives every
later list N devices and GET /slow/S makes each later list take S seconds.

    python3 tools/nord-fake.py [PORT]       (0, the default: a free one, printed)"""
import base64
import json
import sys
import time
import uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

KEY = base64.b64encode(bytes(range(32))).decode()
MACHINES, ASKED, MORE, SLOW = {}, [], [2], [0]


def machine(ident, key, name, last, **more):
    return dict({"identifier": ident, "public_key": key, "hostname": f"{name}.nord", "nickname": "",
                 "os": "linux", "os_version": "", "ip_addresses": [f"100.64.0.{last}"], "endpoints": [],
                 "traffic_routing_supported": False}, **more)


def peers():
    names = [("den-pc", "macos"), ("phone", "ios"), ("server", "linux")]
    out = []
    for i in range(MORE[0]):
        name, system = names[i % 3]
        key = base64.b64encode(bytes([i + 1]) * 32).decode()
        out.append(machine(str(uuid.UUID(int=i + 1)), key, name if i < 3 else f"{name}-{i}", 100 + i, os=system,
                           is_local=True, user_email="", allow_incoming_connections=True,
                           allow_peer_send_files=True, peers=[]))
    return out


class Nord(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def answer(self, status, body=None):
        raw = b"" if body is None else json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def error(self, status, code, message):
        self.answer(status, {"errors": {"code": code, "message": message}})

    def do(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        if self.path == "/asked":
            return self.answer(200, ASKED)
        if self.path.startswith("/peers/"):
            MORE[0] = int(self.path[7:])
            return self.answer(200, {})
        if self.path.startswith("/slow/"):
            SLOW[0] = int(self.path[6:])
            return self.answer(200, {})
        auth = self.headers.get("Authorization") or ""
        ASKED.append({"method": self.command, "path": self.path, "auth": auth,
                      "body": json.loads(body) if body else None})
        try:
            user, token = base64.b64decode(auth.removeprefix("Basic "), validate=True).decode().split(":")
            assert auth.startswith("Basic ") and user == "token"
        except (ValueError, AssertionError):
            return self.error(400, 100106, "Invalid authorization header")
        kind = token[:1] if len(token) == 64 and len(set(token)) == 1 else "b"
        if kind == "d":
            return self.error(500, 0, "Broken")
        if kind not in "ac":
            return self.error(401, 101301, "Unauthorized")
        part = self.path.removeprefix("/v1/").split("/")
        if self.command == "GET" and part == ["users", "services", "credentials"]:
            return self.answer(200, {"id": 1, "nordlynx_private_key": KEY})
        if self.command == "POST" and part == ["meshnet", "machines"]:
            if kind == "c":
                return self.error(400, 101120, "Maximum machine count reached")
            ask, ident = json.loads(body), str(uuid.uuid4())
            MACHINES[ident] = machine(ident, ask["public_key"], "fake-himalayas", 10 + len(MACHINES))
            return self.answer(201, MACHINES[ident])
        if part[:2] == ["meshnet", "machines"] and len(part) >= 3 and part[2] in MACHINES:
            if self.command == "GET" and part[3:] == ["map"]:
                time.sleep(SLOW[0])
                return self.answer(200, dict(MACHINES[part[2]], peers=peers(), derp_servers=[],
                                             dns={"domains": ["nord"], "hosts": {}}))
            if self.command == "PATCH" and len(part) == 3:
                MACHINES[part[2]]["nickname"] = json.loads(body)["nickname"]
                return self.answer(200, MACHINES[part[2]])
            if self.command == "DELETE" and len(part) == 3:
                del MACHINES[part[2]]
                return self.answer(204)
        return self.error(404, 101102, "Not Found")

    do_GET = do_POST = do_PATCH = do_DELETE = do


if __name__ == "__main__":
    server = ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1]) if len(sys.argv) > 1 else 0), Nord)
    print(server.server_address[1], flush=True)
    server.serve_forever()
