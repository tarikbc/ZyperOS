// A reporter who finds it was not a bug takes it down, at once. Those who share it
// open it again; then, or while somebody works on it, it is an ask a maintainer decides
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";
import { setStatus } from "../src/db.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const text = async r => (await r).text();
const works = (id, p) => env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, p).run();
const down = (id, cookie, why = "setup", note = "") => call(`/board/${id}/take-down`, { method: "POST", cookie, form: { why, note } });

describe("taking it down", () => {
  it("the reporter alone closes it with a reason; it stays readable as closed", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Not a bug after all?");
    const r = await down(id, c, "setup", "It was a fake card.");
    expect(r.status).toBe(303);
    const row = await one("SELECT status, close_reason, taken_down_from FROM requests WHERE id = ?", id);
    expect(row).toEqual({ status: "closed", close_reason: "The reporter took it down: it was their card, setup or settings", taken_down_from: "accepted" });
    const t = await text(call(`/board/${id}`));
    expect(t).toContain('<p class="closed">The reporter took it down: it was their card, setup or settings</p>');
    expect(t).toContain("It was a fake card.");
  });
  it("opens again within 30 days, to the step it left", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await down(id, c, "works");
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Open it again");
    await call(`/board/${id}/reopen`, { method: "POST", cookie: c });
    expect(await one("SELECT status, close_reason FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_reason: null });
    await down(id, c, "works");
    await env.DB.prepare("UPDATE requests SET updated_at = ? WHERE id = ?").bind(Date.now() - 31 * 86400000, id).run();
    expect((await call(`/board/${id}/reopen`, { method: "POST", cookie: c })).status).toBe(403);
  });
  it("cannot open again after a maintainer closed it later", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await down(id, c, "works");
    await setStatus(env.DB, id, "accepted", "Opened by a maintainer");
    await setStatus(env.DB, id, "closed", "Closed: not planned", { close_reason: "Not planned" });
    expect((await call(`/board/${id}/reopen`, { method: "POST", cookie: c })).status).toBe(403);
  });
  it("only the reporter, only before Ready to test, only with one of the reasons", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const [s] = await signedIn("stranger");
    expect((await down(id, s)).status).toBe(403);
    expect((await down(id, c, "because")).status).toBe(400);
    const ready = await request({ status: "ready", kind: "bug", person_id: p });
    expect(await text(call(`/board/${ready}`, { cookie: c }))).not.toContain("Not a bug after all?");
    expect((await down(ready, c)).status).toBe(403);
    expect((await one("SELECT COUNT(*) AS n FROM requests WHERE status = 'closed'")).n).toBe(0);
  });
  it("an idea has its own reasons", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "new", kind: "idea", person_id: p });
    const t = await text(call(`/board/${id}`, { cookie: c }));
    expect(t).toContain("Do not need it now?");
    expect(t).toContain("ZyperOS does it already");
    await down(id, c, "exists");
    expect((await one("SELECT close_reason FROM requests WHERE id = ?", id)).close_reason).toBe("The reporter took it down: ZyperOS does it already");
  });
});

describe("when others share it", () => {
  const VOTE = async id => { const [c, p] = await signedIn("vera"); await vote(id, p); return [c, p]; };
  const again = (id, cookie) => call(`/board/${id}/reopen`, { method: "POST", cookie });
  it("closes at once too: those who voted hear it, and no maintainer has a row", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const [vc, v] = await VOTE(id);
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("It closes now. Those who share it hear your reason, and can open it again for 30 days.");
    await down(id, c, "setup");
    expect(await one("SELECT status, close_ask, close_reason, taken_down_from FROM requests WHERE id = ?", id))
      .toEqual({ status: "closed", close_ask: null, close_reason: "The reporter took it down: it was their card, setup or settings", taken_down_from: "accepted" });
    expect((await one("SELECT text FROM updates WHERE person_id = ?", v)).text)
      .toBe(`sami, who posted #${id}, took it down: it was their card, setup or settings. If it still happens to you, open it again there.`);
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect(await text(call("/board/control-room", { cookie: m }))).not.toContain(`Asks to close #${id}`);
    expect(await text(call(`/board/${id}`, { cookie: vc }))).toContain("Open it again");
  });
  it("an idea's voters are asked if they still want it", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "idea", person_id: p });
    const [vc, v] = await VOTE(id);
    await down(id, c, "mind");
    expect((await one("SELECT text FROM updates WHERE person_id = ?", v)).text)
      .toBe(`sami, who posted #${id}, took it down: they do not need it now. If you still want it, open it again there.`);
    expect(await text(call(`/board/${id}`, { cookie: vc }))).toContain("Do you still want it?");
  });
  it("one who voted or commented, or a maintainer, opens it again, to the step it left, and the reporter hears it", async () => {
    const [c, p] = await signedIn("sami");
    const [vc, v] = await signedIn("vera"), [oc, o] = await signedIn("omar"), [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    for (const [who, cookie] of [["vera", vc], ["omar", oc], ["tarik", m]]) {
      const id = await request({ status: "accepted", kind: "bug", person_id: p });
      await vote(id, v);
      await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, created_at) VALUES (?, ?, 'same here on V22', 0, 1)").bind(id, o).run();
      await down(id, c, "works");
      expect((await again(id, cookie)).status).toBe(303);
      expect(await one("SELECT status, close_reason, taken_down_from FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_reason: null, taken_down_from: null });
      expect((await one("SELECT text FROM updates WHERE person_id = ? ORDER BY id DESC LIMIT 1", p)).text).toBe(`${who} opened #${id} again: others still have it.`);
    }
  });
  it("nobody else opens it again, and nobody after 30 days", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const [vc] = await VOTE(id);
    const [s] = await signedIn("stranger");
    await down(id, c, "works");
    expect(await text(call(`/board/${id}`, { cookie: s }))).not.toContain("Open it again");
    expect((await again(id, s)).status).toBe(403);
    await env.DB.prepare("UPDATE requests SET updated_at = ? WHERE id = ?").bind(Date.now() - 31 * 86400000, id).run();
    expect((await again(id, vc)).status).toBe(403);
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("closed");
  });
  it("after one of them opened it again it becomes an ask: a maintainer sees it to review, and decides", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const [vc, v] = await VOTE(id);
    await down(id, c, "setup");
    await again(id, vc);
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Ask to close it");
    await down(id, c, "setup");
    expect(await one("SELECT status, close_ask FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_ask: "setup" });
    expect((await one("SELECT text FROM updates WHERE person_id = ? ORDER BY id DESC LIMIT 1", v)).text)
      .toBe(`sami, who posted #${id}, thinks it was their card, setup or settings. If it still happens to you, say so in a comment.`);
    expect(await text(call(`/board/${id}`))).toContain("The reporter asks to close it");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect(await text(call("/board/control-room", { cookie: m }))).toContain(`Asks to close #${id}`);
    await call(`/board/${id}/close-ask`, { method: "POST", cookie: m, form: { decide: "keep" } });
    expect(await one("SELECT status, close_ask FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_ask: null });
    // A week later the reporter may ask again
    await env.DB.prepare("UPDATE events SET created_at = ? WHERE text LIKE '% kept it open'").bind(Date.now() - 8 * 86400000).run();
    await down(id, c, "setup");
    await call(`/board/${id}/close-ask`, { method: "POST", cookie: m, form: { decide: "close" } });
    expect(await one("SELECT status, close_reason FROM requests WHERE id = ?", id)).toEqual({ status: "closed", close_reason: "The reporter says it was their card, setup or settings" });
  });
  it("the ask ends with the item, whoever closes it; an accept leaves it", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "new", kind: "bug", person_id: p });
    await works(id, await person("o"));
    await down(id, c, "works");
    await setStatus(env.DB, id, "accepted", "Accepted");
    expect((await one("SELECT close_ask FROM requests WHERE id = ?", id)).close_ask).toBe("works");
    await setStatus(env.DB, id, "closed", "Closed: fine", { close_reason: "fine" });
    expect(await one("SELECT close_ask, close_ask_note, close_ask_at FROM requests WHERE id = ?", id)).toEqual({ close_ask: null, close_ask_note: null, close_ask_at: null });
    // One that was closed before this held still has it
    await env.DB.prepare("UPDATE requests SET close_ask = 'works', close_ask_at = 1 WHERE id = ?").bind(id).run();
    expect(await text(call(`/board/${id}`))).not.toContain("The reporter asks to close it");
  });
  it("closed and opened again in turn, it sends its voters no message each time", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const [, v] = await VOTE(id);
    for (let i = 0; i < 4; i++) { await down(id, c, "works"); await again(id, c); }
    // The close, and the ask that the second one is
    expect((await one("SELECT COUNT(*) AS n FROM updates WHERE person_id = ?", v)).n).toBe(2);
    expect(await one("SELECT status, close_ask FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_ask: "works" });
  });
  it("while somebody works on it, it is an ask: closing would take the work from them, and no Undo gives it back", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "progress", kind: "bug", person_id: p });
    const o = await person("o");
    await works(id, o);
    await down(id, c, "works");
    expect(await one("SELECT status, close_ask FROM requests WHERE id = ?", id)).toEqual({ status: "progress", close_ask: "works" });
    expect((await one("SELECT COUNT(*) AS n FROM claim_people WHERE request_id = ?", id)).n).toBe(1);
  });
});

describe("where it shows", () => {
  it("the reporter's form comes after the comments; the ask's notice comes before the text", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p, body: "The body text" });
    let t = await text(call(`/board/${id}`, { cookie: c }));
    expect(t.indexOf("Not a bug after all?")).toBeGreaterThan(t.indexOf('id="comments"') > 0 ? t.indexOf('id="comments"') : t.indexOf("Comments"));
    await works(id, await person("v"));
    await down(id, c, "works");
    t = await text(call(`/board/${id}`));
    expect(t.indexOf("The reporter asks to close it")).toBeLessThan(t.indexOf('<div class="body rich"><p>The body text'));
  });
});

describe("abuse", () => {
  it("a blocked reporter can neither take down nor open again", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const id2 = await request({ status: "accepted", kind: "bug", person_id: p });
    await down(id2, c, "works");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    expect((await down(id, c)).status).toBe(403);
    expect((await call(`/board/${id2}/reopen`, { method: "POST", cookie: c })).status).toBe(403);
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("accepted");
  });
  it("after a maintainer keeps it open, the same ask waits 7 days", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await works(id, await person("v"));
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await down(id, c, "setup");
    await call(`/board/${id}/close-ask`, { method: "POST", cookie: m, form: { decide: "keep" } });
    expect((await down(id, c, "setup")).status).toBe(429);
    expect((await one("SELECT close_ask FROM requests WHERE id = ?", id)).close_ask).toBe(null);
  });
});
