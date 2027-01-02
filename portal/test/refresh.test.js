// The Control Room's Refresh: the button on the page, and the page script's
// parts of it: what was typed and the caret kept, a press, and the page held
// back while a form is in use.
import { describe, it, expect, beforeEach } from "vitest";
import "../public/board/board.js";
import { wipe, call, signedIn } from "./helpers.js";

beforeEach(wipe);
const ZB = globalThis.ZB, MIN = 60000;

// A text field as the script sees one, sent by the Board with `sent`
const field = (id, sent = "", o = {}) => ({
  id, type: "textarea", name: "text", value: sent, defaultValue: sent, selectionStart: 0, selectionEnd: 0, selectionDirection: "none", scrollTop: 0, focused: false,
  matches: () => false, focus() { this.focused = true; }, setSelectionRange(a, b) { this.selectionStart = a; this.selectionEnd = b; }, ...o,
});

describe("the button", () => {
  it("is at the head of For you, with a place for its words", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const t = await (await call("/board/control-room", { cookie: c })).text(), head = t.split('<div class="fyh">')[1].split("</p>")[0];
    expect(head).toContain('<div class="fresh" data-fresh><span role="status"></span><button type="button" class="btn small" data-refresh>Refresh</button></div>');
    expect(t).toContain("Press Refresh to see what is new.");
  });
});

describe("a page put in again", () => {
  it("keeps the words typed and the caret in the same box", () => {
    const old = [field("a", "sent"), field("b")];
    Object.assign(old[0], { value: "sent and more", selectionStart: 4, selectionEnd: 8, scrollTop: 30 });
    const typed = ZB.keepTyped(old), caret = ZB.keepCaret(old, old[0]);
    const next = [field("new"), field("a", "sent"), field("b", "changed by a session")];
    typed(next);
    const box = caret(next);
    expect(next.map(x => x.value)).toEqual(["", "sent and more", "changed by a session"]);
    expect(box).toBe(next[1]);
    expect([box.focused, box.selectionStart, box.selectionEnd, box.scrollTop]).toEqual([true, 4, 8, 30]);
  });
  it("finds an added message's box by its place, and a field with no id by its form", () => {
    const group = { id: "reply-1" }, message = (id, value) => field(id, "", { name: "message", value, closest: () => group });
    const old = [message("reply-1-1", ""), message("reply-1-n2", "second")];
    expect(ZB.keepCaret(old, old[1])([message("reply-1-1", ""), message("reply-1-n7", "second")]).id).toBe("reply-1-n7");
    const form = action => ({ getAttribute: () => action }), reason = (action, value = "") => field("", "", { name: "reason", value, form: form(action) });
    const next = [reason("/board/9/app/refuse"), reason("/board/3/app/refuse")];
    ZB.keepTyped([reason("/board/3/app/refuse", "too big")])(next);
    expect(next.map(x => x.value)).toEqual(["", "too big"]);
  });
  it("keeps a ticked box and a picked choice, and leaves the untouched as the Board sends it", () => {
    const tick = checked => field("older", "", { type: "checkbox", checked, defaultChecked: false });
    const select = selectedIndex => field("how", "", { type: "select-one", selectedIndex, value: ["fixes", "part"][selectedIndex], options: [{ defaultSelected: false }, { defaultSelected: false }] });
    expect([ZB.changed(select(0)), ZB.changed(select(1)), ZB.changed(tick(false))]).toEqual([false, true, false]);
    const next = [tick(false), select(0)];
    ZB.keepTyped([tick(true), select(1)])(next);
    expect([next[0].checked, next[1].value]).toEqual([true, "part"]);
  });
  it("puts no focus anywhere when the box is gone, or when none had it", () => {
    const old = [field("a")], next = [field("b")];
    expect(ZB.keepCaret(old, old[0])(next)).toBeNull();
    expect(ZB.keepCaret(old, { id: "elsewhere" })(old)).toBeNull();
    expect([next[0].focused, old[0].focused]).toEqual([false, false]);
  });
});

describe("a press", () => {
  const press = reads => {
    const said = [], waited = [], run = ZB.refresher({ wait: async () => { waited.push(reads.length); }, read: async () => reads.shift(), show: s => said.push(s) });
    return { run, said, waited };
  };
  it("reads once, and says it is up to date", async () => {
    const p = press([true]);
    await p.run();
    expect(p.said).toEqual(["reading", "done"]);
  });
  it("says that a read failed", async () => {
    const p = press([false]);
    await p.run();
    expect(p.said).toEqual(["reading", "failed"]);
  });
  it("waits for an answer that is on its way, then reads again", async () => {
    const p = press(["later", true]);
    await p.run();
    expect([p.waited, p.said]).toEqual([[2, 1], ["reading", "done"]]);
  });
  it("is one read however often it is pressed meanwhile", async () => {
    const p = press([true, true]);
    await Promise.all([p.run(), p.run()]);
    expect([p.waited.length, p.said]).toEqual([1, ["reading", "done"]]);
  });
});

describe("a form in use", () => {
  it("holds the page back and tells that there is something new, asked no more often", async () => {
    const s = { t: 0, typing: true, page: "a", board: "a", asked: 0, swaps: 0, told: [] };
    const tick = ZB.watcher({ hidden: () => false, busy: () => false, held: () => s.typing, hold: x => s.told.push(x), stamp: () => s.page, now: () => s.t, ask: async () => { s.asked++; return s.board; }, swap: async () => { s.swaps++; s.page = s.board; } });
    s.t = 15000; await tick();
    s.board = "b"; s.t = 30000; await tick();
    // Past the minute too: what is typed stays where it is
    s.t = 2 * MIN; await tick();
    expect([s.asked, s.swaps, s.told]).toEqual([3, 0, [false, true, true]]);
    s.typing = false; s.t += 15000; await tick();
    expect([s.asked, s.swaps]).toEqual([4, 1]);
  });
});
