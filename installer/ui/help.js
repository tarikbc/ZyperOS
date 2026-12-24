// ---- Help: what this page asks, step by step, and the pages still ahead ----
// (the user, 2026-12-21) The app has to be as simple as possible; pages with many choices (Advanced, Compression
// Settings) can overwhelm. 'Help', in the header, opens a panel over the page, never moving it: On this page, the
// page's steps in order, each ticked as it's done and the one to do next lit; Coming up, the pages still ahead on a
// line down to the copy, each with a line on what it asks. A button named is a chip (a click makes it glow, app.js's
// refGlow); an option, in single quotes. Like any overlay it closes on a click outside it, or Esc.
(() => {
	const panel = $("help"), btn = $("help-btn");
	const q = (s, r = document) => r.querySelector(s), qa = (s, r = document) => [...r.querySelectorAll(s)];
	const shown = (e) => !!e && e.getClientRects().length > 0 && !e.closest("[hidden], .gone");
	const nextOn = () => { const n = $("next"); return shown(n) && !n.disabled; };
	const esc = (s) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");
	const chip = (t, ref) => `<span class="btn-ref" data-ref="${esc(ref)}">${esc(t)}</span>`;
	const NEXT = () => chip(($("next").textContent || "Next").trim(), "#next");
	const adv = () => q('#add-mode [data-mode="adv"]')?.getAttribute("aria-pressed") === "true";
	const noGames = () => qa(".go[data-sx-add], .go[data-mk-add]").some(shown);
	// during a migration's Advanced page (migration.js): what the old files are, named as its view switch names them
	const migrating = () => !!(window.zMigViews && window.zMigViews());
	const oldOne = () => /^Backup/.test(window.zMigViews().add) ? "the backup" : window.zFrom();
	// the button that adds folders, by the name it has now (it's another once there are games)
	const adds = () => { const b = qa(".go[data-mk-add], #mk-folders").find(shown); return chip(b ? b.textContent.trim() : "Add Folders…", ".go[data-mk-add], #mk-folders"); };
	// a migration's Cards page asks its own questions (migration.js): those it has now, in its words and its order
	const WF = {
		readers: "With 2, nothing has to be backed up first.",
		from: "Click the card, or choose a backup of it.",
		size: "It's printed on the card.",
		backup: "It's copied to this computer first, then to the card you're migrating to.",
		out: "Take it out once it's backed up.",
		to: "Click the card. It can be blank, or have ZyperOS on it.",
		keep: "'Keep' adds to what's on the card. 'Erase' deletes everything on it first.",
		board: "Choose the one that matches your handheld.",
		ver: "The latest release is already chosen. Most people keep it.",
	};
	const asked = () => qa(".wf-step[data-wf-step]:not(.wf-off)").filter(shown)
		.map((li) => ({ t: q(".wf-t", li).textContent, how: () => WF[li.dataset.wfStep] || "", done: () => li.classList.contains("done") }));
	// a step: its title, how it's done (words, chips), and whether it's done (true or false; null: it's optional)
	const next = { t: "Next page", how: () => "Click " + NEXT() + ".", done: () => false };
	const PAGES = {
		device: () => [
			{ t: "Choose your handheld", how: () => "Click its picture.", done: nextOn },
			{ t: "Migrating from another system?", how: () => "It's asked once you choose the handheld. Choose 'Migrate' to copy your games, saves and settings.", done: null },
			next],
		setup: () => [
			{ t: "Games now or later", how: () => "'Add games now' adds them with this install. 'Add games later' installs ZyperOS alone.", done: nextOn },
			next],
		card: () => asked().length ? [...asked(), next] : [
			{ t: "Insert your card", how: () => "Put the SD card in this computer's reader. It shows here once it's in.", done: () => qa("#cards > *").some(shown) },
			{ t: "Choose your card", how: () => "Click it in the list.", done: nextOn },
			next],
		action: () => [
			{ t: "Choose what to do", how: () => "'Update' keeps everything on the card. 'New Install' erases it first. 'Add games and files' only adds.", done: nextOn },
			next],
		"imp-new": () => PAGES.action(),
		source: () => [{ t: "Choose which ZyperOS", how: () => "The latest release is already chosen. Most people keep it.", done: nextOn }, next],
		board: () => [{ t: "Choose your board", how: () => "Choose the one that matches your R36S.", done: nextOn }, next],
		"imp-src": () => [
			{ t: "Insert the card you're migrating from", how: () => "Or use 'Choose a folder…' for a backup on this computer.", done: null },
			{ t: "Choose what you're migrating from", how: () => "Click its system.", done: nextOn },
			next],
		"imp-backup": () => [{ t: "Back up " + window.zFrom(), how: () => "It's copied to this computer first, then to the card you're migrating to.", done: nextOn }, next],
		"imp-sum": () => [
			{ t: "Check where it's copied from", how: () => "The card you're migrating from is found by itself. Click the card, then 'Change source…', for another card or a backup.", done: () => true },
			{ t: "Check what's copied", how: () => "Each row that's on is copied. Turn off what you do not want.", done: () => true },
			{ t: "If it does not fit", how: () => "The box beside the cards turns red. Click " + chip("Fix It…", ".pb.stop .pb-f") + " to see what you can do.", done: nextOn },
			next],
		// a migration's own list: what's on the card migrated from (or its backup), by kind
		games: () => migrating() ? [
			{ t: "Check " + oldOne() + "'s files", how: () => "They're listed and selected already. Only selected rows are copied.", done: () => true },
			{ t: "Choose what's copied", how: () => "A system's checkbox selects all its games.", done: nextOn },
			{ t: "Look at the other files", how: () => "'Box Art and Videos', 'Audio and Video' and 'BIOS and Saves' are above the list.", done: null },
			{ t: "Look for ⚠", how: () => "It marks something missing, like a BIOS file. Click it to see what.", done: null },
			next] : adv() ? [
			{ t: "Add your games", how: () => "Click " + adds() + " and choose the folders with your games.", done: () => !noGames() },
			{ t: "Choose what's copied", how: () => "Only selected rows are copied. A system's checkbox selects all its games.", done: () => !noGames() && nextOn() },
			{ t: "Look for ⚠", how: () => "It marks something missing, like a BIOS file. Click it to see what.", done: null },
			{ t: "Music, BIOS and box art", how: () => "Each has a tab at the top: 'Audio and Video', 'BIOS', 'Artwork'.", done: null },
			next] : [
			{ t: "Add your games", how: () => "Click " + chip("Add Folders…", ".go[data-sx-add]") + " and choose the folders with your games, music and videos. They're sorted for you.", done: () => !noGames() },
			{ t: "Box art", how: () => "Select 'Download missing box art' for covers.", done: null },
			next],
		compress: () => migrating() ? [
			{ t: "Off unless you turn it on", how: () => "Your files are copied as they are. If they do not fit, the box at the top turns red.", done: () => true },
			{ t: "Choose what to compress", how: () => "'Games', 'Box Art and Videos' and 'Audio and Video' each have their own 'Compress' switch.", done: null },
			next] : [
			{ t: "Off unless you turn it on", how: () => "Your files are copied as they are. If they do not fit, the bar at the top turns red: turn compression on in a tab.", done: () => true },
			{ t: "Each tab compresses its own", how: () => "'Games', 'Audio and Video' and 'Artwork'. Each tab says what it saves.", done: null },
			{ t: "Games", how: () => "Turn on 'Compress' in the 'Games' tab. Games become '.chd' files, which play on most devices. MSU-1 and MSU-MD games become '.hive' files, which play only in the Beehive cores in ZyperOS. Change one in its row if you want the other kind.", done: null },
			{ t: "Sound", how: () => "With compression on, 'Game Audio Quality' at 'Handheld' suits the speaker. Slide it right for headphones.", done: null },
			next],
		summary: () => PAGES.review(),
		review: () => [
			{ t: "Check the list", how: () => "What's written to the card, and the space it takes.", done: null },
			{ t: "Write to the card", how: () => ($("next").classList.contains("dl") ? "Click 'Erase and Install' once ZyperOS is downloaded." : "Click " + NEXT() + ".") + " Keep the card in until it's done.", done: () => false }],
		"imp-review": () => PAGES.review(),
		working: () => [
			{ t: "Keep the card in", how: () => "Taking it out now can leave it half written.", done: () => false },
			{ t: "Wait for Finished", how: () => "It shows when everything's on the card. You can walk away.", done: () => false }],
		finished: () => [
			{ t: "Take the card out", how: () => "Click " + chip("Eject Card", "#finished-eject") + ", then put the card in your handheld.", done: () => false }],
	};
	const ABOUT = PAGE_ASKS;
	const page = () => state.screen === "working" || state.screen === "finished" ? state.screen : state.step;
	// this page, the pages after it, then the copy: [step number, name, what it asks]
	const ahead = () => {
		if (state.screen !== "main") return [];
		const f = flow(selected()), at = f.indexOf(state.step);
		if (at < 0) return [];
		return f.slice(at).map((s, i) => [at + i + 1, TRACK[s] || s, i ? ABOUT[s] || "" : "You're here"])
			.map((r) => r[1] === TRACK.games && r[2] === ABOUT.games && migrating() ? [r[0], r[1], "Choose what's copied from " + oldOne()] : r)
			.concat([[null, "Copying", "Keep the card in until it's done. You can walk away."]]);
	};
	const CARD = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M4.5 1.5h5l3 3v10h-8z M6.5 4v2.5 M8.5 4v2.5 M10.5 5v1.5"/></svg>';
	let open = false, drawn = "";
	function draw() {
		if (!open) return;
		const steps = (PAGES[page()] || (() => [next]))();
		const now = steps.find((s) => s.done !== null && !s.done());
		const name = state.screen === "working" ? "Copying" : state.screen === "finished" ? "Finished" : TRACK[state.step] || "";
		const path = ahead();
		const html = `<div class="help-h"><b>On this page</b><span>${esc(name)}</span><button type="button" class="help-x" aria-label="Close">×</button></div>
			<ol class="help-steps">${steps.map((s, i) => { const d = s.done === null ? null : s.done();
				return `<li class="${d === true ? "ok" : s === now ? "now" : ""}${d === null ? " opt" : ""}"><span class="tick">${d === true ? "✓" : d === null ? "" : i + 1}</span><span class="t">${esc(s.t)}</span><span class="how">${s.how()}</span></li>`; }).join("")}</ol>`
			+ (path.length ? `<div class="help-h help-h2"><b>Coming up</b></div>
			<ol class="help-path">${path.map(([n, t, w], i) => `<li class="${i === 0 ? "here" : n === null ? "end" : ""}"><span class="dot">${n === null ? CARD : n}</span><span class="t">${esc(t)}</span><span class="how">${esc(w)}</span></li>`).join("")}</ol>` : "");
		if (html !== drawn) { panel.innerHTML = html; drawn = html; }
	}
	function toggle(on) {
		if (on === open) return;
		open = on;
		btn.setAttribute("aria-expanded", String(on));
		// between the step bar and the footer, whatever the window's height
		const body = q(".body").getBoundingClientRect();
		Object.assign(panel.style, { top: body.top + 8 + "px", bottom: innerHeight - body.bottom + 8 + "px" });
		if (on) {
			// (from its top each time: it kept where it was last scrolled to)
			drawn = ""; panel.hidden = false; draw(); panel.scrollTop = 0;
			panel.animate([{ opacity: 0, translate: "24px 0" }, { opacity: 1, translate: "0 0" }], { duration: 420, easing: REF_SPRING });
		} else panel.animate([{ opacity: 1, translate: "0 0" }, { opacity: 0, translate: "24px 0" }], { duration: 240, easing: "ease-in" })
			.finished.then(() => { if (!open) panel.hidden = true; });
	}
	btn.addEventListener("click", () => toggle(!open));
	panel.addEventListener("click", (e) => { if (e.target.closest(".help-x")) toggle(false); });
	// a click outside it closes it (and still does what it does), as does Esc
	document.addEventListener("pointerdown", (e) => { if (open && !panel.contains(e.target) && !btn.contains(e.target)) toggle(false); }, true);
	document.addEventListener("keydown", (e) => { if (open && e.key === "Escape") toggle(false); });
	addEventListener("resize", () => { if (open) { const body = q(".body").getBoundingClientRect(); Object.assign(panel.style, { top: body.top + 8 + "px", bottom: innerHeight - body.bottom + 8 + "px" }); } });
	// kept up to date as the page changes (once a frame at most)
	let k = 0;
	new MutationObserver((list) => { if (open && !k && list.some((m) => !panel.contains(m.target))) k = requestAnimationFrame(() => { k = 0; draw(); }); })
		.observe(document.body, { subtree: true, childList: true, attributes: true, attributeFilter: ["hidden", "disabled", "class", "aria-pressed", "aria-checked"] });
})();

// ---- What's new: once, on the first launch after an update, a short list; OK, Esc or a click outside puts it away
// for good (the user, 2026-12-21). Written for each release, three or four lines; a first install shows none
const WHATS_NEW = {
	"1.0.7": { when: "Dec 2026", lines: [
		"Migrate your games from ROCKNIX and other systems",
		"Help explains each page, and what comes next",
		"A pointer shows what to click next. Return clicks it.",
		"Questions are asked before copying, never during it",
	] },
};
function whatsNew(v) {
	const key = "zyperos-installer.seen-version", seen = localStorage.getItem(key);
	localStorage.setItem(key, v);
	const n = WHATS_NEW[v];
	if (!seen || seen === v || !n) return;
	const box = $("whats-new");
	box.replaceChildren(
		h("div", { class: "wn-h" }, h("b", { text: "What's new in " + v }), h("small", { text: n.when })),
		h("ul", null, n.lines.map((t) => h("li", { text: t }))),
		h("div", { class: "wn-foot" }, h("button", { type: "button", class: "go", id: "whats-new-ok", text: "OK" })));
	box.hidden = false;
	box.animate([{ opacity: 0, scale: "0.96" }, { opacity: 1, scale: "1" }], { duration: 420, easing: REF_SPRING });
	const close = () => {
		if (box.hidden) return;
		document.removeEventListener("pointerdown", outside, true);
		document.removeEventListener("keydown", esc, true);
		box.animate([{ opacity: 1 }, { opacity: 0, scale: "0.97" }], { duration: 200, easing: "ease-in" }).finished.then(() => { box.hidden = true; });
	};
	const outside = (e) => { if (!box.contains(e.target)) close(); };
	const esc = (e) => { if (e.key === "Escape") { e.preventDefault(); close(); } };
	$("whats-new-ok").addEventListener("click", close);
	document.addEventListener("pointerdown", outside, true);
	document.addEventListener("keydown", esc, true);
	$("whats-new-ok").focus();
}
if (TAURI) TAURI.app.getVersion().then(whatsNew);
else whatsNew(new URLSearchParams(location.search).get("ver") || $("ver").textContent || "1.0.6");
