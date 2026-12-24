// ---- the footer's marquee (the user, 2026-12-21): the footer's note, and the SD card changes waiting, run in one line
// of their own above Back and Next, the window's whole width; centered and still when they fit, scrolling when they
// don't, a tiny Zyper on his way along between each. A new one joins the end and comes in from the right, the scroll
// never starting over; where it meets the one before it, a squish, sprung back. What has something to click (a link, a
// button) stops while the pointer is on the line, or a button in it has the keyboard. While working (Pause and Stop)
// it isn't there. With Reduce motion it doesn't scroll: the messages take turns, fading
(function marquee() {
	const $$ = (id) => document.getElementById(id);
	const still = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
	// the shared spring, as addfiles.js makes it (mkSpring(0.6, 8.5))
	const SPRING = (() => { const z = 0.6, wn = 8.5, wd = wn * Math.sqrt(1 - z * z), pts = []; for (let i = 0; i <= 60; i++) { const t = i / 60; pts.push((1 - Math.exp(-z * wn * t) * (Math.cos(wd * t) + (z * wn / wd) * Math.sin(wd * t))).toFixed(4)); } pts[60] = "1"; return "linear(" + pts.join(", ") + ")"; })();
	const band = document.createElement("div"); band.className = "mq";
	const view = document.createElement("div"); view.className = "mq-view"; band.append(view);
	const track = document.createElement("div"); track.className = "mq-track"; view.append(track);
	document.body.append(band);
	// the note's words, read out as they change: the note itself is off the screen, and the line's own copies would be
	// read twice, and again each time it's rebuilt
	const said = document.createElement("p"); said.className = "mq-said"; said.setAttribute("aria-live", "polite"); document.body.append(said);
	let lead = null, dogs = new Map();
	// (the first one belongs to the page, whichever of the footer messages it is)
	const idOf = (m) => m === lead ? "lead" : m.id || m.textContent;
	const dogOf = (m) => { const k = idOf(m); if (!dogs.has(k)) dogs.set(k, dogs.size); return dogs.get(k); };
	view.style.position = "relative";
	let key = "", turn = null, held = false, anims = [], running = false, page = null;
	// the messages still on their way in, by their words
	const flying = new Set();
	const v = 45 / 1000;	// its speed, px a millisecond
	// the squish, tuned by feel with the user (2026-12-21): the characters at each end that give, how far (px), how long
	// (ms), how much it swings as it settles (damping)
	const SQ = { chars: 4, give: 3, ms: 1100, swing: 0.22 };
	// every motion it has, so the pointer holds them all
	// (each leaves the list when it ends: one ended and played again runs over from its start, which was the jump to the
	// right when the pointer left)
	const play = (a) => { anims.push(a); a.addEventListener("finish", () => { anims = anims.filter((x) => x !== a); }); if (held) a.pause(); return a; };
	const stop = () => { for (const a of anims) { a.onfinish = null; a.cancel(); } anims = []; running = false; if (turn) { clearInterval(turn); turn = null; } };
	// a message's copy for the band: its words, and its buttons as stand-ins that click the real ones
	const copyOf = (m) => {
		const s = document.createElement("span"); s.className = "mq-m";
		s.dataset.t = m.textContent; s.dataset.k = idOf(m);
		const c = m.cloneNode(true), sel = "button, a";
		const real = m.matches(sel) ? [m] : [...m.querySelectorAll(sel)], made = c.matches(sel) ? [c] : [...c.querySelectorAll(sel)];
		made.forEach((b, i) => { if (real[i] && real[i].id) b.dataset.mqOf = real[i].id; b.removeAttribute("id"); b.classList.remove("mq-off"); b.addEventListener("click", (e) => { e.preventDefault(); e.stopPropagation(); real[i] && real[i].click(); }); });
		if (m.matches(sel)) s.append(c); else s.append(...c.childNodes);
		// its first and last few characters each in a span of their own, the ends that give when messages meet; split so
		// from the start, in every copy, so splitting them never moves a thing
		const nodes = [...s.childNodes], one = (ch, k) => { const e = document.createElement("span"); e.className = "mq-c " + k; e.textContent = ch; return e; };
		const head = [], tail = [], f = nodes[0], l = nodes[nodes.length - 1];
		if (f && f.nodeType === 3) { const t = f.textContent, n = Math.min(SQ.chars, Math.floor(t.length / 2)); head.push(...[...t.slice(0, n)].map((ch) => one(ch, "h"))); f.textContent = t.slice(n); }
		if (l && l.nodeType === 3) { const t = l.textContent, n = Math.min(SQ.chars, Math.floor(t.length / 2)); if (n > 0) { tail.push(...[...t.slice(t.length - n)].map((ch) => one(ch, "t"))); l.textContent = t.slice(0, t.length - n); } }
		const body = document.createElement("span"); body.className = "mq-body"; body.append(...nodes);
		s.replaceChildren(...head, body, ...tail);
		// the note's look: a warning's color; still waiting on something, its spinner before it
		s.classList.toggle("warn", m.classList.contains("warn"));
		if (m.id === "note") {
			const sp = $$("note-spin");
			if (sp && !sp.hidden) { const i = document.createElement("i"); i.className = "spin mq-spin"; i.setAttribute("aria-hidden", "true"); s.prepend(i); }
		}
		return s;
	};
	// between messages, a tiny Zyper on his way along (the user, 2026-12-21), a different one in each gap: the app's own
	// upright ones on the move (zyper/*.svg), and Super Zyper flying, each at his own pace, half size in the line's height.
	// Every one of them faces right as drawn, so each is turned to face the way the line goes; each is drawn low in his
	// frame, so each is raised by his own drawing's middle (measured over all his frames) to sit centered in the line.
	// [name, frames, ms a frame, width as drawn, his drawing's middle (of 42), flies]
	// (the line goes at 90 of his cells a second: a run, so he runs, with each thing he carries)
	const ZY = [["run", 8, 70, 48, 27], ["dash-bone", 8, 70, 57, 26.5], ["fly", 6, 90, 48, 25.5, true], ["dash-paper", 8, 70, 57, 26.5],
		["dash-card", 8, 70, 52, 26.5], ["pose-runcarry", 8, 70, 48, 26.5], ["dash-sock", 8, 70, 57, 26.5],
		["dash-game", 8, 70, 52, 26.5], ["dash-boot", 8, 70, 57, 26.5]];
	const dot = (i) => { const s = document.createElement("span"); s.className = "mq-sep";
		const [n, , , wd, mid, flies] = ZY[i % ZY.length], z = document.createElement("img");
		z.dataset.mqz = i % ZY.length; z.src = "zyper/" + n + "-0.svg"; z.alt = ""; z.width = wd / 2; z.height = 21;
		z.style.marginTop = (10.5 - mid / 2) + "px";
		if (flies) s.classList.add("mq-fly");
		s.style.width = wd / 2 + "px"; s.append(z); return s; };
	// his frames by how far he's gone, not by time (the user, 2026-12-21: his legs too slow for his speed; then, still
	// when he stops): a frame for each eighth of his stride, so his feet keep up with the ground at any speed, slowing as
	// the line slows, and standing as it stands. His stride as the app has him walk on the card page (carry-card, 97px a
	// second at 170px wide, 110ms a frame): 26 of his drawing's units a step cycle; running, his legs reach about twice as
	// far (run's frames), 52 (likely, by eye). Super Zyper flies on by time. None under Reduce motion, as the app's
	const legs = () => {
		if (!still() && !band.hidden) {
			const now = performance.now();
			for (const z of band.querySelectorAll("img[data-mqz]")) {
				const [n, f, ms, , , flies] = ZY[+z.dataset.mqz], x = z.getBoundingClientRect().left;
				if (z._x !== undefined) z._d = (z._d || 0) + Math.abs(x - z._x) * 2;	// (in his drawing's units: he's at half size)
				z._x = x;
				const i = flies ? Math.floor(now / ms) % f : zyStep(n, z._d || 0);
				const src = "zyper/" + n + "-" + i + ".svg";
				if (z.getAttribute("src") !== src) z.setAttribute("src", src);
			}
		}
		requestAnimationFrame(legs);
	};
	requestAnimationFrame(legs);
	// (trail: a dot after the last one too, so the next cycle follows it as the next message would)
	const group = (msgs, trail) => { const g = document.createElement("span"); g.className = "mq-g";
		msgs.forEach((m, i) => { if (i) g.append(dot(dogOf(m))); g.append(copyOf(m)); });
		if (trail) g.append(dot(dogOf(msgs[0])));
		return g; };
	const tick = () => {
		const foot = $$("bottom"), note = $$("note"), back = $$("back"), next = $$("next"), nb = $$("pending-n"), work = $$("work-ctl");
		if (!foot || !note || !next) return;
		const working = work && !work.hidden;
		const count = nb && !nb.hidden && nb.textContent.trim() ? nb : null;
		const more = $$("note-more");
		const keys = $$("note-key"), last = $$("restore-last"), mig = $$("imp-mig-note"), cardSay = $$("note-card");
		const indexM = $$("note-index"), pickM = $$("note-pick"), lockM = $$("note-lock"), lastM = $$("note-last");
		let msgs = working ? [] : [note.textContent.trim() ? note : null, pickM && pickM.textContent.trim() ? pickM : null, lockM && lockM.textContent.trim() ? lockM : null, lastM && lastM.textContent.trim() ? lastM : null, mig && mig.classList.contains("on") && state.step === "device" ? mig : null, cardSay && cardSay.textContent.trim() ? cardSay : null, indexM && indexM.textContent.trim() ? indexM : null, more && more.textContent.trim() ? more : null, keys && keys.textContent.trim() ? keys : null, last && !last.hidden ? last : null, count, ...document.querySelectorAll(".mq-sample")].filter(Boolean);
		note.classList.toggle("mq-off", !working);
		if (nb) nb.classList.toggle("mq-off", !working);
		const sp = $$("note-spin"); if (sp) sp.classList.toggle("mq-off", !working);
		const words = working ? "" : note.textContent.trim();
		if (said.textContent !== words) said.textContent = words;
		// the panel of changes waiting opened from the line's copy of its count: its state on every copy
		if (nb) for (const c of band.querySelectorAll('[data-mq-of="pending-n"]')) if (c.getAttribute("aria-expanded") !== nb.getAttribute("aria-expanded")) c.setAttribute("aria-expanded", nb.getAttribute("aria-expanded"));
		band.hidden = !msgs.length || next.offsetParent === null;
		// its own line above the buttons, the page's width (the user, 2026-12-21: between the buttons it was too narrow in a
		// narrow window); the footer grows by that line, on the spring, and back when there's nothing to say
		if (!foot.style.transition) foot.style.transition = "padding-top 420ms " + SPRING;
		foot.classList.toggle("mq-on", !band.hidden);
		// (what sits above the footer, a toast, goes by its height with the line: as it will be, not as it eases)
		const fh = (band.hidden ? 0 : 40) + 56 + "px";
		if (document.documentElement.style.getPropertyValue("--foot-h") !== fh) document.documentElement.style.setProperty("--foot-h", fh);
		if (band.hidden) { stop(); key = ""; return; }
		const fr = foot.getBoundingClientRect(), cs = getComputedStyle(foot);
		// edge to edge, the window's whole width (the user, 2026-12-21); its words run in and out at the window's edges
		const L = Math.round(fr.left), W = Math.round(fr.width);
		band.style.left = L + "px"; band.style.width = W + "px"; band.style.top = Math.round(fr.top + 1) + "px"; band.style.height = "30px";
		const k = msgs.map((m) => m.innerHTML + (m.classList.contains("warn") ? "!" : "")).join("\n") + "|" + ($$("note-spin") && !$$("note-spin").hidden) + "|" + W + "|" + still();
		if (k === key) return;
		// (another page: its line starts afresh, its first message in the middle, never in the old page's places)
		const fresh = page !== state.step; page = state.step;
		const first = !key; key = k;
		const vl = view.getBoundingClientRect().left, edge = view.clientWidth;
		// where each message is on screen now, by its words, so whatever happens next goes on from there (the user,
		// 2026-12-21: nothing jumps; a new message joins the end; the scroll never starts over)
		const old = [], was = running, ow = track.firstChild ? track.firstChild.getBoundingClientRect().width : 0;
		const seen = (x, w) => x + w > 0 && x < edge;
		// what's on screen now, to fade out if it goes
		const shown = first ? [] : [...track.querySelectorAll(".mq-m, .mq-sep")].map((e) => ({ e, b: e.getBoundingClientRect() })).filter((o) => seen(o.b.left - vl, o.b.width));
		if (track.firstChild && !first) {
			// (gone by in the first copy: the same place in the second)
			const a = track.firstChild.getBoundingClientRect(), adj = running && track.children.length > 1 && a.left - vl < -a.width ? a.width : 0;
			for (const m of track.firstChild.querySelectorAll(":scope > .mq-m")) { const b = m.getBoundingClientRect(); old.push({ t: m.dataset.t, k: m.dataset.k, x: b.left - vl, w: b.width }); }
		}
		lead = msgs[0];
		// (the line goes round: in the order they're on screen, the ones gone by at the end again)
		if (was) for (let n = old.length; n > 0 && old[0].x + old[0].w <= 0; n--) { const o = old.shift(); o.x += ow; old.push(o); }
		const now = msgs.map((m) => m.textContent);
		const was1 = (m) => old.find((o) => o.t === m.textContent) || old.find((o) => o.k === idOf(m) && !now.includes(o.t)) || null;
		let turned = false, place = (m) => { const o = was1(m); return o ? old.indexOf(o) : 1e3; };
		// (nothing of what's on screen stays, and the first message's place is out of sight: afresh too, never a blank line)
		if (old.length && !fresh && !msgs.some((m) => { const o = was1(m), x = o && o.x + o.w / 2; return o && x > 0 && x < edge; })) old.length = 0;
		if (fresh && old.length) {
			const stay = msgs.filter((m) => old.some((o) => o.t === m.textContent && seen(o.x, o.w)));
			const o0 = was1(lead), mid = o0 && o0.x + o0.w / 2;
			// another page with nothing in common on screen: its line starts afresh, its first message in the middle
			if (!stay.length) old.length = 0;
			// its first message's place out of sight: right after what stays, so it's the next to be seen
			else if (!(o0 && (o0.t === lead.textContent || mid > 0 && mid < edge))) {
				turned = true;
				if (o0) old.splice(old.indexOf(o0), 1);
				const after = Math.max(...stay.map((m) => old.indexOf(was1(m)))) + 0.5, p = place;
				place = (m) => m === lead ? after : p(m);
			}
		}
		if (old.length) { const at = new Map(msgs.map((m) => [m, place(m)])); msgs = [...msgs].sort((a, b) => at.get(a) - at.get(b)); }
		stop(); track.style.transform = "";
		const texts = msgs.map((m) => m.textContent), ids = msgs.map(idOf);
		// what goes, or whose words change, fades where it was, still on its way
		for (const g of view.querySelectorAll(".mq-ghost")) g.remove();
		const gone = (e) => { const m = e.classList.contains("mq-m") ? e : e.nextElementSibling; return m ? !texts.includes(m.dataset.t) : !texts.includes(e.parentElement.querySelector(".mq-m").dataset.t); };
		const vt = view.getBoundingClientRect().top;
		if (!still()) for (const { e, b } of shown) {
			if (!(old.length ? gone(e) : true)) continue;
			const g = document.createElement("span"); g.className = "mq-ghost"; g.setAttribute("aria-hidden", "true"); g.inert = true;
			g.style.cssText = "position:absolute;pointer-events:none;white-space:pre;left:" + (b.left - vl) + "px;top:" + (b.top - vt) + "px";
			const c = e.cloneNode(true); c.style.top = "0"; g.append(c); view.append(g);
			const a = g.animate([{ opacity: 1, transform: "none" }, { opacity: 0, transform: `translateX(${was ? -160 * v : 0}px)` }], { duration: 160, fill: "forwards" }); a.onfinish = () => g.remove();
		}
		// each one's place now: by its words; one whose words changed, by its place in the list
		const mine = msgs.map(was1);
		const swapped = mine.map((o, i) => !o || o.t !== texts[i]);
		const from = mine.map((o) => o ? o.x : null);
		track.replaceChildren(group(msgs)); band.classList.remove("mq-run", "mq-turn"); band.removeAttribute("title");
		const gw = track.firstChild.scrollWidth, room = view.clientWidth || W - 30;
		if (gw > room && still()) {
			// Reduce motion: one message at a time, fading between them
			band.classList.add("mq-turn"); let i = 0;
			const show = () => { if (held) return; track.replaceChildren(group([msgs[i]])); track.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 300 }); i = (i + 1) % msgs.length; };
			show(); if (msgs.length > 1) turn = setInterval(show, 4500);
			return;
		}
		const run = gw > room;
		if (run) {
			// the whole width (the user, 2026-12-21): in from the right edge, across, and out at the left; with no gap between
			// cycles: two copies, each ending on a dot, the second right after the first; when the first has gone by, the
			// second is where the first began, and round it goes
			band.classList.add("mq-run");
			track.replaceChildren(group(msgs, true), group(msgs, true));
			// (the second copy only shows the first again: not read out, not in the keyboard's way)
			track.lastChild.setAttribute("aria-hidden", "true");
			for (const b of track.lastChild.querySelectorAll("button, a")) b.tabIndex = -1;
		}
		const A = [...track.firstChild.querySelectorAll(":scope > .mq-m")], B = run ? [...track.lastChild.querySelectorAll(":scope > .mq-m")] : [];
		const nat = A.map((m) => m.getBoundingClientRect().left - vl);
		// (words that change while the line is still: over the old ones' middle)
		if (!was) A.forEach((m, i) => { if (mine[i] && swapped[i] && !flying.has(ids[i])) from[i] = mine[i].x + (mine[i].w - m.getBoundingClientRect().width) / 2; });
		const span = run ? track.firstChild.getBoundingClientRect().width : 0;
		// the ones on their way in: new, or still coming from before
		// (a line starting afresh, on a page of its own or the window's first: its first message in the middle on its own,
		// the rest coming in after it (the user, 2026-12-21))
		const start = !old.length;
		let comers = start ? texts.map((t, i) => i).slice(1) : texts.map((t, i) => from[i] === null && !(turned && ids[i] === "lead") || flying.has(ids[i]) ? i : -1).filter((i) => i >= 0);
		// the line placed so the first one that was there stays where it was; with none, in from the right edge
		const anchor = from.findIndex((x, i) => x !== null && !comers.includes(i));
		let base = anchor >= 0 ? from[anchor] - nat[anchor] : start ? (edge - A[0].offsetWidth) / 2 - nat[0] : run ? edge : 0;
		// (one on its way whose place has moved past it, the message ahead now longer: it moves over with the others)
		comers = comers.filter((i) => from[i] === null || from[i] - (nat[i] + base) > 0.5);
		flying.clear(); for (const i of comers) flying.add(ids[i]);
		if (!run && !comers.length && !start) base = 0;
		track.style.transform = `translateX(${base}px)`;
		// the line on its way: round and round, from where it is
		const go = (at) => {
			running = true; track.style.transform = "";
			const an = play(track.animate([{ transform: `translateX(${at}px)` }, { transform: `translateX(${-span}px)` }], { duration: Math.max(1, at + span) / v }));
			an.onfinish = () => { anims = anims.filter((x) => x !== an); play(track.animate([{ transform: "translateX(0)" }, { transform: `translateX(${-span}px)` }], { duration: span / v, iterations: Infinity })); };
		};
		// all of it fits: pushed to the middle at the speed they met at, carried a little past it, then back
		const settle = () => {
			track.style.transform = "";
			if (Math.abs(base) < 0.5) return;
			const over = Math.sign(base) * -Math.min(10, Math.abs(base) * 0.08), t1 = (Math.abs(base) + Math.abs(over)) / v, t2 = 420;
			play(track.animate([
				{ transform: `translateX(${base}px)`, easing: "cubic-bezier(.33, .33, .6, 1)" },
				{ transform: `translateX(${over}px)`, offset: t1 / (t1 + t2), easing: "cubic-bezier(.45, 0, .3, 1)" },
				{ transform: "none" }], { duration: t1 + t2 }));
		};
		const dotOf = (m) => m && m.previousElementSibling && m.previousElementSibling.classList.contains("mq-sep") ? m.previousElementSibling : null;
		// the ones that were there and now sit elsewhere (one before them went, or the line re-centered): glide there
		// (all in the same time, so none runs into the next; new words fade in, seen only as far as the ones beside them
		// have made room)
		// (the second copy's too: a line now shorter or longer had it somewhere else)
		const D = A.map((m, i) => comers.includes(i) ? null : from[i] === null ? 0 : from[i] - (nat[i] + base));
		const D2 = B.map((m, i) => D[i] === null || from[i] === null ? D[i] : D[i] + (was ? ow - span : 0));
		const all = [...A, ...B], Ds = [...D, ...D2];
		const glide = { duration: Math.max(450, ...Ds.map((d) => Math.abs(d || 0) / (v * 2.5))), easing: "cubic-bezier(.33, .33, .6, 1)" };
		all.forEach((m, i) => {
			const d = Ds[i]; if (d === null) return;
			const sep = dotOf(m) || (i === A.length ? track.firstChild.lastElementChild : null);
			if (Math.abs(d) >= 0.5) for (const e of [m, sep]) if (e && (e === m || e.classList.contains("mq-sep"))) play(e.animate([{ transform: `translateX(${d}px)` }, { transform: "none" }], { ...glide, composite: "add" }));
			if (start || !swapped[i % A.length]) return;
			const l = Math.max(0, ...Ds.slice(0, i).filter((x) => x !== null).map((x) => x - d)), r = Math.max(0, ...Ds.slice(i + 1).filter((x) => x !== null).map((x) => d - x));
			if (l || r) play(m.animate([{ clipPath: `inset(-6px ${r}px -6px ${l}px)` }, { clipPath: "inset(-6px 0px -6px 0px)" }], glide));
			m.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200, delay: 80, fill: "backwards", easing: "ease-out" });
		});
		// everything after an element in the line (both copies), which moves with it when it's pressed
		const after = (m) => { const out = []; let e = m.nextElementSibling; while (e) { out.push(e); e = e.nextElementSibling; } if (run && m.parentElement === track.firstChild) out.push(track.lastChild); return out; };
		// the ones coming in, each with the dot before it, at its speed, from the right edge (or from where it is, if it was
		// already on its way), never closer to the one ahead than they sit; each meets the one before it with a squish; the
		// first to arrive sets the line going
		let moved = false, ahead = -Infinity;
		const arrive = (i) => {
			flying.delete(ids[i]);
			if (i > 0) squish(A[i - 1], dotOf(A[i]), A[i], after(A[i]));
			if (!moved) { moved = true; if (run) go(base); else settle(); }
		};
		for (const i of comers) {
			const m = A[i], d0 = dotOf(m), start = d0 ? d0.getBoundingClientRect().left - vl : m.getBoundingClientRect().left - vl;
			let off = from[i] !== null ? from[i] - (nat[i] + base) : edge - start;
			off = Math.max(off, ahead); ahead = off;
			const piece = [d0, m, ...(i === comers[comers.length - 1] && run ? after(m) : [])].filter(Boolean);
			if (off <= 0.5) { arrive(i); continue; }
			let last = null;
			for (const e of piece) last = play(e.animate([{ transform: `translateX(${off}px)` }, { transform: "none" }], { duration: off / v }));
			last.onfinish = () => arrive(i);
		}
		if (!comers.length) { if (run) go(base); else settle(); }
		// (a line that starts in place, rather than coming in from the edge, fades in)
		if (start) track.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 240, easing: "ease-out" });
	};
	// where two messages meet (the user, 2026-12-21: "a bit of a squish… that springs back… show inertia"; then, like a
	// spring, more at the edges that meet and less toward the middle): the last characters of the one hit and the first of
	// the one coming in close up, the ones at the contact most; whatever follows moves up by as much; it all springs back,
	// swinging a few times as it settles
	const decay = (z) => { const wn = 18, wd = wn * Math.sqrt(1 - z * z), pts = []; for (let i = 0; i <= 80; i++) { const t = i / 80; pts.push((1 - Math.exp(-z * wn * t) * (Math.cos(wd * t) + (z * wn / wd) * Math.sin(wd * t))).toFixed(4)); } pts[80] = "1"; return "linear(" + pts.join(", ") + ")"; };
	const squish = (L, dotEl, R, followers) => {
		const tail = L ? [...L.querySelectorAll(":scope > .mq-c.t")] : [], head = R ? [...R.querySelectorAll(":scope > .mq-c.h")] : [];
		const g1 = tail.length ? SQ.give : 0, g2 = head.length ? SQ.give : 0;
		if (!g1 && !g2) return;
		const t = { duration: SQ.ms, composite: "add" }, ease = decay(SQ.swing);
		const k = (b) => [{ transform: "translateX(0) scaleX(1)", easing: "cubic-bezier(.3, .6, .4, 1)" }, { transform: b, offset: 0.14, easing: ease }, { transform: "translateX(0) scaleX(1)" }];
		// each character's share: by how near the contact it is, squared, and by its width (so each closes up by its
		// weight alone: a narrow one, a period, isn't flattened)
		const press = (els, total, atEnd, lead) => {
			const n = els.length, cws = els.map((e) => e.offsetWidth || 1);
			const ws = els.map((e, j) => { const dd = atEnd ? n - 1 - j : j; return ((n - dd) / n) ** 2 * cws[j]; }), sum = ws.reduce((a, b) => a + b, 0) || 1;
			let before = 0;
			els.forEach((e, j) => {
				const c = total * ws[j] / sum, cw = cws[j];
				e.style.transformOrigin = "left center";
				e.animate(k(`translateX(${-(lead + before)}px) scaleX(${Math.max(0.35, 1 - c / cw)})`), t);
				before += c;
			});
		};
		press(tail, g1, true, 0);
		if (dotEl) dotEl.animate(k(`translateX(${-g1}px) scaleX(1)`), t);
		press(head, g2, false, g1);
		for (const e of [...(R ? [...R.children].filter((c) => !head.includes(c)) : []), ...followers]) e.animate(k(`translateX(${-(g1 + g2)}px) scaleX(1)`), t);
	};
	const hold = (on) => { held = on; for (const a of anims) { if (on && a.playState === "running") a.pause(); else if (!on && a.playState === "paused") a.play(); } };
	band.addEventListener("pointerenter", () => hold(true));
	// (a button clicked keeps the focus: only the keyboard's focus, which shows a ring, holds it once the pointer leaves)
	const keyed = () => !!band.querySelector(":focus-visible");
	band.addEventListener("pointerleave", () => { if (!keyed()) hold(false); });
	band.addEventListener("focusin", () => { if (keyed()) hold(true); });
	band.addEventListener("focusout", (e) => { if (!band.contains(e.relatedTarget) && !band.matches(":hover")) hold(false); });
	const loop = () => { tick(); requestAnimationFrame(loop); }; requestAnimationFrame(loop);
})();
