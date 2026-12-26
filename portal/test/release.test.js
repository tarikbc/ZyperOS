// A release in parts (src/release.js): GitHub's request writes it down, the
// timer does its work, and whatever comes twice or is cut short ends the same.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, person, request, mailbox, signedIn, releaseTicks, ending } from "./helpers.js";
import { releasePart, releaseNow, PART } from "../src/release.js";
import { mailUpdates } from "../src/notify.js";
import { countCutShouts } from "../src/discord.js";
import { line, controlRoomData, ALARM } from "../src/control-room.js";
import { controlRoomWords, words } from "../src/pages/control-room.js";
import { dayKey, newIsolate } from "../src/reads.js";

const MIN = 60000, HOUR = 60 * MIN, SECRET = "hooksecret", RID = "111111111111111111", ORIGIN = "222222222222222222";
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
let silent, compares, dms, asked, box, posts, roles, delivery = 0;
beforeEach(async () => {
  await wipe();
  silent = new Set(); compares = []; dms = []; asked = 0; box = mailbox(); posts = []; roles = {};
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    const u = String(url), m = u.match(/\/compare\/(\w+)\.\.\.([^?]+)\?per_page=1&page=2$/);
    asked++;
    if (m) { compares.push(m[1]); if (silent.has(m[1])) throw new Error("no answer"); return Response.json({ status: m[1].startsWith("not") ? "diverged" : "ahead" }); }
    // Zyper's server: #general, and who has which role
    if (u.endsWith("/channels/GEN/messages")) { posts.push(JSON.parse(init.body).content); return Response.json({ id: "m" }); }
    const g = u.match(/\/guilds\/G\/(?:members\/(\d+)(?:\/roles\/(\w+))?|roles\/\w+)$/);
    if (g) {
      if (g[2]) roles[g[1]] = [...(roles[g[1]] || []).filter(x => x !== g[2]), ...(init.method === "PUT" ? [g[2]] : [])];
      return Response.json(g[1] && !g[2] ? { roles: roles[g[1]] || [] } : {});
    }
    if (u === "https://discord.com/api/v10/users/@me/channels") return Response.json({ id: JSON.parse(init.body).recipient_id });
    const dm = u.match(/^https:\/\/discord\.com\/api\/v10\/channels\/(\d+)\/messages$/);
    if (dm) { dms.push({ to: dm[1], content: JSON.parse(init.body).content }); return Response.json({ id: "m" }); }
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => { vi.restoreAllMocks(); newIsolate(); });

const E = (o = {}) => ({ ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS", DISCORD_TOKEN: "bot", EMAIL: box, ...o });
const rel = (tag, o = {}) => ({ tag_name: tag, prerelease: tag.includes("-rc."), draft: false, published_at: new Date().toISOString(), body: "", ...o });
async function told(release, { id = "r" + (++delivery), action = "published", e = E() } = {}) {
  const body = JSON.stringify({ action, release }), enc = new TextEncoder();
  const k = await crypto.subtle.importKey("raw", enc.encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, enc.encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  return worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": "release", "X-GitHub-Delivery": id, "X-Hub-Signature-256": sig } }), e, { waitUntil() {} });
}
let pull = 100;
// An item whose fix is merged, with its followers
async function fixed(followers = [], { sha = "sha" + pull, ...o } = {}) {
  const id = await request({ status: "progress", kind: "bug", ...o });
  await run("INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at) VALUES (?, ?, 'fixes', 'merged', ?, 1)", pull++, id, sha);
  for (const p of followers) await run("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", id, p);
  return id;
}
const onDiscord = async (name, did) => { const p = await person(name); await run("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)", did, p); return p; };
const byMail = (name, o = {}) => person(name, { email: `${name}@example.com`, ...o });
const work = async v => JSON.parse((await one("SELECT value FROM settings WHERE key = ?", "release_work:" + v)).value);
const status = async id => (await one("SELECT status FROM requests WHERE id = ?", id)).status;
const later = (e = E(), t = 15 * MIN) => mailUpdates(e, Date.now() + t);

describe("GitHub's request", () => {
  it("writes the release down with the delivery's number, asks GitHub nothing and moves nothing", async () => {
    const id = await fixed([await person("fan")]);
    expect((await told(rel("v1.1.3"), { id: "one" })).status).toBe(200);
    expect(asked).toBe(0);
    expect(await status(id)).toBe("progress");
    expect(await all("SELECT * FROM updates")).toEqual([]);
    expect(await work("1.1.3")).toMatchObject({ tag: "v1.1.3", pre: false, step: "start", todo: [], n: 0 });
    expect(await one("SELECT value FROM settings WHERE key = 'versions'")).toEqual({ value: "1.1.3" });
    expect(await one("SELECT COUNT(*) AS n FROM webhook_deliveries WHERE id = 'one'")).toEqual({ n: 1 });
  });
  it("cut short before that, its number is not seen, and the same one again does the work", async () => {
    const id = await fixed(), log = vi.spyOn(console, "error").mockImplementation(() => {});
    const DB = { prepare: sql => env.DB.prepare(sql), batch: async () => { throw new Error("cut short"); } };
    expect((await told(rel("v1.1.3"), { id: "one", e: E({ DB }) })).status).toBe(500);
    expect(log).toHaveBeenCalled();
    expect(await one("SELECT COUNT(*) AS n FROM webhook_deliveries")).toEqual({ n: 0 });
    await told(rel("v1.1.3"), { id: "one" });
    await releaseTicks(E());
    expect(await status(id)).toBe("released");
  });
  it("keeps the versions a bug can be found on: an older release told late changes nothing", async () => {
    const kept = async () => (await one("SELECT value FROM settings WHERE key = 'versions'")).value;
    await told(rel("v1.1.3")); await told(rel("v1.1.4-rc.1")); await told(rel("v1.1.2"));
    expect(await kept()).toBe("1.1.3,1.1.4-rc.1");
    await told(rel("v1.1.4"));
    expect(await kept()).toBe("1.1.4");
  });
  it("test, cores and draft releases, and GitHub's other words for a release, begin nothing", async () => {
    await told(rel("test/v1.1.3")); await told(rel("cores-2026-12")); await told(rel("v1.1.3", { draft: true })); await told(rel("v1.1.3"), { action: "released" });
    expect(await all("SELECT key FROM settings WHERE key LIKE 'release_%'")).toEqual([]);
    expect(await releasePart(E())).toBe(false);
  });
});

describe("the parts", () => {
  it("80 items go over the ticks, few at each, and the season ends once, after the last", async () => {
    const fan = await byMail("fan"), ids = [];
    for (let i = 0; i < 80; i++) ids.push(await fixed(i < 5 ? [fan] : [], { sha: "sha" + i }));
    const open = await fixed([], { sha: "notyet" });
    await run("INSERT INTO prs (number, request_id, rel, state) VALUES (9999, ?, 'fixes', 'open')", open);
    await told(rel("v1.1.3"));
    let ticks = 0, before = 0;
    for (;;) {
      asked = 0;
      if (!(await releasePart(E()))) break;
      ticks++;
      const s = await work("1.1.3"), moved = (await one("SELECT COUNT(*) AS n FROM requests WHERE status = 'released'")).n;
      expect(moved - before).toBeLessThanOrEqual(PART.items);
      expect(asked).toBeLessThanOrEqual(PART.asks + 2);
      if (s.step === "items") { expect(s).toMatchObject({ n: moved, total: 80 }); expect(await one("SELECT 1 AS x FROM settings WHERE key = 'thanks:1.1.3'")).toBe(null); }
      before = moved;
    }
    // 10 of items, the close, the letters
    expect(ticks).toBe(12);
    for (const id of ids) expect(await status(id)).toBe("released");
    expect(await status(open)).toBe("progress");
    expect(compares).toHaveLength(80);
    expect(await work("1.1.3")).toMatchObject({ step: "done", n: 80, total: 80, todo: [], stuck: [] });
    expect(await one("SELECT value FROM settings WHERE key = 'thanks:1.1.3'")).toEqual({ value: "[]" });
  });
  it("one that the release does not have is looked at and stays; one merge of several items is asked for once", async () => {
    const no = await fixed([], { sha: "notinit" }), a = await fixed([], { sha: "same" }), b = await fixed([], { sha: "same" });
    await told(rel("v1.1.3")); await releaseTicks(E());
    expect([await status(no), await status(a), await status(b)]).toEqual(["progress", "released", "released"]);
    expect(compares.sort()).toEqual(["notinit", "same"]);
    expect(await work("1.1.3")).toMatchObject({ n: 3, total: 3 });
  });
  it("a merge that GitHub tells of while the parts run is told with the release", async () => {
    const fan = await onDiscord("fan", RID), a = await fixed([fan]), b = await fixed([fan]);
    await told(rel("v1.1.3")); await run("UPDATE prs SET state = 'open' WHERE request_id = ?", b);
    await releasePart(E());
    await run("UPDATE prs SET state = 'merged' WHERE request_id = ?", b);
    const { advance } = await import("../src/github.js");
    await advance(E(), null, b, [{ tag: "v1.1.3", pre: false, at: Date.now() }], {});
    expect(dms).toEqual([]);
    await releaseTicks(E());
    expect(await status(b)).toBe("released");
    expect(dms).toHaveLength(1);
    for (const id of [a, b]) expect(dms[0].content).toContain(`(<https://zyperos.com/board/${id}>)`);
  });
});

describe("twice, or cut short", () => {
  // The whole state that a release leaves
  const state = async () => ({
    items: await all("SELECT id, status, ready_in, released_in FROM requests ORDER BY id"),
    events: await all("SELECT request_id, text, step FROM events WHERE text LIKE 'Released%' ORDER BY request_id"),
    updates: await all("SELECT person_id, request_id, text, sent FROM updates ORDER BY person_id, request_id"),
    bones: await all("SELECT person_id, kind, ref, amount, status, season FROM bones ORDER BY person_id, kind, ref"),
    toys: await all("SELECT person_id, toy FROM toys ORDER BY person_id, toy"),
    shouts: await all("SELECT kind, ref, text FROM shouts ORDER BY kind, ref"),
    ranks: await all("SELECT id, rank_role FROM people ORDER BY id"),
    thanks: await one("SELECT value FROM settings WHERE key = 'thanks:1.1.3'"),
    work: (({ step, n, total, stuck, todo }) => ({ step, n, total, stuck, todo }))(await work("1.1.3")),
  });
  const server = (o = {}) => E({ DISCORD_GUILD_ID: "G", DISCORD_GENERAL_ID: "GEN", ...o });
  const postsNow = async () => (await all("SELECT text, sent_at FROM shouts ORDER BY kind, ref")).map(s => ({ text: s.text, is: s.sent_at === null ? "waits" : s.sent_at > 0 ? "sent" : "cut" }));
  async function scene() {
    await run("INSERT INTO settings (key, value) VALUES ('discord_roles', ?)", JSON.stringify({ Fetcher: "RF", season: "RS" }));
    const rep = await onDiscord("rep", RID), dev = await person("dev"), tester = await person("tester");
    const a = await fixed([rep, dev], { kind: "idea", person_id: rep, title: "An idea" }), b = await fixed([], { origin_provider: "discord", origin_id: ORIGIN });
    const n = (await one("SELECT number FROM prs WHERE request_id = ?", a)).number;
    const bone = (p, kind, ref, amount, st = "ok", why = null) => run("INSERT INTO bones (person_id, amount, kind, ref, status, reason, created_at) VALUES (?, ?, ?, ?, ?, ?, 1)", p, amount, kind, ref, st, why);
    await bone(dev, "pr_merged", `pr:${n}`, 30); await bone(rep, "answer", "x", 200); await bone(tester, "verify", `req:${a}`, 5, "held", "proof");
    await told(rel("v1.1.3"));
    return { a, b, rep, dev };
  }
  it("wherever a tick is cut short, the next ones end in the same state, with nothing given or told twice", async () => {
    vi.spyOn(console, "error").mockImplementation(() => {});
    const { rep } = await scene();
    await releaseTicks(server());
    const whole = { ...(await state()), roles }, off = s => JSON.stringify(s).replace(/"(id|person_id|request_id)":\d+/g, '"$1":0').replace(/(req|pr):\d+/g, "$1:0").replace(/\d+:(req|pr)/g, "0:$1");
    expect(whole.work).toEqual({ step: "done", n: 2, total: 2, stuck: [], todo: [] });
    expect(whole.toys.filter(t => t.person_id === rep).map(t => t.toy)).toEqual(["frisbee", "gold"]);
    expect(roles).toEqual({ [RID]: ["RF", "RS"] });
    expect((await postsNow()).map(s => s.is)).toEqual(["sent", "sent"]);
    expect(posts).toHaveLength(2);
    let cuts = 0, unsure = 0;
    for (let at = 1; at < 300; at++) {
      await wipe(); dms = []; posts = []; roles = {};
      await scene();
      const d = ending(at);
      let t = Date.now();
      // The ticks go on until the end comes in one of them
      try { while (!d.over() && await releasePart(server({ DB: d.DB }), t)) t += 15 * MIN; } catch {}
      if (!d.over()) break;
      cuts++;
      for (let i = 0; i < 30 && await releasePart(server(), t += 15 * MIN); i++);
      expect(off({ ...(await state()), roles }), `cut after ${at} queries`).toBe(off(whole));
      for (const to of [RID, ORIGIN]) expect(dms.filter(m => m.to === to).length, `messages after ${at}`).toBeLessThanOrEqual(1);
      // In #general each is there once, or it is said that nobody knows
      const said = await postsNow(), cut = said.filter(s => s.is === "cut").length;
      expect(posts.length, `posts after ${at}`).toBeLessThanOrEqual(2);
      expect(new Set(posts).size).toBe(posts.length);
      expect(said.filter(s => s.is === "waits")).toEqual([]);
      expect(posts.length).toBeGreaterThanOrEqual(2 - cut);
      await countCutShouts(server(), Date.now() + 20 * MIN);
      expect(await one("SELECT value FROM settings WHERE key = 'shouts_cut'")).toEqual(cut ? { value: String(cut) } : null);
      unsure += cut;
    }
    expect(unsure).toBeGreaterThan(0);
    // It went through a whole release, query by query
    expect(cuts).toBeGreaterThan(40);
  }, 120000);
  it("a reporter with no account whose items could not be read is still told, at the next tick", async () => {
    vi.spyOn(console, "error").mockImplementation(() => {});
    await scene();
    const DB = { prepare: sql => { if (sql.startsWith("SELECT id, title, lang, status")) throw new Error("cut short"); return env.DB.prepare(sql); }, batch: l => env.DB.batch(l) };
    let t = Date.now();
    await expect((async () => { while (await releasePart(E({ DB }), t)) t += 15 * MIN; })()).rejects.toThrow("cut short");
    expect(dms.filter(m => m.to === ORIGIN)).toEqual([]);
    for (let i = 0; i < 5 && await releasePart(E(), t += 15 * MIN); i++);
    expect(dms.filter(m => m.to === ORIGIN)).toHaveLength(1);
    expect((await work("1.1.3")).step).toBe("done");
  });
  it("the event again, at once and days later, and with the same number, changes nothing", async () => {
    await scene();
    await told(rel("v1.1.3"), { id: "same" }); await told(rel("v1.1.3"), { id: "same" });
    await releasePart(E());
    await told(rel("v1.1.3"));
    await releaseTicks(E());
    const before = await state(), sent = dms.length;
    await told(rel("v1.1.3"), { id: "same" }); await told(rel("v1.1.3"));
    expect(await releasePart(E())).toBe(false);
    expect(await state()).toEqual(before);
    expect(dms).toHaveLength(sent);
  });
  it("two ticks at once: one does the part", async () => {
    const { rep } = await scene();
    for (let i = 0; i < 6; i++) await Promise.all([releasePart(E()), releasePart(E())]);
    await releaseTicks(E());
    expect((await work("1.1.3")).step).toBe("done");
    expect(await all("SELECT request_id FROM updates WHERE person_id = ?", rep)).toHaveLength(1);
    expect(dms.map(m => m.to).sort()).toEqual([RID, ORIGIN]);
  });
  it("a tick that still runs is left alone, and one that was cut short is taken over", async () => {
    await scene();
    const s = await work("1.1.3"), t = Date.now();
    await run("UPDATE settings SET value = ? WHERE key = 'release_work:1.1.3'", JSON.stringify({ ...s, busy: t }));
    expect(await releasePart(E(), t + MIN)).toBe(false);
    expect(await releasePart(E(), t + 15 * MIN)).toBe(true);
  });
  it("a test version and then the final: ready, then released, each told once, the run made and the season ended once", async () => {
    const fan = await onDiscord("fan", RID), id = await fixed([fan]);
    await told(rel("v1.1.3-rc.1", { published_at: new Date(Date.now() - HOUR).toISOString(), body: "Words\n\n## Please test\n\n1. **Start.** It starts.\n2. **Sleep.** It sleeps.\n\n## Other\n\n3. **No.** Not a test.\n" }));
    await told(rel("v1.1.3"));
    expect((await one("SELECT value FROM settings WHERE key = 'release_notes:1.1.3-rc.1'")).value).not.toContain("Words");
    await releaseTicks(E());
    expect(await one("SELECT status, ready_in, released_in FROM requests WHERE id = ?", id)).toEqual({ status: "released", ready_in: "1.1.3-rc.1", released_in: "1.1.3" });
    expect((await all("SELECT text FROM updates ORDER BY id")).map(u => u.text)).toEqual(["Ready to test in 1.1.3-rc.1. Install it, then tell us if it works.", "Released in 1.1.3."]);
    expect(dms).toHaveLength(2);
    expect(await all("SELECT version, title FROM tests ORDER BY n")).toEqual([{ version: "1.1.3-rc.1", title: "Start" }, { version: "1.1.3-rc.1", title: "Sleep" }]);
    expect(await all("SELECT key FROM settings WHERE key LIKE 'thanks:%' OR key LIKE 'release_notes:%'")).toEqual([{ key: "thanks:1.1.3" }]);
  });
  it("two finals: an item is of the first that has it, and each ends its own season", async () => {
    const id = await fixed();
    await told(rel("v1.1.4")); await told(rel("v1.1.3", { published_at: new Date(Date.now() - HOUR).toISOString() }));
    await releaseTicks(E());
    expect(await one("SELECT released_in FROM requests WHERE id = ?", id)).toEqual({ released_in: "1.1.3" });
    expect((await all("SELECT key FROM settings WHERE key LIKE 'thanks:%' ORDER BY key")).map(x => x.key)).toEqual(["thanks:1.1.3", "thanks:1.1.4"]);
  });
});

describe("an item that GitHub does not answer for", () => {
  it("is tried on later ticks, then left to a person; the others go on, and Redeliver tries it again", async () => {
    vi.spyOn(console, "error").mockImplementation(() => {});
    const fan = await person("fan"), bad = await fixed([fan], { sha: "mute" }), good = await fixed([fan]);
    silent.add("mute");
    await told(rel("v1.1.3"), { id: "same" });
    await releasePart(E());
    expect([await status(good), await status(bad)]).toEqual(["released", "progress"]);
    // Once in a tick
    expect(compares.filter(s => s === "mute")).toHaveLength(1);
    await releaseTicks(E());
    expect(compares.filter(s => s === "mute")).toHaveLength(PART.tries);
    expect(await work("1.1.3")).toMatchObject({ step: "done", n: 1, total: 2, stuck: [bad] });
    expect(await one("SELECT 1 AS x FROM settings WHERE key = 'thanks:1.1.3'")).toEqual({ x: 1 });
    const [, pid] = await signedIn("tarik", { github: "tarikbc", maint: true }), me = await one("SELECT * FROM people WHERE id = ?", pid);
    const room = await controlRoomWords(E({ GITHUB_TOKEN: "", DISCORD_TOKEN: "" }), { ...me, roles: new Set(["maint", "mod"]), github: "tarikbc" });
    expect(room.release_out).toMatchObject({ version: "1.1.3", need_a_person: [bad], items_done: 1, items: 2 });
    const st = room.stations.find(s => s.id === "release");
    expect(st).toMatchObject({ lamp: "warn", for_you: 1 });
    expect(st.says).toContain(`#${bad}`);
    silent.clear();
    await told(rel("v1.1.3"), { id: "same" });
    await releaseTicks(E());
    expect(await status(bad)).toBe("released");
    expect(await work("1.1.3")).toMatchObject({ step: "done", n: 2, stuck: [] });
    expect(await all("SELECT text FROM updates WHERE person_id = ?", fan)).toHaveLength(2);
  });
});

describe("a test version", () => {
  it("has its test run from the first part, before its items have all moved", async () => {
    for (let i = 0; i < 9; i++) await fixed();
    await told(rel("v1.1.3-rc.1", { body: "## Please test\n\n1. **Start.** It starts.\n" }));
    const DB = { prepare: sql => { if (/^UPDATE requests SET status|INTO events/.test(sql)) throw new Error("cut short"); return env.DB.prepare(sql); }, batch: l => env.DB.batch(l) };
    vi.spyOn(console, "error").mockImplementation(() => {});
    // Not one item moves in this tick, and the run is there
    await releasePart(E({ DB }));
    expect(await one("SELECT COUNT(*) AS n FROM requests WHERE status = 'ready'")).toEqual({ n: 0 });
    expect(await all("SELECT version, title FROM tests")).toEqual([{ version: "1.1.3-rc.1", title: "Start" }]);
    expect(await one("SELECT 1 AS x FROM settings WHERE key = 'release_notes:1.1.3-rc.1'")).toBe(null);
    await releaseTicks(E());
    expect(await one("SELECT COUNT(*) AS n FROM requests WHERE status = 'ready'")).toEqual({ n: 9 });
    expect(await all("SELECT version FROM tests")).toHaveLength(1);
  });
});

describe("a person stops the parts", () => {
  it("no part runs until the value is taken away, and the station says since when", async () => {
    const id = await fixed(), since = Date.UTC(2026, 11, 29, 9, 30);
    await told(rel("v1.1.3"));
    await run("INSERT OR REPLACE INTO settings (key, value) VALUES ('release_stopped', ?)", String(since));
    expect(await releasePart(E())).toBe(false);
    expect(await status(id)).toBe("progress");
    // Hours later there is no alarm: a person holds it
    const r = await controlRoomData(E({ GITHUB_TOKEN: "", DISCORD_TOKEN: "" }), null, Date.now() + 5 * HOUR), st = words(r).stations.find(s => s.id === "release");
    expect(st).toMatchObject({ lamp: "warn", line: "The parts of a release are stopped by hand since 2026-12-29 09:30 UTC." });
    expect(st.says).toContain("stopped by hand since 2026-12-29 09:30 UTC");
    expect(words(r).alarms.find(a => a.key === "parts").on).toBe(false);
    await run("DELETE FROM settings WHERE key = 'release_stopped'");
    await releaseTicks(E());
    expect(await status(id)).toBe("released");
  });
  it("is said with no release in work too", async () => {
    await run("INSERT INTO settings (key, value) VALUES ('release_stopped', '1000')");
    const r = await controlRoomData(E({ GITHUB_TOKEN: "", DISCORD_TOKEN: "" }), null);
    expect(r.by.release.lamp).toBe("warn");
    expect(words(r).stations.find(s => s.id === "release").says).toContain("stopped by hand since 1970-01-01");
  });
  it("a release that is forgotten ends there, and can be written down again", async () => {
    const id = await fixed();
    await told(rel("v1.1.3"));
    await run("DELETE FROM settings WHERE key IN ('release_work:1.1.3', 'release_notes:1.1.3')");
    expect(await releasePart(E())).toBe(false);
    expect(await status(id)).toBe("progress");
    await told(rel("v1.1.3")); await releaseTicks(E());
    expect(await status(id)).toBe("released");
  });
});

describe("the timer", () => {
  const tick = (o = {}, h = 12) => worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 29, h, 15) }, E({ DISCORD_TOKEN: "", GITHUB_TOKEN: "", ...o }), { waitUntil() {} });
  it("does a part at each tick, and not while the Board saves its reads", async () => {
    vi.spyOn(console, "error").mockImplementation(() => {});
    const id = await fixed();
    await told(rel("v1.1.3"));
    const sum = n => run("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value", dayKey(Date.now()), JSON.stringify({ n, h: 0, now: 0, last: 0 }));
    newIsolate(); await sum(3100000);
    await tick();
    expect(await work("1.1.3")).toMatchObject({ step: "start", busy: 0 });
    expect(await status(id)).toBe("progress");
    await sum(1000); newIsolate();
    await tick();
    expect(await status(id)).toBe("released");
  });
});

describe("what people hear", () => {
  it("one letter for a person with ten items, once all have moved, and a line for each on the bell", async () => {
    const fan = await byMail("fan"), ids = [];
    for (let i = 0; i < 10; i++) ids.push(await fixed([fan], { title: "Post number " + i }));
    await told(rel("v1.1.3"));
    await releasePart(E());
    expect((await one("SELECT COUNT(*) AS n FROM updates WHERE seen = 0")).n).toBe(PART.items);
    await later();
    expect(box.sent).toHaveLength(0);
    await releaseTicks(E());
    await later(); await later(E(), 7 * HOUR);
    expect(box.sent).toHaveLength(1);
    expect(box.sent[0].subject).toMatch(/^1\.1\.3 is out, with news on 10 posts: #/);
    for (const id of ids) for (const k of ["text", "html"]) expect(box.sent[0][k]).toContain(`https://zyperos.com/board/${id}`);
    expect(await all("SELECT id FROM updates WHERE person_id = ?", fan)).toHaveLength(10);
  });
  it("one message on Discord for a person and for a reporter with no account; one item keeps its own words", async () => {
    const many = await onDiscord("many", RID), single = await onDiscord("single", "333333333333333333"), ids = [];
    for (let i = 0; i < 3; i++) ids.push(await fixed(i ? [many] : [many, single], { origin_provider: "discord", origin_id: ORIGIN, title: "Post [x](y) " + i }));
    await told(rel("v1.1.3")); await releaseTicks(E());
    const to = did => dms.filter(m => m.to === did).map(m => m.content);
    expect(to(RID)).toHaveLength(1);
    expect(to(RID)[0]).toMatch(/is out, with news on 3 posts\n- \[#/);
    expect(to(RID)[0]).toContain("Post \\[x\\]\\(y\\) 2");
    expect(to(ORIGIN)).toHaveLength(1);
    for (const id of ids) expect(to(ORIGIN)[0]).toContain(`/board/${id}>`);
    expect(to(ORIGIN)[0]).toContain("Sign in to the Board with Discord");
    expect(to("333333333333333333")).toEqual([`Released in 1.1.3.\nhttps://zyperos.com/board/${ids[0]}`]);
  });
  it("what was seen on the bell meanwhile is left out", async () => {
    const fan = await onDiscord("fan", RID);
    await fixed([fan]); await told(rel("v1.1.3")); await releasePart(E());
    await run("UPDATE updates SET seen = 1");
    await releaseTicks(E());
    expect(dms).toEqual([]);
    expect(await one("SELECT sent FROM updates")).toEqual({ sent: 1 });
  });
  it("the letters of a day are 40 at most, 10 at a tick, and the rest go the next day", async () => {
    const id = await fixed();
    for (let i = 0; i < 45; i++) await run("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", id, await byMail("p" + i));
    await told(rel("v1.1.3")); await releaseTicks(E());
    for (let i = 1; i <= 6; i++) { await later(E(), i * 15 * MIN); expect(box.sent).toHaveLength(Math.min(40, i * 10)); }
    await later(E(), 26 * HOUR);
    expect(box.sent).toHaveLength(45);
  });
});

describe("the Control Room", () => {
  const T = Date.UTC(2026, 11, 29, 12), snap = (release, o = {}) => ({ now: T, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [], lastDay: {}, planned: ["1.1.4"], final: "1.1.3", gh: null, machines: [], events: [], release, ...o });
  const out = (o = {}) => releaseNow([{ key: "release_work:1.1.3", value: JSON.stringify({ tag: "v1.1.3", pre: false, at: 1, since: 1, went: T - 10 * MIN, step: "items", todo: [[50, 0]], n: 42, total: 82, stuck: [], tries: 0, busy: 0, ...o }) }]);
  const said = r => words(r).stations.find(s => s.id === "release"), alarm = r => words(r).alarms.find(a => a.key === "parts");
  it("says how far a release's items are while the parts run, with the station's own bar", () => {
    const r = line(snap(out()));
    expect(r.by.release).toMatchObject({ n: "1.1.3", lamp: "ok", lvl: 42 / 82 });
    expect(said(r)).toMatchObject({ value: "1.1.3", unit: "42 of 82 items done" });
    expect(said(r).says).toContain("1.1.3 is out: 42 of 82 items done.");
    expect(alarm(r).on).toBe(false);
    // A test version's run came first, so after its items only the messages are left
    expect(said(line(snap(out({ step: "close" })))).says).toContain("the season's end");
    expect(said(line(snap(out({ step: "close", pre: true })))).says).not.toContain("the season's end");
    // Done: the station is of the next release again
    expect(line(snap(out({ step: "done", n: 82 }))).by.release).toMatchObject({ n: "1.1.4", lamp: "ok" });
  });
  it("is red with its alarm when the number stands still for an hour, and ends when the parts go on or are done", () => {
    const still = o => line(snap(out({ went: T - ALARM.partsMin * MIN, ...o })));
    const r = still();
    expect(r.by.release.lamp).toBe("bad");
    expect(alarm(r)).toMatchObject({ on: true, level: "bad", station: "release", detail: "1.1.3: 42 of 82 items done, nothing new for 1 hour" });
    expect(line(snap(out({ went: T - ALARM.partsMin * MIN + 1 }))).by.release.lamp).toBe("ok");
    expect(alarm(still({ went: T, n: 43 })).on).toBe(false);
    expect(alarm(still({ step: "done" })).on).toBe(false);
  });
  it("says that the parts wait while the Board saves its reads, with no alarm for that", () => {
    const r = line(snap(out({ went: T - 5 * HOUR }), { reads: { rows: 3100000, mode: "careful", next: null, writes: 1 } }));
    expect(alarm(r).on).toBe(false);
    expect(said(r).says).toContain("This waits until 2026-12-30 00:00 UTC, since the Board saves its database's reads.");
  });
  it("shows it from what is written down", async () => {
    for (let i = 0; i < 10; i++) await fixed();
    await told(rel("v1.1.3")); await releasePart(E());
    const r = await controlRoomData(E({ GITHUB_TOKEN: "" }), null);
    expect(r.release).toMatchObject({ v: "1.1.3", step: "items", done: 8, total: 10, stuck: [] });
  });
});
