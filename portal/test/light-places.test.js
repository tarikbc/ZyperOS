// The light places: small jobs beside the build slots, with a queue of their
// own. The report's checks and the kinds of lane its answer names
// (src/machines.js), the open Build slots station, the Machines panel, the
// MCP's control_room, and that no other number of the line moves for them.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";
import { checkPayload, newMachine, machinesNow, LIGHT_WHY } from "../src/machines.js";
import { line } from "../src/control-room.js";
import { controlRoomWords } from "../src/pages/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, T = Date.UTC(2026, 11, 24, 12);
const maint = () => signedIn("tarik", { github: "tarikbc", maint: true });
const send = (token, body) => call("/board/machine", { method: "POST", body: JSON.stringify(body), headers: { Authorization: "Bearer " + token } });
const job = (o = {}, t = T) => ({ what: "build.mjs", who: "my-fix", folder: "my-fix", session: "local_1", since: t - 4 * MIN, ...o });
const light = (o = {}, t = T) => ({ name: "Light places", kind: "light", slots: 2, free: 1, running: [job({ until: t + 6 * MIN }, t)], waiting: [], ...o });
const build = (o = {}, t = T) => ({ name: "Build slots", kind: "build", slots: 3, free: 0, running: [job({ what: "make preflight", slots: 3, since: t - 9 * MIN }, t)], waiting: [job({ what: "make check", who: "study", since: t - 30 * MIN, place: 1 }, t)], ...o });
const iso = ms => new Date(ms).toISOString();
const ses = (t = T) => ({ session: "s1", host: "local_1", folder: "my-fix", branch: "fix/lamp", title: "Mend the lamp", model: "", app: "", state: "working", why: "turn", since: iso(t - 5 * MIN), seen: iso(t), started: iso(t - 60 * MIN), turns: 1, recap: "", ask: "", answers: [], blocked: false, background: 0, refused: 0, refused_what: "" });
const machine = (lanes, o = {}) => ({ id: 1, person_id: 1, name: "Mac", owner: "tarik", seen_at: T, silent: false, state: { lanes, sessions: [ses()] }, ...o });
const snap = (...machines) => ({ now: T, viewer: { id: 1, login: "tarikbc" }, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [], lastDay: {}, planned: [], final: null, gh: null, events: [], machines });

describe("a report's light places", () => {
  const check = lane => checkPayload({ lanes: [lane] }, T);
  it("are kept with the end of each job's time, and what each that waits is for", () => {
    const waiting = LIGHT_WHY.map((why, i) => job({ why, place: i + 1 }));
    const kept = check(light({ waiting: [...waiting, job({ why: "" })] })).state.lanes[0];
    expect(kept).toMatchObject({ name: "Light places", kind: "light", slots: 2, free: 1 });
    expect(kept.running).toEqual([job({ until: T + 6 * MIN, slots: 1 })]);
    expect(kept.waiting).toEqual([...waiting.map(j => ({ ...j, slots: 1 })), job({ slots: 1 })]);
    // Only a light lane's rows have them
    expect(check(light({ kind: "build", waiting })).state.lanes[0].running[0].until).toBeUndefined();
    expect(check(light({ kind: "build", waiting })).state.lanes[0].waiting[0].why).toBeUndefined();
  });
  it("a value past its limit refuses the report, and names it", () => {
    for (const [o, why] of [[{ until: "soon" }, /"until"/], [{ until: T - 4 * MIN }, /"until"/], [{ until: T + 8 * 1440 * MIN }, /"until"/], [{ until: T + .5 }, /"until"/], [{ why: "lunch" }, /"why"/], [{ why: 1 }, /"why"/], [{ why: ["timing"] }, /"why"/]])
      expect(check(light({ running: [job(o)] })).error, JSON.stringify(o)).toMatch(why);
  });
  it("each answer names the kinds of lane that the Board takes, and it takes each of them", async () => {
    const [, me] = await maint(), { token } = await newMachine(env, me, "Mac");
    const r = await send(token, { lanes: [] });
    const { lane_kinds } = await r.json();
    expect(lane_kinds).toEqual(["build", "train", "device", "other", "light"]);
    for (const kind of lane_kinds) expect(check({ name: "L", kind }).error, kind).toBeUndefined();
  });
});

describe("the line with light places", () => {
  // Enough of them to move each number they could be counted in
  const crowd = light({ free: 0, running: [job({ until: T - 9 * MIN, kind_refused: "train" }), job({ until: T + MIN })], waiting: Array.from({ length: 40 }, (_, i) => job({ what: "look " + i, why: "places", place: i + 1, since: T - 300 * MIN, kind_refused: "train" })) });
  it("is the same as without them, but for their own part", () => {
    const { light: part, machines, ...rest } = line(snap(machine([build(), crowd]))), { light: none, machines: before, ...want } = line(snap(machine([build()])));
    expect(none).toBeNull();
    expect(part).toMatchObject({ slots: 2, waits: 40 });
    expect(rest).toEqual(want);
    expect(machines.map(m => ({ ...m, state: { ...m.state, lanes: m.state.lanes.filter(l => l.kind !== "light") } }))).toEqual(before);
    expect(rest.sessions[0].jobs).toEqual({ running: 1, waiting: 1 });
    // A machine with light places and no build slots gives the station no number
    expect(line(snap(machine([crowd]))).by.slots).toMatchObject({ n: null, lamp: "off" });
  });
  it("has who runs and who waits, and no part of a silent machine", () => {
    const l = line(snap(machine([light({ waiting: [job({ who: "", folder: "other", session: "", why: "timing" }), job()], waiting_total: 5 })]))).light;
    expect(l).toEqual({ slots: 2, waits: 5, running: [{ who: "my-fix", session: "local_1", what: "build.mjs", since: T - 4 * MIN, until: T + 6 * MIN, late: false }],
      waiting: [{ who: "other", session: "", what: "build.mjs", since: T - 4 * MIN, why: "timing" }, { who: "my-fix", session: "local_1", what: "build.mjs", since: T - 4 * MIN, why: "" }] });
    expect(line(snap(machine([light()], { silent: true }))).light).toBeNull();
  });
  it("a job is late when its machine still reported it a minute after its end, not when the report is old", () => {
    const late = (until, seen_at) => line(snap(machine([light({ running: [job({ until })] })], { seen_at }))).light.running[0].late;
    expect(late(T - MIN, T)).toBe(true);
    expect(late(T - MIN + 1, T)).toBe(false);
    expect(late(T - 2 * MIN, T - 3 * MIN)).toBe(false);
    expect(late(undefined, T)).toBe(false);
  });
});

describe("the page", () => {
  const show = async lanes => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), now = Date.now();
    expect((await send(token, { lanes: lanes(now), sessions: [ses(now)] })).status).toBe(200);
    const t = await (await call("/board/control-room?open=slots", { cookie: c })).text();
    return { t, me, card: t.split('data-st="slots"')[1].split("</a>")[0], sheet: t.split('data-sheet="slots"')[1].split("</section>")[0], panel: t.split('id="machines"')[1].split("</section>")[0] };
  };
  it("shows them in the Build slots station: who runs and what is left, then who waits and for what", async () => {
    const { card, sheet, panel } = await show(now => [build({}, now), light({ running: [job({ what: "<b>look.py", until: now + 6 * MIN }, now)],
      waiting: [job({ who: "one", why: "timing" }, now), job({ who: "two", why: "places" }, now), job({ who: "three", why: "train" }, now), job({ who: "four" }, now)] }, now)]);
    expect(card).toContain('<span class="sb">Light places: 1 of 2 busy. Waiting: 4.</span>');
    // The station's own number is the build slots'
    expect(card).toContain("<b>1</b>");
    const [heavy, part] = sheet.split("<h3>Light places");
    expect(heavy).toContain("make preflight");
    expect(heavy).not.toContain("look.py");
    expect(part).toContain("<b>1 of 2 busy</b>");
    expect(part).toMatch(/<li class="tr run">.*<b>my-fix<\/b><span class="eta">6 minutes left<\/span>.*<code>&lt;b&gt;look\.py<\/code>.*runs for 4 minutes.*Mend the lamp/s);
    expect(part).toMatch(/<b>one<\/b>.*Waits for the timing checks\..*<b>two<\/b>.*Waits for a free place\..*<b>three<\/b>.*Waits for a merge train or a preflight\..*<b>four<\/b>/s);
    expect(part.split("<b>four</b>")[1]).not.toContain("Waits for");
    expect(panel).toMatch(/Main places <span>3 of 3 busy<\/span>.*Main 3<\/b>.*Small places <span>1 of 2 busy<\/span>.*Small 1<\/b><\/span><span class="w">my-fix<\/span><span class="t">&lt;b&gt;look\.py, 6 minutes left.*Small 2<\/b><\/span><span class="w">Free/s);
  });
  it("marks a job past its time as a late train is marked", async () => {
    const { sheet, panel } = await show(now => [build({}, now), light({ running: [job({ since: now - 13 * MIN, until: now - 3 * MIN }, now)] }, now)]);
    expect(sheet).toContain('<span class="eta late">3 minutes past its time</span>');
    expect(panel).toMatch(/<div class="unit warn"[^>]*><span class="hd"><i class="lamp"><\/i><b>Small 1/);
  });
  it("says when none runs or waits, and nothing at all with no light lane", async () => {
    expect((await show(now => [build({}, now), light({ free: 2, running: [] }, now)])).sheet).toContain("No light job runs or waits.");
    await wipe();
    expect((await show(now => [build({}, now)])).t).not.toMatch(/light (place|job)/i);
  });
  it("control_room has them as data, apart from the build slots, and no part with no light lane", async () => {
    const { me } = await show(now => [build({}, now), light({ waiting: [job({ why: "timing" }, now), job({ session: "" }, now)] }, now)]), who = { id: me, github: "tarikbc" };
    const words = await controlRoomWords(env, who), [m] = await machinesNow(env), l = m.state.lanes[1];
    expect(words.light).toEqual({ places: 2, running: [{ what: "build.mjs", folder: "my-fix", session: "local_1", title: "Mend the lamp", since: iso(l.running[0].since), until: iso(l.running[0].until), late: false }],
      waiting: [{ what: "build.mjs", folder: "my-fix", session: "local_1", title: "Mend the lamp", since: iso(l.waiting[0].since), why: "Waits for the timing checks." }, { what: "build.mjs", folder: "my-fix", session: "", title: null, since: iso(l.waiting[1].since), why: null }] });
    expect(words.stations.find(s => s.id === "slots")).toMatchObject({ value: 1, line: expect.stringContaining("3 of 3 busy") });
    expect(words.machines[0].sessions[0].jobs).toEqual({ running: 1, waiting: 1 });
    await env.DB.prepare("UPDATE machines SET state = ?").bind(JSON.stringify({ ...m.state, lanes: [m.state.lanes[0]] })).run();
    expect("light" in await controlRoomWords(env, who)).toBe(false);
  });
});
