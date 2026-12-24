/* SPDX-License-Identifier: GPL-3.0-only */
/* The play page's picture with no browser (res/web/play/picture.js, plain
 * functions: a frame's unpacked bytes in, pixels out), on the frames the
 * codec's own check writes (tools/p2codec-check.c):
 *
 *   - an NES's 100 frames, each to the pixel what the codec was given
 *   - the frames with moves: 200 messages of a picture of two layers that
 *     scroll, then one of thousands of colors (WIDE), then the first again,
 *     the picture of every eighth to the pixel, and every kind of frame met
 *     on the way
 *   - a delta with no frame to add it to does not fit, nor one of another
 *     size or kind; a KEY always does
 *   - a frame that is not one (cut short, a table of moves that is none,
 *     flags that do not go together) throws and leaves no frame to add to
 *
 * usage: node tools/p2picture-check.js DIR   (where p2codec-check wrote)
 */
'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const P = require(path.join(__dirname, '..', 'res', 'web', 'play', 'picture.js'));

const dir = process.argv[2];
let fails = 0, cases = 0;
function expect(what, ok) {
	cases++;
	if (ok) return;
	fails++;
	console.log('FAIL ' + what);
}

/* A fixture's messages: a length, then that many bytes, each */
function messages(file) {
	const b = fs.readFileSync(path.join(dir, file)), out = [];
	for (let at = 0; at < b.length;) {
		const n = b.readUInt32LE(at);
		out.push(new Uint8Array(b.buffer, b.byteOffset + at + 4, n));
		at += 4 + n;
	}
	return out;
}

/* One message into p, as play.js takes it: true when it was a frame */
function take(p, m) {
	const flags = m[1], w = m[2] | m[3] << 8, h = m[4] | m[5] << 8;
	let at = 10;
	if (flags & P.PAL) at = P.palette(p, m, at);
	if (!P.fits(p, flags, w, h)) return false;
	P.add(p, flags, w, h, new Uint8Array(zlib.inflateRawSync(m.subarray(at))));
	return true;
}

/* The picture as the canvas gets it, against a fixture's R, G, B, 255 */
function same(p, rgba, at) {
	const out = new Uint32Array(p.w * p.h);
	P.words(p, out);
	return Buffer.compare(Buffer.from(out.buffer), rgba.subarray(at, at + out.length * 4)) === 0;
}

/* An NES's frames */
{
	const ms = messages('p2codec-fixture.bin'), rgba = fs.readFileSync(path.join(dir, 'p2codec-fixture.rgba'));
	const p = P.make(), W = 256, H = 240;
	let wrong = 0, flags = 0;
	expect('an NES: 100 messages', ms.length === 100 && rgba.length === 100 * W * H * 4);
	ms.forEach((m, f) => {
		flags |= m[1];
		if (!take(p, m) || p.w !== W || p.h !== H || p.wide || !same(p, rgba, f * W * H * 4)) wrong++;
	});
	expect('an NES: every frame to the pixel', wrong === 0);
	expect('an NES: no frame with moves and none wide', !(flags & (P.WIDE | P.MOVES)));
	/* A delta with nothing to add it to, and the next KEY */
	const q = P.make();
	expect('a delta with no frame before it does not fit', !take(q, ms[1]) && q.idx === null);
	expect('a KEY does', take(q, ms[0]) && same(q, rgba, 0));
	expect('and the delta after it', take(q, ms[1]) && same(q, rgba, W * H * 4));
}

/* The frames with moves */
{
	const ms = messages('p2codec-moves-fixture.bin'), rgba = fs.readFileSync(path.join(dir, 'p2codec-moves-fixture.rgba'));
	const p = P.make(), W = 256, H = 224, one = 4 + W * H * 4;
	const kinds = new Set();
	let wrong = 0, seen = 0, firstWide = -1, firstMoves = -1;
	expect('moves: 200 messages, a picture for every eighth', ms.length === 200 && rgba.length === 25 * one);
	ms.forEach((m, i) => {
		const f = i + 1;
		kinds.add(m[1]);
		if (firstWide < 0 && m[1] & P.WIDE) firstWide = i;
		if (firstMoves < 0 && m[1] & P.MOVES) firstMoves = i;
		if (!take(p, m) || p.w !== W || p.h !== H) wrong++;
		if (f % 8 === 0) {
			const at = (f / 8 - 1) * one;
			if (rgba.readUInt32LE(at) !== f || !same(p, rgba, at + 4)) wrong++;
			seen++;
		}
	});
	expect('moves: every frame taken, every eighth to the pixel', wrong === 0 && seen === 25);
	for (const [name, k] of [['a KEY with its palette', P.KEY | P.PAL], ['a frame with moves', P.MOVES],
		['a WIDE KEY', P.KEY | P.WIDE], ['a WIDE frame with moves', P.MOVES | P.WIDE]])
		expect('moves: ' + name + ' was among them', kinds.has(k));

	/* What does not follow, and what is not a frame */
	const q = P.make();
	expect('a frame with moves and none before it does not fit', !take(q, ms[firstMoves]));
	take(q, ms[0]);
	expect('a WIDE frame with moves onto a palette\'s frame does not fit', !take(q, ms[firstWide + 1]));
	const bad = (what, change) => {
		const r = P.make();
		take(r, ms[0]);
		const m = Uint8Array.from(ms[1]);
		let threw = false;
		try { change(r, m); } catch (e) { threw = true; }
		expect(what + ' is refused, and leaves no frame to add to', threw && r.idx === null);
	};
	const unpacked = (m) => new Uint8Array(zlib.inflateRawSync(m.subarray(10)));
	bad('a KEY that says it has moves', (r, m) => { P.add(r, m[1] | P.KEY, W, H, unpacked(m)); });
	bad('a flag nobody knows', (r, m) => { P.add(r, m[1] | 16, W, H, unpacked(m)); });
	bad('a frame cut short', (r, m) => {
		const d = unpacked(m);
		P.add(r, m[1], W, H, d.subarray(0, d.length - 1));
	});
	bad('a table of no moves', (r, m) => {
		const d = unpacked(m);
		d[0] = 0;
		P.add(r, m[1], W, H, d);
	});
	bad('a block with a move the frame has not got', (r, m) => {
		const d = unpacked(m);
		d[2 * d[0] - 1] = d[0];
		P.add(r, m[1], W, H, d);
	});
	const r = P.make();
	take(r, ms[0]);
	expect('and the frame itself is taken', take(r, ms[1]) && r.idx !== null);
}

console.log(`check-p2picture: ${cases} cases, ${fails} failed`);
process.exit(fails ? 1 : 0);
