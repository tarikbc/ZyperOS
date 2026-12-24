// The step bar as fixed stages, whatever the job; New Install's first Review as part of the ZyperOS step, so there is one
// Review; and Compression Settings' parts above the games, which stay while the games scroll. Loaded after migration.js.
(() => {
	// Games: Now or Later: the tag is the time, a line of its own says what you end up with
	for (const [v, tag, line, say] of [["now", "Takes longer", "Ready to play", "Choose games while ZyperOS installs."], ["later", "Quickest", "ZyperOS only", "Add games after the handheld's first start."]]) {
		const t = document.querySelector('[data-group="setup"] [data-value="' + v + '"]');
		t.querySelector(".tag").textContent = tag;
		t.lastElementChild.textContent = say;
		t.querySelector("b").after(h("span", { class: "rd-line", text: line }));
	}
	const STAGES = ["Setup", "Files", "Finish"], LAST = STAGES.length - 1;
	const SETUP = ["device", "card", "action", "setup", "board", "source", "imp-src", "imp-backup", "imp-new"];
	const REVIEWS = ["review", "summary", "imp-review"];
	const migrating = () => flow(selected()).some((s) => s.startsWith("imp-"));
	// New Install with games now: the erase is confirmed on the ZyperOS page
	const one = () => gamesFirst() && !migrating();

	// ---- one Review ------------------------------------------------------
	const applies0 = applies;
	applies = (s, c) => gamesFirst() && s === "review" ? false : gamesFirst() && s === "summary" ? true : applies0(s, c);
	const locked0 = lockedTo;
	lockedTo = (f) => one() ? (state.install && state.install.how !== "failed" ? f.indexOf("source") : -1) : locked0(f);
	const problem0 = problem;
	problem = (s, card) => {
		const p = problem0(s, card);
		if (s === "source" && !p && one()) return state.install ? null : problem0("review", card);
		return p;
	};
	const go0 = go;
	go = (s) => {
		if (one() && state.screen === "main") {
			if (s === "review") s = "source";
			const f = flow(selected()), i = f.indexOf(s), at = f.indexOf("source");
			if (state.install && state.install.how !== "failed" && i >= 0 && i <= at) return;
			if (!state.install && i > at) return;
		}
		return go0(s);
	};
	document.addEventListener("click", (e) => {
		if (!e.target.closest("#next") || state.step !== "source" || state.screen !== "main" || !one() || state.install) return;
		e.stopPropagation();
		const card = selected(), stop = blocker(card);
		if (stop && stop.reading) { state.nextAfterRead = true; return render(); }
		if (stop || $("next").disabled) return;
		sfx("next");
		installFirst(card);
	}, true);

	// Everything the first Review showed, under the ZyperOS choice
	const src = document.querySelector('.step[data-step="source"]'), rev = document.querySelector('.step[data-step="review"]');
	const parts = [rev.querySelector(".target"), ...["review-dl", "summary", "review-left", "review-box", "review-hint"].map($)];
	const home = parts.map((p) => { const m = document.createComment(""); p.before(m); return m; });
	const box = h("div", { class: "group st-install" }, h("h2", { text: "Install" }));
	src.append(box);
	const review0 = renderReview;
	renderReview = (card) => {
		const here = state.step === "source" && one();
		box.hidden = !here;
		src.classList.toggle("st-one", here);
		if (here && parts[0].parentElement !== box) box.append(...parts);
		if (!here && parts[0].parentElement === box) parts.forEach((p, i) => home[i].after(p));
		if (!here) return review0(card);
		state.step = "review";
		try { review0(card); } finally { state.step = "source"; }
		// (ZyperOS is chosen right above)
		const z = $("summary").querySelector('[data-goto="source"]');
		if (z) z.closest(".row").hidden = true;
	};
	const now0 = renderNow;
	renderNow = () => {
		if (state.step === "review" && one()) state.step = "source";
		now0();
		const n = $("next");
		if (state.step === "source" && one() && state.screen === "main" && !state.install) {
			const pf = state.prefetch, dl = state.source === "release" && !!state.prefetchFor && (!pf || (!pf.ready && !pf.error));
			footLabel(n, dl ? "Downloading ZyperOS" : "Erase and Install", 1);
			n.classList.add("erase");
			n.classList.toggle("dl", dl);
			if (dl) { n.disabled = true; n.style.setProperty("--fill", (pf && pf.total ? 100 * pf.done / pf.total : 0).toFixed(1) + "%"); }
			n.dataset.nextTip = n.dataset.tip = "Erases the card and installs ZyperOS. Next: Add Files, while it installs";
		}
		// What to do: audio and video too (a Flash Drive's words stay)
		if ($("games-what").textContent === "Add your games, BIOS files, PICO-8 and PortMaster.") $("games-what").textContent = "Adds games, audio, videos, BIOS files, PICO-8 and PortMaster.";
		where();
	};
	// (New Install's button follows the download on this page too)
	const dl0 = renderReviewDl;
	renderReviewDl = () => {
		dl0();
		if (state.screen === "main" && state.step === "source" && one() && !inDl) { inDl = true; try { render(); } finally { inDl = false; } }
	};
	let inDl = false;
	// Advanced's Review: what its Save to Card window listed
	const extra = h("div", { class: "st-extra" });
	$("sum-table").after(extra);
	const sum0 = renderSummary;
	renderSummary = (card) => {
		sum0(card);
		if (state.step !== "summary") return;
		const adv = !state.basic && gamesFirst();
		extra.hidden = !adv;
		if (!adv) return;
		const del = cardStage.filter((c) => /^Delete/.test(c.line)), chg = cardStage.filter((c) => !/^Delete/.test(c.line));
		const list = (t, cs) => cs.length ? [h("h3", { class: "sa-h", text: t + " · " + cs.length }), h("ul", { class: "sa-list" }, ...cs.map((c) => h("li", { text: c.line })))] : [];
		const total = $("sum-table").children.length ? "About " + size(reviewNeed()) + " to copy" + (state.games.compress ? ", before compression" : "") + "." : "Nothing is selected, so nothing is copied.";
		const all = [h("p", { class: "sa-note", text: total }), ...list("Deleted from the card", del), ...list("Changed on the card", chg),
			del.length || chg.length ? null : h("p", { class: "sa-note", text: "Nothing on the card is deleted or changed." })].filter(Boolean);
		extra.replaceChildren(...all);
	};

	// ---- the bar ---------------------------------------------------------
	writeName = () => "Finish";
	// Which stage each page is in. Every card, the old one and the new one,
	// is in Card, up to the page where the card or what to do is chosen last
	const stageOf = (f, i) => {
		return f.slice(0, i + 1).every((s, n) => SETUP.includes(s) || s === "review" && n > 0 && SETUP.includes(f[n - 1])) ? 0 : 1;
		if (f[i] === "device") return 0;
		if (REVIEWS.includes(f[i])) return 3;
		return i <= Math.max(f.indexOf("card"), f.indexOf("action")) ? 1 : 2;
	};
	const menu = h("div", { class: "menu st-menu", role: "menu", hidden: true });
	document.body.append(menu);
	const shut = () => { menu.hidden = true; for (const b of $("track-list").querySelectorAll("button")) b.setAttribute("aria-expanded", "false"); };
	let model = [], canGo = false;
	// (the page you're on, or one after it, is not a way back)
	const first = (m) => { if (!m.now && m.name === "Setup") { const l = m.pages.filter((p) => p.open); return l[l.length - 1] || null; } const p = m.pages.find((p) => p.open || p.now); return p && !p.now ? p : null; };
	// (Next knows whether this page is done, on every page, the migration's too)
	const render0 = render;
	render = () => {
		render0();
		if (state.screen === "main" && canGo !== !$("next").disabled) { canGo = !$("next").disabled; renderTrack(selected()); }
	};
	// Finish fills with the job itself: ZyperOS's write and the copy a half each in a New Install, never going back
	let share = 0;
	const jobShare = () => {
		if (state.screen !== "working") return state.screen === "main" ? (share = 0) : 1;
		const js = statusJobs().filter((j) => j.state !== "failed"), of = (k) => js.filter((j) => k(j.key)).map((j) => j.frac || 0);
		const rest = of((k) => k !== "index"), mean = rest.length ? rest.reduce((a, b) => a + b, 0) / rest.length : 0;
		const copy = (of((k) => k === "copy")[0]) || 0;
		return share = Math.min(1, Math.max(share, state.install ? ((state.install.f || 0) + copy) / 2 : mean));
	};
	const status0 = renderStatus;
	renderStatus = () => {
		status0();
		if (state.screen !== "working") return;
		where();
		const b = $("track-list").querySelector('[data-stage="' + LAST + '"]');
		if (b) b.parentElement.style.setProperty("--job", (jobShare() * 100).toFixed(1) + "%");
	};
	renderTrack = (card) => {
		const main = state.screen === "main", f = main ? flow(card) : state.lastFlow;
		const at = main ? f.indexOf(state.step) : f.length, lock = main ? lockedTo(f) : f.length;
		const seen = f.map((s, i) => !main || FLOW.indexOf(s) <= state.reached || i < at || s === state.step);
		const ok = f.map((s, i) => seen[i] && (!main || (state.install && i <= lock) || !problem(s, card)));
		model = STAGES.map((name, n) => {
			const pages = f.map((s, i) => ({ s, i, name: trackName(s), now: i === at, done: i < at && ok[i], bad: main && i < at && !ok[i], locked: main && i <= lock,
				open: main && i !== at && i > lock && seen[i] && (i < at || ok.slice(0, i).every(Boolean)) })).filter((p) => stageOf(f, p.i) === n);
			const cur = main ? stageOf(f, at) : LAST;
			const k = pages.findIndex((p) => p.now);
			return { name, pages, now: n === cur, done: n < cur, bad: pages.some((p) => p.bad), fill: n < cur ? 1 : n > cur ? 0 : pages.length ? (k + (canGo ? 1 : 0)) / pages.length : jobShare() };
		});
		const list = $("track-list"), key = JSON.stringify(model) + (lock >= 0 ? lockWhy() : "");
		if (list.dataset.key === key) return;
		list.dataset.key = key;
		if (list.children.length !== STAGES.length || !list.querySelector(".st-name"))
			list.replaceChildren(...STAGES.map((name, n) => h("li", { "data-n": n }, h("button", { type: "button", "data-stage": n, "aria-haspopup": "menu", "aria-expanded": "false" }), h("span", { class: "st-name" }, h("i", { class: "st-num", role: "button", text: "" }), h("span", { text: name })))));
		model.forEach((m, n) => {
			const li = list.children[n], b = li.firstElementChild;
			li.classList.toggle("done", m.done && !m.bad); li.classList.toggle("now", m.now); li.classList.toggle("bad", m.bad);
			li.classList.toggle("job", n === LAST && state.screen === "working");
			li.classList.toggle("all", n === LAST && m.now && state.screen !== "working");
			if (n === LAST) li.style.setProperty("--job", (m.fill * 100).toFixed(1) + "%");
			b.style.backgroundSize = (m.fill * 100).toFixed(1) + "% 100%, 100% 100%";
			b.disabled = !main || m.pages.length < 2; b.title = b.disabled ? "" : m.name + ": all pages"; b.setAttribute("aria-label", m.name + ": all pages");
			const to = first(m), num_ = li.querySelector(".st-num");
			li.classList.toggle("can", !!to); li.classList.toggle("skip", !m.pages.length && n < LAST && f.includes("source"));
			num_.tabIndex = to ? 0 : -1; num_.setAttribute("aria-disabled", String(!to));
			const say = m.pages.map((p) => p.name).join(", ");
			num_.setAttribute("aria-label", m.name + (say && say !== m.name ? ": " + say : ""));
			const num = m.done && !m.bad || (m.now && state.screen !== "main" && state.screen !== "working") ? "\u2713" : "", el = li.querySelector(".st-num");
			if (el.textContent !== num) el.textContent = num;
			li.querySelector(".st-name").title = m.pages.length && m.pages.every((p) => p.locked) && main ? m.name + ": " + lockWhy() : say && say !== m.name ? m.name + ": " + say : m.name;
			if (m.now) num_.setAttribute("aria-current", "step"); else num_.removeAttribute("aria-current");
		});
		if (!menu.hidden) shut();
	};
	// A line lists the pages of the step it fills for
	const open = (b, x) => {
		menu.replaceChildren(...model[+b.dataset.stage].pages.map((p) => h("button", { type: "button", role: "menuitem", "data-page": p.s, disabled: !p.open,
			class: p.now ? "now" : p.done ? "done" : p.bad ? "bad" : "" }, h("span", { text: p.name }),
			p.now ? h("em", { text: "This page" }) : p.locked ? h("em", { text: "Locked", title: lockWhy() }) : false)));
		menu.hidden = false;
		menu.style.top = $("track-list").getBoundingClientRect().bottom + 6 + "px";
		menu.style.left = Math.max(12, Math.min(x - menu.offsetWidth / 2, innerWidth - menu.offsetWidth - 12)) + "px";
		b.setAttribute("aria-expanded", "true");
	};
	// A number goes to its step's first page that can be opened
	const jump = (n) => { const p = first(model[n]); if (p) { sfx("back"); go(p.s); } };
	document.addEventListener("click", (e) => {
		const li = e.target.closest("#track-list li"), pg = e.target.closest(".st-menu button");
		if (pg) { shut(); sfx("next"); go(pg.dataset.page); return; }
		if (!li) { if (!e.target.closest(".st-menu")) shut(); return; }
		e.stopPropagation();
		const b = e.target.closest("button"), was = !!b && b.getAttribute("aria-expanded") === "true"; // (its own line closes it; another line opens its own)
		shut();
		if (!b) return jump(+li.dataset.n);
		const r = b.getBoundingClientRect();
		if (!was && !b.disabled) { open(b, e.detail ? e.clientX : r.left + r.width / 2); if (!e.detail) { const f = menu.querySelector("button:not(:disabled)"); if (f) f.focus(); } }
	}, true);
	document.addEventListener("keydown", (e) => {
		if ((e.key === "Enter" || e.key === " ") && e.target.classList.contains("st-num")) { e.preventDefault(); e.stopPropagation(); shut(); jump(+e.target.closest("li").dataset.n); }
	}, true);
	document.addEventListener("keydown", (e) => { if (e.key === "Escape" && !menu.hidden) { e.stopPropagation(); shut(); } }, true);

	// The header: the job and the page, no count (the job as it began: a New Install stays one while its games copy)
	let ran = "";
	function where() { $("where-n").textContent = ""; $("where-n").hidden = true;
		if (state.screen !== "main") {
			ran ||= state.lastFlow.some((s) => s.startsWith("imp-")) ? "Migration Assistant" : WORKFLOW[state.job && state.job.action] || "";
			return whereSay(ran, "Finish");
		}
		ran = "";
		const f = flow(selected()), at = f.indexOf(state.step), ai = f.indexOf("action");
		const act = migrating() ? "import" : ai >= 0 && at >= ai ? state.action : ai < 0 && at > f.indexOf("card") ? state.action : null;
		const wf = act ? WORKFLOW[act] || "" : "", page = trackName(state.step);
		whereSay(wf === page ? "" : wf, page);
	}
	// Compression Settings: everything above the first game stays where it is, only the games scroll. Each part sticks at
	// the place it has with the page at its top, read there
	const PINS = ['.step[data-step="compress"] > .pb-w', "#mk-cz-noterow", "#mk-cz-tabs", "#compress-games-head", "#make-card", "#quality-card", "#compress-list > .cmp-head",
		"#cz-av > .sec-head", "#mk-czav-q", "#cz-av-head"];
	// (the lists' fade: stages.css)
	const fades = () => { for (const id of ["gt-body", "main"]) { const e = $(id); if (!e) continue;
		const left = /auto|scroll/.test(getComputedStyle(e).overflowY) ? Math.max(0, Math.round(e.scrollHeight - e.clientHeight - e.scrollTop)) : 0, f = left > 1 ? Math.min(18, left) : 0;
		e.classList.toggle("fade-more", f > 0); e.style.setProperty("--fade", f + "px"); } };
	document.addEventListener("scroll", fades, { capture: true, passive: true }); setInterval(fades, 300);
	// The app's smallest window has room for few games on the card: what is over them slides away as they scroll, and comes
	// back at their top (the user, 2026-12-23). Never where the list, that much taller, would have nothing left to scroll
	const SHORT = matchMedia("(max-height: 700px)"), CT = $("ct-body"), overCt = () => [document.querySelector('.step[data-step="games"] > .pb-w'), $("mk-noterow"), $("gt-tools")].filter(Boolean);
	let ctUp = false;
	function ctTop() {
		const here = SHORT.matches && state.screen === "main" && state.step === "games" && !!CT.offsetHeight, up = here && (ctUp ? CT.scrollTop > 0 : CT.scrollTop > 6 && CT.scrollHeight - CT.clientHeight - overCt().reduce((n, e) => n + e.offsetHeight, 0) > 40);
		if (up === ctUp) return;
		ctUp = up;
		for (const e of overCt()) {
			// (from the height it has to none, and back to that one; then its own again)
			if (up) { e.dataset.tall = e.offsetHeight; e.style.height = e.offsetHeight + "px"; void e.offsetHeight; e.classList.add("ct-up"); continue; }
			e.classList.remove("ct-up");
			const own = () => { if (!ctUp) e.style.height = ""; };
			if (!here) own(); else { e.style.height = e.dataset.tall + "px"; Promise.all(e.getAnimations().map((x) => x.finished)).then(own, own); }
		}
	}
	CT.addEventListener("scroll", ctTop, { passive: true }); SHORT.addEventListener("change", ctTop);
	const r1 = render; render = function () { const x = r1.apply(this, arguments); ctTop(); return x; };
	let pins = [], gaps = [];
	function pin() {
		const m = $("main");
		if (state.step !== "compress" || state.screen !== "main") return;
		// (the tab shown: the other's parts have no place)
		const all = PINS.map((sel) => m.querySelector(sel)), els = all.filter((e) => e && e.getClientRects().length);
		// (the problems box opens and closes: the rows under it go with it, each step of the way)
		if (all[0] && !all[0].dataset.pinned) { all[0].dataset.pinned = "1"; new ResizeObserver(pin).observe(all[0]); }
		for (const e of all) if (e && !els.includes(e)) e.classList.remove("cz-pin");
		{
			// (as laid out, none of them stuck, wherever the page is scrolled to: worked out only with the page at its top,
			// a window resized while scrolled left them where they had been, over each other or with the list between them)
			for (const e of els) if (e) e.classList.remove("cz-pin");
			// (offsetTop: the page's layout, untouched by a row still sliding to its place)
			const pad = parseFloat(getComputedStyle(m).paddingTop); // (sticky counts from inside the padding)
			const at = (e) => { let y = -pad; for (let n = e; n && n !== m; n = n.offsetParent) y += n.offsetTop; return y; };
			pins = els.map(at);
			// (the gap above each, filled with the page's color: just that much, or it covers the part above)
			gaps = els.map((e, k) => { const o = els[k - 1]; return (o && pins[k] != null && pins[k - 1] != null ? Math.max(0, pins[k] - pins[k - 1] - o.offsetHeight) + 1 : pad) + "px"; });
		}
		els.forEach((e, k) => {
			if (!e || pins[k] == null) return;
			e.style.top = pins[k].toFixed(1) + "px";
			e.style.setProperty("--gap", gaps[k]);
			e.style.zIndex = String(29 - k);
			e.classList.add("cz-pin");
		});
	}
	const was_ = window.render;
	if (typeof was_ === "function") render = (...a) => { const r = was_(...a); pin(); return r; };
	new ResizeObserver(pin).observe($("cz-panes-in"));
	new ResizeObserver(pin).observe($("main"));
	for (const sel of PINS) if (!/cmp-head/.test(sel)) { const e = document.querySelector(sel); if (e) new ResizeObserver(pin).observe(e); }
	render();
})();
