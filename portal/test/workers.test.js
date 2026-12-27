// The computers that work for a maintainer's machine: a report's check of
// them (src/worker-machines.js), the Machines panel, the MCP's control_room,
// and that no number of the line moves for them.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";
import { checkPayload, newMachine } from "../src/machines.js";
import { workerState, LOOK_MS, WORKER_LIMITS } from "../src/worker-machines.js";
import { line } from "../src/control-room.js";
import { controlRoomWords } from "../src/pages/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, T = Date.UTC(2026, 11, 26, 12);
const run = (o = {}, t = T) => ({ size: "main", place: 1, what: "check-linux", for: "Train 7", since: t - 48 * MIN, session: "local_1", ...o });
const laptop = (o = {}, t = T) => ({ name: "Laptop", looked_at: t - 2 * MIN, answers: true, answered_at: t - 2 * MIN, main: 2, small: 0, running: [run({}, t)], waiting: 3, held: 40, ...o });
const gone = (o = {}, t = T) => laptop({ answers: false, answered_at: t - 180 * MIN, running: [], ...o }, t);
const lanes = t => [{ name: "Build slots", kind: "build", slots: 3, running: [{ what: "make preflight PREFLIGHT_BASE=origin/main", who: "save-room", since: t - 6 * MIN }], waiting: [] }];
const check = (...workers) => checkPayload({ lanes: [], workers }, T);

describe("a report's workers", () => {
  it("are kept with only what the Board knows", () => {
    const { state } = check(laptop({ address: "192.168.1.7", running: [run({ path: "/Users/x" })] }), { name: " Desk ", looked_at: T, answers: true, main: 0, small: 1, running: [] });
    expect(state.workers).toEqual([laptop(), { name: "Desk", looked_at: T, answers: true, answered_at: T, main: 0, small: 1, running: [] }]);
    expect(check(gone({ answered_at: null })).state.workers[0].answered_at).toBeNull();
    // A report with none has none, and one with an empty list says so
    expect("workers" in checkPayload({ lanes: [] }, T).state).toBe(false);
    expect(check().state.workers).toEqual([]);
  });
  it("a value past its limit refuses the report, and names it", () => {
    for (const [o, why] of [[{ name: " " }, /"name"/], [{ name: "x".repeat(41) }, /"name"/], [{ answers: 1 }, /"answers"/], [{ looked_at: T + 2 * MIN }, /"looked_at"/], [{ looked_at: "now" }, /"looked_at"/], [{ answered_at: T }, /"answered_at"/],
      [{ main: 17 }, /"main"/], [{ small: undefined }, /"small"/], [{ waiting: -1 }, /"waiting"/], [{ held: 1.5 }, /"held"/], [{ running: null }, /"running"/], [{ running: [run(), run({ place: 2 }), run()] }, /"running"/],
      [{ running: [run(), run()] }, /one job/], [{ running: [run({ size: "big" })] }, /"size"/], [{ running: [run({ size: "small" })] }, /"place"/], [{ running: [run({ place: 0 })] }, /"place"/], [{ running: [run({ place: 3 })] }, /"place"/],
      [{ running: [run({ what: "" })] }, /"what"/], [{ running: [run({ for: 7 })] }, /"for"/], [{ running: [run({ since: T + 2 * MIN })] }, /"since"/], [{ running: [run({ session: "a b" })] }, /"session"/], [{ running: [1] }, /job/]])
      expect(check(laptop(o)).error, JSON.stringify(o)).toMatch(why);
    expect(check(1).error).toMatch(/a worker/);
    expect(checkPayload({ lanes: [], workers: {} }, T).error).toMatch(/"workers"/);
    expect(check(...Array(WORKER_LIMITS.workers + 1).fill(laptop())).error).toMatch(/at most 4/);
  });
  it("one is known by the look's age when its machine reported, not by the page's time", () => {
    const at = looked_at => workerState(laptop({ looked_at }), T);
    expect([at(T - LOOK_MS), at(T - LOOK_MS - 1), workerState(gone(), T)]).toEqual(["answers", "unknown", "off"]);
  });
  it("move no number, lamp or alarm of the line", () => {
    const machine = workers => ({ id: 1, person_id: 1, name: "Mac", owner: "tarik", seen_at: T, silent: false, state: { lanes: lanes(T), sessions: [], ...(workers ? { workers } : {}) } });
    const at = workers => { const { machines, ...rest } = line({ now: T, viewer: { id: 1, login: "tarikbc" }, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [], lastDay: {}, planned: [], final: null, gh: null, events: [], machines: [machine(workers)] }); return rest; };
    expect(at([laptop({ waiting: 90000 }), gone()])).toEqual(at());
  });
});

describe("the page and the tool", () => {
  const show = async (...make) => {
    const [cookie, me] = await signedIn("tarik", { github: "tarikbc", maint: true }), { token } = await newMachine(env, me, "Mac"), now = Date.now();
    const r = await call("/board/machine", { method: "POST", body: JSON.stringify({ lanes: lanes(now), ...(make.length ? { workers: make.map(f => f(now)) } : {}) }), headers: { Authorization: "Bearer " + token } });
    expect(r.status).toBe(200);
    const t = await (await call("/board/control-room", { cookie })).text(), panel = t.split('id="machines"')[1].split("</section>")[0], [mac, under = ""] = panel.split('<div class="under');
    return { mac, under, words: () => controlRoomWords(env, { id: me, github: "tarikbc" }) };
  };
  it("shows a computer that answers under its machine: its places, what runs there and what waits", async () => {
    const { mac, under } = await show(t => laptop({ running: [run({ for: "<b>7", since: t - 48 * MIN }, t)] }, t));
    expect(mac).toMatch(/Main places <span>1 of 3 busy<\/span>.*title="make preflight PREFLIGHT_BASE=origin\/main".*Main 1<\/b><\/span><span class="w">save-room<\/span><span class="t">make preflight, 6 minutes<.*Main 3<\/b><\/span><span class="w">Free/s);
    expect(under).toMatch(/^"><div class="mh"><h3 class="ok"><i class="lamp"><\/i>Laptop <span class="src">answers, seen 2 minutes ago<.*Main places <span>1 of 2 busy<.*Main 1<\/b><\/span><span class="w">&lt;b&gt;7<\/span><span class="t">Linux checks, 48 minutes<.*Main 2<\/b><\/span><span class="w">Free<.*No small places\..*<b>3<\/b><span>jobs wait<.*<b>40<\/b><span>on hold</s);
  });
  it("one that does not answer is off, and says when it last did", async () => {
    const { under } = await show(t => gone({}, t));
    expect(under).toMatch(/^ off"><div class="mh"><h3 class="warn">.*does not answer, last seen 3 hours ago<.*Nothing runs there now\. Its jobs wait\..*Main places <span>none can be used<.*Main 1<\/b><\/span><span class="w">Off</s);
    expect(under).not.toContain("No small places");
  });
  it("one that never answered says no time, and with no job left it does not say that jobs wait", async () => {
    const { under } = await show(t => gone({ answered_at: null, waiting: 0, held: 0 }, t));
    expect(under).toContain('<span class="src">does not answer</span>');
    expect(under).toContain("Nothing runs there now.</p>");
    expect(under).not.toContain("on hold");
  });
  it("a job that goes on while it does not answer still shows", async () => {
    const { under } = await show(t => gone({ running: [run({}, t)] }, t));
    expect(under).toMatch(/^"><div class="mh"><h3 class="warn">.*1 of 2 busy.*Train 7.*Main 2<\/b><\/span><span class="w">Off</s);
    expect(under).not.toContain("Nothing runs there now");
  });
  it("one whose last look is too old shows nothing of what ran there", async () => {
    const { under, words } = await show(t => laptop({ looked_at: t - 40 * MIN, answered_at: t - 40 * MIN }, t));
    expect(under).toMatch(/last look 40 minutes ago<.*The last look is too old to say what runs there\./s);
    expect(under).not.toMatch(/Train 7|Main places|jobs wait/);
    expect((await words()).machines[0].workers[0]).toMatchObject({ state: "unknown", answers: null, running: [] });
  });
  it("control_room has them as data, with times in ISO; a machine with none has no such part", async () => {
    const { words } = await show(t => laptop({}, t)), [w] = (await words()).machines[0].workers;
    expect(w).toMatchObject({ name: "Laptop", state: "answers", answers: true, main: 2, small: 0, waiting: 3, held: 40, looked_at: expect.stringMatching(/Z$/), answered_at: expect.stringMatching(/Z$/) });
    expect(w.running).toEqual([{ ...run(), since: expect.stringMatching(/Z$/), title: null }]);
    await wipe();
    const none = await show();
    expect(none.under).toBe("");
    expect("workers" in (await none.words()).machines[0]).toBe(false);
  });
});
