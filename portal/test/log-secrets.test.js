// What a person signs in with goes out of a text log before it is kept, the
// settings database is refused
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { hideInBytes, Look, LOOK_MB, SOON } from "../src/log-secrets.js";
import { wipe, signedIn, request } from "./helpers.js";
import { zip, tarGz } from "./fixtures.js";

const hide = s => { const r = hideInBytes(new TextEncoder().encode(s)); return [r.n, new TextDecoder().decode(r.bytes)]; };
const SECRET = "hunt er2", BYTES = s => new TextEncoder().encode(s);

describe("what is hidden", () => {
  for (const [what, s] of Object.entries({
    "an SQL dump": `INSERT INTO settings VALUES('menubutton','select'),('ss.password','${SECRET}');`,
    "an UPDATE, with the value before its key": `UPDATE settings SET value='${SECRET}' WHERE key='ss.password';`,
    "JSON": `{"ss.password": "${SECRET}", "menubutton": "select"}`,
    "a row of JSON, its key first": `[{"key":"ss.password","value":"${SECRET}"},{"key":"a","value":"b"}]`,
    "a row of JSON, its value first": `[{"value":"${SECRET}","key":"ss.password"}]`,
    "a password with spaces and marks": `psk=hunt er2 & hunt;er2,hunt`,
    "a quote in it": `psk="hunt"er2"`,
    "a line of settings": `password: hunt er2`,
    "two on a line, the first one quoted": `password="abc" psk=hunt er2`,
    "after one that is hidden": `password=*** psk=hunt er2`,
    "after a hidden name": `ss.user: ***, ss.password: hunt er2`,
    "far from its mark": `password${" ".repeat(90)}=${" ".repeat(90)}hunt er2`,
    "tabs, then the value": `foo.password${"\t".repeat(90)}hunter2`,
    "far in the line": `${" ".repeat(90)}password: hunt er2`,
    "spaces up to the end of the key's line": `ss.password${" ".repeat(90)}\n${" ".repeat(90)}hunter2`,
    "a value long before its key": `{"value":"hunter2","note":"${"n".repeat(900)}","key":"ss.password"}`,
    "one that starts as a hidden one does": `ss.password=[hidden]hunter2`,
    "JSON of rows": `{"key": "ss.password",\n  "value": "${SECRET}"}`,
    "sqlite3's list": `ss.password|${SECRET}`,
    "sqlite3's lines": `  key = ss.password\nvalue = ${SECRET}\n`,
    "a table that was copied": `ss.password\n${SECRET}\nmenubutton\nselect`,
    "a database's words, with nothing between": `menubuttonselect\nss.password${SECRET}`,
    "CSV": `ss.password,${SECRET}\r\nmenubutton,select`,
    "a key of a later version": `cloud.sync.token=${SECRET}`,
    "a Wi-Fi file": `network={\n ssid="home"\n psk="${SECRET}"\n}`,
    "ScreenScraper's address": "GET https://api.example/x?ssid=hunt&sspassword=er2&crc=1",
    "an address with a sign-in": "https://hunt:er2@example.org/dav",
    // Their UTF-8 has the byte A0 in it, which is a space to \s
    "a letter like \u00e0 in an address": "GET /x?password=hunt\u00e0er2&crc=1",
    "a Cyrillic one, for a name and a password": "GET /x?ssid=hunt\u0420er2&sspassword=\u0420er2",
    "one in a sign-in of an address": "https://hunt:\u00e0er2@example.org/dav",
    "one in a value with no quotes": `{"key":"ss.password","value":hunt\u00e0er2}`,
    "an account's name alone": "ra.user=hunt",
  })) it(what, () => {
    const [n, out] = hide(`first\n${s}\nlast`);
    expect(n).toBeGreaterThan(0);
    expect(out).not.toMatch(/hunt|er2/);
    expect(out).toContain("[hidden]");
    expect(out).toMatch(/^first\n[^]*\nlast$/);
  });
  it("one that follows a hidden one, on the same line and the next", () => {
    expect(hide(`{ss.password: hunter2, "ra.token": "x1"}`)[1]).not.toMatch(/hunter2|x1/);
    expect(hide("ss.user\nkenny\nss.password\nhunter2\nend")[1]).toBe("ss.user\n[hidden]\nss.password\n[hidden]\nend");
  });
  it("a piece of a long text that ends anywhere in a hidden one finds nothing, and in a sign-in finds it", () => {
    const at = (s, cut) => { const l = new Look(); l.push(BYTES("x\n".repeat(524288).slice(0, 1048576 - cut) + s.slice(0, cut))); l.push(BYTES(s.slice(cut) + "end\n")); return l.end(); };
    for (const s of ["ss.password   [hidden, 8 characters]\n", "ss.password\n[hidden]\n"]) for (let cut = 1; cut < s.length; cut++) expect(at(s, cut), s + cut).toBe(null);
    for (const s of ["\nss.password   hunter2\n", "\nss.password\nhunter2\n"]) for (let cut = 1; cut < s.length; cut++) expect(at(s, cut), s + cut).toBe("secret");
  });
  it("a log's own words stay, and so does every other byte", () => {
    const s = ["wpa: 4-Way Handshake failed, wrong password", "open /etc/ssl/server.key failed", "token expired", "ss.password      [hidden, 8 characters]", "ss.password=", "'ss.password',''", "system.user.slice started", "wlan0: ssid=home", "systemd: app.user=1000 ssid=caf\u00e0", "menubutton|select", "x: password: incorrect", "wifi psk=a...c", "ss.password: ***"].join("\n");
    expect(hide(s)).toEqual([0, s]);
    const odd = new Uint8Array([0xff, 0xe9, ...BYTES("\nss.password=x\n"), 0xe9, 0xfe]), out = hideInBytes(odd).bytes;
    expect([...out.slice(0, 2), ...out.slice(-2)]).toEqual([0xff, 0xe9, 0xe9, 0xfe]);
  });
});

describe("on the Board", () => {
  beforeEach(wipe);
  const waits = [], ctx = { waitUntil: p => waits.push(p) };
  const send = (path, cookie, fd) => worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }), { ...env, ORIGIN: "https://zyperos.com" }, ctx);
  const add = (id, cookie, bytes, name) => { const fd = new FormData(); fd.append("file", new File([bytes], name)); return send(`/board/${id}/logs`, cookie, fd); };
  const get = (path, cookie) => worker.fetch(new Request("https://zyperos.com" + path, { headers: cookie ? { Cookie: cookie } : {} }), { ...env, ORIGIN: "https://zyperos.com" }, ctx);
  const logs = async id => (await env.DB.prepare("SELECT key, slot, size, name FROM media WHERE request_id = ? AND kind = 'log' ORDER BY slot").bind(id).all()).results;
  // The request that the sender's page makes after an upload; 0 = nothing of theirs waits any more
  const search = async (id, cookie) => (await (await send(`/board/${id}/logs/search`, cookie, new FormData())).json()).more;
  const unsearched = async id => (await env.DB.prepare("SELECT COUNT(*) AS n FROM media WHERE request_id = ? AND type = 'application/x-unsearched-log'").bind(id).first()).n;
  const told = async p => (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(p).all()).results.map(x => x.text);
  const DUMP = BYTES(`INSERT INTO settings VALUES('ss.password','${SECRET}');\n`);

  it("a text log is kept without its secrets, and the page says so", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    const r = await add(id, c, DUMP, "zyperos.db.txt");
    expect(r.status).toBe(303);
    expect(r.headers.get("set-cookie")).toContain("zb_ok=logs-hidden");
    const [m] = await logs(id), kept = await (await env.MEDIA.get(m.key)).text();
    expect(kept).toBe("INSERT INTO settings VALUES('ss.password','[hidden]');\n");
    expect(m.size).toBe(kept.length);
    expect((await add(id, c, BYTES("boot ok\n"), "boot.log")).headers.get("set-cookie")).toContain("zb_ok=logs;");
  });
  it("with a comment too", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    const fd = new FormData();
    fd.append("body", "My settings are here"); fd.append("pics", new File([DUMP], "settings.txt"));
    const r = await send(`/board/${id}/comment`, c, fd);
    expect(r.headers.get("set-cookie")).toContain("zb_ok=commented-hidden");
    expect(await (await env.MEDIA.get((await logs(id))[0].key)).text()).not.toContain(SECRET);
  });
  it("the settings database is refused whatever its name, and an archive with it or a Wi-Fi file", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    // One with nothing after its name, and one with a real header: pages of 4096 bytes, then its versions and counts
    const db = new Uint8Array(4096); db.set(BYTES("SQLite format 3"));
    const real = db.slice(); real.set([0x10, 0, 1, 1, 0, 64, 32, 32, 0, 0, 0, 2, 0, 0, 0, 1], 16);
    for (const file of [db, real]) for (const name of ["zyperos.db", "zyperos.db.txt"]) {
      const r = await add(id, c, file, name);
      expect(r.status, name).toBe(400);
      expect(await r.text()).toContain("it can hold your passwords");
    }
    // With a comment too, which is not kept then
    const fd = new FormData(); fd.append("body", "My settings"); fd.append("pics", new File([db], "zyperos.db.txt"));
    expect((await send(`/board/${id}/comment`, c, fd)).status).toBe(400);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM comments").first()).n).toBe(0);
    for (const name of ["logs/zyperos.db", "logs/library.db.txt", "etc/wpa_supplicant.conf"]) {
      const r = await add(id, c, zip([name]), "logs.zip");
      expect(r.status).toBe(400);
      expect(await r.text()).toContain("Take that file out and send the rest.");
    }
    expect(await logs(id)).toEqual([]);
  });

  // Files packed as a computer does (deflate) or stored: [name, text, pack, locked]
  async function zipAll(files) {
    const u16 = x => [x & 255, x >> 8 & 255], u32 = x => [...u16(x), ...u16(x >>> 16)], parts = [], index = [];
    let off = 0;
    for (const [name, text, pack = true, locked = false] of files) {
      const raw = BYTES(text), n = BYTES(name);
      const data = pack ? new Uint8Array(await new Response(new Blob([raw]).stream().pipeThrough(new CompressionStream("deflate-raw"))).arrayBuffer()) : raw;
      const same = [...u16(20), ...u16(locked ? 1 : 0), ...u16(pack ? 8 : 0), ...u32(0), ...u32(0), ...u32(data.length), ...u32(raw.length), ...u16(n.length), ...u16(0)];
      const local = [...u32(0x04034b50), ...same, ...n];
      index.push(...u32(0x02014b50), ...u16(20), ...same, ...u16(0), ...u16(0), ...u16(0), ...u32(0), ...u32(off), ...n);
      parts.push(new Uint8Array(local), data); off += local.length + data.length;
    }
    parts.push(new Uint8Array([...index, ...u32(0x06054b50), 0, 0, 0, 0, ...u16(files.length), ...u16(files.length), ...u32(index.length), ...u32(off), 0, 0]));
    return new Uint8Array(await new Blob(parts).arrayBuffer());
  }
  const zipOf = (name, text, pack = true) => zipAll([[name, text, pack]]);
  // Steps, not seconds: a computer that is busy must not turn this red. A run
  // that grows by the square would need hours for these, so it cannot pass
  it("a long run of spaces, tabs or marks takes no longer than its length", () => {
    const n = 1000000;
    for (const [key, c, end] of [["ss.password", " ", "x"], ["password", "\t", "x"], ["foo.password", "\t", "x"], ["ss.password ,", " ", "x"], ["password=", " ", "x"], ["password=", ";", "x"], ["password:", " ", "x"], ["", " ", "x"], ["password=", '"', ""]])
      expect(hideInBytes(BYTES(key + c.repeat(n) + end)).n, key + JSON.stringify(c)).toBeLessThan(3);
  });
  it("an archive with a sign-in in one of its texts is refused with that file's name", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    const bad = "boot ok\nss.password|hunter2\n", good = "boot ok\nwrong password\n";
    // The key and its value on two lines, on both sides of the border of two pieces (1 MB)
    const line = "usb 1-1 new device\n", border = line.repeat(Math.ceil(1048570 / line.length)).slice(0, 1048564) + "\nss.password\nhunter2\n" + line.repeat(60000);
    for (const [f, name] of [[await tarGz([{ name: "logs/boot.log", data: good }, { name: "logs/mine.txt", data: bad }]), "a.tar.gz"],
      [await zipOf("logs/mine.txt", bad), "c.zip"], [await zipOf("logs/mine.txt", bad, false), "d.zip"],
      [await tarGz([{ name: "logs/mine.txt", data: bad, type: "7" }]), "i.tar.gz"]]) {
      const r = await add(id, c, f, name);
      expect(r.status, name).toBe(400);
      expect(await r.text()).toContain("mine.txt in this archive has a password in it.");
    }
    // With more text than is searched at once, it is found right after
    for (const [f, name] of [[await tarGz([{ name: "logs/mine.txt", data: border }]), "b.tar.gz"], [await zipOf("logs/mine.txt", border), "e.zip"]]) {
      expect((await add(id, c, f, name)).status, name).toBe(303);
      expect(await search(id, c)).toBe(false);
      expect(await logs(id), name).toEqual([]);
    }
    // Notepad's UTF-16, each way round
    const wide = le => [...bad].map(x => le ? x + "\0" : "\0" + x).join("");
    for (const le of [true, false]) expect(await (await add(id, c, await zipOf("logs/mine.txt", wide(le)), "w.zip")).text()).toContain("has a password in it.");
    // A zero byte between two words
    expect(await (await add(id, c, await zipOf("logs/mine.txt", "word\0\0psk=hunter2\n"), "z.zip")).text()).toContain("has a password in it.");
    // Zero bytes in a text, as a power cut leaves them, with nothing to hide in it
    expect((await add(id, c, await zipOf("logs/cut.log", good + "\0".repeat(5000) + good), "y.zip")).status).toBe(303);
    await env.DB.prepare("DELETE FROM media").run();
    // What cannot be read: another way of packing, a damaged file, a locked one
    for (const change of [b => { b[8] = 12; }, b => { b.fill(255, 30 + 13, 60); }, b => { b[6] = 1; }]) {
      const f = await zipOf("logs/mine.txt", bad), end = new DataView(f.buffer).getUint32(f.length - 6, true);
      change(f); f.set(f.slice(6, 10), end + 8);
      const r = await add(id, c, f, "x.zip");
      expect(r.status).toBe(400);
      expect(await r.text()).toContain("That archive could not be read.");
    }
    // The settings database under a log's name
    const r = await add(id, c, await zipOf("logs/x.txt", "SQLite format 3\0" + "\0".repeat(200)), "f.zip");
    expect(await r.text()).toContain("Take that file out and send the rest.");
    expect(await logs(id)).toEqual([]);
    for (const [f, name] of [[await tarGz([{ name: "logs/boot.log", data: good }]), "g.tar.gz"], [await zipOf("logs/boot.log", good), "h.zip"]]) expect((await add(id, c, f, name)).status, name).toBe(303);
    expect((await logs(id)).length).toBe(2);
  });
  it("a log with much text is kept first, and opens for nobody else before it is searched", async () => {
    const [c, p] = await signedIn("sami"), [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted", kind: "bug", person_id: p });
    const line = "usb 1-1 new device\n", long = line.repeat(Math.ceil(SOON / line.length) + 1), bad = long + `ss.password|${SECRET}\n`, open = (key, cookie) => get(`/board/media/${key}`, cookie);
    const page = async cookie => (await get(`/board/${id}`, cookie)).text(), asks = `data-search="/board/${id}/logs/search"`;
    expect(await page(c)).not.toContain(asks);
    for (const [f, name] of [[BYTES(bad), "a.txt"], [BYTES(long), "b.log"], [await zipOf("logs/mine.txt", bad), "c.zip"], [await tarGz([{ name: "logs/mine.txt", data: long }]), "d.tar.gz"]]) {
      const r = await add(id, c, f, name);
      expect(r.status, name).toBe(303);
      expect(r.headers.get("set-cookie")).toContain("zb_ok=logs;");
    }
    expect(await unsearched(id)).toBe(4);
    const [a, b, z, t] = await logs(id);
    // Its sender opens it as it is, and only their page asks for the search
    expect(await (await open(a.key, c)).text()).toBe(bad);
    expect(await page(c)).toContain(asks);
    expect(await page(m)).not.toContain(asks);
    expect(await search(id, m)).toBe(false);
    expect(await unsearched(id)).toBe(4);
    // Another person who opens one has it searched first
    const seen = await (await open(a.key, m)).text();
    expect(seen).toBe(long + "ss.password|[hidden]\n");
    expect((await logs(id))[0].size).toBe(seen.length);
    const gone = await open(z.key, m);
    expect(gone.status).toBe(404);
    expect(await gone.text()).toContain("mine.txt in this archive has a password in it.");
    expect(await env.MEDIA.head(z.key)).toBeNull();
    // The rest, as the sender's page asks: one a request
    expect(await search(id, c)).toBe(true);
    expect(await search(id, c)).toBe(false);
    expect(await unsearched(id)).toBe(0);
    expect((await logs(id)).map(x => x.name)).toEqual(["a.txt", "b.log", "d.tar.gz"]);
    for (const x of [b, t]) expect((await open(x.key, m)).status).toBe(200);
    const words = await told(p);
    expect(words.length).toBe(2);
    expect(words[0]).toContain("were hidden first.");
    expect(words[1]).toContain("mine.txt in this archive has a password in it.");
  });
  it("a log whose file is not there yet stays closed, and does not hold up the next one", async () => {
    const [c, p] = await signedIn("sami"), [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted", kind: "bug", person_id: p });
    for (const n of ["a.txt", "b.txt"]) await add(id, c, BYTES("boot ok\n".repeat(SOON / 8 + 1)), n);
    const [a, b] = await logs(id), kept = await (await env.MEDIA.get(a.key)).arrayBuffer();
    await env.MEDIA.delete(a.key);
    expect((await get(`/board/media/${a.key}`, m)).status).toBe(404);
    expect(await search(id, c)).toBe(false);
    expect(await search(id, c)).toBe(false);
    expect(await unsearched(id)).toBe(1);
    expect((await get(`/board/media/${b.key}`, m)).status).toBe(200);
    await env.MEDIA.put(a.key, kept);
    expect((await get(`/board/media/${a.key}`, m)).status).toBe(200);
    expect(await unsearched(id)).toBe(0);
  });
  it("a search that ends in the middle leaves the log closed, and the next one ends it", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    await add(id, c, BYTES("boot ok\n".repeat(SOON / 8 + 1) + `psk=${SECRET}\n`), "a.txt");
    const MEDIA = { get: k => env.MEDIA.get(k), put: async () => { throw new Error("cut short"); } };
    const r = await worker.fetch(new Request(`https://zyperos.com/board/${id}/logs/search`, { method: "POST", headers: { Origin: "https://zyperos.com", Cookie: c } }), { ...env, MEDIA, ORIGIN: "https://zyperos.com" }, ctx).catch(() => ({ status: 500 }));
    expect(r.status).toBeGreaterThanOrEqual(500);
    expect(await unsearched(id)).toBe(1);
    expect(await search(id, c)).toBe(false);
    expect(await unsearched(id)).toBe(0);
    expect(await (await env.MEDIA.get((await logs(id))[0].key)).text()).not.toContain(SECRET);
  });
  it("an archive with more text or files than the Board searches is refused, not taken in silence", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    const line = "usb 1-1 new device\n", long = mb => line.repeat(Math.ceil(mb * 1048576 / line.length)), unread = "That archive could not be read.";
    for (const [mb, end, why] of [[LOOK_MB - 1, "ss.password|hunter2\n", "has a password in it."], [LOOK_MB + 1, "", unread]])
      for (const [f, name] of [[await zipAll([["logs/mine.txt", long(mb) + end]]), "l.zip"], [await tarGz([{ name: "logs/mine.txt", data: long(mb) + end }]), "l.tar.gz"]]) {
        const r = await add(id, c, f, name);
        if (mb < LOOK_MB) {
          expect(r.status, `${mb} MB, ${name}`).toBe(303);
          await search(id, c);
          expect((await told(p)).at(-1), `${mb} MB, ${name}`).toContain(why);
          expect(await logs(id)).toEqual([]);
          continue;
        }
        expect(r.status, `${mb} MB, ${name}`).toBe(400);
        expect(await r.text(), `${mb} MB, ${name}`).toContain(why);
      }
    const many = n => Array.from({ length: n }, (_, i) => `logs/${i}.log`);
    for (const [n, status] of [[200, 303], [201, 400]]) for (const [f, name] of [[zip(many(n)), "n.zip"], [await tarGz(many(n)), "n.tar.gz"]])
      expect((await add(id, c, f, name)).status, `${n} files, ${name}`).toBe(status);
  }, 120000);
  // Red when the handheld's logs may grow past what the Board takes, or the Board takes
  // less: a player must never be refused the file the handheld itself made
  it("a handheld's own pack is taken when every log in it is as large as it can be", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    const size = name => { const m = env.LOG_LIMITS.match(new RegExp(`#define ${name}\\s+\\(*(?:size_t\\))?([\\d *L]+)`)); expect(m, name).toBeTruthy(); return m[1].replace(/L/g, "").split("*").reduce((a, x) => a * Number(x), 1); };
    const boots = env.LOG_LIMITS.match(/\n\ti=(\d+)\n\twhile \[ \$i -gt 1 \]/), setup = env.LOG_LIMITS.match(/#define LOGPACK_SETUP_LOGS ((?:.*\\\n)*.*)/);
    expect(boots, "launch.sh's count of boots").toBeTruthy();
    expect(setup, "the setup logs' names").toBeTruthy();
    const tail = size("LOGPACK_WIFI_TAIL"), line = "10:21:07 [diatom] frame 41210 late by 3 ms\n";
    const of = (name, n) => ({ name: "zyperos-logs/" + name, data: line.repeat(Math.ceil(n / line.length)).slice(0, n) }), dir = name => ({ name: "zyperos-logs/" + name, type: "5", data: "" });
    const files = [dir(""), of("zyperos.log", size("LOGCAP_MAX"))];
    for (let i = 1; i <= Number(boots[1]); i++) files.push(of(`zyperos.log.${i}`, size("LOGCAP_MAX")));
    // The ends of what grows, the kernel's log (src/xfer_screen.c) and the system's
    for (const n of ["wifi.log", "wifi.log.1", "syncthing.log", "update.log", "update.log.1", "kernel.log"]) files.push(of(n, tail));
    for (let i = 0; i < size("LOGPACK_SYSTEM_LOGS"); i++) files.push(of(`system-${i}.log`, tail));
    for (const n of ["system.log", "usb.log", "card-check.txt", "second-card-check.txt", "battery.log", "about.txt"]) files.push(of(n, 65536));
    // Ten crash reports (plastron's crashlog), each of a few ends of 24 KB at most
    for (let i = 0; i < 10; i++) files.push(of(`crash-${i}.txt`, 65536));
    // The setup record, on a firmware that packs one
    if (env.LOG_LIMITS.includes("#define LOGPACK_SETUP_MAX")) files.push(of("zyperos-setup.txt", size("LOGPACK_SETUP_MAX")));
    // PortMaster's own and the last ports', each with its setup's
    files.push(dir("ports/"));
    for (let i = 0; i <= size("LOGPACK_PORT_LOGS"); i++) {
      files.push(dir(`ports/port${i}/`), of(`ports/port${i}/log.txt`, tail));
      for (const n of setup[1].match(/[\w.]+/g)) files.push(of(`ports/port${i}/${n}`, size("LOGPACK_SETUP_TAIL")));
    }
    for (const [f, name] of [[await tarGz(files), "zyperos-logs.tar.gz"], [await zipAll(files.filter(x => x.type !== "5").map(x => [x.name, x.data])), "logs.zip"]]) {
      const r = await add(id, c, f, name);
      expect(r.status, `${name}: ${files.length} entries, ${files.reduce((n, x) => n + x.data.length, 0)} bytes`).toBe(303);
      while (await search(id, c));
      expect(await unsearched(id), name).toBe(0);
      expect(await told(p), name).toEqual([]);
    }
  }, 120000);
});
