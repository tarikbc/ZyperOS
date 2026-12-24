// Zyper's whole body live, from Tarik's model (src/zyperbody.c, c74c8850b), shape for shape: with its own fields it draws the
// same cells. Every field here is a number that can move a little each frame (his walk, run and air are weights, 0 to 1), so a
// pose flows into the next. Added for the footer's visits, all 0 in his: sit, spin (turned about his middle), face (1 right,
// -1 left, through 0 as he turns), paw (a paw put somewhere). zyBody(pose, ms) → { cells, mouth: [x, y] }
"use strict";
(() => {
	const C = 84, R = 84, MX = 42, GR = 72, CELL = 3.2, BS = .76, PI = Math.PI;
	const NONE = 0, COAT = 1, CAP = 2, PINK = 3, BEARD = 4, INK = 5, TONGUE_ = 6, OUT = 7, CAPE_ = 9, CAPE_IN = 10;
	const BODY = [[-50, -14], [-46, -27], [22, -30], [36, -18], [32, 2], [-34, 4], [-46, -2]], TAIL = [[-4, 2], [-9, -20], [-2, -23], [5, -1]], NECK = [[12, -28], [30, -50], [46, -42], [36, -14]];
	const LEG_UP = [[-6, -3], [6, -3], [5, 18], [-5, 18]], LEG_LO = [[-5, 15], [5, 15], [6, 29], [9, 34], [-6, 34]], SKULL = [[-8, -10], [-4, -24], [20, -26], [28, -16], [28, 2], [-6, 4]];
	const CAPS = [[-4, -24], [20, -26], [28, -16], [26, -11], [12, -9], [-8, -10]], MUZZLE = [[22, -10], [46, -9], [50, -2], [48, 3], [22, 4]], BEARDS = [[16, 2], [48, 2], [46, 14], [40, 24], [33, 18], [27, 27], [19, 16]];
	const BROW = [[8, -13], [20, -18], [33, -13], [36, -6], [30, -7], [22, -11], [10, -9]], NOSE = [[45, -11], [51, -9], [52, -3], [46, -3]], MOUTH = [[28, 4], [44, 4], [37, 10]], TONGUE = [[33, 5], [41, 5], [40.5, 15], [37, 17], [33.5, 15]];
	const EAR = [[-8, 2], [4, -2], [8, 4], [4, 20], [-4, 22], [-9, 14]], EAR_PINK = [[-1, 4], [4, 4], [3, 15], [-1, 17]], NECK_LOW = [[22, -30], [42, -38], [56, -14], [56, 4], [30, 4]], YAWN = [[27, 3], [45, 3], [43, 9], [37, 15], [31, 12]];
	const CAPE_AT = [18, -42], CAPE_TOP = [[18, -42], [8, -37], [-4, -34], [-16, -33], [-28, -32], [-40, -31], [-50, -28], [-58, -20], [-64, -8]], CAPE_HEM = [[22, -30], [10, -22], [-2, -17], [-14, -15], [-26, -14], [-38, -12], [-48, -6], [-56, 2], [-62, 9]], CAPE_TIE = [[16, -46], [30, -42], [33, -36], [20, -38]];
	const mix = (a, b, k) => a + (b - a) * k, sin = Math.sin, cos = Math.cos;
	const moved = (m, x, y) => [m[0], m[1], m[2], m[3], m[4] + m[0] * x + m[2] * y, m[5] + m[1] * x + m[3] * y], sized = (m, x, y) => [m[0] * x, m[1] * x, m[2] * y, m[3] * y, m[4], m[5]];
	const turned = (m, r) => { const c = cos(r), s = sin(r); return [m[0] * c + m[2] * s, m[1] * c + m[3] * s, m[2] * c - m[0] * s, m[3] * c - m[1] * s, m[4], m[5]]; };
	const at = (m, x, y) => [m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]];
	const Q = [[.25, .25], [.75, .25], [.25, .75], [.75, .75]];
	let g = null;
	function shape(m, p, color) {
		const n = p.length, x = [], y = []; let x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
		for (const [a, b] of p) { const u = m[0] * a + m[2] * b + m[4], v = m[1] * a + m[3] * b + m[5]; x.push(u); y.push(v); if (u < x0) x0 = u; if (u > x1) x1 = u; if (v < y0) y0 = v; if (v > y1) y1 = v; }
		const c0 = Math.max(0, Math.floor(x0)), c1 = Math.min(C - 1, Math.floor(x1)), r0 = Math.max(0, Math.floor(y0)), r1 = Math.min(R - 1, Math.floor(y1));
		for (let cy = r0; cy <= r1; cy++) for (let cx = c0; cx <= c1; cx++) { let k = 0;
			for (const [qx, qy] of Q) { const px = cx + qx, py = cy + qy; let odd = false; for (let i = 0, j = n - 1; i < n; j = i++) if ((y[i] > py) !== (y[j] > py) && px < (x[j] - x[i]) * (py - y[i]) / (y[j] - y[i]) + x[i]) odd = !odd; if (odd) k++; }
			if (k >= 2) g[cy * C + cx] = color; }
	}
	const KNEE = 15, LEN = 34, HIP = [30, -30, 24, -36];
	function leg(m, hip, rad, bend, far, cuff) {
		m = turned(moved(m, hip, -2), rad); shape(m, LEG_UP, far ? CAP : COAT);
		if (!bend) { shape(m, LEG_LO, far ? COAT : BEARD); if (cuff) wear(m, "cuff", 0); return; }
		m = turned(moved(m, 0, KNEE), bend); shape(m, LEG_LO.map(([x, y]) => [x, y - KNEE]), far ? COAT : BEARD); if (cuff) wear(moved(m, 0, -KNEE), "cuff", 0);
	}
	const step = (t, down, reach, lift) => { t -= Math.floor(t); if (t < down) return [reach * (1 - 2 * t / down), 0]; const k = (t - down) / (1 - down) * PI; return [-reach * cos(k), lift * sin(k)]; };
	function toPaw(x, y) {
		const up = KNEE, lo = LEN - KNEE; let d = Math.hypot(x, y), turn = Math.atan2(-x, y); if (d >= LEN) return [turn, 0]; if (d < lo - up + 1) d = lo - up + 1;
		turn -= Math.acos(Math.min(1, (up * up + d * d - lo * lo) / (2 * up * d))); return [turn, PI - Math.acos(Math.max(-1, (up * up + lo * lo - d * d) / (2 * up * lo)))];
	}
	const WALK = { at: [.75, .5, .25, 0], down: 2 / 3, reach: 12 / 3 * CELL / BS, lift: 7, low: 3 }, RUN = { at: [.38, .86, .5, 0], down: .4, reach: 22, lift: 11, low: 3 };
	function lowest(turn, bend, rock) {
		const sr = sin(rock), cr = cos(rock); let low = -1e9;
		for (let k = 0; k < 4; k++) { const st = sin(turn[k]), ct = cos(turn[k]), sb = sin(bend[k]), cb = cos(bend[k]);
			for (const [a, b] of LEG_LO) { const lx = a * cb - (b - KNEE) * sb, ly = KNEE + a * sb + (b - KNEE) * cb; low = Math.max(low, (HIP[k] + lx * ct - ly * st) * sr + (-2 + lx * st + ly * ct) * cr); } }
		for (const [a, b] of BODY) low = Math.max(low, a * sr + b * cr); return low;
	}
	function head(m, h) {
		shape(m, SKULL, COAT); shape(m, CAPS, CAP); shape(m, MUZZLE, BEARD); shape(m, BEARDS, BEARD);
		if (h.yawn > .05) { shape(m, YAWN.map(([x, y]) => [x, 3 + (y - 3) * h.yawn]), INK); shape(m, TONGUE.map(([x, y]) => [x - 1, 3 + (y - 1) * .7 * h.yawn]), TONGUE_); }
		else if (h.pant > .05) { shape(m, MOUTH, INK); shape(m, TONGUE.map(([x, y]) => [x, 5 + (y - 5) * h.pant]), TONGUE_); }
		shape(m, BROW, BEARD);
		if (h.shut > .5) { const [ex, ey] = at(m, 17, -4), r = Math.floor(ey), c0 = Math.round(ex - 1.5); for (let c = c0; c < c0 + 3; c++) if (r >= 0 && r < R && c >= 0 && c < C && g[r * C + c]) g[r * C + c] = INK; }
		else { const e = []; for (let i = 0; i < 12; i++) e.push([17 + cos(PI * i / 6) * 4.4, -4 + sin(PI * i / 6) * 4.4]); shape(m, e, INK); }
		shape(m, NOSE, INK); m = turned(moved(m, 2, -24), h.ear * 1.2); shape(m, EAR, CAP); shape(m, EAR_PINK, PINK);
	}
	function cape(m, k, fly, now) {
		const t = now % 100000, top = [], hem = [];
		for (let i = 0; i < 9; i++) { const s = i / 8, wave = sin(t * .0377 - s * 5.2) * (1.5 + 7 * s), sway = sin(t * .006 - s * 3) * 1.6 * s, fx = CAPE_AT[0] - 96 * s, fy = CAPE_AT[1] - 2 * s + wave;
			top.push([mix(CAPE_AT[0], mix(CAPE_TOP[i][0], fx, fly), k), mix(CAPE_AT[1], mix(CAPE_TOP[i][1], fy, fly), k)]); hem.push([mix(CAPE_AT[0], mix(CAPE_HEM[i][0] + sway * (1 - fly), fx, fly), k), mix(CAPE_AT[1], mix(CAPE_HEM[i][1], fy + 12 + 9 * s, fly), k)]); }
		shape(m, [...top, ...hem.slice().reverse()], CAPE_IN); shape(m, [...top, ...hem.slice().reverse().map(([x, y]) => [x, y - 4])], CAPE_); if (k > .5) shape(m, CAPE_TIE, CAPE_);
	}
	const BOW = [.7, -.46, .8, -.36], BEND = [-2.5, 0, -2.7, 0], REACH = [.05, 1.25, -.05, 1.45], FLY = [-1.4, 1.35, -1.55, 1.5];
	const REST = { phase: 0, walk: 0, run: 0, crawl: 0, air: 0, jy: 0, jump_t: .5, squash: 1, duck: 0, pitch: 0, ear: 0, wag: 0, pant: 0, sleep: 0, shut: 0, breath: 0, bow: 0, yawn: 0, reach: 0, fly: 0, rock: 0, cape: 0, cape_fly: 0, sit: 0, spin: 0, face: 1, pawX: 0, pawY: 0, paw: 0, hindX: 0, hindY: 0, hind: 0 };
	const SIT_ROCK = -.5, SIT_LOW = 20.5;
	function zyBody(h, now) {
		g = new Uint8Array(C * R);
		const lie = h.duck * 1.45, beat = h.phase * PI, sl = h.sleep, bw = h.bow, rc = h.reach, fl = h.fly, st = h.sit, air = h.air, cw = h.crawl * (1 - air), wk = h.walk * (1 - air), rn = h.run * (1 - air), stand = Math.max(0, 1 - cw - wk - rn);
		// far fore, far hind, near fore, near hind: each leg's turn, and its knee's bend
		const s4 = [1, -1, 1, -1]; let turn = [-.15 + .15 * sin(beat), .15 + .15 * cos(beat), -.15 - .15 * sin(beat), .15 - .15 * cos(beat)].map((v, k) => mix(v * cw, s4[k] > 0 ? -.95 : .85, air) - (s4[k] > 0 ? lie : -lie * .92)), bend = [0, 0, 0, 0];
		for (const [w, a] of [[bw, BOW], [rc, REACH], [fl, FLY]]) if (w > 0) turn = turn.map((v, k) => mix(v, a[k], w));
		let hip = 34 * cos(lie); if (h.duck > 0) for (const v of turn) for (const [a, b] of LEG_LO) hip = Math.max(hip, a * sin(v) + b * cos(v) - 2);
		let bob = fl > 0 ? 0 : (1 - air) * (cw * -1.2 * Math.abs(sin(beat)) + rn * (-2 + 2 * cos(beat - .9)) + wk * (-1 + cos(2 * beat)) + stand * sin(now % BREATHE / BREATHE * 2 * PI) * .8 * (1 - h.duck));
		let rock = air * (h.jump_t - .5) * .24 + rn * sin(beat) * .05 + h.rock + .42 * bw - .1 * rc;
		const gw = Math.min(1, wk + rn);
		if (gw > 0 && fl <= 0) { hip -= 3 * gw * (1 - h.duck);
			const legs = [0, 1, 2, 3].map((k) => { const o = [0, 0]; for (const [w, d] of [[wk, WALK], [rn, RUN]]) if (w > 0) { const [x, up] = step(h.phase * .5 - d.at[k], d.down, d.reach, d.lift), l = toPaw(x, LEN - d.low - bob - up - HIP[k] * rock); o[0] += l[0] * w / (wk + rn); o[1] += l[1] * w / (wk + rn); } return o; }), f = gw * (1 - h.duck);
			turn = turn.map((v, k) => mix(v, legs[k][0], f)); bend = legs.map((l) => l[1] * f); }
		if (bw > 0 || rc > 0) { const f = Math.min(1, bw + rc), low = lowest(turn, BEND.map((v) => v * bw), rock); hip = mix(hip, low, f); bob *= 1 - f; }
		// sitting: his rump on the ground, his hind paws in under him, his fore legs straight down
		if (st > 0) { rock += SIT_ROCK * st; hip = mix(hip, SIT_LOW, st); bob *= 1 - st * .6; }
		// a paw put at a place: ahead of its hip and up from the ground, whatever he does with the rest of him
		const put = (k, x, up, w) => { const sr = sin(rock), cr = cos(rock), hx = HIP[k] * cr + 2 * sr, hy = HIP[k] * sr - 2 * cr, dx = HIP[k] + x - hx, dy = hip - bob - up - hy, l = toPaw(dx * cr + dy * sr, dy * cr - dx * sr); turn[k] = mix(turn[k], l[0], w); bend[k] = mix(bend[k], l[1], w); };
		if (st > 0) { put(0, -5, 0, st); put(2, -4, 0, st); put(1, 18, 0, st); put(3, 20, 0, st); }
		if (h.paw > 0) put(2, h.pawX, h.pawY, h.paw); if (h.hind > 0) put(3, h.hindX, h.hindY, h.hind);
		let m = moved([1, 0, 0, 1, 0, 0], MX, GR - 1); m = sized(m, h.face / CELL, 1 / CELL); m = moved(m, 0, -h.jy); if (h.spin) m = moved(turned(moved(m, 0, -34), h.spin), 0, 34);
		m = sized(m, BS, BS * h.squash); m = turned(moved(m, -12 * bw - 4 * rc, -hip + bob), rock);
		const on = h.suit || {};
		leg(m, HIP[0], turn[0], bend[0] + BEND[0] * bw, true, on.cuff0); leg(m, HIP[1], turn[1], bend[1], true, on.cuff1);
		shape(turned(moved(m, -44, -24), -.15 + sin(now % 100000 * .022) * .5 * h.wag - sl - .42 * bw - .5 * rc - .9 * fl), TAIL, COAT);
		const chest = sl > 0 ? sized(m, 1, 1 + .07 * h.breath * sl) : m; shape(chest, BODY, COAT); shape(chest, NECK, COAT); if (sl > .3) shape(m, NECK_LOW, COAT);
		if (h.cape > 0) cape(m, h.cape, h.cape_fly, now);
		leg(m, HIP[2], turn[2], bend[2] + BEND[2] * bw, false, on.cuff2); leg(m, HIP[3], turn[3], bend[3], false, on.cuff3);
		if (on.key) wear(m, "key", now); if (on.box) wear(m, "box", now); for (const k of ["stripes", "wings", "pack", "scarf"]) if (on[k]) wear(m, k, now);
		const hd = sized(turned(moved(m, 33 + 3 * sl, -43 + 17 * sl), -h.pitch * .55 - .06 * rn + h.duck * .12 + .16 * sl - (.3 + .3 * h.yawn) * bw + .05 * rc - .25 * fl - SIT_ROCK * .8 * st), 1.14, 1.14);
		head(hd, h); for (const k of HATS) if (on[k]) { wear(hd, k, now); if (k !== "bubble" && k !== "crash") { const e = turned(moved(hd, 2, -24), h.ear * 1.2); shape(e, EAR, CAP); shape(e, EAR_PINK, PINK); } } if (on.antenna) wear(hd, "antenna", now); if (on.helmet) { wear(hd, "helmet", now); const e = turned(moved(hd, 2, -24), h.ear * 1.2); shape(e, EAR, CAP); shape(e, EAR_PINK, PINK); }
		// (nothing under the ground he stands on)
		if (h.jy <= 0 && !h.spin) g.fill(0, (GR - 1) * C);
		// a cell of the outline round him
		const s = g.slice(); for (let i = 0; i < s.length; i++) if (!s[i]) { const c = i % C; if (c && s[i - 1] || c < C - 1 && s[i + 1] || s[i - C] || s[i + C]) g[i] = OUT; }
		const tip = at(hd, 47, 3), top = at(hd, 6, -26), chestAt = at(m, 36, -12), rump = at(m, -50, -14), rel = ([x, y]) => [x - MX, GR - 1 - y];
		return { cells: g, mouth: rel(tip), crown: rel(top), chest: rel(chestAt), rump: rel(rump), at: { helmet: rel(at(hd, 9, -13)), antenna: rel(at(hd, 7, -43)), box: rel(at(m, -11, -14)), key: rel(at(m, -30, -43)), cuff: rel(at(m, HIP[2], 18)) } };
	}
	const BREATHE = 2400;
	// ---- his robot disguise: painted boxes, each a list of [shape, color] in the place it is worn
	const METAL = 11, STEEL = 12, LAMP = 13, RED = 14, CARD = 15, YEL = 16, WHITE = 17, BLUE = 18, LEAF = 19, BROWN = 20, CARD_W = 21, HATS = ["hard", "bubble", "pirate", "wizard", "ninja", "shades", "alien", "feelers", "bobble", "sleuth", "crash"], sq = (x, y, w, h) => [[x, y], [x + w, y], [x + w, y + h], [x, y + h]];
	const SUIT = {
		helmet: () => [[[[-13, -32], [31, -32], [31, 1], [-13, 6]], METAL], [sq(-13, -32, 44, 5), STEEL], [sq(7, -17, 24, 14), INK], [sq(14, -13, 9, 8), LAMP], [sq(-9, -4, 5, 5), STEEL]],
		antenna: (t) => [[sq(5, -44, 4, 12), STEEL], [sq(1, -53, 12, 11), t % 900 < 450 ? RED : METAL]],
		box: (t) => [[[[-52, -34], [28, -36], [30, 6], [-50, 8]], METAL], [[[-52, -34], [-47, -34], [-45, 8], [-50, 8]], CARD], [[[-50, 3], [30, 1], [30, 6], [-50, 8]], STEEL], [sq(-12, -28, 30, 21), STEEL], [sq(-7, -24, 6, 6), t % 700 < 350 ? RED : INK], [sq(2, -24, 6, 6), t % 1100 < 600 ? LAMP : INK], [sq(10, -24, 5, 6), YEL], [sq(-8, -14, 22, 4), INK]],
		key: (t) => { const w = Math.max(.15, Math.abs(cos(t * .006))); return [[sq(-32, -44, 5, 11), STEEL], [sq(-29.5 - 13 * w, -54, 26 * w, 11), YEL], [sq(-29.5 - 6 * w, -51, 12 * w, 5), STEEL]]; },
		// ---- the rest of his wardrobe: hats sit on his head, the others on his back
		bubble: () => Array.from({ length: 28 }, (_, i) => { const a = i / 28 * 2 * PI, c = (i + 1.4) / 28 * 2 * PI, p = (r, q) => [17 + cos(q) * r, -11 + sin(q) * r]; return [[p(38, a), p(38, c), p(34, c), p(34, a)], i > 17 && i < 22 ? WHITE : METAL]; }),
		pack: () => [[sq(-44, -56, 26, 28), WHITE], [sq(-44, -46, 26, 5), RED], [sq(-41, -28, 7, 6), STEEL], [sq(-28, -28, 7, 6), STEEL]],
		pirate: () => [[[[-20, -20], [38, -24], [27, -45], [8, -54], [-10, -43]], INK], [[[-20, -20], [38, -24], [37, -28], [-18, -24]], YEL], [sq(4, -42, 11, 9), WHITE], [sq(6, -39, 3, 3), INK], [sq(11, -39, 3, 3), INK], [sq(11, -11, 13, 12), INK], [[[-8, -14], [14, -10], [14, -7], [-8, -10]], INK]],
		wizard: (t) => [[[[-13, -20], [30, -25], [2 + sin(t * .004) * 4, -84]], BLUE], [[[-24, -17], [40, -26], [41, -20], [-22, -11]], BLUE], [sq(2, -42, 7, 7), YEL], [sq(9, -34, 4, 4), YEL], [sq(1, -60, 4, 4), YEL]],
		ninja: (t) => [[[[-10, -26], [24, -28], [29, -15], [29, -9], [-9, -7]], INK], [[[-12, -23], [28, -25], [29, -19], [-11, -16]], RED], [[[-11, -22], [-38, -26 + sin(t * .012) * 7], [-37, -20 + sin(t * .012) * 7], [-10, -17]], RED], [sq(14, -13, 9, 5), WHITE], [sq(17, -13, 4, 5), INK]],
		shades: () => [[sq(-7, -12, 42, 4), INK], [sq(9, -12, 13, 11), INK], [sq(24, -12, 11, 10), INK], [sq(11, -10, 4, 3), WHITE]],
		alien: (t) => { const w = sin(t * .009) * 5; return [[sq(-6, -28, 34, 4), LEAF], [[[0, -28], [4, -28], [1 + w, -46], [-3 + w, -46]], STEEL], [[[16, -28], [20, -28], [24 - w, -46], [20 - w, -46]], STEEL], [sq(-7 + w, -56, 11, 11), LAMP], [sq(17 - w, -56, 11, 11), LAMP]]; },
		feelers: (t) => { const w = sin(t * .014) * 3; return [[[[2, -24], [6, -24], [0 + w, -44], [-4 + w, -44]], INK], [[[15, -25], [19, -25], [24 + w, -44], [20 + w, -44]], INK], [sq(-7 + w, -50, 9, 8), YEL], [sq(18 + w, -50, 9, 8), YEL]]; },
		stripes: () => [[[[-51, -30], [26, -36], [31, 4], [-49, 6]], YEL], [sq(-38, -33, 11, 39), INK], [sq(-14, -34, 11, 40), INK], [sq(9, -35, 11, 40), INK]],
		wings: (t) => { const k = sin(t * .09); return [[[[-8, -32], [-30, -46 - 22 * k], [-14, -62 - 20 * k], [2, -50 - 12 * k]], WHITE], [[[0, -32], [2, -58 - 20 * k], [20, -58 - 16 * k], [14, -40]], CARD_W]]; },
		bobble: () => [[[[-12, -20], [28, -24], [20, -43], [-3, -43]], RED], [[[-14, -19], [30, -25], [30, -30], [-14, -26]], WHITE], [sq(3, -54, 11, 11), WHITE]],
		scarf: (t) => { const w = sin(t * .008) * 5; return [[[[8, -46], [42, -36], [38, -23], [6, -31]], RED], [[[10, -40], [-24, -46 + w], [-26, -36 + w], [8, -30]], RED], [sq(-25, -45 + w, 5, 9), WHITE]]; },
		sleuth: () => [[[[-14, -19], [30, -24], [22, -43], [-3, -43]], BROWN], [[[26, -27], [47, -19], [28, -18]], BROWN], [[[-10, -26], [-30, -15], [-10, -15]], BROWN], [sq(6, -48, 6, 6), CARD], [sq(-6, -31, 30, 3), CARD]],
		hard: () => [[[[-11, -20], [-6, -36], [6, -43], [18, -40], [27, -24]], YEL], [[[-15, -18], [42, -26], [42, -21], [-14, -13]], YEL], [[[4, -45], [11, -45], [14, -24], [6, -23]], WHITE]],
		crash: () => [[[[-13, -8], [-11, -29], [5, -40], [22, -36], [31, -18], [8, -15]], RED], [[[2, -39], [10, -40], [15, -17], [6, -15]], WHITE]],
		cuff: () => [[[[-8, 12], [8, 12], [9, 28], [-8, 28]], METAL], [sq(-8, 18, 17, 4), STEEL]],
	};
	const wear = (m, k, t) => { for (const [p, c] of SUIT[k](t)) shape(m, p, c); };
	// one of its parts by itself, off him: cells of a picture 40 a side, its middle in the middle
	zyBody.part = (k, t) => { const was = g, ps = SUIT[k](t || 0), xs = ps.flatMap(([p]) => p.map((q) => q[0])), ys = ps.flatMap(([p]) => p.map((q) => q[1])), f = k === "helmet" || k === "antenna" ? 1.14 * BS / CELL : BS / CELL, cx = (Math.min(...xs) + Math.max(...xs)) / 2, cy = (Math.min(...ys) + Math.max(...ys)) / 2;
		g = new Uint8Array(C * R); for (const [p, c] of ps) shape(moved(sized([1, 0, 0, 1, 42, 42], f, f), -cx, -cy), p, c); const s = g.slice(); for (let i = C; i < s.length - C; i++) if (!s[i] && (s[i - 1] || s[i + 1] || s[i - C] || s[i + C])) g[i] = OUT; const out = g; g = was; return { cells: out, h: (Math.max(...ys) - Math.min(...ys)) * f + 2 }; };
	globalThis.zyBody = zyBody; Object.assign(zyBody, { REST, C, R, MX, GR });
})();
// his cells' colors, the cape's and the disguise's after his own (zypermark.h's ZS_RGB, the accent)
window.ZY_RGB = [0, 0x969998, 0x525658, 0xDE929E, 0xE4E2D8, 0x111310, 0xD67692, 0x2B2D2C, 0xF5F4EE, 0xBEF23C, 0x7C9A34, 0xAEB9C1, 0x6F7C86, 0xBEF23C, 0xE8503A, 0xB98A54, 0xF4C531, 0xF5F4EE, 0x4A6FD0, 0x6FBF5A, 0x8A5A32, 0xC9DCEB];
window.zyPaint = (cv, cells) => { const c = cv.getContext("2d"), im = c.createImageData(84, 84), d = im.data; for (let i = 0; i < cells.length; i++) { const v = cells[i]; if (!v) continue; const k = window.ZY_RGB[v], j = i * 4; d[j] = k >> 16; d[j + 1] = k >> 8 & 255; d[j + 2] = k & 255; d[j + 3] = 255; } c.putImageData(im, 0, 0); };
