/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame of a page the handheld serves to a friend's browser, the script
 * half of frame.css: NES Player 2's play page (play.js), and any other page
 * that loads this file before its own. It gives window.FRAME:
 *
 *   t(id, ...args), tn(id, n, ...args)   the handheld's words
 *   fullPage(title, line, opts)          a state that takes the whole page
 *   clearPage()                          and the page back
 *   gate({ onPin })                      the PIN's four boxes, set up once;
 *     gate.up(msg) .down() .wrong(left) .locked() .closed(text)
 *     .unreachable() .busy()
 *   noZoom(inPad)                        nothing zooms the page
 *   sound.on() .set(bool) .bind(input, words, onChange)
 *                                        the Sound switch's remembered choice
 *
 * It builds no markup: the bar, the gate and the whole-page state are in the
 * page's own HTML, with the classes frame.css names, and this file finds
 * them by those. It writes no HTML text and no style attribute, so a page
 * may forbid inline style and script. Nothing in it names a folder.
 *
 * Nothing here is newer than Safari 13, so a page can still say that a
 * browser is too old for it after this file has run.
 */
'use strict';

const FRAME = (() => {
	/* ---- words ----------------------------------------------------------
	 *
	 * The handheld's language: /i18n.js, loaded before this file, is the
	 * server's res/web/i18n/<code>.js for the language that is on, which
	 * tools/i18n.py writes from res/strings. t(id, ...) is the string of
	 * that ID with its %d and %s filled, as app.js's t; tn(id, n, ...) the
	 * form a count of n takes, filled with n when nothing else is given.
	 * tools/i18n.py counts a string as used only where its ID is written
	 * out in quotes, in a call of t or tn or in a data-t attribute: an ID is
	 * never built from pieces. */
	const WORDS = window.ZYPEROS_STRINGS || {};
	const PLURAL = window.ZYPEROS_PLURAL || ((n) => (n === 1 ? 0 : 1));

	function format(w, args) {
		let at = 0;
		return w.replace(/%(?:(\d+)\$)?([sd%])/g, (m, pos, c) =>
			c === '%' ? '%' : !args.length ? m : String(args[pos ? pos - 1 : at++]));
	}

	function t(id, ...args) {
		const w = WORDS[id];
		return format(typeof w === 'string' ? w : id, args);
	}

	function tn(id, n, ...args) {
		const w = WORDS[id];
		return format(Array.isArray(w) ? w[PLURAL(n)] : typeof w === 'string' ? w : id, args.length ? args : [n]);
	}

	document.documentElement.lang = window.ZYPEROS_LANG || 'en';
	for (const e of document.querySelectorAll('[data-t]')) e.textContent = t(e.dataset.t);
	for (const e of document.querySelectorAll('[data-t-aria]')) e.setAttribute('aria-label', t(e.dataset.tAria));

	const one = (sel) => document.querySelector(sel);

	/* ---- a state that takes the whole page --------------------------------
	 *
	 * The page's .full, with its h1 and its p: a title and one line, under
	 * Zyper. The page's root (.page) goes but for it. opts.panel puts the
	 * words on a surface panel; opts.under leaves the bar to be seen. Said
	 * again with the same words, nothing is written, so a screen reader
	 * reads a state once. */
	function fullPage(title, line, opts) {
		const full = one('.full'), page = one('.page');
		if (!full) return;
		const h = full.querySelector('h1'), p = full.querySelector('p');
		if (h && h.textContent !== title) h.textContent = title;
		if (p && p.textContent !== line) p.textContent = line;
		full.classList.toggle('panel', !!(opts && opts.panel));
		if (page) {
			page.classList.add('whole');
			page.classList.toggle('under', !!(opts && opts.under));
		}
		full.hidden = false;
	}

	function clearPage() {
		const full = one('.full'), page = one('.page');
		if (full) full.hidden = true;
		if (page) page.classList.remove('whole', 'under');
	}

	/* ---- the PIN's gate ---------------------------------------------------
	 *
	 * The page's .gate: four boxes, one digit each, as File Transfer's, and
	 * a line under them. The fourth digit calls onPin with the four, and the
	 * boxes wait (busy) until the page says what came of it: down(), or one
	 * of the lines. Digits come from a key, a paste or a phone's one-time
	 * code. */
	let boxes = [], row = null, msg = null, panel = null, onPin = null;
	let checking = false;       /* a typed PIN on its way: the gate waits */

	function focusFirstEmpty() {
		const i = boxes.findIndex((b) => !b.value);
		if (boxes.length) boxes[i < 0 ? boxes.length - 1 : i].focus();
	}

	/* The gate shown, saying `text` (a wrong PIN's, a closed door's) or
	 * nothing, its boxes empty */
	function up(text) {
		if (!panel) return;
		checking = false;
		panel.hidden = false;
		msg.textContent = text || '';
		boxes.forEach((b) => { b.value = ''; });
		row.classList.remove('busy');
		row.classList.toggle('bad', !!text);
		focusFirstEmpty();
	}

	function down() {
		checking = false;
		if (panel) panel.hidden = true;
	}

	function landed() {
		const d = boxes.map((b) => b.value).join('');
		if (d) {
			row.classList.remove('bad');
			msg.textContent = '';
		}
		if (checking || d.length !== boxes.length) return;
		checking = true;
		row.classList.add('busy');
		if (onPin) onPin(d);
	}

	/* Digits laid into the boxes from `at`; the fourth sends them */
	function fill(at, text) {
		const ds = text.replace(/\D/g, '');
		for (let i = 0; i < ds.length && at + i < boxes.length; i++) boxes[at + i].value = ds[i];
		boxes[Math.min(at + ds.length, boxes.length - 1)].focus();
		landed();
	}

	function gate(o) {
		panel = one('.gate');
		if (!panel) return;
		onPin = o && o.onPin;
		row = panel.querySelector('.boxes');
		msg = panel.querySelector('.msg');
		boxes = [...row.querySelectorAll('input')];
		boxes.forEach((b, i) => {
			b.setAttribute('aria-label', i ? t('gate.digit', i + 1) : t('gate.digit_first', 1));
			b.addEventListener('input', () => {
				const v = b.value;
				b.value = '';
				fill(i, v);
			});
			b.addEventListener('paste', (e) => {
				e.preventDefault();
				boxes.forEach((x) => { x.value = ''; });
				fill(0, (e.clipboardData || window.clipboardData).getData('text'));
			});
			b.addEventListener('keydown', (e) => {
				if (e.key === 'Backspace' && !b.value && i > 0) {
					e.preventDefault();
					boxes[i - 1].value = '';
					boxes[i - 1].focus();
					landed();
				} else if (e.key === 'ArrowLeft' && i > 0) {
					e.preventDefault();
					boxes[i - 1].focus();
				} else if (e.key === 'ArrowRight' && i < boxes.length - 1) {
					e.preventDefault();
					boxes[i + 1].focus();
				}
			});
			b.addEventListener('focus', () => b.select());
		});
		const form = panel.querySelector('form');
		if (form) form.addEventListener('submit', (e) => { e.preventDefault(); landed(); });
		/* A digit typed with no box under the cursor goes into the first empty one */
		document.addEventListener('keydown', (e) => {
			if (panel.hidden || checking || boxes.includes(document.activeElement)) return;
			if (e.ctrlKey || e.metaKey || e.altKey || !/^[0-9]$/.test(e.key)) return;
			e.preventDefault();
			const i = boxes.findIndex((b) => !b.value);
			fill(i < 0 ? boxes.length - 1 : i, e.key);
		});
	}
	gate.up = up;
	gate.down = down;
	gate.busy = () => checking;
	/* A wrong PIN, with the tries that are left when the server says them */
	gate.wrong = (left) => up(Number.isInteger(left) ? tn('gate.wrong_left', left) : t('gate.wrong'));
	/* This address waits before its next try */
	gate.locked = () => up(t('gate.locked'));
	/* No PIN is taken any more: the page's own sentence of what to do */
	gate.closed = (text) => up(text);
	/* A typed PIN that got no answer */
	gate.unreachable = () => up(t('gate.unreachable'));

	/* ---- no zoom ----------------------------------------------------------
	 *
	 * A page like these is a pad or a picture: a double tap or a pinch that
	 * zooms it leaves it half off the screen, and in iOS's sign-in sheet,
	 * which has no way out of a zoom, it stayed so (2026-11-13). So nothing
	 * zooms it: the viewport's limits (the page's HTML), which iOS's sign-in
	 * sheet keeps and Safari drops; touch-action: none on every element
	 * (frame.css), which Safari keeps for a double tap and a pinch both; and
	 * here, cancelled: Safari's own gesture events, a second tap within a
	 * double tap's time, and two fingers that move anywhere but where the
	 * page says they may (inPad(touches) true: a pad's own two thumbs). A
	 * tap on a switch is never cancelled, or a quick second one would not
	 * switch it. And a zoom that comes anyway is undone where the limits
	 * hold (the sign-in sheet; Chrome): they are put again, which brings the
	 * page back to 1. */
	const DOUBLE_TAP_MS = 350;

	function noZoom(inPad) {
		const stop = (e) => { if (e.cancelable) e.preventDefault(); };
		const opts = { passive: false };
		for (const kind of ['gesturestart', 'gesturechange', 'gestureend'])
			document.addEventListener(kind, stop, opts);
		document.addEventListener('dblclick', stop, opts);
		let tapped = -DOUBLE_TAP_MS;
		document.addEventListener('touchend', (e) => {
			if (e.touches.length) return;
			if (e.target.closest && e.target.closest('label, input')) return;
			if (e.timeStamp - tapped < DOUBLE_TAP_MS) stop(e);
			tapped = e.timeStamp;
		}, opts);
		document.addEventListener('touchmove', (e) => {
			if (e.touches.length > 1 && !(inPad && inPad(e.touches))) stop(e);
		}, opts);
		const meta = one('meta[name="viewport"]');
		const vv = window.visualViewport;
		if (!meta || !vv) return;
		/* The limits as the page has them, and the same a hair looser: put
		 * one after the other, the second one takes even where the first was
		 * already there */
		const limits = meta.getAttribute('content');
		const nudged = limits.replace(/maximum-scale=1\b/, 'maximum-scale=1.001');
		vv.addEventListener('resize', () => {
			if (vv.scale <= 1.01 || nudged === limits) return;
			meta.setAttribute('content', nudged);
			requestAnimationFrame(() => meta.setAttribute('content', limits));
		});
	}

	/* ---- the Sound switch's choice ------------------------------------------
	 *
	 * Whether this browser wants the handheld's sound: off until the friend
	 * says so, and kept for the next visit (localStorage; as long as the
	 * page where there is none). How the sound comes and plays is the
	 * page's own; this is only the choice, so every page keeps it one way.
	 * bind() wires a .switch's checkbox to it: the box shows the choice, a
	 * change keeps it, the label beside the box is words.on or words.off
	 * when the page gives them, and onChange(on) is called at each change,
	 * inside the tap a browser wants before it plays anything. */
	const SOUND_KEY = 'zyperos.sound';
	let wanted = false;
	try { wanted = localStorage.getItem(SOUND_KEY) === '1'; } catch (e) { /* no storage */ }

	const sound = {
		on: () => wanted,
		set(on) {
			wanted = !!on;
			try { localStorage.setItem(SOUND_KEY, wanted ? '1' : '0'); } catch (e) { /* as long as the page, then */ }
		},
		bind(input, words, onChange) {
			const label = input.parentNode && input.parentNode.querySelector('span');
			const show = () => {
				input.checked = wanted;
				if (label && words) label.textContent = wanted ? words.on : words.off;
			};
			show();
			input.addEventListener('change', () => {
				sound.set(input.checked);
				show();
				if (onChange) onChange(wanted);
			});
		},
	};

	return { t, tn, fullPage, clearPage, gate, noZoom, sound };
})();
