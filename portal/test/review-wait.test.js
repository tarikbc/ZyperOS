// #mod-log hears of a post only when ZyperBot gives no step for it: here
// ZyperBot is off, so of each new post, once (zyperbot.test.js has its flags)
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn } from "./helpers.js";
import { tellPending } from "../src/discord.js";
import { discordPost } from "../src/discordpost.js";
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const HOUR = 3600000;
const E = () => ({ ...env, DISCORD_TOKEN: "b", DISCORD_REVIEW_ID: "MOD", ORIGIN: "https://zyperos.com", PAGE_CACHE_SECONDS: "" });
let sent;
beforeEach(() => { sent = []; vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => { if (String(url).startsWith("https://discord.com/")) sent.push({ u: String(url), body: JSON.parse(init.body || "null") }); return Response.json({ id: "m" }); }); });
const age = (id, ms) => env.DB.prepare("UPDATE requests SET created_at = ? WHERE id = ?").bind(Date.now() - ms, id).run();

describe("the staff notice", () => {
  it("the post itself tells nobody; the next tick lists what waits, once", async () => {
    const OLD = String((BigInt(Date.parse("2021-01-01") - 1420070400000) << 22n) + 7n);
    await discordPost(E(), { kind: "idea", title: "Waiting one", body: "", handheld: "", user: { id: OLD, name: "ben" } });
    await request({ status: "new", kind: "bug", title: "Waiting two" });
    expect(sent).toHaveLength(0);
    await env.DB.prepare("UPDATE requests SET created_at = created_at - 1000").run();
    await tellPending(E());
    expect(sent).toHaveLength(1);
    expect(sent[0].u).toBe("https://discord.com/api/v10/channels/MOD/messages");
    for (const w of ["for 2 posts", "Waiting one", "Waiting two"]) expect(sent[0].body.content).toContain(w);
    expect(sent[0].body.allowed_mentions).toEqual({ parse: [] });
    // Each with a link to its row
    for (const r of (await env.DB.prepare("SELECT id FROM requests").all()).results) expect(sent[0].body.content).toContain(`https://zyperos.com/board/control-room?row=post-${r.id}`);
    await tellPending(E());
    expect(sent).toHaveLength(1);
  });
  it("more than one message holds go with the next tick, whole", async () => {
    for (let i = 0; i < 10; i++) { const id = await request({ status: "new", title: "T".repeat(110) }); await env.DB.prepare("INSERT INTO bot_reviews (request_id, action, why, created_at) VALUES (?, 'flag', ?, ?)").bind(id, "w".repeat(200), Date.now() - 1000).run(); }
    for (let i = 0; i < 4; i++) await tellPending(E());
    const links = sent.flatMap(s => s.body.content.match(/row=post-\d+$/gm));
    expect(new Set(links).size).toBe(10);
    expect(links).toHaveLength(10);
    for (const s of sent) expect(s.body.content.length).toBeLessThan(2000);
  });
  it("not for a post a maintainer saw in the Control Room, one that left New, or a pull request", async () => {
    const seen = await request({ status: "new", title: "Seen one" });
    await age(seen, HOUR);
    const [m] = await signedIn("mod", { github: "modder", maint: true });
    await call("/board/control-room", { cookie: m });
    await age(await request({ status: "accepted", title: "Done already" }), HOUR);
    await env.DB.prepare("INSERT INTO unlinked_prs (number, title, url, author_id, author_login, state, created_at) VALUES (520, 'PR', 'https://github.com/x/520', '7', 'outsider', 'open', ?)").bind(Date.now() - 2 * HOUR).run();
    await tellPending(E());
    expect(sent).toHaveLength(0);
  });
  it("passes no @everyone, and stays quiet without a channel", async () => {
    await age(await request({ status: "new", title: "Vulken Support @everyone" }), HOUR);
    await tellPending({ ...E(), DISCORD_REVIEW_ID: "" });
    expect(sent).toHaveLength(0);
    await tellPending(E());
    expect(sent[0].body.content).not.toContain("@everyone");
  });
});
