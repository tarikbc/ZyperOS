// A new post on its row of the Control Room: its words, who sent it, every
// answer, and the draft that waits on it. (The Discord notice of what waits for
// review is in review-wait.test.js, ZyperBot's part in zyperbot.test.js, the
// addresses of the page it had before in old-addresses.test.js)
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";

const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run(), one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const CR = "/board/control-room";
let c, me;
beforeEach(async () => { await wipe(); [c, me] = await signedIn("tarik", { github: "tarikbc", maint: true }); });
const page = async (q = "", cookie = c) => (await call(CR + q, { cookie })).text();
const rowIn = (t, id) => { const at = t.indexOf(`id="fy-post-${id}"`); return at < 0 ? "" : t.slice(at).split('<details class="fy ')[0].split("</section>")[0]; };
const ids = t => [...t.matchAll(/ id="fy-(post-\d+)"/g)].map(m => m[1]);
const go = async (path, o = {}) => (await call(path, { cookie: c, ...o })).headers.get("location");

describe("the row of a new post", () => {
  it("has its words, the original of a translated one, who sent it and every answer", async () => {
    const [, sami] = await signedIn("sami <s>"), id = await request({ kind: "bug", title: "Vulken <Support>", body: "It <stops>", board: "V22", found_on: "1.1.2", person_id: sami });
    await run("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '1', ?)", sami);
    await run("UPDATE people SET discord_created_at = ? WHERE id = ?", Date.now() - 2 * 365 * 86400000, sami);
    await run("UPDATE requests SET lang = 'pt', orig_title = 'Título <x>', orig_body = 'Ele para' WHERE id = ?", id);
    const r = rowIn(await page(), id);
    expect(r).toContain('<span class="q">Vulken &lt;Support&gt;</span>');
    expect(r).toMatch(/<span class="who">Bug · GKD Pixel 2<small>waits /);
    expect(r).toContain('<span class="by">from sami &lt;s&gt;</span>');
    expect(r).toMatch(new RegExp(`<p class="meta">Bug · GKD Pixel 2 · V22 · 1\\.1\\.2 · <a href="/board/${id}"[^>]*>#${id}<`));
    expect(r).toContain('<div class="body rich"><p>It &lt;stops&gt;</p></div>');
    expect(r).toContain(`<details class="fold" id="orig-${id}"><summary>Translated from Portuguese</summary><p class="body"><b>Título &lt;x&gt;</b>\nEle para</p></details>`);
    expect(r).toContain("Discord account 2 years old");
    expect(r).toContain("1 post today");
    // Accept first, then the others, each with the item's own form or page
    const at = [`action="/board/inbox/${id}/accept"><button class="btn pri full">Accept`, `href="/board/inbox/${id}/merge" target="_blank"`, `<details class="closepick" id="close-pick-${id}">`, `action="/board/inbox/${id}/hide"`].map(x => r.indexOf(x));
    expect(at.every((x, i) => x > (i ? at[i - 1] : 0)), at.join(" ")).toBe(true);
    expect(r).not.toContain("/block");
  });
  it("with 3 posts in 10 minutes there is Hide all and block too", async () => {
    const [, p] = await signedIn("spam"), all = [];
    for (let i = 0; i < 3; i++) all.push(await request({ title: "FREE " + i, person_id: p }));
    const r = rowIn(await page(), all[0]);
    expect(r).toContain('<span class="flag">3 posts in 10 minutes</span>');
    expect(r).toContain("Hide all from spam and block");
    expect(await go(`/board/inbox/${all[0]}/block`, { method: "POST", form: {} })).toBe(CR);
    expect(ids(await page())).toEqual([]);
  });
  it("every answer comes back to the Control Room, and the row goes", async () => {
    const into = await request({ status: "accepted", title: "One" });
    for (const [what, form] of [["accept", {}], ["hide", {}], ["close", { other: "A test" }], [`merge/${into}`, {}]]) {
      const id = await request({ title: "A post" });
      expect(ids(await page())).toEqual([`post-${id}`]);
      expect(await go(`/board/inbox/${id}/${what}`, { method: "POST", form }), what).toBe(CR);
      expect(ids(await page()), what).toEqual([]);
    }
  });
  it("another tool's draft on it is in the same row, before Accept, with its words to edit", async () => {
    const id = await request({ title: "A post" });
    const d = (await one("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'A tool', 'comment', ?, 's', ?, 1) RETURNING id", me, JSON.stringify({ id, body: "Which <game>?" }), id)).id;
    const t = await page(), r = rowIn(t, id);
    expect(t).not.toContain(`id="fy-item-${id}"`);
    expect(r.indexOf(`value="approve:${d}"`)).toBeGreaterThan(0);
    expect(r.indexOf(`value="approve:${d}"`)).toBeLessThan(r.indexOf(`/board/inbox/${id}/accept"><button class="btn full">Accept`));
    expect(r).toContain("Which &lt;game&gt;?</textarea>");
    // The address of the draft's row is that row's
    expect(await go(`${CR}?row=item-${id}`)).toBe(`${CR}?row=post-${id}`);
    // Decided, the post is no row, and the draft that still waits is one
    await call(`/board/inbox/${id}/accept`, { method: "POST", cookie: c, form: {} });
    expect(await page()).toContain(`id="fy-item-${id}"`);
  });
  it("30 at most are drawn, the oldest, with how many wait; a link to another draws that one too", async () => {
    const all = [];
    for (let i = 0; i < 32; i++) { all.push(await request({ title: "Post " + i })); await run("UPDATE requests SET created_at = ? WHERE id = ?", Date.now() - (60 - i) * 60000, all[i]); }
    const t = await page();
    expect(ids(t)).toEqual(all.slice(0, 30).map(id => `post-${id}`));
    expect(t).toContain('For you <span class="cnt some">32</span>');
    expect(t).toContain("The oldest 30 of 32. The rest show as these are sorted.");
    const last = await page(`?row=post-${all[31]}`);
    expect(ids(last)).toHaveLength(31);
    expect(last).toContain(`id="fy-post-${all[31]}" open>`);
  });
});

describe("editing a post under review", () => {
  it("the row has Edit, and saving comes back to it", async () => {
    const id = await request({ status: "new", title: "Vulken Support" }), back = `${CR}?row=post-${id}`;
    expect(rowIn(await page(), id)).toContain(`href="/board/${id}/edit?from=inbox"`);
    const form = await (await call(`/board/${id}/edit?from=inbox`, { cookie: c })).text();
    expect(form).toContain('name="from" value="inbox"');
    expect(form).toContain(`<a class="back" href="${back}">‹ Control Room</a>`);
    const r = await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Vulkan support", body: "Vulkan for ports and cores", kind: "idea", handheld: "Every handheld", from: "inbox" } });
    expect(r.headers.get("location")).toBe(back);
    expect(await one("SELECT title, status FROM requests WHERE id = ?", id)).toEqual({ title: "Vulkan support", status: "new" });
    for (const what of ["close", "merge"]) {
      expect(await (await call(`/board/inbox/${id}/${what}`, { cookie: c })).text(), what).toContain(`<a class="back" href="${back}">‹ Control Room</a>`);
      expect(await (await call(`/board/inbox/${id}/${what}?back=1`, { cookie: c })).text(), what).toContain(`<a class="back" href="/board/${id}">‹ The request</a>`);
    }
  });
});

describe("the notices of #mod-log", () => {
  const seen = async () => (await one("SELECT value FROM settings WHERE key = 'inbox_seen_at'") || {}).value;
  it("count as seen when the page is opened, and not when an open page looks again", async () => {
    await call(CR + "/stamp", { cookie: c });
    await call(CR, { cookie: c, headers: { "x-zb-live": "1" } });
    expect(await seen()).toBeUndefined();
    const t = Date.now();
    await call(CR, { cookie: c });
    expect(Number(await seen())).toBeGreaterThanOrEqual(t);
    expect(await (await call("/board/board.js")).text()).toContain('"x-zb-live": "1"');
  });
});
