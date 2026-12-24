// A card game's Saves section, in its info sheet (app.js, the card list's sheet), as the agreed mockup has it
// (installer notes, 2026-12-20): its save file and its states, the states as their pictures, each with its
// backups. A save on both cards when migrating keeps the newer, the older kept as a backup (<name>.bak, .bak2...,
// migcopy.rs); added here by hand, a save file takes the place of the game's (which becomes a backup), and a state
// takes the next empty slot of six, or, all used, the one chosen to be replaced (which becomes a backup, its picture
// with it). A backup restored swaps with the one in its place, so restoring again undoes it. Each is a change
// waiting for Save to Card (cardStage), in the footer's count and list with Revert there, here, or by Undo; the
// installer makes them (cardsaves.rs). The handheld reads none of the backups.
"use strict";
const SAVES_SLOTS = ["auto", "1", "2", "3", "4", "5", "6"];
// what's drawn now: the section, its game, the card's saves
let savesNow = null;
// each picture's page copy, by card and path and when it was written (a data: URL; the app's policy allows no blob:)
const savesPics = new Map();

function savesKey(x, kind, slot) { return ["saves", x.folder, x.file, kind, slot].join("\n"); }
function savesStaged(x) { return cardStage.filter((c) => c.key && c.key.startsWith(["saves", x.folder, x.file, ""].join("\n"))); }
const savesLc = (t) => t.charAt(0).toLowerCase() + t.slice(1);
// "at Save to Card", or the step ahead, in words: for tips and the close-up, which draw no chip
const savesAt = () => "at " + (saveAt.here ? saveAt.name : stepAhead());
// a line with SAVE drawn as the chip (app.js, chipped)
const savesSm = (tag, t, cls) => h(tag, cls ? { class: cls } : null, ...chipped(t));

// A card picture's (or a picked file's) page copy, then `then` with it
function savesPic(cmd, args, at, then) {
	const k = cmd + "\n" + JSON.stringify(args) + "\n" + (at || "");
	if (savesPics.has(k)) { const v = savesPics.get(k); if (typeof v === "string") then(v); else v.then(then, () => then(null)); return; }
	const p = bytesUrl(cmd, args, "image/png");
	savesPics.set(k, p);
	p.then((u) => { savesPics.set(k, u); then(u); }, () => { savesPics.delete(k); then(null); });
}

// The section's title and its contents, for the sheet (app.js): Saves (n), n counting the backups too
function sheetSaves(x, info, cardId) {
	// (the undo state, which the handheld keeps for Undo Load, isn't one of them)
	const n = info.saves.filter((s) => s.kind !== "undo").reduce((t, s) => t + 1 + (s.backups || []).length, 0);
	const box = h("div", { class: "imp-sv" });
	savesNow = { box, x, info, cardId, choosing: null };
	savesDraw();
	return sec("Saves (" + n + ")", false, box);
}

function savesDraw() {
	const S = savesNow;
	if (!S || !S.box.isConnected && S.drawn) return;
	S.drawn = true;
	const { box, x, info, cardId } = S;
	const st = savesStaged(x), on = (k) => st.find((c) => c.key === k);
	const btn = (t, f, tip) => { const b = h("button", { type: "button", class: "link", text: t }); if (tip) b.dataset.tip = tip; b.addEventListener("click", (e) => { e.preventDefault(); e.stopPropagation(); f(); }); return b; };
	const name = (p) => p.split("/").pop();
	const toggle = (key, line, call) => { if (on(key)) unstage("Revert " + savesLc(line), key); else stageCard(line, call, key); savesDraw(); };
	const restoreCall = (path, backup) => ["card_restore_save", { card: cardId, folder: x.folder, file: x.file, was: x.file, name: x.name, path, backup }];
	// ---- the save file
	const batt = info.saves.filter((s) => s.kind === "battery");
	const addSave = st.find((c) => c.call[0] === "card_add_save");
	// the one an added save takes the place of, as the installer finds it (cardsaves.rs, save_place): never the clock
	// (.rtc), the console's folder's first
	const real = batt.filter((s) => !/\.rtc$/i.test(s.path)), goes = real.find((s) => s.path.startsWith("Saves/" + x.folder + "/")) || real[0];
	const rows = [h("tr", null, h("th", { text: "Name" }), h("th", { text: "Kind" }), h("th", { text: "Date" }), h("th", { text: "Size" }))];
	if (addSave) rows.push(h("tr", { class: "imp-new" }, h("td", { class: "s-mono", text: goes ? name(goes.path)
		// (where the card puts it: <game>.srm flat in Saves/, a DS save's .dsv, cardsaves.rs)
		: x.file.split("/").pop().replace(/\.[^.]*$/, "") + (/\.dsv$/i.test(addSave.call[1].from) ? ".dsv" : ".srm") }),
		h("td", {}, h("span", { text: "Battery save" }), btn("Revert", () => { unstage("Revert " + savesLc(addSave.line), addSave.key); savesDraw(); }),
			savesSm("small", "Added at " + SAVE + ", from " + name(addSave.call[1].from))),
		h("td", { text: "—" }), h("td", { class: "num", text: addSave.bytes ? size(addSave.bytes) : "" })));
	for (const s of batt) {
		rows.push(h("tr", { class: addSave && s === goes ? "imp-goes" : "" }, h("td", { class: "s-mono", text: name(s.path) }),
			h("td", {}, h("span", { text: "Battery save" }), addSave && s === goes ? savesSm("small", "Kept as a backup at " + SAVE) : null),
			h("td", { text: dateText(s.modified) }), h("td", { class: "num", text: size(s.bytes) })));
		s.backups.forEach((bk) => {
			const k = savesKey(x, "restore", bk.path), line = "Restore “" + x.name + "” save from its backup", r = on(k);
			rows.push(h("tr", { class: "imp-bak" + (r ? " restored" : "") }, h("td", { class: "s-mono", text: name(bk.path) }),
				h("td", {}, h("span", { text: "Backup save" }),
					btn(r ? "Revert" : "Restore", () => toggle(k, line, restoreCall(s.path, bk.path)), r ? "Keeps the one on the card." : "Swaps it with the one on the card " + savesAt() + "."),
					r ? savesSm("small", "Restored at " + SAVE) : null),
				h("td", { text: dateText(bk.modified) }), h("td", { class: "num", text: size(bk.bytes) })));
		});
	}
	const saveBody = rows.length > 1 ? h("table", { class: "s-parts" }, ...rows) : h("p", { class: "s-note", text: "No save file." });
	// ---- the states: Auto and the six slots, each by its picture
	const states = Object.fromEntries(info.saves.filter((s) => SAVES_SLOTS.includes(s.kind)).map((s) => [s.kind, s]));
	const adds = st.filter((c) => c.call[0] === "card_add_state");
	const tiles = SAVES_SLOTS.map((slot) => {
		const have = states[slot], add = adds.find((c) => c.call[1].slot === slot), baks = have ? have.backups : [];
		const title = slot === "auto" ? "Auto" : "State " + slot;
		const pick = S.choosing && have && slot !== "auto" && !add;
		const t = h("div", { class: "imp-st" + (have ? " used" : " vacant") + (add ? " adding" : "") + (pick ? " imp-pick" : ""), "data-slot": slot });
		const none = () => h("div", { class: "imp-st-none", text: add || have ? "No picture" : "Empty" });
		const picBox = h("div", { class: "imp-st-pic" }, none());
		const show = (u) => { if (u) picBox.firstChild.replaceWith(h("img", { src: u, alt: "" })); };
		if (add && add.call[1].picture) savesPic("picked_picture", { path: add.call[1].picture }, null, show);
		else if (!add && have && have.picture) savesPic("card_state_picture", { card: cardId, path: have.picture }, have.modified, show);
		const acts = h("div", { class: "imp-st-acts" });
		if (add) acts.append(btn("Revert", () => { unstage("Revert " + savesLc(add.line), add.key); savesDraw(); }, have ? "Keeps the state that's there." : "Leaves the slot empty."));
		const capBaks = [];
		baks.forEach((bk, i) => {
			const k = savesKey(x, "restore", bk.path), line = "Restore “" + x.name + "” " + title.toLowerCase() + " from its backup", r = on(k);
			const one = baks.length > 1 ? " " + (i + 1) : "";
			acts.append(btn(r ? "Revert" : "Restore Backup" + one, () => toggle(k, line, restoreCall(have.path, bk.path)),
				r ? "Keeps the one on the card." : "Swaps it with the state in this slot " + savesAt() + "."));
			capBaks.push(savesSm("span", r ? "Restored at " + SAVE : "Backup" + one + " from " + dateText(bk.modified), "imp-st-bk" + (r ? " restored" : "")));
		});
		if (acts.childElementCount) picBox.append(acts);
		t.append(picBox, h("div", { class: "imp-st-cap" }, h("b", { text: title }),
			savesSm("span", add ? (have ? "Replaced at " + SAVE : "Added at " + SAVE) : have ? dateText(have.modified) : ""),
			add && have ? h("span", { text: "Current one kept as a backup" }) : null, ...capBaks));
		if (pick) t.addEventListener("click", () => savesPlace(slot, true));
		else if (add ? add.call[1].picture : have && have.picture) {
			picBox.classList.add("imp-st-open");
			picBox.tabIndex = 0;
			picBox.setAttribute("role", "button");
			picBox.setAttribute("aria-label", "View " + title.toLowerCase());
			picBox.dataset.tip = "View larger";
			picBox.addEventListener("click", (e) => { if (!e.target.closest(".link")) savesView(slot); });
			picBox.addEventListener("keydown", (e) => { if (e.target === picBox && (e.key === "Enter" || e.key === " ")) { e.preventDefault(); savesView(slot); } });
		}
		return t;
	});
	const head = (t, ...more) => h("div", { class: "imp-sv-h" }, h("b", { text: t }), ...more);
	box.replaceChildren(...[
		head("Save file", btn("Add save file…", savesAddSave, "Replaces this game's save " + savesAt() + "; the old one is kept as a backup.")),
		saveBody,
		head("States", btn("Add state…", savesAddState, "Copied to the card " + savesAt() + ", to the next empty slot. Only states made on ZyperOS load.")),
		S.choosing ? h("p", { class: "imp-choose" }, "All 6 slots are used. Choose the state to replace; it becomes a backup. ", btn("Cancel", () => { S.choosing = null; savesDraw(); })) : null,
		h("div", { class: "imp-states" + (S.choosing ? " choosing" : "") }, ...tiles)].filter(Boolean));
	S.key = savesDrawKey();
}
const savesDrawKey = () => savesNow ? JSON.stringify([savesStaged(savesNow.x).map((c) => c.key), !!savesNow.choosing]) : "";

// a save file picked: it takes the game's place at Save to Card
async function savesAddSave() {
	const S = savesNow;
	const from = await invoke("pick_save_file").catch((e) => { alertSaid(e); return null; });
	if (!from || savesNow !== S) return;
	const key = savesKey(S.x, "add-save", "");
	for (let i = cardStage.length - 1; i >= 0; i--) if (cardStage[i].key === key) cardStage.splice(i, 1);
	stageCard("Add save “" + from.split("/").pop() + "” to “" + S.x.name + "”", ["card_add_save", { card: S.cardId, folder: S.x.folder, file: S.x.file, from }], key);
	savesDraw();
}
// a state (and its picture) picked: the next empty slot, or the one chosen
async function savesAddState() {
	const S = savesNow;
	const files = await invoke("pick_state_files").catch((e) => { alertSaid(e); return []; });
	if (!files.length || savesNow !== S) return;
	const state = files.find((f) => /\.state\d*$/i.test(f)) || files.find((f) => !/\.(bmp|png|jpe?g)$/i.test(f));
	if (!state) return alertSaid("Choose the state too, not only its picture.");
	const picture = files.find((f) => /\.(bmp|png|jpe?g)$/i.test(f)) || null;
	const used = new Set([...S.info.saves.filter((s) => /^[1-6]$/.test(s.kind)).map((s) => s.kind),
		...savesStaged(S.x).filter((c) => c.call[0] === "card_add_state").map((c) => c.call[1].slot)]);
	const free = SAVES_SLOTS.slice(1).find((n) => !used.has(n));
	S.choosing = { state, picture };
	if (free) savesPlace(free, false); else savesDraw();
}
function savesPlace(slot, replaces) {
	const S = savesNow, f = S.choosing;
	S.choosing = null;
	if (!f) return savesDraw();
	const what = f.state.split("/").pop();
	stageCard((replaces ? "Replace “" + S.x.name + "” state " + slot + " with " : "Add state " + slot + " to “" + S.x.name + "” from ") + what,
		["card_add_state", { card: S.cardId, folder: S.x.folder, file: S.x.file, name: S.x.name, slot, from: f.state, picture: f.picture }],
		savesKey(S.x, "add-state", slot));
	savesDraw();
}
// what went wrong, said where the sheet says things
function alertSaid(e) {
	const said = savesNow && savesNow.box.closest(".sheet") && savesNow.box.closest(".sheet").querySelector(".s-said");
	if (said) said.textContent = sentence(String(e)); else $("note").textContent = sentence(String(e));
}

// a state's picture, larger: the app's own close-up, with the state's links under it
function savesView(slot) {
	const S = savesNow, x = S.x;
	const have = S.info.saves.find((s) => s.kind === slot);
	const add = savesStaged(x).find((c) => c.call[0] === "card_add_state" && c.call[1].slot === slot);
	if (!have && !add) return;
	const title = slot === "auto" ? "Auto state" : "State " + slot;
	const again = () => { closeUpShut(); savesDraw(); savesView(slot); };
	const live = (k) => cardStage.find((c) => c.key === k);
	const acts = [];
	if (add) acts.push(["Revert", () => { const c = live(add.key); if (c) unstage("Revert " + savesLc(c.line), c.key); closeUpShut(); savesDraw(); }]);
	const baks = have ? have.backups : [];
	baks.forEach((bk, i) => {
		const k = savesKey(x, "restore", bk.path), line = "Restore “" + x.name + "” " + title.toLowerCase() + " from its backup", r = live(k);
		const one = baks.length > 1 ? " " + (i + 1) : "";
		acts.push([r ? "Revert Backup" + one : "Restore Backup" + one, () => {
			if (live(k)) unstage("Revert " + savesLc(line), k);
			else stageCard(line, ["card_restore_save", { card: S.cardId, folder: x.folder, file: x.file, was: x.file, name: x.name, path: have.path, backup: bk.path }], k);
			again();
		}]);
	});
	const notes = [add ? (have ? "Replaced " + savesAt() + ", from " : "Added " + savesAt() + ", from ") + add.call[1].from.split("/").pop() + (have ? ". Current one kept as a backup." : ".") : "Saved " + dateText(have.modified) + "."];
	baks.forEach((bk, i) => notes.push("Backup" + (baks.length > 1 ? " " + (i + 1) : "") + (live(savesKey(x, "restore", bk.path)) ? ": restored " + savesAt() + "." : " from " + dateText(bk.modified) + ".")));
	const open = (url) => closeUpOpen({ title, bytes: add ? 0 : have.bytes, url: url || "", where: add ? add.call[1].from : have.path, acts, note: notes.join(" ") });
	if (add && add.call[1].picture) savesPic("picked_picture", { path: add.call[1].picture }, null, open);
	else if (!add && have.picture) savesPic("card_state_picture", { card: S.cardId, path: have.picture }, have.modified, open);
	else open(null);
}

// drawn again when its changes change elsewhere: Revert in the footer's list, Undo, Redo
{
	const rn = renderNow;
	renderNow = function () {
		rn();
		if (savesNow && savesNow.box.isConnected && savesDrawKey() !== savesNow.key) savesDraw();
	};
}
