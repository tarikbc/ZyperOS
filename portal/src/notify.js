// Updates: what a person hears when something they care about moves. Each
// becomes a row (the bell lists them), then goes out the way the person
// signs in: a Discord message from Zyper, or an email.
import { html, redirect, outside } from "./http.js";
import { timeTag } from "./when.js";
import { currentPerson } from "./auth/session.js";
import { page } from "./pages/layout.js";
import { now } from "./db.js";
import { mailOn, sendMail } from "./mail.js";
import { letter, split } from "./letter.js";
import { NEEDS, SETUP_FILE, wantsSetupFile, waitingFor, isAsk, isReminder } from "./asks.js";
import { tr, tk, en, trIn, trStored, negotiate, okLang } from "./i18n.js";

// to: 'reporter' | 'followers' | 'claimers' | a person id | an array of those.
// The person whose action it was is not told about it. The text is stored in
// English (made with en(), src/i18n.js); each person reads it in their own
// language, on the bell and in Zyper's message or the email.
// skip: ids who hear of it another way.
// join: { key, add, text(n) }: a step that comes again and again (logs, one
// file at a time) joins the reader's line for it while they have not seen it
// and it is under JOIN_MS old: its count goes up, its words say so, its time
// moves on, and it is not told again (the bell counts it once; the email,
// still gathering, takes the last words).
const JOIN_MS = 60 * 60000;
export async function notify(env, ctx, requestId, text, { to = "followers", actor = 0, origin = false, join = null, skip = [] } = {}) {
  const db = env.DB, ids = new Set();
  for (const t of [].concat(to)) {
    let rows = [];
    if (t === "reporter") rows = (await db.prepare("SELECT person_id AS id FROM requests WHERE id = ? AND person_id IS NOT NULL").bind(requestId).all()).results;
    else if (t === "followers") rows = (await db.prepare("SELECT person_id AS id FROM follows WHERE request_id = ?").bind(requestId).all()).results;
    else if (t === "claimers") rows = (await db.prepare("SELECT person_id AS id FROM claim_people WHERE request_id = ?").bind(requestId).all()).results;
    else if (typeof t === "number") rows = [{ id: t }];
    rows.forEach(r => ids.add(r.id));
  }
  for (const id of [actor, ...skip]) ids.delete(id);
  // A reporter with no Board account, whose post is linked to their Discord
  // account (Zyper's forms, the imports): a DM with the link, and how to
  // follow it or stop these, only for the steps that pass origin (Accepted,
  // Closed, Merged, Ready to test, Released, an ask: the maintainers' and the
  // releases' own words, never another person's name)
  if (origin) await originHears(env, ctx, requestId, text);
  if (!ids.size) return [];
  const t = now(), add = join ? Math.max(1, join.add || 1) : 1, fresh = [];
  for (const id of ids) {
    if (join) {
      // The count first, in one statement, so two files at once both count
      const j = await db.prepare(`UPDATE updates SET n = n + ?, created_at = ? WHERE id = (SELECT id FROM updates
          WHERE person_id = ? AND request_id = ? AND join_key = ? AND seen = 0 AND created_at > ? ORDER BY id DESC LIMIT 1) RETURNING id, n`)
        .bind(add, t, id, requestId, join.key, t - JOIN_MS).first();
      if (j) { await db.prepare("UPDATE updates SET text = ? WHERE id = ?").bind(join.text(j.n), j.id).run(); continue; }
    }
    fresh.push(id);
  }
  if (fresh.length) {
    await db.batch(fresh.map(id => db.prepare("INSERT INTO updates (person_id, request_id, text, created_at, join_key, n) SELECT ?, ?, ?, ?, ?, ? FROM people WHERE id = ? AND deleted_at IS NULL")
      .bind(id, requestId, join ? join.text(add) : text, t, join ? join.key : null, add, id)));
    ctx.waitUntil(deliver(env, fresh).catch(() => {}));
  }
  return [...ids];
}

async function originHears(env, ctx, id, text) {
  // In the language they wrote it in, as the translation found it
  const o = await env.DB.prepare("SELECT origin_id, lang FROM requests WHERE id = ? AND person_id IS NULL AND origin_provider = 'discord'").bind(id).first();
  if (o) ctx.waitUntil(toOrigin(env, o.origin_id, o.lang, code => `${plain(trStored(text, code))}\n${env.ORIGIN}/board/${id}`).catch(() => {}));
}
async function toOrigin(env, did, lang, says) {
  if (!/^\d{15,25}$/.test(String(did)) || !env.DISCORD_TOKEN) return;
  const code = lang && lang !== "?" ? negotiate(lang) : "en";
  await discordMessage(env, String(did), `${says(code)}\n${trIn(code, "Sign in to the Board with Discord to follow it, or to turn these messages off: {link}", { link: `${env.ORIGIN}/board/signin` })}`);
}

// ---- a release (src/release.js) moves many posts, and a person hears of it
// once. The line of each post is on the bell as it moves; the message or the
// email waits (sent = -1) until all have moved, and lists them.
const RELEASE = "release:", ofRelease = u => (u.join_key || "").startsWith(RELEASE);
export const releaseSays = (v, pre) => (pre ? en("Ready to test in {v}. Install it, then tell us if it works.", { v }) : en("Released in {v}.", { v }));
// The followers' lines of a post's move, for the move's own transaction: while
// it is still in one of the steps of from. v: the release that they wait for
export const moveNotice = (db, id, { text, v = null }, from, t) => db.prepare(`INSERT INTO updates (person_id, request_id, text, created_at, join_key, sent)
  SELECT p.id, r.id, ?, ?, ?, ? FROM requests r JOIN follows f ON f.request_id = r.id JOIN people p ON p.id = f.person_id
  WHERE r.id = ? AND p.deleted_at IS NULL AND r.status IN (${from.map(() => "?").join(",")})`).bind(text, t, v && RELEASE + v, v ? -1 : 0, id, ...from);
// Those of one that waits for no release go now. moved: false when a request that was cut short
// moved it: a reporter with no account may have their message already, so it is not sent again
export async function tellMoved(env, ctx, id, text, moved) {
  const ids = (await env.DB.prepare("SELECT DISTINCT person_id AS id FROM updates WHERE request_id = ? AND sent = 0").bind(id).all()).results.map(r => r.id);
  if (ids.length) ctx.waitUntil(deliver(env, ids).catch(() => {}));
  if (moved) await originHears(env, ctx, id, text);
}
export const heldPeople = async (db, v) => (await db.prepare("SELECT DISTINCT person_id AS id FROM updates WHERE sent = -1 AND join_key = ? ORDER BY person_id").bind(RELEASE + v).all()).results.map(r => r.id);
// One person's message goes now, or their lines wait for the email. What they
// saw on the bell meanwhile is left out
export async function tellRelease(env, pid, v) {
  await env.DB.prepare("UPDATE updates SET sent = seen WHERE person_id = ? AND sent = -1 AND join_key = ?").bind(pid, RELEASE + v).run();
  await deliver(env, [pid]);
}
export const tellOrigin = (env, did, v, posts) => toOrigin(env, did, posts[0].lang, code => (posts.length > 1 ? releaseList(env, code, v, posts, `${env.ORIGIN}/board`)
  : `${plain(trStored(releaseSays(v, posts[0].status === "ready"), code))}\n${env.ORIGIN}/board/${posts[0].id}`));
const releaseTitle = (code, v, n) => (v.includes("-rc.") ? trIn(code, "{v} is ready to test, with news on {n} posts", { v, n }) : trIn(code, "{v} is out, with news on {n} posts", { v, n }));
// Discord takes 2,000 characters
function releaseList(env, code, v, posts, all) {
  let out = plain(releaseTitle(code, v, posts.length)), n = 0;
  for (const p of posts) {
    const line = `\n- [#${p.id}](<${env.ORIGIN}/board/${p.id}>) ${plain(short(p.title || "", 70))}`;
    if (out.length + line.length > 1500) break;
    out += line; n++;
  }
  return `${out}${n < posts.length ? `\n${plain(trIn(code, "More posts have news: {n}.", { n: posts.length - n }))}` : ""}\n${all}`;
}

// How a person hears about what they follow, in words
export async function heardBy(db, personId) {
  const p = await db.prepare(`SELECT p.email, p.notify, (SELECT 1 FROM identities WHERE person_id = p.id AND provider = 'discord') AS discord, ${MAINT} AS maint
    FROM people p WHERE p.id = ?`).bind(personId).first();
  if (!p || !p.notify || p.maint) return null;
  return p.discord ? tk("a Discord message from Zyper") : p.email ? tk("an email") : null;
}

const short = (s, n) => (s.length > n ? s.slice(0, n - 1).trimEnd() + "…" : s);

// Send each person's unsent updates once, on Discord. A message that cannot go
// (no email, messages off) stays on the bell and is never tried again; one for
// an email, or one Discord refuses to someone who has an email, waits for
// mailUpdates() to join it with others.
// updates.sent: 0 waits, 1 is done, a time is when an email took it, -1 waits
// for its release (above).
export async function deliver(env, personIds) {
  const db = env.DB;
  for (const pid of personIds) {
    const p = await personToTell(db, pid);
    if (p && !p.discord && p.email && mailOn(env)) continue;
    const wait = (await db.prepare("SELECT u.id, u.text, u.request_id, u.join_key, r.title, r.status FROM updates u LEFT JOIN requests r ON r.id = u.request_id WHERE u.person_id = ? AND u.sent = 0 ORDER BY u.id").bind(pid).all()).results;
    if (!wait.length) continue;
    // Of two that run at once, each sends what it took
    const taken = new Set((await db.prepare(`UPDATE updates SET sent = 1 WHERE person_id = ? AND sent = 0 AND id IN (${wait.map(() => "?").join(",")}) RETURNING id`).bind(pid, ...wait.map(r => r.id)).all()).results.map(r => r.id));
    const rows = wait.filter(r => taken.has(r.id));
    if (!p || !p.discord) continue;
    // A message for each, but one for all that a release moved
    const messages = [];
    for (const u of rows) { const same = ofRelease(u) && messages.find(m => m[0].join_key === u.join_key); if (same) same.push(u); else messages.push([u]); }
    for (const m of messages) {
      const [u] = m, code = okLang(p.lang), posts = m.filter(x => x.status !== "hidden").map(x => ({ id: x.request_id, title: x.title }));
      let said = true;
      try { said = await discordMessage(env, p.discord, posts.length > 1 ? releaseList(env, code, u.join_key.slice(RELEASE.length), posts, `${env.ORIGIN}/board/updates`) : `${plain(trStored(u.text, code))}\n${env.ORIGIN}/board/${u.request_id}`); }
      catch (e) { console.error("update", u.id, "not sent:", e.message); }
      if (said) continue;
      // Discord would not take it (their messages are closed): this one and the
      // ones after it wait for an email, when there is an address for one
      const left = messages.slice(messages.indexOf(m)).flat().map(r => r.id);
      if (p.email && mailOn(env)) await db.prepare(`UPDATE updates SET sent = 0 WHERE id IN (${left.map(() => "?").join(",")})`).bind(...left).run();
      break;
    }
  }
}

// Who a message may go to: none for one who left, is blocked or turned them
// off. A maintainer has the bell only: Zyper tells the maintainers one thing,
// what ZyperBot cannot decide, in the staff channel (discord.js tellPending).
// SQL on people p
export const MAINT = `EXISTS (SELECT 1 FROM identities m JOIN role_cache rc ON rc.github_id = m.provider_id WHERE m.person_id = p.id AND m.provider = 'github' AND rc.role = 'maint')`;
const personToTell = (db, pid) => db.prepare(`SELECT p.email, p.lang,
    (SELECT provider_id FROM identities WHERE person_id = p.id AND provider = 'discord') AS discord
  FROM people p WHERE p.id = ? AND p.deleted_at IS NULL AND p.notify = 1 AND p.blocked = 0 AND NOT ${MAINT}`).bind(pid).first();

// The updates by email, on the timer (src/index.js): never a flood. One waits
// GATHER for others to join it, a person gets one email in APART at most with
// all that came since, and what they saw on the bell meanwhile is left out.
// Resend's day being full keeps them waiting; past STALE they are old news, a
// release past three times that. Resend's free plan sends 100 a day for all that
// uses the account: A_DAY are the updates', LINKS_A_DAY the sign-in links' (src/auth/email.js).
// A_TICK: with the tick's other jobs, under the 50 requests that Cloudflare gives a call.
const MIN = 60000, GATHER = 10 * MIN, APART = 6 * 60 * MIN, STALE = 24 * 60 * MIN, A_TICK = 10, A_DAY = 40;
export async function mailUpdates(env, at = now()) {
  const db = env.DB;
  if (!mailOn(env)) return;
  await db.prepare(`UPDATE updates SET sent = 1 WHERE sent = 0 AND (seen = 1 OR created_at < CASE WHEN join_key LIKE '${RELEASE}%' THEN ? ELSE ? END)`).bind(at - 3 * STALE, at - STALE).run();
  const due = (await db.prepare(`SELECT person_id AS id FROM updates w WHERE sent = 0 GROUP BY person_id
    HAVING MIN(created_at) <= ? AND (SELECT MAX(sent) FROM updates u WHERE u.person_id = w.person_id) <= ?
    ORDER BY MIN(created_at) LIMIT ?`).bind(at - GATHER, at - APART, A_TICK).all()).results;
  if (!due.length) return;
  // The letters of the last 24 hours: each took its lines at one time of its own
  const went = (await db.prepare("SELECT COUNT(*) AS n FROM (SELECT DISTINCT person_id, sent FROM updates WHERE sent > ?)").bind(at - 24 * 60 * MIN).first()).n;
  for (const { id: pid } of due.slice(0, Math.max(0, A_DAY - went))) {
    const p = await personToTell(db, pid), mine = p && p.email;
    // Taken before it goes, so two ticks never send it twice
    const taken = new Set((await db.prepare("UPDATE updates SET sent = ? WHERE person_id = ? AND sent = 0 RETURNING id").bind(mine ? at : 1, pid).all()).results.map(r => r.id));
    if (!mine || !taken.size) continue;
    const rows = (await db.prepare(`SELECT u.id, u.text, u.request_id, u.join_key, r.title, r.status, r.ready_in, r.released_in, r.handheld, r.board, r.asked, r.asked_note,
      (SELECT name FROM people WHERE id = r.asked_by) AS asker FROM updates u
      JOIN requests r ON r.id = u.request_id WHERE u.person_id = ? AND u.sent = ? AND r.status != 'hidden' ORDER BY u.id DESC`).bind(pid, at).all()).results
      // A question answered meanwhile asks no more
      .filter(r => taken.has(r.id) && (!isAsk(r) || waitingFor(r).length));
    if (!rows.length) continue;
    try { await sendMail(env, { to: p.email, from: { email: "board@zyperos.com", name: "ZyperOS Board" }, ...updateMail(env, okLang(p.lang), rows) }); }
    catch (e) {
      console.error("email of", rows.length, "updates not sent:", e.message);
      if (e.status !== 429) continue;
      await db.prepare("UPDATE updates SET sent = 0 WHERE person_id = ? AND sent = ?").bind(pid, at).run();
      return;
    }
  }
}

// One update is its own letter, a question the one that says what is missing
// and how to get it; more are one letter that lists their posts, the questions
// first, then the newest first, each with what happened to it. A release's
// letter says so in its title, and lists all of them
export function updateMail(env, code, rows) {
  const posts = new Map();
  for (const u of rows) {
    if (!posts.has(u.request_id)) posts.set(u.request_id, { id: u.request_id, title: u.title || "", status: u.status, ready_in: u.ready_in, released_in: u.released_in, link: `${env.ORIGIN}/board/${u.request_id}`, news: [] });
    const p = posts.get(u.request_id), said = trStored(u.text, code);
    if (isAsk(u)) {
      if (!p.ask) p.ask = askWords(u, code);
    } else if (!p.news.includes(said)) p.news.push(said);
  }
  const list = [...posts.values()].sort((a, b) => !!b.ask - !!a.ask), open = p => trIn(code, "Open #{id}", { id: p.id }), answer = trIn(code, "Answer on the Board");
  const stop = link => trIn(code, "To stop these messages: {link}", { link });
  const foot = stop(html`<a href="${env.ORIGIN + "/board/me"}" style="color:inherit">${trIn(code, "your page on the board")}</a>`);
  const end = `${stop(`${env.ORIGIN}/board/me`)}\n`;
  const needsText = a => `${a.note ? `"${a.note}"\n\n` : ""}${a.needs.map(n => `- ${n.label}: ${n.how}`).join("\n")}`;
  const [p] = list, asks = list.filter(x => x.ask).length, n = asks + list.reduce((k, x) => k + x.news.length, 0);
  if (n === 1 && p.ask) {
    const title = trIn(code, "Can you help us with #{id}?", { id: p.id });
    return {
      subject: `${title} ${short(p.title, 70)}`,
      text: `${title}\n${p.ask.lead}\n\n#${p.id} ${p.title}\n\n${needsText(p.ask)}\n\n${p.ask.where}\n${p.link}#ask\n\n${end}`,
      html: letter({ code, origin: env.ORIGIN, title, news: title, body: p.ask.lead, art: "board", posts: [{ ...p, ask: null, bare: true }], ask: p.ask, button: { href: p.link + "#ask", label: answer }, after: p.ask.where, foot }),
    };
  }
  if (n === 1) {
    const [text] = p.news, [news, body] = split(text);
    return {
      subject: `#${p.id} ${short(p.title, 60)}: ${short(news, 70)}`,
      text: `${text}\n\n${p.title}\n${p.link}\n\n${end}`,
      html: letter({ code, origin: env.ORIGIN, title: text, news, body, posts: [{ ...p, news: [] }], button: { href: p.link, label: open(p) }, foot }),
    };
  }
  const release = list.length > 1 && ofRelease(rows[0]) && rows.every(u => u.join_key === rows[0].join_key) ? rows[0].join_key.slice(RELEASE.length) : null;
  const all = `${env.ORIGIN}/board/updates`, title = release ? releaseTitle(code, release, list.length) : trIn(code, "{n} updates on the Board", { n }), body = asks ? trIn(code, "Waiting for your answer: {n}.", { n: asks }) : "";
  const shown = list.slice(0, release ? 40 : 8).map(x => ({ ...x, news: x.news.slice(0, 3), link: x.link + (x.ask ? "#ask" : ""), open: x.ask ? answer : open(x) }));
  const more = list.length > shown.length ? trIn(code, "More posts have news: {n}.", { n: list.length - shown.length }) : "";
  return {
    subject: short(`${title}: ${list.map(x => `#${x.id} ${short(x.title, 40)}`).join(", ")}`, 120),
    text: `${title}\n${body ? body + "\n" : ""}\n${shown.map(x => `#${x.id} ${x.title}\n${x.ask ? `${x.ask.lead}\n${needsText(x.ask)}\n` : ""}${x.news.map(s => `- ${s}\n`).join("")}${x.link}`).join("\n\n")}\n\n${more ? more + "\n" : ""}${all}\n\n${end}`,
    html: letter({ code, origin: env.ORIGIN, title, news: title, body, art: "board", posts: shown, more, button: { href: all, label: trIn(code, "See all your updates") }, foot }),
  };
}

// A question as its letter says it: who asks, their note, and each thing with
// where to find it (the page's own words, but for the Logs part "of this page")
function askWords(u, code) {
  const ks = waitingFor(u), name = u.asker || "ZyperOS";
  return {
    lead: isReminder(u) ? trIn(code, "{name} still waits for your answer.", { name }) : trIn(code, "{name} needs your answer to go on.", { name }),
    note: u.asked_note || "",
    needs: ks.map(k => ({ label: trIn(code, NEEDS[k].label), how: (k === "logs" ? trIn(code, "The Logs part of the page says how to get them.") : trIn(code, NEEDS[k].how)) + (wantsSetupFile(k, u) ? " " + trIn(code, SETUP_FILE) : "") })),
    where: ks.includes("logs") ? trIn(code, "Answer in a comment on the page, and add your logs under Logs.") : trIn(code, "Answer in a comment on the page."),
  };
}

// Names are people's own text: in Zyper's messages they stay plain, never a link
const plain = s => s.replace(/[\\*_~`|>[\]()#-]/g, c => "\\" + c).replace(/:\/\//g, ":​//").replace(/\b(www)\./gi, "$1​.");

// True when Discord took it, false when it answered that it did not; no answer
// in time throws, as it may have arrived
async function discordMessage(env, userId, content) {
  const h = { Authorization: "Bot " + env.DISCORD_TOKEN, "content-type": "application/json" };
  const signal = () => AbortSignal.timeout(Number(env.DISCORD_TIMEOUT_MS) || 5000);
  const ch = await outside(env, "https://discord.com/api/v10/users/@me/channels", { method: "POST", headers: h, body: JSON.stringify({ recipient_id: userId }), signal: signal() });
  if (!ch.ok) return refused(ch);
  const { id } = await ch.json();
  const m = await outside(env, `https://discord.com/api/v10/channels/${id}/messages`, { method: "POST", headers: h, body: JSON.stringify({ content, allowed_mentions: { parse: [] } }), signal: signal() });
  return m.ok || refused(m);
}
const refused = r => { console.log("Discord refused a message:", r.status); return false; };

export async function updatesPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fupdates");
  const rows = (await env.DB.prepare(`SELECT u.text, u.created_at, u.seen, u.request_id, r.title FROM updates u LEFT JOIN requests r ON r.id = u.request_id
    WHERE u.person_id = ? ORDER BY u.created_at DESC, u.id DESC LIMIT 100`).bind(p.id).all()).results;
  await env.DB.prepare("UPDATE updates SET seen = 1 WHERE person_id = ? AND seen = 0").bind(p.id).run();
  return page({ title: tr("Updates"), person: { ...p, unread: 0 }, body: html`<h1>${tr("Updates")}</h1>
${rows.length ? html`<ul class="upd">${rows.map(u => html`<li class="${u.seen ? "" : "unseen"}"><a href="${`/board/${u.request_id}`}"><b>${trStored(u.text)}</b><span>#${u.request_id} ${u.title || ""} · ${timeTag(u.created_at)}</span></a></li>`)}</ul>`
  : html`<p class="sub">${tr("Nothing yet. You hear here when something you follow moves.")}</p>`}` });
}
