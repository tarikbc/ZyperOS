// A maintainer's link and GitHub's events of the same pull request, in every
// order (linkPr and onPull in src/github.js): a merge and a close are ends for
// both, and an older event takes nothing back.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, person, request } from "./helpers.js";
import { linkPr, unlinkPr, askPull } from "../src/github.js";
import { newIsolate } from "../src/reads.js";

const SECRET = "hooksecret", RID = "111111111111111111", T0 = Date.UTC(2026, 11, 20, 10), at = s => new Date(T0 + s * 1000).toISOString();
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const E = () => ({ ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS", DISCORD_TOKEN: "bot" });
let github, dms, delivery = 0, id;
beforeEach(async () => {
  await wipe(); dms = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    const u = String(url);
    if (u.endsWith("/pulls/5")) return Response.json(github);
    if (u.endsWith("/users/@me/channels")) return Response.json({ id: "dm" });
    if (u.endsWith("/channels/dm/messages")) { dms.push(JSON.parse(init.body).content); return Response.json({ id: "m" }); }
    throw new Error("unexpected fetch " + u);
  });
  const fan = await person("fan"), dev = await person("dev");
  await run("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?), ('github', '7', ?)", RID, fan, dev);
  id = await request({ status: "progress", kind: "bug", person_id: fan });
  await run("UPDATE requests SET area = 'site' WHERE id = ?", id);
  await run("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", id, fan);
});
afterEach(() => { vi.restoreAllMocks(); newIsolate(); });

const pr = (s, o = {}) => ({ number: 5, title: "A fix", body: "", state: "open", draft: false, merged: false, merge_commit_sha: null, merged_at: null, updated_at: at(s), user: { id: 7, login: "dev", type: "User" }, author_association: "OWNER", ...o });
const merged = s => pr(s, { state: "closed", merged: true, merge_commit_sha: "abc", merged_at: at(s) });
const closed = s => pr(s, { state: "closed" });
async function event(action, pull_request) {
  const body = JSON.stringify({ action, pull_request }), enc = new TextEncoder(), waits = [];
  const k = await crypto.subtle.importKey("raw", enc.encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, enc.encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  const r = await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": "pull_request", "X-GitHub-Delivery": "l" + (++delivery), "X-Hub-Signature-256": sig } }), E(), { waitUntil: p => waits.push(p) });
  await Promise.all(waits);
  expect(r.status).toBe(200);
}
// The link, with what comes between GitHub's answer and the write
async function link(meanwhile = async () => {}) {
  const u = await askPull(E(), 5), waits = [];
  await meanwhile();
  const out = await linkPr(E(), { waitUntil: p => waits.push(p) }, u, id, "fixes");
  await Promise.all(waits);
  return out;
}
const state = async () => ({ links: await all("SELECT number, rel, state, merge_sha, manual FROM prs"), item: (await all("SELECT status FROM requests"))[0].status,
  lines: (await all("SELECT text FROM events WHERE text != 'Set by the test' ORDER BY id")).map(e => e.text), bones: (await all("SELECT kind FROM bones ORDER BY kind")).map(b => b.kind), told: dms.length });
const DONE = { links: [{ number: 5, rel: "fixes", state: "merged", merge_sha: "abc", manual: 1 }], item: "released", lines: ["Pull request #5 fixes it", "#5 merged", "Released"], bones: ["bug_fixed", "pr_merged", "pr_released"], told: 1 };

describe("a maintainer's link beside GitHub's events", () => {
  it("the merge comes between GitHub's answer and the link: the link is a merged one, and the item moves once", async () => {
    github = pr(1);
    await link(() => event("closed", merged(2)));
    expect(await state()).toEqual(DONE);
  });
  it("a close comes between them: nothing is linked", async () => {
    github = pr(1);
    expect(await link(() => event("closed", closed(2)))).toEqual({ closed: true });
    expect(await state()).toMatchObject({ links: [], item: "progress", lines: [] });
  });
  it("a merged link: no older event opens it again, and the merge's own event later changes nothing", async () => {
    // The Board had an event of the pull request before, so its time is kept
    await event("synchronize", pr(1));
    github = merged(3); await link();
    expect(await state()).toEqual(DONE);
    for (const [action, p] of [["edited", pr(1)], ["synchronize", pr(2)], ["opened", pr(0, { body: "Fixes zyperos.com/board/999" })], ["closed", merged(3)]]) {
      await event(action, p);
      expect(await state(), action).toEqual(DONE);
    }
  });
  it("an open link: GitHub's next event says what it is, a merge or a close", async () => {
    github = pr(1); await link();
    await event("edited", pr(0));
    expect((await state()).links).toMatchObject([{ state: "open", manual: 1 }]);
    await event("closed", merged(2));
    expect(await state()).toEqual(DONE);
  });
  it("one that GitHub says is open again after its close is linked, though the event of it is not here yet", async () => {
    await event("closed", closed(1));
    github = pr(5);
    expect(await link()).toEqual({ already: false });
    expect((await state()).links).toMatchObject([{ state: "open" }]);
    await event("reopened", pr(5));
    expect((await state()).links).toMatchObject([{ state: "open", manual: 1 }]);
  });
  it("a merged link that was taken out does not come back with an older event", async () => {
    await run("UPDATE requests SET area = 'firmware'");
    globalThis.fetch.mockImplementation(async url => (String(url).includes("/releases?") ? Response.json([]) : Response.json(github)));
    github = merged(3); await link();
    expect(await unlinkPr(E(), { waitUntil() {} }, id, 5)).toEqual({ gone: true });
    const gone = await state(), body = `Fixes zyperos.com/board/${id}`;
    // Any event of it, older or its own merge, and once more
    for (const [action, p] of [["opened", pr(0)], ["edited", pr(1)], ["synchronize", pr(2)], ["closed", merged(3)], ["edited", merged(4)], ["opened", pr(0)], ["closed", merged(3)]]) {
      await event(action, { ...p, body });
      expect(await state(), action).toEqual(gone);
    }
    expect([gone.links, gone.item, gone.told]).toEqual([[], "progress", 0]);
  });
  it("one taken out while it was open stays out, with each push, a new text and the merge, until a maintainer links it again", async () => {
    const body = `Fixes zyperos.com/board/${id}`;
    github = pr(1); await link();
    expect(await unlinkPr(E(), { waitUntil() {} }, id, 5)).toEqual({ gone: true });
    const gone = await state();
    for (const [action, p] of [["synchronize", pr(2)], ["edited", pr(3)], ["closed", closed(4)], ["reopened", pr(5)]]) {
      await event(action, { ...p, body });
      expect(await state(), action).toEqual(gone);
    }
    github = pr(5); await link();
    await event("synchronize", { ...pr(6), body });
    expect((await state()).links).toMatchObject([{ state: "open", manual: 1 }]);
    await unlinkPr(E(), { waitUntil() {} }, id, 5);
    const again = await state();
    await event("closed", { ...merged(7), body });
    expect(await state()).toEqual(again);
    expect(again.item).toBe("progress");
  });
});
