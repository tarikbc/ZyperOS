/* SPDX-License-Identifier: GPL-3.0-only */
/* A private network's sign-in on a phone (mesh.html, src/hare.h's
 * hare_only_mesh). The token goes to the handheld and is kept nowhere here. */
'use strict';

const WORDS = window.ZYPEROS_STRINGS || {};
const PLURAL = window.ZYPEROS_PLURAL || ((n) => (n === 1 ? 0 : 1));
const $ = (id) => document.getElementById(id);

/* A string by its name, and one that counts, as app.js has them */
function format(s, args) {
	let at = 0;

	return s.replace(/%(?:(\d+)\$)?([sd%])/g, (m, pos, c) => (c === '%' ? '%' : String(args[pos ? pos - 1 : at++])));
}
function t(name, ...args) {
	return format(typeof WORDS[name] === 'string' ? WORDS[name] : name, args);
}
function tn(name, n) {
	const w = WORDS[name];

	return format(Array.isArray(w) ? w[PLURAL(n)] : typeof w === 'string' ? w : name, [n]);
}

document.documentElement.lang = window.ZYPEROS_LANG || 'en';

for (const e of document.querySelectorAll('[data-t], [data-t-aria], [data-t-placeholder]')) {
	if (e.dataset.t) e.textContent = t(e.dataset.t);
	if (e.dataset.tAria) e.setAttribute('aria-label', t(e.dataset.tAria));
	if (e.dataset.tPlaceholder) e.placeholder = t(e.dataset.tPlaceholder);
}

const still = matchMedia('(prefers-reduced-motion: reduce)');
/* A time of DESIGN.md 8.2, from the page's tokens */
const ms = (name) => parseFloat(getComputedStyle(document.documentElement).getPropertyValue('--t-' + name)) || 0;

const boxes = [...$('boxes').querySelectorAll('input')];
let checking = false;

function show(id) {
	$('gate').hidden = id !== 'gate';
	$('mesh').hidden = id !== 'mesh';
	/* with no key from the code the page says that the Wi-Fi carries it open */
	$('plain').hidden = !!sealKey();
}

/* ---- Zyper, as on File Transfer's PIN screen (DESIGN.md 11.15): the one on
 * the page that shows. He blinks at rest, shuts his eyes while the PIN is
 * typed, cocks his head at what is wrong and hops at what is right. */

const zy = () => document.querySelector('section:not([hidden]) .zy');

function pose(name, time, then) {
	const z = zy();

	if (!z) { if (then) then(); return; }
	z.classList.remove('shut', 'tilt', 'hop');
	z.classList.add(name);
	setTimeout(() => { z.classList.remove(name); if (then) then(); }, name === 'hop' && still.matches ? 0 : time);
}
const wrong = (then) => pose('tilt', ms('hold-zyper-fail'), then);
const right = (then) => pose('hop', ms('zyper-hop'), then);

(function blink() {
	const gap = ms('zyper-blink-gap');

	if (still.matches) return;
	setTimeout(() => {
		const z = zy();

		if (z && !/shut|tilt|hop/.test(z.className)) pose('shut', ms('zyper-blink'), typing);
		blink();
	}, gap + Math.random() * gap);
})();

/* ---- the PIN */

const digits = () => boxes.map((b) => b.value).join('');

/* His eyes are shut while there are digits */
function typing() {
	if (!$('gate').hidden) zy().classList.toggle('shut', !!digits() && !checking);
}

function gate() {
	sessionStorage.removeItem(KEY);   /* an older code's: this one's PIN is not known */
	show('gate');
	$('gatemsg').textContent = '';
	for (const b of boxes) b.value = '';
	boxes[0].focus();
}

/* A wrong one stands in the warning color while he holds his head, then goes */
function wrongPin(words) {
	show('gate');
	$('gatemsg').textContent = words;
	$('boxes').classList.remove('busy');
	$('boxes').classList.add('bad');
	wrong(() => {
		$('boxes').classList.remove('bad');
		for (const b of boxes) b.value = '';
		checking = false;
		boxes[0].focus();
	});
}

async function sendPin(pin) {
	if (checking) return;
	checking = true;
	$('boxes').classList.add('busy');
	let r;

	try {
		/* First, under the code's key: this code was scanned. From then on the
		 * handheld takes no token that is not sealed, so the PIN, which goes in
		 * the open, is worth nothing to who reads it off the air. */
		if (sealKey()) {
			r = await fetch('/api/mesh/token', { method: 'POST', body: seal(sealKey(), 'hello') });
			if (!r.ok) return wrongPin((await r.text()).split('\n')[1] || t('gate.unreachable'));
		}
		r = await fetch('/api/auth', { method: 'POST', body: pin });
	} catch (err) {
		return wrongPin(t('gate.unreachable'));
	}
	if (!r.ok) {
		const said = await r.text().catch(() => ''), left = /(\d+) tr(y|ies) left/.exec(said);

		return wrongPin(r.status === 429 || /wait/.test(said) ? t('gate.locked')
		              : left ? tn('gate.wrong_left', +left[1]) : t('gate.wrong'));
	}
	right(() => {
		checking = false;
		$('boxes').classList.remove('busy');
		show('mesh');
	});
}

/* Digits from a key, a paste or a phone's autofill, laid in from `at` */
function fill(at, text) {
	const d = text.replace(/\D/g, '');

	for (let i = 0; i < d.length && at + i < boxes.length; i++) boxes[at + i].value = d[i];
	boxes[Math.min(at + d.length, boxes.length - 1)].focus();
	$('gatemsg').textContent = '';
	typing();
	if (boxes.every((b) => b.value)) sendPin(digits());
}

boxes.forEach((b, i) => {
	b.setAttribute('aria-label', i ? t('gate.digit', i + 1) : t('gate.digit_first', 1));
	b.addEventListener('focus', () => b.select());
	b.addEventListener('input', () => {
		const v = b.value;

		b.value = '';
		fill(i, v);
	});
	b.addEventListener('paste', (e) => {
		e.preventDefault();
		for (const x of boxes) x.value = '';
		fill(0, e.clipboardData.getData('text'));
	});
	b.addEventListener('keydown', (e) => {
		const to = e.key === 'ArrowLeft' || (e.key === 'Backspace' && !b.value) ? i - 1 : e.key === 'ArrowRight' ? i + 1 : -1;

		if (to < 0 || to >= boxes.length) return;
		e.preventDefault();
		if (e.key === 'Backspace') { boxes[to].value = ''; typing(); }
		boxes[to].focus();
	});
});
$('pinform').addEventListener('submit', (e) => e.preventDefault());

/* ---- the seal: src/meshseal.h's, with the key the code carries after its
 * #. A page over plain HTTP has no crypto.subtle, so SHA-256 is here. The key
 * stays with the tab, since a phone may load the page again after a visit to
 * Nord's. */

const KEY = 'zyperos-mesh-key';
const bytes = (s) => Uint8Array.from(s, (c) => c.charCodeAt(0));
const hex = (a) => [...a].map((b) => b.toString(16).padStart(2, '0')).join('');

/* The first 32 bits of the fractions of the first primes' roots, FIPS 180-4 */
const primes = (n) => {
	const p = [];

	for (let i = 2; p.length < n; i++) if (p.every((q) => i % q)) p.push(i);
	return p;
};
const frac = (x) => ((x - Math.floor(x)) * 2 ** 32) | 0;
const K = primes(64).map((p) => frac(Math.cbrt(p)));
const H = primes(8).map((p) => frac(Math.sqrt(p)));

function sha256(msg) {
	const len = msg.length, all = new Uint8Array(((len + 72) >> 6) << 6), at = new DataView(all.buffer);
	const h = H.slice(), w = new Int32Array(64), r = (x, n) => (x >>> n) | (x << (32 - n));

	all.set(msg);
	all[len] = 0x80;
	at.setUint32(all.length - 4, len * 8);
	for (let o = 0; o < all.length; o += 64) {
		let [a, b, c, d, e, f, g, x] = h;

		for (let i = 0; i < 64; i++) {
			if (i < 16) w[i] = at.getInt32(o + 4 * i);
			else {
				const p = w[i - 15], q = w[i - 2];

				w[i] = w[i - 16] + (r(p, 7) ^ r(p, 18) ^ (p >>> 3)) + w[i - 7] + (r(q, 17) ^ r(q, 19) ^ (q >>> 10));
			}
			const t1 = (x + (r(e, 6) ^ r(e, 11) ^ r(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i]) | 0;
			const t2 = ((r(a, 2) ^ r(a, 13) ^ r(a, 22)) + ((a & b) ^ (a & c) ^ (b & c))) | 0;

			[x, g, f, e, d, c, b, a] = [g, f, e, (d + t1) | 0, c, b, a, (t1 + t2) | 0];
		}
		[a, b, c, d, e, f, g, x].forEach((v, i) => { h[i] = (h[i] + v) | 0; });
	}
	const out = new DataView(new ArrayBuffer(32));

	h.forEach((v, i) => out.setInt32(4 * i, v));
	return new Uint8Array(out.buffer);
}

function hmac(key, text) {
	const pad = (x, rest) => {
		const b = new Uint8Array(64 + rest.length).fill(x, 0, 64);

		key.forEach((k, i) => { b[i] ^= k; });
		b.set(rest, 64);
		return b;
	};

	return sha256(pad(0x5c, sha256(pad(0x36, bytes(text)))));
}

function seal(key, token) {
	const nonce = hex(crypto.getRandomValues(new Uint8Array(16)));
	const hide = hmac(bytes(key), 'mesh token: hide'), lock = hmac(bytes(key), 'mesh token: seal');
	let block;
	/* what is longer than any token is cut, and no token either way */
	const hidden = hex(new TextEncoder().encode(token).slice(0, 100).map((b, i) => {
		if (i % 32 === 0) block = hmac(hide, `${nonce}:${i / 32}`);
		return b ^ block[i % 32];
	}));

	return `1.${nonce}.${hidden}.${hex(hmac(lock, `${nonce}:${hidden}`))}`;
}

const sealKey = () => sessionStorage.getItem(KEY) || '';

/* ---- the token */

function say(words, bad) {
	$('msg').textContent = words;
	$('msg').classList.toggle('ok', !bad);
}

/* How the handheld gets on, asked until it is over */
async function follow() {
	for (;;) {
		await new Promise((r) => setTimeout(r, 1000));
		let state;

		try {
			const r = await fetch('/api/mesh', { cache: 'no-store' });

			if (r.status === 401) { say(t('mesh.look'), true); return; }
			state = (await r.json()).state;
		} catch (err) {
			say(t('mesh.look'), true);
			return;
		}
		if (state === 'up') {
			$('title').textContent = t('mesh.joined');
			$('lead').textContent = t('mesh.joined_next');
			$('how').hidden = true;
			say('');
			right();
			return;
		}
		if (state === 'refused') {
			$('how').classList.remove('busy');
			$('join').disabled = false;
			say(t('mesh.refused'), true);
			wrong();
			$('token').focus();
			return;
		}
		if (state === 'failed') { say(t('mesh.look'), true); return; }
	}
}

$('tokenform').addEventListener('submit', async (e) => {
	e.preventDefault();
	const text = $('token').value.trim(), key = sealKey();

	if (!text || $('join').disabled) return;
	$('join').disabled = true;
	say(t('mesh.joining'));
	try {
		const r = await fetch('/api/mesh/token', { method: 'POST', body: key ? seal(key, text) : text });

		if (r.ok) {
			$('token').value = '';
			$('how').classList.add('busy');
			follow();
			return;
		}
		$('join').disabled = false;
		if (r.status === 401) { say(''); gate(); return; }
		/* the reason, under the answer's own line (httpd_reply_status) */
		say((await r.text()).split('\n')[1] || t('mesh.look'), true);
		wrong();
	} catch (err) {
		$('join').disabled = false;
		say(t('mesh.look'), true);
	}
});

/* ---- the start: the code's link has the PIN after its #, which no server
 * is sent and which leaves the address at once */
{
	const [, pin, key] = /^#(\d{4})([\w-]{22})?$/.exec(location.hash) || [];

	/* a page asked for with an address of its own has no key of an older code */
	if (pin) sessionStorage.setItem(KEY, key || '');
	history.replaceState(null, '', location.pathname);
	if (pin) sendPin(pin);
	else fetch('/api/mesh', { cache: 'no-store' }).then((r) => (r.ok ? show('mesh') : gate()), gate);
}
