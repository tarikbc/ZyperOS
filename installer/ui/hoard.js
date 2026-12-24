// Zyper's backup (the user, 2026-12-22): while a card is copied to this computer he brings what a dog holds dear from off
// the screen and piles it in his wagon. With the last on top he naps by it, then pulls the wagon away and comes back
// with it empty: the last picture is the first, so it goes round with no cut. No scenery. One cell of him is one pixel
// of the page. zHoard(canvas) → { start, stop, seek }.
"use strict";
(() => {
	const PAL = { k: "#111310", w: "#f5f4ee", T: "#a8703c", u: "#e2bd8a", P: "#f0a9b8", p: "#c96f86", Y: "#f4c531", y: "#cf9a1c", O: "#ef7d2a", G: "#6fbf5a", g: "#3f8a3a", L: "#bef23c", l: "#8fbf2a",
		R: "#d8432f", r: "#f2856a", D: "#8f2418", B: "#3a7bd5", b: "#7fb0ea", M: "#8a4b26", m: "#b9713d", c: "#6b7178", a: "#9a9d9c", s: "#3a3f3b", S: "#7a4a26", e: "#5a3418", V: "#9a6fd0", v: "#c9aeea", x: "#23261f" };
	const TOYS = {
		bone: ["..kk.........kk..", ".kwwk.......kwwk.", ".kwwwkkkkkkkwwwk.", "..kwwwwwwwwwwwk..", ".kwwwkkkkkkkwwwk.", ".kwwk.......kwwk.", "..kk.........kk.."],
		teddy: [".kkk......kkk.", "kTTTk....kTTTk", "kTuTkkkkkkTuTk", "kkTTTTTTTTTTkk", ".kTTTTTTTTTTk.", ".kTTkTTTTkTTk.", ".kTTTuuuuTTTk.", ".kTTuukkuuTTk.", "..kTTuuuuTTk..", ".kkkTTTTTTkkk.", "kTTTkRRRRkTTTk", "kTTTTTTTTTTTTk", ".kkTTuuuuTTkk.", "..kTuuuuuuTk..", "..kTTuuuuTTk..", ".kTTTTkkTTTTk.", ".kuuTTkkTTuuk.", "..kkkk..kkkk.."],
		bunny: ["..kk...kk..", ".kPPk.kPPk.", ".kPpk.kpPk.", ".kPpk.kpPk.", ".kPPkkkPPk.", "..kPPPPPk..", ".kPPPPPPPk.", ".kPkPPPkPk.", ".kPPPpPPPk.", "..kPwwwPk..", ".kkPPPPPkk.", "kPPkwwwkPPk", ".kkPwwwPkk.", "..kPwwwPk..", ".kPPPkPPPk.", "..kkk.kkk.."],
		ball: ["..kkkkk..", ".kLLLwLk.", "kLLLLwLLk", "kwLLLLwLk", "kLwLLLLwk", "kLwLLLLLk", "kLLwLLLLk", ".kLLwLLk.", "..kkkkk.."],
		duck: ["....kkkk.....", "...kYYYYk....", "..kYYYkYYkk..", "..kYYYYYYOOk.", "..kYYYYYYkk..", "k..kYYYYk....", "YkkkYYYYYkk..", "kYYYYyYYYYYk.", "kYYYyyyYYYYk.", ".kYYYyyYYYk..", "..kkkkkkkk..."],
		rope: [".kk.........kk.", "kRwk.......kwRk", "kwRwkkkkkkkwRwk", ".kwRbwRwbwRwRk.", "kwRwkkkkkkkwRwk", "kRwk.......kwRk", ".kk.........kk."],
		sock: ["kkkkk....", "kwwwk....", "kBBBk....", "kwwwk....", "kBBBk....", "kwwwwkkk.", "kwwwwwwwk", "kwwwwwwBk", ".kkkkkkk."],
		drum: ["...kkkkk......", "..kmmmmmk.....", ".kmmmmMMMk....", ".kmmMMMMMMkkk.", ".kMMMMMMMMwwwk", ".kMMMMMMMkkwwk", "..kMMMMMk.kkk.", "...kkkkk......"],
		dino: ["..........kkkk..", ".........kGGGGk.", ".........kGkGGGk", "..k.k.k..kGGGGGk", ".kOkOkOkkkGGkkk.", "kkGGGGGGGGGk....", "GGGGGGGGGGGk....", "kGGGgggGGGk.....", ".kGggggggGk.....", ".kGGkkkkGGk.....", ".kGGk..kGGk.....", "..kk....kk......"],
		boot: ["kkkkk....", "kSSSk....", "kSSSk....", "kSSSk....", "kSSSk....", "kSSSSkkk.", "kSSSSSSSk", "keeeeeeek", "kkkkkkkkk"],
		game: ["kkkkkkkkkk", "kaaaaaaaak", "kaLLLLLLak", "kaLlLLlLak", "kaLLLLLLak", "kaaaaaaaak", "kacacacaak", "kkkkkkkkkk"],
		octo: ["...kkkkkk...", "..kVVVVVVk..", ".kVVvvVVVVk.", ".kVVvVVVVVk.", ".kVVkVVkVVk.", ".kVVVVVVVVk.", ".kVVVwwVVVk.", "kVVVVVVVVVVk", "kVkVVkVVkVVk", "kVk.kVk.kVVk", ".k...k...kk."],
		disc: ["....kkkkkkkk....", "..kkbbbbbbbbkk..", ".kbbBBBBBBBBbbk.", "kBBBBBBBBBBBBBBk", ".kkkkkkkkkkkkkk."],
		big: ["..kkk.......kkk..", ".kTTTk.....kTTTk.", "kTTuTTkkkkkTTuTTk", "kTuuTTTTTTTTTuuTk", ".kTTTTTTTTTTTTTk.", "..kTTTTTTTTTTTk..", "..kTTkkTTTkkTTk..", "..kTTkkTTTkkTTk..", "..kTTTuuuuuTTTk..", "..kTTuukkkuuTTk..", "...kTuuukuuuTk...", "....kTuuuuuTk....", "...kkBBBBBBBkk...", ".kkTTkBBBBBkTTkk.", "kTTTTTTTTTTTTTTTk", "kTTTTTuuuuuTTTTTk", ".kkkTuuuuuuuTkkk.", "...kTuuuuuuuTk...", "...kTTuuuuuTTk...", "..kTTTTTTTTTTTk..", ".kTTTTTkkkTTTTTk.", ".kuuuTTk.kTTuuuk.", "..kkkkk...kkkkk.."],
	};
	const HEART = [".rr.rr.", "rRRrRRR", "rRRRRRR", ".RRRRR.", "..RRR..", "...R..."];
	const ZZZ = ["wwww", "..w.", ".w..", "wwww"];
	const FONT = { B: ["ww.", "w.w", "ww.", "w.w", "ww."], A: [".w.", "w.w", "www", "w.w", "w.w"], C: [".ww", "w..", "w..", "w..", ".ww"], K: ["w.w", "w.w", "ww.", "w.w", "w.w"], U: ["w.w", "w.w", "w.w", "w.w", "www"], P: ["ww.", "w.w", "ww.", "w..", "w.."] };
	const pic = (rows) => {
		const c = document.createElement("canvas"); c.width = Math.max(...rows.map((r) => r.length)); c.height = rows.length;
		const g = c.getContext("2d"); rows.forEach((r, y) => [...r].forEach((ch, x) => { if (PAL[ch]) { g.fillStyle = PAL[ch]; g.fillRect(x, y, 1, 1); } })); return c;
	};
	// the wagon: WW cells across, its tub's rim RIM above the floor
	const WW = 66, RIM = 21, BED = 9, H = 84, FLOOR = H;
	// what he brings, in order: where it lands (from the wagon's middle, its foot above the ground), how he comes with it,
	// what he does once it's in, how he leaves, and whether that is on past the wagon or back the way he came
	const LOAD = [
		["bone", -12, 15, "run", "wag", "prance", "past"], ["sock", 26, 15, "prance", "bow", "run", "back"], ["duck", 4, 16, "run", "love", "sniff", "past"], ["rope", 16, 16, "prance", "shake", "hop", "back"],
		["boot", -26, 16, "sniff", "kick", "run", "past"], ["ball", -20, 22, "ball", "thrill", "prance", "back"], ["bunny", -9, 21, "crawl", "love", "crawl", "past"], ["game", 8, 23, "run", "wag", "sniff", "back"],
		["drum", 21, 22, "prance", "look", "super", "past"], ["dino", -22, 30, "super", "", "", "past"], ["octo", 18, 30, "hop", "love", "run", "back"], ["big", 2, 31, "drag", "proud", "", ""],
	];
	// how he is, live on the jointed model (zybody.js): each a target his joints ease to. p: how far through its pictures' round he is
	const POSES = { wag: 6, prance: 12, run: 8, jump: 8, look: 6, yawn: 6, sleep: 6, shake: 6, walk: 12, sniff: 12, crawl: 8, bow: 6, kick: 6, fly: 6, "pose-runcarry": 8, "pose-skid": 4, "pose-proud": 6, "pose-thrill": 6, "pose-hop": 6, "pose-caping": 6, "pose-takeoff": 4 };
	const S = Math.sin, PI = Math.PI, SKY = { fly: 1, air: 1, cape: 1, cape_fly: 1, ear: 1, pant: 1 };
	const AS = {
		stand: () => ({ pitch: .7, wag: 1 }), walk: () => ({ walk: 1, pitch: .1 }), prance: () => ({ walk: 1, pitch: .7, wag: 1 }), sniff: () => ({ walk: 1, pitch: -1, wag: .6, ear: .2 }), crawl: () => ({ crawl: 1, duck: 1, ear: .7 }),
		run: () => ({ run: 1, pant: 1, ear: .6 }), "pose-runcarry": () => ({ run: 1, pitch: .4, ear: .7 }), "pose-skid": (p) => ({ rock: -.2 * (1 - p), ear: 1, pitch: .5, squash: .94, wag: 1 }),
		wag: (p, u) => ({ wag: 1, pant: 1, pitch: .5 + .1 * S(u * 9) }), look: (p) => ({ pitch: .35 + .55 * S(p * 2 * PI), ear: .3, wag: .4 }), yawn: (p) => ({ yawn: S(p * PI), pitch: .6 }), sleep: (p, u) => ({ duck: 1, sleep: 1, shut: 1, breath: .5 - .5 * Math.cos(u * PI / 2) }),
		shake: (p, u) => ({ rock: .07 * S(u * 38), ear: .5 + .5 * S(u * 38), pitch: .2, wag: 1 }), bow: () => ({ bow: 1, wag: 1, pant: 1 }), kick: (p, u) => ({ hind: 1, hindX: -14 - 10 * S(u * 17), hindY: 6 + 6 * S(u * 17), pitch: .6, rock: .04, wag: 1 }),
		"pose-proud": (p, u) => ({ sit: 1, pitch: 1, wag: 1, squash: 1 + .02 * S(u * 6) }), "pose-thrill": (p, u) => ({ pitch: .9, wag: 1, pant: 1, ear: Math.abs(S(u * 8)), jy: 7 * Math.abs(S(u * 8)), squash: 1 - .08 * Math.max(0, S(u * 16 - 1)) }),
		air: (p) => ({ air: 1, jump_t: p, ear: .8, pitch: .5, wag: 1 }), crouch: () => ({ squash: .84, pitch: .5, ear: .3, wag: 1 }), "pose-caping": (p) => ({ cape: Math.min(1, p * 1.6), pitch: .9, wag: 1 }), "pose-takeoff": (p) => p < .2 ? { cape: 1, squash: .74, pitch: .8, ear: .3 } : SKY, fly: () => SKY,
	};
	const STEP = { walk: 2, prance: 2, sniff: 2, crawl: 2, run: 2, "pose-runcarry": 2 };	// how far his legs' round goes in one of its pictures'
	// each gait: his picture, cells of ground in one round of its pictures, cells a second
	const GAIT = { walk: ["walk", 12, 48], prance: ["prance", 12, 64], sniff: ["sniff", 12, 46], crawl: ["crawl", 14, 42], run: ["run", 26.1, 122], carry: ["pose-runcarry", 26.1, 118], drag: ["prance", 12, 42] };
	const clamp = (x) => Math.max(0, Math.min(1, x)), out = (x) => 1 - (1 - x) ** 3, soft = (x) => x * x * (3 - 2 * x);
	window.zHoard = (cv) => {
		const g = cv.getContext("2d"), toy = {}, me = document.createElement("canvas"); me.width = me.height = 84; let P = null, was = null, step = 1, clock = 0, W = 0, dpr = 1, segs = [], marks = [], total = 0, at = 0, last = 0, raf = 0, ready = null;
		for (const k in TOYS) toy[k] = pic(TOYS[k]);
		const heart = pic(HEART), zed = pic(ZZZ);
		const load = () => ready || (ready = Promise.resolve());
		const px = (v) => Math.round(v * dpr) / dpr;
		// the foot of what he holds, above the ground: by its middle, or a tall one by its head
		const holdAt = (my, t) => my - (t.height > 12 ? -2 : -(Math.floor(t.height / 2) - 1)) - t.height, still0 = (n) => zyBody({ ...zyBody.REST, ...AS[n](0, 0), face: 1 }, 0).mouth;
		// him: his middle at x + 24, `left` facing left, what's in his mouth, off the ground. i: which of its pictures, and how far to the next
		const him = (name, i, x, left, held, up) => {
			const c = POSES[name] || 1, p = i / c, to = { ...zyBody.REST, ...AS[name](p, clock) }, F = left ? -1 : 1, cx = x + 24, jump = !was || Math.abs(cx - was) > 40 || step > .5;
			if (!P || jump) P = { ...to, face: F, phase: 0 }; const k = 1 - Math.exp(-step * 15); for (const q in zyBody.REST) if (q !== "phase" && q !== "face") P[q] += (to[q] - P[q]) * k;
			P.face += Math.max(-step * 12, Math.min(step * 12, F - P.face)); if (STEP[name]) P.phase = p * STEP[name]; was = cx;
			const b = zyBody(P, clock * 1000 + 5000), y = FLOOR - px(up || 0); zyPaint(me, b.cells); g.drawImage(me, px(cx) - 42, y - 72);
			if (held) { const t = toy[held]; g.drawImage(t, px(cx + b.mouth[0] + 2 * P.face - t.width / 2), Math.min(FLOOR - t.height, y - Math.round(holdAt(b.mouth[1], t)) - t.height)); }
		};
		const mouth = (name, i, x, left, held) => { const m = still0(name === "prance" ? "stand" : name), t = toy[held]; return [x + 24 + (left ? -1 : 1) * (m[0] + 2), Math.max(0, holdAt(m[1], t))]; };
		const toyAt = (name, i, held, up) => holdAt(still0(name)[1], toy[held]) + up + toy[held].height / 2;
		const put = (t, x, foot) => g.drawImage(t, px(x - t.width / 2), FLOOR - px(foot) - t.height);
		const box = (c, x, y, w, h) => { g.fillStyle = PAL[c]; g.fillRect(px(x), y, w, h); };
		const wheel = (x, turn) => { const y = FLOOR - 6; for (const [c, r] of [["k", 6], ["s", 5], ["a", 2.4]]) { g.fillStyle = PAL[c]; for (let j = -6; j < 6; j++) { const h = Math.sqrt(Math.max(0, r * r - (j + .5) ** 2)); if (h > 0) g.fillRect(px(x) - Math.round(h), y + j, Math.round(h) * 2, 1); } }
			g.fillStyle = PAL.a; for (let k = 0; k < 4; k++) { const a = turn / 6 + k * Math.PI / 2; g.fillRect(px(x) + Math.round(Math.cos(a) * 3.6) - .5, y + Math.round(Math.sin(a) * 3.6) - .5, 1, 1); } };
		const flying = ([k, x, y, a]) => { const t = toy[k]; g.save(); g.translate(px(x), FLOOR - px(y)); g.rotate(a || 0); g.drawImage(t, -t.width / 2, -t.height / 2); g.restore(); };
		// the wagon at x with its first n things, one more on its way, the last one landed settling
		const wagon = (w) => {
			const x = w.x, l = x - WW / 2, top = FLOOR - RIM, d = w.bump ? Math.round(Math.sin(w.bump * Math.PI) * 1.4) : 0;
			g.save(); g.translate(0, d);
			box("k", l, top, WW, RIM - BED + 2); box("D", l + 2, top + 2, WW - 4, RIM - BED - 2);
			for (let i = 0; i < w.n; i++) { const [k, dx, up] = LOAD[i]; put(toy[k], x + dx, up); }
			if (w.fly && !w.over) flying(w.fly);
			// its front, over the bottom ones
			box("k", l - 1, top + 3, WW + 2, 12); box("R", l, top + 4, WW, 10); box("r", l, top + 4, WW, 1); box("D", l, top + 12, WW, 2);
			let tx = Math.round(-23 / 2); g.fillStyle = PAL.w; for (const ch of "BACKUP") { FONT[ch].forEach((r, j) => [...r].forEach((c, i) => { if (c === "w") g.fillRect(px(x) + tx + i, top + 6 + j, 1, 1); })); tx += 4; }
			g.restore();
			wheel(x - WW / 2 + 11, w.roll || 0); wheel(x + WW / 2 - 11, w.roll || 0);
			// its handle: on the ground, or to him
			const hx = x + WW / 2, hy = FLOOR - 9, [ex, ey] = w.to || [hx + 20, FLOOR - 1], n = Math.max(1, Math.round(ex - hx));
			for (let i = 0; i <= n; i++) { const y = Math.round(hy + (ey - hy) * (i / n)); box("k", hx + i, y - 1, 1, 3); } for (let i = 0; i <= n; i++) { const y = Math.round(hy + (ey - hy) * (i / n)); box("a", hx + i, y, 1, 1); }
		};
		const rise = (t, x, y, p, q = 1) => { g.save(); g.globalAlpha = Math.min(1, p * 6, (1 - p) * 3) * q; g.drawImage(t, px(x + Math.sin(p * 7) * 2), px(y - p * 16)); g.restore(); };
		// ---- the round, for a lane this wide
		function build() {
			const X = Math.round(W / 2), L = X - WW / 2 - 50, R = X + WW / 2 + 2 + 18, offL = -76, offR = W + 28; segs = [];
			const still = (n) => () => ({ x: X, n }), add = (d, w, a) => segs.push({ d, w, a });
			// from a to b on foot: his picture by the ground gone by, so his paws stay where they are put
			const go = (n, gait, a, b, held) => { const [name, per, v] = GAIT[gait], D = Math.abs(b - a), left = b < a, c = POSES[name];
				add(D / v, still(n), (p) => { const x = a + (b - a) * p; him(name, Math.abs(x - a) / per * c, x, left, held); }); };
			// in hops, each a spring and a landing
			const hop = (n, a, b, held) => { const left = b < a, k = Math.max(2, Math.round(Math.abs(b - a) / 34)); add(k * .5, still(n), (p) => { const q = p * k, i = Math.min(k - 1, Math.floor(q)), f = q - i, air = clamp((f - .16) / .68), x = a + (b - a) * (i + air) / k;
				him(air > 0 && air < 1 ? "air" : "crouch", air, x, left, held, held ? 11 * 4 * air * (1 - air) : 7 * 4 * air * (1 - air)); }); };
			const stay = (n, d, name, fps, x, left, more) => add(d, still(n), (p, u) => { him(name, u * fps, x, left); if (more) more(p, u); });
			const gap = (n, d) => add(d, still(n), () => {});
			// a toy through the air from (x0, y0) to its place, both its middle's
			const toss = (k, x0, y0, x1, y1, over, spin) => (q) => { const top = Math.max(y0, y1) + over, c = 2 * top - (y0 + y1) / 2; return [k, x0 + (x1 - x0) * q, (1 - q) * (1 - q) * y0 + 2 * q * (1 - q) * c + q * q * y1, Math.sin(q * Math.PI) * spin]; };
			let side = 1;	// the side he is off on: 1 right, -1 left
			LOAD.forEach(([k, dx, foot, how, then, leave, way], i) => { marks[i] = segs.reduce((t, s) => t + s.d, 0);
				const left = side > 0, from = left ? offR : offL, stop = left ? R : L, dir = left ? -1 : 1, t = toy[k], ty = foot + t.height / 2, sx = X + dx;
				if (how === "super") {
					// Super Zyper: across from where he flew off, high, and lets it go over the wagon
					const v = 210, up = 34, x0 = dir > 0 ? -150 : W + 100, x1 = dir > 0 ? W + 40 : -90, D = Math.abs(x1 - x0), nx = left ? 48 - 45 : 45, fall = .5, lead = v * .5 * fall;
					const pr = clamp((sx - dir * lead - nx - x0) / (x1 - x0)), T = D / v, y0 = up + 14, xr = x0 + (x1 - x0) * pr + nx;
					const at1 = (p) => x0 + (x1 - x0) * p, wob = (u) => up + Math.sin(u * 5) * 1.5, fr = (u) => Math.floor(u * 12) % 6;
					add(T * pr, still(i), (p, u) => him("fly", fr(u), at1(p * pr), left, k, wob(u)));
					const rest = T * (1 - pr), hy = toyAt("fly", 0, k, wob(T * pr));
					add(rest, (p) => { const q = p * rest / fall; return q < 1 ? { x: X, n: i, over: q < .7, fly: [k, xr + (sx - xr) * q * (2 - q), hy + (ty - hy) * q * q, dir * .35 * Math.sin(q * Math.PI)] } : { x: X, n: i + 1, bump: clamp((q - 1) * fall / .34) }; },
						(p, u) => him("fly", fr(u + T * pr), at1(pr + (1 - pr) * p), left, null, wob(u + T * pr)));
					side = dir; gap(i + 1, 1.6); return;
				}
				if (how === "ball") {
					// it comes bouncing in with him after it, and its last bounce is into the wagon
					const end = stop - dir * 16, T1 = Math.abs(end - from) / 118, b0 = from + dir * 54, bn = Math.max(2, Math.round(T1 / .55));
					add(T1, (p) => { const q = p * bn, j = Math.min(bn - 1, Math.floor(q)), f = q - j, lastB = j === bn - 1, g0 = t.height / 2, bx = b0 + (sx - b0) * p; return { x: X, n: i, fly: [k, bx, (lastB ? g0 + (ty - g0) * f : g0) + (lastB ? 34 : 22) * 4 * f * (1 - f), bx / 7] }; },
						(p) => { const x = from + (end - from) * p; him("run", Math.abs(x - from) / 26.1 * 8, x, left); });
					add(.42, (p) => ({ x: X, n: i + 1, bump: p }), (p) => him("pose-skid", p * 4, stop - dir * 16 * (1 - out(p)), left));
				} else {
					const pre = how === "run" ? 16 : 0;
					if (how === "hop") hop(i, from, stop, k); else go(i, how === "run" ? "carry" : how === "sniff" ? "walk" : how, from, stop - dir * pre, k);
					if (pre) add(.34, still(i), (p) => him("stand", 0, stop - dir * pre * (1 - out(p)), left, k));
					add(how === "drag" ? .8 : .3, still(i), () => him("stand", 0, stop, left, k));
					// a hop, and in it goes
					const [mx, my] = mouth("prance", 0, stop, left, k), f = toss(k, mx, my + t.height / 2, sx, ty, 9, how === "drag" ? 0 : dir * .5);
					add(.62, (p) => ({ x: X, n: i, fly: f(clamp((p - .12) / .88)) }), (p) => { const q = clamp((p - .12) / .7); him(q > 0 && q < 1 ? "air" : "crouch", q, stop, left, null, 44 * q * (1 - q)); });
					add(.34, (p) => ({ x: X, n: i + 1, bump: p }), () => him("wag", 0, stop, left));
				}
				const hx = left ? stop + 2 : stop + 39, n = i + 1;
				if (then === "love") stay(n, 1.9, "pose-thrill", 10, stop, left, (p) => rise(heart, hx, FLOOR - 44, p));
				else if (then === "proud") return;
				else stay(n, { kick: 1.2, bow: 1.3, shake: .8 }[then] || 1, { thrill: "pose-thrill" }[then] || then, { kick: 9, shake: 12, look: 6 }[then] || 10, stop, left);
				const to = way === "past" ? -side : side, end = to > 0 ? offR : offL, lf = to < 0;
				if (leave === "super") {
					// his cape out, a crouch, and he's gone
					stay(n, .3, "wag", 10, stop, lf); add(.8, still(n), (p) => him("pose-caping", p * 6, stop, lf));
					add(.5, still(n), () => him("pose-takeoff", 0, stop, lf)); add(.3, still(n), (p) => him("pose-takeoff", 1 + p * 3, stop + to * 26 * p * p, lf, null, 34 * soft(p)));
					const e = to > 0 ? W + 40 : -90, s0 = stop + to * 26, d = Math.abs(e - s0) / 330; add(d, still(n), (p, u) => him("fly", u * 14, s0 + (e - s0) * p, lf, null, 34));
				} else if (leave === "hop") hop(n, stop, end); else go(n, leave, stop, end);
				side = to; gap(n, [.7, 1.2, .9, 1.5][i % 4]);
			});
			const N = LOAD.length, nap = side > 0 ? R + 4 : L, lf = side > 0;
			// all of it there: proud, a yawn, a nap beside it
			stay(N, 1.8, "pose-proud", 8, nap, lf); add(1.1, still(N), (p) => him("yawn", p * 6, nap, lf));
			add(8.4, still(N), (p, u) => { him("sleep", 0, nap, lf); for (let k = 0; k < 6; k++) { const q = (u - .8 - k * 1.25) / 1.9; if (q > 0 && q < 1) rise(zed, lf ? nap + 4 - q * 5 : nap + 40 + q * 5, FLOOR - 24, q, .8); } });
			add(1.1, still(N), (p) => him("yawn", p * 6, nap, lf)); stay(N, .7, "shake", 12, nap, lf);
			// round to the front, and away with it
			const hitch = X + WW / 2 + 10, neck = (x) => [x + 27, FLOOR - 19];
			if (nap !== hitch) go(N, "walk", nap, hitch); stay(N, .5, "look", 8, hitch, false);
			const pull = (n, a, b, v, startSoft, endSoft) => { const D = b - a, d = D / v; add(d, (p) => { const q = startSoft ? p < .12 ? p * p / .24 / .94 : (p - .06) / .94 : endSoft ? p > .88 ? 1 - (1 - p) ** 2 / .24 / .94 : p / .94 : p, x = a + D * q; return { x, n, roll: x, to: neck(x + hitch - X) }; }, (p, u, w) => { const x = w.x + hitch - X; him("prance", Math.abs(x), x, false); }); };
			add(.45, (p) => { const a = [X + WW / 2 + 20, FLOOR - 1], b = neck(hitch), q = soft(p); return { x: X, n: N, to: [a[0] + (b[0] - a[0]) * q, a[1] + (b[1] - a[1]) * q], roll: X }; }, () => him("look", 0, hitch, false));
			pull(N, X, W + WW / 2 + 6, 40, true);
			add(2, () => ({ x: W + 200, n: 0 }), () => {});
			// back with it empty
			pull(0, -WW / 2 - 80, X, 52, false, true);
			add(.45, (p) => { const a = [X + WW / 2 + 20, FLOOR - 1], b = neck(hitch), q = 1 - soft(p); return { x: X, n: 0, to: [a[0] + (b[0] - a[0]) * q, a[1] + (b[1] - a[1]) * q], roll: X }; }, () => him("look", 0, hitch, false));
			stay(0, 1, "wag", 10, hitch, false); go(0, "run", hitch, offR); gap(0, .8);
			total = segs.reduce((t, s) => t + s.d, 0);
		}
		const size = () => { const w = Math.round(cv.clientWidth), r = Math.min(3, devicePixelRatio || 1); if (!w || w === W && r === dpr) return; const f = total ? at / total : 0; W = w; dpr = r; cv.width = Math.round(W * r); cv.height = Math.round(H * r); build(); at = f * total; };
		function draw() {
			let t = at % total, s = segs[0]; for (s of segs) { if (t < s.d) break; t -= s.d; }
			g.setTransform(dpr, 0, 0, dpr, 0, 0); g.imageSmoothingEnabled = false; g.clearRect(0, 0, W, H);
			const p = clamp(t / s.d), w = s.w(p); wagon({ roll: X0(), ...w }); s.a(p, t, w); if (w.over) flying(w.fly);
		}
		const X0 = () => Math.round(W / 2);
		const tick = (now) => { raf = requestAnimationFrame(tick); step = Math.min(.1, (now - last) / 1000); at = (at + step) % total; clock += step; last = now; size(); draw(); };
		const quiet = matchMedia("(prefers-reduced-motion: reduce)");
		return {
			start() { if (raf) return; raf = -1; load().then(() => { if (raf !== -1) return; size(); if (!total) { raf = 0; return; } last = performance.now(); if (quiet.matches) { at = total * .6; draw(); raf = 0; return; } raf = requestAnimationFrame(tick); }); },
			restart() { at = 0; was = null; },
			stop() { cancelAnimationFrame(raf); raf = 0; },
			seek(f) { return load().then(() => { size(); at = f * total; step = 1; was = null; clock = at; draw(); return total; }); },
			turn(d) { size(); step = d; at = (at + d) % total; clock += d; draw(); return [at, was, P]; },
			get at() { return at; }, get total() { return total; }, get marks() { return marks; }, H,
		};
	};
})();
