// The write tools. Each goes through the website's own handler as the
// person (src/mcp/act.js). A maintainer's public change (words people read,
// or a step that messages them) becomes a draft that waits for that
// maintainer's OK (src/mcp/drafts.js); a contributor's goes live, exactly as
// on the website.
import { findSimilar } from "../meaning.js";
import { now, createRequest, addEvent } from "../db.js";
import { handhelds, cutTitle, addVote, TITLE_MAX, BODY_MAX } from "../requests.js";
import { act } from "./act.js";
import * as claims from "../claims.js";
import * as maint from "../maint.js";
import * as asks from "../asks.js";
import { postComment, COMMENT_MAX } from "../comments.js";
import { works, broken } from "../requests.js";
import { setPlan } from "../plans.js";
import { sendNew } from "../pages/new.js";
import { NEEDS } from "../asks.js";
import { unlimited } from "../limits.js";
import { STATUS } from "../pages/parts.js";
import { saveDraft } from "../imports.js";
import { markUrgent, WHY_MAX } from "../urgent.js";
import { recount } from "../kept.js";
import { sha256 } from "../auth/session.js";

const MAX_WAITING = 200;
const OPEN = ["new", "accepted", "progress", "ready"];
const STEP = { works: ["ready", "released"], still_broken: ["ready", "released"], accept: ["new", "draft"], close: OPEN, merge: [...OPEN, "draft"], ask_reporter: ["new", "accepted", "progress"], comment: [...OPEN, "released", "closed"],
  claim: ["accepted", "progress"], join: ["accepted", "progress"], plan_version: OPEN, done_item: [...OPEN, "released"], link_pr: ["accepted", "progress", "ready", "released"] };
const n = v => { const x = Number(v); return Number.isInteger(x) && x > 0 && x < 1e9 ? x : 0; };
const s = (v, max) => String(v ?? "").slice(0, max);
const ofPost = name => name === "post" || name === "edit_post";
// How long a text of a change may be: for a comment and a post, what the page
// that runs it keeps. One place for the tool, its draft and the approve page,
// so a draft never shows words that are not saved
export const maxOf = (name, k) => k === "body" ? (ofPost(name) ? BODY_MAX : COMMENT_MAX) : { title: TITLE_MAX, reason: 120, note: 300, version: 40, add: 200 }[k];
// A longer comment or post is refused, never cut with no word
const tooLong = (name, a, k = "body") => { const max = maxOf(name, k), len = typeof a[k] === "string" ? a[k].trim().length : 0;
  return len > max ? { error: `The ${k === "title" ? "title" : "text"} has ${len} characters, and a ${ofPost(name) ? "post" : "comment"} keeps ${max}. Shorten it${ofPost(name) ? "" : ", or send it as two comments"}.` } : null; };
const ID = { id: { type: "integer", minimum: 1 } };
const obj = (props, req = ["id"]) => ({ type: "object", properties: props, required: req, additionalProperties: false });

// name, who may, input, and how it maps to the website: [handler, path, form fields]
const AREAS = ["firmware", "site", "discord"];
// close's reasons by key, in the order maint.closeReasons gives their words
const CLOSE_KEYS = ["not_zyperos", "not_enough", "not_planned", "already_done"];
const OTHER_MAX = 200;
const oneLine = v => String(v ?? "").replace(/\s+/g, " ").trim().slice(0, OTHER_MAX);
// The reason as the close page takes it, checked when the draft is made:
// a key's words, the words themselves, or the maintainer's own line
async function closeArgs(env, a) {
  const words = await maint.closeReasons(env);
  if (a.reason === "other") {
    const other = oneLine(a.other);
    return other ? { a: { id: a.id, other } } : { error: "With reason other, put your own words in other (one line)." };
  }
  const i = CLOSE_KEYS.indexOf(a.reason);
  if (i >= 0) return { a: { id: a.id, reason: words[i] } };
  if (words.includes(a.reason)) return { a: { id: a.id, reason: a.reason } };
  return { error: `Pick one reason: ${CLOSE_KEYS.map((k, j) => `${k} (${words[j]})`).join(", ")}, or other with your own words in other.` };
}

export const DEFS = {
  claim: { dev: true, input: obj(ID), title: "Claim it", description: "Say you work on it (developers).", web: a => [(r, e, c) => claims.claim(r, e, c, a.id), `/board/${a.id}/claim`, {}] },
  join: { dev: true, input: obj(ID), title: "Join the claim", description: "Work on it with whoever claimed it.", web: a => [(r, e, c) => claims.join(r, e, c, a.id), `/board/${a.id}/join`, {}] },
  let_go: { dev: true, input: obj(ID), title: "Let it go", description: "Stop working on it.", web: a => [(r, e, c) => claims.letGo(r, e, c, a.id), `/board/${a.id}/letgo`, {}] },
  still_on_it: { dev: true, input: obj(ID), title: "Still on it", description: "Keep your claim from running out.", web: a => [(r, e, c) => claims.still(r, e, c, a.id), `/board/${a.id}/still`, {}] },
  done_item: { maint: true, public: a => !!a.add, input: obj({ ...ID, add: { type: "string", maxLength: 200 }, tick: { type: "integer", minimum: 1 } }), title: "Done means", description: "Add a Done means line (people read it, so a maintainer's waits as a draft), or tick one by its number in the list (1 is the first).",
    web: a => [(r, e) => maint.editDone(r, e, a.id), `/board/${a.id}/done`, { ...(a.add ? { add: s(a.add, 200) } : {}), ...(a.tick ? { tick: String(n(a.tick)) } : {}) }] },
  plan_version: { maint: true, input: obj({ ...ID, version: { type: "string", maxLength: 12 } }), title: "Plan for a version", description: "Plan it for a version (1.1.3), or clear with an empty version.",
    web: a => [(r, e) => setPlan(r, e, a.id), `/board/${a.id}/plan`, { planned_for: s(a.version, 12) }] },
  // To firmware it only writes a line; to another area an item whose fix is
  // merged is Released at once, with its followers told and the bones paid
  set_area: { maint: true, public: a => a.area !== "firmware", input: obj({ ...ID, area: { type: "string", enum: AREAS } }, ["id", "area"]), title: "Area", description: "Firmware, site or Discord. To site or Discord it waits for the maintainer's OK as a draft, since it can move the item in public: one whose fix is merged is Released at once, with its followers told. To firmware it moves nothing and tells nobody, so it runs at once.",
    web: a => [(r, e, c) => maint.setArea(r, e, c, a.id), `/board/${a.id}/area`, { area: s(a.area, 10) }] },
  needs_design: { maint: true, public: true, input: obj(ID), title: "Needs design", description: "Turn Needs design on, or off when it is on. It can move the item in public: off, the claim of a maintainer that waited for it starts, the item is in progress and its followers are told.", web: a => [(r, e, c) => maint.toggleDesign(r, e, c, a.id), `/board/${a.id}/needs-design`, {}] },
  // Public: people read these, or they message people
  comment: { public: true, input: obj({ ...ID, body: { type: "string", maxLength: COMMENT_MAX } }, ["id", "body"]), title: "Comment", description: "Comment on it.",
    web: a => [(r, e, c) => postComment(r, e, a.id, c), `/board/${a.id}/comment`, { body: s(a.body, COMMENT_MAX) }], text: ["body"] },
  works: { public: true, input: obj(ID), title: "Works for me", description: "The test build fixed it for you.", web: a => [(r, e) => works(r, e, a.id), `/board/${a.id}/works`, {}] },
  still_broken: { public: true, input: obj(ID), title: "Still broken", description: "The test build did not fix it for you.", web: a => [(r, e, c) => broken(r, e, c, a.id), `/board/${a.id}/broken`, {}] },
  accept: { public: true, maint: true, input: obj(ID), title: "Accept", description: "Put a New request on the board. On a Draft (moved here from Discord or GitHub) it publishes it, as the Drafts page does.", web: a => [(r, e, c) => maint.accept(r, e, c, a.id), `/board/inbox/${a.id}/accept`, {}] },
  close: { public: true, maint: true, input: obj({ ...ID, reason: { type: "string", enum: [...CLOSE_KEYS, "other"] }, other: { type: "string", maxLength: OTHER_MAX } }, ["id", "reason"]), title: "Close",
    description: "Close it with one of the Board's reasons: not_zyperos (Not a ZyperOS thing: a game or a core's own bug), not_enough (Not enough to go on: please post again with steps), not_planned (Not planned: it does not fit ZyperOS), already_done (Already done in the last release), or other with your own words in one line in other.",
    web: a => [(r, e, c) => maint.close(r, e, c, a.id), `/board/inbox/${a.id}/close`, a.other ? { other: a.other } : { reason: s(a.reason, 120) }] },
  merge: { public: true, maint: true, input: obj({ ...ID, into: { type: "integer", minimum: 1 } }, ["id", "into"]), title: "Merge", description: "Merge it into another item: votes and followers move. Works on a Draft too.",
    web: a => [(r, e, c) => maint.merge(r, e, c, a.id, n(a.into)), `/board/inbox/${a.id}/merge/${n(a.into)}`, {}] },
  // It can move the item, tell its followers and pay the author's bones
  link_pr: { public: true, maint: true, input: obj({ ...ID, number: { type: "integer", minimum: 1 }, rel: { type: "string", enum: ["fixes", "part"] } }, ["id", "number", "rel"]), title: "Link a pull request",
    description: "Maintainers only: this moves an item in public, as a merge does. It writes its history, moves it to Ready to test or Released when a release has the merge (a site or Discord item at once), tells its followers and its reporter, and pays the author's bones. Use it for a pull request of ZyperOS that named the item in a form the Board did not read, or not at all: fixes when it does the whole item, part when it does a part. GitHub says its state, its merge and its author. The same link again does only what is missing.",
    web: a => [(r, e, c) => maint.itemLink(r, e, c, a.id), `/board/${a.id}/pr`, { number: String(n(a.number)), rel: a.rel === "part" ? "part" : "fixes" }] },
  // Taken out, it can free an item that only it held back, and that one moves with its followers told
  unlink_pr: { public: true, maint: true, input: obj({ ...ID, number: { type: "integer", minimum: 1 } }, ["id", "number"]), title: "Remove a pull request's link",
    description: "Maintainers only: this can move an item in public. It takes out a link that a maintainer made between an item and a pull request (link_pr, the item's page, or the review queue) and writes that in its history; an item that only this link held back moves on, with its followers told. Never one that the pull request's own text makes, nor one that moved the item to Ready to test or Released: then still_broken says that the fix is not in it.",
    web: a => [(r, e, c) => maint.itemUnlink(r, e, c, a.id), `/board/${a.id}/pr/remove`, { number: String(n(a.number)) }] },
  // In every status, as the website's Edit; draftEdit and editOf check it
  edit_post: { public: true, maint: true, input: obj({ ...ID, title: { type: "string", maxLength: TITLE_MAX }, body: { type: "string", maxLength: BODY_MAX } }), title: "Edit a post's title and text",
    description: "Maintainers only: this changes a post's title, its text (body), or both, in public. What you send replaces the whole title or the whole text, so call get_item first and send the full new text, with all that stays. Another person's words are theirs: change only what a maintainer has to (a dead link, private data, a wrong handheld name). Everyone sees in the item's history that it was edited; the old words stay there for the post's author and the team. When get_item shows original, the post was written in another language, and its title and body are the English of it: edit the English. Any edit, of the title alone too, drops that original from the post, and the new words are read again: English stays as you sent it, another language becomes English with your words as its original. The kind, the handheld and the board stay as they are. If somebody changes the same words before the draft runs, it is refused.",
    web: a => [(r, e) => maint.saveEdit(r, e, a.id), `/board/${a.id}/edit`, { ...(a.title !== undefined ? { title: a.title } : {}), ...(a.body !== undefined ? { body: a.body } : {}) }] },
  ask_reporter: { public: true, maint: true, input: obj({ ...ID, needs: { type: "array", items: { type: "string", enum: Object.keys(NEEDS) } }, note: { type: "string", maxLength: 300 } }, ["id", "needs"]),
    title: "Ask the reporter", description: "Ask the reporter for logs, the board, the version or more.",
    web: a => [(r, e, c) => asks.ask(r, e, c, a.id), `/board/${a.id}/ask`, { need: (Array.isArray(a.needs) ? a.needs : []).filter(k => NEEDS[k]).join(","), ...(a.note ? { note: s(a.note, 300) } : {}) }], text: ["note"] },
};

// An edit against the post as it is now: only the words that change, as the
// site keeps them, or why it cannot run. was: what each of them replaces, as
// its SHA-256, so an old draft never writes over somebody's later edit
const WORDS = { title: "title", body: "text" };
const asKept = (k, v) => k === "title" ? v.replace(/\s+/g, " ").trim() : v.replace(/\r\n?/g, "\n").trim();
async function editOf(env, a, was = null) {
  const r = await env.DB.prepare("SELECT title, body FROM requests WHERE id = ?").bind(n(a.id)).first();
  if (!r) return { error: "Not found." };
  const o = { id: n(a.id), was: {} };
  for (const k of Object.keys(WORDS)) {
    if (a[k] === undefined) continue;
    const old = r[k] || "", hash = await sha256(old);
    if (was && was[k] !== hash) return { error: `The ${WORDS[k]} of #${o.id} was changed after this draft was made, so nothing was written. Drop it, and make it again from the post as it is now.` };
    const v = typeof a[k] === "string" ? asKept(k, a[k]) : "";
    if (!v) return { error: `The new ${WORDS[k]} may not be empty. Leave ${k} out to keep the ${WORDS[k]} as it is.` };
    const long = tooLong("edit_post", { [k]: v }, k);
    if (long) return long;
    if (v === asKept(k, old)) continue;
    o[k] = v;
    o.was[k] = hash;
  }
  return o.title || o.body ? { a: o } : { error: "That changes nothing: give a new title, a new body, or both." };
}
// The draft of an edit, and the words the post has after it, whole
async function draftEdit(env, person, client, raw) {
  if (Object.keys(raw).some(k => k !== "id" && !WORDS[k])) return { error: "edit_post takes id, title and body, and changes nothing else." };
  const { a, error } = await editOf(env, raw);
  if (error) return { error };
  const d = await draftIt(env, person, client, "edit_post", a), ks = Object.keys(WORDS).filter(k => a[k]);
  return d.error ? d : { ...d, replaces: `the whole ${ks.map(k => WORDS[k]).join(" and the whole ")} of #${a.id}`, after: Object.fromEntries(ks.map(k => [k, a[k]])) };
}

function summary(name, a) {
  const t = { set_area: `Set the area of #${a.id} to ${a.area}`, needs_design: a.on ? `Needs design: turn it on for #${a.id}` : `The design of #${a.id} is agreed`, comment: `Comment on #${a.id}: ${s(a.body, 200)}`, works: `Works for you on #${a.id}`, still_broken: `Still broken on #${a.id}`, accept: `Accept #${a.id}`,
    close: `Close #${a.id}: ${a.other || s(a.reason, 120)}`, merge: `Merge #${a.id} into #${n(a.into)}`, link_pr: `Link pull request #${n(a.number)} to #${a.id} (${a.rel === "part" ? "Part of" : "Fixes"})`, unlink_pr: `Remove the link of pull request #${n(a.number)} to #${a.id}`, edit_post: `Edit #${a.id}, in place of what it has now: ${[a.title && `title "${a.title}"`, a.body && `text "${s(a.body, 200)}"`].filter(Boolean).join(", ")}`, ask_reporter: `Ask #${a.id}'s reporter for ${(a.needs || []).join(", ")}${a.note ? `: ${s(a.note, 200)}` : ""}`, post: `Post ${a.kind === "bug" ? "a bug" : "an idea"}${a.for ? ` for ${a.for.name}` : ""}: ${s(a.title, 120)}` };
  return t[name] || `${name} #${a.id}`;
}

// Run a call as the person; the tool's name goes into the history
export async function runCall(env, ctx, person, client, name, a) {
  if (name === "post" && a.for) return postFor(env, person, a);
  if (name === "post") {
    const r = await act(env, ctx, person, client, (rq, e) => sendNew(rq, e, new URL(env.ORIGIN + "/board/new")), "/board/new",
      { kind: a.kind === "bug" ? "bug" : "idea", title: s(a.title, TITLE_MAX), body: s(a.body, BODY_MAX), handheld: handhelds().includes(a.handheld) ? a.handheld : "Every handheld",
        found_on: s(a.version || "I don't know", 40), confirm: "new" }, loc => /^\/board\/\d+\?sent=1$/.test(loc));
    const id = r.ok && (r.location.match(/^\/board\/(\d+)/) || [])[1];
    return id ? { done: true, url: `${env.ORIGIN}/board/${id}` } : { error: r.error || "It could not be posted." };
  }
  const d = DEFS[name];
  if (!d || !n(a.id)) return { error: "Not a valid call." };
  // The item must still be where the change makes sense (a draft may be old)
  if (STEP[name]) {
    const r = await env.DB.prepare("SELECT status FROM requests WHERE id = ?").bind(n(a.id)).first();
    if (!r || !STEP[name].includes(r.status)) return { error: r ? `#${n(a.id)} is ${STATUS[r.status] || r.status} now, so this no longer applies.` : "Not found." };
    // Accepting a Draft (moved here from Discord or GitHub) is the Drafts page's Publish
    if (name === "accept" && r.status === "draft") {
      const pub = await act(env, ctx, person, client, (rq, e) => saveDraft(rq, e, n(a.id)), `/board/inbox/${n(a.id)}/draft`, { action: "publish" });
      return pub.ok ? { done: true, url: `${env.ORIGIN}/board/${n(a.id)}` } : { error: pub.error };
    }
  }
  // It turns the mark over, so a draft that waited runs only as it was read
  if (name === "needs_design" && a.on !== undefined) {
    const r = await env.DB.prepare("SELECT needs_design FROM requests WHERE id = ?").bind(n(a.id)).first();
    if (!r) return { error: "Not found." };
    if (!!r.needs_design === a.on) return { error: `#${n(a.id)} ${a.on ? "needs design" : "has its design agreed"} already, so this no longer applies.` };
  }
  if (name === "edit_post") {
    const e = await editOf(env, a, a.was || {});
    if (e.error) return e;
    a = e.a;
  }
  // Done means: the number in the list, as get_item shows it, to that line's id
  if (name === "done_item" && a.tick) {
    const row = await env.DB.prepare("SELECT id FROM done_items WHERE request_id = ? ORDER BY pos, id LIMIT 1 OFFSET ?").bind(n(a.id), n(a.tick) - 1).first();
    if (!row) return { error: "No such line in Done means." };
    a = { ...a, tick: row.id };
  }
  const [fn, path, fields] = d.web(a);
  const r = await act(env, ctx, person, client, fn, path, fields);
  return r.ok ? { done: true, ...(r.code === "linked-already" ? { already: "It was linked already." } : {}), url: `${env.ORIGIN}/board/${n(a.id)}` } : { error: r.error };
}

// Only the values that will run: numbers as numbers, text cut to what runs
export function clean(name, a) {
  const o = {};
  if (a.id !== undefined) o.id = n(a.id);
  if (a.into !== undefined) o.into = n(a.into);
  if (a.number !== undefined) o.number = n(a.number);
  if (a.rel !== undefined) o.rel = a.rel === "part" ? "part" : "fixes";
  for (const k of ["title", "body", "reason", "note", "version", "add"]) if (a[k] !== undefined) o[k] = s(a[k], maxOf(name, k));
  // An edit's check (editOf): compared with the post, never written
  if (name === "edit_post" && a.was) o.was = Object.fromEntries(Object.keys(WORDS).filter(k => a.was[k]).map(k => [k, s(a.was[k], 64)]));
  if (a.other !== undefined) o.other = oneLine(a.other);
  if (a.tick !== undefined) o.tick = n(a.tick);
  if (AREAS.includes(a.area)) o.area = a.area;
  if (typeof a.on === "boolean") o.on = a.on;
  if (Array.isArray(a.needs)) o.needs = a.needs.filter(k => NEEDS[k]);
  if (a.kind !== undefined) o.kind = a.kind === "bug" ? "bug" : "idea";
  if (a.handheld !== undefined) o.handheld = handhelds().includes(a.handheld) ? a.handheld : "Every handheld";
  if (a.for && typeof a.for === "object") o.for = { provider: String(a.for.provider), id: String(a.for.id), name: s(a.for.name, 60), url: s(a.for.url, 300) };
  return o;
}

// A maintainer's post in someone else's name (MCP post's "for"): the account
// it came from, as an import's. Their own at once, with their vote, when they
// signed in with that account; else theirs at their first sign-in. It runs
// only from an approved draft, so it goes on the board as Accepted.
const FOR = { discord: /^\d{15,25}$/, github: /^\d{1,20}$/ };
export function forError(f) {
  if (!f || typeof f !== "object" || !FOR[f.provider]) return "for.provider is discord or github: the accounts that can sign in to the Board.";
  if (!FOR[f.provider].test(String(f.id || ""))) return `for.id is the ${f.provider === "github" ? "GitHub" : "Discord"} account's number.`;
  if (!String(f.name || "").trim()) return "for.name is the name they go by there.";
  if (!/^https:\/\/\S+$/.test(String(f.url || ""))) return "for.url is an https link to where they asked for it.";
  return null;
}
async function postFor(env, person, a) {
  const err = forError(a.for);
  if (err) return { error: err };
  const db = env.DB, f = a.for;
  const who = await db.prepare("SELECT person_id FROM identities WHERE provider = ? AND provider_id = ?").bind(f.provider, f.id).first();
  const id = await createRequest(db, { kind: a.kind === "bug" ? "bug" : "idea", title: cutTitle(a.title), body: s(a.body, BODY_MAX), status: "accepted",
    handheld: handhelds().includes(a.handheld) ? a.handheld : "Every handheld", found_on: a.version ? s(a.version, 40) : undefined,
    person_id: who ? who.person_id : null, origin_provider: f.provider, origin_id: f.id, origin_name: s(f.name, 60), origin_url: s(f.url, 300) });
  if (who) await addVote(db, id, who.person_id);
  await addEvent(db, id, `Posted for ${s(f.name, 60)} by ${person.name}`, person.id);
  await (await import("../meaning.js")).indexRequest(env, id);
  return { done: true, url: `${env.ORIGIN}/board/${id}` };
}
// why: one line beside the draft (ZyperBot's reason), never run
export async function draftIt(env, person, client, name, raw, why = null) {
  let a = clean(name, raw);
  if (name === "close") {
    const c = await closeArgs(env, a);
    if (c.error) return { error: c.error };
    a = c.a;
  }
  // A draft runs only what its page shows: a line and a tick go in one call each
  if (name === "done_item" && a.add && a.tick !== undefined) return { error: "Add a line and tick a line in one call each." };
  if (name !== "post" && !a.id) return { error: "Give the item's number (id)." };
  if (name === "unlink_pr" && !a.number) return { error: "Give the pull request's number." };
  if (name === "link_pr" && !(a.number && ["fixes", "part"].includes(raw.rel))) return { error: "Give the pull request's number, and rel: fixes or part." };
  if (name === "set_area" && !a.area) return { error: `area is one of: ${AREAS.join(", ")}.` };
  // Which way it turns now, so the draft says it
  if (name === "needs_design") {
    const r = await env.DB.prepare("SELECT needs_design FROM requests WHERE id = ?").bind(a.id).first();
    if (!r) return { error: "Not found." };
    a.on = !r.needs_design;
  }
  const waiting = (await env.DB.prepare("SELECT COUNT(*) AS c FROM mcp_drafts WHERE person_id = ? AND status = 'waiting'").bind(person.id).first()).c;
  if (!unlimited(person) && waiting >= MAX_WAITING) return { error: `${MAX_WAITING} drafts already wait for your OK. Approve or drop some on the Board first.` };
  const r = await env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, why, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?) RETURNING id")
    .bind(person.id, client, name, JSON.stringify(a), summary(name, a), n(a.id) || null, why ? oneLine(why) : null, now()).first();
  return { draft: r.id, waiting: `Waiting for your OK: ${env.ORIGIN}/board/inbox/sessions`, summary: summary(name, a) };
}

const tool = (name, d) => ({ name, title: d.title, description: d.description + (d.public === true ? " A maintainer's change waits for their OK as a draft." : ""), input: d.input,
  scope: "write", maint: d.maint, dev: d.dev,
  async run({ env, ctx, person, client, args }) {
    if (!n(args.id)) return { error: "Give the item's number (id)." };
    if (name === "edit_post") return draftEdit(env, person, client, args);
    const long = tooLong(name, args);
    if (long) return long;
    const pub = typeof d.public === "function" ? d.public(args) : d.public;
    if (pub && person.roles.has("maint")) return draftIt(env, person, client, name, args);
    return runCall(env, ctx, person, client, name, args);
  } });

export const WRITES = [
  ...Object.entries(DEFS).map(([k, d]) => tool(k, d)),
  // Only maintainers see the mark (src/urgent.js), so it is no public change:
  // it runs at once, with no draft, and is kept with the tool's name
  { name: "set_urgent", title: "Urgent", scope: "write", maint: true,
    description: `Maintainers: mark an open item urgent, with why, so that its work goes first in the build queue, or take the mark off. Only maintainers see the mark and the reason, in the item's history.`,
    input: obj({ ...ID, on: { type: "boolean", description: "true sets it, false takes it off" }, why: { type: "string", maxLength: WHY_MAX, description: "Why it goes first; needed when on is true" } }, ["id", "on"]),
    async run({ env, person, client, args }) {
      if (!n(args.id)) return { error: "Give the item's number (id)." };
      if (typeof args.on !== "boolean") return { error: "on is true or false." };
      return markUrgent(env, person, client, n(args.id), args.on, args.why);
    } },
  // Nothing that people read as words, and nobody is told: at once too
  { name: "recount", title: "Count an item again", scope: "write", maint: true,
    description: "Maintainers: count an item's votes and its step's date again from its votes and events, and keep the right numbers; for every item with no id. For the alarm kept. Note first what was wrong: the answer names each number that was mended (kept, counted), and a wrong one means a way to write that the triggers miss.",
    input: obj({ ...ID }, []),
    async run({ env, args }) {
      if (args.id !== undefined && !n(args.id)) return { error: "Give the item's number (id), or none for every item." };
      return recount(env.DB, n(args.id) || null);
    } },
  { name: "drop_draft", title: "Drop a draft", scope: "write", maint: true,
    description: "Maintainers: drop one of your tools' drafts that still waits for your OK (the id from drafts), so it never runs.",
    input: { type: "object", properties: { id: { type: "integer", minimum: 1 } }, required: ["id"], additionalProperties: false },
    async run({ env, person, args }) {
      const id = n(args.id);
      if (!id) return { error: "Give the draft's number (id)." };
      const d = await env.DB.prepare("UPDATE mcp_drafts SET status = 'dropped' WHERE id = ? AND person_id = ? AND status = 'waiting' RETURNING id").bind(id, person.id).first();
      if (d) return { dropped: id };
      const was = await env.DB.prepare("SELECT status FROM mcp_drafts WHERE id = ? AND person_id = ?").bind(id, person.id).first();
      return { error: was ? `Draft ${id} is not waiting: ${was.status === "done" ? "it already ran" : "it was dropped"}.` : "No such draft of yours." };
    } },
  { name: "post", title: "Post a bug or idea", scope: "write",
    description: "Post a bug or an idea to New, where anyone with its link can read its title and text at once. First call shows similar items; call again with confirm: true to post. A maintainer's post waits for their OK as a draft. A maintainer can post in someone else's name with for (their Discord or GitHub account): approved, it goes on the board as Accepted and is theirs when they sign in.",
    input: { type: "object", properties: { kind: { type: "string", enum: ["bug", "idea"] }, title: { type: "string", maxLength: TITLE_MAX }, body: { type: "string", maxLength: BODY_MAX },
      handheld: { type: "string" }, version: { type: "string", maxLength: 40 }, confirm: { type: "boolean" },
      for: { type: "object", description: "Maintainers only: post it in someone else's name, so it is theirs when they sign in.",
        properties: { provider: { type: "string", enum: ["discord", "github"] }, id: { type: "string", description: "Their account's number there" },
          name: { type: "string", maxLength: 60 }, url: { type: "string", description: "An https link to where they asked for it" } },
        required: ["provider", "id", "name", "url"], additionalProperties: false } }, required: ["kind", "title"], additionalProperties: false },
    async run({ env, ctx, person, client, args }) {
      const long = tooLong("post", args);
      if (long) return long;
      if (args.for) {
        if (!person.roles.has("maint")) return { error: "Only a maintainer posts in someone else's name." };
        const err = forError(args.for);
        if (err) return { error: err };
      }
      if (!args.confirm) {
        const sim = await findSimilar(env, `${s(args.title, TITLE_MAX)} ${s(args.body, BODY_MAX)}`, handhelds().includes(args.handheld) ? args.handheld : "");
        if (sim.length) return { similar: sim.map(x => ({ id: x.id, title: x.title, url: `${env.ORIGIN}/board/${x.id}` })), next: "If none of these is it, call post again with confirm: true." };
      }
      if (person.roles.has("maint")) return draftIt(env, person, client, "post", args);
      return runCall(env, ctx, person, client, "post", args);
    } },
];
