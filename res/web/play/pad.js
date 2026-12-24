/* SPDX-License-Identifier: GPL-3.0-only */
/* The play page's pad as plain functions: where its parts are, and which
 * buttons a finger holds. Points in, buttons out, with no document and no
 * event in it, so tools/p2pad-check.js runs every rule of it under node
 * (make check-p2pad) and play.js only draws what these say and sends the
 * mask.
 *
 * A thumb does not look where it lands: the eyes are on the game. So a
 * touch is not asked to hit a drawing.
 *
 *   - Held upright, everything under SELECT and START is the pad; on its
 *     side, everything under them too, the picture between the halves
 *     included. The left half steers and the right half is the round
 *     buttons, the nearest one: no touch there does nothing.
 *   - The d-pad's middle is where it is drawn until the thumb goes past its
 *     arrows; then the middle comes along, so the way back to the other
 *     side stays as short as on a real d-pad, wherever the thumb has
 *     drifted to.
 *   - The place between B and A is both, a run and a jump with one thumb,
 *     and a thumb rolls from one to the other with a button held all the
 *     way.
 *   - SELECT and START take only a touch that starts on them, and a finger
 *     that started elsewhere never becomes one of them.
 *   - A game with Y, X, B and A (a Super Nintendo's) has the four as a
 *     diamond, where that pad has them: the right half is the nearest of
 *     the four, and the place between two neighbours is both (Y and B, a
 *     run and a jump). Its L and R are two bars over the pad, each as wide
 *     as the half under it, and take only a touch that starts on them.
 *
 * The bits are libretro's RetroPad's, the ones p2d puts in the share.
 */
(function (root) {
	'use strict';

	const BIT = { b: 1, y: 2, select: 4, start: 8, up: 16, down: 32, left: 64, right: 128, a: 256, x: 512, l: 1024, r: 2048 };
	const DPAD = BIT.up | BIT.down | BIT.left | BIT.right;
	const AB = BIT.a | BIT.b;
	/* The four round keys of a pad that has them all, and its shoulders */
	const FOUR = BIT.a | BIT.b | BIT.x | BIT.y, SHOULDERS = BIT.l | BIT.r;
	const FACE4 = ['x', 'y', 'a', 'b'];
	/* The d-pad's eight directions, an eighth of the circle each, from the
	 * right going clockwise */
	const DIRS = [BIT.right, BIT.right | BIT.down, BIT.down, BIT.down | BIT.left,
		BIT.left, BIT.left | BIT.up, BIT.up, BIT.up | BIT.right];

	/* The d-pad at its widest, and a round button, in CSS px: past these a
	 * larger phone gives room, not a larger pad */
	const DPAD_MAX = 236, ROUND_MAX = 112;
	/* The d-pad's round well is this much wider than the d-pad */
	const WELL = 1.16;
	/* The pad is drawn in pixel art on one grid (design/pixel/pad): with the
	 * cell of outline round each, the d-pad is 50 cells across, a round
	 * button 30 and a pill 36 by 14. A cell is as many whole device pixels
	 * as the d-pad and the round buttons have room for. */
	const ART_DPAD = 50, ART_ROUND = 30, ART_PILL_W = 36, ART_PILL_H = 14;
	/* and the d-pad's round well 56 and a round key's 34 */
	const ART_WELL = 56, ART_ROUND_WELL = 34;
	/* A diamond's key is 24 cells and its well 26; the wells of two
	 * neighbours are two cells apart, so each key's middle is this far from
	 * the diamond's, and the diamond this wide and tall. A shoulder is 14
	 * cells high. */
	const ART_KEY = 24, ART_KEY_WELL = 26, ART_SHOULDER_H = 14;
	const DIAMOND_R = Math.ceil((ART_KEY_WELL + 2) / Math.SQRT2);
	const ART_DIAMOND = 2 * DIAMOND_R + ART_KEY_WELL;
	/* The least space, in CSS px, between two things that are drawn, and
	 * between one and the picture */
	const SPACE = 8;
	/* A cell is 4 CSS px at the most (a d-pad of 192): past that a larger
	 * phone gives room, not a larger pad */
	const CELL_MAX = 4;
	/* B to A: this much of their distance is sideways, the rest up */
	const ARC = 0.55;
	/* The least between B's and A's edges */
	const ROUND_GAP = 12;
	/* On its side, each side of the picture keeps 3.6 thumbs for the pad (a
	 * thumb: 13% of the height, 48 to 76 px), no less than 170 px and no
	 * more than 240, or 28% of the width if that is less; the picture has
	 * the rest. With these the picture is whole device pixels on the common
	 * phones and fills a laptop's height (tools/p2pad-check.js has the list). */
	const SIDE_MIN = 170, SIDE_MAX = 240, SIDE_THUMBS = 3.6;
	/* The least a d-pad is on its side: three arrows of a thumb's 48 */
	const DPAD_MIN = 144;
	/* The bar's and the SELECT and START row's heights, upright and on its side */
	const BAR = [44, 40], PILL = [44, 40], PILL_W = 92;
	/* A game's buttons past the NES's, when it has not all of Y, X, B and A
	 * (those are a diamond): small round ones in a row over B and A, each
	 * its own touch as SELECT and START are, this wide and this far apart */
	const MORE = ['l', 'y', 'x', 'r'], MORE_D = 44, MORE_GAP = 8;
	const NES = 0x01fd;
	/* How far past a pill's own box a touch still starts on it */
	const PILL_SLOP = 4;
	/* Past this part of the d-pad's width from its middle, the middle
	 * comes along: where the arrows' own middles are, and a little */
	const FOLLOW = 0.36;
	/* The d-pad's dead middle: this part of its width, 12 px at the least */
	const DEAD = 0.09, DEAD_MIN = 12;
	/* A direction holds this much of an eighth past its edge, and a round
	 * button this many px past the line between the two, so neither
	 * flickers under a thumb that rests on the edge */
	const TURN_HOLD = 0.15, ROLL_HOLD = 10;

	const clamp = (lo, v, hi) => Math.max(lo, Math.min(v, hi));

	/* The picture as large as its room takes it: whole device pixels, so
	 * every pixel of the game is the same square, unless that leaves it
	 * under 85% of the room; then the room itself, still drawn as pixels.
	 * Gives the scale of one of the game's pixels in CSS px. */
	function fit(roomW, roomH, pw, ph, dpr) {
		if (roomW <= 0 || roomH <= 0) return 0;
		const exact = Math.min(roomW / pw, roomH / ph);
		const whole = Math.floor(exact * dpr) / dpr;
		return whole >= exact * 0.85 ? whole : exact;
	}

	/* Where everything is on a page of w by h CSS px. o.inset: the screen's
	 * safe area, { top, right, bottom, left }.
	 * o.picture: the game's picture in its own pixels, { w, h } (an NES's
	 * 256 by 240 if not given), and o.dpr the screen's device pixels to a
	 * CSS px. o.has: the game's buttons (an NES's if not given). o.under:
	 * the height of a line under the bar, a computer's keys, upright. Gives the boxes play.js draws (bar, view, the picture's room,
	 * and pic, the picture in it; dpad, a, b, select, start),
	 * and what a touch is read by: `top`, above which nothing is the pad,
	 * and `mid`, the line between the halves. */
	function layout(w, h, o) {
		o = o || {};
		const ins = Object.assign({ top: 0, right: 0, bottom: 0, left: 0 }, o.inset);
		const W = w - ins.left - ins.right, H = h - ins.top - ins.bottom;
		/* On its side: wider than tall, and a phone's size (a small window
		 * on a computer that is only a little wider than tall stays upright) */
		const side = W > H && (W >= 560 || H < 400);
		const gut = W <= 340 ? 8 : 16;
		const L = { w, h, side, gut };
		const px = o.picture || { w: 256, h: 240 }, dpr = o.dpr || 1;
		const has = o.has === undefined ? NES : o.has;
		/* Y, X, B and A all there: a diamond, and L and R its shoulders */
		const four = (has & FOUR) === FOUR;
		const more = four ? [] : MORE.filter((id) => has & BIT[id]);
		/* The row of a game's other buttons, its right end at x, at y: its height */
		const row = (x, y) => {
			L.more = more.map((id, i) => ({ id, bit: BIT[id], x: x - (more.length - i) * (MORE_D + MORE_GAP) + MORE_GAP,
				y: y + MORE_GAP / 2, w: MORE_D, h: MORE_D }));
			return more.length ? MORE_D + MORE_GAP : 0;
		};
		/* What is between the pills and the pad, for a cell of n device
		 * pixels: that row, or a diamond's shoulders and the space under them */
		const rowOf = (n) => four ? (has & SHOULDERS ? ART_SHOULDER_H * n / dpr + SPACE : 0) : more.length ? MORE_D + MORE_GAP : 0;

		/* Everything is counted as it is drawn, in the art's cells, each
		 * with its cell of outline: the d-pad's well, a round key's well, a
		 * pill. Nothing drawn meets another thing, the picture or the
		 * page's margin, and the spaces are one space: between the d-pad's
		 * well and B's, between B's and A's, and on its side between the pad
		 * and the picture. The cell is the largest whole number of device
		 * pixels that leaves that space SPACE or more. */
		let c = 0, gap = 0, ux = 0, uy = 0, dw = 0, rw = 0, kw = 0, cy = 0, room = 0;
		const bar = side ? BAR[1] : BAR[0] + (o.under || 0);
		const bottom = H - (side ? 10 : 12);
		/* The pad for a cell of n device pixels, in a strip `wide` across
		 * (upright: the page between its margins; on its side: one half's
		 * room) and `tall` high: true when it fits */
		const sized = (n, wide, tall) => {
			c = n / dpr;
			dw = ART_WELL * c;
			rw = ART_ROUND_WELL * c;
			if (four) {
				/* The d-pad's well and the diamond, a space between them or more */
				kw = ART_DIAMOND * c;
				gap = side ? SPACE : wide - dw - kw;
				return (side ? Math.max(dw, kw) + SPACE <= wide : gap >= SPACE) && Math.max(dw, kw) <= tall;
			}
			if (side) {
				/* Each half as wide as the other, so the picture is in the
				 * middle with the same space either side: B and A's two
				 * wells together are as wide as the d-pad's */
				gap = SPACE;
				ux = dw - rw;
				uy = Math.sqrt(Math.max(0, (rw + gap) * (rw + gap) - ux * ux));
				return dw + SPACE <= wide && Math.max(dw, rw + uy) <= tall;
			}
			/* Upright: the d-pad's well at the left margin, A's at the right
			 * one, and what is left over shared between the two spaces */
			gap = (wide - dw - rw * (1 + ARC)) / (1 + ARC);
			ux = (rw + gap) * ARC;
			uy = Math.sqrt((rw + gap) * (rw + gap) - ux * ux);
			return gap >= SPACE && Math.max(dw, rw + uy) <= tall;
		};
		/* The diamond with its middle at (x, y): X over, Y left, A right, B under */
		const diamond = (x, y) => {
			const r = DIAMOND_R * c;
			L.x = { cx: x, cy: y - r };
			L.y = { cx: x - r, cy: y };
			L.a = { cx: x + r, cy: y };
			L.b = { cx: x, cy: y + r };
		};
		const pillH = (n) => Math.max(side ? PILL[1] : PILL[0], ART_PILL_H * n / dpr);
		const most = Math.floor(CELL_MAX * dpr);

		if (!side) {
			/* The pad under the picture, SELECT and START between the two.
			 * The picture gives way to the pad, but keeps a fifth of the
			 * height: past that the cell gives way */
			let n = most;
			const under = (k) => SPACE + pillH(k) + rowOf(k) + SPACE + 12;
			while (n > 1 && !(sized(n, W - 2 * gut, H - bar - under(n) - H * 0.2))) n--;
			sized(n, W - 2 * gut, H);
			const rowH = rowOf(n);
			const pill = pillH(n), ph0 = four ? Math.max(dw, kw) : Math.max(dw, rw + uy);
			const s = fit(W - 2 * gut, Math.max(0, H - bar - under(n) - ph0), px.w, px.h, dpr);
			const pw = px.w * s, ph = px.h * s;
			L.bar = { x: 0, y: 0, w: W, h: bar };
			L.view = { x: gut, y: bar, w: W - 2 * gut, h: ph };
			L.pic = { x: (W - pw) / 2, y: bar, w: pw, h: ph };
			const over = bar + ph;                  /* what the pills stand under */
			const least = over + SPACE + pill + rowH + SPACE + ph0 / 2;
			/* Low, where the thumbs rest: its middle 42% up its room */
			cy = Math.max(least, bottom - Math.max(ph0 / 2, (bottom - (least - ph0 / 2)) * 0.42));
			const top = cy - ph0 / 2;               /* the pad's own top */
			/* SELECT and START in the middle of the page, with the same
			 * space over them and under them */
			const py = (over + top - rowH - pill) / 2, pw0 = ART_PILL_W * c;
			L.select = { x: W / 2 - SPACE / 2 - pw0, y: py, w: pw0, h: pill };
			L.start = { x: W / 2 + SPACE / 2, y: py, w: pw0, h: pill };
			row(W - gut, top - rowH - MORE_GAP / 2);
			/* Under the pills everything is the pad; with a row of other
			 * buttons, under that row */
			L.top = rowH ? top : py + pill;
			/* and with a diamond, everything under its shoulders */
			if (four && rowH) L.top = top - SPACE;
			L.dpad = { cx: gut + dw / 2, cy };
			if (four) {
				diamond(W - gut - kw / 2, cy);
				/* L over the d-pad's well and R over the diamond, a space over the pad */
				const sh = ART_SHOULDER_H * c;
				if (has & BIT.l) L.l = { x: gut, y: top - SPACE - sh, w: dw, h: sh };
				if (has & BIT.r) L.r = { x: W - gut - kw, y: top - SPACE - sh, w: kw, h: sh };
			} else {
				L.a = { cx: W - gut - rw / 2, cy: cy - uy / 2 };
				L.b = { cx: L.a.cx - ux, cy: cy + uy / 2 };
			}
			room = (W - 2 * gut) / 2;
		} else {
			const least = Math.min(clamp(SIDE_MIN, SIDE_THUMBS * clamp(48, H * 0.13, 76), SIDE_MAX), (W - 2 * gut) * 0.28);
			const vw = W - 2 * gut - 2 * least, vh = H - 16;
			const s = fit(vw, vh, px.w, px.h, dpr);
			const pw = px.w * s, ph = px.h * s;
			/* What the picture leaves is the pad's */
			room = (W - pw) / 2 - gut;
			L.bar = { x: 0, y: 0, w: W, h: bar };
			L.view = { x: gut + least, y: 8, w: vw, h: vh };
			L.pic = { x: (W - pw) / 2, y: (H - ph) / 2, w: pw, h: ph };
			let n = most;
			while (n > 1 && !sized(n, room, bottom - bar - SPACE - pillH(n) - rowOf(n) - SPACE)) n--;
			sized(n, room, H);
			const rowH = rowOf(n);
			const pill = pillH(n), ph0 = four ? Math.max(dw, kw) : Math.max(dw, rw + uy), pw0 = ART_PILL_W * c;
			const least0 = bar + SPACE + pill + rowH + SPACE + ph0 / 2;
			cy = Math.max(least0, Math.min(H * 0.6, bottom - ph0 / 2));
			const top = cy - ph0 / 2;
			/* The pills' top: between the bar (or a diamond's shoulders) and the pad */
			let py = (bar + top - rowH - pill) / 2;
			if (four) {
				/* The d-pad and the diamond each in the middle of its half's
				 * room; L and R under the bar, as wide as the diamond, and
				 * SELECT and START between them and the pad */
				const sh = ART_SHOULDER_H * c;
				if (has & SHOULDERS) py = (bar + SPACE + sh + top - pill) / 2;
				L.dpad = { cx: gut + room / 2, cy };
				diamond(W - gut - room / 2, cy);
				if (has & BIT.l) L.l = { x: L.dpad.cx - kw / 2, y: bar + SPACE, w: kw, h: sh };
				if (has & BIT.r) L.r = { x: L.b.cx - kw / 2, y: bar + SPACE, w: kw, h: sh };
				L.select = { x: L.dpad.cx - pw0 / 2, y: py, w: pw0, h: pill };
				L.start = { x: L.b.cx - pw0 / 2, y: py, w: pw0, h: pill };
			} else {
			L.dpad = { cx: gut + dw / 2, cy };
			L.a = { cx: W - gut - rw / 2, cy: cy - uy / 2 };
			L.b = { cx: L.a.cx - ux, cy: cy + uy / 2 };
			/* SELECT over the d-pad and START over B and A, each in the
			 * middle of its half's pad, the same space over and under it */
			L.select = { x: L.dpad.cx - pw0 / 2, y: py, w: pw0, h: pill };
			L.start = { x: (L.a.cx + L.b.cx) / 2 - pw0 / 2, y: py, w: pw0, h: pill };
			}
			row(W - gut, top - rowH - MORE_GAP / 2);
			/* Under the pills everything is the pad; with a row of other
			 * buttons, under that row */
			L.top = !four && rowH ? top : py + pill;
		}
		L.cell = c;
		L.gap = gap;
		/* What a touch is read by: the d-pad's own width and a round key's
		 * radius, without their outline; and what is drawn round them */
		L.dpad.d = (ART_DPAD - 2) * c;
		L.dpad.well = dw;
		L.four = four;
		for (const id of four ? FACE4 : ['a', 'b']) {
			L[id].r = (four ? ART_KEY - 2 : ART_ROUND - 2) * c / 2;
			L[id].well = four ? ART_KEY_WELL * c : rw;
		}
		L.mid = W / 2;
		L.room = room;

		/* Into the screen's safe area */
		for (const r of [L.bar, L.view, L.pic, L.select, L.start, L.l, L.r].concat(L.more)) {
			if (!r) continue;
			r.x += ins.left;
			r.y += ins.top;
		}
		for (const k of ['dpad', 'a', 'b', 'x', 'y']) {
			if (!L[k]) continue;
			L[k].cx += ins.left;
			L[k].cy += ins.top;
		}
		L.top += ins.top;
		L.mid += ins.left;
		return L;
	}

	/* The width of the place between B and A that is both: the gap between
	 * the two and a little of each */
	function between(L, p, q) {
		p = p || L.a;
		q = q || L.b;
		return Math.max(20, Math.hypot(p.cx - q.cx, p.cy - q.cy) - 2 * p.r + p.r * 0.36);
	}

	const inside = (r, p, slop) => p.x >= r.x - slop && p.x < r.x + r.w + slop &&
		p.y >= r.y - slop && p.y < r.y + r.h + slop;

	/* A finger that lands at p ({ x, y }): what it is from now to its lift.
	 * `has` is the game's buttons; a part the game has not got takes no
	 * finger. place: 'mid' (SELECT or START, held as long as the finger is
	 * down), 'dpad' (c: the d-pad's middle for this finger), 'face', or null
	 * (above the pad: nothing). */
	function land(L, p, has) {
		if ((has & BIT.select) && inside(L.select, p, PILL_SLOP)) return { place: 'mid', bits: BIT.select };
		if ((has & BIT.start) && inside(L.start, p, PILL_SLOP)) return { place: 'mid', bits: BIT.start };
		if (L.l && (has & BIT.l) && inside(L.l, p, PILL_SLOP)) return { place: 'mid', bits: BIT.l };
		if (L.r && (has & BIT.r) && inside(L.r, p, PILL_SLOP)) return { place: 'mid', bits: BIT.r };
		for (const m of L.more) if ((has & m.bit) && inside(m, p, PILL_SLOP)) return { place: 'mid', bits: m.bit };
		if (p.y < L.top) return { place: null, bits: 0 };
		if (p.x < L.mid) return (has & DPAD) ? { place: 'dpad', c: { x: L.dpad.cx, y: L.dpad.cy }, bits: 0 } : { place: null, bits: 0 };
		return (has & AB) ? { place: 'face', bits: 0 } : { place: null, bits: 0 };
	}

	/* What that finger holds with itself at p now */
	function track(L, f, p, has) {
		/* Where the finger is now, for what is drawn under it */
		f.p = { x: p.x, y: p.y };
		if (f.place === 'dpad') {
			const D = L.dpad.d;
			let dx = p.x - f.c.x, dy = p.y - f.c.y, far = Math.hypot(dx, dy);
			const reach = D * FOLLOW;
			if (far > reach) {
				f.c.x += dx * (1 - reach / far);
				f.c.y += dy * (1 - reach / far);
				dx = p.x - f.c.x;
				dy = p.y - f.c.y;
				far = reach;
			}
			if (far < Math.max(DEAD_MIN, D * DEAD)) return (f.bits = 0);
			const turn = Math.atan2(dy, dx) / (Math.PI / 4);
			let i = Math.round(turn) & 7;
			if (f.bits && f.dir !== undefined) {
				const off = (((turn - f.dir) % 8) + 12) % 8 - 4;
				if (Math.abs(off) < 0.5 + TURN_HOLD) i = f.dir;
			}
			f.dir = i;
			return (f.bits = DIRS[i] & has);
		}
		if (f.place === 'face' && L.four) {
			/* The nearest of the four; the one held stays until another is
			 * nearer by a little; and the place between two neighbours is
			 * both, as between B and A */
			const ks = FACE4.map((id) => ({ k: L[id], bit: BIT[id], d: Math.hypot(p.x - L[id].cx, p.y - L[id].cy) })).sort((m, n) => m.d - n.d);
			const k1 = ks[0], k2 = ks[1], both = k1.bit | k2.bit;
			const cur = ks.find((k) => k.bit === f.bits);
			let bits = cur && cur.d < k1.d + ROLL_HOLD ? cur.bit : k1.bit;
			if (both !== (BIT.x | BIT.b) && both !== (BIT.y | BIT.a)) {
				const vx = k2.k.cx - k1.k.cx, vy = k2.k.cy - k1.k.cy, len = Math.hypot(vx, vy);
				const along = ((p.x - k1.k.cx) * vx + (p.y - k1.k.cy) * vy) / (len * len);
				const beside = Math.abs((p.x - k1.k.cx) * vy - (p.y - k1.k.cy) * vx) / len;
				const band = between(L, k1.k, k2.k) / len * (f.bits === both ? 1.3 : 1);
				if (Math.abs(along - 0.5) < band / 2 && beside < k1.k.r * 0.75) bits = both;
			}
			return (f.bits = bits);
		}
		if (f.place === 'face') {
			if (!(has & BIT.a) || !(has & BIT.b)) return (f.bits = has & AB);
			const da = Math.hypot(p.x - L.a.cx, p.y - L.a.cy), db = Math.hypot(p.x - L.b.cx, p.y - L.b.cy);
			let bits = da <= db ? BIT.a : BIT.b;
			if (f.bits === BIT.a && da < db + ROLL_HOLD) bits = BIT.a;
			if (f.bits === BIT.b && db < da + ROLL_HOLD) bits = BIT.b;
			const vx = L.a.cx - L.b.cx, vy = L.a.cy - L.b.cy, len = Math.hypot(vx, vy);
			const along = ((p.x - L.b.cx) * vx + (p.y - L.b.cy) * vy) / (len * len);
			const beside = Math.abs((p.x - L.b.cx) * vy - (p.y - L.b.cy) * vx) / len;
			const band = between(L) / len * (f.bits === AB ? 1.3 : 1);
			if (Math.abs(along - 0.5) < band / 2 && beside < L.a.r * 0.75) bits = AB;
			return (f.bits = bits);
		}
		return f.bits;
	}

	/* The pad: every finger that is down, by its pointer's id, and the
	 * buttons they hold together. A finger the system took away (a call, a
	 * swipe from the screen's edge) goes with up(), as a lift does. `at` is
	 * a function that gives the layout now, and `has` one that gives the
	 * game's buttons, so a turned phone or another game needs no new pad. */
	function pad(at, has) {
		const fingers = new Map();
		return {
			fingers,
			down(id, p) {
				const f = land(at(), p, has());
				fingers.set(id, f);
				track(at(), f, p, has());
				return f;
			},
			move(id, p) {
				const f = fingers.get(id);
				if (!f) return null;
				track(at(), f, p, has());
				return f;
			},
			up(id) { return fingers.delete(id); },
			clear() { fingers.clear(); },
			mask() {
				let m = 0;
				for (const f of fingers.values()) m |= f.bits;
				return m & has();
			},
		};
	}

	const api = { BIT, DPAD, AB, FOUR, NES, fit, layout, land, track, between, pad };
	if (typeof module === 'object' && module.exports) module.exports = api;
	else root.P2PAD = api;
})(typeof self !== 'undefined' ? self : this);
