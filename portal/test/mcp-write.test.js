// Writing through tools: quiet changes at once; a maintainer's public
// changes become drafts that wait for that maintainer; limits.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { COMMENT_MAX } from "../src/comments.js";
import { BODY_MAX } from "../src/requests.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function maintTool() {
  const [m, mid] = await signedIn("tarik", { github: "tarikbc", maint: true });
  const tok = await toolToken(m); const s = await session(tok);
  return { m, mid, tok, sid: s.id };
}

describe("quiet changes", () => {
  it("a maintainer's tool plans a version at once, and the history names the tool", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    const r = await tool(tok, sid, "plan_version", { id, version: "1.1.3" });
    expect(r.isError).toBeFalsy();
    expect((await one("SELECT planned_for FROM requests WHERE id = ?", id)).planned_for).toBe("1.1.3");
    expect((await one("SELECT via FROM events WHERE request_id = ? ORDER BY id DESC", id)).via).toBe("Claude Code");
  });
  it("a developer's tool claims at once", async () => {
    const [c, d] = await signedIn("dev", { github: "dev1" });
    const tok = await toolToken(c); const s = await session(tok);
    const id = await request({ status: "accepted" });
    expect((await tool(tok, s.id, "claim", { id })).isError).toBeFalsy();
    expect(await one("SELECT person_id FROM claim_people WHERE request_id = ?", id)).toEqual({ person_id: d });
  });
});

describe("changes that can move an item in public", () => {
  const status = async id => (await one("SELECT status FROM requests WHERE id = ?", id)).status, told = async p => (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(p).all()).results.map(u => u.text);
  const lines = async id => (await env.DB.prepare("SELECT text FROM events WHERE request_id = ? AND text != 'Set by the test' ORDER BY id").bind(id).all()).results.map(e => e.text);
  const approve = (m, d) => call(`/board/inbox/sessions/${d}`, { method: "POST", cookie: m, form: { action: "approve" } });
  async function followed(o) {
    const [, fan] = await signedIn("fan"), id = await request(o);
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, fan).run();
    return [id, fan];
  }
  it("an area of site or Discord waits: an item whose fix is merged is released with it", async () => {
    const { m, tok, sid } = await maintTool(), [id, fan] = await followed({ status: "progress" });
    await env.DB.prepare("INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at) VALUES (5, ?, 'fixes', 'merged', 'abc', 1)").bind(id).run();
    const area = async () => (await one("SELECT area FROM requests WHERE id = ?", id)).area;
    for (const [to, name] of [["discord", "Discord"], ["site", "Site"]]) {
      const r = await tool(tok, sid, "set_area", { id, area: to });
      expect(r.data).toMatchObject({ waiting: expect.stringContaining("/board/inbox/sessions"), summary: `Set the area of #${id} to ${to}` });
      expect([await area(), await status(id), await lines(id), await told(fan)]).toEqual(["firmware", "progress", [], []]);
      const page = await (await call("/board/inbox/sessions", { cookie: m })).text();
      expect(page).toContain(`Set the area of #${id} to ${name}`);
      expect(page).toContain(`Area: ${name}`);
      if (to === "site") await approve(m, r.data.draft);
    }
    expect([await area(), await status(id)]).toEqual(["site", "released"]);
    expect(await told(fan)).toEqual(["Released: it is live now."]);
  });
  it("an area of firmware runs at once: it moves nothing and tells nobody, a merged fix too", async () => {
    const { tok, sid } = await maintTool(), [id, fan] = await followed({ status: "progress" });
    await env.DB.batch([env.DB.prepare("UPDATE requests SET area = 'site' WHERE id = ?").bind(id), env.DB.prepare("INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at) VALUES (5, ?, 'fixes', 'merged', 'abc', 1)").bind(id)]);
    expect((await tool(tok, sid, "set_area", { id, area: "firmware" })).data).toMatchObject({ done: true });
    expect(await one("SELECT area, status FROM requests WHERE id = ?", id)).toEqual({ area: "firmware", status: "progress" });
    expect([await lines(id), await told(fan)]).toEqual([["Area: Firmware"], []]);
    expect((await one("SELECT COUNT(*) AS n FROM mcp_drafts")).n).toBe(0);
    const bad = await tool(tok, sid, "set_area", { id, area: "kitchen" });
    expect(bad.isError || bad.error).toBeTruthy();
    expect((await one("SELECT area FROM requests WHERE id = ?", id)).area).toBe("firmware");
  });
  it("Needs design waits, says which way it turns, and starts the claim that waited for it only when approved", async () => {
    const { m, mid, tok, sid } = await maintTool(), [id, fan] = await followed({ status: "accepted", needs_design: 1 });
    await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 0, 1, 1)").bind(id), env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, mid)]);
    const design = async () => (await one("SELECT needs_design FROM requests WHERE id = ?", id)).needs_design;
    const r = await tool(tok, sid, "needs_design", { id });
    expect(r.data).toMatchObject({ waiting: expect.stringContaining("/board/inbox/sessions"), summary: `The design of #${id} is agreed` });
    expect([await design(), await status(id), await lines(id), await told(fan)]).toEqual([1, "accepted", [], []]);
    const page = await (await call("/board/inbox/sessions", { cookie: m })).text();
    expect(page).toContain(`The design of #${id} is agreed: a claim that waits for it can start`);
    expect(page).toContain("Needs design: off");
    await approve(m, r.data.draft);
    expect([await design(), await status(id)]).toEqual([0, "progress"]);
    expect(await told(fan)).toEqual(["tarik is working on it."]);
  });
  it("a Needs design draft never turns the mark the other way, when somebody turned it meanwhile", async () => {
    const { m, tok, sid } = await maintTool(), [id] = await followed({ status: "accepted" });
    const r = await tool(tok, sid, "needs_design", { id });
    expect(r.data.summary).toBe(`Needs design: turn it on for #${id}`);
    await call(`/board/${id}/needs-design`, { method: "POST", cookie: m });
    await approve(m, r.data.draft);
    expect((await one("SELECT needs_design FROM requests WHERE id = ?", id)).needs_design).toBe(1);
    expect(await one("SELECT status, result FROM mcp_drafts")).toEqual({ status: "waiting", result: `#${id} needs design already, so this no longer applies.` });
  });
  it("the tools say that they wait, and why", async () => {
    const { DEFS, WRITES } = await import("../src/mcp/writes.js"), says = name => WRITES.find(t => t.name === name).description;
    for (const name of ["set_area", "needs_design"]) { expect(says(name), name).toContain("OK as a draft"); expect(says(name), name).toContain("move the item in public"); }
    expect(["firmware", "site", "discord"].map(area => DEFS.set_area.public({ area }))).toEqual([false, true, true]);
  });
});

describe("public changes", () => {
  it("a maintainer's tool's comment becomes a draft and changes nothing yet", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    const r = await tool(tok, sid, "comment", { id, body: "Fixed in the next build." });
    expect(r.data.waiting).toContain("/board/inbox/sessions");
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(0);
    expect(await one("SELECT tool, status, request_id FROM mcp_drafts")).toEqual({ tool: "comment", status: "waiting", request_id: id });
  });
  it("a contributor's comment goes live, as on the website", async () => {
    const [c] = await signedIn("joshua");
    const tok = await toolToken(c); const s = await session(tok);
    const id = await request({ status: "accepted" });
    expect((await tool(tok, s.id, "comment", { id, body: "Same on my Brick." })).isError).toBeFalsy();
    expect((await one("SELECT body FROM comments")).body).toBe("Same on my Brick.");
  });
  it("a comment as long as the Board keeps is saved whole; a longer one is refused, never cut", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    const whole = "a".repeat(COMMENT_MAX - 4) + " end";
    const long = await tool(tok, sid, "comment", { id, body: whole + "!" });
    expect(long.isError).toBe(true);
    expect(JSON.stringify(long)).toContain(`has ${COMMENT_MAX + 1} characters, and a comment keeps ${COMMENT_MAX}`);
    expect((await one("SELECT COUNT(*) AS n FROM mcp_drafts")).n).toBe(0);
    const r = await tool(tok, sid, "comment", { id, body: whole });
    // The approve page's box takes as many characters as the comment, no more
    expect(await (await call("/board/inbox/sessions", { cookie: m })).text()).toContain(`maxlength="${COMMENT_MAX}">`);
    await call(`/board/inbox/sessions/${r.data.draft}`, { method: "POST", cookie: m, form: { action: "approve" } });
    expect((await one("SELECT body FROM comments")).body).toBe(whole);
    // A contributor's goes live at once, so it is refused as well
    const [c] = await signedIn("joshua");
    const ct = await toolToken(c); const cs = await session(ct);
    expect((await tool(ct, cs.id, "comment", { id, body: whole + "!" })).isError).toBe(true);
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(1);
  });
  it("a post longer than the Board keeps is refused, and its draft's box takes a whole post", async () => {
    const { m, tok, sid } = await maintTool();
    const long = await tool(tok, sid, "post", { kind: "idea", title: "A long idea", body: "b".repeat(BODY_MAX + 1), confirm: true });
    expect(long.isError).toBe(true);
    expect(JSON.stringify(long)).toContain(`a post keeps ${BODY_MAX}`);
    const r = await tool(tok, sid, "post", { kind: "idea", title: "A long idea", body: "b".repeat(BODY_MAX), confirm: true });
    expect(r.data.draft).toBeTruthy();
    expect(await (await call("/board/inbox/sessions", { cookie: m })).text()).toContain(`maxlength="${BODY_MAX}">`);
    await call(`/board/inbox/sessions/${r.data.draft}`, { method: "POST", cookie: m, form: { action: "approve" } });
    expect((await one("SELECT length(body) AS n FROM requests WHERE title = 'A long idea'")).n).toBe(BODY_MAX);
  });
  it("a step that no longer applies names the status as people read it", async () => {
    const [c] = await signedIn("joshua");
    const tok = await toolToken(c); const s = await session(tok);
    const id = await request({ status: "progress" });
    const r = await tool(tok, s.id, "works", { id });
    expect(r.isError).toBe(true);
    expect(r.content[0].text).toBe(`#${id} is In progress now, so this no longer applies.`);
  });
  it("post shows similar items first, and posts with confirm", async () => {
    const [c] = await signedIn("joshua");
    await request({ status: "accepted", title: "Wi-Fi drops after sleep on the R36S", kind: "bug" });
    const tok = await toolToken(c); const s = await session(tok);
    const args = { kind: "idea", title: "Wi-Fi drops after sleep", body: "It drops after sleep.", handheld: "R36S" };
    const first = await tool(tok, s.id, "post", args);
    expect(first.data.similar.length).toBe(1);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(1);
    const second = await tool(tok, s.id, "post", { ...args, confirm: true });
    expect(second.data.url).toMatch(/\/board\/\d+$/);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(2);
  });
  it("a maintainer posts in someone else's name: a draft, and once approved an accepted item that is theirs", async () => {
    const { m, tok, sid } = await maintTool();
    const who = { provider: "discord", id: "1427490902770978970", name: "Superior By Design", url: "https://discord.com/channels/1/2/3" };
    const r = await tool(tok, sid, "post", { kind: "idea", title: "RG35XX SP: run PortMaster's ports", body: "Done means: ports start.", handheld: "R36S", version: "1.1.2", for: who, confirm: true });
    expect(r.data.draft).toBeTruthy();
    expect(r.data.summary).toBe("Post an idea for Superior By Design: RG35XX SP: run PortMaster's ports");
    const page = await (await call(`/board/inbox/sessions/${r.data.draft}/approve`, { cookie: m })).text();
    expect(page).toContain("Superior By Design");
    await call(`/board/inbox/sessions/${r.data.draft}`, { method: "POST", cookie: m, form: { action: "approve" } });
    const x = await one("SELECT id, kind, title, status, person_id, origin_provider, origin_id, origin_name, origin_url, found_on, handheld FROM requests");
    expect(x).toMatchObject({ kind: "idea", title: "RG35XX SP: run PortMaster's ports", status: "accepted", person_id: null, origin_provider: "discord",
      origin_id: "1427490902770978970", origin_name: "Superior By Design", origin_url: "https://discord.com/channels/1/2/3", found_on: "1.1.2", handheld: "R36S" });
    expect((await one("SELECT COUNT(*) AS n FROM votes")).n).toBe(0);
  });
  it("in someone's name: their own at once when they signed in with that account, with their vote", async () => {
    const { m, tok, sid } = await maintTool();
    const [, ben] = await signedIn("ben");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('github', '96000', ?)").bind(ben).run();
    const r = await tool(tok, sid, "post", { kind: "bug", title: "A bug", for: { provider: "github", id: "96000", name: "ben", url: "https://github.com/x" }, confirm: true });
    await call(`/board/inbox/sessions/${r.data.draft}`, { method: "POST", cookie: m, form: { action: "approve" } });
    expect(await one("SELECT person_id, status FROM requests")).toEqual({ person_id: ben, status: "accepted" });
    expect(await one("SELECT person_id FROM votes")).toEqual({ person_id: ben });
  });
  it("only a maintainer posts in someone else's name, and the account must be real", async () => {
    const [c] = await signedIn("joshua");
    const tok = await toolToken(c); const s = await session(tok);
    const r = await tool(tok, s.id, "post", { kind: "idea", title: "X", for: { provider: "discord", id: "1427490902770978970", name: "Y", url: "https://discord.com/x" }, confirm: true });
    expect(r.isError).toBe(true);
    expect(r.content[0].text).toBe("Only a maintainer posts in someone else's name.");
    const { tok: mt, sid } = await maintTool();
    for (const bad of [{ provider: "reddit", id: "a", name: "Y", url: "https://x" }, { provider: "discord", id: "abc", name: "Y", url: "https://x" },
      { provider: "github", id: "12", name: "Y", url: "http://x" }, { provider: "discord", id: "1427490902770978970", name: "", url: "https://x" }]) {
      const b = await tool(mt, sid, "post", { kind: "idea", title: "X", for: bad, confirm: true });
      expect(b.isError).toBe(true);
    }
    expect((await one("SELECT COUNT(*) AS n FROM mcp_drafts")).n).toBe(0);
  });
  it("Approve runs the draft; Drop drops it; a stale draft is refused and stays", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    await tool(tok, sid, "comment", { id, body: "Fixed soon." });
    await tool(tok, sid, "close", { id, reason: "Not planned: it does not fit ZyperOS" });
    const page = await (await call("/board/inbox/sessions", { cookie: m })).text();
    expect(page).toContain("Fixed soon.");
    const [d1, d2] = (await env.DB.prepare("SELECT id FROM mcp_drafts ORDER BY id").all()).results.map(r => r.id);
    await call(`/board/inbox/sessions/${d1}`, { method: "POST", cookie: m, form: { action: "approve", body: "Fixed in rc.4." } });
    expect((await one("SELECT body FROM comments")).body).toBe("Fixed in rc.4.");
    await env.DB.prepare("UPDATE requests SET status = 'closed' WHERE id = ?").bind(id).run();
    await call(`/board/inbox/sessions/${d2}`, { method: "POST", cookie: m, form: { action: "approve" } });
    expect((await one("SELECT status, result FROM mcp_drafts WHERE id = ?", d2)).status).toBe("waiting");
    await call(`/board/inbox/sessions/${d2}`, { method: "POST", cookie: m, form: { action: "drop" } });
    expect((await one("SELECT status FROM mcp_drafts WHERE id = ?", d2)).status).toBe("dropped");
  });
  it("one person approves only their own tools' drafts", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    await tool(tok, sid, "comment", { id, body: "Hi" });
    const d = (await one("SELECT id FROM mcp_drafts")).id;
    const [other] = await signedIn("other", { github: "other", maint: true });
    expect((await call(`/board/inbox/sessions/${d}`, { method: "POST", cookie: other, form: { action: "approve" } })).status).toBe(404);
  });
});

describe("limits", () => {
  it("the 31st change in an hour waits", async () => {
    const [c] = await signedIn("joshua");
    const tok = await toolToken(c); const s = await session(tok);
    const id = await request({ status: "accepted" });
    let last;
    for (let i = 0; i < 31; i++) last = await tool(tok, s.id, "comment", { id, body: "n" + i });
    expect(JSON.stringify(last)).toMatch(/Too many changes this hour/);
  });
  it("a maintainer's changes have no hourly limit and no minute's limit", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    let last;
    for (let i = 0; i < 65; i++) last = await tool(tok, sid, "comment", { id, body: "n" + i });
    expect(JSON.stringify(last)).not.toMatch(/Too many/);
    expect(last.data.draft).toBeTruthy();
  });
  it("a maintainer's drafts have no count", async () => {
    const { mid, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    for (let i = 0; i < 200; i++) await env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'x', 'comment', '{}', 's', ?, 1)").bind(mid, id).run();
    expect((await tool(tok, sid, "comment", { id, body: "one more" })).data.draft).toBeTruthy();
  });
});

// A tool's refusal: an error result with its words as text
const err = r => (r.isError && r.content[0].text) || "";
describe("drafts: drop, and close's reasons", () => {
  it("drop_draft drops your own waiting draft, not another's, not one that ran", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    const d = (await tool(tok, sid, "comment", { id, body: "A note" })).data.draft;
    expect((await tool(tok, sid, "drop_draft", { id: d })).data).toMatchObject({ dropped: d });
    expect(await one("SELECT status FROM mcp_drafts WHERE id = ?", d)).toEqual({ status: "dropped" });
    expect(err(await tool(tok, sid, "drop_draft", { id: d }))).toMatch(/not waiting: it was dropped/);
    const [o] = await signedIn("ana", { github: "ana-m", maint: true });
    const otok = await toolToken(o); const os = await session(otok);
    const od = (await tool(otok, os.id, "comment", { id, body: "Hers" })).data.draft;
    expect(err(await tool(tok, sid, "drop_draft", { id: od }))).toMatch(/No such draft of yours/);
    expect(await one("SELECT status FROM mcp_drafts WHERE id = ?", od)).toEqual({ status: "waiting" });
  });
  it("close takes a fixed reason by its key, and refuses free text when the draft is made", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    expect(err(await tool(tok, sid, "close", { id, reason: "Not planned: ZyperOS won't integrate RomM." }))).toMatch(/not_planned \(Not planned: it does not fit ZyperOS\)/);
    expect(await one("SELECT COUNT(*) AS n FROM mcp_drafts")).toEqual({ n: 0 });
    const ok = (await tool(tok, sid, "close", { id, reason: "not_planned" })).data;
    expect(ok.summary).toBe(`Close #${id}: Not planned: it does not fit ZyperOS`);
  });
  it("close with other: the maintainer's own words in one line", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    expect(err(await tool(tok, sid, "close", { id, reason: "other" }))).toMatch(/own words in other/);
    const d = (await tool(tok, sid, "close", { id, reason: "other", other: "ZyperOS will not   integrate RomM." })).data;
    expect(d.summary).toBe(`Close #${id}: ZyperOS will not integrate RomM.`);
    await call(`/board/inbox/sessions/${d.draft}`, { method: "POST", cookie: m, form: { action: "approve" } });
    expect(await one("SELECT status, close_reason FROM requests WHERE id = ?", id)).toEqual({ status: "closed", close_reason: "ZyperOS will not integrate RomM." });
  });
});

describe("draft items: accept publishes, merge moves them", () => {
  it("accept on a Draft item publishes it, as the Drafts page does", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "draft", title: "Hide a game" });
    const d = (await tool(tok, sid, "accept", { id })).data.draft;
    await call(`/board/inbox/sessions/${d}`, { method: "POST", cookie: m, form: { action: "approve" } });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await one("SELECT status FROM mcp_drafts WHERE id = ?", d)).toEqual({ status: "done" });
  });
  it("merge moves a Draft item into a public one", async () => {
    const { m, tok, sid } = await maintTool();
    const into = await request({ status: "accepted" }), id = await request({ status: "draft" });
    const d = (await tool(tok, sid, "merge", { id, into })).data.draft;
    await call(`/board/inbox/sessions/${d}`, { method: "POST", cookie: m, form: { action: "approve" } });
    expect(await one("SELECT status, merged_into FROM requests WHERE id = ?", id)).toEqual({ status: "merged", merged_into: into });
  });
});

