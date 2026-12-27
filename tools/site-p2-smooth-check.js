#!/usr/bin/env node
/* SPDX-License-Identifier: GPL-3.0-only */
/* Do the dogs of zyperos.com's Player 2 demo move smoothly? make check-site-p2-smooth.
 *
 *     node tools/site-p2-smooth-check.js [SITE] [--why]
 *
 * The demo's game (site/player-two.js) is played here with no browser, on a
 * stand-in for its page, a step of a sixtieth of a second at a time, and
 * every step's place, facing and pose of both dogs is kept. A game is played
 * for each seed: the first by a visitor who only fetches, the rest by one who
 * wanders by the seed between his toys (to Player 1 and over him, jumps,
 * flights, barks), so Player 1 comes to his toys and to the visitor from
 * every side. Then, over each stretch a dog is on the ground or off it:
 *
 *   - Player 1 turns at most once while he is off the ground (he turned at
 *     every step under a toy once: he steered by his nose, which changes
 *     sides as he turns)
 *   - no dog turns three times within half a second
 *   - a dog's place on the screen, in whole pixels, never goes one way, back
 *     and the first way again within two thirds of a second, but where the
 *     visitor's own pad says so
 *   - no pose comes back within a tenth of a second of being left: a run of
 *     three frames in a walk, a nose down for one frame in a glide
 *   - Try It's moves are in the game: every fourth game the visitor holds
 *     Down until Zyper falls asleep (he dozes, then sleeps), and wakes him
 *     with a push (he stretches); and the wandering visitor crawls
 *   - and every game ends with all eight toys
 *
 * And a slow phone, one that draws 30, 12 or 5 frames a second: the game
 * keeps the clock's time (it went at a quarter of it at 5 frames once), and
 * a press that comes and goes between two frames still counts (it was lost
 * once, so a tap on A did not jump): a tap that starts the game, a tap on A
 * from the ground, A let go and pressed again in the air, and a tap on B.
 *
 * And a button that stays down. The play page sends the pad again every 100
 * ms while anything is held (play.js), so a press must count once: START
 * held for a quarter of a second pauses, and stays paused; SELECT begins
 * again once; a side still held as the game ends leaves the end on the
 * screen; and a window left with a side held stays paused and has the
 * phone's page let go. The section out of view and back in one report of the
 * browser's plays on, and so does one out of view for a moment; the end goes
 * on by itself when it is back in view. A page that turns dark or light takes
 * the valley with it, told by the browser or not. One long frame moves nobody by more than 3 steps.
 *
 * --why prints each fault with its time. SITE: another copy of the site's
 * folder (a check of this check). */
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');

const args = process.argv.slice(2), why = args.includes('--why');
const SITE = args.find((a) => !a.startsWith('--')) || path.join(__dirname, '..', 'site');
const SOURCE = fs.readFileSync(path.join(SITE, 'player-two.js'), 'utf8');
const ART = fs.readFileSync(path.join(SITE, 'player-two-art.js'), 'utf8');
const B = 1, SELECT = 4, START = 8, UP = 16, DOWN = 32, LEFT = 64, RIGHT = 128, A = 256;
const STEP = 1 / 60, GROUND = 188, GAMES = 64;

/* The page the game wants, with nothing drawn: its section, the phone's page
 * with the play page's pad to hand over, and a canvas that keeps nothing */
function page(observed = null) {
	const el = (more = {}) => Object.assign({ dataset: {}, style: {}, hidden: false, addEventListener() {}, setAttribute() {}, removeAttribute() {},
		replaceChildren() {}, append() {}, focus() {}, querySelector: () => el(), querySelectorAll: () => [], contains: () => false, closest: () => null, textContent: '',
		classList: { add() {}, remove() {}, toggle() {}, contains: () => false }, get parentElement() { return el(); } }, more);
	const canvas = el({ width: 0, height: 0, getContext: () => ({ createImageData: (w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }), putImageData() {} }) });
	const demo = { open: true, sent: 0, sky: null, frame(idx, w, h, rgb) { this.sent++; if (rgb) this.sky = rgb.slice(0, 96).join(); return true; } };
	const blurs = [], dark = { matches: false, addEventListener() {} };
	const inner = { gone: 0, mute: false, blurs: [], Event: class { constructor(kind) { this.type = kind; } }, CustomEvent: class { constructor(kind, o) { this.type = kind; this.detail = o.detail; } }, dispatchEvent(e) { if (e.type !== 'blur') return; inner.gone++; if (!inner.mute) demo.onpad(0); for (const fn of inner.blurs) fn(e); } };
	const phonePage = el({ dataset: { p2Langs: 'en' }, contentWindow: Object.assign(inner, { P2DEMO: demo, document: el({ getElementById: () => null, hasFocus: () => true }), addEventListener(kind, fn) { if (kind === 'blur') inner.blurs.push(fn); } }) });
	phonePage.addEventListener = (kind, fn) => { if (kind === 'load') setTimeout(fn, 0); };
	const parts = { '[data-p2-page]': phonePage, '[data-p2-screen="handheld"]': canvas };
	const section = el({ querySelector: (q) => parts[q] || el(), querySelectorAll: () => [] });
	const win = { matchMedia: (q) => (/dark/.test(q) ? dark : { matches: false, addEventListener() {} }), addEventListener(kind, fn) { if (kind === 'blur') blurs.push(fn); }, setInterval: () => 0, clearInterval() {},
		requestAnimationFrame: (fn) => { win.next = fn; return 1; }, cancelAnimationFrame() { win.next = null; }, setTimeout, clearTimeout, atob: (s) => Buffer.from(s, 'base64').toString('binary'), URL, console };
	win.window = win;
	win.MutationObserver = class { observe() {} };
	/* The browser's reports of what is in view: the stage's go into `observed`, and the section is near at once */
	if (observed) win.IntersectionObserver = class {
		constructor(fn, options) { this.fn = fn; this.near = Boolean(options.rootMargin); if (!this.near) observed.push(fn); }
		observe() { if (this.near) setTimeout(() => this.fn([{ isIntersecting: true }]), 0); }
		disconnect() {}
	};
	let ctx = null;
	win.document = { querySelector: (q) => (q === '.player-two' ? section : null), getElementById: () => null,
		documentElement: { classList: { contains: () => false }, dataset: {}, lang: 'en' }, hidden: false, baseURI: 'http://site/', addEventListener() {},
		hasFocus: () => true, activeElement: null, createElement: () => el(), createTextNode: () => el(),
		head: { append(script) { vm.runInContext(ART, ctx); setTimeout(script.onload, 0); } } };
	ctx = vm.createContext(win);
	vm.runInContext(SOURCE, ctx);
	return new Promise((done, fail) => {
		const wait = (n) => (win.p2fetch ? done({ game: win.p2fetch, pad: (m) => demo.onpad && demo.onpad(m),
			night: (on) => { dark.matches = on; }, sky: () => demo.sky,
			mute: () => { inner.mute = true; },
			leave: () => { win.document.hasFocus = () => false; for (const fn of blurs) fn({ type: 'blur' }); return new Promise((then) => setTimeout(() => then(inner.gone), 20)); },
			frame: (ms) => { const fn = win.next; win.next = null; if (fn) fn(ms); } })
			: n ? setTimeout(wait, 5, n - 1) : fail(new Error('the game did not load')));
		wait(200);
	});
}

/* One game by `seed` (0: a visitor who only fetches): every step of both dogs */
async function play(seed) {
	const { game, pad } = await page();
	const log = [[], []];
	let s = seed;
	const rnd = () => (s = (s * 1103515245 + 12345) % 2147483648) / 2147483648;
	const run = (mask, seconds) => {
		for (let t = 0; t < seconds - 1e-9; t += STEP) {
			const st = game.state;
			pad(st.party || st.complete ? 0 : mask);    /* a press after the end would begin a new game */
			game.step(STEP, true);
			game.state.players.forEach((p, i) => log[i].push({ t: game.state.elapsed, x: Math.round(p.x), face: p.face,
				air: p.mode !== 'ground' && p.mode !== 'nap', pose: p.pose.replace(/\d+$/, ''), pad: mask }));
		}
	};
	/* Player 2 to his bubble, as a visitor at a keyboard: a walk into a low
	 * one, a jump under one a jump away, a flight to the rest */
	const fetch = (seconds) => {
		for (let t = 0; t < seconds; t += STEP) {
			const st = game.state, you = st.players[1], b = st.bubbles[1], had = you.count;
			let m = 0;
			if (b) {
				const dx = b.x - you.x, dy = b.y - (you.y - 17), height = GROUND - b.y;
				if (height < 26) m |= dx > 0 ? RIGHT : LEFT;
				else if (height < 58) { if (Math.abs(dx) > 8) m |= dx > 0 ? RIGHT : LEFT; else if (you.mode === 'ground') m |= A; }
				else { m |= A; if (Math.abs(dx) > 5) m |= dx > 0 ? RIGHT : LEFT; if (you.mode !== 'ground' && Math.abs(dy) > 5) m |= dy > 0 ? DOWN : UP; }
			}
			run(m, STEP);
			if (game.state.players[1].count > had) break;
		}
		pad(0);
	};
	const side = () => (rnd() < 0.5 ? LEFT : RIGHT);
	let slept = false;
	const wander = () => {
		if (!seed) { run(0, 6); return; }
		for (let k = 0; k < 4; k++) {
			const what = rnd();
			if (seed % 4 === 1 && !slept) {              /* Down held past hold-egg: asleep; a push wakes him */
				slept = true;
				run(DOWN, 7.5);
				run(DOWN | RIGHT, 0.1);
				run(0, 1.4);
			} else if (what < 0.2) { run(DOWN | side(), 0.9); run(0, 0.4); }   /* a crawl */
			else if (what < 0.35) {                           /* to Player 1's own place, and stands there */
				const to = game.state.players[0].x + (rnd() - 0.5) * 14;
				for (let t = 0; t < 3 && Math.abs(game.state.players[1].x - to) > 2; t += STEP) run(game.state.players[1].x < to ? RIGHT : LEFT, STEP);
				run(0, 0.6 + rnd());
			} else if (what < 0.6) { run(A | side(), 0.2); run(side(), 0.5); run(0, 0.5); }
			else if (what < 0.85) { run(A | UP, 0.8 + rnd()); run(A | side(), 0.6 + rnd()); run(A | DOWN, 0.4); run(0, 1.2); }
			else { run(B, 0.1); run(0, 0.8); }
		}
	};
	run(RIGHT, 0.3);
	for (let n = 0; n < 4; n++) { fetch(20); if (n < 3) wander(); }
	for (let t = 0; t < 40 && game.state.score < 8; t += 0.5) run(0, 0.5);
	run(0, 7);
	return { log, score: game.state.score };
}

/* What is not smooth in a game's steps: a line for each fault */
function faults(seed, { log, score }) {
	const out = [];
	for (const i of [0, 1]) {
		const L = log[i], name = i ? 'Zyper' : 'Shurastey', own = i === 0 || !seed;   /* the wandering visitor turns as his pad says */
		const at = (k) => `${name} at ${L[k].t.toFixed(2)} s, ${L[k].air ? 'off' : 'on'} the ground`;
		let from = 0;
		for (let k = 1; k <= L.length; k++) {
			if (k < L.length && L[k].air === L[from].air && L[k].t >= L[k - 1].t) continue;
			const part = L.slice(from, k);
			let turns = 0, last = 0, lastAt = 0, prev = 0, prevAt = 0, change = null;
			for (let j = 1; j < part.length; j++) {
				if (part[j].face !== part[j - 1].face) turns++;
				if (part[j].pose !== part[j - 1].pose) {
					if (change && part[j].pose === change.from && j - change.at < 6)
						out.push(`${at(from + j)}: ${change.from}, then ${part[j - 1].pose} for ${j - change.at} frames, then ${change.from} again`);
					change = { at: j, from: part[j - 1].pose };
				}
				const d = Math.sign(part[j].x - part[j - 1].x);
				if (!d) continue;
				if (last && d !== last) {
					if (own && prev && d === prev && j - prevAt < 40) out.push(`${at(from + j)}: his place goes one way, back and the first way again`);
					prev = last;
					prevAt = lastAt;
				}
				last = d;
				lastAt = j;
			}
			if (i === 0 && part[0].air && turns > 1) out.push(`${at(from)}: ${turns} turns before he is down again`);
			from = k;
		}
		let one = -1, two = -1;
		for (let k = 1; k < L.length; k++) {
			if (L[k].face === L[k - 1].face) continue;
			if (own && two >= 0 && L[k].t > two && L[k].t - two < 0.5) out.push(`${at(k)}: three turns within half a second`);
			two = one;
			one = L[k].t;
		}
	}
	const seen = new Set(log[1].map((r) => r.pose));
	if (seed % 4 === 1) for (const pose of ['doze', 'nap', 'stretch']) if (!seen.has(pose)) out.push(`Zyper was to fall asleep and wake, and was never in his ${pose}`);
	if (score !== 8) out.push(`the game ended with ${score} toys, not 8`);
	return out.map((line) => `game ${seed}: ${line}`);
}

/* The same game drawn `fps` times a second, by the page's own frames: what is
 * wrong with it, a line each */
async function slow(fps) {
	const { game, pad, frame } = await page(), out = [];
	let now = 1000;
	const run = (seconds) => { for (const end = now + seconds * 1000; now < end - 1e-6;) { now += 1000 / fps; frame(now); } };
	const you = () => game.state.players[1];
	const tap = (mask, held = 0) => { pad(held | mask); pad(held); };
	tap(A);                                        /* both between two frames, as every tap here */
	if (!game.state.running) out.push('a tap did not start the game');
	run(2);
	const t0 = game.state.elapsed, w0 = now;
	pad(LEFT);
	const x0 = you().x;
	run(1);
	pad(0);
	const ran = game.state.elapsed - t0, wall = (now - w0) / 1000;
	if (Math.abs(ran - wall) > 0.1) out.push(`${wall.toFixed(2)} s of the clock were ${ran.toFixed(2)} s of the game`);
	if (x0 - you().x < 40) out.push(`Left held for a second took him ${(x0 - you().x).toFixed(0)} px`);
	run(1);
	tap(A);
	run(1 / fps);
	if (you().mode === 'ground') out.push('a tap on A did not jump');
	run(2);
	pad(A);
	run(1 / fps);
	pad(0); pad(A);
	run(1 / fps);
	if (you().mode !== 'fly') out.push(`A let go and pressed again within a frame did not open the cape (${you().mode})`);
	pad(0);
	run(3);
	tap(B);
	run(1 / fps);
	if (!/bark/.test(you().pose)) out.push(`a tap on B did not bark (${you().pose})`);
	return out.map((line) => `at ${fps} frames a second: ${line}`);
}

/* Buttons that stay down, with the play page's beat: a line for each fault */
async function held() {
	const out = [];
	const begin = async (observed) => {
		const g = await page(observed);
		let now = 1000, mask = 0, beat = 0;
		g.hold = (m) => { mask = m; g.pad(m); };
		g.run = (seconds) => { for (const end = now + seconds * 1000; now < end - 1e-6;) {
			now += 1000 / 60;
			if (now - beat >= 100) { beat = now; if (mask) g.pad(mask); }
			g.frame(now);
		} };
		g.hitch = (ms) => { now += ms; g.frame(now); };
		g.hold(RIGHT); g.run(0.2); g.hold(0); g.run(0.5);
		return g;
	};
	let g = await begin();
	g.hold(START); g.run(0.25);
	if (g.game.state.running) out.push('START held for a quarter of a second did not leave the game paused');
	g.hold(0); g.run(0.1); g.hold(START); g.run(0.25); g.hold(0);
	if (!g.game.state.running) out.push('and pressed again it did not go on');
	g.hold(SELECT); g.run(0.25);
	const st = g.game.state;
	if (st.started || st.running) out.push('SELECT held did not leave the game at its start');
	g = await begin();
	g.hold(DOWN); g.run(7); g.hold(0); g.run(0.2);
	g.hold(START); g.run(0.05); g.hold(0); g.run(0.1);
	g.hold(START); g.run(0.25); g.hold(0);
	if (!g.game.state.running || g.game.state.players[1].mode !== 'nap') out.push(`START held to go on woke Zyper from his sleep (${g.game.state.players[1].mode})`);
	/* A phone's page that cannot answer: told once, not for ever */
	g = await begin();
	g.hold(RIGHT); g.run(0.2); g.mute();
	const told = await g.leave();
	if (told !== 1) out.push(`a page that does not answer was told to let go ${told} times`);
	g = await begin();
	g.hold(RIGHT);
	const x0 = g.game.state.players[1].x;
	g.hitch(400);
	const jump = Math.abs(g.game.state.players[1].x - x0);
	if (jump > 96 * 3 / 60 + 0.01) out.push(`one frame of 0.4 s took him ${jump.toFixed(1)} px at once`);
	g.run(0.3);
	const gone = await g.leave();
	if (gone) g.hold(0);                           /* play.js forgets its keys then (letGo) */
	g.run(0.25);
	if (g.game.state.running) out.push('the window left with Right held: the game went on again behind the other window');
	if (!gone) out.push('the window left with Right held: the phone\'s page was not told to let go');
	/* Out of view and back between two of the browser's reports: both come at once, the oldest first, and the last is how it is */
	const views = [];
	g = await begin(views);
	views[0]([{ isIntersecting: false }, { isIntersecting: true }]);
	g.run(0.1);
	if (!g.game.state.running || !g.game.state.visible) out.push(`out of view and back in one report: the game took the first for how it is (running ${g.game.state.running}, visible ${g.game.state.visible})`);
	views[0]([{ isIntersecting: true }, { isIntersecting: false }]); await new Promise((then) => setTimeout(then, 600));
	if (g.game.state.running) out.push('and back and out again in one report did not pause it');
	/* Dark, then light, with no word from the browser: Chrome sends none when the page has asked in between, and it asks at each picture */
	g = await begin();
	const day = g.sky();
	g.night(true); g.run(0.1);
	const night = g.sky();
	g.night(false); g.run(0.1);
	if (night === day) out.push('the page went dark and the valley stayed in the day');
	if (g.sky() !== day) out.push('the page went light again and the valley did not');
	/* Out of view for a moment, and for longer; and the end goes on by itself when it is back */
	const at = [];
	g = await begin(at);
	const wait = (ms) => new Promise((then) => setTimeout(then, ms));
	at[0]([{ isIntersecting: false }]); await wait(60); at[0]([{ isIntersecting: true }]); await wait(500); g.run(0.1);
	if (!g.game.state.running) out.push('out of view for 60 ms paused the game');
	at[0]([{ isIntersecting: false }]); await wait(600);
	if (g.game.state.running) out.push('out of view for 600 ms did not pause it');
	at[0]([{ isIntersecting: true }]); await wait(20);
	if (g.game.state.running) out.push('back in view, a game in play went on with no press');
	/* The end: played by the check's own steps, the last seconds with Right held */
	g = await begin(at);
	const { game, pad } = g;
	for (let t = 0; t < 300 && !game.state.party; t += STEP) {
		const s = game.state, you = s.players[1], b = s.bubbles[1];
		let m = 0;
		if (b) {
			const dx = b.x - you.x, dy = b.y - (you.y - 17), height = GROUND - b.y;
			if (Math.abs(dx) > 5) m |= dx > 0 ? RIGHT : LEFT;
			if (height >= 26 && (height >= 58 || Math.abs(dx) <= 8)) m |= A;
			if (you.mode !== 'ground' && Math.abs(dy) > 5) m |= dy > 0 ? DOWN : UP;
			if (you.mode === 'ground' && game.state.pad & A) m &= ~A;
		}
		pad(m);
		game.step(STEP, true);
	}
	if (!game.state.party) out.push('the game did not come to its end');
	const stage = at[at.length - 1];
	g.run(1); stage([{ isIntersecting: false }]); await wait(600);
	if (g.game.state.running) out.push('the end out of view did not pause');
	stage([{ isIntersecting: true }]); await wait(20);
	if (!g.game.state.running) out.push('the end, back in view, did not go on by itself');
	g.hold(RIGHT); g.run(8);
	if (!game.state.complete) out.push('a side held as the game ended took the end away for a new game');
	g.hold(0); g.run(0.1); g.hold(A); g.run(0.1); g.hold(0);
	if (!game.state.running || game.state.score) out.push('and a new press after the end did not begin a new game');
	return out;
}

(async () => {
	let bad = 0, steps = 0, crawls = 0;
	for (let seed = 0; seed < GAMES; seed++) {
		const played = await play(seed), found = faults(seed, played);
		if (played.log[1].some((r) => r.pose === 'crawl')) crawls++;
		steps += played.log[0].length;
		bad += found.length;
		if (why || found.length) for (const line of found.slice(0, why ? found.length : 4)) console.log('FAIL ' + line);
	}
	for (const line of await held()) { bad++; console.log('FAIL ' + line); }
	for (const fps of [30, 12, 5]) for (const line of await slow(fps)) { bad++; console.log('FAIL ' + line); }
	if (!crawls) { bad++; console.log('FAIL Zyper never crawled in any game'); }
	console.log(`check-site-p2-smooth: ${GAMES} games, ${steps} steps, ${bad} faults`);
	process.exit(bad ? 1 : 0);
})().catch((e) => { console.error('check-site-p2-smooth: ' + e.message); process.exit(1); });
