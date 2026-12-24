// Zyper's scenes on the working screen, one for each long wait, in the lane
// above the progress bar (app.js, workZyper()): the morning paper on the
// driveway while something downloads, bones buried in the yard while the
// card is written, a hydrant on a city street while it is read back, a sock
// heist in a meadow while the card is ejected. Each a world drawn in pixels
// like him, with life going on behind him that now and then notices what
// he is up to: birds scatter at the paper's thump, a cat in the window
// follows him with its eyes, pigeons flee his zoomies, night falls with
// fireflies while he naps.
//
// His poses are ZyperOS's own body model (tools/installer-zyper.py draws
// them into zyper/), the props in the same cells as the SD card he carries.
// A scene stops whole: its timers and frames belong to it, and do nothing
// once another scene starts or it is stopped.
"use strict";

// Each picture's size in cells, from its viewBox: read once
const SCENE_BOX = {};
let sceneSizes = null;

class Scenes {
	constructor(lane) {
		this.lane = lane;
		this.kind = null;
		this.ctl = null;
	}
	// One of "paper", "bone", "hydrant", "sock"; the same one again goes on
	// (one resting, finish(), starts over)
	start(kind) {
		if (kind === this.kind && this.ctl && this.ctl.on) return;
		this.stop();
		this.kind = kind;
		this.ctl = { on: true, pct: 0, what: "ZYPEROS" };
		this.lane.hidden = false;
		sceneRun(this.lane, kind, this.ctl);
	}
	stop() {
		if (this.ctl) this.ctl.on = false;
		this.ctl = null;
		this.kind = null;
		this.lane.replaceChildren();
		this.lane.classList.remove("rested");
		this.lane.style.background = "";
		this.lane.hidden = true;
	}
	// Its job done: Zyper's round goes `rounds` more times, then the scene
	// rests, every part still where it is, as Beehive's scenes rest after
	// their finish. Again while it finishes, nothing
	finish(rounds) {
		if (!this.ctl || this.ctl.left !== undefined) return;
		this.ctl.left = rounds;
	}
	// The paper's headline: what is downloading, how far along
	progress(pct, what) {
		if (!this.ctl) return;
		this.ctl.pct = Math.floor(pct);
		if (what) this.ctl.what = what;
	}
}

function sceneRun(lane, kind, ctl) {
	// Timers and frames that do nothing once the scene is over: its loops
	// wait on them, so they stop where they are
	const alive = () => ctl.on;
	const setTimeout = (fn, ms) => window.setTimeout(() => { if (alive()) fn(); }, ms);
	const setInterval = (fn, ms) => { const id = window.setInterval(() => { if (alive()) fn(); else window.clearInterval(id); }, ms); return id; };
	const clearInterval = (id) => window.clearInterval(id);
	const requestAnimationFrame = (fn) => window.requestAnimationFrame((t) => { if (alive()) fn(t); });
	const quiet = (p) => p;
	// Each round of Zyper's (a scene's own loop) starts here: false once
	// finish()'s rounds are done, when every loop and timer stops and the
	// lane holds still
	const roundOn = () => {
		if (ctl.left === undefined || ctl.left-- > 0) return true;
		ctl.on = false;
		// (the clouds, lights and the like that loop without end held too)
		for (const a of lane.getAnimations({ subtree: true })) a.pause();
		lane.classList.add("rested");
		return false;
	};

	// A pixel picture from rows of letters, each a color in `pal` ("." none)
	function pix(rows, pal, c = 2) {
		const h = rows.length, w = Math.max(...rows.map((r) => r.length));
		const d = {};
		rows.forEach((r, y) => [...r].forEach((ch, x) => { if (ch !== ".") (d[ch] = d[ch] || []).push("M" + x + " " + y + "h1v1h-1z"); }));
		return '<svg viewBox="0 0 ' + w + " " + h + '" width="' + w * c + '" height="' + h * c + '" shape-rendering="crispEdges">'
			+ Object.entries(d).map(([k, v]) => '<path fill="' + pal[k] + '" d="' + v.join("") + '"/>').join("") + "</svg>";
	}
	// A piece of the world: html at (x, bottom y), its layer z
	function piece(lane, html, x, y, z = 1, cls = "") {
		const e = document.createElement("div");
		e.className = "bg " + cls; e.innerHTML = html;
		e.style.cssText = "position:absolute;left:" + x + "px;bottom:" + y + "px;z-index:" + z + ";line-height:0";
		lane.append(e); return e;
	}
	function sky(lane, stops) { lane.style.background = "linear-gradient(180deg," + stops + ")"; }
	// Moves across forever: from x0 to x1 over ms, starting part way through
	function cross(e, x0, x1, ms, delay = 0, extra = "") {
		return e.animate([{ transform: "translateX(" + x0 + "px)" + extra }, { transform: "translateX(" + x1 + "px)" + extra }],
			{ duration: ms, iterations: Infinity, delay: -delay });
	}
	function bob(e, dy, ms, rot = 0) {
		e.animate([{ transform: "translateY(0) rotate(0)" }, { transform: "translateY(" + -dy + "px) rotate(" + rot + "deg)" }, { transform: "translateY(0) rotate(0)" }],
			{ duration: ms, iterations: Infinity, easing: "ease-in-out", delay: -Math.random() * ms });
	}
	const rnd = (a, b) => a + Math.random() * (b - a);
	const later = (ms) => new Promise((r) => setTimeout(r, ms));

	// ---- sprites --------------------------------------------------------------
	const K = "#2b2d2c";
	const CLOUD = ["....wwww......", "..wwwwwwww.ww.", ".wwwwwwwwwwwww", "wwwwwwwwwwwwww", ".ssssssssssss."];
	const BIRD_UP = ["k...k", ".k.k.", "..k.."], BIRD_DOWN = [".....", "kk.kk", "..k.."];
	const PERCH = [".bb..", "bbbbo", "bbbb.", ".y..."], PERCH2 = ["..bb.", "obbbb", ".bbbb", "...y."];
	const CAR = [".....kkkkkkkk.......", "....kgggkkgggk......", "..kkCCCCCCCCCCkkk...", ".kCCCCCCCCCCCCCCCCk.", "kCCCCCCCCCCCCCCCCCCy",
		"kkkCCCkkkkkkkCCCkkkk", "...kttk.....kttk....", "....kk.......kk....."];
	const BUS = ["kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk..", "kYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYk.", "kYggYggYggYggYggYggYggYggYggYgggk.",
		"kYggYggYggYggYggYggYggYggYggYgggk.", "kYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYk", "kYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYy", "kkkkkYYYkkkkkkkkkkkkkkkkYYYkkkkkkk",
		"....kttk................kttk......", ".....kk..................kk......."];
	const BIKE = ["....hh....", "....ff....", "...bbbb...", "..bbbbbb..", "...bb.jj..", "..kk...kk.", ".k..kkk..k", ".k..k.k..k", "..kk...kk."];
	const CAT = [".k...k.", ".kk.kk.", ".kkkkk.", ".kekek.", "..kkk..", ".kkkkk.", "kkkkkkk", "kkkkkkk"];
	const SQUIRREL = ["....rr..", "...rrrr.", "..rrr...", ".rrrrkr.", "rrrrrrrr", ".rrr.rr.", "..r...r."];
	const BUTTER = ["o.o", ".k.", "o.o"], BUTTER2 = [".o.", "oko", ".o."];
	const PIGEON = ["...gg.", "..gkgw", "gggggg", ".gggg.", "..yy.."], PECK = ["......", "...gg.", "gggggk", ".ggggw", "..yy.."];
	const RABBIT = [".w.w..", ".w.w..", ".www..", "wwkww.", "wwwwww", ".wwwww", ".w..w."];
	const BEE = ["..ww.", ".yky.", "ykyky", ".yky."];
	const LEAF = [".g", "gg"];
	const FLOWER = (c) => [".c.", "cyc", ".c.", ".g.", "gg."].map((r) => r.replace(/c/g, c));
	const TUFT = ["g.g.g", ".ggg."];

	// ---- 1 · The driveway, early morning ---------------------------------------
	function paperBg(lane) {
		sky(lane, "#7fb5e6 0%,#bcd8ef 45%,#f7cf9a 85%,#f4b27a 100%");
		const W = 520;
		// the sun coming up, slowly
		const sun = piece(lane, '<div style="width:34px;height:34px;border-radius:50%;background:#ffe9a8;box-shadow:0 0 30px 10px #ffd98066"></div>', 60, 70, 0);
		sun.animate([{ transform: "translateY(30px)" }, { transform: "translateY(-20px)" }], { duration: 120000, fill: "forwards" });
		for (let i = 0; i < 3; i++) cross(piece(lane, pix(CLOUD, { w: "#fdfbf6", s: "#e3e4ea" }, 3), 0, 150 + i * 14, 0), -80, W + 20, rnd(60000, 90000), rnd(0, 60000));
		// the street's far side: neighbours' houses, hazy
		const hz = "#9fb2c4";
		const far = '<svg width="520" height="60" shape-rendering="crispEdges">'
			+ [[0, 30, 70], [80, 22, 60], [150, 34, 80], [380, 26, 70], [455, 30, 70]].map(([x, h, w]) =>
				'<rect x="' + x + '" y="' + (60 - h) + '" width="' + w + '" height="' + h + '" fill="' + hz + '"/>'
				+ '<polygon points="' + (x - 4) + "," + (60 - h) + " " + (x + w / 2) + "," + (60 - h - 16) + " " + (x + w + 4) + "," + (60 - h) + '" fill="#8ea2b6"/>'
				+ '<rect x="' + (x + 10) + '" y="' + (60 - h + 8) + '" width="8" height="8" fill="#c9d6e2"/><rect x="' + (x + w - 20) + '" y="' + (60 - h + 8) + '" width="8" height="8" fill="#ffe7a0"/>').join("")
			+ '<rect x="0" y="54" width="520" height="6" fill="#8d969e"/></svg>';
		piece(lane, far, 0, 66, 0);
		// telephone pole and its line, birds on it
		piece(lane, '<div style="width:5px;height:150px;background:#6b4f36"></div><div style="position:absolute;left:-8px;top:8px;width:21px;height:3px;background:#6b4f36"></div>', 240, 20, 1);
		piece(lane, '<svg width="520" height="20"><path d="M0 4 Q120 14 242 6 Q380 14 520 3" stroke="#3b3b3b" fill="none" stroke-width="1"/></svg>', 0, 144, 1);
		const birds = [];
		for (const bx of [140, 172, 330, 352]) {
			const b = piece(lane, pix(PERCH, { b: "#7a6250", o: "#e0a060", y: "#d79a2a" }, 2), bx, 148 - Math.round(Math.abs(bx - 242) / 30), 2);
			b.home = [bx, parseFloat(b.style.bottom)]; birds.push(b);
		}
		// birds hop and turn now and then
		setInterval(() => { const b = birds[Math.floor(Math.random() * birds.length)]; if (b.away) return;
			b.innerHTML = pix(Math.random() < 0.5 ? PERCH : PERCH2, { b: "#7a6250", o: "#e0a060", y: "#d79a2a" }, 2);
			b.animate([{ transform: "translateY(0)" }, { transform: "translateY(-4px)" }, { transform: "translateY(0)" }], 220); }, 900);
		// the house: its garage and driveway, the lawn
		const house = '<svg width="200" height="150" shape-rendering="crispEdges">'
			+ '<polygon points="0,52 100,6 200,52" fill="#8a4b3a"/><polygon points="8,52 100,12 192,52" fill="#a85a42"/>'
			+ '<rect x="12" y="52" width="176" height="98" fill="#e8dcc4"/><rect x="12" y="52" width="176" height="4" fill="#cfc0a3"/>'
			+ '<rect x="30" y="76" width="140" height="74" fill="#c9c2b5"/>'
			+ [0, 1, 2, 3, 4].map((i) => '<rect x="30" y="' + (76 + i * 15) + '" width="140" height="2" fill="#a9a194"/>').join("")
			+ '<rect x="52" y="82" width="20" height="8" fill="#9fc6dc"/><rect x="90" y="82" width="20" height="8" fill="#9fc6dc"/><rect x="128" y="82" width="20" height="8" fill="#9fc6dc"/>'
			+ '<rect x="88" y="62" width="24" height="6" fill="#2b2d2c"/><text x="100" y="67" font-size="5" fill="#e8dcc4" text-anchor="middle" font-family="monospace">42</text>'
			+ '<rect x="20" y="66" width="6" height="8" fill="#ffd36b"/></svg>';
		piece(lane, house, 340, 20, 1);
		// the cat on the garage roof, its tail going
		const cat = piece(lane, pix(CAT, { k: "#3a3533", e: "#d6e36a" }, 2), 390, 152, 2);
		const tail = piece(lane, '<div style="width:3px;height:12px;background:#3a3533;transform-origin:50% 100%"></div>', 404, 152, 2);
		tail.firstChild.animate([{ transform: "rotate(-30deg)" }, { transform: "rotate(25deg)" }, { transform: "rotate(-30deg)" }], { duration: 1800, iterations: Infinity });
		// ground: the lawn, the driveway's asphalt, its cracks and an oil stain
		piece(lane, '<svg width="520" height="22" shape-rendering="crispEdges"><rect width="520" height="22" fill="#5f8f3e"/><rect y="0" width="520" height="3" fill="#77a94c"/>'
			+ '<rect x="250" width="270" height="22" fill="#5c6064"/><rect x="250" width="270" height="2" fill="#787d82"/>'
			+ '<path d="M300 6 l8 3 l6 -2 l9 4 M420 14 l10 -3 l7 4" stroke="#44484c" fill="none"/><ellipse cx="460" cy="12" rx="14" ry="3" fill="#3f4246"/>'
			+ '<rect x="244" width="6" height="22" fill="#9ea3a6"/></svg>', 0, 0, 1);
		for (let x = 8; x < 240; x += rnd(26, 40)) piece(lane, pix(TUFT, { g: "#4d7a31" }, 2), x, 18, 1);
		// the mailbox on its post, its flag
		piece(lane, '<div style="width:4px;height:34px;background:#6b4f36"></div>', 26, 20, 2);
		piece(lane, pix(["kkkkkkkkk.", "kbbbbbbbbk", "kbbbbbbbbk", "kbbbbbbbbk", "kkkkkkkkkk"], { k: K, b: "#3c6fb5" }, 2), 16, 52, 2);
		const flag = piece(lane, '<div style="width:3px;height:10px;background:#d8432f;transform-origin:50% 100%"></div><div style="position:absolute;top:0;left:3px;width:5px;height:4px;background:#d8432f"></div>', 34, 58, 2);
		// a sprinkler ticking across the lawn
		piece(lane, pix([".kk.", "kggk"], { k: K, g: "#7a7f84" }, 2), 150, 18, 2);
		let sp = 0, dirn = 1;
		setInterval(() => { sp += dirn * 0.12; if (Math.abs(sp) > 1) dirn = -dirn;
			bits(lane, 154, 2, ["#9fd3f5", "#cfe9fb"], 2, 120 * sp + rnd(-10, 10), 60, 600); }, 70);
		return {
			// the paperboy rides by on the far side and throws the paper: where
			// it leaves his hand
			paperboy() {
				const b = piece(lane, pix(BIKE, { h: "#d8432f", f: "#e8b98f", b: "#3a7bd5", j: "#3a3533", k: K }, 3), 0, 70, 1);
				// across at 0.09 px a ms, the bike a pixel up and down every 6 px
				// (one animation each, run by the web view, not a frame at a time
				// here: a moved left restyles and lays out the lane each frame)
				const ms = (540 + 40) / 0.09;
				b.animate([{ transform: "translateX(540px)" }, { transform: "translateX(-40px)" }], { duration: ms, easing: "linear" }).finished.then(() => b.remove(), () => {});
				b.firstElementChild.animate([{ transform: "translateY(0)" }, { transform: "translateY(-1px)" }], { duration: 12 / 0.09, iterations: Infinity, easing: "steps(2, jump-none)" });
				return new Promise((res) => setTimeout(() => res({ x: 400 + 6, y: 50 }), (540 - 400) / 0.09));
			},
			// the thump: the birds take off and come back later; the flag pops up
			thump() {
				flag.firstChild.animate([{ transform: "rotate(-90deg)" }, { transform: "rotate(0)" }], { duration: 300, fill: "forwards" });
				for (const b of birds) {
					b.away = true;
					b.animate([{ transform: "translate(0,0)" }, { transform: "translate(" + rnd(-200, 200) + "px,-80px)" }], { duration: 900, fill: "forwards" });
					setTimeout(() => { b.animate([{ transform: "translate(" + rnd(-200, 200) + "px,-80px)" }, { transform: "translate(0,0)" }], { duration: 1200, fill: "forwards" }); b.away = false; }, rnd(6000, 11000));
				}
			},
			tick(z) {
				// the cat watches him: it turns to face him
				cat.style.transform = z.x > 400 ? "scaleX(-1)" : "";
			},
		};
	}

	// ---- 2 · The yard, the house behind ----------------------------------------
	function boneBg(lane) {
		sky(lane, "#6fb2ea 0%,#a9d4f2 60%,#d9eef7 100%");
		for (let i = 0; i < 3; i++) cross(piece(lane, pix(CLOUD, { w: "#ffffff", s: "#dde6ee" }, 3), 0, 150 + i * 12, 0), -80, 540, rnd(50000, 80000), rnd(0, 50000));
		// a plane, far up, its trail
		const plane = piece(lane, '<div style="width:60px;height:2px;background:linear-gradient(90deg,#fff0,#ffffffcc)"></div><div style="position:absolute;left:58px;top:-1px;width:6px;height:3px;background:#dfe3e8"></div>', 0, Math.min(182, lane.clientHeight - 18), 0);
		cross(plane, -80, 560, 45000, rnd(0, 45000));
		// the house
		const house = '<svg width="220" height="150" shape-rendering="crispEdges">'
			+ '<rect x="150" y="8" width="16" height="34" fill="#8b4e3c"/><rect x="148" y="6" width="20" height="5" fill="#6f3d2f"/>'
			+ '<polygon points="0,62 110,10 220,62" fill="#7a3f33"/><polygon points="10,62 110,16 210,62" fill="#9d5240"/>'
			+ '<rect x="16" y="62" width="188" height="88" fill="#f1e2b8"/>'
			+ [0, 1, 2, 3, 4, 5, 6, 7].map((i) => '<rect x="16" y="' + (66 + i * 11) + '" width="188" height="1" fill="#dcc999"/>').join("")
			+ '<rect x="94" y="96" width="30" height="54" fill="#5b7f4d"/><rect x="118" y="122" width="3" height="3" fill="#e8c55a"/>'
			+ '<rect x="34" y="84" width="38" height="30" fill="#2b2d2c"/><rect x="37" y="87" width="32" height="24" fill="#bfe0ef"/><rect x="52" y="87" width="2" height="24" fill="#2b2d2c"/>'
			+ '<rect x="146" y="84" width="38" height="30" fill="#2b2d2c"/><rect x="149" y="87" width="32" height="24" fill="#ffe7a8"/><rect x="164" y="87" width="2" height="24" fill="#2b2d2c"/>'
			+ '<rect x="30" y="114" width="46" height="8" fill="#8a5a2b"/><rect x="32" y="110" width="6" height="5" fill="#e0566a"/><rect x="44" y="110" width="6" height="5" fill="#f2c94c"/><rect x="58" y="110" width="6" height="5" fill="#e0566a"/></svg>';
		piece(lane, house, 150, 36, 0);
		// the cat in the left window, its eyes on him; the curtain in the right
		const eyes = piece(lane, '<div style="width:12px;height:10px;background:#3a3533;border-radius:5px 5px 0 0"></div>'
			+ '<i style="position:absolute;top:4px;left:2px;width:2px;height:2px;background:#d6e36a"></i><i style="position:absolute;top:4px;left:7px;width:2px;height:2px;background:#d6e36a"></i>', 193, 75, 0);
		const curtain = piece(lane, '<div style="width:14px;height:24px;background:#e0566a99"></div>', 299, 72, 0);
		curtain.animate([{ transform: "scaleX(1)" }, { transform: "scaleX(.4)" }, { transform: "scaleX(.4)" }, { transform: "scaleX(1)" }], { duration: 9000, iterations: Infinity, transformOrigin: "100% 50%" });
		curtain.firstChild.style.transformOrigin = "0 50%";
		// chimney smoke
		setInterval(() => {
			const s = piece(lane, '<div style="width:10px;height:10px;border-radius:50%;background:#e6e9ecaa"></div>', 302, 180, 0);
			s.animate([{ transform: "translate(0,0) scale(.6)", opacity: 1 }, { transform: "translate(" + rnd(14, 34) + "px,-40px) scale(1.8)", opacity: 0 }], { duration: 3200 }).onfinish = () => s.remove();
		}, 700);
		// the picket fence, flowers along it, a squirrel on top
		piece(lane, '<svg width="520" height="40" shape-rendering="crispEdges"><rect y="14" width="520" height="4" fill="#a87f55"/><rect y="28" width="520" height="4" fill="#a87f55"/>'
			+ Array.from({ length: 40 }, (_, i) => '<polygon points="' + (i * 13) + ',40 ' + (i * 13) + ',6 ' + (i * 13 + 4) + ',0 ' + (i * 13 + 8) + ',6 ' + (i * 13 + 8) + ',40" fill="#c49a6c"/>').join("")
			+ "</svg>", 0, 20, 1);
		for (let x = 6; x < 520; x += rnd(18, 30)) bob(piece(lane, pix(FLOWER(["#e0566a", "#f2c94c", "#9b7be0", "#ffffff"][Math.floor(rnd(0, 4))]), { y: "#f2c94c", g: "#4d8a35" }, 2), x, 20, 2), 1, rnd(2000, 3500), 6);
		const sq = piece(lane, pix(SQUIRREL, { r: "#a8642e", k: K }, 2), -30, 60, 1);
		quiet((async function squirrel() {
			for (;;) {
				await later(rnd(6000, 12000));
				const dir = Math.random() < 0.5 ? 1 : -1;
				let x = dir > 0 ? -20 : 540;
				sq.style.transform = dir < 0 ? "scaleX(-1)" : "";
				while (dir > 0 ? x < 540 : x > -20) {
					x += dir * 4; sq.style.left = x + "px"; sq.style.bottom = (60 + (Math.floor(x / 8) % 2) * 2) + "px";
					// a stop half way, a look at the dog, a flick of the tail
					if (Math.abs(x - 260) < 3) { await later(1400); }
					await later(30);
				}
			}
		})());
		// the tree, its canopy swaying, leaves coming down
		const tree = piece(lane, '<div style="position:absolute;left:34px;bottom:0;width:16px;height:90px;background:#6b4a2e"></div>'
			+ '<div class="canopy" style="position:absolute;left:0;bottom:70px;width:86px;height:70px;border-radius:44% 48% 40% 46%;background:radial-gradient(circle at 35% 35%,#7ec04f,#4f8f32 70%);box-shadow:inset -8px -6px 0 #3f7a28"></div>', 8, 20, 2);
		tree.querySelector(".canopy").animate([{ transform: "rotate(-2deg)" }, { transform: "rotate(2deg)" }, { transform: "rotate(-2deg)" }], { duration: 4000, iterations: Infinity });
		tree.querySelector(".canopy").style.transformOrigin = "50% 100%";
		setInterval(() => {
			const l = piece(lane, pix(LEAF, { g: ["#d9a521", "#c9682e", "#7ec04f"][Math.floor(rnd(0, 3))] }, 2), rnd(14, 90), 150, 3);
			l.animate([{ transform: "translate(0,0) rotate(0)" }, { transform: "translate(" + rnd(-10, 40) + "px,60px) rotate(180deg)" }, { transform: "translate(" + rnd(0, 50) + "px,128px) rotate(320deg)" }],
				{ duration: rnd(4000, 6500), easing: "ease-in", fill: "forwards" }).onfinish = () => setTimeout(() => l.remove(), 4000);
		}, 1400);
		// his own kennel, with his name over the door, and his bowl
		piece(lane, '<svg width="70" height="64" shape-rendering="crispEdges"><polygon points="0,24 35,0 70,24" fill="#3d6fb3"/><rect x="5" y="24" width="60" height="40" fill="#c77d3e"/>'
			+ '<rect x="5" y="24" width="60" height="3" fill="#a9652e"/><rect x="22" y="36" width="26" height="28" rx="12" fill="#2b2316"/><rect x="18" y="27" width="34" height="7" fill="#f7f4ea"/>'
			+ '<text x="35" y="33" font-size="6" font-family="monospace" font-weight="bold" fill="#2b2d2c" text-anchor="middle">ZYPER</text></svg>', 440, 20, 2);
		piece(lane, pix(["kkkkkkkk", ".kLLLLk.", "..kkkk.."], { k: K, L: "#bef23c" }, 2), 420, 18, 2);
		// a bird bath, a bird splashing in it now and then
		piece(lane, '<svg width="34" height="40" shape-rendering="crispEdges"><rect x="14" y="10" width="6" height="30" fill="#b8b4aa"/><rect x="0" y="4" width="34" height="8" fill="#c9c5bb"/><rect x="3" y="4" width="28" height="3" fill="#8fd0f0"/></svg>', 120, 20, 1);
		const bb = piece(lane, pix(PERCH, { b: "#5a7fc0", o: "#f0f0f0", y: "#d79a2a" }, 2), 128, 64, 1);
		setInterval(() => { bb.animate([{ transform: "translateY(0)" }, { transform: "translateY(-6px)" }, { transform: "translateY(0)" }], 300);
			bits(lane, 135, 42, ["#8fd0f0", "#cfe9fb"], 4, 40, 40, 500); }, 2600);
		// a butterfly wandering
		const bf = piece(lane, pix(BUTTER, { o: "#f28c28", k: K }, 3), 100, 90, 3);
		let fx = 100, fy = 90, t = 0;
		setInterval(() => { t++; fx += Math.sin(t / 17) * 2 + 0.6; fy = 80 + Math.sin(t / 9) * 18; if (fx > 540) fx = -20;
			bf.style.left = fx + "px"; bf.style.bottom = fy + "px"; bf.innerHTML = pix(t % 4 < 2 ? BUTTER : BUTTER2, { o: "#f28c28", k: K }, 3); }, 60);
		// the grass
		piece(lane, '<svg width="520" height="22" shape-rendering="crispEdges"><rect width="520" height="22" fill="#5f9a3c"/><rect width="520" height="3" fill="#7bb84f"/></svg>', 0, 0, 1);
		for (let x = 4; x < 520; x += rnd(20, 34)) piece(lane, pix(TUFT, { g: "#4d8a35" }, 2), x, 18, 1);
		return {
			tick(z) {
				// the cat in the window follows him with its eyes
				const off = Math.max(-2, Math.min(2, (z.x - 210) / 60));
				for (const i of eyes.querySelectorAll("i")) i.style.transform = "translateX(" + off + "px)";
			},
		};
	}

	// ---- 3 · The city street at dusk --------------------------------------------
	function hydrantBg(lane) {
		sky(lane, "#2c2f5e 0%,#5b4f8a 40%,#c46f7a 75%,#f2a66a 100%");
		for (let i = 0; i < 14; i++) {
			const s = piece(lane, '<div style="width:2px;height:2px;background:#fff8d8"></div>', rnd(0, 520), rnd(150, 196), 0);
			s.animate([{ opacity: 0.2 }, { opacity: 1 }, { opacity: 0.2 }], { duration: rnd(1500, 4000), iterations: Infinity, delay: -rnd(0, 4000) });
		}
		// the skyline, far, windows coming on and going off
		const far = document.createElement("div"); far.className = "bg"; far.style.cssText = "position:absolute;left:0;bottom:56px;z-index:0;width:520px;height:120px";
		const wins = [];
		for (let x = 0; x < 520;) {
			const w = rnd(26, 48), h = rnd(40, 118);
			const b = document.createElement("div"); b.style.cssText = "position:absolute;bottom:0;left:" + x + "px;width:" + w + "px;height:" + h + "px;background:#33365a";
			for (let wy = 8; wy < h - 6; wy += 9) for (let wx = 4; wx < w - 5; wx += 8) {
				const win = document.createElement("i"); win.style.cssText = "position:absolute;left:" + wx + "px;bottom:" + wy + "px;width:4px;height:4px;background:" + (Math.random() < 0.35 ? "#ffd977" : "#3e4270");
				b.append(win); wins.push(win);
			}
			if (Math.random() < 0.3) { const a = document.createElement("i"); a.style.cssText = "position:absolute;left:" + (w / 2) + "px;top:-12px;width:2px;height:12px;background:#33365a"; b.append(a);
				const red = document.createElement("i"); red.style.cssText = "position:absolute;left:" + (w / 2 - 1) + "px;top:-14px;width:4px;height:3px;background:#ff5a4a"; b.append(red);
				red.animate([{ opacity: 1 }, { opacity: 0.1 }], { duration: 1000, iterations: Infinity, direction: "alternate" }); }
			far.append(b); x += w + rnd(2, 8);
		}
		lane.append(far);
		setInterval(() => { const w = wins[Math.floor(Math.random() * wins.length)]; w.style.background = w.style.background.includes("255, 217") || w.style.background === "#ffd977" ? "#3e4270" : "#ffd977"; }, 250);
		// the shop on this side: its awning and its neon sign, flickering
		piece(lane, '<svg width="190" height="90" shape-rendering="crispEdges"><rect width="190" height="90" fill="#7a3b33"/>'
			+ Array.from({ length: 9 }, (_, j) => Array.from({ length: 12 }, (_, i) => '<rect x="' + (i * 16 + (j % 2) * 8) + '" y="' + (j * 10) + '" width="15" height="9" fill="#8a4339"/>').join("")).join("")
			+ '<rect x="14" y="40" width="74" height="50" fill="#2b2d2c"/><rect x="17" y="43" width="68" height="44" fill="#f3d38a"/><rect x="104" y="44" width="28" height="46" fill="#3b2a22"/>'
			+ '<rect x="150" y="40" width="30" height="50" fill="#2b2d2c"/><rect x="153" y="43" width="24" height="44" fill="#f3d38a"/>'
			+ Array.from({ length: 10 }, (_, i) => '<rect x="' + (8 + i * 18) + '" y="26" width="18" height="10" fill="' + (i % 2 ? "#f7f4ea" : "#3a8f6a") + '"/>').join("")
			+ '<rect x="22" y="70" width="10" height="17" fill="#c78a4a"/><rect x="40" y="76" width="12" height="11" fill="#e0e0e0"/></svg>', 0, 56, 1);
		const neon = piece(lane, '<div style="font:700 12px/1 monospace;color:#7dfcff;text-shadow:0 0 6px #3df0ff,0 0 12px #3df0ff;letter-spacing:1px">BONES&amp;CO</div>', 48, 134, 2);
		quiet((async function flicker() { for (;;) { await later(rnd(2000, 6000)); for (let k = 0; k < 4; k++) { neon.style.opacity = 0.2; await later(70); neon.style.opacity = 1; await later(90); } } })());
		// a street lamp, its glow; a traffic light changing
		piece(lane, '<div style="width:5px;height:126px;background:#3a3d44"></div><div style="position:absolute;top:0;left:0;width:22px;height:5px;background:#3a3d44"></div>'
			+ '<div style="position:absolute;top:5px;left:16px;width:8px;height:5px;background:#ffe9a0"></div>', 230, 20, 3);
		const glow = piece(lane, '<div style="width:110px;height:110px;border-radius:50%;background:radial-gradient(circle,#ffe9a055,#ffe9a000 70%)"></div>', 197, 80, 3);
		glow.animate([{ opacity: 1 }, { opacity: 0.85 }, { opacity: 1 }], { duration: 300, iterations: Infinity });
		piece(lane, '<div style="width:4px;height:60px;background:#3a3d44;margin-left:4px"></div>', 470, 20, 1);
		const tl = piece(lane, '<div style="width:12px;height:30px;background:#22252a;border-radius:3px;padding:2px 3px;display:flex;flex-direction:column;gap:2px">'
			+ '<i style="width:6px;height:6px;border-radius:50%"></i><i style="width:6px;height:6px;border-radius:50%"></i><i style="width:6px;height:6px;border-radius:50%"></i></div>', 470, 80, 1);
		const lights = tl.querySelectorAll("i"); let ph = 0;
		const light = () => { lights.forEach((l, i) => l.style.background = i === ph ? ["#ff5a4a", "#ffc94a", "#5ae07a"][i] : "#3a3d44"); };
		light(); setInterval(() => { ph = (ph + 2) % 3; light(); }, 3500);
		// the road behind the curb, cars both ways, a bus now and then
		piece(lane, '<svg width="520" height="40" shape-rendering="crispEdges"><rect width="520" height="40" fill="#3b3e45"/>'
			+ Array.from({ length: 13 }, (_, i) => '<rect x="' + (i * 42) + '" y="19" width="22" height="2" fill="#d9d2a0"/>').join("") + "</svg>", 0, 34, 1);
		const COLORS = ["#d8432f", "#3a7bd5", "#f2c94c", "#e8e4d6", "#4aa36c", "#9b7be0"];
		quiet((async function traffic() {
			for (;;) {
				await later(rnd(1200, 3500));
				const back = Math.random() < 0.5, bus = Math.random() < 0.15;
				const c = COLORS[Math.floor(rnd(0, COLORS.length))];
				const html = pix(bus ? BUS : CAR, { k: K, g: "#9fc6dc", C: c, Y: "#f2b23a", t: "#555", y: "#fff3b0" }, back ? 2.4 : 3);
				const car = piece(lane, html, 0, back ? 56 : 36, back ? 1 : 2);
				// headlights at dusk
				car.insertAdjacentHTML("beforeend", '<div style="position:absolute;right:-30px;bottom:6px;width:34px;height:8px;background:linear-gradient(90deg,#fff3b088,#fff3b000)"></div>');
				const w = bus ? 105 : 62, ms = (bus ? 9000 : rnd(3500, 5500)) * (back ? 1.3 : 1);
				car.animate(back
					? [{ transform: "translateX(560px) scaleX(-1)" }, { transform: "translateX(" + (-w - 40) + "px) scaleX(-1)" }]
					: [{ transform: "translateX(" + (-w - 40) + "px)" }, { transform: "translateX(560px)" }], { duration: ms }).onfinish = () => car.remove();
			}
		})());
		// the curb and the sidewalk he walks on, a manhole letting off steam
		piece(lane, '<svg width="520" height="36" shape-rendering="crispEdges"><rect width="520" height="36" fill="#8d9097"/><rect width="520" height="4" fill="#c3c6cc"/><rect y="4" width="520" height="2" fill="#6f7279"/>'
			+ Array.from({ length: 14 }, (_, i) => '<rect x="' + (i * 40 + (i % 2) * 6) + '" y="6" width="1" height="30" fill="#777a80"/>').join("") + "</svg>", 0, 0, 2);
		setInterval(() => {
			const s = piece(lane, '<div style="width:14px;height:10px;border-radius:50%;background:#d6d8e0"></div>', 160, 50, 2);
			s.animate([{ transform: "translate(0,0) scale(.5)", opacity: 0.8 }, { transform: "translate(" + rnd(-10, 10) + "px,-50px) scale(2)", opacity: 0 }], { duration: 2400 }).onfinish = () => s.remove();
		}, 500);
		// pigeons on the sidewalk, pecking; they scatter when he comes close
		const pigeons = [70, 100, 430].map((x) => { const p = piece(lane, pix(PIGEON, { g: "#8a8fa8", k: K, w: "#e0e0e0", y: "#d79a2a" }, 2), x, 16, 4); p.x = x; return p; });
		setInterval(() => { for (const p of pigeons) if (!p.away) p.innerHTML = pix(Math.random() < 0.4 ? PECK : PIGEON, { g: "#8a8fa8", k: K, w: "#e0e0e0", y: "#d79a2a" }, 2); }, 400);
		// a page of yesterday's paper, blowing along the street
		const page = piece(lane, '<div style="width:12px;height:9px;background:#e9e4d6;outline:1px solid #b9b3a3"></div>', 0, 22, 3);
		page.animate([{ transform: "translate(-30px,0) rotate(0)" }, { transform: "translate(160px,-8px) rotate(200deg)" }, { transform: "translate(300px,4px) rotate(380deg)" }, { transform: "translate(560px,-4px) rotate(600deg)" }],
			{ duration: 14000, iterations: Infinity });
		return {
			tick(z) {
				for (const p of pigeons) {
					if (!p.away && Math.abs(z.x - p.x) < 80 && ["run", "sniff", "prance", "shake", "walk"].includes(z.pose)) {
						p.away = true;
						const a = p.animate([{ transform: "translate(0,0)" }, { transform: "translate(" + (p.x < z.x ? -120 : 120) + "px,-150px)" }], { duration: 900, fill: "forwards" });
						p.innerHTML = pix(BIRD_UP, { k: "#8a8fa8" }, 3);
						setTimeout(() => { a.reverse(); a.onfinish = () => { p.away = false; }; }, rnd(7000, 12000));
					}
				}
			},
		};
	}

	// ---- 4 · The meadow ---------------------------------------------------------
	function sockBg(lane) {
		sky(lane, "#87c6f0 0%,#bfe2f5 60%,#e9f5e6 100%");
		piece(lane, '<div style="width:28px;height:28px;border-radius:50%;background:#fff3b8;box-shadow:0 0 24px 8px #fff3b866"></div>', 440, 158, 0);
		for (let i = 0; i < 3; i++) cross(piece(lane, pix(CLOUD, { w: "#ffffff", s: "#e2ebf2" }, 3), 0, 146 + i * 14, 0), -80, 540, rnd(60000, 90000), rnd(0, 60000));
		// mountains, far and hazy, then nearer
		piece(lane, '<svg width="520" height="110"><polygon points="0,110 60,40 110,80 170,20 240,90 300,34 370,86 430,30 520,96 520,110" fill="#a9c3d8"/>'
			+ '<polygon points="160,30 170,20 180,30 174,28 168,32" fill="#f5f8fb"/><polygon points="292,42 300,34 308,42 302,40 297,44" fill="#f5f8fb"/><polygon points="422,38 430,30 438,38 433,36 427,40" fill="#f5f8fb"/>'
			+ '<polygon points="0,110 80,64 150,96 230,56 330,100 420,62 520,104 520,110" fill="#7fa7a0"/></svg>', 0, 40, 0);
		// birds in a V, crossing high up
		quiet((async function geese() { for (;;) { await later(rnd(8000, 15000));
			const v = piece(lane, [0, 1, 2, 3, 4].map((i) => '<div style="position:absolute;left:' + (i * 10) + "px;top:" + Math.abs(i - 2) * 6 + 'px">' + pix(BIRD_UP, { k: "#3d4a55" }, 2) + "</div>").join(""), 0, Math.min(170, lane.clientHeight - 30), 0);
			v.style.width = "60px";
			const fl = setInterval(() => v.querySelectorAll("div").forEach((d, i) => d.innerHTML = pix((Date.now() / 200 + i) % 2 < 1 ? BIRD_UP : BIRD_DOWN, { k: "#3d4a55" }, 2)), 200);
			v.animate([{ transform: "translateX(560px)" }, { transform: "translateX(-80px)" }], { duration: 16000 }).onfinish = () => { clearInterval(fl); v.remove(); };
		} })());
		// pines in the middle distance
		const pine = (h) => '<svg width="' + h * 0.6 + '" height="' + h + '" shape-rendering="crispEdges">' + [0, 1, 2].map((k) =>
			'<polygon points="' + (h * 0.3) + "," + (k * h * 0.22) + " " + (h * 0.06) + "," + (k * h * 0.22 + h * 0.4) + " " + (h * 0.54) + "," + (k * h * 0.22 + h * 0.4) + '" fill="' + ["#3f7a4a", "#376d42", "#2f5f3a"][k] + '"/>').join("")
			+ '<rect x="' + (h * 0.27) + '" y="' + (h * 0.84) + '" width="' + (h * 0.06) + '" height="' + (h * 0.16) + '" fill="#5a3f2a"/></svg>';
		for (const [x, h] of [[10, 70], [44, 54], [140, 60], [190, 48]]) piece(lane, pine(h), x, 34, 0);
		// a pond: ripples, a frog that hops in now and then
		piece(lane, '<div style="width:110px;height:14px;border-radius:50%;background:#5aa7c9;box-shadow:inset 0 2px 0 #3f86a8"></div>', 120, 26, 1);
		setInterval(() => { const r = piece(lane, '<div style="width:10px;height:3px;border:1px solid #c9ecf8;border-radius:50%"></div>', rnd(130, 210), 30, 1);
			r.animate([{ transform: "scale(.4)", opacity: 1 }, { transform: "scale(3)", opacity: 0 }], { duration: 2000 }).onfinish = () => r.remove(); }, 900);
		const frog = piece(lane, pix([".gg.gg.", "gkggkgg", "ggggggg", "g.ggg.g"], { g: "#5cae3a", k: K }, 2), 98, 26, 1);
		setInterval(() => { frog.animate([{ transform: "translate(0,0)" }, { transform: "translate(30px,-22px)" }, { transform: "translate(60px,0)", opacity: 0 }, { transform: "translate(0,0)", opacity: 0 }, { transform: "translate(0,0)", opacity: 1 }], { duration: 3000 }); }, 11000);
		// the clothesline's two poles, wooden T-posts standing in the grass,
		// the line from the top of one crossbar to the other
		for (const x of [216, 472]) {
			piece(lane, pix(["kkkkkkkkkkkkkk", "kwwwwwwwwwwwwk", "kkkkkwwwwkkkkk", "....kwwwwk....", "....kwwdwk...."]
				.concat(Array(52).fill("....kwwdwk....")).concat(["...kkwwdwkk...", "..kkkkkkkkkk.."]), { k: K, w: "#a87f55", d: "#7a5a3a" }, 2), x, 18, 2);
		}
		// a pair of trousers and a shirt already on the line (the sock is his)
		const pegged = piece(lane, pix(["kkkkkkkk", "kbbbbbbk", "kbbbbbbk", "kbbkkbbk", "kbbk.kbbk".slice(0, 8), "kbbk.kbk", "kkk..kkk"], { k: K, b: "#4a6fa5" }, 3), 400, 108, 1);
		bob(pegged, 1, 2600, 3);
		const shirt = piece(lane, pix(["kkk..kkk", "kwwkkwwk", "kwwwwwwk", ".kwwwwk.", ".kwwwwk.", ".kkkkkk."], { k: K, w: "#f2c94c" }, 3), 270, 112, 1);
		bob(shirt, 1, 2300, -3);
		// flowers, a bee going from one to the next (from the hive)
		const flowers = [];
		for (let x = 4; x < 520; x += rnd(16, 26)) { const f = piece(lane, pix(FLOWER(["#e0566a", "#f2c94c", "#9b7be0", "#ffffff", "#f28c28"][Math.floor(rnd(0, 5))]), { y: "#f2c94c", g: "#4d8a35" }, 2), x, 20, 3);
			bob(f, 1, rnd(2000, 3500), 8); flowers.push(x); }
		const bee = piece(lane, pix(BEE, { w: "#e6f4ff", y: "#f2c94c", k: K }, 2), 50, 40, 4);
		quiet((async function buzz() { let x = 50, y = 40; for (;;) { const tx = flowers[Math.floor(rnd(0, flowers.length))] + 2, ty = 32;
			const n = 40; for (let i = 0; i < n; i++) { x += (tx - x) / (n - i); y = ty + Math.sin(i / 3) * 12 * (1 - i / n) + 8; bee.style.left = x + "px"; bee.style.bottom = y + "px"; bee.style.transform = tx < x ? "scaleX(-1)" : ""; await later(40); }
			await later(rnd(600, 1500)); } })());
		// butterflies, a dragonfly darting
		for (const [c, s] of [["#f28c28", 0], ["#9fd3f5", 40]]) {
			const b = piece(lane, pix(BUTTER, { o: c, k: K }, 3), 0, 90, 4); let t = s;
			setInterval(() => { t++; b.style.left = ((t * 1.2) % 600 - 40) + "px"; b.style.bottom = (70 + Math.sin(t / 8) * 22 + Math.sin(t / 3) * 4) + "px";
				b.innerHTML = pix(t % 4 < 2 ? BUTTER : BUTTER2, { o: c, k: K }, 3); }, 60);
		}
		const dfly = piece(lane, '<div style="width:14px;height:2px;background:#3a7bd5"></div><div style="position:absolute;left:4px;top:-3px;width:6px;height:8px;border-left:2px solid #cfe9fb88;border-right:2px solid #cfe9fb88"></div>', 300, 60, 4);
		quiet((async function dart() { for (;;) { await later(rnd(800, 2500)); dfly.animate([{ transform: "translate(0,0)" }, { transform: "translate(" + rnd(-80, 80) + "px," + rnd(-30, 30) + "px)" }], { duration: 180, fill: "forwards", composite: "accumulate" }); } })());
		// a rabbit across the far meadow now and then, stopping to look
		const rab = piece(lane, pix(RABBIT, { w: "#d8cbb8", k: K }, 2), -20, 40, 0);
		quiet((async function hop() { for (;;) { await later(rnd(9000, 16000)); let x = 540;
			while (x > -30) { for (let k = 0; k < 6; k++) { x -= 3; rab.style.left = x + "px"; rab.style.bottom = (40 + Math.sin(k / 5 * Math.PI) * 6) + "px"; await later(40); }
				if (Math.abs(x - 330) < 10) await later(2000); } } })());
		// fireflies come out while he sleeps
		const flies = [];
		// the meadow
		piece(lane, '<svg width="520" height="22" shape-rendering="crispEdges"><rect width="520" height="22" fill="#6aa843"/><rect width="520" height="3" fill="#86c457"/></svg>', 0, 0, 2);
		for (let x = 2; x < 520; x += rnd(14, 24)) bob(piece(lane, pix(TUFT, { g: "#4f8f32" }, 2), x, 18, 2), 1, rnd(1800, 3000), 10);
		const dusk = piece(lane, '<div style="width:520px;height:200px;background:#1a2340"></div>', 0, 0, 6);
		dusk.style.opacity = 0; dusk.style.pointerEvents = "none"; dusk.style.transition = "opacity 2s";
		return {
			tick(z) {
				const asleep = z.pose === "sleep" || z.pose === "tired";
				dusk.style.opacity = asleep ? 0.45 : 0;
				if (asleep && flies.length < 8) {
					const f = piece(lane, '<div style="width:3px;height:3px;border-radius:50%;background:#e8ff7a;box-shadow:0 0 6px 2px #e8ff7a"></div>', rnd(40, 480), rnd(30, 140), 7);
					f.animate([{ transform: "translate(0,0)", opacity: 0.2 }, { transform: "translate(" + rnd(-20, 20) + "px," + rnd(-15, 15) + "px)", opacity: 1 }, { transform: "translate(0,0)", opacity: 0.2 }],
						{ duration: rnd(1500, 2500), iterations: Infinity });
					flies.push(f);
				}
				if (!asleep) while (flies.length) flies.pop().remove();
			},
		};
	}


	const CELL = 2.5, GROUND = 20;
	const N = { walk: 12, run: 8, jump: 8, wag: 6, dig: 6, sleep: 6, tired: 6, fly: 6, sniff: 12, bow: 6, kick: 6, shake: 6, yawn: 6, crawl: 8, look: 6, prance: 12,
		"carry-bone": 12, "carry-paper": 12, "carry-sock": 12, "carry-boot": 12, "dash-sock": 8 };
	const box = SCENE_BOX;
	const wait = (ms) => new Promise((r) => setTimeout(r, ms));
	async function sizes() {
		const names = Object.keys(N).map((n) => n + "-0").concat(["prop-bone", "prop-paper", "prop-sock", "prop-boot", "prop-hydrant"]);
		await Promise.all(names.map(async (n) => {
			const t = await fetch("zyper/" + n + ".svg").then((r) => r.text());
			const v = t.match(/viewBox="0 0 (\d+) (\d+)"/);
			box[n.replace(/-0$/, "").replace(/^prop-/, "")] = [+v[1], +v[2]];
		}));
	}
	function img(lane, src, w, h) {
		const i = new Image(); i.className = "sp"; i.src = src; i.style.width = w + "px"; i.style.height = h + "px"; lane.append(i); return i;
	}
	function prop(lane, name) { const [w, h] = box[name]; return img(lane, "zyper/prop-" + name + ".svg", w * CELL, h * CELL); }
	function at(el, x, y, rot = 0, flip = false) { el.style.left = x + "px"; el.style.bottom = (GROUND + y) + "px"; el.style.transform = (flip ? "scaleX(-1) " : "") + (rot ? "rotate(" + rot + "deg)" : ""); }

	// Zyper: x is his middle, dir 1 facing right
	class Dog {
		constructor(lane) { this.lane = lane; this.el = img(lane, "", 10, 10); this.x = 80; this.y = 0; this.dir = 1; this.pose = "wag"; this.f = 0; this.el.style.zIndex = 5; lane.dog = this; }
		put(pose, f) {
			this.pose = pose; this.f = f;
			const [w, h] = box[pose];
			this.w = w * CELL;
			this.el.src = "zyper/" + pose + "-" + (f % N[pose]) + ".svg";
			// (its size set only when it changes: each set restyles it)
			const size = this.w + "x" + h;
			if (this.size !== size) { this.size = size; this.el.style.width = this.w + "px"; this.el.style.height = h * CELL + "px"; }
			at(this.el, this.x - this.w / 2, this.y, 0, this.dir < 0);
		}
		async play(pose, frames, ms) { for (let f = 0; f < frames; f++) { this.put(pose, f); await wait(ms); } }
		async go(pose, to, speed, ms) {
			this.dir = to > this.x ? 1 : -1;
			for (let f = 0; Math.abs(to - this.x) > speed; f++) { this.x += this.dir * speed; const s = zyStep(pose, (f + 1) * speed / CELL); this.put(pose, s === null ? f : s); await wait(ms); }
			this.x = to; this.put(pose, 0);
		}
		// a jump that carries him to `to` over its frames (a jump in place, then a move, was a cut)
		async leap(to, frames, ms, from = 0) {
			const x0 = this.x;
			for (let f = from; f < frames; f++) { this.x = x0 + (to - x0) * (f - from + 1) / (frames - from); this.put("jump", f); await wait(ms); }
		}
		turn() { this.dir = -this.dir; this.put(this.pose, this.f); }
		mouth() { return this.x + this.dir * (this.w / 2 - 6); }
	}
	function bits(lane, x, y, colors, n, spread, up, life = 700) {
		for (let k = 0; k < n; k++) {
			const b = document.createElement("div"); b.className = "bit"; b.style.background = colors[k % colors.length]; lane.append(b);
			const vx = (Math.random() - 0.5) * spread, vy = up * (0.6 + Math.random() * 0.6);
			// its arc and fade as one animation, run by the web view (each
			// step moved here was the lane restyled and laid out again)
			at(b, x, y);
			const frames = [];
			for (let i = 0; i <= 16; i++) {
				const t = i / 16, dy = Math.max(0, y + vy * t - 140 * t * t) - y;
				frames.push({ transform: "translate(" + vx * t + "px," + -dy + "px)", opacity: 1 - t * t });
			}
			b.animate(frames, { duration: life, easing: "linear" }).finished.then(() => b.remove(), () => {});
		}
	}

	// 1 · The morning paper
	async function paperScene(lane) {
		const z = new Dog(lane); z.x = 90; let scrap = null, ride = 0, round = 0;
		const HEAD = ["%w% %p% DOWNLOADED", "EXTRA! STILL DOWNLOADING: %p%", "LOCAL DOG EATS NEWS · %p%"];
		for (;;) {
			if (!roundOn()) { clearInterval(ride); return; }
			await z.play("wag", 12, 110);
			// thrown in from off the lane, spinning, bounces twice
			// the paperboy rides by and throws it
			const from = await lane.bg.paperboy();
			const p = prop(lane, "paper"); p.style.zIndex = 4; let x = from.x, y = from.y, vx = -2.6, vy = 3.5, r = 0;
			while (y > 0 || vy > 0) { x += vx; vy -= 0.45; y = Math.max(0, y + vy); r -= 22; at(p, x, y, r); await wait(16); }
			bits(lane, x + 10, 0, ["#5c605a"], 5, 40, 30); lane.bg.thump();
			for (const h of [10, 4]) { for (let t = 0; t <= 1; t += 0.1) { at(p, x -= 1, h * Math.sin(Math.PI * t), r -= 6); await wait(16); } }
			at(p, x, 0, 0);
			await z.play("look", 6, 90);
			// last round's scrap, shaken off as he bows: it flutters down and fades (it had hung in the air as he
			// ran off, its ride ended with the round, the user, 2026-12-21)
			if (scrap) { clearInterval(ride); flutter(scrap); scrap = null; }
			await z.play("bow", 12, 70);
			z.dir = 1; await z.go("run", x - 30, 9, 40);
			p.remove();
			z.turn(); await z.go("carry-paper", 210, 3.5, 70);
			// dropped: it unrolls to today's headline
			const flat = document.createElement("div"); flat.className = "paper-flat";
			flat.innerHTML = "<b>THE DAILY BARK</b><em></em><i></i><i style='width:70%'></i><i style='width:85%'></i>";
			// in front of him, as he faces it
			z.x = 210; z.dir = -1; z.put("look", 0);
			lane.append(flat); flat.style.left = "12px";
			const head = HEAD[round % HEAD.length];
			for (let s = 0.1; s <= 1; s += 0.1) { flat.style.transform = "scaleY(" + s + ")"; await wait(30); }
			for (let k = 0; k < 30; k++) { flat.querySelector("em").textContent = head.replace("%w%", ctl.what).replace("%p%", ctl.pct + "%"); await wait(100); if (k === 8) await z.play("look", 6, 90); }
			// the trouble: grabbed by a corner and shaken to confetti
			await z.go("walk", 150, 3, 90);
			z.dir = -1; z.put("shake", 0);
			for (let k = 0; k < 14; k++) { z.put("shake", k); flat.style.transform = "rotate(" + (k % 2 ? 6 : -6) + "deg)"; if (k > 5) bits(lane, 60, 30, ["#e9e4d6", "#b9b3a3", "#222"], 3, 160, 90); await wait(60); }
			flat.remove();
			// innocent, a scrap left on his head
			{ scrap = document.createElement("div"); scrap.className = "bit"; scrap.style.cssText += "width:9px;height:6px;background:#e9e4d6;outline:2px solid #2b2d2c;z-index:3"; lane.append(scrap); }
			// the scrap rides on his head, wherever he goes
			const s = scrap; ride = setInterval(() => at(s, z.x + z.dir * 26 - 4, z.pose === "look" ? 104 : 96, -14 * z.dir), 30);
			z.dir = 1; z.put("look", 0);
			await z.play("look", 12, 100);
			await z.go("walk", 90, 3, 100);
			round++;
		}
		// down from where it was, swaying side to side as paper falls, then gone
		async function flutter(el) {
			const x0 = parseFloat(el.style.left), y0 = parseFloat(el.style.bottom) - GROUND;
			for (let k = 0, y = y0; y > 0; k++) {
				y = Math.max(0, y - 2.2);
				at(el, x0 + 10 * Math.sin(k / 6) - k * 0.4, y, 24 * Math.sin(k / 6 + 1));
				await wait(16);
			}
			for (let o = 1; o > 0; o -= 0.08) { el.style.opacity = o; await wait(30); }
			el.remove();
		}
	}

	// 2 · Bones for later
	async function boneScene(lane) {
		const z = new Dog(lane); let n = 0, mounds = [];
		const tally = document.createElement("span"); tally.className = "tally"; lane.append(tally);
		for (;;) {
			if (!roundOn()) return;
			z.x = -70; z.dir = 1;
			await z.go("carry-bone", 170, 3.5, 75);
			await z.go("sniff", 210, 1.5, 110); z.turn(); await z.go("sniff", 190, 1.5, 110); z.turn();
			// digs: the hole under his front paws, the pile behind him
			const hole = document.createElement("div"); hole.className = "hole"; lane.append(hole);
			const pile = document.createElement("div"); pile.className = "pile"; lane.append(pile);
			// the hole under his front paws, the pile past his back end
			const hx = z.x + 40, px = z.x - z.w / 2 - 6;
			hole.style.zIndex = pile.style.zIndex = 3;
			for (let f = 0; f < 30; f++) {
				const k = f / 29; z.put("dig", f);
				hole.style.left = (hx - 18 * k) + "px"; hole.style.width = (36 * k) + "px";
				pile.style.left = (px - 16 * k) + "px"; pile.style.width = (32 * k) + "px"; pile.style.height = (16 * k) + "px";
				await wait(80);
			}
			// the bone dropped in
			z.turn(); z.x -= 0; z.put("look", 0);
			const b = prop(lane, "bone"); at(b, hx - 16, 22);
			for (let y = 22; y > -6; y -= 3) { at(b, hx - 16, y, (22 - y) * 4); await wait(30); }
			b.remove();
			// kicked back in with his hind legs: the pile flies into the hole. He walks round it to there (the user,
			// 2026-12-21: he had jumped there)
			await z.go("walk", hx + 62, 2, 90);
			z.dir = -1;
			for (let f = 0; f < 24; f++) {
				const k = 1 - f / 23; z.put("kick", f);
				if (f % 2) bits(lane, hx + 18, 6, ["#8a5a2b", "#6b431f"], 4, -60, 50, 500);
				hole.style.left = (hx - 18 * k) + "px"; hole.style.width = (36 * k) + "px";
				pile.style.left = (px - 16 * k) + "px"; pile.style.width = (32 * k) + "px"; pile.style.height = (16 * k) + "px";
				await wait(70);
			}
			hole.remove(); pile.remove();
			const mound = document.createElement("div"); mound.className = "pile"; mound.style.cssText += "width:30px;height:5px;left:" + (hx - 15) + "px"; lane.append(mound); mounds.push(mound);
			if (mounds.length > 3) mounds.shift().remove();
			// tamped down, proud (walked back to it: he had jumped there)
			await z.go("walk", hx + 20, 2, 90);
			for (let k = 0; k < 2; k++) { await z.play("jump", 8, 55); bits(lane, hx, 0, ["#8a5a2b"], 4, 50, 25); }
			await z.play("look", 12, 100);
			n++; tally.textContent = "Bones buried: " + n;
			// right off the lane, all of him (to 520, its edge, half of him had stayed as the next round began)
			z.dir = 1; await z.go("walk", 600, 3, 90);
			// he forgot: digs in the wrong place, comes up with a boot
			if (n % 2 === 0) {
				z.x = -70; z.dir = 1;
				await z.go("sniff", 320, 2.2, 90);
				const h2 = document.createElement("div"); h2.className = "hole"; lane.append(h2);
				for (let f = 0; f < 24; f++) { const k = f / 23; z.put("dig", f); h2.style.left = (z.x + 30 - 15 * k) + "px"; h2.style.width = (30 * k) + "px"; await wait(80); }
				bits(lane, z.x + 30, 4, ["#8a5a2b", "#5a3418"], 10, 80, 90);
				z.turn(); h2.remove();
				await z.play("look", 6, 90);
				await z.go("carry-boot", -80, 4, 70);
			}
		}
	}

	// 3 · Hydrant inspection
	async function hydrantScene(lane) {
		const z = new Dog(lane); let round = 0;
		const h = prop(lane, "hydrant"); h.style.zIndex = 6; const HX = 360; at(h, HX, 0);
		for (;;) {
			if (!roundOn()) return;
			z.x = -70; z.dir = 1;
			await z.go("sniff", HX - 40, 2, 100);
			await z.play("sniff", 10, 140);
			// a turn, his back end behind the hydrant
			z.turn(); await wait(200); z.turn(); await wait(200); z.turn();
			// (walked round behind it: he had jumped there)
			await z.go("walk", HX + 6, 2, 90); z.dir = -1; z.put("look", 0);
			await z.play("look", 6, 120);
			for (let k = 0; k < 7; k++) { const d = document.createElement("div"); d.className = "drop"; d.style.background = "#e6c84a"; lane.append(d);
				at(d, HX + 22 + (k % 2) * 6, 10); setTimeout(() => d.remove(), 900); await wait(160); }
			await z.play("look", 6, 120);
			// the big dirt kick, at the hydrant
			await z.go("walk", HX - 70, 2, 90); z.dir = -1;
			for (let f = 0; f < 18; f++) { z.put("kick", f); if (f % 2) bits(lane, z.x + 46, 4, ["#8a5a2b", "#6b9a3c", "#6b431f"], 4, 70, 50, 500); await wait(75); }
			round++;
			if (round % 2 === 0) {
				// the cap pops off: soaked, a shake, zoomies
				const cap = document.createElement("div"); cap.className = "bit"; cap.style.cssText += "width:12px;height:6px;background:#d8432f;outline:2px solid #2b2d2c;z-index:4"; lane.append(cap);
				let cy = 48, vy = 7; const spray = setInterval(() => bits(lane, HX + 18, 50, ["#7ec8ff", "#3a9be0"], 3, -170, 70, 600), 50);
				while (cy > -10) { cy += vy; vy -= 0.5; at(cap, HX + 12 + (48 - cy) * -0.3, Math.max(0, cy)); await wait(16); if (cy <= 0) break; }
				await z.play("look", 4, 80);
				clearInterval(spray);
				for (let k = 0; k < 16; k++) { z.put("shake", k); bits(lane, z.x, 40, ["#7ec8ff"], 3, 160, 60, 400); await wait(55); }
				z.dir = -1; await z.go("run", 30, 9, 40); z.dir = 1; await z.go("run", HX - 60, 9, 40);
				bits(lane, z.x + 30, 0, ["#5c605a"], 6, 40, 20);
				cap.remove();
			}
			z.dir = -1; await z.go("prance", -80, 3.5, 80);
		}
	}

	// 4 · The sock heist
	async function sockScene(lane) {
		const z = new Dog(lane);
		const line = document.createElement("div"); line.className = "line"; line.style.cssText += "left:222px;width:264px;bottom:134px;z-index:2"; lane.append(line);
		for (;;) {
			if (!roundOn()) return;
			const s = prop(lane, "sock"); let sw = 0;
			const swing = setInterval(() => { sw += 0.2; at(s, 340, 94, Math.sin(sw) * 8); s.style.transformOrigin = "50% 0"; }, 40);
			z.x = -60; z.dir = 1;
			await z.go("crawl", 250, 2, 110);
			await z.play("look", 6, 110);
			await z.leap(310, 8, 60);
			await z.play("look", 4, 90);
			await z.leap(340, 5, 60);
			clearInterval(swing); s.remove();
			// the line twangs
			let t = 0; const twang = setInterval(() => { t++; line.style.transform = "rotate(" + Math.sin(t) * 3 * Math.exp(-t / 8) + "deg)"; if (t > 30) clearInterval(twang); }, 30);
			for (let f = 5; f < 8; f++) { z.put("jump", f); await wait(60); }
			z.dir = -1; await z.go("dash-sock", 140, 6, 50);
			z.dir = 1; z.put("tired", 0);
			const ss = prop(lane, "sock"); at(ss, z.x + 26, 0, 90);
			const zz = document.createElement("span"); zz.className = "zz"; lane.append(zz);
			for (let k = 0; k < 24; k++) { z.put(k < 6 ? "tired" : "sleep", k); zz.textContent = "z".repeat(1 + k % 3); at(zz, z.x + 10, 70 + (k % 3) * 6); await wait(220); }
			zz.remove(); ss.remove();
			await z.play("yawn", 6, 160);
			z.dir = -1; await z.go("walk", -70, 3, 90);
		}
	}


	const BG = { paper: paperBg, bone: boneBg, hydrant: hydrantBg, sock: sockBg };
	const SCENE = { paper: paperScene, bone: boneScene, hydrant: hydrantScene, sock: sockScene };
	(sceneSizes = sceneSizes || sizes()).then(() => {
		if (!alive()) return;
		lane.bg = BG[kind](lane);
		setInterval(() => { if (lane.dog && lane.bg.tick) lane.bg.tick(lane.dog); }, 100);
		SCENE[kind](lane);
	});
}
