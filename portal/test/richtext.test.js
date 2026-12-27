// Posts and comments drawn from the marks people type (public/board/richtext.js)
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { draw, plain, DEPTH, LONG, LINES, MARKS } from "../public/board/richtext.js";
import "../public/board/board.js";
import { marksKept, toEnglish } from "../src/translate.js";
import { wipe, call, signedIn, request } from "./helpers.js";

const p = s => `<p>${s}</p>`;
const a = (href, words, host = "") => `<a href="${href}" rel="nofollow ugc noopener">${words}</a>${host && ` <span class="host">(${host})</span>`}`;

describe("a text with marks", () => {
  it("bold, italic, both, and code", () => {
    expect(draw("**a** *b* ***c*** `d`")).toBe(p("<strong>a</strong> <em>b</em> <strong><em>c</em></strong> <code>d</code>"));
    expect(draw("**a *b* c**")).toBe(p("<strong>a <em>b</em> c</strong>"));
    expect(draw("`**a**` ``b ` c``")).toBe(p("<code>**a**</code> <code>b ` c</code>"));
    expect(draw("これは**太字**です")).toBe(p("これは<strong>太字</strong>です"));
  });
  it("lists, and steps in a list, with the numbers that were typed", () => {
    expect(draw("- a\n  1. b\n  2. c\n- d")).toBe("<ul><li><p>a</p><ol><li><p>b</p></li><li><p>c</p></li></ol></li><li><p>d</p></li></ul>");
    expect(draw("3. a\n4. b\n7. c")).toBe('<ol start="3"><li><p>a</p></li><li><p>b</p></li><li value="7"><p>c</p></li></ol>');
    expect(draw("So:\n- a\n- b\n\nyes")).toBe(p("So:") + "<ul><li><p>a</p></li><li><p>b</p></li></ul>" + p("yes"));
    expect(draw("1. a\n   ```\n   x\n     y\n   ```\n2. b")).toBe('<ol><li><p>a</p><pre tabindex="0"><code>x\n  y</code></pre></li><li><p>b</p></li></ol>');
  });
  it("quotes, headings and blocks of code", () => {
    expect(draw("She said:\n> a\n> **b**\n\nyes")).toBe(p("She said:") + `<blockquote>${p("a\n<strong>b</strong>")}</blockquote>` + p("yes"));
    expect(draw("# a\n\n## b\nc\n\n### d")).toBe("<h3>a</h3><h3>b</h3><p>c</p><h4>d</h4>");
    expect(draw("```sh\n<b> *x*\n- y\n```")).toBe('<pre tabindex="0"><code>&lt;b&gt; *x*\n- y</code></pre>');
  });
  it("line breaks and spaces stay", () => {
    expect(draw("a\r\n  b   c\n\n\nd")).toBe(p("a\n  b   c") + p("d"));
  });
});

describe("a text that was written with no marks in mind", () => {
  // Nothing of it is taken for a mark, so no character is lost
  for (const s of ["zy_audio and __init__ and _start_", "*.sh and *.txt, *.a,*.b", "2 * 3 * 4 and a*b*c", "/*a*/ and /** b */", "*** strikers: SIGABRT (abort)", "**********************************.",
    "[port] a [error] [aurora::gl] [gl] b", "#zy_audio=SPK", "#!/bin/sh", "-5 fps, -flag", "1.1.3 is out", "2026. It was", "a ` b", "``` a", "```\nnever closed", "** a ** b", "C:\\*.* and *", "a\n- one line of a log\nb", "a\n# a comment\nb", "# a comment\nb",
    "width = 640\n> \"/roms/a.jpg\"\n< \"/roms/a.jpg\"\nmore", "> a\n> b\nmore".replace(/^/, "log\n"), "    - far in", "()[]{}()", "[a] (b)", "[a](b)"])
    it(JSON.stringify(s), () => { expect(draw(s)).toBe(p(s.replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]))); });
});

describe("a link", () => {
  it("an address is one, without the mark that ends the sentence", () => {
    expect(draw("See https://a.com/b_(c)?d=1&e=2.")).toBe(p(`See ${a("https://a.com/b_(c)?d=1&amp;e=2", "https://a.com/b_(c)?d=1&amp;e=2")}.`));
    expect(draw("(https://a.com/b), **https://a.com/c**")).toBe(p(`(${a("https://a.com/b", "https://a.com/b")}), <strong>${a("https://a.com/c", "https://a.com/c")}</strong>`));
  });
  it("words that are not the address have its host beside them", () => {
    expect(draw("[the page](https://a.com/b)")).toBe(p(a("https://a.com/b", "the page", "a.com")));
    expect(draw("[github.com](https://evil.com/)")).toBe(p(a("https://evil.com/", "github.com", "evil.com")));
    expect(draw("[https://github.com/x](https://evil.com/)")).toContain("(evil.com)");
    expect(draw("[github.com.evil.com](https://github.com/)")).toContain("(github.com)");
    expect(draw("[a.com@evil](https://a.com/)")).toContain("(a.com)");
    expect(draw("[a.com/b](https://a.com/b)")).toBe(p(a("https://a.com/b", "a.com/b")));
    // A page of our own needs none, unless its words name another place
    expect(draw("[the bug](https://zyperos.com/board/302)")).toBe(p(a("https://zyperos.com/board/302", "the bug")));
    expect(draw("[github.com/x](https://zyperos.com/board/302)")).toContain("(zyperos.com)");
    expect(draw("[x](https://zyperos.com.evil.com/)")).toContain("(zyperos.com.evil.com)");
    expect(draw("[x](http://zyperos.com/)")).toContain("(zyperos.com)");
    // A host with letters that look like others shows as it is asked for
    expect(draw("https://g\u0456thub.com/")).toMatch(/\(xn--[\w-]+\.com\)/);
  });
  it("only http and https, with no name before the host", () => {
    for (const s of ["[x](javascript:alert(1))", "[x](JaVaScRiPt:alert(1))", "[x](data:text/html,a)", "[x](//a.com)", "[x](/board/1)", "[x](https://)", "[x](https://github.com@evil.com/)", "https://github.com@evil.com/", "[x](ftp://a.com)", "[ ](javascript:a)"]) expect(draw(s), s).not.toContain("<a");
    expect(draw("![x](https://a.com/b.png)")).not.toContain("<img");
    // Nor any, where links are off: the address stands there as words
    expect(draw("[**x**](https://a.com/?a&b) https://b.com/ *y*", { links: false })).toBe(p("<strong>x</strong> (https://a.com/?a&amp;b) https://b.com/ <em>y</em>"));
  });
});

// Every tag that a text could make, whatever it says
const ALLOWED = /^(?:<\/?(?:p|strong|em|code|ul|ol|li|h3|h4|blockquote|a|span|pre)>|<ol start="\d+">|<li value="\d+">|<pre tabindex="0">|<span class="host">|<a href="https?:\/\/[^"<>\s]+" rel="nofollow ugc noopener">)$/;
function onlyOurs(h) {
  const open = [];
  for (const [t, name] of h.matchAll(/<\/?(\w+)[^>]*>?/g)) {
    if (!ALLOWED.test(t)) return "tag " + t;
    if (t[1] !== "/") open.push(name); else if (open.pop() !== name) return "order " + t;
  }
  return open.length ? "open " + open.join() : /&(?!(?:amp|lt|gt|quot|#39);)/.test(h) ? "escape" : "";
}
describe("nasty texts", () => {
  it("make no tag, attribute or address of their own", () => {
    for (const s of ["<script>alert(1)</script>", "<img src=x onerror=alert(1)>", "**<b onclick=x>**", "`</code><script>`", "```\n</code></pre><script>\n```", "- <li>\n- </ul>", "> </blockquote>",
      '[a"b](https://a.com/"onmouseover="x)', "[a](https://a.com/'x'<b>)", '[<img src=x>](https://a.com)', "https://a.com/<script>", 'https://a.com/"x', "&lt;b&gt; &#60;", "[**a](https://a.com)**", "*[a*](https://a.com)", "`[a`](https://a.com)", "[a](https://a.com/`b`)", "\u202Ehttps://a.com", "a\0b"]) expect(onlyOurs(draw(s)), s).toBe("");
    expect(draw("&lt;b&gt;")).toBe(p("&amp;lt;b&amp;gt;"));
  });
  it("any mix of marks closes every tag it opens", () => {
    const bits = ["*", "**", "***", "`", "``", "```\n", "\n", "\n\n", "- ", "  ", "1. ", "> ", "# ", "## ", "[", "](https://a.com/", ")", "https://b.org/x", "a", "B9", "<", ">", '"', "'", "&", "_", "\t", "字", "😀", "\\"];
    let seed = 7;
    const next = n => (seed = (seed * 48271) % 2147483647) % n;
    for (let i = 0; i < 4000; i++) {
      let s = "";
      for (let k = next(40) + 1; k; k--) s += bits[next(bits.length)];
      expect(onlyOurs(draw(s)), JSON.stringify(s)).toBe("");
    }
  });
  // Far longer than a text may be, of each mark: work that grows with the square
  // of the length would not end here. No clock: a busy computer is slow too
  it("the longest and worst ones close every tag, and do not grow", () => {
    const FAR = { long: Infinity, lines: Infinity, marks: Infinity }, SIZE = 300000;
    for (const u of ["*", "**", "*a ", "**a *b ", "a* ", "[", "[a](", "[a](http://", "http://", "http://a.b/(", "`", "` `` ", "> ", "> > > > > a\n", "- ", "- a\n", "- a\n  - b\n    - c\n", "1. ", "```\n", "````\n```\n", "# a\n", " ", "\t", " \t", "\n", "\r", "- \t ", "[a](http://a.b/)", "<", "\ud83d"]) {
      const s = u.repeat(Math.ceil(SIZE / u.length)).slice(0, SIZE), short = s.slice(0, LONG);
      expect(draw(s, FAR).length, JSON.stringify(u)).toBeLessThan(SIZE * 16);
      expect(onlyOurs(draw(short)), JSON.stringify(u)).toBe("");
      plain(short);
    }
  }, 300000);
  it("the first marks are drawn, and the rest stays as it was typed", () => {
    for (const [u, tag] of [["*a* ", "<em>"], ["`a` ", "<code>"], ["https://a.b/ ", "<a "], ["[a](https://a.b/) ", "<a "], ["**a**\n", "<strong>"]]) {
      const h = draw(u.repeat(MARKS + 50));
      expect(h.split(tag).length - 1, u).toBe(MARKS);
      expect(h.split(u.trim()).length - 1, u).toBeGreaterThanOrEqual(50);
      expect(onlyOurs(h), u).toBe("");
    }
  });
  it("lists and quotes in each other end at a depth, and a text too long is shown as typed", () => {
    const h = draw(Array.from({ length: 12 }, (_, i) => "  ".repeat(i) + "- a").join("\n"));
    expect(h.split("<ul>").length - 1).toBe(DEPTH);
    expect(draw("> ".repeat(30) + "a").split("<blockquote>").length - 1).toBe(DEPTH);
    expect(draw("**a** " + "b".repeat(LONG))).toMatch(/^<p>\*\*a\*\* b/);
    expect(draw("<b>" + "b".repeat(LONG))).toMatch(/^<p>&lt;b&gt;b/);
    expect(draw("**a**\n".repeat(LINES + 1))).toMatch(/^<p>\*\*a\*\*\n/);
  });
});

describe("the same text as plain words", () => {
  it("has no marks", () => {
    expect(plain("## a\n**b** and `c`\n\n- d\n- [e](https://a.com)")).toBe("a\n\nb and c\n\n- d\n- e");
    expect(plain("[e](https://a.com/x)", { urls: true })).toBe("e (https://a.com/x)");
    expect(plain("*.sh and __init__\n> x\ny")).toBe("*.sh and __init__\n> x\ny");
    expect(plain(null)).toBe("");
  });
  it("a translation that broke the marks shows as words", async () => {
    expect(marksKept("**a** `b`", "`c` **d**")).toBe(true);
    expect(marksKept("**a**", "**d")).toBe(false);
    const ai = body => ({ AI: { run: async () => ({ response: { lang: "pt", title: "", body } }) } });
    expect((await toEnglish(ai("**hello** there"), { body: "**oi** gente" })).body).toBe("**hello** there");
    expect((await toEnglish(ai("**hello** `x` there"), { body: "**oi** gente" })).body).toBe("hello x there");
  });
});

describe("on the page", () => {
  beforeEach(wipe);
  it("a post and its comments are drawn, and the page's description has no marks", async () => {
    const [c, pid] = await signedIn("nora");
    const id = await request({ status: "accepted", body: "**Black** screen\n\n- one\n- two", person_id: pid });
    await call(`/board/${id}/comment`, { method: "POST", cookie: c, form: { body: "It is `x.txt`, <b>not</b> **y**" } });
    expect((await env.DB.prepare("SELECT body FROM comments").first()).body).toBe("It is `x.txt`, <b>not</b> **y**");
    const t = await (await call(`/board/${id}`, { cookie: c })).text();
    expect(t).toContain('<div class="body rich"><p><strong>Black</strong> screen</p><ul>');
    expect(t).toContain('<div class="rich"><p>It is <code>x.txt</code>, &lt;b&gt;not&lt;/b&gt; <strong>y</strong></p></div>');
    expect(t).toContain('<meta name="description" content="Black screen - one - two">');
    // The buttons wait for the script; the field works without it
    expect(t).toMatch(/<div class="fmt"[^>]* hidden>/);
    expect(t).toContain('<textarea id="cmt" name="body"');
  });
  it("a comment of a young account has no links until the account counts", async () => {
    const [c, pid] = await signedIn("new", { young: true }), id = await request({ status: "accepted" });
    await call(`/board/${id}/comment`, { method: "POST", cookie: c, form: { body: "**See** [this](https://a.example/x) and https://b.example/" } });
    const shown = async () => (await call(`/board/${id}`)).text();
    let t = await shown();
    expect(t).toContain("<strong>See</strong> this (https://a.example/x) and https://b.example/");
    expect(t).not.toMatch(/<a\b[^>]*\.example/);
    await env.DB.batch([env.DB.prepare("UPDATE people SET seasoned_at = 1 WHERE id = ?").bind(pid)]);
    t = await (await call(`/board/${id}`, { cookie: c })).text();
    expect(t).toContain('<a href="https://a.example/x" rel="nofollow ugc noopener">this</a>');
    // A developer's always has them
    await env.DB.batch([env.DB.prepare("UPDATE people SET seasoned_at = NULL WHERE id = ?").bind(pid), env.DB.prepare("UPDATE comments SET is_dev = 1")]);
    expect(await (await call(`/board/${id}`, { cookie: c })).text()).toContain('<a href="https://a.example/x"');
  });
  it("the post form and the edit form have the buttons too", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", body: "**a**" });
    for (const path of ["/board/new?kind=bug", "/board/new?kind=idea", `/board/${id}/edit`]) {
      const t = await (await call(path, { cookie: m })).text();
      expect(t, path).toContain('data-fmt="body"');
      expect(t.split('id="body-shown"'), path).toHaveLength(2);
    }
    // The edit form gives the text as it was typed
    expect(await (await call(`/board/${id}/edit`, { cookie: m })).text()).toContain(">**a**</textarea>");
  });
});

describe("the buttons over a field", () => {
  const press = (kind, v, from = 0, to = v.length) => { const m = globalThis.ZB.mark(kind, v, from, to), r = v.slice(0, m.from) + m.text + v.slice(m.to); return [r, r.slice(m.start, m.end)]; };
  it("put the marks, and take them away again", () => {
    expect(press("bold", "a word here", 2, 7)).toEqual(["a **word** here", "word"]);
    expect(press("bold", "a **word** here", 4, 8)).toEqual(["a word here", "word"]);
    expect(press("bold", "- a\n- b")).toEqual(["- **a**\n- **b**", "- **a**\n- **b**"]);
    expect(press("bold", "- **a**\n- **b**")[0]).toBe("- a\n- b");
    expect(press("list", "a\nb")[0]).toBe("- a\n- b");
    expect(press("steps", "- a\n- b")[0]).toBe("1. a\n2. b");
    expect(press("steps", "1. a\n2. b")[0]).toBe("a\nb");
    expect(press("code", "a b", 2, 3)).toEqual(["a `b`", "b"]);
    expect(press("code", "a\nb")[0]).toBe("```\na\nb\n```");
    expect(press("link", "see this", 4, 8)).toEqual(["see [this](https://)", "https://"]);
    expect(press("link", "https://a.b/c")).toEqual(["[](https://a.b/c)", ""]);
  });
});
