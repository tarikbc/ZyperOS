// "Only mine" in the Control Room's For you (src/for-you.js): what it leaves
// out, that no row is ever in nobody's lane, and who may pick it.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { line } from "../src/control-room.js";
import { pickLane } from "../src/for-you.js";
import { withContext } from "../src/ctx.js";
import { newMachine } from "../src/machines.js";

beforeEach(wipe);
const HOUR = 3600000, DAY = 24 * HOUR, T = Date.UTC(2026, 11, 28, 12);
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();

// ---- the rows, from one snapshot
const ME = { id: 7, name: "Ana B", login: "ana" };
const wait = [{ what: "review", since: T - DAY, last: T - DAY }];
const pull = (n, waits = wait) => ({ n, title: "PR " + n, branch: "b" + n, author: "helper", outside: true, created: T - DAY, waits });
const item = (id, o = {}) => ({ id, kind: "bug", title: "Item " + id, status: "progress", hh: "x", plan: null, created: T - HOUR, updated: T, votes: 0, who: [], prs: [], ...o });
const pr = n => [{ n, rel: "fixes", state: "open" }];
const close = id => ({ id, kind: "bug", title: "Item " + id, close_ask: "fixed", close_ask_note: null, close_ask_at: T - HOUR, name: "sami" });
const draft = (id, on) => ({ id, request_id: on, client: "Claude Code", tool: "comment", args: "{}", created_at: T - HOUR });
const NONE = { drafts: [], closes: [], decisions: [], links: [], reports: [], imports: { n: 0, since: null }, onlyMine: true };
const room = (o = {}) => line({ now: T, viewer: ME, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [], lastDay: {}, planned: [], final: "1.1.2", machines: [], events: [], ...o,
  gh: { at: T, open: o.open || [], merged: [], form: 2, out: [], releases: [] }, forYou: { ...NONE, ...o.forYou } });
const ids = r => r.forYou.map(x => x.id).sort();
const ask = { at: T - HOUR, names: "sami" };
const shared = { open: [pull(5)], items: [item(1, { prs: pr(5), who: [8] }), item(2, { status: "new" }), item(3, { status: "accepted", who: [9], ask })],
  states: new Map([[2, { state: "review", at: T - HOUR }]]) };
const sources = { closes: [close(1)], links: [{ number: 6, title: "No item", url: "https://github.com/x", author_login: "helper", state: "open", created_at: T - HOUR }],
  reports: [{ id: 4, sent_at: T - HOUR }], imports: { n: 3, since: T - HOUR } };

describe("what Only mine leaves out", () => {
  it("each kind of row that waits for any maintainer, and says how many", () => {
    const all = room({ ...shared, forYou: { ...sources, onlyMine: false } });
    expect(ids(all)).toEqual(["claim-3", "close-1", "post-2", "pr-5", "prlink-6", "publish", "report-4"]);
    expect([all.onlyMine, all.forAll]).toEqual([false, 0]);
    const mine = room({ ...shared, forYou: sources });
    expect(ids(mine)).toEqual([]);
    expect([mine.onlyMine, mine.forAll]).toEqual([true, 7]);
  });
  it("not those about an item that this maintainer works on", () => {
    const r = room({ ...shared, items: [item(1, { prs: pr(5), who: [8, 7] }), item(3, { status: "accepted", who: [9, 7], ask })], states: new Map(), forYou: { closes: [close(1), close(9)] } });
    expect(ids(r)).toEqual(["claim-3", "close-1", "pr-5"]);
    expect(r.forAll).toBe(1);
  });
  it("not what is theirs alone: drafts, on an item or a new post, a session, and an alarm that names them", () => {
    const ses = { session: "s1", host: "local_1", folder: "f", branch: "b", title: "t", model: "m", app: "Desk", state: "waits", why: "answer", since: new Date(T - HOUR).toISOString(), seen: new Date(T).toISOString(), started: new Date(T - HOUR).toISOString(), turns: 1, recap: "", ask: "Push it?", answers: [], blocked: true, background: 0 };
    const r = room({ ...shared, forYou: { drafts: [draft(1, 2), draft(2, 40)] }, machines: [{ id: 1, person_id: 7, name: "Mac", silent: false, state: { lanes: [], sessions: [ses] } }] });
    expect(ids(r)).toEqual(["item-40", "post-2", "session-s1"]);
  });
  it("not the close ask, the claim and the pull requests of an item that a draft of theirs is on", () => {
    const o = { ...shared, states: new Map(), items: [item(1, { prs: pr(5), who: [8] }), item(3, { status: "accepted", who: [9], ask })] };
    const on = room({ ...o, forYou: { ...sources, drafts: [draft(1, 1)] } });
    expect(ids(on)).toEqual(["close-1", "item-1", "pr-5"]);
    expect(on.forAll).toBe(4);
    expect(ids(room({ ...o, forYou: { ...sources, drafts: [draft(1, 3)] } }))).toEqual(["claim-3", "item-3"]);
    // Everything has the same rows and more, so Only mine shows none that it has not
    expect(ids(room({ ...o, forYou: { ...sources, drafts: [draft(1, 1)], onlyMine: false } }))).toEqual(expect.arrayContaining(ids(on)));
  });
  it("not the pull request that a draft of theirs would link, or take the link from", () => {
    const link = (tool, number) => ({ ...draft(1, 3), tool, args: JSON.stringify({ id: 3, number, rel: "fixes" }) });
    const o = { ...shared, states: new Map(), items: [item(1, { prs: pr(5), who: [8] }), item(3, { status: "accepted" })] };
    expect(ids(room({ ...o, forYou: { ...sources, drafts: [link("link_pr", 6)] } }))).toEqual(["item-3", "prlink-6"]);
    expect(ids(room({ ...o, forYou: { ...sources, drafts: [link("unlink_pr", 5)] } }))).toEqual(["item-3", "pr-5"]);
  });
  it("not a pull request they said Not yet to, before and after it comes back", () => {
    const hold = o => ({ person_id: 7, pr: 5, note: null, seen: T - HOUR, at: T - HOUR, undone: 0, ...o });
    expect(room({ ...shared, holds: [hold()] }).forYou.find(x => x.id === "pr-5")).toMatchObject({ quiet: true, with: "you" });
    expect(room({ ...shared, holds: [hold({ seen: T - 2 * DAY })] }).forYou.find(x => x.id === "pr-5")).toMatchObject({ back: "new", with: "you" });
  });
  it("not a pull request that another maintainer said Not yet to, while that counts: it waits in no list of that one", () => {
    const hold = o => ({ person_id: 8, pr: 5, note: null, seen: T - HOUR, at: T - HOUR, undone: 0, ...o });
    const r = room({ ...shared, holds: [hold()] }), row = r.forYou.find(x => x.id === "pr-5");
    expect([ids(r), row.with, row.quiet, r.forAll]).toEqual([["pr-5"], "you", undefined, 2]);
    // Taken back, something new came, or it is too old: it waits for the other one again
    for (const o of [{ undone: 1 }, { seen: T - 2 * DAY }, { at: T - 15 * DAY }, { pr: 6 }]) expect(ids(room({ ...shared, holds: [hold(o)] })), JSON.stringify(o)).toEqual([]);
  });
});

describe("the pick", () => {
  let ana, anaId, tarik, tarikId;
  const pageOf = async cookie => (await call("/board/control-room", { cookie })).text();
  const laneOf = t => t.split('id="for-you"')[1].split("</section>")[0];
  const has = async cookie => laneOf(await pageOf(cookie)).includes('id="fy-pr-5"');
  const pick = async (cookie, show = "mine") => { const r = await call("/board/control-room/lane", { method: "POST", cookie, form: { show } });
    expect([r.status, r.headers.get("location")]).toEqual([303, "/board/control-room"]);
    return ((r.headers.get("set-cookie") || "").match(/zb_ok=([\w-]+)/) || [])[1] || "ok"; };
  const picked = async () => (await env.DB.prepare("SELECT id FROM people WHERE only_mine = 1 ORDER BY id").all()).results.map(x => x.id);
  beforeEach(async () => {
    [tarik, tarikId] = await signedIn("tarik", { github: "tarikbc", maint: true });
    [ana, anaId] = await signedIn("ana", { github: "ana", maint: true });
    const t = Date.now();
    await run("INSERT OR REPLACE INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ at: t - 1000, merged: [], releases: [], form: 2, out: [], open: [pull(5, [{ what: "review", since: t - HOUR, last: t - HOUR }])] }));
  });
  it("changes that maintainer's lane and count alone, and Everything brings it back", async () => {
    expect(laneOf(await pageOf(ana))).toContain('<button name="show" value="all" aria-pressed="true">Everything</button><button name="show" value="mine" aria-pressed="false">Only mine</button>');
    expect(await pick(ana)).toBe("ok");
    const l = laneOf(await pageOf(ana));
    expect(l).toContain('For you <span class="cnt">0</span></h2><div class="fresh" data-fresh><span role="status"></span><button type="button" class="btn small" data-refresh>Refresh</button></div><p>Nothing waits for you.</p><form');
    expect(l).toContain('</form><p class="gap">Not in this list, for any maintainer: 1</p>');
    expect(l).toContain('value="mine" aria-pressed="true"');
    expect([await has(ana), await has(tarik)]).toEqual([false, true]);
    expect(laneOf(await pageOf(tarik))).not.toContain("Not in this list");
    expect(await pick(ana, "all")).toBe("ok");
    expect(await has(ana)).toBe(true);
  });
  it("shows a pull request of an item that they claimed", async () => {
    const id = await request({ status: "progress" });
    await run("INSERT INTO prs (number, request_id, rel, state) VALUES (5, ?, 'fixes', 'open')", id);
    await pick(ana);
    expect(await has(ana)).toBe(false);
    await run("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, ?, ?)", id, Date.now(), Date.now());
    await run("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)", id, anaId);
    expect(await has(ana)).toBe(true);
  });
  it("is refused while no other maintainer has Everything, also when two pick it at once", async () => {
    expect((await Promise.all([pick(ana), pick(tarik)])).sort()).toEqual(["not-only-mine", "ok"]);
    expect(await picked()).toHaveLength(1);
    expect(await pick(tarik, "sideways")).toBe("not-only-mine");
  });
  it("counts no more when the last one with Everything leaves, is blocked or loses the role", async () => {
    await pick(ana);
    for (const [off, on] of [["UPDATE people SET blocked = 1 WHERE id = ?", "UPDATE people SET blocked = 0 WHERE id = ?"], ["UPDATE people SET deleted_at = 1 WHERE id = ?", "UPDATE people SET deleted_at = NULL WHERE id = ?"],
      ["UPDATE role_cache SET role = 'dev' WHERE github_id = ?", "UPDATE role_cache SET role = 'maint' WHERE github_id = ?"]]) {
      const who = off.includes("github_id") ? "gh" + tarikId : tarikId;
      expect(await has(ana), off).toBe(false);
      await run(off, who);
      expect(await has(ana), off).toBe(true);
      expect(laneOf(await pageOf(ana))).toContain('value="all" aria-pressed="true"');
      await run(on, who);
    }
  });
  // The role of one who has not been here is not asked again, so it can be an
  // old one: they may have lost it, and then nobody has the rows
  const checked = at => run("UPDATE role_cache SET checked_at = ? WHERE github_id = ?", at, "gh" + tarikId);
  it("is refused while the other's role was not asked again within its day", async () => {
    await checked(Date.now() - DAY - 1000);
    expect(await pick(ana)).toBe("not-only-mine");
    expect(await picked()).toEqual([]);
    await checked(Date.now() - DAY + HOUR);
    expect(await pick(ana)).toBe("ok");
    expect(await picked()).toEqual([anaId]);
  });
  it("counts no more when that day is over, and an open page hears of it with no change to any row", async () => {
    const stamp = async () => (await call("/board/control-room/stamp", { cookie: ana })).text();
    await pick(ana);
    const before = await stamp();
    expect([await has(ana), await stamp()]).toEqual([false, before]);
    await checked(Date.now() - DAY - 1000);
    expect(await stamp()).not.toBe(before);
    expect(await has(ana)).toBe(true);
    expect(laneOf(await pageOf(ana))).toContain('value="all" aria-pressed="true"');
    // Here again, and still a maintainer: the pick was kept and counts again
    await checked(Date.now());
    expect(await has(ana)).toBe(false);
    expect(await stamp()).toBe(before);
  });
  it("an open page hears of it", async () => {
    const stamp = async () => (await call("/board/control-room/stamp", { cookie: ana })).text(), first = await stamp();
    await pick(ana);
    expect(await stamp()).not.toBe(first);
  });
  it("only the person's own browser: no grant, token, other site, visitor or developer", async () => {
    const form = { show: "mine" }, [dev] = await signedIn("dev", { github: "dev" }), tok = await toolToken(ana), { token } = await newMachine(env, anaId, "Mac");
    const req = new Request("https://zyperos.com/board/control-room/lane", { method: "POST", body: new URLSearchParams(form), headers: { Origin: "https://zyperos.com" } });
    expect((await withContext({ actAs: anaId, via: "x" }, () => pickLane(req, env))).status).toBe(404);
    for (const [o, status] of [[{ cookie: dev }, 404], [{}, 303], [{ headers: { Authorization: "Bearer " + tok } }, 303], [{ headers: { Authorization: "Bearer " + token } }, 303], [{ cookie: ana, headers: { Origin: "https://evil.example" } }, 403]])
      expect((await call("/board/control-room/lane", { method: "POST", form, ...o })).status, JSON.stringify(o)).toBe(status);
    expect(await picked()).toEqual([]);
  });
  it("control_room leaves the same rows out and says how many", async () => {
    const tok = await toolToken(ana), s = await session(tok), read = async () => (await tool(tok, s.id, "control_room")).data;
    expect((await read()).only_mine).toBeUndefined();
    await pick(ana);
    const d = await read();
    expect([d.for_you, d.only_mine, d.contributors_waiting.map(w => w.pr)]).toEqual([[], { left_out: 1 }, [5]]);
  });
  it("coordinator_rows has the same rows with it and without it", async () => {
    const post = await request({ title: "A post" }), shut = await request({ status: "accepted" }), { id: mac } = await newMachine(env, anaId, "Mac");
    await run("UPDATE requests SET close_ask = 'fixed', close_ask_at = ? WHERE id = ?", Date.now() - HOUR, shut);
    await run("UPDATE machines SET seen_at = ?, state = ? WHERE id = ?", Date.now(), JSON.stringify({ lanes: [], sessions: [], coordinator: { session: "s", host: "h", beat: new Date().toISOString() } }), mac);
    const tok = await toolToken(ana), s = await session(tok), hears = async () => (await tool(tok, s.id, "coordinator_rows")).data, all = await hears();
    expect(all.rows.map(r => r.id).sort()).toEqual([`close-${shut}`, `post-${post}`, "pr-5"]);
    await pick(ana);
    expect(await hears()).toEqual({ ...all, on_duty_until: expect.any(String) });
    // The page and control_room still leave them out
    const l = laneOf(await pageOf(ana)), { data } = await tool(tok, s.id, "control_room");
    expect([l.includes("With the coordinator"), l.includes("for any maintainer: 3"), data.for_you, data.only_mine]).toEqual([false, true, [], { left_out: 3 }]);
  });
  it("a pull request is in somebody's list after the other one's Not yet, and leaves when that is taken back", async () => {
    await pick(ana);
    const say = (what, form) => call(`/board/control-room/pulls/5/${what}`, { method: "POST", cookie: tarik, form });
    expect(await has(ana)).toBe(false);
    await say("hold", { seen: String(Date.now() - 500) });
    expect(laneOf(await pageOf(tarik))).toContain('For you <span class="cnt">0</span>');
    expect(laneOf(await pageOf(ana))).toContain('For you <span class="cnt some">1</span>');
    expect(await has(ana)).toBe(true);
    await say("hold/undo", {});
    expect([await has(ana), await has(tarik)]).toEqual([false, true]);
  });
});

describe("the database step, on people who are there already", () => {
  it("gives each of them Everything, changes nothing else, and counts as no change of the Board", async () => {
    const [ana] = await signedIn("ana", { github: "ana", maint: true }), [, sami] = await signedIn("sami"), [, gone] = await signedIn("gone");
    await run("UPDATE people SET blocked = 1 WHERE id = ?", sami);
    await run("UPDATE people SET deleted_at = 5 WHERE id = ?", gone);
    // As the table was before the step
    await run("DROP INDEX role_cache_maint");
    await run("ALTER TABLE people DROP COLUMN only_mine");
    const people = async () => (await env.DB.prepare("SELECT * FROM people ORDER BY id").all()).results, roles = async () => (await env.DB.prepare("SELECT * FROM role_cache ORDER BY github_id").all()).results;
    const changes = async () => (await env.DB.prepare("SELECT * FROM changes ORDER BY id").all()).results, was = [await people(), await roles(), await changes()];
    expect(was[0]).toHaveLength(3);
    expect(was[0][0]).not.toHaveProperty("only_mine");
    for (const q of env.TEST_MIGRATIONS.find(m => m.name.startsWith("0051")).queries) await run(q);
    expect([await people(), await roles(), await changes()]).toEqual([was[0].map(p => ({ ...p, only_mine: 0 })), was[1], was[2]]);
    const page = await call("/board/control-room", { cookie: ana });
    expect([page.status, (await page.text()).includes('value="all" aria-pressed="true"')]).toEqual([200, true]);
  });
});
