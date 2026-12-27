// A maintainer removes one log for good: its contents, its row and its links
import { describe, it, expect, beforeEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request } from "./helpers.js";

describe("a log is removed", () => {
  beforeEach(wipe);
  const waits = [], ctx = { waitUntil: p => waits.push(p) };
  const send = (path, cookie, fd) => worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }), { ...env, ORIGIN: "https://zyperos.com" }, ctx);
  const add = (id, cookie, bytes, name) => { const fd = new FormData(); fd.append("file", new File([bytes], name)); return send(`/board/${id}/logs`, cookie, fd); };
  const get = (path, cookie) => worker.fetch(new Request("https://zyperos.com" + path, { headers: cookie ? { Cookie: cookie } : {} }), { ...env, ORIGIN: "https://zyperos.com" }, ctx);
  const logs = async id => (await env.DB.prepare("SELECT key, slot, size, name FROM media WHERE request_id = ? AND kind = 'log' ORDER BY slot").bind(id).all()).results;
  const BYTES = s => new TextEncoder().encode(s);

  it("a maintainer removes one for good; its sender is told, and the next log still has a place", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    for (const n of ["a.log", "b.log", "c.log"]) expect((await add(id, c, BYTES("boot ok " + n), n)).status).toBe(303);
    const [a, b] = await logs(id), [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect((await get(`/board/media/${b.key}`, m)).status).toBe(200);
    expect(await (await get(`/board/${id}`, m)).text()).toContain("Remove this file");
    expect(await (await get(`/board/${id}`, c)).text()).not.toContain("Remove this file");
    const remove = (cookie, key, at = id) => call(`/board/${at}/logs/remove`, { method: "POST", cookie, form: { key } });
    // Its sender, a stranger and another item's address remove nothing
    const [s] = await signedIn("stranger"), other = await request({ status: "accepted", kind: "bug" });
    expect((await remove(c, b.key)).status).toBe(404);
    expect((await remove(s, b.key)).status).toBe(404);
    await remove(m, b.key, other);
    expect(await env.MEDIA.head(b.key)).not.toBeNull();
    expect((await remove(m, b.key)).status).toBe(303);
    expect(await env.MEDIA.head(b.key)).toBeNull();
    for (const t of ["media", "log_links", "log_reads"]) expect((await env.DB.prepare(`SELECT COUNT(*) AS n FROM ${t} WHERE key = ?`).bind(b.key).first()).n).toBe(0);
    expect((await get(`/board/media/${b.key}`, m)).status).toBe(404);
    expect((await get(`/board/media/${a.key}`, m)).status).toBe(200);
    expect((await env.DB.prepare("SELECT text FROM events WHERE request_id = ? ORDER BY id DESC").bind(id).first()).text).toBe("tarik removed a log file");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE person_id = ? AND text LIKE '%removed a log file of yours%'").bind(p).first()).n).toBe(1);
    // Pressed twice, it says the same
    expect((await remove(m, b.key)).status).toBe(303);
    expect((await add(id, c, BYTES("boot ok d"), "d.log")).status).toBe(303);
    expect((await logs(id)).map(x => x.name)).toEqual(["a.log", "c.log", "d.log"]);
  });
  it("when the storage does not take it, the row stays and pressing again ends it", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    await add(id, c, BYTES("boot ok"), "a.log");
    const [a] = await logs(id), [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const press = MEDIA => call(`/board/${id}/logs/remove`, { method: "POST", cookie: m, form: { key: a.key }, envOver: { MEDIA } });
    const quiet = vi.spyOn(console, "error").mockImplementation(() => {});
    const r = await press({ delete: async () => { throw new Error("no answer"); }, put: async () => {}, list: async () => ({ objects: [] }) }).catch(() => null);
    expect(r === null || r.status >= 500).toBe(true);
    quiet.mockRestore();
    expect((await logs(id)).length).toBe(1);
    expect((await press(env.MEDIA)).status).toBe(303);
    expect(await logs(id)).toEqual([]);
  });
});
