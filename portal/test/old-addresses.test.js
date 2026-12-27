// Where the addresses of To review, and the links to a row, end: followed as a
// browser does, as a maintainer and as nobody. The Control Room is there for
// maintainers alone, so for nobody each ends as that page does, Not found.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { tellPending } from "../src/discord.js";

const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const CR = "/board/control-room";
let c, me;
beforeEach(async () => { await wipe(); [c, me] = await signedIn("tarik", { github: "tarikbc", maint: true }); });
afterEach(() => vi.restoreAllMocks());

// { at, status, text } of the last page; an address that comes twice is a loop
async function follow(path, cookie) {
  const seen = [];
  for (let at = path; ;) {
    expect(seen, `${path} goes in a circle`).not.toContain(at);
    seen.push(at);
    const r = await call(at.split("#")[0], { cookie }), to = r.headers.get("location");
    if (r.status < 300 || r.status > 399) return { at, status: r.status, text: await r.text() };
    expect(to, at).toMatch(/^\/board/);
    at = to;
  }
}
const nobody = async path => { const r = await follow(path); expect([r.status, r.text.includes("Not found"), r.text.includes('id="cr"')], `${path}, nobody`).toEqual([404, true, false]); return r; };
const gone = id => run("UPDATE requests SET status = 'accepted' WHERE id = ?", id);

describe("the old addresses of To review", () => {
  it("lead to where its parts are now", async () => {
    await request({ title: "A post" }); await request({ status: "draft", title: "Moved here" });
    for (const [path, to, has] of [["/board/inbox", `${CR}#for-you`, 'id="for-you"'], ["/board/inbox?all=1", `${CR}?open=triage`, '<section class="xp side" data-sheet="triage" aria-label="Triage">'], ["/board/inbox?drafts=1", `${CR}/drafts`, "Moved here"]]) {
      const r = await follow(path, c);
      expect([r.at, r.status], path).toEqual([to, 200]);
      expect(r.text, path).toContain(has);
      expect((await nobody(path)).at, path).toBe(to);
    }
    // Somebody signed in who is no maintainer: the same
    const [player] = await signedIn("sami");
    expect((await follow("/board/inbox", player)).status).toBe(404);
  });
  it("of one post lead to its row, and to the item when it is a row no more", async () => {
    const id = await request({ title: "A post" }), path = `/board/inbox/${id}`;
    const r = await follow(path, c);
    expect([r.at, r.status]).toEqual([`${CR}?row=post-${id}`, 200]);
    expect(r.text).toContain(`id="fy-post-${id}" open>`);
    await nobody(path);
    await gone(id);
    expect(await follow(path, c)).toMatchObject({ at: `/board/${id}`, status: 200 });
    await nobody(path);
    // Merged into another, it ends at that one; one that never was is not found
    const into = await request({ status: "accepted", title: "The other" });
    await run("UPDATE requests SET status = 'merged', merged_into = ? WHERE id = ?", into, id);
    expect(await follow(path, c)).toMatchObject({ at: `/board/${into}?merged=${id}`, status: 200 });
    expect((await follow("/board/inbox/99999", c)).status).toBe(404);
  });
});

describe("the links that a message carries", () => {
  it("#mod-log's opens the post's row, and the item when the row is gone", async () => {
    const id = await request({ title: "A post" }), sent = [];
    await run("UPDATE requests SET created_at = created_at - 1000");
    vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => { if (String(url).startsWith("https://discord.com/")) sent.push(JSON.parse(init.body).content); return Response.json({ id: "m" }); });
    await tellPending({ ...env, DISCORD_TOKEN: "b", DISCORD_REVIEW_ID: "MOD", ORIGIN: "https://zyperos.com" });
    const link = sent[0].match(/https:\/\/zyperos\.com(\/board\/\S+)/)[1];
    expect(link).toBe(`${CR}?row=post-${id}`);
    const r = await follow(link, c);
    expect([r.at, r.status, r.text.includes(`id="fy-post-${id}" open>`)]).toEqual([link, 200, true]);
    await nobody(link);
    await gone(id);
    expect(await follow(link, c)).toMatchObject({ at: `/board/${id}`, status: 200 });
    await nobody(link);
  });
  it("the bell's is the item's own page, for everybody, and names no page of review", async () => {
    const [s, sami] = await signedIn("sami"), id = await request({ title: "A post", person_id: sami });
    await call(`/board/inbox/${id}/accept`, { method: "POST", cookie: c, form: {} });
    const t = await (await call("/board/updates", { cookie: s })).text(), links = [...t.matchAll(/<li class="[^"]*"><a href="([^"]+)"/g)].map(m => m[1]);
    expect(links).toEqual([`/board/${id}`]);
    for (const cookie of [s, c, undefined]) expect(await follow(links[0], cookie)).toMatchObject({ at: `/board/${id}`, status: 200 });
    expect((await import("../src/notify.js?raw")).default).not.toMatch(/board\/(inbox|control-room)/);
  });
});

describe("a link to a row that is gone", () => {
  it("opens the item, or the report", async () => {
    const id = await request({ status: "accepted", title: "Done" });
    await run("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)");
    await run("INSERT INTO reports (id, version, person_id, handheld, created_at, sent_at, checked) VALUES (9, '1.1.3-rc.1', ?, 'R36S', 1, 1, 1)", me);
    for (const [row, to] of [...["post", "item", "close", "claim"].map(k => [`${k}-${id}`, `/board/${id}`]), ["report-9", "/board/t/1.1.3-rc.1/report/9"]]) {
      expect(await follow(`${CR}?row=${row}`, c), row).toMatchObject({ at: to, status: 200 });
      await nobody(`${CR}?row=${row}`);
    }
  });
  it("a row that is of nothing, or of another kind, opens the room", async () => {
    for (const row of ["report-10", "pr-5", "decision-5", "post-", "post-1x"]) expect((await follow(`${CR}?row=${row}`, c)), row).toMatchObject({ at: `${CR}?row=${row}`, status: 200 });
  });
});
