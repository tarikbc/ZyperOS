// Which card the page takes for the one chosen (ui/app.js: selected, another):
// never the stock card put in its reader, nor any other, and its own when it
// is back. The page's own functions, on made-up cards.
import assert from "node:assert";
import { readFileSync } from "node:fs";

const page = readFileSync(new URL("../ui/app.js", import.meta.url), "utf8");
const names = ["selected", "inPlace", "another", "isStock", "eraseKey"];
const source = names.map((n) => {
	const m = page.match(new RegExp(`^function ${n}\\(.*?^}`, "ms"));
	assert(m, `ui/app.js has no function ${n}`);
	return m[0];
}).join("\n");
const { state, ...f } = new Function(`const state = {}; ${source}; return { state, ${names} };`)();

const card = (key, size_bytes = 64) => ({ id: "disk4", key, size_bytes });
// The card chosen, then what is in the reader now
function now(chosen, there, more = {}) {
	Object.assign(state, { cards: there ? [there] : [], cardId: "disk4", cardKey: chosen, cardLeft: false, stock: null }, more);
	return f.selected() !== null;
}
const stock = { card: "disk4", key: "stock" };
assert(now("mine", card("mine")), "the card chosen");
assert(now("mine", card("mine"), { cardLeft: true }), "the card chosen, out and back");
assert(!now("mine", null), "no card");
assert(!now("mine", card("stock")), "another card, put in before the page saw the reader empty");
assert(!now("mine", card("stock"), { cardLeft: true, stock }), "the stock card");
assert(now("mine", card("mine"), { cardLeft: true, stock }), "the card chosen, back before the page saw the stock card out");
assert(!now("mine", card("")), "a blank card in its place");
assert(now("", card("")), "a blank card that stayed");
assert(!now("", card(""), { cardLeft: true }), "a blank card, out and back: nothing to know it by");
assert(!now("same", card("same"), { cardLeft: true, stock: { card: "disk4", key: "same" } }), "a stock card like the one chosen");
assert.notStrictEqual(f.eraseKey(card("mine")), f.eraseKey(card("other")), "the box ticked is for one card");
console.log("check-card: the page writes only the card chosen");
