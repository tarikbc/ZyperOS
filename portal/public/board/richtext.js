// A post's and a comment's text, drawn: bold, italic, lists, steps, quotes,
// links, code and small headings, from the marks people type already. The
// Board keeps the text as it was typed; this makes its HTML when a page is
// drawn (src/richtext.js) and for Preview in the browser (board.js), so both
// show the same.
//
// Safe by its build: each piece of the text goes out through esc(), and every
// tag here is written by this file. The text can choose no tag, no attribute
// but a link's address (http or https, read with new URL), and no picture.
//
// Many posts are logs, pasted with no marks in mind. So a mark counts only
// where nobody writes it by chance: __init__, *.sh, 2 * 3 and a "> " in the
// middle of a log stay as they are.
//
// Every step reads the text once: a line is never searched again for each
// mark in it, patterns repeat nothing inside a repeat, and lists in lists end
// at DEPTH. What is longer than LONG or LINES is shown as it was typed, and so
// is what comes after the first MARKS bold words, links and pieces of code.
const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
const esc = v => v.replace(/[&<>"']/g, c => ESC[c]);
export const DEPTH = 4, LONG = 20000, LINES = 2000, URL_LONG = 1000, WORDS_LONG = 300, MARKS = 300;

// ---- one line: code, links, then bold and italic ----

// A letter or a digit that a word goes on with. Scripts with no space between
// words do not count: 「これは**太字**です」 is bold.
const isWord = c => !!c && /[\p{L}\p{N}_]/u.test(c) && !/[\p{Script=Han}\p{Script=Hiragana}\p{Script=Katakana}\p{Script=Hangul}\p{Script=Thai}]/u.test(c);
const isSpace = c => !c || /\s/.test(c);
const opensAfter = c => isSpace(c) || (!isWord(c) && c !== "/" && c !== "\\" && c !== "*");
const opensBefore = c => !isSpace(c) && (/[\p{L}\p{N}"'“‘([`¿¡#@+-]/u.test(c));
const before = (s, i) => i <= 0 ? "" : /[\uDC00-\uDFFF]/.test(s[i - 1]) && i > 1 ? s.slice(i - 2, i) : s[i - 1];
const after = (s, i) => i >= s.length ? "" : String.fromCodePoint(s.codePointAt(i));

// The address, when it is one that a text may link to
function address(s) {
  if (s.length > URL_LONG || !/^https?:\/\//i.test(s)) return null;
  let u;
  try { u = new URL(s); } catch { return null; }
  return (u.protocol === "http:" || u.protocol === "https:") && u.hostname && !u.username && !u.password ? u : null;
}
// The words say where the link goes: they begin with its own host
function saysHost(words, u) {
  const w = words.trim().toLowerCase().replace(/^https?:\/\//, "");
  return [u.host, u.host.replace(/^www\./, "")].some(h => w.startsWith(h) && !/[^/?#]/.test(w[h.length] || "/"));
}
// A page of ZyperOS's own needs no host beside its words, unless they read as
// some other address
const OWN = "https://zyperos.com/";
const ours = (words, u) => u.href.startsWith(OWN) && !/:\/\/|[\p{L}\p{N}]\.\p{L}{2}/u.test(words);
function link(o, url, u, words, plainWords) {
  if (o.plain) return plainWords === url || !o.urls ? plainWords : `${plainWords} (${url})`;
  // A post that nobody has read yet takes a visitor nowhere: words and address
  if (!o.links) return plainWords === url ? words : `${words} (${esc(url)})`;
  // Other words than the address: the place it goes to stands beside them
  return `<a href="${esc(u.href)}" rel="nofollow ugc noopener">${words}</a>${saysHost(plainWords, u) || ours(plainWords, u) ? "" : ` <span class="host">(${esc(u.host)})</span>`}`;
}
// Where an address that begins at i ends: at a space, a quote or < >, at a )
// that it did not open, and before the marks that end a sentence
function urlEnd(s, i) {
  let e = i, open = 0;
  for (; e < s.length && e - i <= URL_LONG; e++) {
    const c = s[e];
    if (/[\s<>"`]/.test(c)) break;
    if (c === "(") open++;
    if (c === ")" && --open < 0) break;
  }
  return e;
}

// Where the next thing to look at is, so that plain words are passed at once
const NEXT = /[`*[]|https?:\/\//gi;
function line(s, o, inLink = false) {
  NEXT.lastIndex = 0;
  if (o.left <= 0 || !NEXT.test(s)) return o.plain ? s : esc(s);
  // Code first: where each run of ` has its next one of the same length
  const ticks = [...s.matchAll(/`+/g)], next = new Map(), pair = new Map();
  for (let k = ticks.length - 1; k >= 0; k--) { const n = ticks[k][0].length; if (next.has(n)) pair.set(ticks[k].index, next.get(n)); next.set(n, ticks[k].index); }
  // out: finished pieces, and the stars that may open bold or italic
  const out = [], stars = [], waiting = [0, 0, 0, 0], round = [0, 0, 0, 0];
  let from = 0, i = 0;
  const text = to => { if (to > from) out.push(o.plain ? s.slice(from, to) : esc(s.slice(from, to))); };
  while (i < s.length && !(o.left <= 0)) {
    NEXT.lastIndex = i;
    const hit = NEXT.exec(s);
    if (!hit) break;
    i = hit.index;
    const c = s[i];
    if (c === "`") {
      let n = 1; while (s[i + n] === "`") n++;
      const end = pair.get(i);
      if (end == null) { i += n; continue; }
      const code = s.slice(i + n, end);
      text(i); out.push(o.plain ? code : `<code>${esc(code)}</code>`);
      i = from = end + n; o.left--;
    } else if (c === "*") {
      let n = 1; while (s[i + n] === "*") n++;
      const was = before(s, i), will = after(s, i + n);
      if (n <= 3 && waiting[n] && !isSpace(was) && !isWord(will)) {
        text(i); from = i + n;
        // The nearest one of its kind; those after it, and older ones of the
        // same kind, stay as they were typed: at most three are in each other
        let at;
        do { at = stars.pop(); if (at.round === round[at.n]) waiting[at.n]--; } while (at.n !== n);
        waiting[n] = 0; round[n]++; o.left--;
        out[at.out] = o.plain ? "" : ["", "<em>", "<strong>", "<strong><em>"][n];
        out.push(o.plain ? "" : ["", "</em>", "</strong>", "</em></strong>"][n]);
      } else if (n <= 3 && opensAfter(was) && opensBefore(will)) {
        text(i); from = i + n;
        stars.push({ n, round: round[n], out: out.length }); waiting[n]++;
        out.push("*".repeat(n));
      }
      i += n;
    } else if (c === "[" && !inLink) {
      // [words](address), with no [ in the words
      let e = i + 1;
      while (e < s.length && e - i <= WORDS_LONG && s[e] !== "]" && s[e] !== "[") e++;
      if (s[e] !== "]" || !/^\(https?:\/\//i.test(s.slice(e + 1, e + 10))) { i++; continue; }
      const end = urlEnd(s, e + 2), url = s.slice(e + 2, end), u = s[end] === ")" && address(url), words = s.slice(i + 1, e);
      if (!u || !/[\p{L}\p{N}\p{P}\p{S}]/u.test(words)) { i++; continue; }
      text(i); out.push(link(o, url, u, o.plain ? "" : line(words, o, true), line(words, { plain: true }, true)));
      i = from = end + 1; o.left--;
    } else if (hit[0].length > 1 && !inLink && !isWord(before(s, i))) {
      let e = urlEnd(s, i);
      while (e > i && /[.,;:!?*'’\]]/.test(s[e - 1])) e--;
      const url = s.slice(i, e), u = address(url);
      if (!u) { i = Math.max(e, i + 1); continue; }
      text(i); out.push(link(o, url, u, esc(url), url));
      i = from = e; o.left--;
    } else i++;
  }
  text(s.length);
  return out.join("");
}

// ---- the lines: what is a list, a quote, code, a heading or a paragraph ----

const blank = l => !/\S/.test(l);
const indent = l => { let n = 0; while (l[n] === " ") n++; return n; };
const cut = (l, n) => l.slice(Math.min(n, indent(l)));
// "- a", "* a", "1. a" or "1) a", at most three spaces in
function item(l) {
  const at = indent(l), m = at <= 3 && /[-*1-9]/.test(l[at] || "") && /^(?:([-*])|([1-9]\d{0,2})[.)]) (?=.*\S)/.exec(l.slice(at));
  return m ? { at, wide: at + m[0].length, kind: m[1] ? "ul" : "ol", n: Number(m[2]) || 0 } : null;
}
const fence = l => { const m = /^ {0,3}(`{3,})([^`]*)$/.exec(l); return m && m[2].length <= 40 ? { n: m[1].length, at: indent(l) } : null; };
const closes = (l, n) => { const m = /^ {0,3}(`{3,}) *$/.exec(l); return !!m && m[1].length >= n; };
const quoted = l => /^ {0,3}>(?: |$)/.test(l);
const heading = l => /^(#{1,3}) (?=.*\S)/.exec(l);

function blocks(ls, o, depth) {
  const out = [], p = [];
  const flush = () => { if (p.length) { out.push(o.plain ? p.map(l => line(l, o)).join("\n") : `<p>${p.map(l => line(l, o)).join("\n")}</p>`); p.length = 0; } };
  // The last line that can close a ``` of each length: with none after it, it opens nothing
  let lastClose = -1, longest = 0;
  for (let k = ls.length - 1; k >= 0; k--) if (ls[k].includes("```") && closes(ls[k], 3)) { lastClose = Math.max(lastClose, k); longest = Math.max(longest, ls[k].trim().length); }
  // Lines that belong together, with text right before and right after them
  // and only one of them, are a line of that text
  const alone = (i, end) => end - i === 1 && i > 0 && !blank(ls[i - 1]) && end < ls.length && !blank(ls[end]) && p.length > 0;
  let i = 0;
  while (i < ls.length) {
    const l = ls[i];
    if (blank(l)) { flush(); i++; continue; }
    const f = i < lastClose && fence(l);
    if (f && f.n <= longest) {
      let e = i + 1;
      while (e < ls.length && !closes(ls[e], f.n)) e++;
      if (e < ls.length) {
        flush();
        const code = ls.slice(i + 1, e).map(x => cut(x, f.at)).join("\n");
        out.push(o.plain ? code : `<pre tabindex="0"><code>${esc(code)}</code></pre>`);
        i = e + 1; continue;
      }
      // None closes it, nor one as long: do not look again
      longest = f.n - 1;
    }
    // A heading begins a part of the text. One # is a shell's comment too, so
    // it is a heading only on a line of its own
    const h = depth === 0 && !p.length && heading(l);
    if (h && (h[1].length > 1 || i + 1 >= ls.length || blank(ls[i + 1]))) {
      const words = line(l.slice(h[0].length).trim(), o), tag = h[1].length === 3 ? "h4" : "h3";
      out.push(o.plain ? words : `<${tag}>${words}</${tag}>`);
      i++; continue;
    }
    if (quoted(l) && depth < DEPTH) {
      let e = i; while (e < ls.length && quoted(ls[e])) e++;
      // In the middle of a log a > is no quote, however many there are
      if (!(p.length && e < ls.length && !blank(ls[e]))) {
        flush();
        const inner = blocks(ls.slice(i, e).map(x => x.replace(/^ {0,3}> ?/, "")), o, depth + 1);
        if (inner) out.push(o.plain ? inner : `<blockquote>${inner}</blockquote>`);
        i = e; continue;
      }
      while (i < e) p.push(ls[i++]);
      continue;
    }
    const first = depth < DEPTH && item(l);
    if (first) {
      const items = [];
      let e = i, end = i;
      while (e < ls.length) {
        const it = item(ls[e]);
        if (blank(ls[e])) { e++; continue; }
        if (it && it.kind === first.kind && it.at < first.at + 2) items.push({ n: it.n, ls: [ls[e].slice(it.wide)], wide: it.wide });
        else if (indent(ls[e]) >= first.at + 2) { const x = items[items.length - 1]; while (end < e) { x.ls.push(""); end++; } x.ls.push(cut(ls[e], x.wide)); }
        else break;
        end = ++e;
      }
      if (alone(i, end)) { p.push(l); i++; continue; }
      flush();
      let count = first.n - 1;
      const start = first.kind === "ol" && first.n !== 1 ? ` start="${first.n}"` : "";
      const lis = items.map(x => {
        const inner = blocks(x.ls, o, depth + 1);
        if (o.plain) return `${first.kind === "ol" ? `${x.n}.` : "-"} ${inner.replace(/\n(?=.)/g, "\n  ")}`;
        // The number that was typed, whatever comes before it
        const value = first.kind === "ol" && x.n !== ++count ? ` value="${count = x.n}"` : "";
        return `<li${value}>${inner}</li>`;
      });
      out.push(o.plain ? lis.join("\n") : `<${first.kind}${start}>${lis.join("")}</${first.kind}>`);
      i = end; continue;
    }
    p.push(l); i++;
  }
  flush();
  return out.join(o.plain ? "\n\n" : "");
}

const linesOf = s => s.replace(/\r\n?/g, "\n").split("\n").map(l => l.includes("\t") ? l.replace(/^[ \t]+/, w => w.replace(/\t/g, "    ")) : l);
// The text as HTML. links: false writes an address and makes no link of it
export function draw(text, { links = true, long = LONG, lines = LINES, marks = MARKS } = {}) {
  const s = String(text ?? ""), ls = s.length > long ? [] : linesOf(s);
  return !ls.length || ls.length > lines ? `<p>${esc(s)}</p>` : blocks(ls, { links, left: marks }, 0);
}
// The text with no marks, for the places that show plain words. urls: a
// link's address after its words
export function plain(text, { urls = false } = {}) {
  const s = String(text ?? ""), ls = s.length > LONG ? [] : linesOf(s);
  return !ls.length || ls.length > LINES ? s : blocks(ls, { plain: true, urls }, 0);
}
