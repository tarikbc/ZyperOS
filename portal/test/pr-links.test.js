// What the "Board item" check of a pull request says (.github/workflows/pr-body.yml),
// from the reader that the webhook uses. How a link reads: github.test.js.
import { describe, expect, it } from "vitest";
import { boardCheck, namedOnly } from "../src/pr-links.js";

const at = n => `zyperos.com/board/${n}`, marks = r => r.lines.filter(l => l.startsWith("::")).map(l => l.split("::")[1]);

describe("an item named with no word before its address", () => {
  it.each([
    ["#1005, the address alone", `## Board item\n\nhttps://${at(209)} (USB SSH mode that stays on while the handheld is on)`, [209]],
    ["#1286, a word that says no relation", `Board item: https://${at(380)}\n\nMore text.`, [380]],
    ["#1225, a link", `Fixes [#241](https://${at(241)}).`, []],
    ["#1171, both of two", `Part of ${at(250)} and ${at(225)}\n\n- #250: more, see ${at(250)}`, []],
    ["#1027, one linked and one mentioned", `Part of ${at(91)}\n\nNot the fault of the [R46H test item](https://${at(229)}).`, [229]],
    ["the template, not filled in", `<!-- "Fixes ${at(123)}" -->\n\nFixes zyperos.com/board/\n`, []],
    ["only in code or in a quote", `\`${at(1)}\`\n> ${at(2)}\n\`\`\`\nFixes ${at(3)}\n\`\`\``, []],
    ["nothing", "", []],
  ])("%s", (_, body, named) => expect(namedOnly(body)).toEqual(named));
});

describe("the check", () => {
  it("warns a maintainer's pull request and lets it pass", () => {
    const r = boardCheck(`https://${at(209)}`, false);
    expect(r.stop).toBe(false);
    expect(marks(r)).toEqual(["warning title=Board item 209"]);
    expect(r.lines[0]).toContain(`Write "Fixes ${at(209)}" or "Part of ${at(209)}"`);
  });
  it("stops an outside one that names an item without the word, and does not tell it to post one", () => {
    const r = boardCheck(`https://${at(209)}`, true);
    expect(r.stop).toBe(true);
    expect(marks(r)).toEqual(["warning title=Board item 209"]);
    expect(r.lines.join("\n")).not.toContain("No item yet?");
  });
  it("stops an outside one with no item, and says where to post one", () => {
    const r = boardCheck("## Board item\n\nFixes zyperos.com/board/\n", true);
    expect(r.stop).toBe(true);
    expect(r.lines.at(-1)).toContain("https://zyperos.com/board/new");
  });
  it("lets a linked one pass, and only notes an item that is mentioned beside it", () => {
    const r = boardCheck(`Part of ${at(91)}\n\nSee ${at(229)}.`, true);
    expect(r).toMatchObject({ stop: false, lines: ["It is part of Board item 91.", expect.stringContaining("::notice title=Board item 229::")] });
  });
  it("asks nothing of a maintainer's pull request that names no item", () => {
    expect(boardCheck("A repair.", false)).toEqual({ stop: false, lines: ["No Board item in the description, and this pull request needs none."] });
  });
  it("prints numbers of a stranger's text, never its words, and ten items at most", () => {
    const r = boardCheck(Array.from({ length: 40 }, (_, i) => `https://${at(i + 1)}%0A::error::x`).join("\n"), false);
    expect(marks(r)).toHaveLength(10);
    expect(r.lines.join("\n")).not.toContain("error");
  });
});
