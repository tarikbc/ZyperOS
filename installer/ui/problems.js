// What's wrong with what's to be copied, in one box a page: what it is and Fix It…, which opens the Fix problems window
// (addfiles.js). Red, and glowing, is what stops the copy ("Must be fixed"): amber is what can wait. Gone through and left
// for later, a problem isn't shown again until it changes; one that must be fixed stays till it is. Not on Setup's pages,
// which go step by step already (the user, 2026-12-23).
// On Migration Settings the box is beside the two cards (migration.js, spotDraw): there the rows have no height to spare.
(() => {
	"use strict";
	const M = () => window.zMig.M;
	// a migration's pages: its own, and the lists it opens
	const mig = () => M().picked && (/^imp-/.test(state.step) || M().pick === state.step);
	const TRI = '<svg class="pb-tri" viewBox="0 0 24 22" aria-hidden="true"><path class="pb-tri-f" d="M12 1.6 22.8 20.4H1.2Z" stroke-width="2" stroke-linejoin="round"/><path d="M12 8v6" stroke="#fff" stroke-width="2.4" stroke-linecap="round"/><circle cx="12" cy="17.4" r="1.4" fill="#fff"/></svg>';
	const OK = '<svg class="pb-ok" viewBox="0 0 28 28" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><circle cx="14" cy="14" r="12"/><path d="m8.5 14.4 3.8 3.8 7.4-8"/></svg>';
	window.zProblemTri = TRI;

	// ---- the problems, those that must be fixed first
	const later = new Set(), keyOf = (s) => s.what + "\n" + s.items.map((x) => x.name).join("\n");
	window.zProblemLater = (s, on) => { if (on) later.add(keyOf(s)); else later.delete(keyOf(s)); render(); };
	// they don't fit: each way to make them fit
	const HOLD = " larger than what the ZyperOS card can hold", WONT = "The current selections will not fit on the ZyperOS SD card";
	const tooBig = (need, free, stop, ways) => ({ must: true, where: "Must be fixed", stop, what: WONT, sum: size(need - free) + HOLD, unit: ["", ""],
		items: [{ name: size(need) + " selected", note: size(free) + " free on the ZyperOS SD card" }], ways });
	function fits() {
		if (mig()) {
			const z = window.zMig, m = M();
			if (!m.plan || z.waiting() || !z.over()) return null;
			const c = selected(), games = c && c.games ? plural(c.games, "game", "games") : "games";
			return tooBig(z.need(), z.free(), "Migration cannot continue until this is fixed.", [
				z.least() ? null : { b: "Compress the files", p: "Makes the files smaller, then copies all of them.", go: "Compress to Fit", busy: "Calculating…", said: "Compressed to fit", run: z.fit },
				{ b: "Copy fewer files", p: z.least() ? "Even at their smallest, the files will not fit. Leaves out the files you deselect." : "Leaves out the files you deselect.", go: "Choose…", leave: () => z.list("games") },
				z.eraseFits() ? { b: "Erase the ZyperOS card", p: "Makes room for everything.", del: "Deletes the " + games + " and all saves on the ZyperOS card.", go: "Erase…", leave: z.keep } : null].filter(Boolean));
		}
		const c = selected(), free = roomLeft(c), g = state.games;
		if (free == null || state.step === "games" && !gamesCard() && !gamesFirst()) return null;
		// (Add Files' own sum leaves out the BIOS files, which are a few MB: the one its space bar counts)
		const need = basicBytes();
		if (need <= free) return null;
		const adv = (step) => () => { state.basic = false; go(step); };
		return tooBig(need, free, "Copying cannot start until this is fixed.", [
			canCompress() && state.step !== "compress" ? { b: "Compress the files", p: g.compress ? "Makes the files smaller still." : "Makes the files smaller, so more of them fit.", go: "Compression Settings…", leave: () => { adv("compress")(); window.zAskCompress(); } } : null,
			{ b: "Copy fewer files", p: "Leaves out the files you deselect.", go: "Choose…", leave: () => { adv("games")(); g.view = "add"; render(); } },
			state.action !== "fresh" && !gamesFirst() ? { b: "Make room on the card", p: "Deletes games you no longer want from the ZyperOS card.", go: "Manage SD Card…", leave: () => { adv("games")(); g.view = "card"; render(); } } : null].filter(Boolean));
	}
	// ZyperOS not installed while the files were chosen: nothing can be copied until it is, so it's the one shown
	const failed = () => {
		const s = state.install;
		if (!s || s.how !== "failed" || state.screen !== "main") return null;
		return { must: true, where: "Must be fixed", what: "Installing ZyperOS failed", stop: s.error, sum: "", unit: ["", ""], items: [], go: "Install Again…", run: installBack };
	};
	window.zProblems = () => {
		const bad = failed(); if (bad) return [bad];
		const big = fits(), on = mig(), out = big ? [big] : [];
		// (in a migration, not the card's own from before it: those show in Add Files)
		if (on || state.step === "games") for (const s of window.__mkPXreal()) if (!on || s.where !== "SD card") out.push({ ...s, later: !s.none && !s.dup });
		return out.filter((s) => s.must || !later.has(keyOf(s)));
	};
	// under what is wrong: the file or game it is, or each problem's name; never that all is well
	window.zProblemSub = (l) => {
		if (l.length > 1) return l.map((s) => s.what).join(" · ");
		const s = l[0], n = s.items.length, on = s.where === "SD card" && !/on your SD card/.test(s.what);
		return (on ? "On your SD card: " : "") + (n === 1 ? s.items[0].name.replace(/\.(cue|gdi|ccd|mds|m3u)$/i, "") : n + " " + s.unit[1]);
	};

	// ---- the box: say(state, what, more, problems), "stop", "soft", "ok" or "wait"; written in place
	window.zProblemBox = (cls) => {
		const i = h("span", { class: "pb-i", "aria-hidden": "true" }), b = h("b"), sm = h("small"), f = h("button", { type: "button", class: "src-btn pb-f", onclick: () => { sfx("tap"); if (el.run) el.run(); else window.__mkFixer(); } });
		i.innerHTML = TRI + '<span class="pb-am">⚠</span>' + OK;
		const el = h("div", { class: "pb " + cls, role: "status" }, i, h("span", { class: "pb-t" }, b, sm), f), put = (e, t) => { if (e.textContent !== t) e.textContent = t; };
		// (`way`: what fixes it in one click, its button's name and what it does)
		el.say = (st, what, more, n, way) => {
			el.run = way && way.run;
			for (const k of ["stop", "soft", "ok", "wait"]) el.classList.toggle(k, k === st);
			put(b, what); put(sm, more); f.hidden = !n; if (n) put(f, way ? way.go : n > 1 ? "Fix " + n + " Problems…" : "Fix It…");
		};
		return el;
	};

	// ---- the pages' own: at the top of Add Files, Review and the migration's lists, opened and closed on the shared spring
	const box = window.zProblemBox("page"), wrap = h("div", { class: "pb-w" }, h("div", {}, box));
	let last = null, drag = false;
	addEventListener("pointerdown", (e) => { drag = !!(e.target.closest && e.target.closest('input[type="range"]')); }, true);
	addEventListener("pointerup", () => { if (drag) { drag = false; draw(); } }, true);
	const home = () => {
		if (state.screen !== "main") return null;
		if (state.step === "imp-review") return document.querySelector(".imp-rev");
		if (state.step === "games" || state.step === "compress") return mig() ? document.getElementById("mig-duo") : document.querySelector(`.step[data-step="${state.step}"]`);
		return ["review", "summary"].includes(state.step) ? document.querySelector(`.step[data-step="${state.step}"]`) : null;
	};
	function draw() {
		const at = home(), c = selected();
		if (!at) { wrap.classList.remove("on"); return; }
		if (wrap.parentElement !== at) { const lead = at.querySelector(".sa-lead"); wrap.classList.remove("on"); if (lead) lead.after(wrap); else at.prepend(wrap); void wrap.offsetHeight; }
		// (nothing opens or closes under a slider being moved)
		if (drag) return;
		const l = window.zProblems(), stop = l[0] && l[0].must ? l[0] : null, review = ["review", "summary", "imp-review"].includes(state.step);
		if (c) last = [(c.os ? c.os + " " : "") + "SD card", [c.name, printedSize(c)].filter(Boolean).join(" · ")];
		const list = at.id === "mig-duo" || ["games", "compress"].includes(state.step) && !state.basic;
		box.classList.toggle("slim", list);
		// a card taken out: nothing to choose, it clears once the card is back
		const out = !c && review && (state.cardId || mig() && M().dest);
		if (out) box.say("stop", "The " + (last ? last[0] : "SD card") + " was removed", [(mig() ? "Migration" : "Copying") + " cannot continue until the card is back in this computer.", last && last[1]].filter(Boolean).join(" "), 0);
		// (over a list, one line: its rows need the height)
		else if (stop && stop.run) box.say("stop", stop.what, stop.stop, 1, stop);
		else if (stop) list ? box.say("stop", stop.sum.replace(HOLD, "") + " will not fit", "Must be fixed to continue", l.length) : box.say("stop", stop.what, stop.stop + " " + stop.sum + ".", l.length);
		else if (l.length) box.say("soft", l.length === 1 ? l[0].what : l.length + " problems found", list ? "" : window.zProblemSub(l), l.length);
		wrap.classList.toggle("on", !!out || l.length > 0);
	}
	const printedSize = (c) => window.zMig.printedSize(c.size_bytes);
	const r0 = render;
	render = function () { const x = r0.apply(this, arguments); draw(); return x; };
	draw();
})();
