#!/usr/bin/env python3
"""A stand-in for Syncthing, for tools/syncd-check.c: the launcher starts it
as it starts Syncthing (src/syncd.c: "$0 serve --home=... > log"), and it
answers the REST calls Sync makes on STGUIADDRESS with STGUIAPIKEY, as
Syncthing 2.2.0 answers them, and writes each call it was given, a line
each, to $ZYPEROS_SYNC_FAKE_LOG, so the check can say what the launcher
asked. It knows one other device, which it says is connected and which
nobody confirmed (the check holds the folders away from it).

Standard library only.
"""
import json
import os
import sys
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

KEY = os.environ.get("STGUIAPIKEY", "")
ADDR = urllib.parse.urlparse(os.environ.get("STGUIADDRESS", "http://127.0.0.1:8384"))
LOG = os.environ.get("ZYPEROS_SYNC_FAKE_LOG", "/dev/null")
SELF = "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD"
OTHER = "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2"

devices = {SELF: {"deviceID": SELF, "name": ""},
           OTHER: {"deviceID": OTHER, "name": "Not Confirmed"}}
folders = {}


def note(line):
    with open(LOG, "a") as f:
        f.write(line + "\n")


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def answer(self, code, body=None):
        data = b"" if body is None else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def handle_any(self, method):
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(n).decode() if n else ""
        if self.headers.get("X-API-Key") != KEY:
            return self.answer(403)
        u = urllib.parse.urlparse(self.path)
        p, q = u.path, urllib.parse.parse_qs(u.query)
        note(f"{method} {self.path} {body}")
        if p == "/rest/system/status":
            return self.answer(200, {"myID": SELF})
        if p == "/rest/config/devices" and method == "GET":
            return self.answer(200, list(devices.values()))
        if p.startswith("/rest/config/devices/"):
            did = urllib.parse.unquote(p.rsplit("/", 1)[1])
            if method in ("PUT", "PATCH"):
                devices.setdefault(did, {"deviceID": did}).update(json.loads(body or "{}"))
            elif method == "DELETE":
                devices.pop(did, None)
            return self.answer(200)
        if p == "/rest/config/folders" and method == "GET":
            return self.answer(200, list(folders.values()))
        if p.startswith("/rest/config/folders/"):
            fid = urllib.parse.unquote(p.rsplit("/", 1)[1])
            if method == "PUT":
                folders[fid] = json.loads(body)
            elif method == "DELETE":
                folders.pop(fid, None)
            return self.answer(200)
        if p == "/rest/system/connections":
            return self.answer(200, {"connections": {OTHER: {"connected": True}}})
        if p == "/rest/stats/device":
            return self.answer(200, {})
        if p == "/rest/events":
            return self.answer(200, [])
        if p.startswith("/rest/cluster/pending/"):
            return self.answer(200, {})
        if p == "/rest/system/shutdown":
            self.answer(200)
            os._exit(0)
        return self.answer(200, {})

    def do_GET(self): self.handle_any("GET")
    def do_POST(self): self.handle_any("POST")
    def do_PUT(self): self.handle_any("PUT")
    def do_PATCH(self): self.handle_any("PATCH")
    def do_DELETE(self): self.handle_any("DELETE")


note("STARTED " + " ".join(sys.argv[1:2]))
HTTPServer((ADDR.hostname, ADDR.port), Handler).serve_forever()
