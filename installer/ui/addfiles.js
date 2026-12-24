// Add Files (Easy and Advanced), the Problem fixer, Review's rows and the rest
// agreed in the mockup (_mockup/easy-advanced.html), over app.js: it works
// on app.js's state and page (its globals, through zApp below)
// app.js's top-level names, reached directly: app.js and this file are both page scripts, so they share one
// global scope. (This file reached them through eval before, which the app's security policy refuses: it has no
// 'unsafe-eval'. So none of this file ran in the app; the browser demo, with no policy, hid it.) The functions
// it replaces with its own versions have setters too
const zApp = {
	get $() { return $; },
	get AV_CZ() { return AV_CZ; },
	get biosCardDelete() { return biosCardDelete; },
	get AV_KINDS() { return AV_KINDS; },
	get AV_MIME() { return AV_MIME; },
	get DEMO_AV_FILE() { return DEMO_AV_FILE; },
	get DEMO_AV_PICK() { return DEMO_AV_PICK; },
	get FLOW() { return FLOW; },
	get SHELF_NAME() { return SHELF_NAME; },
	get TAURI() { return TAURI; },
	get addGamePaths() { return addGamePaths; },
	get addable() { return addable; },
	get shelfOf() { return shelfOf; },
	get tickAll() { return tickAll; },
	get artState() { return artState; },
	get artTodo() { return artTodo; },
	get avAdd() { return avAdd; },
	get avBecomes() { return avBecomes; },
	get avConverts() { return avConverts; },
	get avCzGroups() { return avCzGroups; }, set avCzGroups(f) { avCzGroups = f; },
	get avItemKey() { return avItemKey; },
	get avItems() { return avItems; }, set avItems(f) { avItems = f; },
	get avOn() { return avOn; },
	get avOptions() { return avOptions; },
	get pathShown() { return pathShown; },
	get avStop() { return avStop; },
	get avTrackKey() { return avTrackKey; },
	get avWont() { return avWont; },
	get basicBiosMissing() { return basicBiosMissing; },
	get biosNeedOf() { return biosNeedOf; },
	get biosAllFound() { return biosAllFound; },
	get biosFate() { return biosFate; },
	get biosKnown() { return biosKnown; },
	get biosOnCard() { return biosOnCard; },
	get biosSelect() { return biosSelect; },
	get bytesUrl() { return bytesUrl; },
	get cantAdd() { return cantAdd; },
	get cardChange() { return cardChange; },
	get cardStage() { return cardStage; },
	get chooseCardRow() { return chooseCardRow; }, set chooseCardRow(f) { chooseCardRow = f; },
	get chooseRow() { return chooseRow; }, set chooseRow(f) { chooseRow = f; },
	get ckey() { return ckey; },
	get delAsk() { return delAsk; },
	get demo() { return demo; },
	get duplicates() { return duplicates; },
	get gamesCard() { return gamesCard; },
	get go() { return go; },
	get hasProb() { return hasProb; },
	get invoke() { return invoke; },
	get mediaOf() { return mediaOf; },
	get music() { return music; },
	get picked() { return picked; },
	get popClose() { return popClose; },
	get probText() { return probText; },
	get render() { return render; },
	get renderAvList() { return renderAvList; }, set renderAvList(f) { renderAvList = f; },
	get renderCardTable() { return renderCardTable; },
	get renderCzAv() { return renderCzAv; }, set renderCzAv(f) { renderCzAv = f; },
	get renderDl() { return renderDl; },
	get renderStatus() { return renderStatus; },
	get selected() { return selected; },
	get settings() { return settings; },
	get size() { return size; },
	get soundLine() { return soundLine; },
	get savingOf() { return savingOf; },
	get sm() { return sm; },
	get sortHeads() { return sortHeads; },
	get stageCard() { return stageCard; },
	get state() { return state; },
};
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
(async () => {
	const w = window;
	const d = document, $ = (x) => d.getElementById(x);
	// What the checks that walk every row of the lists read changes only when the app draws (app.js, render) or the
	// player acts: each runs once after either, not on every tick (on every tick they kept the page busy with thousands of rows)
	let drawn = 0;
	w.__mkDrawn = () => { drawn++; };
	for (const ev of ["click", "keydown", "input", "change", "drop", "pointerup"]) d.addEventListener(ev, () => { drawn++; }, true);
	const onChange = (fn) => { let seen = -1; return () => { if (seen === drawn) return; seen = drawn; fn(); }; };
	// The app's lists these checks read (the games that can be added, those selected, the BIOS files missing), worked out
	// once for each drawn: the app keeps them only for its own redraw, and each walks every game (~15 ms a call with 14,500)
	const lists = { at: -1, v: null };
	const now = (k, f) => { if (lists.at !== drawn) { lists.at = drawn; lists.v = new Map(); } if (!lists.v.has(k)) lists.v.set(k, f()); return lists.v.get(k); };
	const addable = () => now("addable", zApp.addable), picked = () => now("picked", zApp.picked), biosMissing = () => now("bios", zApp.basicBiosMissing);
	// the browser's demo (no app around it): its sample files and figures; never in the app
	const DEMO = !zApp.TAURI;
	// Easy is the app's Basic place (state.basic), its tiles swapped for Easy's box and table
	const sx = d.createElement("div");
	sx.className = "sx";
	$("basic-tiles").after(sx);

	const SN = (t) => zApp.SHELF_NAME[t] || t;
	const names = (list, n = 3) => list.length <= n ? list.join(", ") : list.slice(0, n).join(", ") + " and " + (list.length - n) + " more";
	const sys = (list) => (list.length > 1 ? list.length + " systems: " : "") + names(list);
	const size = (b) => zApp.size(b);
	const btns = '<div class="sx-btns"><button type="button" class="go" data-sx-add>Add Folders…</button><button type="button" data-sx-add>Add Files…</button></div>';
	let whichOpen = false;
	const draw = () => {
		if (!zApp.state.basic) return;
		const on = picked();
		const g = zApp.state.games;
		const gsys = [...new Set(on.map((x) => SN(x.tag)))];
		const bios = zApp.biosAllFound(), bsys = [...new Set(bios.map((f) => SN(f.tag || (f.key || "").split("-")[0])).filter(Boolean))];
		const miss = biosMissing();
		const msys = [...new Set(miss.map(([b]) => SN(b.tag)))];
		const av = {};
		for (const k of ["music", "menu", "books", "videos"]) {
			let n = 0, b = 0, f = new Set();
			for (const it of (zApp.avItems((k)))) for (const t of it.tracks)
				if (zApp.avOn(k, it, t)) { n++; b += t.bytes; f.add(it.source + "\n" + it.name); }
			av[k] = { n, b, f: f.size };
		}
		const cant = zApp.cantAdd();
		const empty = !g.paths.length && !Object.values(av).some((x) => x.f) && !bios.length;
		const AR = w.__mkArt;
		const key = JSON.stringify([empty, on.length, gsys, bios.length, msys, av, cant.length, whichOpen, g.scanning, !!g.biosLooked, zApp.mediaOf(), zApp.state.games.media, AR && [AR.on, AR.run && AR.run.at, AR.got.size, AR.miss.size]]);
		if (sx.dataset.key === key) return;
		sx.dataset.key = key;
		if (empty) {
			sx.innerHTML = `<div class="sx-drop"><svg class="sx-plus" viewBox="0 0 16 16" aria-hidden="true"><circle cx="8" cy="8" r="6.6" fill="none" stroke="currentColor" stroke-width="1.1"/><path d="M8 4.6v6.8M4.6 8h6.8" stroke="currentColor" stroke-width="1.1" stroke-linecap="round"/></svg><b>Add your games, music and videos</b><span class="sx-sub">Choose the folders on your computer that have them. Everything is sorted for you.</span>${btns}<span class="sx-sub">Or drag folders anywhere on this page.</span></div>`;
			return;
		}
		// Each row's pixel icon (tools/design-files.py puts them in px/: the
		// site's, and the installer's own from tools/pixel-icons.py), at 20 px,
		// one pixel a cell
		const px = (name) => `<img class="px" src="px/${name}.png" width="20" height="20" alt="">`;
		const row = (i, n, what, c, to, cls = "") => `<div class="sx-row ${cls}"><span class="sx-i">${i}</span><b>${n}</b><span class="sx-what">${what}</span><span class="sx-n">${c}</span><span class="sx-to">${to}</span></div>`;
		const unit = (n, one, many) => n.toLocaleString() + " " + (n === 1 ? one : many);
		let rows = row("", "Type", "Systems or folders", "Amount", "On the card", "sx-head");
		if (g.scanning) rows += row(px("cart"), "Games", "Looking…", "", "");
		// (kept with every system deselected, so its Choose systems… can select one again)
		else if (on.length || addable().length) rows += row(px("cart"), "Games", (on.length ? sys(gsys) : "No systems selected") + ' <button type="button" class="sx-link" data-sx-sys>Choose systems…</button>',
			unit(on.length, "game", "games") + " · " + size(on.reduce((m, x) => m + x.bytes, 0)), "Each system's folder in Roms");
		if (bios.length || miss.length) {
			const which = miss.map(([b]) => SN(b.tag) + ": " + (b.names || []).join(", ")).join("<br>");
			rows += row(px(miss.length ? "bios-missing" : "bios"), "BIOS files",
				(bios.length ? sys(bsys) : "None found") + (miss.length ? `<br><span class="sx-miss">Missing for ${names(msys)}: their games will not start.</span> <button type="button" class="sx-link" data-which>${whichOpen ? "Hide" : "Which files?"}</button>${whichOpen ? "<br>" + which : ""}` : ""),
				unit(bios.length, "file", "files") + (miss.length ? `<br><span class="sx-miss">${miss.length} missing</span>` : ""),
				"Bios" + (miss.length ? `<br><button type="button" class="sx-btn sx-fix" data-sx-bios>Add BIOS files…</button>` : "")
				// a look that left some missing: each one chosen by itself (the user, 2026-12-21)
				+ (miss.length && g.biosLooked ? miss.map(([b]) => `<br><button type="button" class="sx-link" data-sx-pick="${b.key}" title="Chooses this file on your computer">Choose ${String((b.names || [])[0] || SN(b.tag) + " BIOS").replace(/&/g, "&amp;").replace(/</g, "&lt;")}…</button>`).join("") : ""), miss.length ? "warn" : "");
		}
		const md = zApp.mediaOf(), mw = zApp.state.games.media;
		const mb = (mw.covers ? md.covers : 0) + (mw.videos ? md.videos : 0);
		if (md.games) rows += row(px("boxart"), "Box art and game videos", sys(gsys), unit(md.games, "game", "games") + " · " + size(mb), "Each system's images and videos");
		const avRow = (k, i, n, u1, u2, to) => av[k].f ? row(i, n, unit(av[k].f, "folder", "folders"), unit(av[k].n, u1, u2) + " · " + size(av[k].b), to) : "";
		rows += avRow("music", px("songs"), "Songs", "song", "songs", "Music");
		rows += avRow("menu", px("menu-music"), "Menu Music", "song", "songs", "Menu Music");
		rows += avRow("books", px("audiobook"), "Audiobooks", "file", "files", "Audiobooks");
		rows += avRow("videos", px("video"), "Videos", "video", "videos", "Videos");
		{
			const A = w.__mkArt;
			if (A && (av.music.f || av.books.f)) {
				const al = albums(), r = A.run, need = wanted().length;
				const have = al.filter((a) => artOfAlbum(a.name) === "tags" || A.got.has(a.name)).length, nf = al.filter((a) => A.miss.has(a.name));
				const what = r ? `Looking up ${r.at + 1} of ${r.all}: ${esc(r.now)}…`
					: !A.on ? "Download is off" + (need ? ` · ${need} without art` : "")
					: need ? `${need} without art` : nf.length ? `Not found: ${nf.map((a) => esc(a.name)).join(", ")}` : "Every album has art";
				rows += row(px("album"), "Album art", what, `${have} of ${al.length} ${al.length === 1 ? "album" : "albums"}`, "Each album's folder" + (!A.on && need ? `<br><button type="button" class="sx-btn" data-sx-art>Download album art</button>` : ""));
			}
		}
		if (cant.length) rows += row(px("cant-copy"), "Cannot be copied", names(cant.map((x) => x.name), 2), unit(cant.length, "file", "files"), '<button type="button" class="sx-btn">Why?</button>', "bad");
		sx.innerHTML = `<div class="sx-drop small"><span class="sx-l"><svg class="sx-plus" viewBox="0 0 16 16" aria-hidden="true"><circle cx="8" cy="8" r="6.6" fill="none" stroke="currentColor" stroke-width="1.1"/><path d="M8 4.6v6.8M4.6 8h6.8" stroke="currentColor" stroke-width="1.1" stroke-linecap="round"/></svg><b>Drag more folders here, or add them</b></span>${btns}</div><div class="sx-list">${rows}</div>`;
	};
	sx.addEventListener("click", async (e) => {
		if (e.target.closest("[data-which]")) { whichOpen = !whichOpen; draw(); return; }
		if (e.target.closest("[data-sx-bios]")) { (zApp.$("bios-look").click()); return; }
		const bp = e.target.closest("[data-sx-pick]");
		if (bp) {
			// (chosen: one of the BIOS files found too, so the row and Easy's total count it, as a look's do)
			zApp.invoke("pick_bios", { key: bp.dataset.sxPick }).then((f) => {
				const g = zApp.state.games;
				if (f) { g.bios[f.key] = f; if (!g.biosFound.some((x) => x.path === f.path)) g.biosFound.push(f); }
				zApp.render();
			},
				(err) => { zApp.state.games.error = String(err); zApp.render(); });
			return;
		}
		if (e.target.closest("[data-sx-art]")) { w.__mkArt.on = true; return; }
		const cs = e.target.closest("[data-sx-sys]");
		if (cs) { e.stopPropagation(); if (d.querySelector(".sx-sysm")) d.querySelector(".sx-sysm").remove(); else sysMenu(); return; }
		const add = e.target.closest("[data-sx-add]");
		if (add) addPick(/Folders/.test(add.textContent));
	});
	// Easy's Choose systems…: the systems the added folders hold, each selected while any of its games is; a system
	// deselected leaves all its games out, as deselecting them in Advanced does; selected again, it takes the games a
	// look selects first, those not on the card yet (app.js, x.card "new"), so a card's own copy isn't replaced (the user, 2026-12-21: games only, no files or media shown). Styled as the filter menu; Done or a click
	// elsewhere closes it
	const sysMenu = () => {
		const g = zApp.state.games, by = new Map();
		for (const x of addable()) { const t = zApp.shelfOf(x); if (!by.has(t)) by.set(t, []); by.get(t).push(x); }
		const list = [...by].sort((a, b) => SN(a[0]).localeCompare(SN(b[0])));
		const esc = (t) => String(t).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
		const m = d.createElement("div"); m.className = "mv-menu mk-fmenu mk-fmenu-out sx-sysm";
		m.innerHTML = `<div class="mk-fhead">Systems copied</div>` + list.map(([t], i) => `<label class="mk-fopt"><input type="checkbox" data-i="${i}"><span>${esc(SN(t))}</span></label>`).join("")
			+ `<div class="mk-ffoot"><span></span><button type="button" class="mk-fgo">Done</button></div>`;
		const mark = () => list.forEach(([, xs], i) => {
			m.querySelector(`[data-i="${i}"]`).checked = xs.some((x) => g.on.has(x.id));
		});
		mark();
		m.addEventListener("click", (e) => e.stopPropagation());
		m.addEventListener("change", (e) => { const i = e.target.dataset.i; if (i == null) return; const xs = list[+i][1];
			if (e.target.checked) zApp.tickAll(xs.filter((x) => x.card === "new").map((x) => x.id), true); else zApp.tickAll(xs.map((x) => x.id), false); zApp.render(); mark(); place(); });
		const shut = () => { m.remove(); d.removeEventListener("click", shut); d.removeEventListener("keydown", key, true); d.removeEventListener("scroll", place, true); };
		const key = (e) => { if (e.key === "Escape") { e.stopPropagation(); shut(); } };
		m.querySelector(".mk-fgo").addEventListener("click", shut);
		d.body.append(m);
		// under its link, followed as the page scrolls or the table is drawn again (a change redraws it, the link new)
		function place() {
			const b = d.querySelector("[data-sx-sys]");
			if (!b) return shut();
			const at = b.getBoundingClientRect(), mw = m.offsetWidth, vw = d.documentElement.clientWidth, vh = d.documentElement.clientHeight;
			m.style.left = Math.round(at.left + mw + 8 > vw ? Math.max(8, at.right - mw) : at.left) + "px";
			m.style.top = Math.round(Math.min(at.bottom + 4, vh - m.offsetHeight - 8)) + "px";
		}
		place();
		d.addEventListener("scroll", place, true);
		d.addEventListener("click", shut);
		d.addEventListener("keydown", key, true);
	};
	// the table redrawn or left: the box goes with it
	w.addEventListener("resize", () => d.querySelector(".sx-sysm")?.remove());

	// Add Folders… / Add Files… (Easy's and Advanced's): whatever is picked goes through the games' look, and the
	// songs and videos no game claimed go on to Audio and Video (avRoute), as a drop does
	const addPick = async (folders) => {
		{
		if (zApp.TAURI) {
			try { zApp.addGamePaths(await zApp.invoke("pick_games", { folders })); } catch (err) { zApp.state.games.error = String(err); zApp.render(); }
			return;
		}
		// (the browser's demo: its sample drop, games, songs, an audiobook and a video, sorted as Easy sorts them)
		(() => {zApp.addGamePaths(["/Users/you/Games/SNES", "/Users/you/Games/PlayStation"]);
			zApp.avAdd("music", zApp.DEMO_AV_PICK.music.concat(zApp.DEMO_AV_PICK.menu)); zApp.avAdd("books", zApp.DEMO_AV_PICK.books); zApp.avAdd("videos", zApp.DEMO_AV_PICK.videos.concat(zApp.DEMO_AV_FILE.videos));
			// videos on the card too: a film and a series
			if (!zApp.demo.cardAv.some((x) => x.kind === "videos")) zApp.demo.cardAv.push({ kind: "videos", name: "Blade Runner 2049 (2017).mp4", dir: false, files: 1, bytes: 2.6e9 }, { kind: "videos", name: "Cosmos - A Spacetime Odyssey", dir: true, files: 4, bytes: 1.9e9 }, { kind: "videos", name: "Arrival (2016).mp4", dir: false, files: 1, bytes: 2.1e9 });
			zApp.invoke("find_bios").then((f) => { zApp.state.games.biosFound.push(...f); zApp.render(); });
			// sample settings that make every file smaller, so each row has a Compressed value
			Object.assign(zApp.state.av.cz, { lossy: "ogg-128", books: "ogg-48", video: "fit" });
})();
		setTimeout(() => (() => {for (const k of zApp.AV_KINDS) for (const it of zApp.state.av.items[k]) for (const t of it.tracks) {
				t.decodes = true;
				if (!t.unread) t.kbps = t.kbps || (k === "videos" ? 4200 : t.lossless ? 900 : 256);
			}
			zApp.render()
})(), 1500);
		}
	};
	setInterval(draw, 300);
	// Every drop and every pick, in Easy and Advanced alike, goes through the games' look; the songs and videos in it
	// that no game claimed (scan.av) go to Audio and Video (in Advanced, the videos only; in Easy, songs only from
	// folders with no game in them or above them): videos to Videos; a song in a bgmusic or bgm folder (a system's menu music)
	// to Menu Music; to Audiobooks when it's an .m4b or a folder in its path is named Audiobooks, Audiobook or Books; else to
	// Music. A folder whose songs or videos are all such goes as one album or show; the others one file each. Each
	// only once (a file already routed isn't added again)
	const routed = new Set();
	const avRoute = () => {
		const scan = zApp.state.games.scan;
		if (!scan || !scan.av || !scan.av.length) return;
		const add = { music: new Set(), menu: new Set(), books: new Set(), videos: new Set() };
		// Easy: a song comes in only when no folder it sits in, up to the folder dropped, holds a game itself: a
		// system's folder (roms/nes/theme.mp3) or a game's (psx/Game/bgm/1.ogg) brings none; roms/bgmusic, beside the
		// systems' folders, and a folder of albums do
		const sep = /[\\/]/, roots = (scan.folders || zApp.state.games.paths || []).slice().sort((x, y) => y.length - x.length);
		const dirOf = (f) => f.replace(/[\\/][^\\/]*$/, "");
		const gamed = new Set(scan.games.map((x) => dirOf(x.path)));
		const nearGame = (f) => {
			const r = roots.find((r) => f.startsWith(r) && sep.test(f.charAt(r.length)));
			if (!r) return false;
			// (the folder dropped counts only for the songs right in it: a game loose there says nothing of its folders)
			for (let d = dirOf(f); d.length > r.length; d = dirOf(d)) if (gamed.has(d)) return true;
			return dirOf(f) === r && gamed.has(r);
		};
		for (const a of scan.av) {
			if (routed.has(a.path)) continue;
			routed.add(a.path);
			// (in Advanced, a games folder brings no songs: Audio and Video has its own Add)
			if (!zApp.state.basic && !a.video) continue;
			if (!a.video && nearGame(a.path)) continue;
			// (a system's own menu music: Menu Music. ArkOS's roms/bgmusic, AmberELEC's roms/bgm, the JELOS family's
			// and EmuELEC's roms/BGM)
			const menu = !a.video && /(^|[\\/])(bgmusic|bgm)([\\/])/i.test(a.path);
			const book = /\.m4b$/i.test(a.path) || /(^|[\\/])(audiobooks?|books)([\\/])/i.test(a.path);
			const k = a.video ? "videos" : menu ? "menu" : book ? "books" : "music";
			add[k].add(a.whole ? a.path.replace(/[\\/][^\\/]*$/, "") : a.path);
		}
		for (const [k, ps] of Object.entries(add)) if (ps.size) zApp.avAdd(k, [...ps]);
	};
	setInterval(avRoute, 500);

	// Moving a folder (its key) or one file (its key and its path in the folder) to another part
	const moveTo = (key, to, rel) => {
		w.__mv = { key, to, rel: rel || null };
		((() => {
			const { key, to, rel } = window.__mv, [from, source, name] = key.split("\n"), a = zApp.state.av;
			const i = a.items[from].findIndex((it) => it.source === source && it.name === name);
			if (i < 0) return;
			const fit = (t) => { t.wont = to === "menu" && !["MP3", "OGG"].includes(t.ext) ? "Menu Music plays MP3 and Ogg, not " + t.ext + "." : null; };
			let it;
			if (rel) {
				const src = a.items[from][i], j = src.tracks.findIndex((t) => t.rel === rel);
				if (j < 0) return;
				const [t] = src.tracks.splice(j, 1);
				if (!src.tracks.length) a.items[from].splice(i, 1);
				it = { ...src, name: src.name + " · " + rel.replace(/\.[^.]+$/, ""), tracks: [t] };
			} else it = a.items[from].splice(i, 1)[0];
			for (const t of it.tracks) fit(t);
			a.items[to].push(it);
			if (!a.paths[to].includes(source)) a.paths[to].push(source);
			zApp.render();
		})());
	};

	// ---- Album art: which albums and books carry a picture, and the lookups for the rest
	// (MusicBrainz, then the Cover Art Archive's front cover at 500 px, as MP4's Album Art; a book's cover from Open Library)
	// (the demo's; the app's are filled from the files' tags and the lookups below)
	const TAGGED = new Set(DEMO ? ["Carpenter Brut - Trilogy", "Coldplay - A Rush of Blood to the Head", "Beck - Morning Phase"] : []);
	const FOUND = !DEMO ? {} : { "Massive Attack - Mezzanine": "Cover Art Archive", "Air - Moon Safari": "Cover Art Archive", "Andy Weir - The Martian": "Open Library", "Portishead - Third": "Cover Art Archive", "Natalie Merchant - The House Carpenter's Daughter": "Cover Art Archive", "Gunship - Gunship (2015)": "Cover Art Archive", "Peter And The Wolf": "Open Library" };
	// albums and books with more than one release or edition, each with its own cover: the user picks
	const RELEASES = !DEMO ? {} : {
		"Portishead - Third": [
			{ t: "Third", y: 2008, what: "CD · Island · 11 tracks", src: "Cover Art Archive", hue: 0 },
			{ t: "Third", y: 2008, what: "Vinyl box set · Island · 11 tracks", src: "Cover Art Archive", hue: 1 },
			{ t: "Third", y: 2008, what: "CD · Mercury (US) · 11 tracks", src: "Cover Art Archive", hue: 2 },
			{ t: "Third", y: 2008, what: "CD · Universal (Japan) · 12 tracks", src: "Cover Art Archive", hue: 3 },
			{ t: "Third", y: 2008, what: "Digital · Island · 11 tracks", src: "Cover Art Archive", hue: 4 }],
		"Radiohead - OK Computer": [
			{ t: "OK Computer", y: 1997, what: "CD · Parlophone · 12 tracks", src: "Cover Art Archive", hue: 0 },
			{ t: "OKNOTOK 1997 2017", y: 2017, what: "2 CD · XL · 23 tracks", src: "Cover Art Archive", hue: 1 }],
		"Daft Punk - Random Access Memories": [
			{ t: "Random Access Memories", y: 2013, what: "CD · Columbia · 13 tracks", src: "Cover Art Archive", hue: 0 },
			{ t: "Random Access Memories", y: 2013, what: "2 × Vinyl · Columbia · 13 tracks", src: "Cover Art Archive", hue: 1 },
			{ t: "Random Access Memories (10th Anniversary)", y: 2023, what: "2 CD · Columbia · 22 tracks", src: "Cover Art Archive", hue: 2 }],
		"Frank Herbert - Dune": [
			{ t: "Dune", y: 2007, what: "Audiobook · narrated by Scott Brick and others", src: "Open Library", hue: 0 },
			{ t: "Dune", y: 1993, what: "Audiobook · abridged · narrated by Frank Herbert", src: "Open Library", hue: 1 },
			{ t: "Dune", y: 2020, what: "Audiobook · read by Simon Vance", src: "Open Library", hue: 2 },
			{ t: "Dune (60th Anniversary)", y: 2025, what: "Audiobook · full cast", src: "Open Library", hue: 3 }],
		"Peter And The Wolf": [
			{ t: "Peter and the Wolf", y: 1994, what: "Audiobook · narrated by Sting", src: "Open Library", hue: 0 },
			{ t: "Peter and the Wolf", y: 2004, what: "Audiobook · anniversary edition", src: "Open Library", hue: 1 }],
	};
	const art = { on: true, copy: true, how: "missing", got: new Map(), miss: new Set(), ask: new Set(), run: null, redo: new Set(), pick: new Map() };
	// ---- the app's lookups: pictures downloaded to the installer's cache and shown as data: URLs (its pages
	// take no others); each drawn first as its stand-in, swapped in where that shows once it's here
	const pics = new Map(), picPath = new Map(), picWait = new Set();
	const picFor = (url, cmd, ph) => {
		if (DEMO || !url) return ph;
		if (pics.has(url)) return pics.get(url);
		if (!picWait.has(url)) {
			picWait.add(url);
			(async () => {
				let u = ph;
				try {
					const path = await zApp.invoke(cmd, cmd === "tmdb_poster" ? { url, dest: null } : { url });
					picPath.set(url, path);
					u = await zApp.bytesUrl("lookup_picture", { path }, /\.png$/i.test(path) ? "image/png" : "image/jpeg");
				} catch (_) { /* its stand-in stays */ }
				pics.set(url, u); picWait.delete(url);
				for (const im of d.querySelectorAll("img")) if (im.getAttribute("src") === ph) im.src = u;
			})();
		}
		return ph;
	};
	// the release taken for an album: the one chosen, or its only one
	const relOf = (name) => art.pick.get(name) || (RELEASES[name] || [])[0] || null;
	const relPic = (name, m, ph) => m && m.url ? picFor(m.url, "album_art_get", ph) : ph;
	// an album or book looked up (MusicBrainz and the Cover Art Archive; Open Library): its releases, each with its cover
	const artFind = async (a) => {
		const [ar, al] = split(a.name);
		const list = await zApp.invoke("album_art_find", { kind: a.k === "books" ? "book" : "album", artist: ar === "Various Artists" ? "" : ar, albumOrTitle: al, tracks: a.n || null });
		RELEASES[a.name] = list.map((r, i) => ({ t: r.title, y: r.year || "", what: r.what, src: r.source, hue: i, url: r.image_url }));
		if (RELEASES[a.name].length === 1) FOUND[a.name] = RELEASES[a.name][0].src; else delete FOUND[a.name];
		// (the first, taken where there's one or in Easy: its picture fetched now, for the copy)
		if (RELEASES[a.name][0]) picFor(RELEASES[a.name][0].url, "album_art_get", "about:blank#" + RELEASES[a.name][0].url);
	};
	// one album's art looked up from its info: one release is taken, more are asked, none says so
	const artFindOne = async (what) => {
		if (!DEMO) {
			art.run = { at: 0, all: 1, now: what.name }; showInfo(infoAt);
			try { await artFind({ k: what.k, name: what.name, n: (what.all || what.tracks).length }); } catch (err) { art.run = null; toast(String(err)); return showInfo(infoAt); }
			art.run = null;
		}
		const ms = RELEASES[what.name] || [];
		if (ms.length > 1 && !isEasy()) { art.ask.add(what.name); art.miss.delete(what.name); toast("More than one release found: choose one"); }
		else if (ms.length || FOUND[what.name]) { art.got.set(what.name, (ms[0] || {}).src || FOUND[what.name]); art.miss.delete(what.name); toast("Cover found on " + art.got.get(what.name)); }
		else { art.miss.add(what.name); toast("No cover found online"); }
		showInfo(infoAt);
	};
	w.__mkArt = art;
	const albums = () => {
		const out = [];
		for (const k of ["music", "books"]) for (const it of (zApp.avItems((k)))) out.push({ k, name: it.name, n: it.tracks.length });
		return out;
	};
	const artOfAlbum = (name) => art.got.has(name) ? "dl" : art.ask.has(name) ? "choose" : TAGGED.has(name) && !(art.how === "all" && art.got.has(name)) ? "tags" : art.miss.has(name) ? "notfound" : "none";
	const wanted = () => albums().filter((a) => art.redo.has(a.name) || artOfAlbum(a.name) === "none");
	const artRun = () => {
		if (art.run) return;
		const todo = wanted();
		if (!todo.length) return;
		const run = art.run = { at: 0, all: todo.length, now: todo[0].name };
		const step = () => {
			if (art.run !== run) return;
			const a = todo[art.run.at];
			art.run.now = a.name;
			const look = DEMO ? new Promise((ok) => setTimeout(ok, 1000)) : artFind(a).catch((err) => { art.err = String(err); });
			look.then(() => {
				if (art.run !== run) return;
				art.redo.delete(a.name);
				// a cover found replaces what was there; none found keeps it
				// (Easy takes the first release; Advanced asks)
				if (RELEASES[a.name] && RELEASES[a.name].length > 1 && isEasy()) { art.got.set(a.name, RELEASES[a.name][0].src); art.pick.set(a.name, RELEASES[a.name][0]); art.miss.delete(a.name); }
				else if (RELEASES[a.name] && RELEASES[a.name].length > 1) { art.ask.add(a.name); art.miss.delete(a.name); }
				else if (FOUND[a.name]) { art.got.set(a.name, FOUND[a.name]); art.miss.delete(a.name); } else if (!art.got.has(a.name) && !TAGGED.has(a.name)) art.miss.add(a.name);
				art.run.at++;
				if (art.run.at >= todo.length) { art.run = null; if (art.err) { toast(art.err); art.err = null; } return; }
				step();
			});
		};
		step();
	};
	const artStop = () => { art.run = null; };
	// downloads start only from Download Missing
	const isEasy = () => { const b = d.querySelector('#add-mode [data-mode="basic"]'); return !!b && b.getAttribute("aria-pressed") === "true"; };
	// (nothing downloads by itself: only Download Missing starts a download)

	// the pane: Audio and Video's, a section like Box art's "Scrape and add new media"
	const artPane = () => {
		const pop = d.getElementById("pop-media");
		if (!pop) return;
		// the tab: Box art becomes Media (games' details, box art and videos, and album art)
		const tab = d.getElementById("src-media");
		if (tab) for (const n of tab.childNodes) if (n.nodeType === 3 && /Box art/.test(n.textContent)) n.textContent = "Media ";
		let sec = pop.querySelector(".mk-artpane");
		if (!sec) {
			sec = d.createElement("section");
			sec.className = "dl-pane mk-artpane";
			pop.append(sec);
			sec.addEventListener("click", (e) => {
				const b = e.target.closest("button, input"); if (!b) return;
				if (b.id === "mk-art-on") { art.on = b.checked; if (!art.on) artStop(); }
				else if (b.dataset.how) { art.how = b.dataset.how; if (art.how === "missing") { /* nothing undone */ } }
				else if (b.id === "mk-art-go") { if (art.how === "all") art.redo = new Set(albums().map((a) => a.name)); artRun(); }
				else if (b.id === "mk-art-stop") { artStop(); art.redo.clear(); }
				sec.dataset.key = "";
				artPaneDraw();
			});
		}
		artPaneDraw();
	};
	const artPaneDraw = () => {
		const sec = d.querySelector("#pop-media .mk-artpane"); if (!sec) return;
		const al = albums(), r = art.run;
		const tagged = al.filter((a) => artOfAlbum(a.name) === "tags").length, dl = al.filter((a) => art.got.has(a.name)).length, nf = al.filter((a) => art.miss.has(a.name));
		const need = wanted().length;
		const key = JSON.stringify([al.length, tagged, dl, nf.length, need, r && r.at, r && r.now, art.on, art.how]);
		if (sec.dataset.key === key) return;
		sec.dataset.key = key;
		const why = !al.length ? "Add music or audiobooks first."
			: r ? `Looking up ${r.at + 1} of ${r.all}: ${esc(r.now)}…`
			: art.how === "all" ? `Replace: art for all ${al.length} downloaded again. Where none is found, the art there stays.`
			: need ? `${need} ${need === 1 ? "album has" : "albums have"} no art yet.`
			: nf.length ? `Not found: ${nf.map((a) => esc(a.name)).join(", ")}. On the handheld, an album with no art gets a made-up cover.` : "Every album has art.";
		sec.innerHTML = `<h2 class="mh">Album art</h2>
			<p class="dl-scope"><b>${al.length} ${al.length === 1 ? "album or book" : "albums and books"}</b> on the list: ${tagged} with art in their files, ${dl} downloaded${nf.length ? ", " + nf.length + " not found" : ""}.</p>
			<label class="dl-row"><input type="checkbox" id="mk-art-on"${art.on ? " checked" : ""}> Download missing album art</label>
			<div class="dl-row dl-keep"><span>Existing art</span> <span class="seg" role="group" aria-label="Existing art"><button type="button" data-how="missing" aria-pressed="${art.how === "missing"}" data-tip="Download only for albums with no art. Art in the files is kept.">Keep</button><button type="button" data-how="all" aria-pressed="${art.how === "all"}" data-tip="Download for every album, art in the files too.">Replace</button></span></div>
			<div class="dl-src"><div class="src-h">Download from</div><div class="src-o">MusicBrainz and the Cover Art Archive <span class="ii" data-tip="Albums: looked up by artist, album and number of songs, as the handheld's Album Art does. No account needed. One lookup a second.">ⓘ</span></div><div class="src-o">Open Library <span class="ii" data-tip="Audiobooks: looked up by title and author. No account needed.">ⓘ</span></div></div>
			${r ? `<span class="games-wait-bar mk-artbar"><i></i></span>` : ""}
			<div class="dl-go"><span class="s-said" role="status"></span>${r ? '<button type="button" id="mk-art-stop">Stop</button>' : ""}<button type="button" class="go" id="mk-art-go"${r || !art.on || (!need && art.how === "missing") || !al.length ? " disabled" : ""}>Download Album Art</button></div>
			<p class="dl-why">${why}</p>`;
		// (its width set here, not in the HTML: the app's security policy drops style attributes written as HTML)
		const bar = sec.querySelector(".mk-artbar i"); if (bar) bar.style.width = Math.round(r.at / r.all * 100) + "%";
	};
	setInterval(artPane, 300);

	// ---- Video posters and details from TMDB, as a kind of media: the films and shows on the list (Computer)
	const pst = { on: true, copy: true, ask: [] };
	const vidWhats = () => {
		const l = ((zApp.state.av.items.videos || []).map((it) => ({ key: zApp.avItemKey("videos", it), name: it.name, rels: it.tracks.map((t) => [t.rel, t.ext]) }))) || [];
		return l.map((x) => { const all = x.rels.map(([n, ext]) => ({ name: n, ext })); return { onCard: false, k: "videos", name: x.name, itemKey: x.key, all, tracks: all }; });
	};
	// one match, or one of the year in the name: taken; more than one: left for the user to pick in its info
	const relPick = (name, after, host) => {
		const ms = RELEASES[name] || [], [ar, al] = split(name);
		const box = d.createElement("div"); box.className = "mk-lk" + (host ? " mk-lk-page" : "");
		box.innerHTML = `<div class="mk-lk-box"><div class="mk-lk-top"><b>Album art for “${esc(name)}”</b>${host ? lkNav() : ""}<button type="button" class="s-nav mk-lk-x" title="Close (Esc)">×</button></div>
			<p class="mk-lk-sub">Multiple releases found. Choose a cover.</p>
			<input class="mk-tin mk-lk-q" value="${esc(name)}" spellcheck="false" disabled><div class="mk-lk-list"></div>
			<p class="mk-lk-credit">${esc((ms[0] || {}).src === "Open Library" ? "Source: Open Library" : "Source: MusicBrainz and Cover Art Archive")}</p></div>`;
		if (!host) lkPrevH = null;
		(host || sh).append(box);
		const bx = box.querySelector(".mk-lk-box");
		const list = (all, first) => {
			const from = first ? null : bx.getBoundingClientRect().height;
			box.querySelector(".mk-lk-list").innerHTML = ms.slice(0, all ? ms.length : LK_MAX).map((m, i) => `<button type="button" class="mk-lk-m" data-i="${i}"><img class="mk-sqimg" src="${relPic(name, m, artOf(al + " ".repeat(m.hue), ar))}" alt=""><span><b>${esc(m.t)}</b> <i>${m.y} · ${esc(m.what)}</i><small>${esc(m.src)}</small></span></button>`).join("") + (all ? "" : lkMore(ms.length));
			for (const b of box.querySelectorAll(".mk-lk-m")) b.onclick = () => { const m = ms[+b.dataset.i]; art.ask.delete(name); art.got.set(name, m.src); art.pick.set(name, m); picFor(m.url, "album_art_get", "about:blank#" + m.url); toast("Cover added: " + (name.split(" - ").slice(1).join(" - ") || name)); done(true); };
			const mo = box.querySelector(".mk-lk-more"); if (mo) mo.onclick = () => list(true);
			if (!first) lkFit(bx, from);
		};
		list(false, true); lkFit(bx, lkPrevH);
		const done = (picked) => { box.remove(); d.removeEventListener("keydown", key, true); if (after) after(picked); else lkPrevH = null; };
		const key = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); done("stop"); } };
		d.addEventListener("keydown", key, true);
		box.querySelector(".mk-lk-x").onclick = () => done("stop");
		box.addEventListener("click", (e) => { if (e.target === box) done("stop"); });
		const pv = box.querySelector(".mk-lk-prev"), nx = box.querySelector(".mk-lk-next");
		if (pv) pv.onclick = () => done("prev");
		if (nx) nx.onclick = () => done(false);
		box.querySelector(".mk-lk-m").focus();
	};
	// everything waiting for a pick: albums with more than one release, then videos with more than one match
	const choices = () => [...[...art.ask].map((n) => ({ album: n, label: n })), ...pst.ask.map((n) => ({ video: n, label: n }))];
	const pickAll = (only, host) => {
		if (d.querySelector(".mk-lk")) return;
		const list = choices().filter((c) => !only || (only === "album" ? c.album : c.video)); lkPrevH = null;
		const vids = vidWhats();
		let n = -1;
		const show = () => {
			const c = list[n];
			lkRun = { i: n, n: list.length };
			if (c.album) relPick(c.album, step, host || d.body);
			else { const g = vids.find((x) => qOf(x) === c.video); if (g) lookup(g, step, host || d.body); else step(false); }
		};
		// picked or › : the next; ‹ : the one before; × Esc or a click outside: the end
		const step = (how) => {
			if (how === "stop") { lkRun = null; lkPrevH = null; return; }
			{ const c = list[n]; if (c && c.video) { const g = vids.find((x) => qOf(x) === c.video); if (g && pickedOf(g)) pst.ask = pst.ask.filter((x) => x !== c.video); } }
			n += how === "prev" ? -1 : 1;
			if (n < 0) n = 0;
			if (n >= list.length) { lkRun = null; lkPrevH = null; if (!choices().length) setTimeout(() => toast("All covers chosen"), 0); return; }
			show();
		};
		step(false);
	};
	const pstPick = () => {
		const names = pst.ask.slice(), todo = vidWhats().filter((g) => names.includes(qOf(g)));
		let n = 0;
		const next = (picked) => {
			if (picked !== undefined) { const g = todo[n - 1]; if (picked) pst.ask = pst.ask.filter((x) => x !== qOf(g)); }
			const g = todo[n++];
			if (g) lookup(g, next, d.body);
			else if (!pst.ask.length) toast("All videos have posters");
		};
		next();
	};
	const matchesOf = (g) => { const key = Object.keys(TMDB).find((x) => x.toLowerCase() === qOf(g).toLowerCase()); return key ? TMDB[key] : []; };
	// one match, the one of the year in the name, or in Easy the first
	const oneMatch = (g) => { const ms = matchesOf(g), yr = (g.name.match(/\((\d{4})\)/) || [])[1]; return ms.length === 1 ? ms[0] : (yr && ms.find((m) => String(m.y) === yr)) || (isEasy() && ms[0]) || null; };
	const pstRun = async (quiet) => {
		if (pst.run) return;
		pst.run = true; pst.ask = []; let took = 0, bad = null;
		for (const g of vidWhats()) {
			if (pickedOf(g) && art.how !== "all") continue;
			if (!bad) try { await tmdbFind(qOf(g), yearOf(g)); } catch (err) { bad = String(err); }
			const ms = matchesOf(g), one = oneMatch(g);
			if (one) { try { await applyNow(g, one); took++; } catch (err) { bad = bad || String(err); } } else if (ms.length) pst.ask.push(qOf(g));
		}
		pst.run = false;
		if (bad) toast(bad);
		if (!quiet) toast(took + (took === 1 ? " poster" : " posters") + " downloaded" + (pst.ask.length ? ". " + pst.ask.length + " need a choice." : ""));
	};

	// a download goes on with the pane closed: the Media tab shows how far, and a toast says when it's done
	let dlWas = false, dlCount = { all: 0 };
	let pickAfter = false;
	const dlStart = () => { dlWas = true; pickAfter = true; };
	const tabDl = () => {
		const t = d.getElementById("src-media"); if (!t) return;
		const ga = (({ run: zApp.state.games.art.running, said: zApp.state.games.art.said || '' })), r = art.run;
		const busy = !!(ga.run || r);
		let el = t.querySelector(".mk-tabdl");
		if (busy && false) {
			const m = (ga.said.match(/(\d+) of (\d+)/) || []);
			const txt = r ? `Album art ${r.at + 1} of ${r.all}` : m[1] ? `Box art ${m[1]} of ${m[2]}` : "Downloading…";
			if (!el) { el = d.createElement("span"); el.className = "mk-tabdl"; t.append(el); }
			if (el.textContent !== "↓ " + txt) el.textContent = "↓ " + txt;
			t.dataset.tip = "Downloading " + txt + ". Click to view or stop.";
		} else if (el) {
			el.remove(); t.dataset.tip = "Box art, videos and game details";
			if (dlWas && !busy) dlDone();
		} else if (dlWas && !busy) dlDone();
	};
	// done: what has more than one match is asked next, one after another
	const dlDone = () => {
		dlWas = false;
		const cs = pickAfter ? choices() : []; pickAfter = false;
		if (cs.length) toast("Downloads complete. " + cs.length + (cs.length === 1 ? " item needs" : " items need") + " a choice in Artwork.");
		else toast("Downloads complete");
	};
	setInterval(tabDl, 250);

	// Easy: no download by itself
	// (posters too: only Download Missing)

	// a tab's mark, clicked: opens what fixes it. On the page where the page can (a filter, the BIOS pane, the match
	// picker); the Problem fixer where it can't (to be designed: one problem at a time, with what fixes each)
	const listShow = (av, chipKey) => {
		zApp.popClose();
		const kinds = [...d.querySelectorAll("#list-kind button")]; if (kinds[av ? 1 : 0]) kinds[av ? 1 : 0].click();
		const v = d.querySelector('[data-view="add"]'); if (v && zApp.state.games.view !== "add") v.click();
		setTimeout(() => { const key = lkey(); chip[key] = new Set([chipKey]); applyChoice(key); }, 350);
	};
	// ---- the Problem fixer: a window over the page, one step per kind of problem (SD card's first), each with what's
	// wrong, the files, and its fix; Fix all, or one at a time; Fix · Skip · ‹ Back; a summary at the end. SD card
	// fixes are staged for Review; the computer's change only the copy that goes to the SD card. (Sample problems.)
	const PX_NAMES = ["Tetris (Japan) (Rev 1)?.gb", "Pokémon: Red <Hack>.gb", "Mega Man X | Saved.sfc", "F-Zero \"Final\".sfc", "Doom*.zip", "Street Fighter II: Turbo.sfc", "Kirby's Dream Land / Beta.gb", "Contra?.nes", "Metroid: Zero Mission.gba", "Final Fight <Fixed>.sfc", "Earthbound: Uncut.sfc", "Zelda | Oracle of Ages.gbc", "Chrono \"Trigger\".sfc", "Mother 3: Translated.gba"];
	const pxSafe = (n) => n.replace(/[?*"<>|]/g, "").replace(/[:/]/g, " -").replace(/\s+/g, " ").replace(/ \./, ".").trim();
	const PX = () => [
		{ where: "SD card", what: "A disc sheet lists a file that is not there", unit: ["game", "games"],
			items: [{ name: "Final Fantasy VII (USA).cue", note: "Lists “Final Fantasy VII (USA) (Disc 2).bin”, which is not in the game's folder." }],
			fixes: [["Choose the file…", "Missing file chosen"], ["Replace the game…", "Game replaced"]] },
		{ where: "SD card", what: "Discs of one game with no .m3u", unit: ["game", "games"],
			note: "Each game's discs move into a hidden folder, and the .m3u shows as one game.",
			items: [{ name: "Final Fantasy IX (USA)", note: "4 discs" }, { name: "Metal Gear Solid (USA)", note: "2 discs" }, { name: "Parasite Eve (USA)", note: "2 discs" }],
			m3u: [["Final Fantasy IX (USA)", 4], ["Metal Gear Solid (USA)", 2], ["Parasite Eve (USA)", 2]].map(([nm, k]) => ({ name: nm, ext: ".chd", card: true, order: Array.from({ length: k }, (_, j) => nm + " (Disc " + (j + 1) + ").chd") })),
			fixes: [["Choose discs…", ".m3u made", "m3u"]] },
		{ where: "SD card", what: "An .m3u lists a file outside its folder", unit: ["file", "files"],
			items: [{ name: "Resident Evil 2 (USA).m3u", note: "Line 2: ../RE2 Disc 2.chd" }],
			fixes: [["Edit the .m3u…", ".m3u edited"], ["Make it again", ".m3u made again"]] },
		{ where: "This computer", what: "A disc is missing", unit: ["disc", "discs"],
			note: "Disc 2 of 3 not found.",
			items: [{ name: "Lunar - The Silver Star Story (USA) (Disc 1).cue", note: "/Users/you/Games/PS1" }, { name: "Lunar - The Silver Star Story (USA) (Disc 3).cue", note: "/Users/you/Games/PS1" }],
			m3u: [{ name: "Lunar - The Silver Star Story (USA)", ext: ".cue", order: ["Lunar - The Silver Star Story (USA) (Disc 1).cue", "\u00012", "Lunar - The Silver Star Story (USA) (Disc 3).cue"] }],
			fixes: [["Choose Disc 2…", "Disc 2 chosen", "m3u"], ["Copy as separate games", "Copied as separate games"]] },
		{ where: "This computer", what: "Discs that may go together", unit: ["disc", "discs"],
			note: "Names do not match. Grouped, they show as one game: Final Fantasy VII (USA).",
			items: [{ name: "Final Fantasy VII (USA) (Disc 1).chd", note: "/Users/you/Games/PS1" }, { name: "FF7 (Disc 2).chd", note: "/Users/you/Downloads" }, { name: "FF7 (Disc 3).chd", note: "/Users/you/Downloads" }],
			m3u: [{ name: "Final Fantasy VII (USA)", ext: ".chd", order: ["Final Fantasy VII (USA) (Disc 1).chd", "FF7 (Disc 2).chd", "FF7 (Disc 3).chd"] }],
			fixes: [["Choose discs…", "Grouped as one game", "m3u"], ["Keep separate", "Kept separate"]] },
		{ where: "This computer", what: "No system found for these files", unit: ["file", "files"], pick: true,
			items: [{ name: "puzzle-final.bin", note: "/Users/you/Downloads" }, { name: "demo.rom", note: "/Users/you/Games/Misc" }],
			fixes: [["Use these systems", "Systems chosen"]] },
		{ where: "This computer", what: "Names the SD card cannot use", unit: ["file", "files"], rename: true,
			note: "Only the copy on the SD card gets the new name.",
			items: PX_NAMES.map((n) => ({ name: n, note: "→ " + pxSafe(n) })),
			all: "Rename all 14", one: "Rename", done: "Renamed" },
		{ where: "This computer", what: "Songs the handheld cannot play", unit: ["song", "songs"],
			note: "WMA and APE files. Only the copies on the SD card are converted.",
			items: Array.from({ length: 40 }, (_, i) => ({ name: String(i + 1).padStart(2, "0") + (i % 3 ? " Track " + (i + 1) + ".wma" : " Interlude " + (i + 1) + ".ape"), note: i < 22 ? "Albums/Live at the Roxy" : "Albums/Field Recordings", fail: i === 16 || i === 32 ? "Damaged: cannot be read" : "" })),
			all: "Convert all 40 to MP3", one: "Convert to MP3", done: "Converted to MP3" },
		{ where: "This computer", what: "A zip with no game in it", unit: ["file", "files"],
			items: [{ name: "Docs.zip", note: "/Users/you/Games/SNES", fail: "No game in it" }],
			none: "Nothing to fix: it has no game in it, so it is not copied." },
		{ where: "This computer", what: "Two copies of the same game", unit: ["game", "games"], dup: true,
			items: [{ name: "Chrono Trigger (USA).sfc", note: "4.0 MB · /Users/you/Games/SNES" }, { name: "Chrono Trigger (USA) [!].sfc", note: "4.0 MB · /Users/you/Downloads" }],
			fixes: [["Keep the selected copy", "One copy kept"]] },
		{ where: "BIOS", what: "BIOS files missing", unit: ["file", "files"],
			items: [{ name: "PlayStation · scph5501.bin", note: "PlayStation games will not start without it." }],
			fixes: [["Open the BIOS tab", "BIOS tab opened", "bios"]] },
	].sort((x, y) => ["SD card", "This computer", "BIOS"].indexOf(x.where) - ["SD card", "This computer", "BIOS"].indexOf(y.where));
	// The real problems, each kind a step, the SD card's first, with only the fixes the app can make: a sheet's
	// missing file chosen (added at Save to Card), one copy of a duplicate kept, the BIOS tab opened; songs that convert
	// are said to (the copy converts them); what can't be added or played says why
	const PXreal = () => {
		const out = [], nm = (p) => String(p || "").split(/[\\/]/).pop(), dir = (p) => String(p || "").replace(/[\\/][^\\/]*$/, "");
		const miss = ((zApp.state.games.cardGames || []).filter(zApp.hasProb));
		if (miss.length) out.push({ where: "SD card", what: miss.length > 1 ? "Games on your SD card are missing files" : "A game on your SD card is missing files",
			unit: ["game", "games"], games: miss, items: miss.map((x) => ({ name: x.file, note: zApp.probText(x) })),
			fixes: [[miss.reduce((n, x) => n + x.missing.length, 0) > 1 ? "Choose the files…" : "Choose the file…", miss.length > 1 ? "Missing files chosen" : "Missing file chosen", "missing"]] });
		// the card's .m3u problems (cardprob.rs), each once: the same one is on every disc's row
		const probs = new Map();
		// (ScummVM games are their folders, copied whole: never checked for problems)
		for (const x of (zApp.state.games.cardGames || [])) if (x.tag !== "SCUMMVM") for (const p of x.problems || []) { const k = p.kind + "\n" + p.folder + "\n" + (p.file || p.game) + "\n" + (p.discs || []).join("\n"); if (!probs.has(k)) probs.set(k, p); }
		const pk = (kind) => [...probs.values()].filter((p) => p.kind === kind);
		if (pk("no_m3u").length) out.push({ where: "SD card", what: "A game with several discs needs an .m3u file", unit: ["game", "games"], m3uMake: pk("no_m3u"),
			note: "An .m3u file combines the discs into one game on the handheld.",
			items: pk("no_m3u").map((p) => ({ name: p.game, note: p.discs.length + " discs · " + p.discs.map(nm).join(", ") })), fixes: [["Make " + (pk("no_m3u").length === 1 ? "the .m3u" : "each .m3u"), "Made at " + SAVE, "m3umake"]] });
		if (pk("disc_missing").length) out.push({ where: "SD card", what: "A game is missing a disc", unit: ["game", "games"],
			items: pk("disc_missing").map((p) => ({ name: nm(p.file), note: (p.missing.length === 1 ? "Disc " : "Discs ") + p.missing.join(", ") + " of " + p.discs.length + " missing" })),
			none: "Add the missing disc in Add Files, or delete the game and copy all of its discs again." });
		if (pk("m3u_outside").length) out.push({ where: "SD card", what: "A game's discs are in the wrong folder", unit: ["game", "games"],
			items: pk("m3u_outside").map((p) => ({ name: nm(p.file), note: p.lines.join(" · ") })), none: "The handheld cannot open them there. Delete the game and copy it again." });
		if (pk("empty_m3u").length) out.push({ where: "SD card", what: "An .m3u file is empty", unit: ["file", "files"],
			items: pk("empty_m3u").map((p) => ({ name: nm(p.file), note: p.folder })), none: "An .m3u file should list the discs of a game. Delete the empty file from the SD card list." });
		const scan = zApp.state.games.scan, dups = zApp.duplicates();
		if (scan && dups.size) {
			const groups = new Map();
			for (const g of scan.games) if (dups.has(g.id)) { const k = g.tag + "\n" + g.name; if (!groups.has(k)) groups.set(k, []); groups.get(k).push(g); }
			for (const gs of groups.values()) out.push({ where: "This computer", what: "Two copies of the same game", unit: ["game", "games"], dup: true, ids: gs.map((g) => g.id),
				items: gs.map((g) => ({ name: nm(g.path), note: size(g.bytes || 0) + " · " + dir(g.path) })), fixes: [["Keep the selected copy", "One copy kept", "dup"]] });
		}
		const conv = [], cant = [];
		for (const k of zApp.AV_KINDS) for (const it of zApp.avItems(k)) for (const t of it.tracks) if (t.wont && zApp.avOn(k, it, t)) (t.converts ? conv : cant).push({ name: nm(t.rel || t.path), note: it.name });
		if (conv.length) out.push({ where: "This computer", what: "Some songs cannot be played on the handheld", unit: ["song", "songs"], note: "The copies on the SD card are converted. The originals are not changed.",
			items: conv, fixes: [["Convert " + (conv.length === 1 ? "it" : "all " + conv.length) + " to MP3", "Converted to MP3 when copied"]] });
		if (cant.length) out.push({ where: "This computer", what: "Some files cannot be played on the handheld", unit: ["file", "files"], items: cant,
			none: "These files cannot be converted. Deselect them, or move them to another type in Audio and Video." });
		const ca = zApp.cantAdd();
		const noShelf = ca.filter((x) => x.noShelf), other = ca.filter((x) => !x.noShelf);
		if (noShelf.length) out.push({ where: "This computer", what: "The system for these files is unknown", unit: ["file", "files"], items: noShelf.map((x) => ({ name: nm(x.path), note: dir(x.path) })),
			none: "Put each file in a folder named after its system, such as SNES or PlayStation, then add that folder." });
		if (other.length) out.push({ where: "This computer", what: "Some files cannot be added", unit: ["file", "files"], items: other.map((x) => ({ name: nm(x.path), note: x.why })),
			none: "These files will not be copied. The reason is shown under each one." });
		const bm = biosMissing();
		if (bm.length) out.push({ where: "BIOS", what: bm.length === 1 ? "A BIOS file is missing" : "BIOS files are missing", unit: ["file", "files"], items: bm.map(([b, n]) => ({ name: SN(b.tag) + " · " + b.names[0], note: n + (n === 1 ? " game will not" : " games will not") + " start without it." })),
			fixes: [["Add BIOS Files…", "BIOS files added", "addbios"]] });
		return out;
	};
	w.__mkPXreal = PXreal;
	const SYSTEMS = ["Game Boy", "Game Boy Color", "Game Boy Advance", "NES", "SNES", "Sega Genesis", "PlayStation"];
	const pxCount = (st) => st.sum ? st.sum : st.items.length + " " + (st.items.length === 1 ? st.unit[0] : st.unit[1]);
	// Zyper patches the problem: he waits beside "Fix problems" with the first aid kit (white cross on green, ISO 7010's
	// first aid sign); on Fix he runs out over the window to the problem's row, puts a bandage on it, the bandage turns
	// into a ✓, and he runs back. Fix all: the first few rows one after another, then he sweeps the rest. Skip: a head
	// tilt. Done: his proud pose. Drawn the newer way (scene-canvas.js's): his own small canvas, painted only when his
	// frame changes, moved by position alone (no layout), stepped on the pixel grid at 12 frames a second, and nothing
	// running while he stands still. None of it moves with reduced motion: the ✓ just shows.
	const ZS = 1.5, ZFPS = 12, ZW = 48, ZH = 42, ZOX = 8, ZCW = 64;
	// his mouth is his pointer: where it is in his frames (facing right, in his canvas, ZOX in), what he carries there
	const ZMOUTH = [ZOX + 44, 22];
	const ZIMG = {};
	const zImg = (name) => { if (!ZIMG[name]) { const im = new w.Image(); im.src = "zyper/" + name + ".svg"; ZIMG[name] = im; } return ZIMG[name]; };
	for (const [n, k] of [["run", 8], ["walk", 12], ["sniff", 12], ["yawn", 6], ["wag", 6], ["pose-tilt", 6], ["pose-proud", 6], ["look", 6], ["pose-nod", 9], ["fly", 6], ["pose-takeoff", 4], ["pose-skid", 4], ["bow", 6], ["tired", 6], ["sleep", 6], ["shake", 6], ["pose-hop", 6]]) for (let f = 0; f < k; f++) zImg(n + "-" + f);
	zImg("scene-check"); zImg("scene-puff-1"); zImg("scene-puff-2");
	const px = (c, col, list) => { c.fillStyle = col; for (const [x, y, ww, hh] of list) c.fillRect(x, y, ww || 1, hh || 1); };
	// the kit, 16×14, lid shut or lifted
	const drawKit = (c, open) => {
		c.clearRect(0, 0, 16, 16);
		const y = 2, ly = open ? 0 : 2, lx = open ? -1 : 0;
		px(c, "#2b2d2c", [[lx + 5, ly, 6], [lx + 5, ly + 1], [lx + 10, ly + 1], [lx, ly + 2, 16], [lx, ly + 3], [lx + 15, ly + 3]]); px(c, "#d8dcd8", [[lx + 1, ly + 3, 14]]);
		px(c, "#2b2d2c", [[0, y + 2, 1, 9], [15, y + 2, 1, 9], [0, y + 11, 16]]); px(c, "#eef0ee", [[1, y + 2, 14, 9]]); px(c, "#c9cec9", [[1, y + 10, 14]]);
		px(c, "#1e8a4c", [[4, y + 3, 8, 7]]); px(c, "#ffffff", [[7, y + 4, 2, 5], [5, y + 6, 6, 1]]);
	};
	// a bandage, 16×6: rounded ends, the pad in the middle with its little holes, outlined so it reads on any row
	const drawBand = (c) => {
		px(c, "#6b4a32", [[2, 0, 12], [2, 5, 12], [0, 2, 1, 2], [1, 1], [1, 4], [14, 1], [14, 4], [15, 2, 1, 2]]);
		px(c, "#f0cfa4", [[2, 1, 12, 4], [1, 2, 1, 2], [14, 2, 1, 2]]);
		px(c, "#d9a873", [[6, 1, 4, 4]]); px(c, "#b8834f", [[7, 2], [9, 2], [6, 3], [8, 3]]); px(c, "#fbe6c9", [[3, 1, 2, 1]]);
	};
	const canvasOf = (wArt, hArt, cls) => {
		const cv = d.createElement("canvas"), dpr = w.devicePixelRatio || 1;
		cv.width = Math.round(wArt * ZS * dpr); cv.height = Math.round(hArt * ZS * dpr);
		cv.style.width = wArt * ZS + "px"; cv.style.height = hArt * ZS + "px"; cv.className = cls; cv.setAttribute("aria-hidden", "true");
		const c = cv.getContext("2d"); c.imageSmoothingEnabled = false; c.setTransform(ZS * dpr, 0, 0, ZS * dpr, 0, 0);
		return [cv, c];
	};
	const zMake = (home, card) => {
		const [kitCv, kc] = canvasOf(16, 16, "mk-pxz-kit"); drawKit(kc, false);
		const [cv, c] = canvasOf(ZCW, ZH, "mk-pxz-dog"); d.body.append(cv);
		const DW = ZCW * ZS, DH = ZH * ZS;
		const z = { cv, at: [0, 0], pose: "wag-0", flip: false, raf: 0, queue: [], cur: null, key: "", idle: 0, roaming: true, carry: false, sx: 1, asleep: false, snore: 0 };
		// his mouth on screen, for a place he is (or would be) at, facing right or left
		z.mouth = (at = z.at, flip = z.flip) => [at[0] + (flip ? ZCW - ZMOUTH[0] : ZMOUTH[0]) * ZS, at[1] + ZMOUTH[1] * ZS];
		// where he stands to put his mouth on a point, facing right
		z.standFor = (pt) => [pt[0] - ZMOUTH[0] * ZS, pt[1] - ZMOUTH[1] * ZS];
		// his mouth in each pose (facing right, in his canvas): sniffing holds it lower, looking and nodding higher
		const MOUTH = { sniff: [ZOX + 44, 27], look: [ZOX + 45, 20], "pose-nod": [ZOX + 45, 21], fly: [ZOX + 45, 21], walk: ZMOUTH };
		// a trip that ends with his mouth on a point, facing it: from its left he faces right, from its right, left
		z.reach = (getPt, pose = "walk", gait = "auto", then) => {
			let flip = false;
			z.path(() => {
				const pt = typeof getPt === "function" ? getPt() : getPt, m = MOUTH[pose] || ZMOUTH;
				flip = z.at[0] + DW / 2 > pt[0] + 4;
				return [[pt[0] - (flip ? ZCW - m[0] : m[0]) * ZS, pt[1] - m[1] * ZS]];
			}, gait, () => { z.flip = flip; z.key = ""; paint(); if (then) then(); });
		};
		home.append(kitCv);
		const homeAt = () => { const r = home.getBoundingClientRect(); return [r.left - 6 - ZOX * ZS, r.top + r.height - DH + 2]; };
		// where he is: moved every display frame by transform alone (no layout, no paint); his picture painted only
		// when his pose frame changes (12 a second, as his scenes)
		const place = () => { cv.style.transform = `translate(${z.at[0].toFixed(1)}px, ${z.at[1].toFixed(1)}px)`; };
		const paint = () => {
			// (sx: his width as he turns around, 1 facing the way he faces, through a sliver to the other way)
			const sx = (z.flip ? -1 : 1) * z.sx;
			// (rot: a tumble, turned about his middle, in 30° steps as pixel art turns)
			const rot = Math.round((z.rot || 0) / 30) * 30;
			const dz = z.daze == null ? -1 : Math.floor(z.daze / (Math.PI / 6));
			const k = z.pose + "|" + sx.toFixed(2) + "|" + z.carry + "|" + rot + "|" + dz + "|" + (z.hs || 0); if (k === z.key) return; z.key = k;
			// (turned over, he's lowered as he turns, so on his back he lies on the ground, not up in the air)
			const low = 12 * (1 - Math.cos(rot * Math.PI / 180)) / 2;
			c.save(); c.clearRect(0, 0, ZCW, ZH); c.translate(ZCW / 2, ZH / 2 + low); if (rot) c.rotate(rot * Math.PI / 180); c.scale(sx, 1); c.translate(-ZCW / 2, -ZH / 2);
			if (!z.hs) c.drawImage(zImg(z.pose), ZOX, 0, ZW, ZH);
			else {
				// head shake: the body as drawn, less the muzzle; the head (x 29–47, y 14–31 of the frame) turned about the
				// neck (31,26) by hs degrees
				const im = zImg(z.pose);
				c.save(); c.beginPath(); c.rect(ZOX, 0, 33, ZH); c.rect(ZOX + 33, 31, 15, 11); c.clip(); c.drawImage(im, ZOX, 0, ZW, ZH); c.restore();
				// (seen from the side, a head shaken side to side turns toward you and away: narrower on every other swing,
				// a small tilt with it, the ears flung up and down)
				const turn = z.hs > 0 ? .68 : 1;
				c.save(); c.translate(ZOX + 31, 26); c.rotate(z.hs * .35 * Math.PI / 180); c.scale(turn, 1); c.translate(-(ZOX + 31), -26 + (z.hs > 0 ? -1 : 1));
				c.beginPath(); c.rect(ZOX + 29, 14, 19, 17); c.clip(); c.drawImage(im, ZOX, 0, ZW, ZH); c.restore();
			}
			if (z.carry) { c.translate(ZMOUTH[0] - 6, ZMOUTH[1] - 3); drawBand(c); }
			c.restore();
			// dazed: three little stars circling over his head (the far side dimmer)
			if (dz >= 0) {
				const a0 = dz * Math.PI / 6, hx = z.flip ? ZCW - (ZOX + 36) : ZOX + 36;
				for (let k = 0; k < 3; k++) {
					const a = a0 + k * 2 * Math.PI / 3, x = Math.round(hx + Math.cos(a) * 9), y = Math.round(8 + Math.sin(a) * 3);
					const far = Math.sin(a) < 0;
					px(c, far ? "#b8962e" : "#ffe066", [[x, y - 1], [x - 1, y], [x + 1, y], [x, y + 1]]); px(c, far ? "#d9c27a" : "#fffbe0", [[x, y]]);
				}
			}
		};
		const ease = (t) => t < .5 ? 2 * t * t : 1 - Math.pow(-2 * t + 2, 2) / 2;
		const tick = (now) => {
			z.raf = 0;
			if (!z.cur && z.queue.length) { z.cur = z.queue.shift(); z.cur.t0 = now; if (z.cur.start) z.cur.start(); }
			if (!z.cur) { idleLater(); return; }
			const m = z.cur, el = now - m.t0;
			if (el >= m.ms) { m.run(1, Math.max(0, Math.ceil(m.ms / (1000 / ZFPS)) - 1)); place(); paint(); z.cur = null; if (m.end) m.end(); return tick(now); }
			m.run(el / m.ms, Math.floor(el / (1000 / ZFPS))); place(); paint();
			z.raf = w.requestAnimationFrame(tick);
		};
		const kick = () => { clearTimeout(z.idle); if (!z.raf) z.raf = w.requestAnimationFrame(tick); };
		z.go = (m) => { z.queue.push(m); kick(); };
		// a walk or run along points (worked out when it starts), at a steady speed, eased at both ends; facing the
		// way he goes; his walk or run frames as he goes
		// a trip along points (worked out when it starts), at a steady speed, eased at both ends, facing the way he
		// goes. "auto": a walk when it's short; past 220 px, Super Zyper: his cape takeoff, flying in an arc, a skid on
		// landing (he never glides on foot)
		const FR = 1000 / ZFPS;
		z.path = (pts, gait = "auto", then) => {
			let P, L, segs, sup, tk, ld, travel, g8;
			z.go({ ms: 0, start() {
				P = [z.at.slice(), ...(typeof pts === "function" ? pts() : pts)];
				segs = []; L = 0;
				for (let k = 1; k < P.length; k++) { const len = Math.hypot(P[k][0] - P[k - 1][0], P[k][1] - P[k - 1][1]); segs.push([P[k - 1], P[k], L, len]); L += len; }
				sup = gait === "super" || (gait === "auto" && L > 220);
				g8 = sup ? "fly" : gait === "run" || L > 50 ? "run" : "walk";
				tk = sup ? 4 * FR : 0; ld = sup ? 4 * FR : 0;
				travel = Math.max(250, L / (sup ? 520 : g8 === "run" ? 130 : 40) * 1000);
				this.ms = tk + travel + ld;
			}, run(t, f) {
				const el = t * this.ms;
				if (el < tk) { z.pose = "pose-takeoff-" + Math.min(3, Math.floor(el / FR)); if (segs[0]) z.flip = segs[0][1][0] < segs[0][0][0]; return; }
				const u0 = Math.min(1, (el - tk) / travel), s = ease(u0) * L;
				const g = segs.find((x) => s <= x[2] + x[3]) || segs[segs.length - 1];
				if (g) {
					const u = g[3] ? (s - g[2]) / g[3] : 1;
					z.at = [g[0][0] + (g[1][0] - g[0][0]) * u, g[0][1] + (g[1][1] - g[0][1]) * u - (sup ? Math.sin(u0 * Math.PI) * Math.min(60, L * .18) : 0)];
					if (Math.abs(g[1][0] - g[0][0]) > 2) z.flip = g[1][0] < g[0][0];
				}
				if (el >= tk + travel) { z.pose = t < 1 ? "pose-skid-" + Math.min(3, Math.floor((el - tk - travel) / FR)) : "wag-0"; return; }
				z.pose = g8 + "-" + (sup ? Math.floor((el - tk) / FR) % 6 : zyStep(g8, s / ZS));
			}, end: then });
		};
		z.play = (name, frames, times = 1, then) => z.go({ ms: frames * times * (1000 / ZFPS), run(t, f) { z.pose = name + "-" + (f % frames); }, end: then });
		z.wait = (ms, then) => z.go({ ms, run() {}, end: then });
		z.move = (ms, fn, then) => z.go({ ms, run(t, f) { fn(t, f); }, end: then });
		// a dog's head shake: the head whipped side to side, fast (about 6 swings a second), dying away; body still
		z.headShake = (then) => { const A = [20, -20, 18, -18, 14, -14, 9, -9, 4, 0]; z.go({ ms: A.length * 1000 / ZFPS, run(t, f) { z.pose = "wag-0"; z.hs = A[Math.min(A.length - 1, f)]; }, end: () => { z.hs = 0; then && then(); } }); };
		z.poke = (getEl, dx = 3, dy = 0) => z.go({ ms: 0, run() {}, end: () => jig(typeof getEl === "function" ? getEl() : getEl, z.flip ? -dx : dx, dy) });
		z.setAt = (at, pose, flip) => { z.at = at; z.pose = pose; z.flip = flip; };
		// home at once, standing (a fix hurried)
		z.atHome = () => { z.at = homeAt(); z.rot = 0; z.sx = 1; z.daze = null; z.hs = 0; place(); z.rest(); };
		z.kit = (open) => drawKit(kc, open);
		z.rest = () => { z.pose = "wag-0"; z.flip = false; z.key = ""; paint(); };
		z.home = (gait = "auto") => z.path(() => [homeAt()], gait, () => z.rest());
		z.interrupt = () => { if (z.raf) w.cancelAnimationFrame(z.raf); z.raf = 0; z.queue = []; z.cur = null; clearTimeout(z.idle); if (z.unsleep) z.unsleep(); };
		// on his own, now and then: along the window's top edge, sniffing; out onto the page, looking around; a wag at
		// home. Only a timer while he waits
		const vw = () => [w.innerWidth, w.innerHeight];
		const clampX = (x) => Math.max(6, Math.min(vw()[0] - DW - 6, x)), clampY = (y) => Math.max(6, Math.min(vw()[1] - DH - 6, y));
		const R = (a, b) => a + Math.random() * (b - a);
		// his outings go to real things: the step's headline (reads it), the file rows (sniffs each), the fix button
		// (nods at it), what the problem is about on the page behind (flies out to it), or a wag at home. z.focus()
		// gives what's on screen in the window now
		const vis = (el) => { if (!el || !el.getClientRects().length) return false; const r = el.getBoundingClientRect(); return r.width > 0 && r.bottom > 0 && r.top < vw()[1] && r.right > 0 && r.left < vw()[0]; };
		const leftMid = (el) => { const r = el.getBoundingClientRect(); return [r.left + 4, r.top + r.height / 2]; };
		const outings = [
			() => { const f = z.focus(); if (!vis(f.what)) return false; z.reach(() => leftMid(f.what), "look"); z.poke(f.what, 3); z.play("look", 6, 2); z.home(); },
			() => { const f = z.focus(); const rows = f.rows.filter(vis).slice(0, 4); if (!rows.length) return false; rows.forEach((r) => { z.reach(() => leftMid(r), "sniff"); z.poke(r, 3); z.play("sniff", 8); }); z.home(); },
			() => { const f = z.focus(); if (!vis(f.fix)) return false; z.reach(() => { const r = f.fix.getBoundingClientRect(); return [r.left + 6, r.top + r.height / 2]; }, "pose-nod"); z.poke(f.fix, 3); z.play("pose-nod", 9); z.home(); },
			() => { const f = z.focus(); if (!vis(f.source)) return false; z.reach(() => leftMid(f.source), "sniff", "super"); z.poke(f.source, 3); z.play("sniff", 8); z.play("look", 6); z.path(() => [homeAt()], "super", () => z.rest()); },
			() => { z.play("wag", 6, 3, () => z.rest()); },
		];
		let lastOut = -1;
		const idleLater = () => { clearTimeout(z.idle); if (!z.roaming || z.asleep || stillMo()) return; z.idle = setTimeout(() => {
			// a different outing from the last; one with nothing to go to gives way to the next
			const order = outings.map((_, k) => k).filter((k) => k !== lastOut).sort(() => Math.random() - .5);
			for (const k of order) { if (outings[k]() !== false) { lastOut = k; return; } }
		}, R(3500, 8000)); };
		// bedtime: home, three tight turns with his nose low (narrowing to a sliver and out again facing the other way,
		// on a small circle on the spot), front end down, then all of him, a moment flat, then curled up asleep with a
		// Zzz rising. Asleep he's painted on a plain timer, 2–3 times a second, no animation loop
		const [zc, zctx] = canvasOf(20, 24, "mk-pxz-zzz"); d.body.append(zc); zc.style.opacity = "0";
		const drawZ = (f) => {
			zctx.clearRect(0, 0, 20, 24);
			const G = { 3: [[0, 0, 3], [1, 1], [0, 2, 3]], 4: [[0, 0, 4], [2, 1], [1, 2], [0, 3, 4]], 5: [[0, 0, 5], [3, 1], [2, 2], [1, 3], [0, 4, 5]] };
			for (let k = 0; k < 3; k++) {
				const ph = (f + k * 2) % 6; if (ph === 5) continue;
				const size = ph < 2 ? 3 : ph < 4 ? 4 : 5, x = 1 + ph * 2 + (k % 2), y = 19 - ph * 4;
				zctx.fillStyle = ph === 4 ? "rgba(207,216,227,.55)" : "#cfd8e3";
				for (const [a, b, ww] of G[size]) zctx.fillRect(x + a, y + b, ww || 1, 1);
			}
			zc.style.transform = `translate(${(z.at[0] + (ZOX + 34) * ZS).toFixed(1)}px, ${(z.at[1] - 14 * ZS).toFixed(1)}px)`;
		};
		z.sleep = () => {
			if (z.asleep) return;
			z.interrupt(); z.asleep = true;
			z.path(() => [homeAt()], "auto", () => { z.flip = false; });
			let c0;
			z.move(3 * 950, (t, f) => {
				if (!c0) c0 = z.at.slice();
				const th = t * 3 * 2 * Math.PI, cs = Math.cos(th);
				z.sx = Math.sign(cs || 1) * Math.max(.22, Math.abs(cs)); z.flip = false;
				z.at = [c0[0] + Math.sin(th) * 12, c0[1] - (1 - cs) * 1.5];
				z.pose = "sniff-" + (f % 8);
			}, () => { z.sx = 1; z.at = c0 || z.at; });
			z.play("bow", 6, 1);
			z.play("tired", 6, 1);
			z.go({ ms: 0, run() {}, end: doze });
		};
		// asleep where he is: the sleeping pose, the snore and its Z's
		const doze = () => {
			let f = 0; z.pose = "sleep-0"; z.key = ""; paint(); drawZ(0); zc.style.opacity = "";
			if (!stillMo()) z.zFade = zc.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 400, easing: "ease-out" });
			clearInterval(z.snore);
			z.snore = setInterval(() => { f++; z.pose = "sleep-" + (f % 6); paint(); drawZ(f); }, 400);
		};
		// asleep at home at once, with no walk home and no yawn first (a window that opens with him asleep)
		z.nap = () => { z.interrupt(); z.asleep = true; z.at = homeAt(); z.flip = false; z.sx = 1; doze(); };
		// (anything that takes him over ends his sleep: the snore timer stops and the Z's go, at once, mid-fade or not)
		z.unsleep = () => {
			if (!z.asleep && !z.snore) return;
			z.asleep = false; clearInterval(z.snore); z.snore = 0; z.sx = 1;
			if (z.zFade) { z.zFade.cancel(); z.zFade = null; }
			zc.style.opacity = "0"; zctx.clearRect(0, 0, 20, 24);
		};
		z.wake = () => {
			if (!z.asleep) return;
			z.interrupt();
			z.play("shake", 6, 1, () => { z.rest(); idleLater(); });
		};
		z.remove = () => { z.interrupt(); z.roaming = false; clearInterval(z.snore); zc.remove(); if (stillMo()) return cv.remove(); cv.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, easing: "ease-in", fill: "forwards" }).finished.then(() => cv.remove()); };
		// placed once the window has settled (it springs open), then faded in there
		cv.style.opacity = "0";
		z.show = (asleep) => Promise.all(Object.values(ZIMG).map((im) => im.decode().catch(() => {}))).then(() => { z.at = homeAt(); place(); if (asleep) z.nap(); else z.rest(); cv.style.opacity = ""; if (!stillMo()) cv.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 220, easing: "ease-out" }); if (!asleep) idleLater(); });
		return z;
	};
	// anything Zyper touches gives a little: pushed a few px the way he touched it, wobbling back on the jiggle spring
	const jig = (el, dx = 4, dy = 0) => { if (!el || stillMo()) return; el.animate([{ transform: `translate(${dx}px, ${dy}px)` }, { transform: "none" }], { duration: 520, easing: SPRING, composite: "add" }); };
	// a row that can't be fixed shoves back, out toward him
	// (contact comes SHOVE_HIT ms in: a tremble and a pull back, then the lunge out toward him, then back with a wobble)
	const SHOVE_HIT = 230;
	const shove = (el) => {
		if (!el || stillMo()) return;
		el.animate([{ transform: "none" }, { transform: "translateX(2px)", offset: .08 }, { transform: "translateX(-1px)", offset: .14 }, { transform: "translateX(5px) rotate(.4deg)", offset: .26 },
			{ transform: "translateX(-30px) rotate(-.8deg)", offset: .33 }, { transform: "translateX(6px)", offset: .55 }, { transform: "translateX(-3px)", offset: .72 }, { transform: "translateX(1px)", offset: .86 }, { transform: "none" }],
			{ duration: 700, easing: "linear", composite: "add" });
		el.animate([{ boxShadow: "inset 0 0 0 0 rgba(var(--warning-rgb), 0)" }, { boxShadow: "inset 0 0 0 2px rgba(var(--warning-rgb), .9)", offset: .3 }, { boxShadow: "inset 0 0 0 0 rgba(var(--warning-rgb), 0)" }], { duration: 900, easing: "ease-out" });
	};
	// a bandage stuck on a row, then a ✓ in its place (each its own little canvas on the row). A row that can't be
	// fixed (data-fail): the bandage won't stick, drops off, and a red ✕ goes on instead; its note says why
	const drawX = (c) => { px(c, "#7a1f1a", [[0, 0, 2, 2], [5, 0, 2, 2], [0, 5, 2, 2], [5, 5, 2, 2]]); px(c, getComputedStyle(document.documentElement).getPropertyValue("--warning").trim(), [[1, 1], [2, 2], [3, 3], [4, 4], [5, 5], [5, 1], [4, 2], [2, 4], [1, 5]]); px(c, "#ff9b8a", [[3, 3]]); };
	const zPatch = (row, still) => {
		row.classList.add("mk-pxz-row");
		const fail = row.dataset.fail;
		const [kc, kctx] = fail ? canvasOf(7, 7, "mk-pxz-ok mk-pxz-x") : canvasOf(10, 7, "mk-pxz-ok");
		if (fail) drawX(kctx); else kctx.drawImage(zImg("scene-check"), 0, 0, 10, 7);
		const why = () => { if (!fail) return; const sm = row.querySelector(".mk-px-fn small"); if (sm) { sm.textContent = fail; sm.classList.add("mk-px-failed"); } row.classList.add("mk-px-fail"); };
		if (still || stillMo()) { row.append(kc); why(); if (fail) shove(row); else jig(row, 0, 2); return; }
		const [bc, bctx] = canvasOf(16, 6, "mk-pxz-band"); drawBand(bctx);
		row.append(bc);
		if (!fail) { jig(row, 4); setTimeout(() => { bc.replaceWith(kc); }, 330); return; }
		shove(row);
		// it won't stick: a wobble, then it drops off the row, turning as it falls
		bc.animate([{ transform: "none" }, { transform: "rotate(-8deg)", offset: .2 }, { transform: "rotate(6deg)", offset: .4 }, { transform: "translateY(2px) rotate(-14deg)", offset: .55 }, { transform: "translateY(26px) rotate(-70deg)", opacity: 0 }],
			{ duration: 760, easing: "cubic-bezier(.5,0,.8,.4)", fill: "forwards" }).finished.then(() => { bc.remove(); row.append(kc); why(); kc.animate([{ transform: "scale(.4)" }, { transform: "none" }], { duration: 380, easing: SPRING }); });
	};
	const fixer = () => {
		zApp.popClose();
		if (d.getElementById("mk-px")) return;
		const real = w.zProblems(), steps = DEMO && !real.length ? PX() : real, res = steps.map(() => null);
		logPage("fixer opened: " + steps.map((st) => st.where + ": " + st.what + " (" + st.items.length + ")").join("; "));
		// what was fixed, for Review's Fixes row (not opening the BIOS tab, not keeping things as they are, not failures)
		const pub = () => { w.__mkFixRes = steps.map((st, k) => res[k] && res[k].fixed && st.where !== "BIOS" && !/^Kept/.test(res[k].text) ? { card: st.where === "SD card", what: st.what, text: res[k].text } : null).filter(Boolean); };
		let i = 0, one = -1, oneRes = [];
		const box = d.createElement("div"); box.id = "mk-px"; box.className = "mk-px";
		box.innerHTML = `<div class="mk-px-card" role="dialog" aria-modal="true" aria-labelledby="mk-px-h"><div class="mk-px-top"><span class="mk-pxz-slot"></span><div class="mk-px-tt"><h3 id="mk-px-h">Fix problems</h3><button type="button" class="link mk-pxz-bed"></button></div><span class="mk-px-of"></span><button type="button" class="s-nav mk-px-x" title="Close (Esc)" aria-label="Close">×</button></div><div class="mk-px-body"></div></div>`;
		d.body.append(box);
		const card = box.querySelector(".mk-px-card"), body = box.querySelector(".mk-px-body"), of = box.querySelector(".mk-px-of");
		const zHome = d.createElement("span"); zHome.className = "mk-pxz-home"; box.querySelector(".mk-pxz-slot").replaceWith(zHome);
		const zy = zMake(zHome, card);
		// he starts asleep, and only his button wakes him or puts him to bed. Asleep, a fix is made at once; awake,
		// he goes and makes it, and a click while he's at it finishes it at once (zHurry)
		let zAwake = false;
		const bed = box.querySelector(".mk-pxz-bed");
		const bedLabel = () => {
			const t = zAwake ? "Put Zyper to Bed" : "Wake Zyper";
			if (bed.textContent === t) return;
			if (!bed.textContent || stillMo()) { bed.textContent = t; return; }
			// (the words change in place: the old fade out, the new fade in)
			bed.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 90, easing: "ease-in" }).finished.then(() => {
				bed.textContent = t; bed.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 160, easing: "ease-out" });
			});
		};
		bed.onclick = () => {
			if (zAwake) { zHurry(); zAwake = false; zy.sleep(); } else { zAwake = true; zy.wake(); }
			bedLabel();
		};
		bedLabel();
		// what's in the window now, and what the problem is about on the page behind (its tab, or the SD card switch)
		zy.focus = () => {
			const st = steps[i] || {};
			const btns = [...d.querySelectorAll("#src-row .src-btn, #games-view button, #list-kind button")];
			const find = (re) => btns.find((b) => re.test(b.textContent) && b.getClientRects().length);
			const source = st.where === "BIOS" ? find(/BIOS/) : st.where === "SD card" ? find(/SD card/) : /song|video/i.test(st.what || "") ? find(/Audio/) : find(/Games/);
			return { what: body.querySelector(".mk-px-what"), rows: [...body.querySelectorAll(".mk-px-list .mk-px-f")], fix: body.querySelector(".mk-px-do"), source };
		};
		const zPat = () => zy.play("pose-nod", 9);
		const zWince = () => { if (zAwake && !zy.cur) zy.play("pose-tilt", 6, 1, () => zy.rest()); };
		// Fix: out to the rows (the first 3 one after another), a bandage on each, then a sweep down the rest; back home.
		// The step moves on once the last ✓ is up, while he runs back
		let zBusy = false, zThen = null, zRows = [];
		// a click while he's making a fix: every ✓ he hadn't put on yet goes on now, he's home, and the step moves on
		const zHurry = () => {
			if (!zBusy) return;
			const then = zThen; zBusy = false; zThen = null;
			zy.interrupt(); zy.carry = false;
			for (const r of zRows) if (!r.querySelector(".mk-pxz-ok, .mk-pxz-band")) zPatch(r, true);
			zy.atHome();
			if (then) then();
		};
		const zStop = () => {
			if (!zBusy) return;
			zBusy = false; zThen = null;
			zy.interrupt(); zy.carry = false; zy.atHome();
		};
		const zFix = (then) => {
			const rows = [...body.querySelectorAll(".mk-px-list .mk-px-f")];
			if (!zAwake || stillMo() || !rows.length) { rows.forEach((r) => zPatch(r, true)); return then(); }
			// (a second click on a fix he's making finishes it; his try at a step with nothing to fix just stops)
			if (zThen) return zHurry();
			zStop();
			zBusy = true; zThen = then; zRows = rows;
			zy.interrupt();
			// (rows wholly in view; one partly hidden is left to the sweep, which scrolls it in)
			const visible = rows.filter((r) => { const rr = r.getBoundingClientRect(), lr = r.parentElement.getBoundingClientRect(); return rr.top >= lr.top - 1 && rr.bottom <= lr.bottom + 1; });
			const first = visible.slice(0, 3);
			// where a row's bandage goes (its middle, just in from the left edge): his mouth goes there
			const spot = (r) => { const rr = r.getBoundingClientRect(); return [rr.left + 14, rr.top + rr.height / 2]; };
			const kitAt = () => { const kr = zHome.querySelector(".mk-pxz-kit").getBoundingClientRect(); return [kr.left + 6, kr.top + 8]; };
			// a bandage from the kit, in his mouth
			zy.reach(kitAt, "pose-nod", "walk", () => { zy.kit(true); jig(zHome.querySelector(".mk-pxz-kit"), 0, -3); });
			zy.play("pose-nod", 9, 1, () => { zy.carry = true; zy.kit(false); });
			// down the window's left edge to the first row, then row to row; his mouth puts each bandage on, facing it
			first.forEach((r, k) => {
				if (!k) zy.path(() => { const cr = card.getBoundingClientRect(); return [[cr.left - ZCW * ZS * .55, cr.top + 10]]; }, "auto");
				zy.reach(() => spot(r), "pose-nod", "auto");
				zy.play("pose-nod", 9, 1, () => { zPatch(r); zy.carry = k < first.length - 1 || rows.length > first.length; });
				// (it didn't take: a confused tilt and a step back)
				if (r.dataset.fail) zKnock();
				if (k < first.length - 1) zy.wait(120);
			});
			// the rest: Super Zyper sweeps down the list, his mouth on each row's spot in turn; the list scrolls
			// smoothly under him, and each row's ✓ goes on as his mouth reaches it
			const rest = rows.filter((r) => !first.includes(r));
			if (rest.length) {
				const list = body.querySelector(".mk-px-list"), m = [ZOX + 45, 21];
				let done = 0;
				zy.move(Math.min(4200, 260 + rest.length * 110), (t, f) => {
					const x = rest.length > 1 ? t * (rest.length - 1) : 0, k = Math.floor(x), u = x - k;
					const a = rest[k], b = rest[Math.min(k + 1, rest.length - 1)];
					// keep the row his mouth is on in the middle of the list, as far as the list scrolls
					const want = a.offsetTop + (b.offsetTop - a.offsetTop) * u - list.clientHeight / 2 + a.offsetHeight / 2;
					list.scrollTop = Math.max(0, Math.min(list.scrollHeight - list.clientHeight, want));
					const ra = a.getBoundingClientRect(), rb = b.getBoundingClientRect();
					const pt = [ra.left + 14, ra.top + ra.height / 2 + (rb.top - ra.top) * u];
					zy.setAt([pt[0] - m[0] * ZS, pt[1] - m[1] * ZS], "fly-" + (f % 6), false);
					// (a row's ✓ as his mouth reaches it, not before)
					while (done <= k && done < rest.length) zPatch(rest[done++], true);
					if (t >= 1 && done < rest.length) zPatch(rest[done++], true);
				}, () => { while (done < rest.length) zPatch(rest[done++], true); zy.carry = false; });
				if (rest.some((r) => r.dataset.fail)) zy.play("pose-tilt", 6, 1);
			}
			zy.go({ ms: 0, run() {}, end: () => {
				zy.carry = false;
				setTimeout(() => { if (zThen !== then) return; zBusy = false; zThen = null; then(); }, 380);
			} });
			zy.play("wag", 6, 1);
			zy.path(() => { const cr = card.getBoundingClientRect(), r = zHome.getBoundingClientRect(); return [[cr.left - ZCW * ZS * .55, cr.top + 10], [r.left - 6 - ZOX * ZS, r.top + r.height - ZH * ZS + 2]]; }, "walk", () => zy.rest());
		};
		// knocked away by a row that shoves back: flung back in an arc (legs out), a skid on landing, shakes it off,
		// a puzzled tilt
		const zKnock = () => {
			let s0, l0, b0, g0;
			// waits for the row's lunge to reach him, then an impact burst where it hit
			zy.wait(SHOVE_HIT - 20, () => { const m = zy.mouth(); zBurst(m[0] + 4, m[1]); });
			// thrown back fast and slowing, arcing up, tipping back as he goes
			zy.move(600, (t, f) => {
				if (!s0) s0 = zy.at.slice();
				const e = 1 - Math.pow(1 - t, 2.2);
				zy.setAt([Math.max(4, s0[0] - 100 * e), s0[1] - 42 * Math.sin(Math.PI * t) + 8 * t], "pose-hop-" + (2 + f % 3), false);
				zy.rot = -60 * Math.sin(Math.PI * Math.min(1, t * 1.2) / 2);
			}, () => { zPuff(zy.at[0] + 30, zy.at[1] + ZH * ZS - 14); });
			// collapses in a heap where he lands: flat, legs out, a little askew, sliding a touch; lies there limp
			zy.move(320, (t) => { if (!l0) l0 = zy.at.slice(); zy.setAt([Math.max(4, l0[0] - 12 * (1 - Math.pow(1 - t, 2))), l0[1]], "tired-0", false); zy.rot = t < .5 ? -30 : -30 * (1 - (t - .5) * 2) + 0; });
			zy.move(800, () => { zy.pose = "tired-0"; zy.rot = 0; });
			// gets up: front end first, then onto his feet
			zy.move(260, (t) => { zy.pose = "bow-0"; });
			// dazed: stars round his head, swaying on his feet, head tilted
			zy.move(1600, (t, f) => { if (!g0) g0 = zy.at.slice(); zy.pose = "pose-tilt-" + (Math.floor(f / 2) % 6); zy.daze = t * 5 * Math.PI; zy.at = [g0[0] + Math.sin(t * 6 * Math.PI) * 2.5, g0[1]]; }, () => { zy.daze = null; if (g0) zy.at = g0.slice(); });
			// shakes his head clear, and back to work
			zy.headShake();
		};
		// a little impact burst, and a puff of dust where he lands (their own small canvases, a few frames each)
		const zBurst = (x, y) => {
			if (stillMo()) return;
			const [bc, b] = canvasOf(11, 11, "mk-pxz-fx"); d.body.append(bc); bc.style.transform = `translate(${x - 8}px, ${y - 8}px)`;
			const F = [[["#fff", [[5, 5]]], ["#ffd27a", [[4, 5], [6, 5], [5, 4], [5, 6]]]], [["#fff", [[4, 4, 3, 3]]], ["#ffd27a", [[5, 1, 1, 2], [5, 8, 1, 2], [1, 5, 2, 1], [8, 5, 2, 1], [2, 2], [8, 2], [2, 8], [8, 8]]]], [["#ffd27a", [[5, 0], [5, 10], [0, 5], [10, 5], [1, 1], [9, 1], [1, 9], [9, 9]]]]];
			let f = 0; const step = () => { b.clearRect(0, 0, 11, 11); if (f >= F.length) return bc.remove(); for (const [col, l] of F[f]) px(b, col, l); f++; setTimeout(step, 70); }; step();
		};
		const zPuff = (x, y) => {
			if (stillMo()) return;
			// (scene-puff is 6×3: drawn at twice its size, whole pixels)
			const [pc, p] = canvasOf(12, 6, "mk-pxz-fx"); d.body.append(pc); pc.style.transform = `translate(${x - 9}px, ${y - 6}px)`;
			let f = 0; const step = () => { p.clearRect(0, 0, 12, 6); if (f >= 2) return pc.remove(); p.drawImage(zImg("scene-puff-" + (f + 1)), 0, 0, 12, 6); f++; setTimeout(step, 110); }; step();
		};
		const zTry = () => {
			const r = body.querySelector(".mk-px-list .mk-px-f"); if (!r || r.querySelector(".mk-pxz-ok")) return;
			zBusy = true; zRows = []; zy.interrupt();
			const spot = () => { const rr = r.getBoundingClientRect(); return [rr.left + 14, rr.top + rr.height / 2]; };
			zy.path(() => { const cr = card.getBoundingClientRect(); return [[cr.left - ZCW * ZS * .55, cr.top + 10]]; }, "auto");
			zy.reach(spot, "sniff", "auto"); zy.play("sniff", 8, 1);
			zy.go({ ms: 0, run() {}, end: () => { zy.carry = true; } });
			zy.play("pose-nod", 9, 1, () => { zy.carry = false; zPatch(r); });
			zKnock();
			zy.go({ ms: 0, run() {}, end: () => { zBusy = false; } });
			zy.home();
		};
		const zSync = (why) => {
			if (why === "skip") zWince();
			if (zAwake && i >= steps.length) {
				const skipped = res.filter((r) => !(r && r.fixed)).length;
				zy.interrupt();
				if (!skipped) zy.play("pose-proud", 6, 2, () => zy.rest()); else zy.play("pose-tilt", 6, 1, () => zy.rest());
			}
		};
		const fileRow = (x, k, st) => `<div class="mk-px-f"${x.fail ? ` data-fail="${esc(x.fail)}"` : ""}>${st.dup ? `<input type="radio" name="mk-px-dup" value="${k}"${k ? "" : " checked"}>` : ""}<span class="mk-px-fn"><b>${esc(x.name)}</b><small>${esc(x.note || "")}</small></span>${st.pick ? `<select data-k="${k}"><option value="">Choose a system…</option>${SYSTEMS.map((y) => `<option>${y}</option>`).join("")}</select>` : ""}</div>`;
		const draw = () => {
			if (i >= steps.length) {
				const fixed = res.filter((r) => r && r.fixed).length;
				of.textContent = "";
				card.classList.remove("must");
				// (nothing to fix, or both copies kept: neither is left for later)
				const wait = steps.filter((st, k) => !res[k] && !st.none && !st.dup && !st.must).length, stop = steps.some((st, k) => st.must && !res[k]), hive = steps.some((st, k) => st.ways && res[k]) ? zApp.picked().filter((x) => x.make === "hive").length : 0;
				body.innerHTML = `<p class="mk-px-what">Done</p><p class="mk-px-sum">${[stop && "1 must be fixed", fixed && fixed + " fixed", wait && wait + " to fix later"].filter(Boolean).join(" · ")}</p>
					<div class="mk-px-list">${steps.map((st, k) => `<div class="mk-px-f"><span class="mk-px-fn"><b>${esc(st.what)}</b><small>${[st.must ? "" : st.where, pxCount(st)].filter(Boolean).join(" · ")}</small></span><span class="mk-px-out${res[k] && res[k].fixed ? " ok" : res[k] && res[k].failed ? " bad" : ""}">${res[k] ? esc(res[k].text) : st.must ? "Must be fixed" : st.dup ? "Both kept" : st.none ? "Not changed" : "Fix later"}</span><span class="mk-px-mark ${res[k] && res[k].failed ? "bad" : res[k] && res[k].fixed ? "ok" : "skip"}" aria-hidden="true">${res[k] && res[k].failed ? "✕" : res[k] && res[k].fixed ? "✓" : "–"}</span></div>`).join("")}</div>
					${hive ? `<div class="mk-px-hive">${w.zProblemTri}<span>${hive === 1 ? "1 game will be a .hive file. It plays" : hive.toLocaleString() + " games will be .hive files. They play"} only in the Beehive cores, which are only in ZyperOS. Keep your originals.</span></div>` : ""}
					${steps.some((st, k) => st.where === "SD card" && res[k]) ? `<p class="mk-px-note">Nothing on the SD card is changed until after Review.</p>` : ""}
					<div class="mk-px-foot"><button type="button" class="mk-px-back">‹ Back</button><span></span><button type="button" class="go mk-px-done">Done</button></div>`;
				body.querySelector(".mk-px-back").onclick = () => go(-1);
				body.querySelector(".mk-px-done").onclick = close;
				return;
			}
			const st = steps[i];
			of.textContent = "Step " + (i + 1) + " of " + steps.length;
			const single = one >= 0, items = single ? [st.items[one]] : st.items;
			let fix = "";
			if (st.none || st.ways) fix = "";
			else if (single) fix = `<button type="button" class="go mk-px-do" data-t="${esc(st.done)}">${esc(st.one)}</button>`;
			else if (st.all && st.items.length > 1) fix = `<button type="button" class="go mk-px-do" data-t="${esc(st.done)}">${esc(st.all)}</button>`;
			else if (st.all) fix = `<button type="button" class="go mk-px-do" data-t="${esc(st.done)}">${esc(st.one)}</button>`;
			else fix = st.fixes.map(([l, t, act], k) => `<button type="button" class="${k ? "mk-px-alt" : "go"} mk-px-do" data-t="${esc(t)}"${act ? ` data-act="${act}"` : ""}>${esc(l)}</button>`).join("");
			card.classList.toggle("must", !!st.must);
			body.innerHTML = `${st.must ? `<div class="mk-px-stop">${w.zProblemTri}<span><b>${st.where}</b>${st.stop}</span></div>` : `<span class="mk-px-where">${st.where}${st.later ? " · Can be fixed later" : ""}</span>`}
				<p class="mk-px-what">${esc(st.what)}</p>
				<p class="mk-px-sum">${single ? st.unit[0][0].toUpperCase() + st.unit[0].slice(1) + " " + (one + 1) + " of " + st.items.length : pxCount(st)}</p>
				${st.note ? `<p class="mk-px-note">${esc(st.note)}</p>` : ""}
				<div class="mk-px-list">${items.map((x, k) => fileRow(x, single ? one : k, st)).join("")}</div>
				${st.ways ? `<div class="mk-px-ways">${st.ways.map((y, k) => `<div class="mk-px-way"><p><b>${esc(y.b)}</b>${esc(y.p)}${y.del ? ` <span class="del">${esc(y.del)}</span>` : ""}</p><button type="button" class="${k ? "mk-px-alt" : "go"}" data-way="${k}">${esc(y.go)}</button></div>`).join("")}</div>` : ""}
				${st.none ? `<p class="mk-px-none">${esc(st.none)}</p>` : ""}
				${st.all && st.items.length > 1 && !single ? `<button type="button" class="link mk-px-one">Go through one at a time</button>` : ""}
				${st.ways && steps.length === 1 ? "" : `<div class="mk-px-foot"><button type="button" class="mk-px-back"${i || one > 0 ? "" : " disabled"}>‹ Back</button><span></span><button type="button" class="mk-px-skip">${st.must ? "Next" : st.dup ? "Keep Both" : st.none ? "Next" : "Fix Later"}</button>${fix}</div>`}`;
			// (Back while he's making a fix: the fix isn't made, and he's home; Skip: it's made at once, as a second Fix)
			const bk = body.querySelector(".mk-px-back"), sk = body.querySelector(".mk-px-skip");
			if (bk) bk.onclick = () => { zStop(); go(-1); };
			if (sk) sk.onclick = () => { if (zThen) zHurry(); else { zStop(); done(null); } };
			// each way to make it all fit: one made here, or a page to go to
			body.querySelectorAll("[data-way]").forEach((btn) => btn.onclick = () => {
				const y = st.ways[+btn.dataset.way];
				logPage("fixer: " + st.what + ": " + y.go);
				if (y.leave) { close(); y.leave(); return; }
				btn.textContent = y.busy; body.querySelectorAll("button").forEach((x) => { x.disabled = true; });
				// (closed meanwhile: it is made all the same, with nothing to say it here. Not enough even so: the page is read again)
				y.run().then((ok) => { if (!box.isConnected) return; if (ok) return zFix(() => done(y.said)); steps[i] = w.zProblems().find((x) => x.ways) || st; swap(1); });
			});
			const o = body.querySelector(".mk-px-one"); if (o) o.onclick = () => { one = 0; oneRes = []; swap(1); };
			body.querySelectorAll(".mk-px-do").forEach((btn) => btn.onclick = () => {
				if (btn.dataset.act === "bios") { close(); const t = d.querySelector('#src-row [data-src="bios"], #src-row .src-btn[data-tab="bios"]') || [...d.querySelectorAll("#src-row .src-btn")].find((x) => /BIOS/.test(x.textContent)); if (t) t.click(); return; }
				if (st.pick) { const left = [...body.querySelectorAll("select")].filter((x) => !x.value).length; if (left) { toast("Choose a system for each file, or Fix Later"); return; } }
				if (btn.dataset.act === "addbios") {
					w.zAddBios().then((ok) => { if (!box.isConnected) return; const left = biosMissing(); if (ok && !left.length) return zFix(() => done(btn.dataset.t)); if (ok) { const now = w.zProblems().find((x) => x.where === "BIOS"); if (now) { steps[i] = now; swap(1); return; } } btn.focus({ preventScroll: true }); });
					return;
				}
				// the Make .m3u pane, one game at a time; the step is fixed once the last is made, Cancel leaves it as it was
				if (btn.dataset.act === "m3u") {
					const games = st.m3u.map((x) => ({ ...x, folder: x.folder || x.order.filter((f) => f[0] !== "\u0001") }));
					const next = (k) => { if (k >= games.length) { zFix(() => done(btn.dataset.t)); return; } w.__mkM3u({ ...games[k], onDone: () => next(k + 1), onCancel: () => btn.focus({ preventScroll: true }) }); };
					next(0); return;
				}
				// each missing file chosen in turn, added to the card at Save to Card; Cancel on one leaves the step as it was
				if (btn.dataset.act === "missing") {
					(async () => {
						for (const x of st.games) for (const name of [...x.missing]) {
							const path = await zApp.invoke("pick_missing_file", { name }).catch((err) => { toast(String(err)); return null; });
							if (!path) { btn.focus({ preventScroll: true }); return; }
							const card = zApp.gamesCard().id, { folder, file } = x;
							zApp.stageCard("Add “" + name.split("/").pop() + "” to “" + x.name + "”", ["card_add_missing", { card, folder, file, name }]);
							x.missing = x.missing.filter((n) => n !== name);
						}
						zApp.render();
						zFix(() => done(btn.dataset.t));
					})();
					return;
				}
				// each .m3u made at Save to Card, with its discs moved in beside it
				if (btn.dataset.act === "m3umake") {
					const card = zApp.gamesCard().id;
					for (const p of st.m3uMake) zApp.stageCard("Make “" + p.game + ".m3u” of " + p.discs.length + " discs", ["card_make_m3u", { card, system: p.tag, name: p.game, discs: p.discs }]);
				}
				// the copy chosen stays selected, the others don't
				if (btn.dataset.act === "dup") {
					const k = +((body.querySelector('input[name="mk-px-dup"]:checked') || {}).value || 0), g = zApp.state.games;
					st.ids.forEach((id, j) => { if (j === k) g.on.add(id); else { g.on.delete(id); g.sel.delete(id); } });
					zApp.render();
				}
				if (DEMO && /…$/.test(btn.textContent)) toast("(mockup) the file picker or editor opens here");
				zFix(() => done(btn.dataset.t));
			});
			const fb = body.querySelector("[data-way], .mk-px-do, .mk-px-skip"); if (fb) fb.focus({ preventScroll: true });
			// a step with nothing to fix: he goes and tries anyway, and it doesn't take (once each time it shows)
			if (st.none && typeof zy !== "undefined" && !stillMo()) setTimeout(() => { if (zAwake && steps[i] === st && !zBusy) zTry(); }, 700);
		};
		const done = (t) => {
			const st = steps[i];
			logPage("fixer: " + st.where + ": " + st.what + " (" + st.items.length + "): " + (t ? (one >= 0 ? "one fixed: " : "fixed: ") + t : "left for later"));
			// gone through: not counted again until it changes
			if (one < 0 || one + 1 >= st.items.length) w.zProblemLater(st, !t && !oneRes.some(Boolean));
			if (one >= 0) {
				oneRes[one] = t;
				if (one + 1 < st.items.length) { one++; if (!t) zWince(); return swap(1); }
				const n = oneRes.filter(Boolean).length;
				const nf = st.items.filter((x, k) => oneRes[k] && x.fail).length;
				res[i] = n ? { fixed: n > nf, failed: nf, text: st.done + " · " + (n - nf) + " of " + st.items.length + (nf ? " · " + nf + " cannot be fixed" : "") } : null;
				one = -1; i++; pub(); swap(1); return zSync(n ? "fix" : "skip");
			}
			const nf = t ? st.items.filter((x) => x.fail).length : 0;
			res[i] = t ? { fixed: nf < st.items.length, failed: nf, text: nf ? (nf < st.items.length ? t + " · " + nf + " cannot be fixed" : "Cannot be fixed") : t } : null;
			i++; pub(); swap(1); zSync(t ? "fix" : "skip");
		};
		const go = (dir) => {
			if (one > 0) { one--; return swap(-1); }
			if (one === 0) { one = -1; return swap(-1); }
			if (i > 0) { i--; res[i] = null; w.zProblemLater(steps[i], false); pub(); zSync("back"); swap(-1); }
		};
		// a step's change: the old words fade out quickly, the window's height eases to the new step's, the new words
		// slide in from the side they come from (on the shared spring)
		let busy = null;
		const swap = (dir) => {
			if (stillMo()) return draw();
			const h0 = card.getBoundingClientRect().height;
			if (busy) busy.cancel();
			// (the step going out takes no more clicks: a quick second Skip would skip a step not yet seen)
			body.inert = true;
			const out = body.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 110, easing: "ease-in", fill: "forwards" });
			busy = out;
			out.finished.then(() => {
				out.cancel(); busy = null;
				card.getAnimations().forEach((a) => a.id === "mk-pxh" && a.cancel());
				const hs = card.getBoundingClientRect().height;
				body.inert = false;
				draw();
				const h1 = card.getBoundingClientRect().height;
				card.style.overflow = "hidden";
				const ha = card.animate([{ height: hs + "px" }, { height: h1 + "px" }], { duration: 380, easing: SPRING }); ha.id = "mk-pxh";
				ha.onfinish = () => { card.style.overflow = ""; };
				body.animate([{ opacity: 0, transform: `translateX(${dir * 36}px)` }, { opacity: 1, transform: "none" }], { duration: 460, easing: SPRING });
			}).catch(() => {});
		};
		const close = () => {
			zHurry(); zy.remove();
			d.removeEventListener("keydown", key, true);
			if (stillMo()) return box.remove();
			box.style.pointerEvents = "none";
			box.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, easing: "ease-in", fill: "forwards" }).finished.then(() => box.remove());
		};
		const key = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); close(); } };
		d.addEventListener("keydown", key, true);
		box.querySelector(".mk-px-x").onclick = close;
		box.addEventListener("click", (e) => { if (e.target === box) close(); });
		draw();
		if (!stillMo()) { box.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 180, easing: "ease-out" }); card.animate([{ transform: "translateY(16px) scale(.97)" }, { transform: "none" }], { duration: 480, easing: SPRING }).finished.then(() => zy.show(true)); }
		else zy.show(true);
	};
	w.__mkFixer = fixer;
	// ---- the tabs' marks: everything on a tab that needs attention, as a list of kinds, each [mark, words, fix];
	// a red ⚠ for what's wrong, a green ? for a choice to make. The tooltip lists each kind with its count; a click
	// with one kind goes to its fix, with several opens a menu of them
	// (for testing only: a kind more on Audio and Video and on BIOS, so every tab can show several)
	const TEST_ISSUES = {
		av: [{ name: "Broken Song.mp3", why: "The file is damaged and cannot be read." }],
		bios: [{ name: "scph5501.bin", why: "Does not match a known version: PlayStation games may not start with it." }],
	};
	const samplesIn = () => DEMO && (zApp.state.av.items.music.some((x) => x.name === "Beck - Morning Phase"));
	const pl = (n, one, many) => n + " " + (n === 1 ? one : many);
	const issuesOf = (tab) => {
		const L = [];
		if (tab === "games") {
			const st = (({ cant: zApp.cantAdd().length, dups: [...new Set([...duplicates().keys()].map((id) => { const x = addable().find((y) => y.id === id); return x ? x.tag + "|" + x.name.toLowerCase() : id; }))].length, repl: addable().filter((x) => x.card === "different").length }));
			const bios = Object.values(gameStatus(false)).filter((l) => l.some((x) => x[0] === "bios")).length;
			if (st.cant) L.push(["warn", pl(st.cant, "file cannot be added", "files cannot be added"), () => fixer((zApp.cantAdd().map((x) => ({ name: x.name || x.path || '', why: x.why || x.warn || '' }))))]);
			if (bios) L.push(["warn", pl(bios, "game needs a missing BIOS", "games need a missing BIOS"), () => setTimeout(() => selectTab("bios"), 0)]);
			if (st.dups) L.push(["choose", pl(st.dups, "duplicate game", "duplicate games"), () => listShow(false, "dup")]);
			if (st.repl) L.push(["choose", pl(st.repl, "game will replace a different version", "games will replace a different version"), () => listShow(false, "repl")]);
			// the SD card's games: a sheet's missing file, .m3u problems (each once: on every disc's row)
			const cp = ((() => { const s = new Set(); let miss = 0; for (const x of zApp.state.games.cardGames || []) { if (zApp.hasProb(x)) miss++; if (x.tag !== "SCUMMVM") for (const p of x.problems || []) s.add(p.kind + "|" + p.folder + "|" + (p.file || p.game)); } return { miss, m3u: s.size }; })());
			if (cp.miss + cp.m3u) L.push(["warn", pl(cp.miss + cp.m3u, "problem on the SD card", "problems on the SD card"), () => fixer()]);
		} else if (tab === "av") {
			const wont = (zApp.AV_KINDS.reduce((n, k) => n + zApp.avWont(k).length, 0));
			if (wont) L.push(["warn", pl(wont, "unsupported file", "unsupported files"), () => listShow(true, "bad")]);
			if (TEST_ISSUES.av.length && samplesIn()) L.push(["warn", pl(TEST_ISSUES.av.length, "corrupted file", "corrupted files"), () => fixer(TEST_ISSUES.av)]);
		} else if (tab === "bios") {
			const txt = (d.getElementById("bios-sum") || {}).textContent || "", n = +((txt.match(/(\d+) missing/) || [])[1] || 0);
			const open = () => setTimeout(() => selectTab("bios"), 0);
			if (n) L.push(["warn", pl(n, "missing BIOS file", "missing BIOS files"), open]);
			if (TEST_ISSUES.bios.length && samplesIn()) L.push(["warn", pl(TEST_ISSUES.bios.length, "unrecognized BIOS file", "unrecognized BIOS files"), open]);
		} else if (tab === "media") {
			if (art.ask.size) L.push(["choose", pl(art.ask.size, "album with multiple cover matches", "albums with multiple cover matches"), () => { selectTab("media"); setTimeout(() => { const run = d.getElementById("mk-mcrun"); if (run && !run.querySelector(".mk-lk")) pickAll("album", run); const c = d.getElementById("mk-mchoose"); if (c) c.scrollIntoView({ block: "start", behavior: stillMo() ? "auto" : "smooth" }); }, 50); }]);
			if (pst.ask.length) L.push(["choose", pl(pst.ask.length, "video with multiple matches", "videos with multiple matches"), () => { selectTab("media"); setTimeout(() => { const run = d.getElementById("mk-mcrun"); if (run && !run.querySelector(".mk-lk")) pickAll("video", run); const c = d.getElementById("mk-mchoose"); if (c) c.scrollIntoView({ block: "start", behavior: stillMo() ? "auto" : "smooth" }); }, 50); }]);
		}
		return L;
	};
	const tabKey = (t) => ({ "src-files": "games", "src-av": "av", "src-bios": "bios", "src-media": "media" })[t.id] || null;
	const markTip = (list) => list.map((x) => x[1]).join("\n") + (list.length === 1 ? "\nClick to fix" : "\nClick for options");
	// a mark comes in: the tab widens to make room, then the mark grows in; it goes: it shrinks out, then the tab narrows
	const stillMo = () => w.matchMedia("(prefers-reduced-motion: reduce)").matches;
	// one spring for every small motion: a little inertia, about 9% past the mark, then settling (none with reduced motion)
	const mkSpring = (z, wn) => { const wd = wn * Math.sqrt(1 - z * z), pts = []; for (let i = 0; i <= 60; i++) { const t = i / 60; pts.push((1 - Math.exp(-z * wn * t) * (Math.cos(wd * t) + (z * wn / wd) * Math.sin(wd * t))).toFixed(4)); } pts[60] = "1"; return "linear(" + pts.join(", ") + ")"; };
	const SPRING = mkSpring(0.6, 8.5);
	// longer moves jiggle more: past about 20 px the spring loosens, until by about 120 px it swings back and forth a few times
	// (by 280 px: +20, -10, +5, -2.5, +1.3%..., each swing half the last), its time growing with it
	const LOOSE = new Map();
	// a long move's swings, shaped directly: it runs a1 past the mark, each swing back q times the last, h swings in all,
	// ending exactly on the mark (a plain spring can't swing four times each way without first overshooting by half)
	const mkJiggle = (a1, q, h) => { const om = (h + 0.5) * Math.PI, t1 = Math.PI / om, pts = []; for (let i = 0; i <= 120; i++) { const t = i / 120, a = t < t1 ? Math.exp(Math.log(a1) * t / t1) : a1 * Math.pow(q, (t - t1) / t1); pts.push((1 - a * Math.cos(om * t)).toFixed(4)); } pts[0] = "0"; pts[120] = "1"; return "linear(" + pts.join(", ") + ")"; };
	d.documentElement.style.setProperty("--mk-jiggle", mkJiggle(0.2, 0.5, 9));
	// (soft: lists opening and closing, and their rows moving up and down, swing a third as far)
	const springFor = (px, soft) => { const t = Math.round(Math.min(1, Math.max(0, (px - 20) / 100)) * 10) / 10, f = soft === true ? 0.33 : soft || 1, key = t + "|" + f; if (!LOOSE.has(key)) LOOSE.set(key, mkJiggle((0.095 + 0.105 * t) * f, 0.15 + 0.35 * t, Math.round(1 + 8 * t))); return [LOOSE.get(key), t]; };
	const vertical = (kf) => Array.isArray(kf) && kf.some((k) => "height" in k || /translateY/.test(k.transform || ""));
	// how far a set of keyframes travels: sizes, margins, and moves in its transforms
	const kfDist = (kf) => {
		if (!Array.isArray(kf) || kf.length < 2) return 0;
		const a = kf[0], b = kf[kf.length - 1]; let m = 0;
		for (const k of ["width", "height", "marginRight", "maxWidth"]) if (k in a && k in b) m = Math.max(m, Math.abs(parseFloat(a[k]) - parseFloat(b[k])) || 0);
		const mv = (t) => { const r = /translate([XY]?)\(([^)]*)\)/.exec(t || ""); if (!r) return [0, 0]; const n = r[2].split(",").map((x) => x.trim().endsWith("px") ? parseFloat(x) : 0); return r[1] === "Y" ? [0, n[0] || 0] : [n[0] || 0, r[1] === "X" ? 0 : n[1] || 0]; };
		const [ax, ay] = mv(a.transform), [bx, by] = mv(b.transform);
		return Math.max(m, Math.hypot(ax - bx, ay - by));
	};
	d.documentElement.style.setProperty("--mk-spring", SPRING);
	// (set below, once the full four-swing curve exists: for the CSS folds, which are long moves)
	// its own width, as nothing is easing or folding it: an unseen copy beside it, measured and taken away
	const trueWidth = (t) => {
		const c = t.cloneNode(true); c.removeAttribute("id"); c.querySelectorAll("[id]").forEach((x) => x.removeAttribute("id"));
		c.setAttribute("aria-hidden", "true");
		Object.assign(c.style, { position: "absolute", visibility: "hidden", pointerEvents: "none", width: "auto", maxWidth: "none", transition: "none", animation: "none" });
		t.after(c); const v = c.getBoundingClientRect().width; c.remove(); return v;
	};
	// (it starts from the width shown and heads for its true width: measured as shown, a width still easing or folding
	// was taken for the real one, and it snapped at the end. A fold still going only trims it while it runs.)
	const widthEase = (t, change, ms = 380, ease = SPRING, ov = "hidden") => {
		const from = t.getBoundingClientRect().width;
		change();
		t.getAnimations().forEach((x) => { if (x.id === "mk-wease") x.cancel(); });
		const folding = t.getAnimations().some((x) => x.transitionProperty === "max-width" && x.playState === "running");
		const to = folding || getComputedStyle(t).maxWidth !== "none" ? trueWidth(t) : t.getBoundingClientRect().width;
		if (stillMo() || Math.abs(from - to) < 1) return;
		t.style.overflow = ov;
		const an = t.animate([{ width: from + "px" }, { width: to + "px" }], { id: "mk-wease", duration: ms, easing: ease });
		an.onfinish = an.oncancel = () => { t.style.overflow = ""; };
	};
	// new words in place of old: the old scroll up and out, the new rise in on the spring, the width eases between them
	// (the element keeps its words in data-text, so a check on its words isn't fooled mid-swap)
	// the handheld screen: its glide (the picked handheld growing into the large view, the others sliding into the strip,
	// and back) and its words fading in, on the spring. (In the app: HH_EASE and HH_MS, and the fade's easing.)
	{
		const HH_EASE = "cubic-bezier(.22, .9, .25, 1)", own = w.Element.prototype.animate;
		w.Element.prototype.animate = function (kf, o) {
			if (o && typeof o === "object" && !stillMo() && this.closest && this.closest('section[data-step="device"]')) {
				if (o.easing === HH_EASE) o = { ...o, easing: SPRING, duration: 640 };
				else if (o.easing === "ease-out" && Array.isArray(kf) && kf[0] && kf[0].opacity === 0) o = { ...o, easing: SPRING, duration: 460 };
			}
			// the handheld screen's glides, as set with the maintainer on sliders (2026-12-20): 7.5 px of the move past the mark,
			// eight half-swings, each 51% of the last, over 1.8 times the glide's length (a swing measured as a share of the
			// move overshot by 50-60 px there)
			if (o && typeof o === "object" && o.easing === SPRING && this.closest && this.closest('section[data-step="device"]')) {
				const far = kfDist(kf); if (far > 20) o = { ...o, easing: mkJiggle(Math.min(0.095, 7.5 / far), 0.51, 8), duration: Math.round((o.duration || 400) * 1.8) };
				return own.call(this, kf, o);
			}
			if (o && typeof o === "object" && o.easing === SPRING) { const [ez, t] = springFor(kfDist(kf), vertical(kf)); if (t > 0) o = { ...o, easing: ez, duration: Math.round((o.duration || 400) * (1 + 1.6 * t)) }; }
			return own.call(this, kf, o);
		};
		// the app ends its moving state on a timer (HH_MS); the springs run longer, so it's held until the last glide has settled
		// (otherwise the tile under the pointer lifts mid-swing). In the app: wait on the glides' own ends, not a timer.
		const root = d.documentElement; let holding = false;
		new MutationObserver(() => {
			if (holding || root.classList.contains("hh-moving")) return;
			const sec = d.querySelector('section[data-step="device"]'); if (!sec) return;
			const glides = sec.getAnimations({ subtree: true }).filter((a) => a.playState === "running" && !a.transitionProperty);
			if (!glides.length) return;
			holding = true; root.classList.add("hh-moving");
			Promise.allSettled(glides.map((a) => a.finished)).then(() => { root.classList.remove("hh-moving"); holding = false; });
		}).observe(root, { attributes: true, attributeFilter: ["class"] });
		// another handheld picked while one is shown large: the old picture fades out where it was while the new one grows
		const go = w.handheldGo;
		if (go) w.handheldGo = function (id) {
			const hero = d.getElementById("hero"), shot = d.getElementById("hero-shot");
			const swap = !stillMo() && id && hero && !hero.hidden && shot && id !== zApp.state.device;
			let ghost = null;
			if (swap) {
				const r = shot.getBoundingClientRect();
				ghost = shot.cloneNode(true); ghost.removeAttribute("id"); ghost.querySelectorAll("[id]").forEach((x) => x.removeAttribute("id"));
				Object.assign(ghost.style, { position: "fixed", left: r.left + "px", top: r.top + "px", width: r.width + "px", height: r.height + "px", margin: "0", pointerEvents: "none", zIndex: "5" });
				d.body.append(ghost);
			}
			const out = go.apply(this, arguments);
			if (ghost) ghost.animate([{ opacity: 1, transform: "none" }, { opacity: 0, transform: "scale(.94)" }], { duration: 260, easing: "ease-in", fill: "forwards" }).onfinish = () => ghost.remove();
			return out;
		};
	}
	const textSwap = (n, t) => {
		if (n.dataset.text === t) return;
		const had = n.dataset.text !== undefined, was = n.dataset.text; n.dataset.text = t;
		if (!had || stillMo() || !n.getClientRects().length) { sayText(n, t); return; }
		// (a swap still going: the width as shown is where this one starts; the last one's width easing is ended
		// before the real width is measured, or it holds the line at its old width and the line snaps when it ends)
		const w0 = n.getBoundingClientRect().width;
		n.getAnimations().forEach((x) => { if (x.id === "mk-swap") x.cancel(); });
		const old = d.createElement("span"), nu = d.createElement("span");
		old.className = "mk-swap-old"; sayText(old, was); nu.className = "mk-swap-new"; sayText(nu, t);
		n.replaceChildren(nu, old);
		const w1 = n.getBoundingClientRect().width;
		n.classList.add("mk-swapping");
		old.animate([{ transform: "none", opacity: 1 }, { transform: "translateY(-100%)", opacity: 0 }], { duration: 260, easing: "ease-in", fill: "forwards" }).onfinish = () => old.remove();
		const up = nu.animate([{ transform: "translateY(100%)", opacity: 0 }, { transform: "none", opacity: 1 }], { duration: 520, delay: 90, easing: SPRING, fill: "backwards" });
		if (Math.abs(w1 - w0) > 1) n.animate([{ width: w0 + "px" }, { width: w1 + "px" }], { id: "mk-swap", duration: 560, easing: SPRING });
		const ends = [up.finished]; n.getAnimations().forEach((x) => { if (x.id === "mk-swap") ends.push(x.finished); });
		Promise.allSettled(ends).then(() => { if (n.dataset.text !== t) return; sayText(n, t); if (!n.getAnimations().some((x) => x.id === "mk-swap")) n.classList.remove("mk-swapping"); });
	};
	// any field whose words change its size eases from its old size to its new one (sizes kept from the last frame;
	// none while the window itself is resizing, or while something else is already animating its size)
	{
		const FIELDS = "#bottom button, #bottom .note, #mk-czhint, #gt-tools > button, #gt-tools > .gt-view button, #src-row .src-btn, .sys-count, #mk-cza-name, .mk-dlc, .mk-cza-s, .sec-total";
		const last = new WeakMap(); let vw = w.innerWidth, vh = w.innerHeight;
		// its edges as laid out, unmoved by a press (a pressed button is drawn 2% smaller, which moved both edges)
		const edges = (e) => { let x = 0, n = e; while (n) { x += n.offsetLeft; n = n.offsetParent; } return [x, x + e.offsetWidth]; };
		// (the fields found again only after elements are added or removed: a search of the whole page each frame was
		// half a core with thousands of games listed)
		let fields = null;
		const keep = () => { if (w.innerWidth !== vw || w.innerHeight !== vh) { vw = w.innerWidth; vh = w.innerHeight; } if (!fields) fields = [...d.querySelectorAll(FIELDS)]; for (const e of fields) { const r = e.getBoundingClientRect(); if (r.width) last.set(e, [r.width, r.height, vw, vh, ...edges(e)]); } w.requestAnimationFrame(keep); };
		w.requestAnimationFrame(keep);
		// (another sizing animation of its own, not this watcher's: left alone)
		// a field's own inline styles from before an ease of ours, put back when it ends
		const own = new WeakMap();
		const letGo = (e) => { const o = own.get(e); if (!o) return; own.delete(e); [e.style.overflow, e.style.justifyContent, e.style.textAlign, e.style.whiteSpace, e.style.boxSizing] = o; };
		// lines its words take
		const lines = (e) => { const g = d.createRange(); g.selectNodeContents(e); let n = 0, y = -1e9; for (const q of [...g.getClientRects()].filter((q) => q.width).sort((a, b) => a.top - b.top)) if (q.top - y > q.height / 2) { n++; y = q.top; } return n; };
		const sizing = (e) => e.getAnimations().some((a) => a.id !== "mk-field" && a.effect?.getKeyframes?.().some((k) => "width" in k || "height" in k || "maxWidth" in k));
		new MutationObserver((ms) => {
			if (ms.some((m) => m.type === "childList")) fields = null;
			if (stillMo()) return;
			const hit = new Set();
			for (const m of ms) {
				const t = m.target.nodeType === 1 ? m.target : m.target.parentElement; const f = t?.closest?.(FIELDS); if (!f) continue;
				// (and the fields beside it: new words in one can make its neighbor rewrap)
				const g = f.closest("#bottom, #gt-tools, #src-row, section") || f.parentElement;
				for (const x of g.querySelectorAll(FIELDS)) hit.add(x);
			}
			for (const e of hit) {
				let was = last.get(e); if (!was || was[2] !== w.innerWidth || was[3] !== w.innerHeight || sizing(e)) continue;
				// its last change still easing: it starts from the size shown, and its real size is measured with that lifted
				const mine = e.getAnimations().filter((a) => a.id === "mk-field");
				// (its own styles back at once, not when the cut-short ease's event comes: a later one, saving them first,
				// had saved the ease's own and put those back at its end, which left the note clipped on one line for good)
				if (mine.length) { const q = e.getBoundingClientRect(); was = [q.width, q.height, was[2], was[3]]; mine.forEach((a) => { a.onfinish = a.oncancel = null; a.cancel(); }); letGo(e); }
				const r = e.getBoundingClientRect(); if (!r.width) continue;
				let dw = Math.abs(r.width - was[0]) > 1; const dh = Math.abs(r.height - was[1]) > 1;
				// words on more than one line at the new size: its height eases, not its width (at each width between,
				// the words fell onto other lines)
				if (dw && lines(e) > 1) dw = false;
				if (!dw && !dh) { last.set(e, [r.width, r.height, w.innerWidth, w.innerHeight, ...edges(e)]); continue; }
				const k0 = {}, k1 = {};
				if (dw) { k0.width = was[0] + "px"; k1.width = r.width + "px"; }
				if (dh) { k0.height = was[1] + "px"; k1.height = r.height + "px"; }
				own.set(e, [e.style.overflow, e.style.justifyContent, e.style.textAlign, e.style.whiteSpace, e.style.boxSizing]);
				e.style.overflow = "hidden";
				// the sizes eased are its outer ones, as measured: a field sized by its content (the Computer | Card
				// toggle's buttons) took them as its inner width, its padding added on top, so it eased 20px too wide
				// and snapped back at the end
				e.style.boxSizing = "border-box";
				// (and its words on one line while its width eases: narrower than its words for a moment, the footer's note
				// took another line and gave it back, each swing, the footer growing and shrinking with it)
				if (dw) e.style.whiteSpace = "nowrap";
				// its words pinned to the edge that stays put while it eases (centered, they rode with its middle: half the
				// change, and every swing); at rest they fill it, so letting go of the pin moves nothing
				if (dw && was[4] !== undefined) {
					const [l1, r1] = edges(e);
					const still = Math.abs(r1 - was[5]) < 1.5 ? "end" : Math.abs(l1 - was[4]) < 1.5 ? "start" : "";
					if (still) { e.style.justifyContent = "flex-" + still; e.style.textAlign = still; }
				}
				const an = e.animate([k0, k1], { id: "mk-field", duration: 460, easing: SPRING });
				an.onfinish = an.oncancel = () => letGo(e);
				last.set(e, [r.width, r.height, w.innerWidth, w.innerHeight, ...edges(e)]);
			}
		}).observe(d.body, { subtree: true, childList: true, characterData: true });
	}
	const markIn = (t, m, place) => {
		widthEase(t, place);
		if (!stillMo()) m.animate([{ opacity: 0, transform: "scale(.3)" }, { opacity: 1, transform: "scale(1)" }], { duration: 480, delay: 140, easing: SPRING, fill: "backwards" });
	};
	const markOut = (t, m) => {
		if (m.classList.contains("mk-going")) return;
		m.classList.add("mk-going");
		if (stillMo()) { widthEase(t, () => m.remove()); return; }
		const an = m.animate([{ opacity: 1, transform: "scale(1)" }, { opacity: 0, transform: "scale(.3)" }], { duration: 160, easing: "ease-in", fill: "forwards" });
		an.onfinish = () => widthEase(t, () => m.remove());
	};
	const tabMarks = () => {
		for (const t of d.querySelectorAll(".src-btn")) {
			const key = tabKey(t); if (!key) continue;
			const L = issuesOf(key);
			for (const [cls, kind, sym] of [["mk-warnmk", "warn", "⚠"], ["mk-choosemk", "choose", "?"]]) {
				const list = L.filter((x) => x[0] === kind);
				let m = t.querySelector("." + cls + ":not(.mk-going)");
				if (!list.length) { if (m) markOut(t, m); continue; }
				if (!m) { m = d.createElement("span"); m.className = cls; m.textContent = sym; markIn(t, m, () => { const c = t.querySelector(".mk-caret"); if (c) c.before(m); else t.append(m); if (cls === "mk-warnmk" && t.querySelector(".mk-choosemk")) t.querySelector(".mk-choosemk").before(m); }); }
				const tip = markTip(list); if (m.dataset.tip !== tip) m.dataset.tip = tip;
			}
		}
	};
	setInterval(onChange(tabMarks), 400);
	d.addEventListener("click", (e) => {
		const m = e.target.closest && e.target.closest(".src-btn .mk-warnmk, .src-btn .mk-choosemk");
		if (!m) return;
		e.preventDefault(); e.stopPropagation();
		const t = m.closest(".src-btn"), list = issuesOf(tabKey(t)).filter((x) => x[0] === (m.classList.contains("mk-warnmk") ? "warn" : "choose"));
		if (!list.length) return;
		if (list.length === 1) { list[0][2](); return; }
		const r = m.getBoundingClientRect();
		cmShow(null, list.map((x) => [x[1] + " ›", x[2]]), r.left - 8, r.bottom + 6);
	}, true);

	{ const dv = d.getElementById("del-veil"); if (dv) dv.addEventListener("click", (e) => { if (e.target === dv) { const c = dv.querySelector("button:not(.go):not(.erase)"); if (c) c.click(); else dv.hidden = true; } }); }

	// ---- the Media pane as one table: a row and a switch per kind, then one set of controls
	const mediaPane = () => {
		const pop = d.getElementById("pop-media"), mp = d.getElementById("media-pane");
		if (!pop || !mp) return;
		if (!pop.classList.contains("mk-one")) {
			pop.classList.add("mk-one");
			const cols = mp.querySelector(".media-cols");
			cols.querySelector(".media-what").textContent = "On computer";
			const mh = d.createElement("span"); mh.className = "mk-miss"; mh.textContent = "Missing";
			cols.querySelector(".media-what").after(mh);
			cols.querySelector(".media-col-small").textContent = "Compress";
			for (const r of mp.querySelectorAll(".media-row:not(.media-cols)")) {
				const m = d.createElement("span"); m.className = "mk-miss"; m.dataset.miss = r.querySelector(".sw").dataset.media;
				r.querySelector(".media-what").after(m);
				if (!r.querySelector("select")) { const f = d.createElement("span"); f.className = "mk-fill"; r.append(f); }
			}
			d.getElementById("media-videos-name").textContent = "Game videos";
			d.getElementById("media-covers-name").textContent = "Game box art";
			// Album art's row
			const ar = d.createElement("div");
			ar.className = "media-row mk-artrow";
			ar.innerHTML = '<button class="sw" type="button" role="switch" id="mk-art-sw" aria-labelledby="mk-art-name"></button><span class="media-name" id="mk-art-name">Album art</span><span class="media-what" id="mk-art-have"></span><span class="mk-miss" id="mk-art-miss"></span><span class="mk-fill"></span>';
			mp.querySelector("#media-level-what").before(ar);
			const pr = d.createElement("div");
			pr.className = "media-row mk-pstrow";
			pr.innerHTML = '<button class="sw" type="button" role="switch" id="mk-pst-sw" aria-labelledby="mk-pst-name"></button><span class="media-name" id="mk-pst-name">Video posters</span><span class="media-what" id="mk-pst-have"></span><span class="mk-miss" id="mk-pst-miss"></span><span class="mk-fill"></span>';
			ar.after(pr);
			pr.querySelector("#mk-pst-sw").addEventListener("click", () => { pst.copy = !pst.copy; });
			ar.querySelector("#mk-art-sw").addEventListener("click", () => { art.copy = !art.copy; });
			// one set of controls under the table
			const f = d.createElement("div");
			f.className = "mk-mfoot";
			f.innerHTML = `<div class="dl-row dl-keep"><span>Existing art</span><span class="seg" role="group" aria-label="Existing art"><button type="button" data-mhow="missing" data-tip="Download only what's missing. Art you have is kept.">Keep</button><button type="button" data-mhow="all" data-tip="Download box art and album art again for everything selected. Where none is found, what you have stays.">Replace</button></span></div>
				<div class="dl-src mk-src"><span class="src-h">Download from</span> Box art: free box art library <span class="ii" data-tip="No account needed (libretro-thumbnails on GitHub).">ⓘ</span> · Album art: MusicBrainz, Cover Art Archive, Open Library <span class="ii" data-tip="No account needed. Albums by artist, album and number of songs, as the handheld's Album Art does; books by title and author. One lookup a second.">ⓘ</span> · Films and shows: <span class="mk-tmdb">TMDB</span><span class="ii" data-tip="Posters and details (title, year, genre, plot; a show's episode titles), looked up by name and year as Kodi does. No account needed. This product uses the TMDB API but is not endorsed or certified by TMDB.">ⓘ</span></div>
				<p class="dl-why mk-mwhy"></p><button type="button" class="link mk-pickall" hidden></button>
				<div class="mk-dlwhat"><span class="src-h">Download</span>
					<label data-tip="Source: libretro-thumbnails. No account needed."><input type="checkbox" data-dl="covers"> Box art <span class="mk-dln" data-dln="covers"></span></label>
					<label data-tip="Source: MusicBrainz and Cover Art Archive (albums), Open Library (audiobooks). No account needed."><input type="checkbox" data-dl="album"> Album art <span class="mk-dln" data-dln="album"></span></label>
					<label data-tip="Source: TMDB, matched by name and year. No account needed. This product uses the TMDB API but is not endorsed or certified by TMDB."><input type="checkbox" data-dl="posters"> Video posters and details <span class="mk-dln" data-dln="posters"></span></label>
					<!-- Game videos and Game details (ScreenScraper, with a sign-in) come back once the app has its developer ID -->
					</div>
				<div class="dl-go mk-mgo"><span class="mk-kept"></span><span class="mk-slot"><button type="button" id="mk-mstop" hidden>Stop</button><button type="button" class="go" id="mk-mgo">Download Missing</button></span></div>`;
			mp.append(f);
			f.querySelector(".mk-kept").append(d.getElementById("dl-kept"));
			f.addEventListener("change", (e) => {
				const c = e.target.closest("[data-dl]"); if (!c) return;
				if (c.dataset.dl === "posters") pst.on = c.checked;
				else if (c.dataset.dl === "covers") (() => { zApp.state.games.art.on = (c.checked); zApp.renderDl() })();
				else { art.on = c.checked; if (!art.on) artStop(); }
				mediaDraw();
			});
			f.addEventListener("click", (e) => {
				const b = e.target.closest("button"); if (!b) return;
				if (b.classList.contains("mk-ss")) { toast("Would open ScreenScraper sign-in: needs the app's own developer registration first"); return; }
				if (b.dataset.mhow) { const how = b.dataset.mhow; art.how = how; (() => { zApp.state.games.art.how = (how); zApp.renderDl() })(); }
				else if (b.id === "mk-mgo") {
					zApp.popClose();
					const onlyPicks = !(zApp.state.games.art.on && zApp.artTodo().length) && !(art.on && wanted().length) && !(pst.on && vidWhats().some((x) => !pickedOf(x) && (oneMatch(x) || !looked(x))));
					if (onlyPicks) { const n = choices().length; toast("Nothing to download. " + n + (n === 1 ? " item needs" : " items need") + " a choice."); return; }
					dlStart();
					if ((zApp.state.games.art.on && zApp.artTodo().length)) d.getElementById("dl-go").click();
					if (art.on) { if (art.how === "all") art.redo = new Set(albums().map((a) => a.name)); artRun(); }
					if (pst.on) pstRun();
				} else if (b.classList.contains("mk-pickall")) { zApp.popClose(); pickAll(); return;
				} else if (b.id === "mk-mstop") { if (zApp.state.games.art.running) d.getElementById("dl-stop").click(); artStop(); art.redo.clear(); }
				mediaDraw();
			});
			// the games' box art switch is the download's too: one switch per kind

		}
		mediaDraw();
	};
	const mediaDraw = () => {
		const mp = d.getElementById("media-pane"); if (!mp || !mp.querySelector(".mk-artrow")) return;
		mp.hidden = false;
		const ga = (({ on: zApp.state.games.art.on, run: zApp.state.games.art.running, said: zApp.state.games.art.said, todo: zApp.artTodo().length, how: zApp.state.games.art.how }));
		const al = albums(), r = art.run, need = wanted().length;
		const have = al.filter((a) => artOfAlbum(a.name) === "tags" || art.got.has(a.name)).length, nf = al.filter((a) => art.miss.has(a.name));
		const set = (el, t) => { if (el && el.textContent !== t) el.textContent = t; };
		// a note that comes, goes or changes length: its height eases from the old to the new, the pane with it
		const setNote = (el, t) => {
			if (!el || el.textContent === t) return;
			const from = el.getBoundingClientRect().height;
			el.textContent = t;
			const to = el.getBoundingClientRect().height;
			if (from === to || w.matchMedia("(prefers-reduced-motion: reduce)").matches) return;
			el.animate([{ height: from + "px", opacity: from ? 1 : 0 }, { height: to + "px", opacity: to ? 1 : 0 }], { duration: 360, easing: SPRING });
		};
		set(mp.querySelector('[data-miss="details"]'), "–");
		const indexing = (!!(zApp.state.games.scanning || zApp.state.games.mediaLooking));
		set(mp.querySelector('[data-miss="covers"]'), indexing ? "…" : String(ga.todo));
		set(mp.querySelector('[data-miss="videos"]'), "–");
		const sw = mp.querySelector("#mk-art-sw"); sw.setAttribute("aria-checked", String(art.copy));
		mp.querySelector(".mk-artrow").classList.toggle("off", !art.copy);
		const cb = mp.querySelector('[data-dl="covers"]'), ca = mp.querySelector('[data-dl="album"]');
		cb.checked = !!ga.on; ca.checked = art.on;
		set(mp.querySelector('[data-dln="covers"]'), indexing ? "(…)" : "(" + ga.todo + ")");
		set(mp.querySelector('[data-dln="album"]'), "(" + (art.how === "all" ? al.length : need) + ")"); cb.disabled = ca.disabled = !!(r || ga.run);
		set(mp.querySelector("#mk-art-have"), al.length ? have + " of " + al.length : "No albums");
		set(mp.querySelector("#mk-art-miss"), String((art.how === "all" ? al.length : need) + art.ask.size));
		const how = art.how;
		for (const b of mp.querySelectorAll("[data-mhow]")) { b.setAttribute("aria-pressed", String(b.dataset.mhow === how)); b.disabled = !!(r || ga.run); }
		const vw = vidWhats(), vhave = vw.filter((x) => pickedOf(x)).length;
		const vtodo = vw.filter((x) => (how === "all" || !pickedOf(x)) && (!!oneMatch(x) || !looked(x)));
		const vmiss = how === "all" ? vw.length : vw.length - vhave, vneed = vtodo.length;
		pst.ask = vw.filter((x) => !pickedOf(x) && !oneMatch(x) && (matchesOf(x).length > 1)).map(qOf);
		mp.querySelector("#mk-pst-sw").setAttribute("aria-checked", String(pst.copy)); mp.querySelector(".mk-pstrow").classList.toggle("off", !pst.copy);
		set(mp.querySelector("#mk-pst-have"), vw.length ? vhave + " of " + vw.length : "No videos");
		set(mp.querySelector("#mk-pst-miss"), String(vmiss));
		const cp = mp.querySelector('[data-dl="posters"]'); cp.checked = pst.on; cp.disabled = !!(r || ga.run);
		set(mp.querySelector('[data-dln="posters"]'), "(" + vneed + ")");
		const total = (ga.on && !indexing ? ga.todo : 0) + (art.on ? (how === "all" ? al.length : need) : 0) + (pst.on ? vneed : 0);
		const busy = !!(r || ga.run);
		const go = mp.querySelector("#mk-mgo");
		go.hidden = busy; go.disabled = !total;
		set(go, total ? `Download Missing (${total})` : "Download Missing");
		mp.querySelector("#mk-mstop").hidden = !busy;
		{ const pk = mp.querySelector(".mk-pickall"), nc = choices().length; pk.hidden = busy || !nc; set(pk, nc === 1 ? "Choose match…" : "Choose " + nc + " matches…"); }
		setNote(mp.querySelector(".mk-mwhy"), busy ? "" : choices().length ? "Some items have multiple matches." : !ga.on && !art.on && !pst.on ? "Choose what to download." : indexing ? "Box art is available after indexing finishes." : total ? "" : nf.length ? `No album art found for ${nf.map((a) => a.name).join(", ")}. ZyperOS creates a cover for these.` : how === "missing" ? "Nothing missing. Choose Replace to download again." : "Choose what to download.");
	};
	setInterval(mediaPane, 300);

	// ---- games lists: a Status column after the name; ★ at the name's end; the › in a fixed slot; ⚠ by a system missing a BIOS file
	// each game's statuses besides Problem and Duplicate (which the app marks itself): [kind, icon, words]
	// (worked out once for the list as it is: the rows drawn as it scrolls ask again)
	const stMemo = { add: null, card: null };
	const stSig = (card) => { const g = zApp.state.games; return [card ? g.cardGames : g.scan, d.getElementById(card ? "ct-body" : "gt-body")?.dataset.key, biosMissing().map(([b]) => b.key).join()]; };
	const sameSig = (a, b) => a && a.length === b.length && a.every((x, i) => x === b[i]);
	const gameStatus = (card) => { const k = card ? "card" : "add", sig = stSig(card); if (!sameSig(stMemo[k]?.sig, sig)) stMemo[k] = { sig, o: gameStatus1(card) }; return stMemo[k].o; };
	const gameStatus1 = (card) => ((() => {
		const o = {}, gone = biosMissing(), miss = new Set(gone.map(([b]) => b.key));
		// (only a game that needs the missing file: a cartridge beside the system's disc games doesn't)
		const bios = (x) => miss.size && miss.has(zApp.biosNeedOf(x, gone)) ? [["bios", "⚠", zApp.SHELF_NAME[x.tag] + " BIOS missing: the game will not start until it's added"]] : [];
		if ((card)) {
			for (const x of zApp.state.games.cardGames || []) {
				const l = bios(x);
				if (/\.(cue|iso|gdi|ccd|cdi|toc)$/i.test(x.file) && !(x.missing && x.missing.length)) l.push(["could", "⇣", "Could be compressed to .chd, freeing space: Compress in its info"]);
				o[x.id] = l;
			}
		} else {
			// each game's Compressed, from what compressing makes of it (as its cell says): every game, drawn or not
			for (const x of addable()) {
				const l = bios(x);
				if (x.card === "different") l.push(["repl", "↻", "A different file of this name is on the card: copying replaces it"]);
				if (x.card === "same") l.push(["same", "✓", x.card_as ? "Already on the card as ." + x.card_as + ": not copied" : "Already on the card, the same file: not copied"]);
				const sv = x.card !== "same" && zApp.savingOf(x);
				if (sv) l.push(["make", "⇄", "Compressed before copying: " + zApp.size(sv.bytes) + " · " + sv.pct + "%"]);
				o[x.id] = l;
			}
		}
		return o; })());
	// demo games, so each status has an example: a duplicate, a different file on the card, one copied as it is; a card game that could be compressed
	if (DEMO) setInterval(() => ((() => {
		const sc = zApp.state.games.scan; if (!sc || !sc.games || sc.games.some((x) => x.name === "EarthBound (USA)")) return;
		const base = sc.games.find((x) => x.name === "Chrono Trigger (USA)"); if (!base) return;
		// (a new look with them, as the app's looks are replaced, never changed in place: what's kept by look starts again)
		const add = (o) => ({ ...structuredClone(base), ...o });
		zApp.state.games.scan = { ...sc, games: [...sc.games,
			add({ id: 100, name: "Chrono Trigger (USA)", path: "/Users/you/Games/SNES/Backups/Chrono Trigger (USA).sfc" }),
			add({ id: 101, name: "Mega Man X (USA)", path: "/Users/you/Games/SNES/Mega Man X (USA).sfc", bytes: 1572864, card: "different" }),
			add({ id: 102, name: "EarthBound (USA)", path: "/Users/you/Games/SNES/EarthBound (USA).sfc", bytes: 3145728, card: "new" })] };
		document.getElementById("gt-body").dataset.key = ""; zApp.render(); })()), 500);
	setInterval(() => ((() => { const g = zApp.state.games; if (!g.cardGames || g.cardGames.some((x) => x.name === "Sonic CD (USA)")) return;
		const l = g.cardGames.find((x) => /Lunar/.test(x.name)); if (!l) return;
		g.cardGames.push({ ...structuredClone(l), id: g.cardGames.length, name: "Sonic CD (USA)", file: "Sonic CD (USA).cue", bytes: 540e6, files: 35, missing: [] });
		zApp.render(); })()), 500);

	// searching Audio and Video reaches everything in the list: closed types open while searching (as closed systems do on Games), and the card's folders are searched inside
	(() => {{
		const orig = zApp.renderAvList;
		zApp.renderAvList = function () {
			const g = zApp.state.games, a = zApp.state.av, q = (g.search || "").trim().toLowerCase();
			if (!q) { if (a.mkShut) { a.shut = a.mkShut; a.mkShut = null; } return orig(); }
			if (!a.mkShut) { a.mkShut = new Set(a.shut); a.shut = new Set(); }
			if (g.view !== "card" || !a.card || !window.parent.__mkFileHitFrom) return orig();
			const full = a.card, hits = full.filter((x) => x.name.toLowerCase().includes(q) || window.parent.__mkFileHitFrom(x, q));
			if (!hits.length || hits.every((x) => x.name.toLowerCase().includes(q))) return orig();
			const s = g.search; a.card = hits; g.search = "";
			try { return orig(); } finally { a.card = full; g.search = s; }
		};
	}
})();
	// a plain click on the one selected game deselects it (Computer and Card); Shift and Command clicks as before
	(() => {{
		const a = zApp.chooseRow;
		zApp.chooseRow = function (id, e) { const g = zApp.state.games; if (!e.shiftKey && !e.metaKey && !e.ctrlKey && g.sel.size === 1 && g.sel.has(id)) { g.sel.clear(); g.anchor = null; return; } return a(id, e); };
		const b = zApp.chooseCardRow;
		zApp.chooseCardRow = function (k, e) { const g = zApp.state.games; if (!e.shiftKey && !e.metaKey && !e.ctrlKey && g.cardSel.size === 1 && g.cardSel.has(k)) { g.cardSel.clear(); g.cardAnchor = null; return; } return b(k, e); };
	}
})();
	// each tab gets a small caret, so it reads as something that opens
	setInterval(() => { for (const b of d.querySelectorAll(".src-row .src-btn:not(.src-extra)")) if (!b.querySelector(".mk-caret")) { const c = d.createElement("span"); c.className = "mk-caret"; c.textContent = "▾"; c.setAttribute("aria-hidden", "true"); b.append(c); } }, 500);
	let stSort = 0;
	// ---- the status filter: a chip for each status the list has, with how many; one chosen shows only those games
	const CHIPS = [["prob", "⚠", "Problems", ["prob", "bios"]], ["dup", "⧉", "Duplicates", ["dup"]], ["repl", "↻", "Replaces", ["repl"]], ["make", "⇄", "Compressed", ["make"]], ["could", "⇣", "Could be .chd", ["could"]], ["same", "✓", "Already on the card", ["same"]]];
	const AV_CHIPS = [["bad", "⚠", "Cannot play", ["bad"]], ["conv", "⇄", "Converts", ["conv"]]];
	const chip = { add: new Set(), card: new Set(), "add-av": new Set(), "card-av": new Set() };
	// which list the Filter is for: games or Audio and Video, on the computer or the card
	const isAv = () => zApp.state.av.kind === "audio" && !d.getElementById("av-table").hidden;
	const lkey = () => zApp.state.games.view + (isAv() ? "-av" : "");
	// (choosing what to copy in a migration: what is selected and what is left out, as they were when the filter was applied)
	const migPick = () => d.body.classList.contains("mig-pick");
	const SEL_CHIPS = [["sel", "✓", "Selected", ["sel"]], ["unsel", "–", "Left out", ["unsel"]]];
	let selWas = null, selV = 0;
	const chipsOf = (key) => key.endsWith("-av") ? AV_CHIPS : migPick() && key === "add" ? [...SEL_CHIPS, ...CHIPS] : CHIPS;
	// Audio and Video: every file's status, open or not: {track: [item, part, kinds]}
	const avKinds = (key) => key !== "add-av" ? {} : ((() => { const o = {};
		for (const k of zApp.AV_KINDS) for (const it of zApp.avItems(k)) for (const t of it.tracks) {
			const conv = !!t.wont && zApp.avConverts(t);
			o[zApp.avTrackKey(k, it, t)] = [zApp.avItemKey(k, it), k, t.wont ? [conv ? "conv" : "bad"] : []];
		}
		return o; })());
	const kindsOf = (key, now) => {
		if (key.endsWith("-av")) return avKinds(key);
		const all = allKinds(key === "card");
		if (key !== "add" || !migPick()) return all;
		const on = !now && selWas || zApp.state.games.on, o = {};
		for (const id in all) o[id] = [all[id][0], [...all[id][1], on.has(+id) ? "sel" : "unsel"]];
		return o;
	};
	// every game's statuses, open or not: {id: [tag, kinds]}
	const kMemo = { add: null, card: null };
	const allKinds = (card) => { const k = card ? "card" : "add", gs = gameStatus(card); if (kMemo[k]?.gs !== gs) kMemo[k] = { gs, o: allKinds1(card, gs) }; return kMemo[k].o; };
	const allKinds1 = (card, gs) => {
		const meta = card
			? (zApp.state.games.cardGames || []).map((x) => [x.id, x.tag, !!(x.missing && x.missing.length), ""])
			// (a duplicate as its ⧉ says: the same name on the same shelf, duplicates())
			: (() => { const dm = zApp.duplicates(); return addable().map((x) => [x.id, x.tag, false, dm.has(x.id) ? "dup" : ""]); })();
		const o = {};
		for (const [id, tag, prob, dup] of meta) {
			const k = (gs[id] || []).map((x) => x[0]);
			if (prob) k.push("prob");
			if (dup) k.push("dup");
			o[id] = [tag, k];
		}
		return o;
	};
	const fWant = (view) => chipsOf(view).filter((c) => chip[view].has(c[0])).flatMap((c) => c[3]);
	const kindsList = (v) => v.length === 3 ? v[2] : v[1];
	// one Filter button beside Find; its menu lists the statuses the list has, with how many; any chosen show only those games
	const chipBar = d.createElement("span");
	chipBar.className = "mk-filter";
	chipBar.innerHTML = `<button type="button" class="src-btn mk-fbtn" aria-haspopup="true"><svg viewBox="0 0 16 16" width="13" height="13" aria-hidden="true"><path d="M2 3h12l-4.6 5.4V13l-2.8 1.2V8.4z" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linejoin="round"/></svg><span class="mk-flabel">Filter</span><span class="mk-fn" hidden></span></button><button type="button" class="mk-fclear" aria-label="Show every game" title="Show every game" hidden>×</button><button type="button" class="src-btn mk-fbtn mk-gbtn" aria-label="Group by system"><svg viewBox="0 0 16 16" width="13" height="13" aria-hidden="true"><path d="M2 3.5h12M5 6.5h9M5 9h9M2 12h12" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round"/></svg></button>`;
	// Group by system, both games lists: on, games under their systems; off, one list
	chipBar.querySelector(".mk-gbtn").addEventListener("click", (e) => {
		e.stopPropagation();
		const g = zApp.state.games;
		g.group = !g.group;
		zApp.render(); drawChips();
	});
	const drawChips = () => {
		if (!d.getElementById("gt-tools")) return;
		if (!chipBar.isConnected) d.getElementById("gt-search").after(chipBar);
		const view = lkey(), C = chipsOf(view);
		const all = kindsOf(view);
		const have = new Set(C.filter((c) => Object.values(all).some((v) => kindsList(v).some((x) => c[3].includes(x)))).map((c) => c[0]));
		for (const k of [...chip[view]]) if (!have.has(k)) chip[view].delete(k);
		const on = C.filter((c) => chip[view].has(c[0]));
		const hid = !!d.getElementById("gt-hide-there")?.checked;
		const n = on.length + (hid ? 1 : 0);
		const label = n === 0 ? "Filter" : n === 1 && on.length === 1 ? on[0][1] + " " + on[0][2] : n === 1 ? "Not on the card" : "Filter · " + n;
		const l = chipBar.querySelector(".mk-flabel"); if (l.textContent !== label) l.textContent = label;
		{ const b = chipBar.querySelector(".mk-fbtn"), f = chipBar.querySelector(".mk-fn"); const tip = n ? "Filter: " + (n === 1 ? label : on.map((c) => c[2]).concat(hid ? ["Not on the card"] : []).join(", ")) : "Filter"; if (b.dataset.tip !== tip) { b.dataset.tip = tip; b.title = tip; } b.setAttribute("aria-label", tip); f.hidden = !n; if (f.textContent !== String(n)) f.textContent = n; }
		chipBar.querySelector(".mk-fbtn").classList.toggle("on", n > 0);
		chipBar.querySelector(".mk-fbtn").style.display = migPick() && view.endsWith("-av") ? "none" : "";
		chipBar.querySelector(".mk-fclear").hidden = !n;
		{ const b = chipBar.querySelector(".mk-gbtn"), on = !!zApp.state.games.group, tip = on ? "Show all games in one list, to sort them together" : "Group games by system";
			b.hidden = view.endsWith("-av"); b.classList.toggle("mk-gon", on); b.setAttribute("aria-pressed", String(on)); if (b.dataset.tip !== tip) b.dataset.tip = tip; }
	};
	const fOpenMenu = () => {
		const view = lkey(), C = chipsOf(view);
		const all = kindsOf(view, true);
		const ids = Object.keys(all);
		const count = (c) => ids.filter((id) => kindsList(all[id]).some((k) => c[3].includes(k))).length;
		const have = C.map((c) => [c, count(c)]).filter(([, n]) => n);
		const menu = d.createElement("div"); menu.className = "mv-menu mk-fmenu";
		const hideIn = d.getElementById("gt-hide-there"), hideTx = (d.getElementById("gt-hide-label")?.textContent || " Hide games already on the card").trim();
		menu.innerHTML = `<label class="mk-fopt mk-fhide"><input type="checkbox" data-hide ${hideIn?.checked ? "checked" : ""}><i>✓</i><span></span><b></b></label><div class="mk-fhead">Show only</div>` + (have.length ? have.map(([c, n]) => `<label class="mk-fopt mk-chip-${c[0]}"><input type="checkbox" data-chip="${c[0]}" ${chip[view].has(c[0]) ? "checked" : ""}><i>${c[1]}</i><span>${c[2]}</span><b>${n}</b></label>`).join("") : `<div class="mk-fnone">Nothing to filter: ${view.endsWith("-av") ? "every file plays" : "every game is fine"}.</div>`) + `<div class="mk-ffoot"><button type="button" class="mk-fall">Clear</button><button type="button" class="mk-fgo">Apply Filters</button></div>`;
		menu.querySelector(".mk-fhide span").textContent = hideTx;
		menu.addEventListener("click", (e) => e.stopPropagation());
		// choices take effect with Apply, which also closes the box; clicking elsewhere closes it unchanged
		const pick = new Set(chip[view]);
		let hidePick = !!hideIn?.checked;
		const allBtn = menu.querySelector(".mk-fall");
		menu.addEventListener("change", (e) => {
			if ("hide" in e.target.dataset) { hidePick = e.target.checked; allBtn.disabled = !pick.size && !hidePick; return; }
			const k = e.target.dataset.chip; if (!k) return;
			if (e.target.checked) pick.add(k); else pick.delete(k);
			allBtn.disabled = !pick.size && !hidePick;
		});
		allBtn.disabled = !pick.size && !hidePick;
		allBtn.addEventListener("click", () => { pick.clear(); hidePick = false; for (const x of menu.querySelectorAll("input")) x.checked = false; allBtn.disabled = true; });
		menu.querySelector(".mk-fgo").addEventListener("click", () => { chip[view] = pick; if (view === "add") { selWas = pick.has("sel") || pick.has("unsel") ? new Set(zApp.state.games.on) : null; selV++; } menu.remove(); if (hideIn && hideIn.checked !== hidePick) hideIn.click(); applyChoice(view); });
		// under the button, but not inside the Filter box: that clips what spills out of it, so it can slide shut beside
		// the search (addfiles.css, #gt-tools > .mk-filter), and the menu was cut to the button's own height
		const at = chipBar.querySelector(".mk-fbtn").getBoundingClientRect();
		menu.classList.add("mk-fmenu-out");
		menu.style.top = Math.round(at.bottom + 4) + "px";
		d.body.append(menu);
		// from the button's left edge, or where that runs past the window (a narrow one), its right edge on the button's
		const mw = menu.offsetWidth, vw = d.documentElement.clientWidth;
		menu.style.left = Math.round(at.left + mw + 8 > vw ? Math.max(8, at.right - mw) : at.left) + "px";
	};
	// (placed on the window: the page moving under it puts it away)
	d.addEventListener("scroll", (e) => { const m = d.querySelector(".mk-fmenu:not(.sx-sysm)"); if (m && !(e.target.nodeType === 1 && m.contains(e.target))) m.remove(); }, true);
	w.addEventListener("resize", () => d.querySelector(".mk-fmenu:not(.sx-sysm)")?.remove());
	const applyChoice = (view) => {
		if (view.endsWith("-av")) { drawChips(); chipFilter(); if (chip[view].size) avOpenMatches(view); return; }
		if (chip[view].size) {
			// open the systems that have some
			const want = fWant(view);
			const tags = [...new Set(Object.values(kindsOf(view)).filter(([, k]) => k.some((x) => want.includes(x))).map(([t]) => t))];
			((() => { const g = zApp.state.games; const s = g.view === "card" ? (g.cardOpen = g.cardOpen || new Set()) : g.open; for (const t of (tags)) s.add(t); for (const id of ["gt-body", "ct-body"]) { const b = document.getElementById(id); if (b) b.dataset.key = ""; } zApp.render(); })());
		}
		drawChips(); chipFilter();
	};
	chipBar.querySelector(".mk-fbtn").addEventListener("click", (e) => { e.stopPropagation(); const m = d.querySelector(".mk-fmenu:not(.sx-sysm)"); if (m) m.remove(); else fOpenMenu(); });
	chipBar.querySelector(".mk-fclear").addEventListener("click", (e) => { e.stopPropagation(); const view = lkey(); chip[view].clear(); d.querySelector(".mk-fmenu:not(.sx-sysm)")?.remove(); const hi = d.getElementById("gt-hide-there"); if (hi && hi.checked) hi.click(); applyChoice(view); });
	d.addEventListener("click", (e) => { if (!e.target.closest(".mk-filter, .mk-fmenu")) d.querySelector(".mk-fmenu:not(.sx-sysm)")?.remove(); });
	// Audio and Video: the folders (and their types) with a match open, so their files show
	const avOpenMatches = (view) => {
		const want = fWant(view), all = kindsOf(view);
		const items = new Set(), parts = new Set();
		for (const v of Object.values(all)) if (v[2].some((x) => want.includes(x))) { items.add(v[0]); parts.add(v[1]); }
		const body = d.getElementById("av-body");
		for (const r of body.querySelectorAll(":scope > .gt-group")) if (parts.has(r.dataset.avPart) && !r.classList.contains("open")) r.querySelector(".gt-name").click();
		setTimeout(() => {
			for (const r of body.querySelectorAll(":scope > .av-item")) if (items.has(r.dataset.avItem) && !(r.nextElementSibling && r.nextElementSibling.classList.contains("av-track"))) (r.querySelector(".gt-discs") || r.querySelector(".gt-name")).click();
			setTimeout(chipFilter, 350);
		}, 350);
	};
	const avFilter = (view) => {
		const body = d.getElementById("av-body"); if (!body) return;
		const want = fWant(view), all = kindsOf(view);
		const items = new Set(), parts = new Set();
		for (const v of Object.values(all)) if (v[2].some((x) => want.includes(x))) { items.add(v[0]); parts.add(v[1]); }
		for (const r of body.children) {
			let show = true;
			if (want.length) {
				if (r.dataset.avTrack) show = (all[r.dataset.avTrack]?.[2] || []).some((x) => want.includes(x));
				else if (r.dataset.avItem) show = items.has(r.dataset.avItem);
				else if (r.dataset.avPart) show = parts.has(r.dataset.avPart);
				else show = false;
			}
			r.style.display = show ? "" : "none";
		}
	};
	const chipFilter = () => {
		if (isAv()) { avFilter(lkey()); return; }
		// the games lists keep, as they're put in order, only the games the Filter wants (keepOf): every
		// game, drawn or not, and a system with none of them left out
		const g = zApp.state.games;
		const key = JSON.stringify([fWant("add"), fWant("card"), selV]);
		if (g.keepKey === key) return;
		g.keepKey = key;
		zApp.render();
	};
	{
		const g = zApp.state.games;
		// asked once per game as a list is put in order: what it's checked against, worked out once for
		// that pass (until the page's next task), not once per game
		const now = { add: null, card: null };
		const pass = (card) => { const k = card ? "card" : "add"; if (!now[k]) { now[k] = { kinds: allKinds(card), want: fWant(k) }; queueMicrotask(() => { now[k] = null; }); } return now[k]; };
		g.keepOf = (x, card) => { if (!chip[card ? "card" : "add"].size) return true; const p = pass(card); if (!p.want.length) return true; const k = p.kinds[x.id]; return !!k && (k[1].some((y) => p.want.includes(y)) || !card && !!selWas && p.want.includes(selWas.has(x.id) ? "sel" : "unsel")); };
		// a game's most pressing status, for the ⚠ sort (problems first)
		const RANK = { prob: 0, bios: 1, dup: 2, repl: 3, make: 4, could: 4, same: 5 };
		g.rankOf = (x, card) => { const k = pass(card).kinds[x.id]; return k ? Math.min(9, ...k[1].map((y) => RANK[y] ?? 9)) : 9; };
	}
	setInterval(onChange(drawChips), 400);
	const freeShort = () => {
		const f = d.getElementById("gt-free"); if (!f) return;
		for (const n of f.childNodes) if (n.nodeType === 3) {
			const m = n.textContent.match(/^\s*([\d.,]+\s*[KMGT]?B free)\s*(.+)$/);
			if (m) { f.dataset.full = n.textContent.trim(); n.textContent = m[1]; }
		}
		if (f.dataset.full) { const tip = f.dataset.full + " · Space on the SD card"; if (f.dataset.tip !== tip) f.dataset.tip = tip; }
	};
	setInterval(freeShort, 300);
	{ const f = d.getElementById("gt-free"); if (f) new w.MutationObserver(freeShort).observe(f, { childList: true, characterData: true, subtree: true }); }
	w.__mkAvFilter = () => { if (isAv()) avFilter(lkey()); };
	// one row between the tabs and the list: the two switches, Filter, Find, then the card's space at the right; Compress now beside Compression Settings in the footer
	// the footer's note: just what's selected (when it's copied is said above the list)
	{
		const note = d.getElementById("note");
		const trim = () => { const t = note.textContent, s = t.replace(/ · copied (after Review|once ZyperOS is installed)$/, ""); if (s !== t) note.textContent = s; tipCut(); };
		// cut short in a narrow window: its full words on hover
		const tipCut = () => { const tip = note.scrollWidth > note.clientWidth ? note.textContent : ""; if ((note.dataset.tip || "") !== tip) { if (tip) note.dataset.tip = tip; else delete note.dataset.tip; } };
		if (note) { trim(); new w.MutationObserver(trim).observe(note, { childList: true, characterData: true, subtree: true }); w.addEventListener("resize", tipCut); }
	}
	const oneRow = () => {
		const cz = d.getElementById("cz"), next = d.getElementById("next");
		const v = d.getElementById("games-view"), k = d.getElementById("list-kind");
		if (v && !v.title) v.title = "Showing files from";
		if (k && !k.title) k.title = "List";
		// (Next's tooltip, what the next page is for, is the app's own: app.js, PAGE_ASKS)
		// the Compressed heading explains itself
		for (const hd of d.querySelectorAll("#games-table .gt-head > *, #av-table .gt-head > *")) if (/^Compressed/.test(hd.textContent.trim()) && !hd.dataset.mkTip) { hd.dataset.mkTip = 1; hd.dataset.tip = "Size after compression, using the settings on the next page. Your original files are not changed."; hd.insertAdjacentHTML("beforeend", ` <span class="mk-hi">ⓘ</span>`); }
		// Options goes: the choices are the next page's; a short note says so, beside the switch
		const opt = d.getElementById("cz-opt");
		if (cz && opt && !cz.querySelector(".mk-czn")) { const n = d.createElement("span"); n.className = "mk-czn"; n.textContent = "Settings on the next page"; opt.after(n); const tx = cz.querySelector(".cz-tx"); if (tx) tx.dataset.tip = "Compress the selected games now, using the settings on the next page."; }
	};
	setInterval(onChange(oneRow), 400);
	const sortMark = () => { for (const x of d.querySelectorAll(".mk-nmenu")) { x.classList.toggle("on", !!stSort); x.querySelector(".mk-nm-by").textContent = stSort ? "Status " : ""; } };
	d.addEventListener("click", (e) => { if (!e.target.closest(".mk-nmenu")) d.querySelector(".mk-sortmenu")?.remove(); });
	const statusCols = () => {
		for (const body of [d.getElementById("gt-body"), d.getElementById("ct-body")]) {
			if (!body) continue;
			const table = body.closest(".gt") || body.parentElement;
			table.classList.add("mk-st");
			const head = table.querySelector(".gt-head");
			if (head && !head.querySelector(".mk-sth")) {
				const b = d.createElement("button"); b.type = "button"; b.className = "gt-sort mk-sth"; b.textContent = "⚠"; b.title = "Sort by status"; b.setAttribute("aria-label", "Status");
				b.addEventListener("click", (e) => { e.stopPropagation(); stSort = stSort === 1 ? 0 : 1; for (const x of d.querySelectorAll(".mk-sth")) x.classList.toggle("on", !!stSort); zApp.state.games.stSort = !!stSort; zApp.render(); });
				head.querySelector(".gt-sort").before(b);
			}
			const gs = gameStatus(body.id === "ct-body");
			for (const r of body.querySelectorAll(".gt-row.gt-game")) {
				let st = r.querySelector(":scope > .mk-stc");

				if (!st) { st = d.createElement("span"); st.className = "mk-stc"; r.querySelector(".gt-name").before(st); }
				for (const m of r.querySelectorAll(".gt-name > .gt-prob, .gt-name > .gt-dup")) {
					m.classList.add("mk-stm");
					if (m.classList.contains("gt-prob")) m.textContent = "⚠";
					else if (m.classList.contains("gt-dup")) { m.dataset.tip = m.title || "Duplicate?"; m.title = "Duplicate? " + (m.title || ""); m.textContent = "⧉"; }
					st.append(m);
				}
				// the row's statuses: one icon, the most important; every one of them on hover
				const id = body.id === "ct-body" ? r.dataset.cid : r.dataset.id;
				const list = (gs[id] || []).slice();
				if (st.querySelector(".gt-dup")) list.unshift(["dup", "⧉", "Duplicate? Another game of this name is in your folders"]);
				if (st.querySelector(".gt-prob")) list.unshift(["prob", "⚠", st.querySelector(".gt-prob").title || "Problem: click to see it"]);
				const rank = { prob: 0, bios: 1, dup: 2, repl: 3, make: 4, could: 4, same: 5 };
				list.sort((x, y) => rank[x[0]] - rank[y[0]]);
				const top = list[0];
				for (const m of st.querySelectorAll(".mk-sti")) m.remove();
				for (const m of st.querySelectorAll(".gt-prob, .gt-dup")) m.hidden = !top || (m.classList.contains("gt-prob") ? top[0] !== "prob" : top[0] !== "dup");
				if (top && top[0] !== "prob" && top[0] !== "dup") { const i = d.createElement("span"); i.className = "mk-sti mk-st-" + top[0]; i.textContent = top[1]; st.append(i); }
				st.title = list.map((x) => x[2]).join(" · ");
				st.dataset.kinds = list.map((x) => x[0]).join(" ");
				st.dataset.rank = top ? rank[top[0]] : 9;
			}
			// a system whose games have a status: said on its row, open or folded (from the games, not the rows shown)
			const card = body.id === "ct-body";
			const per = new Map();
			if (card) for (const x of (zApp.renderCardTable.all || [])) { if (x.missing && x.missing.length) { const c = per.get(x.tag) || { p: 0, d: 0 }; c.p++; per.set(x.tag, c); } }
			else { const dm = ([...duplicates().keys()]), all = addable(); for (const x of all) if (dm.includes(x.id)) { const c = per.get(x.tag) || { p: 0, d: 0 }; c.d++; per.set(x.tag, c); } }
			for (const g of body.querySelectorAll(".gt-group")) {
				const tag = g.dataset.group || g.dataset.cgroup, c = per.get(tag);
				let m = g.querySelector(".mk-gst");
				const text = c ? [c.p ? "⚠ " + c.p + (c.p === 1 ? " problem" : " problems") : "", c.d ? c.d + " duplicates?" : ""].filter(Boolean).join(" · ") : "";
				if (!text) { if (m) m.remove(); continue; }
				if (!m) { m = d.createElement("span"); m.className = "mk-gst"; m.title = "Games with issues. Sort by Status to show them first."; (g.querySelector(".mk-bios") || g.querySelector(".gt-title")).after(m); }
				if (m.textContent !== text) m.textContent = text;
			}
			// a system missing a BIOS file: ⚠ beside its name
			const miss = new Map(biosMissing().map(([b]) => [b.tag, b])), hit = new Map();
			if (miss.size) for (const x of card ? zApp.state.games.cardGames || [] : addable()) {
				const c = hit.get(x.tag) || [0, 0]; c[1]++; if ((gs[x.id] || []).some((l) => l[0] === "bios")) c[0]++; hit.set(x.tag, c);
			}
			for (const g of body.querySelectorAll(".gt-group")) {
				const tag = g.dataset.group || g.dataset.cgroup, b = miss.get(tag), [n, all] = hit.get(tag) || [0, 0];
				let m = g.querySelector(".mk-bios");
				if (!b || !n) { if (m) m.remove(); continue; }
				if (!m) {
					m = d.createElement("button"); m.type = "button"; m.className = "mk-bios";
					// (a migration has its own list of them; Add Files, its BIOS panel)
					m.addEventListener("click", (e) => { e.stopPropagation(); (w.zMigPick && d.querySelector('[data-duo-kind="other"]') || d.getElementById("src-bios")).click(); });
					g.querySelector(".gt-title").after(m);
					const s = g.querySelector(".mk-gst"); if (s) m.after(s);
				}
				const text = n === all ? "⚠ BIOS missing" : "⚠ " + n.toLocaleString() + (n === 1 ? " game needs a BIOS" : " games need a BIOS");
				if (m.textContent !== text) m.textContent = text;
				const off = w.zMigPick && w.zMigBios && w.zMigBios(b) === "off";
				m.title = "Missing BIOS for " + (zApp.SHELF_NAME[tag] || tag) + ": " + (b.names || []).join(", ") + ". " + (n === 1 ? "This game will not" : "These games will not") + " start without it. "
					+ (off ? "BIOS files are not selected. Click to select them." : w.zMigPick ? "It is not with the files you're migrating." : "Click to add it.");
			}
		}
		chipFilter();
	};
	// ---- opening and closing a system (or a game's discs, an album) is animated: new rows fade in and slide
	// down, rows that go fade out, the rows below glide to their places; only transform and opacity
	// (drawn by the graphics chip, no layout per frame), only rows on screen, none with reduced motion
	const listBodies = () => [d.getElementById("gt-body"), d.getElementById("ct-body"), d.querySelector("#av-table .gt-body") || d.getElementById("av-body")].filter(Boolean);
	// a row's own key, never its text (which changes as totals update): games, systems, and the Audio and Video parts, folders and files
	const rowKey = (r) => { const x = r.dataset; return x.cid ? "c" + x.cid : x.id ? "g" + x.id : x.group || x.cgroup ? "s" + (x.group || x.cgroup) : x.avPart ? "p" + x.avPart : x.avItem ? "i" + x.avItem : x.avTrack ? "t" + x.avTrack : x.cavPart ? "cp" + x.cavPart : x.cavItem ? "ci" + x.cavItem : x.path || "x" + (r.querySelector(".gt-title")?.textContent || ""); };
	d.addEventListener("click", (e) => {
		const t = e.target;
		if (!t.closest || t.closest(".gt-tick, input, .mk-bios, .row-i, .mk-dots")) return;
		const opener = t.closest(".gt-group, .gt-discs, #gt-fold");
		const body = opener && (opener.id === "gt-fold" ? d.getElementById("gt-body") : listBodies().find((b) => b.contains(opener)));
		if (!body || w.matchMedia("(prefers-reduced-motion: reduce)").matches) return;
		const view = body.getBoundingClientRect();
		const before = new Map();
		for (const r of body.querySelectorAll(".gt-row")) { const b = r.getBoundingClientRect(); if (b.bottom > view.top - 40 && b.top < view.bottom + 40) before.set(rowKey(r), { top: b.top, el: r }); }
		requestAnimationFrame(() => {
			const ease = "cubic-bezier(.2,.8,.3,1)", now = new Set();
			let k = 0;
			for (const r of body.querySelectorAll(".gt-row")) {
				const key = rowKey(r); now.add(key);
				const b = r.getBoundingClientRect();
				if (b.top > view.bottom + 40 || b.bottom < view.top - 40) continue;
				const was = before.get(key);
				if (was) { const dy = was.top - b.top; if (Math.abs(dy) > 0.5) r.animate([{ transform: `translateY(${dy}px)` }, { transform: "none" }], { duration: 380, easing: SPRING }); }
				else r.animate([{ opacity: 0, transform: "translateY(-8px)" }, { opacity: 1, transform: "none" }], { duration: 360, delay: Math.min(k++, 8) * 18, easing: SPRING, fill: "backwards" });
			}
			// rows that went: a picture of each fades out where it was
			const host = body.getBoundingClientRect();
			for (const [key, was] of before) {
				if (now.has(key) || was.el.isConnected) continue;
				const g = was.el;
				g.style.cssText += `;position:absolute;left:0;right:0;top:${was.top - host.top + body.scrollTop}px;pointer-events:none;z-index:0`;
				body.style.position ||= "relative";
				body.append(g);
				g.animate([{ opacity: 1, transform: "none" }, { opacity: 0, transform: "translateY(-6px)" }], { duration: 180, easing: "ease-out", fill: "forwards" }).onfinish = () => g.remove();
			}
		});
	}, true);

	// ---- .m3u: a Playlist section for a game that is one (each line checked), and Make .m3u… / Edit .m3u… for a disc game
	{
		const M3U_SYS = ["PSX", "Sega CD", "Saturn", "DC", "TG-16 CD", "Doom"];
		const DISC = /\.(cue|chd|iso|ccd|toc|gdi|cdi|pbp|mds|hive|wad)$/i;
		const made = new Map([["card|Final Fantasy VII (USA)", { lines: ["Disc 1.chd", "Disc 2.chd"], missing: ["Disc 2.chd"] }]]);
		// the demo's folders: what Make .m3u… offers beside a game
		const FOLDER = {
			"Final Fantasy VII (USA)": ["Final Fantasy VII (USA) (Disc 1).cue", "Final Fantasy VII (USA) (Disc 3).cue", "Final Fantasy VII (USA) (Disc 2).cue", "Final Fantasy VIII (USA) (Disc 1).cue", "Castlevania - Symphony of the Night (USA).cue"],
			"Castlevania - Symphony of the Night (USA)": ["Castlevania - Symphony of the Night (USA).cue", "Castlevania - Symphony of the Night (USA) (Track 2).cue", "Final Fantasy VII (USA) (Disc 1).cue"],
			"Lunar - The Silver Star (USA)": ["Lunar - The Silver Star (USA).cue", "Lunar - The Silver Star (USA) (Making Of).cue", "Snatcher (USA).cue"],
		};
		const discNo = (n) => { const m = n.match(/\((?:Disc|CD|Disk)\s*(\d+)\)/i); return m ? +m[1] : null; };
		const base = (n) => n.replace(/\s*\((?:Disc|CD|Disk)\s*\d+\)/i, "").replace(/\.[^.]+$/, "");
		const esc = (t) => String(t).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
		const sayIn = (t) => { const m = d.querySelector("#sheet .s-head .s-said"); if (m) { m.textContent = t; clearTimeout(sayIn.t); sayIn.t = setTimeout(() => { m.textContent = ""; }, 3000); } };
		const info = () => {
			const sh = d.getElementById("sheet"); if (!sh || !sh.querySelector("#sheet-name")) return null;
			const name = [...sh.querySelector("#sheet-name").childNodes].filter((n) => !(n.id === "s-fav")).map((n) => n.textContent).join("").trim();
			return { sh, name, sys: sh.querySelector(".s-eyebrow .gt-sys")?.textContent.trim(), ext: sh.querySelector(".s-eyebrow .s-vchip")?.textContent.trim(), card: d.querySelector('[data-view="card"]')?.getAttribute("aria-pressed") === "true" };
		};
		const PL_ICON = '<svg width="15" height="15" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round"><path d="M2 4h8M2 8h8M2 12h5"/><path d="M12 9v5M9.5 11.5h5"/></svg>';

		const decorate = () => {
			const g = info(); if (!g) return;
			g.key = (g.card ? "card|" : "comp|") + g.name;
			const is = g.ext === ".m3u", can = M3U_SYS.includes(g.sys) && (is || DISC.test("a" + g.ext));
			const icons = g.sh.querySelector(".s-icons");
			let b = icons && icons.querySelector(".mk-m3u-ico");
			if (icons && can && (!b || b.dataset.key !== g.key || b.dataset.made !== String(made.has(g.key)))) {
				if (b) b.remove();
				b = d.createElement("button"); b.dataset.key = g.key; b.type = "button"; b.className = "s-ico mk-m3u-ico"; b.dataset.for = g.name; b.dataset.made = String(made.has(g.key));
				b.innerHTML = PL_ICON; b.title = (is || made.has(g.key) ? "Edit .m3u…" : "Make .m3u…") + " · list this game's discs in order";
				b.addEventListener("click", () => openPane(info()));
				(icons.querySelector(".s-gap") || icons.lastChild).before(b);
			} else if (b && !can) b.remove();
			// the file's facts (Location, Type, Size…) in a section of their own, open at first
			const facts = g.sh.querySelector(".s-right > table.s-facts");
			if (facts) {
				const sec = d.createElement("details"); sec.className = "s-sec mk-facts"; sec.open = true;
				sec.innerHTML = "<summary>File info</summary>";
				facts.before(sec); sec.append(facts);
			}
			// every section in the column beside the pictures, so labels and values line up in one grid
			const right = g.sh.querySelector(".s-right"), top = g.sh.querySelector(".s-top");
			if (right && top) for (const x of [...top.parentElement.children]) if (x !== top && (x.matches("details.s-sec") || (x.tagName === "DIV" && !x.children.length && !x.textContent.trim()))) right.append(x);
			// the Playlist section, before Files
			const pl = made.get(g.key), have = g.sh.querySelector(".mk-pl");
			if (have && (!pl || have.dataset.for !== g.key || have.dataset.v !== JSON.stringify(pl))) have.remove();
			if (pl && !g.sh.querySelector(".mk-pl")) {
				const files = [...g.sh.querySelectorAll("details.s-sec")].find((x) => /^Files/.test(x.querySelector("summary").textContent));
				const sec = d.createElement("details"); sec.className = "s-sec mk-pl"; sec.open = true; sec.dataset.for = g.key; sec.dataset.v = JSON.stringify(pl);
				const bad = pl.lines.filter((l) => pl.missing.includes(l)).length;
				sec.innerHTML = `<summary>Playlist (${pl.lines.length})<span class="s-sa">${bad ? `<span class="mk-pl-bad">⚠ ${bad} missing</span>` : `<span class="mk-pl-ok">✓ every disc found</span>`}</span></summary>
					<div class="mk-pl-top"><span class="s-mono">${esc(g.name)}.m3u</span><button type="button" class="link mk-pl-raw">View as text</button><button type="button" class="link mk-pl-edit">Edit…</button></div>
					<ol class="mk-pl-list">${pl.lines.map((l) => `<li class="${pl.missing.includes(l) ? "bad" : ""}"><span class="s-mono">${esc(l)}</span><span class="mk-pl-st">${pl.missing.includes(l) ? "⚠ Missing" : "✓"}</span></li>`).join("")}</ol>
					<pre class="mk-pl-text" hidden>${esc(pl.lines.join("\n"))}</pre>`;
				sec.querySelector(".mk-pl-edit").addEventListener("click", () => openPane(info()));
				sec.querySelector(".mk-pl-raw").addEventListener("click", (e) => { const pre = sec.querySelector(".mk-pl-text"), ol = sec.querySelector(".mk-pl-list"); pre.hidden = !pre.hidden; ol.hidden = !pre.hidden; e.target.textContent = pre.hidden ? "View as text" : "View as list"; });
				(files || g.sh.querySelector(".s-scroll").lastChild).before(sec);
			}
		};
		const mo = new MutationObserver(() => { mo.disconnect(); try { decorate(); } finally { mo.observe(d.body, { childList: true, subtree: true }); } });
		mo.observe(d.body, { childList: true, subtree: true });

		// the pane: the folder's disc files, the obvious ones selected and in order; drag or ▲▼ to order; a name; Make
		const openPane = (g) => {
			if (!g) return;
			const old = d.querySelector(".mk-m3u"); if (old) old.remove();
			g.key = (g.card ? "card|" : "comp|") + g.name;
			const pl = g.order ? null : made.get(g.key);
			const folder = g.folder || FOLDER[g.name] || [g.name + g.ext];
			const stem = base(g.name + ".x");
			// selected: what the fixer hands over (a missing disc an empty slot, "\u0001N"), else an existing playlist's
			// lines, else the files sharing the title, by disc number
			let order = g.order ? [...g.order] : pl ? [...pl.lines] : folder.filter((f) => base(f) === stem).sort((a, b) => (discNo(a) ?? 0) - (discNo(b) ?? 0));
			if (!order.length) order = [folder[0]];
			const obvious = !pl && order.length > 1 && order.every((f) => f[0] === "\u0001" || discNo(f) != null);
			const gaps = () => order.filter((f) => f[0] === "\u0001").length;
			const pane = d.createElement("div"); pane.className = "mk-m3u";
			const draw = () => {
				const rest = [...new Set([...folder, ...(pl ? pl.lines : [])])].filter((f) => !order.includes(f) && f[0] !== "\u0001");
				const n = order.length - gaps();
				pane.innerHTML = `<div class="mk-m3u-card" role="dialog" aria-label="${pl ? "Edit" : "Make"} .m3u">
					<h3>${pl ? "Edit" : "Make"} .m3u</h3>
					<p class="mk-m3u-why">${g.card ? "Sets the disc order. The discs are moved into a hidden folder so the game appears once." : "Sets the disc order. Your files are not changed. The .m3u file is created on the SD card."}</p>
					<label class="mk-m3u-name">Name <input type="text" value="${esc(stem)}" spellcheck="false"><span>.m3u</span></label>
					<div class="mk-m3u-h">In the .m3u <span>${obvious ? "ordered by disc number" : "drag to order"}</span></div>
					<ol class="mk-m3u-ord">${order.map((f, i) => f[0] === "\u0001" ? `<li data-f="${esc(f)}" class="gap"><span class="mk-grip" aria-hidden="true"></span><span class="mk-n">${i + 1}</span><span class="mk-f">Disc ${esc(f.slice(1))} not found</span><button type="button" class="link mk-pick">Choose file…</button><button type="button" class="mk-rm" title="Take out">✕</button></li>` : `<li draggable="true" data-f="${esc(f)}" class="${pl && pl.missing.includes(f) ? "bad" : ""}"><span class="mk-grip" aria-hidden="true">⋮⋮</span><span class="mk-n">${i + 1}</span><span class="s-mono mk-f">${esc(f)}</span>${pl && pl.missing.includes(f) ? '<span class="mk-pl-st">⚠ Missing</span>' : ""}<button type="button" class="mk-up" title="Up" ${i ? "" : "disabled"}>▲</button><button type="button" class="mk-dn" title="Down" ${i < order.length - 1 ? "" : "disabled"}>▼</button><button type="button" class="mk-rm" title="Take out">✕</button></li>`).join("")}</ol>
					<div class="mk-m3u-h">Also in this folder</div>
					<ul class="mk-m3u-more">${rest.length ? rest.map((f) => `<li><label><input type="checkbox" data-add="${esc(f)}"><span class="s-mono">${esc(f)}</span></label></li>`).join("") : '<li class="mk-none">No other disc files.</li>'}</ul>
					<div class="mk-m3u-foot"><button type="button" class="btn mk-m3u-x">Cancel</button><button type="button" class="btn primary mk-m3u-go" ${n < 1 || gaps() ? "disabled" : ""}>${pl ? "Save .m3u" : "Make .m3u"} (${n} ${n === 1 ? "disc" : "discs"})</button></div>
				</div>`;
			};
			draw();
			const move = (f, to) => { const i = order.indexOf(f); order.splice(i, 1); order.splice(Math.max(0, Math.min(order.length, to)), 0, f); draw(); };
			pane.addEventListener("click", (e) => {
				const li = e.target.closest("li[data-f]"), f = li && li.dataset.f;
				if (e.target.closest(".mk-up")) move(f, order.indexOf(f) - 1);
				else if (e.target.closest(".mk-dn")) move(f, order.indexOf(f) + 1);
				else if (e.target.closest(".mk-rm")) { order = order.filter((x) => x !== f); draw(); }
				else if (e.target.closest(".mk-pick")) { toast("(mockup) the file picker opens here"); order[order.indexOf(f)] = stem + " (Disc " + f.slice(1) + ")" + (g.ext || ".cue"); draw(); }
				else if (e.target.closest(".mk-m3u-x") || e.target === pane) { pane.remove(); if (g.onCancel) g.onCancel(); }
				else if (e.target.closest(".mk-m3u-go")) {
					const nm = pane.querySelector(".mk-m3u-name input").value.trim() || stem;
					made.set(g.key, { lines: order.map((x) => (g.card ? "." + nm + "/" : "") + x.replace(/^\.[^/]+\//, "")), missing: pl ? pl.missing.filter((m) => order.includes(m)) : [] });
					pane.remove(); if (g.onDone) { g.onDone(nm, order); return; } decorate(); sayIn((pl ? "Saved " : "Made ") + nm + ".m3u · " + order.length + (order.length === 1 ? " disc" : " discs") + (g.card ? "" : " · written on the card when copying"));
				}
			});
			pane.addEventListener("change", (e) => { const f = e.target.dataset.add; if (f && e.target.checked) { order.push(f); draw(); } });
			let dragF = null;
			pane.addEventListener("dragstart", (e) => { const li = e.target.closest("li[data-f]"); if (li) { dragF = li.dataset.f; li.classList.add("drag"); e.dataTransfer.effectAllowed = "move"; } });
			pane.addEventListener("dragover", (e) => { if (dragF && e.target.closest(".mk-m3u-ord")) e.preventDefault(); });
			pane.addEventListener("drop", (e) => { const li = e.target.closest("li[data-f]"); if (!dragF || !li) return; e.preventDefault(); const r = li.getBoundingClientRect(); let to = order.indexOf(li.dataset.f) + (e.clientY > r.top + r.height / 2 ? 1 : 0); if (order.indexOf(dragF) < to) to--; move(dragF, to); dragF = null; });
			pane.addEventListener("dragend", () => { dragF = null; });
			d.addEventListener("keydown", function esc1(e) { if (e.key === "Escape" && pane.isConnected) { e.stopPropagation(); pane.remove(); d.removeEventListener("keydown", esc1, true); if (g.onCancel) g.onCancel(); } }, true);
			// (from the fixer: over its window, the whole page)
			if (g.onDone) { pane.classList.add("over"); d.body.append(pane); } else d.getElementById("sheet").append(pane);
			if (!stillMo()) pane.querySelector(".mk-m3u-card").animate([{ opacity: 0, transform: "translateY(8px) scale(.98)" }, { opacity: 1, transform: "none" }], { duration: 380, easing: SPRING });
			pane.querySelector(".mk-m3u-go").focus();
		};
		w.__mkM3u = openPane;
		decorate();
	}

	// ---- (4) every fold with a chevron opens and closes animated
	// a <details> (the sheet's sections, "files can't be added"): its body eases from 0 to its height and fades in; closing, the reverse, then it shuts
	const calm = () => w.matchMedia("(prefers-reduced-motion: reduce)").matches;
	d.addEventListener("click", (e) => {
		const sum = e.target.closest && e.target.closest("details > summary");
		if (!sum || calm() || e.target.closest("a, button:not(summary), input")) return;
		const det = sum.parentElement;
		e.preventDefault();
		const body = [...det.children].filter((c) => c !== sum);
		const ease = "cubic-bezier(.2,.8,.3,1)";
		// where it is now (mid-way if a click comes while it moves), and where it's going: the other way from its last aim
		const start = det.getBoundingClientRect().height;
		const opening = det.dataset.mkTo ? det.dataset.mkTo === "shut" : !det.open;
		for (const x of [det, ...body]) x.getAnimations().forEach((a) => { a.onfinish = null; a.cancel(); });
		det.dataset.mkTo = opening ? "open" : "shut";
		det.style.overflow = "hidden";
		det.open = true;
		const end = opening ? det.getBoundingClientRect().height : sum.getBoundingClientRect().height;
		const an = det.animate([{ height: start + "px" }, { height: end + "px" }], { duration: 380, easing: SPRING });
		for (const c of body) c.animate(opening ? [{ opacity: 0, transform: "translateY(-6px)" }, { opacity: 1, transform: "none" }] : [{ opacity: 1 }, { opacity: 0 }], { duration: opening ? 380 : 180, easing: opening ? SPRING : ease, fill: "forwards" });
		an.onfinish = () => {
			det.open = opening; det.style.overflow = ""; delete det.dataset.mkTo;
			for (const c of body) c.getAnimations().forEach((x) => x.cancel());
		};
	}, true);
	// the other folds redraw their rows (Compression's Audio and Video folders, the BIOS Optional list, "Why?"):
	// rows that come fade in and slide down, rows that go fade out, the rest glide to their places
	const ROWS = ".cpav-row, .cpav-sub, .bm-row, .bm-fold, .bm-h, #pop-bios .bios-row, #pop-bios li, .cant-row, .cant-head, .cant-files, .cant-file, .cant-fix";
	// a row matched to itself by what it is: the fold it's in (data-fold, as Review's "Can't be copied" rows have) and
	// its kind; failing that, its words without its buttons' (a Why? that turns to Hide is the same row). Matching by
	// the words alone took every "Fix on your computer" for one, and slid the row above from the clicked one's place
	const plain = (r) => { const c = r.cloneNode(true); for (const b of c.querySelectorAll("button")) b.remove(); return c.textContent.slice(0, 60); };
	const foldKey = (r) => r.dataset.czOpen || r.id || (r.closest("[data-fold]") ? r.closest("[data-fold]").dataset.fold + "|" + r.className.split(" ")[0]
		: r.className.split(" ")[0] + "|" + plain(r));
	d.addEventListener("click", (e) => {
		const t = e.target;
		const op = t.closest && t.closest("[data-cz-open], #bios-all, .cant-why");
		if (!op || calm()) return;
		const box = op.closest(".cpav, #pop-bios, .pop, #games-left, section") || op.parentElement.parentElement;
		const before = new Map();
		// (only rows drawn: a row hidden before the click measures 0, and flew in from there)
		for (const r of box.querySelectorAll(ROWS)) if (r.getClientRects().length) before.set(foldKey(r), { top: r.getBoundingClientRect().top, el: r });
		requestAnimationFrame(() => {
			const ease = "cubic-bezier(.2,.8,.3,1)", now = new Set(); let k = 0;
			for (const r of box.querySelectorAll(ROWS)) {
				const key = foldKey(r), was = before.get(key); now.add(key);
				const top = r.getBoundingClientRect().top;
				if (was) { const dy = was.top - top; if (Math.abs(dy) > 0.5) r.animate([{ transform: `translateY(${dy}px)` }, { transform: "none" }], { duration: 380, easing: SPRING }); }
				else r.animate([{ opacity: 0, transform: "translateY(-6px)" }, { opacity: 1, transform: "none" }], { duration: 360, delay: Math.min(k++, 8) * 18, easing: SPRING, fill: "backwards" });
			}
		});
	}, true);

	// ---- (2) the sheet's empty picture boxes are one line; a box that gets its picture eases open
	{
		// heights kept by game and picture, since the sheet may draw a new box when the picture comes
		const last = new Map(), easing = new WeakSet();
		const picKey = (el) => (d.querySelector("#sheet h2")?.textContent || "") + "|" + (el.closest(".s-pic")?.querySelector("figcaption")?.textContent.split(" ·")[0] || "");
		const ro = new ResizeObserver((ents) => {
			for (const en of ents) {
				const el = en.target, k = picKey(el), hgt = el.getBoundingClientRect().height, was = last.get(k);
				if (!el.isConnected) continue;
				last.set(k, hgt);
				if (was == null || easing.has(el) || Math.abs(was - hgt) < 2 || w.matchMedia("(prefers-reduced-motion: reduce)").matches) continue;
				easing.add(el);
				const an = el.animate([{ height: was + "px" }, { height: hgt + "px" }], { duration: 400, easing: SPRING });
				an.onfinish = an.oncancel = () => { easing.delete(el); last.set(k, el.getBoundingClientRect().height); };
			}
		});
		const watchPics = () => { for (const b of d.querySelectorAll("#sheet .s-pic-box")) if (!b.dataset.mkRo) { b.dataset.mkRo = 1; ro.observe(b); } };
		new MutationObserver(watchPics).observe(d.body, { childList: true, subtree: true });
		watchPics();
	}

	// ---- (2b) the game sheet's sections: one wholly below the pictures takes the sheet's whole width (the user,
	// 2026-12-21). One a section opening or closing moves below them, or back up beside them, widens or narrows on the
	// spring. Pulled left over the pictures' column, empty there, by a negative margin: one beside them keeps its place
	{
		const wide = new WeakMap();	// each section's pull, as last set
		const lay = (top) => {
			const left = top.querySelector(":scope > .s-left"), right = top.querySelector(":scope > .s-right");
			if (!left || !right || !left.getClientRects().length) return;
			const bottom = left.getBoundingClientRect().bottom, pull = right.getBoundingClientRect().left - left.getBoundingClientRect().left;
			const calm = w.matchMedia("(prefers-reduced-motion: reduce)").matches;
			for (const c of right.children) {
				if (!c.getClientRects().length) continue;
				const want = c.getBoundingClientRect().top - (parseFloat(c.style.marginTop) || 0) >= bottom + 1 ? pull : 0, was = wide.get(c) || 0;
				if (Math.abs(want - was) < 1) continue;
				wide.set(c, want);
				c.style.marginLeft = want ? -want + "px" : "";
				if (!calm && c.isConnected) c.animate([{ marginLeft: -was + "px" }, { marginLeft: -want + "px" }], { duration: 420, easing: SPRING });
			}
		};
		const seen = new WeakSet();
		// (laid out in the next frame, not inside the observer: a section widened there changes the height it watches, and
		// that is the browser's "ResizeObserver loop")
		const ro2 = new ResizeObserver((ents) => { const tops = new Set(ents.map((en) => en.target.closest(".s-top")).filter(Boolean)); w.requestAnimationFrame(() => tops.forEach(lay)); });
		const watch = () => { for (const top of d.querySelectorAll("#sheet .s-top")) if (!seen.has(top)) { seen.add(top); for (const k of top.children) ro2.observe(k); lay(top); } };
		new MutationObserver(watch).observe(d.body, { childList: true, subtree: true });
		watch();
	}

	// ---- Audio and Video: the Status column (⚠ won't play there, ⇄ converted, a green dot otherwise); folders and parts say what's inside
	{
		// the demo has nothing that won't play: a Menu Music folder for it, as one dropped there would be
		if (DEMO) setInterval(() => ((() => { if (zApp.state.av.items.menu.some((it) => it.name === "Arcade Loops") || !zApp.state.av.items.music.some((x) => x.name === "Beck - Morning Phase")) return;
			const src = "/Users/you/Music/Menu Loops";
			zApp.state.av.items.menu.push({ kind: "menu", source: src, name: "Arcade Loops", dest: "Arcade Loops", tracks: [
				{ rel: "01 Title Theme.mp3", path: src + "/Arcade Loops/01 Title Theme.mp3", ext: "MP3", bytes: 3.1e6, kbps: 192 },
				{ rel: "02 Select Screen.wav", path: src + "/Arcade Loops/02 Select Screen.wav", ext: "WAV", bytes: 21e6, kbps: 1411, lossless: true, wont: "Menu Music only supports MP3 and Ogg.", converts: true },
				{ rel: "03 High Scores.mid", path: src + "/Arcade Loops/03 High Scores.mid", ext: "MID", bytes: 42e3, kbps: 2, wont: "Menu Music only supports MP3 and Ogg. MIDI files cannot be converted." },
				{ rel: "04 Game Over.ogg", path: src + "/Arcade Loops/04 Game Over.ogg", ext: "OGG", bytes: 2.2e6, kbps: 160 } ] });
			if (!zApp.state.av.paths.menu.length) zApp.state.av.paths.menu.push(src);
			zApp.render(); })()), 400);
		// (for testing the downloads: more to look up, added once the sample files are in, as the app's sample drop replaces the lists)
		if (DEMO) setInterval(() => ((() => { if (!zApp.state.av.items.music.some((x) => x.name === "Beck - Morning Phase") || zApp.state.av.items.music.some((x) => x.name === "Massive Attack - Mezzanine")) return;
			// more to look up: albums and books with no art in their files, films and shows
			const T = (dir, names, ext, kb, mb) => names.map((n, i) => ({ rel: String(i + 1).padStart(2, "0") + " " + n + "." + ext.toLowerCase(), path: dir + "/" + String(i + 1).padStart(2, "0") + " " + n + "." + ext.toLowerCase(), ext, bytes: mb * 1e6, kbps: kb }));
			const album = (k, src, name, songs, ext, kb, mb) => zApp.state.av.items[k].push({ kind: k, source: src, name, dest: name, tracks: T(src + "/" + name, songs, ext, kb, mb) });
			const M = "/Users/you/Music/More";
			album("music", M, "Massive Attack - Mezzanine", ["Angel", "Risingson", "Teardrop", "Inertia Creeps"], "MP3", 256, 10);
			album("music", M, "Radiohead - OK Computer", ["Airbag", "Paranoid Android", "Subterranean Homesick Alien", "Exit Music"], "M4A", 256, 9);
			album("music", M, "Air - Moon Safari", ["La Femme d'Argent", "Sexy Boy", "All I Need", "Kelly Watch the Stars"], "MP3", 320, 12);
			album("music", M, "Daft Punk - Random Access Memories", ["Give Life Back to Music", "The Game of Love", "Giorgio by Moroder", "Instant Crush"], "FLAC", 0, 38);
			album("music", M, "The Unknowns - Basement Tapes", ["Take 1", "Take 2", "Take 3"], "MP3", 192, 6);
			const B = "/Users/you/Audiobooks";
			album("books", B, "Frank Herbert - Dune", ["Part 1", "Part 2", "Part 3"], "M4B", 64, 180);
			album("books", B, "Andy Weir - The Martian", ["Part 1", "Part 2"], "M4B", 64, 160);
			const V = "/Users/you/Movies";
			const film = (n, mb, ext) => zApp.state.av.items.videos.push({ kind: "videos", source: V, name: n, dest: "", tracks: [{ rel: n, path: V + "/" + n, ext: ext || "MP4", bytes: mb * 1e6, kbps: 4000 }] });
			film("Interstellar (2014).mp4", 3100); film("Dune (2021).mp4", 2900); film("The Thing.mp4", 1800); film("Blade Runner.mp4", 2200); film("Home Movies 2019.mp4", 640);
			zApp.state.av.items.videos.push({ kind: "videos", source: V, name: "The Office", dest: "The Office", tracks: T(V + "/The Office", ["Pilot", "Diversity Day", "Health Care", "The Alliance"], "MP4", 1500, 210) });
			for (const t of zApp.state.av.items.music.find((x) => x.name.startsWith("Daft Punk - Random")).tracks) t.lossless = true;
			zApp.render(); })()), 500);
		const avStatus = () => {
			const body = d.getElementById("av-body"); if (!body) return;
			const card = zApp.state.games.view === "card";
			const info = card ? null : ((() => { const o = {};
				for (const k of zApp.AV_KINDS) { let pb = 0, pc = 0;
					for (const it of zApp.avItems(k)) { let b = 0, c = 0;
						for (const t of it.tracks) {
							const conv = !!t.wont && zApp.avConverts(t), x = conv ? zApp.avBecomes(k, t) : null;
							o[zApp.avTrackKey(k, it, t)] = t.wont ? (conv ? ["conv", "Converted to " + (x ? x.fmt.toUpperCase() : "MP3") + ": " + t.wont] : ["bad", t.wont]) : ["ok"];
							if (t.wont && !conv) b++; else if (conv) c++;
						}
						o[zApp.avItemKey(k, it)] = [b ? "bad" : "ok", b, c]; pb += b; pc += c;
					}
					o["part|" + k] = [pb ? "bad" : "ok", pb, pc];
				}
				return o; })());
			for (const r of body.querySelectorAll(".gt-row:not(.mk-empty):not(.mk-ghost)")) {
				const key = r.dataset.avTrack || r.dataset.avItem || (r.dataset.avPart ? "part|" + r.dataset.avPart : null);
				const st = card || !info || !key ? ["ok"] : info[key] || ["ok"];
				// one column for chevrons and status: a folder's or part's chevron takes the status's color; a file's status sits where a chevron would
				const nm = r.querySelector(".gt-name");
				const chev = nm && nm.querySelector(".gt-discs, .gt-chev");
				if (chev) { chev.classList.toggle("mk-cv-bad", st[0] === "bad"); chev.classList.toggle("mk-cv-ok", st[0] !== "bad"); chev.title = st[1] ? (st[1] + (st[1] === 1 ? " file will not play there" : " files will not play there")) : "Everything here plays"; }
				let c = nm && nm.querySelector(":scope > .mk-avst");
				if (chev) { if (c) c.remove(); }
				else if (nm && !c) { c = d.createElement("span"); c.className = "mk-avst"; nm.prepend(c); }
				if (!c) {
					if (!r.dataset.avTrack) { let g = r.querySelector(".mk-gst"); const text = st[1] ? "⚠ " + st[1] + " cannot play" : ""; if (!text) { if (g) g.remove(); } else { if (!g) { g = d.createElement("span"); g.className = "mk-gst"; (r.querySelector(".gt-count") || r.querySelector(".gt-title")).before(g); } if (g.textContent !== text) g.textContent = text; } }
					continue;
				}
				const icon = st[0] === "bad" ? "⚠" : st[0] === "conv" ? "⇄" : "";
				const tip = r.dataset.avTrack ? (st[1] || "") : st[1] ? st[1] + (st[1] === 1 ? " file will not play there" : " files will not play there") : "";
				if (c.textContent !== icon) c.textContent = icon;
				c.className = "mk-avst " + st[0]; c.title = tip;
				// a folder or part: what's inside, in words, folded or open
				if (!r.dataset.avTrack) {
					let g = r.querySelector(".mk-gst");
					const text = st[1] ? "⚠ " + st[1] + " cannot play" : "";
					if (!text) { if (g) g.remove(); }
					else { if (!g) { g = d.createElement("span"); g.className = "mk-gst"; (r.querySelector(".gt-count") || r.querySelector(".gt-title")).before(g); } if (g.textContent !== text) g.textContent = text; }
				}
			}
			const head = d.querySelector("#av-table .gt-head");
			const hn = head && head.querySelector(":scope > :nth-child(2)");
			if (hn && !hn.querySelector(".mk-avsth")) { const h2 = d.createElement("span"); h2.className = "mk-avsth"; h2.textContent = "⚠"; h2.title = "Status"; hn.prepend(h2); }
		};
		let avBusy = false;
		const avObs = new MutationObserver(() => { if (avBusy) return; avBusy = true; try { avStatus(); } finally { avObs.takeRecords(); avBusy = false; } });
		const avWatch = () => { const b = d.getElementById("av-body"); if (b && !b.dataset.mkAvObs) { b.dataset.mkAvObs = 1; avObs.observe(b, { childList: true, subtree: true }); } };
		avWatch(); avStatus();
		setInterval(() => { avWatch(); avBusy = true; try { avStatus(); } finally { avObs.takeRecords(); avBusy = false; } }, 1000);
	}

	// apply the moment the list is drawn (an observer runs before the page paints), so nothing flickers or jumps
	let stBusy = false;
	const stObs = new MutationObserver(() => { if (stBusy) return; stBusy = true; try { statusCols(); } finally { stObs.takeRecords(); stBusy = false; } });
	const stWatch = () => { for (const id of ["gt-body", "ct-body"]) { const b = d.getElementById(id); if (b && !b.dataset.mkObs) { b.dataset.mkObs = 1; stObs.observe(b, { childList: true, subtree: true }); } } };
	stWatch(); statusCols();
	setInterval(onChange(() => { stWatch(); stBusy = true; try { statusCols(); } finally { stObs.takeRecords(); stBusy = false; } }), 1000);

	// ---- the downloads' rings in the top status line, beside Indexing (no bars in the pane)
	let artDone = null;
	{
		const appJobs = w.statusJobs;
		w.statusJobs = function () {
			const jobs = appJobs();
			const ga = (({ run: zApp.state.games.art.running, said: zApp.state.games.art.said || '' }));
			const m = ga.said.match(/Downloading (\d+) of (\d+): (.*)/);
			if (ga.run) jobs.push({ key: "boxart", state: "down", label: "Box art ·", pct: m ? m[1] + " of " + m[2] : "", frac: m ? (m[1] - 1) / m[2] : 0.25, title: m ? "Downloading box art: " + m[3] : "Downloading box art" });
			else if (/^Downloaded box art/.test(ga.said)) jobs.push({ key: "boxart", state: "done", label: ga.said.replace(/^Downloaded box art for /, "Box art · ").replace(/\. Install.*$/, ""), pct: "", frac: 1, title: ga.said });
			const r = art.run;
			if (r) { artDone = { all: r.all }; jobs.push({ key: "albumart", state: "down", label: "Album art ·", pct: (r.at + 1) + " of " + r.all, frac: r.at / r.all, title: "Looking up " + r.now + " (one a second, as MusicBrainz asks)" }); }
			else if (artDone) {
				const al = albums(), got = al.filter((a) => art.got.has(a.name)).length, nf = al.filter((a) => art.miss.has(a.name)).map((a) => a.name);
				jobs.push({ key: "albumart", state: "done", label: "Album art · " + got + " downloaded" + (nf.length ? ", " + nf.length + " not found" : ""), pct: "", frac: 1, title: nf.length ? "Not found: " + nf.join(", ") + ". The handheld makes a cover for those." : "Every album has art." });
			}
			return jobs;
		};
		setInterval(() => zApp.renderStatus(), 250);
	}

	// ---- what a row is: its part, folder, file, figures, and its tags
	const isMac = true;
	const ART = { "Carpenter Brut": [2015, "Synthwave"], "Portishead": [2008, "Trip hop"], "Natalie Merchant": [2003, "Folk"], "Beck": [2014, "Alternative"],
		"Gunship": [2015, "Synthwave"], "Coldplay": [2002, "Alternative rock"], "Daft Punk": [2001, "Electronic"], "J. R. R. Tolkien": [1937, "Audiobook"] };
	const split = (n) => { const m = n.match(/^(.*?) - (.*)$/); return m ? [m[1], m[2]] : ["Various Artists", n]; };
	const titleOf = (f) => f.replace(/\.[^.]+$/, "").replace(/^\d+\s*/, "");
	const numOf = (f) => { const m = f.match(/^(\d+)/); return m ? +m[1] : null; };
	const whatOf = (row) => {
		if (!row) return null;
		const onCard = zApp.state.games.view === "card";
		if (onCard) {
			let k, name, file = null;
			if (row.dataset.avTrack && row.dataset.avTrack.startsWith("card\n")) { const id = row.dataset.avTrack.split("\n"); k = id[1]; name = id[2]; file = id.slice(3).join("\n"); }
			else { const t = row.querySelector("[data-av-ctick]"); if (!t) return null; [k, name] = t.dataset.avCtick.split("\n"); }
			const item = (zApp.state.av.card || []).find((x) => x.kind === k && x.name === name);
			if (!item) return null;
			const list = item.dir ? filesOf(k, name, item) : [[name, name.split(".").pop().toUpperCase(), item.bytes]];
			// (the card's own place: where it's mounted, then the part's folder)
			const vol = (zApp.selected() || {}).volume || "", base = vol + "/" + PLACE[k] + "/";
			const tracks = list.map(([f, ext, b, secs, kbps]) => ({ name: f, ext, bytes: b, kbps: kbps || KBPS[k], secs: secs || lenOf(k, b), path: base + (item.dir ? name + "/" + f : name) }));
			const one = file ? tracks.find((t) => t.name === file) : null;
			if (file && !one) return null;
			return { onCard, k, name, file, folder: !file && item.dir, item, tracks: one ? [one] : tracks, all: tracks,
				path: base + name + (file ? "/" + file : ""), elsewhere: onComputer(k, name) };
		}
		const key = row.dataset.avItem || row.dataset.avTrack;
		if (!key) return null;
		w.__row = key;
		const r = ((() => {
			const id = window.__row.split("\n"), k = id[0], it = zApp.avItems(k).find((x) => x.source === id[1] && x.name === id[2]);
			if (!it) return null;
			const rel = id.length > 3 ? id.slice(3).join("\n") : null;
			const tr = it.tracks.map((t) => ({ name: t.rel, path: t.path, ext: t.ext, bytes: t.bytes, kbps: t.lossless ? null : (t.kbps || 256), lossless: !!t.lossless, secs: t.unread ? null : t.bytes * 8 / ((t.kbps || (t.lossless ? 900 : 256)) * 1000), unread: !!t.unread, there: !!t.there, path: t.path,
				made: (() => { const b = zApp.avBecomes(k, t); return b && !b.unknown ? b.bytes : null; })(), madeUnknown: !!(zApp.avBecomes(k, t) || {}).unknown, on: zApp.avOn(k, it, t) }));
			return { k, name: it.name, source: it.source, rel, tracks: rel ? tr.filter((t) => t.name === rel) : tr, all: tr };
		})());
		if (!r) return null;
		const itemKey = key.split("\n").slice(0, 3).join("\n");
		return { onCard, k: r.k, name: r.name, file: r.rel, rel: r.rel, folder: !r.rel, tracks: r.tracks, all: r.all, itemKey,
			path: r.rel || (r.all.length === 1 && !r.all[0].name.includes("/") && r.all[0].name === r.name) ? r.tracks[0] && r.tracks[0].path : r.source + "/" + r.name };
	};
	const tagsOf = (what, t) => {
		if (!DEMO) {
			const t0 = t || what.tracks[0], g = (f) => realTag(t0, f), [nar, nal] = split(what.name.replace(/\.[^.]+$/, ""));
			const n = t ? numOf(t.name.split("/").pop()) || what.all.indexOf(t) + 1 : null;
			return { title: g("title") || (t ? titleOf(t.name.split("/").pop()) : nal), artist: g("artist") || nar, album: g("album") || nal, year: g("year"), genre: g("genre"),
				track: g("track") || (n ? n + " of " + what.all.length : null), narrator: what.k === "books" ? g("narrator") || null : null };
		}
		const [artist, album] = what.k === "books" ? (what.name === "The Hobbit" ? ["J. R. R. Tolkien", "The Hobbit"] : ["Sergei Prokofiev", what.name]) : split(what.name);
		const [year, genre] = ART[artist] || [1999, what.k === "books" ? "Audiobook" : "Pop"];
		const n = t ? (numOf(t.name) || what.all.indexOf(t) + 1) : null;
		return { title: t ? titleOf(t.name) : album, artist, album, year, genre, track: n ? n + " of " + what.all.length : null,
			narrator: what.k === "books" ? (album === "The Hobbit" ? "Andy Serkis" : "Sting") : null };
	};
	// album art: drawn from the album's name here; the real app reads the picture in the file's tags
	const artOf = (album, artist) => {
		let h = 0; for (const c of album + artist) h = (h * 31 + c.charCodeAt(0)) % 360;
		const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 300 300"><defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="hsl(${h},55%,42%)"/><stop offset="1" stop-color="hsl(${(h + 70) % 360},60%,18%)"/></linearGradient></defs><rect width="300" height="300" fill="url(#g)"/><circle cx="210" cy="90" r="54" fill="hsla(${(h + 180) % 360},70%,70%,.35)"/><text x="22" y="236" font-family="Helvetica,Arial" font-size="26" font-weight="700" fill="#fff">${album.replace(/&/g, "&amp;").replace(/</g, "&lt;").slice(0, 20)}</text><text x="22" y="266" font-family="Helvetica,Arial" font-size="17" fill="rgba(255,255,255,.75)">${artist.replace(/&/g, "&amp;").replace(/</g, "&lt;").slice(0, 26)}</text></svg>`;
		return "data:image/svg+xml;utf8," + encodeURIComponent(svg);
	};

	// ---- a little message at the bottom
	const tst = d.createElement("div");
	tst.className = "mk-toast"; tst.hidden = true; d.body.append(tst);
	let tstT = 0;
	const toast = (t) => { tst.textContent = t; tst.hidden = false; clearTimeout(tstT); tstT = setTimeout(() => { tst.hidden = true; }, 2600); };
	w.zToast = toast;

	// ---- the info pane, as a game's: pictures left, details right, ‹ › through the list
	const iv = d.createElement("div");
	iv.className = "sheet-veil mk-iveil"; iv.hidden = true;
	iv.innerHTML = '<div class="sheet mk-isheet" role="dialog" aria-modal="true"></div>';
	d.body.append(iv);
	const sh = iv.firstElementChild;
	let infoRows = [], infoAt = 0;
	const esc = (x) => String(x == null ? "" : x).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
	const facts = (rows) => `<table class="s-facts">${rows.filter((r) => r && r[1] != null && r[1] !== "").map(([a, b, mono]) => `<tr><th>${a}</th><td${mono ? ' class="s-mono"' : ""}>${b}</td></tr>`).join("")}</table>`;
	const infoClose = () => { mp.stop(); iv.hidden = true; sh.innerHTML = ""; };
	iv.addEventListener("click", (e) => { if (e.target === iv) infoClose(); });
	d.addEventListener("keydown", (e) => {
		if (iv.hidden) return;
		// (a tag's box takes its own keys: Esc there cancels the field, not the pane)
		if (e.target && e.target.closest && e.target.closest(".mk-tin") || sh.querySelector(".mk-lk")) return;
		if (e.key === "Escape") { e.stopPropagation(); infoClose(); }
		else if (e.key === "ArrowLeft" && infoAt > 0) { e.preventDefault(); showInfo(infoAt - 1); }
		else if (e.key === "ArrowRight" && infoAt < infoRows.length - 1) { e.preventDefault(); showInfo(infoAt + 1); }
	}, true);
	const openInfo = (row, play) => {
		cmClose();
		infoRows = [...d.querySelectorAll("#av-body .av-item, #av-body .av-track")].filter((r) => whatOf(r));
		const i = infoRows.indexOf(row);
		zApp.avStop();
		showInfo(i < 0 ? 0 : i, play);
	};
	// drawn again with what's come in (files, tags, pictures), unless a song plays: never cut off
	const refreshInfo = () => { if (!iv.hidden && !mp.playing && infoRows.length) showInfo(infoAt); };
	const showInfo = (i, play) => {
		mp.stop();
		infoAt = i;
		const row = infoRows[i], what = whatOf(row);
		if (!what) return;
		const t1 = what.file ? what.tracks[0] : null;
		const tg = tagsOf(what, t1);
		const video = what.k === "videos";
		// (an old card's video, not read yet: its length and bitrate not known, and it isn't here to play)
		const unread = what.tracks.some((t) => t.unread);
		const total = what.tracks.reduce((m, t) => m + t.secs, 0), bytes = what.tracks.reduce((m, t) => m + t.bytes, 0);
		const ext = (t1 || what.tracks[0] || {}).ext || "";
		const quality = (t) => t.unread ? "Unknown" : t.lossless ? "Lossless" : t.kbps + " kbps";
		const qs = [...new Set(what.tracks.map(quality))];
		const sysColor = { music: "#8FBF3F", menu: "#D9A441", books: "#5B9BD5", videos: "#C0679A" }[what.k];
		const cov = video ? null : coverOf(what);
		const pic = video
			? (unread || /^(mkv|avi)$/i.test(ext) ? `<figure class="s-pic"><div class="s-pic-box s-pic-vid s-pic-still"><span class="s-none">${unread ? "On the card you're migrating from" : "Cannot be played"}</span></div><figcaption>Video · ${size(bytes)}</figcaption></figure>` : `<figure class="s-pic"><div class="s-pic-box mk-vbox"><video data-vsrc="${esc((t1 || what.tracks[0] || {}).path || what.path || "")}" controls playsinline preload="metadata"></video></div><figcaption>Video · ${size(bytes)}</figcaption></figure>`)
			: (() => {
				const st = what.k === "videos" ? "tags" : artOfAlbum(what.name), word = what.k === "books" ? "Cover" : "Album art";
				const acts = tagRO(what) ? "" : `<div class="mk-covacts"><button type="button" class="link" data-cv="pick">Change…</button>${cov === "none" ? "" : ' · <button type="button" class="link" data-cv="none">Remove</button>'} · <button type="button" class="link" data-cv="find">Find online</button></div>`;
				if (cov === "none") return `<figure class="s-pic"><div class="s-pic-box mk-sq mk-noart"><span>${esc(tg.album)}</span><small>${esc(tg.artist)}</small></div><figcaption>${word} · removed <span class="mk-tdot" title="${dotTip(what)}">●</span></figcaption>${acts}</figure>`;
				const ce = tags[tview(what)][tid(what, what.tracks[0])] || {};
				if (cov === "pick") return `<figure class="s-pic"><div class="s-pic-box mk-sq"><img src="${ce.coverData || artOf(tg.album + " ", tg.artist + " ")}" alt=""></div><figcaption>${word} · ${esc(ce.coverPath ? ce.coverPath.split("/").pop() : "cover.jpg")}, chosen${DEMO ? " · 1000 × 1000" : ""} <span class="mk-tdot" title="${dotTip(what)}">●</span></figcaption>${acts}</figure>`;
				const busy = art.run && art.run.now === what.name;
				if (st === "choose") return `<figure class="s-pic"><div class="s-pic-box mk-sq mk-noart"><span>${esc(tg.album)}</span><small>${esc(tg.artist)}</small></div><figcaption>Multiple releases found · <button type="button" class="link" data-relpick="1">Choose…</button></figcaption></figure>`;
				if (st === "tags") return `<figure class="s-pic"><div class="s-pic-box mk-sq"><img src="${artOf(tg.album, tg.artist)}" alt=""></div><figcaption>${word} · in the files · 600 × 600</figcaption>${acts}</figure>`;
				if (st === "dl") return `<figure class="s-pic"><div class="s-pic-box mk-sq"><img src="${relPic(what.name, relOf(what.name), artOf(tg.album, tg.artist))}" alt=""></div><figcaption>${word} · downloaded from ${art.got.get(what.name)}${DEMO ? " · 500 × 500" : ""}</figcaption>${acts}</figure>`;
				return `<figure class="s-pic"><div class="s-pic-box mk-sq mk-noart"><span>${esc(tg.album)}</span><small>${esc(tg.artist)}</small></div><figcaption>${busy ? "Looking it up…" : st === "notfound" ? word + " · not found. The handheld makes a cover like this one." : "No " + word.toLowerCase() + " yet"}</figcaption>${acts.replace(/ · <button type="button" class="link" data-cv="none">Remove<\/button>/, "")}</figure>`;
			})();
		const details = tagTable(what, t1);
		const where = what.onCard
			? [["On the card", esc(what.path), true], ["Type", esc(ext) + " · " + (qs.length === 1 ? qs[0] : "Mixed") + (video ? "" : " · 44.1 kHz · stereo")], ["Length", unread ? "Unknown" : hms(total)], ["Size", size(bytes)], ["On computer", what.elsewhere]]
			: [["Location", esc(zApp.pathShown(what.path)), true], ["Type", esc(ext) + " · " + (qs.length === 1 ? qs[0] : "Mixed") + (video ? "" : " · 44.1 kHz · stereo")], ["Length", unread ? "Unknown" : hms(total)], ["Size", size(bytes)],
				["On the card", what.tracks.every((t) => t.there) ? "Same" : what.tracks.some((t) => t.there) ? "Some" : "Not yet"],
				["Will take", (() => { const m = what.tracks.reduce((n, t) => n + (t.on ? (t.made || t.bytes) : 0), 0); return !m ? "Nothing: not selected" : what.tracks.some((t) => t.on && t.madeUnknown) ? "Unknown" : size(m) + (what.tracks.some((t) => t.made) ? " once compressed" : ""); })()]];
		const many = what.tracks.length > 1;
		const trackRows = what.tracks.map((t, j) => `<tr class="s-track" data-j="${j}"><td><button type="button" class="s-play" data-j="${j}" title="Play">▶</button></td><td class="num">${numOf(t.name) || j + 1}</td><td>${esc(titleOf(t.name))}</td><td class="num">${hms(t.secs)}</td></tr>`).join("");
		const playWord = what.k === "books" ? "Play book" : video ? "Play" : many ? "Play album" : "Play";
		sh.innerHTML = `<div class="s-head"><div><div class="s-eyebrow"><span class="gt-sys">${PLACE[what.k]}</span><span class="s-vchip">.${esc(ext.toLowerCase())}</span>${what.onCard ? '<span class="s-vchip">On the card</span>' : ""}</div>
			<h2>${esc(video ? (what.folder && !isLoose(what) ? what.name : tagOf(what, t1 || what.tracks[0], "title") || tg.title) : isLoose(what) || t1 ? tagOf(what, t1 || what.tracks[0], "title") : tagOf(what, what.tracks[0], "album"))}</h2>
			<div class="s-acts s-head-acts"><div class="s-icons">
				${video ? "" : `<button type="button" class="s-ico s-ico-l mk-playall">▶ ${playWord}</button>`}
				${video ? '<button type="button" class="s-ico s-ico-l" data-lk="1">Look up details…</button>' : ""}
				${unread ? "" : `<button type="button" class="s-ico s-ico-l" data-a="finder">Show in Finder</button>`}
				${what.onCard ? '<button type="button" class="s-ico s-ico-l" data-a="rename">Rename…</button><button type="button" class="s-ico s-ico-l mk-danger" data-a="delete">Delete</button>' : ""}
			</div></div></div>
			<div class="s-navs"><button type="button" class="s-nav" data-n="-1" ${i <= 0 ? "disabled" : ""} title="Previous (←)">‹</button><span class="s-pos">${i + 1} of ${infoRows.length}</span><button type="button" class="s-nav" data-n="1" ${i >= infoRows.length - 1 ? "disabled" : ""} title="Next (→)">›</button><button type="button" class="s-nav s-close" title="Close (Esc)">×</button></div></div>
			<div class="s-scroll"><div class="s-top"><div class="s-left"><div class="s-pics">${video ? pic + posterFig(what) : pic}</div></div>
			<div class="s-right"><details class="s-sec" open><summary>Details</summary><div>${details}<p class="s-note">${tagNote(what)}</p></div></details>${facts(where)}</div></div>
			${video ? "" : `<details class="s-sec" open><summary>${many ? (what.k === "books" ? "Parts" : "Tracks") + " (" + what.tracks.length + ")" : "Track"}</summary><table class="s-parts s-tracks"><tr><th></th><th class="num">#</th><th>${what.k === "books" ? "Part" : "Track"}</th><th class="num">Length</th></tr>${trackRows}</table><span>${hms(total)} in all</span></details>`}
			</div>`;
		// (the kind's color set here, not in the HTML: the app's security policy drops style attributes written as HTML)
		sh.querySelector(".s-eyebrow .gt-sys").style.setProperty("--sys", sysColor);
		if (!video) sh.append(mp.bar(what));
		iv.hidden = false;
		sh.querySelector(".s-close").onclick = infoClose;
		for (const n of sh.querySelectorAll("[data-n]")) n.onclick = () => showInfo(infoAt + +n.dataset.n);
		const pa = sh.querySelector(".mk-playall"); if (pa) pa.onclick = () => mp.toggle(Math.max(0, mp.i));
		for (const b of sh.querySelectorAll(".s-play")) b.onclick = () => mp.toggle(+b.dataset.j);
		for (const r of sh.querySelectorAll("tr.s-track")) r.ondblclick = () => mp.play(+r.dataset.j);
		if (sh.querySelector('[data-a="finder"]')) sh.querySelector('[data-a="finder"]').onclick = () => DEMO ? toast("Opens Finder at " + what.path) : zApp.invoke("show_av", { path: what.path }).catch((err) => toast(String(err)));
		const rn = sh.querySelector('[data-a="rename"]'); if (rn) rn.onclick = () => renameOnCard(what);
		const dl = sh.querySelector('[data-a="delete"]'); if (dl) dl.onclick = () => deleteOnCard(what);
		const ga = sh.querySelector('[data-a="getart"]'); if (ga) ga.onclick = () => artFindOne(what);
		tagWire(what, t1);
		// the video: its file, streamed
		for (const v of sh.querySelectorAll("video[data-vsrc]")) videoSrc(v.dataset.vsrc).then((u) => { if (v.isConnected) v.src = u; }, () => {});
		if (play && !video) mp.play(0);
	};

	// ---- Editing tags in the info pane: a field becomes a box when clicked; Enter keeps it, Esc doesn't. An edited field
	// has a dot until it's written: to the copy on the card (Computer: the computer's files never change), or on Review (Card).
	// An album's pane edits what its files share; a field they differ in reads "Mixed" (typed in, it's set on all of them).
	const tags = { add: {}, card: {} };
	w.__mkTags = tags;
	const tview = (what) => what.onCard ? "card" : "add";
	const tid = (what, t) => what.onCard ? (what.item && what.item.dir ? "card\n" + what.k + "\n" + what.name + "\n" + t.name : "card\n" + what.k + "\n" + what.name) : what.itemKey + "\n" + t.name;
	// what can't take tags: a MIDI file has none; MKV and AVI tags aren't written
	const tagRO = (what) => { const x = (what.tracks[0] || {}).ext || ""; return /^(MID|MIDI)$/i.test(x) ? "MIDI files do not have tags." : /^(MKV|AVI)$/i.test(x) ? x.toUpperCase() + " tags cannot be edited. A poster can still be added." : ""; };
	const FIELDS = {
		music: (one) => [one && ["title", "Title"], ["artist", "Artist"], ["album", "Album"], ["albumartist", "Album artist"], one && ["track", "Track"], ["disc", "Disc"], ["year", "Year"], ["genre", "Genre"]],
		menu: (one) => [one && ["title", "Title"], ["artist", "Artist"], ["album", "Album"], one && ["track", "Track"], ["year", "Year"]],
		books: () => [["album", "Title"], ["artist", "Author"], ["narrator", "Narrator"], ["year", "Year"], ["genre", "Genre"]],
		videos: (one, inFolder) => [one && ["title", "Title"], inFolder && ["show", "Show"], inFolder && ["season", "Season"], one && inFolder && ["episode", "Episode"], ["year", "Year"], ["genre", "Genre"], (one || inFolder) && ["plot", one && inFolder ? "Episode plot" : "Plot"]],
	};
	// a loose file: its name is the song's, "Artist - Title.ext"; it has no album until one is typed
	const isLoose = (what) => what.tracks.length === 1 && /\.[a-z0-9]{2,4}$/i.test(what.name);
	const baseTag = (what, t, f) => {
		if (!DEMO) return realTag(t || what.tracks[0], f);
		if (isLoose(what) && what.k !== "videos") { const [ar, ti] = split(what.name.replace(/\.[^.]+$/, "")); const y = (ART[ar] || [1999, "Pop"]); return { title: ti, artist: ar, album: "", albumartist: ar, track: "", disc: "", year: y[0], genre: y[1], narrator: "" }[f]; }
		const tg = tagsOf(what, t);
		if (what.k === "videos") { const nm = (t ? t.name : what.name).replace(/\.[^.]+$/, ""), y = (nm.match(/\((\d{4})\)/) || (what.name.match(/\((\d{4})\)/)) || [])[1]; return { title: isLoose(what) ? nm.replace(/\s*\(\d{4}\)$/, "") : t ? titleOf(t.name) : what.name, show: what.name, season: 1, episode: t ? numOf(t.name) || 1 : "", year: y || "", genre: "", plot: "" }[f]; }
		return { title: tg.title, artist: tg.artist, album: tg.album, albumartist: tg.artist, track: tg.track, disc: "1 of 1", year: tg.year, genre: tg.genre, narrator: tg.narrator }[f];
	};
	// the app: each file's own tags (tags_read), read once; the pane drawn again when they're in, unless a song plays
	const rtags = new Map();
	const TAGKEY = { albumartist: "album_artist" };
	const realTag = (t, f) => {
		if (!t || !t.path) return "";
		const r = rtags.get(t.path);
		if (r === undefined) {
			rtags.set(t.path, null);
			zApp.invoke("tags_read", { path: t.path }).then((x) => { rtags.set(t.path, x); refreshInfo(); }, () => rtags.set(t.path, { fields: {} }));
			return "";
		}
		const v = r && r.fields ? r.fields[TAGKEY[f] || f] : null;
		return v == null ? "" : String(v);
	};
	const tagOf = (what, t, f) => { const e = tags[tview(what)][tid(what, t)]; return e && f in e ? e[f] : baseTag(what, t, f); };
	const edited = (what, t, f) => { const e = tags[tview(what)][tid(what, t)]; return !!e && f in e; };
	const dotTip = (what) => what.onCard ? "Edited. Saved after Review." : "Edited. Your original file is not changed.";
	const tagNote = (what) => { if (what.k === "videos" && pickedOf(what)) return '<span class="mk-tmdb">TMDB</span>' + (tagRO(what) ? tagRO(what).replace("A poster can still be added.", "The poster from TMDB is saved next to it.") : "Details and poster from TMDB. Click a tag to edit it."); const ro = tagRO(what); return ro ? ro : (what.onCard ? "Click a tag to edit it. Saved after Review." : "Click a tag to edit it. Your original file is not changed."); };
	const scopeTracks = (what, t1) => t1 ? [t1] : what.tracks;
	const tagTable = (what, t1) => {
		const ro = !!tagRO(what), inFolder = what.k === "videos" && !isLoose(what);
		const ts = scopeTracks(what, t1);
		const rows = FIELDS[what.k](!!t1 || isLoose(what), inFolder).filter(Boolean).map(([f, label]) => {
			const vals = [...new Set(ts.map((t) => String(tagOf(what, t, f) ?? "")))];
			const v = vals.length > 1 ? null : vals[0];
			const dot = ts.some((t) => edited(what, t, f)) ? ` <span class="mk-tdot" title="${dotTip(what)}">●</span>` : "";
			const shown = v === null ? '<i class="mk-mixed">Mixed</i>' : esc(v || "—");
			return `<tr><th>${label}</th><td${ro ? "" : ` class="mk-tedit" data-f="${f}" tabindex="0" title="Click to edit"`}>${shown}${dot}</td></tr>`;
		});
		return `<table class="s-facts mk-tags">${rows.join("")}</table>`;
	};
	// a field's box: Enter keeps it (one Undo step), Esc or leaving it unchanged, an empty box clears the field
	const setTag = (what, ts, f, value, label) => {
		const view = tview(what);
		record(view, "change " + label + " of " + (ts.length === 1 ? "“" + ts[0].name + "”" : ts.length + " files"), () => {
			for (const t of ts) {
				const id = tid(what, t), e = { ...(tags[view][id] || {}) };
				if (String(value) === String(baseTag(what, t, f) ?? "")) delete e[f]; else e[f] = value;
				if (Object.keys(e).length) tags[view][id] = e; else delete tags[view][id];
			}
		});
	};
	const tagWire = (what, t1) => {
		const ts = scopeTracks(what, t1);
		for (const td of sh.querySelectorAll(".mk-tedit")) {
			const open = () => {
				if (td.querySelector("input")) return;
				const f = td.dataset.f, label = td.previousElementSibling.textContent;
				const vals = [...new Set(ts.map((t) => String(tagOf(what, t, f) ?? "")))];
				const inp = d.createElement("input"); inp.className = "mk-tin"; inp.value = vals.length > 1 ? "" : vals[0]; inp.placeholder = vals.length > 1 ? "Mixed · type to set all " + ts.length : "";
				td.replaceChildren(inp); inp.focus(); inp.select();
				let done = false;
				const finish = (keep) => {
					if (done) return; done = true;
					const nv = inp.value.trim();
					if (keep && !(vals.length > 1 && nv === "") && !(vals.length === 1 && nv === vals[0])) { setTag(what, ts, f, nv, label); toast(label + " changed" + (ts.length > 1 ? " on " + ts.length + " files" : "") + (what.onCard ? ". Saved after Review." : "")); }
					showInfo(infoAt);
				};
				inp.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); finish(true); } else if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); finish(false); } else e.stopPropagation(); });
				inp.addEventListener("blur", () => finish(false));
			};
			td.addEventListener("click", open);
			td.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); open(); } });
		}
		for (const b of sh.querySelectorAll("[data-lk]")) b.onclick = () => lookup(what);
		for (const b of sh.querySelectorAll("[data-relpick]")) b.onclick = () => relPick(what.name, () => showInfo(infoAt));
		// the cover: a picture chosen, removed, or looked up
		for (const b of sh.querySelectorAll("[data-cv]")) b.onclick = () => {
			const act = b.dataset.cv;
			if (act === "find") { if (coverOf(what)) setTag(what, what.tracks, "cover", "", "the cover"); artFindOne(what); return; }
			if (act === "pick" && !DEMO) {
				// a picture on the computer: shown here, put in the copies' tags at the copy (one Undo step)
				zApp.invoke("pick_cover_file").then((pc) => {
					if (!pc) return;
					const view = tview(what);
					record(view, "change the cover of " + (what.tracks.length === 1 ? "“" + what.tracks[0].name + "”" : what.tracks.length + " files"), () => {
						for (const t of what.tracks) { const id = tid(what, t); tags[view][id] = { ...(tags[view][id] || {}), cover: "pick", coverPath: pc.path, coverData: pc.data }; }
					});
					toast("Cover chosen: " + pc.path.split("/").pop()); showInfo(infoAt);
				}, (err) => toast(String(err)));
				return;
			}
			setTag(what, what.tracks, "cover", act, "the cover");
			toast(act === "pick" ? "Cover chosen: cover.jpg (you'd choose it)" : "Cover removed"); showInfo(infoAt);
		};
	};
	const coverOf = (what) => { const v = [...new Set(what.tracks.map((t) => { const e = tags[tview(what)][tid(what, t)]; return e && e.cover ? e.cover : ""; }))]; return v.length === 1 ? v[0] : ""; };
	// (a field can't hold null: the cover's look-up is its own)
	const _base = baseTag;

	// ---- Films and shows looked up on TMDB, as Kodi does: found by name and year, the matches shown to pick from;
	// the poster goes where ZyperOS looks (Film.jpg beside a film, cover.jpg in a show's folder), the details into
	// the MP4's tags (MKV and AVI: the poster only). The real app: TMDB's search and details calls, with the app's key.
	const TMDB = !DEMO ? {} : {
		"Arrival": [
			{ t: "Arrival", y: 2016, tv: false, g: "Science Fiction, Drama", by: "Denis Villeneuve", plot: "When twelve spacecraft appear around the world, a linguist is brought in to learn how to talk with those inside them." },
			{ t: "The Arrival", y: 1996, tv: false, g: "Science Fiction, Thriller", by: "David Twohy", plot: "A radio astronomer picks up a signal from space and finds that someone wants it kept quiet." }],
		"Interstellar": [
			{ t: "Interstellar", y: 2014, tv: false, g: "Science Fiction, Adventure", by: "Christopher Nolan", plot: "With Earth failing, a crew travels through a wormhole to look for a new home." }],
		"Dune": [
			{ t: "Dune", y: 2021, tv: false, g: "Science Fiction", by: "Denis Villeneuve", plot: "A noble family's son is drawn to the desert planet Arrakis and its people." },
			{ t: "Dune", y: 1984, tv: false, g: "Science Fiction", by: "David Lynch", plot: "Paul Atreides is caught in the fight for the spice planet." },
			{ t: "Frank Herbert's Dune", y: 2000, tv: true, g: "Science Fiction", by: "Sci Fi Channel", plot: "The novel as a three-part miniseries.", eps: ["Part 1", "Part 2", "Part 3"] }],
		"The Thing": [
			{ t: "The Thing", y: 1982, tv: false, g: "Horror, Science Fiction", by: "John Carpenter", plot: "A research team in Antarctica finds something that can become any of them." },
			{ t: "The Thing", y: 2011, tv: false, g: "Horror, Science Fiction", by: "Matthijs van Heijningen Jr.", plot: "The Norwegian camp's story, just before the 1982 film." },
			{ t: "The Thing from Another World", y: 1951, tv: false, g: "Science Fiction", by: "Christian Nyby", plot: "Scientists at the North Pole find a creature frozen in the ice." }],
		"Blade Runner": [
			{ t: "Blade Runner", y: 1982, tv: false, g: "Science Fiction", by: "Ridley Scott", plot: "A blade runner hunts four replicants who have come back to Earth." },
			{ t: "Blade Runner 2049", y: 2017, tv: false, g: "Science Fiction, Drama", by: "Denis Villeneuve", plot: "A blade runner's find leads him to look for Rick Deckard, missing for thirty years." },
			{ t: "Blade Runner: Black Lotus", y: 2021, tv: true, g: "Animation, Science Fiction", by: "Crunchyroll", plot: "A woman wakes with no memory and a mysterious black lotus tattoo." },
			{ t: "Blade Runner 2022", y: 2017, tv: false, g: "Animation", by: "Shinichirō Watanabe", plot: "The blackout that wiped the replicant records." }],
		"The Office": [
			{ t: "The Office", y: 2005, tv: true, g: "Comedy", by: "NBC", plot: "A mockumentary about a paper company's Scranton branch.", eps: ["Pilot", "Diversity Day", "Health Care", "The Alliance"] },
			{ t: "The Office", y: 2001, tv: true, g: "Comedy", by: "BBC", plot: "A mockumentary about a Slough paper merchant's office.", eps: ["Downsize", "Work Experience", "The Quiz", "Training"] }],
		"Blade Runner 2049": [
			{ t: "Blade Runner 2049", y: 2017, tv: false, g: "Science Fiction, Drama", by: "Denis Villeneuve", plot: "A blade runner's find leads him to look for Rick Deckard, missing for thirty years." }],
		"Planet Earth": [
			{ t: "Planet Earth", y: 2006, tv: true, g: "Documentary", by: "BBC", plot: "The planet's habitats, from the poles to the tropics, filmed as never before.", eps: ["From Pole to Pole", "Mountains", "Fresh Water", "Caves", "Deserts", "Ice Worlds"] },
			{ t: "Planet Earth II", y: 2016, tv: true, g: "Documentary", by: "BBC", plot: "Ten years on, islands, mountains, jungles, deserts, grasslands and cities.", eps: ["Islands", "Mountains", "Jungles", "Deserts", "Grasslands", "Cities"] }],
		"Cosmos - A Spacetime Odyssey": [
			{ t: "Cosmos: A Spacetime Odyssey", y: 2014, tv: true, g: "Documentary", by: "Fox", plot: "How we found the laws of nature and our place in space and time.", eps: ["Standing Up in the Milky Way", "Some of the Things That Molecules Do", "When Knowledge Conquered Fear", "A Sky Full of Ghosts"] },
			{ t: "Cosmos: A Personal Voyage", y: 1980, tv: true, g: "Documentary", by: "PBS", plot: "Carl Sagan's journey through the universe and the history of science.", eps: ["The Shores of the Cosmic Ocean", "One Voice in the Cosmic Fugue", "The Harmony of the Worlds", "Heaven and Hell"] }],
	};
	const qOf = (what) => what.name.replace(/\.[^.]+$/, "").replace(/\s*\(\d{4}\)\s*$/, "");
	// the app's TMDB search, kept by what was searched (the year in a name, "Arrival (2016)", puts its matches first)
	const tmdbFind = async (q, year) => {
		const key = q.trim();
		if (DEMO || !key || TMDB[key]) return TMDB[key] || [];
		const list = await zApp.invoke("tmdb_search", { query: key, year: year ? +year : null, kind: null });
		return (TMDB[key] = list.map((m) => ({ t: m.title, y: m.year || "", tv: m.kind === "tv", g: "", by: m.maker || "", plot: m.overview || "", id: m.id, kind: m.kind, url: m.poster_url })));
	};
	const yearOf = (what) => (what.name.match(/\((\d{4})\)/) || [])[1] || null;
	const looked = (what) => DEMO || !!TMDB[qOf(what)];
	// a show's episode by its name: S01E02, 1x02, or its number in the folder (season 1)
	const seOf = (f) => { const n = f.split("/").pop(), x = n.match(/S(\d{1,2})\s*E(\d{1,3})/i) || n.match(/\b(\d{1,2})x(\d{2,3})\b/); return x ? [+x[1], +x[2]] : [1, numOf(n)]; };
	// a match taken: its genres and director or creator (TMDB's details), a show's episode titles, by season
	const tmdbFill = async (what, m) => {
		if (DEMO || m.filled) return;
		const dt = await zApp.invoke("tmdb_details", { kind: m.kind, id: m.id });
		m.g = (dt.genres || []).join(", "); m.by = dt.maker || m.by; m.plot = dt.plot || m.plot;
		if (m.tv) {
			m.epsBy = {};
			for (const sn of new Set(allOf(what).map((t) => seOf(t.name)[0]))) {
				const sd = await zApp.invoke("tmdb_season", { id: m.id, season: sn }).catch(() => null);
				if (sd) for (const e of sd.episodes) m.epsBy[sn + "x" + e.number] = e.title;
			}
		}
		if (m.url) picFor(m.url, "tmdb_poster", "about:blank#" + m.url);
		m.filled = true;
	};
	const applyNow = async (what, m) => { await tmdbFill(what, m); apply(what, m); };
	const posterOf = (m) => {
		let h = 0; for (const c of m.t) h = (h * 31 + c.charCodeAt(0)) % 360;
		const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 200 300"><defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="hsl(${h},45%,30%)"/><stop offset="1" stop-color="hsl(${(h + 40) % 360},55%,10%)"/></linearGradient></defs><rect width="200" height="300" fill="url(#g)"/><circle cx="100" cy="115" r="58" fill="hsla(${(h + 160) % 360},60%,65%,.3)"/><text x="100" y="236" text-anchor="middle" font-family="Helvetica,Arial" font-size="${m.t.length > 16 ? 15 : 20}" font-weight="700" fill="#fff">${esc(m.t).slice(0, 26)}</text><text x="100" y="262" text-anchor="middle" font-family="Helvetica,Arial" font-size="14" fill="rgba(255,255,255,.7)">${m.y}</text></svg>`;
		const ph = "data:image/svg+xml;utf8," + encodeURIComponent(svg);
		return m.url ? picFor(m.url, "tmdb_poster", ph) : ph;
	};
	const allOf = (what) => what.all || what.tracks;
	const pickedOf = (what) => { const e = tags[tview(what)][tid(what, allOf(what)[0])]; return e && e.tmdb ? e.tmdb : null; };
	const posterName = (what) => isLoose(what) ? what.name.replace(/\.[^.]+$/, "") + ".jpg next to the video" : "cover.jpg in its folder";
	const posterFig = (what) => {
		const m = pickedOf(what);
		if (m) return `<figure class="s-pic"><div class="s-pic-box mk-poster"><img src="${posterOf(m)}" alt=""></div><figcaption>Poster from TMDB · saved as ${esc(posterName(what))} <span class="mk-tdot" title="${dotTip(what)}">●</span></figcaption></figure>`;
		return `<figure class="s-pic"><div class="s-pic-box mk-poster mk-noart"><span>${esc(qOf(what))}</span></div><figcaption>No poster yet · <button type="button" class="link" data-lk="1">Look up details…</button></figcaption></figure>`;
	};
	// write a match: the poster and details on every file; a show's episodes get their titles
	const apply = (what, m) => {
		const view = tview(what), ts = allOf(what);
		const mp4 = !tagRO(what);
		record(view, "look up “" + m.t + "”", () => ts.forEach((t, j) => {
			const id = tid(what, t), e = { ...(tags[view][id] || {}) };
			e.tmdb = m;
			if (mp4) {
				e.year = String(m.y); e.genre = m.g; e.plot = m.plot;
				if (m.tv) { e.show = m.t; const n = numOf(t.name.split("/").pop()) || j + 1, [sn, ep] = seOf(t.name); if (m.epsBy && m.epsBy[sn + "x" + (ep || n)]) e.title = m.epsBy[sn + "x" + (ep || n)]; else if (m.eps && m.eps[n - 1]) e.title = m.eps[n - 1]; }
				else e.title = m.t;
			}
			tags[view][id] = e;
		}));
		toast((mp4 ? "Poster and details" : "Poster") + " added: " + m.t + (view === "card" ? ". Saved after Review." : ""));
	};
	// the matches: a search box with the name, each match with its poster, year and a line of its plot
	// the picker: pinned at its top; its height eases to fit when what's in it changes (the next item, More, a search)
	let lkPrevH = null;
	const lkFit = (b, from) => {
		const to = b.getBoundingClientRect().height;
		if (from != null && Math.abs(from - to) > 1 && !w.matchMedia("(prefers-reduced-motion: reduce)").matches)
			b.animate([{ height: from + "px" }, { height: to + "px" }], { duration: 380, easing: SPRING });
		lkPrevH = to;
	};
	// in a run of several: ‹ › at the top left, to the previous or next item
	let lkRun = null;
	const lkNav = () => lkRun ? `<span class="mk-lk-nav"><button type="button" class="s-nav mk-lk-prev" title="Previous"${lkRun.i <= 0 ? " disabled" : ""}>‹</button><button type="button" class="s-nav mk-lk-next" title="Next"${lkRun.i >= lkRun.n - 1 ? " disabled" : ""}>›</button></span>` : "";
	// three choices at most, then "More (N)"
	const LK_MAX = 3;
	const lkMore = (n) => n > LK_MAX ? `<button type="button" class="link mk-lk-more">More (${n - LK_MAX})</button>` : "";
	const lookup = (what, after, host) => {
		const box = d.createElement("div"); box.className = "mk-lk" + (host ? " mk-lk-page" : "");
		let all = false;
		const draw = (q, first) => {
			const bx = box.querySelector(".mk-lk-box"), from = first ? null : bx.getBoundingClientRect().height;
			const key = DEMO ? Object.keys(TMDB).find((k) => k.toLowerCase().startsWith(q.toLowerCase().trim()) || q.toLowerCase().trim().startsWith(k.toLowerCase().split(" - ")[0])) : q.trim();
			// (the app: searched once typing stops; "Searching…" meanwhile)
			if (!DEMO && key && !TMDB[key]) {
				box.querySelector(".mk-lk-list").innerHTML = `<p class="mk-lk-none">Searching…</p>`;
				clearTimeout(box.wait);
				box.wait = setTimeout(() => tmdbFind(key, q.trim() === qOf(what) ? yearOf(what) : null).then(() => { if (box.isConnected && box.querySelector(".mk-lk-q").value === q) draw(q); },
					(err) => { if (box.isConnected) box.querySelector(".mk-lk-list").innerHTML = `<p class="mk-lk-none">${esc(String(err))}</p>`; }), first ? 0 : 400);
				return;
			}
			const ms = key ? TMDB[key] || [] : [];
			box.querySelector(".mk-lk-list").innerHTML = ms.length ? ms.slice(0, all ? ms.length : LK_MAX).map((m, i) => `<button type="button" class="mk-lk-m" data-i="${i}"><img src="${posterOf(m)}" alt=""><span><b>${esc(m.t)}</b> <i>${m.y} · ${m.tv ? "TV show" + (m.eps ? " · " + m.eps.length + " episodes" : "") : "Movie"} · ${esc(m.by)}</i><small>${esc(m.plot)}</small></span></button>`).join("") + (all ? "" : lkMore(ms.length)) : `<p class="mk-lk-none">Nothing found for “${esc(q)}”. Try another name.</p>`;
			for (const b of box.querySelectorAll(".mk-lk-m")) b.onclick = async () => {
				b.disabled = true;
				try { await tmdbFill(what, ms[+b.dataset.i]); } catch (err) { b.disabled = false; toast(String(err)); return; }
				box.remove(); apply(what, ms[+b.dataset.i]); if (after) after(true); else { lkPrevH = null; showInfo(infoAt); }
			};
			const mo = box.querySelector(".mk-lk-more"); if (mo) mo.onclick = () => { all = true; draw(q); };
			if (!first) lkFit(bx, from);
		};
		box.innerHTML = `<div class="mk-lk-box"><div class="mk-lk-top"><b>Look up “${esc(qOf(what))}”</b>${host ? lkNav() : ""}<button type="button" class="s-nav mk-lk-x" title="Close (Esc)">×</button></div>
			<p class="mk-lk-sub">Choose the matching movie or show.</p><input class="mk-tin mk-lk-q" value="${esc(qOf(what))}" spellcheck="false"><div class="mk-lk-list"></div>
			<p class="mk-lk-credit"><span class="mk-tmdb">TMDB</span>This product uses the TMDB API but is not endorsed or certified by TMDB.</p></div>`;
		if (!host) lkPrevH = null;
		(host || sh).append(box);
		const q = box.querySelector(".mk-lk-q");
		q.addEventListener("input", () => { all = false; draw(q.value); });
		// ×, Esc or a click outside: closed (a run of several ends); Skip: on to the next
		const cancel = (skip) => { box.remove(); if (host && after) after(skip ? false : "stop"); else lkPrevH = null; };
		q.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Escape") { e.preventDefault(); cancel(false); } if (e.key === "Enter") { const f = box.querySelector(".mk-lk-m"); if (f) f.click(); } });
		box.querySelector(".mk-lk-x").onclick = () => cancel(false);
		box.addEventListener("click", (e) => { if (e.target === box) cancel(false); });
		const pv = box.querySelector(".mk-lk-prev"), nx = box.querySelector(".mk-lk-next");
		if (pv) pv.onclick = () => { box.remove(); after("prev"); };
		if (nx) nx.onclick = () => cancel(true);
		draw(q.value, true); lkFit(box.querySelector(".mk-lk-box"), lkPrevH); q.focus();
	};
	w.__mkLookup = lookup;

	// several highlighted: one pane for what they share
	const multiInfo = (view) => {
		const srcs = hlSrcs(view);
		const groups = [];
		for (const x of srcs) {
			let what;
			if (view === "add") {
				w.__mi = x.type === "item" ? x.key : x.itemKey;
				const r = ((() => { const [k, so, nm] = window.__mi.split("\n"), it = zApp.state.av.items[k].find((y) => y.source === so && y.name === nm); return it ? { k, name: it.name, rels: it.tracks.map((t) => [t.rel, t.ext]) } : null; })());
				if (!r) continue;
				const all = r.rels.map(([n, ext]) => ({ name: n, ext }));
				what = { onCard: false, k: r.k, name: r.name, itemKey: w.__mi, all, tracks: x.type === "item" ? all : all.filter((t) => t.name === x.rel) };
			} else {
				const it = (zApp.state.av.card || []).find((y) => y.kind === x.k && y.name === x.name); if (!it) continue;
				const all = it.dir ? filesOf(x.k, x.name, it).map(([n, ext]) => ({ name: n, ext })) : [{ name: x.name, ext: x.name.split(".").pop().toUpperCase() }];
				what = { onCard: true, k: x.k, name: x.name, item: it, all, tracks: x.type === "cfile" ? all.filter((t) => t.name === x.file) : all };
			}
			groups.push(what);
		}
		if (!groups.length) return;
		const kinds = [...new Set(groups.map((g) => g.k))];
		const k = kinds.length === 1 ? kinds[0] : "music";
		const flat = groups.flatMap((g) => g.tracks.map((t) => [g, t]));
		const ro = groups.some((g) => tagRO(g));
		const fields = (kinds.length === 1 ? FIELDS[k](false, false) : [["artist", "Artist"], ["album", "Album"], ["year", "Year"], ["genre", "Genre"]]).filter(Boolean);
		const rows = fields.map(([f, label]) => {
			const vals = [...new Set(flat.map(([g, t]) => String(tagOf(g, t, f) ?? "")))];
			const dot = flat.some(([g, t]) => edited(g, t, f)) ? ` <span class="mk-tdot" title="${dotTip(groups[0])}">●</span>` : "";
			return `<tr><th>${label}</th><td${ro ? "" : ` class="mk-tedit" data-f="${f}" tabindex="0" title="Click to edit all ${flat.length}"`}>${vals.length > 1 ? '<i class="mk-mixed">Mixed</i>' : esc(vals[0] || "—")}${dot}</td></tr>`;
		}).join("");
		mp.stop();
		sh.innerHTML = `<div class="s-head"><div><div class="s-eyebrow"><span class="s-vchip">${flat.length} files</span>${view === "card" ? '<span class="s-vchip">On the card</span>' : ""}</div><h2>${groups.length} highlighted</h2>${kinds.length === 1 && k === "videos" ? '<div class="s-acts s-head-acts"><div class="s-icons"><button type="button" class="s-ico s-ico-l" data-lkall="1">Look up details…</button></div></div>' : ""}</div>
			<div class="s-navs"><button type="button" class="s-nav s-close" title="Close (Esc)">×</button></div></div>
			<div class="s-scroll"><details class="s-sec" open><summary>What they share</summary><div><table class="s-facts mk-tags">${rows}</table>
			<p class="s-note">${ro ? groups.map(tagRO).find(Boolean) : "Mixed means the files differ. Leave it to keep each file's value, or type to set all " + flat.length + "."}</p></div></details>
			<details class="s-sec" open><summary>Files</summary><table class="s-parts">${groups.map((g) => `<tr><td>${esc(g.name)}</td><td class="num">${g.tracks.length === 1 && g.tracks[0].name !== g.name ? esc(g.tracks[0].name) : g.tracks.length + (g.tracks.length === 1 ? " file" : " files")}</td></tr>`).join("")}</table></details></div>`;
		iv.hidden = false;
		sh.querySelector(".s-close").onclick = infoClose;
		// each looked up: one match is taken; more than one, asked one after another
		const la = sh.querySelector("[data-lkall]");
		if (la) la.onclick = async () => {
			const ask = [];
			let took = 0;
			la.disabled = true;
			for (const g of groups) {
				try { await tmdbFind(qOf(g), yearOf(g)); } catch (err) { toast(String(err)); break; }
				const key = Object.keys(TMDB).find((x) => x.toLowerCase() === qOf(g).toLowerCase());
				const ms = key ? TMDB[key] : [];
				const yr = yearOf(g);
				const one = ms.length === 1 ? ms[0] : yr ? ms.find((m) => String(m.y) === yr) : null;
				if (one) { try { await applyNow(g, one); took++; } catch (err) { ask.push(g); } } else ask.push(g);
			}
			const next = () => { const g = ask.shift(); if (g) lookup(g, next); else { toast(took + " matched automatically"); multiInfo(view); } };
			next();
		};
		for (const td of sh.querySelectorAll(".mk-tedit")) td.onclick = () => {
			if (td.querySelector("input")) return;
			const f = td.dataset.f, label = td.previousElementSibling.textContent;
			const vals = [...new Set(flat.map(([g, t]) => String(tagOf(g, t, f) ?? "")))];
			const inp = d.createElement("input"); inp.className = "mk-tin"; inp.value = vals.length > 1 ? "" : vals[0]; inp.placeholder = vals.length > 1 ? "Mixed · type to set all " + flat.length : "";
			td.replaceChildren(inp); inp.focus(); inp.select();
			let done = false;
			const finish = (keep) => {
				if (done) return; done = true;
				const nv = inp.value.trim();
				if (keep && !(vals.length > 1 && nv === "") && !(vals.length === 1 && nv === vals[0])) {
					record(view, "change " + label + " of " + flat.length + " files", () => { for (const [g, t] of flat) { const id = tid(g, t), e = { ...(tags[view][id] || {}) }; if (nv === String(baseTag(g, t, f) ?? "")) delete e[f]; else e[f] = nv; if (Object.keys(e).length) tags[view][id] = e; else delete tags[view][id]; } });
					toast(label + " changed on " + flat.length + " files" + (view === "card" ? ". Saved after Review." : ""));
				}
				multiInfo(view);
			};
			inp.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); finish(true); } else if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); finish(false); } else e.stopPropagation(); });
			inp.addEventListener("blur", () => finish(false));
		};
	};
	w.__mkMultiInfo = multiInfo;

	// ---- the pane's player, as a .hive's: ⏮ ▶ ⏭, the track, a bar to move through it, the volume; the next track follows
	// ---- one mute at the top: the speaker mutes everything; the note goes; Auto-play stays on the dock
	w.__mkMuted = false;
	const mutedNow = () => w.__mkMuted;
	const setMuted = (m) => {
		w.__mkMuted = m;
		const sp = d.getElementById("tg-sfx");
		sp.setAttribute("aria-pressed", String(!m));
		sp.title = m ? "Sound: muted (click to unmute)" : "Sound: on (click to mute everything)";
		sp.setAttribute("aria-label", "Mute");
		(zApp.settings.sfx = (!m));
		hush();
	};
	// (the mockup holds the app's own sounds silent; the real app would put one gain in front of them)
	const hush = () => {
		const m = w.__mkMuted;
		((() => {
			if (typeof zApp.music !== "undefined" && zApp.music.out && zApp.music.out.gain) zApp.music.out.gain.value = m ? 0 : 1;
			if (zApp.state.av.play && zApp.state.av.play.audio) zApp.state.av.play.audio.muted = m;
			if (typeof zApp.sm !== "undefined" && zApp.sm.out) zApp.sm.out.gain.value = m ? 0 : zApp.sm.vol;
		})());
	};
	setInterval(hush, 200);
	w.__mkSetMuted = setMuted;
	{
		const note = d.getElementById("tg-music"); if (note) note.style.display = "none";
		const sp = d.getElementById("tg-sfx");
		const fresh = sp.cloneNode(true); sp.replaceWith(fresh);
		fresh.addEventListener("click", () => setMuted(!mutedNow()));
		setMuted(false);
	}
	setInterval(() => { if (!iv.hidden) mp.loud(); }, 200);
	// videos follow the one mute too, and their own mute button sets it
	const tieVideo = (v) => {
		if (!v || v.__tied) return;
		v.__tied = true;
		v.muted = mutedNow();
		v.addEventListener("volumechange", () => { if (v.muted !== mutedNow()) setMuted(v.muted); });
	};
	setInterval(() => {
		const m = mutedNow();
		// (the page's videos by their tag, then the ones in a sheet: one selector over the whole page cost more with every row)
		for (const v of d.getElementsByTagName("video")) if (v.matches(".mk-isheet video, .mk-vp video, #sheet video[controls], .s-zoom video")) { tieVideo(v); if (v.muted !== m) v.muted = m; }
	}, 200);
	const mp = {
		what: null, i: -1, playing: false, pos: 0, t0: 0, timer: 0, audio: null, url: null, el: null, vol: 0.8,
		bar(what) {
			this.what = what; this.i = -1; this.pos = 0;
			const el = d.createElement("div");
			el.className = "s-mp";
			el.innerHTML = '<button type="button" class="mp-prev" title="Previous track">⏮</button><button type="button" class="mp-big" title="Play or pause (Space)">▶</button><button type="button" class="mp-next" title="Next track">⏭</button><span class="mp-name"></span><input type="range" class="mp-pos" min="0" max="1000" value="0" aria-label="Move through the track"><span class="mp-t"></span><button type="button" class="mk-mute" aria-label="Music"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9h4l5-4v14l-5-4H4z" fill="currentColor"/><path class="tg-on" d="M16 9a4 4 0 0 1 0 6M18.5 6.5a7.5 7.5 0 0 1 0 11" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/><path class="tg-off" d="M16 9l5 6M21 9l-5 6" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg></button><input type="range" class="mp-vol" min="0" max="100" value="80" aria-label="Volume">';
			el.querySelector(".mp-prev").onclick = () => this.skip(-1);
			el.querySelector(".mp-next").onclick = () => this.skip(1);
			el.querySelector(".mp-big").onclick = () => this.toggle(Math.max(0, this.i));
			el.querySelector(".mp-pos").oninput = (e) => { const t = this.what.tracks[Math.max(0, this.i)]; if (!t) return; this.pos = e.target.value / 1000 * t.secs; this.t0 = performance.now() - this.pos * 1000; if (this.audio && zApp.TAURI) this.audio.currentTime = this.pos; this.draw(); };
			el.querySelector(".mp-vol").oninput = (e) => { this.vol = e.target.value / 100; this.loud(); };
			el.querySelector(".mk-mute").onclick = () => { setMuted(!mutedNow()); this.loud(); };
			this.el = el;
			this.draw();
			return el;
		},
		async play(j) {
			this.halt();
			this.i = j; this.pos = 0; this.playing = true; this.t0 = performance.now();
			const t = this.what.tracks[j];
			// the file itself, read whole (audio_bytes) as the list's ▶ does; its own length once the page knows it.
			// (The browser's demo plays its short tone, over and over.)
			const real = zApp.TAURI;
			const ask = (this.ask = (this.ask || 0) + 1);
			try {
				const bytes = await zApp.invoke("audio_bytes", { path: real ? t.path : "x" });
				if (ask !== this.ask) return;
				const mime = real ? (zApp.AV_MIME[String(t.ext || "").toUpperCase()] || "audio/mpeg").split(";")[0] : "audio/wav";
				this.url = URL.createObjectURL(new Blob([bytes], { type: mime }));
				this.audio = new w.Audio(this.url); this.audio.loop = !real; this.loud();
				const a = this.audio;
				a.addEventListener("loadedmetadata", () => { if (real && isFinite(a.duration) && a.duration > 0) { t.secs = a.duration; this.draw(); } });
				a.addEventListener("ended", () => { if (this.audio !== a) return; if (this.i < this.what.tracks.length - 1) this.play(this.i + 1); else this.stop(); });
				a.addEventListener("error", () => { if (this.audio !== a) return; this.stop(); toast("“" + titleOf(t.name) + "” could not be played here."); });
				a.play().catch(() => {});
			} catch (err) { if (ask === this.ask) { this.stop(); toast(String(err)); } return; }
			this.timer = setInterval(() => {
				// the audio's own clock in the app; the demo's tone loops, so its time is counted here
				this.pos = real && this.audio ? this.audio.currentTime : (performance.now() - this.t0) / 1000;
				if (!real && this.pos >= t.secs) { if (this.i < this.what.tracks.length - 1) this.play(this.i + 1); else this.stop(); return; }
				this.draw();
			}, 250);
			this.draw();
		},
		// muted while the music note at the top is off; the slider keeps its place
		on() { return !mutedNow(); },
		loud() {
			const on = this.on();
			if (this.audio) this.audio.volume = on ? this.vol : 0;
			const b = this.el && this.el.querySelector(".mk-mute");
			if (b) { b.setAttribute("aria-pressed", String(on)); b.title = on ? "Mute everything" : "Unmute"; }
		},
		halt() { clearInterval(this.timer); if (this.audio) { this.audio.pause(); this.audio = null; } if (this.url) { URL.revokeObjectURL(this.url); this.url = null; } },
		// (in the app the file stays loaded while paused, and goes on from where it was)
		pause() { if (this.audio && zApp.TAURI) { clearInterval(this.timer); this.audio.pause(); } else this.halt(); this.playing = false; this.draw(); },
		resume() {
			if (this.audio && zApp.TAURI) {
				this.playing = true; this.audio.play().catch(() => {});
				this.timer = setInterval(() => { this.pos = this.audio ? this.audio.currentTime : this.pos; this.draw(); }, 250);
				return this.draw();
			}
			const keep = this.pos, j = this.i; this.play(j).then(() => { this.pos = keep; this.t0 = performance.now() - keep * 1000; this.draw(); });
		},
		toggle(j) { if (this.playing && j === this.i) this.pause(); else if (!this.playing && j === this.i && this.pos > 0) this.resume(); else this.play(j); },
		skip(n) { const j = Math.min(this.what.tracks.length - 1, Math.max(0, this.i + n)); this.play(j); },
		stop() { this.halt(); this.playing = false; this.i = -1; this.pos = 0; this.draw(); },
		draw() {
			const el = this.el;
			if (!el || !el.isConnected) return;
			const j = Math.max(0, this.i), t = this.what.tracks[j];
			el.querySelector(".mp-big").textContent = this.playing ? "❚❚" : "▶";
			el.querySelector(".mp-prev").disabled = this.i <= 0;
			el.querySelector(".mp-next").disabled = j >= this.what.tracks.length - 1;
			el.querySelector(".mp-name").textContent = t ? titleOf(t.name) : "";
			el.querySelector(".mp-t").textContent = t ? hms(this.pos) + " / " + hms(t.secs) : "";
			const pos = el.querySelector(".mp-pos"); if (d.activeElement !== pos) pos.value = t ? Math.round(this.pos / t.secs * 1000) : 0;
			sh.querySelectorAll("tr.s-track").forEach((r, k) => {
				const on = k === this.i && (this.playing || this.pos > 0);
				r.classList.toggle("on", on);
				r.style.setProperty("--p", on && this.what.tracks[k] ? Math.min(100, this.pos / this.what.tracks[k].secs * 100).toFixed(1) + "%" : "0%");
				const b = r.querySelector(".s-play"); if (b) b.textContent = k === this.i && this.playing ? "❚❚" : "▶";
			});
			const pa = sh.querySelector(".mk-playall"); if (pa) pa.textContent = this.playing ? "❚❚ Pause" : "▶ " + (this.what.k === "books" ? "Play book" : this.what.tracks.length > 1 ? "Play album" : "Play");
		},
	};

	// ---- the card's file actions: rename, new folder, delete (asked first)
	const ask = (title, body, okText, danger, input) => new Promise((res) => {
		const v = d.createElement("div");
		v.className = "sheet-veil mk-ask"; 
		v.innerHTML = `<div class="sheet mk-asksheet" role="alertdialog" aria-modal="true"><h2>${title}</h2>${body ? `<p>${body}</p>` : ""}${input != null ? `<input type="text" class="mk-in" value="${esc(input)}">` : ""}<div class="mk-askb"><button type="button" class="mk-no">Cancel</button><button type="button" class="go${danger ? " erase" : ""} mk-yes">${okText}</button></div></div>`;
		d.body.append(v);
		const inp = v.querySelector(".mk-in");
		const done = (ok) => { v.remove(); res(ok ? (inp ? inp.value.trim() : true) : null); };
		v.querySelector(".mk-no").onclick = () => done(false);
		v.querySelector(".mk-yes").onclick = () => done(true);
		v.addEventListener("click", (e) => { if (e.target === v) done(false); });
		v.addEventListener("keydown", (e) => { if (e.key === "Escape") { e.stopPropagation(); done(false); } if (e.key === "Enter") done(true); });
		if (inp) { inp.focus(); inp.setSelectionRange(0, inp.value.replace(/\.[^.]+$/, "").length); } else v.querySelector(".mk-no").focus();
	});
	const redrawCard = () => { (() => { zApp.state.av.cdel.clear(); zApp.$("av-body").dataset.key = ""; zApp.render() })(); };
	const renameOnCard = async (what) => {
		const old = what.file || what.name;
		const nn = await ask("Rename", null, "Rename", false, old);
		if (!nn || nn === old) return;
		record("card", "rename “" + old + "”", () => {
		cardOps = [...cardOps, { op: "rename", from: old, to: nn, ...realOp({ op: "rename", kind: what.k, from: what.file ? what.name + "/" + old : old, to: nn }) }];
		if (what.file) { const f = filesOf(what.k, what.name, what.item).find((x) => x[0] === old); if (f) f[0] = nn; }
		else {
			const v = fileCache.get(what.k + "\n" + old); if (v) { fileCache.delete(what.k + "\n" + old); fileCache.set(what.k + "\n" + nn, v); }
			w.__rn = { k: what.k, old, nn };
			((() => { const { k, old, nn } = window.__rn, x = zApp.state.av.card.find((x) => x.kind === k && x.name === old); if (x) x.name = nn; })());
		}
		});
		redrawCard(); mvToast("Renamed to “" + nn + "” at " + SAVE, "card", "undo");
		if (!iv.hidden) infoClose();
	};
	const newFolderOnCard = async (k) => {
		const nn = await ask("New folder in " + PLACE[k], null, "Create", false, "New folder");
		if (!nn) return;
		w.__nf = { k, nn };
		record("card", "new folder “" + nn + "”", () => {
			cardOps = [...cardOps, { op: "folder", to: nn, in: PLACE[k], ...realOp({ op: "mkdir", kind: k, name: nn }) }];
			((() => { const { k, nn } = window.__nf; zApp.state.av.card.push({ kind: k, name: nn, dir: true, files: 0, bytes: 0 }); })());
		});
		redrawCard(); mvToast("New folder “" + nn + "” in " + PLACE[k], "card", "undo");
	};
	const deleteOnCard = async (what) => {
		const n = what.tracks.length, b = what.tracks.reduce((m, t) => m + t.bytes, 0);
		const name = what.file || what.name;
		// waits for Save to Card, like a move, so it can be undone: no question first
		record("card", "delete “" + name + "”", () => {
		cardOps = [...cardOps, { op: "delete", from: name, b, ...realOp({ op: "delete", kind: what.k, path: what.file ? what.name + "/" + what.file : what.name }) }];
		if (what.file) {
			const fl = filesOf(what.k, what.name, what.item), fi = fl.findIndex((x) => x[0] === what.file);
			if (fi >= 0) fl.splice(fi, 1);
			w.__dl = { k: what.k, name: what.name, b };
			((() => { const { k, name, b } = window.__dl, x = zApp.state.av.card.find((x) => x.kind === k && x.name === name); if (x) { x.files--; x.bytes -= b; if (!x.files) zApp.state.av.card.splice(zApp.state.av.card.indexOf(x), 1); } })());
		} else {
			w.__dl = { k: what.k, name: what.name };
			((() => { const { k, name } = window.__dl, i = zApp.state.av.card.findIndex((x) => x.kind === k && x.name === name); if (i >= 0) zApp.state.av.card.splice(i, 1); })());
		}
		});
		if (!iv.hidden) infoClose();
		redrawCard(); mvToast("“" + name + "” deleted at " + SAVE, "card", "undo");
	};
	// double-click a row: its info
	$("av-body").addEventListener("dblclick", (e) => {
		const row = e.target.closest(".av-item, .av-track");
		if (!row || e.target.closest("input, button")) return;
		openInfo(row);
	});

	// Moving on the card: a folder, or one of its files, to another part
	const moveOnCard = (k, name, file, to) => {
		w.__mc = { k, name, file, to };
		((() => {
			const { k, name, file, to } = window.__mc, list = zApp.state.av.card;
			const i = list.findIndex((x) => x.kind === k && x.name === name);
			if (i < 0) return;
			const x = list[i];
			if (!file) { x.kind = to; const fc = window.__mkFiles.fileCache, v = fc.get(k + "\n" + name); if (v) { fc.delete(k + "\n" + name); fc.set(to + "\n" + name, v); } }
			else {
				const fl = window.__mkFiles.filesOf(k, name, x), fi = fl.findIndex((f) => f[0] === file);
				const each = fi >= 0 ? fl[fi][2] : Math.round(x.bytes / x.files);
				if (fi >= 0) fl.splice(fi, 1);
				x.files -= 1; x.bytes -= each;
				if (!x.files) list.splice(i, 1);
				list.push({ kind: to, name: file, dir: false, files: 1, bytes: each });
			}
			zApp.state.av.cdel.clear();
			zApp.$("av-body").dataset.key = "";
			zApp.render();
		})());
	};

	// ---- Dragging on Audio and Video: an album, folder or file to another type; a file to another album or folder.
	// The computer's files never move: only where they go on the card. The card's moves are staged, and made on Review.
	const AUDIO_X = ["MP3", "M4A", "M4B", "MP4", "AAC", "FLAC", "OGG", "OGA", "OPUS", "WAV", "WMA", "ALAC", "AIFF", "AIF", "MID", "MIDI"];
	const PLAYS_X = ["MP3", "M4A", "M4B", "MP4", "AAC", "FLAC", "OGG", "OGA", "OPUS", "WAV"];
	// how one file does in part `to`, as audio.rs judges it: refused, plays, or converted to MP3
	const fitOne = (from, to, ext) => {
		if ((from === "videos") !== (to === "videos")) return { no: to === "videos" ? "Videos takes video files only." : PLACE[to] + " takes audio files only." };
		const wont = to === "menu" && !["MP3", "OGG"].includes(ext) ? "Menu Music plays MP3 and Ogg, not " + ext + "."
			: to !== "videos" && !PLAYS_X.includes(ext) ? PLACE[to] + " does not play " + ext + "." : null;
		return { wont, conv: !!wont && !["MID", "MIDI"].includes(ext) };
	};
	// all of a move's files: refused (why), or how many are converted; a file that already can't play doesn't stop the move
	const fitAll = (src, tgt) => {
		let conv = 0; const fits = [];
		for (const f of srcFiles(src)) {
			const r = fitOne(src.k, tgt.k, f.ext);
			if (r.no) return { no: r.no };
			if (r.wont && !r.conv && !f.bad) return { no: "“" + f.name + "” cannot play in " + PLACE[tgt.k] + ": " + r.wont };
			if (r.wont && r.conv) conv++;
			fits.push([r.wont, r.conv]);
		}
		return { conv, fits };
	};
	const srcFiles = (src) => {
		if (src.view === "add") { w.__mvq = src.type === "item" ? src.key : src.itemKey; return ((() => { const [k, so, nm] = window.__mvq.split("\n"), it = zApp.state.av.items[k].find((x) => x.source === so && x.name === nm); return it ? it.tracks.map((t) => ({ name: t.rel.split("/").pop(), rel: t.rel, ext: t.ext, bad: !!t.wont && !t.converts })) : []; })()).filter((f) => src.type === "item" || f.rel === src.rel); }
		const x = (zApp.state.av.card || []).find((y) => y.kind === src.k && y.name === src.name);
		if (!x) return [];
		if (src.type === "cfile") return filesOf(src.k, src.name, x).filter((f) => f[0] === src.file).map(([f, ext]) => ({ name: f, ext }));
		return x.dir ? filesOf(src.k, src.name, x).map(([f, ext]) => ({ name: f, ext })) : [{ name: x.name, ext: x.name.split(".").pop().toUpperCase() }];
	};
	const where = (k, sub) => PLACE[k] + (sub ? " › " + sub : "");
	// what a row is, to drag or to drop on
	const srcOf = (row) => {
		const card = zApp.state.games.view === "card";
		if (!row || row.dataset.avPart) return null;
		if (!card) {
			if (row.dataset.avItem) { const [k, , name] = row.dataset.avItem.split("\n"); return { view: "add", type: "item", key: row.dataset.avItem, k, name, from: where(k) }; }
			if (row.dataset.avTrack) { const id = row.dataset.avTrack.split("\n"), rel = id.slice(3).join("\n"); return { view: "add", type: "track", key: row.dataset.avTrack, itemKey: id.slice(0, 3).join("\n"), k: id[0], rel, name: rel.split("/").pop(), from: where(id[0], id[2]) }; }
			return null;
		}
		if (row.dataset.avTrack && row.dataset.avTrack.startsWith("card\n")) { const id = row.dataset.avTrack.split("\n"); return { view: "card", type: "cfile", k: id[1], name: id[2], file: id.slice(3).join("\n"), from: where(id[1], id[2]) }; }
		const t = row.querySelector("[data-av-ctick]");
		if (!t) return null;
		const [k, name] = t.dataset.avCtick.split("\n"), x = (zApp.state.av.card || []).find((y) => y.kind === k && y.name === name);
		return x ? { view: "card", type: "citem", k, name, dir: !!x.dir, from: where(k) } : null;
	};
	const tgtOf = (row, src) => {
		if (!row) return null;
		if (row.dataset.avPart) return { k: row.dataset.avPart };
		const s = srcOf(row);
		if (!s) return null;
		const folderish = src.type === "item" || (src.type === "citem" && src.dir);
		if (s.view === "add") { const key = s.type === "item" ? s.key : s.itemKey, nm = key.split("\n")[2]; return folderish ? { k: s.k } : { k: s.k, item: key, sub: nm }; }
		if (s.type === "cfile") return folderish ? { k: s.k } : { k: s.k, folder: s.name, sub: s.name };
		return s.dir && !folderish ? { k: s.k, folder: s.name, sub: s.name } : { k: s.k };
	};
	const sameSpot = (src, tgt) => src.type === "item" || src.type === "citem" && (src.dir || !tgt.folder) ? tgt.k === src.k && !tgt.item && !tgt.folder
		: src.type === "track" ? tgt.item === src.itemKey || (!tgt.item && tgt.k === src.k && false)
		: tgt.folder ? tgt.k === src.k && tgt.folder === src.name : false;

	// staged and done moves, each list's own: marks say where a thing came from; undo and redo hold whole states
	const mvMarks = { add: {}, card: {} };
	const hist = { add: { u: [], r: [], base: null }, card: { u: [], r: [], base: null } };
	// renames, deletes and new folders on the SD card, waiting for Save to Card (in the card list's undo history)
	let cardOps = [], cardMv = [], opSeq = 0;
	// what each change does on the card at Save to Card (card_apply_changes), in the order made
	const realOp = (o) => ({ real: o, seq: ++opSeq });
	const snap = (view) => view === "add"
		? JSON.stringify({ s: JSON.stringify({ items: zApp.state.av.items, paths: zApp.state.av.paths }), m: mvMarks.add, t: tags.add, p: w.zPlSnap ? w.zPlSnap() : null })
		: JSON.stringify({ c: zApp.state.av.card, f: [...fileCache], m: mvMarks.card, o: [...cardOpen], t: tags.card, z: cmpCard, x: cardOps, v: cardMv, g: w.cardWaitSnap() });
	const load = (view, json) => {
		const o = JSON.parse(json);
		tags[view] = o.t || {};
		if (!iv.hidden) setTimeout(() => { if (!iv.hidden && infoRows.length) showInfo(infoAt); }, 50);
		if (view === "add") { w.__mvs = o.s; ((() => { const o = JSON.parse(window.__mvs); zApp.state.av.items = o.items; zApp.state.av.paths = o.paths; zApp.$("av-body").dataset.key = ""; zApp.render(); })()); mvMarks.add = o.m; if (o.p && w.zPlLoad) w.zPlLoad(o.p); }
		else { w.__mvs = JSON.stringify(o.c); (zApp.state.av.card = JSON.parse(window.__mvs)); fileCache.clear(); for (const [k, v] of o.f) fileCache.set(k, v); mvMarks.card = o.m; cmpCard = o.z || {}; cardOps = o.x || []; cardMv = o.v || []; cardOpen.clear(); for (const k of o.o) cardOpen.add(k); if (o.g) w.cardWaitLoad(o.g); redrawCard(); }
	};
	const lc = (t) => t.charAt(0).toLowerCase() + t.slice(1);
	let recording = false;
	const record = (view, label, fn) => {
		// (one step: a change made inside another is part of it)
		if (recording) return fn();
		recording = true;
		try { recordOne(view, label, fn); } finally { recording = false; }
	};
	const recordOne = (view, label, fn) => {
		const h = hist[view], before = snap(view);
		if (!h.base) h.base = before;
		fn();
		h.u.push({ label, before, after: snap(view) }); h.r = [];
		mvBar();
	};
	const mvForget = (view) => { hist[view] = { u: [], r: [], base: null }; mvMarks[view] = {}; mvBar(); };
	w.__mkMvForget = mvForget;
	// the games' changes on the SD card (app.js, cardChange): one step each in the card list's history, and its toast
	w.cardRecord = (label, fn) => record("card", label, fn);
	w.cardToast = (text) => mvToast(text, "card", "undo");
	// (a place taken off in the source panel: panels.py)
	w.addRecord = (label, fn) => record("add", label, fn);
	w.addLast = () => { const u = hist.add.u; return u.length ? u[u.length - 1].label : ""; };
	w.addUndo = () => undo("add");
	// a step's label said as done, for the Undo: and Redo: toasts and tips (the user, 2026-12-21): "move “X” to Music" is
	// "moved “X” to Music". Labels are made as orders (record's callers, app.js cardChange): their first word turned
	const PAST = { add: "added", change: "changed", choose: "chose", compress: "compressed", copy: "copied", delete: "deleted",
		download: "downloaded", edit: "edited", look: "looked", make: "made", move: "moved", put: "put", remove: "removed",
		rename: "renamed", replace: "replaced", reset: "reset", restore: "restored", revert: "reverted", set: "set", turn: "turned" };
	const past = (label) => {
		const t = lc(label), m = t.match(/^(do not compress|new folder) /);
		if (m) return (m[1] === "new folder" ? "made the new folder " : "turned off compression for ") + t.slice(m[0].length);
		const w = t.split(" ")[0];
		return PAST[w] ? PAST[w] + t.slice(w.length) : t;
	};
	const undo = (view) => { const h = hist[view], e = h.u.pop(); if (!e) return; load(view, e.before); h.r.push(e); mvBar(); mvToast("Undo: " + past(e.label), view, "redo"); };
	const redo = (view) => { const h = hist[view], e = h.r.pop(); if (!e) return; load(view, e.after); h.u.push(e); mvBar(); mvToast("Redo: " + past(e.label), view, "undo"); };
	const reset = (view) => { const h = hist[view]; if (!h.base || snap(view) === h.base) return; const base = h.base; record(view, "reset all changes", () => load(view, base)); mvToast(view === "card" ? "All changes to the SD card reset" : "All changes reset", view, "undo"); };

	// ---- Highlighting on Audio and Video, as on Games and in the Finder: a click highlights (again, un-highlights),
	// ⌘-click adds or takes one, ⇧-click the run between, ⌘A all, Esc or empty space none; the chevron opens and closes
	const hl = { add: new Set(), card: new Set() };
	let hlAnchor = null;
	const vkey = () => zApp.state.games.view === "card" ? "card" : "add";
	const idOf = (s) => s.type === "item" || s.type === "track" ? s.key : s.type === "citem" ? s.k + "\n" + s.name : s.k + "\n" + s.name + "\n" + s.file;
	// a highlighted thing from its id, shown or not
	const srcFromId = (view, id) => {
		const p = id.split("\n");
		if (view === "add") return p.length === 3 ? { view, type: "item", key: id, k: p[0], name: p[2], from: where(p[0]) }
			: { view, type: "track", key: id, itemKey: p.slice(0, 3).join("\n"), k: p[0], rel: p.slice(3).join("\n"), name: p.slice(3).join("\n").split("/").pop(), from: where(p[0], p[2]) };
		if (p.length === 2) { const x = (zApp.state.av.card || []).find((y) => y.kind === p[0] && y.name === p[1]); return x ? { view, type: "citem", k: p[0], name: p[1], dir: !!x.dir, from: where(p[0]) } : null; }
		return { view, type: "cfile", k: p[0], name: p[1], file: p.slice(2).join("\n"), from: where(p[0], p[1]) };
	};
	// the highlighted ones to act on: an album with some of its own songs counts once, as the album
	const hlSrcs = (view) => {
		const ids = [...hl[view]];
		return ids.filter((id) => { const p = id.split("\n"); return view === "add" ? !(p.length === 4 && hl.add.has(p.slice(0, 3).join("\n"))) : !(p.length === 3 && hl.card.has(p[0] + "\n" + p[1])); })
			.map((id) => srcFromId(view, id)).filter(Boolean);
	};
	const shownIds = () => [...$("av-body").children].filter((r) => r.style.display !== "none" && !r.dataset.avPart && !r.classList.contains("mk-ghost")).map((r) => { const s = srcOf(r); return s ? idOf(s) : null; }).filter(Boolean);
	const hlDraw = () => {
		const body = $("av-body"); if (!body) return;
		const set = hl[vkey()];
		for (const r of body.children) { if (r.dataset.avPart) continue; const s = srcOf(r); const on = !!s && set.has(idOf(s)); if (r.classList.contains("on") !== on) r.classList.toggle("on", on); }
		hlPill();
	};
	$("av-body").addEventListener("click", (e) => {
		const t = e.target;
		if (!t.closest || e.detail > 1) return;
		if (t.closest("input, button, .gt-tick, .gt-discs, .av-play, .mk-dots, [data-av-rm]")) return;
		const row = t.closest(".gt-row");
		const view = vkey(), set = hl[view];
		if (!row) { if (set.size) { set.clear(); hlDraw(); } return; }
		if (row.dataset.avPart || row.classList.contains("mk-ghost")) return;
		const s = srcOf(row); if (!s) return;
		// (the row's own click, opening it, is the chevron's alone now)
		e.stopPropagation(); e.preventDefault();
		const id = idOf(s);
		if (e.shiftKey && hlAnchor) {
			const ids = shownIds(), a = ids.indexOf(hlAnchor), b = ids.indexOf(id);
			if (a >= 0 && b >= 0) { if (!(e.metaKey || e.ctrlKey)) set.clear(); for (const x of ids.slice(Math.min(a, b), Math.max(a, b) + 1)) set.add(x); }
		} else if (e.metaKey || e.ctrlKey) { if (set.has(id)) set.delete(id); else set.add(id); hlAnchor = id; }
		else { const only = set.size === 1 && set.has(id); set.clear(); if (!only) set.add(id); hlAnchor = id; }
		hlDraw();
	}, true);
	// ⌘A and Esc
	d.addEventListener("keydown", (e) => {
		if (!isAvList() || (e.target.closest && e.target.closest("input, textarea, [contenteditable]"))) return;
		if (!cm.hidden) return;
		const set = hl[vkey()];
		if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "a") { e.preventDefault(); for (const x of shownIds()) set.add(x); hlDraw(); }
		else if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "i" && set.size) {
			e.preventDefault();
			if (hlSrcs(vkey()).length > 1) multiInfo(vkey());
			else { const id = [...set][0], row = [...$("av-body").children].find((r) => { const s2 = srcOf(r); return s2 && idOf(s2) === id; }); if (row) openInfo(row); }
		}
		else if (e.key === "Escape" && set.size) { set.clear(); hlDraw(); }
	});
	// what's shown changes (another list, a move undone): highlights of things gone are dropped
	const hlPrune = () => {
		if (!isAvList()) return;
		const view = vkey(), set = hl[view];
		for (const id of [...set]) if (!srcFromId(view, id) || (view === "add" && !((() => { const p = (id).split("\n"), it = (zApp.state.av.items[p[0]] || []).find((x) => x.source === p[1] && x.name === p[2]); return !!it && (p.length === 3 || it.tracks.some((t) => t.rel === p.slice(3).join("\n"))); })())) || (view === "card" && id.split("\n").length === 3 && !(() => { const p = id.split("\n"), x = (zApp.state.av.card || []).find((y) => y.kind === p[0] && y.name === p[1]); return x && filesOf(p[0], p[1], x).some((f) => f[0] === p.slice(2).join("\n")); })())) set.delete(id);
		hlDraw();
	};
	setInterval(hlPrune, 600);
	w.__mkHl = hlDraw;

	// the highlighted ones' actions: a small bar over the list's foot (it moves nothing), as soon as two are highlighted
	const pill = d.createElement("div"); pill.className = "mk-hlpill"; pill.hidden = true; d.body.append(pill);
	const gamesCardList = () => zApp.state.step === "games" && zApp.state.games.view === "card" && zApp.state.av.kind !== "audio";
	const hlPill = () => {
		if (gamesCardList()) {
			const n = zApp.state.games.cardSel.size;
			pill.hidden = !n;
			if (!n) return;
			const key = "g" + n;
			if (pill.dataset.key === key) return;
			pill.dataset.key = key;
			pill.innerHTML = `<b>${n === 1 ? "1 game" : n + " games"} highlighted</b><button type="button" data-hp="gdel" class="danger">Delete</button><button type="button" data-hp="gclear" aria-label="Clear the highlights" title="Clear the highlights">×</button>`;
			const body = d.getElementById("ct-body").getBoundingClientRect();
			pill.style.left = (body.left + body.width / 2) + "px"; pill.style.top = (body.bottom - 54) + "px";
			return;
		}
		const view = vkey(), n = hl[view].size;
		// (on the card, from one: Delete is here, with no box to tick)
		const show = isAvList() && n >= (view === "card" ? 1 : 2);
		pill.hidden = !show;
		if (!show) return;
		const key = view + n;
		if (pill.dataset.key === key) return;
		pill.dataset.key = key;
		pill.innerHTML = `<b>${n} highlighted</b>` + (view === "add" ? `<button type="button" data-hp="sel">Select for copying</button><button type="button" data-hp="desel">Deselect</button>` : "") + `<button type="button" data-hp="move">Move to ▾</button>` + (view === "card" ? `<button type="button" data-hp="cmp">Compress</button><button type="button" data-hp="del" class="danger">Delete</button>` : "") + `<button type="button" data-hp="clear" aria-label="Clear the highlights" title="Clear the highlights">×</button>`;
		const body = $("av-body").getBoundingClientRect();
		pill.style.left = (body.left + body.width / 2) + "px"; pill.style.top = (body.bottom - 54) + "px";
	};
	const hlTick = (on) => {
		w.__hlt = { ids: hlSrcs("add").map((x) => x.key), on };
		((() => { const { ids, on } = window.__hlt, a = zApp.state.av;
			for (const id of ids) { const p = id.split("\n"), it = a.items[p[0]].find((x) => x.source === p[1] && x.name === p[2]); if (!it) continue;
				for (const t of it.tracks) if (p.length === 3 || t.rel === p.slice(3).join("\n")) { const k = id.split("\n").slice(0, 3).join("\n") + "\n" + t.rel; if (on) a.off.delete(k); else a.off.add(k); } }
			zApp.render(); })());
	};
	const hlDelete = async () => {
		const srcs = hlSrcs("card");
		const sizeOf = (x) => { const it = (zApp.state.av.card || []).find((y) => y.kind === x.k && y.name === x.name); if (!it) return 0; return x.type === "cfile" ? (filesOf(x.k, x.name, it).find((f) => f[0] === x.file) || [0, 0, 0])[2] : it.bytes; };
		const b = srcs.reduce((m, x) => m + sizeOf(x), 0);
		const one = srcs.length === 1 ? "“" + (srcs[0].file || srcs[0].name) + "”" : srcs.length + " items";
		record("card", "delete " + one, () => {
		cardOps = [...cardOps, ...srcs.map((x) => ({ op: "delete", from: x.file || x.name, b: sizeOf(x), ...realOp({ op: "delete", kind: x.k, path: x.type === "cfile" ? x.name + "/" + x.file : x.name }) }))];
		const list = zApp.state.av.card;
		for (const x of srcs) {
			const it = list.find((y) => y.kind === x.k && y.name === x.name); if (!it) continue;
			if (x.type === "cfile") { const fl = filesOf(x.k, x.name, it), fi = fl.findIndex((f) => f[0] === x.file); if (fi >= 0) { it.bytes -= fl[fi][2]; it.files--; fl.splice(fi, 1); } if (!it.files) list.splice(list.indexOf(it), 1); }
			else list.splice(list.indexOf(it), 1);
		}
		});
		hl.card.clear(); redrawCard(); mvToast("Deleted " + one, "card", "undo");
	};
	// the card's highlighted games: the app's own Delete sheet, for them
	const gamesDelete = () => ((() => { const g = zApp.state.games, list = (g.cardGames || []).filter((x) => g.cardSel.has(zApp.ckey(x))); if (list.length) zApp.delAsk(list); })());
	setInterval(() => { if (zApp.state.step === "games") hlPill(); else pill.hidden = true; }, 300);
	// with no boxes on the card, a system's "0 of 2" (how many ticked) is just how many
	const cardCounts = () => {
		if (zApp.state.games.view !== "card") return;
		for (const c of d.querySelectorAll("#ct-body .gt-group .gt-count, #av-body .gt-group .gt-count")) { const t = c.textContent.replace(/^\s*[\d,]+ of ([\d,]+)/, (_, n) => n + (c.closest("#ct-body") ? (n === "1" ? " game" : " games") : "")); if (t !== c.textContent) c.textContent = t; }
	};
	setInterval(onChange(cardCounts), 300);
	for (const id of ["ct-body", "av-body"]) new w.MutationObserver(cardCounts).observe(d.getElementById(id), { childList: true, subtree: true, characterData: true });
	// ⌘⌫ deletes what's highlighted on the card, as the Finder's Move to Trash
	d.addEventListener("keydown", (e) => {
		if (!(e.metaKey || e.ctrlKey) || (e.key !== "Backspace" && e.key !== "Delete") || (e.target.closest && e.target.closest("input, textarea, [contenteditable]"))) return;
		if (gamesCardList()) { if (zApp.state.games.cardSel.size) { e.preventDefault(); gamesDelete(); } return; }
		if (isAvList() && vkey() === "card" && hl.card.size) { e.preventDefault(); hlDelete(); }
	});
	// the card games' right-click menu: no Select or Deselect (no boxes there now); Delete at its foot
	d.addEventListener("contextmenu", (e) => {
		if (!gamesCardList() || !e.target.closest || !e.target.closest("#ct-body [data-cid]")) return;
		setTimeout(() => {
			const m = d.getElementById("row-menu"); if (!m || m.hidden) return;
			for (const b of [...m.children]) if (b.tagName === "BUTTON" && /^(Select|Deselect)/.test(b.firstChild.textContent)) b.remove();
			while (m.firstElementChild && m.firstElementChild.classList.contains("sep")) m.firstElementChild.remove();
			const n = zApp.state.games.cardSel.size;
			const sep = d.createElement("div"); sep.className = "sep";
			const b = d.createElement("button"); b.type = "button"; b.setAttribute("role", "menuitem"); b.className = "mk-danger";
			b.append(n > 1 ? "Delete " + n + " games" : "Delete"); const k = d.createElement("small"); k.textContent = "⌘⌫"; b.append(k);
			b.onclick = () => { zApp.popClose(); gamesDelete(); };
			if (m.children.length) m.append(sep);
			m.append(b);
		}, 0);
	});
	const moveMenu = (view) => Object.entries(PLACE).map(([k, n]) => [n, () => mvDo(hlSrcs(view), { k })]);
	// its actions, run from the footer (b: the button clicked, for where the Move to menu opens)
	const pillAct = (act, b) => {
		const view = vkey();
		if (act === "gclear") { (() => { zApp.state.games.cardSel.clear(); zApp.render() })(); hlPill(); return; }
		if (act === "gdel") { gamesDelete(); return; }
		if (act === "clear") { hl[view].clear(); hlDraw(); }
		else if (act === "sel" || act === "desel") hlTick(act === "sel");
		else if (act === "del") hlDelete();
		else if (act === "cmp") { const cks = hlSrcs("card").map(ckOf); cmpApply(cks, true, cks.length + " items"); }
		else if (act === "move") { const r = b.getBoundingClientRect(); cmShow("Move " + hlSrcs(view).length + " items to", [["sep"], ...moveMenu(view)], r.left, r.top - 8 - 4 * 34); }
	};
	w.__mkPillAct = pillAct;
	pill.addEventListener("click", (e) => { const b = e.target.closest("[data-hp]"); if (!b) return; e.stopPropagation(); pillAct(b.dataset.hp, b); });
	// right-click on a highlighted row, with others: a menu for all of them
	$("av-body").addEventListener("contextmenu", (e) => {
		const row = e.target.closest(".av-item, .av-track"); if (!row) return;
		const s = srcOf(row); if (!s) return;
		const view = vkey(), set = hl[view], id = idOf(s);
		if (!set.has(id)) { set.clear(); set.add(id); hlAnchor = id; hlDraw(); return; }
		if (set.size < 2) return;
		e.preventDefault(); e.stopImmediatePropagation();
		const n = hlSrcs(view).length;
		const items = [["Move " + n + (n === 1 ? " item" : " items") + " to", null, moveMenu(view)]];
		items.push(["Edit tags…", () => multiInfo(view), null, null, false, "⌘I"]);
		if (view === "add") items.push(["sep"], ["Select to copy", () => hlTick(true)], ["Deselect, do not copy", () => hlTick(false)]);
		else items.push(["sep"], ["Compress " + n + (n === 1 ? " item" : " items"), () => cmpApply(hlSrcs("card").map(ckOf), true, n + " items")], ["Do not compress", () => cmpApply(hlSrcs("card").map(ckOf), false, n + " items")], ["sep"], ["Delete " + n + (n === 1 ? " item" : " items") + "…", () => hlDelete(), null, null, true]);
		cmShow(set.size + " highlighted", items, e.clientX, e.clientY);
	}, true);
	// Delete… on the card's list: the highlighted ones, when any are
	d.addEventListener("click", (e) => { if (!e.target.closest || !e.target.closest("#ct-del") || !isAvList() || vkey() !== "card" || !hl.card.size) return; e.stopPropagation(); e.preventDefault(); if (hl.card.size === 1) { const x = hlSrcs("card")[0]; const row = [...$("av-body").children].find((r) => { const s2 = srcOf(r); return s2 && idOf(s2) === idOf(x); }); const what = row && whatOf(row); if (what) deleteOnCard(what); } else hlDelete(); }, true);
	setInterval(() => { const b = d.getElementById("ct-del"); if (b && isAvList() && vkey() === "card" && hl.card.size && b.disabled) b.disabled = false; }, 300);

	// the move itself
	const flashId = { v: null };
	const mvApply = (src, tgt, fit, out) => {
		const what = src.type === "item" || src.type === "citem" ? src.name : src.type === "track" ? src.name : src.file;
		const to = where(tgt.k, tgt.sub);
		const view = src.view;
		const oldId = src.type === "item" ? src.key : src.type === "track" ? src.key : src.type === "citem" ? src.k + "\n" + src.name : src.k + "\n" + src.name + "\n" + src.file;
		{
			let id = null;
			if (view === "add") {
				w.__mv = { op: src.type === "item" ? "item" : tgt.item ? "track-item" : "track-kind", key: src.type === "item" ? src.key : src.itemKey, rel: src.rel || null, to: tgt.k, tkey: tgt.item || null, fits: fit.fits };
				id = ((() => {
					const { op, key, rel, to, tkey, fits } = window.__mv, a = zApp.state.av, [from, source, name] = key.split("\n");
					const i = a.items[from].findIndex((it) => it.source === source && it.name === name);
					if (i < 0) return null;
					const src = a.items[from][i];
					const fit = (t, f) => { if (f) { t.wont = f[0]; t.converts = f[1]; } };
					a.shut.delete(to);
					if (op === "item") { a.items[from].splice(i, 1); src.kind = to; src.tracks.forEach((t, j) => fit(t, fits[j])); a.items[to].push(src); if (!a.paths[to].includes(source)) a.paths[to].push(source); zApp.render(); return [to, source, name].join("\n"); }
					const j = src.tracks.findIndex((t) => t.rel === rel);
					if (j < 0) return null;
					const [t] = src.tracks.splice(j, 1); fit(t, fits[0]);
					if (!src.tracks.length) a.items[from].splice(i, 1);
					if (op === "track-kind") { const nm = rel.split("/").pop(); a.items[to].push({ ...src, kind: to, name: nm, dest: "", tracks: [t] }); if (!a.paths[to].includes(source)) a.paths[to].push(source); zApp.render(); return [to, source, nm].join("\n"); }
					const [k2, s2, n2] = tkey.split("\n"), it2 = a.items[k2].find((x) => x.source === s2 && x.name === n2);
					it2.tracks.push(t); a.open.add(tkey); zApp.render(); return tkey + "\n" + rel;
				})());
			} else {
				const list = zApp.state.av.card, i = list.findIndex((y) => y.kind === src.k && y.name === src.name), x = list[i];
				if (!x) return;
				(zApp.state.av.shut.delete((tgt.k)));
				if (src.type === "citem" && x.dir && !tgt.folder) {
					cardMv = [...cardMv, realOp({ op: "move", from_kind: src.k, from: x.name, to_kind: tgt.k, to: x.name })];
					const v = fileCache.get(src.k + "\n" + x.name); if (v) { fileCache.delete(src.k + "\n" + x.name); fileCache.set(tgt.k + "\n" + x.name, v); }
					x.kind = tgt.k; id = tgt.k + "\n" + x.name;
				} else {
					let f, ext, b;
					if (src.type === "cfile") { const fl = filesOf(src.k, src.name, x), fi = fl.findIndex((e) => e[0] === src.file); [f, ext, b] = fl[fi]; fl.splice(fi, 1); x.files--; x.bytes -= b; if (!x.files) list.splice(list.indexOf(x), 1); }
					else { f = x.name; ext = f.split(".").pop().toUpperCase(); b = x.bytes; list.splice(i, 1); }
					cardMv = [...cardMv, realOp({ op: "move", from_kind: src.k, from: src.type === "cfile" ? src.name + "/" + src.file : x.name, to_kind: tgt.k, to: tgt.folder ? tgt.folder + "/" + f : f })];
					if (tgt.folder) { const y = list.find((z) => z.kind === tgt.k && z.name === tgt.folder); filesOf(tgt.k, tgt.folder, y).push([f, ext, b]); y.files++; y.bytes += b; cardOpen.add(tgt.k + "\n" + tgt.folder); id = tgt.k + "\n" + tgt.folder + "\n" + f; }
					else { list.push({ kind: tgt.k, name: f, dir: false, files: 1, bytes: b }); id = tgt.k + "\n" + f; }
				}
				redrawCard();
			}
			if (!id) return;
			// where it came from: kept from its first move; back where it started, no mark
			const m = mvMarks[view], was = m[oldId]; delete m[oldId];
			const from = was ? was.from : src.from;
			if (from !== to) m[id] = { from, to, what, conv: (was && was.conv) || fit.conv > 0 };
			out.push({ view, id });
		}
	};
	// one or several, as one step to undo: every one must fit, or none moves; those already there stay
	const mvDo = (srcs, tgt) => {
		srcs = (Array.isArray(srcs) ? srcs : [srcs]).filter((x) => !sameSpot(x, tgt));
		if (!srcs.length) return;
		const fits = [];
		for (const x of srcs) { const f = fitAll(x, tgt); if (f.no) { toast(srcs.length > 1 ? f.no.replace(/^(?!“)/, "“" + (x.file || x.name) + "”: ") : f.no); return; } fits.push(f); }
		const view = srcs[0].view, to = where(tgt.k, tgt.sub), one = srcs.length === 1;
		const what = one ? (srcs[0].file || srcs[0].name) : srcs.length + " items";
		const conv = fits.reduce((m, f) => m + f.conv, 0);
		const out = [];
		record(view, "move " + (one ? "“" + what + "”" : what) + " to " + to, () => { srcs.forEach((x, n) => mvApply(x, tgt, fits[n], out)); });
		// moved, they stay highlighted, as in the Finder
		hl[view] = new Set(out.map((o) => o.id)); hlDraw();
		flashId.v = out.length ? out[out.length - 1] : null;
		// back where it started: nothing left to do on the card
		const staged = out.some((o) => mvMarks[view][o.id]);
		mvToast(view === "card" && !staged ? (one ? "“" + what + "”" : what) + " back in " + to + " · nothing to change on the card"
			: (view === "card" ? "Will move " : "Moved ") + (one ? "“" + what + "”" : what) + " to " + to + (conv ? " · " + conv + " converted to MP3" : ""), view, "undo");
	};

	// the toast after a move, with Undo (or Redo after an undo)
	const mvToast = (text, view, act) => {
		tst.innerHTML = "";
		tst.append(...chipped(text), " ");
		const b = d.createElement("button"); b.type = "button"; b.className = "mk-tact"; b.textContent = act === "undo" ? "Undo" : "Redo";
		b.onclick = () => { tst.hidden = true; act === "undo" ? undo(view) : redo(view); };
		tst.append(b); tst.hidden = false; clearTimeout(tstT); tstT = setTimeout(() => { tst.hidden = true; }, 6000);
	};

	// ---- Loose files (an added file, an added folder's loose files, a file moved to a type alone): each its own row,
	// at an album's level, its ▶ where an album's chevron is; albums and folders first, loose files below, each by name
	const byName = (x, y) => x.localeCompare(y, undefined, { numeric: true, sensitivity: "base" });
	const looseSort = () => {
		if (zApp.state.step !== "games") return;
		((() => { const a = zApp.state.av; let changed = false;
			for (const k of zApp.AV_KINDS) {
				const list = a.items[k], out = [];
				for (const it of list) { if (!it.dest && it.tracks.length > 1) { changed = true; for (const t of it.tracks) out.push({ ...it, name: t.rel.split("/").pop(), dest: "", tracks: [t] }); } else out.push(it); }
				const sorted = out.slice().sort((x, y) => (!x.dest - !y.dest) || x.name.localeCompare(y.name, undefined, { numeric: true, sensitivity: "base" }));
				if (sorted.length !== list.length || sorted.some((x, i) => x !== list[i])) { a.items[k] = sorted; changed = true; }
			}
			if (changed) { zApp.$("av-body").dataset.key = ""; zApp.render(); } })());
		const card = zApp.state.av.card;
		if (card) {
			const sorted = card.slice().sort((x, y) => (x.kind === y.kind ? 0 : ["music", "menu", "books", "videos"].indexOf(x.kind) - ["music", "menu", "books", "videos"].indexOf(y.kind)) || (!x.dir - !y.dir) || byName(x.name, y.name));
			if (sorted.some((x, i) => x !== card[i])) { card.splice(0, card.length, ...sorted); redrawCard(); }
		}
	};
	setInterval(looseSort, 400);
	// a loose file's ▶: a song's preview, or the video player
	const playBtn = (k, id, path, ext, name) => {
		const b = d.createElement("button"); b.type = "button"; b.className = "av-play mk-lplay";
		if (k === "videos") { b.dataset.mkVideo = name; b.dataset.path = path; b.title = "Play"; b.textContent = "▶"; return b; }
		const on = (zApp.state.av.play && zApp.state.av.play.id) === id;
		b.dataset.avPlay = id; b.dataset.path = path; b.dataset.ext = ext;
		b.classList.toggle("on", on); b.title = on ? "Stop" : "Play a preview"; b.textContent = on ? "■" : "▶";
		return b;
	};
	const looseRows = () => {
		const body = d.getElementById("av-body"); if (!body || !isAvList() || zApp.state.games.view === "card") return;
		const loose = ((() => { const o = {}; for (const k of zApp.AV_KINDS) for (const it of zApp.avItems(k)) if (!it.dest && it.tracks.length === 1) { const t = it.tracks[0]; o[zApp.avItemKey(k, it)] = [k, zApp.avTrackKey(k, it, t), t.path, t.ext, it.name, t.unread]; } return o; })());
		for (const r of body.querySelectorAll(":scope > .av-item[data-av-item]")) {
			const l = loose[r.dataset.avItem];
			r.classList.toggle("mk-loose", !!l);
			if (!l) continue;
			const nm = r.querySelector(".gt-name"); if (!nm) continue;
			const cnt = nm.querySelector(".gt-count"); if (cnt) cnt.remove();
			// (an old card's video, not read yet: a gap where its ▶ would be)
			if (!nm.querySelector(".mk-lplay")) nm.querySelector(".gt-title").before(l[5] ? Object.assign(d.createElement("span"), { className: "av-play-gap mk-lplay" }) : playBtn(l[0], l[1], l[2], l[3], l[4]));
		}
	};
	setInterval(looseRows, 300);
	w.__mkLoose = looseRows;

	// the list's rows: draggable, and a moved one says where from
	const isAvList = () => !["bios", "media"].includes(w.__mkTab) && zApp.state.av.kind === "audio" && !d.getElementById("av-table").hidden && zApp.state.step === "games";
	const mvDecorate = () => {
		const body = d.getElementById("av-body"); if (!body || !isAvList()) return;
		// every type stays in the list, empty or not, in its place: a place to drop on, and nothing jumps when its last thing leaves
		{
			const q = (zApp.state.games.search || "").trim();
			const order = ["music", "menu", "books", "videos"];
			for (const e of body.querySelectorAll(":scope > .mk-empty")) if (q || body.querySelector(`:scope > [data-av-part="${e.dataset.avPart}"]:not(.mk-empty)`)) e.remove();
			{ const es = [...body.querySelectorAll(":scope > .mk-empty")]; const last = [...body.children].filter((r) => !r.classList.contains("mk-empty") && !r.classList.contains("mk-ghost")).pop(); if (es.length && last && es.some((e) => e.compareDocumentPosition(last) & 4)) for (const e of es) body.append(e); }
			if (!q && !body.querySelector(":scope > .gt-empty")) for (const k of order) {
				if (body.querySelector(`:scope > [data-av-part="${k}"]`)) continue;
				const g = d.createElement("div"); g.className = "gt-row gt-group mk-empty"; g.dataset.avPart = k;
				g.innerHTML = `<span class="gt-name"><span class="gt-title">${PLACE[k]}</span><span class="gt-count">Empty · drag albums or files here</span></span>`;
				// (at the bottom, after the types that have something)
				body.append(g);
			}
		}
		const view = zApp.state.games.view, m = mvMarks[view === "card" ? "card" : "add"];
		for (const r of body.children) {
			if (r.dataset.avPart) continue;
			const s = srcOf(r); if (!s) continue;
			if (!r.draggable) r.draggable = true;
			const id = s.type === "item" || s.type === "track" ? s.key : s.type === "citem" ? s.k + "\n" + s.name : s.k + "\n" + s.name + "\n" + s.file;
			{
				const tv = tags[view === "card" ? "card" : "add"], pre = view === "card" ? "card\n" + id : id;
				const has = Object.keys(tv).some((x) => x === pre || x.startsWith(pre + "\n"));
				let dot = r.querySelector(".mk-rowdot");
				if (has && !dot) { dot = d.createElement("span"); dot.className = "mk-rowdot"; dot.textContent = "●"; dot.title = view === "card" ? "Tags edited. Saved after Review." : "Tags edited. Your original file is not changed."; r.querySelector(".gt-title").after(dot); }
				else if (!has && dot) dot.remove();
			}
			const mk = m[id]; let tag = r.querySelector(".mk-moved");
			if (!mk) { if (tag) tag.remove(); continue; }
			const text = "↷ " + mk.from.split(" › ")[0];
			if (!tag) { tag = d.createElement("span"); tag.className = "mk-moved"; const ti = r.querySelector(".gt-title"); ti.after(tag); }
			if (tag.textContent !== text) tag.textContent = text;
			tag.title = view === "card" ? "Moves here from " + mk.from + " when the card is written, after Review" + (mk.conv ? ", converted to MP3" : "") + "." : "Goes to " + mk.to + " on the card. Nothing moves on this computer.";
		}
		if (flashId.v && flashId.v.view === (view === "card" ? "card" : "add")) {
			const id = flashId.v.id;
			const row = [...body.children].find((r) => { const s = srcOf(r); if (!s) return false; const i2 = s.type === "item" || s.type === "track" ? s.key : s.type === "citem" ? s.k + "\n" + s.name : s.k + "\n" + s.name + "\n" + s.file; return i2 === id; });
			if (row) { flashId.v = null; row.classList.add("mk-flash"); row.scrollIntoView({ block: "nearest" }); setTimeout(() => row.classList.remove("mk-flash"), 1400); }
		}
	};
	w.__mkMv = mvDecorate;
	setInterval(mvDecorate, 300);

	// dragging, as the Finder does: the place it would go is what lights up (a type, or the album a song would join),
	// never the row under the pointer; a closed type or album held over springs open; near the top or bottom the list scrolls
	const dtip = d.createElement("div"); dtip.className = "mk-dtip"; dtip.hidden = true; d.body.append(dtip);
	let drag = null, over = null;
	const clearOver = () => { if (over) over.classList.remove("mk-dropok", "mk-dropno"); over = null; };
	const ghosts = () => {
		const body = $("av-body");
		for (const k of ["music", "menu", "books", "videos"]) if (!body.querySelector(`:scope > [data-av-part="${k}"]`)) {
			const g = d.createElement("div"); g.className = "gt-row gt-group mk-ghost"; g.dataset.avPart = k;
			g.innerHTML = `<span class="gt-name"><span class="gt-title">${PLACE[k]}</span><span class="gt-count">Empty · drop here</span></span>`;
			body.append(g);
		}
	};
	// the row that stands for a place
	const placeRow = (tgt) => {
		const body = $("av-body");
		if (tgt.item) return body.querySelector(`:scope > [data-av-item="${w.CSS.escape(tgt.item)}"]`);
		if (tgt.folder) { const t = body.querySelector(`[data-av-ctick="${w.CSS.escape(tgt.k + "\n" + tgt.folder)}"]`); return t && t.closest(".gt-row"); }
		return body.querySelector(`:scope > [data-av-part="${tgt.k}"]`);
	};
	// a closed place under the pointer that the dragged thing could go into: opened after a moment, as the Finder's spring-loaded folders
	const closedPlace = (row) => {
		if (!row) return null;
		if (row.dataset.avPart) return (zApp.state.av.shut.has((row.dataset.avPart))) ? row : null;
		const folderish = drag.src.type === "item" || (drag.src.type === "citem" && drag.src.dir);
		if (folderish) return null;
		if (row.dataset.avItem) return (zApp.state.av.open.has((row.dataset.avItem))) ? null : row;
		const t = row.querySelector("[data-av-ctick]"); if (!t || row.classList.contains("mk-file")) return null;
		const x = (zApp.state.av.card || []).find((y) => y.kind + "\n" + y.name === t.dataset.avCtick);
		return x && x.dir && !cardOpen.has(t.dataset.avCtick) ? row : null;
	};
	let spring = null;
	const springAt = (row) => {
		const c = closedPlace(row);
		if (spring && spring.row === c) return;
		if (spring) { clearTimeout(spring.t); spring.row && spring.row.classList.remove("mk-spring"); }
		spring = c ? { row: c, t: setTimeout(() => { if (!drag || !c.isConnected) return; c.classList.remove("mk-spring"); (c.querySelector(".gt-discs") || c.querySelector(".gt-name")).click(); spring = null; setTimeout(ghosts, 60); }, 700) } : null;
		if (c) c.classList.add("mk-spring");
	};
	// scrolling while dragging near an edge, faster the closer (or past it)
	let lastY = 0, scrollRaf = 0;
	const scrollLoop = () => {
		if (!drag) { scrollRaf = 0; return; }
		const body = $("av-body"), r = body.getBoundingClientRect(), zone = 56;
		let v = 0;
		if (lastY < r.top + zone) v = -Math.min(24, Math.ceil((r.top + zone - lastY) / 3));
		else if (lastY > r.bottom - zone) v = Math.min(24, Math.ceil((lastY - (r.bottom - zone)) / 3));
		if (v) body.scrollTop += v;
		scrollRaf = w.requestAnimationFrame(scrollLoop);
	};
	d.addEventListener("dragover", (e) => { if (drag) lastY = e.clientY; });
	$("av-body").addEventListener("dragstart", (e) => {
		const row = e.target.closest && e.target.closest(".gt-row");
		const s = srcOf(row);
		if (!s) { e.preventDefault(); return; }
		const view = vkey(), many = hl[view].has(idOf(s)) && hl[view].size > 1;
		if (!hl[view].has(idOf(s))) { hl[view].clear(); hl[view].add(idOf(s)); hlAnchor = idOf(s); hlDraw(); }
		const srcs = many ? hlSrcs(view) : [s];
		// (an album can't go in an album: with one among them, a drop goes to the type)
		const lead = srcs.find((x) => x.type === "item" || (x.type === "citem" && x.dir)) || s;
		drag = { src: lead, srcs, row, cache: new Map() };
		if (many) { const g = d.createElement("div"); g.className = "mk-dragimg"; g.textContent = srcs.length + " items"; d.body.append(g); e.dataTransfer.setDragImage(g, -10, -10); setTimeout(() => g.remove(), 0); }
		row.classList.add("mk-dragging");
		// (a row the list draws again is gone from the page: its end still reaches here)
		row.addEventListener("dragend", end, { once: true });
		e.dataTransfer.effectAllowed = "move";
		e.dataTransfer.setData("text/plain", s.name || s.file || "");
		lastY = e.clientY;
		ghosts();
		if (!scrollRaf) scrollRaf = w.requestAnimationFrame(scrollLoop);
	});
	$("av-body").addEventListener("dragover", (e) => {
		if (!drag) return;
		const row = e.target.closest(".gt-row");
		springAt(row);
		const tgt = tgtOf(row, drag.src);
		let res = null;
		if (tgt) {
			const ck = JSON.stringify(tgt);
			if (!drag.cache.has(ck)) {
				const go = drag.srcs.filter((x) => !sameSpot(x, tgt));
				let r = go.length ? { conv: 0 } : { here: 1 };
				for (const x of go) { const f = fitAll(x, tgt); if (f.no) { r = { no: drag.srcs.length > 1 && !/^“/.test(f.no) ? "“" + (x.file || x.name) + "”: " + f.no : f.no }; break; } r.conv += f.conv; }
				r.n = go.length;
				drag.cache.set(ck, r);
			}
			res = drag.cache.get(ck);
		}
		const place = tgt && !res.here ? placeRow(tgt) : null;
		if (over !== place) { clearOver(); over = place; }
		dtip.hidden = !place;
		if (!place) { e.dataTransfer.dropEffect = "none"; return; }
		const to = where(tgt.k, tgt.sub);
		if (res.no) { place.classList.add("mk-dropno"); dtip.className = "mk-dtip no"; dtip.textContent = res.no; e.dataTransfer.dropEffect = "none"; }
		else { e.preventDefault(); e.dataTransfer.dropEffect = "move"; place.classList.add("mk-dropok"); dtip.className = "mk-dtip ok"; dtip.textContent = "Move " + (drag.srcs.length > 1 ? res.n + (res.n === 1 ? " item" : " items") + " " : "") + "to " + to + (res.conv ? " · ⇄ " + res.conv + " converted to MP3" : ""); }
		dtip.style.left = (e.clientX + 14) + "px"; dtip.style.top = (e.clientY + 16) + "px";
	});
	$("av-body").addEventListener("drop", (e) => {
		if (!drag) return;
		e.preventDefault();
		const tgt = tgtOf(e.target.closest(".gt-row"), drag.src), srcs = drag.srcs;
		end();
		if (tgt) mvDo(srcs, tgt);
	});
	const end = () => {
		if (!drag) return;
		if (drag.row) drag.row.classList.remove("mk-dragging");
		drag = null; clearOver(); dtip.hidden = true;
		if (spring) { clearTimeout(spring.t); spring.row && spring.row.classList.remove("mk-spring"); spring = null; }
		for (const g of d.querySelectorAll("#av-body .mk-ghost")) g.remove();
	};
	$("av-body").addEventListener("dragend", end);
	$("av-body").addEventListener("dragleave", (e) => { if (!e.relatedTarget || !$("av-body").contains(e.relatedTarget)) { clearOver(); dtip.hidden = true; springAt(null); } });

	// Undo, Redo and Reset in the toolbar: on Audio and Video once something's been moved there
	const bar = d.createElement("span");
	bar.id = "mk-mvbar";
	bar.innerHTML = `<button type="button" class="src-btn mk-mvb" data-mv="undo" aria-label="Undo"><svg viewBox="0 0 16 16" width="15" height="15" aria-hidden="true"><path d="M5.5 3.5 2.5 6.5l3 3M2.8 6.5H10a3.5 3.5 0 0 1 0 7H7" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"/></svg></button><button type="button" class="src-btn mk-mvb" data-mv="redo" aria-label="Redo"><svg viewBox="0 0 16 16" width="15" height="15" aria-hidden="true"><path d="M10.5 3.5l3 3-3 3M13.2 6.5H6a3.5 3.5 0 0 0 0 7h3" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"/></svg></button><button type="button" class="src-btn mk-mvb mk-mvreset" data-mv="reset" aria-label="Reset all changes"><svg viewBox="0 0 16 16" width="15" height="15" aria-hidden="true"><path d="M2.8 8a5.2 5.2 0 1 0 1.6-3.8M2.6 2.2v3h3" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"/></svg></button>`;
	bar.addEventListener("click", (e) => { const b = e.target.closest("[data-mv]"); if (!b || b.disabled) return; const view = zApp.state.games.view === "card" ? "card" : "add"; ({ undo, redo, reset })[b.dataset.mv](view); });
	// where Undo works: Audio and Video's lists, and the SD card's Games list (its renames and deletes)
	const undoHere = () => isAvList() || (zApp.state.step === "games" && zApp.state.games.view === "card" && (w.__mkTab || "games") === "games" && !isEasy());
	const mvBar = () => {
		if (w.__mkNoteSync) w.__mkNoteSync();
		const tools = d.getElementById("gt-tools"); if (!tools) return;
		if (!bar.isConnected) tools.append(bar);
		const av = undoHere();
		// folds open and shut (the search box beside it eases to fit)
		bar.classList.toggle("mk-baroff", !av); bar.inert = !av;
		if (!av) return;
		const view = zApp.state.games.view === "card" ? "card" : "add", h = hist[view];
		bar.style.visibility = "visible";
		const [u, r, z] = bar.children;
		u.disabled = !h.u.length; r.disabled = !h.r.length;
		u.dataset.tip = u.title = h.u.length ? "Undo: " + past(h.u[h.u.length - 1].label) + " (⌘Z)" : "Nothing to undo";
		r.dataset.tip = r.title = h.r.length ? "Redo: " + past(h.r[h.r.length - 1].label) + " (⇧⌘Z)" : "Nothing to redo";
		const moved = !!h.base && (Object.keys(mvMarks[view]).length > 0 || Object.keys(tags[view]).length > 0
			|| (view === "card" && (cardOps.length > 0 || zApp.cardStage.length > 0)));
		z.disabled = !moved;
		z.dataset.tip = z.title = view === "card" ? "Reset all changes to the SD card" : "Reset all changes";
	};
	setInterval(mvBar, 400); w.__mkMvBar = mvBar;
	d.addEventListener("keydown", (e) => {
		if (!(e.metaKey || e.ctrlKey) || e.key.toLowerCase() !== "z" || (e.target.closest && e.target.closest("input, textarea, [contenteditable]")) || !undoHere()) return;
		e.preventDefault();
		const view = zApp.state.games.view === "card" ? "card" : "add";
		e.shiftKey ? redo(view) : undo(view);
	});

	// Review: the card's staged moves, a row of the summary; done first, before anything is copied
	// a box: that one, or every highlighted row when it's one of them
	d.addEventListener("change", (e) => {
		const box = e.target.closest && e.target.closest(".mk-cmpbox:not(.mk-cmphead) input"); if (!box) return;
		e.stopPropagation();
		const ck = box.dataset.ck, on = box.checked, hs = hlSrcs("card").map(ckOf);
		const cks = hs.length > 1 && hs.includes(ck) ? hs : [ck];
		cmpApply(cks, on, cks.length === 1 ? "“" + ck.split("\n").pop() + "”" : cks.length + " items");
	}, true);
	d.addEventListener("click", (e) => { if (e.target.closest && e.target.closest(".mk-cmpbox")) e.stopPropagation(); }, true);
	// the column heading's box: every item on the card
	const cmpAllKeys = () => (zApp.state.av.card || []).map((x) => x.kind + "\n" + x.name);
	setInterval(() => {
		if (zApp.state.games.view !== "card") { const o = d.querySelector(".mk-cmphead"); if (o) o.remove(); return; }
		const head = d.querySelector("#av-table .gt-head"); if (!head) return;
		const col = [...head.children].find((c) => /^Compressed/.test(c.textContent.trim())); if (!col) return;
		let b = col.querySelector(".mk-cmphead");
		if (!b) { b = d.createElement("label"); b.className = "mk-cmpbox mk-cmphead"; b.dataset.tip = "Compress all"; b.innerHTML = '<input type="checkbox" aria-label="Compress everything">'; col.prepend(b);
			b.querySelector("input").addEventListener("change", (e) => { e.stopPropagation(); cmpApply(cmpAllKeys(), e.target.checked, "everything"); }); }
		const ks = cmpAllKeys(), sts = ks.map(cmpState), inp = b.querySelector("input");
		inp.checked = ks.length > 0 && sts.every((x) => x === "all"); inp.indeterminate = !inp.checked && sts.some(Boolean);
	}, 300);
	const cmpEntries = () => {
		const list = zApp.state.av.card, out = [];
		for (const ck of Object.keys(cmpCard)) {
			const p = ck.split("\n"), it = list.find((y) => y.kind === p[0] && y.name === p[1]); if (!it) continue;
			const b = p.length === 3 ? (filesOf(p[0], p[1], it).find((f) => f[0] === p[2]) || [0, 0, 0])[2] : it.bytes;
			out.push({ label: p[2] || p[1], b, a: cmpAfter(p[0], b), only: onlyCopy(p[0], p[1]) });
		}
		return out;
	};
	// Review's own rows, at the summary's end in this order: each row put in place once, and
	// nothing moved when they already are (several watchers each pushing its row last moved
	// one another's rows without end and hung the page)
	const RV_ORDER = ["mk-rv-cmp", "mk-rv-moves", "mk-rv-tags", "mk-rv-card", "mk-rv-fix"];
	const rvWant = new Map();
	const rvPlace = (sum, row) => {
		if (row) rvWant.set(row.id, row);
		const want = RV_ORDER.map((id) => rvWant.get(id)).filter(Boolean);
		const tail = [...sum.children].slice(-want.length);
		if (want.length && !want.every((r, i) => tail[i] === r)) sum.append(...want);
	};
	const rvDrop = (id) => { const r = rvWant.get(id) || d.getElementById(id); if (r) r.remove(); rvWant.delete(id); };
	const rvCmp = () => {
		const sum = d.getElementById("summary"); if (!sum) return;
		const xs = cmpEntries(), only = xs.filter((x) => x.only).length;
		let row = d.getElementById("mk-rv-cmp");
		if (!xs.length) { rvDrop("mk-rv-cmp"); return; }
		if (!row) { row = d.createElement("div"); row.id = "mk-rv-cmp"; row.className = "row wide"; }
		const b = xs.reduce((m, x) => m + x.b, 0), a = xs.reduce((m, x) => m + x.a, 0);
		const html = `<span class="key">Compress</span><span class="text"><b>${xs.length === 1 ? "1 item" : xs.length + " items"} · saves ${size(b - a)}</b><span class="mk-rvsub">Each file is compressed, checked, then replaced.</span>${only ? `<span class="mk-cmpwarn">⚠ ${only === 1 ? "1 item is not" : only + " items are not"} backed up. Compressing cannot be undone.</span>` : ""}<span class="mk-rvlist">${xs.map((x) => `<span>“${esc(x.label)}”: ${size(x.b)} → ${size(x.a)}</span>`).join("")}</span></span><button class="link" type="button" data-mk-rvback>Change</button>`;
		if (row.innerHTML !== html) row.innerHTML = html;
		rvPlace(sum, row);
	};
	setInterval(rvCmp, 400);
	// Easy: the artwork downloads during the install, first, before the files are copied; Review says how much
	w.__mkDlInstall = true;
	const rvArt = () => {
		const tb = d.getElementById("sum-table"); if (!tb) return;
		const go = d.getElementById("mk-mgo");
		// Easy always; Advanced when "Download missing artwork during install" is selected
		const n = isEasy() || w.__mkDlInstall ? +(((go && go.textContent) || "").match(/\((\d+)\)/) || [0, 0])[1] + pst.ask.length + art.ask.size : 0;
		let row = d.getElementById("mk-rv-art");
		if (!n) { if (row) row.remove(); return; }
		if (!row) { row = d.createElement("div"); row.id = "mk-rv-art"; row.className = "sum-row"; }
		const html = `<span class="sum-k"><img class="px sum-px" src="px/boxart.png" width="20" height="20" alt="">Artwork</span><span class="sum-v" data-tip="Box art, album art and posters. Where there are several matches, the first is used.">Downloaded during install</span><span class="sum-s">${n === 1 ? "1 item" : n + " items"}</span>`;
		if (row.innerHTML !== html) row.innerHTML = html;
		if (row.parentElement !== tb || tb.lastElementChild !== row) tb.append(row);
	};
	setInterval(rvArt, 400);
	const rvMoves = () => {
		const sum = d.getElementById("summary"); if (!sum) return;
		const ms = Object.values(mvMarks.card);
		let row = d.getElementById("mk-rv-moves");
		if (!ms.length) { rvDrop("mk-rv-moves"); return; }
		if (!row) { row = d.createElement("div"); row.id = "mk-rv-moves"; row.className = "row wide"; }
		const conv = ms.filter((x) => x.conv).length;
		const head = (ms.length === 1 ? "1 move" : ms.length + " moves") + " on the SD card" + (conv ? " · " + conv + " converted to MP3" : "");
		const html = `<span class="key">Moves</span><span class="text"><b>${head}</b><span class="mk-rvsub">Done first. Nothing is copied.${conv ? " Converting takes longer." : ""}</span><span class="mk-rvlist">${ms.map((x) => `<span>“${esc(x.what)}”: ${esc(x.from)} → ${esc(x.to)}</span>`).join("")}</span></span><button class="link" type="button" data-mk-rvback>Change</button>`;
		if (row.innerHTML !== html) row.innerHTML = html;
		rvPlace(sum, row);
	};
	const rvTags = () => {
		const sum = d.getElementById("summary"); if (!sum) return;
		const nc = Object.keys(tags.card).length, na = Object.keys(tags.add).length;
		let row = d.getElementById("mk-rv-tags");
		if (!nc && !na) { rvDrop("mk-rv-tags"); return; }
		if (!row) { row = d.createElement("div"); row.id = "mk-rv-tags"; row.className = "row wide"; }
		const parts = [nc && (nc === 1 ? "1 file" : nc + " files") + " on the SD card", na && (na === 1 ? "1 file" : na + " files") + " being copied"].filter(Boolean);
		const html = `<span class="key">Tags</span><span class="text"><b>${parts.join(" · ")}</b><span class="mk-rvsub">Only the tags change.${na ? " Your original files are not changed." : ""}</span></span><button class="link" type="button" data-mk-rvback>Change</button>`;
		if (row.innerHTML !== html) row.innerHTML = html;
		rvPlace(sum, row);
	};
	setInterval(rvTags, 500);
	new w.MutationObserver(rvTags).observe(d.getElementById("summary"), { childList: true });
	new w.MutationObserver(rvMoves).observe(d.getElementById("summary"), { childList: true });
	setInterval(rvMoves, 500);
	// renames, deletes and new folders on the SD card, one line each
	const rvCard = () => {
		const sum = d.getElementById("summary"); if (!sum) return;
		let row = d.getElementById("mk-rv-card");
		const more = zApp.cardStage.map((x) => x.line).concat(zApp.soundLine() || []);
		if (!cardOps.length && !more.length) { rvDrop("mk-rv-card"); return; }
		if (!row) { row = d.createElement("div"); row.id = "mk-rv-card"; row.className = "row wide"; }
		const mo = (w) => more.filter((l) => l.startsWith(w)).length, other = more.length - mo("Delete") - mo("Rename");
		const n = (op) => cardOps.filter((x) => x.op === op).length, dl = n("delete") + mo("Delete"), rn = n("rename") + mo("Rename"), nf = n("folder");
		const freed = cardOps.reduce((m, x) => m + (x.b || 0), 0) + (zApp.cardStage.reduce((n, x) => n + (x.bytes || 0), 0));
		const head = [dl && (dl === 1 ? "1 delete" : dl + " deletes") + (freed ? " · frees " + size(freed) : ""), rn && (rn === 1 ? "1 rename" : rn + " renames"), nf && (nf === 1 ? "1 new folder" : nf + " new folders"),
			other && (other === 1 ? "1 other change" : other + " other changes")].filter(Boolean).join(" · ");
		const line = (x) => x.op === "delete" ? `Delete “${esc(x.from)}” · ${size(x.b)}` : x.op === "rename" ? `Rename “${esc(x.from)}” → “${esc(x.to)}”` : `New folder “${esc(x.to)}” in ${esc(x.in)}`;
		const html = `<span class="key">SD card</span><span class="text"><b>${head}</b><span class="mk-rvsub">Done first, before copying.</span><span class="mk-rvlist">${cardOps.map((x) => `<span>${line(x)}</span>`).join("")}${more.map((l) => `<span>${esc(l)}</span>`).join("")}</span></span><button class="link" type="button" data-mk-rvback>Change</button>`;
		if (row.innerHTML !== html) row.innerHTML = html;
		rvPlace(sum, row);
	};
	setInterval(rvCard, 500);
	new w.MutationObserver(rvCard).observe(d.getElementById("summary"), { childList: true });
	// the Problem fixer's fixes, one line each; Change opens the Problem fixer again
	const rvFixes = () => {
		const sum = d.getElementById("summary"); if (!sum) return;
		// the row for what's done with compressed copies made while copying
		for (const k of sum.querySelectorAll(".key")) if (k.textContent === "Compressed files") k.textContent = "Compressed copies";
		const xs = w.__mkFixRes || [], nc = xs.filter((x) => x.card).length;
		let row = d.getElementById("mk-rv-fix");
		if (!xs.length) { rvDrop("mk-rv-fix"); return; }
		if (!row) { row = d.createElement("div"); row.id = "mk-rv-fix"; row.className = "row wide"; }
		const head = (xs.length === 1 ? "1 fix" : xs.length + " fixes") + (nc ? " · " + nc + " on the SD card" : "");
		const sub = nc === xs.length ? "Done first, before copying." : nc ? "SD card fixes are done first. Your original files are not changed." : "Done to the copies. Your original files are not changed.";
		const html = `<span class="key">Fixes</span><span class="text"><b>${head}</b><span class="mk-rvsub">${sub}</span><span class="mk-rvlist">${xs.map((x) => `<span>${esc(x.what)}: ${esc(x.text)}</span>`).join("")}</span></span><button class="link" type="button" data-mk-rvfix>Change</button>`;
		if (row.innerHTML !== html) row.innerHTML = html;
		rvPlace(sum, row);
	};
	setInterval(rvFixes, 500);
	new w.MutationObserver(rvFixes).observe(d.getElementById("summary"), { childList: true });
	d.addEventListener("click", (e) => { if (!e.target.closest || !e.target.closest("[data-mk-rvfix]")) return; zApp.go("games"); setTimeout(() => w.__mkFixer(), 400); });
	// its Change goes back to Add Files, on the card's Audio and Video list
	d.addEventListener("click", (e) => { if (!e.target.closest || !e.target.closest("[data-mk-rvback]")) return; (() => { zApp.state.games.view = "card"; zApp.state.av.kind = "audio"; zApp.go("games") })(); });

	// Right-click on a row: what can be done with it, here
	const cm = d.createElement("div");
	cm.className = "mk-cm"; cm.hidden = true;
	d.body.append(cm);
	const cmClose = () => { for (const r of d.querySelectorAll(".mk-cmrow")) r.classList.remove("mk-cmrow"); cm.hidden = true; cm.innerHTML = ""; cm.dataset.for = ""; for (const b of d.querySelectorAll(".mk-dots.on")) b.classList.remove("on"); };
	d.addEventListener("mousedown", (e) => { if (!cm.hidden && !e.target.closest(".mk-cm, .mk-dots")) cmClose(); }, true);
	d.addEventListener("keydown", (e) => { if (e.key === "Escape") cmClose(); });
	d.addEventListener("scroll", cmClose, true);
	const PLACE = { music: "Music", menu: "Menu Music", books: "Audiobooks", videos: "Videos" };
	// a part's folder on the card, where the card is mounted
	const cardBase = (k) => ((zApp.selected() || {}).volume || "") + "/" + PLACE[k] + "/";
	const finder = "Show in Finder";
	$("av-body").addEventListener("contextmenu", (e) => {
		const part = e.target.closest(".gt-group[data-av-part]");
		if (part && zApp.state.games.view === "card") {
			e.preventDefault();
			const k = part.dataset.avPart;
			cmShow(PLACE[k], [["New folder in " + PLACE[k] + "…", () => newFolderOnCard(k)]], e.clientX, e.clientY);
			return;
		}
		const row = e.target.closest(".av-item, .av-track");
		if (!row) return;
		e.preventDefault();
		openMenu(row, e.clientX, e.clientY);
	});
	// ⋯ at each row's end: the same menu, under it; clicked again, closed
	$("av-body").addEventListener("click", (e) => {
		const b = e.target.closest(".mk-dots");
		if (!b) return;
		e.stopPropagation();
		const was = !cm.hidden && cm.dataset.for === b.dataset.for;
		cmClose();
		if (was) return;
		const r = b.getBoundingClientRect();
		openMenu(b.closest(".gt-row"), r.right, r.bottom + 4, true);
		cm.dataset.for = b.dataset.for;
		b.classList.add("on");
	}, true);
	const openMenu = (row, x, y, alignRight) => {
		for (const r of d.querySelectorAll(".mk-cmrow")) r.classList.remove("mk-cmrow");
		// a right-click rings the row it's for, as Finder does; ⋯ is in the row already, lit while its menu is open, and
		// the ring there read as the row being selected
		if (!alignRight) row.classList.add("mk-cmrow");
		cm.dataset.for = "";
		const onCard = zApp.state.games.view === "card";
		const track = row.classList.contains("av-track");
		const tick = row.querySelector('input[type="checkbox"]');
		const play = row.querySelector("[data-av-play], [data-mk-video]");
		const items = [];
		const head = row.querySelector(".gt-title") ? row.querySelector(".gt-title").textContent : "";
		const isMac = true;
		const what = whatOf(row);
		// (a loose file, a video beside the folders, is a file: no folder to open)
		const isFile = track || !!what && (onCard ? !what.folder : what.all.length === 1 && what.all[0].name === what.name);
		if (what && !isFile && (what.k === "music" || what.k === "books")) items.push([what.k === "books" ? "Play book" : "Play album", () => openInfo(row, true)]);
		else if (play) items.push([play.classList.contains("on") ? "Stop" : (play.dataset.mkVideo || onCard ? "Play" : "Play a preview"), () => play.click()]);
		if (what) items.push(["Info…", () => openInfo(row)]);
		if (!isFile && what) {
			const open = !!row.querySelector(".gt-discs.open");
			items.push([open ? "Close folder" : "Open folder", () => row.querySelector(".gt-name").click()]);
		}
		if (tick && !tick.disabled) items.push([tick.checked ? (onCard ? "Deselect" : "Deselect, do not copy") : (onCard ? "Select" : "Select to copy"), () => tick.click()]);
		const others = (from) => Object.entries(PLACE).filter(([k]) => k !== from);
		if (!onCard && what) {
			const moveKey = what.itemKey, rel = what.rel || null;
			items.push(["sep"], ["Move " + (isFile ? "this file" : "this folder") + " to", null, others(what.k).map(([k, n]) => [n, () => { const sr = srcOf(row); if (sr) mvDo(sr, { k }); }])]);
		}
		if (onCard && what) {
			items.push(["sep"],
				["Rename…", () => renameOnCard(what)],
				...(what.folder ? [["New folder in " + PLACE[what.k] + "…", () => newFolderOnCard(what.k)]] : []),
				["Move " + (isFile ? "this file" : "this folder") + " to", null, others(what.k).map(([k, n]) => [n, () => { const sr = srcOf(row); if (sr) mvDo(sr, { k }); }])],
				...(DEMO ? [["Copy to " + (isMac ? "Mac" : "computer") + "…", () => toast("Copied “" + (what.file || what.name) + "” to ~/Music (you'd choose where)")]] : []),
				(() => { const ck = what.k + "\n" + what.name + (what.file ? "\n" + what.file : ""), on = cmpState(ck) === "all"; return [on ? "Do not compress" : "Compress", () => cmpApply([ck], !on, "“" + (what.file || what.name) + "”")]; })());
		}
		if (!(what && what.tracks.some((t) => t.unread))) items.push(["sep"], [finder, () => DEMO || !what ? toast("Opens Finder at " + (what ? what.path : "it")) : zApp.invoke("show_av", { path: what.path }).catch((err) => toast(String(err)))]);
		if (onCard && what) items.push(["sep"], ["Delete", () => deleteOnCard(what), null, null, true]);
		else if (!track && what) items.push(["sep"], ["Take off the list", () => { const rm = row.querySelector("[data-av-rm]"); if (rm) rm.click(); }]);
		cmShow(head, items, x, y, alignRight);
	};
	const cmShow = (head, items, x, y, alignRight) => {
		// (no divider first, last, or twice)
		for (let i = items.length - 1; i >= 0; i--) if (items[i][0] === "sep" && (i === 0 || i === items.length - 1 || items[i - 1][0] === "sep")) items.splice(i, 1);
		cm.innerHTML = items.map((it, i) => it[0] === "sep" ? '<div class="mk-cm-sep"></div>'
			: `<div class="mk-cm-i${it[2] ? " mk-sub" : ""}${it[4] ? " danger" : ""}" data-i="${i}">${it[0]}${it[5] ? '<span class="mk-cm-k">' + it[5] + "</span>" : ""}${it[2] ? '<span class="mk-cm-arr">›</span><div class="mk-cm-subm">' + it[2].map((x, j) => `<div class="mk-cm-i" data-i="${i}" data-j="${j}">${x[0]}</div>`).join("") + "</div>" : ""}</div>`).join("");
		cm.hidden = false;
		const r = cm.getBoundingClientRect(), vw = d.documentElement.clientWidth, vh = d.documentElement.clientHeight;
		cm.style.left = Math.max(8, Math.min(alignRight ? x - r.width : x, vw - r.width - 8)) + "px";
		cm.style.top = Math.min(y, vh - r.height - 8) + "px";
		// a submenu opens to the left where the right has no room for it (it ran off the window, cut short)
		const subW = Math.max(0, ...[...cm.querySelectorAll(".mk-cm-subm")].map((m) => { const was = m.style.display; m.style.display = "block"; const w = m.offsetWidth; m.style.display = was; return w; }));
		cm.classList.toggle("mk-cm-left", cm.getBoundingClientRect().right + subW + 8 > vw);
		cm.onclick = (ev) => {
			const el = ev.target.closest(".mk-cm-i");
			if (!el || el.classList.contains("sub") && !ev.target.closest(".mk-cm-subm")) return;
			const it = items[+el.dataset.i];
			const fn = el.dataset.j !== undefined ? it[2][+el.dataset.j][1] : it[1];
			cmClose();
			if (fn) fn();
		};
	};

	// Advanced: Move to on each song folder, moving it to another part
	const place = { music: "Music", menu: "Menu Music", books: "Audiobooks", videos: "Videos" };
	const note = { menu: "MP3 and Ogg only", books: "A folder for each book", videos: "Films and series" };
	// each part's row: its totals in the Size, Compressed and On card columns
	const totals = () => {
		for (const row of d.querySelectorAll("#av-body .gt-group[data-av-part]:not(.mk-empty):not(.mk-ghost)")) {
			const k = row.dataset.avPart;
			if (zApp.state.games.view === "card") {
				const its = (zApp.state.av.card || []).filter((x) => x.kind === k);
				const key = "card" + JSON.stringify(its.map((x) => [x.bytes, x.dir]));
				if (row.dataset.tot === key) continue;
				row.dataset.tot = key;
				for (const c of row.querySelectorAll(".mk-tot")) c.remove();
				row.querySelector(".gt-name").style.gridColumn = "2 / 4";
				const cnt = row.querySelector(".gt-name .gt-count");
				const nd = its.filter((x) => x.dir).length, nf = its.length - nd;
				if (cnt) cnt.textContent = [nd ? nd + (nd === 1 ? " folder" : " folders") : "", nf ? nf + (nf === 1 ? " file" : " files") : ""].filter(Boolean).join(" · ");
				const c = d.createElement("span"); c.className = "gt-num gt-size mk-tot"; c.style.gridColumn = "6"; c.textContent = size(its.reduce((m, x) => m + x.bytes, 0)); row.append(c);
				const l = d.createElement("span"); l.className = "mk-cc num mk-lq mk-tot"; l.style.gridColumn = "4"; l.textContent = hms(its.reduce((m, x) => m + lenOf(k, x.bytes), 0)); row.append(l);
				continue;
			}
			const t = ((() => {
				let n = 0, on = 0, b = 0, made = 0, there = 0, all = 0, secs = 0, unread = 0, unknown = 0;
				for (const it of zApp.avItems((k))) for (const t of it.tracks) {
					all++; if (t.there) there++;
					// (an old card's video, not read yet: its length not known, nor its size made smaller)
					if (t.unread) unread++; else secs += t.bytes * 8 / ((t.kbps || 256) * 1000);
					if (zApp.avOn((k), it, t)) { on++; b += t.bytes; const x = zApp.avBecomes((k), t); made += x ? x.bytes : t.bytes; if (x && x.unknown) unknown++; }
				}
				return { all, on, b, made, there, secs: Math.round(secs), unread, unknown };
			})());
			const key = JSON.stringify(t);
			if (row.dataset.tot === key) continue;
			row.dataset.tot = key;
			for (const c of row.querySelectorAll(".mk-tot")) c.remove();
			row.querySelector(".gt-name").style.gridColumn = "2 / 4";
			const cnt = row.querySelector(".gt-name .gt-count");
			if (cnt) cnt.textContent = t.on === t.all ? t.all.toLocaleString() : t.on.toLocaleString() + " of " + t.all.toLocaleString();
			const pct = t.b && t.made < t.b ? Math.round(100 * (1 - t.made / t.b)) : 0;
			// (in the folder rows' own columns: Size 5, Compressed 6, On card 7)
			const cell = (cls, col, html) => { const c = d.createElement("span"); c.className = cls + " mk-tot"; c.style.gridColumn = col; c.innerHTML = html; row.append(c); };
			cell("mk-cc num mk-lq", "4", t.unread ? "Unknown" : hms(t.secs));
			cell("gt-num gt-size", "6", size(t.b));
			cell("gt-made gt-num", "7", t.unknown ? `<span class="gt-madesize">Unknown</span>` : pct ? `<span class="gt-madesize">${size(t.made)}</span><span class="gt-pct">· ${pct}%</span>` : "—");
			cell("gt-card", "8", t.there === t.all ? "Same" : t.there ? "Some" : "Not yet");
		}
	};
	setInterval(totals, 300);

	// On the card: each folder opens to its files, as on the computer
	// (sample names; the app would get them from card_audio, which walks them already)
	const cardOpen = new Set();
	const cardFiles = (k, name, files, bytes) => Array.from({ length: files }, (_, i) => {
		const ext = k === "videos" ? "MP4" : k === "books" ? "M4B" : "MP3";
		const t = k === "videos" ? "Episode " : k === "books" ? "Part " : "Track ";
		return [String(i + 1).padStart(2, "0") + " " + t + (i + 1) + "." + ext.toLowerCase(), ext, Math.round(bytes / files * (0.7 + ((i * 37) % 60) / 100))];
	});
	// the card's sample figures: a song's length from its size at its bitrate,
	// and whether the computer's added folders have it
	const KBPS = { music: 256, menu: 192, books: 64, videos: 1800 };
	const hms = (sec) => { sec = Math.round(sec); const h = Math.floor(sec / 3600), m = Math.floor(sec / 60) % 60, x = sec % 60; return h ? h + " h " + m + " m" : m + ":" + String(x).padStart(2, "0"); };
	const lenOf = (k, bytes) => bytes * 8 / (KBPS[k] * 1000);
	const onComputer = (k, name) => zApp.AV_KINDS.some((kk) => (zApp.avItems((kk))).some((it) => it.name === name)) ? "Yes" : "No";
	// ---- Easy and Advanced: what each does (tooltips), a line under Easy's title, and the list's line glowing the first time Advanced opens
	let advGlowed = false, wasEasy = null;
	setInterval(() => {
		const eb = d.querySelector('#add-mode [data-mode="basic"]'), ab = d.querySelector('#add-mode [data-mode="adv"]'); if (!eb || !ab) return;
		const et = "Add folders and copy everything. Recommended settings are used.", at = "Choose each file, edit tags, manage your SD card and set compression.";
		if (eb.dataset.tip !== et) eb.dataset.tip = et;
		if (ab.dataset.tip !== at) ab.dataset.tip = at;
		const easy = isEasy(), title = d.querySelector(".basic-head h1");
		let n = d.getElementById("mk-easynote");
		if (easy && title && /Choose Your Files/.test(title.textContent)) {
			if (n && n.previousElementSibling !== title.parentElement) { n.remove(); n = null; }
			if (!n) { n = d.createElement("p"); n.id = "mk-easynote"; n.textContent = "Everything you add is copied. Switch to Advanced to choose files one by one."; title.parentElement.after(n); }
		} else if (n) n.remove();
		if (wasEasy === true && !easy && !advGlowed) { const vn = d.getElementById("mk-viewnote"); if (vn) { advGlowed = true; noteGlow(vn); } }
		if (!(wasEasy === true && !easy && !advGlowed)) wasEasy = easy;
	}, 150);
	// ---- the tabs switch the list: Games, Audio and Video, BIOS (a list of its own); the added folders behind a
	// Folders button in the toolbar; Media a button at the right of the tab row
	let tabSel = "games", passTab = false;
	const kindBtn = (i) => d.querySelectorAll("#list-kind button")[i];
	const selectTab = (k) => {
		zApp.popClose();
		if (k !== "media") { const lk = d.querySelector("#mk-mcrun .mk-lk"); if (lk) { const x = lk.querySelector(".mk-lk-x"); if (x) x.click(); } }
		tabSel = k; w.__mkTab = k;
		if (k === "av") { if (zApp.state.av.kind !== "audio") kindBtn(1).click(); }
		else if (zApp.state.av.kind === "audio") kindBtn(0).click();
		tabsDraw(); if (w.__mkMvBar) w.__mkMvBar();
	};
	// open a tab's own pane (the folders, or Media) under another button
	const paneUnder = (tabId, popId, btn, right) => {
		// (a click() on the button being clicked does nothing: a dispatched event goes through)
		passTab = true; d.getElementById(tabId).dispatchEvent(new w.MouseEvent("click", { bubbles: true, cancelable: true })); passTab = false;
		const pop = d.getElementById(popId); if (!pop || pop.hidden) return;
		const r = btn.getBoundingClientRect();
		Object.assign(pop.style, { position: "fixed", top: (r.bottom + 6) + "px", margin: "0", zIndex: 60, left: right ? "auto" : r.left + "px", right: right ? (w.innerWidth - r.right) + "px" : "auto" });
	};
	new w.MutationObserver(() => { for (const id of ["pop-files", "pop-av", "pop-media", "pop-bios"]) { const p = d.getElementById(id); if (p && p.hidden && p.style.position) p.removeAttribute("style"); } })
		.observe(d.body, { attributes: true, subtree: true, attributeFilter: ["hidden"] });
	d.addEventListener("click", (e) => {
		if (passTab || !e.target.closest) return;
		const t = e.target.closest("#src-files, #src-av, #src-bios"); if (!t) return;
		if (e.target.closest(".mk-warnmk, .mk-choosemk")) return;
		e.preventDefault(); e.stopPropagation();
		selectTab(t.id === "src-av" ? "av" : t.id === "src-bios" ? "bios" : "games");
	}, true);
	d.addEventListener("click", (e) => {
		if (passTab || !e.target.closest) return;
		const m = e.target.closest("#src-media"); if (!m || e.target.closest(".mk-choosemk")) return;
		e.preventDefault(); e.stopPropagation();
		selectTab("media");
	}, true);
	// the BIOS list
	const biosRows = () => {
		// (Manage SD card: the card's own)
		if (zApp.state.games.view === "card") {
			return (zApp.biosKnown() || []).map((b) => [b, zApp.biosOnCard(b.key)]).filter(([, c]) => c)
				.map(([b, c]) => ({ key: b.key, name: c.name, sys: zApp.SHELF_NAME[b.tag] || b.tag, size: c.bytes, fate: { text: c.good ? "On the card" : "On the card, wrong size", on: null, warn: !c.good } }))
				.sort((a, b) => a.sys.localeCompare(b.sys) || a.name.localeCompare(b.name));
		}
		const found = zApp.biosAllFound(), miss = biosMissing(), SN = (t) => zApp.SHELF_NAME[t] || t;
		const rows = [];
		for (const [b, n] of miss) for (const nm of b.names) rows.push({ name: nm, sys: SN(b.tag), size: b.sizes ? b.sizes[0] : 0, bad: true, n, what: b.what });
		for (const f of found) rows.push({ name: f.name, sys: SN((f.key || "").split("-")[0]), size: f.bytes, path: f.path, key: f.key, fate: zApp.biosFate(f) });
		// more samples, for testing the list (shown once the sample files are added)
		if (samplesIn()) {
			const K = 1024, M = K * K, B = "/Users/you/BIOS/";
			rows.push(
				{ name: "mpr-17933.bin", sys: "Sega Saturn", size: 512 * K, bad: true, n: 3 },
				{ name: "dc_boot.bin", sys: "Dreamcast", size: 2 * M, bad: true, n: 2 },
				{ name: "dc_flash.bin", sys: "Dreamcast", size: 128 * K, bad: true, n: 2 },
				{ name: "scph5500.bin", sys: "PlayStation", size: 512 * K, path: B + "Sony/scph5500.bin" },
				{ name: "scph5502.bin", sys: "PlayStation", size: 512 * K, path: B + "Sony/scph5502.bin" },
				{ name: "bios_CD_E.bin", sys: "Sega CD", size: 128 * K, path: B + "Sega/bios_CD_E.bin" },
				{ name: "bios_CD_J.bin", sys: "Sega CD", size: 128 * K, path: B + "Sega/bios_CD_J.bin" },
				{ name: "gba_bios.bin", sys: "Game Boy Advance", size: 16 * K, path: B + "Nintendo/gba_bios.bin" },
				{ name: "gbc_bios.bin", sys: "Game Boy Color", size: 2304, path: B + "Nintendo/gbc_bios.bin" },
				{ name: "disksys.rom", sys: "Famicom Disk System", size: 8 * K, path: B + "Nintendo/disksys.rom" },
				{ name: "bios7.bin", sys: "Nintendo DS", size: 16 * K, path: B + "Nintendo/DS/bios7.bin" },
				{ name: "bios9.bin", sys: "Nintendo DS", size: 4 * K, path: B + "Nintendo/DS/bios9.bin" },
				{ name: "firmware.bin", sys: "Nintendo DS", size: 256 * K, path: B + "Nintendo/DS/firmware.bin" },
				{ name: "syscard3.pce", sys: "PC Engine CD", size: 256 * K, path: B + "NEC/syscard3.pce" },
				{ name: "neogeo.zip", sys: "Neo Geo", size: 1.1 * M, path: B + "SNK/neogeo.zip" },
				{ name: "lynxboot.img", sys: "Atari Lynx", size: 512, path: B + "Atari/lynxboot.img" },
				{ name: "5200.rom", sys: "Atari 5200", size: 2 * K, path: B + "Atari/5200.rom" },
				{ name: "colecovision.rom", sys: "ColecoVision", size: 8 * K, path: B + "Coleco/colecovision.rom" }
			);
		}
		// missing first, then by system and name
		rows.sort((a, b) => (b.bad ? 1 : 0) - (a.bad ? 1 : 0) || a.sys.localeCompare(b.sys) || a.name.localeCompare(b.name));
		return rows;
	};
	const biosDraw = () => {
		let t = d.getElementById("mk-bios-table");
		const on = tabSel === "bios" && !isEasy();
		if (!on) { if (t) t.hidden = true; return; }
		if (!t) { t = d.createElement("div"); t.id = "mk-bios-table"; t.className = "mk-bt"; d.getElementById("gt-add-empty").after(t); }
		t.hidden = false;
		const card = zApp.state.games.view === "card";
		const rows = biosRows();
		// (none yet: the empty box says what to add, in its place)
		if (!rows.length && !card) { t.hidden = true; return; }
		t.classList.toggle("mk-bt-card", card);
		const dots = (r) => card ? `<button type="button" class="mk-dots" data-mk-bdots title="More" aria-label="More for ${esc(r.name)}">⋯</button>` : "";
		const html = `<div class="mk-bt-row mk-bt-head"><span></span><span>Name</span><span>System</span><span class="num">Size</span><span>Status</span>${card ? "<span></span>" : ""}</div><div class="mk-bt-body">`
			+ rows.map((r) => `<div class="mk-bt-row${r.bad ? " bad" : ""}"${card ? ` data-mk-bkey="${esc(r.key)}"` : ""}><span>${r.bad ? '<span class="mk-bt-warn">⚠</span>' : r.fate && r.fate.on == null ? "" : '<input type="checkbox"' + (!r.fate || r.fate.on ? " checked" : "") + (r.key ? ' data-mk-bsel="' + esc(r.key) + '"' : "") + ' aria-label="Copy ' + esc(r.name) + '">'}</span><span class="mk-bt-name">${esc(r.name)}${r.path && !card ? `<small>${esc(r.path)}</small>` : card ? "<small>Bios/" + esc(r.name) + "</small>" : ""}</span><span>${esc(r.sys)}</span><span class="num">${size(r.size)}</span><span${r.fate && r.fate.warn ? ' class="mk-bt-warn"' : ""}>${r.bad ? `<span class="mk-bt-st">Missing: ${r.n === 1 ? "1 game will not start" : r.n + " games will not start"}<button type="button" class="link" data-mk-bfind>Find…</button></span>` : esc(plainSave(r.fate ? r.fate.text : "Found · copied at " + SAVE))}</span>${dots(r)}</div>`).join("") + "</div>";
		if (t.dataset.h === html) return;
		// (a deletion taken back: its row opens where it was, the others there already)
		const had = t.dataset.view === "card" && card ? new Set([...t.querySelectorAll("[data-mk-bkey]")].map((r) => r.dataset.mkBkey)) : null;
		t.dataset.h = html; t.dataset.view = card ? "card" : "add"; t.innerHTML = html;
		if (had) for (const r of t.querySelectorAll("[data-mk-bkey]")) if (!had.has(r.dataset.mkBkey)) biosFold(r, true);
	};
	const biosFold = (r, open) => {
		if (w.matchMedia("(prefers-reduced-motion: reduce)").matches) return Promise.resolve();
		const H = r.offsetHeight + "px", shut = { height: "0px", paddingTop: "0px", paddingBottom: "0px", opacity: 0 }, full = { height: H, opacity: 1 };
		r.style.overflow = "hidden"; r.style.boxSizing = "border-box";
		return r.animate(open ? [shut, full] : [full, shut], { duration: 420, easing: "linear(0,.35 18%,.86 42%,1.02 62%,1)", fill: open ? "none" : "forwards" }).finished.then(() => { if (open) r.style.overflow = r.style.boxSizing = ""; });
	};
	// Manage SD card: Delete on a BIOS file (⋯, or a right click), as its other lists have it: gone at Save to Card, Undo takes it back
	const biosMenu = (row, x, y, right) => {
		const key = row.dataset.mkBkey;
		cmShow("", [["Delete", () => { if (!zApp.biosOnCard(key)) return; biosFold(row, false).then(() => zApp.biosCardDelete(key)); }, null, null, true]], x, y, right);
	};
	d.addEventListener("contextmenu", (e) => { const r = e.target.closest && e.target.closest("[data-mk-bkey]"); if (r) { e.preventDefault(); biosMenu(r, e.clientX, e.clientY); } });
	d.addEventListener("click", (e) => {
		const b = e.target.closest && e.target.closest("[data-mk-bdots]"); if (!b) return;
		e.stopPropagation(); e.preventDefault();
		const row = b.closest("[data-mk-bkey]"), at = "bios " + row.dataset.mkBkey, was = !cm.hidden && cm.dataset.for === at;
		cmClose(); if (was) return;
		const r = b.getBoundingClientRect(); biosMenu(row, r.right, r.bottom + 4, true); cm.dataset.for = at; b.classList.add("on");
	}, true);
	d.addEventListener("change", (e) => { const t = e.target.closest && e.target.closest("[data-mk-bsel]"); if (t) { zApp.biosSelect(t.dataset.mkBsel, t.checked); biosDraw(); } });
	d.addEventListener("click", (e) => { if (e.target.closest && e.target.closest("[data-mk-bfind]")) { e.preventDefault(); const b = d.getElementById("bios-look"); if (b) b.click(); else toast("Opens a file picker to find the BIOS file"); } }, true);
	// ---- the Compress page: an Artwork section, as Game Audio Quality: one slider for every kind, then each kind's own menu.
	// Its slider, and Audio and Video's, run as Game Audio Quality's and Beehive's: smallest on the left, the original on
	// the right (each level's index counts the other way, Original first, so the slider shows 4 - it)
	const CZA_PIC = [["", "Original"], ["lossless", "Lossless"], ["sharp", "Sharp"], ["balanced", "Balanced"], ["smallest", "Smallest"]];
	const CZA_VID = [["", "Original"], ["light", "Light"], ["balanced", "Balanced"], ["small", "Small"], ["smallest", "Smallest"]];
	const CZA_DESC = ["Copied as they are.", "Smaller, with no change to the picture.", "Smaller. Looks the same on the handheld's screen.", "Much smaller. Small changes up close.", "Smallest. Some blur up close."];
	const CZA_PART = [1, .85, .55, .4, .25];
	// (the games' box art and videos by a sample of them: app.js, mediaShares)
	const czaPart = (x, lv) => !lv ? 1 : x.vid ? videosShare(CZA_VID[lv][0]) : x.k === "covers" ? coversShare(CZA_PIC[lv][0]) : CZA_PART[lv];
	// the slider's place for videos: Original, Light, Light, Balanced, Smallest (videos have their own names)
	const CZA_VMAP = [0, 1, 1, 2, 4];
	const cza = { on: false, q: 3, k: { covers: 3, album: 3, posters: 3, videos: 2 } };
	w.zArt = (q) => { cza.on = q > 0; if (q) { cza.q = q; for (const k of Object.keys(cza.k)) cza.k[k] = k === "videos" ? CZA_VMAP[q] : q; } czaApp(); czaDraw(); };
	const czaKinds = () => {
		const md = zApp.mediaOf();
		const al = albums().length, vp = vidWhats().length;
		return [
			{ k: "covers", name: "Game box art", n: md.games, unit: ["picture", "pictures"], b: md.covers, vid: false, app: "cover-level" },
			{ k: "album", name: "Album art", n: al, unit: ["picture", "pictures"], b: al * 0.35e6, vid: false },
			{ k: "posters", name: "Video posters", n: vp, unit: ["picture", "pictures"], b: vp * 0.25e6, vid: false },
			{ k: "videos", name: "Game videos", n: md.games && md.videos ? md.games : 0, unit: ["video", "videos"], b: md.videos, vid: true, app: "video-level" },
		];
	};
	// the app's own box art and game video levels follow
	const czaApp = () => { for (const x of czaKinds()) if (x.app) { const sel = d.getElementById(x.app); if (!sel) continue; const v = cza.on ? (x.vid ? CZA_VID : CZA_PIC)[cza.k[x.k]][0] : ""; if (sel.value !== v) { sel.value = v; sel.dispatchEvent(new w.Event("change", { bubbles: true })); } } };
	const czaDraw = () => {
		const sec = d.querySelector('section[data-step="compress"]'); if (!sec) return;
		let el = d.getElementById("mk-cz-art");
		if (!el) {
			el = d.createElement("div"); el.id = "mk-cz-art";
			el.innerHTML = `<div class="sec-head"><h3>Artwork</h3><span class="sec-sw">Compress<button type="button" class="sw" role="switch" id="mk-cza-sw" aria-label="Compress artwork"></button></span></div>
				<div class="group mk-cza-q"><h2>Artwork Quality <span class="sys-count" id="mk-cza-name"></span></h2>
				<input type="range" id="mk-cza-q" min="0" max="4" step="1" aria-label="Artwork Quality"><div class="quality-ticks mk-cza-ticks" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i></div>
				<div class="quality-ends" aria-hidden="true"><span>Smaller files</span><span>Better pictures</span></div>
				<p class="mk-cza-desc" id="mk-cza-desc"></p></div>
				<div class="group"><div class="mk-cza-rows" id="mk-cza-rows"></div><p class="sec-total" id="mk-cza-total"></p></div>`;
			(d.getElementById("cz-panes-in") || sec).append(el);
			el.querySelector("#mk-cza-sw").onclick = () => { cza.on = !cza.on; czaApp(); czaDraw(); };
			el.querySelector("#mk-cza-q").addEventListener("input", (e) => { cza.q = 4 - e.target.value; for (const k of Object.keys(cza.k)) cza.k[k] = k === "videos" ? CZA_VMAP[cza.q] : cza.q; czaApp(); czaDraw(); });
			el.addEventListener("change", (e) => { const m = e.target.closest("[data-czak]"); if (!m) return; cza.k[m.dataset.czak] = +m.value; czaApp(); czaDraw(); });
		}
		if (state.step === "compress" && !sec.hidden) askShares();
		const ks = czaKinds().filter((x) => x.n);
		el.hidden = !ks.length;
		if (!ks.length) return;
		const sw = el.querySelector("#mk-cza-sw"); sw.setAttribute("aria-checked", String(cza.on));
		el.classList.toggle("off", !cza.on);
		const q = el.querySelector("#mk-cza-q"); q.disabled = !cza.on; if (4 - q.value !== cza.q) q.value = 4 - cza.q;
		el.querySelectorAll(".mk-cza-ticks i").forEach((t, i) => t.classList.toggle("on", cza.on && i === 4 - cza.q));
		const mixed = ks.some((x) => cza.k[x.k] !== (x.vid ? CZA_VMAP[cza.q] : cza.q));
		const nm = !cza.on ? "Original" : mixed ? "Custom" : CZA_PIC[cza.q][1];
		const ne = el.querySelector("#mk-cza-name"); if (ne.textContent !== nm) ne.textContent = nm;
		const ds = !cza.on ? "Artwork is copied as it is." : mixed ? "Each kind has its own setting below." : CZA_DESC[cza.q];
		const de = el.querySelector("#mk-cza-desc"); if (de.textContent !== ds) de.textContent = ds;
		let before = 0, after = 0;
		const rows = ks.map((x) => {
			const lv = cza.on ? cza.k[x.k] : 0, a = x.b * czaPart(x, lv); before += x.b; after += a;
			const opts = (x.vid ? CZA_VID : CZA_PIC).map(([, l], i) => `<option value="${i}"${i === cza.k[x.k] ? " selected" : ""}>${l}</option>`).join("");
			return `<div class="mk-cza-row"><span class="mk-cza-k">${x.name}</span><span class="mk-cza-n">${x.n} ${x.n === 1 ? x.unit[0] : x.unit[1]}</span><select data-czak="${x.k}"${cza.on ? "" : " disabled"} aria-label="${x.name} quality">${opts}</select><span class="mk-cza-s">${size(x.b)} → ${size(a)}</span></div>`;
		}).join("");
		const re = el.querySelector("#mk-cza-rows"); if (re.dataset.h !== rows) { re.dataset.h = rows; re.innerHTML = rows; }
		const tt = cza.on && after < before ? `Artwork: ${size(before)} → ${size(after)}, saves ${size(before - after)}` : `Artwork: ${size(before)}`;
		const te = el.querySelector("#mk-cza-total"); if (te.textContent !== tt) te.textContent = tt;
	};
	setInterval(czaDraw, 400);
	// ---- switches: what's left stays on screen just long enough to slide out while what's new slides in (no copies:
	// the old part is held where it was, over the page, then put back as the app left it). Pages by direction, then
	// within Add Files: the tabs, This computer / Manage SD card, Easy / Advanced. None with reduced motion.
	{
		const main = d.getElementById("main");
		const SLIDE = 44;
		// the scroll places inside a part, so one held on screen shows where it was, not its top
		const scrolls = (el) => [el, ...el.querySelectorAll("*")].filter((x) => x.scrollTop > 0).map((x) => [x, x.scrollTop]);
		const hold = (el, box, rect, dir, scr, quick) => {
			const pr = box.getBoundingClientRect();
			if (getComputedStyle(box).position === "static") box.style.position = "relative";
			el.style.setProperty("display", el.dataset.mkDisp || "block", "important");
			Object.assign(el.style, { position: "absolute", top: (rect.top - pr.top + box.scrollTop) + "px", left: (rect.left - pr.left) + "px", width: rect.width + "px", height: rect.height + "px", margin: "0", pointerEvents: "none", zIndex: "3" });
			for (const [x, t] of scr) if (el.contains(x)) x.scrollTop = t;
			const an = el.animate([{ opacity: 1, transform: "none" }, { opacity: 0, transform: `translateX(${-dir * SLIDE}px)` }], { duration: quick ? 150 : 220, easing: "ease-in", fill: "forwards" });
			an.onfinish = an.oncancel = () => { for (const k of ["display", "position", "top", "left", "width", "height", "margin", "pointer-events", "z-index"]) el.style.removeProperty(k); an.cancel(); };
		};
		// a picture of a part, to slide out over it: ids kept (much of a list's look hangs on them; the copy goes after
		// the real part, so a look-up by id still finds the real one), its scroll places kept, no clicks
		const picture = (k) => {
			const g = k.cloneNode(true); for (const x of g.querySelectorAll("input[type=radio]")) x.removeAttribute("name"); g.dataset.mkDisp = getComputedStyle(k).display; g.setAttribute("aria-hidden", "true"); g.inert = true;
			const all = [k, ...k.querySelectorAll("*")], gall = [g, ...g.querySelectorAll("*")];
			const scr = all.map((x, i) => [gall[i], x.scrollTop]).filter(([, t]) => t > 0);
			// (what wasn't showing stays hidden in the picture: the switch changes the page's own marks, which would
			// otherwise show it, such as Easy's old six boxes as Easy slides out)
			all.forEach((x, i) => { if (i && x.nodeType === 1 && !x.getClientRects().length) gall[i].style.setProperty("display", "none", "important"); });
			return [g, k.getBoundingClientRect(), scr];
		};
		const enter = (el, dir, quick) => el.animate([{ opacity: 0, transform: `translateX(${dir * SLIDE}px)` }, { opacity: 1, transform: "none" }], { duration: 480, delay: quick ? 150 : 60, easing: SPRING, fill: "backwards" });
		const shown = (el) => el.getClientRects().length > 0 && getComputedStyle(el).display !== "none";

		// pages: forward slides left, back slides right. The app hides one page and shows the next in one go (its own
		// buttons call it directly), so the pages are watched, with where the shown page sat kept each frame.
		let lastStep = null, lastRect = null, lastDisp = "block", lastScr = [], lastHead = "";
		const head = main.querySelector(":scope > .head");
		const keep = () => { const cur = main.querySelector(":scope > .step:not([hidden])"); if (cur && !cur.style.position) { lastStep = cur; lastRect = cur.getBoundingClientRect(); lastDisp = getComputedStyle(cur).display; lastScr = scrolls(main).filter(([x]) => x !== main); lastHead = head ? head.textContent : ""; } w.requestAnimationFrame(keep); };
		w.requestAnimationFrame(keep);
		new w.MutationObserver(() => {
			const neu = main.querySelector(":scope > .step:not([hidden])");
			if (!neu || !lastStep || neu === lastStep || stillMo()) return;
			const FLOW = zApp.FLOW, dir = FLOW.indexOf(neu.dataset.step) >= FLOW.indexOf(lastStep.dataset.step) ? 1 : -1;
			lastStep.dataset.mkDisp = lastDisp; hold(lastStep, main, lastRect, dir, lastScr);
			enter(neu, dir);
			if (head && head.textContent !== lastHead) enter(head, dir);
			lastStep = neu;
		}).observe(main, { subtree: true, attributes: true, attributeFilter: ["hidden"] });
		// within Add Files: a click on a tab, a view or Easy / Advanced. The list usually stays and only its rows change,
		// so what was below the tabs is drawn once as a picture of itself (no ids, no clicks) that slides out over it.
		const swapOn = (dir, fromSel) => {
			const sec = main.querySelector(':scope > .step[data-step="games"]:not([hidden])'); if (!sec || stillMo()) return;
			const from = fromSel ? sec.querySelector(fromSel) : null;
			const parts = [...sec.children].filter((k) => shown(k) && (!from || (from.compareDocumentPosition(k) & 4)));
			const ghosts = parts.map(picture);
			let done = false;
			const apply = () => { if (done) return; done = true; mo.disconnect();
				const after = [...sec.children].filter((k) => shown(k) && !k.dataset.mkGhost && (!from || !from.isConnected || (from.compareDocumentPosition(k) & 4)));
				for (const [g, r, sc] of ghosts) { g.dataset.mkGhost = "1"; sec.append(g); hold(g, sec, r, dir, sc, true); g.getAnimations()[0].finished.then(() => g.remove(), () => g.remove()); }
				for (const k of after) enter(k, dir, true);
			};
			const mo = new w.MutationObserver(apply); mo.observe(sec, { subtree: true, childList: true, attributes: true, attributeFilter: ["hidden", "class"] });
			w.requestAnimationFrame(apply);
		};
		const TABS = ["src-files", "src-av", "src-bios", "src-media"];
		// (on the window, before the tabs' own handlers, which stop the click)
		w.addEventListener("click", (e) => {
			const t = e.target.closest?.("#src-row .src-btn:not(.src-extra), #games-view button, #add-mode button"); if (!t || t.disabled) return;
			let dir = 1;
			if (t.closest("#src-row")) { const was = TABS.findIndex((id) => d.getElementById(id)?.classList.contains("mk-tabon")); if (TABS.indexOf(t.id) === was) return; dir = TABS.indexOf(t.id) > was ? 1 : -1; }
			else { if (t.getAttribute("aria-pressed") === "true" || t.classList.contains("on")) return; const sib = [...t.parentElement.querySelectorAll("button")]; dir = sib.indexOf(t) > 0 ? 1 : -1; }
			swapOn(dir, t.closest("#add-mode") ? null : "#src-row");
		}, true);

		// ---- a list resorted (a column heading clicked): each row glides from where it was to where it goes, on the
		// list spring; a row that comes from far off (more than the list's height away) fades in where it lands
		w.addEventListener("click", (e) => {
			const h = e.target.closest?.(".gt-sort, [data-sort]"); if (!h || stillMo()) return;
			const gt = h.closest(".gt, .cpav, .mk-bt, table") || h.parentElement?.parentElement; const body = gt && gt.querySelector(".gt-body, tbody");
			if (!body || !shown(body)) return;
			const view = body.getBoundingClientRect(), far = Math.max(view.height, 200);
			const before = new Map(); for (const r of body.querySelectorAll(".gt-row")) before.set(rowKey(r), r.getBoundingClientRect().top);
			const apply = () => {
				const v = body.getBoundingClientRect(); let k = 0;
				for (const r of body.querySelectorAll(".gt-row")) {
					const top = r.getBoundingClientRect().top; if (top > v.bottom + 40 || top < v.top - 80) continue;
					const was = before.get(rowKey(r));
					if (was !== undefined && Math.abs(was - top) <= far) { const dy = was - top; if (Math.abs(dy) > 0.5) { const [ez, t] = springFor(Math.abs(dy), 0.165); r.animate([{ transform: `translateY(${dy}px)` }, { transform: "none" }], { duration: Math.round(380 * (1 + 1.6 * t)), easing: ez }); } }
					else r.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260, delay: Math.min(k++, 8) * 18, easing: "ease-out", fill: "backwards" });
				}
			};
			// (after the list has redrawn in its new order, before it's drawn on screen)
			let done = false; const mo = new w.MutationObserver(() => { if (done) return; done = true; mo.disconnect(); apply(); });
			mo.observe(body, { childList: true, subtree: true });
			w.requestAnimationFrame(() => { if (!done) { done = true; mo.disconnect(); } });
		}, true);
		// ---- the Compress page in tabs, as Add Files: Games, Audio and Video, Artwork; each tab says what it saves, the
		// line above them what it all comes to, and what's below the tabs (after they're on the card) stays on every tab
		const CZ = [
			{ k: "games", name: "Games", icon: "src-files", parts: ["#compress-games-head", "#compress-off", "#compress-opts"], total: "#compress-total", sw: "#compress-sw" },
			{ k: "av", name: "Audio and Video", icon: "src-av", parts: ["#cz-av"], total: "#cz-av-total", sw: "#cz-av .sec-sw .sw" },
			{ k: "art", name: "Artwork", icon: "src-media", parts: ["#mk-cz-art"], total: "#mk-cza-total", sw: "#mk-cza-sw" },
		];
		let czTab = "games";
		const bytes = (t) => { const m = /([\d.]+)\s*(KB|MB|GB|TB)/i.exec(t || ""); return m ? parseFloat(m[1]) * { KB: 1e3, MB: 1e6, GB: 1e9, TB: 1e12 }[m[2].toUpperCase()] : 0; };
		const sz = (b) => b >= 1e9 ? (b / 1e9).toFixed(1) + " GB" : b >= 1e6 ? Math.round(b / 1e6) + " MB" : Math.round(b / 1e3) + " KB";
		const czSizes = (c) => { const sec = d.querySelector('section[data-step="compress"]'); const t = sec?.querySelector(c.total)?.textContent || ""; const [a, b] = t.split("→"); const before = bytes(a), after = b ? bytes(b) : before; const sw = sec?.querySelector(c.sw); const on = !sw || sw.getAttribute("aria-checked") !== "false"; return { before, after: on ? after : before, on }; };
		const czDraw = () => {
			const sec = d.querySelector('section[data-step="compress"]'); if (!sec || !d.getElementById("mk-cz-art")) return;
			let row = d.getElementById("mk-cz-tabs");
			if (!row) {
				const nr = d.createElement("div"); nr.id = "mk-cz-noterow";
				const sum = d.createElement("p"); sum.id = "mk-cz-sum";
				const fr = d.createElement("span"); fr.id = "mk-cz-free"; fr.className = "free"; nr.append(sum, fr);
				row = d.createElement("div"); row.id = "mk-cz-tabs"; row.className = "src-row";
				for (const c of CZ) {
					const b = d.createElement("button"); b.type = "button"; b.className = "src-btn"; b.dataset.cz = c.k;
					const ic = d.getElementById(c.icon)?.querySelector("svg"); if (ic) b.append(ic.cloneNode(true));
					b.append(d.createTextNode(c.name)); const sc = d.createElement("span"); sc.className = "scope"; b.append(sc);
					row.append(b);
				}
				sec.prepend(nr, row);
				for (const c of CZ) for (const q of c.parts) { const el = sec.querySelector(q); if (el) el.dataset.czTab = c.k; }
			}
			for (const c of CZ) for (const q of c.parts) { const el = sec.querySelector(q); if (el && !el.dataset.czTab) el.dataset.czTab = c.k; }
			for (const el of sec.querySelectorAll("[data-cz-tab]")) el.classList.toggle("mk-cz-away", el.dataset.czTab !== czTab);
			if (w.czTabNow !== czTab) { w.czTabNow = czTab; w.czToolsDraw(); }
			let all0 = 0, all1 = 0;
			for (const c of CZ) {
				const b = row.querySelector(`[data-cz="${c.k}"]`); b.classList.toggle("mk-tabon", c.k === czTab); b.setAttribute("aria-selected", String(c.k === czTab));
				const z = czSizes(c); all0 += z.before; all1 += z.after;
				const t = !z.on ? "Off" : z.before - z.after > 5e5 ? "−" + sz(z.before - z.after) : "";
				// (eased to its new width: 'Off' to '−1.0 GB' had pushed the tabs beside it over at once)
				const sc = b.querySelector(".scope"); if (sc.textContent !== t) widthEase(b, () => { sc.textContent = t; });
			}
			{ const n = w.zPlain ? w.zPlain() : 0; all0 += n; all1 += n; const a = czSizes(CZ[2]); w.zPictures = a.after; }
			const free = w.zFree() ?? bytes(/([\d.]+\s*[KMGT]B) free/.exec(d.body.textContent)?.[1]);
			const fits = w.zMigTotals && w.zMigTotals() ? w.zMigTotals()[1] <= free : !free || w.zNeed() <= free;
			const tot = w.zMigTotals && w.zMigTotals(); if (tot) { all0 = tot[0]; all1 = tot[1]; }
			const st = `Everything: ${sz(all0)} → ~ ${sz(all1)}` + (free ? (fits ? ". Fits on your SD card." : `. ${sz((tot ? all1 : w.zNeed()) - free)} more than your SD card has free.`) : ".");
			const sum = d.getElementById("mk-cz-sum"); if (state.step === "compress") {
			sum.classList.toggle("warn", !fits && w.zIndexed()); 
			const seen = w.zIndexed(), m = seen ? null : w.zMeasured();
			// (measuring takes about a second a game: how many are done, so it never looks stuck)
			const say = seen ? st : "Calculating space…" + (m ? ` ${m[0]} of ${m[1]}` : "");
			const NUM = /([\d.]+ [KMGT]?B|\d+(?= of \d))/, words = (t) => (t || "").split(NUM).map((x, i) => i % 2 ? "#" : x).join("");
			if (words(sum.dataset.text) !== words(say)) textSwap(sum, say);
			else if (sum.dataset.text !== say && !sum.classList.contains("mk-swapping")) {
				sum.dataset.text = say;
				const parts = say.split(NUM);
				if (sum.querySelectorAll(".cz-num").length !== (parts.length - 1) / 2) {
					const was = sum.textContent.split(NUM);
					sum.replaceChildren(...was.map((x, i) => { if (!(i % 2)) return d.createTextNode(x); const n = d.createElement("span"); n.className = "cz-num"; n.textContent = x; return n; }));
				}
				[...sum.querySelectorAll(".cz-num")].forEach((n, i) => {
					const t = parts[i * 2 + 1]; if (n.textContent === t) return;
					const a = n.getBoundingClientRect().width; n.getAnimations().forEach((x) => x.cancel()); n.textContent = t;
					if (stillMo()) return;
					const b = n.getBoundingClientRect().width;
					n.animate([{ opacity: .4 }, { opacity: 1 }], { duration: 240, easing: "ease-out" });
					if (Math.abs(a - b) > .5) n.animate([{ width: a + "px" }, { width: b + "px" }], { duration: 240, easing: "ease-out" });
				});
			}
			}
			// the free space as on Add Files: the bar and its words, copied from there (as nodes: their widths are set
			// through style, which the app's security policy drops from HTML)
			const gf = d.getElementById("gt-free"), cf = d.getElementById("mk-cz-free"); if (gf && cf && cf.dataset.h !== gf.innerHTML) { cf.dataset.h = gf.innerHTML; cf.replaceChildren(...[...gf.childNodes].map((n) => n.cloneNode(true))); }
			if (gf && cf) for (const k of ["over", "near"]) cf.classList.toggle(k, gf.classList.contains(k));
		};
		setInterval(czDraw, 300);
		// each tab's formats, on the page under its slider (Audio and Video: under its heading, until it has a slider)
		const FMT = {
			games: [[".hive (MSU-1, MSU-MD, Sega CD, PC Engine CD, and Saturn only)", "Beehive's compression format. Game data is compressed. CD audio is compressed (Ogg Vorbis). Much smaller for games with CD audio."],
				[".chd", "Compressed disk image. Game data and CD audio (FLAC) are compressed in a lossless format."],
				["Ogg Vorbis", "Compressed audio. Smaller than MP3 at the same quality."],
				["FLAC", "Lossless audio. Same as the original, about half the size."]],
			av: [[".flac", "Lossless audio. Same as the CD, but large."],
				[".mp3", "Compressed audio. Plays everywhere."],
				[".ogg", "Compressed audio (Ogg Vorbis). Smaller than MP3 at the same quality."],
				[".mp4", "Video format. H.264 video, AAC audio, up to 30 fps."],
				["H.264", "Compressed video. Plays smoothly on the handheld."],
				["AAC", "Compressed audio. Better than MP3 at the same size."]],
			art: [[".png", "All pictures are saved as PNG, shrunk to 512 px (the largest ZyperOS shows) and reduced to 256 colors or fewer. Smallest uses the fewest colors and may show banding."],
				["Lossless", "PNG with every color kept."]],
		};
		const SAME = "If compressing does not save space, the original is copied.", MUST = "Formats the handheld cannot use are always converted.";
		const FMT_NOTE = { games: [SAME], av: [SAME, MUST], art: [SAME, MUST] };
		// each tab's formats behind a small "Formats" link beside its slider's name: hover shows them, a click opens them in a box
		const fmtLines = (k) => FMT[k].map(([n, t]) => `<p><b>${n}:</b> ${t}</p>`).join("") + `<p class="mk-fmt-note">${FMT_NOTE[k].join(" ")}</p>`;
		const fmtBox = (k) => "<b class=\"mk-fmt-t\">Formats</b>" + fmtLines(k);
		const fmtOpen = (k) => {
			if (d.getElementById("mk-fmt-dlg")) return;
			const o = d.createElement("div"); o.id = "mk-fmt-dlg"; o.className = "mk-fmt-dlg";
			o.innerHTML = `<div class="mk-fmt-card" role="dialog" aria-modal="true" aria-labelledby="mk-fmt-h"><h3 id="mk-fmt-h">Formats</h3>${fmtLines(k)}<div class="mk-fmt-foot"><button type="button" class="go" id="mk-fmt-close">Close</button></div></div>`;
			d.body.appendChild(o);
			const card = o.querySelector(".mk-fmt-card");
			if (!stillMo()) { o.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 180, easing: "ease-out" }); card.animate([{ transform: "translateY(16px) scale(.97)" }, { transform: "none" }], { duration: 480, easing: SPRING }); }
			const close = () => { d.removeEventListener("keydown", esc, true); if (stillMo()) return o.remove(); o.style.pointerEvents = "none"; o.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, easing: "ease-in", fill: "forwards" }).finished.then(() => o.remove()); };
			const esc = (e) => { if (e.key === "Escape") { e.stopPropagation(); close(); } };
			d.addEventListener("keydown", esc, true);
			o.addEventListener("click", (e) => { if (e.target === o) close(); });
			o.querySelector("#mk-fmt-close").onclick = close;
			o.querySelector("#mk-fmt-close").focus();
		};
		setInterval(() => {
			for (const [k, head] of [["games", "#make-card"], ["av", "#mk-czav-head"], ["art", "#mk-cz-art .mk-cza-q h2"]]) {
				const h = d.querySelector(head);
				if (!h || h.querySelector(".mk-fi")) continue;
				const i = d.createElement("button"); i.type = "button"; i.className = "mk-fi link";
				i.innerHTML = `Formats<span class="mk-fmt-pop" role="tooltip">${fmtBox(k)}</span>`;
				i.addEventListener("click", (e) => { e.stopPropagation(); i.blur(); fmtOpen(k); });
				h.appendChild(i);
			}
		}, 300);
		// each album, show or folder (and the Singles together) gets its own menu under its kind: unchanged it shows its
		// kind's setting; changed, its menu is in the accent color, the kind's menu says Mixed and the slider Custom. The
		// kind's menu or the slider sets every album under it again. Sizes come from the app's own avBecomes, run with
		// the album's setting in place of its kind's
		((() => {
			const ovr = zApp.state.av.czAlbum = new Map();
			const orig = zApp.avCzGroups, origR = zApp.renderCzAv;
			zApp.avCzGroups = function () {
				const groups = orig();
				if (!ovr.size) return groups;
				const c = zApp.state.av.cz;
				for (const g in groups) for (const x of groups[g]) {
					const v = ovr.get(g + "|" + (x.it.dest ? x.it.name : "\u0001s")); if (v == null) continue;
					const was = c[g]; c[g] = v; try { x.to = zApp.avBecomes(x.k, x.t); } finally { c[g] = was; }
				}
				return groups;
			};
			zApp.renderCzAv = function () { origR(); if (window.__mkAlbumMenus) window.__mkAlbumMenus(); };
		})());
		const albumMenus = () => {
			const tbl = d.getElementById("cz-av-table"); if (!tbl) return;
			const st = zApp.state, c = st.av.cz, ovr = st.av.czAlbum, AV = zApp.AV_CZ, opts = zApp.avOptions;
			const groups = zApp.avCzGroups();
			let g = null, inSingles = false, names = new Set();
			const menu = (row, key) => {
				const v = ovr.has(key) ? ovr.get(key) : c[g], changed = ovr.has(key) && ovr.get(key) !== c[g];
				let sel = row.querySelector("select.mk-alb");
				if (!sel) {
					sel = d.createElement("select"); sel.className = "mk-alb"; sel.dataset.mkAlb = key;
					sel.setAttribute("aria-label", (row.querySelector(".cpav-n")?.textContent.trim() || "") + " setting");
					row.classList.add("mk-alb-row"); row.querySelector(".cpav-n").after(sel);
				}
				const html = opts(AV.find(([k]) => k === g)[3], v);
				if (sel.dataset.h !== html) { sel.innerHTML = html; sel.dataset.h = html; }
				sel.value = v; sel.classList.toggle("mk-ovr", changed); sel.disabled = c.copy && g !== "menu";
			};
			for (const row of tbl.children) {
				if (row.classList.contains("cpav-row")) {
					const ks = row.querySelector("select[data-cz]"); g = ks && ks.dataset.cz; inSingles = false;
					names = new Set((groups[g] || []).filter((x) => x.it.dest).map((x) => x.it.name));
					if (!ks) continue;
					const mixed = [...ovr].some(([k, v]) => k.startsWith(g + "|") && v !== c[g]);
					let mo = ks.querySelector("option[data-mk-mixed]");
					if (mixed && !mo) { mo = d.createElement("option"); mo.dataset.mkMixed = "1"; mo.textContent = "Mixed"; mo.disabled = true; ks.prepend(mo); }
					if (!mixed && mo) mo.remove();
					if (mixed) mo.selected = true; else ks.value = c[g];
					continue;
				}
				if (row.classList.contains("cpav-flat")) { g = row.dataset.gl.split("|")[0]; if (row.dataset.own) menu(row, row.dataset.gl); continue; }
				if (!g || g === "menu") continue;
				const head = row.querySelector("[data-cz-open]");
				if (row.classList.contains("cpav-g")) { inSingles = /\|s$/.test(head ? head.dataset.czOpen : ""); if (inSingles) menu(row, g + "|\u0001s"); continue; }
				const nm = row.querySelector(".cpav-n")?.getAttribute("title");
				if (!inSingles && nm && names.has(nm)) menu(row, g + "|" + nm);
			}
		};
		// column headings that need saying get an ⓘ, as Art has: hover for one line; the heading itself still sorts
		{
			const VIDEO = "✓ has one · • missing · ↓ downloading · green ✓ downloaded, copied with the games at " + SAVE;
			const II = [
				["#games-table [data-sort=card]", () => "Not yet: not on the SD card · Same: already there · Different: another version is there"],
				["#games-table [data-sort=video]", () => VIDEO],
				["#card-table [data-csort=video]", () => VIDEO],
				["#card-table [data-csort=added]", () => "When the game was copied to the SD card."],
				["#card-table [data-csort=media]", () => "Space its box art and video take on the SD card."],
				["#card-table [data-csort=saves]", () => "Saves and save states on the SD card."],
				["#av-table [data-avsort=card]", () => zApp.state.games.view === "card" ? "Yes: a copy is in your added folders · No: not found there" : "Not yet: not on the SD card · Same: already there · Some: part of it is there"],
			];
			const heads = () => {
				for (const [sel, tip] of II) {
					const b = d.querySelector(sel); if (!b) continue;
					let wrap = b.parentElement.classList.contains("mk-iih") ? b.parentElement : null;
					if (!wrap) {
						wrap = d.createElement("span"); wrap.className = "art-h mk-iih" + (b.classList.contains("gt-num") ? " gt-num" : "");
						b.classList.remove("art-h"); b.before(wrap); wrap.append(b);
						const i = d.createElement("button"); i.type = "button"; i.className = "ii"; i.textContent = "ⓘ"; i.setAttribute("aria-label", "What it means"); wrap.append(i);
						b.removeAttribute("title"); b.dataset.tip = "Sort by " + b.textContent.trim().toLowerCase();
					}
					const i = wrap.querySelector(".ii"), t = tip(); if (i.dataset.tip !== t) i.dataset.tip = t;
				}
				// (Video has its own now: Art's says only what Art's marks mean)
				for (const l of d.querySelectorAll(".art-h .ii[data-legend]")) for (const at of ["title", "data-tip"]) { const v = l.getAttribute(at); if (v && / · — no video| to the card /.test(v)) l.setAttribute(at, v.replace(" · — no video", "").replace(" to the card ", " to the SD card ")); }
			};
			heads(); setInterval(heads, 400);
		}
		// rows highlighted: "2 highlighted · Select for copying · Deselect" in the footer, in place of the selected count
		// (the toolbar keeps its room for the search box); its buttons are the app's own bar's. Back to the count once the
		// highlight clears; each change of words cross-fades
		{
			const bar = d.getElementById("hl-bar"), note = d.getElementById("note");
			if (bar && note) {
				let mine = null, busy = false;
				const sync = () => {
					if (busy) return; busy = true;
					try {
						const on = !bar.hidden && !!d.getElementById("hl-n").textContent.trim();
						// Audio and Video's (and the SD card games') highlight bar: its words and buttons, but no ×
						// (Esc or a click on empty space clears the highlight)
						const pl = d.querySelector(".mk-hlpill"), pOn = pl && !pl.hidden && pl.querySelector("b");
						const html = on ? `<b>${esc(d.getElementById("hl-n").textContent.trim())}</b> <button type="button" class="link" data-hl="hl-sel">Select for copying</button> · <button type="button" class="link" data-hl="hl-desel">Deselect</button>`
							: pOn ? `<b>${esc(pl.querySelector("b").textContent)}</b> ` + [...pl.querySelectorAll("button[data-hp]")].filter((b) => !/clear$/.test(b.dataset.hp))
								.map((b) => `<button type="button" class="link${b.classList.contains("danger") ? " mk-dangerlink" : ""}" data-hpf="${b.dataset.hp}">${esc(b.textContent)}</button>`).join(" · ") : null;
						if (html && note.innerHTML !== html) {
							const was = mine; mine = html; note.innerHTML = html; note.classList.add("mk-hlnote");
							if (!was && !stillMo()) note.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 220, easing: "ease-out" });
						} else if (!html && mine) {
							mine = null; note.classList.remove("mk-hlnote"); note.textContent = ""; zApp.render();
							if (!stillMo()) note.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 220, easing: "ease-out" });
						}
						// (SD card changes waiting: counted beside the note, on their own button: pending, below)
					} finally { busy = false; }
				};
				note.addEventListener("click", (e) => { const b = e.target.closest("[data-hl]"); if (b) d.getElementById(b.dataset.hl).click(); const f = e.target.closest("[data-hpf]"); if (f) { e.stopPropagation(); w.__mkPillAct(f.dataset.hpf, f); } });
				w.__mkNoteSync = sync;
				const mo = new w.MutationObserver(sync);
				mo.observe(bar, { attributes: true, attributeFilter: ["hidden"], childList: true, subtree: true, characterData: true });
				mo.observe(note, { childList: true, characterData: true, subtree: true });
				const pl = d.querySelector(".mk-hlpill"); if (pl) mo.observe(pl, { attributes: true, attributeFilter: ["hidden"], childList: true, subtree: true, characterData: true });
				sync();
			}
		}
		w.__mkAlbumMenus = albumMenus;
		// Audio and Video's list sorts by its headings, as the games lists do: parts keep their order; albums and folders
		// sort inside each part, songs inside each album (by Name, songs keep their track order). Computer and SD card
		// each keep their own. Size and Compressed start largest first
		((() => {
			const S = zApp.state.av.sort = { comp: { key: "name", dir: 1 }, card: { key: "name", dir: 1 } };
			const made = (k, t) => { const to = zApp.avBecomes(k, t); return to ? to.bytes : t.bytes; };
			const by = (key, k, it) => key === "type" ? [...new Set(it.tracks.map((t) => t.ext))].join(",")
				: key === "size" ? it.tracks.reduce((m, t) => m + t.bytes, 0)
				: key === "made" ? it.tracks.reduce((m, t) => m + made(k, t), 0)
				: key === "card" ? it.tracks.filter((t) => t.there).length / Math.max(1, it.tracks.length)
				: key === "len" ? it.tracks.reduce((m, t) => m + secs(t), 0)
				: key === "q" ? Math.max(...it.tracks.map(q))
				: it.name.toLowerCase();
			// (length from size and bitrate, as the list's Length column works it out; Quality: lossless above any bitrate)
			const secs = (t) => t.unread ? 0 : t.bytes * 8 / ((t.kbps || (t.lossless ? 900 : 256)) * 1000);
			const q = (t) => t.unread ? 0 : t.lossless ? 1e6 : (t.kbps || 256);
			const tby = (key, k, t) => key === "type" ? t.ext : key === "size" ? t.bytes : key === "made" ? made(k, t) : key === "card" ? (t.there ? 1 : 0) : key === "len" ? secs(t) : key === "q" ? q(t) : null;
			const cmp = (x, y, dir) => (typeof x === "string" ? x.localeCompare(y, undefined, { numeric: true }) : x - y) * dir;
			const sorted = (list, f, dir) => list.map((v, i) => [v, f(v), i]).sort((p, q) => (p[1] == null ? 0 : cmp(p[1], q[1], dir)) || p[2] - q[2]).map((p) => p[0]);
			const origL = zApp.renderAvList, origItems = zApp.avItems;
			zApp.renderAvList = function () {
				const onCard = zApp.state.games.view === "card", so = onCard ? S.card : S.comp;
				const card = zApp.state.av.card;
				if (onCard && card) zApp.state.av.card = sorted(card, (x) => so.key === "size" || so.key === "len" ? x.bytes : so.key === "name" ? x.name.toLowerCase() : null, so.dir);
				zApp.avItems = (k) => sorted(origItems(k), (it) => by(so.key, k, it), so.dir).map((it) => ({ ...it, tracks: sorted(it.tracks, (t) => tby(so.key, k, t), so.dir) }));
				try { origL(); } finally { zApp.avItems = origItems; }
			};
		})());
		{
			const head = d.querySelector("#av-table .gt-head");
			const KEYS = ["name", "type", "size", "made", "card"];
			for (const [i, sp] of [...head.querySelectorAll("span.gt-sort:not(.mk-ch)")].entries()) {
				const b = d.createElement("button"); b.type = "button"; b.className = sp.className; if (sp.id) b.id = sp.id;
				// (its contents moved over as they are: the Name heading holds the status mark)
				b.dataset.avsort = KEYS[i]; b.title = "Sort by " + [...sp.childNodes].filter((n) => n.nodeType === 3).map((n) => n.textContent).join("").trim().toLowerCase(); b.append(...sp.childNodes); sp.replaceWith(b);
			}
			const sortOf = () => { const st = zApp.state; return st.games.view === "card" ? st.av.sort.card : st.av.sort.comp; };
			// (each one's "Sort by …" from what it reads now: the SD card list renames On card to Backed up)
			const mark = () => {
				zApp.sortHeads(head.querySelectorAll("[data-avsort]"), "avsort", sortOf());
				for (const b of head.querySelectorAll("[data-avsort]")) { const t = "Sort by " + [...b.childNodes].filter((n) => n.nodeType === 3).map((n) => n.textContent).join("").trim().toLowerCase(); if (b.dataset.tip !== t) { b.dataset.tip = t; b.removeAttribute("title"); } }
			};
			head.addEventListener("click", (e) => {
				const b = e.target.closest("[data-avsort]"); if (!b) return;
				const so = sortOf(), k = b.dataset.avsort;
				if (so.key === k) so.dir = -so.dir; else { so.key = k; so.dir = ["size", "made", "len", "q"].includes(k) ? -1 : 1; }
				zApp.render(); mark();
			});
			mark(); setInterval(mark, 400);
		}
		d.addEventListener("change", (e) => {
			const s = e.target.closest && e.target.closest("select.mk-alb");
			if (s) { const ovr = zApp.state.av.czAlbum, g = s.dataset.mkAlb.split("|")[0]; if (s.value === zApp.state.av.cz[g]) ovr.delete(s.dataset.mkAlb); else ovr.set(s.dataset.mkAlb, s.value); zApp.render(); return; }
			const k = e.target.closest && e.target.closest("select[data-cz]");
			if (k) { const ovr = zApp.state.av.czAlbum; for (const key of [...ovr.keys()]) if (key.startsWith(k.dataset.cz + "|")) ovr.delete(key); }
		}, true);
		// Audio and Video's slider: five stops, each a choice for every kind (Balanced is what the rows start at)
		const AVQ = [
			["Original", "Copied as they are. Unsupported files are still converted.", { lossless: "keep", lossy: "keep", books: "keep", menu: "mp3-192", video: "keep" }],
			["High", "Smaller. Sounds and looks the same.", { lossless: "ogg-256", lossy: "ogg-192", books: "ogg-96", menu: "mp3-192", video: "720p" }],
			["Balanced", "Much smaller. Sounds the same on the handheld.", { lossless: "ogg-256", lossy: "ogg-128", books: "ogg-48", menu: "mp3-192", video: "fit" }],
			["Small", "Smaller still. Some loss on headphones.", { lossless: "ogg-160", lossy: "ogg-96", books: "ogg-48", menu: "mp3-128", video: "fit" }],
			["Smallest", "Smallest. Some loss on the speaker.", { lossless: "ogg-96", lossy: "ogg-48", books: "ogg-48", menu: "ogg-96", video: "fit" }],
		];
		let avq = 2;
		w.zAVQ = AVQ; w.zAvq = (n) => { avq = n; };
		setInterval(() => {
			const av = d.getElementById("cz-av"), sh = av && av.querySelector(":scope > .sec-head");
			if (!sh) return;
			let g = d.getElementById("mk-czav-q");
			if (!g) {
				g = d.createElement("div"); g.className = "group mk-cza-q"; g.id = "mk-czav-q";
				g.innerHTML = `<h2 id="mk-czav-head">Audio and Video Quality <span class="sys-count" id="mk-czav-name"></span></h2>
					<input type="range" id="mk-czav-r" min="0" max="4" step="1" aria-label="Audio and Video Quality"><div class="quality-ticks mk-czav-ticks" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i></div>
					<div class="quality-ends" aria-hidden="true"><span>Smaller files</span><span>Better sound and video</span></div>
					<p class="mk-cza-desc" id="mk-czav-desc"></p>`;
				sh.after(g);
				g.querySelector("#mk-czav-r").addEventListener("input", (e) => { avq = 4 - e.target.value; zApp.state.av.czAlbum.clear(); Object.assign(zApp.state.av.cz, AVQ[avq][2]); zApp.render(); });
			}
			const c = zApp.state.av.cz, on = !c.copy;
			const mixed = Object.entries(AVQ[avq][2]).some(([k, v]) => c[k] !== v) || [...zApp.state.av.czAlbum].some(([k, v]) => v !== c[k.split("|")[0]]);
			g.classList.toggle("off", !on);
			const r = g.querySelector("#mk-czav-r"); r.disabled = !on; if (4 - r.value !== avq) r.value = 4 - avq;
			g.querySelectorAll(".mk-czav-ticks i").forEach((t, i) => t.classList.toggle("on", on && i === 4 - avq));
			const nm = !on ? "Original" : mixed ? "Custom" : AVQ[avq][0];
			const ne = g.querySelector("#mk-czav-name"); if (ne.textContent !== nm) ne.textContent = nm;
			const ds = !on ? "Copied as they are. Unsupported files are still converted." : mixed ? "Each kind has its own setting below." : AVQ[avq][1];
			const de = g.querySelector("#mk-czav-desc"); if (de.textContent !== ds) de.textContent = ds;
		}, 300);
		w.addEventListener("click", (e) => {
			const t = e.target.closest?.("#mk-cz-tabs [data-cz]"); if (!t || t.dataset.cz === czTab) return;
			const ks = CZ.map((c) => c.k), dir = ks.indexOf(t.dataset.cz) > ks.indexOf(czTab) ? 1 : -1;
			const sec = d.querySelector('section[data-step="compress"]'), olds = [...sec.querySelectorAll("[data-cz-tab]")].filter(shown);
			const ghosts = stillMo() ? [] : olds.map(picture);
			czTab = t.dataset.cz; czDraw();
			for (const [g, r, sc] of ghosts) { g.dataset.mkGhost = "1"; g.removeAttribute("data-cz-tab"); g.classList.remove("mk-cz-away"); sec.append(g); hold(g, sec, r, dir, sc, true); g.getAnimations()[0].finished.then(() => g.remove(), () => g.remove()); }
			if (!stillMo()) for (const k of [...sec.querySelectorAll("[data-cz-tab]")].filter(shown)) enter(k, dir, true);
		}, true);
	}
	// ---- the header: compact on Add Files, the larger one elsewhere; it animates between them
	{
		const hdr = d.querySelector("header.top"), track = d.querySelector("nav.track"), main = d.getElementById("main");
		// (where everything was in the last frame: the app changes the step's name before the step itself)
		const PARTS = ".lockup, .product, .sound-tg, .where > *";
		let seen = new Map(), seenH = 0, seenP = "";
		const keep = () => { if (!hdr.getAnimations({ subtree: true }).length) { seen = new Map([...hdr.querySelectorAll(PARTS)].map((e) => [e, e.getBoundingClientRect()])); seenH = hdr.getBoundingClientRect().height; seenP = getComputedStyle(track).paddingBottom; } w.requestAnimationFrame(keep); };
		w.requestAnimationFrame(keep);
		const setSmall = (on, still) => {
			if (d.body.classList.contains("mk-small") === on) return;
			const els = [...hdr.querySelectorAll(PARTS)].filter((e) => e.getClientRects().length);
			const from = new Map(els.map((e) => [e, seen.get(e) || e.getBoundingClientRect()])), h0 = seenH || hdr.getBoundingClientRect().height, p0 = seenP || getComputedStyle(track).paddingBottom;
			d.body.classList.toggle("mk-small", on);
			if (still || stillMo()) return;
			const D = { duration: 620, easing: SPRING };
			// the header's height and the step bar's spacing start from where they were, before the items are measured,
			// so each item's start is taken in the header as it is in the first frame (its items are centered in it)
			const h1 = hdr.getBoundingClientRect().height, p1 = getComputedStyle(track).paddingBottom;
			hdr.animate([{ height: h0 + "px" }, { height: h1 + "px" }], D);
			track.animate([{ paddingBottom: p0 }, { paddingBottom: p1 }], D);
			for (const e of els) {
				const a = from.get(e), b = e.getBoundingClientRect(); if (!b.height) continue;
				const k = a.height / b.height;
				e.animate([{ transformOrigin: "0 0", transform: `translate(${a.left - b.left}px, ${a.top - b.top}px) scale(${k})` }, { transformOrigin: "0 0", transform: "none" }], D);
			}
		};
		// (on every page)
		setSmall(true, true);
	}
	// ---- the status rings: a new one appears at the left and the others slide right; one that completes glows
	// and pulses twice (3.3 seconds), then shrinks to its short name ("Indexed", "Album art"); hovering gives the full words.
	// (kept in data-mk: the app sets each ring's class again on every draw)
	{
		const line = d.getElementById("status-line");
		const SHORT = { Indexed: "Files indexed" };
		const shortOf = (t) => { const a = t.split(" · ")[0].trim(); const m = a.match(/^(.*?)\s+\d/); const k = (m ? m[1] : a).replace(/[·:]\s*$/, "").trim(); return SHORT[k] || k; };
		// a knock passed along: the rings after this one (in the push's direction) jolt a few pixels, one after another
		const bump = (e, dir, wait = 0) => {
			if (stillMo()) return;
			const all = [...line.querySelectorAll(".st-job")], i = all.indexOf(e);
			all.slice(i + 1).forEach((x, n) => {
				const k = dir * 4 * Math.pow(0.6, n);
				x.animate([{ transform: "translateX(0)" }, { transform: `translateX(${k}px)`, offset: 0.3 }, { transform: `translateX(${-k * 0.35}px)`, offset: 0.65 }, { transform: "translateX(0)" }], { duration: 380, delay: wait + n * 70, easing: "ease-out", composite: "add" });
			});
		};
		// done: the full words scroll up and out, the short name scrolls in from below, and only then the ring narrows
		const shrink = (e) => {
			if (stillMo()) { e.dataset.mk = "min"; return; }
			const lab = e.querySelector(".st-label"), sh = e.querySelector(".mk-sts");
			e.style.width = e.getBoundingClientRect().width + "px"; e.style.overflow = "hidden";
			const up = lab.animate([{ transform: "none", opacity: 1 }, { transform: "translateY(-110%)", opacity: 0 }], { duration: 350, easing: "ease-in", fill: "forwards" });
			up.onfinish = () => {
				e.dataset.mk = "min"; up.cancel();
				// (it rises past its place a touch and springs back, as the rings do)
				const inn = sh.animate([{ transform: "translateY(110%)", opacity: 0 }, { transform: "none", opacity: 1 }], { duration: 600, easing: SPRING });
				inn.onfinish = inn.oncancel = () => {
					if (e.dataset.mk !== "min") { e.style.width = ""; e.style.overflow = ""; return; }
					widthEase(e, () => { e.style.width = ""; settle(e); }, 1000, SPRING, "visible"); bump(e, -1, 1000 * 0.3);
				};
			};
		};
		// hover: the full words, then the app's details (it sets them again on each draw, as a title its own code turns into the tip)
		const compose = (e) => {
			const full = e.querySelector(".st-label")?.textContent || "", cur = e.dataset.tip || "";
			if (cur && cur !== e.dataset.mkMine) e.dataset.mkTip = cur;
			const tip = e.dataset.mkTip || "", want = full + (tip && tip !== full ? "\n" + tip : "");
			e.dataset.mkMine = want; if (cur !== want) e.dataset.tip = want;
		};
		new MutationObserver((ms) => { for (const m of ms) if (m.target.classList?.contains("st-job")) compose(m.target); }).observe(line, { subtree: true, attributes: true, attributeFilter: ["data-tip"] });
		// new words in a ring (it completes, a count grows) ease its width from what was on screen; the rings after it follow
		const natural = new WeakMap(), easing = new WeakMap();
		new MutationObserver((ms) => {
			// only the rings whose own words changed; one just added is taken as it is
			const hit = new Set();
			for (const m of ms) {
				for (const n of m.addedNodes) if (n.nodeType === 1 && n.classList.contains("st-job") && !natural.has(n)) natural.set(n, n.getBoundingClientRect().width);
				const j = (m.target.nodeType === 1 ? m.target : m.target.parentElement)?.closest(".st-job"); if (j) hit.add(j);
			}
			for (const e of hit) {
				const run = easing.get(e), going = run && run.playState === "running";
				// (narrowing to its short name, or opening up again, is that animation's own: left alone)
				if (e.style.width || e.getAnimations().some((a) => a !== run && a.playState === "running" && a.effect?.getKeyframes?.().some((k) => "width" in k))) continue;
				const from = going ? e.getBoundingClientRect().width : natural.get(e);
				if (going) { easing.delete(e); run.cancel(); }
				const to = e.getBoundingClientRect().width; natural.set(e, to);
				if (from === undefined || Math.abs(from - to) < 1 || stillMo()) continue;
				// (widening: clipped, with a margin for the spring's small swing back; narrowing: nothing to clip)
				e.style.overflow = to > from ? "clip" : "visible";
				const an = e.animate([{ width: from + "px" }, { width: to + "px" }], { duration: 650, easing: SPRING });
				an.onfinish = an.oncancel = () => { if (easing.get(e) === an && !e.style.width) e.style.overflow = ""; };
				easing.set(e, an);
				bump(e, to > from ? 1 : -1, 650 * 0.3);
			}
		}).observe(line, { subtree: true, childList: true, characterData: true });
		const settle = (e) => natural.set(e, e.getBoundingClientRect().width);
		// a ring the app adds (at the end) goes first and grows from nothing, pushing the rest right (they never overlap)
		new MutationObserver((ms) => {
			const added = ms.flatMap((m) => [...m.addedNodes]).filter((n) => n.nodeType === 1 && n.classList.contains("st-job") && !n.dataset.mkFirst);
			for (const n of added) {
				n.dataset.mkFirst = "1"; line.querySelector(".st-job")?.before(n);
				// (its short name made now, hidden, so making it later doesn't touch a ring mid-animation)
				if (!n.querySelector(".mk-sts")) { const sh = d.createElement("span"); sh.className = "mk-sts"; n.querySelector(".st-label").after(sh); }
				if (stillMo()) continue;
				const to = n.getBoundingClientRect().width; n.style.overflow = "clip"; natural.set(n, to);
				const an = n.animate([{ width: "0px", marginRight: "-22px" }, { width: to + "px", marginRight: "0px" }], { duration: 650, easing: SPRING });
				an.onfinish = an.oncancel = () => { if (!n.style.width) n.style.overflow = ""; };
				bump(n, 1, 650 * 0.3);
			}
		}).observe(line, { childList: true });
		setInterval(() => {
			for (const e of line.querySelectorAll(".st-job")) {
				const done = e.classList.contains("is-done"), st = e.dataset.mk;
				if (!done) { if (st) { widthEase(e, () => { delete e.dataset.mk; settle(e); }, 650, SPRING, "clip"); bump(e, 1, 650 * 0.3); } continue; }
				if (!st) {
					e.dataset.mk = "glow";
					setTimeout(() => { if (e.dataset.mk === "glow" && e.isConnected) shrink(e); }, stillMo() ? 0 : 3300);
				}
				const full = e.querySelector(".st-label").textContent;
				let sh = e.querySelector(".mk-sts"); if (!sh) { sh = d.createElement("span"); sh.className = "mk-sts"; e.querySelector(".st-label").after(sh); }
				if (sh.textContent !== shortOf(full)) sh.textContent = shortOf(full);
				compose(e);
			}
		}, 200);
	}
	// ---- Artwork (its details too): a tab with its settings at the top and every item's artwork below; a choice
	// between matches is made in the item's row
	const DL_ICON = '<svg viewBox="0 0 16 16" width="15" height="15" aria-hidden="true"><path d="M8 2.5v8M4.6 7.4 8 10.8l3.4-3.4M3 13.5h10" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round"/></svg>';
	const mdlBusy = () => { const st = d.getElementById("mk-mstop"); return !!st && !st.hidden; };
	const mdlButton = (fb) => {
		const go = d.getElementById("mk-mgo"), busy = mdlBusy();
		const nGo = go ? +((go.textContent.match(/\((\d+)\)/) || [])[1] || 0) - choices().length : 0;
		const label = busy ? "Stop" : nGo > 0 ? `Download Missing (${nGo})` : "Download Missing";
		const ft = (busy ? '<svg viewBox="0 0 16 16" width="15" height="15" aria-hidden="true"><rect x="4" y="4" width="8" height="8" rx="1.5" fill="currentColor"/></svg>' : DL_ICON) + esc(label);
		if (fb.dataset.h !== ft) { const put = () => { fb.dataset.h = ft; fb.innerHTML = ft; }; if (!fb.dataset.h) put(); else widthEase(fb, put); }
		fb.disabled = !busy && (!go || go.disabled || nGo <= 0); fb.classList.add("mk-dlbtn");
		const tip = busy ? "Stop downloading" : fb.disabled ? "Nothing to download" : "Download the missing box art, album art, posters and details";
		if (fb.dataset.tip !== tip) fb.dataset.tip = tip;
	};
	const mdlClick = () => { const b = d.getElementById(mdlBusy() ? "mk-mstop" : "mk-mgo"); if (b && !b.disabled) b.click(); };
	// a box whose content changes grows or shrinks to its new height instead of jumping (none with reduced motion)
	const heightWatch = (el) => {
		// (its real height is measured with its own animation lifted for that moment: measured mid-animation, the
		// in-between height was taken for the real one, and the next update started from it, a jump)
		let last = el.getBoundingClientRect().height, an = null, target = last;
		new w.MutationObserver(() => {
			const running = an && an.playState === "running";
			const shown = running ? el.getBoundingClientRect().height : last;
			let at = 0, kf = null, opts = null;
			if (running) { at = an.currentTime; kf = an.effect.getKeyframes(); opts = an.effect.getTiming(); an.cancel(); }
			const now = el.getBoundingClientRect().height;
			if (running && Math.abs(now - target) <= 1) {
				// same place to go: carry on exactly where it was
				an = el.animate(kf, opts); an.currentTime = at; an.onfinish = () => { an = null; el.style.overflow = ""; };
			} else if (Math.abs(now - shown) > 1 && !stillMo() && el.offsetParent) {
				el.style.overflow = "hidden";
				an = el.animate([{ height: shown + "px" }, { height: now + "px" }], { duration: 380, easing: SPRING });
				an.onfinish = () => { an = null; el.style.overflow = ""; };
				target = now;
			} else { an = null; el.style.overflow = ""; target = now; }
			last = now;
		}).observe(el, { childList: true, subtree: true, characterData: true, attributes: true, attributeFilter: ["hidden", "class"] });
		// a window resize changes its height without a click: taken as it is, not animated
		w.addEventListener("resize", () => { if (!an) last = el.getBoundingClientRect().height; });
	};
	const mt = { filt: "all", open: new Set(), more: new Set() };
	// the Easy page's summary table: its rows fill in as the files are checked (the BIOS row turns red and gains its
	// "Missing for…" line, the count and its button at once, about 60 px). Each row eases to its new height, its colors
	// fade to the new ones, what appears in it fades in, and the table eases with it.
	{
		const SX = 'section[data-step="games"] .sx';
		const key = (r) => (r.children[1] || r).textContent.trim().slice(0, 24);
		const seen = new Map();
		const keep = () => {
			const list = d.querySelector(SX + " .sx-list");
			// (only rows drawn: in Advanced the table is hidden and every row measures 0, and back in Easy each eased open
			// from that, the table squashed and growing)
			if (list) for (const r of list.children) if (r.getClientRects().length && !r.getAnimations().some((x) => x.id === "mk-sxrow")) { const c = getComputedStyle(r); seen.set(key(r), { h: r.getBoundingClientRect().height, bg: c.backgroundColor, el: r }); }
			w.requestAnimationFrame(keep);
		};
		w.requestAnimationFrame(keep);
		// (watched from the page, not the list: the table can be drawn anew, list and all)
		const hook = () => {
			const sx = d.querySelector(SX); if (sx && !sx.dataset.mkWatch) { sx.dataset.mkWatch = "1"; heightWatch(sx); }
			const page = d.querySelector('section[data-step="games"]'); if (!page || page.dataset.mkSxWatch) return;
			page.dataset.mkSxWatch = "1";
			new w.MutationObserver((all) => {
				if (stillMo()) return;
				const list = d.querySelector(SX + " .sx-list"); if (!list) return;
				const ms = all.filter((m) => list.contains(m.target) || m.target.contains(list));
				// (the table redraws its rows: a row is matched to the one before it by its name)
				const rows = new Set(); for (const m of ms) { const t = m.target.nodeType === 1 ? m.target : m.target.parentElement; if (t === list || t.contains(list)) { for (const r of list.children) rows.add(r); continue; } const r = t && t.closest(".sx-row"); if (r && list.contains(r)) rows.add(r); }
				for (const r of rows) {
					const was = seen.get(key(r)); if (!was) continue;
					const h = r.getBoundingClientRect().height, bg = getComputedStyle(r).backgroundColor;
					const k0 = {}, k1 = {};
					if (Math.abs(h - was.h) > 1) { k0.height = was.h + "px"; k1.height = h + "px"; }
					if (bg !== was.bg) { k0.backgroundColor = was.bg; k1.backgroundColor = bg; }
					if (Object.keys(k0).length) { const ov = r.style.overflow; r.style.overflow = "hidden"; const an = r.animate([k0, k1], { id: "mk-sxrow", duration: 380, easing: "height" in k0 ? SPRING : "ease-out" }); an.onfinish = an.oncancel = () => { r.style.overflow = ov; }; }
				}
				// what appears inside a row that was already there fades in (its colors with it)
				for (const m of ms) {
					const t = m.target.nodeType === 1 ? m.target : m.target.parentElement; const r = t && t.closest(".sx-row"); if (!r) continue;
					const was = seen.get(key(r)); if (!was) continue;
					if (was.el !== r) { if (Math.abs(r.getBoundingClientRect().height - was.h) > 1) for (const c of r.children) if (c.textContent.trim() !== "") c.animate([{ opacity: 0.35 }, { opacity: 1 }], { duration: 300, easing: "ease-out" }); continue; }
					const fresh = m.type === "attributes" ? (m.target.hidden ? [] : [m.target]) : [...m.addedNodes].map((n) => n.nodeType === 1 ? n : n.parentElement);
					for (const n of fresh) if (n && n !== r && n.getClientRects().length) n.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 300, delay: 80, easing: "ease-out", fill: "backwards" });
				}
			}).observe(page, { subtree: true, childList: true, characterData: true, attributes: true, attributeFilter: ["hidden", "class"] });
		};
		setInterval(hook, 300);
	}

	const mItems = (card) => {
		const out = [];
		if (card) {
			for (const x of ((zApp.state.games.cardGames || []).map((x) => ({ name: x.name, tag: x.tag, art: !!x.art })))) out.push({ g: "games", id: "g" + x.name, name: x.name, sub: SN(x.tag), pic: x.art ? artOf(x.name, x.tag) : "", st: x.art ? "ok" : "miss", words: x.art ? "On your SD card" : "Missing", src: "" });
			for (const x of zApp.state.av.card) { const g = x.kind === "videos" ? "videos" : "albums"; let h = 0; for (const c of x.name) h = (h * 31 + c.charCodeAt(0)) % 7; const ok = h > 1;
				out.push({ g, id: g + x.name, name: x.name.replace(/\.[^.]+$/, ""), sub: { music: "Album", menu: "Menu Music", books: "Audiobook", videos: x.dir ? "TV show" : "Movie" }[x.kind] || "", pic: ok ? artOf(x.name, x.kind) : "", poster: g === "videos", st: ok ? "ok" : "miss", words: ok ? "On your SD card" : "Missing", src: "" }); }
			return out;
		}
		for (const x of (addable().map((x) => ({ name: x.name, tag: x.tag, st: zApp.artState(x, false) })))) {
			const [st, words, src] = { has: ["ok", "On your computer", "Your files"], got: ["ok", "Downloaded", "Free box art library"], regot: ["ok", "Downloaded", "Free box art library"], missing: ["miss", "Missing", ""], none: ["nf", "Not found", "Free box art library"], download: ["busy", "Downloading…", ""], replace: ["busy", "Downloading…", ""] }[x.st] || ["miss", "Missing", ""];
			out.push({ g: "games", id: "g" + x.name, name: x.name, sub: SN(x.tag), pic: st === "ok" ? artOf(x.name, x.tag) : "", st, words, src });
		}
		for (const a of albums()) {
			const s0 = artOfAlbum(a.name), [ar, al] = split(a.name), now = art.run && art.run.now === a.name;
			const [st, words, src] = now ? ["busy", "Looking up…", ""] : { tags: ["ok", "On your computer", "Your files"], dl: ["ok", "Downloaded", art.got.get(a.name) || ""], choose: ["choose", (RELEASES[a.name] || []).length + " matches", ""], notfound: ["nf", "Not found", ""], none: ["miss", "Missing", ""] }[s0];
			out.push({ g: "albums", id: "a" + a.name, name: al, sub: (a.k === "books" ? "Audiobook · " : "Album · ") + ar, pic: st === "ok" ? artOf(al, ar) : "", st, words, src, album: a.name });
		}
		for (const v of vidWhats()) {
			const pk = pickedOf(v), ms = matchesOf(v), one = oneMatch(v);
			const [st, words, src] = pk ? ["ok", "Downloaded", "TMDB"] : ms.length > 1 && !one ? ["choose", ms.length + " matches", ""] : one ? ["miss", "Missing", ""] : ["nf", "Not found", ""];
			out.push({ g: "videos", id: "v" + v.name, name: qOf(v), sub: pk ? (pk.tv ? "TV show" : "Movie") + " · " + pk.y : v.all.length > 1 ? v.all.length + " files" : "Video", pic: pk ? posterOf(pk) : "", poster: true, st, words, src, video: v });
		}
		return out;
	};
	const M_FILT = [["all", "All"], ["miss", "Missing"], ["choose", "Needs a choice"], ["dl", "Downloaded"]];
	const mIn = (f, r) => f === "all" || (f === "miss" ? r.st === "miss" || r.st === "nf" : f === "choose" ? r.st === "choose" : r.words === "Downloaded");
	const M_GROUP = { games: "Games · box art", albums: "Music and audiobooks · album art", videos: "Videos · posters and details" };
	const mChoices = (r) => r.album ? (RELEASES[r.album] || []).map((m) => { const [ar, al] = split(r.album); return { pic: relPic(r.album, m, artOf(al + " ".repeat(m.hue), ar)), t: m.t, sub: m.y + " · " + m.what, m }; })
		: r.video ? matchesOf(r.video).map((m) => ({ pic: posterOf(m), t: m.t, sub: m.y + " · " + (m.tv ? "TV show" : "Movie") + (m.by ? " · " + m.by : ""), m, poster: true })) : [];
	const mediaTab = () => {
		let v = d.getElementById("mk-media-view");
		const on = tabSel === "media" && !isEasy();
		const sr = d.getElementById("gt-search");
		if (!on) { if (v) v.hidden = true; return; }
		if (!v) {
			v = d.createElement("div"); v.id = "mk-media-view";
			v.innerHTML = '<div id="mk-mstrip"></div><section id="mk-mchoose"><div id="mk-mchead"></div><div id="mk-mcrun"></div><p class="mk-mnf" id="mk-mcnf"></p></section>';
			d.getElementById("gt-add-empty").after(v);
			// what a click opens or closes in them eases to its new height
			heightWatch(d.getElementById("mk-mchoose")); heightWatch(d.getElementById("mk-mstrip"));
			v.addEventListener("click", (e) => {
				const c = e.target.closest("[data-mc]");
				if (c) { const r = mItems(false).find((x) => x.id === c.dataset.row), ch = r && mChoices(r)[+c.dataset.mc]; if (!ch) return;
					if (r.album) { art.ask.delete(r.album); art.got.set(r.album, ch.m.src); art.pick.set(r.album, ch.m); picFor(ch.m.url, "album_art_get", "about:blank#" + ch.m.url); art.miss.delete(r.album); toast("Cover added: " + r.name); } else { applyNow(r.video, ch.m).then(() => mediaTab(), (err) => toast(String(err))); }
					mt.open.delete(r.id); mt.more.delete(r.id); return mediaTab(); }
				const mo = e.target.closest("[data-mmore]"); if (mo) { mt.more.add(mo.dataset.mmore); return mediaTab(); }
				if (e.target.closest("#mk-mcgo")) { pickAll(null, d.getElementById("mk-mcrun")); return mediaTab(); }
			});
		}
		v.hidden = false;
		const card = zApp.state.games.view === "card";
		// the settings at the top: the Media pane's table, inline (This computer only)
		const strip = d.getElementById("mk-mstrip"), mp = d.getElementById("media-pane");
		if (mp && mp.parentElement !== strip) strip.append(mp);
		// Compress: a menu on every kind of picture (album art and posters as box art); the menus say just the level
		if (mp && !mp.querySelector("[data-mkcz]")) {
			const src = mp.querySelector('.media-row select');
			for (const [rs, k, tip] of [[".mk-artrow", "album", "Album art copied at " + SAVE], [".mk-pstrow", "posters", "Video posters copied at " + SAVE]]) {
				const row = mp.querySelector(rs), fill = row && row.querySelector(".mk-fill");
				if (!src || !fill) continue;
				const sel = src.cloneNode(true); sel.removeAttribute("id"); sel.dataset.mkcz = k; sel.value = src.value; sel.dataset.say = tip;
				sel.setAttribute("aria-label", "Compress " + (k === "album" ? "album art" : "video posters"));
				fill.replaceWith(sel);
			}
		}
		if (mp) for (const e of mp.querySelectorAll("[data-mkcz][data-say]")) { const t = plainSave(e.dataset.say); if (e.dataset.tip !== t) e.dataset.tip = t; }
		if (mp) for (const o of mp.querySelectorAll(".media-row select option")) { const t = o.textContent.replace(/^Smaller · /, ""); if (o.textContent !== t) o.textContent = t; }
		// one row per kind: Media · On your computer · Missing · Download (its box) · Copy to SD card (its switch)
		if (mp && mp.querySelector(".mk-artrow") && !mp.dataset.rd) {
			mp.dataset.rd = "1";
			const cols = mp.querySelector(".media-cols");
			cols.querySelector(".media-what").textContent = "On your computer";
			const dh = d.createElement("span"); dh.className = "mk-dlc"; dh.textContent = "Download";
			const ch = d.createElement("span"); ch.className = "mk-cpc"; ch.textContent = "Copy to SD card";
			cols.querySelector(".mk-miss").after(dh); dh.after(ch);
			const DL = { covers: ["covers", "Box art: free box art library. No account needed."], album: ["album", "Album art: MusicBrainz and Cover Art Archive; audiobooks: Open Library. No account needed."], posters: ["posters", "Posters and details: TMDB. This product uses the TMDB API but is not endorsed or certified by TMDB."] };
			for (const r of mp.querySelectorAll(".media-row:not(.media-cols)")) {
				const sw = r.querySelector(".sw"), kind = r.classList.contains("mk-artrow") ? "album" : r.classList.contains("mk-pstrow") ? "posters" : sw && sw.dataset.media;
				const c = d.createElement("span"); c.className = "mk-dlc";
				if (DL[kind]) { c.innerHTML = `<input type="checkbox" data-mkdl="${DL[kind][0]}" aria-label="Download ${esc(r.querySelector(".media-name").textContent)}">`; c.dataset.tip = DL[kind][1]; }
				else { c.textContent = "Needs ScreenScraper"; c.classList.add("mk-dlno"); c.dataset.tip = "Downloads with a ScreenScraper sign-in, coming in a later version."; }
				r.querySelector(".mk-miss").after(c);
				const cp = d.createElement("span"); cp.className = "mk-cpc"; c.after(cp); if (sw) cp.append(sw);
			}
			// a row's box is the Download line's box for that kind
			mp.addEventListener("click", (e) => { const b = e.target.closest("[data-mkdl]"); if (!b) return; const o = mp.querySelector(`[data-dl="${b.dataset.mkdl}"]`); if (o) { o.click(); b.checked = o.checked; } });
		}
		if (mp) for (const b of mp.querySelectorAll("[data-mkdl]")) { const o = mp.querySelector(`[data-dl="${b.dataset.mkdl}"]`); if (o) { if (b.checked !== o.checked) b.checked = o.checked; if (b.disabled !== o.disabled) b.disabled = o.disabled; } }
		// what's still missing can download during the install instead (the first match where there are several)
		if (mp && !mp.querySelector("#mk-dlinst")) { const dw = mp.querySelector(".mk-dlwhat");
			if (dw) { const l = d.createElement("label"); l.className = "mk-dlinst"; l.dataset.tip = "Downloads the selected kinds that are still missing, first thing during the install. Where there are several matches and none was chosen, the first is used.";
				l.innerHTML = '<input type="checkbox" id="mk-dlinst"' + (w.__mkDlInstall ? " checked" : "") + '> Download missing artwork during install';
				l.querySelector("input").addEventListener("change", (e) => { w.__mkDlInstall = e.target.checked; }); dw.after(l); } }
		// Choose artwork: a line and a button; pressed, the choices come up here, one item at a time (‹ › to move),
		// where the picker used to open over the page
		const sec = d.getElementById("mk-mchoose"), hd = d.getElementById("mk-mchead"), run = d.getElementById("mk-mcrun");
		let html = "";
		const running = !!run.querySelector(".mk-lk");
		if (!card) {
			const items = mItems(false), n = choices().length, nf = items.filter((r) => r.st === "nf");
			html = `<h2 class="mk-mh">Choose artwork</h2>`;
			if (!running) html += n ? `<div class="mk-mcrow"><p>${n === 1 ? "1 item has" : n + " items have"} multiple matches.</p><button type="button" class="go" id="mk-mcgo">${n === 1 ? "Choose match…" : "Choose " + n + " matches…"}</button></div>` : `<p class="mk-mnone">No choices needed.</p>`;
			const nft = nf.length ? "Not found: " + nf.map((r) => r.name.replace(/\.(flac|mp3|m4a|ogg|wav|mp4|mkv|avi)$/i, "")).join(", ") : "";
			const ne = d.getElementById("mk-mcnf"); if (ne.textContent !== nft) ne.textContent = nft; ne.hidden = !nft;
		}
		sec.hidden = card;
		if (hd.dataset.h !== html) { hd.dataset.h = html; hd.innerHTML = html; }
	};
	const tabsDraw = () => {
		if (tabSel !== "bios" && tabSel !== "media") tabSel = zApp.state.av.kind === "audio" ? "av" : "games";
		w.__mkTab = tabSel;
		for (const [id, k] of [["src-files", "games"], ["src-av", "av"], ["src-bios", "bios"], ["src-media", "media"]]) {
			const t = d.getElementById(id); if (!t) continue;
			t.classList.toggle("mk-tabon", tabSel === k); t.setAttribute("aria-selected", tabSel === k);
			const tn = [...t.childNodes].find((n) => n.nodeType === 3 && n.textContent.trim());
			const name = { games: "Games", av: "Audio and Video", bios: "BIOS", media: "Artwork" }[k];
			if (tn && tn.textContent.trim() !== name) tn.textContent = name + " ";
			const tip = { games: "Your games", av: "Your music, audiobooks and videos", bios: "BIOS files your games need", media: "Box art, album art, posters and details" }[k];
			if (t.dataset.tip !== tip) t.dataset.tip = tip;
		}
		// Artwork: a tab again, after BIOS
		{ const m = d.getElementById("src-media"), bt = d.getElementById("src-bios"); if (m && bt && bt.nextElementSibling !== m) bt.after(m); if (m) m.classList.remove("mk-mediabtn"); }
		// the Games | Audio and Video buttons go: the tabs do it
		const lk = d.getElementById("list-kind"); if (lk && lk.style.display !== "none") lk.style.display = "none";
		// Folders (n): the added folders, on This computer's Games and Audio and Video lists
		const tools = d.getElementById("gt-tools"); if (!tools) return;
		let fb = d.getElementById("mk-folders");
		if (!fb) { fb = d.createElement("button"); fb.type = "button"; fb.id = "mk-folders"; fb.className = "src-btn mk-foldbtn";
			fb.onclick = (e) => { e.stopPropagation(); if (tabSel === "media") { mdlClick(); return; } const [tab, id] = tabSel === "av" ? ["src-av", "pop-av"] : tabSel === "bios" ? ["src-bios", "pop-bios"] : ["src-files", "pop-files"], p = d.getElementById(id); if (p && !p.hidden) { zApp.popClose(); return; } paneUnder(tab, id, fb, false); };
			let g = tools.querySelector('[data-view="card"]'); while (g && g.parentElement !== tools) g = g.parentElement; (g || tools.firstElementChild).after(fb); }
		fb.classList.toggle("mk-fboff", tabSel === "media"); fb.inert = tabSel === "media";
		if (tabSel === "media") { /* Download Missing is in the tab's settings */ }
		else {
		const n = tabSel === "av" ? (zApp.AV_KINDS.reduce((n, k) => n + zApp.state.av.paths[k].length, 0)) : zApp.state.games.paths.length;
		const ft = '<svg viewBox="0 0 16 16" width="15" height="15" aria-hidden="true"><path d="M1.8 4.2c0-.7.5-1.2 1.2-1.2h3l1.4 1.5h5.6c.7 0 1.2.5 1.2 1.2v6.4c0 .7-.5 1.2-1.2 1.2H3c-.7 0-1.2-.5-1.2-1.2z" fill="none" stroke="currentColor" stroke-width="1.3" stroke-linejoin="round"/><path d="M8 7v4M6 9h4" stroke="currentColor" stroke-width="1.3" stroke-linecap="round"/></svg>' + (tabSel === "bios" ? "Add BIOS folder" : tabSel === "av" ? "Add A/V folders" : "Add game folders");
		if (fb.dataset.h !== ft) { const first = !fb.dataset.h; const put = () => { fb.dataset.h = ft; fb.innerHTML = ft; }; if (first) put(); else { widthEase(fb, put); if (!stillMo()) { for (const c of fb.childNodes) if (c.nodeType === 1) c.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 300, easing: "ease-out" }); fb.animate([{ color: "transparent" }, { color: getComputedStyle(fb).color }], { duration: 300, easing: "ease-out" }); } } }
		const ftip = tabSel === "av" ? "Add or remove folders of music, audiobooks and videos" : tabSel === "bios" ? "Add a folder that has your BIOS files" : "Add or remove folders of games and BIOS files";
		if (fb.dataset.tip !== ftip) fb.dataset.tip = ftip;
		fb.disabled = false; fb.classList.remove("mk-dlbtn");
		}
		// always there, first in the row: adding folders works from any list
		fb.hidden = false;
		// on the BIOS tab, the games' list and its empty box step aside
		// (with no BIOS files found yet, the empty box stays, saying what to add: the BIOS list alone was a page with no way on)
		const noBios = tabSel === "bios" && !biosRows().length;
		for (const id of ["games-table", "card-table", "av-table", "gt-add-empty", "games-left", "skip-games", "games-status"]) { const el = d.getElementById(id); if (el) el.classList.toggle("mk-tabhide", (tabSel === "bios" && !(noBios && id === "gt-add-empty")) || tabSel === "media"); }
		// the search box and Filter fold away on the BIOS tab, and open again on the others
		for (const el of d.querySelectorAll("#gt-tools > #gt-search, #gt-tools > .mk-filter")) { el.classList.remove("mk-tabhide"); el.classList.toggle("mk-srchoff", tabSel === "bios" || tabSel === "media"); if (el.id === "gt-search") el.tabIndex = tabSel === "bios" || tabSel === "media" ? -1 : 0; }
		biosDraw(); mediaTab();
	};
	setInterval(onChange(tabsDraw), 200);
	// ---- an empty list: what to add, the two buttons, and dragging
	const EMPTY = {
		games: ["Add your games", "Choose the folders on your computer that have your games and BIOS files. Games are sorted by system."],
		av: ["Add your music, audiobooks and videos", "Choose the folders on your computer that have them. They're sorted by type."],
		bios: ["Add your BIOS files", "Choose the folders on your computer that have them. Each goes to the card's Bios folder."],
	};
	setInterval(() => {
		const box = d.getElementById("gt-add-empty"); if (!box || !box.getClientRects().length) return;
		const [h, sub] = EMPTY[tabSel === "bios" ? "bios" : zApp.state.av.kind === "audio" ? "av" : "games"] || EMPTY.games;
		const html = `<b>${h}</b><span class="drop-sub">${sub}</span><div class="sx-btns"><button type="button" class="go" data-mk-add>Add Folders…</button><button type="button" data-mk-add>Add Files…</button></div><span class="hint">Or drag folders here.</span><span id="drop-sub" hidden></span><span id="drop-hint" hidden></span>`;
		if (box.dataset.mk === html) return;
		const was = box.dataset.mk;
		box.dataset.mk = html;
		const hb = box.querySelector(":scope > b"), sb = box.querySelector(":scope > .drop-sub");
		// another tab's words in the same box: the old fade out, the new rise in, and the box's height eases between
		// them; the buttons stay where they are (the user, 2026-12-21)
		if (!was || !hb || !sb || stillMo()) { box.innerHTML = html; return; }
		const from = box.getBoundingClientRect().height;
		const out = [hb, sb].map((e) => e.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 120, easing: "ease-in", fill: "forwards" }));
		Promise.all(out.map((x) => x.finished)).then(() => {
			if (box.dataset.mk !== html) return;
			hb.textContent = h; sb.textContent = sub;
			for (const x of out) x.cancel();
			const to = box.getBoundingClientRect().height;
			if (Math.abs(to - from) >= 1) box.animate([{ height: from + "px" }, { height: to + "px" }], { duration: 420, easing: SPRING });
			for (const e of [hb, sb]) e.animate([{ opacity: 0, translate: "0 6px" }, { opacity: 1, translate: "0 0" }], { duration: 420, easing: SPRING });
		}, () => {});
	}, 200);
	// the footer with nothing added, and Review's tooltip
	setInterval(onChange(() => {
		const nx = d.getElementById("next"); if (!nx) return;
		const tip = nx.disabled && state.step === "games" ? "Add files first" : nx.dataset.nextTip || ""; if ((nx.dataset.tip || "") !== tip) { if (tip) nx.dataset.tip = tip; else delete nx.dataset.tip; }
	}), 300);
	d.addEventListener("click", (e) => { const b = e.target.closest && e.target.closest("[data-mk-add]"); if (b) { e.preventDefault(); addPick(/Folders/.test(b.textContent)); } }, true);
	// ---- which list this is: the buttons say it, and a line above the list
	// on switching lists, the line glows white, then keeps a gentle pulse
	const noteGlow = (n) => {
		if (w.matchMedia("(prefers-reduced-motion: reduce)").matches) return;
		// (only its own glow ended: the line's width may be easing at the same time)
		n.getAnimations().forEach((x) => { if (x.id === "mk-glow") x.cancel(); });
		const hi = "color-mix(in srgb, var(--text) 18%, transparent)", lo = "color-mix(in srgb, var(--text) 7%, transparent)";
		const a = n.animate([
			{ color: "var(--text)", backgroundColor: hi, boxShadow: "0 0 14px " + hi },
			{ color: "var(--text-soft)", backgroundColor: lo, boxShadow: "0 0 6px " + lo },
		], { id: "mk-glow",  duration: 900, easing: "ease-out", fill: "forwards" });
		a.onfinish = () => {
			if (!n.isConnected) return;
			a.cancel();
			n.animate([
				{ color: "var(--text-soft)", backgroundColor: lo, boxShadow: "0 0 6px " + lo },
				{ color: "var(--text-dim)", backgroundColor: "transparent", boxShadow: "0 0 0 transparent" },
			], { id: "mk-glow", duration: 1400, easing: "ease-in-out", direction: "alternate", iterations: Infinity });
		};
	};
	// the line's words wider than the room it has: cut short with …
	{ const tight = () => { const n = d.getElementById("mk-viewnote"); if (n && !n.classList.contains("mk-swapping")) { const room = n.parentElement ? n.parentElement.clientWidth - [...n.parentElement.children].filter((x) => x !== n && x.getClientRects().length).reduce((a, x) => a + x.getBoundingClientRect().width, 0) - 12 : Infinity; const r = d.createRange(); r.selectNodeContents(n); n.classList.toggle("mk-tight", r.getBoundingClientRect().width + 12 > room); } w.requestAnimationFrame(tight); }; w.requestAnimationFrame(tight); }
	const VIEWNOTE = () => ({ add: w.zMigPick ? w.zMigPick() : "Choose files to copy. Nothing is copied until " + CLICK + ".", card: "Manage files on your SD card. Nothing changes until " + CLICK + "." });
	setInterval(() => {
		// during a migration each side named for what it lists (migration.js, zMigViews): the old card, its backup or a
		// folder | the new card, which isn't there on a New Install (erased first). A long name is cut short with …, the
		// whole of it, and the reader, on hover
		const mv = w.zMigViews ? w.zMigViews() : null;
		for (const [v, t, tip] of mv ? [["add", mv.add, mv.tipAdd], ["card", mv.card, mv.tipCard]] : [["add", "This computer", ""], ["card", "Manage SD card", ""]]) {
			const b = d.querySelector(`#gt-tools [data-view="${v}"]`); if (!b) continue;
			if (b.hidden !== !t) b.hidden = !t;
			if (!t) { if (v === "card" && zApp.state.games.view === "card") { zApp.state.games.view = "add"; zApp.render(); } continue; }
			let nm = b.querySelector(":scope > .mk-vname");
			if (!nm) { nm = d.createElement("span"); nm.className = "mk-vname"; for (const n of [...b.childNodes]) if (n.nodeType === 3 && n.textContent.trim()) n.remove(); b.prepend(nm); }
			if (nm.textContent !== t) nm.textContent = t;
			// (the app's tooltips keep a title in data-tip: the plain one kept from before, put back after)
			if (!("mkTip0" in b.dataset)) b.dataset.mkTip0 = b.dataset.tip || b.title || "";
			const want = tip || b.dataset.mkTip0;
			if (b.dataset.tip !== want) { b.dataset.tip = want; b.removeAttribute("title"); }
		}
		const tools = d.getElementById("gt-tools"); if (!tools || tools.hidden) return;
		let n = d.getElementById("mk-viewnote");
		const srow = d.getElementById("src-row");
		if (!n) { n = d.createElement("p"); n.id = "mk-viewnote"; }
		// the toolbar (views, Folders, search, Filter, Undo) just above the tabs, the line above it
		if (srow && tools.nextElementSibling !== srow) srow.before(tools);
		// the line and the free space share a row, above the toolbar
		let nr = d.getElementById("mk-noterow");
		if (!nr) { nr = d.createElement("div"); nr.id = "mk-noterow"; }
		if (nr.nextElementSibling !== tools) tools.before(nr);
		if (n.parentElement !== nr) nr.prepend(n);
		const fr = d.getElementById("gt-free"); if (fr && fr.parentElement !== nr) nr.append(fr);
		const t = (typeof tabSel !== "undefined" && tabSel === "bios" ? { add: "BIOS files your games need. Selected files are copied at " + SAVE + ".", card: "BIOS files on your SD card." } : typeof tabSel !== "undefined" && tabSel === "media" ? { add: "Artwork and details for the files you add. Downloads are copied to your SD card.", card: "Artwork on your SD card." } : VIEWNOTE())[zApp.state.games.view] || "";
		if (n.dataset.text !== t) { const was = n.dataset.text; textSwap(n, t); if (was) noteGlow(n); }
	}, 200);
	// ---- compressing what's on the card: the Compression page's settings, chosen per item; made after Review
	const CMPK = { music: 128, menu: 128, books: 48, videos: 1000 };
	const CMPN = { music: "128 kbps MP3", menu: "128 kbps MP3", books: "48 kbps M4B", videos: "1000 kbps MP4" };
	let cmpCard = {};
	const cmpAfter = (k, b) => Math.round(b * CMPK[k] / KBPS[k]);
	const cmpFiles = (k, name) => { const it = (zApp.state.av.card || []).find((y) => y.kind === k && y.name === name); return it && it.dir ? filesOf(k, name, it).map((f) => f[0]) : []; };
	const cmpState = (ck) => {
		const p = ck.split("\n");
		if (cmpOn(ck)) return "all";
		if (p.length === 2) { const fs = cmpFiles(p[0], p[1]); if (fs.some((f) => cmpCard[ck + "\n" + f])) return "some"; }
		return null;
	};
	// SD card changes waiting for Save to Card (defined once what it counts exists), counted as Review counts them:
	// each delete, rename, new folder, move, item compressed and file with changed tags
	// a tag entry as tags_write takes it: changed fields ("" removes one), a removed cover; a match's poster
	const tagSet = (e) => {
		const set = {};
		for (const [f, v] of Object.entries(e || {})) if (!["tmdb", "cover", "coverPath", "coverData"].includes(f)) set[TAGKEY[f] || f] = v === "" || v == null ? null : String(v);
		return set;
	};
	const posterOf2 = (e) => e && e.tmdb && e.tmdb.url ? picPath.get(e.tmdb.url) || null : null;
	w.avExtras = (p) => {
		const e = tags.add[p.key], out = {}, set = tagSet(e);
		if (Object.keys(set).length && !/\.(mkv|avi|mid|midi)$/i.test(p.path)) out.tags = set;
		if (p.kind === "music" || p.kind === "books") {
			const m = art.got.has(p.item) ? relOf(p.item) : null;
			if (m && picPath.get(m.url)) out.cover = { path: picPath.get(m.url) };
		}
		if (e && e.cover === "none") out.cover = { path: null };
		if (e && e.cover === "pick" && e.coverPath) out.cover = { path: e.coverPath };
		if (p.kind === "videos" && posterOf2(e)) out.poster = posterOf2(e);
		return out;
	};
	// the card's files' tags (Card view): written in place, at Save to Card
	const tagsRun = async (view) => {
		if (view !== "card") return;
		for (const [id, e] of Object.entries(tags.card)) {
			const [, k, name, ...file] = id.split("\n"), path = cardBase(k) + name + (file.length ? "/" + file.join("\n") : "");
			const set = tagSet(e), cover = e.cover === "none" ? { path: null } : e.cover === "pick" && e.coverPath ? { path: e.coverPath } : null;
			if (Object.keys(set).length || cover) await zApp.invoke("tags_write", { path, set, cover });
		}
	};
	// at Save to Card, before the copy (app.js's begin): every change in the order made, then the tags the card's files were given
	w.zFreed = () => cardOps.reduce((m, x) => m + (x.op === "delete" ? x.b || 0 : 0), 0) + zApp.cardStage.reduce((n, x) => n + (/^Delete/.test(x.line) ? x.bytes || 0 : 0), 0);
	w.cardOpsCount = () => cardOps.filter((x) => x.real).length + cardMv.length + Object.keys(tags.card).length;
	w.cardOpsRun = async () => {
		const card = zApp.selected();
		const ops = [...cardOps, ...cardMv].filter((x) => x.real).sort((a, b) => a.seq - b.seq).map((x) => x.real);
		if (ops.length) {
			const res = await zApp.invoke("card_apply_changes", { card: card.id, ops });
			const bad = res.find((r) => !r.done);
			if (bad) throw new Error(bad.what + ": " + (bad.error || "not done"));
		}
		await tagsRun("card");
		cardOps = []; cardMv = []; mvForget("card"); tags.card = {}; fileCache.clear();
	};
	w.__mkPending = () => cardOps.length + Object.keys(mvMarks.card).length + cmpEntries().length + Object.keys(tags.card).length + zApp.cardStage.length + (zApp.soundLine() ? 1 : 0);

	// ---- SD card changes waiting for Save to Card: the footer's count, beside its note, opens their list above the footer;
	// each change with its own Revert, and Revert All (the user, 2026-12-20). Each Revert is one step of the card's undo history
	{
		const cap = (t) => t.charAt(0).toUpperCase() + t.slice(1);
		const nb = d.getElementById("pending-n"), foot = d.getElementById("bottom");
		// the count as it shows: in the footer's marquee line (marquee.js), the first copy there
		const shownCount = () => d.querySelector('.mq [data-mq-of="pending-n"]:not([tabindex="-1"])') || nb;
		// the card's files (Audio and Video: deletes, renames, new folders, moves) are one tree, each change made on the
		// ones before it: a step of the history that made one, still waiting, is a line; its Revert puts the files back as
		// they were before it, and so takes every later file change with it (the user's choice). Read once per step
		const made = new WeakMap();
		const madeBy = (e) => {
			if (!made.has(e)) {
				const b = JSON.parse(e.before), a = JSON.parse(e.after), had = new Set([...(b.x || []), ...(b.v || [])].map((y) => y.seq));
				const add = [...(a.x || []), ...(a.v || [])].filter((y) => !had.has(y.seq));
				made.set(e, { seqs: add.map((y) => y.seq), one: add.length === 1 ? (a.x || []).find((y) => y.seq === add[0].seq) : null });
			}
			return made.get(e);
		};
		const opText = (x) => x.op === "delete" ? "Delete “" + x.from + "” · " + size(x.b) : x.op === "rename" ? "Rename “" + x.from + "” to “" + x.to + "”" : "New folder “" + x.to + "” in " + x.in;
		const treeLines = () => {
			const now = new Set([...cardOps, ...cardMv].map((y) => y.seq)), out = [];
			hist.card.u.forEach((e) => {
				const m = madeBy(e);
				if (m.seqs.some((q) => now.has(q))) out.push({ k: "tree", e, text: m.one ? opText(m.one) : cap(e.label) });
			});
			return out;
		};
		// an item's tags and compression need the item: gone once its file change is taken back (a folder's name put back, a move undone)
		const hasItem = (k, name, file) => {
			const it = (zApp.state.av.card || []).find((y) => y.kind === k && y.name === name);
			if (!it) return false;
			if (file == null || !it.dir) return true;
			const fs = fileCache.get(k + "\n" + name);
			return !fs || fs.some((f) => f[0] === file);
		};
		const revertTree = (e, later) => {
			record("card", "revert " + lc(e.label) + (later ? " and " + (later === 1 ? "1 later change" : later + " later changes") : ""), () => {
				const now = JSON.parse(snap("card")), was = JSON.parse(e.before);
				load("card", JSON.stringify({ ...now, c: was.c, f: was.f, m: was.m, o: was.o, x: was.x, v: was.v }));
				for (const id of Object.keys(tags.card)) { const [, k, name, ...file] = id.split("\n"); if (!hasItem(k, name, file.length ? file.join("\n") : null)) delete tags.card[id]; }
				for (const ck of Object.keys(cmpCard)) { const [k, name, file] = ck.split("\n"); if (!hasItem(k, name, file)) delete cmpCard[ck]; }
			});
		};
		// every change waiting, in kinds: the games' (their sheets, BIOS files), the card's files, their tags, their
		// compression, the sound fix found
		const lines = () => {
			const out = zApp.cardStage.map((c, i) => ({ k: "stage", c, i, text: c.line }));
			out.push(...treeLines());
			for (const id of Object.keys(tags.card)) { const [, , name, ...file] = id.split("\n"); out.push({ k: "tags", id, text: "Change the tags of “" + (file.length ? file.join("\n") : name) + "”" }); }
			for (const ck of Object.keys(cmpCard)) { const [k, name, file] = ck.split("\n"); if (hasItem(k, name, file)) out.push({ k: "cmp", ck, text: "Compress “" + (file || name) + "”" }); }
			const sl = zApp.soundLine();
			if (sl) out.push({ k: "sound", text: sl });
			return out;
		};
		const revert = (x, all) => {
			if (x.k === "stage") {
				// the waiting game changes as they'd be without it: a delete brings its game back, a rename its name (app.js, cardWaitLoad)
				zApp.cardChange("Revert " + lc(x.text), () => {
					const o = w.cardWaitSnap(), c = o.s[x.i], key = c.key;
					o.s.splice(x.i, 1);
					if (c.call[0] === "card_delete") o.del = o.del.filter((q) => q !== key);
					if (c.call[0] === "card_rename") { o.ren = o.ren.filter(([q]) => q !== key); o.to = o.to.filter(([q]) => q !== key); }
					w.cardWaitLoad(o);
				});
			} else if (x.k === "tree") revertTree(x.e, all.filter((y) => y.k === "tree" && hist.card.u.indexOf(y.e) > hist.card.u.indexOf(x.e)).length);
			else if (x.k === "tags") record("card", "revert " + lc(x.text), () => { delete tags.card[x.id]; });
			else if (x.k === "cmp") record("card", "revert " + lc(x.text), () => { delete cmpCard[x.ck]; });
			else if (x.k === "sound") zApp.cardChange("Revert " + lc(x.text), () => { const o = w.cardWaitSnap(); o.noSound = true; w.cardWaitLoad(o); });
			redrawCard();
			zApp.render();
		};
		const revertAll = () => {
			const all = lines();
			if (!all.length) return;
			zApp.cardChange("Revert " + (all.length === 1 ? "1 change" : all.length + " changes") + " to the SD card", () => {
				const tree = all.find((y) => y.k === "tree");
				if (tree) revertTree(tree.e, 0);
				const o = w.cardWaitSnap(), dels = o.s.filter((c) => c.call[0] === "card_delete").map((c) => c.key), rens = new Set(o.s.filter((c) => c.call[0] === "card_rename").map((c) => c.key));
				o.s = [];
				o.del = o.del.filter((q) => !dels.includes(q));
				o.ren = o.ren.filter(([q]) => !rens.has(q)); o.to = o.to.filter(([q]) => !rens.has(q));
				if (zApp.soundLine()) o.noSound = true;
				w.cardWaitLoad(o);
				tags.card = {};
				cmpCard = {};
			});
			redrawCard();
			zApp.render();
		};

		// the panel: above the footer, its left edge at the count's; opens and closes, and changes its size, on the spring
		const pop = d.createElement("div");
		pop.className = "pending-pop"; pop.id = "pending-pop";
		pop.setAttribute("role", "dialog"); pop.setAttribute("aria-label", "Changes to the SD card");
		pop.innerHTML = '<div class="pending-head"><p class="pending-say"></p><button type="button" class="link pending-all">Revert All</button></div><ul class="pending-list"></ul>';
		pop.inert = true;
		d.body.append(pop);
		const say = pop.querySelector(".pending-say"), list = pop.querySelector(".pending-list");
		let open = false, shown = [];
		const setOpen = (v) => {
			open = v;
			pop.classList.toggle("on", open);
			pop.inert = !open;
			nb.setAttribute("aria-expanded", String(open));
			if (open) draw();
		};
		const draw = () => {
			const all = zApp.state.step === "games" && zApp.state.screen === "main" ? lines() : [];
			const n = all.length, t = n ? (n === 1 ? "1 SD card change waiting" : n + " SD card changes waiting") : "";
			if (nb.textContent !== t) nb.textContent = t;
			nb.hidden = !n;
			if (!n) { if (open) setOpen(false); shown = []; return; }
			const st = (n === 1 ? "1 change to the SD card. It's" : n + " changes to the SD card. They're") + " made at " + SAVE + ".";
			if (say.dataset.t !== st) { say.dataset.t = st; sayText(say, st); }
			shown = all;
			// (a file change's Revert names the later ones it takes with it)
			const trees = all.filter((y) => y.k === "tree");
			const key = JSON.stringify(all.map((x) => x.text));
			if (list.dataset.key !== key) {
				const h0 = open ? pop.offsetHeight : 0;
				list.dataset.key = key;
				list.replaceChildren(...all.map((x, i) => {
					const li = d.createElement("li"), sp = d.createElement("span"), b = d.createElement("button");
					sp.textContent = x.text; sp.title = x.text;
					const later = x.k === "tree" ? trees.slice(trees.indexOf(x) + 1) : [];
					b.type = "button"; b.className = "link"; b.dataset.rv = i; b.textContent = "Revert";
					b.setAttribute("aria-label", "Revert " + lc(x.text));
					if (later.length) b.dataset.tip = "Also reverts " + (later.length === 1 ? "1 later change" : later.length + " later changes") + ": " + later.map((y) => y.text).join(", ");
					li.append(sp, b);
					return li;
				}));
				const h1 = pop.offsetHeight;
				if (h0 && h0 !== h1 && !stillMo()) pop.animate([{ height: h0 + "px", overflow: "clip" }, { height: h1 + "px", overflow: "clip" }], { duration: 420, easing: SPRING });
			}
			if (!open) return;
			// (at the count as it shows: its copy in the footer's marquee line, marquee.js)
			const fr = foot.getBoundingClientRect(), x = shownCount().getBoundingClientRect().left - 12;
			pop.style.left = Math.max(12, Math.min(x, w.innerWidth - pop.offsetWidth - 12)) + "px";
			pop.style.bottom = (w.innerHeight - fr.top + 8) + "px";
		};
		nb.addEventListener("click", (e) => { e.stopPropagation(); setOpen(!open); });
		list.addEventListener("click", (e) => { const b = e.target.closest("[data-rv]"); if (b && shown[+b.dataset.rv]) revert(shown[+b.dataset.rv], shown); });
		pop.querySelector(".pending-all").addEventListener("click", revertAll);
		// (by where the click began: a Revert redraws its line, so its button has left the panel by the time this runs)
		d.addEventListener("click", (e) => { const p = e.composedPath(); if (open && !p.includes(pop) && !p.includes(nb)) setOpen(false); });
		d.addEventListener("keydown", (e) => { if (open && e.key === "Escape") { e.stopPropagation(); setOpen(false); shownCount().focus(); } }, true);
		w.addEventListener("resize", draw);
		setInterval(draw, 400);
		w.__mkPendingDraw = draw;
	}

	const cmpSet = (ck, on) => {
		const p = ck.split("\n"), ik = p[0] + "\n" + p[1], fs = cmpFiles(p[0], p[1]);
		if (p.length === 2) { for (const f of fs) delete cmpCard[ik + "\n" + f]; if (on) cmpCard[ik] = true; else delete cmpCard[ik]; return; }
		if (on) { cmpCard[ck] = true; if (fs.length && fs.every((f) => cmpCard[ik + "\n" + f])) cmpSet(ik, true); return; }
		if (cmpCard[ik]) { delete cmpCard[ik]; for (const f of fs) cmpCard[ik + "\n" + f] = true; }
		delete cmpCard[ck];
	};
	const cmpApply = (cks, on, label) => {
		record("card", (on ? "Turn on compression for " : "Do not compress ") + label, () => { for (const ck of cks) cmpSet(ck, on); });
		redrawCard();
	};
	const ckOf = (x) => x.k + "\n" + x.name + (x.type === "cfile" ? "\n" + x.file : "");
	const cmpOn = (ck) => { const p = ck.split("\n"); return !!(cmpCard[ck] || (p.length === 3 && cmpCard[p[0] + "\n" + p[1]])); };
	const onlyCopy = (k, name) => onComputer(k, name) !== "Yes";
	const cardCells = (row, k, bytes, name, ck) => {
		for (const c of row.querySelectorAll(".mk-cc")) c.remove();
		const add = (cls, col, text) => { const c = d.createElement("span"); c.className = "mk-cc " + cls; c.style.gridColumn = col; c.textContent = text; row.append(c); };
		add("num mk-lq", "4", hms(lenOf(k, bytes)));
		add("num mk-lq mk-lqq", "5", KBPS[k] + " kbps");
		if (ck) {
			const st = cmpState(ck), a = cmpAfter(k, bytes), nm = ck.split("\n")[1];
			const c = d.createElement("span"); c.className = "mk-cc mk-cmpc" + (st ? " on" : ""); c.style.gridColumn = "7";
			c.innerHTML = (onlyCopy(k, nm) ? '<span class="mk-cmpwarn" data-tip="Not backed up. Compressing cannot be undone.">⚠</span>' : "")
				+ `<label class="mk-cmpbox"><input type="checkbox" data-ck="${esc(ck)}" aria-label="Compress ${esc(ck.split("\n").pop())}"></label><span class="num">${size(a)}</span>`;
			const box = c.querySelector("input"); box.checked = st === "all"; box.indeterminate = st === "some";
			c.dataset.tip = st === "all" ? "Will be compressed to " + size(a) : "Compress to " + size(a) + " (" + CMPN[k] + ")";
			row.append(c);
		} else add("num same", "7", "—");
		if (name !== null) { const o = onComputer(k, name); add(o === "Yes" ? "same" : "new", "8", o); const c = row.querySelector(".mk-cc:last-child"); c.dataset.tip = o === "Yes" ? "Found in your added folders" : "Not found in your added folders"; }
	};
	const cardHead = () => {
		const head = d.querySelector("#av-table .gt-head");
		if (!head || head.querySelector(".mk-ch")) return;
		for (const [col, t, num] of [["4", "Length", 1], ["5", "Quality", 1]]) {
			const c = d.createElement("button"); c.type = "button"; c.dataset.avsort = t === "Length" ? "len" : "q"; c.title = "Sort by " + t.toLowerCase(); c.className = "gt-sort mk-ch mk-lq" + (t === "Quality" ? " mk-lqq" : "") + (num ? " gt-num" : ""); c.style.gridColumn = col; c.textContent = t; head.append(c);
		}
	};
	setInterval(cardHead, 300);
	const compCells = () => {
		if (zApp.state.games.view === "card") return;
		for (const row of d.querySelectorAll("#av-body .av-item[data-av-item], #av-body .av-track[data-av-track]")) {
			if (row.querySelector(".mk-cc")) continue;
			w.__row = row.dataset.avItem || row.dataset.avTrack;
			const f = ((() => {
				const id = window.__row.split("\n"), k = id[0], it = zApp.avItems(k).find((x) => x.source === id[1] && x.name === id[2]);
				if (!it) return null;
				const tr = id.length > 3 ? it.tracks.filter((t) => t.rel === id.slice(3).join("\n")) : it.tracks;
				// (an old card's video, not read yet: its length and bitrate not known)
				const q = (t) => t.unread ? "Unknown" : t.lossless ? "Lossless" : (t.kbps || 256) + " kbps";
				const qs = [...new Set(tr.map(q))];
				return { secs: tr.some((t) => t.unread) ? null : tr.reduce((m, t) => m + t.bytes * 8 / ((t.kbps || (t.lossless ? 900 : 256)) * 1000), 0), q: qs.length === 1 ? qs[0] : "Mixed" };
			})());
			if (!f) continue;
			for (const [col, text] of [["4", f.secs == null ? "Unknown" : hms(f.secs)], ["5", f.q]]) { const c = d.createElement("span"); c.className = "mk-cc num mk-lq" + (col === "5" ? " mk-lqq" : ""); c.style.gridColumn = col; c.textContent = text; row.append(c); }
		}
	};
	setInterval(compCells, 300);
	// the last column's name, as the list shows
	setInterval(() => { const h = d.getElementById("av-h-card"); if (h) h.textContent = zApp.state.games.view === "card" ? "Backed up" : "On card"; }, 300);
	const fileCache = new Map();
	// a card folder's files: the app reads them from the card (card_av_files), once, then draws again
	const filesOf = (k, name, item) => {
		const key = k + "\n" + name;
		if (!fileCache.has(key)) {
			if (DEMO) fileCache.set(key, cardFiles(k, name, item.files, item.bytes));
			else {
				fileCache.set(key, []);
				const card = zApp.selected();
				if (card) zApp.invoke("card_av_files", { card: card.id, kind: k, folder: name }).then((fs) => {
					if (fileCache.get(key) && fileCache.get(key).length) return;
					fileCache.set(key, fs.map((f) => [f.name, String(f.ext || f.name.split(".").pop()).toUpperCase(), f.bytes, f.secs || 0, f.lossless ? null : f.kbps || 0]));
					for (const r of d.querySelectorAll("#av-body .av-item")) delete r.dataset.mk;
					zApp.render();
					refreshInfo();
				}, (err) => toast(String(err)));
			}
		}
		return fileCache.get(key);
	};
	w.__mkFiles = { filesOf, fileCache };
	// search reaches inside the card's folders: a folder whose files match shows, open, with just those files
	const fq = () => (zApp.state.games.search || "").trim().toLowerCase();
	window.__mkFileHitFrom = (x, q) => w.__mkFileHit(x, q);
	w.__mkFileHit = (x, q) => !!x.dir && filesOf(x.kind, x.name, x).some(([f]) => f.toLowerCase().includes(q));
	const cardRows = () => {
		if (zApp.state.games.view !== "card" || zApp.state.av.kind !== "audio") return;
		for (const row of d.querySelectorAll("#av-body .av-item:not(.mk-file)")) {
			if (row.dataset.mk) continue;
			const tick = row.querySelector("[data-av-ctick]");
			if (!tick) continue;
			const [k, name] = tick.dataset.avCtick.split("\n");
			const item = (zApp.state.av.card || []).find((x) => x.kind === k && x.name === name);
			if (!item) { row.dataset.mk = "1"; continue; }
			// a file on its own: at an album's level, with its type, length and quality
			if (!item.dir) {
				row.dataset.mk = "1"; row.classList.add("mk-single");
				const ext = name.split(".").pop().toUpperCase();
				row.querySelector(".gt-type").innerHTML = `<span class="gt-ext">${esc(ext)}</span>`;
				cardCells(row, k, item.bytes, name, k + "\n" + name);
				const c = row.querySelector(".gt-count"); if (c) c.remove();
				const st = row.querySelector(".gt-name > .mk-avst"); if (st) st.remove();
				if (!row.querySelector(".mk-lplay")) row.querySelector(".gt-title").before(playBtn(k, "card\n" + k + "\n" + name, cardBase(k) + name, ext, name));
				continue;
			}
			row.dataset.mk = "1";
			const key = k + "\n" + name;
			const nm = row.querySelector(".gt-name");
			const chev = d.createElement("span");
			chev.className = "gt-discs" + (cardOpen.has(key) ? " open" : "");
			chev.textContent = "›";
			nm.prepend(chev);
			nm.style.cursor = "pointer";
			row.querySelector(".gt-type").innerHTML = `<span class="gt-ext">${k === "videos" ? "MP4" : k === "books" ? "M4B" : "MP3"}</span>`;
			cardCells(row, k, item.bytes, name, key);
			nm.addEventListener("click", (e) => {
				if (e.target.closest("input, button")) return;
				if (cardOpen.has(key)) cardOpen.delete(key); else cardOpen.add(key);
				chev.classList.toggle("open", cardOpen.has(key));
				showFiles(row, k, name, item);
			});
			showFiles(row, k, name, item);
		}
	};
	// a folder's files under its row while it's open (the list draws itself
	// again when a song starts or stops: they're put back)
	const showFiles = (row, k, name, item) => {
		const key = k + "\n" + name;
		let n = row.nextElementSibling;
		while (n && n.classList.contains("mk-file")) { const x = n.nextElementSibling; n.remove(); n = x; }
		const q = fq(), byFile = q && !name.toLowerCase().includes(q);
		{ const ch = row.querySelector(".gt-discs"); if (ch) ch.classList.toggle("open", cardOpen.has(key) || !!byFile); }
		if (!cardOpen.has(key) && !byFile) return;
		const playing = (zApp.state.av.play && zApp.state.av.play.id);
		let after = row;
		for (const [f, ext, b] of filesOf(k, name, item).filter(([f]) => !byFile || f.toLowerCase().includes(q))) {
			const id = "card\n" + key + "\n" + f, path = cardBase(k) + name + "/" + f;
			const r = d.createElement("div");
			r.className = "gt-row gt-game av-track mk-file" + (playing === id ? " playing" : "");
			r.dataset.avTrack = id;
			r.style.setProperty("--sys", row.style.getPropertyValue("--sys"));
			const play = k === "videos"
				? `<button type="button" class="av-play" data-mk-video="${esc(f)}" data-path="${esc(path)}" title="Play">▶</button>`
				: `<button type="button" class="av-play${playing === id ? " on" : ""}" data-av-play="${esc(id)}" data-path="${esc(path)}" data-ext="${esc(ext)}" title="${playing === id ? "Stop" : "Play a preview"}">${playing === id ? "■" : "▶"}</button>`;
			r.innerHTML = `<label class="gt-tick"><input type="checkbox" aria-label="Select ${esc(f)}"></label><span class="gt-name">${play}<span class="gt-title">${esc(f)}</span></span><span class="gt-type"><span class="gt-ext">${esc(ext)}</span></span><span class="gt-num gt-size">${size(b)}</span>`;
			cardCells(r, k, b, null, key + "\n" + f);
			{ const o = onComputer(k, name); const c = d.createElement("span"); c.className = "mk-cc " + (o === "Yes" ? "same" : "new"); c.style.gridColumn = "8"; c.textContent = o; c.dataset.tip = o === "Yes" ? "Found in your added folders" : "Not found in your added folders"; r.append(c); }
			after.after(r); after = r;
		}
	};
	setInterval(cardRows, 300);
	// put the card folders' songs back in the same moment the list redraws (a song starting or stopping redraws it), before the screen paints
	new w.MutationObserver(cardRows).observe($("av-body"), { childList: true });
	const videoPlays = () => {
		for (const r of d.querySelectorAll('#av-body .av-track[data-av-track^="videos"]')) {
			const gap = r.querySelector(".av-play-gap");
			if (!gap) continue;
			// (its file: the track's, by the row's key; an old card's video, not read yet, isn't here to play)
			w.__vt = r.dataset.avTrack;
			const t = ((() => { const p = window.__vt.split("\n"), it = zApp.state.av.items[p[0]].find((x) => x.source === p[1] && x.name === p[2]); return it && it.tracks.find((x) => x.rel === p.slice(3).join("\n")); })());
			if (t && t.unread) continue;
			const b = d.createElement("button");
			b.type = "button"; b.className = "av-play"; b.title = "Play"; b.textContent = "▶";
			b.dataset.mkVideo = r.querySelector(".gt-title") ? r.querySelector(".gt-title").textContent : "Video";
			b.dataset.path = t ? t.path : "";
			gap.replaceWith(b);
		}
	};
	setInterval(videoPlays, 300);
	// a video's source: the file itself, streamed (the app lets that one file through its asset protocol); the demo's sample
	const videoSrc = async (path) => {
		if (DEMO) return "../_mockup/sample-video.mp4";
		if (!path) throw new Error("That video's file is not known.");
		await zApp.invoke("video_allow", { path });
		return zApp.TAURI.core.convertFileSrc(path);
	};
	w.__mkVideoSrc = videoSrc;
	// the video player: a window over the page, closed with × or Esc
	const vp = d.createElement("div");
	vp.className = "mk-vp"; vp.hidden = true;
	vp.innerHTML = `<div class="mk-vp-box"><div class="mk-vp-top"><b></b><button type="button" class="mk-vp-x" aria-label="Close">×</button></div><video controls playsinline></video></div>`;
	d.body.append(vp);
	const vclose = () => { const v = vp.querySelector("video"); v.pause(); v.removeAttribute("src"); v.load(); vp.hidden = true; };
	vp.addEventListener("click", (e) => { if (e.target === vp || e.target.closest(".mk-vp-x")) vclose(); });
	d.addEventListener("keydown", (e) => { if (e.key === "Escape" && !vp.hidden) vclose(); });
	$("av-body").addEventListener("click", (e) => {
		const b = e.target.closest("[data-mk-video]");
		if (!b) return;
		e.stopPropagation();
		zApp.avStop();
		vp.querySelector("b").textContent = b.dataset.mkVideo;
		const v = vp.querySelector("video");
		vp.hidden = false;
		videoSrc(b.dataset.path).then((u) => { if (vp.hidden) return; v.src = u; v.play().catch(() => {}); }, (err) => { vclose(); toast(String(err)); });
	}, true);
	const decorate = () => {
		for (const row of d.querySelectorAll("#av-body .av-item, #av-body .av-track")) {
			if (row.querySelector(".mk-dots")) continue;
			const b = d.createElement("button");
			b.type = "button"; b.className = "mk-dots"; b.textContent = "⋯"; b.title = "More";
			b.dataset.for = row.dataset.avItem || row.dataset.avTrack || (row.querySelector("input") || {}).dataset?.avCtick || Math.random().toString(36);
			row.append(b);
		}
	};
	new w.MutationObserver(decorate).observe($("av-body"), { childList: true });
	setInterval(onChange(decorate), 300);
	// every cell and row the mockup adds to the Audio and Video list goes back in the same moment the list redraws (playing a song redraws it), before the screen paints: nothing shifts
	{
		let busy = false;
		const all = () => { totals(); cardHead(); compCells(); cardRows(); videoPlays(); decorate(); if (w.__mkAvFilter) w.__mkAvFilter(); if (w.__mkMv) w.__mkMv(); if (w.__mkHl) w.__mkHl(); if (w.__mkLoose) w.__mkLoose(); };
		const obs = new w.MutationObserver(() => { if (busy) return; busy = true; try { all(); } finally { obs.takeRecords(); busy = false; } });
		obs.observe($("av-body"), { childList: true });
	}
	$("av-body").addEventListener("click", (e) => {
		const old = d.querySelector(".mv-menu");
		const to = e.target.closest(".mv-menu div[data-to]");
		if (to) {
			e.stopPropagation();
			const key = old.parentElement.dataset.key;
			old.remove();
			moveTo(key, to.dataset.to);
			return;
		}
		const b = e.target.closest(".mv-b");
		const again = old && b && old.parentElement === b;
		if (old) old.remove();
		if (!b) return;
		e.stopPropagation();
		if (again) return;
		const from = b.dataset.key.split("\n")[0];
		const m = d.createElement("div");
		m.className = "mv-menu";
		m.innerHTML = Object.entries(place).map(([k, n]) => k === from ? `<div class="on">${n} (here now)</div>`
			: `<div data-to="${k}">${n}${note[k] ? `<small>${note[k]}</small>` : ""}</div>`).join("");
		b.append(m);
	}, true);
})();
