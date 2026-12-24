// The step-by-step pages' warnings (the user, 2026-12-23): each says what is wrong and opens a window that shows how to
// fix it, with a picture where hands are needed. The window closes by itself once the computer sees it's fixed. The
// pages with lists have the problem box instead (problems.js)
(() => {
	const still = () => matchMedia("(prefers-reduced-motion: reduce)").matches, spring = getComputedStyle(document.documentElement).getPropertyValue("--slide").trim() || "ease-out";
	const card = (id) => state.cards.find((c) => c.id === id);
	// an SD card at 5.8 pixels a millimeter (24 x 32 mm), its label facing (so no contacts, which are on its back) and the end that goes in at the top: the lock is a 3 mm tab in a 6 mm notch on its left edge
	const SD = `<path class="lk-bd" d="M237 92h103a30 30 0 0 1 30 30v150a7 7 0 0 1-7 7H237a7 7 0 0 1-7-7V99a7 7 0 0 1 7-7z"/><path class="lk-rib" d="M248 108h76"/><rect class="lk-lb" x="244" y="136" width="112" height="112" rx="6"/><text class="lt" x="300" y="199">SD card</text><rect class="lk-tr" x="227" y="134" width="9" height="36" rx="1.5"/><rect class="lksw" x="228.500" y="152" width="6.500" height="16" rx="1.200"/>`;
	// its slot is a hole in its face: the card goes over the edge below it, and out of sight at the hole's far side (its clip ends there)
	const READER = `<path class="lk-rd" d="M180 2h240a10 10 0 0 1 10 10v26a6 6 0 0 1-6 6H176a6 6 0 0 1-6-6V12a10 10 0 0 1 10-10z"/><rect class="lk-slot" x="221" y="14" width="158" height="13" rx="3"/>`;
	const IN = "translateY(-160px)";
	const HH = `<g transform="translate(100 12)"><rect class="lk-hh" width="130" height="208" rx="9"/><path class="lk-scr" d="M9 1h112a8 8 0 0 1 8 8v87H1V9a8 8 0 0 1 8-8z"/><rect class="lk-lcd" x="8" y="6" width="114" height="85" rx="2"/><text class="lk-ps" x="16" y="34">ZyperOS</text><rect class="lk-ln2" x="16" y="42" width="38" height="4" rx="2"/><g class="lk-tiles"><rect x="16" y="66" width="14" height="12" rx="2"/><rect x="35" y="66" width="14" height="12" rx="2"/><rect x="54" y="64" width="18" height="15" rx="2"/><rect x="77" y="66" width="14" height="12" rx="2"/><rect x="96" y="66" width="14" height="12" rx="2"/></g>
			<path class="lk-key" d="M18 107h12v12h12v12h-12v12h-12v-12h-12v-12h12z"/><g class="lk-key"><rect x="51" y="111" width="8" height="2.500" rx="1.200"/><rect x="62" y="111" width="4" height="2.500" rx="1.200"/><rect x="69" y="111" width="8" height="2.500" rx="1.200"/><rect x="60" y="117" width="8" height="2.500" rx="1.200"/><rect x="51" y="123" width="8" height="2.500" rx="1.200"/><rect x="62" y="123" width="4" height="2.500" rx="1.200"/><rect x="69" y="123" width="8" height="2.500" rx="1.200"/></g>
			<g class="lk-key"><circle cx="105" cy="111" r="7"/><circle cx="91" cy="125" r="7"/><circle cx="119" cy="125" r="7"/><circle cx="105" cy="139" r="7"/><circle cx="64" cy="143" r="6"/><circle cx="52" cy="157" r="6"/><circle cx="76" cy="157" r="6"/></g><g class="lk-abxy"><text class="bx" x="105" y="114.500">X</text><text class="by" x="91" y="128.500">Y</text><text class="ba" x="119" y="128.500">A</text><text class="bb" x="105" y="142.500">B</text></g>
			<g><circle class="lk-ring" cx="24" cy="173" r="18"/><circle class="lk-key" cx="24" cy="173" r="13.500"/><circle class="lk-cap2" cx="24" cy="173" r="6"/><circle class="lk-ring" cx="106" cy="173" r="18"/><circle class="lk-key" cx="106" cy="173" r="13.500"/><circle class="lk-cap2" cx="106" cy="173" r="6"/></g></g>`;
	const SCENE = {
		// step 2 is seen through a glass, five times its size
		lock: { svg: `${READER}<g clip-path="url(#lk-c)"><g class="lk-cd">${SD}</g></g><g class="lk-zoom"><path class="lk-ln" d="M226 140 146 96M226 166 146 236"/><circle class="lk-glass" cx="112" cy="166" r="76"/><g clip-path="url(#lk-z)"><rect class="lk-bd" x="118" y="70" width="120" height="200"/><rect class="lk-lb" x="176" y="100" width="70" height="150" rx="8"/><rect class="lk-tr" x="116" y="122" width="28" height="92" rx="4"/><rect class="lksw big" x="118" y="168" width="22" height="42" rx="4"/></g><path class="lk-ar" d="M82 190v-46m-13 13 13-13 13 13"/><text class="lk-pr" x="147" y="196">▼</text><text class="lk-pr" x="147" y="212">Lock</text><text class="lk-st l" x="112" y="268">Locked</text><text class="lk-st u" x="112" y="268">Unlocked</text></g>`,
			async play({ $q, T, hold, at, live }) { const cd = $q(".lk-cd"), z = $q(".lk-zoom"), sm = $q(".lk-cd .lksw"), big = $q(".lksw.big"), L = $q(".lk-st.l"), U = $q(".lk-st.u"), ar = $q(".lk-ar"), F = (e, a, b, ms) => T(e, [{ opacity: a }, { opacity: b }], ms || 250);
				cd.style.transform = IN; z.style.opacity = 0; U.style.opacity = 0; ar.style.opacity = 0;
				while (live()) { at(0); await hold(600); await T(cd, [{ transform: IN }, { transform: "none" }], 900); await hold(600); if (!live()) return;
					at(1); await F(z, 0, 1, 350); F(ar, 0, 1); await hold(900); F(L, 1, 0, 200); F(U, 0, 1, 300); T(sm, [{ transform: "none" }, { transform: "translateY(-16px)" }], 700); await T(big, [{ transform: "none" }, { transform: "translateY(-42px)" }], 700); await hold(1300); if (!live()) return;
					at(2); await F(z, 1, 0, 300); await T(cd, [{ transform: "none" }, { transform: IN }], 800); await hold(1200); if (!live()) return;
					F(U, 1, 0, 1); F(L, 0, 1, 1); F(ar, 1, 0, 1); T(sm, [{ transform: "translateY(-16px)" }, { transform: "none" }], 1); await T(big, [{ transform: "translateY(-42px)" }, { transform: "none" }], 1); } },
			rest({ $q }) { $q(".lk-st.l").style.opacity = 0; $q(".lk-cd .lksw").style.transform = "translateY(-16px)"; $q(".lksw.big").style.transform = "translateY(-42px)"; } },
		reseat: { svg: `${READER}<g clip-path="url(#lk-c)"><g class="lk-cd">${SD}</g></g>`,
			async play({ $q, T, hold, at, live }) { const cd = $q(".lk-cd"); cd.style.transform = IN; while (live()) { at(0); await hold(700); await T(cd, [{ transform: IN }, { transform: "none" }], 900); await hold(1200); if (!live()) return; at(1); await hold(300); await T(cd, [{ transform: "none" }, { transform: IN }], 800); await hold(1500); } }, rest() {} },
		// a handheld's own microSD card, out of the handheld and into a reader
		handheld: { svg: `<g class="lk-rdr"><rect class="lk-rd" x="338" y="96" width="112" height="96" rx="12"/><rect class="lk-slot" x="374" y="172" width="40" height="10" rx="3"/><path class="lk-ln" d="M394 96V56"/><rect class="lk-hh" x="383" y="30" width="22" height="28" rx="3"/></g><g clip-path="url(#lk-m)"><g class="lk-ms"><path class="lk-bd" d="M136 214h20l8 9v23a3 3 0 0 1-3 3h-25a3 3 0 0 1-3-3v-29a3 3 0 0 1 3-3z"/><rect class="lk-lb" x="138" y="228" width="21" height="16" rx="2"/></g></g>
			${HH}
			<text class="lk-cap" x="165" y="284">Handheld</text><text class="lk-cap" x="394" y="284">Card reader</text>`,
			async play({ $q, T, hold, at, live }) { const m = $q(".lk-ms"), a = "translate(0,-34px)", b = "translate(0,14px)", c = "translate(245px,14px)", d = "translate(245px,-52px)"; m.style.transform = a;
				while (live()) { at(0); await hold(1500); if (!live()) return; at(1); await T(m, [{ transform: a }, { transform: b }], 800); await hold(900); if (!live()) return; at(2); await T(m, [{ transform: b }, { transform: c }], 900); await T(m, [{ transform: c }, { transform: d }], 600); await hold(1500); await T(m, [{ transform: d, opacity: 1 }, { transform: d, opacity: 0 }], 200); await T(m, [{ transform: a, opacity: 1 }, { transform: a, opacity: 1 }], 1); } }, rest() {} },
	};
	const pickAction = (v) => document.querySelector(`[data-group=action] [data-value="${v}"]`).click();
	// one for each warning: its title, why, a picture and steps, or what can be done instead; `fixed`, looked at each time the page is drawn
	const HOW = {
		locked: (c) => ({ t: "Unlock the SD card", why: "A locked card cannot be changed.", scene: "lock", steps: ["Take the card out of the computer.", "Slide the small switch up, toward the end that goes in the computer.", "Put the card back in."], note: "Using a microSD card? The switch is on the adapter.", wait: "Waiting for the unlocked card…", ok: "✓ The card is unlocked.", fixed: () => card(c.id) && !card(c.id).locked }),
		handheld: (c, was) => ({ t: "Put the handheld's SD card in a card reader", why: "The installer cannot set up the card while it is inside the handheld.", scene: "handheld", steps: ["Eject the handheld on this computer, then unplug it.", "Turn the handheld off and take out its SD card.", "Put the card in a card reader on this computer."], note: "The card slot may be in a different place on your handheld.", wait: "Waiting for the card…", ok: "✓ The card is in.", fixed: () => state.cards.some((x) => !x.flash_drive && choosable(x) && !was.has(x.id)) }),
		reopen: (c) => ({ t: "Put the SD card in again", why: "This computer cannot open the card. Taking it out and putting it back in usually fixes this.", scene: "reseat", steps: ["Take the card out of the computer.", "Put the card back in."], note: "If this keeps happening, try another card reader.", wait: "Waiting for the card…", ok: "✓ The card is open.", fixed: () => card(c.id) && !!card(c.id).volume }),
		other: (c) => { const d = cardDevice(c); return { t: "This card is for " + THE[d], why: "The handheld chosen is " + THE[state.device] + ". Choose which one to set up.", acts: [["Use " + DEVICE[d], () => { state.device = d; render(); }], ["Choose Another Card…", () => go("card")]], note: c.flash_drive ? "" : "New Install can also set this card up for " + THE[state.device] + ". It erases everything on the card." }; },
		noos: () => ({ t: "This card does not have ZyperOS yet", why: "Update works on cards that already have ZyperOS. New Install puts ZyperOS on this card. It erases everything on the card.", acts: [["Choose New Install", () => pickAction("fresh")], ["Choose Another Card…", () => go("card")]] }),
		offline: () => ({ t: "ZyperOS cannot be downloaded", why: "This computer cannot reach GitHub, the website ZyperOS is downloaded from.", steps: ["Check that this computer is connected to the internet.", "If it is, a VPN or firewall may be blocking GitHub. Turn off the VPN, or try another network."], note: "You can also install from an image file already on this computer.", wait: "Checking again every 30 seconds…", ok: "✓ Connected", fixed: () => !!state.release }),
		// (not ZyperOS's at all, main.rs's inspect; any other reason in its own words, under the general title)
		image: () => { const e = state.imageError || "", not = /^ZyperOS was not found in /.test(e), of = IMAGE_OF[state.device]; return { t: not ? "This is not a ZyperOS image" : "This image file cannot be used", why: sentence(e), note: not && state.release && of ? `ZyperOS image names look like this: ZyperOS-v${state.release.replace(/^v/, "")}-${of}.img.xz` : "ZyperOS images end in .img or .img.xz.", acts: [["Choose Another File…", () => pickImage()], ...(state.release ? [["Use Latest Release", () => document.querySelector('[data-group=source] [data-value="release"]').click()]] : [])] }; },
		// (its words and ways: migration.js, which knows the backup)
		space: () => window.zMig.spaceHow(),
	};
	let open = null;
	function show(kind, c) {
		if (open) return;
		const H = HOW[kind](c, new Set(state.cards.map((x) => x.id))), sc = SCENE[H.scene], was = document.activeElement;
		const steps = (H.steps || []).map((x, k) => h("li", {}, h("i", { text: String(k + 1) }), x));
		const pic = h("div"); if (sc) pic.innerHTML = `<svg class="pic lk-any lk-s-${H.scene}" viewBox="0 0 500 290" aria-hidden="true"><defs><clipPath id="lk-c"><rect x="0" y="16" width="500" height="274"/></clipPath><clipPath id="lk-m"><path d="M0 0h320v174h180v116H0z"/></clipPath><clipPath id="lk-z"><circle cx="112" cy="166" r="74"/></clipPath></defs>${sc.svg}</svg>`;
		// (drawn as the app's own cards: ZyperOS's in its green, another system's in its color, with its name)
		if (sc) { const s = pic.firstChild, os = c.device ? "ZyperOS" : window.zMig.osOf(c), lt = s.querySelector(".lt"); if (kind !== "handheld" && os !== "ZyperOS") { s.classList.add("other"); s.style.setProperty("--lk-hue", window.zMig.hueOf(os || "SD")); } if (lt && os) lt.textContent = os; }
		const wait = h("span", { class: "wait", role: "status", text: H.wait || "" }), foot = h("div", { class: "foot" }, wait), stop = H.must ? h("div", { class: "lk-stop" }, h("span", {}), h("span", { text: "Must be fixed" })) : null;
		if (stop) stop.firstChild.innerHTML = window.zProblemTri;
		const box = h("div", { class: "lk-card" + (H.must ? " must" : ""), role: "dialog", "aria-modal": "true", "aria-labelledby": "lk-h" }, stop, h("h3", { id: "lk-h", text: H.t }),
			h("button", { type: "button", class: "s-nav x", "aria-label": "Close", text: "×", onclick: () => shut() }), H.must ? h("p", { class: "lk-no", text: H.must }) : null, h("p", { class: "why", text: H.why }), pic.firstChild,
			H.ways ? h("div", { class: "lk-ways" }, ...H.ways.flatMap(([a, b, name, f], k) => [k ? h("span", { class: "lk-or", text: "or" }) : null, h("div", { class: "lk-way" }, h("div", {}, h("b", { text: a }), h("p", { text: b })), name ? h("button", { type: "button", class: "src-btn", text: name, onclick: () => { shut(); f(); } }) : null)])) : null,
			steps.length ? h("ol", {}, ...steps) : null, H.note ? h("p", { class: "note", text: H.note }) : null, foot);
		if (H.acts) H.acts.slice().reverse().forEach(([x, f], k, l) => foot.append(h("button", { type: "button", class: k === l.length - 1 ? "go" : "src-btn", text: x, onclick: () => { shut(); f(); } })));
		else foot.append(h("button", { type: "button", class: "src-btn", text: "Close", onclick: () => shut() }));
		const el = h("div", { class: "lk", onclick: (e) => { if (e.target === el) shut(); } }, box);
		document.body.append(el);
		let on = true;
		const $q = (s) => el.querySelector(s);
		const kit = { $q, live: () => on, hold: (ms) => new Promise((r) => setTimeout(r, ms)), at: (n) => steps.forEach((x, k) => x.classList.toggle("on", k === n)), T: (e, k, ms) => e.animate(k, { duration: ms, easing: spring, fill: "forwards" }).finished };
		if (sc) still() ? sc.rest(kit) : sc.play(kit);
		function shut() {
			if (!on) return;
			on = false; open = null; document.removeEventListener("keydown", key, true);
			const end = () => { el.remove(); if (was && was.isConnected) was.focus({ preventScroll: true }); };
			still() ? end() : el.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, fill: "forwards" }).finished.then(end);
		}
		const key = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); shut(); } };
		document.addEventListener("keydown", key, true);
		if (!still()) { el.animate([{ opacity: 0 }, { opacity: 1 }], 180); box.animate([{ transform: "translateY(16px) scale(.97)" }, { transform: "none" }], { duration: 480, easing: spring }); }
		foot.lastChild.focus({ preventScroll: true });
		// (fixed: said for a moment, then gone)
		open = { look() { if (!H.fixed || this.done || !H.fixed()) return; this.done = true; wait.textContent = H.ok; wait.classList.add("ok"); setTimeout(shut, 1200); } };
	}
	window.zHow = show;
	window.zHandheld = HH;
	// a warning's words, as what opens its window
	const said = (words, act, kind, c) => {
		const f = (e) => { e.stopPropagation(); e.preventDefault(); show(kind, c); };
		return h("span", { class: "lk-say", tabindex: "0", role: "button", onclick: f, onkeydown: (e) => { if (e.key === "Enter" || e.key === " ") f(e); } }, "⚠ " + words + " ", h("u", { text: act }));
	};
	const put = (at, key, make) => { if (at.dataset.how === key && at.querySelector(".lk-say")) return; at.dataset.how = key; at.replaceChildren(make()); };
	// a handheld on the cable: named and drawn as one, not as a card
	const asHandheld = (row, c) => {
		const pic = row.querySelector(".su-card-pic"), n = row.querySelector(".card-name"), ids = [...row.querySelectorAll(".card-id")];
		if (!pic || pic.querySelector(".lk-mini")) return;
		pic.innerHTML = `<svg class="lk-mini lk-any" viewBox="98 10 134 212" aria-hidden="true">${HH}</svg>`;
		if (n) n.textContent = "Handheld";
		ids.forEach((e, k) => { if (k) e.remove(); else e.textContent = window.zMig.printedSize(c.size_bytes) + " SD card inside"; });
	};
	const howUpdate = (c) => !updateBlocked(c) || c.flash_drive ? null : c.device ? "other" : "noos";
	const howGames = (c) => !gamesBlocked(c) ? null : !cardFor(c.flash_drive ? c.handheld.device : c.device, state.device) ? "other"
		: !c.volume && !c.flash_drive && !(CARD_OPEN.id === c.id && CARD_OPEN.state === "opening") ? "reopen" : null;
	const WORDS = { noos: () => "This card does not have ZyperOS yet.", other: (c) => "This card is for " + THE[cardDevice(c)] + ".", reopen: () => "This computer cannot open the card." };
	function draw() {
		if (open) open.look();
		for (const t of document.querySelectorAll(".tile.how, .row.how")) t.classList.remove("how");
		if (state.screen !== "main") return;
		for (const c of state.cards) {
			const row = document.querySelector(`#cards [data-id="${CSS.escape(c.id)}"]`), at = row && row.querySelector(".card-what"); if (!at) continue;
			if (c.flash_drive && (!c.handheld || c.handheld.off)) { put(at, "handheld", () => said("Your handheld is connected by USB.", "Put its SD card in a card reader instead…", "handheld", c)); asHandheld(row, c); }
			else if (c.locked) put(at, "locked", () => said("Locked.", "Show how to unlock it…", "locked", c));
			else delete at.dataset.how;
		}
		if (state.step === "source") {
			// (no release at all yet: the image file is the way, and nothing to fix)
			const off = !state.release && state.releaseError && !/no release/.test(state.releaseError), rel = document.querySelector('[data-group=source] [data-value="release"]'), a = $("release-what"), b = $("file-what");
			if (off) { rel.disabled = false; rel.setAttribute("aria-disabled", "true"); rel.classList.add("how"); rel.dataset.why = "offline"; put(a, "offline", () => said("This computer cannot reach GitHub.", "Show how to fix it…", "offline")); } else delete a.dataset.how;
			if (state.imageError && !state.imageReading) put(b, "image" + state.imageError, () => said(sentence(state.imageError), "Show how to fix it…", "image")); else delete b.dataset.how;
		}
		const c = selected(); if (!c || state.step !== "action") return;
		for (const [v, id, why] of [["update", "update-what", howUpdate(c)], ["games", "games-what", howGames(c)]]) {
			const t = document.querySelector(`[data-group=action] [data-value="${v}"]`), at = $(id);
			if (!why || !t.disabled) { delete at.dataset.how; continue; }
			// (still a button: a click opens the window, never chooses the action)
			t.disabled = false; t.setAttribute("aria-disabled", "true"); t.classList.add("how"); t.dataset.why = why;
			put(at, why + c.id, () => said(WORDS[why](c), "Show how to fix it…", why, c));
		}
	}
	addEventListener("click", (e) => {
		const t = e.target.closest && e.target.closest(".tile.how, .row.how"); if (!t) return;
		e.stopImmediatePropagation(); e.preventDefault(); show(t.dataset.why, selected());
	}, true);
	const r0 = render;
	render = function () { for (const t of document.querySelectorAll(".tile.how, .row.how")) t.removeAttribute("aria-disabled"); const x = r0.apply(this, arguments); draw(); return x; };
	draw();
})();
