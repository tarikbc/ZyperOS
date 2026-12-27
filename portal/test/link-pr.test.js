// A maintainer links a pull request to an item, and takes such a link out
// (linkPr and unlinkPr in src/github.js; the item's page and the MCP).
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, person, request, signedIn, ending, releaseTicks } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { linkPr } from "../src/github.js";
import { newIsolate } from "../src/reads.js";

const SECRET = "hooksecret", RID = "111111111111111111", MIN = 60000;
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
let pulls, releases, silent, asked, dms, m;
beforeEach(async () => {
  await wipe();
  pulls = {}; releases = []; silent = false; asked = []; dms = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    const u = String(url), p = u.match(/^https:\/\/api\.github\.com\/repos\/tarikbc\/ZyperOS\/pulls\/(\d+)$/);
    asked.push(u);
    if (new URL(u).hostname === "api.github.com" && silent) throw new Error("no answer");
    if (p) return pulls[p[1]] ? Response.json(pulls[p[1]]) : Response.json({ message: "Not Found" }, { status: 404 });
    if (u.includes("/compare/")) return Response.json({ status: "ahead" });
    if (u.includes("/releases?")) return Response.json(releases);
    if (u.endsWith("/users/@me/channels")) return Response.json({ id: "dm" });
    if (u.endsWith("/channels/dm/messages")) { dms.push(JSON.parse(init.body).content); return Response.json({ id: "m" }); }
    throw new Error("unexpected fetch " + u);
  });
  [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
});
afterEach(() => { vi.restoreAllMocks(); newIsolate(); });

const OVER = { GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS", GITHUB_WEBHOOK_SECRET: SECRET, DISCORD_TOKEN: "bot" };
const pull = (number, o = {}) => (pulls[number] = { number, title: "A fix", state: "open", draft: false, merged: false, merge_commit_sha: "tmp", merged_at: null, user: { id: 77, login: "dev" }, ...o });
const merged = (number, ago = 60 * MIN) => pull(number, { state: "closed", merged: true, merge_commit_sha: "abc" + number, merged_at: new Date(Date.now() - ago).toISOString() });
const link = (id, number, rel = "fixes", o = {}) => call(`/board/${id}/pr`, { method: "POST", cookie: m, form: { number: String(number), rel }, envOver: OVER, ...o });
const unlink = (id, number, o = {}) => call(`/board/${id}/pr/remove`, { method: "POST", cookie: m, form: { number: String(number) }, envOver: OVER, ...o });
const toast = r => ((r.headers.get("set-cookie") || "").match(/zb_ok=([\w-]+)/) || [])[1];
const lines = async id => (await all("SELECT text FROM events WHERE request_id = ? AND text != 'Set by the test' ORDER BY id", id)).map(e => e.text);
const status = async id => (await one("SELECT status FROM requests WHERE id = ?", id)).status;
const links = () => all("SELECT number, request_id, rel, state, merge_sha, manual FROM prs ORDER BY number, request_id");
const says = async r => ((await r.text()).match(/<h1>([^<]*)<\/h1>/) || [])[1];
const release = (tag, o = {}) => ({ tag_name: tag, prerelease: tag.includes("-rc."), draft: false, published_at: new Date().toISOString(), body: "", ...o });
async function dev() { const d = await person("dev"); await run("INSERT INTO identities (provider, provider_id, person_id) VALUES ('github', '77', ?)", d); return d; }
async function item(o = {}) {
  const fan = await person("fan"), id = await request({ status: "progress", kind: "bug", person_id: fan, ...o });
  await run("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)", RID, fan);
  await run("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", id, fan);
  if (o.area) await run("UPDATE requests SET area = ? WHERE id = ?", o.area, id);
  return [id, fan];
}
async function hook(event, payload) {
  const body = JSON.stringify(payload), enc = new TextEncoder(), waits = [];
  const k = await crypto.subtle.importKey("raw", enc.encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, enc.encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": event, "X-GitHub-Delivery": crypto.randomUUID(), "X-Hub-Signature-256": sig } }),
    { ...env, ORIGIN: "https://zyperos.com", ...OVER }, { waitUntil: p => waits.push(p) });
  await Promise.all(waits);
}

describe("a maintainer links a pull request on the item's page", () => {
  it("a merged one on a firmware item: the link, its lines and the author's bones now; the move and the messages with the release that has it", async () => {
    const [id] = await item(), d = await dev();
    merged(1225);
    releases = [release("v1.1.2", { published_at: new Date(Date.now() - 5 * 24 * 60 * MIN).toISOString() })];
    expect(toast(await link(id, 1225))).toBe("linked");
    expect(await links()).toEqual([{ number: 1225, request_id: id, rel: "fixes", state: "merged", merge_sha: "abc1225", manual: 1 }]);
    expect(await lines(id)).toEqual(["Pull request #1225 fixes it", "#1225 merged"]);
    expect(await all("SELECT person_id, kind FROM bones")).toEqual([{ person_id: d, kind: "pr_merged" }]);
    expect([await status(id), dms.length]).toEqual(["progress", 0]);
    // The pull request, and the releases: the newest is from before the merge, so it is not asked about
    expect(asked).toHaveLength(2);
    await hook("release", { action: "published", release: release("v1.1.3-rc.1") });
    await releaseTicks({ ...env, ORIGIN: "https://zyperos.com", ...OVER });
    expect(await status(id)).toBe("ready");
    expect(dms).toHaveLength(1);
  });
  it("one that a release has already moves the item at once, and a site item is live at once", async () => {
    const [id] = await item(); merged(5);
    releases = [release("v1.1.3")];
    await link(id, 5);
    expect(await one("SELECT status, released_in FROM requests WHERE id = ?", id)).toEqual({ status: "released", released_in: "1.1.3" });
    expect(dms).toEqual([expect.stringContaining("Released in 1.1.3")]);
    const site = await request({ status: "accepted" });
    await run("UPDATE requests SET area = 'site' WHERE id = ?", site);
    await link(site, 5);
    expect(await status(site)).toBe("released");
  });
  it.each([["a final", ["v1.1.3"], null], ["a test version and a final", ["v1.1.3-rc.1", "v1.1.3-rc.2", "v1.1.3"], "1.1.3-rc.1"]])("%s has the merge already: straight to Released, and everybody hears it once", async (_, tags, ready_in) => {
    // Written by somebody with no account here, whom Zyper writes to, and followed by two: one is on Discord, one has the bell alone
    const [id, fan] = await item({ person_id: null, origin_provider: "discord", origin_id: "222222222222222222" }), bell = await person("bell"), d = await dev();
    await run("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", id, bell);
    merged(5); releases = tags.map(t => release(t)).reverse();
    for (const said of ["linked", "linked-already", "linked-already"]) {
      expect(toast(await link(id, 5))).toBe(said);
      expect(await one("SELECT status, ready_in, released_in FROM requests WHERE id = ?", id)).toEqual({ status: "released", ready_in, released_in: "1.1.3" });
      // One move and one notice, never "Ready to test" before it
      expect(await lines(id)).toEqual(["Pull request #5 fixes it", "#5 merged", "Released in 1.1.3"]);
      expect(await all("SELECT person_id, text FROM updates ORDER BY person_id")).toEqual([fan, bell].map(p => ({ person_id: p, text: "Released in 1.1.3." })));
      expect(dms.map(t => t.split("\n")[0])).toEqual(["Released in 1.1.3.", "Released in 1.1.3."]);
      expect(await all("SELECT person_id, kind FROM bones ORDER BY kind")).toEqual([{ person_id: d, kind: "pr_merged" }, { person_id: d, kind: "pr_released" }]);
    }
  });
  it("Part of links and moves nothing", async () => {
    const [id] = await item({ area: "site" }); await dev(); merged(5);
    await link(id, "#5", "part");
    expect(await lines(id)).toEqual(["Pull request #5 is part of it", "#5 merged"]);
    expect([await status(id), (await all("SELECT * FROM bones")).length]).toEqual(["progress", 0]);
  });
  it("an open one, and a draft: GitHub's later merge moves the item as usual", async () => {
    const [id] = await item({ area: "site" }); await dev();
    pull(6, { draft: true }); await link(id, 6);
    expect(await links()).toMatchObject([{ state: "draft", merge_sha: null, manual: 1 }]);
    pull(6); await link(id, 6);
    expect(await links()).toMatchObject([{ state: "open", manual: 1 }]);
    await hook("pull_request", { action: "closed", pull_request: { ...merged(6), body: "No line here" } });
    expect(await status(id)).toBe("released");
    expect(await links()).toMatchObject([{ state: "merged", merge_sha: "abc6", manual: 1 }]);
    expect(await lines(id)).toEqual(["Pull request #6 fixes it", "#6 merged", "Released"]);
    expect(dms).toHaveLength(1);
  });
  it("refuses one closed without a merge, a number that does not exist, and says when GitHub is silent: nothing is written", async () => {
    const [id] = await item(), before = await lines(id);
    pull(7, { state: "closed" });
    let r = await link(id, 7); expect([r.status, await says(r)]).toEqual([409, "Pull request #7 was closed without a merge, so it cannot be linked."]);
    r = await link(id, 999); expect([r.status, await says(r)]).toEqual([404, "ZyperOS has no pull request with that number."]);
    const n = asked.length;
    r = await link(id, "https://github.com/other/repo/pull/7"); expect([r.status, asked.length]).toEqual([404, n]);
    merged(5); silent = true;
    vi.spyOn(console, "error").mockImplementation(() => {});
    r = await link(id, 5); expect([r.status, await says(r)]).toEqual([503, "GitHub did not answer, so nothing was linked. Try again in a minute."]);
    expect([await links(), await lines(id)]).toEqual([[], before]);
  });
  it("one from outside leaves the review queue, whose own Link writes the same", async () => {
    const [id] = await item(), other = await request({ status: "accepted" });
    const wait = n => run("INSERT INTO unlinked_prs (number, title, url, author_id, author_login, state, merge_sha, merged_at, created_at) VALUES (?, 'A fix', 'https://github.com/x', '77', 'dev', 'merged', ?, 1, 1)", n, "abc" + n);
    await wait(8); merged(8); await link(id, 8);
    expect(await all("SELECT number FROM unlinked_prs")).toEqual([]);
    await wait(9);
    await call("/board/inbox/pr/9/link", { method: "POST", cookie: m, form: { item: String(other), rel: "fixes" }, envOver: OVER });
    expect(await lines(other)).toEqual(["Pull request #9 fixes it", "#9 merged"]);
  });
  it("is for maintainers only, on the page as well", async () => {
    const [id] = await item(), [d] = await signedIn("other", { github: "other" }); merged(5);
    expect((await link(id, 5, "fixes", { cookie: d })).status).toBe(404);
    expect((await unlink(id, 5, { cookie: d })).status).toBe(404);
    expect(asked).toEqual([]);
    expect(await (await call(`/board/${id}`, { cookie: d })).text()).not.toContain(`action="/board/${id}/pr"`);
    const t = await (await call(`/board/${id}`, { cookie: m })).text();
    expect(t).toContain(`action="/board/${id}/pr"`);
    expect(t).toContain("For maintainers only. It moves the item in public");
  });
  it("an item that is not on the board is refused; one that is released already keeps its step", async () => {
    merged(5); await dev();
    for (const s of ["closed", "merged", "new", "hidden"]) { const id = await request({ status: s }); expect((await link(id, 5)).status, s).toBe(409); }
    expect([await links(), asked]).toEqual([[], []]);
    const [id] = await item({ status: "released" });
    expect(toast(await link(id, 5))).toBe("linked");
    expect([await status(id), dms.length]).toEqual(["released", 0]);
    expect((await all("SELECT kind FROM bones")).map(b => b.kind)).toEqual(["pr_merged"]);
  });
});

describe("the same link again", () => {
  const state = async () => ({ links: await links(), items: await all("SELECT id, status, released_in FROM requests ORDER BY id"), lines: await all("SELECT request_id, text FROM events ORDER BY request_id, text"), updates: await all("SELECT person_id, request_id, text FROM updates ORDER BY person_id, text"),
    bones: await all("SELECT person_id, kind, ref FROM bones ORDER BY person_id, kind"), toys: await all("SELECT person_id, toy FROM toys ORDER BY person_id, toy"), ranks: await all("SELECT id, rank_role FROM people ORDER BY id") });
  it("does nothing, and says so", async () => {
    const [id] = await item({ area: "site" }); await dev(); merged(5);
    await link(id, 5);
    const once = await state(), told = dms.length;
    expect(toast(await link(id, 5))).toBe("linked-already");
    expect(await state()).toEqual(once);
    expect(dms).toHaveLength(told);
  });
  it("finishes one that was cut short, after each of its queries, with nothing twice", async () => {
    const scene = async () => { const [id] = await item({ area: "site", kind: "idea" }); await dev(); return id; };
    const u = id => [{ number: 5, state: "merged", merge_sha: "abc5", merged_at: Date.now() - MIN, author_id: "77" }, id, "fixes"];
    const go = async (id, DB) => { const waits = []; try { await linkPr({ ...env, ...OVER, DB, ORIGIN: "https://zyperos.com" }, { waitUntil: p => waits.push(p.catch(() => {})) }, ...u(id)); } finally { await Promise.all(waits); } };
    await wipe(); await go(await scene(), env.DB);
    const whole = await state(), told = dms.length;
    expect([whole.items[0].status, told]).toEqual(["released", 1]);
    let cuts = 0;
    for (let at = 0; at < 200; at++) {
      await wipe(); dms = [];
      const id = await scene(), d = ending(at);
      await go(id, d.DB).catch(() => {});
      if (!d.over()) break;
      cuts++;
      await go(id, env.DB);
      expect(await state(), `cut after ${at} queries`).toEqual(whole);
      expect(dms.length, `messages after ${at}`).toBeLessThanOrEqual(told);
    }
    expect(cuts).toBeGreaterThan(20);
  }, 0);
  it("another word for a maintainer's link changes it; the pull request's own word stays", async () => {
    const [id] = await item({ area: "site" }); merged(5);
    await link(id, 5, "part"); await link(id, 5, "fixes");
    expect(await links()).toMatchObject([{ rel: "fixes" }]);
    expect(await status(id)).toBe("released");
    const own = await request({ status: "progress" });
    await run("INSERT INTO prs (number, request_id, rel, state) VALUES (5, ?, 'part', 'merged')", own);
    const r = await link(own, 5); expect([r.status, await says(r)]).toEqual([409, "The text of pull request #5 links it already, as: Part of."]);
  });
});

describe("a maintainer takes a link out", () => {
  it("one that a maintainer made, with a line; linked again it is written again", async () => {
    const [id] = await item(); merged(5); await link(id, 5);
    expect(await (await call(`/board/${id}`, { cookie: m })).text()).toContain("Remove the link to #5");
    expect(await (await call(`/board/${id}`)).text()).not.toContain("Remove the link to #5");
    expect(toast(await unlink(id, 5))).toBe("saved");
    expect(await links()).toEqual([]);
    await link(id, 5);
    expect(await lines(id)).toEqual(["Pull request #5 fixes it", "#5 merged", "Pull request #5 is no longer linked", "Pull request #5 fixes it", "#5 merged"]);
  });
  it("never one that the pull request's text makes, nor one that is not there", async () => {
    const [id] = await item();
    await run("INSERT INTO prs (number, request_id, rel, state) VALUES (5, ?, 'fixes', 'open')", id);
    expect((await unlink(id, 5)).status).toBe(409);
    expect((await unlink(id, 6)).status).toBe(404);
    expect(await links()).toHaveLength(1);
    expect(await (await call(`/board/${id}`, { cookie: m })).text()).not.toContain("Remove the link to #5");
  });
  it("not after it moved the item; one made after the move goes", async () => {
    const [id] = await item({ area: "site" }); merged(5); merged(6); await link(id, 5);
    const r = await unlink(id, 5);
    expect(r.status).toBe(409);
    expect(await says(r)).toContain("This link moved the item to Released, so it stays.");
    await run("UPDATE requests SET step_at = step_at - 60000 WHERE id = ?", id);
    await run("UPDATE events SET created_at = created_at - 60000 WHERE request_id = ?", id);
    await link(id, 6);
    expect(toast(await unlink(id, 6))).toBe("saved");
    expect((await links()).map(l => l.number)).toEqual([5]);
  });
  it("an open one that held the item back: the item moves", async () => {
    const [id] = await item({ area: "site" }); pull(6); merged(5);
    await link(id, 6); await link(id, 5);
    expect(await status(id)).toBe("progress");
    await unlink(id, 6);
    expect(await status(id)).toBe("released");
  });
});

describe("the tools", () => {
  it("link_pr waits for the maintainer's OK, since it moves an item in public", async () => {
    const [id] = await item(), tok = await toolToken(m), s = await session(tok); merged(5);
    const bad = await tool(tok, s.id, "link_pr", { id, number: 5, rel: "both" }, { envOver: OVER });
    expect(bad.isError || bad.error).toBeTruthy();
    const r = await tool(tok, s.id, "link_pr", { id, number: 5, rel: "fixes" }, { envOver: OVER });
    expect(r.data).toMatchObject({ waiting: expect.stringContaining("/board/inbox/sessions"), summary: `Link pull request #5 to #${id} (Fixes)` });
    expect([await links(), asked]).toEqual([[], []]);
    const approve = d => call(`/board/inbox/sessions/${d}`, { method: "POST", cookie: m, form: { action: "approve" }, envOver: OVER });
    await approve(r.data.draft);
    expect(await links()).toMatchObject([{ number: 5, request_id: id, rel: "fixes", state: "merged", manual: 1 }]);
    expect((await one("SELECT via FROM events WHERE text = 'Pull request #5 fixes it'")).via).toBe("Claude Code");
    // A refusal is said, and the draft still waits
    const none = await tool(tok, s.id, "link_pr", { id, number: 999, rel: "part" }, { envOver: OVER });
    await approve(none.data.draft);
    expect(await one("SELECT status, result FROM mcp_drafts WHERE id = ?", none.data.draft)).toEqual({ status: "waiting", result: "ZyperOS has no pull request with that number." });
  });
  it("unlink_pr waits for it too, since an item that only the link held back moves in public", async () => {
    const [id] = await item({ area: "site" }), tok = await toolToken(m), s = await session(tok);
    pull(6); merged(5); await link(id, 6); await link(id, 5);
    const before = [await links(), await lines(id)];
    const bad = await tool(tok, s.id, "unlink_pr", { id, number: 0 }, { envOver: OVER });
    expect(bad.isError || bad.error).toBeTruthy();
    const r = await tool(tok, s.id, "unlink_pr", { id, number: 6 }, { envOver: OVER });
    expect(r.data).toMatchObject({ waiting: expect.stringContaining("/board/inbox/sessions"), summary: `Remove the link of pull request #6 to #${id}` });
    expect([await links(), await lines(id)]).toEqual(before);
    expect([await status(id), dms.length]).toEqual(["progress", 0]);
    // The maintainer reads the item, the pull request and what it does
    const page = await (await call("/board/inbox/sessions", { cookie: m })).text();
    expect(page).toContain(`Remove the link of pull request #6 to #${id}`);
    expect(page).toContain("Pull request: #6");
    await call(`/board/inbox/sessions/${r.data.draft}`, { method: "POST", cookie: m, form: { action: "approve" }, envOver: OVER });
    expect((await links()).map(l => l.number)).toEqual([5]);
    expect([await status(id), dms.length]).toEqual(["released", 1]);
  });
  it("both say who may use them, and that they move an item in public", async () => {
    const { DEFS } = await import("../src/mcp/writes.js");
    for (const name of ["link_pr", "unlink_pr"]) {
      expect(DEFS[name]).toMatchObject({ maint: true, public: true });
      expect(DEFS[name].description, name).toMatch(/^Maintainers only: this (moves|can move) an item in public/);
    }
  });
  it("nobody else has them", async () => {
    const [id] = await item(), [c] = await signedIn("other", { github: "other" }), tok = await toolToken(c), s = await session(tok); merged(5);
    for (const [name, args] of [["link_pr", { id, number: 5, rel: "fixes" }], ["unlink_pr", { id, number: 5 }]]) {
      const r = await tool(tok, s.id, name, args, { envOver: OVER });
      expect(r.isError || r.error, name).toBeTruthy();
    }
    expect([await links(), asked, await all("SELECT id FROM mcp_drafts")]).toEqual([[], [], []]);
  });
});
