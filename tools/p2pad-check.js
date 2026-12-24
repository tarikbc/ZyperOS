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
 *   - a game with Y, X, B and A has the four as a diamond: each key its
 *     own, 5 px beside it too; between two neighbours both, never two that
 *     face each other; a thumb rolls from Y to B with a key held all the
 *     way; no point of the right half does nothing. L and R are bars over
 *     the halves and take only a touch that starts on them
 *   - a game with fewer buttons: no bit it has not got is ever held, and a
 *     part it has not got takes no finger
 */
'use strict';
const path = require('path');
const { BIT, DPAD, AB, fit, layout, between, pad: makePad } = require(path.join(__dirname, '..', 'res', 'web', 'play', 'pad.js'));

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
		const all = NES | BIT.y | BIT.l | BIT.r, M = layout(W, H, { dpr: 2, inset, has: all }), p = makePad(() => M, () => all);
		expect(tag + ' three more buttons are drawn', M.more.map((m) => m.id).join(' '), (g) => g === 'l y r');
		expect(tag + ' they are on the screen, over B and A and under START', 0, () => M.more.every((m) =>
			m.x >= (M.side ? M.mid : ins.left) && m.x + m.w <= right && m.y >= M.start.y + M.start.h && m.y + m.h <= M.top && M.a.cy - M.a.r >= M.top));
		p.down(1, { x: M.more[1].x + 22, y: M.more[1].y + 22 });
		expect(tag + ' a touch on Y', p.mask(), BIT.y);
		expect(tag + ' no diamond without X', M.four, false);
		p.move(1, { x: M.a.cx, y: M.a.cy });
		expect(tag + ' Y, slid onto A, is still Y', p.mask(), BIT.y);
		p.down(2, { x: M.a.cx, y: M.a.cy });
		expect(tag + ' Y and A', p.mask(), BIT.y | BIT.a);
		expect(tag + ' the pad keeps a thumb\'s buttons', 0, () => 2 * M.a.r >= 48 && M.dpad.d / 3 >= 40);
		expect(tag + ' an NES has no such row', L.more.length, 0);
	}
	/* A game with Y, X, B and A: the diamond, and L and R over the halves */
	{
		const all = 0x0fff, S = layout(W, H, { dpr: 2, inset, has: all, picture: { w: 256, h: 224 } });
		const sp = () => makePad(() => S, () => all);
		const keys = [['x', S.x], ['y', S.y], ['a', S.a], ['b', S.b]], sd = S.dpad;
		expect(tag + ' SNES: a diamond, and no row', 0, () => S.four && S.more.length === 0);
		expect(tag + ' SNES: X over, Y left, A right, B under', 0, () =>
			S.x.cy < S.y.cy && S.b.cy > S.y.cy && S.y.cx < S.x.cx && S.a.cx > S.x.cx && S.y.cy === S.a.cy && S.x.cx === S.b.cx);
		expect(tag + ' SNES: the four keys are on the screen, in the right half, under START', 0, () => keys.every(([, k]) =>
			k.cx - k.well / 2 >= S.mid && k.cx + k.well / 2 <= right && k.cy - k.well / 2 >= S.top && k.cy + k.well / 2 <= bottom));
		expect(tag + ' SNES: the d-pad is on the screen, in the left half', 0, () =>
			sd.cx - sd.well / 2 >= ins.left && sd.cx + sd.well / 2 <= S.mid && sd.cy + sd.well / 2 <= bottom && sd.cy - sd.well / 2 >= S.top);
		expect(tag + ' SNES: two neighbours\' wells do not touch', 0, () =>
			[[S.x, S.y], [S.y, S.b], [S.b, S.a], [S.a, S.x]].every(([m, n]) => Math.hypot(m.cx - n.cx, m.cy - n.cy) >= m.well + 2));
		expect(tag + ' SNES: a key and an arrow are a thumb\'s', 0, () => 2 * S.a.r >= 44 && sd.d / 3 >= 32 && S.select.h >= 35);
		expect(tag + ' SNES: the picture is 256 by 224', S.pic.w / S.pic.h, (r) => Math.abs(r - 256 / 224) < 0.01);
		expect(tag + ' SNES: the pad is clear of the picture', 0, () => S.side
			? sd.cx + sd.well / 2 <= S.pic.x && S.y.cx - S.y.well / 2 >= S.pic.x + S.pic.w - 1 && S.l.x + S.l.w <= S.pic.x && S.r.x >= S.pic.x + S.pic.w - 1
			: S.l.y >= S.select.y + S.select.h && S.select.y >= S.pic.y + S.pic.h);
		expect(tag + ' SNES: L is over the d-pad and R over the keys, on the screen and over the pad', 0, () =>
			S.l.x >= ins.left && S.l.x + S.l.w <= S.mid && S.r.x >= S.mid && S.r.x + S.r.w <= right
			&& S.l.y >= S.bar.y + S.bar.h && S.l.y + S.l.h <= S.top + (S.side ? 0 : 0.01) && S.l.y === S.r.y && S.l.h >= 28
			&& S.l.y + S.l.h <= Math.min(sd.cy - sd.well / 2, S.x.cy - S.x.well / 2));
		for (const [id, k] of keys) {
			{ const p = sp(); p.down(1, { x: k.cx, y: k.cy }); expect(`${tag} SNES: a touch on ${id.toUpperCase()}`, p.mask(), BIT[id]); }
			/* 5 px past it, away from the diamond's middle */
			const ox = Math.sign(k.cx - S.x.cx), oy = Math.sign(k.cy - S.y.cy);
			const p = sp();
			p.down(1, { x: Math.min(right - 1, k.cx + ox * (k.r + 5)), y: Math.min(bottom - 1, k.cy + oy * (k.r + 5)) });
			expect(`${tag} SNES: 5 px past ${id.toUpperCase()}`, p.mask(), BIT[id]);
		}
		for (const [m, n] of [['y', 'b'], ['b', 'a'], ['a', 'x'], ['x', 'y']]) {
			const p = sp();
			p.down(1, { x: (S[m].cx + S[n].cx) / 2, y: (S[m].cy + S[n].cy) / 2 });
			expect(`${tag} SNES: between ${m.toUpperCase()} and ${n.toUpperCase()}`, p.mask(), BIT[m] | BIT[n]);
		}
		{
			/* From Y to B, a run and then a jump with it: a key held all the way */
			const p = sp();
			let gap = 0, both = 0;
			p.down(1, { x: S.y.cx, y: S.y.cy });
			expect(tag + ' SNES: a roll starts on Y', p.mask(), BIT.y);
			for (let i = 1; i <= 40; i++) {
				p.move(1, { x: S.y.cx + (S.b.cx - S.y.cx) * i / 40, y: S.y.cy + (S.b.cy - S.y.cy) * i / 40 });
				if (!p.mask()) gap++;
				if (p.mask() === (BIT.y | BIT.b)) both++;
			}
			expect(tag + ' SNES: the roll ends on B', p.mask(), BIT.b);
			expect(tag + ' SNES: a key held all the way, both on the way', 0, () => gap === 0 && both > 0);
		}
		{
			/* No point of the right half does nothing, and two keys that
			 * face each other are never held by one thumb */
			let dead = 0, across = 0;
			for (let y = S.top + 1; y < bottom; y += 7) for (let x = S.mid + 1; x < right; x += 7) {
				const p = sp();
				p.down(1, { x, y });
				const m = p.mask();
				if (!m) dead++;
				if (m === (BIT.x | BIT.b) || m === (BIT.y | BIT.a) || (m & (m - 1) & ((m & (m - 1)) - 1))) across++;
			}
			expect(tag + ' SNES: no point of the right half does nothing', dead, 0);
			expect(tag + ' SNES: never two keys that face each other, never three', across, 0);
		}
		for (const [id, r] of [['l', S.l], ['r', S.r]]) {
			const p = sp(), c = middle(r);
			p.down(1, c);
			expect(`${tag} SNES: a touch on ${id.toUpperCase()}`, p.mask(), BIT[id]);
			p.move(1, { x: S.b.cx, y: S.b.cy });
			expect(`${tag} SNES: ${id.toUpperCase()}, slid onto B, is still ${id.toUpperCase()}`, p.mask(), BIT[id]);
			p.down(2, { x: S.b.cx, y: S.b.cy });
			expect(`${tag} SNES: ${id.toUpperCase()} and B`, p.mask(), BIT[id] | BIT.b);
			const q = sp();
			q.down(1, { x: c.x, y: r.y + r.h + 3 });
			expect(`${tag} SNES: 3 px under ${id.toUpperCase()}`, q.mask(), BIT[id]);
		}
		{
			const p = sp();
			p.down(1, { x: sd.cx - sd.d / 3, y: sd.cy });
			p.move(1, middle(S.l));
			expect(tag + ' SNES: the d-pad\'s thumb never becomes L', p.mask() & BIT.l, 0);
			const q = sp();
			q.down(1, { x: S.x.cx, y: S.x.cy });
			q.move(1, middle(S.r));
			expect(tag + ' SNES: a key\'s thumb never becomes R', q.mask() & BIT.r, 0);
		}
		/* A game with the four keys and no shoulders */
		const T = layout(W, H, { dpr: 2, inset, has: NES | BIT.x | BIT.y });
		expect(tag + ' SNES keys with no L and R: a diamond, no shoulders', 0, () => T.four && !T.l && !T.r && T.more.length === 0);
		expect(tag + ' an NES has no diamond and no shoulders', 0, () => !L.four && !L.l && !L.r && !L.x && !L.y);
	}
	/* A computer's keys in a line under the bar, upright */
	if (!L.side) {
		const K = layout(W, H, { dpr: 2, inset, under: 52 });
		expect(tag + ' a line under the bar moves the picture down', K.pic.y - L.pic.y, 52);
		expect(tag + ' and the pad stays on the screen', 0, () => K.dpad.cy + K.dpad.d / 2 <= bottom && K.dpad.cy - K.dpad.d / 2 >= K.top);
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
if (DPAD !== 0xf0 || AB !== 0x101 || BIT.select !== 4 || BIT.start !== 8 || BIT.l !== 1 << 10 || BIT.r !== 1 << 11 || BIT.x !== 1 << 9 || BIT.y !== 2) { fails++; console.log('FAIL the bits are not the RetroPad\'s'); }
console.log(`check-p2pad: ${cases} cases, ${fails} failed`);
process.exit(fails ? 1 : 0);
