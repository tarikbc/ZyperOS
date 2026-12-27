// "Done by hand": how an event of a pull request that GitHub cannot send again
// (RESEND_MS in src/github.js) leaves the alarm when the Board does not see for
// itself that the item has what the event would have given it. A maintainer
// says so in their own browser, never a tool, and the alarm's notes keep who
// and which event, in the statement that takes the event away.
import { now } from "./db.js";
import { en } from "./i18n.js";
import { asker } from "./decisions.js";
import { RESEND_MS, unfinished } from "./github.js";
import { done, redirect } from "./http.js";
import { currentPerson } from "./auth/session.js";
import { notFound } from "./pages/layout.js";

const BACK = "/board/control-room?open=prs", back = said => done(BACK, said);
export async function eventDonePage(req, env) {
  const p = await asker(req, env), db = env.DB, t = now();
  if (!p) return (await currentPerson(req, env)) ? notFound() : redirect("/board/signin?return=" + encodeURIComponent(BACK));
  const key = String((await req.formData()).get("key") || "");
  const row = await db.prepare("SELECT id AS key, received_at AS value FROM webhook_deliveries WHERE id = ?").bind(key).first();
  const [e] = row ? unfinished([row], t, RESEND_MS) : [];
  if (!e) return back("not-same");
  const out = await db.batch([
    // The alarm has a row already, unless nothing wrote the alarms down for 3 days
    db.prepare("INSERT INTO alarms (key, on_since) SELECT 'events', ? WHERE NOT EXISTS (SELECT 1 FROM alarms WHERE key = 'events')").bind(e.since),
    db.prepare(`INSERT INTO alarm_notes (alarm_id, step, person_id, via, note, created_at) SELECT (SELECT MAX(id) FROM alarms WHERE key = 'events'), 'note', ?, ?, ?, ? FROM webhook_deliveries WHERE id = ?`)
      .bind(p.id, p.name, en("Pull request #{n}, {what}: done by hand", { n: e.pr, what: e.action }), t, key),
    db.prepare("DELETE FROM webhook_deliveries WHERE id = ? RETURNING id").bind(key),
  ]);
  return back(out[2].results.length ? "by-hand" : "not-same");
}
