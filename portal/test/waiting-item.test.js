// A New item's link for a visitor: its title and its text, marked as waiting,
// and nothing else of it (src/pages/request.js, waitingPage)
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person } from "./helpers.js";
import { setStatus } from "../src/db.js";
import { discordPost } from "../src/discordpost.js";
beforeEach(wipe);
const ON = { PAGE_CACHE_SECONDS: "300" };
const TITLE = "Sound stops after sleep", BODY = "First line\nSee https://example.com/clip and www.example.org";
const plain = (o = {}) => request({ kind: "bug", title: TITLE, body: BODY, handheld: "R36S", ...o });
// From a form that said that its link is open (linkOpen in src/requests.js)
const item = async o => { const id = await plain(o); await env.DB.prepare("INSERT INTO settings (key, value) VALUES (?, '1')").bind("waiting_link:" + id).run(); return id; };
const text = async r => (await r).text();
const main = t => t.slice(t.indexOf("<main"), t.indexOf("</main>"));
const head = t => t.slice(0, t.indexOf("</head>"));
const set = (id, sql, ...v) => env.DB.prepare(`UPDATE requests SET ${sql} WHERE id = ?`).bind(...v, id).run();

describe("a New item's link, for someone who is not signed in", () => {
  it("shows its mark first, then its title, text, kind, handheld and date", async () => {
    const id = await item({ person_id: await person("Reporter Name") }), r = await call(`/board/${id}`), t = await r.text(), m = main(t);
    expect(r.status).toBe(200);
    expect(m).toContain("Waiting for a maintainer to accept it.");
    expect(m.indexOf("Waiting for a maintainer to accept it.")).toBeLessThan(m.indexOf(TITLE));
    for (const x of [TITLE, "First line", "Bug", "R36S", "<time"]) expect(m, x).toContain(x);
  });
  it("shows nothing else of it: no reporter, board, version, original words, files, comments, history or edits", async () => {
    const who = await person("Reporter Name"), id = await item({ person_id: who });
    await set(id, "board = 'Secret Panel 9', found_on = '1.0.9', installed = 'By a card', restart = 'E77', orig_title = 'Titolo primo', orig_body = 'Testo primo', lang = 'it'");
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'A comment here', 1)").bind(id, who).run();
    const m = main(await text(call(`/board/${id}`)));
    expect(m).toContain(TITLE);
    for (const x of ["Reporter Name", "Secret Panel 9", "1.0.9", "By a card", "E77", "Titolo primo", "Testo primo", "A comment here", "Activity", "Logs", "<img", "<video", "/board/media/", "<textarea", "Manage"]) expect(m, x).not.toContain(x);
  });
  it("makes no link of an address in the text, and no markup of it", async () => {
    const id = await item({ body: BODY + "\n<a href=\"https://bad.example\">x</a>\n[words](https://more.example/a)" }), m = main(await text(call(`/board/${id}`)));
    expect(m).toContain("https://example.com/clip");
    expect(m).not.toMatch(/<a\b[^>]*example/);
    expect(m).toContain("&lt;a href=");
    expect(m).toContain("words (https://more.example/a)");
  });
  it("sends Vote and Follow to the sign-in, and back to this item", async () => {
    const id = await item(), m = main(await text(call(`/board/${id}`)));
    for (const act of ["vote", "follow"]) {
      expect(m, act).toContain(`action="/board/${id}/${act}"`);
      const r = await call(`/board/${id}/${act}`, { method: "POST", form: {} });
      expect(r.status, act).toBe(303);
      expect(r.headers.get("location"), act).toBe(`/board/signin?return=${encodeURIComponent(`/board/${id}`)}`);
    }
    expect(await env.DB.prepare("SELECT (SELECT COUNT(*) FROM votes) + (SELECT COUNT(*) FROM follows) AS n").first()).toEqual({ n: 0 });
  });
  it("is in no list, search or picture for visitors", async () => {
    const id = await item();
    for (const p of ["/board", "/board?f=new", "/board?q=sleep", "/board?f=all&q=sound", "/board/api/similar?q=sound+stops+after+sleep"]) expect(await text(call(p)), p).not.toContain(TITLE);
    expect((await call(`/board/${id}/card.png`)).status).toBe(404);
  });
  it("tells search engines to leave it out, until it is accepted", async () => {
    const id = await item();
    expect((await call(`/board/${id}`)).headers.get("x-robots-tag")).toBe("noindex, nofollow");
    await setStatus(env.DB, id, "accepted", "Accepted");
    expect((await call(`/board/${id}`)).headers.get("x-robots-tag")).toBe(null);
  });
  it("is never kept, so a change of its status shows at once, both ways", async () => {
    const id = await item(), see = () => call(`/board/${id}?t=${id}`, { envOver: ON });
    for (let i = 0; i < 2; i++) { const r = await see(); expect(r.headers.get("x-board-cache")).toBe(null); expect(r.headers.get("cache-control")).toBe("no-store"); }
    await setStatus(env.DB, id, "accepted", "Accepted");
    const full = await text(see());
    expect(full).toContain("Activity");
    // An Accepted that was taken back: neither kept copy of the full page stays
    await see();
    const last = new Request(`https://zyperos.com/board/${id}?t=${id}&__last=1&__l=en`);
    expect(await caches.default.match(last)).toBeTruthy();
    await set(id, "status = 'new'");
    expect(main(await text(see()))).not.toContain("Activity");
    expect(await caches.default.match(last)).toBeFalsy();
    await set(id, "status = 'hidden'");
    expect((await see()).status).toBe(404);
  });
  it("has a preview with no word of its reporter, and the Board's own picture", async () => {
    const id = await item(), h = head(await text(call(`/board/${id}`)));
    for (const x of [TITLE, "Sound stops", "First line", "example.com", "card.png"]) expect(h, x).not.toContain(x);
    expect(h).toContain(`<meta property="og:title" content="Bug #${id}, waiting for acceptance · ZyperOS">`);
    expect(h).toContain(`<title>Bug #${id}, waiting for acceptance · ZyperOS</title>`);
    expect(h).toContain("https://zyperos.com/board/og.png");
    const idea = await item({ kind: "idea" });
    expect(head(await text(call(`/board/${idea}`)))).toContain(`Idea #${idea}, waiting for acceptance`);
  });
});

describe("what stays closed for a visitor", () => {
  it("a draft, a hidden one, and a blocked person's", async () => {
    const bad = await person("blocked"), ids = [await item({ status: "draft" }), await item({ status: "hidden" }), await item({ person_id: bad })];
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(bad).run();
    for (const id of ids) { const r = await call(`/board/${id}`); expect(r.status).toBe(404); expect(await r.text()).not.toContain(TITLE); }
  });
  it("one whose form did not say that its link is open", async () => {
    const [c] = await signedIn("sami"), told = "As soon as you send it, anyone with the link can read its title and text.";
    const send = async more => { const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "idea", handheld: "R36S", ...more } }); return [r, Number((r.headers.get("location") || "").match(/^\/board\/(\d+)/)?.[1])]; };
    const form = await text(call("/board/new?kind=idea"));
    expect(form).toContain(told);
    expect(form).toContain('name="told" value="1"');
    const [, old] = await send({ title: "Count the hours of a game" }), [, open] = await send({ title: "Dim the lamp at night", told: "1" });
    expect((await call(`/board/${old}`)).status).toBe(404);
    expect((await call(`/board/${open}`)).status).toBe(200);
    const mine = await text(call(`/board/${old}?sent=1`, { cookie: c }));
    expect(mine).toContain("Only you and signed-in people see it");
    expect(mine).not.toContain("Anyone with the link");
    // The mark goes through "Is it one of these?" too
    const [ask] = await send({ title: "Dim the lamp at night please", told: "1" });
    expect(await ask.text()).toContain('name="told" value="1"');
  });
  it("one from Discord, but for each post whose form said that its link is open", async () => {
    const post = async told => (await discordPost({ ...env, ORIGIN: "https://zyperos.com" }, { kind: "bug", title: TITLE, body: BODY, told, user: { id: "123456789012345678", name: "sami" } })).id;
    // An older form can still come in after a new one
    const before = await post(), told = await post(true), after = await post(false);
    for (const id of [before, after]) expect((await call(`/board/${id}`)).status, id).toBe(404);
    const r = await call(`/board/${told}`), t = await r.text();
    expect(r.status).toBe(200);
    expect(main(t)).toContain(TITLE);
    expect(t).not.toContain("sami");
  });
  it("one from a test report, or in someone's name: no mark", async () => {
    for (const id of [await plain(), await plain({ origin_provider: "discord", origin_url: "https://discord.com/channels/1/2/3" })]) expect((await call(`/board/${id}`)).status, id).toBe(404);
  });
  it("its pictures, and a comment, a file or a log on it", async () => {
    const id = await item(), key = `r/${id}/abcdefgh.png`;
    await env.MEDIA.put(key, new Uint8Array([1, 2, 3]));
    await env.DB.prepare("INSERT INTO media (request_id, person_id, key, type, size, slot, created_at) VALUES (?, ?, ?, 'image/png', 3, 1, 1)").bind(id, await person("x"), key).run();
    expect((await call(`/board/media/${key}`)).status).toBe(404);
    for (const what of ["comment", "media", "logs"]) {
      const r = await call(`/board/${id}/${what}`, { method: "POST", form: { body: "Hello there" } });
      expect(r.status >= 400 || /^\/board(\/signin.*)?$/.test(r.headers.get("location")), what).toBe(true);
    }
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM comments").first()).n).toBe(0);
  });
  it("one merged into another leads there, as before", async () => {
    const to = await item({ status: "accepted" }), id = await item();
    await set(id, "status = 'merged', merged_into = ?", to);
    expect((await call(`/board/${id}`)).headers.get("location")).toBe(`/board/${to}?merged=${id}`);
  });
});

describe("what its reporter reads", () => {
  it("that anyone with the link can read the title and the text", async () => {
    const [c, who] = await signedIn("sami"), id = await item({ person_id: who }), t = await text(call(`/board/${id}`, { cookie: c }));
    expect(t).toContain("Anyone with the link can read its title and text.");
    expect(t).not.toContain("Only you and signed-in people see it");
    expect(t).toContain("Activity");
  });
  it("after sending, that the link can be shared; not once it is accepted", async () => {
    const [c, who] = await signedIn("sami"), id = await item({ person_id: who }), sent = () => text(call(`/board/${id}?sent=1`, { cookie: c }));
    expect(await sent()).toContain("You can share this link now.");
    await setStatus(env.DB, id, "accepted", "Accepted");
    expect(await sent()).not.toContain("You can share this link now.");
  });
  it("a blocked person's item says nothing of a link", async () => {
    const bad = await person("blocked"), id = await item({ person_id: bad }), [c] = await signedIn("sami");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(bad).run();
    expect(await text(call(`/board/${id}`, { cookie: c }))).not.toContain("Anyone with the link");
  });
});
