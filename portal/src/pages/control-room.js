// The Control Room's page (src/control-room.js has the line and its rules):
// what waits for the maintainer who looks (src/pages/for-you.js), a strip that
// says if the line runs, the eleven stations in a loop, the open station
// beside them, then the alarms, the machines and the log, and the sessions last.
// Only maintainers see it. The line only reads: every action on it is a link
// to the page that does it today. For you has the Board's own answers.
//
// A station is a plain link (?open=<station>), so it opens with no script;
// public/board/board.js opens it in place and reads the page again each
// minute. words() gives the same words as data, for the MCP's tool.
import { html, raw, redirect } from "../http.js";
import { now } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { workerState, placesOf } from "../worker-machines.js";
import { controlRoomData, stamp, wholeStamp, keepWaits, jobsOf, nameOf, forPerson, atOnce, lightOf, gateMark, STATION_IDS, STAGES } from "../control-room.js";
import { LIMITS, GATE_HALVES, neverRan } from "../machines.js";
import { votesLabel } from "../requests.js";
import { timeTag } from "../when.js";
import { zone } from "../zone.js";
import { page, notFound } from "./layout.js";
import { px, station as art } from "./pixel.js";
import { READS, midnight } from "../reads.js";
import { lane, laneWords, notYet, newPosts, drawnPosts } from "./for-you.js";
import { appQueue } from "./apps.js";
import { appsOn, flaggedCount } from "../apps.js";
import { waitsForYou } from "../for-you.js";
import { postDetails } from "../maint.js";
import { inboxSeen } from "../discord.js";
import { didList, NAME as BOT } from "../zyperbot.js";
import { KIND, hhName, go } from "./parts.js";
import { tr, tk, fw, trStored, lang, locale } from "../i18n.js";


const MIN = 60000;
export const GH = "https://github.com/tarikbc/ZyperOS/";
// How long, in the Board's own words: "now", "12 minutes", "9 hours", "3 days"
export const span = (ms) => { const m = Math.max(0, Math.round(ms / MIN)); return m < 1 ? tr("under a minute") : m < 60 ? tr("{n} minutes", { n: m }) : m < 2880 ? tr("{n} hours", { n: Math.round(m / 60) }) : tr("{n} days", { n: Math.round(m / 1440) }); };
const NONE = tk("No number yet");
// A session's id in short: the app's own prefix off, its first eight characters
const shortId = id => id.replace(/^local_/, "").slice(0, 8);
const pair = (a, b) => tr("{a} of {b}", { a, b });

const NAME = { reports: tk("Reports"), triage: tk("Triage"), backlog: tk("Backlog"), work: tk("Work"), prs: tk("Pull requests"), slots: tk("Build slots"),
  train: tk("Merge train"), main: "main", tests: tk("Test builds"), testers: tk("Testers"), release: tk("Release") };
// The words beside a station's number, by that number
const UNIT = { reports: tk("posts today"), triage: tk("posts wait"), backlog: tk("accepted, nobody on them"), work: tk("items in progress"), prs: tk("open pull requests"),
  slots: tk("jobs wait"), train: tk("pull requests in trains"), main: tk("merges today"), tests: tk("test cards out"), testers: tk("answers awaited") };
// The Merge train's when no train says its pull requests: its number is then of trains
const TRAINS = { run: tk("trains run"), wait: tk("trains wait") };
// Each station's mark (design/pixel/stations): one color with a shaded tone,
// in the text's color. Color on this page is for state: the lamp, the level
// and the card's edge. 2 px a cell on a card, 3 in the open station
const ART = { reports: "reports", triage: "triage", backlog: "backlog", work: "work", prs: "pulls", slots: "slots", train: "train", main: "main", tests: "tests", testers: "testers", release: "release" };
const MODE = { auto: tk("Auto"), assist: tk("Assist"), manual: tk("Manual") };
const MODE_SAYS = { auto: tk("runs alone"), assist: tk("a tool does it, you say yes"), manual: tk("you do it") };
const STAGE = { none: tk("Not started"), claimed: tk("Claimed, no pull request"), draft: tk("Draft pull request"), review: tk("Pull request open"), train: tk("In a train"), merged: tk("Merged"), ready: tk("Ready to test") };
// Why a station has no number: which source gave nothing
export const OFF = { prs: tk("GitHub did not answer yet."), main: tk("GitHub did not answer yet."), tests: tk("GitHub did not answer yet."),
  slots: tk("No machine reports its build slots."), train: tk("No machine reports its trains."), release: tk("No version is planned after the newest release.") };

// What the Board does today on another page: [words, where] with no address
// for a step that is on each item's own page
const ACTS = {
  reports: () => [[tk("Open the newest posts"), "/board?sort=newest"]],
  triage: () => [[tk("Open the drafts from your sessions"), "/board/inbox/sessions"]],
  backlog: () => [[tk("Open the list"), "/board"], [tk("Plan an item for a version"), null], [tk("Claim an item"), null]],
  work: () => [[tk("Open your work"), "/board/me"], [tk("Say Still on it, or let an item go"), null]],
  prs: () => [[tk("Open the pull requests"), GH + "pulls"], [tk("Link a pull request to its item"), null]],
  slots: () => [],
  train: () => [],
  main: () => [[tk("Open the commits"), GH + "commits/main"], [tk("Open GitHub's checks"), GH + "actions"]],
  tests: () => [[tk("Open the releases"), GH + "releases"]],
  testers: () => [[tk("Open the list"), "/board"], [tk("Ask a reporter"), null]],
  release: s => [...(s.f.cut ? [[tk("Open Zyper's Discord page"), "/board/discord"]] : []), ...(s.n ? [[tk("Open the version's page"), `/board/v/${s.n}`]] : []), [tk("Plan an item, or take it out"), null]],
};
// The steps that move a station to Auto: [words, it works today]
const STEPS = {
  reports: [[tk("It runs alone today"), true]],
  triage: [[tk("ZyperBot accepts when it is fairly sure too, with Undo"), true], [tk("A session's comment needs no OK from you"), false]],
  backlog: [[tk("The top ready bug starts by itself when a build slot is free"), false], [tk("The order is votes and age, the next release first"), false]],
  work: [[tk("A claim starts with its session and ends with it"), false], [tk("A branch's name links its pull request to the item"), false]],
  prs: [[tk("Preflight starts when a pull request leaves draft"), false], [tk("A green preflight puts it in the next train"), false]],
  slots: [[tk("It runs alone today, first come first served"), true], [tk("Each job gives its name and its item"), false], [tk("The order is by kind: release, train, preflight, study"), false]],
  train: [[tk("A train starts when 2 to 4 pull requests are ready and no image build runs"), false], [tk("A failed gate takes the guilty pull request out and runs again"), false]],
  main: [[tk("It runs alone today"), true], [tk("A red main opens its own Board item"), false]],
  tests: [[tk("A test build is made each night that has new merges"), false], [tk("A fix for one handheld builds its test card and asks its reporter"), false]],
  testers: [[tk("The Board reminds after 7 days"), true], [tk("Works from 3 testers marks the item as checked"), false]],
  release: [[tk("The release notes write themselves from the merged items"), false], [tk("The steps of release day run as one line, with one OK at the end"), false]],
};
export const ALARM = { queue: tk("Build queue is high"), held: tk("A train is held"), gates: tk("Gates fail"), checks: tk("GitHub's checks are red"), conflicts: tk("Conflicts"),
  contributors: tk("Contributors wait"), review: tk("Review waits"), flaky: tk("A check is not steady"), bot: tk("ZyperBot is stopped"), reporter: tk("A reporter is silent"),
  disk: tk("The disk is low"), machine: tk("A machine is silent"), label: tk("A job's label is wrong"), unplanned: tk("Work has no version"), asks: tk("A session waits for you"), lost: tk("A session is gone"), device: tk("Two sessions on one handheld"), kept: tk("A kept number is wrong"), reads: tk("The day's reads run out"), parts: tk("A release's items stand still"), events: tk("An event from GitHub did not end") };
export const alarmName = a => tr(a.key === "bot" && a.on && a.f.cap ? tk("ZyperBot used its reads") : ALARM[a.key]);
// The alarms that a panel of the page shows, not a station
const PANEL = { asks: "sessions", lost: "sessions", device: "machines", reads: "reads" };
// What a job says it is, and the build queue's classes (src/machines.js)
const JOB = { release: tk("Release build"), train: tk("Merge train"), preflight: tk("Preflight"), checks: tk("Checks"), build: tk("Build"), kit: tk("Test kit"), study: tk("Study") };
const CLASS = { 1: tk("Release builds"), 2: tk("Merge trains"), 3: tk("Work that goes first"), 5: tk("Other declared work"), 0: tk("Everything else") };
// What a contributor waits for from us (src/github.js)
export const WAITS = { run: tk("a run to approve"), review: tk("a review"), answer: tk("an answer") };

// ---- the words of a station: its line when closed, its sentence and readouts when open
const top = x => (x ? `${hhName(x.name)}, ${x.n}` : null);
// How many a maintainer said Not yet to, when there are any
const withHeld = (said, f) => (f.held ? `${said} ${tr("Not yet: {n}.", { n: f.held })}` : said);
function lineOf(s, t) {
  const f = s.f;
  if (s.lamp === "off") return tr(OFF[s.id]);
  switch (s.id) {
    case "reports": case "main": return f.avg == null ? "" : tr("About {n} a day", { n: f.avg });
    case "triage": return tr("ZyperBot read {a} of {b} in the last 24 hours", { a: f.day, b: f.cap });
    case "backlog": return tr("Bugs: {bugs}. Ideas: {ideas}.", f);
    case "work": return tr("{n} have no pull request", { n: f.nopr });
    case "prs": return withHeld(tr("Drafts: {drafts}. Conflicts: {conflicts}.", f), f);
    case "slots": return f.oldJob ? tr("{a} of {b} busy. The oldest waits {age}.", { a: f.busy, b: f.total, age: span(t - f.oldJob) }) : tr("{a} of {b} busy", { a: f.busy, b: f.total });
    case "train": return f.held ? tr("The oldest waits {age}. Gates failed in a row: {n}.", { age: span(t - f.held), n: f.failRun }) : tr("No train waits. Gates failed in a row: {n}.", { n: f.failRun });
    case "tests": return !f.version ? "" : f.rc ? tr("{version} has the test build rc.{n}", { version: f.version, n: f.rc }) : tr("No test build of {version} yet", { version: f.version });
    case "testers": return f.oldAsk ? tr("The oldest ask is {age} old", { age: span(t - f.oldAsk) }) : tr("No ask waits");
    case "release": return f.stopped != null ? tr(STOPPED, { time: utc(f.stopped || null) }) : f.going ? tr("{v} is out. The Board works on its items.", { v: f.out.v }) : f.finalAt ? tr("{version} is out for {age}", { version: f.final, age: span(t - f.finalAt) }) : f.final ? tr("{version} is the newest release", { version: f.final }) : "";
  }
  return "";
}
function sayOf(s, room) {
  const f = s.f;
  if (s.lamp === "off") return tr(OFF[s.id]);
  switch (s.id) {
    case "reports": return tr("Players post bugs and ideas. Nothing waits here.");
    case "triage": return tr("ZyperBot reads each new post first. Ready for you: {ready}. With ZyperBot: {bot}. Waiting for the reporter: {reporter}.", { ready: f.ready, bot: f.withBot, reporter: f.onReporter });
    case "backlog": return tr("Accepted items that nobody started. A person picks what starts next.");
    case "work": return tr("Claimed items. A tool does the work and a person steers it. With no pull request yet: {a} of {b}.", { a: f.nopr, b: s.n });
    case "prs": return withHeld(tr("From contributors, waiting for us: {outside}. In conflict with main: {conflicts}.", f), f);
    case "slots": return tr("Heavy jobs take a build slot: image builds, full checks, a train's gate. Busy: {a} of {b}. Waiting: {n}.", { a: f.busy, b: f.total, n: s.n });
    case "train": return tr("A train takes ready pull requests through the gate together, then merges them. Gates failed in a row: {n}.", { n: f.failRun });
    case "main": return f.red * 2 > f.open ? tr("GitHub's checks are red on {a} of {b} pull requests. With most of them red, the fault is in the checks, not in each pull request.", { a: f.red, b: f.open })
      : tr("A train's gate decides a merge. GitHub's checks are red on {a} of {b} pull requests.", { a: f.red, b: f.open });
    case "tests": return tr("A test card is a build for one bug, for its reporter to try. A test build of the release goes to every tester.");
    case "testers": return tr("Questions to reporters and testers. The Board reminds them after 7 days.");
    case "release": return [...outSays(f, room), ...(f.version ? [tr("Planned items merged: {a} of {b}. With no pull request yet: {n}.", { a: f.done, b: f.total, n: f.nopr })] : [tr(OFF.release)])].join(" ");
  }
  return "";
}
// The release that is out, while its work goes on in parts (src/release.js)
const OUT = { items: tk("The Board moves a few of them each 15 minutes."), close: tk("Its last step is next: the season's end."), letters: tk("Its items moved. The messages to their followers go out now.") };
// After its items a test version has only the messages left: its test run came first
const outStep = o => OUT[o.pre && o.step === "close" ? "letters" : o.step];
const STOPPED = tk("The parts of a release are stopped by hand since {time}.");
function outSays({ out: o, stopped, cut }, room) {
  const held = stopped != null ? [tr(STOPPED, { time: utc(stopped || null) })] : [], posts = cut ? [tr("Posts to #general that may not have arrived: {n}. Look there, then answer on Zyper's Discord page.", { n: cut })] : [];
  if (!o) return [...held, ...posts];
  return [...held, ...posts, ...(o.step === "done" ? [] : [...(o.step === "start" ? [tr("{v} is out. Its items begin to move within 15 minutes.", { v: o.v })] : [tr("{v} is out: {a} of {b} items done.", { v: o.v, a: o.done, b: o.total }), ...(held.length ? [] : [tr(outStep(o))])]), ...(!held.length && room.reads && room.reads.mode ? [tr("This waits until {time}, since the Board saves its database's reads.", { time: utc(midnight(room.now)) })] : [])]),
    ...(o.failed ? [tr("Its last step failed {n} times.", { n: o.failed })] : []),
    ...(o.stuck.length ? [tr("The Board could not move these items of {v}: {list}. To try them again, press Redeliver for the release in the webhook's deliveries on GitHub.", { v: o.v, list: o.stuck.map(id => "#" + id).join(", ") })] : [])];
}
const unitOf = s => (s.id === "release" ? (s.f.going ? tr("{a} of {b} items done", { a: s.f.out.done, b: s.f.out.total }) : s.n ? tr("{a} of {b} merged", { a: s.f.done, b: s.f.total }) : "") : tr((s.id === "train" && TRAINS[s.f.byTrain]) || UNIT[s.id], { n: s.n ?? 0 }));
const ageOr = (at, t) => (at ? span(t - at) : null);
// [label, value]: a value of null shows as "No number yet"
function readouts(s, room) {
  const f = s.f, t = room.now;
  if (s.lamp === "off") return [];
  switch (s.id) {
    case "reports": return [[tr("Bugs and ideas in the last day"), tr("{a} and {b}", { a: f.bugs, b: f.ideas })], [tr("Posts on each of the last 5 days"), f.trend.join(", ")],
      [tr("The handheld with the most posts today"), top(f.top) || tr("None")], [tr("Posts sent from the handheld's {row}", { row: fw("report.row") }), f.tickets]];
    case "triage": return [[tr("Wait for you"), f.ready], [tr("With ZyperBot now"), f.withBot], [tr("Wait for their reporter"), f.onReporter], [tr("Decided by ZyperBot alone this week"), pair(f.acted, f.week)],
      [tr("ZyperBot's steps taken back this week"), f.undone], [tr("ZyperBot reads left now"), f.left], [tr("The oldest post waits"), ageOr(f.oldNew, t) || tr("None")], [tr("Drafts from your sessions"), f.drafts]];
    case "backlog": return [[tr("Bugs with nobody on them"), f.bugs], ...(f.version ? [[tr("Planned for {v}, not started", { v: f.version }), f.planned]] : []), [tr("Need a design first"), f.design],
      [tr("The most wanted"), f.votes == null ? tr("None") : votesLabel(f.votes)], [tr("The handheld with the most"), top(f.top) || tr("None")]];
    case "work": return [[tr("With no pull request"), f.nopr], [tr("With a draft"), f.draft], [tr("With an open pull request"), f.review], [tr("In a train"), f.train], [tr("Merged, wait for a build"), f.merged],
      [tr("With activity today"), f.today], [tr("Quiet for 5 days"), f.quiet], [tr("Work folders with changes not committed"), f.changed]];
    case "prs": return [[tr("From contributors, wait for us"), f.outside], [tr("Yours, with conflicts"), f.mine], [tr("In a train"), f.train], [tr("Drafts"), f.drafts], [tr("With no Board item"), f.noItem],
      [tr("The oldest is open for"), ageOr(f.oldest, t) || tr("None")]];
    case "slots": return [[tr("Busy slots"), pair(f.busy, f.total)], [tr("The oldest job waits"), ageOr(f.oldJob, t) || tr("None")], [tr("Jobs that want more than one slot"), f.all], [tr("Jobs that wait more than 2 hours"), f.late],
      [tr("Jobs with no name"), f.noname], [tr("Free disk"), f.disk == null ? null : tr("{n} GB", { n: f.disk })]];
    case "train": return [[tr("Gates passed, of the last {n}", { n: f.gates }), f.gates ? f.pass : null], [tr("Gates failed in a row"), f.gates || f.failRun ? f.failRun : null],
      [tr("The check that fails most"), f.flaky ? tr("{check}, {n} times", { check: f.flaky.check.replace(/^check-/, ""), n: f.flaky.n }) : tr("None")]];
    case "main": return [[tr("Merges on each of the last 5 days"), f.trend.join(", ")], [tr("Pull requests with red checks"), pair(f.red, f.open)],
      [tr("Usual time from opened to merged"), f.cycleH == null ? null : tr("{n} hours", { n: f.cycleH })], [tr("Checks that run on GitHub now"), f.running]];
    case "tests": return [[tr("Test cards out"), s.n], [tr("Items merged that wait for a build"), f.wait], ...(f.version ? [[tr("Test build of {v}", { v: f.version }), f.rc ? `rc.${f.rc}` : tr("None yet")]] : [])];
    case "testers": return [[tr("Asks with no answer"), s.n], [tr("The oldest ask"), ageOr(f.oldAsk, t) || tr("None")], [tr("Asked by ZyperBot"), f.onReporter], [tr("Test reports to check"), f.reports]];
    case "release": return [...(f.out ? [[tr("Items of {v} done", { v: f.out.v }), pair(f.out.done, f.out.total)], [tr("Need a person"), f.out.stuck.length]] : []), ...(f.out && f.out.people ? [[tr("Messages still to go"), f.out.people]] : []), ...(!f.version ? [] : STAGES.slice().reverse().filter(st => f.stages[st]).map(st => [tr(STAGE[st]), f.stages[st]])),
      ...(!f.version ? [] : [[tr("At this pace, the rest is merged in"), f.paceDays == null ? null : tr("about {n} days", { n: f.paceDays })]])];
  }
  return [];
}
// What is in a station now: { title, meta, href } rows
function rowsOf(id, room) {
  const t = room.now, item = n => `/board/${n}`, pull = n => `${GH}pull/${n}`;
  const ago = at => tr("{age} ago", { age: span(t - at) });
  // Whose a job is, beside its words: its session, and if it is in the priority lane
  const owner = r => ({ ...(r.session ? { session: r.session } : {}), ...(r.lane ? { lane: r.lane } : {}) });
  return room.rows[id].map(r => {
    switch (id) {
      case "reports": return { title: r.title, meta: `#${r.id} · ${ago(r.at)}`, href: item(r.id) };
      case "triage": return { title: r.title, meta: `#${r.id} · ${tr("waits {age}", { age: span(t - r.at) })}`, href: item(r.id) };
      case "backlog": return { title: r.title, meta: `#${r.id} · ${tr(KIND[r.kind])} · ${votesLabel(r.votes)}`, href: item(r.id) };
      case "work": return { title: r.title, meta: `#${r.id} · ${tr("quiet for {age}", { age: span(t - r.at) })}`, href: item(r.id) };
      case "prs": return { title: r.title, meta: `#${r.pr} · ${r.conflict ? tr("in conflict with main") : tr("by {name}", { name: r.author })}`, href: pull(r.pr), ...(r.waits_for ? { waits: tr("waits for: {what}, {age}", { what: tr(WAITS[r.waits_for]), age: span(t - r.since) }) } : {}) };
      case "slots": return r.what != null ? { title: r.who || tr("No name"), code: r.what, meta: tr("runs in {n} slots, {age}", { n: r.slots, age: span(t - r.since) }), ...owner(r), kind: r.kind, pr: r.pr, item: r.item }
        : { title: r.who || tr("No name"), meta: `${tr("{n} jobs wait", { n: r.n })} · ${span(t - r.since)}`, ...owner(r) };
      case "train": return r.check ? { title: r.check, meta: tr("failed in {n} gates", { n: r.n }) }
        : { title: r.what, code: r.prs.map(n => "#" + n).join(" "), meta: [trainSays(r, t), trainEnds(r, at => utc(at)), trainRests(r)].filter(Boolean).join(" · "), ...owner(r), ...(r.held ? { held: r.held } : {}) };
      case "main": return { title: r.title, meta: `#${r.pr} · ${ago(r.at)}`, href: pull(r.pr) };
      case "tests": return { title: r.card, meta: ago(r.at) };
      case "testers": return { title: r.title, meta: `#${r.id} · ${tr("asked {age} ago", { age: span(t - r.at) })}`, href: item(r.id) };
      case "release": return { title: r.title, meta: `#${r.id} · ${tr(STAGE[r.stage])}`, href: item(r.id) };
    }
    return { title: "" };
  });
}
// What holds a train that waits: the job at the head of the queue
const heldSays = (h, t) => tr("Behind {name}: it waits {age} and wants {n} slots.", { name: h.folder || h.what || tr("No name"), age: span(t - h.since), n: h.slots });
const WRONG = { votes: tk("#{id}, votes: {a}, counted {b}"), comments: tk("#{id}, comments: {a}, counted {b}"), looking: tk("#{id}, interested: {a}, counted {b}"), fixed: tk("#{id}, fix merged: {a}, by its pull requests {b}"),
  step: tk("#{id}, step since {a}, by its events {b}") };
const utc = at => (at == null ? "–" : new Date(at).toISOString().slice(0, 16).replace("T", " ") + " UTC");
// Work with no version that the alarm does not count, on or off: how many, and why
export const leftSays = left => (left && left.reporter + left.volunteers + left.later
  ? tr("Not counted. Waits for its reporter: {reporter}. With a volunteer: {volunteers}. For a later version: {later}.", left) : "");
// GitHub's code for it, its first part, only while GitHub can send it again
const eventSays = (e, t) => `#${e.pr} ${e.action}, ${e.byHand ? "" : `${e.id.slice(0, 8)}, `}${span(t - e.since)}`;
// The events that only a person can end, in the Pull requests station
const byHandList = room => { const l = room.alarms.find(a => a.key === "events").f.list.filter(e => e.byHand);
  return l.length ? html`<div><h3>${tr("To set right by hand")}</h3><ul class="minis tight">${l.map(e => html`<li><form method="post" action="/board/control-room/events/done" class="mini"><input type="hidden" name="key" value="${e.key}">${go(`${GH}pull/${e.pr}`, html`<span class="ti">${eventSays(e, room.now)}</span>`)}<button class="btn small">${tr("Done by hand")}</button></form></li>`)}</ul></div>` : ""; };
export function alarmSays(a, t) {
  const f = a.f;
  switch (a.key) {
    case "queue": return tr("{n} jobs wait", { n: f.n });
    case "held": case "reporter": return tr("for {age}", { age: span(t - f.since) });
    case "gates": return tr("{n} in a row", { n: f.n });
    case "checks": return tr("on {a} of {b} pull requests", { a: f.red, b: f.open });
    case "contributors": return tr("Runs to approve: {runs}. Reviews: {reviews}. Answers: {answers}. The oldest waits {age}.", { runs: f.runs, reviews: f.reviews, answers: f.answers, age: span(t - f.since) });
    case "conflicts": return tr("{n} pull requests", { n: f.n });
    case "review": return tr("Posts: {ready}. Drafts: {drafts}.", f);
    case "flaky": return tr("{check}, {n} times", { check: f.check.replace(/^check-/, ""), n: f.n });
    case "disk": return tr("{n} GB free", { n: f.gb });
    case "machine": return f.name;
    case "device": return tr("{name}: {list}", { name: f.name, list: f.sessions.map(s => s.title || tr("a session")).join(", ") });
    case "asks": return tr("{n} sessions, the longest {age}", { n: f.n, age: span(t - f.since) });
    case "lost": return tr("{n} sessions stopped at work", { n: f.n });
    case "unplanned": return tr("{n} items in progress", { n: f.n });
    // The first three, with both values; the MCP's tool has them all
    case "kept": return f.wrong.slice(0, 3).map(w => (w.what === "step" ? tr(WRONG.step, { id: w.id, a: utc(w.kept), b: utc(w.counted) }) : tr(WRONG[w.what], { id: w.id, a: w.kept, b: w.counted }))).join("; ") + (f.wrong.length > 3 ? ` +${f.wrong.length - 3}` : "");
    // The first three; the MCP's tool has them all
    case "events": return [[e => !e.byHand, tk("{list}. Press Redeliver for it on GitHub, in the webhook's Recent Deliveries.")], [e => e.byHand && !e.bones, tk("{list}. GitHub cannot send it again. Set the link or the item by hand, then press Done by hand.")],
      [e => e.bones, tk("{list}. Only the author's bones are missing. Link the pull request to its item again by hand: that pays them.")]].map(([of, says]) => [f.list.filter(of), says]).filter(([l]) => l.length)
      .map(([l, says]) => tr(says, { list: l.slice(0, 3).map(e => eventSays(e, t)).join("; ") + (l.length > 3 ? ` +${l.length - 3}` : "") })).join(" ");
    case "parts": return tr("{v}: {a} of {b} items done, nothing new for {age}", { v: f.v, a: f.done, b: f.total, age: span(t - f.since) });
    // The API refused its key or its model; "" when the day's reads are spent
    case "bot": return f.cap ? tr("{name} read {a} of {b} in the last 24 hours. It goes on when the oldest of them is a day old. Until then, new posts wait for a person.", { name: BOT, a: f.day, b: f.cap }) : f.why ? tr("{name} stopped: the API refused its key or its model ({why}). It tries again each 15 minutes.", { name: BOT, why: f.why }) : "";
    case "reads": return tr("{n} million rows read, of {all} million", { n: million(f.rows), all: million(READS.plan) });
    case "label": return tr("{n} jobs of session {id}", { n: f.n, id: shortId(f.session) });
  }
  return "";
}

// The line as words: what the page shows, for a tool that reads it as data
export function words(room) {
  const t = room.now;
  return {
    stations: room.stations.map(s => ({ id: s.id, name: tr(NAME[s.id]), mode: tr(MODE[s.mode]), lamp: s.lamp, value: s.n, unit: unitOf(s), line: lineOf(s, t), says: sayOf(s, room),
      for_you: s.hands || 0, readouts: readouts(s, room).map(([label, value]) => ({ label, value: value == null ? tr(NONE) : value })), now: rowsOf(s.id, room).map(r => ({ title: r.title, ...(r.code ? { what: r.code } : {}), note: r.meta, ...(r.session ? { session: r.session } : {}), ...(r.lane ? { lane: r.lane } : {}), ...(r.held ? { held_by: heldSays(r.held, t) } : {}), ...(r.href ? { url: r.href } : {}) })) })),
    alarms: room.alarms.map(a => ({ key: a.key, title: alarmName(a), on: a.on, level: a.level, station: a.st, detail: a.on ? alarmSays(a, t) : "",
      machine: (room.machines.find(m => m.id === a.machine) || {}).name || null, since: a.since ? new Date(a.since).toISOString() : null, taken_by: a.taken_by, taken_client: a.taken_client, note: a.note, ...(a.key === "unplanned" ? { items: room.unplanned, not_counted: { waits_for_reporter: a.f.left.reporter, with_a_volunteer: a.f.left.volunteers, for_a_later_version: a.f.left.later } } : {}),
      ...(a.key === "device" ? { device: a.f.name } : {}), ...(a.key === "events" && a.on ? { events: a.f.list.map(e => ({ pull_request: e.pr, action: e.action, delivery: e.id, since: new Date(e.since).toISOString(), ...(e.byHand ? { by_hand: true, missing: e.bones ? "only the author's bones" : "a link, or an item's step" } : {}) })) } : {}), ...(a.key === "kept" && a.on ? { wrong: a.f.wrong.map(w => (w.what === "step" ? { ...w, kept: utc(w.kept), counted: utc(w.counted) } : w)) } : {}), ...(a.f.sessions ? { sessions: a.f.sessions.map(s => ({ title: s.title, since: new Date(s.since).toISOString(), ...(s.kind ? { kind: s.kind } : {}) })) } : {}) })),
    line: room.held ? tr("The line is held at {station}", { station: tr(NAME[room.held.id]) }) : room.warned ? tr("The line runs, with warnings") : tr("The line runs"),
    runs_alone: room.autoN, next_release: room.version,
  };
}

// ---- the page's parts
function cells(s) {
  if (s.id === "release") return s.lvl == null ? "" : s.f.going ? relBar(s.f.out.done, s.f.out.total, tr("{a} of {b} items done", { a: s.f.out.done, b: s.f.out.total })) : relCells(s.room);
  if (s.lvl == null) return html`<span class="cells off" aria-hidden="true">${Array.from({ length: 10 }, () => raw("<i></i>"))}</span>`;
  const n = 10, full = Math.max(s.lvl > 0 ? 1 : 0, Math.min(n, Math.round(s.lvl * n))), mark = Math.min(n - 1, Math.round(s.hi * n));
  return html`<span class="cells" role="img" aria-label="${tr("Level: {n}% of its limit", { n: Math.round(Math.min(1, s.lvl) * 100) })}">${Array.from({ length: n }, (_, i) => raw(`<i class="${i < full ? "f" : ""}${i === mark ? " lim" : ""}"></i>`))}</span>`;
}
// The release's bar: blocks of a fixed number, as every station's, so they fit
// their card whatever the version holds. The merged items' share is filled:
// one block for the first item, and the last one only when all are merged
const REL_BLOCKS = 20;
export const relBlocks = (done, all) => (!done || !all ? 0 : done >= all ? REL_BLOCKS : Math.max(1, Math.min(REL_BLOCKS - 1, Math.round(done * REL_BLOCKS / all))));
const relBar = (done, all, says) => html`<span class="cells rel" role="img" aria-label="${says}">${Array.from({ length: REL_BLOCKS }, (_, i) => raw(`<i class="${i < relBlocks(done, all) ? "f" : ""}"></i>`))}</span>`;
const relCells = room => relBar(room.top.done, room.top.rel.length, tr("{a} of {b} items merged", { a: room.top.done, b: room.top.rel.length }));
const cols = days => { const max = Math.max(1, ...days.map(d => d.n)); return html`<span class="cols" aria-hidden="true">${days.map(d => raw(`<i style="height:${Math.max(8, Math.round(d.n * 100 / max))}%"></i>`))}</span>`; };
const pipe = (state, cls = "") => raw(`<i class="pipe ${state}${cls ? " " + cls : ""}" aria-hidden="true"></i>`);
const modeChip = s => html`<span class="${"md " + s.mode}">${tr(MODE[s.mode])}</span>`;
const big = s => (s.n == null ? "–" : String(s.n));

function station(s, room, open) {
  const on = open === s.id;
  return html`<a class="${`st ${s.lamp}${on ? " sel" : ""}`}" href="${on ? "/board/control-room" : `/board/control-room?open=${s.id}`}" data-st="${s.id}" aria-expanded="${on ? "true" : "false"}">
<span class="hd">${art(ART[s.id], 2)}<span class="nm">${tr(NAME[s.id])}</span><i class="lamp"></i></span>
<span class="num"><b>${big(s)}</b><span class="u">${s.lamp === "off" ? tr(NONE) : unitOf(s)}</span></span>
${cells({ ...s, room })}<span class="sb">${lineOf(s, room.now)}</span>${s.id === "slots" && room.light ? html`<span class="sb">${tr("Light places: {a} of {b} busy. Waiting: {n}.", { a: room.light.running.length, b: room.light.slots, n: room.light.waits })}</span>` : ""}
<span class="ft">${modeChip(s)}${s.hands ? html`<span class="you">${tr("{n} for you", { n: s.hands })}</span>` : ""}</span></a>`;
}
function deck(room, open) {
  const st = id => station(room.by[id], room, open), S = room.by;
  const upper = ["reports", "triage", "backlog", "work", "prs", "slots"], lower = ["train", "main", "tests", "testers"];
  return html`<section class="deck"><div class="dkh"><h2>${tr("The line")}</h2><p>${tr("From a player's report to a release, and back.")}</p>
<p class="lg"><b>${tr("{a} of {b} stations run alone.", { a: room.autoN, b: room.stations.length })}</b>${["auto", "assist", "manual"].map(m => html`<span><span class="${"md " + m}">${tr(MODE[m])}</span>${tr(MODE_SAYS[m])}</span>`)}</p></div>
<div class="line loop">
${upper.map((id, i) => html`<div class="c" style="${`grid-area:1/${i * 2 + 1};order:${i * 2}`}">${st(id)}</div>${i < 5 ? html`<div class="c p" style="${`grid-area:1/${i * 2 + 2};order:${i * 2 + 1}`}">${pipe(S[id].out)}</div>` : ""}`)}
<div class="c pv" style="grid-area:2/11;order:11">${pipe(S.slots.out, "v")}</div>
${lower.map((id, i) => html`<div class="c" style="${`grid-area:3/${11 - i * 2};order:${12 + i * 2}`}">${st(id)}</div><div class="c p" style="${`grid-area:3/${10 - i * 2};order:${13 + i * 2}`}">${pipe(S[id].out, "rev")}</div>`)}
<div class="c" style="grid-area:3/1/4/4;order:20">${st("release")}</div>
<div class="c pv back" style="grid-area:2/1;order:21">${pipe(S.release.out, "v rev")}<span class="ret">${tr("Players use it, and report")}</span></div></div></section>`;
}
function strip(room) {
  const h = room.held, rel = room.top.rel, posts = room.top.posts, merges = room.top.merges;
  return html`<section class="crtop">
<div class="${`cell state ${h ? "bad" : room.warned ? "warn" : "ok"}`}"><i class="lamp"></i><div><b>${h ? tr("The line is held at {station}", { station: tr(NAME[h.id]) }) : room.warned ? tr("The line runs, with warnings") : tr("The line runs")}</b>
<span>${h ? sayOf(h, room) : room.warned ? tr("A lamp is amber. No station holds the line.") : tr("Every station is inside its limits.")}</span></div></div>
<div class="cell relc"><span class="k">${tr("Next release")}</span>${room.version ? html`<div class="relrow"><b>${room.version}</b><span>${tr("{a} of {b} items merged", { a: room.top.done, b: rel.length })}</span></div>${relCells(room)}` : html`<div class="relrow"><span>${tr(OFF.release)}</span></div>`}</div>
<div class="cell ro"><span class="k">${tr("In today")}</span><div class="nrow"><span class="n"><b>${posts.at(-1).n}</b><span class="u">${tr("posts", { n: posts.at(-1).n })}</span></span>${cols(posts)}</div></div>
<div class="cell ro"><span class="k">${tr("Out today")}</span>${merges ? html`<div class="nrow"><span class="n"><b>${merges.at(-1).n}</b><span class="u">${tr("merges", { n: merges.at(-1).n })}</span></span>${cols(merges)}</div>` : html`<div class="nrow"><span class="n"><b>–</b><span class="u">${tr(NONE)}</span></span></div>`}</div></section>`;
}
// A job's session, short, with the whole id on its title, and the priority lane's mark
// Its title when the machine's sessions say it
const sessionTag = (r, room) => { const name = room && r.session && room.names.get(r.session); return name ? html`<span class="sname" title="${name}">${name}</span>` : r.session ? html`<span class="ses" title="${r.session}">${tr("session {id}", { id: shortId(r.session) })}</span>` : ""; };
const laneTag = r => (r.lane ? html`<span class="lane">${tr("Priority")}</span>` : "");
// What a job is and what it serves, each a link
const servesTags = r => (r.kind || r.pr || r.item ? html`<span class="tags">${r.kind ? html`<span>${tr(JOB[r.kind])}</span>` : ""}${r.pr ? go(`${GH}pull/${r.pr}`, tr("Pull request #{n}", { n: r.pr })) : ""}${r.item ? go(`/board/${r.item}`, tr("Item #{n}", { n: r.item })) : ""}</span>` : "");
// The jobs that wait, by class in the queue's order, each class with its
// longest wait; then those on hold, each with the end of its hold
function classList(room) {
  const t = room.now;
  return html`<h3>${tr("Waiting, by class")}</h3>${room.classes.length ? room.classes.map(c => html`<div class="qc"><p><b>${tr(CLASS[c.class])}</b> ${tr("{n} jobs wait", { n: c.n })} · ${tr("the longest {age}", { age: span(t - c.since) })}</p><ul class="minis tight">${c.jobs.map(j =>
    html`<li><span class="mini"><span class="ti">${j.who || tr("No name")}${laneTag(j)}${servesTags(j)}</span><span class="minimeta">${j.n > 1 ? html`${tr("{n} jobs wait", { n: j.n })} · ` : ""}${span(t - j.since)} ${sessionTag(j, room)}</span></span></li>`)}</ul></div>`) : html`<p class="none">${tr("No job waits.")}</p>`}${room.unlisted > 0 ? html`<p class="none">${tr("{n} more jobs wait that the report does not list", { n: room.unlisted })}</p>` : ""}
${room.holds.length ? html`<h3>${tr("On hold")} <span class="cnt">${room.holds.length}</span></h3><ul class="minis tight">${room.holds.map(j =>
    html`<li><span class="mini"><span class="ti">${j.who || tr("No name")}<code>${j.what}</code>${servesTags(j)}</span><span class="minimeta">${tr("until {time}", { time: timeTag(j.until) })} ${sessionTag(j, room)}</span></span></li>`)}</ul>` : ""}`;
}
// The trains, first in their open station: each with its state, its end and its
// pull requests, the one that runs first, then in the queue's order
const STAGE_NOW = { preflight: tk("quick checks"), check: tk("all checks"), linux: tk("checks on Linux"), merge: tk("merges now"), cause: tk("looks for what failed") };
const trainSays = (r, t) => (r.state === "running" ? [tr("runs for {age}", { age: span(t - r.since) }), r.stage ? tr(STAGE_NOW[r.stage]) : ""].filter(Boolean).join(", ") : tr("waits {age}", { age: span(t - r.since) }));
const trainEnds = (r, time) => (r.eta ? (r.late ? tr("Later than usual. Ends about {time}", { time: time(r.eta) }) : tr("Ends about {time}", { time: time(r.eta) })) : r.late ? tr("Later than usual") : "");
// A train that runs no gate of its own, with the numbers of the one it rests on
const trainRests = r => (r.rests ? `${tr(GATE.kept)} · ${gateRan(r.rests)}` : "");
// The dot stays with the words before it where the line breaks
const byline = (words, tag) => html`<p class="trs">${words}${tag ? html`\u00a0· ${tag}` : ""}</p>`;
function trainList(room) {
  const t = room.now, list = room.rows.train.filter(r => !r.check);
  return html`<div class="trains"><h3>${tr("Trains")} <span class="cnt">${list.length}</span></h3>${list.length ? html`<ol>${list.map(r => { const ends = trainEnds(r, timeTag);
    return html`<li class="${r.state === "running" ? "tr run" : "tr"}"><div class="trh"><i class="lamp"></i><b>${r.what}</b>${laneTag(r)}${ends ? html`<span class="${r.late ? "eta late" : "eta"}">${ends}</span>` : ""}</div>
${byline(trainSays(r, t), sessionTag(r, room))}${r.rests ? byline(trainRests(r)) : ""}${r.held ? byline(heldSays(r.held, t), sessionTag(r.held, room)) : ""}
${r.pulls.length ? html`<ul>${r.pulls.map(p => html`<li>${go(`${GH}pull/${p.n}`, html`<span class="trn">#${p.n}</span><span>${p.title}</span>`)}</li>`)}</ul>` : html`<p class="trs">${tr("Its pull requests are not known.")}</p>`}</li>`; })}</ol>` : html`<p class="none">${tr("No train runs or waits.")}</p>`}</div>`;
}
// The newest gates in the open Merge train station: each with its kind, and
// how many of the checks that each half had to run did run. None is listed when
// no report says a kind
const GATE = { full: tk("Full gate"), kept: tk("Rests on an earlier gate"), "no-docker": tk("The Mac's half alone") };
const GATE_MARK = { ok: tk("Passed"), bad: tk("Failed"), "": tk("Not counted") };
const HALF = { macOS: "Mac", Ubuntu: "Ubuntu" };
const GATES_SHOWN = 5;
const gateName = g => (g.kind ? tr(GATE[g.kind]) : tr("A gate of an unknown kind"));
function gateRan(g) {
  if (!g.halves) return tr("How many checks ran is not known.");
  return GATE_HALVES.filter(k => k === "macOS" || g.kind !== "no-docker").map(k => { const h = g.halves[k];
    return !h ? tr("{half}: not known", { half: HALF[k] }) : [tr("{half}: ran {a} of {b}", { half: HALF[k], a: h.ran, b: h.listed }), h.left_out ? tr("{n} left out on purpose", { n: h.left_out }) : ""].filter(Boolean).join(", "); }).join(" · ");
}
// The checks that never ran, the first three by name
function gateNever(g) {
  const halves = Object.values(g.halves || {}).filter(Boolean), n = halves.reduce((a, h) => a + (h.missing_n ?? Math.max(0, neverRan(h))), 0), names = [...new Set(halves.flatMap(h => h.missing || []))].slice(0, 3);
  return !n ? "" : names.length ? tr("Never ran: {list}", { list: names.join(", ") + (n > names.length ? ` +${n - names.length}` : "") }) : tr("{n} checks never ran", { n });
}
function gateList(room) {
  if (!room.gates.some(g => g.kind)) return "";
  return html`<div class="trains"><h3>${tr("The newest gates")}</h3><ol>${room.gates.slice(-GATES_SHOWN).reverse().map(g => { const mark = gateMark(g), never = gateNever(g);
    return html`<li class="tr"><div class="${mark ? `trh ${mark}` : "trh"}"><i class="lamp"></i><b>${gateName(g)}</b></div>${byline(`${tr(GATE_MARK[mark])} · ${tr("{age} ago", { age: span(room.now - g.at) })} · ${tr("{n} pull requests", { n: g.prs })}`)}${byline(gateRan(g))}${never ? byline(never) : ""}</li>`; })}</ol></div>`;
}
// The last gates as a row of marks, with their count for a reader of the page.
// A mark that counts for nothing is an empty one; each says its kind on its title
function gateMarks(gates) {
  const n = m => gates.filter(g => gateMark(g) === m).length, count = { a: n("ok"), b: n("bad"), c: n("") };
  return html`<div class="gates" role="img" aria-label="${count.c ? tr("Passed: {a}. Failed: {b}. Not counted: {c}.", count) : tr("Passed: {a}. Failed: {b}.", { a: count.a, b: count.b })}">${gates.map(g => html`<i class="${gateMark(g) || "off"}"${g.kind ? html` title="${`${gateName(g)}: ${tr(GATE_MARK[gateMark(g)])}. ${gateRan(g)}`}"` : ""}></i>`)}</div>`;
}
// The light places in the open Build slots station, as the trains are in
// theirs: who runs, with what is left of its time, then who waits and for what
const LIGHT_WAITS = { places: tk("Waits for a free place."), timing: tk("Waits for the timing checks."), train: tk("Waits for a merge train or a preflight.") };
// What is left of a small job's time, or how far it is past it
const lightLeft = (r, t) => (!r.until ? "" : r.late ? tr("{age} past its time", { age: span(t - r.until) }) : tr("{age} left", { age: span(r.until - t) }));
function lightList(room) {
  const t = room.now, l = room.light, unlisted = l.waits - l.waiting.length;
  const row = (r, run, side, says) => html`<li class="${run ? "tr run" : "tr"}"><div class="trh"><i class="lamp"></i><b>${r.who || tr("No name")}</b>${side ? html`<span class="${r.late ? "eta late" : "eta"}">${side}</span>` : ""}</div><code>${r.what}</code>
${byline(says, sessionTag(r, room))}${r.why ? byline(tr(LIGHT_WAITS[r.why])) : ""}</li>`;
  return html`<div class="trains"><h3>${tr("Light places")} <span class="cnt">${l.running.length + l.waits}</span></h3><div class="qc"><p><b>${tr("{a} of {b} busy", { a: l.running.length, b: l.slots })}</b> ${tr("Small jobs, beside the build slots. This station's numbers do not count them.")}</p></div>
${l.running.length || l.waiting.length ? html`<ol>${l.running.map(r => row(r, true, lightLeft(r, t), tr("runs for {age}", { age: span(t - r.since) })))}${l.waiting.map(r => row(r, false, "", tr("waits {age}", { age: span(t - r.since) })))}</ol>` : html`<p class="none">${tr("No light job runs or waits.")}</p>`}${unlisted > 0 ? html`<p class="none">${tr("{n} more jobs wait that the report does not list", { n: unlisted })}</p>` : ""}</div>`;
}
const STEP = { take: tk("Taken by {tool}"), note: tk("Note by {tool}"), release: tk("Let go by {tool}") };
// What was done on this station's alarms in the last week, newest first
function alarmLog(s, room) {
  const notes = room.notes.filter(n => n.st === s.id).slice(0, 12);
  return notes.length ? html`<div><h3>${tr("Alarm notes")}</h3><ol class="anotes">${notes.map(n => html`<li><span class="minimeta">${tr(ALARM[n.key])} · ${tr(STEP[n.step], { tool: n.via })} · ${tr("{age} ago", { age: span(room.now - n.at) })}</span>${n.key === "events" ? trStored(n.note) : n.note}</li>`)}</ol></div>` : "";
}
// The Triage station's lists: what ZyperBot did itself, with Undo, the posts that
// wait for it, and those that wait for their reporter, with who asked and when
function triageLists(room) {
  const { did, bot, reporter } = room.triage, age = at => span(room.now - at), head = (words, n) => html`<h3>${words} <span class="cnt">${n}</span></h3>`;
  return html`${didList(did)}${bot.length ? html`<div>${head(tr("With ZyperBot now"), bot.length)}<ul class="zbrows">${bot.map(x => html`<li class="zbrow"><div>${go(`/board/${x.id}`, html`<b>#${x.id}</b> ${x.title}`)}<p class="small">${tr("waits {age}", { age: age(x.since) })}</p></div>
<form method="post" action="${`/board/inbox/${x.id}/now`}"><button class="btn">${tr("Review it now")}</button></form></li>`)}</ul></div>` : ""}
${reporter.length ? html`<div>${head(tr("Waiting on the reporter"), reporter.length)}<ul class="minis tight">${reporter.map(x => html`<li>${go(`/board/${x.id}`, html`<span class="ti">${x.title}</span><span class="minimeta">#${x.id} · ${tr("{name} asked {age} ago", { name: x.asker || tr("someone"), age: age(x.since) })}</span>`, "mini")}</li>`)}</ul></div>` : ""}`;
}
function sheet(s, room, open) {
  const name = tr(NAME[s.id]), outs = readouts(s, room), slots = s.id === "slots" && s.lamp !== "off", acts = ACTS[s.id](s), steps = STEPS[s.id];
  // The jobs that wait for a build slot have a list of their own
  // and the trains a list too, before all else
  const rails = s.id === "train" && s.lamp !== "off", rows = rowsOf(s.id, room).filter((r, i) => (!slots || r.code != null) && !(rails && !room.rows.train[i].check));
  return html`<section class="${`xp side`}" data-sheet="${s.id}"${open === s.id ? "" : raw(" hidden")} aria-label="${name}">
<div class="xph"><span class="${"xg " + s.lamp}">${art(ART[s.id], 3)}</span><div><h2>${name} ${modeChip(s)}</h2><p>${sayOf(s, room)}</p></div>
<div class="xn"><b>${big(s)}</b><span>${s.lamp === "off" ? "" : unitOf(s)}</span></div><a class="xpx" href="/board/control-room" data-close aria-label="${tr("Close {name}", { name })}">${px("x")}</a></div>
<div class="xpg">${rails ? html`${trainList(room)}${gateList(room)}` : ""}<div><h3>${tr("Readouts")}</h3>${outs.length ? html`<div class="ros">${outs.map(([label, value]) => html`<div class="${value == null ? "ro2 na" : "ro2"}"><b>${value == null ? tr(NONE) : value}</b><span>${label}</span></div>`)}</div>` : html`<p class="none">${tr(NONE)}</p>`}</div>
${s.id === "triage" ? triageLists(room) : ""}${alarmLog(s, room)}${s.id === "prs" ? byHandList(room) : ""}<div><h3>${rails ? tr("Checks that failed in its gates") : tr("In it now")}</h3><ul class="minis tight">${rows.length ? rows.map(r => html`<li>${r.href ? go(r.href, html`<span class="ti">${r.title}${r.waits ? html`<span class="heldby">${r.waits}</span>` : ""}</span><span class="minimeta">${r.meta}</span>`, "mini")
  : html`<span class="mini"><span class="ti">${r.title}${laneTag(r)}${r.code ? html`<code>${r.code}</code>` : ""}${servesTags(r)}${r.held ? html`<span class="heldby">${heldSays(r.held, room.now)} ${sessionTag(r.held, room)}</span>` : ""}</span><span class="minimeta">${r.meta} ${sessionTag(r, room)}</span></span>`}</li>`) : html`<li class="none">${tr("Nothing is in it.")}</li>`}</ul>${slots ? classList(room) : ""}${s.id === "work" && room.unplanned.length ? html`<h3>${tr("In progress with no version")}</h3><ul class="minis tight">${room.unplanned.map(it => html`<li>${go(`/board/${it.id}`, html`<span class="ti">${it.title}</span><span class="minimeta">#${it.id} · ${tr(KIND[it.kind])}</span>`, "mini")}</li>`)}</ul>` : ""}</div>
${s.id === "slots" && room.light ? lightList(room) : ""}<div><h3>${tr("You can do today")}</h3><div class="acts">${acts.length ? acts.map(([w, href]) => href ? go(href, tr(w), "btn small") : html`<span class="btn small ghost" title="${tr("The Board does this today, on the item's own page.")}">${tr(w)}</span>`)
  : html`<p class="none">${tr("Nothing yet. This station's switches come later.")}</p>`}</div>
<h3>${tr("To run alone")}</h3><ol class="steps">${steps.map(([w, done]) => html`<li class="${done ? "done" : ""}">${tr(w)}</li>`)}</ol></div></div></section>`;
}
// Under a lit alarm: since when, who handles it, and their last note
const alarmState = (a, t) => html`${a.since ? html`<span class="since">${tr("Alarm on for {age}", { age: span(t - a.since) })}</span>` : ""}${a.taken_client ? html`<span class="since">${tr("Taken by {tool}", { tool: a.taken_client })}</span>` : ""}${a.note ? html`<span class="since nt">${a.note}</span>` : ""}`;
// What a session does, in words. Its question is answered in the session itself
const WAITS_ON = { question: tk("waits for an answer, {age}"), answer: tk("waits for an answer, {age}"), permission: tk("waits for a permission, {age}"), form: tk("waits for a form, {age}") };
function sessionSays(s, t) {
  const age = span(t - s.since);
  switch (s.state) {
    case "waits": return tr(WAITS_ON[s.why] || WAITS_ON.answer, { age });
    case "working": return tr("works for {age}", { age });
    case "gone": return tr("gone with no end, last seen {age} ago", { age: span(t - s.seen) });
  }
  return s.why === "error" ? tr("stopped on an error, {age} ago", { age }) : tr("idle for {age}", { age });
}
function sessionsPanel(room) {
  const waits = room.sessions.filter(forPerson).length, name = s => (room.machines.length > 1 ? (room.machines.find(m => m.id === s.machine) || {}).name : "");
  return html`<section class="panel sess" id="sessions"><h2>${tr("Sessions")} <span class="${waits ? "cnt warn" : "cnt"}">${room.sessions.length}</span></h2>${room.sessions.length ? html`<ul class="minis tight">${room.sessions.map(s => {
    const from = [s.app, name(s)].filter(Boolean).join(" · "), jobs = s.jobs.running + s.jobs.waiting;
    return html`<li><span class="${`mini ${s.lamp}`}"><i class="lamp"></i><span class="ti">${s.title || s.folder || tr("No name")}<span class="tags">${from ? html`<span>${from}</span>` : ""}${s.branch ? html`<span><code class="in">${s.branch}</code></span>` : ""}${s.pr ? go(`${GH}pull/${s.pr}`, tr("Pull request #{n}", { n: s.pr })) : ""}${jobs ? html`<span>${tr("In the build queue: {run} run, {wait} wait", { run: s.jobs.running, wait: s.jobs.waiting })}</span>` : ""}</span>${s.recap ? html`<span class="heldby">${s.recap}</span>` : ""}${s.refused && forPerson(s) ? html`<span class="heldby"><b>${s.refused_what ? tr("a step was refused: {what}", { what: s.refused_what }) : tr("a step was refused")}</b></span>` : ""}${s.state === "waits" && s.ask ? html`<span class="heldby"><b>${s.ask}</b>${s.answers.length ? html` ${tr("Answers: {list}", { list: s.answers.join(" · ") })}` : ""}</span>` : ""}</span><span class="minimeta">${sessionSays(s, room.now)} ${sessionTag({ session: s.host || s.session })}</span></span></li>`; })}</ul>`
    : html`<p class="none">${tr("No session reports. Claude Code's hooks report them with {script}.", { script: html`<code class="in">tools/session-state.py</code>` })}</p>`}</section>`;
}
function alarmsPanel(room) {
  const on = room.alarms.filter(a => a.on).length;
  return html`<section class="panel"><h2>${tr("Alarms")} <span class="${on ? "cnt warn" : "cnt"}">${on}</span></h2><div class="ann">${room.alarms.map(a =>
    html`<a id="${`al-${a.key}`}" class="${`al${a.on ? " on " + a.level : ""}`}" href="${PANEL[a.key] ? "#" + PANEL[a.key] : `/board/control-room?open=${a.st}`}"${PANEL[a.key] ? "" : html` data-st="${a.st}"`}><b>${alarmName(a)}</b><span>${a.on ? alarmSays(a, room.now) : tr("Fine")}</span>${leftSays(a.f.left) ? html`<span class="since">${leftSays(a.f.left)}</span>` : ""}${a.on ? alarmState(a, room.now) : ""}</a>`)}</div></section>`;
}
// Who used a handheld, in words: a session by its title, or by its folder
const userName = (u, room) => nameOf(room.names, u) || (!u.session && !u.host ? tr("a terminal") : u.folder ? tr("a session in {folder}", { folder: u.folder }) : tr("a session"));
// A handheld with its lamp: used now, used by two at once, or not used
function deviceUnit(l, room) {
  const t = room.now, ago = at => span(t - Date.parse(at)), shared = atOnce(l, t).length > 1, busy = l.uses.length || l.running.length;
  const lock = l.running.map(r => html`<span class="w">${tr("held by {name} for {age}", { name: r.who || r.what, age: span(t - r.since) })}</span>`);
  const says = !l.connected ? tr("not connected") : l.last_use ? tr("connected, last used {age} ago by {name}", { age: ago(l.last_use.at), name: userName(l.last_use, room) }) : tr("connected, not used in the last day");
  return html`<div class="${`unit ${shared ? "warn" : busy ? "ok" : "idle"}`}"><span class="hd"><i class="lamp"></i><b>${l.name}</b></span>${l.uses.map(u => html`<span class="w">${tr("in use by {name}", { name: userName(u, room) })}</span><span class="t">${tr("{n} calls, the last {age} ago", { n: u.n, age: ago(u.last) })}</span>`)}${lock}${busy ? "" : html`<span class="t">${says}</span>`}</div>`;
}
const share = (cpu, cores) => { const p = Math.round(cpu / cores); return p < 1 ? "<1%" : `${p}%`; };
const memory = mb => (mb < 1024 ? tr("{n} MB", { n: mb }) : tr("{n} GB", { n: Math.round(mb / 102.4) / 10 }));
// The places of a size on a computer, a tile each, under a line that says how
// many are busy
const placeTiles = (title, tiles, says) => html`<p class="k pl">${title} <span>${says}</span></p><div class="${tiles.length === 2 ? "units two" : "units"}">${tiles}</div>`;
const placeTile = (lamp, name, who, says, title) => html`<div class="${`unit ${lamp}`}"${title ? html` title="${title}"` : ""}><span class="hd"><i class="lamp"></i><b>${name}</b></span><span class="w">${who}</span><span class="t">${says}</span></div>`;
const MAIN_N = tk("Main {n}"), SMALL_N = tk("Small {n}");
// A job in a tile's few words: its command without its settings, which the
// tile's title has whole. The session's title is beside it, when it has one
const inShort = what => what.split(" ").filter(w => !w.includes("=")).slice(0, 3).join(" ") || what;
const titleTag = (r, room) => (room.names.get(r.session) ? html` ${sessionTag(r, room)}` : "");
const busyOf = list => tr("{a} of {b} busy", { a: list.filter(Boolean).length, b: list.length });
// What a worker's job is, in words; a name that is not here shows as it came
const WORKER_JOB = { "check-linux": tk("Linux checks"), devices: tk("Handheld files"), preflight: tk("Preflight"), checks: tk("Some checks"), own: tk("A job of its own") };
// A computer that works for the machine above it
function workerBlock(w, m, room) {
  const seen = m.seen_at, state = workerState(w, seen), known = state !== "unknown", off = state === "off", t = room.now;
  const says = !known ? tr("last look {age} ago", { age: span(t - w.looked_at) }) : !off ? tr("answers, seen {age} ago", { age: span(t - w.answered_at) }) : w.answered_at ? tr("does not answer, last seen {age} ago", { age: span(t - w.answered_at) }) : tr("does not answer");
  // A job can go on there while the network is gone, so what its machine says runs is shown
  const none = !w.running.length, waits = (w.waiting || 0) + (w.held || 0) > 0;
  const note = !known ? tr("The last look is too old to say what runs there.") : off && none ? (waits ? tr("Nothing runs there now. Its jobs wait.") : tr("Nothing runs there now.")) : "";
  const tiles = (size, name) => { const list = placesOf(w, size);
    return list.length ? placeTiles(size === "main" ? tr("Main places") : tr("Small places"), list.map((r, i) => (r ? placeTile("ok", tr(name, { n: i + 1 }), r.for || tr("No name"), html`${WORKER_JOB[r.what] ? tr(WORKER_JOB[r.what]) : r.what}, ${span(t - r.since)}${titleTag(r, room)}`) : placeTile("idle", tr(name, { n: i + 1 }), off ? tr("Off") : tr("Free"), ""))), off && none ? tr("none can be used") : busyOf(list)) : ""; };
  return html`<div class="${off && none ? "under off" : "under"}"><div class="mh"><h3 class="${state === "answers" ? "ok" : "warn"}"><i class="lamp"></i>${w.name} <span class="src">${says}</span></h3></div>${note ? html`<p class="says">${note}</p>` : ""}
${known ? html`${tiles("main", MAIN_N)}${tiles("small", SMALL_N)}${w.small || off ? "" : html`<p class="none">${tr("No small places.")}</p>`}${w.waiting != null || w.held ? html`<div class="gauges">${w.waiting != null ? html`<div><b>${w.waiting}</b><span>${tr("jobs wait", { n: w.waiting })}</span></div>` : ""}${w.held ? html`<div><b>${w.held}</b><span>${tr("on hold")}</span></div>` : ""}</div>` : ""}` : ""}</div>`;
}
function machineBlock(m, room) {
  const t = room.now, st = m.state, lanes = st ? st.lanes : [], g = (st && st.gauges) || {};
  const seen = !m.seen_at ? tr("never reported") : m.silent ? tr("last seen {age} ago", { age: span(t - m.seen_at) }) : tr("sent {age} ago", { age: span(t - m.seen_at) });
  const build = lanes.filter(l => l.kind === "build"), units = [];
  // A lane's slots, each with the job that holds it; never more than a lane may have
  for (const l of build) { const n = Math.min(l.slots || 0, LIMITS.slots), u = []; for (const r of l.running) for (let i = 0; i < (r.slots || 1) && u.length < LIMITS.slots; i++) u.push(r); while (u.length < n) u.push(null); units.push(...u); }
  // The small places under them, with what is left of each job's time
  const light = st && lightOf([m]), places = light ? Array.from({ length: Math.min(Math.max(light.slots, light.running.length), LIMITS.slots) }, (_, i) => light.running[i] || null) : [];
  const waits = build.reduce((a, l) => a + (l.waiting_total ?? l.waiting.length), 0);
  const devices = lanes.filter(l => l.kind === "device" && l.connected != null), others = lanes.filter(l => (l.kind === "device" && l.connected == null) || l.kind === "other"), usage = (g.cores && st.usage) || [];
  const free = name => placeTile("idle", name, tr("Free"), "");
  return html`<div class="${m.silent ? "mach silent" : "mach"}"><div class="mh"><h3>${m.name} <span class="src">${m.owner} · ${seen}</span></h3><form method="post" action="${`/board/control-room/machines/${m.id}/remove`}"><button class="btn small quiet">${tr("Remove")}</button></form></div>
${st ? html`${units.length ? placeTiles(tr("Main places"), units.map((u, i) => { const name = tr(MAIN_N, { n: i + 1 }); return u ? placeTile("ok", name, u.who || u.folder || tr("No name"), html`${inShort(u.what)}, ${span(t - u.since)}${titleTag(u, room)}`, u.what) : free(name); }), busyOf(units)) : ""}${places.length ? placeTiles(tr("Small places"), places.map((u, i) => { const name = tr(SMALL_N, { n: i + 1 }); return u ? placeTile(u.late ? "warn" : "ok", name, u.who || tr("No name"), html`${inShort(u.what)}${u.until ? html`, ${lightLeft(u, t)}` : ""}${titleTag(u, room)}`, u.what) : free(name); }), busyOf(places)) : ""}${devices.length ? html`<div class="units hands">${devices.map(l => deviceUnit(l, room))}</div>` : ""}
<div class="gauges">${build.length ? html`<div><b class="${waits >= 20 ? "bad" : ""}">${waits}</b><span>${tr("jobs wait", { n: waits })}</span></div>` : ""}${g.disk_free_gb != null ? html`<div><b class="${g.disk_free_gb < 80 ? "bad" : ""}">${g.disk_free_gb}</b><span>${tr("GB free")}</span></div>` : ""}${g.folders != null ? html`<div><b>${g.folders}</b><span>${tr("work folders", { n: g.folders })}</span></div>` : ""}${others.map(l => html`<div><b>${l.running.length ? tr("In use") : tr("Free")}</b><span>${l.name}</span></div>`)}${g.cores && g.load1 != null ? html`<div><b>${g.load1}</b><span>${tr("load, on {n} cores", { n: g.cores })}</span></div>` : ""}</div>
${usage.length ? html`<p class="k">${tr("Uses the processor now")}</p><ul class="minis tight">${usage.map(u => html`<li><span class="mini"><span class="ti">${u.name || userName({ ...u, folder: "" }, room)}</span><span class="minimeta">${share(u.cpu, g.cores)} · ${memory(u.mem_mb)}</span></span></li>`)}</ul>` : ""}${(st.workers || []).map(w => workerBlock(w, m, room))}` : ""}</div>`;
}
function machinesPanel(room, me) {
  const mine = room.machines.filter(m => m.person_id === me).length;
  return html`<section class="panel" id="machines"><h2>${tr("Machines")}</h2>${room.machines.length ? room.machines.map(m => machineBlock(m, room)) : html`<p class="none">${tr("No machine reports yet. A machine sends its build slots and trains with {script}.", { script: html`<code class="in">tools/board-report.py</code>` })}</p>`}
${room.gates.length ? html`<p class="k">${tr("The last {n} train gates", { n: room.gates.length })}</p>${gateMarks(room.gates)}` : ""}
${mine < LIMITS.machines ? html`<form method="post" action="/board/control-room/machines" class="addm"><label for="mname">${tr("Add a machine")}</label><input id="mname" name="name" maxlength="40" required placeholder="${tr("Its name")}" autocomplete="off"><button class="btn small">${tr("Make its token")}</button></form>` : ""}</section>`;
}
const logPanel = room => html`<section class="panel"><h2>${tr("Log")}</h2>${room.log.length ? html`<ol class="log">${room.log.map(e => html`<li><time datetime="${new Date(e.t).toISOString()}">${span(room.now - e.t)}</time><span>${e.pr ? go(`${GH}pull/${e.pr}`, tr("Pull request #{n} merged", { n: e.pr })) : html`${go(`/board/${e.id}`, `#${e.id}`)} ${trStored(e.text)}`}</span></li>`)}</ol>` : html`<p class="none">${tr("Nothing yet.")}</p>`}</section>`;
// Each source with its age: the Board's rows are read as the page is drawn
const million = n => (n / 1e6).toLocaleString(locale(lang()), { maximumFractionDigits: 2 });
// The Board's rows read against its two steps, and when the next one comes at
// the last hour's rate (src/reads.js). D1 counts them for a day of UTC, so the
// line says when that one ends, not "today". time: how a moment is written
function readsSay(room, time) {
  const { rows, writes, next } = room.reads, day = tr("Rows read: {n} million of {all} million ({share}%). The Board reads less from {careful} million and stops at {stop} million. The count starts again at {time}.",
    { n: million(rows), all: million(READS.plan), share: Math.round(rows * 100 / READS.plan), careful: million(READS.careful), stop: million(READS.stop), time: time(midnight(room.now)) });
  const then = !next ? "" : next.step === "careful" ? (next.at ? tr("At this rate it reads less from about {time}.", { time: time(next.at) }) : tr("At this rate it reaches neither before that."))
    : next.at ? tr("At this rate it stops at about {time}.", { time: time(next.at) }) : tr("At this rate it does not stop before that.");
  return [day, then, tr("The number comes from {w} writes.", { w: writes })].filter(Boolean);
}
function sources(room) {
  const g = room.sources.github, t = room.now;
  return html`<p id="reads" class="crsrc">${readsSay(room, timeTag).map((x, i) => (i ? html` ${x}` : x))}</p><p class="crsrc">${tr("The Board: read now.")} ${!g ? tr(OFF.prs) : g.failed ? tr("GitHub did not answer. This is its read of {age} ago.", { age: span(t - g.at) }) : tr("GitHub: read {age} ago.", { age: span(t - g.at) })} <span data-live${room.reads.mode ? raw(" hidden") : ""}>${tr("The page reads again each minute.")}</span> <span class="stale" hidden>${tr("It could not read again. This is the last page it got.")}</span></p>`;
}

// GET /board/control-room/stamp: whether an open page is still what the Board
// has (public/board/board.js asks). Who may not see the page gets the same here
export async function stampPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  return new Response(await wholeStamp(env, p), { headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" } });
}
// The words of some of the lane's new posts, read for these alone
const withPosts = async (env, room, rows) => Object.assign(room, await postDetails(env, rows.map(r => r.post.id), room.now));
// A link to a row that is not there now opens what the row was about: the item,
// or the test report. A draft on a new post is in that post's row
async function goneRow(env, room, id) {
  const [, kind, n] = /^(post|item|close|claim|report)-(\d{1,15})$/.exec(id || "") || [];
  if (!kind || room.forYou.some(r => r.id === id)) return "";
  if (kind === "item" && room.forYou.some(r => r.id === `post-${n}`)) return `/board/control-room?row=post-${n}`;
  if (kind !== "report") return `/board/${n}`;
  const r = await env.DB.prepare("SELECT version FROM reports WHERE id = ?").bind(Number(n)).first();
  return r ? `/board/t/${r.version}/report/${n}` : "";
}
// ?kept: with GitHub as it was read last, for an open page whose own answer went
// through just now (public/board/board.js), so it does not wait for GitHub
export async function controlRoomPage(req, env, url) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const board = await stamp(env, p), room = await controlRoomData(env, p, now(), url.searchParams.has("kept"), zone()), mark = await wholeStamp(env, p, now(), board);
  const row = url.searchParams.get("row"), gone = await goneRow(env, room, row);
  if (gone) return redirect(gone);
  await withPosts(env, room, drawnPosts(room, row));
  // A person opened it: #mod-log says nothing more of what is there now. An open
  // page that reads itself again is nobody who came to look
  if (!req.headers.has("x-zb-live")) await inboxSeen(env);
  // The exact count, for this page and for the next ones of this person
  const rows = await keepWaits(env, p, waitsForYou(room.forYou).length, room.now);
  // The apps to decide, with their own rows under the lane's (src/pages/apps.js)
  const flagged = appsOn(env) ? await flaggedCount(env.DB) : 0, waiting = rows + flagged;
  const asked = url.searchParams.get("open"), open = STATION_IDS.includes(asked) ? asked : "";
  const r = page({ title: tr("Control Room"), person: p, crumb: tr("Control Room"), wide: true, waiting, body: html`<div class="cr" id="cr" data-stamp="${mark}"${room.reads.mode ? html` data-until="${midnight(room.now)}"` : ""}><h1 class="sr">${tr("Control Room")}</h1>
${lane(room, p.id, row, flagged > 0)}${await appQueue(env, p)}
<div class="notice paused" data-paused role="status"${room.reads.mode ? "" : raw(" hidden")}>${px("warn")}<div>${tr("Live updates are paused until {time}, to save the database's reads. Open the page again to see what is new.", { time: timeTag(midnight(room.now)) })}</div></div>
${strip(room)}${deck(room, open)}<div class="sheets">${room.stations.map(s => sheet(s, room, open))}</div>
<div class="crgrid">${alarmsPanel(room)}${machinesPanel(room, p.id)}${logPanel(room)}</div>
${sessionsPanel(room)}${sources(room)}</div>` });
  r.headers.set("cache-control", "no-store");
  return r;
}
// Every job of a build or train lane says its session, folder and lane, what
// it is and what it serves, empty when its machine did not
const owned = l => (l.kind === "build" || l.kind === "train" ? { ...l, ...Object.fromEntries(["running", "waiting"].map(k => [k, l[k].map(r => ({ ...r, session: r.session || "", folder: r.folder || "", lane: r.lane || "", kind: r.kind || "", pr: r.pr || null, item: r.item || null, class: r.class || null }))])) } : l);
// A handheld's uses and the processor's, each with its session's title
const titled = (l, names) => { const t = w => (w ? { ...w, title: nameOf(names, w) || null } : null); return l.connected == null ? l : { ...l, uses: l.uses.map(t), last_use: t(l.last_use) }; };
// The light places as data; none when no machine has them
const lightWords = room => { const l = room.light, iso = at => new Date(at).toISOString(), row = r => ({ what: r.what, folder: r.who, session: r.session, title: room.names.get(r.session) || null, since: iso(r.since) });
  return l ? { light: { places: l.slots, running: l.running.map(r => ({ ...row(r), until: r.until ? iso(r.until) : null, late: r.late })), waiting: l.waiting.map(r => ({ ...row(r), why: r.why ? tr(LIGHT_WAITS[r.why]) : null })) } } : {}; };
// A computer that works for a machine, as data. What it ran at a look that is
// too old is left out, as on the page
const workerWords = (w, m, room) => { const iso = at => (at ? new Date(at).toISOString() : null), state = workerState(w, m.seen_at), known = state !== "unknown";
  return { ...w, state, looked_at: iso(w.looked_at), answered_at: iso(w.answered_at), answers: known ? w.answers : null, running: known ? w.running.map(r => ({ ...r, since: iso(r.since), title: room.names.get(r.session) || null })) : [] }; };
// The words in English whatever the request's language: the MCP's tool
export const controlRoomWords = async (env, person) => {
  const room = await controlRoomData(env, person, now());
  await withPosts(env, room, newPosts(room));
  return { days: "UTC", ...words(room), ...lightWords(room), for_you: laneWords(room), ...(room.onlyMine ? { only_mine: { left_out: room.forAll } } : {}), not_yet: notYet(room), contributors_waiting: room.contributors.map(w => ({ pr: w.pr, author: w.author, waits_for: tr(WAITS[w.waits_for]), since: new Date(w.since).toISOString(), ...(w.held ? { not_yet: true } : {}) })), machines: room.machines.map(m => ({ name: m.name, owner: m.owner, last_report: m.seen_at ? new Date(m.seen_at).toISOString() : null, silent: m.silent, ...(m.state ? { ...m.state, lanes: m.state.lanes.map(l => titled(owned(l), room.names)), usage: (m.state.usage || []).map(u => (u.name ? u : { ...u, title: nameOf(room.names, u) || null })), sessions: (m.state.sessions || []).map(s => ({ ...s, jobs: jobsOf(m, s) })), ...(m.state.workers ? { workers: m.state.workers.map(w => workerWords(w, m, room)) } : {}) } : {}) })),
    release_out: room.release ? { version: room.release.v, test_version: room.release.pre, step: room.release.step, items_done: room.release.done, items: room.release.total, need_a_person: room.release.stuck, messages_left: room.release.people, last_step_forward: new Date(room.release.went).toISOString(), says: outSays(room.by.release.f, room).join(" ") } : null,
    posts_not_sure: room.by.release.f.cut || 0, release_stopped_since: room.by.release.f.stopped == null ? null : utc(room.by.release.f.stopped || null),
    reads_today: { day: "UTC", rows: room.reads.rows, of: READS.plan, reads_less_from: READS.careful, stops_at: READS.stop, writes: room.reads.writes, says: readsSay(room, t => utc(t)).join(" ") },
    sources: { board: new Date(room.now).toISOString(), github: room.sources.github ? { read: new Date(room.sources.github.at).toISOString(), answered: !room.sources.github.failed } : null } };
};
// The rows that wait with this maintainer's coordinator, and the pull requests
// that the maintainer said Not yet to. Only mine is about what the page shows
// the maintainer, so the coordinator has the rows that it leaves out too.
// replies_with_maintainer: the pull requests whose reply waits for the
// maintainer's answer, each the one row of control_room
export const coordinatorWords = async (env, person) => {
  const all = await controlRoomData(env, person, now()), room = { ...all, forYou: all.lane };
  await withPosts(env, room, newPosts(room));
  return { on_duty: !!room.duty, on_duty_until: room.duty ? new Date(room.duty.until).toISOString() : null, rows: laneWords(room).filter(r => r.with === "coordinator"), replies_with_maintainer: laneWords(room).filter(r => r.decision && r.pr), not_yet: notYet(room) };
};
