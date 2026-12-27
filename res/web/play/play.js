/* SPDX-License-Identifier: GPL-3.0-only */
/* A guest player of the game on the handheld, the browser half: the game's
 * picture from the handheld, and the player's pad back to it (p2d,
 * src/p2d/main.c). Player 2 on the NES; the handheld says which player.
 *
 * No framework and no build step, as the File Transfer page (res/web/app.js):
 * the handheld serves this file exactly as it is written. pad.js, loaded
 * before it, has where the pad's parts are and which buttons a finger holds,
 * as plain functions; this file draws what they say and sends the mask.
 *
 * One WebSocket, /p2ws. From the handheld, a frame as a binary message
 * (src/p2d/codec.h: 'F', the flags, the size, the frame's number, a palette
 * when one changed, then the frame's palette indices, raw-deflated and XORed
 * with the frame before unless it is a KEY), and the status as text, "S" and
 * a line of JSON: {"state":"playing","player":N,"buttons":M}, this browser
 * is player N with the game's buttons M; "taken", every player's place
 * held; "stopped", the handheld turned multiplayer off with the game going
 * on (the page keeps trying, for when it is turned on again); "ended", the
 * game's end; and on the network the handheld has joined, "pin", the game's
 * PIN asked for, "wrong" with the tries "left", "locked" (this address
 * waits 30 s) or "closed" (too many wrong PINs for this code: a new one on
 * the handheld), the PIN, below.
 * To it, binary only: 'A' and a frame's number once that frame is drawn, 'P'
 * and the buttons held, 'K' for a KEY next when it has no frame to add a
 * delta to, 'N' and the PIN's digits when it is asked for them. p2d sends a frame only while fewer than two wait
 * for their ack, and drops a guest that holds one unacked and says nothing
 * for 5 s, so every frame is acked, drawn or not: with Picture off or the
 * tab hidden, at once.
 *
 * The first thing it asks is whether the browser can unpack a frame at all
 * (raw deflate: Safari 16.4, Chrome 103). Above that question only the words
 * are put in; everything else is set up in play(), after it, so a browser too
 * old for the game is told so before anything newer than it can stop the
 * page.
 */
'use strict';

const $ = (id) => document.getElementById(id);

/* The words (t, tn) and the page's frame are frame.js's, loaded before this
 * file: the handheld's language from /i18n.js, the PIN's gate, a state that
 * takes the whole page, and the guards against a zoom. */
const { t, tn } = FRAME;
document.title = t('play.name');

/* What tools/play-check.py reads: the number of the frame last drawn and the
 * acks sent. The page itself never reads them back. */
const p2 = window.p2 = { frame: 0, acks: 0 };

const game = $('game');
const view = $('view');
const pad = $('pad');
const dpad = $('dpad');

/* ---- the status ------------------------------------------------------------ */

let state = '';                 /* connecting, playing, full, stopped or ended */

/* The status, and the tab: the player's number while it plays, the page's
 * name else */
function show(s, player) {
	state = s;
	game.dataset.state = s;
	const text = s === 'playing' ? t('play.state.player', player)
		: s === 'full' ? t('play.state.full')
		: s === 'stopped' ? t('play.state.stopped')
		: s === 'ended' ? t('play.state.ended')
		: t('play.state.connecting');
	$('state').textContent = text;
	/* A state the friend can do nothing in takes the whole page */
	const line = s === 'full' ? t('play.state.full_sub')
		: s === 'stopped' ? t('play.state.stopped_sub')
		: s === 'ended' ? t('play.state.ended_sub') : '';
	if (L) light();
	game.dataset.dot = s === 'playing' ? 'on' : s === 'connecting' ? 'wait' : s === 'stopped' ? 'off' : 'warn';
	if (line) FRAME.fullPage(text, line);
	else FRAME.clearPage();
	document.title = s === 'playing' ? text : t('play.name');
	keysLamp();
}

/* ---- the picture --------------------------------------------------------- */

const KEY = 1, PAL = 2;
const canvas = $('screen');
const ctx = canvas.getContext('2d', { alpha: false });
/* The palette as ImageData's words: R, G, B, 255 in memory */
const pal = new Uint32Array(256).fill(0xff000000);
let idx = null;                 /* the last frame's palette indices */
let iw = 0, ih = 0;             /* their size */
let image = null, words32 = null;
let pictureOn = true;

const drawing = () => pictureOn && !document.hidden;

/* Raw deflate, as the codec writes it */
async function inflate(bytes) {
	const out = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
	return new Uint8Array(await new Response(out).arrayBuffer());
}

function paint() {
	if (!image || canvas.width !== iw || canvas.height !== ih) {
		canvas.width = iw;
		canvas.height = ih;
		image = ctx.createImageData(iw, ih);
		words32 = new Uint32Array(image.data.buffer);
		place();
	}
	for (let i = 0; i < idx.length; i++) words32[i] = pal[idx[i]];
	ctx.putImageData(image, 0, 0);
}

/* 'K': a KEY next, from p2d at once, rather than the codec's own up to 120
 * frames on. Once until a KEY comes. */
function askKey(sock) {
	if (!sock || sock.keyAsked || sock.readyState !== WebSocket.OPEN) return;
	sock.keyAsked = true;
	sock.send(Uint8Array.of(0x4b));
}

/* Drawing again (Picture off switched off, the tab shown) with no frame to
 * add a delta to: the KEY asked for now, so the picture is back at once */
function resume() {
	if (drawing() && !idx) askKey(ws);
}

/* One frame message from `sock`, in its turn: a delta needs the frame before
 * it, so connect() chains them one after another. A frame that is not drawn
 * (Picture off, the tab hidden) leaves no frame to add the next delta to, so
 * the page asks for a KEY (askKey) as it draws again, and at the first delta
 * it has nothing to add to. Its palette is kept either way, since a KEY
 * carries one only when a color is new. */
async function frame(sock, buf) {
	const b = new Uint8Array(buf);
	if (b.length < 10 || b[0] !== 0x46) return;
	const n = new DataView(buf).getUint32(6, true);
	try {
		await take(sock, b, n);
	} catch (e) {
		idx = null;             /* a frame that did not unpack: the next delta asks for a KEY */
	}
	if (sock.readyState === WebSocket.OPEN) {
		sock.send(Uint8Array.of(0x41, n & 255, n >>> 8 & 255, n >>> 16 & 255, n >>> 24));
		p2.acks++;
	}
}

async function take(sock, b, n) {
	const v = new DataView(b.buffer);
	const flags = b[1], w = v.getUint16(2, true), h = v.getUint16(4, true);
	let at = 10;
	if (flags & PAL) {
		const count = v.getUint16(at, true);
		at += 2;
		if (count > 256 || at + count * 3 > b.length) throw new Error('a palette cut short');
		for (let i = 0; i < count; i++, at += 3)
			pal[i] = (0xff000000 | b[at + 2] << 16 | b[at + 1] << 8 | b[at]) >>> 0;
	}
	const key = flags & KEY;
	if (key) sock.keyAsked = false;
	if (!drawing()) {
		idx = null;
		return;
	}
	if (!key && !(idx && w === iw && h === ih)) {
		askKey(sock);
		return;
	}
	const d = await inflate(b.subarray(at));
	if (d.length !== w * h) throw new Error('a frame of the wrong size');
	if (key) {
		idx = d;
		iw = w;
		ih = h;
	} else {
		for (let i = 0; i < d.length; i++) idx[i] ^= d[i];
	}
	paint();
	p2.frame = n;
}

/* ---- the pad ------------------------------------------------------------ */

/* Every RetroPad button the page can draw: its libretro bit (the mask's, the
 * one p2d puts in the share) and its label; a computer's keys for them are
 * pad.js's (KEYS). `dpad` is an arm of the d-pad;
 * `face` B and A, the right half's; `more` a game's other round buttons, in
 * a row over them; `mid` the pills. A game draws, reads and sends only the
 * buttons in its mask (`has`): the NES's until the status names others.
 * Where each is, and which a finger holds, is pad.js's. */
const PAD = [
	{ bit: 4, dir: 'up', place: 'dpad' },
	{ bit: 5, dir: 'down', place: 'dpad' },
	{ bit: 6, dir: 'left', place: 'dpad' },
	{ bit: 7, dir: 'right', place: 'dpad' },
	{ bit: 10, id: 'l', label: 'L', place: 'more' },
	{ bit: 1, id: 'y', label: 'Y', place: 'more' },
	{ bit: 0, id: 'b', label: 'B', place: 'face' },
	{ bit: 9, id: 'x', label: 'X', place: 'more' },
	{ bit: 8, id: 'a', label: 'A', place: 'face' },
	{ bit: 11, id: 'r', label: 'R', place: 'more' },
	{ bit: 2, id: 'select', label: 'SELECT', place: 'mid' },
	{ bit: 3, id: 'start', label: 'START', place: 'mid' },
];
const NES = P2PAD.NES;          /* B SELECT START UP DOWN LEFT RIGHT A */
const ALL = PAD.reduce((m, b) => m | 1 << b.bit, 0);
const ARM = {};                 /* a d-pad direction: its bit */
for (const b of PAD) if (b.dir) ARM[b.dir] = 1 << b.bit;
const DPAD = P2PAD.DPAD, AB = P2PAD.AB;

/* The pad is pixel art (art.js, written by design/tools/genpad.py from
 * design/pixel/pad): one grid for every part, a cell as many whole device
 * pixels as pad.js's layout says, a cell of outline round each part. Two
 * sets of the same shapes: beard, off-white keys, on a light page, and ink
 * on a dark one. A held part is the accent, sunk, and the d-pad leans to
 * the held side, as a real one tips on its pivot: the art has the leaned
 * d-pad for each of the eight directions, half way and all the way, and
 * the page plays them, out as the thumb comes down and back at the lift;
 * B and A go down into their wells in the same two steps. With Reduce
 * Motion nothing moves. The buttons answer at the touch
 * (pad.js); this only draws. */
const ART = window.P2ART || { pal: {}, s: {} };
/* The bar's switch and dot are on a grid of their own: 2 CSS px a cell */
const BAR_CELL = 2;
/* A step of the lean: flat, half way, all the way, 55 ms apart, so the whole
 * lean takes a little over a tenth of a second (DESIGN.md's zyper-tilt is
 * 160 ms) */
const LEAN_STEP_MS = 55;
const lean = { dir: '', step: 0, timer: 0 };
/* B and A go down into their wells as a real key does: down at the touch
 * itself and all the way a moment after, quicker than they come up; each
 * its own, so the two held together go down together. A key that is down
 * moves a little with the finger that drags on it, by whole cells: this
 * part of the finger's distance from the key's middle, two cells at the
 * most, so it stays in its well. */
const PRESS_DOWN_MS = 24, PRESS_UP_MS = 45;
const KEY_SLIDE = 0.12, KEY_SLIDE_MAX = 2;
const press = { a: { step: 0, timer: 0, ox: 0, oy: 0 }, b: { step: 0, timer: 0, ox: 0, oy: 0 } };

/* How far each held key is moved by its finger, in cells; true when that
 * changed */
function keySlide() {
	let changed = false;
	for (const id of ['a', 'b']) {
		const p = press[id], bit = id === 'a' ? P2PAD.BIT.a : P2PAD.BIT.b;
		let ox = 0, oy = 0;
		if (L && !still.matches) {
			for (const f of fingers.fingers.values()) {
				if (f.place !== 'face' || !(f.bits & bit) || !f.p) continue;
				const cap = (v) => Math.max(-KEY_SLIDE_MAX, Math.min(KEY_SLIDE_MAX, Math.round(v * KEY_SLIDE / L.cell)));
				ox = cap(f.p.x - L[id].cx);
				oy = cap(f.p.y - L[id].cy);
			}
		}
		if (ox !== p.ox || oy !== p.oy) changed = true;
		p.ox = ox;
		p.oy = oy;
	}
	return changed;
}
const still = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : { matches: false };

let L = null;                   /* where everything is now (pad.js's layout) */
let arms = [];                  /* the d-pad's arms (play) */
let buttons = [];               /* the buttons that are not the d-pad (play) */
const keys = new Map();         /* KeyboardEvent.code: bit */
let has = 0;                    /* the buttons this game has */
let mask = 0;                   /* the ones held, always within has */
let ws = null;
let retry = 0;                  /* the next try's timer */
/* Every finger down and what it holds (pad.js) */
const fingers = P2PAD.pad(() => L, () => has);

function sendPad() {
	if (ws && ws.readyState === WebSocket.OPEN) ws.send(Uint8Array.of(0x50, mask & 255, mask >> 8));
}

/* The screen's safe area, from the padding play.css gives #safe */
function safeArea() {
	const s = getComputedStyle($('safe'));
	return { top: parseFloat(s.paddingTop) || 0, right: parseFloat(s.paddingRight) || 0,
		bottom: parseFloat(s.paddingBottom) || 0, left: parseFloat(s.paddingLeft) || 0 };
}

function box(e, x, y, w, h) {
	e.style.left = x + 'px';
	e.style.top = y + 'px';
	e.style.width = w + 'px';
	e.style.height = h + 'px';
}

/* Every part where pad.js's layout has it, for the screen as it is now: at
 * the start, and when the screen turns or changes size, the game's buttons
 * or its picture's size change */
function place() {
	const g = game.getBoundingClientRect();
	if (g.width <= 0 || g.height <= 0) return;
	const o = { inset: safeArea(), dpr: window.devicePixelRatio || 1,
		picture: { w: canvas.width, h: canvas.height }, has };
	/* A computer's keys beside the buttons, and the arrows under the d-pad;
	 * a page that shows them itself (the site's demo) has no button for them */
	guided = keyboard() && $('keysbtn').getAttribute('aria-pressed') === 'true';
	o.arrows = getComputedStyle($('keysbtn')).display !== 'none';
	L = guided ? P2PAD.guide(g.width, g.height, o) : P2PAD.layout(g.width, g.height, o);
	game.classList.toggle('side', L.side);
	game.classList.toggle('guide', guided);
	document.documentElement.style.setProperty('--gut', L.gut + 'px');
	box(document.querySelector('.bar'), L.bar.x, L.bar.y, L.bar.w, L.bar.h);
	box(view, L.view.x, L.view.y, L.view.w, Math.max(L.view.h, L.pic.h));
	canvas.style.width = L.pic.w + 'px';
	canvas.style.height = L.pic.h + 'px';
	const d = L.dpad;
	box(dpad, d.cx - d.d / 2, d.cy - d.d / 2, d.d, d.d);
	for (const e of buttons) {
		const id = e.id;
		if (id === 'a' || id === 'b') {
			box(e, L[id].cx - L[id].r, L[id].cy - L[id].r, 2 * L[id].r, 2 * L[id].r);
			e.style.fontSize = Math.round(L[id].r * 0.66) + 'px';
		} else if (id === 'select' || id === 'start') {
			box(e, L[id].x, L[id].y, L[id].w, L[id].h);
		} else {
			const m = L.more.find((x) => x.id === id);
			if (m) {
				box(e, m.x, m.y, m.w, m.h);
				e.style.fontSize = Math.round(m.w * 0.4) + 'px';
			}
		}
	}
	light();
}

/* ---- Picture off: Zyper asleep in the picture's frame --------------------- */

/* He is the launcher's own Zyper (art.js's frames and z's, from
 * src/zyperbody.c), on the canvas over the picture and in the picture's own
 * pixels, and he falls asleep as in Try It and on the clock: he lies down
 * (move), his head goes down onto his paws over zyper-doze (out), his eyes
 * shut at 60% of it, and at its end he curls up: a breath in and out over
 * zyper-sleep, his three z's each going up and fading in and out over
 * zyper-z, a third of it after the last, where the launcher has them
 * (zy_zee_at's lanes and steps). With Reduce Motion he is curled up at
 * once and lies still, a z in each lane. The picture's canvas under him is
 * not drawn on meanwhile. */
const nap = $('nap');
const token = (name, ms) => parseFloat(getComputedStyle(document.documentElement).getPropertyValue(name)) || ms;
let napFrom = 0, napAt = 0, napRaf = 0;

function drawNap(t) {
	const N = ART.nap, w = canvas.width, h = canvas.height;
	if (!N) return;
	if (nap.width !== w || nap.height !== h) {
		nap.width = w;
		nap.height = h;
	}
	const g = nap.getContext('2d'), moving = !still.matches;
	/* A cell of his in the picture's pixels: he is two fifths of its width */
	const c = Math.max(1, Math.round(Math.min(w / 85, h / 72)));
	const put = (rs, x0, y0) => {
		for (let y = 0; y < rs.length; y++) {
			const row = rs[y];
			for (let x = 0; x < row.length;) {
				const ch = row[x];
				let n = 1;
				while (x + n < row.length && row[x + n] === ch) n++;
				if (ch !== '.') {
					g.fillStyle = ART.pal[ch];
					g.fillRect(x0 + x * c, y0 + y * c, n * c, c);
				}
				x += n;
			}
		}
	};
	g.globalAlpha = 1;
	g.fillStyle = ART.pal.s;
	g.fillRect(0, 0, w, h);
	/* Lying down, then dozing off, then asleep since `slept` ms */
	const lie = token('--t-move', 160), doze = token('--t-zyper-doze', 600);
	const slept = moving ? t - lie - doze : 0;
	let body;
	if (slept >= 0) {
		const breath = moving ? 0.5 - 0.5 * Math.cos(2 * Math.PI * slept / token('--t-zyper-sleep', 4000)) : 0;
		body = sprite('nap-' + Math.round(breath * (N.frames - 1)));
	} else if (t < lie) {
		body = sprite('down-' + Math.min(N.down - 1, Math.floor(t / lie * N.down)));
	} else {
		const u = (t - lie) / doze;
		body = sprite(u >= 0.6 ? 'doze-shut' : 'doze-' + Math.round((1 - (1 - u) ** 5) * (N.doze - 1)));
	}
	/* In the middle, a little low and to the left: his z's have the room
	 * over him and to his right */
	const x0 = Math.round((w / c - body[0].length) / 2 - 3) * c, y0 = Math.round((h / c - body.length) / 2 + 1) * c;
	put(body, x0, y0);
	const period = token('--t-zyper-z', 3000);
	for (let z = 0; z < 3 && slept >= 0; z++) {
		const rs = sprite('zee-' + z);
		const ph = moving ? (slept + z * period / 3) % period / period : 0.5;
		const dx = Math.round(1 + z * 7 + ph), dy = Math.round(2 + z * 5 + ph * 3);
		g.globalAlpha = Math.sin(Math.PI * ph) * (moving ? Math.min(1, slept / 900) : 1);
		/* its lower left corner, right of and up from the top of his head */
		put(rs, x0 + (N.zee[0] + dx) * c, y0 + (N.zee[1] - dy - rs.length) * c);
	}
	g.globalAlpha = 1;
}

/* Asleep from now (Picture off switched on), or awake: ten pictures a second
 * while the page shows, one when nothing may move */
function sleep() {
	if (napRaf) cancelAnimationFrame(napRaf);
	napRaf = 0;
	if (pictureOn) return;
	napFrom = performance.now();
	napAt = 0;
	const step = (now) => {
		napRaf = 0;
		if (pictureOn) return;
		if (!napAt || now - napAt >= 100) {
			napAt = now;
			drawNap(now - napFrom);
		}
		if (!still.matches) napRaf = requestAnimationFrame(step);
	};
	step(napFrom);
}

/* A sprite's rows from its runs ("w4.2k": w w w w . . k), made once */
const rows = {};
function sprite(name) {
	if (!rows[name] && ART.s[name])
		rows[name] = ART.s[name].map((r) => r.replace(/(\D)(\d+)/g, (m, ch, n) => ch.repeat(+n)));
	return rows[name];
}

/* The page's colors for the art: the palette's own, but the accent's two
 * letters, which are the handheld's accent (theme.css) and its shade; and
 * the set for the page's ground, which is the phone's light or dark: ink on
 * a dark one */
let colors = null, dark = false;
function palette() {
	const css = getComputedStyle(document.documentElement);
	const rgb = (v) => (v.match(/[\d.]+/g) || [0, 0, 0]).slice(0, 3).map(Number);
	const g = rgb(css.backgroundColor);
	dark = 0.2126 * g[0] + 0.7152 * g[1] + 0.0722 * g[2] < 128;
	const a = rgb(getComputedStyle($('a')).getPropertyValue('--accent-rgb') || '190, 242, 60');
	/* What is written on a held key (X in the art, the text's own color
	 * there) is the text that sits on the accent */
	colors = Object.assign({}, ART.pal, {
		l: 'rgb(' + a.join(',') + ')',
		L: 'rgb(' + a.map((v) => Math.round(v * 0.67)).join(',') + ')',
		X: getComputedStyle($('a')).getPropertyValue('--on-accent').trim() || ART.pal.s,
	});
}

/* What is held, on the pad: the same for a key as for a finger. The whole
 * pad drawn again on its canvas, which is the screen's own pixels: the
 * wells, the d-pad with the light of its direction and its held arms, B and
 * A, SELECT and START, a game's other buttons, and the bar's switch and
 * dot. Only when something changed: a press, a lift, a new size. */
function light() {
	for (const k of buttons) k.classList.toggle('on', (mask & 1 << k.dataset.bit) !== 0);
	for (const g of arms) g.classList.toggle('on', (mask & ARM[g.dataset.dir]) !== 0);
	if (!L) return;
	const cv = $('art'), k = window.devicePixelRatio || 1;
	const gr = game.getBoundingClientRect();
	const w = Math.max(1, Math.round(gr.width * k)), h = Math.max(1, Math.round(gr.height * k));
	if (cv.width !== w || cv.height !== h) {
		cv.width = w;
		cv.height = h;
	}
	/* Shown at exactly its own pixels: on a phone whose pixels are 1.5,
	 * 2.25 or 2.625 to a CSS px the page is not a whole number of them
	 * wide, and a canvas stretched over it by a part of a pixel would draw
	 * one column of cells wider than the rest */
	cv.style.width = w / k + 'px';
	cv.style.height = h / k + 'px';
	if (!colors) palette();
	const g = cv.getContext('2d');
	g.clearRect(0, 0, w, h);
	const set = dark ? 'ink' : 'beard';
	const c = Math.max(1, Math.round(L.cell * k)), cb = Math.max(1, Math.round(BAR_CELL * k));
	/* A sprite with its middle at (cx, cy) CSS px, moved by whole cells */
	const blit = (name, cx, cy, cell, dx, dy) => {
		const rs = sprite(name);
		if (!rs) return;
		const x0 = Math.round(cx * k - rs[0].length * cell / 2) + (dx || 0) * cell;
		const y0 = Math.round(cy * k - rs.length * cell / 2) + (dy || 0) * cell;
		for (let y = 0; y < rs.length; y++) {
			const row = rs[y];
			for (let x = 0; x < row.length;) {
				const ch = row[x];
				let n = 1;
				while (x + n < row.length && row[x + n] === ch) n++;
				if (ch !== '.') {
					g.fillStyle = colors[ch];
					g.fillRect(x0 + x * cell, y0 + y * cell, n * cell, cell);
				}
				x += n;
			}
		}
	};
	const dir = mask & DPAD;
	const vx = (dir & ARM.right ? 1 : 0) - (dir & ARM.left ? 1 : 0), vy = (dir & ARM.down ? 1 : 0) - (dir & ARM.up ? 1 : 0);
	if (has & DPAD) {
		const name = [vy < 0 ? 'up' : vy > 0 ? 'down' : '', vx < 0 ? 'left' : vx > 0 ? 'right' : ''].filter(Boolean).join('-');
		blit(set + '-well', L.dpad.cx, L.dpad.cy, c);
		if (dir) blit('glow-' + name, L.dpad.cx, L.dpad.cy, c);
		/* The lean: toward the held side a step at a time, and back the same
		 * way after the lift; flat at the touch itself, its arms lit */
		if (name) lean.dir = name;
		const want = name && !still.matches ? 2 : 0;
		if (still.matches) lean.step = 0;
		if (lean.step !== want && !lean.timer) {
			lean.timer = setTimeout(() => {
				lean.timer = 0;
				lean.step += lean.step < (mask & DPAD && !still.matches ? 2 : 0) ? 1 : -1;
				lean.step = Math.max(0, Math.min(2, lean.step));
				light();
			}, LEAN_STEP_MS);
		}
		if (lean.step > 0 && lean.dir) {
			blit(set + '-lean-' + lean.dir + '-' + lean.step, L.dpad.cx, L.dpad.cy, c);
		} else {
			blit(set + '-dpad', L.dpad.cx, L.dpad.cy, c);
			for (const arm of ['up', 'down', 'left', 'right']) if (mask & ARM[arm]) blit('arm-' + arm, L.dpad.cx, L.dpad.cy, c);
		}
	}
	for (const e of buttons) {
		if (e.hidden) continue;
		const id = e.id, held = (mask & 1 << e.dataset.bit) !== 0;
		if (id === 'a' || id === 'b') {
			/* Down at the touch itself and all the way a moment after; up a
			 * step at a time after the lift */
			const p = press[id], bit = 1 << e.dataset.bit;
			if (still.matches) p.step = 0;
			else if (held && p.step === 0) p.step = 1;
			if (p.step !== (held && !still.matches ? 2 : 0) && !p.timer) {
				p.timer = setTimeout(() => {
					p.timer = 0;
					p.step += p.step < (mask & bit && !still.matches ? 2 : 0) ? 1 : -1;
					p.step = Math.max(0, Math.min(2, p.step));
					light();
				}, held ? PRESS_DOWN_MS : PRESS_UP_MS);
			}
			blit(set + '-well-round', L[id].cx, L[id].cy, c);
			blit(p.step > 0 ? id + '-press-' + p.step : held ? id + '-held' : set + '-' + id, L[id].cx, L[id].cy, c,
				held ? p.ox : 0, held ? p.oy : 0);
		} else if (id === 'select' || id === 'start') {
			blit(held ? id + '-held' : set + '-' + id, L[id].x + L[id].w / 2, L[id].y + L[id].h / 2, c);
		}
	}
	/* The keys' caps, on cells of their own, each with its button */
	if (guided) {
		g.globalAlpha = reaches() ? 1 : 0.45;
		for (const q of L.caps) blit(mask & q.bit ? 'cap-' + q.cap + '-held' : set + '-cap-' + q.cap, q.cx, q.cy, Math.max(1, Math.round(L.capCell * k)));
		g.globalAlpha = 1;
	}
	const mid = (e) => {
		const r = e.getBoundingClientRect();
		return [r.left + r.width / 2 - gr.left, r.top + r.height / 2 - gr.top];
	};
	let at = mid(document.querySelector('.switch i'));
	blit($('picoff').checked ? 'switch-on' : 'switch-off', at[0], at[1], cb);
	if (keyboard()) {
		at = mid($('keysbtn').querySelector('i'));
		g.globalAlpha = guided ? 1 : 0.45;
		if (at[0] + gr.left > 0) blit(set + '-board', at[0], at[1], cb);
		g.globalAlpha = 1;
	}
	at = mid(document.querySelector('.state i'));
	blit(state === 'playing' ? 'dot-on' : 'dot-off', at[0], at[1], cb);
}

/* The mask from every finger and key; sent at once when it changes */
function update() {
	keySlide();
	let m = fingers.mask();
	for (const bit of keys.values()) m |= bit;
	m &= has;
	if (m !== mask) {
		mask = m;
		sendPad();
	}
	light();
}

/* A tick under the finger as a button goes down, a direction on the d-pad
 * too, where the browser can: Chrome on Android, from the first lift on
 * (when the page counts as touched) and not with the phone on silent.
 * Android's sign-in sheet, a WebView in an app without the right to
 * vibrate, takes the call and does nothing. iOS gives a page no way to do
 * it on a press: Safari has no Vibration API, and the one haptic a page can
 * cause, a switch control's (Safari 17.4), comes from a finished tap on the
 * switch itself, so on the lift and never under a pad that holds its
 * fingers. 15 ms is felt on the slow motors of cheaper phones too. */
const BUZZ_MS = 15;

function buzz() {
	if (navigator.vibrate) navigator.vibrate(BUZZ_MS);
}

/* A point of the screen in the page's own pixels, which pad.js reads */
function point(e) {
	const g = game.getBoundingClientRect();
	return { x: e.clientX - g.left, y: e.clientY - g.top };
}

/* A finger lands: what it holds is pad.js's, from here to its lift */
function down(e) {
	const f = fingers.down(e.pointerId, point(e));
	update();
	if ((f.bits & has) && e.pointerType !== 'mouse') buzz();
}

/* And slides: a tick for each button that goes down under it */
function move(e) {
	const f = fingers.fingers.get(e.pointerId);
	if (!f) return;
	const was = f.bits;
	fingers.move(e.pointerId, point(e));
	/* Drawn again only when something to draw changed: a button, the
	 * d-pad's thumb, or a held key moved a cell with its finger */
	const slid = keySlide();
	if (f.bits === was && f.place !== 'dpad' && !slid) return;
	update();
	if ((f.bits & ~was & has) && e.pointerType !== 'mouse') buzz();
}

/* A computer's keys. There is a keyboard where there is a mouse, and
 * anywhere else (a tablet) from the first key that is one of the pad's. The
 * caps by the buttons say which key is which, and light with them; dim, the
 * keys do not reach the game now, as another window has the keyboard. Only
 * a page round this one (the site's demo) knows that better: it says so with
 * the event keyslamp, true or false. */
const MOUSE = window.matchMedia ? window.matchMedia('(hover: hover) and (pointer: fine)') : { matches: false };
const KEYS_OFF = 'zyperos.p2.keys';
const KEY_NAMES = { shift: t('play.key.shift'), enter: t('play.key.enter') };
let typed1 = false;             /* a key was pressed here */
let reach = null;               /* what the page round this one says */
let guided = false;             /* the caps show */
const keyboard = () => MOUSE.matches || typed1;
const reaches = () => reach === null ? document.hasFocus() : reach;

function keyName(bit) {
	const cap = P2PAD.KEYS.find((k) => P2PAD.BIT[k.id] === bit).cap;
	return KEY_NAMES[cap] || cap.toUpperCase();
}

function keysLamp() {
	$('keyslamp').hidden = !(guided && reach === null && state === 'playing' && !reaches());
	if (L) light();
}

/* The caps shown, or not, from the bar: kept for the next game */
function keysShow(on) {
	$('keysbtn').setAttribute('aria-pressed', on);
	try {
		if (on) localStorage.removeItem(KEYS_OFF);
		else localStorage.setItem(KEYS_OFF, '1');
	} catch (e) { /* a browser that keeps nothing */ }
	place();
	keysLamp();
}

function keyboardHere() {
	if (keyboard() === game.classList.contains('keyboard')) return;
	game.classList.toggle('keyboard', keyboard());
	place();
	keysLamp();
}

/* The game's buttons: drawn, named with their keys, and the only ones read or
 * sent. Any held that it has not got go at once. */
function setButtons(m) {
	has = m & ALL;
	dpad.hidden = !(has & DPAD);
	for (const g of arms) g.toggleAttribute('hidden', !(has & ARM[g.dataset.dir]));
	for (const e of buttons) e.hidden = !(has & 1 << e.dataset.bit);
	const line = [];
	if (has & DPAD) line.push([t('play.key.arrows'), t('play.dpad')]);
	for (const b of PAD)
		if (b.place !== 'dpad' && has & 1 << b.bit) line.push([keyName(1 << b.bit), b.label]);
	$('keys').textContent = line.map(([key, what]) => key + ' ' + what).join(', ');
	place();
	update();
}

/* A page that is not looked at holds nothing: the keys' lifts go to
 * another window, and a hidden tab's timers slow past p2d's second */
function letGo() {
	fingers.clear();
	keys.clear();
	update();
}

/* ---- the PIN -------------------------------------------------------------
 *
 * On the network the handheld has joined, p2d asks for the game's PIN
 * before the game, S{"state":"pin"} (src/p2d/main.c's door). The code on the
 * handheld's screen carries it after "#" (http://192.168.1.73/play/#4071),
 * which a browser never sends in a request: read here, taken out of the
 * address bar at once, and kept for the tab (sessionStorage), so a reload,
 * a link that dropped, or Player 2 stopped and started again plays again by
 * itself, as the PIN is the same all game. It goes on the socket, 'N' and
 * its digits, only when p2d asks: never on the hotspot or the cable. An
 * address typed by hand has none, and the gate asks for it: four boxes, as
 * File Transfer's, with no socket open until the fourth digit lands. A wrong
 * one, a door that waits or is closed, and the game's end forget it. */
const PIN_KEY = 'zyperos.p2.pin';
const PIN_RE = /^[0-9]{1,8}$/;
const gate = $('gate');
let pin = '';

function pinLoad() {
	const h = location.hash.slice(1);
	if (PIN_RE.test(h)) pin = h;
	if (location.hash) history.replaceState(history.state, '', location.pathname + location.search);
	try {
		if (pin) sessionStorage.setItem(PIN_KEY, pin);
		else pin = sessionStorage.getItem(PIN_KEY) || '';
	} catch (e) { /* no storage: the PIN lasts as long as the page */ }
	if (!PIN_RE.test(pin)) pin = '';
}

function pinKeep(p) {
	pin = p;
	try { sessionStorage.setItem(PIN_KEY, p); } catch (e) { /* as long as the page, then */ }
}

function pinForget() {
	pin = '';
	try { sessionStorage.removeItem(PIN_KEY); } catch (e) { /* nothing kept */ }
}

/* The PIN to p2d, which asked for it */
function sendPin(sock) {
	const b = new Uint8Array(1 + pin.length);
	b[0] = 0x4e;
	for (let i = 0; i < pin.length; i++) b[1 + i] = pin.charCodeAt(i);
	sock.send(b);
}

/* The gate up in the game's place, saying a wrong PIN's or a closed door's
 * words, or nothing; no socket while it is up. `say` is one of the frame's
 * gate's own: up, wrong, locked, closed, unreachable. */
function gateUp(say, arg) {
	clearTimeout(retry);
	letGo();
	game.hidden = true;
	FRAME.gate[say](arg);
}

function gateDown() {
	if (gate.hidden) return;
	FRAME.gate.down();
	game.hidden = false;
	place();
}

/* The fourth digit landed: the PIN kept, and on its way */
function typed(digits) {
	pinKeep(digits);
	clearTimeout(retry);
	if (!ws) connect();
}

/* ---- the link ----------------------------------------------------------- */

/* The status and the frames, the frames in their order. Ended is the end:
 * p2d closes the socket and the page stays as it is. Any other close is
 * tried again every 2 s, a full game too, saying so meanwhile: the place it
 * waits for may be its own, held by p2d until it finds the old link gone, or
 * another player's who leaves. "Full" stays only while the tries reach p2d;
 * one that does not (p2d gone with the game, the link lost) is connecting.
 * "Stopped" stays while the tries reach nothing, as they do until the
 * handheld turns multiplayer on again: then the page plays again. A link
 * lost while playing is tried again at once (a quarter of a second): a
 * blip on the Wi-Fi, or p2d letting go of a page that was busy 5 s, and the
 * buttons held are sent again the moment it is back, so as few presses as
 * can be fall in the gap. */
const RETRY_MS = 2000, BACK_MS = 250;

function connect() {
	const sock = ws = new WebSocket((location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + '/p2ws');
	let frames = Promise.resolve();
	let opened = false;
	sock.binaryType = 'arraybuffer';
	sock.onopen = () => {
		opened = true;
		sendPad();
	};
	sock.onmessage = (e) => {
		if (typeof e.data !== 'string') {
			const buf = e.data;
			frames = frames.then(() => frame(sock, buf));
			return;
		}
		let msg = null;
		try { msg = e.data[0] === 'S' ? JSON.parse(e.data.slice(1)) : null; } catch (err) { /* not ours */ }
		const s = msg && msg.state;
		if (s === 'pin') {
			/* The PIN it has, or the gate, with this socket closed: p2d
			 * would close one that says nothing at its door anyway */
			if (pin) {
				sendPin(sock);
			} else {
				ws = null;
				sock.close();
				gateUp('up', '');
			}
		} else if (s === 'wrong' || s === 'locked' || s === 'closed') {
			pinForget();
			if (s === 'closed') gateUp('closed', t('play.pin_closed'));
			else if (s === 'locked') gateUp('locked');
			else gateUp('wrong', msg.left);
		} else if (s === 'playing') {
			gateDown();
			/* A new player's first frame is a KEY with its palette */
			idx = null;
			/* The game's buttons, which p2d names; an NES's if it does not */
			setButtons(typeof msg.buttons === 'number' ? msg.buttons : NES);
			show('playing', Number.isInteger(msg.player) ? msg.player : 2);
		} else if (s === 'taken') {
			show('full');
		} else if (s === 'stopped') {
			show('stopped');
		} else if (s === 'ended') {
			/* The next game has a PIN of its own */
			pinForget();
			show('ended');
		}
	};
	sock.onclose = () => {
		/* A socket the page closed itself as it was left (pagehide) */
		if (ws !== sock) return;
		ws = null;
		/* The gate waits for a PIN, not for a try: a typed one that got no
		 * answer is said so, and typed again */
		if (!gate.hidden) {
			if (FRAME.gate.busy()) gateUp('unreachable');
			return;
		}
		if (state === 'ended') return;
		const was = state;
		if (state !== 'stopped' && (state !== 'full' || !opened)) show('connecting');
		retry = setTimeout(connect, was === 'playing' ? BACK_MS : RETRY_MS);
	};
}

/* Left with Back or for another page: its socket goes now, so p2d frees its
 * place at once, not after 5 s of silence, and the friend who comes back is
 * not told the game is full by the old link. Back again from the browser's
 * page cache, it connects again at once. */
function leave() {
	letGo();
	clearTimeout(retry);
	const sock = ws;
	ws = null;
	if (sock) sock.close();
}

function back(e) {
	if (!e.persisted || ws || state === 'ended' || !gate.hidden) return;
	clearTimeout(retry);
	if (state !== 'stopped') show('connecting');
	connect();
}

/* ---- the start ---------------------------------------------------------- */

/* Everything the game needs, once the browser can unpack a frame */
function play() {
	arms = [...dpad.querySelectorAll('[data-dir]')];
	/* The buttons that are not the d-pad, each made once and shown while the
	 * game has it. Only what is drawn: a touch is read from where it is on
	 * the page (pad.js), never from which of these it is on. */
	buttons = PAD.filter((b) => b.place !== 'dpad').map((b) => {
		const e = document.createElement('div');
		e.id = b.id;
		e.dataset.bit = b.bit;
		e.dataset.place = b.place;
		e.setAttribute('role', 'img');
		e.setAttribute('aria-label', b.label);
		e.className = 'key ctl ' + (b.place === 'mid' ? 'pill' : 'round');
		if (b.place === 'mid') {
			const label = document.createElement('span');
			label.textContent = b.label;
			e.append(label);
		} else {
			e.textContent = b.label;
		}
		pad.append(e);
		return e;
	});

	new ResizeObserver(place).observe(game);
	window.addEventListener('resize', place);
	if (still.addEventListener) still.addEventListener('change', light);
	/* The page's light or dark changed: the other set, in the new colors */
	const scheme = window.matchMedia ? window.matchMedia('(prefers-color-scheme: dark)') : null;
	if (scheme && scheme.addEventListener) scheme.addEventListener('change', () => { colors = null; light(); });

	/* Every touch on the page is the pad's, but one on Picture off. Its
	 * moves and its lift come here even off the page, and a finger the
	 * system takes away (a call, a swipe from the screen's edge) is let go
	 * as a lift is. */
	game.addEventListener('pointerdown', (e) => {
		if (e.target.closest && e.target.closest('label, input')) return;
		e.preventDefault();
		try { game.setPointerCapture(e.pointerId); } catch (err) { /* gone already */ }
		down(e);
	});
	document.addEventListener('pointermove', move);
	const lift = (e) => { if (fingers.up(e.pointerId)) update(); };
	document.addEventListener('pointerup', lift);
	document.addEventListener('pointercancel', lift);
	game.addEventListener('lostpointercapture', lift);
	game.addEventListener('contextmenu', (e) => e.preventDefault());

	document.addEventListener('keydown', (e) => {
		if (!gate.hidden) return;
		/* A Mac sends no keyup for a key let go while Cmd is down: what is
		 * held goes when Cmd comes, rather than staying held */
		if (e.key === 'Meta') {
			keys.clear();
			update();
			return;
		}
		if (e.ctrlKey || e.metaKey || e.altKey) return;
		const bit = P2PAD.keyBit(e);
		if (!(has & bit)) return;
		if (!typed1) {
			typed1 = true;
			keyboardHere();
		}
		e.preventDefault();
		if (keys.get(e.code) === bit) return;
		keys.set(e.code, bit);
		update();
	});
	document.addEventListener('keyup', (e) => {
		if (!keys.delete(e.code)) return;
		e.preventDefault();
		update();
	});
	window.addEventListener('blur', () => { letGo(); keysLamp(); });
	window.addEventListener('focus', keysLamp);
	window.addEventListener('keyslamp', (e) => {
		reach = e.detail;
		keysLamp();
	});
	if (MOUSE.addEventListener) MOUSE.addEventListener('change', keyboardHere);
	$('keysbtn').addEventListener('click', () => keysShow(!guided));
	document.addEventListener('visibilitychange', () => { if (document.hidden) letGo(); else resume(); });
	window.addEventListener('pagehide', leave);
	window.addEventListener('pageshow', back);

	/* A held pad again every 100 ms: a lost message heals, and p2d lets a
	 * pad go after a second without one */
	setInterval(() => { if (mask) sendPad(); }, 100);

	/* Picture off: the friend watches the handheld, and the phone is the
	 * pad. Nothing on the page moves: Zyper sleeps where the picture was. */
	$('picoff').addEventListener('change', (e) => {
		pictureOn = !e.target.checked;
		game.classList.toggle('picoff', !pictureOn);
		place();
		sleep();
		resume();
	});
	if (still.addEventListener) still.addEventListener('change', sleep);

	FRAME.gate({ onPin: typed });
	pinLoad();
	try {
		if (localStorage.getItem(KEYS_OFF)) $('keysbtn').setAttribute('aria-pressed', 'false');
	} catch (e) { /* a browser that keeps nothing */ }
	game.classList.toggle('keyboard', keyboard());
	setButtons(NES);
	show('connecting');
	connect();
}

/* Nothing zooms the page (frame.js's noZoom): two fingers may move where
 * every one of them is on the pad, and nowhere else. Before the browser
 * check below, so the too-old message cannot zoom either. */
FRAME.noZoom((touches) => [...touches].every((f) => L && f.clientY >= L.top));

/* Safari before 16.4 has no raw deflate to unpack a frame with: it says so,
 * rather than a black picture, and opens no socket */
function inflates() {
	try {
		new DecompressionStream('deflate-raw');
		return true;
	} catch (e) {
		return false;
	}
}

if (inflates()) {
	play();
} else {
	game.hidden = true;
	$('old').hidden = false;
}
