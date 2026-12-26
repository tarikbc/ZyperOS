// Which card the page takes for the one chosen (ui/app.js): never the stock
// card, which it never chooses itself and which is written only once the
// player says so; never another card put in the chosen one's place; and a
// card that was out, or had another in its place, is chosen again by hand,
// with the review's box unticked. The page's own functions, on made-up cards.
import assert from "node:assert";
import { readFileSync } from "node:fs";

const page = readFileSync(new URL("../ui/app.js", import.meta.url), "utf8");
const names = ["selected", "inPlace", "another", "isStock", "stockAgreed", "eraseKey", "choosable", "left", "looked",
	"cardChanged", "finishedBack"];
const source = names.map((n) => {
	const m = page.match(new RegExp(`^function ${n}\\(.*?^}`, "ms"));
	assert(m, `ui/app.js has no function ${n}`);
	return m[0];
}).join("\n");
const constants = ["FLOW", "LARGE"].map((n) => {
	const m = page.match(new RegExp(`^const ${n} = .*;$`, "m"));
	assert(m, `ui/app.js has no const ${n}`);
	return m[0];
}).join("\n");
// What the functions call that isn't theirs: the rest of the page
const rest = `
	const cardDevice = (c) => (c && c.device) || null;
	const updatable = () => false;
	const offered = () => [];
	const defaultAction = () => null;
	const render = () => {}, show = (s) => { state.screen = s; }, refresh = () => {};`;
const { state, ...f } = new Function(
	`const state = {}; ${constants}; ${rest}; ${source}; return { state, ${names} };`)();

const card = (key, more = {}) => ({ id: "disk4", key, size_bytes: 64, ...more });
const mine = card("mine"), stock = card("stock");

// A window just opened, on the Card step
function start(more = {}) {
	Object.assign(state, { cards: [], cardId: null, cardKey: "", cardSize: undefined, cardLeft: false, stocks: [],
		stockOk: null, eraseFor: null, step: "card", reached: 1, drive: {}, deviceByHand: false, device: null,
		action: null, screen: "main", finishedOk: false, finishedWrote: false }, more);
}
// What refresh does with the cards listed now
const look = (...cards) => { if (f.looked(cards)) f.cardChanged(); };
// A card clicked on the Card step: a row the page lets be clicked
function click(c) {
	assert(f.choosable(c), `the row of ${c.key} can be clicked`);
	state.cardId = c.id;
	f.cardChanged();
}
// The stock card read where it is now (read_stock_card)
const readStock = (c) => state.stocks.push({ id: c.id, key: c.key });
// Past the Card step, as far as the Board step, where the stock card is read
const toBoard = () => Object.assign(state, { step: "board", reached: 3 });

// The card chosen, there all along
start(); look(mine);
assert.strictEqual(f.selected(), mine, "the only card, chosen up to the Card step");
look(); look(card("mine"));
assert.strictEqual(f.selected(), state.cards[0], "up to the Card step the card back is chosen again by the page");

// Up to the Card step the only card is chosen, never one of two, a large
// disk with nothing on it, or the stock card
start(); look(mine, card("other", { id: "disk5" }));
assert.strictEqual(state.cardId, null, "two cards: none until one is clicked");
start(); look(card("big", { size_bytes: 512e9 }));
assert.strictEqual(state.cardId, null, "a large disk with no ZyperOS may be no card");
start(); readStock(stock); look(stock);
assert.strictEqual(state.cardId, null, "the stock card is never chosen by the page");

// Two readers: the card chosen, the stock card read in the other, the card
// chosen taken out, and back to the Card step. The stock card is the only
// card, and it isn't chosen
start(); look(mine); toBoard();
const stock5 = card("stock", { id: "disk5" });
look(mine, stock5); readStock(stock5);
look(stock5);
Object.assign(state, { step: "card" }); look(stock5);
assert.strictEqual(f.selected(), null, "two readers: the stock card isn't chosen with no click");
assert.notStrictEqual(state.cardId, "disk5");

// One reader: the stock card where the card chosen was. Its row can't be
// clicked, and chosen as a click would, it is still not the card
start(); look(mine); toBoard();
look(); look(stock); readStock(stock);
assert.strictEqual(f.selected(), null, "the stock card in the chosen card's reader");
Object.assign(state, { step: "card" }); look(stock);
assert(!f.choosable(stock), "the stock card's row can't be clicked");
state.cardId = stock.id; f.cardChanged();
assert.strictEqual(f.selected(), null, "the stock card, chosen with no answer to its question");
// Known by its ids once it was out, in any reader
look(); look(card("stock", { id: "disk6" }));
assert(f.isStock(state.cards[0]), "the stock card, back in another reader");
assert.strictEqual(state.cardId, null);
// Its own question answered: then it is the card chosen
state.stockOk = "stock";
click(state.cards[0]);
assert.strictEqual(f.selected(), state.cards[0], "the stock card, once the player said so");

// A card that was out is chosen again by hand, even with the same ids, and
// the review's box is unticked
start(); look(mine); toBoard();
state.eraseFor = f.eraseKey(mine);
look();
assert.strictEqual(state.eraseFor, null, "the box is unticked as the card goes");
look(card("mine"));
assert.strictEqual(f.selected(), null, "a card with the same ids and size, after the chosen one was out");
click(state.cards[0]);
assert.strictEqual(f.selected(), state.cards[0], "chosen again by hand");
assert.strictEqual(state.eraseFor, null);
// Another card seen between, and the chosen one back before a look saw it out
start(); look(mine); toBoard();
look(card("other")); look(card("mine"));
assert.strictEqual(f.selected(), null, "another card was seen in its place");
// A copy of the stock card chosen, the stock card read in the same reader,
// out for one look, and in again
start(); look(stock); toBoard();
readStock(stock);
assert.strictEqual(f.selected(), null, "the card chosen has the stock card's ids");
look(); look(card("stock"));
assert.strictEqual(f.selected(), null, "the stock card, out for one look and back");

// The same ids on a card of another size (Windows keys have no disk size)
start(); look(mine); toBoard();
look(card("mine", { size_bytes: 128 }));
assert.strictEqual(f.selected(), null, "the same ids, another size");

// Ids that couldn't be read: never the card, even where a blank one was
start(); look(card("")); toBoard();
const unread = card("", { unread: true });
look(unread);
assert.strictEqual(f.selected(), null, "a card whose ids couldn't be read");
assert(!f.choosable(unread));
look(card(""));
assert.strictEqual(f.selected(), null, "read again, it may be another card: chosen again");
// Even chosen as the stock card's question would choose it
start(); state.cards = [unread]; state.cardId = unread.id; f.cardChanged();
assert.strictEqual(f.selected(), null, "a card whose ids couldn't be read, just chosen");

// Past the Card step, the card chosen stays chosen while it is out, and
// nothing else is chosen in its place
start(); look(mine); toBoard();
look();
assert.strictEqual(state.cardId, "disk4");
look(card("other", { id: "disk5" }));
assert.strictEqual(state.cardId, "disk4", "nothing else is chosen past the Card step");

// Back from the finished screen. After a write that began, the card is
// chosen again on the Card step
start(); look(mine); Object.assign(state, { step: "review", reached: 7, finishedWrote: true, screen: "finished" });
f.finishedBack();
assert.strictEqual(state.step, "card");
assert.strictEqual(state.cardId, null, "after a write that began, the card is chosen again");
// One that didn't begin: the review again, with the card that has ids
start(); look(mine); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
f.finishedBack();
assert.strictEqual(state.step, "review");
assert.strictEqual(f.selected(), mine, "a write that didn't begin: the card with ids stays chosen");
// But a blank card is chosen again: the page didn't look while it ran
start(); look(card("")); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
f.finishedBack();
assert.strictEqual(f.selected(), null, "a blank card, after a write that didn't begin");
// The finished screen looks at the readers: a card out there counts
start(); look(mine); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
f.left([]);
assert(state.cardLeft, "a card taken out on the finished screen");

assert.notStrictEqual(f.eraseKey(card("mine")), f.eraseKey(card("other")), "the box ticked is for one card");
console.log("check-card: the page writes only the card chosen");
