#!/usr/bin/env node
/* SPDX-License-Identifier: GPL-3.0-only */
/* The play page's pad with no browser: make check-p2pad.
 *
 *     node tools/p2pad-check.js
 *
 * res/web/play/pad.js is plain functions, points in and buttons out, so
 * every rule of where a thumb may land is held here, on a phone held
 * upright (320x568, 375x667, 430x932) and on its side (568x320, 667x375,
 * 932x430), each with and without a notch's safe area (the 568 wide
 * phone on its side has none):
 *
 *   - the picture is whole device pixels on the common phones and a
 *     laptop, and the pad has the room the picture leaves
 *   - the pixel art's cell is whole device pixels at 1x, 2x, 2.625x and
 *     3x, and SELECT and START are as wide as they are drawn
 *   - the spacings by what is drawn, wells and outlines too: nothing meets
 *     another thing or the picture, one space between the wells, the same
 *     margin left and right, the pills with the same space over and under
 *   - the pad's parts are on the screen, inside the safe area, clear of
 *     the picture and of each other, and no smaller than a thumb's 48 px
 *   - 5 px beside A, under B and beside the d-pad is that button, where
 *     the page before held a touch only inside a button's drawn box
 *   - each arrow and two corners of the d-pad are their directions
 *   - between B and A is both; a thumb rolls from B to A and back with a
 *     button held all the way
 *   - two thumbs, a third finger, one lifted; a finger the system takes
 *     away holds nothing after
 *   - SELECT and START take a touch that starts on them, keep it wherever
 *     it slides, and never take a finger that started on the pad
 *   - a thumb far out to the left is Left, a little back is still Left,
 *     and back by the d-pad's own way is Right: the middle came along
 *   - a thumb that leaves the d-pad's well (off the screen, across the
 *     other half, over the bar) holds the one direction it went, and its
 *     lift out there lets go of every direction
 *   - a thumb that rests on the edge of two directions does not flicker
 *   - no point of the two halves does nothing, but the d-pad's own middle
 *   - a game with more buttons has a row of them over B and A, each its
 *     own touch; a line under the bar moves the picture, not the pad off
 *   - a computer's keys: one for each button, found by what is printed on it,
 *     and by its place only where that is no Latin letter
 *   - a game with fewer buttons: no bit it has not got is ever held, and a
 *     part it has not got takes no finger
 */
'use strict';
const path = require('path');
const { BIT, DPAD, AB, KEYS, CAP, keyBit, fit, layout, guide, between, pad: makePad } = require(path.join(__dirname, '..', 'res', 'web', 'play', 'pad.js'));

const NES = 0x01fd;
const SIZES = [[320, 568], [375, 667], [430, 932], [568, 320], [667, 375], [932, 430]];
const name = (m) => !m ? 'nothing' : Object.keys(BIT).filter((k) => m & BIT[k]).join('+');

let fails = 0, cases = 0;
function expect(what, got, want) {
	cases++;
	if (typeof want === 'function' ? want(got) : got === want) return;
	fails++;
	console.log('FAIL ' + what + ': ' + (typeof got === 'number' && typeof want !== 'function' ? name(got) + ', not ' + name(want) : String(got)));
}

function run(W, H, inset) {
	/* A phone has two device pixels to a CSS px or more */
	const L = layout(W, H, { dpr: 2, inset });
	const tag = `${W}x${H}${inset ? ' notched' : ''}`;
	const ins = Object.assign({ top: 0, right: 0, bottom: 0, left: 0 }, inset);
	const pad = (has) => makePad(() => L, () => (has === undefined ? NES : has));
	const d = L.dpad, a = L.a, b = L.b;
	const arm = (vx, vy) => ({ x: d.cx + vx * d.d / 3, y: d.cy + vy * d.d / 3 });
	const at = (c) => ({ x: c.cx, y: c.cy });
	const middle = (r) => ({ x: r.x + r.w / 2, y: r.y + r.h / 2 });
	const mid = { x: (a.cx + b.cx) / 2, y: (a.cy + b.cy) / 2 };
	const right = W - ins.right, bottom = H - ins.bottom;

	expect(tag + ' the d-pad is on the screen, under SELECT', 0, () =>
		d.cx - d.d / 2 >= ins.left && d.cy + d.d / 2 <= bottom && d.cy - d.d / 2 >= L.top);
	expect(tag + ' B and A are on the screen, under START', 0, () =>
		a.cx + a.r <= right && a.cy - a.r >= L.top && b.cy + b.r <= bottom && b.cx - b.r >= L.mid);
	expect(tag + ' the bar, SELECT and START are in the safe area', 0, () =>
		L.bar.y >= ins.top && L.select.x >= ins.left && L.start.x + L.start.w <= right && L.select.y >= L.bar.y + L.bar.h);
	expect(tag + ' B and A do not touch', 0, () => Math.hypot(a.cx - b.cx, a.cy - b.cy) >= 2 * a.r + 4);
	expect(tag + ' a key is drawn a thumb wide', 0, () => 2 * a.r >= 48 && d.d / 3 >= 40 && L.select.h >= 35);
	expect(tag + ' the place for both is a thumb\'s tip wide', between(L), (n) => n >= 20 && n <= 2 * a.r);
	expect(tag + ' the pad is clear of the picture', 0, () => L.side
		? d.cx + d.d / 2 <= L.pic.x && b.cx - b.r >= L.pic.x + L.pic.w - 1
		: d.cy - d.d / 2 >= L.pic.y + L.pic.h && L.select.y >= L.pic.y + L.pic.h);
	expect(tag + ' the d-pad\'s well is clear of the picture', 0, () => !L.side || d.d <= 150 || d.cx + d.well / 2 <= L.pic.x);
	expect(tag + ' the picture is 256 by 240', L.pic.w / L.pic.h, (r) => Math.abs(r - 256 / 240) < 0.01);
	expect(tag + ' the picture is in its room', 0, () =>
		L.pic.x >= L.view.x - 0.01 && L.pic.x + L.pic.w <= L.view.x + L.view.w + 0.01 && L.pic.h <= Math.max(L.view.h, L.pic.h));

	const off = (r) => r + 5;
	for (const [vx, vy, where] of [[1, 0, 'right of'], [0, -1, 'over'], [0.71, -0.71, 'up and right of']]) {
		const p = pad();
		p.down(1, { x: Math.min(right - 1, a.cx + vx * off(a.r)), y: a.cy + vy * off(a.r) });
		expect(`${tag} 5 px ${where} A`, p.mask(), BIT.a);
	}
	{ const p = pad(); p.down(1, { x: b.cx, y: Math.min(bottom - 1, b.cy + off(b.r)) }); expect(tag + ' 5 px under B', p.mask(), BIT.b); }
	{ const p = pad(); p.down(1, { x: Math.max(ins.left, d.cx - off(d.d / 2)), y: d.cy }); expect(tag + ' 5 px left of the d-pad', p.mask(), BIT.left); }
	{ const p = pad(); p.down(1, { x: d.cx, y: Math.min(bottom - 1, d.cy + off(d.d / 2)) }); expect(tag + ' 5 px under the d-pad', p.mask(), BIT.down); }

	for (const [vx, vy, want] of [[0, -1, BIT.up], [0, 1, BIT.down], [-1, 0, BIT.left], [1, 0, BIT.right],
		[1, -1, BIT.up | BIT.right], [-1, 1, BIT.down | BIT.left]]) {
		const p = pad();
		p.down(1, arm(vx, vy));
		expect(`${tag} the d-pad's ${name(want)}`, p.mask(), want);
	}
	{ const p = pad(); p.down(1, at(d)); expect(tag + ' the d-pad\'s own middle', p.mask(), 0); }

	{ const p = pad(); p.down(1, mid); expect(tag + ' between B and A', p.mask(), AB); }
	{
		const p = pad();
		p.down(1, at(b));
		expect(tag + ' a roll starts on B', p.mask(), BIT.b);
		let gap = 0, both = 0;
		for (let i = 1; i <= 20; i++) {
			p.move(1, { x: b.cx + (a.cx - b.cx) * i / 20, y: b.cy + (a.cy - b.cy) * i / 20 });
			if (!p.mask()) gap++;
			if (p.mask() === AB) both++;
		}
		expect(tag + ' a roll ends on A', p.mask(), BIT.a);
		expect(tag + ' a roll holds a button all the way', gap, 0);
		expect(tag + ' a roll passes both', both, (n) => n >= 1);
		p.move(1, at(b));
		expect(tag + ' a roll back ends on B', p.mask(), BIT.b);
	}

	{
		const p = pad();
		p.down(1, arm(1, 0));
		p.down(2, at(a));
		expect(tag + ' two thumbs', p.mask(), BIT.right | BIT.a);
		p.down(3, at(b));
		expect(tag + ' a third finger', p.mask(), BIT.right | AB);
		p.up(2);
		expect(tag + ' one lifted', p.mask(), BIT.right | BIT.b);
		p.up(1);
		p.up(3);
		expect(tag + ' a lost touch holds nothing', p.mask(), 0);
		expect(tag + ' a lift of a finger that is not there', p.up(9), false);
		expect(tag + ' a move of a finger that is not there', p.move(9, mid), null);
		p.down(1, at(a));
		p.down(2, arm(0, 1));
		p.clear();
		expect(tag + ' the page let go', p.mask(), 0);
	}

	{
		const p = pad();
		p.down(1, middle(L.select));
		expect(tag + ' SELECT', p.mask(), BIT.select);
		p.move(1, arm(0, -1));
		expect(tag + ' SELECT, slid onto the d-pad', p.mask(), BIT.select);
		const q = pad();
		q.down(1, arm(0, -1));
		q.move(1, middle(L.select));
		expect(tag + ' the d-pad\'s thumb slid onto SELECT', q.mask() & (BIT.select | BIT.start), 0);
		const r = pad();
		r.down(1, at(a));
		r.move(1, middle(L.start));
		expect(tag + ' A\'s thumb slid onto START', r.mask() & (BIT.select | BIT.start), 0);
		const s = pad();
		s.down(1, middle(L.start));
		expect(tag + ' START', s.mask(), BIT.start);
		const t = pad();
		t.down(1, { x: L.mid, y: L.bar.y + L.bar.h / 2 });
		expect(tag + ' a touch on the bar', t.mask(), 0);
	}

	{
		const p = pad(), x0 = Math.max(ins.left + 2, d.cx - d.d * 0.5 - 30);
		p.down(1, { x: x0, y: d.cy + 3 });
		expect(tag + ' far left of the d-pad', p.mask(), BIT.left);
		p.move(1, { x: x0 + d.d * 0.2, y: d.cy + 3 });
		expect(tag + ' a little back is still Left', p.mask(), BIT.left);
		p.move(1, { x: x0 + d.d * 0.62, y: d.cy + 3 });
		expect(tag + ' back by the d-pad\'s own way is Right', p.mask(), BIT.right);
		const far = Math.hypot(p.fingers.get(1).c.x - d.cx, p.fingers.get(1).c.y - d.cy);
		expect(tag + ' the middle came along', far, (n) => n > 10);
		const fresh = pad();
		fresh.down(2, arm(1, 0));
		expect(tag + ' the next finger starts from the drawn middle', fresh.fingers.get(2).c.x, d.cx);

		const q = pad();
		q.down(1, arm(1, 0));
		let turns = 0, was = q.mask();
		for (let i = 0; i < 40; i++) {
			const t = (22.5 + (i % 2 ? 3 : -3)) * Math.PI / 180;
			q.move(1, { x: d.cx + Math.cos(t) * d.d / 3, y: d.cy + Math.sin(t) * d.d / 3 });
			if (q.mask() !== was) { turns++; was = q.mask(); }
		}
		expect(tag + ' turns on the edge of two directions', turns, (n) => n <= 1);
		const r = pad();
		r.down(1, at(a));
		turns = 0;
		was = r.mask();
		for (let i = 0; i < 40; i++) {
			const k = 0.5 + (between(L) / Math.hypot(a.cx - b.cx, a.cy - b.cy)) / 2 + (i % 2 ? 0.02 : -0.02);
			r.move(1, { x: b.cx + (a.cx - b.cx) * k, y: b.cy + (a.cy - b.cy) * k });
			if (r.mask() !== was) { turns++; was = r.mask(); }
		}
		expect(tag + ' turns on the edge of A and both', turns, (n) => n <= 1);
	}

	{
		let dead = 0, n = 0;
		const still = Math.max(12, d.d * 0.09) + 1;
		for (let y = L.top + 1; y < H; y += 6) for (let x = 1; x < W; x += 6) {
			const pill = (r) => x >= r.x - 4 && x < r.x + r.w + 4 && y >= r.y - 4 && y < r.y + r.h + 4;
			if (pill(L.select) || pill(L.start)) continue;
			if (Math.hypot(x - d.cx, y - d.cy) < still) continue;
			const p = pad();
			p.down(1, { x, y });
			n++;
			if (!p.mask()) dead++;
		}
		expect(`${tag} points of the halves that do nothing, of ${n}`, dead, 0);
	}

	/* A thumb that leaves the d-pad's well, and one that lifts outside it:
	 * every direction goes with the lift, wherever the thumb was, and while
	 * it is out there it holds one direction, the one it went, never two
	 * sides at once and never one that stays after it comes back */
	{
		const out = [[-400, d.cy, BIT.left, 'off the screen to the left'], [d.cx, H + 300, BIT.down, 'off the screen under it'],
			[W - 2, d.cy, BIT.right, 'across the other half'], [d.cx, 2, BIT.up, 'up over the bar'],
			[W + 250, -250, BIT.up | BIT.right, 'off the screen\'s corner']];
		for (const [x, y, want, where] of out) {
			const p = pad();
			p.down(1, arm(0, 1));
			p.move(1, { x, y });
			expect(`${tag} a thumb slid ${where}`, p.mask(), want);
			expect(`${tag} ${where}: no button but the d-pad's`, p.mask() & ~DPAD, 0);
			expect(`${tag} ${where}: never two sides at once`, 0, () =>
				!((p.mask() & BIT.left) && (p.mask() & BIT.right)) && !((p.mask() & BIT.up) && (p.mask() & BIT.down)));
			expect(`${tag} ${where}: lifted out there`, p.up(1), true);
			expect(`${tag} ${where}: every direction let go`, p.mask(), 0);
			expect(`${tag} ${where}: no finger is left`, p.fingers.size, 0);
			p.down(2, arm(-1, 0));
			expect(`${tag} ${where}: the next touch is its own direction`, p.mask(), BIT.left);
			expect(`${tag} ${where}: from the drawn middle`, p.fingers.get(2).c.x, d.cx);
		}
		/* Out and back into the well's middle: nothing held, still down */
		const p = pad();
		p.down(1, arm(1, 0));
		p.move(1, { x: W - 2, y: d.cy });
		const c = p.fingers.get(1).c;
		p.move(1, { x: c.x, y: c.y });
		expect(tag + ' back on the middle that came along: nothing held', p.mask(), 0);
		/* A lift the page never hears of (the system took the touch): the
		 * page lets go of everything */
		p.move(1, { x: -400, y: -400 });
		p.down(2, at(a));
		p.clear();
		expect(tag + ' the touches taken while out there: nothing held', p.mask(), 0);
		expect(tag + ' and no finger is left', p.fingers.size, 0);
	}

	/* A game with fewer buttons */
	{
		const noB = NES & ~BIT.b, p = pad(noB);
		p.down(1, at(b));
		expect(tag + ' B\'s place in a game with no B is A', p.mask(), BIT.a);
		p.move(1, mid);
		expect(tag + ' between them in a game with no B', p.mask(), BIT.a);
		const noPad = AB | BIT.start, q = pad(noPad);
		q.down(1, arm(1, 0));
		expect(tag + ' the d-pad\'s place in a game with no d-pad', q.mask(), 0);
		expect(tag + ' and it took no finger', q.fingers.get(1).place, null);
		q.down(2, middle(L.select));
		expect(tag + ' SELECT in a game with no SELECT', q.mask(), 0);
		const lr = NES & ~(BIT.up | BIT.down), r = pad(lr);
		r.down(1, arm(1, -1));
		expect(tag + ' a corner in a game with no Up', r.mask(), BIT.right);
	}

	/* A game with more buttons: a row of their own over B and A */
	{
		const all = 0x0fff, M = layout(W, H, { dpr: 2, inset, has: all }), p = makePad(() => M, () => all);
		expect(tag + ' four more buttons are drawn', M.more.map((m) => m.id).join(' '), (g) => g === 'l y x r');
		expect(tag + ' they are on the screen, over B and A and under START', 0, () => M.more.every((m) =>
			m.x >= (M.side ? M.mid : ins.left) && m.x + m.w <= right && m.y >= M.start.y + M.start.h && m.y + m.h <= M.top && M.a.cy - M.a.r >= M.top));
		p.down(1, { x: M.more[1].x + 22, y: M.more[1].y + 22 });
		expect(tag + ' a touch on Y', p.mask(), BIT.y);
		p.move(1, { x: M.a.cx, y: M.a.cy });
		expect(tag + ' Y, slid onto A, is still Y', p.mask(), BIT.y);
		p.down(2, { x: M.a.cx, y: M.a.cy });
		expect(tag + ' Y and A', p.mask(), BIT.y | BIT.a);
		expect(tag + ' the pad keeps a thumb\'s buttons', 0, () => 2 * M.a.r >= 48 && M.dpad.d / 3 >= 40);
		expect(tag + ' an NES has no such row', L.more.length, 0);
	}

}

for (const [W, H] of SIZES) {
	run(W, H);
	/* A notch and a home bar, on the phones that have them (not the 568 wide one) */
	if (W > H && W < 667) continue;
	run(W, H, W > H ? { top: 0, right: 47, bottom: 21, left: 47 } : { top: 47, right: 0, bottom: 34, left: 0 });
}
/* The picture's size: whole device pixels on the common phones on their
 * side and on a laptop, the room itself where those would leave it small */
for (const [w, h, dpr, each] of [[667, 375, 2, 2], [731, 411, 2.625, 3], [844, 390, 2, 3], [844, 390, 3, 4], [1280, 800, 1, 3], [1280, 800, 2, 6]]) {
	const L = layout(w, h, { dpr });
	expect(`${w}x${h} at ${dpr}x: device pixels to one of the game's`, L.pic.w * dpr / 256, (n) => Math.abs(n - each) < 0.01);
	expect(`${w}x${h} at ${dpr}x: the pad has what the picture leaves`, L.room, (n) => Math.abs(n - ((w - L.pic.w) / 2 - L.gut)) < 0.01 && L.dpad.d / 3 >= 48);
}
/* The spacings, by what is drawn: every outline counts, the wells too (the
 * d-pad's well 56 cells, a round key's 34, a pill 36 by 14). Nothing drawn
 * meets another thing or the picture; the spaces between the d-pad's well
 * and B's, and B's and A's, are one space of 8 px or more; the page's
 * margin is the same at the left and at the right; SELECT and START have
 * the same space over them and under them; on its side the picture is in
 * the middle with the same space to the pad at each side. */
for (const [w, h] of SIZES) for (const dpr of [1, 2, 3]) {
	const L = layout(w, h, { dpr }), tag = `${w}x${h} at ${dpr}x`;
	const c = L.cell, near = (x, y) => Math.abs(x - y) < 0.01;
	const ring = (k, cells) => ({ cx: k.cx, cy: k.cy, r: cells * c / 2 });
	const dwell = ring(L.dpad, 56), awell = ring(L.a, 34), bwell = ring(L.b, 34);
	const apart = (p, q) => Math.hypot(p.cx - q.cx, p.cy - q.cy) - p.r - q.r;
	const pills = [L.select, L.start];
	const boxOf = (k) => ({ x: k.cx - k.r, y: k.cy - k.r, w: 2 * k.r, h: 2 * k.r });
	const clear = (r, q) => r.x + r.w <= q.x || q.x + q.w <= r.x || r.y + r.h <= q.y || q.y + q.h <= r.y;
	expect(tag + ': the wells are apart by the one space, 8 px or more', 0, () =>
		apart(awell, bwell) >= 8 - 0.01 && apart(dwell, bwell) >= 8 - 0.01 && apart(dwell, awell) >= 8 - 0.01
		&& near(apart(awell, bwell), L.gap));
	if (!L.side) expect(tag + ': the same space from the d-pad to B as from B to A', bwell.cx - bwell.r - (dwell.cx + dwell.r), (n) => near(n, L.gap));
	expect(tag + ': the same margin left and right, the page\'s own', 0, () =>
		near(dwell.cx - dwell.r, L.gut) && near(w - (awell.cx + awell.r), L.gut));
	expect(tag + ': the wells are on the screen and under SELECT and START', 0, () =>
		[dwell, awell, bwell].every((k) => k.cy + k.r <= h - 8 && k.cy - k.r >= L.select.y + L.select.h + 8 - 0.01));
	expect(tag + ': nothing drawn meets the picture', 0, () => !L.pic.w ||
		[dwell, awell, bwell].map(boxOf).concat(pills).every((r) => clear(r, L.pic)));
	expect(tag + ': SELECT and START are not on a well, and apart', 0, () =>
		pills.every((p) => [dwell, awell, bwell].map(boxOf).every((r) => clear(p, r))) && (L.side || L.select.x + L.select.w + 8 <= L.start.x + 0.01));
	const padTop = Math.min(dwell.cy - dwell.r, awell.cy - awell.r), over = L.side ? L.bar.y + L.bar.h : L.pic.y + L.pic.h || L.bar.y + L.bar.h;
	expect(tag + ': the same space over the pills as under them', (L.select.y - over) - (padTop - (L.select.y + L.select.h)), (n) => Math.abs(n) < 0.01);
	if (!L.side) expect(tag + ': the pills are in the middle of the page', (L.select.x + L.start.x + L.start.w) / 2, (n) => near(n, w / 2));
	else {
		expect(tag + ': SELECT is over the d-pad, START over B and A', 0, () =>
			near(L.select.x + L.select.w / 2, L.dpad.cx) && near(L.start.x + L.start.w / 2, (L.a.cx + L.b.cx) / 2));
		if (L.pic.w) expect(tag + ': the picture is in the middle, the same space to the pad each side', 0, () =>
			near(L.pic.x - (dwell.cx + dwell.r), (bwell.cx - bwell.r) - (L.pic.x + L.pic.w)) && L.pic.x - (dwell.cx + dwell.r) >= 8 - 0.01);
	}
}

/* The pixel art's grid: a cell is whole device pixels at 1x, 2x and 3x, the
 * d-pad's 50 cells and a round button's 30 fit their places, and SELECT and
 * START are as wide as they are drawn, apart and on the screen */
for (const [w, h] of SIZES) for (const dpr of [1, 2, 3, 2.625]) {
	const L = layout(w, h, { dpr }), tag = `${w}x${h} at ${dpr}x`;
	expect(tag + ': a cell is whole device pixels', L.cell * dpr, (n) => Math.abs(n - Math.round(n)) < 1e-9 && n >= 1);
	expect(tag + ': the d-pad is 48 cells and a round key 28', 0, () => Math.abs(48 * L.cell - L.dpad.d) < 1e-9 && Math.abs(28 * L.cell - 2 * L.a.r) < 1e-9);
	expect(tag + ': a cell is 4 CSS px at the most', L.cell, (n) => n <= 4 + 1e-9);
	expect(tag + ': SELECT and START are as wide as drawn, apart, on the screen', 0, () =>
		L.select.w >= 36 * L.cell - 1e-9 && L.select.h >= 14 * L.cell - 1e-9 && L.select.x >= 0 && L.start.x + L.start.w <= w
		&& (L.side || L.select.x + L.select.w <= L.start.x) && L.select.y + L.select.h <= L.top + 1e-9
		&& (L.side || L.select.y >= L.pic.y + L.pic.h));
}
expect('a picture under 85% of its room at whole pixels takes the room', fit(486.4, 999, 256, 240, 1), (n) => Math.abs(n - 1.9) < 1e-9);
expect('and whole pixels where they are 85% or more', fit(280, 999, 256, 240, 1), (n) => n === 1);
expect('a picture of another size', layout(844, 390, { dpr: 2, picture: { w: 320, h: 224 } }).pic.h, (n) => n > 0 && n <= 374);
/* The keys' caps on the pad (guide): in any window each cap is on the page
 * and clear of the picture, the bar, the buttons and the other caps, by what
 * is drawn; it is nearest to its own button; the picture is as large as with
 * no caps, and the page's parts but the d-pad and its neighbors stay. A
 * window of a computer has every cap, and the arrows from 480 px high */
const WINDOWS = [[1100, 688], [1100, 480], [1280, 800], [1440, 900], [1920, 1080], [1024, 560], [1366, 620], [700, 900], [768, 1024], [1024, 768], [500, 600]];
for (const [w, h] of SIZES.concat([[304, 500], [304, 520], [340, 560], [640, 340], [1680, 420]], WINDOWS)) for (const dpr of [1, 2, 3]) for (const arrows of [true, false]) {
	const L = guide(w, h, { dpr, arrows }), plain = layout(w, h, { dpr }), tag = `keys ${w}x${h} at ${dpr}x${arrows ? ' with the arrows' : ''}`;
	const boxes = L.caps.map((k) => ({ x: k.cx - k.w / 2, y: k.cy - k.h / 2, w: k.w, h: k.h }));
	const clear = (r, q) => r.x + r.w <= q.x || q.x + q.w <= r.x || r.y + r.h <= q.y || q.y + q.h <= r.y;
	const wells = [L.dpad, L.a, L.b].map((k) => ({ cx: k.cx, cy: k.cy, r: k.well / 2 }));
	const off = (r, q) => Math.hypot(Math.max(r.x - q.cx, 0, q.cx - r.x - r.w), Math.max(r.y - q.cy, 0, q.cy - r.y - r.h)) >= q.r;
	expect(tag + ': on the page', 0, () => boxes.every((r) => r.x >= 0 && r.y >= 0 && r.x + r.w <= w && r.y + r.h <= h));
	expect(tag + ': clear of the picture, the bar and the pills', 0, () => boxes.every((r) => [L.pic, L.bar, L.select, L.start].every((q) => clear(r, q))));
	expect(tag + ': clear of the wells', 0, () => boxes.every((r) => wells.every((q) => off(r, q))));
	expect(tag + ': clear of each other', 0, () => boxes.every((r, i) => boxes.every((q, j) => i === j || clear(r, q))));
	/* A cap's distance to what a button's drawing takes */
	const to = (k, id) => id === 'a' || id === 'b' ? Math.hypot(Math.max(Math.abs(L[id].cx - k.cx) - k.w / 2, 0), Math.max(Math.abs(L[id].cy - k.cy) - k.h / 2, 0)) - L[id].well / 2
		: Math.hypot(Math.max(L[id].x - k.cx - k.w / 2, 0, k.cx - k.w / 2 - L[id].x - L[id].w), Math.max(L[id].y - k.cy - k.h / 2, 0, k.cy - k.h / 2 - L[id].y - L[id].h));
	expect(tag + ': each nearest to its own button', 0, () => L.caps.filter((k) => !(k.bit & DPAD)).every((k) =>
		['a', 'b', 'select', 'start'].every((id) => id === k.id || to(k, id) > to(k, k.id) + 2)));
	expect(tag + ': the picture is as large as without them', 0, () => Math.abs(L.pic.w - plain.pic.w) < 0.01 && Math.abs(L.pic.h - plain.pic.h) < 0.01);
	expect(tag + ': the pad\'s cells are too', L.cell - plain.cell, (n) => Math.abs(n) < 1e-9);
	if (WINDOWS.some((q) => q[0] === w && q[1] === h)) {
		const four = L.caps.filter((k) => k.bit & DPAD);
		expect(tag + ': a cap for each button', L.caps.map((k) => k.cap).filter((c) => c.length === 1 || c === 'shift' || c === 'enter').sort().join(), (t) => t === 'enter,shift,x,z');
		if (h >= 600 && w > 500) expect(tag + ': the arrows, Up over Down', four.length, (n) => n === (arrows ? 4 : 0) && (!arrows
			|| four[0].cx === four[2].cx && four[0].cy < four[2].cy && four[1].cy === four[2].cy && four[1].cx < four[2].cx && four[3].cx > four[2].cx));
	}
	if (!arrows) expect(tag + ': nothing moves for them', 0, () => L.dpad.cy === plain.dpad.cy && L.a.cx === plain.a.cx && L.a.cy === plain.a.cy);
}
{
	/* A cap is its drawing's size, on the page's cells */
	global.window = {};
	require('../res/web/play/art.js');
	const drawn = (n) => { const s = global.window.P2ART.s['ink-cap-' + n]; return [s[0].replace(/(\D)(\d+)/g, (m, c, k) => c.repeat(+k)).length, s.length].join('x'); };
	for (const k of KEYS) expect('the cap ' + k.cap + ' is as large as it is drawn', drawn(k.cap), (d) => d === (CAP[k.cap] || CAP.letter).join('x'));
}
/* A computer's keys: every button has one, no key is two buttons, each is found
 * by what it says, in capitals too; a keyboard with no Latin letters and an
 * input method by the key's place, and a Latin letter never by its place */
{
	expect('every button has a key', KEYS.reduce((m, k) => m | BIT[k.id], 0), (n) => n === 0xfff);
	expect('no key is two buttons', new Set(KEYS.map((k) => k.key)).size, (n) => n === KEYS.length && new Set(KEYS.map((k) => k.cap)).size === n);
	for (const k of KEYS) {
		expect(k.cap + ' is ' + k.id, keyBit({ key: k.key, code: k.code }), (n) => n === BIT[k.id]);
		expect(k.cap + ' in capitals is ' + k.id, keyBit({ key: k.key.toUpperCase(), code: k.code }), (n) => n === BIT[k.id]);
	}
	expect('an AZERTY: the key that says Z is B, where a US keyboard has W', keyBit({ key: 'z', code: 'KeyW' }), (n) => n === BIT.b);
	expect('an AZERTY: the key that says W is R, where a US keyboard has Z', keyBit({ key: 'w', code: 'KeyZ' }), (n) => n === BIT.r);
	expect('a QWERTZ: the key that says Y is nothing, where a US keyboard has Z', keyBit({ key: 'y', code: 'KeyZ' }), (n) => n === 0);
	expect('a Russian keyboard: by the place', keyBit({ key: '\u0447', code: 'KeyX' }), (n) => n === BIT.a);
	expect('a Korean keyboard: by the place', keyBit({ key: '\u314b', code: 'KeyZ' }), (n) => n === BIT.b);
	expect('an input method took it: by the place', keyBit({ key: 'Process', code: 'KeyX' }), (n) => n === BIT.a);
	expect('a key that is no button', keyBit({ key: 'p', code: 'KeyP' }) | keyBit({ key: '\u0437', code: 'KeyP' }) | keyBit({ key: ' ', code: 'Space' }) | keyBit({}), (n) => n === 0);
}
if (DPAD !== 0xf0 || AB !== 0x101 || BIT.select !== 4 || BIT.start !== 8 || BIT.l !== 1 << 10 || BIT.r !== 1 << 11 || BIT.x !== 1 << 9 || BIT.y !== 2) { fails++; console.log('FAIL the bits are not the RetroPad\'s'); }
console.log(`check-p2pad: ${cases} cases, ${fails} failed`);
process.exit(fails ? 1 : 0);
