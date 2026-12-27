// GitHub's webhook: PRs link to requests ("Fixes zyperos.com/board/12" or
// "Part of ..."), a merge moves them, and a release that has the merge marks
// them Ready to test (an rc) or Released (a final). Nobody types a status.
// The request writes a release down; its items move on the timer (src/release.js).
import { onPrMerged, onShipped, authorsShipped } from "./bones.js";
import { json, outside } from "./http.js";
import { now, viaTool, putSetting, getSetting, dbRefused } from "./db.js";
import { touch } from "./claims.js";
import { tellMoved, moveNotice, releaseSays } from "./notify.js";
import { COUNTS, cmp, label, writeDown, isMoving } from "./release.js";
import { en } from "./i18n.js";
import { parseLinks } from "./pr-links.js";
import { RELEASE_IMAGES } from "./gen/devices.js";

async function verify(req, env, body) {
  if (!env.GITHUB_WEBHOOK_SECRET) return false;
  const sig = req.headers.get("X-Hub-Signature-256") || "";
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(env.GITHUB_WEBHOOK_SECRET || ""), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const want = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  if (sig.length !== want.length) return false;
  let d = 0;
  for (let i = 0; i < want.length; i++) d |= want.charCodeAt(i) ^ sig.charCodeAt(i);
  return d === 0;
}

const gh = (env, path, init = {}) => outside(env, `https://api.github.com/repos/${env.REPO || "tarikbc/ZyperOS"}${path}`,
  { headers: { Authorization: "Bearer " + env.GITHUB_TOKEN, Accept: "application/vnd.github+json", "User-Agent": "zyper-board" }, ...init });

// A slow GitHub must not hold the timer
const inTime = env => AbortSignal.timeout(Number(env.GITHUB_TIMEOUT_MS) || 5000);
// A GET for the timer's numbers: its JSON, or null for no answer
async function timedGet(env, path) {
  try {
    const r = await gh(env, path, { signal: inTime(env) });
    return r.status === 204 ? [] : r.ok ? await r.json() : null;
  } catch { return null; }
}

// The repository's stars and contributors (people, not bots), for the
// README's numbers (src/readme.js); null for what GitHub did not answer
export async function repoCounts(env) {
  if (!env.GITHUB_TOKEN) return { stars: null, contributors: null };
  const get = path => timedGet(env, path);
  const repo = await get("");
  const stars = repo && Number.isInteger(repo.stargazers_count) ? repo.stargazers_count : null;
  let contributors = 0;
  // 100 a page, 1,000 at most
  for (let page = 1; page <= 10; page++) {
    const list = await get(`/contributors?per_page=100&page=${page}`);
    if (!Array.isArray(list)) { contributors = null; break; }
    contributors += list.filter(u => u && u.type === "User").length;
    if (list.length < 100) break;
  }
  return { stars, contributors };
}

// The cards written, for the README's and the site's numbers: the downloads
// of every release's card images, ZyperOS-v<version>-<id>.img.xz for each
// device a release carries (config/devices), a test card's release
// (tools/test-card.sh, tagged test/v<version>) left out, since its few
// testers download each card of a series again. GitHub's own total counts
// every file (each handheld's System Update check, the installers, packs,
// sources and sums), so it says far more. ZyperOS Installer downloads these
// same images, so this counts every card written either way. null when
// GitHub did not answer every page: a part of the count is no count.
export async function cardImageDownloads(env, ids = RELEASE_IMAGES) {
  if (!env.GITHUB_TOKEN || !ids.length) return null;
  const image = new RegExp(`^ZyperOS-v.*-(?:${ids.join("|")})\\.img\\.xz$`);
  let n = 0;
  // 100 a page, 2,000 releases at most
  for (let page = 1; page <= 20; page++) {
    const list = await timedGet(env, `/releases?per_page=100&page=${page}`);
    if (!Array.isArray(list)) return null;
    for (const release of list) {
      if (String(release.tag_name).startsWith("test/")) continue;
      for (const a of release.assets || []) if (image.test(a.name) && Number.isInteger(a.download_count)) n += a.download_count;
    }
    if (list.length < 100) return n;
  }
  return null;
}

async function countedReleases(env) {
  const r = await gh(env, "/releases?per_page=50");
  if (!r.ok) throw new Error("GitHub releases: " + r.status);
  return (await r.json()).filter(x => !x.draft && COUNTS.test(x.tag_name))
    .map(x => ({ tag: x.tag_name, pre: !!x.prerelease, at: Date.parse(x.published_at || 0) || 0 })).sort((a, b) => cmp(a.tag, b.tag));
}

// One word of the answer counts here, and the whole of it has up to 250 commits
// and the text of 300 changed files. GitHub gives the files on the first page
// only, so the second one, of one commit, is the smallest answer with the word
async function contains(env, sha, tag, cache) {
  const k = sha + "@" + tag;
  if (!(k in cache)) {
    const r = await gh(env, `/compare/${sha}...${encodeURIComponent(tag)}?per_page=1&page=2`, { signal: inTime(env) });
    if (!r.ok && r.status !== 404) throw new Error("GitHub compare: " + r.status);
    cache[k] = r.ok && ["ahead", "identical"].includes((await r.json()).status);
  }
  return cache[k];
}

// The merged "Fixes" PRs of a request and when the last one merged, or null
// while any is not merged. One that was closed is no link any more (onPull)
async function fixes(db, id) {
  const rows = (await db.prepare("SELECT state, merge_sha, merged_at FROM prs WHERE request_id = ? AND rel = 'fixes' AND state != 'closed'").bind(id).all()).results;
  if (!rows.length || rows.some(x => x.state !== "merged" || !x.merge_sha)) return null;
  return { shas: rows.map(x => x.merge_sha), mergedAt: Math.max(...rows.map(x => x.merged_at || 0)) };
}

// Move a request only from where it is expected to be, so two deliveries at
// once cannot both move it (and tell people twice). The move, its line in the
// history and what its followers read of it (notice: { text, v }) are one
// transaction: all of them, or none. The move is the last statement, since the
// others ask if it is still to come
async function moveIf(db, id, status, from, eventText, extra, notice) {
  const keys = Object.keys(extra), t = now(), marks = from.map(() => "?").join(",");
  const out = await db.batch([
    db.prepare(`INSERT INTO events (request_id, text, person_id, created_at, step, via) SELECT id, ?, NULL, ?, ?, ? FROM requests WHERE id = ? AND status IN (${marks})`).bind(eventText, t, status, viaTool(), id, ...from),
    moveNotice(db, id, notice, from, t),
    db.prepare(`UPDATE requests SET status = ?, updated_at = ?${keys.map(k => `, ${k} = ?`).join("")} WHERE id = ? AND status IN (${marks}) RETURNING id`).bind(status, t, ...keys.map(k => extra[k]), id, ...from),
  ]);
  return out.at(-1).results.length > 0;
}

// Move a firmware request on to the first rc and the first final, among
// `rels`, that have all its fixes. Releases made before the last fix merged
// cannot have it, so GitHub is not asked about them. While that release's items
// still move (src/release.js), its people hear of all of them in one message.
// work: the version whose work this is, which may have been cut short in this
// item: then it is moved, and what comes after the move is done again. since:
// the same for GitHub's request (webhook), and when it first came
export async function advance(env, ctx, id, rels, cache, work = null, since = 0) {
  const db = env.DB;
  const r = await db.prepare("SELECT id, status, area, ready_in, released_in, step_at FROM requests WHERE id = ?").bind(id).first();
  if (work && r && r.status === "released" && r.released_in === work) return onShipped(env, ctx, id, work, { again: true });
  if (r && r.area === "firmware" && cutShort(r, since)) {
    const v = r.status === "released" ? r.released_in : r.ready_in;
    if (!(await isMoving(env, v))) await tellMoved(env, ctx, id, null, false);
    if (r.status === "released") await onShipped(env, ctx, id, v, { again: true });
    return;
  }
  if (!r || r.area !== "firmware" || !["accepted", "progress", "ready"].includes(r.status)) return;
  const f = await fixes(db, id);
  if (!f) return;
  let rc = null, fin = null;
  for (const x of rels) {
    if ((x.pre ? rc : fin) || (f.mergedAt && x.at && x.at < f.mergedAt)) continue;
    let all = true;
    for (const s of f.shas) if (!(await contains(env, s, x.tag, cache))) { all = false; break; }
    if (all) { if (x.pre) rc = x.tag; else fin = x.tag; }
  }
  if (!fin && !rc) return;
  const v = label(fin || rc), text = releaseSays(v, !fin), held = work || await isMoving(env, v), notice = { text, v: held ? v : null };
  const moved = fin ? await moveIf(db, id, "released", ["accepted", "progress", "ready"], en("Released in {v}", { v }), { released_in: v, ready_in: r.ready_in || (rc && cmp(rc, fin) < 0 ? label(rc) : null) }, notice)
    : await moveIf(db, id, "ready", ["accepted", "progress"], en("Ready to test in {v}", { v }), { ready_in: v }, notice);
  if (!moved) return;
  if (!held) await tellMoved(env, ctx, id, text, true);
  if (fin) await onShipped(env, ctx, id, v);
}

// A request that came first at since and was cut short moved it
const cutShort = (r, since) => since > 0 && ["ready", "released"].includes(r.status) && r.step_at >= since;

// After a Fixes PR merges or closes, or a request's area changes: a site or
// Discord request is live at once; a firmware one waits for the release that
// has it
export async function settle(env, ctx, id, state = { rels: null, cache: {} }) {
  const db = env.DB;
  if (!(await fixes(db, id))) return;
  const r = await db.prepare("SELECT area, status, step_at FROM requests WHERE id = ?").bind(id).first();
  if (r.area !== "firmware") {
    const text = LIVE(), moved = await moveIf(db, id, "released", ["accepted", "progress"], en("Released"), {}, { text });
    if (!moved && !cutShort(r, state.since)) return;
    await tellMoved(env, ctx, id, text, moved);
    await onShipped(env, ctx, id, null, { again: !moved });
    return;
  }
  state.rels = state.rels || await countedReleases(env);
  await advance(env, ctx, id, state.rels, state.cache, null, state.since);
}

// GitHub's events of one pull request can come out of order, two at once, or
// days late (Redeliver). settings["pull:<number>"] keeps the time of the newest
// one taken, at: GitHub's own updated_at of the pull request, in milliseconds.
// - A merge is the end: its time is after every other, so nothing opens it again,
//   and an event that comes after it links nothing, moves nothing and tells nobody.
//   The merge has the newest text, so a link that an older text has and it has not
//   is one that somebody took out.
// - updated_at has whole seconds. In one second a close goes before what is open,
//   and a reopen before the close, since a reopen always follows one. Of two that
//   are the same in this too, the last to come counts.
// The rule is in each statement (isNewest), never in a read before it, so what
// another event wrote meanwhile holds. sha and merged: the merge's own, for a
// link that comes after it. closed: 1 for a close without a merge, for the same (linkPr)
const MERGE_END = 9e15;
const timeOf = (p, action) => (p.merged ? MERGE_END : (Date.parse(p.updated_at || "") || now()) + (p.state === "closed" ? 1 : action === "reopened" ? 2 : 0));
const isNewest = (n, at) => `EXISTS (SELECT 1 FROM settings WHERE key = 'pull:${n}' AND json_extract(value, '$.at') = ${at})`;
// A merge from before these times were kept is known by its rows
const takeTime = (db, n, at, sha, merged, closed = 0) => db.prepare(`INSERT INTO settings (key, value) SELECT 'pull:${n}', json_object('at', ${at}, 'sha', ?1, 'merged', ?2, 'closed', ${closed ? 1 : 0})
  WHERE ${at === MERGE_END ? "1" : `NOT EXISTS (SELECT 1 FROM prs WHERE number = ${n} AND state = 'merged') AND NOT EXISTS (SELECT 1 FROM unlinked_prs WHERE number = ${n} AND state = 'merged')`}
  ON CONFLICT(key) DO UPDATE SET value = excluded.value WHERE json_extract(value, '$.at') < json_extract(excluded.value, '$.at')`).bind(sha, merged);

// Steps that do not stop each other: one that always fails leaves only itself
// undone. end() then says so, and the event stays begun (webhook)
function steps() {
  const failed = [];
  return { async go(f) { try { return await f(); } catch (e) { if (dbRefused(e)) throw e; console.error("github webhook", e && e.message || e); failed.push(e); } }, end() { if (failed.length) throw failed[0]; } };
}

// Each step can be done again, by the same request that was cut short (since:
// when it first came, else 0; webhook): the links and their lines in the
// history are one transaction, a move and its followers' lines are another,
// and bones and toys have a key of their own. True when it was the newest event
async function onPull(env, ctx, p, action, since = 0) {
  const db = env.DB, n = Number(p.number), state = { rels: null, cache: {}, since }, each = steps();
  // A merged PR's links are what they were at the merge: a later edit moves nothing
  if (p.merged && action !== "closed") return false;
  const at = timeOf(p, action), NEWEST = isNewest(n, at), t = now(), line = "INSERT INTO events (request_id, text, person_id, created_at, step, via)";
  // Closed without a merge: it no longer links anything, and stops holding its requests back
  if (p.state === "closed" && !p.merged) {
    // Its links are marked first and go last, so one cut short still knows its items
    const out = await db.batch([
      takeTime(db, n, at, null, null, true),
      db.prepare(`${line} SELECT r.id, ?, NULL, ?, r.status, ? FROM prs p JOIN requests r ON r.id = p.request_id WHERE p.number = ? AND p.state != 'closed' AND ${NEWEST}`).bind(en("Pull request #{n} was closed", { n }), t, viaTool(), n),
      db.prepare(`UPDATE prs SET state = 'closed' WHERE number = ? AND state != 'closed' AND ${NEWEST}`).bind(n),
      db.prepare(`DELETE FROM unlinked_prs WHERE number = ? AND ${NEWEST}`).bind(n),
      db.prepare(`SELECT request_id FROM prs WHERE number = ? AND state = 'closed' AND ${NEWEST}`).bind(n),
      db.prepare(`SELECT ${NEWEST} AS yes`),
    ]);
    if (!out.at(-1).results[0].yes) return false;
    const had = out.at(-2).results;
    for (const h of had) await each.go(() => settle(env, ctx, h.request_id, state));
    each.end();
    if (had.length) await db.prepare(`DELETE FROM prs WHERE number = ? AND state = 'closed' AND ${NEWEST}`).bind(n).run();
    return true;
  }
  const links = parseLinks(p.body);
  const pstate = p.merged ? "merged" : p.draft ? "draft" : "open";
  const known = (await db.prepare(`SELECT id FROM requests WHERE id IN (${links.map(() => "?").join(",") || "NULL"}) AND status NOT IN ('hidden', 'draft')`).bind(...links.map(l => l.n)).all()).results.map(x => x.id);
  const said = links.filter((l, i) => known.includes(l.n) && !links.some((x, j) => j > i && x.n === l.n)), ids = said.map(l => l.n), marks = ids.map(() => "?").join(",");
  const mergedAt = p.merged ? (Date.parse(p.merged_at || "") || t) : null;
  const sha = p.merged ? p.merge_commit_sha : null;
  // A line in an item's history, while there is no such pull request on it yet
  // and not when a maintainer took this one out of it (takenOut)
  const stays = id => `(EXISTS (SELECT 1 FROM prs WHERE number = ${n} AND request_id = ${id}) OR NOT ${takenOut(n, id)})`;
  const lineOnce = (id, text, merged) => db.prepare(`${line} SELECT id, ?, NULL, ?, status, ? FROM requests
    WHERE id = ? AND NOT EXISTS (SELECT 1 FROM prs WHERE number = ? AND request_id = requests.id${merged ? " AND state = 'merged'" : ""}) AND ${stays("requests.id")} AND ${NEWEST}`).bind(text, t, viaTool(), id, n);
  // GitHub tells of each push, label and word: a row that says the same already
  // is not written, since a write makes every kept page and the line old. The
  // links a maintainer made in the review queue (manual) hold whatever the description says
  const out = await db.batch([
    takeTime(db, n, at, sha, mergedAt),
    db.prepare(`DELETE FROM prs WHERE number = ? AND manual = 0${ids.length ? ` AND request_id NOT IN (${marks})` : ""} AND ${NEWEST}`).bind(n, ...ids),
    // A new link is a line in the item's history, and so is the merge
    ...said.map(l => lineOnce(l.n, l.rel === "fixes" ? en("Pull request #{n} fixes it", { n }) : en("Pull request #{n} is part of it", { n }), false)),
    ...(p.merged ? [...said.map(l => lineOnce(l.n, en("#{n} merged", { n }), true)),
      db.prepare(`${line} SELECT r.id, ?, NULL, ?, r.status, ? FROM prs p JOIN requests r ON r.id = p.request_id WHERE p.number = ? AND p.manual = 1 AND p.state != 'merged'${ids.length ? ` AND r.id NOT IN (${marks})` : ""} AND ${NEWEST}`).bind(en("#{n} merged", { n }), t, viaTool(), n, ...ids)] : []),
    ...said.map(l => db.prepare(`INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at) SELECT ?, ?, ?, ?, ?, ? WHERE ${NEWEST} AND ${stays(l.n)}
      ON CONFLICT(number, request_id) DO UPDATE SET rel = excluded.rel, state = excluded.state, merge_sha = excluded.merge_sha, merged_at = excluded.merged_at
      WHERE rel IS NOT excluded.rel OR state IS NOT excluded.state OR merge_sha IS NOT excluded.merge_sha OR merged_at IS NOT excluded.merged_at`)
      .bind(n, l.n, l.rel, pstate, sha, mergedAt)),
    db.prepare(`UPDATE prs SET state = ?, merge_sha = ?, merged_at = ? WHERE number = ? AND manual = 1 AND (state IS NOT ? OR merge_sha IS NOT ? OR merged_at IS NOT ?) AND ${NEWEST}`).bind(pstate, sha, mergedAt, n, pstate, sha, mergedAt),
    ...keepUnlinked(db, p, pstate, sha, mergedAt, NEWEST),
    db.prepare(`SELECT request_id AS n, rel FROM prs WHERE number = ? AND ${NEWEST}`).bind(n),
    db.prepare(`SELECT ${NEWEST} AS yes`),
  ]);
  if (!out.at(-1).results[0].yes) return false;
  const mine = out.at(-2).results;
  // A PR is activity on a claim only when its author is on that claim
  const author = p.user && await db.prepare("SELECT person_id FROM identities WHERE provider = 'github' AND provider_id = ?").bind(String(p.user.id)).first();
  if (author) for (const l of mine) await each.go(() => touch(db, l.n, author.person_id));
  if (p.merged) {
    // The author's bones first: what an item pays at its move is found by them
    if (author && mine.some(l => l.rel === "fixes")) await each.go(() => onPrMerged(env, ctx, author.person_id, n));
    for (const l of mine) if (l.rel === "fixes") await each.go(() => settle(env, ctx, l.n, state));
  }
  each.end();
  return true;
}

// A PR from outside (not the repo's owner, members or collaborators, not a
// bot) with no Board item waits in the review queue; once linked it leaves.
// Its statements, after those of its links
const INSIDE = ["OWNER", "MEMBER", "COLLABORATOR"];
const isOutside = (bot, association) => !bot && !INSIDE.includes(association);
const fromOutside = p => !!p.user && isOutside(p.user.type === "Bot", p.author_association);
function keepUnlinked(db, p, state, sha, mergedAt, NEWEST) {
  const outside = fromOutside(p), linked = "EXISTS (SELECT 1 FROM prs WHERE number = ?1)";
  return [db.prepare(`DELETE FROM unlinked_prs WHERE number = ?1${outside ? ` AND ${linked}` : ""} AND ${NEWEST}`).bind(p.number),
    ...(outside ? [db.prepare(`INSERT INTO unlinked_prs (number, title, url, author_id, author_login, state, merge_sha, merged_at, created_at) SELECT ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9 WHERE NOT ${linked} AND ${NEWEST}
      ON CONFLICT(number) DO UPDATE SET title = excluded.title, state = excluded.state, merge_sha = excluded.merge_sha, merged_at = excluded.merged_at`)
      .bind(p.number, String(p.title || "").slice(0, 200), String(p.html_url || ""), String(p.user.id), String(p.user.login || "").slice(0, 60), state, sha, mergedAt, now())] : [])];
}

// ---- a maintainer's own link, from the review queue or from an item's page. It
// counts as a link in the description would: the author's claim activity,
// and for a merged PR the event, the author's bones and the item's move
const SAID = { fixes: n => en("Pull request #{n} fixes it", { n }), part: n => en("Pull request #{n} is part of it", { n }) };
const UNLINKED = n => en("Pull request #{n} is no longer linked", { n });
// How the queue's link was written in the history before: these lines are still read
const WAS_LINKED = n => en("#{n} linked", { n });
const LIVE = () => en("Released: it is live now.");
// A maintainer took this pull request out of the item: the newest line about their
// link says so. It holds against whatever the pull request's text says and whenever
// its events come, until a maintainer links it again. id: a number, or a column's name
const takenOut = (n, id) => { const says = [UNLINKED(n), SAID.fixes(n), SAID.part(n), WAS_LINKED(n)].map(x => `'${x.replaceAll("'", "''")}'`);
  return `COALESCE((SELECT e.text = ${says[0]} FROM events e WHERE e.request_id = ${id} AND e.text IN (${says}) ORDER BY e.created_at DESC, e.id DESC LIMIT 1), 0)`; };
// A line of this pull request in the item's history, once since it was last unlinked, while the link is there
const sayOnce = (db, id, n, text, linked) => db.prepare(`INSERT INTO events (request_id, text, person_id, created_at, step, via) SELECT r.id, ?1, NULL, ?2, r.status, ?3 FROM requests r WHERE r.id = ?4
  AND NOT EXISTS (SELECT 1 FROM events e WHERE e.request_id = r.id AND e.text = ?1 AND e.id > COALESCE((SELECT MAX(x.id) FROM events x WHERE x.request_id = r.id AND x.text = ?5), 0)) AND ${linked}`).bind(text, now(), viaTool(), id, UNLINKED(n));

// One pull request of our repository as GitHub has it, in the form of a row of
// unlinked_prs: null for no answer, { none } when there is none, { closed } for
// one that was closed without a merge
export async function askPull(env, n) {
  if (!env.GITHUB_TOKEN) return null;
  try {
    const r = await gh(env, `/pulls/${n}`, { signal: inTime(env) });
    if (r.status === 404) return { none: true };
    const p = r.ok ? await r.json() : null;
    if (!p || p.number !== n || !p.user) return null;
    if (p.state === "closed" && !p.merged) return { closed: true };
    return { number: n, state: p.merged ? "merged" : p.draft ? "draft" : "open", merge_sha: p.merged ? p.merge_commit_sha : null, merged_at: p.merged ? Date.parse(p.merged_at || "") || now() : null, author_id: String(p.user.id), at: timeOf(p) };
  } catch (e) { console.error("GitHub pull request", n, e && e.message || e); return null; }
}

// u: the pull request, as in unlinked_prs. Done again it does only what is
// missing, so a request that was cut short is finished by the same link: the
// link and its lines are one transaction, and what follows has keys of its own.
// What the Board knows of the pull request holds against u, in the statement: a
// merge that GitHub told of after u was read makes the link a merged one, and a
// close that is not older than u (u.at, 0 when nobody knows) refuses it. A merge
// that u brings is kept as GitHub's event would keep it, so no older event opens it.
// { already } when nothing of the link was new; { closed }; { own } with the word
// of the pull request's own text, which a link here does not change
export async function linkPr(env, ctx, u, id, rel) {
  const db = env.DB, n = Number(u.number);
  const had = await db.prepare("SELECT rel, manual FROM prs WHERE number = ? AND request_id = ?").bind(n, id).first();
  if (had && !had.manual && had.rel !== rel) return { own: had.rel };
  const linked = state => `EXISTS (SELECT 1 FROM prs WHERE number = ${n} AND request_id = ${Number(id)} AND state ${state ? `= '${state}'` : "!= 'closed'"})`;
  const merge = (key, column) => `COALESCE((SELECT json_extract(value, '$.${key}') FROM settings WHERE key = 'pull:${n}' AND json_extract(value, '$.at') = ${MERGE_END}),
    (SELECT ${column} FROM unlinked_prs WHERE number = ${n} AND state = 'merged'), (SELECT ${column} FROM prs WHERE number = ${n} AND state = 'merged' LIMIT 1))`;
  const out = await db.batch([
    ...(u.state === "merged" ? [takeTime(db, n, MERGE_END, u.merge_sha, u.merged_at)] : []),
    db.prepare(`INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at, manual)
      SELECT ${n}, ?1, ?2, CASE WHEN k.sha IS NULL THEN ?3 ELSE 'merged' END, k.sha, CASE WHEN k.sha IS NULL THEN NULL ELSE k.at END, 1 FROM (SELECT ${merge("sha", "merge_sha")} AS sha, ${merge("merged", "merged_at")} AS at) k
      WHERE k.sha IS NOT NULL OR NOT EXISTS (SELECT 1 FROM settings WHERE key = 'pull:${n}' AND json_extract(value, '$.closed') = 1 AND json_extract(value, '$.at') >= ${Number(u.at) || 0})
      ON CONFLICT(number, request_id) DO UPDATE SET rel = excluded.rel, state = excluded.state, merge_sha = excluded.merge_sha, merged_at = excluded.merged_at
      WHERE (manual = 1 OR rel IS excluded.rel) AND (rel IS NOT excluded.rel OR state IS NOT excluded.state OR merge_sha IS NOT excluded.merge_sha)`).bind(id, rel, u.state),
    sayOnce(db, id, n, SAID[rel](n), linked()),
    sayOnce(db, id, n, en("#{n} merged", { n }), linked("merged")),
    db.prepare(`DELETE FROM unlinked_prs WHERE number = ${n} AND ${linked()}`),
    db.prepare(`SELECT state FROM prs WHERE number = ${n} AND request_id = ?`).bind(id),
  ]);
  const [row] = out.at(-1).results;
  if (!row || row.state === "closed") return { closed: true };
  const merged = row.state === "merged", already = !!had && out.slice(-5, -1).every(r => !r.meta.changes);
  const author = await db.prepare("SELECT person_id FROM identities WHERE provider = 'github' AND provider_id = ?").bind(u.author_id).first();
  if (author) await touch(db, id, author.person_id);
  if (!merged || rel !== "fixes") return { already };
  if (author) await onPrMerged(env, ctx, author.person_id, n);
  await settle(env, ctx, id, { rels: null, cache: {} });
  if (had) await finishMove(env, ctx, id, n);
  return { already };
}

// The step the item came to by this link: not one that is older than the link's line
const movedBy = (db, id, n) => db.prepare(`SELECT status, step_at, ready_in, released_in FROM requests WHERE id = ?1 AND status IN ('ready', 'released')
  AND step_at >= COALESCE((SELECT MAX(created_at) FROM events WHERE request_id = ?1 AND text IN (?2, ?3)), 0)`).bind(id, SAID.fixes(n), WAS_LINKED(n)).first();

// What comes after a move, when the link that made it was cut short in the last
// day: the followers' lines were written with the move, so they only have to go,
// and the bones that are missing. A reporter with no account is not written to
// again, since nothing says if they were. The bones of this one's author have no such
// end: each is one row, so a link made again pays what is missing and never twice
async function finishMove(env, ctx, id, n) {
  const r = await movedBy(env.DB, id, n);
  if (r && r.status === "released") await authorsShipped(env, ctx, id, n);
  if (!r || r.step_at < now() - 86400000) return;
  const v = r.status === "ready" ? r.ready_in : r.released_in;
  if (!(v && await isMoving(env, v))) await tellMoved(env, ctx, id, null, false);
  if (r.status === "released") await onShipped(env, ctx, id, v, { again: true });
}

// Take out a link that a maintainer made. { gone }, or why not: { none },
// { own } (the pull request's own text makes it), { moved } (it moved the item, to that step)
export async function unlinkPr(env, ctx, id, n) {
  const db = env.DB, l = await db.prepare("SELECT rel, state, manual FROM prs WHERE number = ? AND request_id = ?").bind(n, id).first();
  if (!l) return { none: true };
  if (!l.manual) return { own: true };
  const moved = l.rel === "fixes" && l.state === "merged" && await movedBy(db, id, n);
  if (moved) return { moved: moved.status };
  await db.batch([
    db.prepare("INSERT INTO events (request_id, text, person_id, created_at, step, via) SELECT r.id, ?, NULL, ?, r.status, ? FROM prs p JOIN requests r ON r.id = p.request_id WHERE p.number = ? AND p.request_id = ? AND p.manual = 1").bind(UNLINKED(n), now(), viaTool(), n, id),
    db.prepare("DELETE FROM prs WHERE number = ? AND request_id = ? AND manual = 1").bind(n, id),
  ]);
  // It may have been what held the item back, as a pull request that closes
  await settle(env, ctx, id);
  return { gone: true };
}

// What GitHub tells changes the Control Room: null when it does not, "read"
// for what only its read of GitHub shows (a check began or ended, and they
// come by the hundred), and "alarms" for what can light or end an alarm of
// its own: a pull request, a word on one, a release, main, a run to approve
const TALK = ["pull_request", "pull_request_review", "pull_request_review_comment", "release"];
function changes(ev, p) {
  if (TALK.includes(ev) || (ev === "issue_comment" && p.issue && p.issue.pull_request)) return "alarms";
  if (ev === "push") return p.repository && p.ref === `refs/heads/${p.repository.default_branch}` ? "alarms" : null;
  if (ev === "workflow_run") return p.workflow_run && p.workflow_run.conclusion === "action_required" ? "alarms" : "read";
  return ev === "check_suite" || ev === "check_run" ? "read" : null;
}
// When GitHub last told of a change, for the two answers that are kept: its
// own read (below) and the alarms (alarmsForReport in src/control-room.js)
export const CHANGED = "control_room_changed";
export const markChanged = (env, alarms, t = now()) => env.DB.prepare(`INSERT INTO settings (key, value) VALUES (?1, json_object('read', ?2, 'alarms', ?3))
  ON CONFLICT(key) DO UPDATE SET value = json_object('read', ?2, 'alarms', MAX(?3, COALESCE(json_extract(value, '$.alarms'), 0)))`).bind(CHANGED, t, alarms ? t : 0).run();

export async function webhook(req, env, ctx) {
  const body = await req.text();
  if (!(await verify(req, env, body))) return json({ error: "bad signature" }, 401);
  const id = req.headers.get("X-GitHub-Delivery") || "";
  const ev = req.headers.get("X-GitHub-Event"), seen = env.DB.prepare("INSERT OR IGNORE INTO webhook_deliveries (id, received_at) VALUES (?, ?)").bind(id, now());
  // A release's number is kept with its work, in one transaction (src/release.js),
  // and one told again is read again, since that changes nothing: Redeliver sends
  // the same number, and is how a person has the items tried again that did not move
  // A pull request's event is kept as begun, with its pull request and what it
  // was, before the work, and its number as seen only after all of it. One that
  // was cut short or failed is still begun, so the same one again does what is
  // missing (onPull), and the Control Room says it (unfinished). The others only mark a change
  try {
    const p = JSON.parse(body || "{}"), pull = ev === "pull_request" && p.pull_request, t = now();
    let since = 0, ended = [];
    if (pull) {
      const mark = `${BEGUN}${Number(pull.number)}:${String(p.action).replace(/[^a-z_]/g, "")}:${id}:${wouldGive(pull)}`;
      const got = (await env.DB.batch([
        env.DB.prepare("INSERT OR IGNORE INTO webhook_deliveries (id, received_at) SELECT ?1, ?2 WHERE NOT EXISTS (SELECT 1 FROM webhook_deliveries WHERE id = ?3 AND received_at > 0)").bind(mark, t, id),
        env.DB.prepare("SELECT (SELECT received_at FROM webhook_deliveries WHERE id = ?1) AS begun, EXISTS (SELECT 1 FROM webhook_deliveries WHERE id = ?2 AND received_at > 0) AS seen").bind(mark, id),
      ]))[1].results[0];
      if (got.seen) return json({ ok: true, seen: true });
      since = got.begun === t ? 0 : got.begun;
      const newest = await onPull(env, ctx, pull, p.action, since);
      ended = [env.DB.prepare("DELETE FROM webhook_deliveries WHERE id = ?").bind(mark)];
      // What this one was newer than has nothing left to do, but a merge stays: a close whose row says so (m), or does not say
      const older = `${BEGUN}${Number(pull.number)}:`;
      if (newest) ended.push(env.DB.prepare("DELETE FROM webhook_deliveries WHERE id >= ?1 AND id < ?2 AND received_at < ?3 AND (id NOT GLOB ?4 || '*' OR (id GLOB ?4 || '*:*' AND id NOT GLOB ?4 || '*:m*'))").bind(older, older.slice(0, -1) + ";", t, older + "closed:"));
    }
    if (ev === "release" && p.action === "published") await writeDown(env, p.release, seen);
    const says = changes(ev, p);
    if (says) await markChanged(env, says === "alarms");
    await env.DB.batch([...ended, env.DB.prepare("INSERT INTO webhook_deliveries (id, received_at) VALUES (?, ?) ON CONFLICT(id) DO UPDATE SET received_at = excluded.received_at WHERE received_at < 0").bind(id, now())]);
  } catch (e) {
    // The whole day's limit has an answer of its own (src/soft.js)
    if (dbRefused(e)) throw e;
    // Not done, and not kept as seen: GitHub's Redeliver brings it back.
    // The reason goes to the Worker's log, not into the answer.
    console.error("github webhook", ev, e && e.message || e);
    return json({ error: "Not done. Redeliver it from GitHub." }, 500);
  }
  return json({ ok: true });
}
// The events that were begun and never seen, for the Control Room: rows whose id is
// begun:<pull request>:<action>:<GitHub's number of the delivery>:<what it would give>
const BEGUN = "begun:";
export const begunRows = `SELECT id AS key, received_at AS value FROM webhook_deliveries WHERE id >= '${BEGUN}' AND id < '${BEGUN.slice(0, -1)};'`;
// GitHub sends an event again for this long. Later it is for a person's hand
export const RESEND_MS = 3 * 86400000;
// What an event would have given, from its own words: m, it is a merge; o, the pull
// request is from outside; u and a number, the author of a merge; then each item, f for
// Fixes and p for Part of
const wouldGive = p => `${p.merged ? "m" : ""}${fromOutside(p) ? "o" : ""}${p.merged && p.user ? "u" + Number(p.user.id) : ""}${[...new Map(parseLinks(p.body).map(l => [l.n, l.rel])).entries()].map(([id, rel]) => `,${id}${rel[0]}`).join("")}`;
const GIVES = /^m?o?(?:u\d+)?(?:,\d+[fp])*$/;
export const unfinished = (rows, t, ms) => rows.filter(r => r.key.startsWith(BEGUN) && t - Number(r.value) >= ms).map(r => {
  const [, pr, action, ...rest] = r.key.split(":"), gives = rest.length > 1 && GIVES.test(rest.at(-1)) ? rest.pop() : null;
  return { key: r.key, pr: Number(pr), action, id: rest.join(":"), gives, since: Number(r.value), byHand: t - Number(r.value) >= RESEND_MS };
}).sort((a, b) => a.since - b.since);

// What the Board has not of what the event e would have given: "" for nothing, by
// whoever's hand; "bones" when only the author's of a merge are missing, which the same
// link made again by hand pays; else "all": a link, or the step of an item that the merge fixes. releases: GitHub's, as the
// Control Room has them, or null when they are not known. Asked only of an event that
// GitHub cannot send again, since one that it can brings the messages too
export async function missingOf(db, e, releases) {
  if (e.gives == null) return "all";
  const [head, ...items] = e.gives.split(","), merged = head.includes("m"), text = new Map(items.map(x => [parseInt(x, 10), x.endsWith("f") ? "fixes" : "part"]));
  const links = (await db.prepare("SELECT request_id AS id, rel, state, manual FROM prs WHERE number = ?").bind(e.pr).all()).results;
  const queued = await db.prepare("SELECT state FROM unlinked_prs WHERE number = ?").bind(e.pr).first();
  // Closed without a merge: nothing of it is left
  if (e.action === "closed" && !merged) return !links.length && !queued ? "" : "all";
  const ids = [...new Set([...text.keys(), ...links.map(l => l.id)])].slice(0, 90);
  const about = new Map((await db.prepare(`SELECT r.id, r.status, r.area, ${takenOut(e.pr, "r.id")} AS out, (SELECT MAX(x.merged_at) FROM prs x WHERE x.request_id = r.id AND x.rel = 'fixes') AS at,
    EXISTS (SELECT 1 FROM prs x WHERE x.request_id = r.id AND x.rel = 'fixes' AND x.state IN ('open', 'draft')) AS held FROM requests r WHERE r.id IN (${ids.join(",") || "NULL"}) AND r.status NOT IN ('hidden', 'draft')`).all()).results.map(r => [r.id, r]));
  // Each link is one of the text or a maintainer's, and none of the text is missing
  if (links.some(l => !l.manual && text.get(l.id) !== l.rel) || links.some(l => (l.state === "merged") !== merged || l.state === "closed")) return "all";
  for (const id of text.keys()) if (about.has(id) && !about.get(id).out && !links.some(l => l.id === id)) return "all";
  // One from outside with no item waits in the review queue
  if (!links.length) return !head.includes("o") || (queued && (queued.state === "merged") === merged) ? "" : "all";
  const fixed = links.filter(l => l.rel === "fixes" && about.has(l.id));
  if (!merged || !fixed.length) return "";
  if (!fixed.every(l => isSettled(about.get(l.id), releases))) return "all";
  // The author's bones: for the merge, and for an item that it brought to a release. None is missing when the merge's were taken back
  const by = (head.match(/u(\d+)/) || [])[1], bone = kind => `(SELECT b.status FROM bones b WHERE b.person_id = p.id AND b.kind = '${kind}' AND b.ref = 'pr:${e.pr}') AS ${kind}`;
  const author = by && await db.prepare(`SELECT ${bone("pr_merged")}, ${bone("pr_released")} FROM identities i JOIN people p ON p.id = i.person_id WHERE i.provider = 'github' AND i.provider_id = ?1
    AND p.blocked = 0 AND p.deleted_at IS NULL AND NOT EXISTS (SELECT 1 FROM role_cache WHERE github_id = ?1 AND role = 'maint')`).bind(by).first();
  if (!author || author.pr_merged === "revoked") return "";
  if (!author.pr_merged) return "bones";
  if (!author.pr_released) for (const l of fixed) if (((await movedBy(db, l.id, e.pr)) || {}).status === "released") return "bones";
  return "";
}
// Nothing moves the item now: it has gone on, another pull request holds it back, or
// no release came after its last merge (advance). Not known, so no, when the releases
// do not reach back to before that merge: GitHub's read has the newest 40
function isSettled(r, releases) {
  if (r.held || !["accepted", "progress", "ready"].includes(r.status)) return true;
  if (r.area !== "firmware") return r.status === "ready";
  return !!releases && releases.some(x => x.at < r.at) && !releases.some(x => COUNTS.test(x.tag) && x.at >= r.at && (!x.pre || r.status !== "ready"));
}

// The Control Room's read of GitHub (src/control-room.js): the open pull
// requests with their checks, what each contributor's one waits for, the last
// merges, when each merge of the last days was (the page counts them by its
// reader's days), the releases, and the checks that run now. One read, kept
// for a minute in settings, so a page that reloads each minute for several maintainers asks GitHub once. When GitHub
// does not answer, the kept read stands, marked failed, with its own time;
// with none kept, null.
export const STATE_KEY = "control_room_github", STATE_FORM = 2;
const STATE_MS = 60000;
const CI = { FAILURE: "red", ERROR: "red", SUCCESS: "green", PENDING: "running", EXPECTED: "running" };
const utcDay = t => new Date(t).toISOString().slice(0, 10);
const PR_FIELDS = "number title isDraft mergeable createdAt updatedAt authorAssociation headRefName author { login __typename } commits(last: 1) { nodes { commit { statusCheckRollup { state } } } }";
// What was said on a contributor's pull request (waitsOf). Asked for theirs
// only: for every open one it would add 1.5 seconds to a read that has 5
const SAID_FIELDS = "commits(last: 1) { nodes { commit { committedDate author { user { login } } checkSuites(first: 50) { nodes { createdAt conclusion workflowRun { event } } } } } } "
  + "comments(last: 50) { nodes { createdAt authorAssociation author { login __typename } } } reviews(last: 50) { nodes { submittedAt authorAssociation author { login __typename } } } "
  + "timelineItems(last: 20, itemTypes: [REVIEW_REQUESTED_EVENT, READY_FOR_REVIEW_EVENT]) { nodes { __typename ... on ReviewRequestedEvent { createdAt actor { login } } ... on ReadyForReviewEvent { createdAt actor { login } } } }";

async function graphql(env, query) {
  const r = await fetch("https://api.github.com/graphql", { method: "POST", body: JSON.stringify({ query }), signal: AbortSignal.timeout(Number(env.GITHUB_TIMEOUT_MS) || 5000),
    headers: { Authorization: "Bearer " + env.GITHUB_TOKEN, "User-Agent": "zyper-board", "content-type": "application/json" } });
  if (!r.ok) throw new Error("GitHub GraphQL: " + r.status);
  const out = await r.json();
  if (!out || out.errors || !out.data || !out.data.repository) throw new Error("GitHub GraphQL: no data");
  return out.data;
}
const nodes = x => (x && x.nodes) || [];
const ms = v => Date.parse(v) || 0;
// What a contributor's pull request waits for from us, each with since when,
// and last, the newest of what they did that waits:
// "run", checks that GitHub holds until a maintainer approves them, and
// "review" or "answer", when the last word is the contributor's. Their words
// are the opening, a push, a comment or a review reply, a review request and
// "ready for review"; ours are a comment or a review of an inside account.
// A bot's words are nobody's.
//
// GitHub gives no time for a push. The checks of the last commit start with
// it, so the first of them says when; a commit with no checks (a pull request
// in conflict has none) has only its own date, which can be before its push.
// Only the last push is known, not the ones before it.
function waitsOf(p, who) {
  const last = (nodes(p.commits)[0] || {}).commit || {}, suites = nodes(last.checkSuites), out = [];
  const held = suites.filter(s => s.conclusion === "ACTION_REQUIRED" && s.workflowRun).map(s => ms(s.createdAt));
  if (held.length) out.push({ what: "run", since: Math.min(...held), last: Math.max(...held) });
  if (p.isDraft) return out;
  const said = [...nodes(p.comments).map(c => ({ ...c, at: ms(c.createdAt) })), ...nodes(p.reviews).map(r => ({ ...r, at: ms(r.submittedAt) }))].filter(x => x.at && x.author);
  const asks = nodes(p.timelineItems).filter(e => e.actor && e.actor.login === who).map(e => ({ at: ms(e.createdAt), kind: "review", ready: e.__typename === "ReadyForReviewEvent" }));
  // While it was a draft nobody was asked to look: the wait starts at the opening, or when it last left draft
  const opened = Math.max(ms(p.createdAt), ...asks.filter(a => a.ready).map(a => a.at));
  const ours = Math.max(0, ...said.filter(x => x.author.__typename !== "Bot" && x.author.login !== who && !isOutside(false, x.authorAssociation)).map(x => x.at));
  // A push is theirs unless another account made its commit (a maintainer who brought the branch up to date)
  const by = last.author && last.author.user ? last.author.user.login : who;
  const pushed = by === who ? (suites.length ? Math.min(...suites.map(s => ms(s.createdAt))) : ms(last.committedDate)) : 0;
  const theirs = [{ at: opened, kind: "review" }, { at: pushed, kind: "review" }, ...asks, ...said.filter(x => x.author.login === who).map(x => ({ at: x.at, kind: "answer" }))]
    .filter(x => x.at >= opened && x.at > ours).sort((a, b) => a.at - b.at);
  // One that nobody here ever answered waits for its review, whatever was said last
  if (theirs.length) out.push({ what: ours ? theirs.at(-1).kind : "review", since: theirs[0].at, last: theirs.at(-1).at });
  return out;
}
const openPull = p => {
  const roll = ((p.commits && p.commits.nodes && p.commits.nodes[0] && p.commits.nodes[0].commit.statusCheckRollup) || {}).state;
  const bot = !!p.author && p.author.__typename === "Bot", outside = isOutside(bot, p.authorAssociation);
  return { n: p.number, title: String(p.title || "").slice(0, 200), draft: !!p.isDraft, mergeable: p.mergeable || "UNKNOWN", ci: CI[roll] || null,
    created: Date.parse(p.createdAt) || 0, updated: Date.parse(p.updatedAt) || 0, author: p.author ? String(p.author.login) : "", bot,
    outside, branch: String(p.headRefName || ""), waits: [] };
};
// The merges are asked for from the day of UTC (GitHub's search counts so) that
// the last read, last, may not have had whole: an hour is left for the search to
// learn of one. The days before it are finished, so they are taken from that
// read. With none, or an old one, all eight days are asked for: they hold the
// last seven of any zone
async function readGithub(env, t, last) {
  const repo = env.REPO || "tarikbc/ZyperOS", [owner, name] = repo.split("/"), q = JSON.stringify;
  const first8 = ms(utcDay(t - 7 * 86400000)), from = Math.max(first8, last ? ms(utcDay(last.at - 3600000)) : 0);
  const merges = after => `out: search(query: ${q(`repo:${repo} is:pr is:merged merged:>=${utcDay(from)}`)}, type: ISSUE, first: 100${after ? `, after: ${q(after)}` : ""}) { pageInfo { hasNextPage endCursor } nodes { ... on PullRequest { mergedAt } } }`;
  const pulls = after => `open: pullRequests(states: OPEN, first: 100, orderBy: { field: CREATED_AT, direction: ASC }${after ? `, after: ${q(after)}` : ""}) { pageInfo { hasNextPage endCursor } nodes { ${PR_FIELDS} } }`;
  const first = await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { ${pulls()}
    merged: pullRequests(states: MERGED, first: 100, orderBy: { field: UPDATED_AT, direction: DESC }) { nodes { number title createdAt mergedAt } }
    releases(first: 40, orderBy: { field: CREATED_AT, direction: DESC }) { nodes { tagName isPrerelease isDraft publishedAt } } }
    ${merges()} }`);
  const out = last ? last.out.filter(x => x >= first8 && x < from) : [];
  for (let part = first.out; part;) {
    out.push(...part.nodes.map(p => ms(p.mergedAt)));
    part = part.pageInfo.hasNextPage ? (await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { id } ${merges(part.pageInfo.endCursor)} }`)).out : null;
  }
  const open = [...first.repository.open.nodes];
  // 100 a page, 300 open pull requests at most
  for (let info = first.repository.open.pageInfo, page = 1; info.hasNextPage && page < 3; page++) {
    const more = (await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { ${pulls(info.endCursor)} } }`)).repository.open;
    open.push(...more.nodes); info = more.pageInfo;
  }
  const pullsNow = open.map(openPull), theirs = pullsNow.filter(p => p.outside);
  for (let i = 0; i < theirs.length; i += 100) {
    const part = theirs.slice(i, i + 100);
    const said = (await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { ${part.map(p => `p${p.n}: pullRequest(number: ${p.n}) { isDraft createdAt ${SAID_FIELDS} }`).join(" ")} } }`)).repository;
    for (const p of part) p.waits = waitsOf(said[`p${p.n}`], p.author || null);
  }
  const running = await timedGet(env, "/actions/runs?status=in_progress&per_page=1"), queued = await timedGet(env, "/actions/runs?status=queued&per_page=1");
  const count = x => (x && Number.isInteger(x.total_count) ? x.total_count : null);
  return { form: STATE_FORM, at: t, open: pullsNow, out,
    merged: first.repository.merged.nodes.filter(p => p.mergedAt).map(p => ({ n: p.number, title: String(p.title || "").slice(0, 200), created: Date.parse(p.createdAt) || 0, merged: Date.parse(p.mergedAt) || 0 })).sort((a, b) => b.merged - a.merged),
    releases: first.repository.releases.nodes.filter(x => !x.isDraft && x.publishedAt).map(x => ({ tag: x.tagName, pre: !!x.isPrerelease, at: Date.parse(x.publishedAt) || 0 })),
    runs: count(running) == null || count(queued) == null ? null : { running: count(running), queued: count(queued) } };
}
// The kept read for the page's stamp: its time, and whether a new one would
// say more, because GitHub told of a change since and the minute between two
// reads is over. So a page asks for it when it can get it, not at each event
export async function githubMark(env, t = now()) {
  const r = await env.DB.prepare(`SELECT json_extract(value, '$.at') AS at, (SELECT json_extract(value, '$.read') FROM settings WHERE key = ?) AS changed FROM settings WHERE key = ?`).bind(CHANGED, STATE_KEY).first();
  return r ? `${r.at}${r.changed > r.at && t - r.at >= STATE_MS ? "+" : ""}` : "";
}
// The kept read, with no question to GitHub
export async function keptGithub(env) {
  try { return JSON.parse((await getSetting(env.DB, STATE_KEY)) || "null"); } catch { return null; }
}
// asKept: the kept read whatever its age, for a page that is read again only
// because of an answer on it
export async function githubState(env, t = now(), asKept = false) {
  const last = await keptGithub(env), kept = last && last.form === STATE_FORM ? last : null;
  if (kept && (asKept || t - kept.at < STATE_MS)) return { ...kept, failed: false };
  const read = env.GITHUB_TOKEN ? await readGithub(env, t, kept).catch(e => { console.error("control room: GitHub", e && e.message || e); return null; }) : null;
  if (!read) return kept ? { ...kept, failed: true } : null;
  await putSetting(env.DB, STATE_KEY, JSON.stringify(read));
  return { ...read, failed: false };
}
