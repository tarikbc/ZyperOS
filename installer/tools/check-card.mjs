// Which card the page takes for the one chosen (ui/app.js): never the stock
// card, which it never chooses itself and which is written only once the
// player says so; never another card put in the chosen one's place; and a
// card that was out, or had another in its place, is chosen again by hand,
// with the review's box unticked. The page's own functions, on made-up cards.
import assert from "node:assert";
import { readFileSync } from "node:fs";

const page = readFileSync(new URL("../ui/app.js", import.meta.url), "utf8");
const names = ["selected", "inPlace", "another", "isStock", "stockAgreed", "eraseKey", "choosable", "left", "looked",
	"cardChanged", "finishedBack", "refresh", "readStock", "answerStock", "problem", "stockText"];
const source = names.map((n) => {
	const m = page.match(new RegExp(`^(?:async )?function ${n}\\(.*?^}`, "ms"));
	assert(m, `ui/app.js has no function ${n}`);
	return m[0];
}).join("\n");
const constants = ["FLOW", "LARGE"].map((n) => {
	const m = page.match(new RegExp(`^const ${n} = .*;$`, "m"));
	assert(m, `ui/app.js has no const ${n}`);
	return m[0];
}).join("\n");
// What the functions call that isn't theirs: the rest of the page. Rust
// answers the cards listed now, and the stock card read
const rest = `
	const cardDevice = (c) => (c && c.device) || null;
	const updatable = () => false;
	const offered = () => [];
	const defaultAction = () => null;
	const stockBoards = () => [];
	const boardNeeded = () => false;
	const update = { state: null }, sentence = (t) => t;
	let listed = [], stockRead = null;
	const invoke = async (command) => (command === "list_cards" ? listed : stockRead);
	const render = () => {}, show = (s) => { state.screen = s; };`;
const { state, ...f } = new Function(`const state = {}; ${constants}; ${rest}; ${source};
	return { state, ${names}, list: (c) => { listed = c; }, answer: (s) => { stockRead = s; } };`)();

const card = (key, more = {}) => ({ id: "disk4", key, size_bytes: 64, ...more });
const mine = card("mine"), stock = card("stock");

// A window just opened, on the Card step
function start(more = {}) {
	Object.assign(state, { cards: [], cardId: null, cardKey: "", cardSize: undefined, cardLeft: false, stocks: [],
		stockOk: null, eraseFor: null, step: "card", reached: 1, drive: {}, deviceByHand: false, device: null,
		action: null, screen: "main", finishedOk: false, finishedWrote: false, looking: false, stockReading: false,
		board: null }, more);
}
// The page's look at the readers (refresh), with these cards listed now
const look = async (...cards) => { f.list(cards); await f.refresh(); };
// A card clicked on the Card step: a row the page lets be clicked
function click(c) {
	assert(f.choosable(c), `the row of ${c.key} can be clicked`);
	state.cardId = c.id;
	f.cardChanged();
}
// "Read my stock card", answered with the stock card where it is now
const readStock = async (c) => {
	f.answer({ found: "read", boards: [], file: "rk3326-r36s-linux.dtb", card: c.id, key: c.key });
	await f.readStock("read_stock_card");
};
// Past the Card step, as far as the Board step, where the stock card is read
const toBoard = () => Object.assign(state, { step: "board", reached: 3 });

// The card chosen, there all along
start(); await look(mine);
assert.strictEqual(f.selected(), mine, "the only card, chosen up to the Card step");
await look(); await look(card("mine"));
assert.strictEqual(f.selected(), state.cards[0], "up to the Card step the card back is chosen again by the page");

// Up to the Card step the only card is chosen, never one of two, a large
// disk with nothing on it, or the stock card
start(); await look(mine, card("other", { id: "disk5" }));
assert.strictEqual(state.cardId, null, "two cards: none until one is clicked");
start(); await look(card("big", { size_bytes: 512e9 }));
assert.strictEqual(state.cardId, null, "a large disk with no ZyperOS may be no card");
start(); await readStock(stock); await look(stock);
assert.strictEqual(state.cardId, null, "the stock card is never chosen by the page");

// Two readers: the card chosen, the stock card read in the other, the card
// chosen taken out, and back to the Card step. The stock card is the only
// card, and it isn't chosen
start(); await look(mine); toBoard();
const stock5 = card("stock", { id: "disk5" });
await look(mine, stock5); await readStock(stock5);
await look(stock5);
Object.assign(state, { step: "card" }); await look(stock5);
assert.strictEqual(f.selected(), null, "two readers: the stock card isn't chosen with no click");
assert.notStrictEqual(state.cardId, "disk5");

// One reader: the stock card where the card chosen was. Its row can't be
// clicked, and chosen as a click would, it is still not the card
start(); await look(mine); toBoard();
await look(); await look(stock); await readStock(stock);
assert.strictEqual(f.selected(), null, "the stock card in the chosen card's reader");
Object.assign(state, { step: "card" }); await look(stock);
assert(!f.choosable(stock), "the stock card's row can't be clicked");
state.cardId = stock.id; f.cardChanged();
assert.strictEqual(f.selected(), null, "the stock card, chosen with no answer to its question");
// Known by its ids once it was out, in any reader
await look(); await look(card("stock", { id: "disk6" }));
assert(f.isStock(state.cards[0]), "the stock card, back in another reader");
assert.strictEqual(state.cardId, null);
// Its own question answered: then it is the card chosen
state.stockOk = "stock";
click(state.cards[0]);
assert.strictEqual(f.selected(), state.cards[0], "the stock card, once the player said so");

// A card that was out is chosen again by hand, even with the same ids, and
// the review's box is unticked
start(); await look(mine); toBoard();
state.eraseFor = f.eraseKey(mine);
await look();
assert.strictEqual(state.eraseFor, null, "the box is unticked as the card goes");
await look(card("mine"));
assert.strictEqual(f.selected(), null, "a card with the same ids and size, after the chosen one was out");
click(state.cards[0]);
assert.strictEqual(f.selected(), state.cards[0], "chosen again by hand");
assert.strictEqual(state.eraseFor, null);
// Another card seen between, and the chosen one back before a look saw it out
start(); await look(mine); toBoard();
await look(card("other")); await look(card("mine"));
assert.strictEqual(f.selected(), null, "another card was seen in its place");
// A copy of the stock card chosen, the stock card read in the same reader,
// out for one look, and in again
start(); await look(stock); toBoard();
await readStock(stock);
assert.strictEqual(f.selected(), null, "the card chosen has the stock card's ids");
await look(); await look(card("stock"));
assert.strictEqual(f.selected(), null, "the stock card, out for one look and back");

// The same ids on a card of another size (Windows keys have no disk size)
start(); await look(mine); toBoard();
await look(card("mine", { size_bytes: 128 }));
assert.strictEqual(f.selected(), null, "the same ids, another size");

// Ids that couldn't be read: never the card, even where a blank one was
start(); await look(card("")); toBoard();
const unread = card("", { unread: true });
await look(unread);
assert.strictEqual(f.selected(), null, "a card whose ids couldn't be read");
assert(!f.choosable(unread));
await look(card(""));
assert.strictEqual(f.selected(), null, "read again, it may be another card: chosen again");
// Even chosen as the stock card's question would choose it
start(); state.cards = [unread]; state.cardId = unread.id; f.cardChanged();
assert.strictEqual(f.selected(), null, "a card whose ids couldn't be read, just chosen");

// Past the Card step, the card chosen stays chosen while it is out, and
// nothing else is chosen in its place
start(); await look(mine); toBoard();
await look();
assert.strictEqual(state.cardId, "disk4");
await look(card("other", { id: "disk5" }));
assert.strictEqual(state.cardId, "disk4", "nothing else is chosen past the Card step");

// Back from the finished screen. After a write that began, the card is
// chosen again on the Card step
start(); await look(mine); Object.assign(state, { step: "review", reached: 7, finishedWrote: true, screen: "finished" });
f.finishedBack();
assert.strictEqual(state.step, "card");
assert.strictEqual(state.cardId, null, "after a write that began, the card is chosen again");
// One that didn't begin: the review again, with the card that has ids
start(); await look(mine); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
f.finishedBack();
assert.strictEqual(state.step, "review");
assert.strictEqual(f.selected(), mine, "a write that didn't begin: the card with ids stays chosen");
// But a blank card is chosen again: the page didn't look while it ran
start(); await look(card("")); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
f.finishedBack();
assert.strictEqual(f.selected(), null, "a blank card, after a write that didn't begin");
// The finished screen looks at the readers: a card out there counts
start(); await look(mine); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
await look();
assert(state.cardLeft, "a card taken out on the finished screen");

// Past the Card step the card chosen stays chosen, look after look
start(); await look(mine); toBoard(); await look(mine); await look(mine);
assert.strictEqual(f.selected(), mine, "the card chosen, there all along past the Card step");

// The stock card's question goes with the card it chose: another card
// clicked unticks it, and the stock card left alone isn't chosen
const s5 = card("stock", { id: "disk5" });
start(); await look(mine, s5); await readStock(s5);
f.answerStock(true);
assert.strictEqual(f.selected(), state.cards[1], "ticked: the stock card is the card chosen");
click(state.cards[0]);
assert.strictEqual(state.stockOk, null, "another card clicked: the stock card's box is unticked");
await look(s5);
assert.strictEqual(f.selected(), null, "the stock card left alone isn't chosen by the page");
// Ticked, then out: unticked, and back it needs its question again
start(); await look(mine, s5); await readStock(s5); f.answerStock(true);
await look(mine);
assert.strictEqual(state.stockOk, null, "the stock card out: its box is unticked");
await look(mine, s5);
assert(!f.choosable(state.cards[1]), "the stock card back: its question again");
// Past the Card step as well, where nothing is chosen in its place
start(); await look(mine, s5); await readStock(s5); f.answerStock(true); toBoard();
await look(mine);
assert.strictEqual(state.stockOk, null, "past the Card step, the stock card out: its box is unticked");
// Unticked: it isn't the card
start(); await look(mine, s5); await readStock(s5); f.answerStock(true); f.answerStock(false);
assert.strictEqual(f.selected(), null, "unticked: the stock card isn't the card chosen");
// Ticked or not, the page never chooses a stock card, even the only card
start(); await readStock(s5); state.stockOk = "stock"; await look(s5);
assert.strictEqual(state.cardId, null, "a ticked stock card, the only card, isn't chosen by the page");
// Done after the write: the question is asked again
start(); await look(mine, s5); await readStock(s5); f.answerStock(true);
Object.assign(state, { step: "review", reached: 7, screen: "finished", finishedOk: true });
f.finishedBack();
assert.strictEqual(state.stockOk, null, "Done: the stock card's box is unticked");
// The tick is for the stock card it named, not another one read
const s6 = card("stock2", { id: "disk6" });
start(); await look(s5, s6); await readStock(s5); await readStock(s6); f.answerStock(true);
assert(!f.choosable(state.cards[1]), "another stock card stays refused");
// A stock card read with no ids is known by its reader while it is in,
// and forgotten once that reader is seen empty
const k5 = card("", { id: "disk5" });
start(); await look(mine, k5); await readStock(k5);
assert(f.isStock(state.cards[1]), "a stock card with no ids, by its reader");
await look(mine); await look(mine, card("", { id: "disk5" }));
assert(!f.isStock(state.cards[1]), "its reader seen empty: the card there now isn't the stock card");
// Next on the Board step waits while the stock card is read: the card
// chosen may be the stock card
start(); toBoard(); state.stockReading = true;
assert(f.problem("board"), "Next waits for the stock card's read");
state.stockReading = false;
assert.strictEqual(f.problem("board"), null);
// and so does Erase, also for a handheld with no Board step, picked while
// the card was read
start({ step: "review", action: "fresh" }); state.cardId = mine.id; state.cards = [mine];
state.eraseFor = f.eraseKey(mine); state.stockReading = true;
assert(f.problem("review", mine), "Erase waits for the stock card's read on every handheld");
state.stockReading = false;
assert.strictEqual(f.problem("review", mine), null);
// A stock card whose ids couldn't be read yet (Windows, right after it went
// in): known by its reader while it is in, never chosen, and read again
start(); await look(mine, k5);
f.answer({ found: "unread", boards: [], file: "", card: k5.id, key: null });
await f.readStock("read_stock_card");
assert(f.isStock(state.cards[1]), "a stock card read before its ids is known by its reader");
assert.match(f.stockText(state.stock, []), /read it again/);
await look(card("a1b2/c3", { id: "disk5" }));
assert(f.isStock(state.cards[0]) && !f.selected(), "its ids read now, still the stock card, and not chosen");
// Known by its reader only: a blank card in another reader isn't the stock card
start(); await look(mine, k5); await readStock(k5);
assert(!f.isStock(card("", { id: "disk6" })), "a blank card in another reader");

assert.notStrictEqual(f.eraseKey(card("mine")), f.eraseKey(card("other")), "the box ticked is for one card");
console.log("check-card: the page writes only the card chosen");
