// The "For you" lane at the top of the Control Room (src/for-you.js has its
// rows and their order): a row says who waits and since when, the question,
// where it is from and who asks; a press opens it to its facts and buttons.
// A row is a <details>, so it opens with no script, and one is open at a
// time (they share a name). ?row=<id> opens one from a link. With the page's
// script an answered row leaves at once and a notification has its Undo. The rows that
// wait with the maintainer's coordinator first are the same ones in a fold
// under these, out of the count. What was answered is in a fold too, before
// that one: it waits for nobody, and Undo is there while it can be undone.
//
// What the Board itself decides is answered here, with the forms that do it on
// their own pages, and so are a new post and a decision that a session posted
// (src/decisions.js). The rest leads to its place: a session's other question
// to its session, a pull request to GitHub.
import { html, raw } from "../http.js";
import { tr, tk } from "../i18n.js";
import { RANKS, UP_MS, waitsForYou } from "../for-you.js";
import { HOLD_MS } from "../pull-holds.js";
import { draftBox, draftAct, draftWords, toolName } from "../mcp/drafts.js";
import { closeWords } from "../takedown.js";
import { FACTS, SENDS, LATER, LATER_SHORT, LIMITS, UNDO_MS, visible } from "../decisions.js";
import { reviewCard, unlinkedForms } from "../maint.js";
import { NAME as BOT, botSays } from "../zyperbot.js";
import { REPORTER_DAYS, reportSays } from "../zyperbot-queue.js";
import { span, GH, OFF, WAITS, alarmName, alarmSays } from "./control-room.js";
import { KIND as WORD, hhName, go } from "./parts.js";

const TAG = { contributor: tk("Contributor"), line: tk("Holds the line") };
// What the page answers itself is level 1, what only its session may hear is
// level 3. A step on GitHub or on an alarm is no answer of this page
const KIND = { pull: { level: null, answer: "github" }, session: { level: 3, answer: "session" }, draft: { level: 1, answer: "page" },
  post: { level: 1, answer: "page" }, close: { level: 1, answer: "page" }, claim: { level: 1, answer: "page" }, prlink: { level: 1, answer: "page" },
  report: { level: 1, answer: "review" }, publish: { level: 1, answer: "review" }, alarm: { level: null, answer: "alarm" } };
const kindOf = r => (r.kind !== "decision" ? KIND[r.kind] : { level: r.decision.level, answer: r.decision.shown === 3 ? "session" : "page" });
const ASKED = { reply: tk("Reply"), approve: tk("Approval"), choice: tk("Choice"), session: tk("In a session") };
const FACT = { changes: tk("What changes"), breaks: tk("What can break"), touches: tk("Who it touches"), undo: tk("How to undo it") };
const STATE = { answered: tk("Sent to its session"), noted: tk("Sent to its session"), work: tk("In work"), done: tk("Done"), expired: tk("Expired"), withdrawn: tk("Withdrawn") };
// A decision that closed longer ago than this is one line under the rows
const IN_PLACE = 3600000;
// A reply's own answers are the Board's words; any other is its session's
const labelOf = (d, key) => { const a = d.answers.find(x => x.key === key), own = a && [...SENDS, LATER].find(x => x.key === key && x.label === a.label); return own ? tr(own.label) : a ? a.label : key; };
// What was sent, as a label: the answer, or that it was the thoughts alone
const saidOf = d => (d.answer ? labelOf(d, d.answer) : d.answer_note ? tr("Only your thoughts") : "");
// What "Send it and put it away" does, on that answer and on its row once it is answered
const laterSays = r => { const { after, plan, items } = r.decision.later, name = r.pull ? r.pull.author : r.decision.who;
  return plan ? tr("Comes back when {after} is out, or when {name} does something new. Plans {items} for {plan}.", { after, name, items: items.map(i => "#" + i).join(", "), plan }) : tr("Comes back when {after} is out, or when {name} does something new.", { after, name }); };
const FOUR = d => FACTS.filter(k => d.facts[k]).map(k => [tr(FACT[k]), d.facts[k]]);
const factList = list => (list.length ? html`<dl class="facts">${list.map(([a, b]) => html`<div><dt>${a}</dt><dd>${b}</dd></div>`)}</dl>` : "");
const asker = (d, room) => (d.session && room.names.get(d.session)) || toolName(d.client);
const place = url => { const h = new URL(url).hostname; return h === "github.com" ? tr("Open on GitHub") : /(^|\.)discord\.com$/.test(h) ? tr("Open on Discord") : h; };
// GitHub's name and the Board's are the same in every language
const from = kind => (kind === "pull" ? "GitHub" : kind === "session" ? tr("In a session") : kind === "alarm" ? tr("Alarm") : "Board");
// A session that waits with no question of its own: what the app shows there
const ASKS = { permission: tk("It asks for a permission."), form: tk("It waits for a form."), answer: tk("It waits for your answer.") };
const upper = s => s[0].toUpperCase() + s.slice(1);
const sessionName = s => s.title || s.folder || tr("No name");

// The new posts that are drawn: the oldest ones, and one that a link asks for.
// Their words are read for these alone (postDetails in src/maint.js), and kept
// as room.posts and room.reasons
const POSTS_MAX = 30;
export const newPosts = room => room.forYou.filter(r => r.kind === "post");
export const drawnPosts = (room, asked) => newPosts(room).filter((r, i) => i < POSTS_MAX || r.id === asked);
const drawn = room => r => r.kind !== "post" || room.posts.has(r.post.id);
const draftFacts = b => b.drafts.flatMap(x => [[draftAct(x), draftWords(x)], ...(x.why ? [[tr("Why"), x.why]] : []), ...(x.result ? [[tr("Last try"), x.result]] : [])]);

// WAITS is for the middle of a sentence too
const first = s => s.charAt(0).toLocaleUpperCase() + s.slice(1);
const waitFacts = (p, t) => p.waits.map(w => [first(tr(WAITS[w.what])), tr("waits {age}", { age: span(t - w.since) })]);
// What an answer to a row is, for the page's notification (public/board/board.js)
const saysOf = (r, w) => (r.kind === "pull" ? tr("Pull request #{n}", { n: r.pr }) : r.decision && r.decision.reply ? tr("Reply to {name}", { name: w.who }) : w.who);
// A row in words: who, question and its second line, who asks, facts as
// [label, value], a line above the buttons, and its links as [words, address]
function say(r, t, room) {
  switch (r.kind) {
    case "decision": { const d = r.decision, title = asker(d, room);
      return { who: d.who, q: d.question, sub: r.pull ? `#${r.pull.pr} ${r.pull.title}` : d.reply ? tr("To {name}", { name: d.reply.to }) : "", by: title,
        facts: [...(r.pull && !r.quiet ? waitFacts(r.pull, t) : []), ...FOUR(d), ...(d.facts.more || []).map(m => [m.label, m.value]), ...(d.shown === 3 && d.answers.length ? [[tr("Answers it offers"), d.answers.map(a => a.label).join(" · ")]] : [])],
        note: d.shown !== 3 ? "" : [d.level === 2 ? tr("It changes production, or it cannot be undone.") : "", tr("Answer it in its session: {title}.", { title })].filter(Boolean).join(" "),
        links: d.url ? [[place(d.url), d.url]] : [] }; }
    case "pull": return { who: r.author, q: tr("Pull request #{n} waits for: {list}", { n: r.pr, list: r.waits.map(w => tr(WAITS[w.what])).join(", ") }), sub: r.title,
      facts: waitFacts(r, t), links: [[tr("Open on GitHub"), `${GH}pull/${r.pr}`]] };
    case "session": { const s = r.session, title = sessionName(s);
      return { who: title, q: s.ask || (s.state !== "waits" ? upper(s.refused_what ? tr("a step was refused: {what}", { what: s.refused_what }) : tr("a step was refused")) : tr(ASKS[s.why] || ASKS.answer)), by: s.app,
        facts: [...(s.recap ? [[tr("Its last words"), s.recap]] : []), ...(s.answers.length ? [[tr("Answers it offers"), s.answers.join(" · ")]] : []),
          [tr("Can it wait?"), s.blocked ? tr("No, its work stops until you answer.") : tr("Yes, the session says so.")],
          ...(r.rank === 0 ? [[tr("Why it is high"), tr("Its branch is a contributor's pull request.")]] : r.rank === 1 ? [[tr("Why it is high"), tr("A merge train waits behind its job in the build queue.")]] : []),
          ...(s.branch ? [[tr("Branch"), s.branch]] : [])],
        note: s.app ? tr("Answer it in its session: {title}, in {app}.", { title, app: s.app }) : tr("Answer it in its session: {title}.", { title }),
        links: s.pr ? [[tr("Pull request #{n}", { n: s.pr }), `${GH}pull/${s.pr}`]] : [] }; }
    case "draft": { const b = r.box, d = b.drafts[0];
      return { who: b.id ? tr("Item #{n}", { n: b.id }) : tr("A new post"), q: b.drafts.map(draftAct).join(" · "), sub: b.id ? d.item_title || "" : "", by: [...new Set(b.drafts.map(x => toolName(x.client)))].join(", "),
        facts: draftFacts(b), links: b.id ? [[tr("Open the item"), `/board/${b.id}`]] : [] }; }
    case "post": { const p = r.post, x = room.posts.get(p.id), bot = x && x.bot;
      return { who: `${tr(WORD[p.kind])} · ${hhName(p.hh)}`, q: p.title, sub: [bot ? botSays(bot) : "", p.silent ? tr("No answer after {n} days.", { n: REPORTER_DAYS }) : ""].filter(Boolean).join(" "), by: x ? x.name : "",
        facts: [...(bot && (bot.why || bot.error) ? [[BOT, bot.why || bot.error]] : []), ...(r.box ? draftFacts(r.box) : [])], links: [[tr("Open the item"), `/board/${p.id}`]] }; }
    case "close": { const c = r.ask;
      return { who: c.name || tr("The reporter"), q: tr("Asks to close #{id}", { id: c.id }), sub: c.title, facts: [[tr("Why"), tr(closeWords(c, c.close_ask))], ...(c.close_ask_note ? [[tr("Note"), c.close_ask_note]] : [])],
        note: tr("Others share it, so a maintainer decides."), links: [[tr("Open the item"), `/board/${c.id}`]] }; }
    case "claim": return { who: r.claim.names, q: tr("Asks to work on #{id}", { id: r.claim.id }), sub: r.claim.title, facts: [], links: [[tr("Open the item"), `/board/${r.claim.id}`]] };
    case "prlink": return { who: r.link.author_login, q: tr("Pull request #{n} has no Board item", { n: r.link.number }), sub: r.link.title, facts: [[tr("On GitHub"), r.link.state === "merged" ? tr("merged") : tr("open")]],
      note: tr("Link it to the item it works on, or make one from it in the author's name, so everyone sees what is being worked on."), links: [[tr("Open on GitHub"), r.link.url]] };
    case "report": { const x = r.report, read = x.verdict || x.error;
      return { who: x.name, q: tr("{name}'s {v} report", { name: x.name, v: x.version }), sub: `${x.board || x.handheld} · ${read ? reportSays(x) : tr("check it, then count its bones")}`, facts: read && (x.why || x.error) ? [[BOT, x.why || x.error]] : [], links: [[tr("Open the report"), `/board/t/${x.version}/report/${x.id}`]] }; }
    case "publish": return { who: tr("Drafts to publish · {n}", { n: r.n }), q: tr("{n} moved here from Discord and GitHub. Edit each one, then publish it or discard it. Nobody else sees them.", { n: r.n }), facts: [], links: [[tr("Open the drafts"), "/board/control-room/drafts"]] };
    case "alarm": return { who: alarmName(r.alarm), q: upper(r.says), by: r.by, facts: [[tr("The alarm now"), alarmSays(r.alarm, t) || tr("It is on.")]], links: [[tr("Open the alarm"), `#al-${r.alarm.key}`]] };
  }
}

// The buttons that answer here, then the links. The first link is the row's
// main button when nothing answers here
function answers(r, w, room) {
  if (r.kind === "decision") return decide(r, w, room);
  if (r.kind === "post") return post(r, room);
  if (r.kind === "draft") return html`${draftBox(r.box, { lane: true })}<div class="fya">${w.links.map(([l, href]) => go(href, l, "fyl"))}</div>`;
  // A button of the row: the item's own form, which comes back here
  const act = (to, words, pri, decide) => html`<form method="post" action="${to}"><input type="hidden" name="back" value="control-room">${decide ? html`<input type="hidden" name="decide" value="${decide}">` : ""}<button class="${pri ? "btn pri" : "btn"}">${words}</button></form>`;
  if (r.kind === "pull") return pullForm(r, w, room);
  if (r.kind === "prlink") return html`${unlinkedForms(r.link)}<div class="fya">${w.links.map(link)}</div>`;
  const a = r.kind === "close" ? `/board/${r.ask.id}/close-ask` : r.kind === "claim" ? `/board/${r.claim.id}/claim` : "";
  const here = r.kind === "close" ? [act(a, tr("Close it"), true, "close"), act(a, tr("Keep it open"), false, "keep")] : r.kind === "claim" ? [act(`${a}/approve`, tr("Approve"), true), act(`${a}/decline`, tr("Decline"))] : null, main = !here && r.kind !== "session";
  return html`<div class="fya">${here || ""}${w.links.map(([l, href]) => go(href, l, main ? "btn pri" : "fyl"))}</div>`;
}
const link = ([l, href]) => go(href, l, "fyl");
// A new post: its card, where a step that waits for an OK is the first answer
const post = (r, room) => reviewCard(room.posts.get(r.post.id), { reasons: room.reasons, drafts: r.box ? r.box.drafts : [], box: drafts => draftBox({ id: r.post.id, drafts }, { lane: true }), silent: r.post.silent });
// The messages a reply answers, folded; and its text, which is what goes out
const exchange = (d, t) => (d.reply.exchange.length ? html`<details class="fold" id="${`ex-${d.id}`}"><summary>${tr("The exchange, {n} messages", { n: d.reply.exchange.length })}</summary><ol class="exch">${d.reply.exchange.map(m => html`<li${m.me ? raw(' class="me"') : ""}><b>${visible(m.name)}</b>${m.at ? html` <time datetime="${new Date(m.at).toISOString()}">${tr("{age} ago", { age: span(t - m.at) })}</time>` : ""}<p>${visible(m.text)}</p></li>`)}</ol></details>` : "");
const rowsFor = (s, least = 4) => Math.min(16, Math.max(least, s.split("\n").reduce((n, l) => n + 1 + Math.floor(l.length / 90), 0)));
// What the person wrote beside their answer
const thoughts = note => (note ? html`<p class="lbl">${tr("Your thoughts")}</p><blockquote class="exact">${note}</blockquote>` : "");
// The words of a reply that was answered: one text, or a block for each message
const sentWords = d => (d.answer_messages || [d.answer_text]).map((m, i, all) => html`<blockquote class="exact"${d.answer_messages ? html` aria-label="${tr("Message {n} of {all}", { n: i + 1, all: all.length })}"` : ""}>${m}</blockquote>`);
// A reply of several messages: a box for each, which is one message as it goes
// out, under its place among them. One alone has the group's own name.
// public/board/board.js adds the buttons that add, remove and move them; without
// it a box left empty is a message that is not sent
const messageBoxes = (list, field) => html`<div class="msgs" id="${field}" role="group" aria-labelledby="${`${field}-l`}" data-max="${LIMITS.messages}" data-long="${LIMITS.text}"><p class="lbl" id="${`${field}-l`}">${tr("Your reply, as it will be sent")}</p>${list.map((m, i) => html`<div class="msg">${list.length > 1 ? html`<div class="msgh"><label for="${`${field}-${i + 1}`}">${tr("Message {n} of {all}", { n: i + 1, all: list.length })}</label></div>` : ""}<textarea id="${`${field}-${i + 1}`}"${list.length > 1 ? "" : html` aria-labelledby="${`${field}-l`}"`} name="message" rows="${rowsFor(m, 2)}" maxlength="${LIMITS.text}">
${m}</textarea></div>`)}</div>`;
// A decision's own form: the version it shows goes with the answer. The first
// answer is the suggested one, and picked. One of level 2 is confirmed with a
// held button, under what it changes (public/board/board.js), and without that
// button the Board refuses the answer: its first button is one that does
// nothing, so Enter in the form sends nothing either
function decide(r, w, room) {
  const d = r.decision;
  if (d.shown === 3) return w.links.length ? html`<div class="fya">${w.links.map(link)}</div>` : "";
  const held = d.shown === 2, before = d.answer_version, old = before && before < d.version;
  // Taken back: the words are there as they were sent
  const taken = before === d.version, words = d.reply && !d.reply.messages && (taken && d.answer_text ? d.answer_text : d.reply.text), field = `say-${d.id}-${d.version}`;
  return html`${old ? html`<div class="chg"><p>${tr("It changed since your answer, so that answer does not count. Read it again.")}</p><p class="small">${tr("Your answer was: {answer}", { answer: saidOf(d) })}</p>${thoughts(d.answer_note)}${d.answer_text ? html`<details class="fold" id="${`was-${d.id}`}"><summary>${tr("The text of that answer")}</summary>${sentWords(d)}</details>` : ""}</div>` : ""}
<form method="post" action="${`/board/control-room/decisions/${d.id}`}" class="dec" data-undo="${`/board/control-room/decisions/${d.id}/undo`}"><input type="hidden" name="version" value="${d.version}">${d.later && room.sources.github ? html`<input type="hidden" name="seen" value="${room.sources.github.at}">` : ""}${held ? html`<button disabled hidden></button><input type="hidden" name="held" value="">` : ""}
<fieldset class="opts"><legend class="sr">${tr("Your answer")}</legend>${d.answers.map((a, i) => html`<label class="${i ? "opt" : "opt sug"}"><input type="radio" id="${`opt-${d.id}-${d.version}-${a.key}`}" name="answer" value="${a.key}"${i ? "" : raw(" checked")}><span><b${d.later && a.key === LATER.key ? html` data-short="${tr(LATER_SHORT)}"` : ""}>${labelOf(d, a.key)}</b>${i ? "" : html` <span class="tg">${tr("Suggested")}</span>${d.why ? html`<small>${tr("Why: {why}", { why: d.why })}</small>` : ""}`}${d.later && a.key === LATER.key ? html`<small>${laterSays(r)}</small>` : ""}</span></label>`)}</fieldset>
${d.reply && d.reply.messages ? messageBoxes(taken && d.answer_messages && d.answer_messages.length ? d.answer_messages : d.reply.messages, field) : d.reply ? html`<label for="${field}">${tr("Your reply, as it will be sent")}</label><textarea id="${field}" name="text" rows="${rowsFor(words)}" maxlength="${LIMITS.text}">
${words}</textarea>` : ""}<label for="${`own-${field}`}">${tr("Add your thoughts")}</label><textarea id="${`own-${field}`}" name="thoughts" rows="2" maxlength="${LIMITS.thoughts}">
${taken && d.answer_note ? d.answer_note : ""}</textarea>
${held ? html`<div class="gate">${factList(FOUR(d))}<p>${tr("Hold the button for one and a half seconds. A short press does nothing.")}</p><button type="button" class="btn pri hold" data-hold><i></i><span>${tr("Hold: {answer}", { answer: labelOf(d, d.answers[0].key) })}</span></button></div>` : ""}
<div class="fya">${held ? "" : html`<button class="btn pri">${tr("Confirm")}</button>`}<button class="btn quiet" name="only" value="thoughts">${tr("Send only my thoughts")}</button>${w.links.map(link)}</div></form>`;
}
// A contributor's pull request: GitHub is where it is answered, and "Not yet"
// takes it out of this maintainer's lists (src/pull-holds.js). seen: how far
// this page has read
const pullForm = (r, w, room) => html`<form method="post" action="${`/board/control-room/pulls/${r.pr}/hold`}" class="dec" data-undo="${`/board/control-room/pulls/${r.pr}/hold/undo`}"><input type="hidden" name="seen" value="${room.sources.github.at}">
<label for="${`own-pr-${r.pr}`}">${tr("Add your thoughts")}</label><textarea id="${`own-pr-${r.pr}`}" name="thoughts" rows="2" maxlength="${LIMITS.thoughts}">
${r.back === "undone" && r.hold.note ? r.hold.note : ""}</textarea>
<div class="fya">${w.links.map(([l, href]) => go(href, l, "btn pri"))}<button class="btn">${tr("Not yet")}</button></div></form>`;
// Why one that was put away is back: what its author did, or the version that is out
const DID = { pushed: tk("{name} pushed a commit."), wrote: tk("{name} wrote a comment."), asked: tk("{name} asked for a review."), ready: tk("{name} marked it as ready.") };
const putAway = (age, h, why) => (h.until ? tr("You put it away {age} ago. {why}", { age, why }) : tr("You said Not yet {age} ago. {why}", { age, why }));
const BACK = { new: (age, h, p) => putAway(age, h, DID[p.did] ? tr(DID[p.did], { name: p.author }) : tr("Something new came since.")), out: (age, h) => putAway(age, h, tr("{v} is out.", { v: h.until })),
  old: () => tr("You said Not yet more than two weeks ago."), unsent: () => tr("No session took your answer within a day, so the reply did not go out.") };
function heldPull(r, t, asked, room) {
  const w = say(r, t, room), form = `undo-pr-${r.pr}`;
  return html`<details class="fy did k-pull" name="for-you" id="${`fy-${r.id}`}"${asked === r.id ? raw(" open") : ""}><summary><span class="who">${w.who}</span><span class="q">${w.q}<small>${w.sub}</small></span>
<span class="fyt"><b class="said">${tr("Not yet")}</b><button class="undo" form="${form}">${tr("Undo")}</button></span></summary>
<div class="fyb"><p class="fyn">${r.hold.until ? tr("It comes back when {v} is out, or when {name} does something new.", { v: r.hold.until, name: r.author }) : tr("It comes back when {name} does something new, or after two weeks.", { name: r.author })}</p>${thoughts(r.hold.note)}${factList(w.facts)}
<form method="post" action="${`/board/control-room/pulls/${r.pr}/hold/undo`}" id="${form}"></form><div class="fya">${w.links.map(link)}</div></div></details>`;
}
// A decision that was answered stays, quiet, with how far it is.
// Undo is there until its session took the answer
function quiet(r, t, asked, room) {
  const d = r.decision, w = say(r, t, room), undo = ["answered", "noted"].includes(d.now), label = d.now !== "withdrawn" ? saidOf(d) : "";
  const facts = [...(label && d.answer ? [[tr("Your answer"), label]] : []), ...(d.note ? [[tr("Note"), d.note]] : []), ...w.facts];
  return html`<details class="fy did k-decision" name="for-you" id="${`fy-${r.id}`}"${asked === r.id ? raw(" open") : ""}><summary><span class="who">${w.who}</span><span class="q">${w.q}${w.sub ? html`<small>${w.sub}</small>` : ""}</span>
<span class="fyt">${label ? html`<b class="said">${label}</b>` : ""}<span class="${`res is-${d.now}`}">${tr(STATE[d.now])}</span>${undo ? html`<button class="undo" form="${`undo-${d.id}`}">${tr("Undo")}</button>` : ""}</span></summary>
<div class="fyb">${d.now === "expired" ? html`<p class="lv">${tr("No session took your answer within a day, so it does not count any more.")}</p>` : d.later && d.answer === LATER.key && undo ? html`<p class="fyn">${laterSays(r)}</p>` : ""}${factList(facts)}${d.answer_text && label ? html`<p class="lbl">${tr("The exact text")}</p>${sentWords(d)}` : ""}${d.answer_version === d.version ? thoughts(d.answer_note) : ""}${d.reply ? exchange(d, t) : ""}
${undo ? html`<form method="post" action="${`/board/control-room/decisions/${d.id}/undo`}" id="${`undo-${d.id}`}"></form>` : ""}${w.links.length ? html`<div class="fya">${w.links.map(link)}</div>` : ""}</div></details>`;
}
function row(r, t, asked, room) {
  if (r.quiet) return (r.kind === "pull" ? heldPull : quiet)(r, t, asked, room);
  const w = say(r, t, room), rank = RANKS[r.rank], k = kindOf(r), d = r.decision, changed = d && d.answer_version && d.answer_version < d.version;
  // A draft's own form shows its words, once, in their edit box, a post's card
  // all of its own, and a held decision its four facts, above the button
  const facts = r.kind === "draft" || r.kind === "post" ? [] : d && d.shown === 2 ? w.facts.slice(FOUR(d).length) : w.facts;
  return html`<details class="${`fy k-${r.kind}`}" name="for-you" data-says="${saysOf(r, w)}" id="${`fy-${r.id}`}"${asked === r.id ? raw(" open") : ""}><summary><span class="who">${w.who}<small>${tr("waits {age}", { age: span(t - r.since) })}</small></span><span class="q">${w.q}${w.sub ? html`<small>${w.sub}</small>` : ""}${r.up ? html`<small>${tr("It waited more than a day with the coordinator.")}</small>` : ""}${BACK[r.back] ? html`<small>${BACK[r.back](span(t - r.hold.at), r.hold, r.pull || r)}</small>` : ""}</span>
<span class="fyt">${TAG[rank] ? html`<span class="${`tg ${rank}`}">${tr(TAG[rank])}</span>` : ""}${changed ? html`<span class="tg line">${tr("Changed since your answer")}</span>` : ""}<span class="tg">${d ? (ASKED[d.kind] ? tr(ASKED[d.kind]) : "Board") : from(r.kind)}</span>${w.by ? html`<span class="by">${tr("from {name}", { name: w.by })}</span>` : ""}</span></summary>
<div class="fyb">${factList(facts)}${w.note ? html`<p class="${k.answer === "session" ? "lv" : "fyn"}">${w.note}</p>` : ""}${d && d.reply ? exchange(d, t) : ""}${BACK[r.back] ? thoughts(r.hold.note) : ""}${answers(r, w, room)}</div></details>`;
}
// What the lane cannot know now, so that "nothing waits" is never said for a
// source that gave nothing: GitHub, and this maintainer's own silent machines
function gaps(room, me) {
  return [...(room.sources.github ? [] : [tr(OFF.prs)]), ...room.machines.filter(m => m.person_id === me && m.silent).map(m => tr("{name} is silent, so its sessions are not here.", { name: m.name }))];
}
// Everything, or only what is this maintainer's, with how many that leaves out
const pick = room => html`<form method="post" action="/board/control-room/lane" class="showsw" aria-label="${tr("Show")}">${[["all", tr("Everything"), !room.onlyMine], ["mine", tr("Only mine"), room.onlyMine]].map(([k, word, on]) => html`<button name="show" value="${k}" aria-pressed="${on ? "true" : "false"}">${word}</button>`)}</form>${room.forAll ? html`<p class="gap">${tr("Not in this list, for any maintainer: {n}", { n: room.forAll })}</p>` : ""}`;
// also: something waits beside the lane (the apps to decide), so it is not "Nothing waits"
export function lane(room, me, asked, also = false) {
  // A link to a pull request opens the row that it is on
  asked = (room.forYou.find(r => r.pull && r.pull.id === asked) || { id: asked }).id;
  const t = room.now, closed = r => r.quiet && r.decision && r.decision.closed_at && (t - r.decision.closed_at > IN_PLACE || !saidOf(r.decision));
  const rows = waitsForYou(room.forYou), told = room.forYou.filter(r => r.quiet && !closed(r)), aside = room.forYou.filter(r => r.with === "coordinator"), past = room.forYou.filter(closed).sort((a, b) => b.decision.closed_at - a.decision.closed_at), n = rows.length, missing = gaps(room, me);
  // A list of rows, and under it how many new posts it has when not all are drawn
  const list = rs => { const posts = rs.filter(r => r.kind === "post"), shown = posts.filter(drawn(room)).length;
    return html`${rs.filter(drawn(room)).map(r => row(r, t, asked, room))}${shown < posts.length ? html`<p class="count">${tr("The oldest {max} of {total}. The rest show as these are sorted.", { max: shown, total: posts.length })}</p>` : ""}`; };
  return html`<section class="foryou" id="for-you" data-undo="${UNDO_MS}"><div class="fyh"><h2>${tr("For you")} <span class="${n ? "cnt some" : "cnt"}">${n}</span></h2><div class="fresh" data-fresh><span role="status"></span><button type="button" class="btn small" data-refresh>${tr("Refresh")}</button></div><p>${n ? tr("Each one waits for your answer. Contributors come first.") : missing.length || also ? "" : tr("Nothing waits for you.")}${missing.map(x => html` <span class="gap">${x}</span>`)}</p>${pick(room)}</div>
${list(rows)}${told.length ? html`<details class="fold aside" id="fy-answered"${told.some(r => r.id === asked) ? raw(" open") : ""}><summary>${tr("Answered, {n}", { n: told.length })}</summary>${told.map(r => row(r, t, asked, room))}</details>` : ""}${aside.length ? html`<details class="fold aside" id="fy-aside"${aside.some(r => r.id === asked) ? raw(" open") : ""}><summary>${tr("With the coordinator, {n}", { n: aside.length })}</summary><p>${aside.some(r => r.kind !== "report") ? tr("Your coordinator takes these first. One that waits more than a day moves up to you.") : ""} ${aside.some(r => r.kind === "report") ? tr("A test report that ZyperBot could not decide stays here: the coordinator checks it.") : ""}</p>${list(aside)}</details>` : ""}${past.length ? html`<details class="fold past" id="fy-past"${past.some(r => r.id === asked) ? raw(" open") : ""}><summary>${tr("Closed in the last day, {n}", { n: past.length })}</summary><ol class="log">${past.map(({ decision: d }) => html`<li><time datetime="${new Date(d.closed_at).toISOString()}">${span(t - d.closed_at)}</time><span>${d.who}: ${d.question} <b>${d.now === "withdrawn" ? tr(STATE.withdrawn) : saidOf(d)}</b>${d.note ? html` · ${d.note}` : ""}</span></li>`)}</ol></details>` : ""}</section>`;
}

// The rows that wait as data, for the MCP's control_room and coordinator_rows:
// with whom each waits, and when one of the coordinator's moves up
export const laneWords = room => room.forYou.filter(r => !r.quiet).map(r => {
  const w = say(r, room.now, room), k = kindOf(r), s = r.kind === "session" && r.session, d = r.decision;
  return { id: r.id, kind: r.kind, rank: RANKS[r.rank], since: new Date(r.since).toISOString(), who: w.who, question: w.q, ...(w.sub ? { about: w.sub } : {}), from: w.by || null, with: r.with, ...(r.with === "coordinator" && r.kind !== "report" ? { up_at: new Date(r.since + UP_MS).toISOString() } : {}), level: k.level, answered_in: k.answer,
    facts: w.facts.map(([label, value]) => ({ label, value })), url: `/board/control-room?row=${r.id}`,
    ...(r.pr || r.pull ? { pr: r.pr || r.pull.pr } : {}), ...(d ? { decision: d.id, version: d.version, asks: d.kind, answers: d.answers.map(a => a.label), ...(d.session ? { session: d.session } : {}) } : {}), ...(r.post ? { item: r.post.id } : {}), ...(r.box ? { item: r.box.id || null, drafts: r.box.drafts.map(d => d.id) } : {}), ...(r.ask ? { item: r.ask.id } : {}), ...(r.claim ? { item: r.claim.id } : {}), ...(r.link ? { pr: r.link.number } : {}), ...(r.report ? { report: r.report.id } : {}), ...(r.kind === "publish" ? { drafts_to_publish: r.n } : {}), ...(r.alarm ? { alarm: r.alarm.key } : {}),
    ...(s ? { session: s.host || s.session, answers: s.answers, blocked: s.blocked } : {}) };
});
// The contributors' pull requests that wait, and that this maintainer said Not
// yet to: their coordinator leaves them alone too
export const notYet = room => room.forYou.filter(r => r.kind === "pull" && r.quiet).map(r => ({ pr: r.pr, author: r.author, title: r.title, said_at: new Date(r.hold.at).toISOString(), note: r.hold.note, ...(r.hold.until ? { until_version: r.hold.until } : { until: new Date(r.hold.at + HOLD_MS).toISOString() }) }));
