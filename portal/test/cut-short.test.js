// GitHub's request for a pull request, cut short after each of its queries, and
// the same delivery again (webhook and onPull in src/github.js): nothing is
// lost, and nothing is written, moved, paid or told twice.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, person, request, ending, call, signedIn } from "./helpers.js";
import { newIsolate } from "../src/reads.js";
import { controlRoomData, recordAlarms } from "../src/control-room.js";
import { words } from "../src/pages/control-room.js";

const SECRET = "hooksecret", RID = "111111111111111111", MERGED = new Date(Date.now() - 60000).toISOString();
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
let dms, mute;
beforeEach(async () => {
  await wipe(); dms = []; mute = false;
  vi.spyOn(console, "error").mockImplementation(() => {});
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    const u = String(url);
    if (u.includes("/compare/") && mute) throw new Error("no answer");
    if (u.includes("/compare/")) return Response.json({ status: "ahead" });
    if (u.includes("/releases?")) return Response.json([{ tag_name: "v1.1.3", prerelease: false, draft: false, published_at: new Date().toISOString() }]);
    if (u.endsWith("/users/@me/channels")) return Response.json({ id: "dm" });
    if (u.endsWith("/channels/dm/messages")) { dms.push(JSON.parse(init.body).content); return Response.json({ id: "m" }); }
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => { vi.restoreAllMocks(); newIsolate(); });

async function send(pull_request, action, id, DB = env.DB) {
  const body = JSON.stringify({ action, pull_request }), enc = new TextEncoder(), waits = [];
  const k = await crypto.subtle.importKey("raw", enc.encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, enc.encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  const r = await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": "pull_request", "X-GitHub-Delivery": id, "X-Hub-Signature-256": sig } }),
    { ...env, DB, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t", DISCORD_TOKEN: "bot" }, { waitUntil: p => waits.push(p.catch(() => {})) }).catch(() => null);
  await Promise.all(waits);
  return r;
}
const pr = (number, body, o = {}) => ({ number, body, draft: false, merged: false, state: "open", merge_commit_sha: null, merged_at: null, user: { id: 7, login: "dev" }, ...o });
const merged = (number, body) => pr(number, body, { merged: true, state: "closed", merge_commit_sha: "abc" + number, merged_at: MERGED });

const state = async () => ({
  items: await all("SELECT id, status, released_in FROM requests ORDER BY id"),
  links: await all("SELECT number, request_id, rel, state, merge_sha, manual FROM prs ORDER BY number, request_id"),
  lines: await all("SELECT request_id, text, step FROM events WHERE text != 'Set by the test' ORDER BY request_id, text"),
  updates: await all("SELECT person_id, request_id, text FROM updates ORDER BY person_id, request_id, text"),
  bones: await all("SELECT person_id, kind, ref, amount, status FROM bones ORDER BY person_id, kind, ref"),
  toys: await all("SELECT person_id, toy FROM toys ORDER BY person_id, toy"),
  shouts: await all("SELECT kind, ref FROM shouts ORDER BY kind, ref"),
  ranks: await all("SELECT id, rank_role FROM people ORDER BY id"),
  queue: await all("SELECT number, state, merge_sha FROM unlinked_prs"),
});
// The items: one of the site, an idea, and one of the firmware, whose release is out
async function scene() {
  const rep = await person("rep"), dev = await person("dev");
  await run("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?), ('github', '7', ?)", RID, rep, dev);
  const site = await request({ status: "progress", kind: "idea", person_id: rep, title: "An idea" }), fw = await request({ status: "progress", kind: "bug", person_id: rep });
  await run("UPDATE requests SET area = 'site' WHERE id = ?", site);
  await run("INSERT INTO follows (request_id, person_id) VALUES (?, ?), (?, ?)", site, rep, fw, rep);
  return { rep, dev, site, fw };
}
// Each cut, then the same delivery again: the state is that of a request that went through
async function eachCut(before, event, least) {
  const go = async (id, DB) => { const s = await scene(); await before(s); dms = []; await send(...event(s), id, DB); return s; };
  await go("whole");
  const whole = await state(), told = dms.length;
  let cuts = 0;
  for (let at = 1; at < 200; at++) {
    await wipe(); newIsolate();
    const d = ending(at), s = await go("one", d.DB);
    if (!d.over()) break;
    cuts++;
    const r = await send(...event(s), "one");
    expect(r.status, `after ${at} queries`).toBe(200);
    expect(await state(), `after ${at} queries`).toEqual(whole);
    expect(dms.length, `messages after ${at} queries`).toBeLessThanOrEqual(told);
    // And once more, now seen: nothing
    expect(await (await send(...event(s), "one")).json()).toEqual({ ok: true, seen: true });
    expect(await state()).toEqual(whole);
  }
  expect(cuts).toBeGreaterThan(least);
  return whole;
}

describe("a pull request's event that is cut short", () => {
  it("a merge: its link, one line in the history, the move and the bones, each once", async () => {
    const whole = await eachCut(() => {}, s => [merged(5, `Fixes zyperos.com/board/${s.site}\nFixes zyperos.com/board/${s.fw}`), "closed"], 25);
    expect(whole.items.map(i => i.status)).toEqual(["released", "released"]);
    expect(whole.lines.filter(l => l.text === "#5 merged")).toHaveLength(2);
    expect(whole.lines.filter(l => l.text === "Pull request #5 fixes it")).toHaveLength(2);
    expect(whole.links.map(l => l.state)).toEqual(["merged", "merged"]);
    expect(whole.bones.map(b => b.kind).sort()).toEqual(["bug_fixed", "idea_shipped", "pr_merged", "pr_released"]);
    expect(whole.toys.map(t => t.toy).sort()).toEqual(["frisbee", "tag"]);
    expect(whole.updates).toHaveLength(2);
  }, 120000);
  it("closed without a merge: one line, its links gone, and the item it held back moves", async () => {
    const held = s => send(pr(6, `Fixes zyperos.com/board/${s.site}\nPart of zyperos.com/board/${s.fw}`), "opened", "six").then(() => send(merged(5, `Fixes zyperos.com/board/${s.site}`), "closed", "five"));
    const whole = await eachCut(held, s => [pr(6, `Fixes zyperos.com/board/${s.site}`, { state: "closed" }), "closed"], 10);
    expect(whole.items.map(i => i.status)).toEqual(["released", "progress"]);
    expect(whole.links.map(l => l.number)).toEqual([5]);
    expect(whole.lines.filter(l => l.text === "Pull request #6 was closed")).toHaveLength(2);
  }, 120000);
  it("opened, then edited to another item: a line for each new link, the old link gone", async () => {
    await eachCut(() => {}, s => [pr(7, `Part of zyperos.com/board/${s.fw}`), "opened"], 4);
    await wipe();
    const whole = await eachCut(s => send(pr(7, `Part of zyperos.com/board/${s.fw}`), "opened", "first"), s => [pr(7, `Fixes zyperos.com/board/${s.site}`), "edited"], 4);
    expect(whole.links).toMatchObject([{ number: 7, rel: "fixes", state: "open" }]);
    expect(whole.lines.map(l => l.text)).toEqual(["Pull request #7 fixes it", "Pull request #7 is part of it"]);
  }, 120000);
  it("an event from before the merge that is sent again later changes nothing", async () => {
    const s = await scene();
    await send(merged(5, `Fixes zyperos.com/board/${s.site}`), "closed", "a");
    const before = await state();
    await send(pr(5, `Part of zyperos.com/board/${s.fw}`), "opened", "b");
    expect(await state()).toEqual(before);
  });
});

// GitHub's own time of the pull request in an event, s seconds after it opened
const T0 = Date.UTC(2026, 11, 20, 10), at = s => ({ updated_at: new Date(T0 + s * 1000).toISOString() });
// A database whose k-th batch waits: 1 is the event's own mark, 2 what it writes after it read
function held(k) {
  let go, came, n = 0;
  const gate = new Promise(r => { go = r; }), reached = new Promise(r => { came = r; });
  return { DB: { prepare: sql => env.DB.prepare(sql), batch: async l => { if (++n === k) { came(); await gate; } return env.DB.batch(l); } }, reached, go };
}
// The first event reads, the second runs whole, then the first writes
async function between(first, second) {
  const h = held(2), a = send(...first, h.DB);
  await h.reached;
  const b = await send(...second);
  h.go();
  return [(await a).status, b.status];
}
const FORK = { author_association: "CONTRIBUTOR", title: "A fix", html_url: "https://github.com/x/pull/5" };
const statuses = async () => (await all("SELECT status FROM requests ORDER BY id")).map(r => r.status);

describe("two events of one pull request", () => {
  it("\"edited\" beside \"closed\", in both orders and at one moment: the merge stays, once", async () => {
    const run1 = async how => {
      await wipe(); newIsolate(); dms = [];
      const s = await scene(), body = `Fixes zyperos.com/board/${s.site}`;
      await send(pr(5, body, at(0)), "opened", "open");
      await how([pr(5, body, at(10)), "edited", "edit"], [{ ...merged(5, body), ...at(11) }, "closed", "close"]);
      return state();
    };
    const inOrder = await run1(async (e, c) => { await send(...e); await send(...c); });
    expect(inOrder.items[0].status).toBe("released");
    expect(inOrder.links).toMatchObject([{ state: "merged", merge_sha: "abc5" }]);
    expect(await run1(async (e, c) => { await send(...c); await send(...e); })).toEqual(inOrder);
    expect(await run1(async (e, c) => { expect(await between(e, c)).toEqual([200, 200]); })).toEqual(inOrder);
    expect(await run1(async (e, c) => { expect(await between(c, e)).toEqual([200, 200]); })).toEqual(inOrder);
  });
  it("the same with a link that a maintainer made, and with a merge from before the times were kept", async () => {
    const s = await scene();
    await run("INSERT INTO prs (number, request_id, rel, state, manual) VALUES (5, ?, 'fixes', 'open', 1)", s.site);
    await between([pr(5, "", at(10)), "edited", "edit"], [{ ...merged(5, ""), ...at(11) }, "closed", "close"]);
    expect((await state()).links).toMatchObject([{ state: "merged", manual: 1 }]);
    expect((await statuses())[0]).toBe("released");
    await run("DELETE FROM settings WHERE key = 'pull:5'");
    await send(pr(5, `Fixes zyperos.com/board/${s.fw}`, at(12)), "edited", "late");
    expect((await state()).links).toMatchObject([{ request_id: s.site, state: "merged" }]);
  });
  it("a fork's \"merged\" before \"opened\" is done: the links are the merge's, and the item goes on", async () => {
    const run1 = async (text, how) => {
      await wipe(); newIsolate(); dms = [];
      const s = await scene(), body = `Fixes zyperos.com/board/${s.site}`;
      await how([pr(5, body, { ...FORK, ...at(0) }), "opened", "open"], [{ ...merged(5, text ?? body), ...FORK, ...at(5) }, "closed", "close"]);
      return state();
    };
    const order = async (o, c) => { await send(...o); await send(...c); }, late = async (o, c) => { await send(...c); await send(...o); };
    const inOrder = await run1(null, order);
    expect(inOrder.items[0].status).toBe("released");
    for (const how of [late, between, (o, c) => between(c, o)]) expect(await run1(null, how)).toEqual(inOrder);
    expect(inOrder.queue).toEqual([]);
  });
  it("the text at the merge has no link, so somebody took it out: a late \"opened\" links nothing, moves nothing and tells nobody", async () => {
    for (const how of [async (o, c) => { await send(...c); await send(...o); }, between, (o, c) => between(c, o)]) {
      await wipe(); newIsolate(); dms = [];
      const s = await scene();
      await how([pr(5, `Fixes zyperos.com/board/${s.site}`, { ...FORK, ...at(0) }), "opened", "open"], [{ ...merged(5, ""), ...FORK, ...at(5) }, "closed", "close"]);
      const { items, links, updates, queue } = await state();
      expect({ status: items[0].status, links, updates, told: dms.length, queue }).toEqual({ status: "progress", links: [], updates: [], told: 0, queue: [{ number: 5, state: "merged", merge_sha: "abc5" }] });
    }
  });
  it("with no link at all it waits in the review queue as merged, and its link there moves the item", async () => {
    const s = await scene();
    await between([pr(5, "", { ...FORK, ...at(0) }), "opened", "open"], [{ ...merged(5, ""), ...FORK, ...at(5) }, "closed", "close"]);
    expect((await state()).queue).toEqual([{ number: 5, state: "merged", merge_sha: "abc5" }]);
    const { linkPr } = await import("../src/github.js"), waits = [];
    // The page was read before the merge
    const u = { ...(await env.DB.prepare("SELECT * FROM unlinked_prs").first()), state: "open", merge_sha: null, merged_at: null };
    await linkPr({ ...env, ORIGIN: "https://zyperos.com", GITHUB_TOKEN: "t" }, { waitUntil: p => waits.push(p) }, u, s.site, "fixes");
    await Promise.all(waits);
    expect((await state()).links).toMatchObject([{ number: 5, state: "merged", merge_sha: "abc5" }]);
    expect((await statuses())[0]).toBe("released");
  });
  it("an \"opened\" with another item than the text at the merge adds nothing", async () => {
    const s = await scene();
    await send({ ...merged(5, `Fixes zyperos.com/board/${s.site}`), ...at(5) }, "closed", "close");
    const before = await state();
    await send(pr(5, `Fixes zyperos.com/board/${s.fw}`, at(0)), "opened", "open");
    expect(await state()).toEqual(before);
  });
  it("after a close, an older event opens nothing again; \"reopened\" after \"closed\" stays possible", async () => {
    const s = await scene(), body = `Fixes zyperos.com/board/${s.site}`, closed = (t, id) => send(pr(6, body, { state: "closed", ...at(t) }), "closed", id);
    await send(pr(6, body, at(0)), "opened", "open"); await closed(10, "close");
    for (const [action, t] of [["edited", 9], ["synchronize", 9], ["opened", 0], ["edited", 10]]) await send(pr(6, body, at(t)), action, action + t);
    expect((await state()).links).toEqual([]);
    await between([pr(6, body, at(11)), "edited", "e11"], [pr(6, body, { state: "closed", ...at(12) }), "closed", "c12"]);
    expect((await state()).links).toEqual([]);
    // In the second of the close too
    await send(pr(6, body, at(12)), "reopened", "again");
    expect((await state()).links).toMatchObject([{ number: 6, state: "open" }]);
    await closed(10, "old");
    expect((await state()).links).toMatchObject([{ number: 6, state: "open" }]);
    await closed(20, "last");
    expect((await state()).links).toEqual([]);
  });
  it("a close that was cut, a reopen, then Redeliver of the close: the open one keeps its links", async () => {
    const s = await scene(), body = `Fixes zyperos.com/board/${s.site}`, close = [pr(6, body, { state: "closed", ...at(10) }), "closed", "close"];
    await send(pr(6, body, at(0)), "opened", "open");
    const DB = { prepare: sql => { if (sql.startsWith("DELETE FROM prs")) throw new Error("cut short"); return env.DB.prepare(sql); }, batch: l => env.DB.batch(l) };
    expect((await send(...close, DB)).status).toBe(500);
    await send(pr(6, body, at(11)), "reopened", "again");
    expect((await send(...close)).status).toBe(200);
    expect((await state()).links).toMatchObject([{ number: 6, state: "open" }]);
  });
});

describe("an item that always fails", () => {
  it("does not hold the others of the merge, and the event stays begun until it is done", async () => {
    const s = await scene(), last = await request({ status: "progress", kind: "bug" });
    await run("UPDATE requests SET area = 'site' WHERE id = ?", last);
    const event = [merged(5, [s.site, s.fw, last].map(id => `Fixes zyperos.com/board/${id}`).join("\n")), "closed", "one"];
    mute = true;
    for (let i = 0; i < 2; i++) {
      expect((await send(...event)).status).toBe(500);
      expect(await statuses()).toEqual(["released", "progress", "released"]);
    }
    expect(await all("SELECT id FROM webhook_deliveries")).toMatchObject([{ id: expect.stringMatching(/^begun:5:closed:one:/) }]);
    mute = false;
    expect((await send(...event)).status).toBe(200);
    expect(await statuses()).toEqual(["released", "released", "released"]);
    const now = await state();
    expect(now.lines.filter(l => l.text === "#5 merged")).toHaveLength(3);
    expect(now.bones.filter(b => b.kind === "pr_merged")).toHaveLength(1);
    expect(await all("SELECT id FROM webhook_deliveries")).toEqual([{ id: "one" }]);
  });
});

describe("the Control Room says an event that did not end", () => {
  const MIN = 60000, alarm = async t => words(await controlRoomData(env, null, t)).alarms.find(a => a.key === "events");
  it("after 10 minutes, with its pull request and its delivery, until Redeliver ends it", async () => {
    const s = await scene(), event = [merged(5, `Fixes zyperos.com/board/${s.fw}`), "closed", "72d3162e-cc78"], t = Date.now();
    mute = true; await send(...event);
    expect((await alarm(t + 5 * MIN)).on).toBe(false);
    const a = await alarm(t + 15 * MIN);
    expect(a).toMatchObject({ on: true, level: "bad", station: "prs", events: [{ pull_request: 5, action: "closed", delivery: "72d3162e-cc78" }] });
    expect(a.detail).toMatch(/^#5 closed, 72d3162e, 1[45] minutes\. Press Redeliver/);
    mute = false; await send(...event);
    expect((await alarm(t + 15 * MIN)).on).toBe(false);
  });
  it("one that a newer event took the place of has nothing left to do; a close stays", async () => {
    const s = await scene(), body = `Fixes zyperos.com/board/${s.site}`, old = Date.now() - 20 * MIN;
    await run("INSERT INTO webhook_deliveries (id, received_at) VALUES ('begun:6:edited:a', ?), ('begun:6:closed:b', ?), ('begun:61:edited:c', ?)", old, old, old);
    expect(await alarm(Date.now())).toMatchObject({ on: true, level: "bad" });
    await send(pr(6, body, at(5)), "synchronize", "new");
    expect((await alarm(Date.now())).events.map(e => e.delivery).sort()).toEqual(["b", "c"]);
    // A row that says what its close was: a merge stays, a close without one was undone by the newer event
    await run("INSERT INTO webhook_deliveries (id, received_at) VALUES ('begun:6:closed:d:mu7,1f', ?), ('begun:6:closed:e:o,1f', ?)", old, old);
    await send(pr(6, body, at(6)), "synchronize", "newer");
    expect((await alarm(Date.now())).events.map(e => e.delivery).sort()).toEqual(["b", "c", "d"]);
  });

  // GitHub sends an event again for three days. What it would have given is kept
  // in the id of its row: m, it merged; o, from outside; each item with f (fixes) or p (part of)
  const DAY = 86400000, left = (action, what, days = 4, n = 5) => run("INSERT INTO webhook_deliveries (id, received_at) VALUES (?, ?)", `begun:${n}:${action}:d1:${what}`, Date.now() - days * DAY);
  const on = async () => (await alarm(Date.now())).on, link = (id, o = {}) => { const l = { rel: "fixes", state: "merged", merged_at: Date.now() - 4 * DAY, manual: 0, ...o }; return run("INSERT OR REPLACE INTO prs (number, request_id, rel, state, merge_sha, merged_at, manual) VALUES (5, ?, ?, ?, 'abc5', ?, ?)", id, l.rel, l.state, l.merged_at, l.manual); };
  const releases = (list, read = Date.now()) => run("INSERT OR REPLACE INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ form: 2, at: read, open: [], out: [], merged: [], runs: null, releases: list }));
  it("the row of an event says what it would have given", async () => {
    const s = await scene();
    mute = true; await send({ ...merged(5, `Fixes zyperos.com/board/${s.fw}\nPart of zyperos.com/board/${s.site}`), ...FORK }, "closed", "72d3162e-cc78");
    expect((await all("SELECT id FROM webhook_deliveries")).map(r => r.id)).toEqual([`begun:5:closed:72d3162e-cc78:mou7,${s.fw}f,${s.site}p`]);
  });
  it("after 3 days it asks for a hand, and does not end by itself while the item has not what the merge would have given", async () => {
    const s = await scene();
    await left("closed", `m,${s.site}f`);
    const a = await alarm(Date.now());
    expect(a).toMatchObject({ on: true, level: "bad", events: [{ pull_request: 5, delivery: "d1", by_hand: true }] });
    expect(a.detail).toMatch(/^#5 closed, 4 days\. GitHub cannot send it again/);
    expect(a.detail).not.toContain("Redeliver");
    await link(s.site); expect(await on()).toBe(true);
    await run("UPDATE requests SET status = 'released' WHERE id = ?", s.site); expect(await on()).toBe(false);
    // The timer takes the row away, so a later step of the item does not bring it back
    await recordAlarms(env);
    expect(await all("SELECT id FROM webhook_deliveries")).toEqual([]);
  });
  it("in the first 3 days it is for Redeliver, which does the rest too", async () => {
    const s = await scene();
    await left("closed", `m,${s.site}f`, 2); await link(s.site); await run("UPDATE requests SET status = 'released'");
    expect((await alarm(Date.now())).detail).toMatch(/Press Redeliver/);
    await recordAlarms(env);
    expect(await all("SELECT id FROM webhook_deliveries")).toHaveLength(1);
  });
  it("a firmware item has it with the merged link, until a release after the merge should have moved it", async () => {
    const s = await scene();
    await left("closed", `m,${s.fw}f`); await link(s.fw);
    expect(await on(), "GitHub's releases are not known").toBe(true);
    await releases([{ tag: "v1.1.2", pre: false, at: Date.now() - 9 * DAY }]); expect(await on()).toBe(false);
    // Read ten minutes ago, and GitHub does not answer now: a release may have come since
    const old = { tag: "v1.1.2", pre: false, at: Date.now() - 9 * DAY };
    await releases([old], Date.now() - 10 * MIN); expect(await on(), "an old read").toBe(true);
    await releases([{ tag: "test/v1.1.3-2", pre: true, at: Date.now() - DAY }]); expect(await on(), "the list does not reach back to the merge").toBe(true);
    await releases([{ tag: "v1.1.3-rc.1", pre: true, at: Date.now() - DAY }, old]); expect(await on()).toBe(true);
    await run("UPDATE requests SET status = 'ready' WHERE id = ?", s.fw); expect(await on()).toBe(false);
    await releases([{ tag: "v1.1.3", pre: false, at: Date.now() - DAY }, old]); expect(await on()).toBe(true);
    await run("INSERT INTO prs (number, request_id, rel, state) VALUES (9, ?, 'fixes', 'open')", s.fw); expect(await on(), "another pull request holds it back").toBe(false);
  });
  it("a close, an edit, and one from outside with no link: what each would have left", async () => {
    const s = await scene(), clear = () => run("DELETE FROM webhook_deliveries");
    await left("closed", ""); expect(await on()).toBe(false);
    await link(s.fw, { state: "open" }); expect(await on()).toBe(true); await clear();
    await left("edited", `,${s.fw}f`); expect(await on()).toBe(false); await clear();
    await left("edited", `,${s.fw}p`); expect(await on()).toBe(true); await clear();
    await left("edited", ""); expect(await on(), "the link should be gone").toBe(true);
    await link(s.fw, { state: "open", manual: 1 }); expect(await on()).toBe(false); await clear();
    await run("DELETE FROM prs"); await left("closed", "mo"); expect(await on(), "it should wait in the review queue").toBe(true);
    await run("INSERT INTO unlinked_prs (number, title, url, author_id, author_login, state, created_at) VALUES (5, 't', 'u', '7', 'dev', 'merged', 1)"); expect(await on()).toBe(false);
  });
  it("the author's bones too: it says that only they are missing, the same link by hand pays them, and never twice", async () => {
    const s = await scene(), { linkPr } = await import("../src/github.js"), then = Date.now() - 4 * DAY;
    const again = async () => { const waits = []; await linkPr({ ...env, ORIGIN: "https://zyperos.com", GITHUB_TOKEN: "t", DISCORD_TOKEN: "bot" }, { waitUntil: p => waits.push(p) }, { number: 5, state: "merged", merge_sha: "abc5", merged_at: then, author_id: "7" }, s.site, "fixes"); await Promise.all(waits); };
    const bones = async () => (await all("SELECT kind FROM bones WHERE person_id = ? ORDER BY kind", s.dev)).map(b => b.kind);
    await left("closed", `mu7,${s.site}f`); await link(s.site);
    await run("INSERT INTO events (request_id, text, created_at) VALUES (?, 'Pull request #5 fixes it', ?)", s.site, then);
    await run("UPDATE requests SET status = 'released', step_at = ? WHERE id = ?", then, s.site);
    const a = await alarm(Date.now());
    expect(a).toMatchObject({ on: true, events: [{ by_hand: true, missing: "only the author's bones" }] });
    expect(a.detail).toMatch(/^#5 closed, 4 days\. Only the author's bones are missing\. Link the pull request/);
    // The merge's are there, the release's not yet
    await run("INSERT INTO bones (person_id, amount, kind, ref, status, created_at) VALUES (?, 30, 'pr_merged', 'pr:5', 'ok', 1)", s.dev); expect(await on()).toBe(true);
    await run("DELETE FROM bones");
    // Another author's fix of the same item that merged after its release: their bone is not paid by this link, on
    // the day of the release (the move sets step_at to now) and later
    const other = await person("other");
    await run("INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at) VALUES (8, ?, 'fixes', 'merged', 'abc8', ?)", s.site, Date.now());
    await run("INSERT INTO bones (person_id, amount, kind, ref, status, created_at) VALUES (?, 30, 'pr_merged', 'pr:8', 'ok', 1)", other);
    expect((await all("SELECT step_at FROM requests WHERE id = ?", s.site))[0].step_at, "the day of the release").toBeGreaterThan(Date.now() - DAY);
    await run("UPDATE prs SET merged_at = ? WHERE number = 8", Date.now() + MIN);
    await again(); expect(await bones()).toEqual(["pr_merged", "pr_released"]);
    await run("UPDATE requests SET step_at = ? WHERE id = ?", then, s.site); await run("DELETE FROM bones WHERE person_id = ?", s.dev);
    await again(); expect(await bones()).toEqual(["pr_merged", "pr_released"]);
    expect((await all("SELECT kind FROM bones WHERE person_id = ?", other)).map(b => b.kind)).toEqual(["pr_merged"]); expect(await on()).toBe(false);
    const paid = await state();
    await again(); expect(await state()).toEqual(paid); expect(dms).toEqual([]);
    // Taken back is not missing
    await run("DELETE FROM bones WHERE kind = 'pr_released'"); expect(await on()).toBe(true);
    await run("UPDATE bones SET status = 'revoked'"); expect(await on()).toBe(false);
    // A maintainer's own pull request earns none, so none is missing
    await run("DELETE FROM bones"); expect(await on()).toBe(true);
    await run("INSERT INTO role_cache (github_id, role, checked_at) VALUES ('7', 'maint', ?)", Date.now()); expect(await on()).toBe(false);
  });
  it("Done by hand ends it, and the station's log has who pressed it", async () => {
    const s = await scene(), [cookie] = await signedIn("Tarik C", { github: "tarikbc", maint: true }), [other] = await signedIn("Else");
    const press = (key, o = {}) => call("/board/control-room/events/done", { method: "POST", cookie, form: { key }, headers: { "x-zb-async": "1" }, ...o });
    await left("closed", `m,${s.site}f`); await left("closed", `m,${s.site}f`, 2, 6);
    const old = `begun:5:closed:d1:m,${s.site}f`, young = `begun:6:closed:d1:m,${s.site}f`;
    const page = await (await call("/board/control-room?open=prs", { cookie })).text();
    expect(page).toContain(`name="key" value="${old}"`); expect(page).not.toContain(`value="${young}"`);
    expect((await press(old, { cookie: other })).status).toBe(404);
    expect((await (await press(young)).json()).ok).toBe("not-same");
    expect((await (await press("v")).json()).ok).toBe("not-same");
    expect(await all("SELECT id FROM webhook_deliveries")).toHaveLength(2);
    expect((await (await press(old)).json()).ok).toBe("by-hand");
    expect((await (await press(old)).json()).ok).toBe("not-same");
    expect((await all("SELECT id FROM webhook_deliveries")).map(r => r.id)).toEqual([young]);
    expect(await all("SELECT a.key, n.step, n.via, n.note FROM alarm_notes n JOIN alarms a ON a.id = n.alarm_id")).toEqual([{ key: "events", step: "note", via: "Tarik C", note: "Pull request #5, closed: done by hand" }]);
    expect(await (await call("/board/control-room?open=prs", { cookie })).text()).toContain("Pull request #5, closed: done by hand");
  });
});
