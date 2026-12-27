// Zyper on Discord: two roles at most from the Board, shout-outs for big
// moments, the release's thank-you, and the welcome post.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person, request } from "./helpers.js";
import { makeRoles, syncRole, deliverShouts, queueShout, seasonRoles, countCutShouts } from "../src/discord.js";
import { award, endSeason } from "../src/bones.js";

const E = () => ({ ...env, DISCORD_GUILD_ID: "G", DISCORD_GENERAL_ID: "GEN", DISCORD_TOKEN: "b", ORIGIN: "https://zyperos.com" });
let calls, memberRoles, made;
beforeEach(async () => {
  await wipe();
  calls = []; memberRoles = {}; made = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    const u = String(url).replace("https://discord.com/api/v10", ""), method = init.method || "GET";
    const body = init.body ? JSON.parse(init.body) : null;
    calls.push({ method, u, body });
    if (u === "/guilds/G/roles" && method === "GET") return Response.json(made.map((name, i) => ({ id: "R" + i, name })));
    if (u === "/guilds/G/roles" && method === "POST") { made.push(body.name); return Response.json({ id: "R" + (made.length - 1), name: body.name }); }
    let m = u.match(/^\/guilds\/G\/members\/(\w+)$/);
    if (m) return Response.json({ roles: memberRoles[m[1]] || [] });
    m = u.match(/^\/guilds\/G\/members\/(\w+)\/roles\/(\w+)$/);
    if (m) { const r = memberRoles[m[1]] = memberRoles[m[1]] || []; if (method === "PUT") r.push(m[2]); else memberRoles[m[1]] = r.filter(x => x !== m[2]); return new Response(null, { status: 204 }); }
    return Response.json({ id: "msg1" });
  });
});
afterEach(() => vi.restoreAllMocks());
const withDiscord = async (name, did) => { const p = await person(name); await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(did, p).run(); return p; };
const posts = () => calls.filter(c => c.method === "POST" && c.u === "/channels/GEN/messages").map(c => c.body);

describe("roles", () => {
  it("makes the four rank roles and the season role once", async () => {
    await makeRoles(E());
    await makeRoles(E());
    expect(made).toEqual(["Fetcher", "Tracker", "Guard Dog", "Pack Leader", "Top of the season"]);
  });
  it("gives the rank role, and swaps it at the next rank: one at a time", async () => {
    await makeRoles(E());
    const p = await withDiscord("joshua", "D1");
    await env.DB.prepare("UPDATE people SET rank_role = 'Fetcher' WHERE id = ?").bind(p).run();
    await syncRole(E(), null, p);
    expect(memberRoles.D1).toEqual(["R0"]);
    await env.DB.prepare("UPDATE people SET rank_role = 'Tracker' WHERE id = ?").bind(p).run();
    await syncRole(E(), null, p);
    expect(memberRoles.D1).toEqual(["R1"]);
  });
  it("Pup and Barker get no role, and a block takes every Board role away", async () => {
    await makeRoles(E());
    const p = await withDiscord("joshua", "D1");
    memberRoles.D1 = ["R2", "R4", "TESTER"];
    await env.DB.prepare("UPDATE people SET rank_role = 'Barker', blocked = 1 WHERE id = ?").bind(p).run();
    await syncRole(E(), null, p);
    expect(memberRoles.D1).toEqual(["TESTER"]);
  });
  it("a rank-up through bones gives the role", async () => {
    await makeRoles(E());
    const p = await withDiscord("joshua", "D1");
    await award(E(), p, "bug_ok", "req:1", 10);
    await award(E(), p, "bug_fixed", "req:1", 200);
    expect(memberRoles.D1).toEqual(["R0"]);
  });
  it("a rank whose role was cut short is seen at the next look: the rank is kept after its role", async () => {
    await makeRoles(E());
    const p = await withDiscord("joshua", "D1"), { checkRank } = await import("../src/bones.js");
    await award(E(), p, "bug_ok", "req:1", 10);
    await env.DB.prepare("INSERT INTO bones (person_id, amount, kind, ref, status, created_at) VALUES (?, 300, 'bug_fixed', 'req:2', 'ok', 1)").bind(p).run();
    const DB = { prepare: sql => { if (sql.includes("SET rank_role")) throw new Error("cut short"); return env.DB.prepare(sql); }, batch: l => env.DB.batch(l) };
    await expect(checkRank({ ...E(), DB }, null, p)).rejects.toThrow("cut short");
    expect(await env.DB.prepare("SELECT rank_role FROM people WHERE id = ?").bind(p).first()).toEqual({ rank_role: "Pup" });
    memberRoles.D1 = [];
    await checkRank(E(), null, p);
    expect(memberRoles.D1).toEqual(["R0"]);
  });
});

describe("shout-outs", () => {
  it("go to #general with an @mention of that person only", async () => {
    const p = await withDiscord("joshua", "D1");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await deliverShouts(E());
    expect(posts()).toEqual([{ content: "<@D1> is a **Tracker** now!", allowed_mentions: { users: ["D1"] }, flags: 4 }]);
    await deliverShouts(E());
    expect(posts().length).toBe(1);
  });
  it("one a day for one person; the next waits", async () => {
    const p = await withDiscord("joshua", "D1");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await queueShout(E(), null, p, "toy", "duck", "found a secret toy!");
    await deliverShouts(E());
    expect(posts().length).toBe(1);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM shouts WHERE sent_at IS NULL").first()).n).toBe(1);
  });
  it("never for someone who turned them off or is blocked", async () => {
    const a = await withDiscord("quiet", "D2"), b = await withDiscord("spam", "D3");
    await env.DB.prepare("UPDATE people SET shoutouts = 0 WHERE id = ?").bind(a).run();
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(b).run();
    await queueShout(E(), null, a, "rank", "Tracker", "is a **Tracker** now!");
    await queueShout(E(), null, b, "rank", "Tracker", "is a **Tracker** now!");
    await deliverShouts(E());
    expect(posts()).toEqual([]);
  });
  it("one that was cut short is never posted again by itself: a maintainer says if it is there, and the person's next ones go on after a day", async () => {
    const p = await withDiscord("joshua", "D1"), [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), HOUR = 3600000;
    const cut = async () => (await env.DB.prepare("SELECT value FROM settings WHERE key = 'shouts_cut'").first() || {}).value || null, at = t => env.DB.prepare("UPDATE shouts SET sent_at = ? WHERE kind = 'rank'").bind(t).run();
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    // It may still be on its way: nobody is asked yet
    await at(-Date.now()); await countCutShouts(E());
    expect(await cut()).toBe(null);
    await at(-(Date.now() - HOUR)); await deliverShouts(E()); await countCutShouts(E());
    expect([posts().length, await cut()]).toEqual([0, "1"]);
    let t = await (await call("/board/discord", { cookie: m, envOver: E() })).text();
    expect(t).toContain("Is this in #general?");
    const { controlRoomData } = await import("../src/control-room.js"), { words } = await import("../src/pages/control-room.js");
    const st = words(await controlRoomData(env, null)).stations.find(s => s.id === "release");
    expect(st).toMatchObject({ lamp: "warn", for_you: 1 });
    expect(st.says).toContain("Posts to #general that may not have arrived: 1.");
    // A day for the person's next one, not for ever, with an unknown time too
    await queueShout(E(), null, p, "toy", "duck", "found a secret toy!");
    await deliverShouts(E()); expect(posts()).toHaveLength(0);
    await at(-(Date.now() - 25 * HOUR)); await deliverShouts(E()); expect(posts()).toHaveLength(1);
    await env.DB.prepare("UPDATE shouts SET sent_at = 1 WHERE kind = 'toy'").run();
    const id = (await env.DB.prepare("SELECT id FROM shouts WHERE kind = 'rank'").first()).id, say = (what, cookie = m) => call("/board/discord/shout", { method: "POST", cookie, envOver: E(), form: { id: String(id), do: what } });
    const [other] = await signedIn("other");
    expect((await say("again", other)).status).toBe(404);
    expect(posts()).toHaveLength(1);
    await say("again");
    expect(posts()).toHaveLength(2);
    // Answered twice posts once
    await say("again");
    expect([posts().length, await cut()]).toEqual([2, null]);
    await at(0); await say("there");
    expect([posts().length, await cut()]).toEqual([2, null]);
  });
  it("someone with no Discord is named in bold, with no ping", async () => {
    const p = await person("kai");
    await queueShout(E(), null, p, "shipped", "req:1", "'s idea **Rewind** shipped in 1.1.3!");
    await deliverShouts(E());
    expect(posts()).toEqual([{ content: "**kai**'s idea **Rewind** shipped in 1.1.3!", allowed_mentions: { users: [] }, flags: 4 }]);
  });
  it("a name that tries to ping everyone pings nobody", async () => {
    const p = await person("@everyone");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await deliverShouts(E());
    expect(posts()[0].allowed_mentions).toEqual({ users: [] });
    expect(posts()[0].content).not.toContain("@everyone");
  });
});

describe("the release", () => {
  it("thanks everyone with bones this season, and moves the season role to the top 3", async () => {
    await makeRoles(E());
    const ids = [];
    for (const [n, d, b] of [["a", "DA", 50], ["b", "DB", 40], ["c", "DC", 30], ["d", "DD", 20]]) { const p = await withDiscord(n, d); ids.push(p); await award(E(), p, "bug_fixed", `req:${n}`, b); }
    await endSeason(E(), null, "1.1.3");
    await deliverShouts(E());
    const thanks = posts().find(x => x.content.startsWith("**1.1.3 is out!**"));
    expect(thanks.content).toContain("<@DA>, <@DB>, <@DC> and <@DD>");
    expect(thanks.allowed_mentions.users).toEqual(["DA", "DB", "DC", "DD"]);
    expect(memberRoles.DA).toContain("R4");
    expect(memberRoles.DD || []).not.toContain("R4");
    expect(calls.some(c => c.method === "PATCH" && c.u === "/guilds/G/roles/R4" && c.body.name === "Top of 1.1.3")).toBe(true);
    expect(await seasonRoles(E())).toEqual(["DA", "DB", "DC"]);
  });
});

describe("the maintainers' Discord page", () => {
  it("makes the roles and posts the welcome, for maintainers only", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const [c] = await signedIn("other");
    expect((await call("/board/discord", { cookie: c, envOver: E() })).status).toBe(404);
    await call("/board/discord/roles", { method: "POST", cookie: m, envOver: E() });
    expect(made.length).toBe(5);
    await call("/board/discord/welcome", { method: "POST", cookie: m, envOver: E(), form: { channel: "1569502641552236655" } });
    const w = calls.find(x => x.method === "POST" && x.u === "/channels/1569502641552236655/messages");
    expect(w.body.content).toContain("https://zyperos.com/board");
    expect(calls.some(x => x.method === "PUT" && x.u === "/channels/1569502641552236655/pins/msg1")).toBe(true);
  });
});

describe("a maintainer's own items", () => {
  const maint = async did => {
    const [, p] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(did, p).run();
    return p;
  };
  const ship = async (person_id, o = {}) => {
    const { onShipped } = await import("../src/bones.js");
    const id = await request({ kind: "idea", title: "Rich text", status: "released", person_id, ...o });
    await onShipped(E(), null, id, "1.1.3");
    await deliverShouts(E());
    return id;
  };
  const paid = async p => (await env.DB.prepare("SELECT kind, amount, status FROM bones WHERE person_id = ?").bind(p).all()).results;
  it("get no post when they ship, and their bones and Frisbee as anyone's", async () => {
    const p = await maint("DM");
    await ship(p);
    expect(posts()).toEqual([]);
    expect(await paid(p)).toEqual([{ kind: "idea_shipped", amount: 40, status: "ok" }]);
    expect(await env.DB.prepare("SELECT toy FROM toys WHERE person_id = ?").bind(p).first()).toEqual({ toy: "frisbee" });
    // Dropped, so it does not wait for a later day
    expect((await env.DB.prepare("SELECT sent_at FROM shouts WHERE person_id = ?").bind(p).all()).results).toEqual([{ sent_at: -1 }]);
  });
  it("a player's and a developer's get their post as before", async () => {
    await ship(await withDiscord("joshua", "D1"));
    const [, dev] = await signedIn("dev", { github: "dev" });
    await ship(dev);
    expect(posts().map(x => x.content)).toEqual(["<@D1>'s idea **Rich text** shipped in 1.1.3! 40 bones and the Frisbee.", "**dev**'s idea **Rich text** shipped in 1.1.3! 40 bones and the Frisbee."]);
  });
  it("one that a maintainer posted for somebody else is that person's, with their post", async () => {
    const m = await maint("DM"), did = "222222222222222222";
    await withDiscord("vibeveloper", did);
    const { runCall } = await import("../src/mcp/writes.js"), { onShipped } = await import("../src/bones.js");
    const r = await runCall(E(), { waitUntil() {} }, { id: m, name: "tarik", roles: new Set(["maint"]) }, "Claude", "post",
      { kind: "idea", title: "Rich text", body: "", for: { provider: "discord", id: did, name: "vibeveloper", url: "https://discord.com/x" } });
    await onShipped(E(), null, Number(r.url.split("/").pop()), "1.1.3");
    await deliverShouts(E());
    expect(posts().map(x => x.content)).toEqual([`<@${did}>'s idea **Rich text** shipped in 1.1.3! 40 bones and the Frisbee.`]);
  });
  it("a new rank or a secret toy of a maintainer gets none either", async () => {
    const p = await maint("DM");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await queueShout(E(), null, p, "toy", "duck", "found a secret toy: **the Squeaky Duck**!");
    await deliverShouts(E());
    expect(posts()).toEqual([]);
  });
});

describe("people's words in Zyper's posts", () => {
  it("an idea's title stays plain: no link, no formatting, no preview", async () => {
    const { onShipped } = await import("../src/bones.js");
    const p = await withDiscord("joshua", "D1");
    const id = (await env.DB.prepare("INSERT INTO requests (kind, title, status, person_id, created_at, updated_at) VALUES ('idea', '**Free** https://evil.example @here', 'released', ?, 1, 1) RETURNING id").bind(p).first()).id;
    await onShipped(E(), null, id, "1.1.3");
    await deliverShouts(E());
    const s = posts()[0];
    expect(s.content).not.toContain("https://evil");
    expect(s.content).not.toContain("@here");
    expect(s.content).toContain("\\*\\*Free\\*\\*");
    expect(s.flags).toBe(4);
  });
});
