// A release, in parts. GitHub tells of one with one request, and GitHub waits
// 10 seconds for the answer. Cloudflare's free plan gives each call, a request
// or a tick of the timer, 50 requests to other services, 1,000 queries and 10
// ms of processor time. A big release moves many items, and each asks GitHub,
// so the request only writes down that the release is out (writeDown), and the
// timer does the work (releasePart, src/index.js), a part at each tick:
//   start    a test version gets its test run, for the testers who wait for it
//   items    the items the release has go to Released, or Ready to test
//   close    a final ends the season
//   letters  each person who follows some of them hears of the release once
//   done     its row stays, so the same release told again begins nothing
//
// The row is settings["release_work:<version>"]. Whatever comes twice, or ends
// in the middle, ends the same:
// - Every write of the row says what it replaces (put). Of two ticks at once
//   one writes, and the other ends there.
// - Who is next is written, with its try, before its work, and taken off after
//   it. So the tick after one that was cut short begins with that one again,
//   and one that cuts every tick short is left to a person after TRIES.
// - An item's move, its line in the history and what its followers will read
//   are one transaction, for an item not moved yet (moveIf in src/github.js). Its
//   bones have a key of their own, so an item done again gives only what is missing.
// - The followers' lines wait for the letters (sent = -1, src/notify.js), and a
//   message is marked as sent before it goes: at worst one stays on the bell alone.
import { now, dbRefused, pagesChanged } from "./db.js";
import { versions } from "./requests.js";
import { endSeason } from "./bones.js";
import { createRun, testsPart } from "./runs.js";
import { deliverShouts } from "./discord.js";
import { advance, markChanged } from "./github.js";
import { heldPeople, tellRelease, tellOrigin } from "./notify.js";

// Only v1.2.3 and v1.2.3-rc.4 count; test/, cores-, kit and backup tags do not
export const COUNTS = /^v(\d+)\.(\d+)\.(\d+)(?:-rc\.(\d+))?$/;
const key = tag => { const m = tag.match(COUNTS); return [+m[1], +m[2], +m[3], m[4] == null ? Infinity : +m[4]]; };
export const cmp = (a, b) => { const x = key(a), y = key(b); for (let i = 0; i < 4; i++) if (x[i] !== y[i]) return x[i] < y[i] ? -1 : 1; return 0; };
export const label = tag => tag.slice(1);

// A tick's part. items: 49 of them (the count before 1.1.3) are 7 ticks, and
// about 250 of the 1,000 queries each. asks: no new one begins after this many
// requests to other services; the tick's other jobs need up to 30 of the 50.
// busyMs: a tick that ended has written so; one cut short is taken over after
// this, before the next tick (15 minutes) and long after any could still run
export const PART = { items: 8, people: 16, asks: 12, shouts: 8, tries: 3, busyMs: 10 * 60000 };

const PREFIX = "release_work:", NOTES = "release_notes:";
const parsed = r => ({ key: r.key, raw: r.value, v: r.key.slice(PREFIX.length), s: JSON.parse(r.value) });
const insert = "INSERT INTO settings (key, value)";

// The versions a bug's form offers: the newest final, and the newest rc when it is newer
function newest(rels) {
  const by = rels.slice().sort((a, b) => cmp(a.tag, b.tag)), fin = by.filter(x => !x.pre).at(-1), rc = by.filter(x => x.pre).at(-1);
  return [fin, rc && (!fin || cmp(rc.tag, fin.tag) > 0) ? rc : null].filter(Boolean).map(x => label(x.tag)).join(",");
}

// GitHub sends "published" and also "prereleased" or "released" for one
// release; only "published" counts (src/github.js). One transaction, and
// nothing is asked of GitHub. The same release again changes nothing, but for
// one that ended with items that a person had to look at: those are tried again.
// seen: the statement that keeps the delivery's number, in the same transaction,
// so a request that is cut short is never one that was seen.
export async function writeDown(env, rel, seen) {
  if (!rel || rel.draft || !COUNTS.test(rel.tag_name)) return;
  const db = env.DB, tag = rel.tag_name, v = label(tag), pre = !!rel.prerelease, at = Date.parse(rel.published_at || "") || now();
  const known = (await versions(env)).map(x => ({ tag: "v" + x, pre: x.includes("-rc.") })).filter(x => COUNTS.test(x.tag));
  const t = now(), row = { tag, pre, at, since: t, went: t, step: "start", todo: [], n: 0, total: 0, stuck: [], tries: 0, busy: 0 };
  await db.batch([
    db.prepare(`${insert} VALUES ('versions', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value`).bind(newest([...known, { tag, pre }])),
    // The notes first: only for a release that is new here
    ...(pre ? [db.prepare(`${insert} SELECT ?1, ?2 WHERE NOT EXISTS (SELECT 1 FROM settings WHERE key = ?3) ON CONFLICT(key) DO NOTHING`).bind(NOTES + v, testsPart(rel.body), PREFIX + v)] : []),
    db.prepare(`${insert} VALUES (?, ?) ON CONFLICT(key) DO NOTHING`).bind(PREFIX + v, JSON.stringify(row)),
    seen,
  ]);
  const w = parsed(await db.prepare("SELECT key, value FROM settings WHERE key = ?").bind(PREFIX + v).first());
  if (w.s.step === "done" && w.s.stuck.length) await put(env, w, { since: t, step: "items", todo: first(w.s.stuck), stuck: [], tries: 0 }).catch(lost);
}

// Each of todo is [who, how many tries began]
const first = list => list.map(x => [x, 0]);
const LOST = new Error("another tick does this release");
const lost = e => { if (e !== LOST) throw e; };
// went: when it last got further, which is not when it last tried (the alarm "parts" in src/control-room.js)
const FURTHER = ["step", "n"];
async function put(env, w, change) {
  const s = { ...w.s, ...change, ...(FURTHER.some(k => k in change) ? { went: now() } : {}) }, raw = JSON.stringify(s);
  const r = await env.DB.prepare("UPDATE settings SET value = ? WHERE key = ? AND value = ?").bind(raw, w.key, w.raw).run();
  if (!r.meta.changes) throw LOST;
  Object.assign(w, { raw, s });
}

// Every release's row, the oldest release first
// and the time since when a person stopped the parts (README.md, "A release, in parts")
const STOP = "release_stopped", RANGE = `(key >= '${PREFIX}' AND key < '${PREFIX.slice(0, -1)};') OR key = '${STOP}'`;
const inOrder = rows => rows.filter(r => r.key !== STOP).map(parsed).sort((a, b) => a.s.at - b.s.at || cmp(a.s.tag, b.s.tag));
// Its letters are still to be made, so what moves for it is told with it (advance in src/github.js)
export async function isMoving(env, v) {
  const r = await env.DB.prepare("SELECT value FROM settings WHERE key = ?").bind(PREFIX + v).first();
  return !!r && ["start", "items", "close"].includes(JSON.parse(r.value).step);
}

// One part of the oldest release that is not done. True when there was one
export async function releasePart(env0, t = now()) {
  const rows = (await env0.DB.prepare(`SELECT key, value FROM settings WHERE ${RANGE}`).all()).results;
  if (stoppedSince(rows) != null) return false;
  const w = inOrder(rows).find(x => x.s.step !== "done");
  if (!w || (w.s.busy && t - w.s.busy < PART.busyMs)) return false;
  // Its own count of the requests to other services (outside in src/http.js)
  const env = { ...env0, asked: { n: 0 } };
  try {
    await put(env, w, { busy: t });
    if (w.s.step === "start") await start(env, w);
    await { items, close, letters }[w.s.step](env, w);
    await put(env, w, { busy: 0 });
    // Bones on the Pack and on items, and an open Control Room
    await pagesChanged(env, { adds: true });
    await markChanged(env, false);
  } catch (e) { lost(e); }
  return true;
}

// The items it can move: every "Fixes" pull request merged, not yet as far as this release takes them
async function start(env, w) {
  if (w.s.pre) {
    const notes = await env.DB.prepare("SELECT value FROM settings WHERE key = ?").bind(NOTES + w.v).first();
    await createRun(env, w.v, notes ? notes.value : "");
  }
  const ids = (await env.DB.prepare(`SELECT r.id FROM requests r WHERE r.area = 'firmware' AND r.status IN ('accepted', 'progress'${w.s.pre ? "" : ", 'ready'"})
    AND EXISTS (SELECT 1 FROM prs p WHERE p.request_id = r.id AND p.rel = 'fixes' AND p.state = 'merged')
    AND NOT EXISTS (SELECT 1 FROM prs p WHERE p.request_id = r.id AND p.rel = 'fixes' AND p.state != 'closed' AND (p.state != 'merged' OR p.merge_sha IS NULL)) ORDER BY r.id`).all()).results.map(r => r.id);
  await put(env, w, { step: "items", todo: first(ids), total: ids.length });
  await env.DB.prepare("DELETE FROM settings WHERE key = ?").bind(NOTES + w.v).run();
}

async function items(env, w) {
  const { tag, pre, at } = w.s, cache = {}, failed = new Set();
  for (let i = 0; w.s.todo.length && i < PART.items && env.asked.n < PART.asks; i++) {
    const [[id, tries], ...rest] = w.s.todo;
    // Only those that failed in this tick are left: the next one tries them
    if (failed.has(id)) break;
    if (tries >= PART.tries) { await put(env, w, { todo: rest, stuck: [...w.s.stuck, id] }); continue; }
    await put(env, w, { todo: [[id, tries + 1], ...rest] });
    try { await advance(env, null, id, [{ tag, pre, at }], cache, w.v); } catch (e) {
      // The whole day's limit is no fault of this item
      if (dbRefused(e)) throw e;
      console.error("release", w.v, "item", id, e.message);
      failed.add(id);
      const last = tries + 1 >= PART.tries;
      await put(env, w, last ? { todo: rest, stuck: [...w.s.stuck, id] } : { todo: [...rest, [id, tries + 1]] });
      continue;
    }
    await put(env, w, { todo: rest, n: w.s.n + 1 });
  }
  if (!w.s.todo.length) await put(env, w, { step: "close" });
}

// The season's end can be done again, by its version
async function close(env, w) {
  const db = env.DB, again = w.s.tries > 0;
  await put(env, w, { tries: w.s.tries + 1 });
  if (!w.s.pre) {
    await endSeason(env, null, w.v, { again });
    await deliverShouts(env, PART.shouts);
  }
  // Those who wrote on Discord and have no account here: of the items that moved in this work
  const origins = (await db.prepare(`SELECT DISTINCT origin_id FROM requests WHERE status = ?1 AND step_at >= ?2 AND ${COLUMN(w)} = ?3 AND person_id IS NULL AND origin_provider = 'discord'`)
    .bind(w.s.pre ? "ready" : "released", w.s.since, w.v).all()).results.map(r => String(r.origin_id));
  await put(env, w, { step: "letters", todo: first([...await heldPeople(db, w.v), ...origins]), tries: 0 });
}
const COLUMN = w => (w.s.pre ? "ready_in" : "released_in");

// A number is a person here; a text is a Discord account with none
async function letters(env, w) {
  for (let i = 0; w.s.todo.length && i < PART.people && env.asked.n < PART.asks; i++) {
    const [[to, tries], ...rest] = w.s.todo;
    if (typeof to === "string") {
      const mine = (await env.DB.prepare(`SELECT id, title, lang, status FROM requests WHERE status = ?1 AND step_at >= ?2 AND ${COLUMN(w)} = ?3 AND person_id IS NULL AND origin_provider = 'discord' AND origin_id = ?4 ORDER BY id`)
        .bind(w.s.pre ? "ready" : "released", w.s.since, w.v, to).all()).results;
      // Nothing marks this message, so it is taken off right before it goes: never twice
      await put(env, w, { todo: rest, step: "letters" });
      if (mine.length) await tellOrigin(env, to, w.v, mine).catch(e => { if (dbRefused(e)) throw e; console.error("release", w.v, "message", e.message); });
      continue;
    }
    if (tries < PART.tries) {
      await put(env, w, { todo: [[to, tries + 1], ...rest] });
      await tellRelease(env, to, w.v);
    }
    await put(env, w, { todo: rest, step: "letters" });
  }
  if (w.s.todo.length) return;
  // One whose line was written as the letters began
  const late = await heldPeople(env.DB, w.v);
  await put(env, w, late.length ? { todo: first(late) } : { step: "done" });
}

// ---- what the Control Room says of it (src/control-room.js): the release in
// work, or the newest one that ended with items for a person; else null. rows:
// the settings' rows, which its snapshot reads with others
export const releaseRows = RANGE;
export const isReleaseRow = r => r.key.startsWith(PREFIX) || r.key === STOP;
// Since when a person holds the parts, 0 for a value that is no time, null when nobody does
export const stoppedSince = rows => { const r = rows.find(x => x.key === STOP); return r ? Number(r.value) || 0 : null; };
export function releaseNow(rows) {
  const all = inOrder(rows), w = all.find(x => x.s.step !== "done") || all.filter(x => x.s.stuck.length).at(-1);
  if (!w) return null;
  const { step, n, total, stuck, todo, tries, pre, went } = w.s;
  return { v: w.v, pre, step, went, done: n, total, stuck, people: step === "letters" ? todo.length : 0, failed: step === "close" && tries >= PART.tries ? tries : 0 };
}
