// The card's size, asked with a Zyper for each: 16 GB's is little, 512 GB's just fits his button. They spring up one after another as
// the step opens. 512 GB, chosen, outgrows his: he swells in three pushes, it cracks at each, and at the third it bursts. Its pieces
// are cut from the button itself (they fit back together) and thick: the middle one is gone, most drop off the bottom of the window,
// over everything, and he's left on the rest, the button beside it shoved over. Then the steps go on (the user, 2026-12-23).
//   zSizes.make(on)       the buttons, `on` the size chosen
//   zSizes.pick(b, go)    one was clicked: go(here) at once, or once 512 GB's has burst; here: its step is still open
// Drawn a frame at a time only while the step is open. With reduced motion nothing moves: the button is whole, or broken. After app.js.
"use strict";
(() => {
	// each a share of his button's width, so he's as big against it in any window (FIT: 512 GB's, till he's chosen)
	const WIDE = { 16: 46, 32: 57, 64: 70, 128: 84, 256: 100, 512: 150 }, FIT = .86, LAST = "512";
	const still = matchMedia("(prefers-reduced-motion: reduce)");
	const NS = "http://www.w3.org/2000/svg", el = (n, a, ...k) => { const e = document.createElementNS(NS, n); for (const x in a) e.setAttribute(x, a[x]); e.append(...k); return e; };

	// ---- the pieces, all in a button 115 wide and 134 high
	const W = 115, H = 134, R = 15, HIT = [58, 50];
	const hash = (s) => { let x = 2166136261; for (const c of s) x = Math.imul(x ^ c.charCodeAt(0), 16777619); return ((x ^ (x >>> 13)) >>> 0) / 4294967296; };
	// a point for each piece, which is all that's nearer to it than to another; then where the burst leaves it: across, down, turned.
	// The first has the size on it and the last is the hole
	const SITES = [
		[57, 121, 1, 4, -5], [-8, 119, -6, 5, -11], [122, 118, 7, 6, 12], [38, 94, -3, 5, 9], [78, 93, 4, 6, -10],
		[10, 86, -9, 3, -19], [5, 59, -12, -1, 14], [7, 33, -11, -4, -17], [15, 6, -9, -9, -21], [46, 5, -2, -11, 8], [76, 3, 3, -13, -9],
		[105, 7, 13, -11, 24], [112, 33, 15, -3, -15], [109, 60, 14, 2, 19], [107, 86, 11, 5, 27], [58, 50, 0, 0, 0],
	];
	const STAY = 5; // the first five are what he's left standing on
	const outline = () => {
		const p = [];
		for (const [x, y, a] of [[W - R, R, -90], [W - R, H - R, 0], [R, H - R, 90], [R, R, 180]]) for (let i = 0; i <= 5; i++) { const t = (a + i * 18) * Math.PI / 180; p.push({ p: [x + Math.cos(t) * R, y + Math.sin(t) * R], edge: true }); }
		return p;
	};
	// the part of a shape nearer to s than to o. Each corner says whether the side after it is the button's own edge
	const cut = (poly, s, o) => {
		const mx = (s[0] + o[0]) / 2, my = (s[1] + o[1]) / 2, nx = o[0] - s[0], ny = o[1] - s[1], far = (q) => (q[0] - mx) * nx + (q[1] - my) * ny, out = [];
		poly.forEach((a, i) => {
			const b = poly[(i + 1) % poly.length], da = far(a.p), db = far(b.p), cross = () => { const t = da / (da - db); return [a.p[0] + (b.p[0] - a.p[0]) * t, a.p[1] + (b.p[1] - a.p[1]) * t]; };
			if (da <= 0) { out.push(a); if (db > 0) out.push({ p: cross(), edge: false }); } else if (db <= 0) out.push({ p: cross(), edge: a.edge });
		});
		return out;
	};
	// a broken side, splintered the same way for the two pieces it's between
	const splinter = (a, b) => {
		const k = [a, b].map((q) => q.map((v) => v.toFixed(1)).join()), flip = k[0] > k[1], [p, q] = flip ? [b, a] : [a, b], len = Math.hypot(q[0] - p[0], q[1] - p[1]) || 1, n = Math.max(1, Math.round(len / 6));
		const nx = (p[1] - q[1]) / len, ny = (q[0] - p[0]) / len, id = k.sort().join("|"), r = [];
		for (let i = 1; i < n; i++) { const t = (i + (hash(id + i) - .5) * .5) / n, e = (hash(i + id) - .5) * 7; r.push([p[0] + (q[0] - p[0]) * t + nx * e, p[1] + (q[1] - p[1]) * t + ny * e]); }
		return flip ? r.reverse() : r;
	};
	const line = (l) => "M" + l.map((q) => q.map((v) => v.toFixed(1)).join(" ")).join("L");
	const cutUp = () => SITES.map((s, i) => {
		let poly = outline(); SITES.forEach((o, j) => { if (j !== i) poly = cut(poly, s, o); });
		const all = []; let own = "", raw = "";
		poly.forEach((a, k) => { const b = poly[(k + 1) % poly.length]; all.push(a.p); if (a.edge) own += line([a.p, b.p]); else { const m = splinter(a.p, b.p); raw += line([a.p, ...m, b.p]); all.push(...m); } });
		return { i, d: line(all) + "Z", own, raw, c: [0, 1].map((x) => all.reduce((n, p) => n + p[x], 0) / all.length), dx: s[2], dy: s[3], dr: s[4], hole: i === SITES.length - 1, falls: i >= STAY };
	});
	let PIECES = null;
	// the cracks he leaves in the button beside his
	const CRACKS = ["M114 52L105 56L107 64L96 68L98 76L90 80", "M107 64L111 73L106 80L109 88", "M105 56L99 50L101 43"];
	const BITS = ["M0 0L4 1L3 4Z", "M0 1L3 0L5 3L1 4Z", "M0 0L2 0L2 2L0 2Z", "M0 2L6 0L4 4Z"];
	const art = (cls, ...k) => el("svg", { class: "zs-o" + cls, viewBox: "0 0 " + W + " " + H, preserveAspectRatio: "none", "aria-hidden": "true" }, ...k);

	// ---- the buttons
	let S = null; // the ones there now: { box, all, li, open, last, img, label, ps, bits, and 512 GB's own state }
	function make(on) {
		for (const f of ["wag", "pose-hop"]) for (let i = 0; i < 6 && !make.got; i++) new Image().src = "zyper/" + f + "-" + i + ".svg";
		make.got = true;
		const all = Object.keys(WIDE).map((n) => {
			const img = h("img", { src: "zyper/wag-0.svg", alt: "", draggable: "false" }); img.style.width = WIDE[n] + "%";
			const b = h("button", { type: "button", class: "tile wf-size" + (+n === on ? " on" : ""), role: "radio", "aria-checked": String(+n === on), "data-size": n, id: "wf-size-" + n }, h("span", { class: "zs-p", "aria-hidden": "true" }, img), h("b", { text: n + " GB" }));
			return { b, img, n };
		});
		const box = h("div", { class: "wf-sizes", role: "radiogroup", "aria-label": "Card size" }, ...all.map((x) => x.b)), last = all[all.length - 1], done = +LAST === on;
		all[all.length - 2].b.prepend(art(" next", ...CRACKS.flatMap((d) => [el("path", { class: "ck lit", d, transform: "translate(.9 .9)" }), el("path", { class: "ck", d })])));
		const ps = (PIECES = PIECES || cutUp()).map((p) => ({ ...p, g: el("g", {}, el("path", { class: "th", d: p.d, transform: "translate(1 4)" }), el("path", { class: "fc", d: p.d }), el("path", { class: "rw", d: p.raw }), el("path", { class: "ow", d: p.own })) }));
		const bits = Array.from({ length: 34 }, (_, j) => ({ e: el("path", { class: "bit" + (j % 3 ? "" : " li"), d: BITS[j % BITS.length], opacity: 0 }), t: 1 }));
		last.b.classList.add("zs-b"); last.b.prepend(art("", ...ps.map((p) => p.g))); last.b.append(art("", ...bits.map((c) => c.e)));
		if (S) S.seen.disconnect();
		// s: how far apart the pieces are, 0 to 1. zy: his size. k: a knock, from a push or his landing
		S = { box, all, last: last.b, img: last.img, label: last.b.querySelector("b"), beside: all[all.length - 2].b, ps, bits, open: !!(S && S.li && S.li.isConnected && S.open), li: null, s: done ? 1 : 0, v: 0, zy: done ? 1 : FIT, zv: 0, k: 0, kv: 0, burst: done, step: 0, from: null, go: null, seen: new ResizeObserver(() => wake()) };
		S.seen.observe(box);
		pose(performance.now());
		return box;
	}
	const hot = (b) => b.matches(":hover, .on, :focus-visible");
	// (each its own round, the little ones' tails quicker)
	const frame = (x, t) => { const i = Math.log2(x.n) - 4, hop = hot(x.b) && !(x.b === S.last && S.from !== null && !S.burst), s = "zyper/" + (hop ? "pose-hop-" + Math.floor(t / 90) % 6 : "wag-" + Math.floor(t / (85 + i * 18) + i * 2) % 6) + ".svg"; if (x.img.getAttribute("src") !== s) x.img.src = s; };
	function pose(t) {
		const { s, k } = S, u = S.last.offsetWidth / W || 1, j = S.burst && !still.matches ? 1 : 0;
		for (const p of S.ps) {
			if (p.falls) { p.g.setAttribute("opacity", S.burst ? 0 : 1); if (S.burst) continue; }
			const m = s + k * .35, x = p.dx * m + Math.sin(t / 190 + p.i * 2) * .35 * j, y = p.dy * m + Math.cos(t / 230 + p.i) * .35 * j - k * 1.5, r = p.dr * m + Math.sin(t / 260 + p.i * 1.7) * 1.1 * j;
			p.g.setAttribute("transform", `translate(${x.toFixed(2)} ${y.toFixed(2)}) rotate(${r.toFixed(2)} ${p.c[0].toFixed(1)} ${p.c[1].toFixed(1)})`);
			if (!p.i) S.label.style.transform = `translate(${(x * u).toFixed(2)}px, ${(y * u).toFixed(2)}px) rotate(${r.toFixed(2)}deg)`;
		}
		S.last.classList.toggle("whole", s < .005 && !S.burst);
		S.img.style.transform = `translateX(-57%) scale(${S.zy.toFixed(3)})`;
		S.beside.style.transform = s || k ? `translateX(${(-5 * s * u - k * 2).toFixed(2)}px) rotate(${(-3.2 * s - k * 1.4).toFixed(2)}deg)` : "";
		S.beside.classList.toggle("hit", s > .5);
	}

	// ---- the step opens: one after another, each Zyper growing out of the size before his; the last lands hard enough to jolt the rest
	function parade() {
		const GAP = 75, T0 = 90, n = S.all.length;
		S.all.forEach(({ b, img, n: size }, i) => {
			const end = i === n - 1, o = { delay: T0 + i * GAP, duration: end ? 460 : 400, easing: REF_SPRING, fill: "backwards" }, was = i ? WIDE[S.all[i - 1].n] / WIDE[size] : .3;
			b.animate([{ translate: "0 46px", scale: .5 }, { translate: "0 0", scale: 1 }], o);
			b.animate([{ opacity: 0 }, { opacity: 1 }], { delay: o.delay, duration: 90, fill: "backwards" });
			img.animate([{ scale: was * .8 }, { scale: 1 }], { ...o, delay: o.delay + 60 });
			if (!end) b.animate([{ translate: "0 0" }, { translate: `0 ${-3 - i}px`, offset: .3 }, { translate: "0 2px", offset: .65 }, { translate: "0 0" }], { delay: T0 + (n - 1) * GAP + 150 + (n - 2 - i) * 22, duration: 240, easing: "ease-out", composite: "add" });
		});
	}

	// ---- what drops: over the whole window, from where the burst threw it down past the bottom
	let over = null, falls = [];
	function drop() {
		if (!over) { over = el("svg", { class: "zs-o zs-fall", "aria-hidden": "true" }); document.body.append(over); }
		const q = S.last.getBoundingClientRect(), u = q.width / W;
		for (const p of S.ps) {
			if (!p.falls || p.hole) continue;
			const g = p.g.cloneNode(true), a = Math.atan2(p.c[1] - HIT[1], p.c[0] - HIT[0]); g.setAttribute("opacity", 1); over.append(g);
			falls.push({ g, u, c: p.c, x: q.left, y: q.top, vx: Math.cos(a) * (60 + hash("v" + p.i) * 90), vy: Math.sin(a) * 90 - (p.c[1] < 40 ? 150 : 60) - hash("u" + p.i) * 90, r: 0, vr: (Math.cos(a) < 0 ? -1 : 1) * (90 + hash("r" + p.i) * 260) });
		}
	}
	function fall(dt) {
		falls = falls.filter((f) => {
			f.vy += 1500 * dt; f.x += f.vx * dt; f.y += f.vy * dt; f.r += f.vr * dt;
			if (f.y > innerHeight + 60) { f.g.remove(); return false; }
			f.g.setAttribute("transform", `translate(${f.x.toFixed(1)} ${f.y.toFixed(1)}) scale(${f.u.toFixed(3)}) rotate(${f.r.toFixed(1)} ${f.c[0].toFixed(1)} ${f.c[1].toFixed(1)})`);
			return true;
		});
		if (!falls.length) { over.remove(); over = null; }
	}
	function bitsOff(n, f) {
		for (const c of S.bits) {
			if (n < 1) break; if (c.t < 1) continue; n--;
			const a = Math.random() * Math.PI * 2, q = 34 + Math.random() * 16;
			Object.assign(c, { t: 0, life: .6 + Math.random() * .6, x: HIT[0] + Math.cos(a) * q, y: HIT[1] + Math.sin(a) * q * .8, vx: Math.cos(a) * f * (.4 + Math.random()), vy: Math.sin(a) * f * .7 - f * .5, r: Math.random() * 360, vr: (Math.random() - .5) * 900, z: .7 + Math.random() * .8 });
		}
	}
	function bitsFall(dt) {
		for (const c of S.bits) {
			if (c.t >= 1) continue; c.t += dt / c.life; const s = c.t * c.life;
			c.e.setAttribute("opacity", c.t >= 1 ? 0 : c.t > .65 ? ((1 - c.t) / .35).toFixed(2) : 1);
			c.e.setAttribute("transform", `translate(${(c.x + c.vx * s).toFixed(1)} ${(c.y + c.vy * s + 170 * s * s).toFixed(1)}) rotate(${(c.r + c.vr * s).toFixed(0)}) scale(${c.z.toFixed(2)})`);
		}
	}

	// ---- the break. His pushes: when (s), his size, how far the pieces part; and when the steps go on
	const PUSH = [[.02, .92, .05], [.4, .97, .13], [.8, 1, 1]], ON = 2.3;
	const spring = (x, v, to, k, d, dt) => { v += ((to - x) * k - v * d) * dt; return [x + v * dt, v]; };
	let raf = 0, was = 0, landed = -1;
	const shown = () => !!S && S.box.isConnected && S.box.offsetWidth > 0 && !!S.li && S.li.classList.contains("on");
	function tick(t) {
		raf = 0; const dt = Math.min(.033, Math.max(0, t - was) / 1000), here = shown(); was = t;
		if (falls.length) fall(dt);
		if (here) {
			for (const x of S.all) frame(x, t);
			const at = S.from === null ? 0 : (t - S.from) / 1000;
			while (S.from !== null && S.step < PUSH.length && at >= PUSH[S.step][0]) { S.step++; if (S.step === PUSH.length) { S.burst = true; S.v = 9; bitsOff(30, 95); drop(); } else { S.kv += 5; bitsOff(4, 40); } }
			const to = S.burst ? PUSH[PUSH.length - 1] : S.step ? PUSH[S.step - 1] : [0, FIT, 0];
			[S.zy, S.zv] = spring(S.zy, S.zv, to[1], 420, 17, dt); [S.s, S.v] = spring(S.s, S.v, to[2], 260, S.burst ? 15 : 34, dt); [S.k, S.kv] = spring(S.k, S.kv, 0, 380, 16, dt);
			// (each landing is a knock: the pieces jump, and bits come off)
			const f = Math.floor(t / 90) % 6, hops = S.burst && hot(S.last) && (S.from === null || at > 1.6);
			if (hops && f === 0 && landed !== 0) { S.kv += 9; bitsOff(3, 45); } landed = hops ? f : -1;
			pose(t); bitsFall(dt);
			if (S.go && at >= ON) { const go = S.go; S.go = null; S.from = null; go(true); }
		} else if (S && S.go) { const go = S.go, there = S.box.isConnected; S.go = null; S.from = null; settle(true); if (there) go(false); }
		if (falls.length || shown()) raf = raf || requestAnimationFrame(tick);
	}
	// as it's left: broken, or whole again
	function settle(broken) { Object.assign(S, { s: broken ? 1 : 0, v: 0, zy: broken ? 1 : FIT, zv: 0, k: 0, kv: 0, burst: broken, step: 0 }); pose(performance.now()); }
	function wake() {
		if (!S) return;
		const li = S.box.closest(".wf-step");
		if (li && li !== S.li) { S.li = li; if (li !== wake.li) { wake.li = li; new MutationObserver(wake).observe(li, { attributes: true, attributeFilter: ["class"] }); } }
		const open = shown(), opens = open && !S.open; S.open = open;
		if (still.matches) return pose(performance.now());
		if (opens) parade();
		if ((open || S.go) && !raf) { was = performance.now(); raf = requestAnimationFrame(tick); }
	}
	function pick(b, go) {
		if (S && S.go) { if (b === S.last) return; S.go = null; S.from = null; settle(false); }
		if (!S || b !== S.last || S.burst || still.matches) return go(true);
		for (const x of S.all) x.b.setAttribute("aria-checked", String(x.b === b));
		S.go = go; S.from = performance.now(); wake();
	}
	window.zSizes = { make, pick };
})();
