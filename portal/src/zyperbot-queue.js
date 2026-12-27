// Where each New post is: with ZyperBot (src/zyperbot.js), waiting on its
// reporter's answer, or ready for review. For you, the MCP's inbox, the
// header's count and #mod-log's notice show a post only when it is ready:
// after ZyperBot's review, with its drafts or its flag. A post is never held
// back for good: when ZyperBot is off (no key, the key or
// model refused, the day's reviews spent) or a post has waited
// ZYPERBOT_WAIT_MAX for it, the post is ready as it was before ZyperBot.
// Kept apart from zyperbot.js so the pages read it without the API client.
import { now, getSetting, reservedName } from "./db.js";

export const NAME = "ZyperBot";
// Whether a name that somebody else brings reads as ZyperBot's: whatever its
// case, width, spaces, unseen characters or look-alike letters (as a person's
// name is held to in db.js). A tool names itself when it registers, so this is
// asked where such a name comes in (givenName in mcp/drafts.js): NAME on a
// draft is then the Board's own word
export const isBotName = name => reservedName(name);
const MIN = 60000, DAY = 86400000;
// The days a post waits on its reporter's answer, whoever asked
export const REPORTER_DAYS = 7;
const num = (v, d) => v === undefined || v === null || v === "" ? d : Math.max(0, Math.floor(Number(v)) || 0);
// The settings, in wrangler.toml (README.md): reviews in 24 hours; a batch
// goes when size posts wait, or when the oldest has waited wait; a batch
// not ended after limit is cancelled and its posts reviewed one at a time;
// a post waits max at most, then it is ready without ZyperBot
export const conf = env => ({ daily: num(env.ZYPERBOT_DAILY, 40), size: Math.max(1, num(env.ZYPERBOT_BATCH_SIZE, 5)),
  wait: num(env.ZYPERBOT_BATCH_WAIT, 120) * MIN, limit: num(env.ZYPERBOT_BATCH_LIMIT, 180) * MIN, max: num(env.ZYPERBOT_WAIT_MAX, 360) * MIN });

// ZyperBot is the Board's own: on with its key, for no one maintainer
export const isOn = async env => !!env.ANTHROPIC_API_KEY;

// The day's share used: reviews and failed tries in 24 hours, and the posts
// out in a batch now
export async function used(env) {
  const day = now() - DAY;
  return (await env.DB.prepare(`SELECT (SELECT COUNT(*) FROM bot_reviews WHERE created_at > ?) + (SELECT COUNT(*) FROM bot_tries WHERE created_at > ?)
    + (SELECT COUNT(*) FROM bot_sent) AS n`).bind(day, day).first()).n;
}
// ZyperBot takes posts now: on, its key and model not refused, reviews left today
export async function active(env) {
  if (!(await isOn(env)) || await getSetting(env.DB, "zyperbot_stopped")) return false;
  return (await used(env)) < conf(env).daily;
}

// The posts that a maintainer took before ZyperBot read them ("Review it now" in
// the Triage station): ready at once. ZyperBot still reads them when their turn
// comes. Their ids are one setting, and one that is not New any more leaves it
// with the next that comes
export const EARLY = "review_now";
export const earlyOf = value => { try { return new Set(JSON.parse(value)); } catch { return new Set(); } };
export const takeEarly = (db, id) => db.prepare(`INSERT INTO settings (key, value) VALUES (?1, json_array(?2)) ON CONFLICT(key) DO UPDATE SET value =
    (SELECT json_group_array(r.id) FROM requests r WHERE r.status = 'new' AND (r.id = ?2 OR r.id IN (SELECT e.value FROM json_each(settings.value) e)))`).bind(EARLY, id);
export const notEarly = (db, id) => db.prepare("UPDATE settings SET value = (SELECT json_group_array(e.value) FROM json_each(settings.value) e WHERE e.value != ?2) WHERE key = ?1").bind(EARLY, id);

// Each New post by id: { state, since, at, lang, todo, sent, undecided, silent, asker, askedAt }.
// state is "bot" (with ZyperBot: waiting for a batch, in one, or to be read
// alone), "reporter" (its reporter was asked something, by ZyperBot or by
// anyone else, and did not answer yet; asker and askedAt say who and when) or
// "review" (ready for the maintainer). The answer to ZyperBot's own ask brings
// it back to ZyperBot, and the answer to anyone else's to the maintainer.
// silent: ready because REPORTER_DAYS passed with no answer. since: when it began to wait for
// ZyperBot; at: when it is (or was) ready. todo: ZyperBot has not read it
// (or has an answer to read) and it is under ZYPERBOT_WAIT_MAX, whether or
// not ZyperBot takes posts now: a post that went to the maintainer while
// ZyperBot was stopped still gets its look when it comes back
// undecided: ready, and ZyperBot gives no step for it (its flag, a review that
// failed, or a post it did not read in time); not a maintainer's own post, one
// with a step waiting for an OK, one whose reporter did not answer, or one that a
// maintainer took early
// This is the one rule: For you, the bar's count, the MCP's inbox, #mod-log and
// the Triage station all ask statesOf
export const byMaint = "EXISTS (SELECT 1 FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id WHERE i.person_id = r.person_id AND i.provider = 'github' AND rc.role = 'maint')";
// A maintainer's own post, on the board as Accepted from the start: for its
// first day, while nobody works on it, ZyperBot reads it once, for the same
// thing already on the Board and nothing else. SQL on requests r
export const ownCheck = t => `(r.status = 'accepted' AND r.created_at > ${Number(t) - DAY} AND ${byMaint})`;
export async function ownToCheck(env) {
  return (await env.DB.prepare(`SELECT r.id, r.created_at AS since FROM requests r LEFT JOIN bot_reviews b ON b.request_id = r.id LEFT JOIN bot_sent s ON s.request_id = r.id
    WHERE ${ownCheck(now())} AND r.lang IS NOT NULL AND b.request_id IS NULL AND s.request_id IS NULL ORDER BY r.created_at`).all()).results;
}
// ZyperBot's own steps since a time, the newest first, while each post is still as
// ZyperBot left it (AS_LEFT, on bot_reviews b and requests r): each has an Undo
// for DID_DAYS
export const DID_DAYS = 7;
const DID_MAX = 50;
export const AS_LEFT = `((b.action = 'accept' AND r.status = 'accepted') OR (b.action = 'merge' AND r.status = 'merged' AND r.merged_into = b.into_id)
  OR (b.action = 'close' AND r.status = 'closed'))`;
export const didSteps = async (db, from) => (await db.prepare(`SELECT b.request_id AS id, b.action, b.into_id, b.close_reason, b.why, b.acted_at, r.title FROM bot_reviews b JOIN requests r ON r.id = b.request_id
    WHERE b.acted_at > ? AND b.undone_at IS NULL AND ${AS_LEFT} ORDER BY b.acted_at DESC LIMIT ?`).bind(from, DID_MAX).all()).results;
export async function reviewStates(env) {
  return statesOf(await reviewRows(env), { on: await active(env), bot: Number(await getSetting(env.DB, "zyperbot_person")) || 0, max: conf(env).max, early: earlyOf(await getSetting(env.DB, EARLY)) });
}
// The New posts as the database has them; where each is depends on the time
// too, so that is asked of statesOf when it is shown
export async function reviewRows(env) {
  return (await env.DB.prepare(`SELECT r.id, r.lang, r.created_at, r.asked, r.asked_by, r.asked_at, CASE WHEN r.asked IS NOT NULL THEN (SELECT name FROM people WHERE id = r.asked_by) END AS asker,
      b.request_id AS reviewed, b.action, b.error, b.created_at AS reviewed_at, b.requeued_at, s.request_id AS sent,
      ${byMaint} AS own,
      EXISTS (SELECT 1 FROM mcp_drafts d WHERE d.request_id = r.id AND d.status = 'waiting' AND d.client != ?) AS drafted
    FROM requests r LEFT JOIN bot_reviews b ON b.request_id = r.id LEFT JOIN bot_sent s ON s.request_id = r.id WHERE r.status = 'new'`).bind(NAME).all()).results;
}
export function statesOf(rows, { on, bot, max, early = new Set(), t = now() }) {
  const out = new Map();
  for (const x of rows) {
    const read = !!x.reviewed && !x.requeued_at, since = x.requeued_at || x.created_at;
    // The answer to somebody's own ask is theirs to read (asked_by stays after the answer)
    const theirs = !x.asked && !!x.asked_by && x.asked_by !== bot;
    let state = "review", at, todo = false;
    if (x.asked) { at = x.asked_at + REPORTER_DAYS * DAY; if (at > t) state = "reporter"; }
    // Ready since the ask at the earliest: before it, the post waited for no maintainer
    else if (theirs) at = Math.max(x.asked_at, read ? x.reviewed_at : x.created_at);
    else if (read) at = x.reviewed_at;
    else if (x.own || x.drafted) at = x.created_at;
    // Not read yet: with ZyperBot while it takes posts (or holds this one in
    // a batch), for ZYPERBOT_WAIT_MAX at most
    else { at = since + max; todo = at > t; if ((on || x.sent) && todo) { if (early.has(x.id)) at = since; else state = "bot"; } else if (!on && !x.sent) at = since; }
    const undecided = state === "review" && !early.has(x.id) && !x.asked && !x.own && !x.drafted && (!read || x.action === "flag" || !!x.error || !x.action);
    out.set(x.id, { state, since, at, lang: x.lang, sent: !!x.sent, todo, undecided, silent: !!x.asked && state === "review", asker: x.asker || null, askedAt: x.asked ? x.asked_at : null });
  }
  return out;
}
