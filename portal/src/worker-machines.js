// The computers that work for a maintainer's machine, for the Control Room's
// Machines panel. Such a computer has no token and sends nothing: the machine
// looks at it and tells of it in its own report, as "workers". They count in
// no number, lamp or alarm of the line.
//
// The checks are a report's (src/machines.js): a wrong part refuses it whole.
import { now } from "./db.js";

export const WORKER_LIMITS = { workers: 4, name: 40, places: 16, what: 60, session: 80, count: 100000 };
// A computer that nobody looked at for this long, by the time its machine
// reported, is not known: neither what runs there nor whether it answers
export const LOOK_MS = 12 * 60000;
export const PLACE_SIZES = ["main", "small"];

const isObj = v => !!v && typeof v === "object" && !Array.isArray(v);
const whole = (v, max) => Number.isInteger(v) && v >= 0 && v <= max;
const text = (v, max) => typeof v === "string" && v.length <= max;
const past = (v, t) => Number.isInteger(v) && v > 0 && v <= t + 60000;

function job(r, w, t) {
  if (!isObj(r)) return { error: "a worker's job is an object" };
  if (!PLACE_SIZES.includes(r.size)) return { error: `a worker's job "size" is one of ${PLACE_SIZES.join(", ")}` };
  if (!(whole(r.place, w[r.size]) && r.place > 0)) return { error: 'a worker\'s job "place" is one of its places, from 1' };
  if (!text(r.what, WORKER_LIMITS.what) || !r.what.trim()) return { error: `a worker's job "what" is a text of 1 to ${WORKER_LIMITS.what} characters` };
  if (r.for != null && !text(r.for, WORKER_LIMITS.what)) return { error: `a worker's job "for" is a text of at most ${WORKER_LIMITS.what} characters` };
  if (!past(r.since, t)) return { error: 'a worker\'s job "since" is a time in milliseconds, not in the future' };
  if (r.session != null && !(text(r.session, WORKER_LIMITS.session) && /^[A-Za-z0-9_-]*$/.test(r.session))) return { error: `a worker's job "session" is at most ${WORKER_LIMITS.session} letters, digits, _ and -` };
  return { job: { size: r.size, place: r.place, what: r.what.trim(), for: (r.for || "").trim(), since: r.since, session: r.session || "" } };
}

// One worker, checked: { worker } with only the fields the Board knows, or { error }
function worker(x, t) {
  if (!isObj(x)) return { error: "a worker is an object" };
  if (!text(x.name, WORKER_LIMITS.name) || !x.name.trim()) return { error: `a worker's "name" is a text of 1 to ${WORKER_LIMITS.name} characters` };
  if (typeof x.answers !== "boolean") return { error: 'a worker\'s "answers" is true or false' };
  if (!past(x.looked_at, t)) return { error: 'a worker\'s "looked_at" is a time in milliseconds, not in the future' };
  if (x.answered_at != null && !(past(x.answered_at, t) && x.answered_at <= x.looked_at)) return { error: 'a worker\'s "answered_at" is a time in milliseconds, not after its "looked_at"' };
  for (const k of PLACE_SIZES) if (!whole(x[k], WORKER_LIMITS.places)) return { error: `a worker's "${k}" is a whole number, ${WORKER_LIMITS.places} at most` };
  for (const k of ["waiting", "held"]) if (x[k] != null && !whole(x[k], WORKER_LIMITS.count)) return { error: `a worker's "${k}" is a whole number, ${WORKER_LIMITS.count} at most` };
  if (!Array.isArray(x.running) || x.running.length > x.main + x.small) return { error: 'a worker\'s "running" is a list, with no more jobs than places' };
  const running = [];
  for (const r of x.running) {
    const c = job(r, x, t);
    if (c.error) return c;
    if (running.some(o => o.size === c.job.size && o.place === c.job.place)) return { error: "a worker's place has one job" };
    running.push(c.job);
  }
  return { worker: { name: x.name.trim(), looked_at: x.looked_at, answers: x.answers, answered_at: x.answered_at ?? (x.answers ? x.looked_at : null), main: x.main, small: x.small, running,
    ...(x.waiting != null ? { waiting: x.waiting } : {}), ...(x.held != null ? { held: x.held } : {}) } };
}

// A report's "workers", checked: { workers } or { error }
export function checkWorkers(list, t = now()) {
  if (!Array.isArray(list) || list.length > WORKER_LIMITS.workers) return { error: `"workers" is a list of at most ${WORKER_LIMITS.workers}` };
  const workers = [];
  for (const x of list) { const c = worker(x, t); if (c.error) return c; workers.push(c.worker); }
  return { workers };
}

// What is known of a worker, by the time of its machine's last report, so that
// an old report does not make its worker old too: "answers", "off" (a look was
// made and it did not answer) or "unknown" (the last look is too old)
export const workerState = (w, seenAt) => (seenAt - w.looked_at > LOOK_MS ? "unknown" : w.answers ? "answers" : "off");
// Its places of a size, each with the job that holds it or null
export const placesOf = (w, size) => Array.from({ length: w[size] }, (_, i) => w.running.find(r => r.size === size && r.place === i + 1) || null);
