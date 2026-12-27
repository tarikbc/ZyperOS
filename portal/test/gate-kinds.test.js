// A train's gates by kind (both halves, an earlier gate's, the Mac's half
// alone) and how many checks each half ran: the report's checks
// (src/machines.js), what counts as passed and failed (src/control-room.js),
// the marks and the list on the page, and the MCP's control_room.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";
import { checkPayload, newMachine, LIMITS } from "../src/machines.js";
import { line, gateMark } from "../src/control-room.js";
import { controlRoomWords } from "../src/pages/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, HOUR = 60 * MIN, T = Date.UTC(2026, 11, 24, 12);
const half = (listed, ran, left_out = 0, o = {}) => ({ listed, ran, left_out, ...o });
const whole = () => ({ macOS: half(477, 477), Ubuntu: half(477, 475, 2) });
const gate = (o = {}) => ({ at: T - HOUR, ok: true, prs: 2, ...o });
const check = g => checkPayload({ lanes: [], gates: [g] }, T);
const send = (token, body) => call("/board/machine", { method: "POST", body: JSON.stringify(body), headers: { Authorization: "Bearer " + token } });
const RAILS = [{ name: "Merge trains", kind: "train", running: [], waiting: [] }];
// The line of these gates, the oldest first, through the report's own check
const room = (...gates) => line({ now: T, viewer: {}, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [], lastDay: {}, planned: [], final: null, gh: null, events: [],
  machines: [{ id: 1, name: "Mac", silent: false, seen_at: T, state: checkPayload({ lanes: RAILS, gates: gates.map((g, i) => ({ ...g, at: T - (gates.length - i) * HOUR })) }, T).state }] });
const full = (o = {}) => gate({ kind: "full", halves: whole(), ...o }), kept = (o = {}) => full({ kind: "kept", ...o }), mac = (o = {}) => gate({ kind: "no-docker", halves: { macOS: half(477, 477) }, ...o });
const short = (o = {}) => full({ halves: { ...whole(), macOS: half(477, 476, 0, { missing: ["check-desk"] }) }, ...o });

describe("a report's gates", () => {
  it("are kept with their kind and each half's numbers; an old one has neither", () => {
    const halves = { macOS: half(477, 477, 0, { skipped: ["check-cli"], missing: [] }), Ubuntu: half(477, 475, 2) };
    expect(check(gate({ kind: "full", halves, extra: 1 })).state.gates[0]).toEqual(gate({ kind: "full", halves }));
    expect(check(gate()).state.gates[0]).toEqual(gate());
    expect(check(gate({ kind: "kept", halves: {} })).state.gates[0]).toEqual(gate({ kind: "kept" }));
  });
  it("one that ran fewer checks than it had to did not pass, whatever it says", () => {
    const ok = o => check(gate({ kind: "full", halves: { ...whole(), ...o } })).state.gates[0].ok;
    expect(ok({})).toBe(true);
    expect(ok({ macOS: half(477, 476) })).toBe(false);
    expect(ok({ Ubuntu: half(477, 474, 2) })).toBe(false);
    // What is left out by the half's own command had not to run
    expect(ok({ Ubuntu: half(477, 477) })).toBe(true);
    expect(ok({ Ubuntu: half(477, 475) })).toBe(false);
    expect(ok({ Ubuntu: half(477, 452, 25) })).toBe(true);
    expect(check(gate({ ok: false, halves: whole() })).state.gates[0].ok).toBe(false);
  });
  it("one whose numbers cannot be read did not pass and did not fail, but a failed one did", () => {
    const halves = { macOS: half(477, 477), Ubuntu: null };
    expect(check(gate({ kind: "full", halves })).state.gates[0]).toEqual(gate({ kind: "full", halves, ok: null }));
    expect(check(gate({ kind: "full", halves, ok: false })).state.gates[0].ok).toBe(false);
    // The half that can be read ran fewer than it had to
    expect(check(gate({ kind: "full", halves: { ...halves, macOS: half(477, 476) } })).state.gates[0].ok).toBe(false);
  });
  it("a value past its limit refuses the report, and names it", () => {
    const names = Array(LIMITS.names + 1).fill("check-a");
    for (const [o, why] of [[{ kind: "half" }, /"kind"/], [{ halves: [] }, /"halves"/], [{ halves: { Windows: half(1, 1) } }, /"halves"/], [{ halves: { macOS: 5 } }, /half/], [{ halves: { macOS: half(3, 4) } }, /"ran"/], [{ halves: { macOS: half("3", 3) } }, /"listed"/],
      [{ halves: { macOS: half(3, 3, -1) } }, /"left_out"/], [{ halves: { macOS: half(3, 3, 0, { missing: names }) } }, /"missing".*20/], [{ halves: { macOS: half(3, 3, 0, { skipped: [1] }) } }, /"skipped"/],
      [{ halves: { macOS: half(9, 2, 0, { missing: ["a", "b"], missing_n: 1 }) } }, /"missing_n"/], [{ halves: { macOS: half(9, 2, 0, { missing_n: "7" }) } }, /"missing_n"/]])
      expect(check(gate(o)).error, JSON.stringify(o).slice(0, 60)).toMatch(why);
  });
});

describe("what a gate counts for", () => {
  const f = (...gates) => room(...gates).by.train.f;
  it("a kept one is none of its own, and the Mac's half alone, green, is no whole gate", () => {
    expect([full(), full({ ok: false }), kept(), kept({ ok: false }), mac(), mac({ ok: false }), gate(), gate({ ok: false })].map(gateMark)).toEqual(["ok", "bad", "", "", "", "bad", "ok", "bad"]);
    expect(f(full(), kept(), mac(), full({ ok: false }), gate())).toMatchObject({ pass: 2, gates: 3, failRun: 0 });
    expect(f(kept(), kept())).toMatchObject({ pass: 0, gates: 0, failRun: 0 });
  });
  it("one whose numbers cannot be read is in no count, green or in a row; the same one failed is red", () => {
    const odd = o => full({ halves: { macOS: half(477, 477), Ubuntu: null }, ...o }), red = full({ ok: false });
    expect(f(full(), red, odd())).toMatchObject({ pass: 1, gates: 2, failRun: 1 });
    expect(f(full(), red, odd({ ok: false }))).toMatchObject({ pass: 1, gates: 3, failRun: 2 });
    expect(f(red, gate())).toMatchObject({ pass: 1, gates: 2, failRun: 0 });
  });
  it("neither ends a row of failures, and a gate that ran fewer than it had to is in it", () => {
    const red = full({ ok: false }), row = [full(), red, kept(), mac(), short(), red, kept()], r = room(...row), alarm = r.alarms.find(a => a.key === "gates");
    expect(r.by.train.f.failRun).toBe(3);
    expect(alarm).toMatchObject({ on: true, machine: 1, f: { n: 3 } });
    expect(f(...row, full()).failRun).toBe(0);
    expect(f(full(), red, red, kept()).failRun).toBe(2);
  });
});

describe("the page", () => {
  const show = async gates => {
    const [c, me] = await signedIn("tarik", { github: "tarikbc", maint: true }), { token } = await newMachine(env, me, "Mac"), now = Date.now();
    expect((await send(token, { lanes: RAILS, gates: gates.map((g, i) => ({ ...g, at: now - (gates.length - i) * HOUR })) })).status).toBe(200);
    const t = await (await call("/board/control-room?open=train", { cookie: c })).text(), sheet = t.split('data-sheet="train"')[1].split("</section>")[0];
    return { t, me, list: (sheet.split("<h3>The newest gates</h3>")[1] || "").split("</ol>")[0].split("<li").slice(1), marks: t.split('<div class="gates"')[1].split("</div>")[0] };
  };
  it("lists the newest gates, each with its kind and what each half ran", async () => {
    const many = full({ ok: false, halves: { macOS: half(477, 472, 0, { missing: ["check-a", "check-b", "<b>", "check-d", "check-e"] }), Ubuntu: half(477, 475, 2) } });
    const { list, marks } = await show([gate(), kept(), mac(), many, short(), full()]);
    expect(list).toHaveLength(5);
    expect(list[0]).toMatch(/<div class="trh ok"><i class="lamp"><\/i><b>Full gate<\/b>.*Passed · 1 hour ago · 2 pull requests.*Mac: ran 477 of 477 · Ubuntu: ran 475 of 477, 2 left out on purpose/s);
    expect(list[0]).not.toContain("ever ran");
    // Its verdict said pass
    expect(list[1]).toMatch(/<div class="trh bad">.*Failed · .*Mac: ran 476 of 477 · Ubuntu.*Never ran: check-desk</s);
    expect(list[2]).toContain("Never ran: check-a, check-b, &lt;b&gt; +2");
    expect(list[3]).toMatch(/<div class="trh"><i class="lamp"><\/i><b>The Mac&#39;s half alone<\/b>.*Not counted · .*Mac: ran 477 of 477</s);
    expect(list[3]).not.toContain("Ubuntu");
    expect(list[4]).toMatch(/<div class="trh"><i class="lamp"><\/i><b>Rests on an earlier gate<\/b>.*Not counted · .*Mac: ran 477 of 477 · Ubuntu/s);
    expect(marks).toContain('aria-label="Passed: 2. Failed: 2. Not counted: 2."');
    expect(marks.match(/<i class="\w+"/g)).toEqual(["ok", "off", "off", "bad", "bad", "ok"].map(c => `<i class="${c}"`));
    expect(marks).toContain('title="Rests on an earlier gate: Not counted. Mac: ran 477 of 477');
  });
  it("says that the numbers are not known when a gate gives none, of one half or of both", async () => {
    const { list } = await show([gate(), full({ halves: undefined }), full({ halves: { macOS: half(477, 477) } }), full({ halves: { macOS: half(5, 4) } })]);
    expect(list[0]).toContain("1 check never ran");
    expect(list[1]).toContain("Mac: ran 477 of 477 · Ubuntu: not known");
    expect(list[2]).toContain("How many checks ran is not known.");
    expect(list[3]).toMatch(/A gate of an unknown kind.*How many checks ran is not known\./s);
    for (const x of list.slice(2)) expect(x).not.toMatch(/ran \d/);
  });
  it("a passed gate whose numbers cannot be read has an empty mark, the same one failed a red one", async () => {
    const halves = { macOS: half(477, 477), Ubuntu: null }, { list, marks } = await show([full({ halves, ok: false }), full({ halves })]);
    expect(list[0]).toMatch(/<div class="trh"><i class="lamp"><\/i><b>Full gate<\/b>.*Not counted · .*Mac: ran 477 of 477 · Ubuntu: not known</s);
    expect(list[1]).toMatch(/<div class="trh bad">.*Failed · .*Ubuntu: not known</s);
    expect(marks.match(/<i class="\w+"/g)).toEqual(['<i class="bad"', '<i class="off"']);
  });
  it("says how many never ran when there are more than their names", async () => {
    const { list } = await show([full({ halves: { macOS: half(477, 470, 0, { missing: ["check-a", "check-b", "check-c"], missing_n: 7 }) } })]);
    expect(list[0]).toContain("Never ran: check-a, check-b, check-c +4<");
  });
  it("a train that rests on an earlier gate says so with its numbers, and has no end", async () => {
    const [c, me] = await signedIn("tarik", { github: "tarikbc", maint: true }), { token } = await newMachine(env, me, "Mac"), now = Date.now();
    const rail = o => ({ what: "Train a", since: now - 2 * MIN, prs: [], ...o }), rails = (...running) => ({ lanes: [{ name: "Merge trains", kind: "train", running, waiting: [] }] });
    for (const rests of ["yes", [], { halves: { macOS: half(3, 4) } }]) expect((await send(token, rails(rail({ rests })))).status, JSON.stringify(rests)).toBe(400);
    expect((await send(token, rails(rail({ rests: { halves: whole(), name: "dropped" } }), rail({ what: "Train b", rests: {} }), rail({ what: "Train c" })))).status).toBe(200);
    const trains = (await (await call("/board/control-room?open=train", { cookie: c })).text()).split('data-sheet="train"')[1].split("<h3>Readouts")[0].split("<b>Train ").slice(1);
    expect(trains[0]).toMatch(/runs for 2 minutes.*Rests on an earlier gate · Mac: ran 477 of 477 · Ubuntu: ran 475 of 477, 2 left out on purpose</s);
    expect(trains[1]).toContain("Rests on an earlier gate · How many checks ran is not known.");
    expect(trains[2]).not.toContain("Rests on");
    for (const x of trains) expect(x).not.toMatch(/Ends about|Later than/);
    const { machines, stations } = await controlRoomWords(env, { id: me, github: "tarikbc" });
    expect(machines[0].lanes[0].running.map(r => r.rests)).toEqual([{ halves: whole() }, {}, undefined]);
    expect(stations.find(s => s.id === "train").now[0].note).toContain("Rests on an earlier gate");
  });
  it("a report of the older script, with no kind, shows as before", async () => {
    const { t, list, marks } = await show([gate({ ok: false }), gate(), gate()]);
    expect(list).toEqual([]);
    expect(t).not.toMatch(/The newest gates|Not counted|checks ran|unknown kind/);
    expect(marks).toBe(' role="img" aria-label="Passed: 2. Failed: 1."><i class="bad"></i><i class="ok"></i><i class="ok"></i>');
    expect(t).toMatch(/<b>2<\/b><span>Gates passed, of the last 3<\/span>/);
  });
  it("control_room gives each gate's kind and numbers, and no green for one that ran fewer", async () => {
    const { me } = await show([short(), kept()]), { machines, stations } = await controlRoomWords(env, { id: me, github: "tarikbc" });
    expect(machines[0].gates).toMatchObject([{ ok: false, kind: "full", halves: { macOS: { listed: 477, ran: 476, missing: ["check-desk"] } } }, { ok: true, kind: "kept" }]);
    expect(stations.find(s => s.id === "train").readouts.slice(0, 2).map(r => r.value)).toEqual([0, 1]);
  });
});
