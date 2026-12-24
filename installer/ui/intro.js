// The opening scene, the OS's start made bigger (design/tools/genboot.py's story: Zyper asleep, his name writing itself
// wakes him, he hops and pants). It's night over the hills, the whole window; the sun comes up behind him as he wakes, and
// all of it shrinks to a white circle with his face in it. Every handheld ZyperOS runs on circles him, the Handheld page's own
// pictures, then each flies to its place there as he and his name fly to the header and the circle becomes the 1 of the page's first step. One clock, `t` in seconds, draws it
// all, on a canvas over the page. The first script in the page, so it's there before anything else is; the page's parts are
// looked up once they're needed. A click or a key goes on to the page. Its drawings: zyper/intro-data.js.
(() => {
	// (the installer's own test pages, ?fast, start without it; ?fast&intro has it)
	if (/[?&]fast\b/.test(location.search) && !/[?&]intro\b/.test(location.search)) return;
	const D = ZYPER_INTRO, LIGHT = matchMedia("(prefers-color-scheme: light)").matches, STILL = matchMedia("(prefers-reduced-motion: reduce)").matches;
	// the page's own ground, and what's written on it: his name goes from the scene's colors to the header's as the sky shrinks off it
	const GROUND = getComputedStyle(document.documentElement).getPropertyValue("--ground").trim(), CREAM = "#e4e2d8", Z_LIME = "#bef23c", INK = LIGHT ? "#525658" : CREAM, Z_INK = LIGHT ? "#476b00" : Z_LIME;
	const CONF = ["#f29a62", "#de929e", "#7fb0e8", "#e4e2d8", "#f3c84b"];
	// the sunrise fades to white as it shrinks to his circle; only then does he hop, and all that follows
	const T = { word: .8, wake: 1.75, dawn: 1.35, shrink: 2.8, white: 3.65, hop: 3.8, land: 4.35, burst: 4.3, wink: 5.4, out: 6.5, home: 7.25, one: 7.3, end: 8.7, fly: .8 };
	const cl = (v) => Math.max(0, Math.min(1, v)), sp = (t, a, b) => cl((t - a) / (b - a)), sm = (v) => v * v * (3 - 2 * v), eo = (v) => 1 - (1 - v) ** 4, ei = (v) => v ** 3, mix = (a, b, v) => a + (b - a) * v;
	// (the installer's own spring, REF_SPRING's shape, over `d` seconds)
	const spring = (t, d = .8) => { if (t <= 0) return 0; const z = .55, w = 8.5, q = w * Math.sqrt(1 - z * z), u = t / d; return 1 - Math.exp(-z * w * u) * (Math.cos(q * u) + z * w / q * Math.sin(q * u)); };
	const rnd = (n) => { const v = Math.sin(n * 127.1 + 3.7) * 43758.5453; return v - Math.floor(v); };
	const sprite = {}; for (const k in D.poses) { const [x, y, rows] = D.poses[k], c = document.createElement("canvas"); c.width = rows[0].length; c.height = rows.length; const g = c.getContext("2d"); rows.forEach((r, j) => [...r].forEach((ch, i) => { if (ch !== ".") { g.fillStyle = D.rgb[+ch]; g.fillRect(i, j, 1, 1); } })); const b = document.createElement("canvas"), n = 12; b.width = c.width * n; b.height = c.height * n; const q = b.getContext("2d"); q.imageSmoothingEnabled = false; q.drawImage(c, 0, 0, b.width, b.height); sprite[k] = { c, b, x, y }; } // (b: the same pixels, large, for when he grows or shrinks)
	const word = D.word.map((l) => l.map((d) => { const e = document.createElementNS("http://www.w3.org/2000/svg", "path"); e.setAttribute("d", d); return { p: new Path2D(d), n: e.getTotalLength() }; })), WX = 91.7, WY = 20;
	const zed = ["1111", "..1.", ".1..", "1111"];

	const pose = (t) => {
		if (t < T.wake - .35) return Math.sin(t * 4.2) > .55 ? "sleep2" : "sleep";
		if (t < T.wake) return Math.floor((t - T.wake + .35) / .09) % 2 ? "sleep" : "twitch";
		if (t < T.hop - .1) return t < T.wake + .12 ? "awake" : t < T.wake + .2 ? "sleep" : t > T.wake + .75 && t < T.wake + .85 ? "sleep" : "peek";
		if (t < T.hop) return "sleep2";
		if (t < T.land) { const u = sp(t, T.hop, T.land); return u < .25 ? "up1" : u < .5 ? "up2" : u < .72 ? "top" : "down"; }
		if (t < T.land + .1) return "land";
		if (t > T.wink && t < T.wink + .4) return "wink";
		if (t > T.land + .6 && t < T.land + .95) return Math.floor(t * 6) % 2 ? "left" : "leftp";
		if (t > T.land + .55 && t < T.land + 1) return "mid";
		return Math.floor(t * 6) % 2 ? "pant" : "rest";
	};
	// his circle, in the middle of the window
	const geo = (W, H) => ({ R: Math.min(W * .19, H * .138), cx: W / 2, cy: H / 2 });
	const rgb = (h) => [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16)), u32 = (c) => (255 << 24 | c[2] << 16 | c[1] << 8 | c[0]) >>> 0, mc = (a, b, v) => a.map((x, i) => Math.round(mix(x, b[i], v)));
	const NIGHT = ["#0b1029", "#0e1433", "#131a3f", "#18204a", "#1e2756", "#252f62", "#2c376d", "#343f78", "#3d4882"].map(rgb);
	const FIRST = ["#141640", "#1f1b4d", "#35235f", "#55306f", "#7c3f7c", "#a55081", "#cc6680", "#e5807a", "#f39b74"].map(rgb);
	const DAWN = ["#3f3a86", "#5f4493", "#8a4f98", "#b95c93", "#e06d84", "#f58672", "#fba262", "#ffc067", "#ffdc86"].map(rgb), N = NIGHT.length;
	const HILL = [["#1c2450", "#c4597f", "#ffb48a"], ["#151b3f", "#83406f", "#e87f86"], ["#0e1330", "#472754", "#8f4a74"]].map((h) => h.map(rgb));
	const B4 = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5].map((v) => (v + .5) / 16 - .5);
	const CLOUD = [["....####......", "..########.##.", ".#############", "##############"], ["...###....", ".#######..", "##########"], [".....#####.......", "..#########.###..", ".################", "#################"]];
	const MOON = ["..####..", ".####...", "####....", "####....", "####....", "####....", ".####...", "..####.."];
	const buf = document.createElement("canvas"), bg = buf.getContext("2d"); let im = null, PIX = null;
	function sky(g, o) {
		const { px, t, sh } = o, rc = o.r / px, i0 = Math.max(-Math.ceil(rc), Math.floor(-o.x / px)), i1 = Math.min(Math.ceil(rc), Math.ceil((o.W - o.x) / px)), j0 = Math.max(-Math.ceil(rc), Math.floor(-o.y / px)), j1 = Math.min(Math.ceil(rc), Math.ceil((o.H - o.y) / px)), w = i1 - i0, h = j1 - j0; if (w < 1 || h < 1) return;
		if (!im || im.width !== w || im.height !== h) { buf.width = w; buf.height = h; im = bg.createImageData(w, h); PIX = new Uint32Array(im.data.buffer); }
		const day = (a, b) => sm(cl((t - o.dawn - a) / (b - a))), up = day(.1, 1.5), pal = NIGHT.map((c, i) => { const v = day((N - 1 - i) * .07, .75 + (N - 1 - i) * .09); return u32(v < .5 ? mc(c, FIRST[i], v * 2) : mc(FIRST[i], DAWN[i], v * 2 - 1)); });
		const set = (i, j, c) => { i = Math.round(i) - i0; j = Math.round(j) - j0; if (i >= 0 && j >= 0 && i < w && j < h && PIX[j * w + i]) PIX[j * w + i] = c; };
		const top = mix(-.5, -1, sh), hz = mix(.2, .42, sh), sx = 0, sy = mix(.46, mix(-.03, -.1, sh), up) * rc, sr = mix(.2, .5, sh) * rc, ray = sr * mix(2.9, 2.2, sh), turn = t * .22, GOLD = u32(rgb("#ffe9a8")), RIM = u32(rgb("#ffd06e"));
		// the sky: bands of color, dithered into each other; the sun's glow and its turning rays lift them toward the light
		for (let j = 0; j < h; j++) {
			const y = j + j0 + .5, p = (y / rc - top) / (hz - top) * (N - 1);
			for (let i = 0; i < w; i++) {
				const x = i + i0 + .5, k = j * w + i; if (x * x + y * y > rc * rc) { PIX[k] = 0; continue; }
				const dx = x - sx, dy = y - sy, d = Math.sqrt(dx * dx + dy * dy), b = B4[((j + j0) & 3) * 4 + ((i + i0) & 3)];
				if (up > 0 && d < sr) { PIX[k] = d > sr - 1.6 ? RIM : GOLD; continue; }
				let q = p; if (up > 0 && d < ray * 1.6) { const f = 1 - (d - sr) / (ray * 1.6 - sr), a = (Math.atan2(dy, dx) + turn) / 6.2832 * 14; q += up * f * 2.6 + (a - Math.floor(a) < .5 ? up * f * 1.7 : 0); }
				PIX[k] = pal[Math.max(0, Math.min(N - 1, Math.round(q + b)))];
			}
		}
		// stars, going out as it gets light; one shoots across
		const dark = 1 - day(0, .9); if (dark > .02) for (let n = 0; n < 90; n++) { if (rnd(n + 300) > dark) continue; const x = (rnd(n) * 2 - 1) * rc * mix(.7, 1, sh), y = mix(top, hz - .08, rnd(n + 50)) * rc, on = Math.sin(t * (2 + rnd(n) * 3) + n) > -.35, c = u32(mc(NIGHT[3], rgb(n % 7 ? "#e4e2d8" : "#ffd98a"), on ? 1 : .35)); set(x, y, c); if (n % 11 === 0 && on) { set(x - 1, y, c); set(x + 1, y, c); set(x, y - 1, c); set(x, y + 1, c); } }
		const st = (t - .35) / .55; if (st > 0 && st < 1) for (let n = 0; n < 9; n++) set((-.42 + st * .5) * rc - n, (-.4 + st * .16) * rc - Math.round(n * .32), u32(mc(rgb("#e4e2d8"), NIGHT[3], n / 9)));
		const mu = day(0, 1.1); if (mu < 1) MOON.forEach((l, b) => [...l].forEach((ch, a) => { if (ch === "#") set(rc * .34 + a, (-.33 + mu * .75) * rc + b, u32(mc(rgb("#f5efcf"), rgb("#e06d84"), mu))); }));
		// clouds, lit from below as the sun comes up
		[[-.5, -.27, 0, 1], [.42, -.14, 1, -1], [-.3, -.4, 1, .7], [.24, -.36, 2, .6], [-.62, -.05, 2, .8], [.66, -.3, 0, .9]].forEach(([x, y, n, v], q) => { const s = CLOUD[n], L = day(.35 + q * .05, 1.2 + q * .05), X = (x * mix(1, 1.25, sh) + v * t * .012) * rc, Y = y * mix(1, 1.7, sh) * rc; s.forEach((l, b) => [...l].forEach((ch, a) => { if (ch === "#") set(X + a, Y + b, u32(b === s.length - 1 ? mc(rgb("#2a3365"), rgb("#ffb877"), L) : b === s.length - 2 ? mc(rgb("#333d72"), rgb("#ff9c8a"), L) : mc(rgb("#3d4880"), rgb("#ffd9c4"), L))); })); });
		// birds, once it's light
		const fly = t - o.dawn - .75; if (fly > 0 && sh < 1) for (let n = 0; n < 5; n++) { const x = (-.27 - fly * .3 + Math.abs(n - 2) * .035) * rc, y = (-.2 - fly * .04 + (n - 2) * .035) * rc, f = Math.sin(t * 13 + n) > 0 ? -1 : 1, c = u32(rgb("#3a2450")); set(x, y, c); set(x - 1, y + f, c); set(x + 1, y + f, c); set(x - 2, y + f, c); set(x + 2, y + f, c); }
		// hills, their tops catching the light
		const H3 = [(u) => hz - .02 + .035 * Math.sin(u * 7 + 1) + .02 * Math.sin(u * 17), (u) => hz + .055 + .04 * Math.sin(u * 5.2 + 3.4), (u) => Math.min(o.chin / o.r - .012, hz + .1) + mix(.9, .3, sh) * u * u + .008 * Math.sin(u * 21)];
		H3.forEach((f, n) => { const v = day(.25 + n * .15, 1.3 + n * .12), body = u32(mc(HILL[n][0], HILL[n][1], v)), rim = u32(mc(HILL[n][0], HILL[n][2], v)); for (let i = 0; i < w; i++) { const y0 = Math.round(f((i + i0 + .5) / rc) * rc); for (let j = Math.max(0, y0 - j0); j < h; j++) { const k = j * w + i; if (PIX[k]) PIX[k] = j + j0 === y0 ? rim : body; } } });
		// the edge (o.edge): "collar", Zyper's collar with its tag; "sun", flames licking round it; "ring", plain with a glint going round; "none", the sky cut to a circle
		// the middle opening, for the page behind
		const hr = o.hole / px; if (hr > 0) for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) if (Math.hypot(i + i0 + .5, j + j0 + .5) < hr) PIX[j * w + i] = 0;
		if (o.white > 0) { const v = o.white, m = (c) => Math.round(c + (255 - c) * v); for (let k = 0; k < PIX.length; k++) { const c = PIX[k]; if (c) PIX[k] = v >= 1 ? 0xffffffff : (255 << 24 | m(c >> 16 & 255) << 16 | m(c >> 8 & 255) << 8 | m(c & 255)) >>> 0; } }
		bg.putImageData(im, 0, 0); g.imageSmoothingEnabled = false; g.drawImage(buf, 0, 0, w, h, Math.round(o.x + i0 * px), Math.round(o.y + j0 * px), w * px, h * px);
	}
	// a ring of the same pixels
	function ring(g, x, y, r, n, px, c) { g.fillStyle = c; for (let b = 0; b < n; b++) { const q = Math.round(r / px) - b, k = Math.max(8, Math.round(q * 6.4)); let last = ""; for (let i = 0; i < k; i++) { const a = i / k * 6.2832, X = Math.round(Math.cos(a) * q), Y = Math.round(Math.sin(a) * q), id = X + "," + Y; if (id !== last) g.fillRect(Math.round(x) + X * px, Math.round(y) + Y * px, px, px); last = id; } } }
	function draw(g, W, H, t, target, page) {
		const hero = page && page.hero, one = page && page.one, go = one ? sm(sp(t, T.out + .05, T.one)) : 0;
		const { R, cx, cy } = geo(W, H), PXL = Math.max(2, Math.round(1.32 * R / D.h)), k = 2.9 * R / 97, by = cy + 1.64 * R;
		const out = eo(sp(t, T.out, T.home)), fly = sm(sp(t, T.out, T.home - .06)), home = target && { s: target.width / 145, x: target.left, y: target.top };
		g.clearRect(0, 0, W, H); g.save();
		// the ground goes once the page takes over: it's the page's own color, and all on the page is still hidden
		if (t < T.out) { g.fillStyle = GROUND; g.fillRect(0, 0, W, H); }
		// stars across the whole window: they drift, twinkle, and rush outward as he lands and again at the end
		const rush = spring(t - T.land, 1.2) * .22 + ei(sp(t, T.out, T.end)) * 2.2;
		for (let i = 0; i < 70; i++) {
			const a = rnd(i) * 6.283 + t * .03, r0 = Math.sqrt(.06 + rnd(i + 90) * .94) * Math.hypot(W, H) * .56, r = r0 * (1 + rush), s = 2 + Math.floor(rnd(i + 40) * 2);
			g.globalAlpha = eo(sp(t, .05 + rnd(i + 7) * .5, .6 + rnd(i + 7) * .5)) * (.16 + .5 * Math.max(0, Math.sin(t * (2 + rnd(i) * 3) + i))) * (1 - out);
			g.fillStyle = i % 9 ? INK : "#7fb0e8"; const x = Math.round(cx + Math.cos(a) * r), y = Math.round(H / 2 + Math.sin(a) * r); g.fillRect(x, y, s, s); if (i % 5 === 0) { g.fillRect(x - s, y, s * 3, s); g.fillRect(x, y - s, s, s * 3); }
		}
		g.globalAlpha = 1;
		// rings going out from the badge as he lands
		for (let i = 0; i < 3; i++) { const u = sp(t, T.land + i * .13, T.land + .9 + i * .13); if (u > 0 && u < 1) { g.globalAlpha = (1 - u) * .8; ring(g, cx, cy, R * (1 + eo(u) * (1.5 + i * .3)), u < .5 ? 2 : 1, PXL, ["#f58672", "#de929e", "#7fb0e8"][i]); } }
		g.globalAlpha = 1;
		// every handheld the page lists: out from behind the badge, round the window, then (over the badge, below) each to its place
		const pads = page ? page.pads : [], pad = (p, i) => {
			const st = T.burst + i * .045, e = spring(t - st, .95); if (t < st || t >= p.land) return;
			const a = 1.571 + (i + .5) / pads.length * 6.283 - 1.5 * (1 - eo(sp(t, st, st + 1.3))) + (Math.min(t, p.at) - T.out) * .24;
			let x = cx + Math.cos(a) * W * .41 * e, y = mix(cy, H / 2, Math.min(1, e)) + Math.sin(a) * H * .43 * e + Math.sin(t * 3 + i * 1.7) * 6 * e, s = R * .9 / p.w * Math.max(.15, Math.min(1.12, e)), r = Math.sin(t * 2.4 + i * 2) * .1 + (1 - Math.min(1, e)) * 3;
			if (t < st + .5) { for (let j = 1; j < 5; j++) { const b = 1 - j * .13; g.globalAlpha = (1 - sp(t, st, st + .5)) * .5; g.fillStyle = CONF[i % 5]; g.fillRect(cx + (x - cx) * b - 3, cy + (y - cy) * b - 3, 6, 6); } g.globalAlpha = 1; }
			const f = sp(t, p.at, p.land), v = sm(f); if (f > 0) { x = mix(x, p.x, v); y = mix(y, p.y, f * f * (2 - f)) - Math.sin(f * Math.PI) * R * .35; s = mix(s, 1, v); r = r * (1 - v) + (i % 2 ? 6.283 : -6.283) * v; }
			g.save(); g.translate(x, y); g.rotate(r); g.scale(s, s); g.imageSmoothingQuality = "high"; g.drawImage(p.img, -p.iw / 2, -p.ih / 2, p.iw, p.ih); g.restore();
		};
		pads.forEach((p, i) => { if (t < p.at) pad(p, i); });
		// confetti, as he lands
		for (let i = 0; i < 46; i++) { const u = t - T.land - rnd(i) * .08; if (u <= 0 || u > 1.5) continue; const a = rnd(i + 11) * 6.283, v = R * (2.2 + rnd(i + 23) * 3), x = cx + Math.cos(a) * v * (1 - Math.exp(-2.6 * u)) / 1.6, y = cy + Math.sin(a) * v * (1 - Math.exp(-2.6 * u)) / 1.6 + u * u * R * 1.1; g.globalAlpha = 1 - sp(u, .8, 1.5); g.fillStyle = CONF[i % 5]; g.save(); g.translate(x, y); g.rotate(Math.round(u * 8 + i) * .785); g.fillRect(-4, -3, 8, 6); g.restore(); } g.globalAlpha = 1;
		// the badge
		const hit = t - T.land, wob = hit > 0 ? -.13 * Math.exp(-5 * hit) * Math.cos(hit * 17) : 0, wide = Math.hypot(W / 2, Math.max(cy, H - cy)) + PXL * 8, sh = sp(t, T.shrink, T.white), white = sm(sp(t, T.shrink + .05, T.white));
		const r = mix(wide, R * 1.14, sm(sh) ** .8) * (1 + wob) * mix(1, one ? one.r / (R * 1.14) : 1, go), open = one ? eo(sp(t, T.one, T.one + .28)) : sm(sp(t, T.out, T.home)), zoom = r / (R * 1.14), spx = t > T.out ? PXL * zoom : PXL;
		const tone = LIGHT ? [[CREAM, INK], [Z_LIME, Z_INK]].map(([a, b]) => { const v = sm(sh), A = rgb(a), B = rgb(b); return `rgb(${A.map((x, i) => Math.round(mix(x, B[i], v)))})`; }) : [CREAM, Z_LIME];
		if (one && t > T.out) { g.save(); g.translate((one.x - cx) * go, (one.y - cy) * go + Math.sin(go * Math.PI) * R * .5); }
		if (r > 1 && open < 1) { g.globalAlpha = eo(sp(t, 0, .4)); sky(g, { x: cx, y: cy, r, px: spx, t, dawn: T.dawn, sh: sm(sh), white, hole: r * open, chin: (D.h / 2 + 1) * spx, W: t > T.out ? 1e4 : W, H: t > T.out ? 1e4 : H }); g.globalAlpha = 1; }
		if (one && t > T.out) g.restore();
		if (one) { for (let i = 0; i < 2; i++) { const u = sp(t, T.one + i * .12, T.one + .6 + i * .12); if (u > 0 && u < 1) { g.globalAlpha = (1 - u) * .9; ring(g, one.x, one.y, one.r * (1 + eo(u) * 1.8), 1, 2, i ? "#de929e" : "#f58672"); } } for (let j = 0; j < 12; j++) { const u = sp(t, T.one, T.one + .55), a = j / 12 * 6.283; if (u > 0 && u < 1) { g.globalAlpha = 1 - u; g.fillStyle = CONF[j % 5]; g.fillRect(one.x + Math.cos(a) * one.r * (1 + 2.2 * eo(u)) - 2, one.y + Math.sin(a) * one.r * (1 + 2.2 * eo(u)) - 2, 4, 4); } } g.globalAlpha = 1; }
		if (hero && t > T.out) { for (let i = 0; i < 2; i++) { const u = sp(t, T.home + .1 + i * .14, T.home + .85 + i * .14); if (u > 0 && u < 1) { g.globalAlpha = (1 - u) * .8; ring(g, hero.x, hero.y, R * (.7 + eo(u) * 1.1), u < .5 ? 2 : 1, PXL, i ? "#de929e" : "#f58672"); } } g.globalAlpha = 1; }
		// a puff of pixels where each small handheld lands
		for (const [i, p] of pads.entries()) for (let j = 0; j < 8; j++) { const u = sp(t, p.land, p.land + .5); if (u <= 0 || u >= 1) continue; const a = 3.1416 + j / 7 * 3.1416; g.globalAlpha = 1 - u; g.fillStyle = CONF[(i + j) % 5]; g.fillRect(p.x + Math.cos(a) * p.w * .62 * eo(u) - 3, p.b + Math.sin(a) * 16 * eo(u) - 3, 5, 5); } g.globalAlpha = 1;
		pads.forEach((p, i) => { if (t >= p.at) pad(p, i); });
		// his name, a pen stroke a letter, each hopping as he lands
		const ws = home ? mix(k, home.s, fly) : k, wx = home ? mix(cx - WX * k, home.x, fly) : cx - WX * k, wy = home ? mix(by - WY * k, home.y, fly) : by - WY * k;
		const gone = home ? 1 - sp(t, T.home, T.home + .08) : 1 - out; g.globalAlpha = gone; g.lineCap = g.lineJoin = "round"; g.lineWidth = 3.03;
		const name = (inks) => word.forEach((l, i) => {
			let left = sm(sp(t, T.word + i * .12, T.word + .36 + i * .12)) * l.reduce((n, x) => n + x.n, 0); if (left <= 0) return; const u = t - T.land - i * .055, j = u > 0 && u < .42 ? Math.sin(u / .42 * 3.1416) * -5 : 0;
			g.save(); g.translate(wx, wy + j * ws); g.scale(ws, ws); g.strokeStyle = inks[i ? 0 : 1]; for (const x of l) { if (left <= 0) break; g.setLineDash(left >= x.n ? [] : [left, 999]); g.stroke(x.p); left -= x.n; } g.restore();
		}); name(tone);
		// (the letters over the circle go dark as it goes white: cream on white cannot be read)
		if (white > 0 && open < 1) { const to = (a, b) => `rgb(${mc(rgb(a), rgb(b), sm(sp(white, .4, .56)))})`; g.save(); g.beginPath(); g.arc(cx + (one ? (one.x - cx) * go : 0), cy + (one ? (one.y - cy) * go + Math.sin(go * Math.PI) * R * .5 : 0), r, 0, 7); g.clip(); name([to(CREAM, "#33383a"), to(Z_LIME, "#476b00")]); g.restore(); }
		g.setLineDash([]);
		// Zyper
		g.globalAlpha = gone * eo(sp(t, .12, .3)); const cell0 = PXL, hop = sp(t, T.hop, T.land), jump = Math.sin(hop * Math.PI) * R * .95, crouch = sp(t, T.hop - .1, T.hop) * (1 - sp(t, T.hop, T.hop + .05)) * R * .06;
		const q = sprite[pose(t)], grow = sp(t, .1, 1.05), born = grow ** 3 * (grow * (6 * grow - 15) + 10), cs = home ? mix(cell0 * born, home.s * 36.2 / 36, fly) : cell0 * born, nx = cx + (D.cx - D.mx) * cell0 * born, ny = cy + (D.cy - D.my) * cell0 * born, hx = home ? mix(nx, home.x + 18.2 * home.s, fly) : nx, hy = (home ? mix(ny, home.y + 20 * home.s, fly) : ny) - jump + crouch - Math.sin(fly * Math.PI) * R * .3;
		// (in the badge he's centered by his whole face, D.mx and D.my: D.cx, where the OS centers him, is his box's middle, which one ear stretches to the right)
		// (growing or flying, he's drawn from his large picture at the exact place and size, so every frame moves a little; whole pixels again once he's still)
		if (born < 1 || fly > 0) { const X = cx + (D.cx - D.mx) * cell0 + (q.x - D.cx) * cell0, Y = cy + (D.cy - D.my) * cell0 + (q.y - D.cy) * cell0, on = fly > 0 ? 1 - fly : born; g.imageSmoothingEnabled = true; g.imageSmoothingQuality = "high"; if (cs > 0) g.drawImage(q.b, hx + (q.x - D.cx) * cs + (Math.round(X) - X) * on, hy + (q.y - D.cy) * cs + (Math.round(Y) - Y) * on, q.c.width * cs, q.c.height * cs); }
		else { g.imageSmoothingEnabled = fly > 0 && cs < 2; g.drawImage(q.c, Math.round(hx + (q.x - D.cx) * cs), Math.round(hy + (q.y - D.cy) * cs), q.c.width * cs, q.c.height * cs); }
		// z's while he sleeps
		for (let i = 0; i < 3; i++) { const u = sp(t, .4 + i * .32, 1.3 + i * .32); if (u <= 0 || u >= 1 || t > T.wake + .1) continue; const s = Math.max(2, Math.round(R * (.022 + i * .007))), x = cx + R * (.42 + u * .5) + Math.sin(u * 7) * R * .05, y = cy - R * (.45 + u * .75); g.globalAlpha = Math.sin(u * Math.PI) * (1 - sp(t, T.wake, T.wake + .1)); g.fillStyle = "#a9c4ee"; zed.forEach((l, b) => [...l].forEach((ch, a) => { if (ch === "1") g.fillRect(Math.round(x + a * s), Math.round(y + b * s), s, s); })); }
		g.restore();
	}
	// The Handheld page, coming in: every part's own entrance on the scene's clock. The handhelds that circled him
	// are drawn by the scene until each lands; then its picture on the page takes over, with a bounce. The big one spins up in its place, and the badge lands as the first step's number.
	function parts(doc) {
		let last = 0; const list = [], W = doc.defaultView.innerWidth, H = doc.defaultView.innerHeight, { cx, cy } = geo(W, H), q = (s) => [...doc.querySelectorAll(s)], box = (e) => e.getBoundingClientRect();
		const SPRING = "linear(" + Array.from({ length: 41 }, (_, i) => i === 40 ? 1 : spring(i / 40, .95).toFixed(4)).join(",") + ")";
		const add = (e, at, ms, frames, easing = SPRING) => { if (!e) return; const a = e.animate(frames, { delay: at * 1000, duration: ms, easing, fill: "both" }); a.pause(); list.push(a); last = Math.max(last, at + ms / 1000); };
		const rise = (y) => [{ opacity: 0, translate: `0 ${y}px` }, { opacity: 1, offset: .35 }, { opacity: 1, translate: "0 0" }];
		const veil = [], hero = {}, big = doc.querySelector("#hero-shot"), shot = big && big.offsetWidth ? big : null, O = T.out;
		if (shot) { const b = box(shot); hero.x = b.x + b.width / 2; hero.y = b.y + b.height / 2; add(shot, T.home - .25, 1250, [{ opacity: 0, transform: "perspective(900px) translateY(30px) rotateY(-560deg) scale(.12)" }, { opacity: 1, offset: .06 }, { opacity: 1, transform: "perspective(900px) translateY(0) rotateY(0deg) scale(1)" }], "cubic-bezier(.16,.9,.24,1)"); }
		const n1 = doc.querySelector(".wf-n"), nb = n1 && n1.offsetWidth ? box(n1) : null, one = nb && { x: nb.x + nb.width / 2, y: nb.y + nb.height / 2, r: nb.width / 2 };
		const pads = [];
		q(".picks .pick").forEach((p, i) => {
			const pic = p.querySelector(".pic"), img = p.querySelector("img.pick-poster"), b = box(img), k = Math.min(b.width / img.naturalWidth, b.height / img.naturalHeight) || 0, at = O + i * .06, land = at + T.fly, fr = [];
			if (!k) return;
			for (let n = 0; n <= 24; n++) { const v = n / 24, hop = -Math.abs(Math.sin(v * Math.PI)) * 14 * (1 - v * .4), sq = Math.exp(-5 * v) * Math.cos(v * 14) * .16 * (v ? 1 : 0); fr.push({ offset: v, opacity: 1, transform: `translateY(${hop.toFixed(1)}px) scale(${(1 + sq).toFixed(3)},${(1 - sq).toFixed(3)})` }); }
			add(pic, land, 380, fr, "linear"); add(p.querySelector(".pick-name"), land, 420, rise(10));
			pads.push({ img, x: b.x + b.width / 2, y: b.y + b.height / 2, b: b.bottom, w: b.width, iw: img.naturalWidth * k, ih: img.naturalHeight * k, at, land });
			veil.push([pic, land]);
		});
		const WIPE = "cubic-bezier(.2,.8,.2,1)";
		q("header.top > :not(.lockup)").forEach((e, i) => add(e, T.home + .02 + i * .07, 600, rise(-18)));
		add(doc.querySelector("#track"), O + .35, 1000, [{ clipPath: "inset(0 100% -10px 0)" }, { clipPath: "inset(0 0% -10px 0)" }], WIPE);
		add(n1, T.one, 750, [{ opacity: 0, transform: "scale(1.7)" }, { opacity: 1, offset: .12 }, { opacity: 1, transform: "none" }]);
		add(doc.querySelector(".wf-t"), T.one + .04, 650, [{ clipPath: "inset(-10px 100% -10px 0)", translate: "-24px 0" }, { clipPath: "inset(-10px 0% -10px 0)", translate: "0 0" }], WIPE); // (translate, not transform: the open step's heading is made larger by its own)
		q(".hero-text > .hero-mark, #hero-name, #hero-facts > div, .hero-text .say > *").forEach((e, i) => add(e, T.home + .1 + i * .07, 700, rise(26)));
		q(".status-row, .mq, .mq-said, footer#bottom > *, .cue-arrow").filter((e) => e.offsetWidth).forEach((e, i) => add(e, T.home + .3 + i * .05, 700, rise(24)));
		return { last, hero: shot ? hero : null, one, pads, at: (t) => { list.forEach((a) => { a.currentTime = t * 1000; }); veil.forEach(([e, land]) => { e.style.visibility = t < land ? "hidden" : ""; }); }, end: () => { list.forEach((a) => a.cancel()); veil.forEach(([e]) => { e.style.visibility = ""; }); } };
	}
	const c = document.createElement("canvas"), g = c.getContext("2d"), LOGO = ".lockup .logo:not(.blink)"; c.id = "intro"; c.setAttribute("role", "img"); c.setAttribute("aria-label", "ZyperOS");
	let t = 0, last = 0, raf = 0, P = null, made = "", over = false;
	const lockup = (on) => { const l = document.querySelector(".lockup"); if (l) l.style.opacity = on ? "" : "0"; };
	// the page's parts, looked up as they're first needed, and again as it's about to show or the window's size changes
	const ready = () => { const key = t < T.burst ? "" : [t >= T.out, innerWidth, innerHeight].join(); if (!key || key === made) return; made = key; if (P) P.end(); P = parts(document); };
	function show() {
		const r = devicePixelRatio || 1, w = innerWidth, h = innerHeight, W = Math.round(w * r), H = Math.round(h * r); if (c.width !== W || c.height !== H) { c.width = W; c.height = H; }
		g.setTransform(r, 0, 0, r, 0, 0); if (!STILL) ready(); lockup(t >= T.home); if (P) P.at(t); const l = t >= T.out && document.querySelector(LOGO); draw(g, w, h, t, l ? l.getBoundingClientRect() : null, P);
	}
	function done() { if (over) return; over = true; cancelAnimationFrame(raf); if (P) P.end(); lockup(true); c.remove(); removeEventListener("keydown", key, true); }
	const skip = () => { if (t < T.out && !STILL) t = Math.max(t, T.out); else done(); };
	// (a key goes on to the page and does nothing on it; the computer's own shortcuts are left alone)
	function key(e) { if (e.metaKey || e.ctrlKey || e.altKey) return; e.preventDefault(); e.stopPropagation(); if (!e.repeat) skip(); }
	// (a frame the starting app was slow to give moves the clock on by one step only, so nothing jumps)
	function step(n) { t += last ? Math.min(.05, (n - last) / 1000) : 0; last = n; if (t >= Math.max(T.end, P ? P.last : 0)) return done(); show(); if (window.zIntroSound) window.zIntroSound(t, T, P ? P.pads.length : 0); raf = requestAnimationFrame(step); }
	document.body.append(c); c.addEventListener("click", skip); addEventListener("keydown", key, true);
	// less motion asked for: him awake in his circle, still, then the page
	if (STILL) { t = T.wink - .1; show(); c.animate([{ opacity: 1 }, { opacity: 0 }], { delay: 1200, duration: 250, fill: "forwards" }).finished.then(done); return; }
	show(); raf = requestAnimationFrame(step);
})();
