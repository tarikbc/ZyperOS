// What a pull request's text says of the Board's items. The Board's webhook
// reads it here (github.js), and so do the checks of a pull request on GitHub
// (.github/workflows/pr-body.yml and pr-board.yml, with tools/pr-links.mjs), so
// a check never takes a line that the Board leaves out. No imports: the checks
// run this file with plain Node, with nothing installed.

// The items a pull request's text links: "Fixes" or "Part of" as the first word
// of a sentence (at the start of a line, after a list's mark, or after . ! ? or
// : and a space; a colon may follow it), then the address, plain or as a
// Markdown link, or several of them with commas and "and". What is in a quote,
// in code or in a comment is no sentence of the author's, and an address with
// no word before it says no relation. An item named twice counts by its last word.
// Each pattern reads a run of spaces one way only, so a long text costs its length
const NOT_SAID = /<!--[\s\S]*?(?:-->|$(?![\s\S]))|^[ \t]*(`{3,}|~{3,})[^`\n]*(?:\n[\s\S]*?(?:^[ \t]*\1[`~]*[ \t]*$|$(?![\s\S]))|$(?![\s\S]))|^[ \t]*(?:[-*+][ \t]+)*>[^\n]*|(?<!`)(`+)(?!`)(?:(?!\n[ \t]*\n)[\s\S])*?(?<!`)\2(?!`)/gm;
const GAP = "(?:[ \\t]+(?:\\n[ \\t]*)?|\\n[ \\t]*)", ADDRESS = "(?:https?:\\/\\/)?zyperos\\.com\\/board\\/(\\d+)\\b";
const ITEM = `(?:\\[(?:[^\\[\\]\\n]|\\[[^\\[\\]\\n]*\\])*\\]\\(${ADDRESS}[^)\\n]*\\)|${ADDRESS})`, ONE = ITEM.replaceAll("(\\d+)", "\\d+");
const LINK = new RegExp(`(?:^[ \\t]*(?:[-*][ \\t]+)?|[.!?:][ \\t]+)(fixes|part of):?${GAP}(${ONE}(?:(?:,${GAP}?(?:and${GAP})?|${GAP}and${GAP})${ONE})*)`, "gim");
const saidOf = body => String(body || "").replace(/\r\n?/g, "\n").replace(NOT_SAID, m => (m.startsWith("<!--") ? " " : "\0"));
export function parseLinks(body) {
  const out = new Map();
  for (const [, word, list] of saidOf(body).matchAll(LINK)) {
    for (const [, link, plain] of list.matchAll(new RegExp(ITEM, "gi"))) out.set(Number(link || plain), word.toLowerCase() === "fixes" ? "fixes" : "part");
  }
  return [...out].map(([n, rel]) => ({ n, rel }));
}

// The items whose address the text has with no "Fixes" or "Part of": the Board
// does not know that the pull request is theirs
export function namedOnly(body) {
  const linked = new Set(parseLinks(body).map(l => l.n));
  return [...new Set([...saidOf(body).matchAll(new RegExp(ADDRESS, "gi"))].map(m => Number(m[1])))].filter(n => !linked.has(n));
}

// What the "Board item" check says, and if it stops the pull request. An outside
// pull request needs a link; anyone's text that names an item with no word before
// its address is told so, because the merge would not reach that item. Beside a
// link it is a note: another item may only be mentioned.
const FORM = ["  Fixes zyperos.com/board/123      (it does the whole item)", "  Part of zyperos.com/board/123    (it does a part)"];
export function boardCheck(body, needed) {
  const links = parseLinks(body), named = namedOnly(body), lines = links.map(l => `It ${l.rel === "fixes" ? "fixes" : "is part of"} Board item ${l.n}.`);
  // Ten are enough: GitHub shows no more of one step
  for (const n of named.slice(0, 10)) {
    const says = `The description names Board item ${n} with no "Fixes" or "Part of" before its address, so the item will not show this pull request and will not move when it merges.`;
    lines.push(links.length ? `::notice title=Board item ${n}::${says} That is right if it is only a mention.`
      : `::warning title=Board item ${n}::${says} Write "Fixes zyperos.com/board/${n}" or "Part of zyperos.com/board/${n}" on a line of its own.`);
  }
  const stop = needed && !links.length;
  if (stop) lines.push("The description needs the ZyperOS Board item this works on, on a line of its own:", ...FORM,
    ...(named.length ? [] : ["No item yet? Post one at https://zyperos.com/board/new, then add its line."]));
  else if (!links.length && !named.length) lines.push("No Board item in the description, and this pull request needs none.");
  return { stop, lines };
}
