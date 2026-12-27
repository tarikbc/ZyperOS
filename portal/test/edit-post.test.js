// The MCP's edit_post: a maintainer's new title and text for a post, through
// the website's own Edit, from a draft that shows them whole.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, rpc, session, tool } from "./oauth-helpers.js";
import { TITLE_MAX, BODY_MAX } from "../src/requests.js";
import { exactChange } from "../src/mcp/drafts.js";

const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const post = id => one("SELECT title, body, kind, handheld, board, status FROM requests WHERE id = ?", id);
const edits = () => all("SELECT request_id, field, old, new, person_id, via, kind FROM edits ORDER BY id");
const draftOf = d => one("SELECT status, result FROM mcp_drafts WHERE id = ?", d);
const err = r => (r.isError && r.content[0].text) || "";
let m, mid, tok, sid;
beforeEach(async () => {
  await wipe();
  [m, mid] = await signedIn("tarik", { github: "tarikbc", maint: true });
  tok = await toolToken(m); sid = (await session(tok)).id;
});
const edit = args => tool(tok, sid, "edit_post", args);
const approve = (d, form = {}) => call(`/board/inbox/sessions/${d}`, { method: "POST", cookie: m, form: { action: "approve", ...form } });
// A bug on an R36S with its board, as the post form makes it
async function bug(o = {}) {
  const id = await request({ status: "accepted", kind: "bug", title: "No sound on the R35S", body: "See http://dead.example\n\nIt is silent.", handheld: "R36S", ...o });
  await env.DB.prepare("UPDATE requests SET board = 'R36S-V22' WHERE id = ?").bind(id).run();
  return id;
}

describe("edit_post", () => {
  it("waits as a draft that shows the new words whole and what they replace; approved, it saves them and the history", async () => {
    const id = await bug(), before = await post(id), body = "It is silent.\n\n" + "a".repeat(400) + " end";
    const r = await edit({ id, title: "No sound on the R36S", body });
    expect(r.data).toMatchObject({ waiting: expect.stringContaining("/board/inbox/sessions"), replaces: `the whole title and the whole text of #${id}`, after: { title: "No sound on the R36S", body } });
    expect([await post(id), await edits()]).toEqual([before, []]);
    const card = await (await call(`/board/inbox/sessions/${r.data.draft}/approve`, { cookie: m })).text();
    const list = await (await call("/board/inbox/sessions", { cookie: m })).text();
    for (const t of [card, list]) {
      expect(t).toContain(`Edit #${id}`);
      expect(t).toContain("No sound on the R36S");
      expect(t).toContain(body);
      expect(t).toContain("Replaces what the post has now: Title, Text");
    }
    expect(list).toContain(`maxlength="${BODY_MAX}">`);
    await approve(r.data.draft);
    expect(await post(id)).toEqual({ ...before, title: "No sound on the R36S", body });
    const who = { request_id: id, person_id: mid, via: "Claude Code", kind: "edit" };
    expect(await edits()).toEqual([{ ...who, field: "title", old: before.title, new: "No sound on the R36S" }, { ...who, field: "body", old: before.body, new: body }]);
    expect((await draftOf(r.data.draft)).status).toBe("done");
    // Everyone sees that it was edited
    const [c] = await signedIn("joshua"), ct = await toolToken(c), cs = await session(ct);
    const history = (await tool(ct, cs.id, "get_item", { id })).data.item.history.map(h => h.text);
    expect(history).toEqual(expect.arrayContaining(["edited the title", "edited the text"]));
  });
  it("only the title, or only the text: the rest stays, with the kind, the handheld and the board", async () => {
    const id = await bug(), before = await post(id);
    expect(before).toMatchObject({ kind: "bug", handheld: "R36S", board: "R36S-V22" });
    const t = await edit({ id, title: "  No sound   on the R36S " });
    expect(t.data.after).toEqual({ title: "No sound on the R36S" });
    await approve(t.data.draft);
    expect(await post(id)).toEqual({ ...before, title: "No sound on the R36S" });
    const b = await edit({ id, body: "It is silent." });
    expect(b.data).toMatchObject({ replaces: `the whole text of #${id}`, after: { body: "It is silent." } });
    await approve(b.data.draft);
    expect(await post(id)).toEqual({ ...before, title: "No sound on the R36S", body: "It is silent." });
    expect((await edits()).map(e => e.field)).toEqual(["title", "body"]);
  });
  it("keeps what the kind, the handheld and the board are when it runs, not when it was drafted", async () => {
    const id = await bug(), r = await edit({ id, title: "No sound" });
    await env.DB.prepare("UPDATE requests SET kind = 'idea', board = 'R36S-V21' WHERE id = ?").bind(id).run();
    await approve(r.data.draft);
    expect(await post(id)).toMatchObject({ title: "No sound", kind: "idea", handheld: "R36S", board: "R36S-V21" });
  });
  it("the website's own form still clears the board with None or not sure", async () => {
    const id = await bug();
    await call(`/board/${id}/edit`, { method: "POST", cookie: m, form: { title: "No sound", body: "", kind: "bug", handheld: "R36S", board: "" } });
    expect((await post(id)).board).toBe(null);
  });
  it("works in the statuses the website's Edit works in", async () => {
    for (const status of ["new", "draft", "released", "closed", "hidden"]) {
      const id = await bug({ status }), r = await edit({ id, title: "Words for " + status });
      await approve(r.data.draft);
      expect(await post(id)).toMatchObject({ title: "Words for " + status, status });
    }
  });
  it("drops the original of a translated post, and its new words are read again", async () => {
    const id = await bug();
    await env.DB.prepare("UPDATE requests SET lang = 'pt', orig_title = 'Sem som', orig_body = 'Mudo' WHERE id = ?").bind(id).run();
    await approve((await edit({ id, title: "No sound" })).data.draft);
    expect(await one("SELECT lang, orig_title, orig_body FROM requests WHERE id = ?", id)).toEqual({ lang: null, orig_title: null, orig_body: null });
  });
  it("nobody else sees it or calls it", async () => {
    const id = await bug(), before = await post(id);
    const [c] = await signedIn("dev", { github: "dev1" }), ct = await toolToken(c), cs = await session(ct);
    const names = async (t, s) => (await (await rpc(t, "tools/list", {}, { session: s })).json()).result.tools.map(x => x.name);
    expect(await names(ct, cs.id)).not.toContain("edit_post");
    expect(await names(tok, sid)).toContain("edit_post");
    expect((await tool(ct, cs.id, "edit_post", { id, title: "Mine" })).error).toBeTruthy();
    expect([await post(id), await all("SELECT id FROM mcp_drafts")]).toEqual([before, []]);
  });
  it("refuses what is empty, too long, unchanged, missing or another field, and makes no draft", async () => {
    const id = await bug(), { title, body } = await post(id);
    for (const [args, why] of [
      [{ id }, /changes nothing/], [{ id, title: "  " }, /new title may not be empty/], [{ id, title: "Fine", body: "" }, /new text may not be empty/],
      [{ id, title: "t".repeat(TITLE_MAX + 1) }, new RegExp(`title has ${TITLE_MAX + 1} characters, and a post keeps ${TITLE_MAX}`)],
      [{ id, body: "b".repeat(BODY_MAX + 1) }, new RegExp(`text has ${BODY_MAX + 1} characters, and a post keeps ${BODY_MAX}\\. Shorten it\\.$`)],
      [{ id, title, body: body.replace(/\n/g, "\r\n") }, /changes nothing/], [{ id: id + 999, title: "Fine" }, /Not found/], [{ title: "Fine" }, /number/],
      [{ id, title: "Fine", board: "R36S-V21" }, /takes id, title and body/], [{ id, title: "Fine", was: {} }, /takes id, title and body/],
    ]) expect(err(await edit(args)), JSON.stringify(args).slice(0, 80)).toMatch(why);
    expect(await all("SELECT id FROM mcp_drafts")).toEqual([]);
  });
  it("a text as long as the Board keeps is saved whole", async () => {
    const id = await bug(), body = "b".repeat(BODY_MAX - 4) + " end";
    await approve((await edit({ id, body })).data.draft);
    expect((await post(id)).body).toBe(body);
  });
  it("leaves words that do not change out of the draft", async () => {
    const id = await bug(), { title } = await post(id);
    const r = await edit({ id, title, body: "It is silent." });
    expect(r.data.after).toEqual({ body: "It is silent." });
    expect(Object.keys(JSON.parse((await one("SELECT args FROM mcp_drafts")).args)).sort()).toEqual(["body", "id", "was"]);
  });
});

describe("an edit's draft", () => {
  it("is refused, and writes nothing, when somebody changed the same words since", async () => {
    const id = await bug(), r = await edit({ id, title: "No sound", body: "It is silent." });
    await call(`/board/${id}/edit`, { method: "POST", cookie: m, form: { body: "The author's newer words", board: "R36S-V22" } });
    const now = await post(id), rows = await edits();
    await approve(r.data.draft);
    expect([await post(id), await edits()]).toEqual([now, rows]);
    expect(await draftOf(r.data.draft)).toEqual({ status: "waiting", result: expect.stringContaining(`The text of #${id} was changed after this draft was made`) });
  });
  it("runs when only the other words changed", async () => {
    const id = await bug(), r = await edit({ id, title: "No sound" });
    await env.DB.prepare("UPDATE requests SET body = 'Newer' WHERE id = ?").bind(id).run();
    await approve(r.data.draft);
    expect(await post(id)).toMatchObject({ title: "No sound", body: "Newer" });
  });
  it("saves the words as edited on its page, with their line breaks", async () => {
    const id = await bug(), r = await edit({ id, title: "No sound", body: "Silent" }), d = r.data.draft;
    // A browser sends a line break as two characters
    await call("/board/inbox/sessions", { method: "POST", cookie: m, form: { action: `approve:${d}`, [`title:${d}`]: "No sound at all", [`body:${d}`]: "Silent.\r\n\r\nOn every game." } });
    expect(await post(id)).toMatchObject({ title: "No sound at all", body: "Silent.\n\nOn every game.", board: "R36S-V22" });
    expect((await edits()).map(e => e.new)).toEqual(["No sound at all", "Silent.\n\nOn every game."]);
  });
  it("an emptied or too long box is refused, never left out or cut", async () => {
    const id = await bug(), before = await post(id), d = (await edit({ id, title: "No sound", body: "Silent" })).data.draft;
    for (const [form, why] of [[{ title: " " }, "may not be empty"], [{ body: "" }, "may not be empty"], [{ body: "b".repeat(BODY_MAX + 1) }, `a post keeps ${BODY_MAX}`]]) {
      await approve(d, form);
      expect(await draftOf(d)).toEqual({ status: "waiting", result: expect.stringContaining(why) });
    }
    expect([await post(id), await edits()]).toEqual([before, []]);
  });
  it("never runs a field its page does not show", async () => {
    const id = await bug(), { title } = await post(id);
    await approve((await edit({ id, body: "Silent" })).data.draft, { title: "Not shown" });
    expect(await post(id)).toMatchObject({ title, body: "Silent" });
  });
  it("its check is not shown as something that will be written", () => {
    const t = exactChange("edit_post", { id: 3, title: "No sound", was: { title: "f00d" } });
    expect(t).toContain('Title: "No sound"');
    expect(t).toContain('Replaces what the post has now: "Title"');
    expect(t).not.toContain("f00d");
  });
});
