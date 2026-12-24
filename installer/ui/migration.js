// The Migration Assistant: games, saves, music and the rest copied from
// another system's SD card (or a backup of one) to a ZyperOS card. Over the
// app's own pages, as the agreed mockups have it (installer notes,
// 2026-12-20 and 21). It starts from Choose your handheld's switch (the new
// card after the old one, New Install or Add games and files) or from What to
// do's tile (a card that has ZyperOS already). Pages:
//   imp-new     the job, from the handheld switch: New Install or Add games
//   imp-src     the old card: one tile for each system that runs on a
//               handheld ZyperOS supports, its card in its slot when it's in;
//               Choose a folder…; Card Backup, for one reader
//   imp-backup  Card Backup: the old card copied to this computer, then the
//               ZyperOS card in its place
//   imp-sum     Migration Settings (Easy): what each kind becomes, a switch
//               each, the systems, the room; Advanced opens Add Files'
//               Advanced page, filled from the old card, with the Migration
//               tab last
//   imp-review  Review: the same rows, and the switches
// What is on the old card is read by the installer (otheros.rs, migplan.rs):
// a card this computer can't read (ext4) is read directly, read only.
"use strict";
(() => {
	const M = {
		picked: false,       // a migration under way
		later: false,        // from What to do (the card keeps its ZyperOS), not the question after the handheld
		asked: null,         // the handheld that question was answered for
		dest: null,          // the card chosen to copy to, by what's on it: { key, os }
		auto: false,         // the old card was found, not picked
		fresh: false,        // a card with ZyperOS on it: erased and installed again, not kept
		// what the card asks for: true = New Install, false = Add games and files, null = no card yet
		get install() { return !this.picked || !this.dest ? null : !this.dest.os || this.fresh; },
		from: null,          // the source picked (a card's, a folder's)
		one: null,           // "no": Card Backup, one reader
		backup: "ask",       // ask | running | swap | done
		pct: 0,
		adv: false,
		openMig: false,
		plan: null,          // import_plan's
		reading: false,
		error: null,
		on: { games: true, saves: true, bios: true, menu: true, music: true, books: true, videos: true, art: true, fav: true, coll: true },
		sys: {},             // a system folder on the new card turned off: false
		biosOff: new Set(),  // BIOS files left out, by where they go on the card
		open: false,
		chose: false,        // the list was opened: some may be left out
		pick: false,         // the page open from Migration Settings: "games" (the list) or "compress"
	};
	const IMP = ["imp-src", "imp-backup", "imp-new", "imp-sum", "imp-swap", "imp-review"];

	// ---- the systems the tiles show: those that run on a handheld ZyperOS supports (the user, 2026-12-20),
	// each with those handhelds (being checked against each project's list, research 3 and 4)
	const ON = { ArkOS: ["r36s", "rgb20s"], dArkOS: ["r36s", "g350"], AmberELEC: ["r36s", "g350", "rgb20s"], EmuELEC: ["r36s"],
		UnofficialOS: ["r36s", "g350", "rgb20s"], ROCKNIX: ["pixel2", "r36s", "g350", "rgb20s"], AURKNIX: ["pixel2", "r36s", "g350", "rgb20s"],
		Knulli: ["pixel2", "brick", "smartpro", "smartpros", "r36s", "g350"], muOS: ["pixel2", "brick", "brickpro", "smartpro", "g350"],
		MinUI: ["brick", "smartpro"], NextUI: ["brick", "brickpro", "smartpro", "smartpros"], spruceOS: ["brick", "brickpro", "smartpro", "smartpros"],
		TrimUI: ["brick", "brickpro", "smartpro", "smartpros"], CrossMix: ["smartpro"], ZyperOS: DEVICES.map((d) => d.id) };
	const DEVICE_NAME = Object.fromEntries(DEVICES.map((d) => [d.id, d.name]));
	const RUNS = Object.fromEntries(Object.entries(ON).map(([k, ids]) => [k, ids.map((i) => DEVICE_NAME[i] || i).join(", ")]));
	// a detection's name as a tile's: the family the signs can't split goes on its first member's tile
	const TILE_OF = { "Knulli or Batocera": "Knulli", Batocera: "Knulli", "ROCKNIX, AURKNIX or UnofficialOS": "ROCKNIX" };
	const tileOs = (n) => (n && (TILE_OF[n] || n)) || null;
	// the label a boot partition gives a card this computer can't read the rest of
	const BOOT = { ROCKNIX: "ROCKNIX", UNOFFICIALOS: "UnofficialOS", AURKNIX: "AURKNIX", EMUELEC: "EmuELEC" };
	// a card's color: no two systems that run on one handheld (ON) alike, and none near ZyperOS's lime; any other name's comes from its letters
	const HUE = { Knulli: 15, AmberELEC: 42, spruceOS: 135, AURKNIX: 135, MinUI: 170, EmuELEC: 170, TrimUI: 205, dArkOS: 205, CrossMix: 240, ROCKNIX: 245, muOS: 285, ArkOS: 285, NextUI: 322, UnofficialOS: 322 };
	const hueOf = (os) => HUE[tileOs(os)] ?? [...(os || "?")].reduce((n, ch) => n + ch.charCodeAt(0) * 37, 0) % 360;
	const many = (n, one, more) => n.toLocaleString() + " " + (n === 1 ? one : more || one + "s");
	const gb = (b) => b < 1e9 ? Math.max(1, Math.round(b / 1e6)) + " MB" : (b / 1e9).toFixed(1) + " GB";

	const ICON = {
		saves: "M5 4h11l3 3v13H5z M8 4v5h7V4 M8 20v-6h8v6",
		compress: "M4 4l6 6 M10 5v5H5 M20 20l-6-6 M14 19v-5h5",
		states: "M4 7h16v12H4z M9 7l1.5-2.5h3L15 7 M12 10.5a3 3 0 1 0 .01 0",
		library: "M5 4h3v16H5z M10 4h3v16h-3z M15.5 4.6l2.9-.8 3.6 15.4-2.9.8z",
		settings: "M4 7h10 M18 7h2 M4 17h2 M10 17h10 M16 5v4 M8 15v4",
		wifi: "M3.5 9.5a12 12 0 0 1 17 0 M6.5 12.5a7.5 7.5 0 0 1 11 0 M9.5 15.5a3 3 0 0 1 5 0 M12 18.5v.2",
		accounts: "M12 12a3.5 3.5 0 1 0 0-7 3.5 3.5 0 0 0 0 7z M5 20a7 7 0 0 1 14 0",
		fav: "M12 4.5l2.3 4.7 5.2.8-3.8 3.6.9 5.1L12 16.3l-4.6 2.4.9-5.1-3.8-3.6 5.2-.8z",
		card: "M7 3h8l4 4v13a1 1 0 0 1-1 1H7a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z M10 3v4M13 3v4",
		folder: "M3.5 6.5a1.5 1.5 0 0 1 1.5-1.5h4l2 2h8a1.5 1.5 0 0 1 1.5 1.5v9a1.5 1.5 0 0 1-1.5 1.5H5a1.5 1.5 0 0 1-1.5-1.5z",
		skip: "M6 6l12 12M18 6L6 18",
		computer: "M3.5 5h17v11h-17z M9 20h6 M12 16v4",
		coll: "M4 6h11 M4 11h11 M4 16h7 M17 14v6 M14 17h6",
		chev: "M9 6l6 6-6 6",
		ports: "M4 8h16v10H4z M8 8V6h8v2 M9 13h6",
		warn: "M12 4l9 16H3z M12 10v4 M12 17v.2",
	};
	const icon = (k) => {
		if (SUM_PX[k]) return sumIcon(k);
		if (["saves", "compress", "coll", "states", "library", "settings", "wifi", "accounts", "fav"].includes(k)) return h("img", { class: "px sum-px", src: "px/" + k + ".png", width: 20, height: 20, alt: "" });
		if (k === "skip") return h("img", { class: "px sum-px", src: "px/cant-copy.png", width: 20, height: 20, alt: "" });
		if (BASIC_ICON[k]) return basicIcon(k);
		const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
		svg.setAttribute("viewBox", "0 0 24 24");
		svg.setAttribute("aria-hidden", "true");
		const p = document.createElementNS("http://www.w3.org/2000/svg", "path");
		p.setAttribute("d", ICON[k] || ICON.card);
		svg.append(p);
		return svg;
	};
	const glyph = (k) => h("span", { class: "mark-glyph", "aria-hidden": "true" }, icon(k));
	// (ref: the control it names, where its words alone don't find it; app.js's refTarget)
	const chip = (t, look, ref) => h("span", { class: "btn-ref" + (look ? " btn-ref-" + look : ""), text: t, "data-ref": ref || null });

	// ---- the old cards in the readers: what each is, read once a card ---------
	// key: the card's id and volume; value: { card, os, det, src, ext4, label }
	const seen = new Map();
	const sources = () => [...seen.values()].filter((s) => state.cards.some((c) => c.id === s.card.id));
	let looking = new Set();
	function lookAtCards() {
		for (const c of state.cards) {
			if (c.flash_drive) continue;
			const key = c.id + "\n" + (c.volume || "") + "\n" + (c.labels || []).join("/");
			if (seen.has(key) || looking.has(key)) continue;
			for (const [k, s] of seen) if (s.card.id === c.id) seen.delete(k);
			if (c.os === "ZyperOS" || c.os === "TortOS") {
				if (c.volume) seen.set(key, { key, card: c, os: "ZyperOS", src: { kind: "folder", path: c.volume }, det: null });
				continue;
			}
			if (!c.volume) {
				// a partition this computer can't read (ext4): named by its boot partition, read directly once picked
				const boot = (c.labels || []).map((l) => BOOT[l.toUpperCase()]).find(Boolean) || null;
				seen.set(key, { key, card: c, os: boot, ext4: true, src: null, det: null });
				continue;
			}
			looking.add(key);
			const src = { kind: "folder", path: c.volume };
			invoke("import_detect_in", { source: src, labels: c.labels || [] }).then((det) => {
				const top = det.candidates[0];
				seen.set(key, { key, card: c, os: tileOs(top && det.sure ? top.name : top ? top.name : null), det, src });
			}).catch(() => seen.set(key, { key, card: c, os: null, det: null, src })).finally(() => { looking.delete(key); render(); });
		}
	}
	const srcName = (s) => s ? (s.folder ? s.os || "Folder" : s.os || "Other card") : "";
	// what's being read, as the ring, the page and the footer say it: a card, a backup, or a folder no system is known of
	const readName = () => { const s = M.from, bak = s && (s.folder || s.backedUp); return "the " + (s && s.os ? s.os + (bak ? " backup" : " card") : bak ? s.backedUp ? "backup" : "folder" : "card"); };
	const readN = () => M.readN ? " · " + many(M.readN, "file") : "";
	const printedSize = (b) => { const n = b / 1e9, p = [4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048].find((x) => n <= x * 1.01 && n >= x * 0.92) || Math.round(n); return p >= 1000 ? Math.round(p / 1000) + " TB" : p + " GB"; };
	const cardIs = (c) => " (" + [c.name, printedSize(c.size_bytes)].filter(Boolean).join(" · ") + ")";
	const srcSize = (s) => s && s.card ? printedSize(s.card.size_bytes) : s && s.bytes ? gb(s.bytes) : "";
	const srcLine = (s) => s.card ? (s.card.name || "") + " · " + s.card.reader : s.path;

	// ---- reading the source picked: its system, then its plan ---------------
	// (its files counted as they're found: a backup on a network share takes a while)
	listen("import-reading", (e) => {
		if (!M.reading) return;
		M.readN = e.payload;
		const p = document.querySelector(".imp-reading"); if (p) p.textContent = "Reading " + readName() + "…" + readN();
		renderStatus();
	});
	async function readSource(s) {
		M.from = s;
		M.plan = null;
		M.error = null;
		M.sys = {};
		M.reading = true;
		M.readN = 0;
		render();
		try {
			if (!s.src) {
				// the card's partitions read by the installer (a Mac asks for the password; Linux mounts them): its
				// ext4 ones, and an exFAT one this computer didn't mount (ROCKNIX's and AURKNIX's games partition, which
				// a Mac never mounts): with both, the games from the exFAT one and the system's own files from the
				// Linux one, as a split card (migsource.rs)
				const parts = await invoke("import_card_parts", { card: s.card.id });
				const at = (p) => p.mounted ? { kind: "folder", path: p.mounted } : { kind: p.fs, card: s.card.id, slot: p.slot };
				const linux = parts.filter((x) => x.fs === "ext4");
				const lp = linux.find((x) => /storage|games|roms|share/i.test(x.label)) || linux[linux.length - 1];
				const gp = parts.filter((x) => x.fs === "exfat").sort((a, b) => b.bytes - a.bytes)[0];
				if (!lp && !gp) throw new Error("This card has no partition the installer can read.");
				s.src = gp && lp ? { kind: "split", games: at(gp), linux: at(lp) } : at(gp || lp);
			}
			if (!s.det) s.det = await invoke("import_detect_in", { source: s.src, labels: (s.card && s.card.labels) || [] });
			const top = s.det.candidates[0];
			if (!s.os && top) s.os = tileOs(top.name);
			s.osKey = top ? top.os : null;
			s.games = s.det.games || "";
			M.plan = await invoke("import_plan", { source: s.split || s.src, os: s.osKey, games: s.games });
			s.bytes = M.plan.items.reduce((t, i) => t + i.bytes, 0);
			if (!s.os && !M.plan.items.length) { M.plan = null; M.error = "No games or saves found on " + (s.card ? "this card" : "this backup") + ". Choose another."; }
		} catch (e) {
			M.error = sentence(String(e && e.message || e));
		}
		M.reading = false;
		render();
	}

	// what each switch's kind is, and the items it keeps
	const KIND = { game: "games", save: "saves", state: "states", library: "library", settings: "settings", accounts: "accounts", wifi: "wifi", bios: "bios", menumusic: "menu", music: "music", audiobook: "books", video: "videos", art: "art", gamelist: "fav", collection: "coll", vmu: "saves", pscard: "saves" };
	// the system folder on the new card an item is a shelf's: Roms/<it>/..., Saves/<it>/...
	const sysOf = (it) => /^(Roms|Saves)\//.test(it.to) ? it.to.split("/")[1] : null;
	const sysOn = (it) => { const s = sysOf(it); return !s || M.sys[s] !== false; };
	// What Add Files sends itself: the games, music and videos (its tabs list them), and a gamelist.xml with the box art
	// and videos beside it, which go with their games (esmedia.rs: a JPEG a PNG, a compressed game's new name in its entry).
	// (a game's videos on a Linux partition or an exFAT one read by the installer aren't read there: from_card.rs)
	const isVideo = (it) => /\.(mp4|mkv|avi|webm|mov|m4v)$/i.test(it.to);
	let esFor = null, esIn = new Set();
	const withList = (it) => {
		if (esFor !== M.plan) { esFor = M.plan; esIn = new Set(M.plan.items.filter((x) => x.kind === "gamelist").map(sysOf)); }
		return !it.unlisted && !/\/\.media\//.test(it.to) && esIn.has(sysOf(it));
	};
	const viaAddFiles = (it) => !!(M.adv && M.from && M.from.src) && (["game", "music", "menumusic", "audiobook", "video", "gamelist"].includes(it.kind)
		|| it.kind === "art" && withList(it) && (M.from.src.kind === "folder" || !isVideo(it)));
	// how small the box art gets, measured from a sample of it (shrink.rs, cover_shares): { of: the plan, png, jpeg }, null
	// where it couldn't be read. The art counts at its own size without one
	let shares = null;
	const isPic = (it) => it.kind === "art" && /\.(png|jpe?g)$/i.test(it.from);
	function artShares() {
		if (!M.plan || !M.from || !M.from.src || shares && shares.of === M.plan) return;
		const mine = shares = { of: M.plan, wait: true };
		const files = M.plan.items.filter(isPic).map((it) => it.from);
		if (!files.length) { mine.wait = false; return; }
		invoke("import_art_shares", { source: M.from.split || M.from.src, files }).then((r) => Object.assign(mine, r), () => {})
			.then(() => { mine.wait = false; if (shares === mine) render(); });
	}
	const artLevel = () => state.games.media.coverShrink ? state.games.media.coverLevel : "original";
	const shareOf = (jpeg) => { const s = shares && shares.of === M.plan && shares[jpeg ? "jpeg" : "png"], v = s && s[artLevel()]; return v == null ? 1 : v; };
	const kept = () => M.plan ? M.plan.items.filter((it) => M.on[KIND[it.kind]] !== false && sysOn(it) && !M.biosOff.has(it.to)) : [];
	// What's copied beside Add Files' part, and its bytes by how they change (est): sorted out once for a selection, not at
	// every redraw. A backup of 55,000 files took 90 ms a redraw, a few times over as the size slider moved
	const once = (work) => { let of = null, sig = "", out = null; return () => {
		const s = JSON.stringify([M.on, M.sys, [...M.biosOff], M.adv, M.from && M.from.src && M.from.src.kind]);
		if (of !== M.plan || sig !== s) { out = work(); of = M.plan; sig = s; }
		return out;
	}; };
	const bytesOf = (l) => l.reduce((t, it) => { t[!isPic(it) ? "as" : /\.jpe?g$/i.test(it.from) ? "jpeg" : "png"] += it.bytes; return t; }, { as: 0, jpeg: 0, png: 0 });
	const est = (b) => b.as + b.jpeg * shareOf(true) + b.png * shareOf(false);
	const own = once(() => {
		const items = kept().filter((it) => !viaAddFiles(it)), rest = items.filter((it) => it.kind !== "art");
		return { rest, art: items.filter((it) => it.kind === "art"), bytes: bytesOf(rest) };
	});
	// a BIOS file's good copy among the files migrated (any of its names, at its size): "goes", or "off" with BIOS not selected
	const biosIn = once(() => {
		const m = new Map(), goes = new Set(kept());
		for (const it of M.plan.items) if (it.kind === "bios") m.set(it.to.replace(/^Bios\//i, "").toLowerCase(), [it.bytes, goes.has(it)]);
		return m;
	});
	window.zMigBios = (b) => {
		if (!M.picked || !M.plan) return null;
		const l = b.names.map((n) => biosIn().get(n.toLowerCase())).filter((x) => x && (!b.sizes.length || b.sizes.includes(x[0])));
		return !l.length ? null : l.some((x) => x[1]) ? "goes" : "off";
	};
	// Box art Add Files doesn't send (a card with no gamelist.xml: NextUI's, MinUI's), each with the game it's named for, as
	// it was planned (migplan.rs, own_art): it goes only with a game that goes, and counts as that game's size.
	// (one of no game in the list goes with any game of its system: `with`)
	const FACES = /-(image|video|thumb|thumbnail|marquee|cover|screenshot|title|logo|boxart|box2d|mix)$/;
	const artLinks = (() => { let of = null, scan = null, list = null, out = null; return () => {
		const o = own(), l = addable();
		if (of === o && scan === state.games.scan && list === l) return out;
		of = o; scan = state.games.scan; list = l;
		const games = new Map(), all = new Map(), byGame = new Map(), mates = new Map();
		if (o.art.length) for (const x of l) {
			const p = x.path.toLowerCase().split(/[\\/]/), file = p.pop(), tag = shelfOf(x);
			if (!mates.has(tag)) mates.set(tag, []);
			mates.get(tag).push(x.id);
			for (const n of new Set([file.replace(/\.[^.]*$/, ""), file, p.pop()])) { const k = tag + "\n" + n; if (!games.has(k)) games.set(k, []); games.get(k).push(x.id); }
		}
		for (const it of o.art) {
			const n = it.to.split("/").pop().toLowerCase().replace(/\.[^.]*$/, ""), k = [n, n.replace(FACES, "")].map((y) => it.shelf + "\n" + y).find((y) => games.has(y)) || it.shelf + "\n";
			if (!all.has(k)) all.set(k, { ids: games.get(k) || [], with: games.get(k) || mates.get(it.shelf) || [], shelf: it.shelf, items: [] });
			all.get(k).items.push(it);
		}
		for (const a of all.values()) { a.b = bytesOf(a.items); for (const id of a.ids) { if (!byGame.has(id)) byGame.set(id, []); byGame.get(id).push(a); } }
		return out = { all: [...all.values()], byGame };
	}; })();
	const artGoes = () => { const g = state.games, l = artLinks().all.filter((a) => !g.artOff.has(a.shelf)); return M.adv && g.scan ? l.filter((a) => !a.with.length || a.with.some((id) => g.on.has(id))) : l; };
	const artOwn = (f) => artGoes().reduce((t, a) => t + f(a.b), 0), whole = (b) => b.as + b.jpeg + b.png;
	// what the lists send of the box art and videos: until it's read, after the games (app.js, scanMedia), as it is in the plan
	const listArt = once(() => bytesOf(kept().filter((it) => it.kind === "art" && viaAddFiles(it))));
	const artSent = () => !M.adv || !state.games.scan ? 0 : state.games.media.covers && !mediaLooked().covers ? est(listArt()) : mediaBytes();
	// what Add Files sends, as it is in the plan: until the games are looked through, its lists hold none of them
	const listAll = once(() => bytesOf(kept().filter(viaAddFiles)));
	const need = () => est(own().bytes) + artOwn(est)
		+ (!M.adv ? 0 : !state.games.scan ? est(listAll()) : picked().reduce((t, x) => t + x.bytes, 0) - overThere(picked()) + avBytes() + artSent());
	// those not taken out by hand: Review asks whether they're skipped or replaced
	const thereAll = () => M.install || !M.adv || !state.games.scan || M.on.games === false ? [] : addable().filter((x) => x.card !== "new" && state.games.hand.get(x.path) !== false);
	const thereSet = (over) => { const g = state.games; g.thereDo = over ? "overwrite" : "skip"; for (const x of thereAll()) if (over) g.on.add(x.id); else g.on.delete(x.id); };
	// the pictures and videos that go: those of the games that go
	const artCount = () => {
		const g = state.games, w = g.media, all = () => kept().filter((it) => it.kind === "art");
		if (!M.adv || !g.scan) return all().length;
		const sent = !mediaLooked().covers || !mediaLooked().videos ? all().filter(viaAddFiles).length
			: picked().reduce((t, x) => { const m = x.media; return !m || g.artOff.has(shelfOf(x)) ? t : t + (w.covers && m.covers > 0) + (w.videos && m.videos > 0); }, 0);
		return sent + artGoes().reduce((t, a) => t + a.items.length, 0);
	};
	// what a folder migrated from holds, its games as they were looked through: the plan names a game's files by their types,
	// and a ScummVM game's can be any
	const srcAll = (() => { let of = null, plan = null, out = 0; return () => {
		const s = state.games.scan;
		if (!M.adv || !s || !M.plan) return M.from.bytes;
		if (of !== s || plan !== M.plan) { of = s; plan = M.plan; out = s.games.reduce((t, x) => t + x.bytes, 0) + M.plan.items.reduce((t, i) => t + (i.kind === "game" ? 0 : i.bytes), 0); }
		return out;
	}; })();
	// the room on the new card: after New Install's erase, what ZyperOS leaves (app.js, gamesRoom)
	const free = () => { const c = selected(); return !c ? null : M.install ? gamesRoom(c).bytes : c.free_bytes != null ? c.free_bytes : null; };
	migrationSend = () => {
		if (!M.picked || !M.plan || !M.from || !M.from.src) return null;
		const items = [...own().rest, ...artGoes().flatMap((a) => a.items)];
		return items.length ? { source: M.from.split || M.from.src, items, coverLevel: state.games.media.coverShrink ? state.games.media.coverLevel : null } : null;
	};

	// the summary's rows: each kind, its count and size
	const counts = once(() => {
		const by = {};
		for (const it of M.plan.items.filter((x) => sysOn(x) && !M.biosOff.has(x.to))) (by[KIND[it.kind]] = by[KIND[it.kind]] || []).push(it);
		// (a save that is a folder, a PSP one, counted once: migplan.rs, Item.whole)
		// (a clock (.rtc) and a state's picture go with theirs, uncounted)
		// (a Dreamcast or PlayStation memory card, by the saves it holds: migplan.rs, Item.holds)
		const count = (k) => { const l = (by[k] || []).filter((it) => !/\.(rtc|bmp)$/i.test(it.to)); return l.filter((it) => !it.whole).reduce((t, it) => t + (it.holds || 1), 0) + new Set(l.filter((it) => it.whole).map((it) => it.whole)).size; };
		const size = (k) => (by[k] || []).reduce((t, it) => t + it.bytes, 0);
		const where = (k) => {
			const f = [...new Set((by[k] || []).map((it) => it.from.split("/").slice(0, -1).join("/") || "/"))].slice(0, 2);
			return "From the " + f.join(" and ") + (f.length > 1 ? " folders" : " folder");
		};
		// a handheld's own, each to the same handheld's folder (migplan.rs, Kind::Settings): counted by handheld
		const hands = (k) => by[k].filter((it) => /\/zyperos\.db$|\/wpa_supplicant\.conf$/.test(it.to)).length;
		return Object.fromEntries(Object.keys(by).map((k) => [k, { n: count(k), b: size(k), hands: hands(k), where: where(k), }]));
	});
	function kinds() {
		if (!M.plan) return [];
		const of = counts(), n = (k) => of[k] ? of[k].n : 0, b = (k) => of[k] ? of[k].b : 0, hands = (k) => of[k] ? of[k].hands : 0, where = (k) => of[k].where;
		const games = M.plan.rows.filter((r) => r.kind === "game");
		const gamesOn = games.filter((r) => M.sys[r.becomes.slice(5)] !== false);
		const files = gamesOn.reduce((t, r) => t + r.files, 0);
		const out = [], about = compOn() ? "~ " : "", artOn = M.on.art !== false;
		// box art and its videos as they're copied: those sent with their games, and the rest
		const artNow = () => artSent() + artOwn(est);
		// (counted as Add Files lists them, a disc's files one game; one already on the card isn't left out)
		if (M.adv && state.games.scan) { const all = addable().filter((x) => x.card === "new").length, on = picked().filter((x) => x.game.card === "new").length; out.push(["games", "Games", on >= all ? "All of them" : (all - on).toLocaleString() + " left out", picked().length ? many(picked().length, "game") + " · " + about + gb(picked().reduce((t, x) => t + x.bytes, 0)) : "None"]); }
		else if (games.length) out.push(["games", "Games", "All of them, " + many(games.length, "system"), many(files, "game") + " · " + gb(b("games"))]);
		if (n("saves")) out.push(["saves", "Saves", M.install ? "All of them" : "The newer save is kept", many(n("saves"), "save") + " · " + gb(b("saves"))]);
		if (n("states")) out.push(["states", "Save states", "The newer state is kept", many(n("states"), "state") + " · " + gb(b("states"))]);
		if (n("library")) out.push(["library", "Library", "Favorites, play time, achievements", M.install ? "" : "Merged with this card's"]);
		if (hands("settings")) out.push(["settings", "Settings", "For the same handheld", many(hands("settings"), "handheld")]);
		if (n("wifi")) out.push(["wifi", "Wi-Fi networks", M.install ? "All of them" : "Added to this card's", many(hands("wifi"), "handheld")]);
		if (n("accounts")) out.push(["accounts", "Accounts", "RetroAchievements, ScreenScraper", many(n("accounts"), "handheld")]);
		if (n("bios") || M.biosOff.size || M.adv && basicBiosMissing().length) out.push(["bios", "BIOS", M.biosOff.size ? M.biosOff.size.toLocaleString() + " left out" : n("bios") ? where("bios") : "", n("bios") ? many(n("bios"), "file") + " · " + gb(b("bios")) : "None"]);
		for (const [k, name, one] of [["music", "Music", "song"], ["menu", "Menu Music", "song"], ["books", "Audiobooks", "file"], ["videos", "Videos", "video"]]) {
			if (!n(k)) continue;
			const left = M.adv ? avPicks().filter((x) => (x.kind || (x.item && x.item.kind)) === k) : null, got = left ? left.length : n(k);
			// (of all Add Files lists, which can be more than the source's own folders gave)
			const all = left ? Math.max(n(k), avItems(k).reduce((t, it) => t + it.tracks.length, 0)) : n(k);
			out.push([k, name, got >= all ? "All of them" : (all - got).toLocaleString() + " left out", !got ? "None" : many(got, one) + " · " + (left ? about : "") + gb(left ? left.reduce((t, x) => t + (x.after != null ? x.after : x.bytes || (x.track && x.track.bytes) || 0), 0) : b(k))]);
		}
		if (n("art")) out.push(["art", "Box art", artLeft() ? "Left out for " + many(artLeft(), "system") : "Beside the games", !artOn ? many(n("art"), "picture") + " · " + gb(b("art")) : artCount() ? many(artCount(), "picture") + " · " + about + gb(artNow()) : "None"]);
		if (n("fav")) out.push(["fav", "Favorites", "From gamelist.xml", many(n("fav"), "list")]);
		if (n("coll")) out.push(["coll", "Collections", M.install ? "All of them" : "Merged with this card's", many(n("coll"), "collection")]);
		return out;
	}
	// A ROCKNIX-type card read from its games partition (AURKNIX's GAMES, a ROCKNIX games card): DuckStation's memory
	// cards are on its Linux partition, read only when Read is clicked (a Mac asks for the password)
	const linuxToo = () => !!(M.from && M.from.card && M.from.src && M.from.src.kind === "folder" && M.from.osKey === "rocknix");
	async function readLinux() {
		const s = M.from;
		M.linuxBusy = true;
		render();
		try {
			const parts = (await invoke("import_card_parts", { card: s.card.id })).filter((x) => x.fs === "ext4");
			const p = parts.find((x) => /storage/i.test(x.label)) || parts[0];
			if (!p) throw new Error("This card has no Linux partition.");
			const linux = p.mounted ? { kind: "folder", path: p.mounted } : { kind: "ext4", card: s.card.id, slot: p.slot };
			const split = { kind: "split", games: s.src, linux };
			const plan = await invoke("import_plan", { source: split, os: s.osKey, games: s.games });
			if (M.from !== s) return;
			s.split = split;
			M.plan = plan;
		} catch (e) {
			M.error = sentence(String(e && e.message || e));
		}
		M.linuxBusy = false;
		render();
	}
	function linuxRow(gap) {
		if (!linuxToo()) return null;
		const s = M.from;
		const n = s.split ? M.plan.items.filter((it) => it.from.startsWith(".config/")).reduce((t, it) => t + (it.holds || 1), 0) : 0;
		return h("div", { class: "sum-row imp-row" },
			h("span", { class: "sum-k" }, h("span", { class: "imp-sw-gap" }), icon("saves"), "Memory cards"),
			h("span", { class: "sum-v", text: s.split ? "PlayStation, read from the card's Linux partition" : "PlayStation, on the card's Linux partition" }),
			h("span", { class: "sum-s" }, s.split ? (n ? many(n, "save") : "None there")
				: busySet(busyButton({ class: "link imp-linux-b", "data-imp-linux": "1" }, "Read", "Reading…"), !!M.linuxBusy)),
			gap ? h("span", { class: "imp-chev-gap" }) : null);
	}
	// What isn't copied, by reason, each with every path. With games gone through Add Files' lists, those lists say what is
	// copied: a folder of no system's name whose games were known by what's in them is not here, and a game file that
	// couldn't be added is
	const NO_SYSTEM = "ZyperOS has no system for these", UNUSED = "Folders ZyperOS does not use";
	let notAt = [], notIs = [], notSaid = "";
	function notList() {
		if (!M.plan) return [];
		const g = state.games, scan = M.adv ? g.scan : null, at = [M.plan, scan, scan && scan.games.length];
		if (at.every((x, i) => x === notAt[i])) return notIs;
		notAt = at;
		const src = M.from && M.from.src;
		const roots = src && src.kind === "folder" ? [[src.path.replace(/\/+$/, ""), ""]] : (M.from && M.from.homes) || [];
		const rel = (p) => { for (const [r, d] of roots) if (p.startsWith(r + "/")) return (d ? d.replace(/\/+$/, "") + "/" : "") + p.slice(r.length + 1); return null; };
		const known = scan ? scan.games.filter((x) => x.tag).map((x) => rel(x.path)).filter(Boolean) : [];
		const by = new Map(), add = (why, x) => by.has(why) ? by.get(why).push(x) : by.set(why, [x]);
		const stay = [];
		for (const s of M.plan.skipped) {
			const whole = s.reason === NO_SYSTEM || s.reason === UNUSED;
			if (whole && known.some((p) => p.startsWith(s.path + "/"))) continue;
			if (whole) stay.push(s.path + "/");
			add(s.reason, { path: s.path, note: s.to ? "Already in " + s.to : "", files: s.files });
		}
		if (scan) for (const l of [...scan.left_out, ...scan.games.filter((x) => !x.tag).map((x) => ({ path: x.path, why: "is for more than one system" }))]) {
			const p = rel(l.path);
			if (p && !stay.some((d) => p.startsWith(d))) add("Files that cannot be added", { path: p, note: l.why, files: 0 });
		}
		notIs = [...by].map(([why, items]) => ({ why, items, files: items.reduce((t, x) => t + x.files, 0) || (why === "Files that cannot be added" ? items.length : 0) }));
		notLog();
		return notIs;
	}
	// the whole of it in the installer's log, once each time it changes (log_page takes 4 KB a line)
	function notLog() {
		const key = JSON.stringify(notIs);
		if (key === notSaid) return;
		notSaid = key;
		for (const { why, items } of notIs) {
			const head = "not copied: " + why + " (" + items.length + "): ";
			let line = head;
			for (const x of items) {
				const one = x.path + (x.note ? " [" + x.note + "]" : "") + (x.files ? " (" + x.files + ")" : "") + "; ";
				if (line.length + one.length > 3800 && line !== head) { logPage(line); line = head; }
				line += one;
			}
			logPage(line);
		}
	}
	// its table: a click on a line opens its whole list. One table a place (`at`), kept as it is until the list changes, so
	// one that's open stays where it's scrolled
	const notOpen = new Set(), notMade = {};
	function notTable(at) {
		const list = notList(), had = notMade[at];
		if (had && had.list === list) return had.el;
		const el = h("div", { class: "sum-table imp-not" }, ...list.flatMap(({ why, items, files }, i) => {
			const id = "not-" + at + "-" + i, open = notOpen.has(why);
			const box = h("div", { class: "imp-nx" + (open ? " open" : ""), id }, h("div", { class: "imp-nx-in" }));
			if (open) notFill(box, items);
			const names = items.slice(0, 3).map((x) => x.path).join(", ") + (items.length > 3 ? " and " + (items.length - 3).toLocaleString() + " more" : "");
			const line = h("button", { type: "button", class: "sum-row imp-not-row", "aria-expanded": String(open), "aria-controls": id },
				h("span", { class: "sum-k" }, icon("skip"), h("span", { text: why })), h("span", { class: "sum-v", text: names }),
				h("span", { class: "sum-s", text: files ? many(files, "file") : items.length > 1 ? many(items.length, "folder") : "" }), h("span", { class: "imp-chev" }, icon("chev")));
			line.addEventListener("click", () => {
				const on = line.getAttribute("aria-expanded") !== "true";
				if (on) notFill(box, items);
				line.setAttribute("aria-expanded", String(on));
				box.offsetHeight;
				box.classList.toggle("open", on);
				if (on) notOpen.add(why); else notOpen.delete(why);
			});
			return [line, box];
		}));
		notMade[at] = { list, el };
		return el;
	}
	function notFill(box, items) {
		const into = box.firstChild;
		if (into.firstChild) return;
		into.append(...items.map((x) => h("div", { class: "imp-nx-row" }, h("span", { text: x.path }), h("small", { text: [x.note, x.files > 1 ? many(x.files, "file") : ""].filter(Boolean).join(" · ") }))));
	}
	// `kids` in `box`, those already there never taken out (a list keeps its place)
	function putIn(box, kids) {
		const want = kids.filter((k) => k && k.nodeType);
		for (const n of [...box.childNodes]) if (!want.includes(n)) n.remove();
		want.forEach((n, i) => { if (box.childNodes[i] !== n) box.insertBefore(n, box.childNodes[i] || null); });
	}

	// ---- the Migration Assistant, started or left: asked in a window once the handheld is chosen, and its line in the
	// Setup steps (setup.js)
	// (said in the marquee during a migration, marquee.js)
	const migNote = h("p", { class: "imp-mig-note", id: "imp-mig-note" }, h("span", { class: "imp-mig-i", "aria-hidden": "true" }, icon("card")), h("span", { text: "Uses a second SD card reader, backs up the card you're migrating from to this computer first, or copies from an existing backup." }));
	const migBox = h("div", { class: "imp-mig-box" }, migNote);
	// in Choose your handheld: over its top right; above the handhelds when they're all shown (no hero), in the flow
	const devStep = document.querySelector('.step[data-step="device"]');
	devStep.insertBefore(migBox, devStep.querySelector(".picks"));
	const migrate = (on) => {
		M.asked = state.device;
		if (on === (M.picked && !M.later)) return;
		M.picked = on;
		M.later = false;
		if (!on) { reset(); state.action = defaultAction(selected()); state.actionByHand = false; }
		render();
	};
	function other() {
		if (!M.adv) return;
		unfill(); compOff(); window.zArt(0);
		Object.assign(M, { adv: false, slide: false, slideN: null, chose: false, pick: false });
		state.games.own = {};
		mediaAll();
	}
	function reset() {
		// (what Advanced put in Add Files from the old card goes with it)
		unfill();
		Object.assign(M, { from: null, one: null, readers: null, dest: null, fresh: false, auto: false, plan: null, adv: false, backup: "ask", error: null, sys: {}, biosOff: new Set(), chose: false, pick: false });
		compOff();
		mediaAll();
		state.action = null;
	}
	// what a gamelist brings with its games, by Migration Settings' own switches: its art and videos, its entries
	// (switched on again after a look without them: that read now)
	const mediaAll = () => Object.assign(state.games.media, { covers: true, videos: true, details: true });
	function mediaTurn(k, on) {
		const w = state.games.media, ks = k === "art" ? ["covers", "videos"] : ["details"], g = state.games;
		for (const x of ks) w[x] = on;
		if (on && g.scan && !g.scanning && ks.some((x) => !mediaLooked()[x])) scanGames();
	}
	// Migration Settings: what's copied is chosen in Add Files' own lists from the start, filled in from the card, so a game
	// that has to be converted or repacked is, whether or not a list is opened
	function throughLists() {
		if (!M.picked || M.later || M.adv || M.reading || state.step !== "imp-sum" || state.screen !== "main" || !M.plan || !M.from || !M.from.src) return;
		M.adv = true;
		state.basic = false;
		mediaTurn("art", M.on.art !== false);
		mediaTurn("fav", M.on.fav !== false);
		queueMicrotask(() => { if (M.adv && M.plan) fillFromOld(); });
	}

	// ---- What to do: the tile, for a card that has ZyperOS already ------------
	const tiles = document.querySelector("#add-pane .tiles");
	const tile = h("button", { class: "tile", "data-value": "import", role: "radio", type: "button", "aria-checked": "false" },
		h("span", { class: "tile-scene", "data-scene": "clone", "aria-hidden": "true" }), glyph("card"), h("b", { text: "Migration Assistant" }),
		h("span", { text: "Copies your games, saves and settings from another system. Keeps ZyperOS, or installs it again." }),
		h("span", { class: "keeps" }, h("span", { text: "Games" }), h("span", { text: "Saves" }), h("span", { text: "Music" })));
	if (tiles) tiles.append(tile);
	// (capture: the app's own tile handler never sees this tile)
	document.addEventListener("click", (e) => {
		const t = e.target.closest && e.target.closest('[data-group="action"] [data-value]');
		if (!t) return;
		if (t === tile) {
			e.stopPropagation();
			M.picked = true;
			M.later = true;
			M.dest = null; M.fresh = false;
			state.action = null;
			sfx("tap");
			render();
		} else if (M.later) { M.picked = false; M.later = false; reset(); }
	}, true);

	// ---- the app's flow, during a migration ------------------------------------
	const eh = extrasHere;
	extrasHere = () => eh() || (M.picked && M.adv && !!selected() && !selected().flash_drive);
	const ap = applies;
	applies = (s, c) => IMP.includes(s) || (M.picked && M.pick === s) || ap(s, c);
	const fl = flow;
	flow = (c) => {
		const f = fl(c);
		if (!M.picked) return f;
		const end = [...(state.step === "imp-backup" ? ["imp-backup"] : []), "imp-sum", ...(M.pick ? [M.pick] : []), "imp-review"];
		const job = [...(M.later && M.dest && M.dest.os ? ["imp-new"] : []), ...(M.install ? [...(!newCard() && ap("board", c) ? ["board"] : []), ...(newCard() ? [] : ["source"])] : [])];
		if (M.later) return ["device", "card", "action", ...job, ...end];
		if (bgOn()) return ["device", "card", "imp-sum", ...(M.pick ? [M.pick] : []), "imp-swap", ...(isPlan() ? [] : job), "imp-review"];
		return ["device", "card", ...job, ...end];
	};
	const over = () => { const f = free(); return f != null && need() > f; };
	// whether all of it goes on the card once it's erased: by the room worked out from the image, never the first guess
	const eraseFits = () => { const c = selected(); if (!c || !c.os || M.install || c.id === "planned" || !newCard() && !flow(c).includes("imp-new")) return false; const g = gamesRoom(c); return g.exact && need() <= g.bytes; };
	const pb = problem;
	problem = (s, c) => M.picked && s === "imp-sum" && M.plan && over() ? { text: "Not enough space on the card.", warn: true } : pb(s, c);
	const wn = writeName;
	writeName = () => M.picked ? (M.install ? "Install" : "Copy") : wn();
	Object.assign(TRACK, { "imp-src": "Migration Assistant", "imp-backup": "Card Backup", "imp-new": "Keep or Erase", "imp-sum": "Migration Settings", "imp-swap": "Swap Cards", "imp-review": "Review" });
	const nextAfter = (step) => { const f = flow(selected()); return TRACK[f[f.indexOf(step) + 1]]; };
	HEADS["imp-src"] = () => ["Migration Assistant", "Select what you're migrating from, and click " + nextAfter("imp-src") + ". To copy straight from a card, insert it first."];
	HEADS["imp-backup"] = () => ["Card Backup", null];
	HEADS["imp-new"] = () => ["This Card Already Has ZyperOS", null];
	// (a card with no volume name, one a Mac doesn't mount, or one named as its system: said once)
	const fromLine = () => { const n = M.from && M.from.card && M.from.card.name; return "From: " + srcName(M.from) + (M.from && M.from.folder ? " backup" : " card") + (n && n !== srcName(M.from) ? " · " + n : "") + (srcSize(M.from) ? " · " + srcSize(M.from) : ""); };
	HEADS["imp-swap"] = () => ["Swap Cards", null];
	HEADS["imp-sum"] = () => ["Migration Settings", null];
	// what the old system is, said whole: its card, or its backup on this computer
	const fromWhat = () => !M.from ? "" : M.from.folder ? (M.from.os ? "the " + M.from.os + " backup" : "the backup")
		: M.from.os ? "the " + M.from.os + " card" : "the card you're migrating from";
	window.zFrom = () => M.from && (M.from.os || M.from.folder) ? fromWhat() : "the card you're migrating from";
	HEADS["imp-review"] = () => HEADS["imp-sum"]();
	const newCard = () => M.picked && !M.later;
	// the card copied to: the one chosen, and no other in its place once past its page (one reader's swap gives it back,
	// perhaps under another name). Left as it was while the old card is found, and once the work has begun
	const cardKey = (c) => JSON.stringify([c.name, c.size_bytes, c.volume_id || ""]);
	const isOld = (c) => !!(M.from && M.from.card) && c.id === M.from.card.id && cardKey(c) === cardKey(M.from.card);
	function follow1() {
		if (!M.picked || state.screen !== "main" || state.install || state.step === "device" || state.step === "imp-src" || state.step === "imp-backup") return;
		const c = selected();
		if (wfPage() || state.step === "action" || !M.dest) {
			if (!c) { if (wfPage()) { M.dest = null; M.fresh = false; } return; }
			if (!M.dest || M.dest.key !== cardKey(c)) { M.dest = { key: cardKey(c), os: !!c.os }; M.fresh = false; }
			return;
		}
		if (!c || cardKey(c) !== M.dest.key) { const back = state.cards.find((x) => cardKey(x) === M.dest.key); state.cardId = back ? back.id : null; }
	}
	// the old cards that are in: another system's, known by its files; without one, whatever else is in
	const foundOld = () => { const l = oldCards(), known = l.filter((s) => s.os && s.os !== "ZyperOS"); return known.length ? known : l; };
	const known = () => oldCards().filter((s) => s.os && s.os !== "ZyperOS");
	// the only old card found is copied from; before Migration Settings, let go when it's taken out or another comes in
	function follow2() {
		if (!M.picked || state.screen !== "main" || state.install || state.step === "imp-backup" || M.one || M.from && M.from.folder) return;
		const l = known(), s = l.length === 1 && !looking.size ? l[0] : null, on = !["device", "card", "action", "imp-new", "board", "source"].includes(state.step);
		const drop = () => { M.from = null; M.plan = null; M.error = null; M.auto = false; };
		if (M.from && !M.from.backedUp && M.dest && cardKey(M.from.card) === M.dest.key) drop();
		if (M.from && M.auto && !on && M.from !== s) drop();
		// (one this computer can't read is read on Migration Settings: it may ask for the password)
		if (M.from || !s || s.ext4 && !s.src && !on) return;
		M.from = s; M.auto = true; M.plan = null; M.error = null;
		queueMicrotask(() => { if (M.from === s && !M.reading) readSource(s); });
	}
	const fromGone = () => M.picked && !!M.from && !!M.from.card && !M.from.backedUp && !state.cards.some(isOld);
	const gone = () => M.picked && !!M.dest && !selected();
	const hc = HEADS.card;
	HEADS.card = (c) => !newCard() ? hc(c)
		: ["Get Your Cards Ready", null];
	const trackCard = TRACK.card;
	Object.defineProperty(TRACK, "card", { get: () => !newCard() ? trackCard : "Cards", configurable: true });
	const trackGames = TRACK.games;
	Object.defineProperty(TRACK, "games", { get: () => M.picked && M.pick === "games" ? "Choose What to Copy" : trackGames, configurable: true });

	// ---- the pages ----------------------------------------------------------
	const main = $("main");
	const sec = (name) => {
		const s = h("section", { class: "step imp", "data-step": name, hidden: true });
		main.insertBefore(s, document.querySelector('.step[data-step="review"]'));
		return s;
	};
	const S = Object.fromEntries(IMP.map((n) => [n, sec(n)]));
	const row = (k, name, what, total, cls) => h("div", { class: "sum-row" + (cls ? " " + cls : "") },
		h("span", { class: "sum-k" }, icon(k), name), h("span", { class: "sum-v", text: what, title: what }), h("span", { class: "sum-s", text: total || "" }));

	// a card this computer can't read: what to do if the computer offers to erase it (the user, 2026-12-21: "they need
	// to be told to definitely not format or fix the disk")
	const EXT4_WARN = "If this computer offers to initialize, format or fix this card, do not let it: that would erase the card. Choose " + (isMac ? "Ignore" : "Cancel") + ".";
	// a system's tile: its handhelds, its card slot (filled when its card is in), its tint
	function osTile(os, s, extra) {
		const on = M.from && s && M.from === s, inn = !!s;
		const ids = ON[os] || [];
		const pics = h("span", { class: "imp-pics", "aria-hidden": "true" }, ...[...new Set(ids.map((i) => (DEVICES.find((d) => d.id === i) || {}).image || i))].slice(0, 3)
			.map((img) => h("img", { src: "3d/models/" + img + "-poster.webp", alt: "", draggable: "false" })));
		const zy = os === "ZyperOS";
		const slot = h("span", { class: "imp-slot", "aria-hidden": "true" }, inn ? h("span", { class: "sd" + (zy ? " zy" : " imp-label") }) : null);
		if (inn && !zy) slot.firstChild.style.setProperty("--hue", hueOf(os));
		const runs = zy ? "From another handheld, or a ZyperOS backup" : os && RUNS[os] ? "Runs on " + RUNS[os] : "Not recognized";
		const what = !inn ? "No card inserted" : s.ext4 ? "Do not format it" : (s.card.name || "") + " · " + Math.round(s.card.size_bytes / 1e9) + " GB";
		const t = h("button", { class: "tile imp-os" + (on ? " on" : "") + (inn ? " imp-in" : " imp-out") + (s && s.ext4 ? " imp-ext4" : ""), type: "button", role: "radio", "aria-checked": String(!!on),
			"data-imp": s ? s.key : "", "aria-disabled": !inn ? "true" : null,
			"data-tip": (os || "Other card") + "\n" + runs + "\n" + what + (s && s.ext4 ? "\n" + EXT4_WARN : "") + "\nNeeds 2 SD card readers",
			"aria-label": (os || "Other card") + ". " + runs + ". " + what + ". " + (s && s.ext4 ? EXT4_WARN + " " : "") + "Needs 2 SD card readers" },
			h("span", { class: "imp-sd", "aria-hidden": "true", text: "2 SD" }),
			pics,
			h("span", { class: "imp-os-body" },
				h("b", {}, h("span", { class: "imp-os-n", text: os || "Other card" })),
				h("span", { class: "imp-runs", text: zy ? runs : os && RUNS[os] ? RUNS[os] : "Read by its folders' names" }),
				h("span", { class: "imp-state" + (s && s.ext4 ? " imp-warn" : "") }, slot, h("span", { text: what }))));
		t.style.setProperty("--hue", zy ? 78 : hueOf(os));
		if (extra) t.classList.add(extra);
		return t;
	}
	// the destination card isn't an old card
	const oldCards = () => sources().filter((s) => !(M.dest && M.dest.key === cardKey(s.card)));
	function srcTiles() {
		const ss = oldCards();
		const byOs = new Map();
		for (const s of ss) if (s.os && ON[s.os] && !byOs.has(s.os)) byOs.set(s.os, s);
		const others = ss.filter((s) => !s.os || !ON[s.os] || byOs.get(s.os) !== s);
		const folderT = h("button", { class: "tile imp-os imp-in imp-folder-t" + (M.from && M.from.folder ? " on" : ""), type: "button", "data-imp": "folder",
			"data-tip": "Choose a folder…\nCopies a card's backup from this computer\nNeeds 1 SD card reader" },
			h("span", { class: "imp-sd", "aria-hidden": "true", text: "1 SD" }),
			h("span", { class: "imp-pics imp-folder-pic", "aria-hidden": "true" }, icon("folder")),
			h("span", { class: "imp-os-body" }, h("b", { text: M.from && M.from.folder ? srcName(M.from) + " backup" : "Choose a folder…" }),
				h("span", { class: "imp-runs", text: M.from && M.from.folder ? M.from.path : "Copies a card's backup from this computer" })));
		return [folderT, ...Object.keys(ON).map((os) => osTile(os, byOs.get(os))), ...others.map((s) => osTile(s.os, s))];
	}
	function drawSrc() {
		return;
	}
	const srcAsk = () => !M.reading && (!M.from || !!M.error);
	function srcWays() {
		const l = foundOld();
		const way = (on, key, pic, name, what, warn) => h("button", { class: "tile imp-way" + (on ? " on" : "") + (key ? "" : " imp-wait"), type: "button", role: "radio", "aria-checked": String(!!on), "aria-disabled": key ? null : "true", ...(key === "no" ? { "data-imp-one": "no" } : { "data-imp": key || "" }) },
			h("span", { class: "imp-way-pic", "aria-hidden": "true" }, ...pic), h("b", { text: name }), h("span", { class: warn ? "imp-way-warn" : "", text: what }));
		const sd = (x) => { const c = h("span", { class: "sd" + (x && x.os === "ZyperOS" ? " zy" : x ? " imp-label" : "") }); if (x && x.os !== "ZyperOS") c.style.setProperty("--hue", hueOf(x.os)); return [c]; };
		const folder = M.from && M.from.folder;
		const box = h("div", { class: "imp-src-box" }, h("div", { class: "tiles imp-ways", role: "radiogroup", "aria-label": "Copy from" },
			...(l.length ? l.map((x) => way(M.from === x, x.key, [sdPic(x.os || "From")], x.os ? "Use the " + x.os + " card" : "Use this card",
					[x.card.name !== x.os && x.card.name, srcSize(x), x.os ? "" : "System not recognized"].filter(Boolean).join(" · ") + (x.ext4 && !x.src ? ". " + EXT4_WARN : ""), x.ext4 && !x.src))
				: [way(false, null, [sdPic("")], looking.size ? "Reading the card…" : "Use a card", looking.size ? "" : "Insert it in a second SD card reader.")]),
			way(M.one === "no", "no", [icon("computer")], "Back up the card first", "For one SD card reader. Copies it to this computer, then to the ZyperOS card."),
			way(folder, "folder", [icon("folder")], folder ? srcName(M.from) + " backup" : "Copy from a backup folder", folder ? M.from.path : "Uses a backup that's already on this computer.")),
			h("p", { class: "imp-works", text: "Works with " + Object.keys(ON).filter((x) => x !== "ZyperOS").join(", ") + ", and cards from another ZyperOS handheld." }),
			M.error ? h("p", { class: "imp-err", text: M.error }) : "");
		return box;
	}
	// a backup: this computer, the system it's from written on its screen
	const pcPic = (os) => { const e = h("span", { class: "wf-pc pc-os", "aria-hidden": "true" }, icon("computer"), h("b", { text: os || "" })); if (os && os !== "ZyperOS") e.style.setProperty("--hue", hueOf(os)); else e.classList.add("zy"); return e; };
	const fromPic = (sub) => M.from && (M.from.folder || M.from.backedUp) ? pcPic(M.from.os) : sdPic(M.from ? srcName(M.from) : "", "", sub);
	// the strip over a page's choices; its Settings page and its Review have the same two, larger
	const TWO = ["games", "compress", "imp-new", "imp-swap", "board", "source"], twos = {};
	// what each is: a backup's own size, not its card's; a card not in yet only its size
	// where a folder is: a drive's or a share's own name, or "" for this computer
	const placeOf = (p) => { const m = String(p || "").match(/^\/Volumes\/([^/]+)|^\/(?:run\/)?media\/[^/]+\/([^/]+)|^\/mnt\/([^/]+)|^\\\\([^\\]+\\[^\\]+)/), d = /^[A-Za-z]:/.exec(p || ""); return m ? m[1] || m[2] || m[3] || m[4] : d && pcAt && /^[A-Za-z]:/.test(pcAt) && d[0].toUpperCase() !== pcAt.slice(0, 2).toUpperCase() ? d[0] : ""; };
	const onPlace = (p) => "on " + (placeOf(p) || "this computer");
	// "This computer / Documents / ZyperOS Backups", "Samsung T7 / Backups"
	const placeSaid = (p) => { const n = placeOf(p); return [n || "This computer", ...String(p).replace(n ? /^\/Volumes\/[^/]+|^\/(?:run\/)?media\/[^/]+\/[^/]+|^\/mnt\/[^/]+|^\\\\[^\\]+\\[^\\]+|^[A-Za-z]:/ : /^\/(?:Users|home)\/[^/]+|^[A-Za-z]:\\Users\\[^\\]+/, "").split(/[\\/]/).filter(Boolean)].join(" / "); };
	const srcAtPath = () => M.from.backedUp ? M.from.backedUp.path : M.from.path;
	const fromSub = (hh) => (M.from.folder || M.from.backedUp ? ["On " + (placeOf(srcAtPath()) || "this computer"), M.from.backedUp ? gb(M.from.backedUp.bytes) : M.from.bytes ? gb(srcAll()) : ""] : [hh || M.from.card && M.from.card.name, srcSize(M.from)]).filter(Boolean).join(" · ");
	const toSub = (c, hh) => !c ? "" : c.id === "planned" ? c.gb + " GB" : [hh || c.name, printedSize(c.size_bytes)].filter(Boolean).join(" · ");
	// in the footer, between Back and Next (the user, 2026-12-22: "somewhere else on the page so they don't take up so much room
	// at the top? That is prime real estate"): one place on every page, no room taken from the lists
	function footTwo(e) {
		// (agreed 2026-12-22, after seeing it small beside Easy and Advanced too: there it covered the install's progress)
		const b = $("bottom"), was = e.hidden || !e.isConnected;
		if (e.parentElement !== b) b.insertBefore(e, $("next"));
		e.hidden = false;
		if (was && !still1()) e.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260, easing: "ease-out" });
	}
	// leaving a page that has them: they fade, never vanish
	function footGone(e) {
		if (!e || e.hidden) return;
		const r = e.getBoundingClientRect(), g = !still1() && r.width && state.screen === "main" && !pageEnd("to") && e.cloneNode(true);
		e.hidden = true;
		if (!g) return;
		g.classList.add("two-ghost"); g.style.cssText = `left:${r.left}px;top:${r.top}px;width:${r.width}px;height:${r.height}px`;
		$("bottom").append(g); g.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 200, easing: "ease-in", fill: "forwards" }).onfinish = () => g.remove();
	}
	// the one whose files are on the page, lit, the other dimmed (the user, 2026-12-22)
	function look(e, at) { if ((e.dataset.look || "") !== at) e.dataset.look = at; }
	// ---- a picture goes from where it was chosen to its place (the user, 2026-12-22: "the moment the choices are confirmed for
	// source or destination, that icon should animate moving down to the footer, or wherever it is on the page")
	const boxOf = (e) => { const r = e && e.getBoundingClientRect(); return r && r.width ? { x: r.left, y: r.top, w: r.width, h: r.height } : null; };
	const FL_PIC = ".sdp, .wf-pc, .fdp, .sd";
	// where each picture is now: larger on Migration Settings, else in the footer
	const pagePic = (k) => { const l = state.screen === "main" && state.step === "imp-sum" ? document.querySelectorAll('.step[data-step="imp-sum"]:not([hidden]) .imp-from .imp-end') : [], e = l[k === "from" ? 0 : l.length - 1]; return e && e.offsetParent ? e.querySelector(FL_PIC) : null; };
	const pageEnd = (k) => { const p = pagePic(k); if (!p) return null; const r = p.getBoundingClientRect(), t = $("main").getBoundingClientRect().top; return endAway = r.top + r.height / 2 < t + (endAway ? 12 : 0), endAway ? null : p; };
	let endAway = false;
	const footEnd = (k) => { const e = [twos.e, pls.e].find((x) => x && !x.hidden && x.isConnected && x.offsetParent); return e ? (k === "from" ? e.firstElementChild : e.lastElementChild).querySelector(k === "from" ? ".plc > *, " + FL_PIC : FL_PIC) : null; };
	const endNow = (k) => pageEnd(k) || footEnd(k), real = (e) => e && !e.classList.contains("none") ? e : null;
	const flSpot = { from: null, to: null }, flLast = { from: "", to: "" }; let flChose = null, flCard = null;
	// (before a click changes the page: where they are, the picture on what was clicked, and the card chosen)
	document.addEventListener("click", (e) => {
		for (const k of ["from", "to"]) flSpot[k] = boxOf(real(endNow(k)));
		const b = e.target.closest && e.target.closest("button, label, [role=radio], .row");
		if (b && !b.closest("#bottom, .end-pop, .cu-card, .tcards")) flChose = { b: boxOf(b.querySelector(FL_PIC) || b), t: performance.now() };
		const on = state.step === "card" && !M.picked && document.querySelector('.step[data-step="card"] .row.on .sd');
		flCard = on ? boxOf(on) : null;
	}, true);
	document.addEventListener("drop", (e) => { flChose = { b: { x: e.clientX - 20, y: e.clientY - 20, w: 40, h: 40 }, t: performance.now() }; }, true);
	const inView = (b) => b && b.y > -b.h && b.y < innerHeight ? b : null;
	function addedAt() {
		const b = flChose && performance.now() - flChose.t < 120000 && inView(flChose.b); if (b) return b;
		const m = boxOf(document.querySelector('.step[data-step="games"]:not([hidden])')); return m && { x: m.x + m.w / 2 - 20, y: innerHeight * .4, w: 40, h: 40 };
	}
	// a card found by itself: from its slot's picture, as it was drawn
	let flSlot = null;
	const flSlotNow = () => { const l = state.step === "card" || wfSwap() ? [...document.querySelectorAll(".wf-step.on .sdp, .wf-step.on .wf-pc")].filter((x) => x.offsetParent) : []; return l.length ? boxOf(l[l.length - 1]) : null; };
	const flZ = .6, flW = 8.5, flD = flW * Math.sqrt(1 - flZ * flZ), flS = (t) => 1 - Math.exp(-flZ * flW * t) * (Math.cos(flD * t) + flZ * flW / flD * Math.sin(flD * t)), flE = (t) => t < .5 ? 2 * t * t : 1 - (2 - 2 * t) ** 2 / 2;
	// (the spring's recoil is a share of the way: from far off that was some 50px. Never more than this: the user, 2026-12-22)
	const FL_BACK = 30, FL_PULL = 14;
	// (gets there with just the speed that takes it FL_BACK past, then a spring: a limit on the way over held it still in the air)
	const flArr = (t, ms, far) => { const T = .34, W = 13, Z = .42, D = W * Math.sqrt(1 - Z * Z), s = t * ms, B = Math.min(FL_BACK, far * .25) / far, v = B * W / .588; if (s < T) { const u = s / T, m = v * T; return u * u * (3 - 2 * u) + u * u * (u - 1) * m; } const b = s - T; return 1 + Math.exp(-Z * W * b) * v / D * Math.sin(D * b); };
	const flOn = new Map(), flAir = { from: null, to: null };
	// pic(): the picture it becomes, looked for on every frame (the page may be sliding in, or drawn again)
	// (k: one of the two. Where it is once it's there is kept, for its way back; one sent back before that starts where it is
	// in the air, and the first flight ends)
	function fly(pic, from, delay, own, k) {
		const el = pic(); if (!el || !from || still1() || document.hidden || flOn.size > 5) return;
		const lay = h("div", { class: "fly " + (el.closest(".two") ? "two" : "imp-from"), "aria-hidden": "true" }), c = own || el.cloneNode(true), id = {}; c.style.margin = "0"; c.style.visibility = "";
		lay.append(c); document.body.append(lay);
		let t0 = 0, held = null; const MS = window.zFlyMS || 1200, hold = (e) => { if (held === e) return; if (held) held.style.visibility = ""; held = e; if (e && !own && e.matches(FL_PIC)) e.style.visibility = "hidden"; };
		const done = () => { hold(null); flOn.delete(id); lay.remove(); if (k && flAir[k] && flAir[k].c === c) { flAir[k] = null; const at = boxOf(pic()); if (at) flSpot[k] = at; } };
		const old = k && flAir[k]; if (k) flAir[k] = { c, done }; if (old) old.done();
		flOn.set(id, done); hold(el);
		const step = (now) => {
			if (!flOn.has(id)) return;
			const e = pic(), r = boxOf(e); if (!r) return done();
			hold(e); if (!t0) t0 = now + (delay || 0);
			if (!e.closest("#bottom") && from.y - r.y > 60) {
				const w = c.offsetWidth || r.w, hh = c.offsetHeight || r.h, pic1 = !own && e.matches(FL_PIC), s1 = pic1 ? r.h / hh : .4, s0 = Math.min(1.6, from.h / hh), slow = (window.zFlyMS || 1200) / 1200, t = Math.max(0, (now - t0) / 1000 / slow);
				const x0 = from.x + from.w / 2, y0 = from.y + from.h / 2, x1 = r.x + r.w / 2, y1 = r.y + r.h / 2, P = FL_PULL ? .24 : 0, low = y0 + Math.max(0, Math.min(FL_PULL, innerHeight - 1 - y0 - from.h / 2)), G = 4600;
				const over = Math.min(FL_BACK * 1.3, (low - y1) * .25), v0 = Math.sqrt(2 * G * (low - y1 + over)), T = (v0 + Math.sqrt(2 * G * over)) / G, H = []; for (let n = over * .3; n > .5; n *= .45) H.push(n);
				const L = H.map((n) => 2 * Math.sqrt(2 * n / G)), all = T + L.reduce((n, x) => n + x, 0), b = t - P, wind = P ? Math.min(1, t / P) : 1, in1 = 1 - (1 - wind) ** 2, u = Math.max(0, Math.min(1, b / T));
				let h = b - T, n = 0; while (h > 0 && n < L.length && h > L[n]) h -= L[n++];
				const cy = b < 0 ? y0 + (low - y0) * in1 : b < T ? low - v0 * b + G * b * b / 2 : n < H.length ? y1 - Math.sqrt(2 * G * H[n]) * h + G * h * h / 2 : y1;
				// (its lower edge stays put while it's squashed; as long as it's fast, it's long; landing gives it a small squash)
				const k = Math.min(1, FL_PULL / 14), sq = b < 0 ? in1 : b < T ? Math.max(0, 1 - b / .04) : n < H.length ? .35 * .5 ** n * Math.max(0, 1 - h / .05) : 0, st = b < 0 || b > T ? 0 : Math.min(1, b / .04) * Math.abs(v0 - G * b) / v0, sy = 1 - .26 * k * sq + .2 * k * st, sx = 1 + .16 * k * sq - .1 * k * st, s = s0 + (s1 - s0) * u;
				c.style.transform = `translate(${x0 + (x1 - x0) * u - w / 2}px, ${cy + (sy < 1 ? hh * s * (1 - sy) / 2 : 0) - hh / 2}px) scale(${s * sx}, ${s * sy})`; if (!pic1) c.style.opacity = String(Math.max(0, Math.min(1, 1 - (b - T) * 4)));
				if (b > all) return done(); return void requestAnimationFrame(step);
			}
			if (e.closest("#bottom")) {
				const w = c.offsetWidth || r.w, hh = c.offsetHeight || r.h, pic1 = !own && e.matches(FL_PIC), s1 = pic1 ? r.h / hh : .4, s0 = Math.min(1.6, from.h / hh), slow = (window.zFlyMS || 1200) / 1200, G = 4600;
				const x0 = from.x + from.w / 2, y0 = from.y + from.h / 2, x1 = r.x + r.w / 2, y1 = r.y + r.h / 2, T = .3 + .14 * Math.min(1, Math.max(0, y1 - y0) / 500), t = Math.max(0, (now - t0) / 1000 / slow);
				const a = Math.min(1, t / T), s = s0 + (s1 - s0) * a, floor = innerHeight - hh * s1 / 2 - 1, up = Math.max(4, floor - y1), back = FL_BACK * Math.min(1.3, (Math.max(0, floor - y0) * 1.85 / T / 2520) ** 1.5), H = [], rise = Math.sqrt(2 * (up + back) / G), first = rise + Math.sqrt(2 * back / G);
				for (let n = back * .52; n > .5; n *= .52) H.push(n);
				const L = H.map((n) => 2 * Math.sqrt(2 * n / G)), all = T + first + L.reduce((n, x) => n + x, 0);
				// (off the edge and over its place, then on its place, each hop half the last, as a dropped ball's)
				let b = t - T, k = -1; if (b > first) { b -= first; k = 0; while (k < L.length && b > L[k]) b -= L[k++]; }
				const over = t >= all, g0 = k < 0 ? floor : y1, v = Math.sqrt(2 * G * (k < 0 ? up + back : H[k] || 0)), cy = t < T ? y0 + (floor - y0) * a * a * (1.15 - .15 * a) : over ? y1 : g0 - (v * b - G * b * b / 2);
				const hit = t < T ? 0 : Math.max(0, 1 - b / (k < 0 ? .09 : .05)) * (k < 0 ? 1 : .45 * .6 ** k) * Math.min(1, .2 + back / 38), sy = 1 - .2 * hit, sx = 1 + .14 * hit, u = Math.min(1, t / all), across = 1 - (1 - u) ** 2;
				c.style.transform = `translate(${x0 + (x1 - x0) * across - w / 2}px, ${cy + hh * s * (1 - sy) / 2 - hh / 2}px) scale(${s * sx}, ${s * sy})`; if (!pic1) c.style.opacity = String(Math.max(0, Math.min(1, (all - t) * 4)));
				if (over) return done(); return void requestAnimationFrame(step);
			}
			const t = Math.max(0, Math.min(1, (now - t0) / MS)), far = Math.hypot(r.x - from.x, r.y - from.y) || 1, p0 = flArr(t, MS / 1000, far), p = p0, pOld = p0 > 1 ? 1 + (FL_BACK ? FL_BACK * Math.tanh((p0 - 1) * far / FL_BACK) : 0) / far : p0, px = p * .5 + flE(t) * .5, w = c.offsetWidth || r.w, hh = c.offsetHeight || r.h;
			const s0 = Math.min(1.6, from.h / hh), s = s0 + ((own || !e.matches(FL_PIC) ? .4 : r.h / hh) - s0) * p, cx = from.x + from.w / 2 + (r.x + r.w / 2 - from.x - from.w / 2) * px, cy = from.y + from.h / 2 + (r.y + r.h / 2 - from.y - from.h / 2) * p;
			c.style.transform = `translate(${cx - w / 2}px, ${cy - hh / 2}px) scale(${s})`; if (own || !e.matches(FL_PIC)) c.style.opacity = String(Math.min(1, (1 - t) * 4));
			if (t >= 1) done(); else requestAnimationFrame(step);
		};
		step(performance.now());
	}
	// the buttons beside them are other widths on every page: they glide to their new places, followed on every frame
	const flGl = new Map(); let flGlOn = false, flGlEnd = 0;
	function glide() {
		flGlEnd = performance.now() + 700; if (flGlOn || still1()) return;
		flGlOn = true; let was = performance.now();
		const step = (now) => {
			const dt = Math.min(.034, Math.max(.001, (now - was) / 1000)); was = now; let busy = now < flGlEnd;
			for (const e of [twos.e, pls.e]) for (const x of e ? e.children : []) {
				const w = x.getBoundingClientRect();
				if (e.hidden || !w.width) { flGl.delete(x); x.style.translate = ""; continue; }
				const o = flGl.get(x) || { d: 0, v: 0, at: null }, at = w.left - o.d;
				// (it had been there: from where it was seen, on the spring)
				if (o.at != null && Math.abs(at - o.at) > .5) o.d -= at - o.at;
				o.at = at; const k = 90, c = 17; o.v += (-k * o.d - c * o.v) * dt; o.d += o.v * dt;
				if (Math.abs(o.d) < .3 && Math.abs(o.v) < 4) { o.d = 0; o.v = 0; } else busy = true;
				x.style.translate = o.d ? o.d + "px 0" : ""; flGl.set(x, o);
			}
			if (busy && !document.hidden) requestAnimationFrame(step); else { flGlOn = false; for (const [x] of flGl) x.style.translate = ""; for (const o of flGl.values()) { o.d = o.v = 0; } }
		};
		step(was);
	}
	// (found with no slot shown: from the first card pictured on the page)
	const flAny = () => boxOf([...document.querySelectorAll('.step[data-step="card"]:not([hidden]) .sdp, .step[data-step="card"]:not([hidden]) .sd')].find((x) => x.offsetParent));
	const flGo = {}, flSeen = { from: -1e4, to: -1e4 };
	// after every draw: a picture somewhere new came from where it was, or from where it was just chosen
	function landed() {
		for (const k of ["from", "to"]) {
			const pg = real(pageEnd(k)), ft = real(footEnd(k)), at = pg ? "page" : ft ? "foot" : "";
			const now = performance.now(), go = flGo[k]; if (at && at !== flLast[k] && !(k === "from" && !M.picked) && !(go && go.at === at && now - go.t < 1000)) {
				flGo[k] = { at, t: now };
				// (scrolled out of the page: from where it is on it now, not from where it was last seen standing still, which may be the footer)
				// (still on its way there: from where it is in the air)
				const out = at === "foot" && flLast[k] === "page" ? boxOf(pagePic(k)) : null, b = flAir[k] ? boxOf(flAir[k].c) : out ? { ...out, y: Math.max(out.y, $("main").getBoundingClientRect().top - out.h / 2) } : flLast[k] || now - flSeen[k] < 3000 && flSpot[k] ? flSpot[k] : k === "to" && flCard ? flCard : flChose && performance.now() - flChose.t < 1500 ? inView(flChose.b) : flSlot || flAny();
				fly(() => real(at === "page" ? pageEnd(k) : footEnd(k)), b, flAir[k] ? 0 : k === "to" ? 90 : 0, null, k);
			}
			flLast[k] = at; if (at) { flSeen[k] = now; const b = boxOf(pg || ft); if (b && !flOn.size) flSpot[k] = b; }
		}
		flCard = null; flSlot = flSlotNow(); glide();
	}
	// ---- every place files were added from: [{ kind, os, name, path, what }], each once
	const PL_PX = { games: "cart", bios: "bios", music: "songs", menu: "menu-music", books: "audiobook", videos: "video" }, PL_SAY = { games: "Games", bios: "BIOS", music: "Music", menu: "Menu music", books: "Audiobooks", videos: "Videos" };
	function places() {
		const g = state.games, m = new Map(), dirs = (g.scan && g.scan.folders) || [];
		const add = (p, what) => {
			const win = p.includes("\\"), sep = win ? "\\" : "/", vol = win ? p.match(/^([D-Z]:)/) : p.match(/^\/Volumes\/[^/]+/), bk = p.match(/^(.*ZyperOS Backups[\\/][^\\/]+)/);
			const file = !dirs.includes(p) && /\.[a-z0-9]{1,5}$/i.test(p), dir = file ? p.slice(0, p.lastIndexOf(sep)) : p, at = bk ? bk[1] : vol ? vol[0] : dir;
			let x = m.get(at);
			if (!x) {
				const card = vol && !bk && state.cards.find((c) => c.volume === at), s = card && [...seen.values()].find((v) => v.card.id === card.id && v.os), nm = at.slice(at.lastIndexOf(sep) + 1) || at;
				const os = bk ? nm.replace(/ (card|backup).*$/, "") : card ? card.os || (s && s.os) || "" : "";
				m.set(at, x = { kind: bk ? "backup" : vol ? "card" : "folder", os, name: bk ? os + " backup" : vol ? (os && os !== nm ? os + " card" : nm) : nm, path: at, what: [], src: [] });
			}
			if (!x.what.includes(what)) x.what.push(what);
			x.src.push([p, what]);
		};
		for (const p of g.paths) add(p, "games");
		for (const f of g.biosFound || []) add(f.path, "bios");
		for (const k of AV_KINDS) for (const p of state.av.paths[k]) add(p, k);
		return stackOrder([...m.values()]);
	}
	const placePic = (x) => x.kind === "backup" ? pcPic(x.os) : x.kind === "card" ? sdPic(x.os || "SD") : h("span", { class: "fdp" + (x.none ? " none" : ""), "aria-hidden": "true" }, icon("folder"), x.what[0] ? h("img", { class: "px", src: "px/" + PL_PX[x.what[0]] + ".png", width: 20, height: 20, alt: "" }) : null);
	// (the ones with a system's name in front, where it's read whole; then folders of different things before more of one)
	const stackOrder = (l) => { const had = new Set(), first = [], more = []; for (const x of l.filter((y) => y.kind !== "folder").concat(l.filter((y) => y.kind === "folder"))) { const k = x.kind === "folder" ? x.what[0] : x.path; (had.has(k) ? more : first).push(x); had.add(k); } return [...first, ...more]; };
	const stack = (l) => h("span", { class: "plc", "aria-hidden": "true" }, ...l.slice(0, 3).map((x) => { const e = placePic(x); e.dataset.at = x.path; return e; }), l.length > 3 ? h("b", { class: "plc-n", text: "+" + (l.length - 3) }) : null);
	// from the card being confirmed to the end of the copy (the user, 2026-12-22: "are there other places where this could go?")
	const PL_STEPS = ["action", "setup", "board", "source", "games", "compress", "review", "summary"];
	const placesOn = () => !M.picked && !!selected() && state.action !== "drive" && (state.screen === "main" ? PL_STEPS.includes(state.step) : state.screen === "working" && !!pls.e);
	// (files are copied from somewhere, or may be: not an update, nor New Install with games later)
	const plFiles = (l) => l.length > 0 || state.screen === "main" && (state.action === "games" || !state.action || state.action === "fresh" && state.setup !== "later" || ["games", "compress"].includes(state.step));
	const plFlew = new Map(), pls = {};
	function drawPlaces() {
		const on = placesOn();
		document.body.classList.toggle("has-places", on);
		if (!on) return footGone(pls.e);
		const c = selected(), l = places(), many1 = l.length > 1;
		const e = pls.e || (pls.e = h("div", { class: "two two-pl" }, endBtn("from", "plc-b"), arrow(), endBtn("to")));
		const fresh = state.action === "fresh", os = fresh || c.device ? "ZyperOS" : c.os || "SD", dest = [fresh ? "New ZyperOS card" : c.device ? "ZyperOS card" : c.os ? c.os + " card" : c.name || "SD card", toSub(c, fresh ? DEVICE[state.device] || "" : handheldOf(c))];
		const from = l.length ? [many1 ? l.length + " places" : l[0].name, many1 ? l.map((x) => x.name).join(", ") : l[0].kind === "folder" || l[0].kind === "backup" ? "On this computer" : l[0].path.split(/[\\/]/).pop()] : state.step === "games" && !state.basic && state.games.view === "card" ? ["No files added", "Optional"] : ["No files yet", "Add from this computer"];
		const key = JSON.stringify([l.map((x) => [x.kind, x.os, x.path, x.what[0]]), from, dest, os]);
		if (e.dataset.key !== key) {
			const first = !e.dataset.key || e.hidden, was = e.dataset.f, wasTo = e.dataset.to; e.dataset.to = JSON.stringify([dest, os]); e.dataset.key = key; e.dataset.f = JSON.stringify(l.map((x) => x.path));
			const words = (t, d) => h("span", { class: "imp-end-t" }, h("small", { text: t }), h("b", { text: d[0] }), h("span", { text: d[1], title: d[1] }));
			const b = e.querySelector(".plc-b"); b.replaceChildren(l.length ? stack(l) : h("span", { class: "plc" }, placePic({ kind: "folder", what: [], none: true })), words("From", from));
			if (wasTo !== e.dataset.to) { e.lastElementChild.replaceChildren(sdPic(os), words("To", dest)); if (!first && !still1()) e.lastElementChild.animate([{ opacity: .2 }, { opacity: 1 }], { duration: 320, easing: "ease-out" }); }
			// each one just added comes down from where it was added; one that's past the first three goes into the count
			const had = JSON.parse(was || "[]"), now = performance.now(), add = first ? [] : l.filter((x) => !had.includes(x.path) && !(now - (plFlew.get(x.path) || -1e4) < 4000)); for (const x of add) plFlew.set(x.path, now);
			add.slice(0, 4).forEach((x, i) => { const n = l.indexOf(x), pic = () => pls.e.hidden ? null : [...pls.e.querySelectorAll(".plc > *")].find((y) => y.dataset.at === x.path) || pls.e.querySelector(".plc-n"); fly(pic, addedAt(), i * 90, n < 3 ? null : placePic(x)); });
		}
		e.firstElementChild.classList.toggle("plc-0", !l.length);
		e.classList.toggle("alone", !plFiles(l)); e.firstElementChild.disabled = !plFiles(l);
		look(e, !l.length || state.screen !== "main" ? "" : state.step === "games" ? !state.basic && state.games.view === "card" ? "to" : "from" : state.step === "compress" ? "from" : "");
		footTwo(e);
	}
	let endsNow = null, endsAt = null;
	$("main").addEventListener("scroll", () => { if (state.step !== "imp-sum" || !M.picked || !endsNow) return; const at = !!pageEnd("to"); if (endsAt !== at) { endsAt = at; endsNow(); } }, { passive: true });
	// (its page is drawn before it is shown: its pictures are there to go to from the moment it shows)
	new MutationObserver(() => { if (endsNow && M.picked) endsNow(); }).observe(S["imp-sum"], { attributes: true, attributeFilter: ["hidden"] });
	const endBtn = (k, cls, ...kids) => h("button", { type: "button", class: "end-b imp-end" + (cls ? " " + cls : ""), "data-end": k, "aria-haspopup": "dialog", "aria-expanded": "false" }, ...kids);
	const EP = { e: null, k: "", at: "", key: "" }, epAt = () => state.screen + " " + state.step;
	// (the one clicked: Migration Settings has From and To at its top and, scrolled, in the footer. Drawn again, the one in its place)
	const epBtn = () => { const l = [...document.querySelectorAll(`[data-end="${EP.k}"]`)].filter((x) => x.offsetParent && !x.closest(".two-ghost, .fly")); return l.find((x) => x === EP.b) || l.find((x) => !!x.closest(".two") === EP.foot) || l[0]; };
	function endClose(focus) {
		const p = EP.e; if (!p) return;
		const b = epBtn(); EP.e = null; for (const x of document.querySelectorAll("[data-end]")) x.setAttribute("aria-expanded", "false");
		if (focus && b) b.focus({ preventScroll: true });
		if (still1()) return p.remove();
		p.style.pointerEvents = "none"; p.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 140, easing: "ease-in", fill: "forwards" }).onfinish = () => p.remove();
	}
	// a page that can be gone to from here (go()'s own rules: a New Install's order, and a stop on this page)
	function canGo(step) {
		if (state.screen !== "main") return false;
		const f = flow(selected()), i = f.indexOf(step), n = f.indexOf(state.step);
		if (i < 0 || i > n && blocker(selected())) return false;
		// (a New Install: never past its install, whose own button starts it, nor back before it once it has)
		return !gamesFirst() || (state.install ? step === "games" : i < n);
	}
	// what's selected from each place, each file counted once
	function placeBytes(l) {
		const by = new Map(l.map((x) => [x, { n: 0, b: 0 }])), add = (p, what, n) => { const x = l.find((y) => y.src.some(([s, w]) => w === what && under(p, s))); if (x) { const o = by.get(x); o.n++; o.b += n; } };
		for (const x of picked()) if (x.game.card !== "same") add(x.game.path, "games", x.bytes);
		const bp = new Set(biosPicks().map((b) => b.path)); for (const f of biosAllFound()) if (bp.has(f.path)) add(f.path, "bios", f.bytes);
		for (const k of AV_KINDS) for (const it of avItems(k)) for (const t of it.tracks) if (avOn(k, it, t)) add(it.source, k, t.bytes);
		return by;
	}
	const epRow = (pic, name, sub, side) => h("li", {}, h("span", { class: "ep-pic" }, pic), h("span", { class: "ep-w" }, h("b", { text: name, title: name }), ...[].concat(sub).filter(Boolean).map((t) => h("span", { text: t, title: t }))), side || null);
	const epFact = (k, v, cls) => h("div", { class: "ep-f" + (cls ? " " + cls : "") }, h("span", { text: k }), h("b", { text: v }));
	const epGo = (text, fn, cls) => h("button", { type: "button", class: cls || "src-btn", text, onclick: () => { sfx("tap"); endClose(); fn(); } });
	const viewTo = (v) => { const b = document.querySelector(`.gt-view [data-view="${v}"]`); if (b && state.games.view !== v) b.click(); };
	const toFiles = () => { if (state.step !== "games") go("games"); setTimeout(() => viewTo("add"), 0); };
	const toManage = () => { if (state.basic) { state.basic = false; render(); } if (state.step !== "games") go("games"); setTimeout(() => viewTo("card"), 0); };
	const oneOf = (w) => w.map((x, i) => i && x !== "bios" ? PL_SAY[x].toLowerCase() : PL_SAY[x]).join(", ");
	function epFrom() {
		const busy = state.screen !== "main";
		if (M.picked) {
			const hh = M.from.os === "ZyperOS" ? handheldOf(M.from.card) : "", back = M.from.folder || M.from.backedUp, rows = [epRow(fromPic(), (M.from.os || "Other") + (back ? " backup" : " card"), [fromSub(hh), M.from.path && pathShown(M.from.path)])];
			const sel = M.plan && !busy ? [epFact("Selected to copy", gb(need()))] : [];
			return ["Copying from", rows, sel, busy ? [] : [M.plan && !["card", "games"].includes(state.step) ? epGo("Choose what to copy…", () => { M.chose = true; openPage("games"); setTimeout(() => $("src-files").click(), 0); }) : null, state.step !== "card" ? epGo("Change source…", () => go("card"), spotBad() ? "src-btn ep-go" : null) : null]];
		}
		const l = places(), by = placeBytes(l), g = state.games, all = basicBytes(), sum = [...by.values()].reduce((n, x) => n + x.b, 0), here = state.step === "games" && (state.basic || g.view === "add");
		const rows = l.map((x) => { const o = by.get(x), li = epRow(placePic(x), x.name, [oneOf(x.what) + " · " + (o.n ? size(o.b) + " selected" : g.scanning && x.what.includes("games") ? "looking…" : "nothing selected"), pathShown(x.path)],
			busy ? null : h("button", { type: "button", class: "link ep-x", text: "Remove", "aria-label": "Remove " + x.name, onclick: (e) => { sfx("tap"); epRemove(x, e.currentTarget.closest("li")); } })); li.dataset.at = x.path; return li; });
		const add = !busy && !here && canGo("games") ? epGo("Add files…", toFiles) : null;
		if (!l.length) rows.push(epRow(placePic({ kind: "folder", what: [], none: true }), "No files yet", here ? "Added files are listed here" : add ? "" : "They're added in a later step, Add Files"));
		// (the last place taken off, while that's the last change: a message would cover the panel, and Easy has no Undo button)
		const last = !busy && window.addLast ? window.addLast() : "", undo = /^remove “.*”$/.test(last) && plKept.size ? h("button", { type: "button", class: "link", text: "Undo " + last, onclick: () => { sfx("tap"); window.addUndo(); if (EP.e) EP.e.focus({ preventScroll: true }); } }) : null;
		return ["Copying from" + (l.length > 1 ? " " + l.length + " places" : ""), rows, l.length && all ? [all - sum > 1e5 ? epFact("Box art and extras", size(all - sum)) : null, epFact("Selected to copy", size(all))] : [], [add, undo]];
	}
	function epTo() {
		const busy = state.screen !== "main", c = M.picked ? selected() || (M.size && !M.dest ? planned() : null) : selected();
		if (!c) return ["Copying to", [epRow(sdPic(""), "No card yet", "The card you're migrating to")], [], []];
		const fresh = M.picked ? M.install || !c.os : state.action === "fresh", hh = c.id === "planned" ? "" : handheldOf(c), zy = fresh || c.device || M.picked;
		const row = epRow(sdPic(zy ? "ZyperOS" : c.os || "SD"), fresh ? "New ZyperOS card" : zy ? "ZyperOS card" : c.os ? c.os + " card" : c.name || "SD card", c.id === "planned" ? [c.gb + " GB", "Not in the reader yet"] : [!fresh && hh, [c.name !== hh && c.name, printedSize(c.size_bytes), c.reader && c.reader !== c.name ? c.reader : ""].filter(Boolean).join(" · ")]);
		const later = state.action === "fresh" && state.setup === "later" && !M.picked, n = M.picked ? (M.plan ? need() : 0) : basicBytes(), fr = M.picked ? (M.plan ? M.install ? gamesRoom(c).bytes : free() : null) : later ? null : roomLeft(c), facts = [];
		if (!busy && fr != null) {
			facts.push(epFact(fresh ? "Free after the install" : cardFreed() ? "Free after deletions" : "Free now", size(fr)));
			if (n) facts.push(epFact("Selected to copy", size(n)), n > fr ? epFact("Will not fit", size(n - fr) + " more than it can hold", "over") : epFact("Free after copying", size(fr - n), "sum"));
		} else if (busy && n) facts.push(epFact("Selected to copy", size(n)));
		const man = !busy && !M.picked && state.action === "games" && c.volume && canGo("games") && !(state.step === "games" && !state.basic && state.games.view === "card");
		return ["Copying to", [row], facts, busy ? [] : [man ? epGo("Manage SD card", toManage) : null, state.step !== "card" && (M.picked ? !state.install : canGo("card")) ? epGo("Change card…", () => go("card"), M.picked && spotBad() ? "src-btn ep-go" : null) : null]];
	}
	// a place taken off: all that was added from it, and what was chosen in it, back with Undo (the list's own history)
	const plKey = () => JSON.stringify([state.games.paths, (state.games.biosFound || []).map((f) => f.path)]), plKept = new Map();
	const plKeep = () => { const g = state.games; plKept.set(plKey(), { paths: g.paths.slice(), bios: (g.biosFound || []).slice(), scan: g.scan, on: new Set(g.on), sel: new Set(g.sel), own: g.own, refused: new Map(g.refused) }); };
	window.zPlSnap = plKey;
	window.zPlLoad = (k) => {
		const o = plKept.get(k), g = state.games; if (!o || k === plKey()) return;
		g.paths = o.paths.slice(); g.biosFound = o.bios.slice(); g.scan = o.scan; g.on = new Set(o.on); g.sel = new Set(o.sel); g.own = o.own; g.refused = new Map(o.refused);
		if (g.paths.length && !g.scan) scanGames(); else render();
	};
	function epRemove(x, li) {
		const act = () => window.addRecord("remove “" + x.name + "”", () => {
			plKeep();
			for (const [p, w] of x.src) if (w === "games") removeGamePath(p); else if (w !== "bios") avRemoveSource(w, p);
			if (x.what.includes("bios")) { const s = new Set(x.src.filter(([, w]) => w === "bios").map(([p]) => p)); state.games.biosFound = biosAllFound().filter((f) => !s.has(f.path)); }
			render(); plKeep();
		});
		const end = () => { act(); endDraw(); if (EP.e) EP.e.focus({ preventScroll: true }); };
		li.style.pointerEvents = "none"; EP.hold = true;
		if (still1()) { EP.hold = false; return end(); }
		li.animate([{ height: li.offsetHeight + "px", opacity: 1, overflow: "clip" }, { height: "0px", marginBottom: "-10px", opacity: 0, overflow: "clip" }], { duration: 260, easing: "ease-out", fill: "forwards" }).onfinish = () => { EP.hold = false; end(); };
	}
	function endPlace() {
		const b = epBtn(), p = EP.e; if (!b) return endClose();
		const r = b.getBoundingClientRect(); p.style.left = Math.max(12, Math.min(r.left, innerWidth - p.offsetWidth - 12)) + "px";
		if (r.top > innerHeight / 2) { p.style.bottom = innerHeight - r.top + 8 + "px"; p.style.maxHeight = r.top - 24 + "px"; } else { p.style.top = r.bottom + 8 + "px"; p.style.maxHeight = innerHeight - r.bottom - 24 + "px"; }
	}
	// the names only where both fit whole beside the page's own buttons
	const endSeen = new WeakSet();
	function endFit() {
		for (const e of [twos.e, pls.e]) { if (!e) continue;
			// (their own room too: the footer's words beside them grow as files are copied, with nothing drawn again)
			if (!endSeen.has(e)) { endSeen.add(e); endRoom.observe(e); }
			if (e.hidden || !e.clientWidth) continue; e.classList.remove("tight"); const l = [...e.children], w = l.reduce((n, x) => n + x.scrollWidth, 9 * (l.length - 1)); e.classList.toggle("tight", e.clientWidth <= 500 && w > e.clientWidth); }
	}
	const endRoom = new ResizeObserver(endFit); endRoom.observe($("bottom")); endRoom.observe($("next"));
	// drawn with the page: sums change as files are found or taken off; another page closes it
	function endDraw() {
		endFit();
		for (const [i, x] of [...document.querySelectorAll('.step[data-step="imp-sum"] .imp-from')].flatMap((f) => { const l = [...f.querySelectorAll(".imp-end")]; return l.length > 1 ? [[0, l[0]], [1, l[l.length - 1]]] : []; })) if (!x.dataset.end) { x.dataset.end = i ? "to" : "from"; x.setAttribute("role", "button"); x.tabIndex = 0; x.setAttribute("aria-haspopup", "dialog"); x.setAttribute("aria-expanded", "false"); x.dataset.tip = i ? "See the free space, or change the card" : "See the files, or change the source"; }
		if (!EP.e || EP.hold) return;
		if (EP.at !== epAt() || !epBtn()) return endClose();
		const [title, rows, facts, btns] = EP.k === "from" ? epFrom() : epTo(), fs = facts.filter(Boolean), bs = btns.filter(Boolean), key = JSON.stringify([title, rows.map((x) => x.textContent), fs.map((x) => x.textContent), bs.map((x) => x.textContent)]);
		epBtn().setAttribute("aria-expanded", "true");
		if (EP.key === key) return;
		const p = EP.e, was = EP.key ? p.offsetHeight : 0, had = new Set([...p.querySelectorAll("li")].map((x) => x.dataset.at)), top = p.scrollTop; EP.key = key;
		p.setAttribute("aria-label", title);
		p.replaceChildren(h("b", { class: "ep-t", text: title }), h("ul", {}, ...rows), ...(fs.length ? [h("div", { class: "ep-fs" }, ...fs)] : []), ...(bs.length ? [h("div", { class: "ep-bs" }, ...bs)] : [])); p.scrollTop = top;
		if (was && !still1()) { const now = p.offsetHeight; if (Math.abs(now - was) > 2) p.animate([{ height: was + "px" }, { height: now + "px" }], { duration: 300, easing: SPRING }); for (const x of p.querySelectorAll("li")) if (!had.has(x.dataset.at)) x.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260 }); }
	}
	function endOpen(b) {
		const k = b.dataset.end, same = EP.e && EP.k === k; endClose(); if (same) return;
		Object.assign(EP, { k, b, foot: !!b.closest(".two"), at: epAt(), key: "", hold: false, e: h("div", { class: "end-pop", role: "dialog", tabindex: "-1" }) });
		document.body.append(EP.e); endDraw(); endPlace(); if (!EP.e) return;
		EP.e.focus({ preventScroll: true });
		if (!still1()) EP.e.animate([{ opacity: 0, transform: "translateY(6px)" }, { opacity: 1, transform: "none" }], { duration: 260, easing: SPRING });
	}
	document.addEventListener("click", (e) => { const b = e.target.closest && e.target.closest("[data-end]"); if (b && !b.disabled) { e.stopPropagation(); sfx("tap"); endOpen(b); } }, true);
	document.addEventListener("pointerdown", (e) => { if (EP.e && !e.target.closest(".end-pop, [data-end], .mk-toast")) endClose(); }, true);
	document.addEventListener("keydown", (e) => {
		if (e.key === "Escape" && EP.e) { e.stopPropagation(); e.preventDefault(); return endClose(true); }
		const b = (e.key === "Enter" || e.key === " ") && e.target.matches && e.target.matches('[data-end][role="button"]') && e.target; if (b) { e.preventDefault(); e.stopPropagation(); endOpen(b); }
	}, true);
	addEventListener("resize", () => endClose());
	window.zMig = { get M() { return M; }, migrate, spaceHow: () => spaceHow(), need: () => need(), free: () => free(), over: () => over(), eraseFits: () => eraseFits(), fit: () => fitNow(), least: () => !!M.slide && slReady() && slJust() == null,
		waiting: () => !!M.slide && !slReady(), list: (tab) => { if (state.step !== "games") openFiles(); duo.tab = tab; render(); }, keep: () => { if (!newCard()) return go("imp-new"); go("card"); wfUp = "keep"; render(); }, sdPic, hueOf, newCard: () => newCard(), bg: () => bgOn(), shortOf: (t) => shortOf(t), printedSize, osOf: (c) => { const s = [...seen.values()].find((x) => x.card && x.card.id === c.id); return s && s.os !== "ZyperOS" && s.os || ""; } };
	const wfFirst = () => !wfSwap() && document.body.classList.contains("su") ? 1 : 0;
	function drawTwos() {
		const c = selected(), to = c || (M.size && !M.dest ? planned() : null), at = state.step, none = !to && !M.dest;
		// (from the moment the source is confirmed, on the card page too, to the end of the copy; Migration Settings has them larger)
		const show = M.picked && !!M.from && (state.screen === "main" ? at === "card" || !none && (TWO.includes(at) || ["imp-sum", "imp-backup"].includes(at) && !pageEnd("to")) : state.screen === "working" && !!twos.e);
		if (!show) { footGone(twos.e); return; }
		const back = M.from.folder || M.from.backedUp, os = M.from.os, fresh = M.install || !(to && to.os);
		const two = os === "ZyperOS" && to && to.os, hh = (x) => two && x ? handheldOf(x) : "";
		const from = [(os || "Other") + (back ? " backup" : " card"), fromSub(hh(M.from.card))], dest = none ? ["No card yet", "The card you're migrating to"] : [fresh ? "New ZyperOS card" : "ZyperOS card", at === "imp-sum" && spotBad() ? spotBad() + " will not fit" : toSub(to, hh(to))];
		let e = twos.e;
		if (!e) e = twos.e = h("div", { class: "two" });
		const key = JSON.stringify([from, dest, !!back]);
		if (e.dataset.key !== key) {
			// (another card in its place: the new words and picture come in where the last ones were)
			const was = e.dataset.key && !matchMedia("(prefers-reduced-motion: reduce)").matches ? [...e.querySelectorAll(".imp-end")].map((x) => x.textContent) : null;
			e.dataset.key = key;
			const end = (t, pic, d) => endBtn(t === "From" ? "from" : "to", "", pic, h("span", { class: "imp-end-t" }, h("small", { text: t }), h("b", { text: d[0] }), h("span", { text: d[1], title: d[1] })));
			e.replaceChildren(end("From", fromPic(shortOf(hh(M.from.card))), from), arrow(), end("To", none ? sdPic("") : sdPic("ZyperOS", "", shortOf(hh(to))), dest));
			e.lastElementChild.classList.toggle("over", at === "imp-sum" && !!spotBad());
			if (was) [...e.querySelectorAll(".imp-end")].forEach((x, i) => { if (x.textContent !== was[i]) x.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 320, easing: "ease-out" }); });
		}
		look(e, state.screen === "main" && ["games", "compress"].includes(at) ? "from" : "");
		footTwo(e);
	}
	function srcLineRow() {
		const c = selected(), two = M.from && M.from.os === "ZyperOS" && c && c.os, hh = (x) => two && x ? handheldOf(x) : "", end = (os, t, d, sub) => h("span", { class: "imp-end" }, t === "From" ? fromPic(sub) : sdPic(os, "", sub), h("span", { class: "imp-end-t" }, h("small", { text: t }), h("b", { text: d[0] }), h("span", { text: d[1], title: d[1] })));
		return h("div", { class: "imp-from" }, end(M.from ? srcName(M.from) : "", "From", M.from ? [srcName(M.from) + (M.from.folder || M.from.backedUp ? " backup" : " card"), fromSub(hh(M.from.card))] : ["Not chosen", "Choose below"], shortOf(hh(M.from && M.from.card))),
			goDots(), goInto(end("ZyperOS", "To", [M.install ? "New ZyperOS card" : "ZyperOS card", toSub(c, hh(c))], shortOf(hh(c)))),
			M.from && !M.error && M.plan ? spotEl() : null);
	}
	// a name too long for the label's one line breaks where its words do: Unofficial OS, Amber ELEC. A family of three
	// ("ROCKNIX, AURKNIX or UnofficialOS") has no room on it: the words beside the picture name it
	const nameOn = (os) => { if (/, .* or /.test(os || "")) return ["SD card"]; const m = os && os.length > 8 && /^(.*[a-z])([A-Z]+)$/.exec(os); return m ? [m[1], h("wbr"), m[2]] : [os || ""]; };
	// an SD card with its system written on it; none, an empty place for one
	function sdPic(os, cls, sub) {
		const zy = os === "ZyperOS", c = h("span", { class: "sdp" + (zy ? " zy" : os === "To" ? " new" : os ? "" : " none") + (cls ? " " + cls : ""), "aria-hidden": "true" }, h("b", {}, ...nameOn(os), sub ? h("small", { text: sub }) : null));
		if (os && !zy) c.style.setProperty("--hue", hueOf(os));
		return c;
	}
	const oldOs = () => { const s = M.from || (known().length === 1 ? known()[0] : null); return s ? s.os || "From" : ""; };
	// (the footer's; the pictures have dots, goDots)
	const arrow = () => h("span", { class: "imp-ft-arrow", "aria-hidden": "true", text: "→" });
	// a ZyperOS card's handheld, whole and short (the label's second line)
	const handheldOf = (c) => c && c.device ? DEVICE[c.device] || "" : "";
	const shortOf = (t) => (t || "").replace(/^(GKD|TrimUI|Powkiddy|Anbernic|BatleXP) /, "");
	const S0 = () => document.querySelector('.step[data-step="card"]');
	const readers = h("div", { class: "imp-rd", id: "imp-rd", role: "radiogroup", "aria-label": "Card readers" });
	// (two cards in at once: two readers)
	const bothIn = () => state.cards.filter((c) => !c.flash_drive).length > 1;
	// what can be migrated from: every card that's in, another system's first (the only one of those is suggested)
	const wfFrom = () => { const all = sources().filter((s) => !s.card.flash_drive), k = all.filter((s) => s.os && s.os !== "ZyperOS"); return [...k, ...all.filter((s) => !k.includes(s))]; };
	const wfHint = () => { const k = wfFrom().filter((s) => s.os && s.os !== "ZyperOS"); return k.length === 1 ? k[0] : null; };
	// the two cards, picked by the user and never by the app (the user, 2026-12-22): a click, or a card put in when its
	// step asked for it. One without ZyperOS will be erased, so it's always a click
	const wfOk = { from: "", to: "", board: "" };
	const wfCk = (c) => c.id + cardKey(c);
	const wfRest = h("div", { class: "wf-rest" }); wfRest.append(...S0().children); S0().append(wfRest);
	let wfUp = null, wfSaid = "", wfAsked = false;
	// ---- one motion for a page of steps: they open and shut, and the page scrolls, along one curve. The scroll is read off
	// the opening's own progress, so the open step only ever moves one way
	const SLIDE_MS = 640, SLIDE = Array.from({ length: 41 }, (_, i) => i === 40 ? 1 : 1 - (1 + 9 * i / 40) * Math.exp(-9 * i / 40));
	const SLIDE_CSS = "linear(" + SLIDE.map((v) => v.toFixed(4)).join(", ") + ")";
	document.documentElement.style.setProperty("--slide", SLIDE_CSS);
	const slideAt = (t) => { const x = Math.min(1, Math.max(0, t)) * 40, i = Math.min(39, Math.floor(x)); return SLIDE[i] + (SLIDE[i + 1] - SLIDE[i]) * (x - i); };
	// how high something's insides are, whatever it's cut to for now; and a step, as high as it will be
	const inFull = (n) => { const l = [...n.children].filter((e) => !e.hidden && e.offsetHeight).pop(); return l ? l.getBoundingClientRect().bottom - n.getBoundingClientRect().top + (parseFloat(getComputedStyle(l).marginBottom) || 0) : 0; };
	const liFull = (li) => {
		if (li.classList.contains("wf-off")) return 0;
		const w = li.firstElementChild, b = w.querySelector(":scope > .wf-body");
		return inFull(w) + (b ? (li.classList.contains("on") ? inFull(b.firstElementChild) : 0) - b.getBoundingClientRect().height : 0);
	};
	let rider = null;
	// at(): the step to show, null once the page is another; to(r): how far to scroll from here, from where the step will be
	function ride(at, to, key) {
		if (rider && rider.key === key) { rider.at = at; rider.to = to; return; }
		const m = $("main"), me = rider = { key, at, to, from: m.scrollTop, p0: 0, a: null, t0: performance.now(), want: null };
		const pageOf = (li) => li.closest("#su-page") || li.closest(".step");
		const goal = (li) => {
			const page = pageOf(li), a = m.getBoundingClientRect(), y = m.scrollTop;
			let before = 0, all = 0, seen = false;
			for (const s of page.querySelectorAll(".wf-step")) {
				if (!s.parentElement.offsetParent) continue;
				if (s === li) seen = true;
				const d = liFull(s) - s.getBoundingClientRect().height; all += d; if (!seen) before += d;
			}
			const w = li.firstElementChild, top = li.getBoundingClientRect().top - a.top + before, end = top + w.querySelector(":scope > .wf-head").offsetHeight + inFull(w.querySelector(":scope > .wf-body > .wf-in"));
			const max = page.getBoundingClientRect().bottom - a.top + y + all + (parseFloat(getComputedStyle(m).paddingBottom) || 0) - m.clientHeight;
			return Math.max(0, Math.min(max, y + me.to({ top, end, view: m.clientHeight })));
		};
		// (the opening going on now, the newest where there are two)
		const opening = (li) => pageOf(li).getAnimations({ subtree: true }).filter((x) => x.playState === "running" && (x.id === "wf-size" || x.transitionProperty === "grid-template-rows")).sort((x, y) => (y.startTime == null ? Infinity : y.startTime) - (x.startTime == null ? Infinity : x.startTime) || 0)[0] || null;
		const prog = (now) => { if (!me.a) return slideAt((now - me.t0) / SLIDE_MS); const c = me.a.effect.getComputedTiming().progress; return c == null ? me.a.playState === "finished" ? 1 : 0 : c; };
		const f = (now) => {
			if (rider !== me) return;
			const li = me.at(); if (!li || !li.offsetParent) { rider = null; return; }
			const want = goal(li), a = opening(li);
			if (a && a !== me.a) { me.a = a; me.from = m.scrollTop; me.p0 = prog(now); }
			// (what a step holds changed on the way: on from here, over its own time where little of this one's is left)
			else if (me.want != null && Math.abs(me.want - want) > 1) { me.from = m.scrollTop; me.p0 = prog(now); if (me.p0 > .7) { me.a = null; me.t0 = now; me.p0 = 0; } }
			me.want = want;
			const p = still1() ? 1 : prog(now), q = me.p0 >= 1 ? 1 : (p - me.p0) / (1 - me.p0);
			m.scrollTop = me.from + (want - me.from) * q;
			if (p < 1) requestAnimationFrame(f); else rider = null;
		};
		requestAnimationFrame(f);
	}
	// (the user's own scrolling wins)
	for (const ev of ["wheel", "touchstart", "pointerdown"]) $("main").addEventListener(ev, () => { rider = null; }, { passive: true });
	window.zMig.ride = ride;
	const wfS = [["readers", "How many card readers do you have?"], ["from", "Insert the card you're migrating from"], ["size", "What size is the card you're migrating to?"], ["backup", "Back it up"], ["out", "Remove the card"], ["to", "Choose the card you're migrating to"], ["keep", "Keep or erase what's on it"], ["board", "Choose the board"], ["ver", "Choose your ZyperOS"]].map(([k, t]) => {
		const x = { k, n: h("span", { class: "wf-n" }), t: h("span", { class: "wf-t", text: t }), a: h("span", { class: "wf-a" }), in: h("div", { class: "wf-in" }), key: "" };
		x.head = h("button", { type: "button", class: "wf-head", "data-wf": k }, x.n, x.t, x.a, x.ch = h("span", { class: "wf-ch", text: "Change" }));
		x.body = h("div", { class: "wf-body" }, x.in);
		x.li = h("li", { class: "wf-step", "data-wf-step": k }, h("div", { class: "wf-w" }, x.head, x.body, h("span", { class: "wf-arrow", "aria-hidden": "true", text: "↓" })));
		return x;
	});
	// (the height last seen on the screen: the app may have drawn a list anew before this page is)
	{ const ro = new ResizeObserver((l) => { for (const e of l) { const x = wfS.find((x) => x.in === e.target); if (x) x.h = x.in.offsetHeight; } }); for (const x of wfS) ro.observe(x.in); }
	const wfG = (k) => wfS.find((x) => x.k === k);
	const wfl = h("ol", { class: "wf", id: "wf", hidden: true }, ...wfS.map((x) => x.li));
	S0().prepend(wfl);
	wfl.style.setProperty("--spring", "var(--slide)");
	wfG("readers").in.append(readers);
	const slot = () => h("span", { class: "rd-slot", "aria-hidden": "true" });
	// the slot of a step that waits for a card: another card there takes the place of the one that's in it (the user, 2026-12-22)
	const wfSlot = () => {
		const bay = h("span", { class: "rd-bay" }, slot()), p = h("p", { "aria-live": "polite" }), el = h("div", { class: "wf-wait wf-slot" }, h("span", { class: "rd-pic" }, bay), p);
		let cur = null, key = null;
		return { el, set(k, pic, text, loop, quiet) {
			if (p.textContent !== text) p.textContent = text;
			if (k === key) return;
			const old = cur, c = pic(), ease = "cubic-bezier(.5, 0, .2, 1)"; key = k; cur = c;
			if (!old || quiet || still1()) { if (old) old.remove(); if (loop) c.classList.add("going-in"); bay.append(c); return; }
			const cs = getComputedStyle(old), at = cs.transform, op = cs.opacity; old.classList.remove("going-in", "going-out");
			for (const a of old.getAnimations()) a.cancel();
			old.animate([{ transform: at, opacity: op }, { transform: "translate(0, -46px)", opacity: 1, offset: .5 }, { transform: "translate(86px, -46px)", opacity: 0 }], { duration: 650, easing: ease, fill: "forwards" }).finished.then(() => old.remove(), () => old.remove());
			bay.append(c);
			c.animate([{ transform: "translate(-86px, -46px)", opacity: 0 }, { transform: "translate(0, -46px)", opacity: 1, offset: .5 }, { transform: "none", opacity: 1 }], { duration: 700, delay: 400, easing: ease, fill: "backwards" }).finished.then(() => { if (loop && cur === c) c.classList.add("going-in"); }, () => {});
		} };
	};
	// the version (the user, 2026-12-22: Swap Cards, the card and the version on one page): the app's own list, in its step.
	// Answered already, with the latest release: opened only to change it
	const verL = document.querySelector('[data-group="source"]'), verAt = document.createComment(""); verL.before(verAt);
	let verWas;
	// the board or the screen panel, for a handheld whose is picked (the user, 2026-12-23): the app's own list, in its step
	const boardSec = document.querySelector('.step[data-step="board"]'), boardBox = h("div", { class: "wf-rest" });
	boardBox.append(...boardSec.children); boardSec.append(boardBox);
	const boardSaid = () => { const b = boardFor(state.device, "fresh"), p = b && boardParts(b); return p ? [p.name, p.panel, motorOn() && "Rumble motor"].filter(Boolean).join(" · ") : ""; };
	const boardOk = () => { wfOk.board = state.device; wfUp = null; render(); };
	addEventListener("click", (e) => {
		if (!e.target.closest || !e.target.closest("#next") || !newCard() || !wfPage() || state.screen !== "main" || wfSaid !== "board") return;
		e.stopPropagation(); e.preventDefault(); const on = () => { sfx("next"); boardOk(); }; if (motorWaits()) askMotor(on); else on();
	}, true);
	const verPr = () => wfPr("source", selected());
	const verDraw = () => { if (verWas === undefined || state.imagePicking || state.imageReading) return; if (state.source === "file" && state.image && state.image !== verWas) wfUp = null; verWas = undefined; };
	// one reader's swap: the card copied from still in (with no other), and its last moment in the slot as it leaves
	let outIn = false, outHold = 0;
	const outStill = () => !!M.from && !!M.from.card && state.cards.some(isOld) && !state.cards.some((x) => !cardLeftOut(x));
	const outSee = () => { const on = wfSwap() && outStill(); if (outIn && !on && wfSwap() && !still1()) { clearTimeout(outHold); outHold = setTimeout(() => { outHold = 0; render(); }, 900); } outIn = on; };
	const outSlot = wfSlot(), fromSlot = wfSlot(), toSlot = wfSlot(), fromList = h("div", { class: "wf-list" }), fromTail = h("div");
	wfG("from").in.append(fromSlot.el, fromList, fromTail); wfG("to").in.append(toSlot.el); wfG("out").in.append(outSlot.el);
	const picFor = (os, c) => { const x = os ? sdPic(os, "", os === "ZyperOS" ? shortOf(handheldOf(c)) : "") : sdPic("To"); if (!os) x.querySelector("b").textContent = c.name || "SD card"; return x; };
	// one card reader: the whole card is copied to this computer first. What that needs, what's free, and how long, said
	// where the reader is chosen (the user, 2026-12-22). The time is for a card copied and read again, at 80 to 25 MB/s
	const pcFree = () => parent && parent[1] != null ? parent[1] : null;
	const usedOf = (s) => s && s.card && s.card.free_bytes != null ? s.card.size_bytes - s.card.free_bytes : null;
	const tight = (s) => { const u = usedOf(s), f = pcFree(); return u != null && f != null && u > f; };
	const takes = (b) => {
		const say = (s) => { const m = Math.max(5, Math.round(s / 300) * 5); if (m < 60) return m + " minutes"; const n = Math.max(1, Math.round(m / 60)); return n + (n === 1 ? " hour" : " hours"); };
		const lo = say(b * 2 / 80e6), hi = say(b * 2 / 25e6), u = (x) => x.split(" ")[1];
		return lo === hi ? "about " + hi : "about " + (u(lo) === u(hi) ? lo.split(" ")[0] : lo) + " to " + hi;
	};
	const roomLine = (s) => { const u = usedOf(s), f = pcFree(), at = parent && parent[0]; return u == null ? (f == null ? "" : (placeOf(at) || "This computer") + " has " + gb(f) + " free.") : "Needs " + gb(u) + " " + onPlace(at) + (f == null ? "." : tight(s) ? ", but only " + gb(f) + " is free." : ". " + gb(f) + " is free."); };
	const askRoom = () => invoke("import_backup_parent", { folder: saveAt }).then((p) => { parent = p; if (!saveAt) pcAt = p[0]; render(); }, (e) => {
		// (the drive chosen has been taken out)
		if (String(e) !== "gone" || !saveAt) { roomErr = sentence(String(e)); return render(); }
		roomErr = "“" + (placeOf(saveAt) || saveAt) + "” is not connected. The backup will be saved on this computer."; saveAt = null; return askRoom();
	});
	const pickPlace = () => invoke("import_backup_pick", { source: M.from && M.from.src || null }).then((p) => { if (!p) return; roomErr = null; saveAt = p[0]; parent = p; render(); }, (e) => { roomErr = sentence(String(e)); render(); });
	// not enough space for the backup: what can be done about it (howto.js draws it)
	const spaceHow = () => {
		const s = M.from && M.from.card ? M.from : wfHint(), at = parent[0], u = usedOf(s), short = gb(u - pcFree());
		return { must: "Migration cannot continue until this is fixed.", t: "Not enough space " + onPlace(at), why: "The backup needs " + gb(u) + ", and " + gb(pcFree()) + " is free.", ways: [
			["Save the backup somewhere else", "Choose another drive or a network share with at least " + gb(u) + " free.", "Choose Folder…", pickPlace],
			["Free up " + short, "Delete or move files " + onPlace(at) + ", then come back here. The free space is checked again."],
			["Use 2 card readers", "Copies from one card to the other, with no backup. Both cards are in at the same time.", "Use 2 Card Readers", () => $("imp-rd-2").click()]], wait: "Waiting for " + short + " more…", ok: "✓ There is enough space now.", fixed: () => !tight(s) };
	};
	addEventListener("click", (e) => { const t = e.target.closest && e.target.closest(".imp-rd-room.bad"); if (t) { e.stopPropagation(); e.preventDefault(); window.zHow("space"); } }, true);
	addEventListener("focus", () => { if (newCard() && wfPage() && M.backup !== "running") askRoom(); });
	// a card that has just gone in: its step stays until it's been seen in the slot
	const wfList = { in: fromList, key: "" }, wfTail = { in: fromTail, key: "" };
	let wfHold = null, wfSeen = null, wfShut = null;
	const wfCards = () => new Map([...wfFrom().map((s) => ["from " + s.key, { os: s.os, c: s.card }]), ...state.cards.filter((c) => choosable(c) && !cardLeftOut(c)).map((c) => ["to " + c.id + cardKey(c), { os: c.os ? "ZyperOS" : "", c }])]);
	function wfNew() {
		const now = wfCards(), was = wfSeen; wfSeen = now;
		if (wfHold && !now.has(wfHold.key)) { clearTimeout(wfHold.t); wfHold = null; }
		if (!was || wfHold) return;
		const fresh = [...now.keys()].filter((k) => k.startsWith(wfSaid + " ") && !was.has(k)), key = fresh[0];
		// (two put in at once: which is which is asked)
		if (fresh.length !== 1) return;
		// (two readers: it goes in the empty one)
		if (M.readers === 2) { if (wfSaid === "from") fromSlot.set("From", () => sdPic("From"), "", false, true); else toSlot.set("To", () => sdPic("To"), "", false, true); }
		const x = now.get(key);
		if (wfSaid === "from") { const s = sources().find((s) => "from " + s.key === key); wfOk.from = s.key; wfUp = null; if (M.from !== s) { M.one = null; M.auto = false; other(); queueMicrotask(() => readSource(s)); } }
		else if (x.os) { wfOk.to = wfCk(x.c); wfUp = null; }
		wfHold = { k: wfSaid, key, os: x.os, c: x.c, text: (x.os ? x.os + " card" : x.c.name || "Card") + " inserted", t: setTimeout(() => { wfHold = null; render(); }, 2300) };
	}
	// what a step holds, changed for something of another height
	function wfSized(x, change) {
		const seen = () => [...x.in.children].filter((e) => !e.hidden && e.offsetHeight).map((e) => [e, e === fromList ? wfList.set : ""]), was = seen();
		const a = x.h == null ? x.in.offsetHeight : x.h; change(); const b = x.in.offsetHeight;
		if (x.li.classList.contains("on") && !still1()) for (const [e, k] of seen()) if (!was.some((w) => w[0] === e && w[1] === k)) e.animate([{ opacity: 0, transform: "translateY(8px)" }, { opacity: 1, transform: "none" }], { duration: 380, easing: "ease-out" });
		if (a && b && a !== b && x.li.classList.contains("on") && !still1()) x.in.animate([{ height: a + "px" }, { height: b + "px" }], { duration: SLIDE_MS, easing: SLIDE_CSS, id: "wf-size" });
	}
	// the backup step drawn anew: what stays in it glides to its new place
	const wfParts = (x) => new Map(["pb", "rd-pic", "wf-long", "wf-pct", "bk-at", "go"].map((c) => [c, x.in.querySelector(".wf-wait > ." + c)]).filter((e) => e[1]).map(([c, e]) => [c, e.offsetTop]));
	function wfMoved(x, change) {
		const was = x.li.classList.contains("on") && !still1() ? wfParts(x) : null, key = x.key; wfSized(x, change);
		if (!was || !was.size || x.key === key) return;
		for (const [c, y] of wfParts(x)) { const e = x.in.querySelector(".wf-wait > ." + c); if (!was.has(c)) e.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 300 }); else if (was.get(c) !== y) e.animate([{ transform: "translateY(" + (was.get(c) - y) + "px)" }, { transform: "none" }], { duration: SLIDE_MS, easing: SLIDE_CSS }); }
	}
	const toWait = () => !!wfHold || !state.cards.some((x) => !cardLeftOut(x));
	const fromIn = () => !!M.from && (!!M.from.folder || !!M.from.backedUp || state.cards.some(isOld));
	const wfDone = (k) => k === "readers" ? !!M.readers : k === "from" ? fromIn() && !M.error && (!!M.from.folder || !!M.from.backedUp || wfOk.from === M.from.key) : k === "size" ? !!M.size : k === "backup" ? M.backup === "running" || !!(M.from && M.from.backedUp) : k === "out" ? !outStill() && !outHold : k === "to" ? !!selected() && !wfPr("card", selected()) && !wfAsks() : k === "keep" ? wfHas("ver") : k === "board" ? wfOk.board === state.device : k === "ver" ? (() => { const p = verPr(); return !p || !!p.wait && !p.reading; })() : false;
	// the card's for another handheld, and Zyper's question isn't answered yet
	const wfAsks = () => { const c = selected(); return !!c && !!otherHandheld(c) && state.cardKept !== cardKeptKey(); };
	// (a backup folder needs no backup of its own)
	// one card reader (the user, 2026-12-22): this page ends with the backup's start, Migration Settings is chosen while it
	// runs, and the other card goes in on a page of its own (Swap Cards), where these steps go on
	const wfOne = () => M.readers === 1 && !(M.from && M.from.folder);
	const wfSwap = () => state.step === "imp-swap";
	const wfPage = () => state.step === "card" || wfSwap();
	// (keep or erase: only a card that has ZyperOS)
	const wfHas = (k) => k === "out" ? wfSwap() && !!(M.from && M.from.card) : k === "ver" ? (wfSwap() || !wfOne()) && !(selected() && selected().os && !M.fresh) : k === "board" ? wfHas("ver") && !!(BOARDS[state.device] || PANELS[state.device]) && !!(state.boards[state.device] || []).length : k === "keep" ? (wfSwap() || !wfOne()) && !!(selected() && selected().os) : k === "to" ? wfSwap() || !wfOne() : wfSwap() ? false : k === "size" || k === "backup" ? wfOne() : true;
	const wfNext = () => wfS.map((x) => x.k).filter(wfHas).find((k) => !wfDone(k)) || (wfHas("ver") ? "ver" : wfHas("to") ? "to" : "backup"); // (the version is the last step, open with the latest release selected)
	const wfOpen = () => wfHold ? wfHold.k : wfUp && wfHas(wfUp) ? wfUp : wfNext();
	const wfRead = () => { if (M.readers || !bothIn()) return; M.readers = 2; };
	function wfFill(x, key, make) { if (x.key === key) return; x.key = key; const f = document.activeElement && document.activeElement.id; x.in.replaceChildren(...make()); if (f && x.in.querySelector("#" + CSS.escape(f))) $(f).focus({ preventScroll: true }); }
	function wfDraw() {
		const show = newCard();
		if (wfl.hidden === show) { wfl.hidden = !show; if (show) { wfG("to").in.append(wfRest); wfG("ver").in.append(verL); wfG("board").in.append(boardBox); } else { verAt.after(verL); boardSec.append(boardBox); wfRest.hidden = false; S0().append(wfRest); } }
		{ const to = wfSwap() ? S["imp-swap"] : S0(); if (show && wfl.parentNode !== to) { to.prepend(wfl); wfUp = null; wfSaid = ""; wfSeen = null; } }
		if (!show || !wfPage() || state.screen !== "main") { if (state.step === "device") wfUp = null; wfSaid = ""; wfSeen = null; if (wfHold) { clearTimeout(wfHold.t); wfHold = null; } return; }
		wfRead(); outSee(); wfNew(); verDraw();
		const open = wfOpen();
		if (wfSaid && wfSaid !== open && !still1()) { wfShut = { k: wfSaid, till: performance.now() + 650 }; setTimeout(() => { if (state.step === "card" || wfSwap()) wfDraw(); }, 670); }
		const shut = (k) => !!wfShut && wfShut.k === k && k !== open && performance.now() < wfShut.till;
		const os = oldOs() || "From", c = selected(), to = c && c.os ? "ZyperOS" : "To", nm = M.from && M.from.os ? "the " + M.from.os + " card" : "the card";
		if (!readers.firstChild) {
			const tile = (n, name, how, pic) => h("button", { type: "button", class: "tile imp-rd-t", role: "radio", "data-rd": String(n), id: "imp-rd-" + n }, pic, h("b", { text: name }), h("span", { class: "imp-rd-how", text: how }));
			readers.append(
				tile(2, "2 card readers", "No backup. No swapping.", h("span", { class: "rd-pic rd-two" }, h("span", { class: "rd-bay" }, sdPic(os, "is-from"), slot()), goDots(), goInto(h("span", { class: "rd-bay" }, sdPic(to, "is-to"), slot())))),
				tile(1, "1 card reader", "", h("span", { class: "rd-pic rd-one" }, h("span", { class: "rd-bay" }, sdPic(to, "rd-new is-to"), sdPic(os, "rd-old is-from"), slot(), h("span", { class: "rd-pc", "aria-hidden": "true" }, h("span", { class: "rd-ways" }, goDots("rd-out"), goDots("rd-back")), h("span", { class: "rd-scr" }, icon("computer"), h("i")))))));
			// (what's on the card: from it to the computer, then to the other)
			for (const e of $("imp-rd-1").querySelectorAll(".sdp")) e.append(h("span", { class: "rd-data" }));
			$("imp-rd-1").append(h("span", { class: "imp-rd-long" }), h("span", { class: "imp-rd-room" }));
		}
		// (the card in now, or the only one found)
		const src = M.from && M.from.card ? M.from : wfHint();
		{ const t1 = $("imp-rd-1"), put = (c, v) => { const e = t1.querySelector(c); if (e.textContent !== v) e.textContent = v; }, u = usedOf(src);
			put(".imp-rd-how", "Backs up " + (src && src.os ? "the " + src.os + " card" : "your card") + " to " + (placeOf(saveAt) || "this computer") + " first.");
			put(".imp-rd-long", u == null ? "This can take hours." : "Takes " + takes(u) + ".");
			put(".imp-rd-room", roomLine(src)); t1.querySelector(".imp-rd-room").classList.toggle("bad", tight(src)); }
		for (const b of readers.children) { const on = b.dataset.rd === String(M.readers); b.classList.toggle("on", on); b.setAttribute("aria-checked", String(on)); }
		readers.style.setProperty("--data", os === "ZyperOS" ? "var(--mark)" : "hsl(" + hueOf(os) + " 50% 62%)");
		for (const [c, o] of [["is-from", os], ["is-to", to]]) for (const e of readers.querySelectorAll("." + c)) {
			const b = e.querySelector("b"); if (b.textContent === o) continue;
			b.textContent = o; e.classList.toggle("zy", o === "ZyperOS"); e.classList.toggle("new", o === "To");
			if (o !== "ZyperOS") e.style.setProperty("--hue", hueOf(o));
			if (!still1()) b.animate([{ color: "transparent" }, {}], { duration: 400 });
		}
		const l0 = wfFrom(), l = M.from && M.from.backedUp && !l0.includes(M.from) ? [M.from] : l0, okd = wfDone("from"), alone = l.length === 1 && !okd, hint = okd ? null : wfHint();
		if (!okd || wfHold || M.readers === 1) { const t = M.readers === 1 ? "What are you migrating from?" : !l.length || wfHold && wfHold.k === "from" ? "Insert the card you're migrating from" : "Choose the card you're migrating from"; if (wfG("from").t.textContent !== t) wfG("from").t.textContent = t; }
		if (!shut("from")) wfSized(wfG("from"), () => {
			const held = wfHold && wfHold.k === "from" ? wfHold : null, wait = !l.length;
			fromSlot.el.hidden = !held && !wait; fromList.hidden = !fromSlot.el.hidden;
			if (held) fromSlot.set(held.key, () => picFor(held.os, held.c), held.text);
			else if (wait) fromSlot.set("From", () => sdPic("From"), looking.size ? "Reading the card…" : M.readers === 1 ? "Remove any other card first." : "Either card reader works.", true, open !== "from");
			// (the card shown below is the one in the reader, should it be taken out)
			else fromSlot.set("from " + l[0].key, () => picFor(l[0].os, l[0].card), "", false, true);
			wfList.set = JSON.stringify([alone, l.map((s) => s.key)]);
			wfFill(wfList, JSON.stringify([alone, okd, hint && hint.key, M.readers, l.map((s) => [s.key, s.os, !!s.backedUp]), M.from && M.from.key, M.readers]), () => [
				l.length ? h("div", { class: "tiles imp-ways", role: "radiogroup", "aria-label": "Copy from" }, ...(() => {
					const one = M.readers === 1, made = !!(M.from && M.from.backedUp), zy = l[0].os === "ZyperOS";
					const pc = () => h("span", { class: "imp-way-pic wf-pc", "aria-hidden": "true" }, icon("computer"));
					const cards = l.map((s) => h("button", { type: "button", class: "tile imp-way" + (okd && M.from === s ? " on" : ""), role: "radio", "aria-checked": String(okd && M.from === s), "data-imp": s.key },
						s.backedUp ? pc() : h("span", { class: "imp-way-pic", "aria-hidden": "true" }, sdPic(s.os || "From", "", s.os === "ZyperOS" ? shortOf(handheldOf(s.card)) : "")),
						h("b", {}, s.backedUp ? (s.os ? s.os + " backup" : "Backup") : s.os ? s.os + " card" : s.card.name || "SD card", s === hint && l.length > 1 ? h("span", { class: "badge", text: "Suggested" }) : null),
						h("span", { text: s.backedUp ? gb(s.backedUp.bytes) + " " + onPlace(s.backedUp.path) : [s.os === "ZyperOS" ? handheldOf(s.card) : s.os && s.card.name, srcSize(s), s.os ? "" : "System not recognized"].filter(Boolean).join(" · ") }),
						!s.backedUp && s.os === "ZyperOS" && contents(s.card).length ? h("span", { text: contents(s.card).join(", ") }) : null));
					if (made) return cards;
					const more = alone ? h("div", { class: "tile imp-way wf-more" }, h("span", { class: "rd-pic" }, h("span", { class: "rd-bay" }, sdPic("From", "going-in"), slot())), h("b", { text: one && zy ? "Insert a card" : "Use a different card" }),
						h("span", { text: one ? "Remove the " + (l[0].os ? l[0].os + " " : "") + "card, then insert the card you're migrating from." : "Insert the card you're migrating from in your other card reader." })) : null;
					const bak = one ? h("button", { type: "button", class: "tile imp-way", "data-imp": "folder" }, pc(), h("b", { text: "Use a backup you already have" }), h("span", { text: "Choose a card's backup on this computer." })) : null;
					// (one reader, only a ZyperOS card in: most likely the one to migrate to, so it's last)
					return (one && zy ? [more, bak, ...cards] : [...cards, more, bak]).filter(Boolean);
				})()) : ""]);
			const tail = M.from && M.from.backedUp || M.readers === 1 && !wait ? "" : M.readers === 1 ? "pc" : "link";
			const err = M.error || failed();
			wfFill(wfTail, JSON.stringify([err, tail]), () => [err ? h("p", { class: "imp-err", text: err }) : "",
				tail === "link" ? h("button", { type: "button", class: "link wf-folder", "data-imp": "folder", text: "Use a backup folder instead" })
					: tail ? h("button", { type: "button", class: "tile wf-pcb", "data-imp": "folder" }, icon("computer"), h("span", {}, h("b", { text: "Use a backup you already have" }), h("span", { text: "Choose a card's backup on this computer." }))) : ""]);
		});
		if (!wfAsked) { wfAsked = true; askRoom(); }
		const run = M.backup === "running";
		if (!shut("backup")) wfMoved(wfG("backup"), () => wfFill(wfG("backup"), JSON.stringify([os, run, parent, failed(), roomErr, usedOf(M.from), M.from && M.from.backedUp && M.from.backedUp.path]), () => {
			const at = M.from && M.from.backedUp ? M.from.backedUp.path : parent && parent[0], need = usedOf(M.from), bad = !run && tight(M.from), done = M.from && M.from.backedUp, away = !!placeOf(at);
			const pic = h("span", { class: "rd-pic" }, h("span", { class: "bk-to" }, sdPic(os), goDots(done ? "still" : ""), done ? icon(away ? "folder" : "computer") : goInto(icon(away ? "folder" : "computer"))));
			if (done) return [h("div", { class: "wf-wait" }, pic, h("p", { class: "wf-long", text: "Backed up. " + gb(done.bytes) + " saved " + onPlace(at) + "." }))];
			const tri = h("span", { class: "pb-i", "aria-hidden": "true" }); tri.innerHTML = window.zProblemTri;
			return [h("div", { class: "wf-wait" },
				bad ? h("div", { class: "pb stop", role: "alert" }, tri, h("div", { class: "pb-t" }, h("b", { text: "Not enough space " + onPlace(at) }), h("small", { text: "Migration cannot continue until this is fixed." }), h("small", { text: "The backup needs " + gb(need) + ", and " + gb(pcFree()) + " is free." })), h("button", { type: "button", class: "src-btn pb-f", text: "Fix It…", onclick: () => window.zHow("space") }))
					: failed() ? h("div", { class: "pb stop", role: "alert" }, tri, h("div", { class: "pb-t" }, h("b", { text: "The backup did not finish" }), h("small", { text: failed() }))) : "",
				pic,
				run ? h("p", { text: "To change the steps above, stop the backup." }) : "",
				run || need == null ? "" : h("p", { class: "wf-long", text: "Takes " + takes(need) + "." }),
				run ? h("p", { class: "wf-pct", text: "Backup in progress." }) : bad ? "" : h("p", { class: "wf-pct", text: "You choose what to copy while it runs." }),
				!at ? "" : h("div", { class: "bk-at" + (bad ? " no" : "") }, icon(away ? "folder" : "computer"), h("div", {}, h("span", { text: "Save the backup to" }), h("b", { text: placeSaid(at) }), h("span", { class: "bk-f", text: [need != null && "Needs " + gb(need), pcFree() != null && gb(pcFree()) + " free"].filter(Boolean).join(" · ") })),
					run ? "" : h("button", { type: "button", class: "src-btn", id: "bk-change", text: "Change…", onclick: pickPlace })),
				run ? "" : h("button", { type: "button", class: "go", id: "wf-back", text: "Back Up", disabled: bad })), roomErr ? h("p", { class: "imp-err", text: roomErr }) : ""];
		}));
		if (!shut("keep")) wfFill(wfG("keep"), "keep", () => [h("div", { class: "tiles imp-new-tiles", role: "radiogroup", "aria-label": "Keep or erase" }, ...[[false, "bones", "Keep (Recommended)", "Keeps everything on the card, then copies your games, saves and settings."],
			[true, "super", "Erase", "Erases everything on the card, then installs ZyperOS and copies your games, saves and settings."]].map(([v, scene, name, what]) => h("button", { class: "tile", type: "button", role: "radio", "data-imp-inst": String(v) },
			h("span", { class: "tile-scene", "data-scene": scene, "aria-hidden": "true" }), h("b", { text: name }), h("span", { text: what }))))]);
		renderScenes();
		for (const b of wfG("keep").in.querySelectorAll("[data-imp-inst]")) { const on = b.dataset.impInst === String(!!M.fresh); b.classList.toggle("on", on); b.setAttribute("aria-checked", String(on)); }
		if (!shut("size")) wfFill(wfG("size"), String(M.size), () => [zSizes.make(M.size),
			h("p", { class: "wf-size-p", text: "It's printed on the card." })]);
		{ const w = (wfSwap() || M.readers === 1) && toWait() ? "Insert the card you're migrating to" : "Choose the card you're migrating to", e = wfG("to").t; if (e.textContent !== w) e.textContent = w; }
		{ const w = M.from && M.from.os ? "Remove the " + M.from.os + " card" : "Remove the card you're migrating from", e = wfG("out").t; if (e.textContent !== w) e.textContent = w; }
		if (wfSwap() && M.from && M.from.card) {
			if (outStill()) { outSlot.set("out " + M.from.key, () => { const p = picFor(M.from.os, M.from.card); p.classList.add("going-out"); return p; }, "It's backed up. It is not changed.", false, true); }
			else if (outHold) outSlot.set("gone", () => h("span", { class: "sdp none" }), (M.from.os ? M.from.os + " card" : "Card") + " removed");
		}
		{ const w = "Choose the " + (PANELS[state.device] ? "panel" : "board"), e = wfG("board").t; if (e.textContent !== w) e.textContent = w; }
		// the card migrated to: its slot until one is in, then the cards
		if (!shut("to")) wfSized(wfG("to"), () => {
			const held = wfHold && wfHold.k === "to" ? wfHold : null, wait = !state.cards.some((x) => !cardLeftOut(x)), quiet = open !== "to";
			toSlot.el.hidden = !held && !wait; wfRest.hidden = !toSlot.el.hidden;
			if (held) toSlot.set(held.key, () => picFor(held.os, held.c), held.text);
			else if (wait) toSlot.set("To", () => sdPic("To"), "It can be blank, or have ZyperOS on it.", true, quiet);
			else { const k = c || state.cards.find((x) => !cardLeftOut(x)); toSlot.set("to " + k.id + cardKey(k), () => picFor(k.os ? "ZyperOS" : "", k), "", false, true); }
		});
		const ans = { readers: M.readers === 2 ? "2 card readers" : M.readers ? "1 card reader" : "", from: M.from && M.from.backedUp ? (M.from.os ? M.from.os + " backup" : "Backup") + " · " + gb(M.from.backedUp.bytes) : M.from ? [srcName(M.from) + (M.from.folder ? " backup" : ""), M.from.card && (M.from.os === "ZyperOS" ? handheldOf(M.from.card) : M.from.card.name), srcSize(M.from)].filter(Boolean).join(" · ") : "", backup: M.from && M.from.backedUp ? gb(M.from.backedUp.bytes) + " saved" : "", size: M.size ? M.size + " GB" : "", to: c ? [c.os ? "ZyperOS" : "", c.os && handheldOf(c) || c.name, printedSize(c.size_bytes)].filter(Boolean).join(" · ") : "", keep: M.fresh ? "Erase and install ZyperOS" : "Keep ZyperOS", board: boardSaid(), out: wfDone("out") ? "Removed" : "", ver: state.source === "file" ? state.image ? state.image.name : "Image file" : "Latest release" + (state.release ? " " + state.release : "") };
		let n = wfFirst();
		for (const x of wfS) {
			const has = wfHas(x.k) && !(wfHold && x.k === "keep"), on = has && x.k === open, done = has && (x.k === "ver" ? !on && wfDone("ver") && wfDone("to") && (!wfHas("board") || wfDone("board")) : x.k === "board" ? !on && wfDone("board") && wfDone("to") : x.k === "keep" ? !on && (wfDone("keep") || wfNext() === "keep") : wfDone(x.k)), can = has && !on && !run && x.k !== "out" && (done || x.k === wfNext());
			// (every step reached opens again, answered or not)
			{ const w = !done ? "Choose" : x.k === "backup" ? "View" : "Change"; if (x.ch.textContent !== w) x.ch.textContent = w; }
			if (has) { const t = String(++n); if (x.n.textContent !== t) x.n.textContent = t; }
			x.li.classList.toggle("wf-off", !has); x.li.inert = !has;
			x.li.classList.toggle("on", on); x.li.classList.toggle("done", done); x.li.classList.toggle("can", can);
			const a = done && !on ? ans[x.k] : "", ms = !a ? [] : x.k === "readers" ? Array(M.readers).fill("") : x.k === "from" ? [M.from.folder || M.from.backedUp ? "pc" : srcName(M.from)] : x.k === "to" ? [c.os ? "ZyperOS" : ""] : [], ak = JSON.stringify([a, ms]);
			if (x.ak !== ak) { x.ak = ak; x.a.replaceChildren(...(a ? [ms.length ? h("span", { class: "wf-minis", "aria-hidden": "true" }, ...ms.map((o) => { if (o === "pc") return h("span", { class: "wf-mini-pc" }, icon("computer")); const e = h("span", { class: "wf-mini" + (o === "ZyperOS" ? " zy" : o ? "" : " any") }, x.k === "readers" ? h("i") : null); if (o && o !== "ZyperOS") e.style.setProperty("--hue", hueOf(o)); return e; })) : "", h("span", { text: a })] : [])); }
			x.head.disabled = !can; x.head.setAttribute("aria-expanded", String(on)); x.body.inert = !on;
			if (on) x.head.setAttribute("aria-current", "step"); else x.head.removeAttribute("aria-current");
		}
		if (wfSaid !== open) { wfSaid = open; wfScroll(); }
		// (one is selected already, so Next goes on with it)
		if (open === "board") { footLabel($("next"), "Next", 1); $("next").disabled = false; }
	}
	// the open step kept in view (the user, 2026-12-22: "only scroll up enough that all options for the current choice are
	// shown. I want the user to see as much of the card page flow as possible"): the page sits as far up as shows all of
	// the step's choices, at its top when they fit; one taller than the window, from its number. The user's own scrolling wins
	let wfRode = "";
	const wfScroll = () => {
		const fresh = wfRode !== wfSaid; wfRode = wfSaid;
		ride(() => { const x = !wfl.hidden && wfPage() && state.screen === "main" && wfG(wfSaid); return x ? x.li : null; }, (r) => fresh || r.top < 13 || r.end > r.view - 43 ? Math.min(r.end - (r.view - 44), r.top - 14) : 0, "wf " + wfSaid);
	};
	{ const ro = new ResizeObserver(() => { if (wfSaid && !wfl.hidden) wfScroll(); }); ro.observe(wfl); ro.observe($("main")); }
	listen("migration-backup-progress", () => wfDraw());
	wfl.addEventListener("click", (e) => {
		const hd = e.target.closest("[data-wf]"), t = e.target.closest("[data-rd]");
		// (the version: the release is the answer at once, a file once it's been picked and read; Cancel leaves the step open)
		const vr = e.target.closest('[data-group="source"] [data-value]');
		if (vr) { sfx("tap"); if (vr.dataset.value === "file" && (state.imagePicking || state.imageReading)) { wfUp = "ver"; verWas = state.image; } else wfUp = null; return render(); }
		if (e.target.closest("#boards [data-value]")) return void setTimeout(() => askMotor(boardOk), 0);
		if (hd && !hd.disabled) { sfx("tap"); wfUp = hd.dataset.wf === wfNext() ? null : hd.dataset.wf; return render(); }
		// (a card chosen, or Zyper answered: on to the next step)
		if (wfUp === "to" && e.target.closest(".wf-rest button")) { wfUp = null; queueMicrotask(render); }
		if (t) { sfx("tap"); M.readers = +t.dataset.rd; if (M.readers === 2 && !(M.from && M.from.backedUp)) M.one = null; wfUp = null; return render(); }
		const im = e.target.closest("[data-imp]");
		{ const b = e.target.closest(".wf-size, .imp-way[data-imp]"); if (b && b.dataset.imp !== "folder") for (const x of b.parentNode.children) x.classList.toggle("on", x === b); }
		if (im) {
			wfUp = null;
			if (im.dataset.imp === "folder") return;
			wfOk.from = im.dataset.imp;
			// (the card that was to be copied to is now the one copied from: the other is picked afresh)
			const s = sources().find((s) => s.key === wfOk.from);
			if (s && wfCk(s.card) === wfOk.to) wfOk.to = "";
			queueMicrotask(render);
			return;
		}
		if (e.target.closest("#wf-back") && M.from) { sfx("next"); M.one = "no"; M.auto = false; backUp(M.from).then(() => wfDraw()); return go("imp-sum"); }
		const sz = e.target.closest("[data-size]"); if (sz) {
			sfx("tap");
			// (512 GB's button breaks first, sizes.js; the step may have been left by then, or the migration turned off)
			return zSizes.pick(sz, (here) => { if (!M.picked) return; M.size = +sz.dataset.size; if (here) wfUp = null; render(); });
		}
	});
	const wfPr = problem;
	problem = (st, c) => {
		if (st === "card" && state.step !== "card" && bgOn()) return null;
		if (st === "imp-swap" ? !wfSwap() : st !== "card" || state.step !== "card" || !newCard()) return st === "imp-swap" ? null : wfPr(st, c);
		wfRead();
		if (wfHold) return { text: "" };
		const k = wfNext();
		if (k === "readers") return { text: "Choose how many card readers you have." };
		if (k === "from") return looking.size ? { text: "Reading the card…", wait: true } : { text: wfFrom().length ? M.readers === 1 ? "Choose the card, or use a backup." : "Choose the card you're migrating from." : M.readers === 1 ? "Insert the card, or use a backup." : "Waiting for the card you're migrating from…" };
		if (k === "size") return { text: "Choose the card's size." };
		if (k === "backup" && wfDone("backup")) return null;
		if (k === "backup" && tight(M.from)) return { text: "Not enough space " + onPlace(parent[0]) + ".", warn: true };
		if (k === "backup") return { text: M.backup === "running" ? "" : "Back up " + (M.from && M.from.os ? "the " + M.from.os + " card." : "the card.") };
		if (k === "out") return { text: outHold ? "" : wfG("out").t.textContent + "." };
		if (k === "board") return { text: "" };
		if (k === "ver") return verPr();
		return !c && !state.cardId && !state.cards.some((x) => !cardLeftOut(x)) ? { text: "Waiting for the card you're migrating to…" } : wfPr("card", c) || (wfAsks() ? { text: "Choose the handheld." } : wfHas("ver") ? verPr() : null);
	};
	// (the new card is out while the old one is backed up, as asked: nothing is wrong with the Card step)
	const cardOut = problem;
	problem = (st, c) => st === "card" && state.step === "imp-backup" && M.dest ? null : cardOut(st, c);
	// ---- the backup: the same slot, a picture a step, the one being done lit
	function drawBackup() {
		const s = S["imp-backup"], st = M.backup, old = M.from || backupOld(), at = { ask: old ? 1 : 0, running: 1, swap: 2, done: 3 }[st], name = old && old.os ? "the " + old.os + " card" : "the card you're migrating from", os = old && old.os || "From";
		const slot = () => h("span", { class: "rd-slot", "aria-hidden": "true" });
		const bar = h("div", { class: "imp-bar" }, h("i")); bar.firstChild.style.width = (at > 1 ? 100 : M.pct || 0) + "%";
		const step = (i, pic, t, d) => h("li", { class: "bk-step" + (i < at ? " done" : i === at ? " now" : ""), "aria-current": i === at ? "step" : null }, h("span", { class: "rd-pic" }, pic), h("b", { text: t }), h("span", { text: d }));
		s.replaceChildren(
			h("ol", { class: "bk-steps" },
				step(0, h("span", { class: "rd-bay" }, sdPic(os, at === 0 ? "going-in" : ""), slot()), "Insert " + name, old ? srcSize(old) : backupOlds().length > 1 ? backupOlds().length + " cards to migrate from are in. Remove all but one." : "Remove any other card first."),
				step(1, h("span", { class: "bk-to" }, sdPic(os), goDots(at > 1 ? "still" : ""), at > 1 ? icon("computer") : goInto(icon("computer"))), "Back it up", st === "running" ? "Copying… " + M.pct + "%" : old && old.backedUp ? gb(old.backedUp.bytes) + " copied" : parent && parent[1] != null ? gb(parent[1]) + " free " + onPlace(parent[0]) : "Saved " + onPlace(saveAt)),
				step(2, h("span", { class: "rd-bay" }, sdPic(M.dest && M.dest.os ? "ZyperOS" : "To", at === 2 ? "going-in" : ""), slot()), M.dest && M.dest.os ? "Insert the ZyperOS card" : "Insert the card you're migrating to", "Remove " + name + " first.")),
			st === "running" ? bar : "",
			M.error ? h("p", { class: "imp-err", text: M.error }) : "",
			h("p", { class: "sum-skip", text: "Saved to " + (parent ? placeSaid(parent[0]) : "Documents / ZyperOS Backups") + ". The backup can be kept or deleted after " + SAVE + "." }));
	}
	function drawSrcTiles() {
		const s = S["imp-src"];
		const one = h("button", { class: "tile imp-os imp-in imp-folder-t" + (M.one === "no" ? " on" : ""), type: "button", role: "radio", "aria-checked": String(M.one === "no"), "data-imp-one": "no",
			"data-tip": "Card Backup\nBacks up the card you're migrating from, then copies to the other card using the same reader.\nNeeds 1 SD card reader" },
			h("span", { class: "imp-sd", "aria-hidden": "true", text: "1 SD" }),
			h("span", { class: "imp-pics imp-folder-pic", "aria-hidden": "true" }, icon("computer")),
			h("span", { class: "imp-os-body" }, h("b", { text: "Card Backup" }), h("span", { class: "imp-runs", text: "Backs up the card you're migrating from, then copies to the other card using the same reader." })));
		const [folderT, ...rest] = srcTiles();
		s.replaceChildren(h("div", { class: "tiles imp-tiles", role: "radiogroup", "aria-label": "Migrate from" }, folderT, one, ...rest),
			M.error ? h("p", { class: "imp-err", text: M.error }) : "");
	}

	function drawNew() {
		const s = S["imp-new"];
		const t = (v, scene, name, what) => h("button", { class: "tile" + (M.install === v ? " on" : ""), type: "button", role: "radio", "aria-checked": String(M.install === v), "data-imp-inst": String(v) },
			h("span", { class: "tile-scene", "data-scene": scene, "aria-hidden": "true" }), h("b", { text: name }), h("span", { text: what }));
		s.replaceChildren(h("div", { class: "tiles imp-new-tiles", role: "radiogroup", "aria-label": "Keep or erase" },
			t(false, "bones", "Keep ZyperOS and add your files (Recommended)", "Keeps everything on the card, then copies your games, saves and settings."),
			t(true, "super", "Erase the card and install ZyperOS", "Erases everything on the card, then installs ZyperOS and copies your games, saves and settings.")));
	}

	// ---- Card Backup --------------------------------------------------------
	// where the backup is saved: the folder and its free bytes; `saveAt`, one chosen, or null for this computer's own
	let parent = null, saveAt = null, pcAt = null;
	// said in the Back it up step, whose own they are (M.error is the card's, and would undo its step): why the last backup
	// of `key` stopped, and what's wrong with where it's saved
	let bkFail = null, roomErr = null;
	const failed = () => bkFail && M.from && M.from.key === bkFail.key ? bkFail.say : null;
	// the card to back up: the one old card in; with two in, none, until one is taken out (never a guess)
	const backupOlds = () => oldCards().filter((s) => s.os !== "ZyperOS");
	const backupOld = () => { const l = backupOlds(); return l.length === 1 ? l[0] : null; };
	async function backUp(s) {
		if (!s) return;
		M.backup = "running";
		M.pct = 0;
		M.bk = null;
		M.error = bkFail = roomErr = null;
		render();
		try {
			if (!s.src) await readSource(s);
			if (!s.src) throw new Error(M.error || "The card could not be read.");
			if (!parent) parent = await invoke("import_backup_parent", { folder: saveAt });
			// (the date here, not UTC's: in the evening that is tomorrow)
			const now = new Date(), day = [now.getFullYear(), String(now.getMonth() + 1).padStart(2, "0"), String(now.getDate()).padStart(2, "0")].join("-");
			const b = await invoke("import_backup", { source: s.src, parent: parent[0], name: (s.os || "Card") + " card " + day });
			// read from the backup from now on; the card may come out
			const to = b.path.replace(/[\\/]+$/, ""), roots = s.src.kind === "folder" ? [[s.src.path.replace(/[\\/]+$/, ""), to]] : (s.homes || []).map(([at, dir]) => [at, dir ? to + "/" + dir : to]);
			s.backedUp = b;
			s.src = { kind: "folder", path: b.path };
			if (M.from === s && filledFrom === s.key) moveFiles(roots);
			M.backup = M.later || state.step === "imp-backup" ? "swap" : "done";
			notice = true;
			if (M.from === s) M.plan = await invoke("import_plan", { source: s.src, os: s.osKey, games: s.games });
		} catch (e) {
			M.backup = "ask";
			const say = String(e) !== "cancelled" && sentence(String(e && e.message || e));
			// (back to its step, as Stop goes, with why; where it's saved looked at again)
			if (say && newCard()) { M.error = null; bkFail = { key: s.key, say }; wfUp = null; askRoom(); if (state.step !== "card") return go("card"); }
			else if (say) M.error = say;
		}
		render();
	}
	listen("migration-backup-progress", (e) => {
		const { done, total } = e.payload, now = performance.now(), half = total / 2, b = M.bk || (M.bk = { t0: now, first: now, from: done, total, rate: 0 });
		// (all copied: reading back starts here, at a speed of its own)
		if (!b.back && done >= half) { b.rate = now > b.t0 ? (done - b.from) / (now - b.t0) * 1000 : 0; b.back = true; b.t0 = now; b.from = done; }
		b.done = done;
		M.pct = Math.floor(e.payload.done / Math.max(1, e.payload.total) * 100); if (M.backup === "running") { drawNow(); drawMig(); } });
	let notice = false;
	function drawBackup0() {
		const s = S["imp-backup"];
		const st = M.backup;
		const old = M.from || backupOld();
		const at = { ask: 0, running: 1, swap: 2, done: 3 }[st];
		const name = old ? srcName(old) : "old";
		const steps = [["Insert the card for the system you're migrating from", at === 0 ? (old ? srcName(old) + " · " + (old.card ? old.card.name : "") : backupOlds().length > 1 ? backupOlds().length + " cards to migrate from are in. Remove all but the one to back up." : "Remove any other card first.") : srcName(old) + " · " + srcSize(old)],
			["Back up the " + (at === 0 ? "card" : name + " card"), at === 1 ? "Copying… " + M.pct + "%" : at > 1 && old && old.backedUp ? gb(old.backedUp.bytes) + " copied" : ""],
			[M.dest && M.dest.os ? "Insert the ZyperOS card" : "Insert the destination card", at === 2 ? "Remove the " + name + " card." : ""],
			["Migration Settings", ""]];
		const bar = h("div", { class: "imp-bar" }, h("i"));
		bar.firstChild.style.width = M.pct + "%";
		s.replaceChildren(
			h("div", { class: "sum-table" },
				row("card", old ? name + " card" : "Migrating from", old ? srcLine(old) : backupOlds().length > 1 ? backupOlds().length + " inserted" : "Not inserted", old && old.card ? srcSize(old) : ""),
				row("computer", "This computer", parent ? placeSaid(parent[0]) : "", parent && parent[1] != null ? gb(parent[1]) + " free" : "")),
			h("ol", { class: "imp-steps" }, ...steps.map(([t, d], i) => h("li", { class: i < at ? "done" : i === at ? "now" : "" },
				h("b", { text: t }), d ? h("span", { text: d }) : ""))),
			at === 1 ? bar : "",
			M.error ? h("p", { class: "imp-err", text: M.error }) : "",
			h("p", { class: "sum-skip", text: "The backup can be kept or deleted after " + SAVE + "." }));
	}

	// ---- Migration Settings and Review -----------------------------------------
	// Compression Settings' own switches, each part's: on when any is. Turned on here, the page opens to choose
	const compOn = () => state.games.compress || !state.av.cz.copy || state.games.media.coverShrink || state.games.media.videoShrink;
	function compOff() { state.games.compress = false; state.av.cz.copy = true; state.games.media.coverShrink = state.games.media.videoShrink = false; }
	window.zMigTotals = () => { if (!(M.picked && state.screen === "main" && M.pick === "compress" && state.games.scan)) return null; const n = need(); return [n + compSaved(), n]; };
	// ---- &slide: one slider for everything
	const slMine = (id) => { const o = state.games.own[id]; return !!o && !o.auto && !!(o.make || o.preset); };
	const slOwn = () => Object.keys(state.games.own).filter(slMine).length + state.av.czAlbum.size;
	const slBusy = () => !state.games.scan || state.games.scanning || state.games.mediaLooking || avLooking() || mediaShares.wait > 0 || !!(shares && shares.of === M.plan && shares.wait);
	const slReady = () => { if (slBusy()) return false; const [a, b] = zMeasDone(); return a >= b; };
	const slWait = () => { if (slBusy()) return "Calculating space…"; const [a, b] = zMeasDone(); return "Calculating space…" + (b > 1 ? ` ${a} of ${b}` : ""); };
	// everything the slider can do, in the order it does it: each step's most saved first
	//   1 games to .chd, and artwork packed tighter: nothing lost, and it plays anywhere
	//   2 music, books, videos and artwork: a little lost, and it plays anywhere
	//   3 games to .hive: most other devices can't play one
	//   4 everything at its smallest
	// { base: the total with nothing compressed, acts: [{ step, save, what, … }], sum: what's saved after each }
	let slP = null, slK = "";
	function slPlan() {
		const g = state.games, m = g.media, cz = state.av.cz;
		const k = JSON.stringify([g.scan && g.scan.id, picked().map((x) => x.id), avPicks().length, M.on, M.sys, mediaShares.covers, mediaShares.videos, g.encoder, Object.entries(g.own).filter(([id]) => slMine(id)), [...state.av.czAlbum], zMeasDone()]);
		if (k === slK) return slP;
		const was = [g.compress, g.make, g.preset, { ...cz }, { ...m }, g.own], mem = memo;
		const mine = Object.fromEntries(Object.entries(g.own).filter(([id]) => slMine(id)));
		const list = picked().map((x) => x.game).filter((x) => convertible(x) && !slMine(x.id) && makesOf(x).includes("same"));
		// (the games' part held still, all as they are: what the rest saves is read off the total)
		g.compress = true; g.own = { ...mine }; for (const x of list) g.own[x.id] = { make: "same", auto: true };
		const total = () => { memo = {}; return need(); };
		slArt(0); slAv({}); const base = total(), acts = [], add = (step, l) => acts.push(...l.filter((a) => a.save > 0).sort((a, b) => b.save - a.save));
		const at = new Map(list.map((x) => [x.id, x.bytes])), to = (x, make, preset) => { const b = estimateOf(x, make, preset), save = at.get(x.id) - b; if (save > 0) at.set(x.id, b); return { what: "game", id: x.id, make, preset, save }; };
		let now = base; const av = {};
		const artTo = (q) => { slArt(q); const n = total(), save = now - n; now = n; return { what: "art", q, save }; };
		const avTo = (i) => ["lossless", "lossy", "books", "menu", "video"].map((kind) => { const v = window.zAVQ[i][2][kind]; av[kind] = v; slAv(av); const n = total(), save = now - n; now = n; return { what: "av", kind, v, save }; });
		const mark = (step, l) => l.map((a) => ({ ...a, step }));
		const chd = mark(1, list.filter((x) => makesOf(x).includes("chd")).map((x) => to(x, "chd")));
		add(1, chd); add(1, mark(1, [artTo(1)]));
		add(2, mark(2, [...avTo(2), artTo(2)]));
		const hives = list.filter((x) => makesOf(x).includes("hive"));
		add(3, mark(3, hives.map((x) => to(x, "hive", "handheld"))));
		add(4, mark(4, [...hives.map((x) => to(x, "hive", "smallest")), ...avTo(4), artTo(4)]));
		[g.compress, g.make, g.preset] = was; g.own = was[5];
		for (const x of Object.keys(cz)) if (!(x in was[3])) delete cz[x]; Object.assign(cz, was[3]); Object.assign(m, was[4]);
		memo = mem; slK = k;
		let t = 0; slP = { base, acts, sum: [0, ...acts.map((a) => t += a.save)], list };
		return slP;
	}
	function slArt(q) { const m = state.games.media; m.coverShrink = m.videoShrink = q > 0; if (q) { m.coverLevel = ["", "lossless", "sharp", "", "smallest"][q]; m.videoLevel = q === 4 ? "smallest" : "light"; } }
	function slAv(set) { const cz = state.av.cz; cz.copy = !Object.keys(set).length; Object.assign(cz, window.zAVQ[0][2], set); }
	const slAll = () => { const p = slPlan(); return p.sum[p.sum.length - 1]; };
	// how many steps free that much; and just enough to fit, null when nothing is
	const slSteps = (v) => { const p = slPlan(); const n = p.sum.findIndex((x) => x >= v - 1); return n < 0 ? p.acts.length : n; };
	const slJust = () => { const p = slPlan(), f = free(); if (f == null || p.base <= f) return 0; const over = p.base - f; return over > slAll() ? null : slSteps(over + 1); };
	// at the start: just enough; with room for everything, all that loses nothing; never enough, all it can
	const slStart = () => { const n = slJust(), p = slPlan(); return n == null ? p.acts.length : n || p.acts.filter((a) => a.step === 1).length; };
	const slSig = () => { const g = state.games, m = g.media; return JSON.stringify([g.compress, g.make, g.preset, state.av.cz, m.coverShrink, m.coverLevel]); };
	function slApply(n) {
		const p = slPlan(), g = state.games, av = {}; let art = 0;
		const own = Object.fromEntries(Object.entries(g.own).filter(([id]) => slMine(id)));
		for (const x of p.list) own[x.id] = { make: "same", auto: true };
		for (const a of p.acts.slice(0, n)) if (a.what === "game") own[a.id] = { make: a.make, preset: a.preset || null, auto: true }; else if (a.what === "art") art = a.q; else av[a.kind] = a.v;
		// (Advanced's own format and quality go with it, to what most of these games have: the user, 2026-12-23. A game with a
		// setting of its own isn't in the slider's list, so it keeps it)
		const hives = p.list.map((x) => own[x.id]).filter((o) => o.make === "hive"), small = hives.filter((o) => o.preset === "smallest").length;
		g.own = own; g.compress = n > 0 || slOwn() > 0; g.make = hives.length ? "hive" : "chd"; g.preset = small * 2 > hives.length ? "smallest" : "handheld";
		window.zArt(art); slArt(art); slAv(av);
		M.slideN = n; M.slideSig = slSig(); M.slideKey = slK;
		// (inside a redraw, the lists it had worked out are from before)
		if (memo) memo = {};
	}
	function slSay(n) {
		const p = slPlan(), done = p.acts.slice(0, n), step = done.reduce((t, a) => Math.max(t, a.step), 0);
		if (!n) return ["Nothing is compressed.", false];
		const last = new Map(done.filter((a) => a.what === "game").map((a) => [a.id, a.make])), all = p.list.length;
		const chd = [...last.values()].filter((x) => x === "chd").length, hive = last.size - chd;
		const has = (f) => done.some(f), rest = [has((a) => a.what === "av" && ["lossless", "lossy", "menu"].includes(a.kind)) && "music", has((a) => a.kind === "books") && "audiobooks", has((a) => a.kind === "video") && "videos", has((a) => a.what === "art") && "artwork"].filter(Boolean);
		const w = [last.size && (last.size === all ? (all === 1 ? "1 game" : "All " + all + " games") : last.size + " of " + all + " games"), ...rest].filter(Boolean);
		const s = w.length > 1 ? w.slice(0, -1).join(", ") + " and " + w[w.length - 1] : w[0];
		return [s[0].toUpperCase() + s.slice(1) + " compressed. " + (step < 2 ? "No quality lost." : step < 4 ? "Hard to notice on the handheld." : "Made for a small screen and speaker."), hive];
	}
	window.zSlide = () => M.picked && M.slide && state.step === "imp-sum" && !slBusy();
	let slEl = null, slAnim = false;
	function slTurn(stay) {
		sfx("tap");
		const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
		if (M.slide) {
			const end = () => { M.slide = false; if (!slBusy()) slApply(0); for (const [id, o] of Object.entries(state.games.own)) if (o.auto) delete state.games.own[id]; compOff(); window.zArt(0); M.slideN = null; render(); };
			if (still || !slEl || !slEl.isConnected) return end();
			S["imp-sum"].querySelector("[data-one-comp]").setAttribute("aria-checked", "false");
			slEl.animate([{ height: slEl.offsetHeight + "px", opacity: 1, overflow: "clip" }, { height: "0px", opacity: 0, overflow: "clip" }], { duration: 240, easing: "ease-out", fill: "forwards" }).onfinish = end;
			return;
		}
		M.slide = true; M.slideN = null; M.slideV = null; slEl = null; slAnim = !still;
		M.adv = true; state.basic = false; fillFromOld(); render();
		if (slEl && !stay) slEl.scrollIntoView({ block: "nearest", behavior: still ? "auto" : "smooth" });
	}
	function slRow() {
		return h("div", { class: "sum-row imp-row" },
			h("span", { class: "sum-k" }, h("button", { type: "button", class: "sw", role: "switch", "aria-checked": String(!!M.slide), "aria-label": "Compress files", "data-one-comp": "1" }), icon("compress"), "Compress files"),
			h("span", { class: "sum-v" }, h("span", { class: "sl-what", text: "Games, audio, video, artwork" }), rowButton("compress", "Compression Settings…", "Compression Settings")),
			h("span", { class: "sum-s" }));
	}
	function slPanel() {
		if (slEl) return slEl;
		const r = h("input", { type: "range", id: "sl-r", min: "0", max: "100", step: "1", "aria-label": "Size of the files, compressed" });
		slEl = h("div", { class: "sl" }, h("div", { class: "sl-in" }, h("button", { type: "button", class: "sl-fit", tabindex: "-1" }, "Just enough to fit"), r,
			h("div", { class: "sl-ends" }, h("span", {}, h("b", { text: "Smallest" }), h("i")), h("span", { class: "sl-now" }), h("span", {}, h("b", { text: "Original size" }), h("i")))),
			h("p", { class: "sl-d" }), h("p", { class: "sl-h" }), h("p", { class: "sl-own" }));
		// (smaller to the left, as every compression slider here and in Beehive: the user, 2026-12-22, twice. A place on it is a
		// share of all it can save, so an inch of it is as many MB anywhere)
		// (kept as its place on the slider: what each place saves changes as the games are measured)
		r.addEventListener("input", () => { M.slideV = (100 - r.value) / 100; slApply(slSteps(M.slideV * slAll())); render(); });
		slEl.querySelector(".sl-fit").addEventListener("click", () => { if (r.disabled) return; M.slideV = null; slApply(slStart()); render(); r.focus({ preventScroll: true }); });
		if (slAnim) { slAnim = false; const el = slEl; requestAnimationFrame(() => { const hh = el.offsetHeight; if (hh) el.animate([{ height: "0px", opacity: 0, overflow: "clip" }, { height: hh + "px", opacity: 1, overflow: "clip" }], { duration: 420, easing: SPRING }); }); }
		return slEl;
	}
	// what changes as it slides, written in place: the slider itself is never drawn again under the pointer
	function slDraw() {
		if (!slEl || !slEl.isConnected) return;
		const sec = S["imp-sum"], r = slEl.querySelector("input"), ready = slReady(), f = free(), say = (el, t) => { if (el.textContent !== t) el.textContent = t; }, el = (c) => slEl.querySelector(c);
		if (!ready) setTimeout(measureNext, 0);
		const custom = ready && M.slideN != null && slSig() !== M.slideSig;
		// at first, and whenever what's copied or its size changes: just enough again, or as much as was asked for
		if (ready && !custom) { slPlan(); if (M.slideN == null || M.slideKey !== slK) slApply(M.slideV == null ? slStart() : slSteps(M.slideV * slAll())); }
		const p = ready ? slPlan() : null, n = M.slideN, all = ready ? slAll() : 0, just = ready ? slJust() : null, own = ready ? slOwn() : 0;
		const pos = (k) => all ? p.sum[k] / all * 100 : 0;
		r.disabled = !ready || !all;
		if (ready && n != null) { const v = 100 - Math.round(M.slideV == null ? pos(n) : M.slideV * 100); if (+r.value !== v && document.activeElement !== r || M.slideV == null) r.value = String(v); }
		slEl.classList.toggle("wait", !ready);
		const mk = el(".sl-fit"); mk.classList.toggle("none", !just); if (just) { const x = 1 - pos(just) / 100; mk.style.left = `calc(8px + (100% - 16px) * ${x.toFixed(4)})`; mk.style.setProperty("--x", (-100 * Math.min(1, Math.max(0, x))).toFixed(1) + "%"); mk.style.setProperty("--p", (100 * x).toFixed(1) + "%"); }
		const [e0, e1] = slEl.querySelectorAll(".sl-ends i"); say(e0, p ? "~ " + gb(p.base - all) : "…"); say(e1, p ? gb(p.base) : "…");
		const t = ready ? need() : 0, now = el(".sl-now"); say(now, ready ? "~ " + gb(t) + (f == null ? "" : t <= f ? " · fits" : " · " + gb(t - f) + " larger than what the card can hold") : ""); now.classList.toggle("over", ready && f != null && t > f);
		const [d, hive] = !ready ? [slWait(), 0] : custom ? ["Custom, set in Compression Settings. Moving the slider replaces it.", 0] : slSay(n);
		say(el(".sl-d"), d);
		say(el(".sl-h"), ready && picked().some((x) => x.make === "hive") ? "Includes .hive games. These play only in the Beehive cores, which are only in ZyperOS. Keep your originals." : "");
		say(el(".sl-own"), own && !custom ? own + (own === 1 ? " file keeps its" : " files keep their") + " own setting from Compression Settings." : "");
		if (ready) for (const [k, , , total] of kinds()) { const e = sec.querySelector(`[data-imp-on="${k}"]`); if (e) say(e.closest(".sum-row").querySelector(".sum-s"), total); }
		const saved = p ? p.base - t : 0; say(sec.querySelector("[data-one-comp]").closest(".sum-row").querySelector(".sum-s"), saved > 5e5 ? "↓ " + gb(saved) : "");
		if (ready && fitDone) { const done = fitDone; fitDone = null; done(f == null || t <= f); }
	}

	// Compress to Fit (problems.js): the slider on, at just enough. Whether everything then fits, once the sizes are known (slDraw)
	let fitDone = null;
	const fitNow = () => new Promise((done) => {
		fitDone = done;
		if (M.pick) { M.pick = false; go("imp-sum"); }
		if (!M.slide) return slTurn(true);
		M.slideV = null;
		if (slReady()) slApply(slStart());
		render();
	});
	// ---- whether it all fits, right of the two cards, where the rows lose nothing to it (the user, 2026-12-23): the first
	// problem and the way to fix it (problems.js), or that everything fits. One element, written in place
	const spotBad = () => { if (!M.plan || M.slide && !slReady()) return ""; const f = free(), n = need(); return f != null && n > f ? gb(n - f) : ""; };
	let spot = null;
	const spotEl = () => spot || (spot = window.zProblemBox("spot"));
	function spotDraw() {
		if (!spot || !spot.isConnected) return;
		const f = free(), bad = spotBad(), wait = M.slide && !slReady(), l = window.zProblems();
		if (wait) return spot.say("wait", slWait().split("…")[0] + "…", slWait().split("… ")[1] || "", 0);
		if (bad) return spot.say("stop", bad + " will not fit", "Must be fixed to continue", l.length);
		if (l.length) return spot.say("soft", l.length === 1 ? l[0].what : l.length + " problems found", window.zProblemSub(l), l.length);
		spot.say("ok", "Everything fits", gb(need()) + " selected" + (f == null ? "" : ", " + gb(f) + " free"), 0);
	}

	const compWhat = () => { const m = state.games.media;
		return [state.games.compress && "Games", !state.av.cz.copy && "Audio", !state.av.cz.copy && "Video", (m.coverShrink || m.videoShrink) && "Artwork"].filter(Boolean).map((w, i) => i ? w.toLowerCase() : w).join(", "); };
	// (the art and videos sent with their games counted with them, never twice)
	const compSaved = () => picked().reduce((t, x) => t + x.game.bytes - x.bytes, 0) + avPicks().reduce((t, x) => t + x.bytes - x.after, 0)
			+ (M.adv ? mediaBytesFull() - mediaBytes() : 0) + artOwn((b) => whole(b) - est(b));

	// a row's way into its own part of the list (the user, 2026-12-23: a link only there with Compress on couldn't be found)
	const ROW_LIST = { games: "games", bios: "other", music: "av", menu: "av", books: "av", videos: "av", art: "art" };
	// the BIOS files the games selected need, not coming from anywhere
	const biosLost = () => M.adv ? basicBiosMissing() : [];
	const missSay = () => { const l = biosLost(), t = "Missing for " + (SHELF_NAME[l[0][0].tag] || l[0][0].tag) + (l.length > 1 ? " and " + (l.length - 1) + " more" : ""); return h("span", { class: "imp-miss", title: t }, h("span", { class: "imp-wide", text: "⚠ " + t }), h("span", { class: "imp-thin", text: "⚠ " + l.length + " missing" })); };
	const rowButton = (k, text, label) => h("button", { type: "button", class: "src-btn one-row", "data-one-row": k, "aria-label": label, text });
	function sumRows(review) {
		const rows = review ? [h("div", { class: "sum-row imp-row imp-heads" }, h("span", { class: "sum-k" }, h("span", { class: "imp-sw-gap" }), "Copied"),
			h("span", { class: "sum-v", text: "Details" }), h("span", { class: "sum-s", text: "Amount" }))] : [];
		for (const [k, name, what, total] of kinds()) {
			const off = M.on[k] === false;
			rows.push(h("div", { class: "sum-row imp-row" + (off ? " off" : "") },
				h("span", { class: "sum-k" }, review && !["saves", "states", "library", "settings", "wifi", "accounts", "fav"].includes(k) ? h("span", { class: "imp-sw-gap" }) : h("button", { type: "button", class: "sw", role: "switch", "aria-checked": String(!off), "aria-label": name, "data-imp-on": k }), icon(k), name),
				h("span", { class: "sum-v" }, h("span", {}, k === "bios" && !off && !review && biosLost().length ? missSay() : what), review || !ROW_LIST[k] ? null : rowButton(k, "Change…", "Change " + name)),
				h("span", { class: "sum-s", text: total })));
		}
		if (!review) rows.push(slRow());
		if (!review && M.slide) rows.push(slPanel());
		if (!review) { const l = linuxRow(); if (l) rows.push(l); }
		return rows;
	}
	function room() {
		const n = need(), fr = free(), ok = fr == null || n <= fr, where = M.install ? "on the ZyperOS card after the install" : "on the ZyperOS card";
		if (M.slide && !slReady()) return h("div", { class: "imp-room" }, h("span", { class: "imp-room-bar" }, h("i")), h("span", { text: slWait() }));
		const bar = h("i");
		bar.style.width = fr ? Math.min(100, n / fr * 100) + "%" : "0%";
		return h("div", { class: "imp-room" + (ok ? "" : " over") },
			h("span", { class: "imp-room-bar" }, bar),
			fr == null ? h("span", { text: gb(n) }) : ok ? h("span", { text: `${gb(n)} of ${gb(fr)} free ${where}` })
				// too much: what to copy, what's free, and where to turn some off (the user, 2026-12-21: say where the
				// Systems button is)
				: h("span", {}, `${gb(n)} to copy; ${gb(fr)} free ${where}. ${gb(n - fr)} will not fit: `,
					...(M.slide ? [slJust() == null ? "even at its smallest, so leave some out." : "move the slider to the left, or leave some out."] : compOn() ? ["leave some out."] : ["turn on ", h("b", { text: "Compress files" }), ", or leave some out."])),
			// (the way into the list, always there: the user, 2026-12-22)
			h("button", { type: "button", class: "src-btn one-pick", "data-one-pick": "games", text: "Choose what to copy…" }));
	}
	// The note on the room left, after a redraw: its height eased from what it was on the shared spring, so what's
	// under it glides, and its new words faded in (never a jump: the user, 2026-12-20)
	function roomEase(host) {
		const r = host.querySelector(".imp-room");
		if (!r) { delete host.dataset.roomH; return; }
		const hh = r.getBoundingClientRect().height, was = +host.dataset.roomH || 0, said = host.dataset.roomT, text = r.textContent;
		host.dataset.roomH = String(hh);
		host.dataset.roomT = text;
		if (!was || !hh || matchMedia("(prefers-reduced-motion: reduce)").matches) return;
		if (Math.abs(was - hh) >= 2) r.animate([{ height: was + "px", overflow: "clip" }, { height: hh + "px", overflow: "clip" }], { duration: 420, easing: SPRING });
		if (said !== text) r.children[1].animate([{ opacity: 0 }, { opacity: 1 }], { duration: 180, easing: "ease-out" });
	}
	const busyLine = () => M.reading ? h("p", { class: "imp-reading", text: "Reading " + readName() + "…" + readN() })
		: M.error ? h("p", { class: "imp-err", text: M.error }) : null;
	function drawSum() {
		const s = S["imp-sum"];
		const b = busyLine(), ask = srcAsk() ? srcWays() : "";
		if (b || !M.plan) return s.replaceChildren(srcLineRow(), ask, b && !M.error ? b : "");
		putIn(s, [srcLineRow(), ask,
			h("div", { class: "sum-table" }, ...sumRows()),
			h("h2", { class: "cant-h", text: "Not copied" }),
			notTable("sum")]);
	}
	function drawReview() {
		const s = S["imp-review"];
		const flat = (k, name, what) => h("div", { class: "sum-row imp-row" }, h("span", { class: "sum-k" }, h("span", { class: "imp-sw-gap" }), icon(k), name),
			h("span", { class: "sum-v", text: what, title: what }), h("span", { class: "sum-s" }));
		const zy = M.install ? [flat("card", "ZyperOS", state.source === "file" && state.image ? state.image.name : "Latest release " + (state.release || ""))] : [];
		const p = picked(), made = M.adv ? p.filter((x) => x.make && x.make !== "same").length : 0;
		const comp = flat("compress", "Compression", compOn() ? compWhat() : "None, copied as they are");
		const check = h("input", { type: "checkbox" });
		check.checked = !!state.games.checkCopies;
		check.addEventListener("change", () => { state.games.checkCopies = check.checked; });
		const card = state.cards.find((c) => c.id === state.cardId);
		const box = (to, label, name, line) => h("div", { class: "imp-ft-card" + (to ? " to" : "") }, h("small", { text: label }), h("b", { text: name }), h("span", { text: line, title: line }));
		const fromCard = M.from && M.from.card;
		const strip = h("div", { class: "imp-ft" },
			box(false, "From", fromWhat().replace(/^the /, "").replace(/^./, (c) => c.toUpperCase()),
				[fromCard ? fromCard.name : M.from && M.from.path, srcSize(M.from), fromCard ? "not changed" : ""].filter(Boolean).join(" · ")),
			goDots(),
			box(true, "To", "ZyperOS card", card ? cardFull(card) + " · " + size(card.size_bytes) : ""));
		s.replaceChildren(
			strip,
			M.install ? h("p", { class: "imp-erase", text: "Erases everything on this card, then installs ZyperOS." }) : "",
			h("div", { class: "sum-table" }, ...zy, ...sumRows(true), comp),
			room(),
			h("label", { class: "check" }, check, h("span", { text: "Check each file after copying (slower)" })));
		roomEase(s);
	}

	// ---- Choose your card: the old card is left out (it can't be the new card)
	let byHand = "";
	$("cards").addEventListener("click", (e) => { const b = e.target.closest("[data-id]"), c = b && state.cards.find((x) => x.id === b.dataset.id); if (c) { byHand = cardKey(c); wfOk.to = wfCk(c); } }, true);
	// (before the page's steps are worked out: they go by the card chosen)
	let isO = () => false;
	function settle() {
		const olds = newCard() ? (M.from && M.from.card ? [M.from] : [...seen.values()].filter((s) => s.os && s.os !== "ZyperOS")).map((s) => s.card.id + cardKey(s.card)) : [];
		isO = (c) => olds.includes(c.id + cardKey(c));
		const left = state.cards.filter((c) => !isO(c)), hide = left.some(choosable), now = state.cards.find((c) => c.id === state.cardId);
		cardLeftOut = (c) => isO(c);
		if (!wfPage() || state.screen !== "main") return;
		if (newCard()) { const c = wfDone("from") && state.cards.find((x) => wfCk(x) === wfOk.to && choosable(x) && !isO(x)); state.cardId = c ? c.id : null; return; }
		if (now && isO(now) && (hide || byHand !== cardKey(now))) state.cardId = null;
		if (olds.length && left.length === 1 && left[0].os && choosable(left[0]) && !selected()) state.cardId = left[0].id;
	}
	const rc = renderCards;
	renderCards = function () {
		settle(); queueMicrotask(wfDraw);
		rc();
		for (const b of $("cards").querySelectorAll("[data-id]")) {
			const c = state.cards.find((x) => x.id === b.dataset.id), s = c && isO(c) ? [...seen.values()].find((x) => x.card.id === c.id) : null, w = b.querySelector(".card-what");
			if (s && w && newCard()) { const t = s.os + " · migrating from"; if (w.textContent !== t) w.textContent = t; }
		}
	};

	// ---- after each of the app's redraws: these pages and the footer ---------
	const go1 = go;
	go = (s) => {
		const keep = [state.step, s].sort().join() === "imp-review,imp-sum" && state.screen === "main", y = $("main").scrollTop, r = go1(s);
		if (keep) $("main").scrollTop = y;
		return r;
	};
	// ---- Review: a window over Migration Settings
	let rev = null, revKey = "";
	const revOpen = () => M.picked && state.step === "imp-review" && state.screen === "main" && !M.revGo;
	function revShut() { sfx("back"); go("imp-sum"); $("next").focus({ preventScroll: true }); }
	function revBody() {
		const card = selected(), nx = $("next"), note = $("note").textContent, lbl = nx.firstChild ? nx.firstChild.textContent : "";
		const on = kinds().filter(([k]) => M.on[k] !== false), off = kinds().filter(([k]) => M.on[k] === false), low = (l) => l.map((w, i) => i && w !== "BIOS" && w !== "Wi-Fi networks" ? w.toLowerCase() : w).join(", ");
		const some = on.filter((x) => / left out$/.test(x[2])).map((x) => x[2].replace(/ left out$/, "") + " of the " + x[1].toLowerCase());
		const line = (k, v) => v ? h("tr", {}, h("th", { text: k }), h("td", { text: v })) : null;
		const box = (to, label, name, what) => h("div", { class: "imp-ft-card imp-end" + (to ? " to" : "") }, !to ? fromPic() : sdPic("ZyperOS"), h("span", { class: "imp-end-t" }, h("small", { text: label }), h("b", { text: name }), h("span", { text: what, title: what })));
		const from = M.from && M.from.card, old = card && [...seen.values()].find((s) => s.card.id === card.id && s.os && s.os !== "ZyperOS");
		const has = card ? [old && old.os, ...contents(card), !old && !contents(card).length && usedSay(card)].filter(Boolean) : [], and = (l) => l.length > 1 ? l.slice(0, -1).join(", ") + " and " + l[l.length - 1] : l[0];
		const rm = room(); rm.querySelector("button")?.remove();
		const saved = compOn() ? compSaved() : 0, hive = picked().some((x) => x.make === "hive");
		const check = h("input", { type: "checkbox" }); check.checked = !!state.games.checkCopies;
		check.addEventListener("change", () => { state.games.checkCopies = check.checked; });
		const go2 = h("button", { type: "button", class: "go" + (M.install ? " erase" : ""), id: "imp-rev-go", text: lbl }); go2.disabled = nx.disabled;
		go2.addEventListener("click", () => nx.click());
		return [
			M.install ? h("div", { class: "imp-rev-erase" }, h("img", { src: "zyper/head-worried.svg", alt: "", width: 48, height: 48 }), h("div", {}, h("b", { id: "imp-rev-t", text: "Erase This Card?" }),
				h("p", { text: "Everything on " + (card ? cardFull(card) : "it") + " is erased" + (has.length ? ", including " + and(has) : "") + "." })))
				: h("div", { class: "cu-top" }, h("b", { id: "imp-rev-t", text: lbl })),
			h("p", { class: "sa-lead", text: M.install ? "This is the last step before the card is erased and your files are copied." : "This is the last step before your files are copied." }),
			h("div", { class: "imp-ft" }, box(false, "From", fromWhat().replace(/ card$/, M.from && M.from.backedUp ? " backup" : " card").replace(/^the /, "").replace(/^./, (c) => c.toUpperCase()), [M.from && fromSub(), from && !M.from.backedUp ? "not changed" : ""].filter(Boolean).join(" · ")),
				goDots(), goInto(box(true, "To", M.dest && M.dest.os ? "ZyperOS card" : "New ZyperOS card", card ? [card.name, printedSize(card.size_bytes), card.reader].filter(Boolean).join(" · ") : ""))),
			h("table", { class: "s-facts sa-table imp-rev-t" }, h("tbody", {}, ...[
				M.install ? line("Installs", state.source === "file" && state.image ? state.image.name : "ZyperOS " + (state.release || "")) : null,
				line("Copies", low(on.map((x) => x[1]))), line("Leaves out", low([...off.map((x) => x[1]), ...some])),
				line("Replaces", M.adv ? biosFiles().filter((r) => r.on && /^Replaces/.test(r.note || "")).map((r) => r.name + ", " + r.say.split(" · ")[0] + " BIOS. The card's copy is the wrong size.").join(" ") : ""),
				saved > 5e5 ? line("Compresses", (state.av.cz.video === "keep" ? compWhat().replace(/, video/, "") : compWhat()) + " · ↓ " + gb(saved)) : null].filter(Boolean))),
			thereBox(),
			hive ? h("p", { class: "sa-note", text: "Includes .hive games. These play only in the Beehive cores, which are only in ZyperOS. Keep your originals." }) : null,
			rm, note ? h("p", { class: "imp-rev-note", text: note }) : null,
			h("label", { class: "check" }, check, h("span", { text: "Check each file after copying (slower)" })),
			h("div", { class: "sa-acts" }, h("button", { type: "button", id: "imp-rev-no", text: "Cancel", onclick: revShut }), go2)].filter(Boolean);
	}
	// The games the card has already: skipped, or replaced, each said (up to five; more, by kind, and all of them in a window)
	const fmt = (e) => { e = "." + e; return e === ".cue" ? ".cue/.bin" : e; }, MADE = { hive: "hive", chd: "chd", zip: "zip" };
	function thereSay(x) {
		const own = x.path.split(".").pop().toLowerCase(), has = fmt(x.card_as || own), m = makeOf(x), gets = fmt(MADE[m] || own);
		return { name: x.name, sys: SHELF_NAME[x.tag] || x.tag || "", other: has !== gets, n: "Keeps " + has, y: has === gets ? "Replaces " + has : "Adds " + gets + ", removes " + has, has, gets };
	}
	const thereWhat = (g) => h("span", { class: "th-w" }, h("span", { class: "n", text: g.n }), h("span", { class: "y", text: g.y }));
	const thereRow = (g, sys) => h("div", { class: "th-r" + (sys ? " sys" : "") }, h("b", { text: g.name, title: g.name }), sys ? h("i", { text: g.sys }) : null, thereWhat(g));
	const thereHead = (n, all) => { const over = state.games.thereDo === "overwrite", b = (v, t) => h("button", { type: "button", id: (all ? "th-all-" : "th-") + v, "aria-pressed": String(over === (v === "replace")), text: t, onclick: () => { sfx("tap"); thereSet(v === "replace"); for (const e of document.querySelectorAll(".th")) thereMark(e); render(); } });
		return h("div", { class: "th-top" }, h("b", { text: many(n, "game") + (n === 1 ? " is" : " are") + " already on the card" }), h("span", { class: "th-seg", role: "group", "aria-label": "Games already on the card" }, b("skip", "Skip"), b("replace", "Replace"))); };
	const thereMark = (e) => { const over = state.games.thereDo === "overwrite"; e.classList.toggle("over", over); for (const b of e.querySelectorAll(".th-seg button")) b.setAttribute("aria-pressed", String(over === /replace$/.test(b.id))); };
	function thereBox() {
		const l = thereAll().map(thereSay); if (!l.length) return null;
		const other = l.filter((g) => g.other), same = l.length - other.length, one = new Set(other.map((g) => g.y)).size === 1;
		const line = (n, t, y) => n ? thereRow({ name: many(n, "game") + " in " + t, n: "Keeps the card's " + (n === 1 ? "copy" : "copies"), y }) : null;
		const e = h("div", { class: "th" }, thereHead(l.length), h("div", { class: "th-l" }, ...(l.length <= 5 ? l.map((g) => thereRow(g)) : [
			line(same, "the same format", "Replaces the card's copies"), line(other.length, "another format", one ? other[0].y : "Adds the new format, removes the card's"),
			h("div", { class: "th-more" }, h("button", { type: "button", class: "src-btn", id: "th-see", text: "See All " + l.length.toLocaleString() + "…", onclick: () => thereAllOpen() }))]).filter(Boolean)));
		thereMark(e); return e;
	}
	function thereAllOpen() {
		const l = thereAll().map(thereSay).sort((a, b) => a.name.localeCompare(b.name)), list = h("div", { class: "th-l" }), n = h("span", {}), find = h("input", { type: "search", placeholder: "Find a game", "aria-label": "Find a game" });
		const shut = () => { removeEventListener("keydown", key, true); if (still1()) el.remove(); else el.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, fill: "forwards" }).onfinish = () => el.remove(); if (rev) rev.inert = false; const b = $("th-see"); if (b) b.focus({ preventScroll: true }); };
		const card = h("div", { class: "cu-card th th-d", role: "dialog", "aria-modal": "true", "aria-label": "Games already on the card" }, thereHead(l.length, true), find, list, h("div", { class: "th-f" }, n, h("button", { type: "button", class: "go", text: "Done", onclick: shut })));
		const el = h("div", { class: "cu-veil", onclick: (e) => { if (e.target === el) shut(); } }, card);
		const key = (e) => { if (e.key === "Escape") { e.stopImmediatePropagation(); e.preventDefault(); return shut(); } if (e.key === "Tab") { const f = [...card.querySelectorAll("button, input")], i = f.indexOf(document.activeElement); e.preventDefault(); f[(i + (e.shiftKey ? f.length - 1 : 1)) % f.length].focus(); } };
		// (thousands at most: a row's a few plain elements, drawn as they're scrolled to: content-visibility)
		const draw = () => { const q = find.value.trim().toLowerCase(), s = q ? l.filter((g) => g.name.toLowerCase().includes(q)) : l; list.replaceChildren(...s.map((g) => thereRow(g, true))); n.textContent = q ? s.length.toLocaleString() + " of " + many(l.length, "game") : ""; };
		find.addEventListener("input", draw); draw(); thereMark(card); addEventListener("keydown", key, true);
		if (rev) rev.inert = true; document.body.append(el); find.focus({ preventScroll: true });
		if (!still1()) { el.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200 }); card.animate([{ transform: "scale(.96)" }, { transform: "none" }], { duration: 420, easing: REF_SPRING }); }
	}
	const still1 = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
	function revDraw() {
		const open = revOpen();
		document.body.classList.toggle("imp-rev-on", open);
		for (const id of ["main", "bottom"]) if (!!$(id).inert !== open && (open || $(id).dataset.rev)) { $(id).inert = open; if (open) $(id).dataset.rev = "1"; else delete $(id).dataset.rev; }
		if (!open) {
			if (!rev) return;
			const v = rev; rev = null; revKey = "";
			if (still1()) return v.remove();
			v.style.pointerEvents = "none";
			v.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, easing: "ease-in", fill: "forwards" }).onfinish = () => v.remove();
			return;
		}
		const nx = $("next"), key = JSON.stringify([state.cardId, M.install, M.on, nx.textContent, nx.disabled, $("note").textContent, need(), free(), state.release, compWhat(), M.from && M.from.key, thereAll().length, biosNeeded().length]);
		if (rev && revKey === key) return;
		revKey = key;
		if (rev) { const f = document.activeElement && document.activeElement.id; rev.firstChild.replaceChildren(...revBody()); if (f && $(f)) $(f).focus({ preventScroll: true }); return; }
		const box = h("div", { class: "cu-card sa-card imp-rev", role: "dialog", "aria-modal": "true", "aria-labelledby": "imp-rev-t" }, ...revBody());
		rev = h("div", { class: "cu-veil imp-rev-veil", onclick: (e) => { if (rev && e.target === rev) revShut(); } }, box);
		document.body.append(rev);
		if (!still1()) { rev.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200 }); box.animate([{ transform: "scale(.96)" }, { transform: "none" }], { duration: 420, easing: REF_SPRING }); }
		// (an erase starts on Cancel: Return never erases a card by itself)
		$(M.install ? "imp-rev-no" : "imp-rev-go").focus({ preventScroll: true });
	}
	document.addEventListener("keydown", (e) => { if (e.key === "Escape" && rev) { e.preventDefault(); e.stopPropagation(); revShut(); } }, true);
	const drawers = { "imp-src": drawSrc, "imp-backup": drawBackup, "imp-new": drawNew, "imp-sum": drawSum, "imp-swap": () => {}, "imp-review": () => {} };
	const drawNow = () => { if (drawers[state.step]) drawers[state.step](); };
	const rn = renderNow;
	renderNow = function () {
		// from What to do's tile: the app's Add games and files, once past What to do (its tile isn't shown selected)
		settle(); follow1(); follow2();
		if (M.picked && M.later && state.step === "action") state.action = null;
		else if (M.picked && M.later && !M.install) state.action = "games";
		else if (M.picked && M.install !== null && state.step !== "device") {
			state.action = M.install ? "fresh" : "games";
			// New Install: the app's Add games now (the write, then the games and these files on the same screen)
			if (M.install) state.setup = "now";
		}
		throughLists();
		if (M.picked && M.adv) { artShares(); askShares(); }
		follow();
		rn();
		if (state.step === "imp-review") { S["imp-review"].hidden = true; S["imp-sum"].hidden = false; if (!S["imp-sum"].firstChild) drawSum(); $("note-last").textContent = ""; }
		if (M.picked || ["games", "device", "action"].includes(state.step)) lookAtCards();
		const on = IMP.includes(state.step) && state.screen === "main";
		tile.classList.toggle("on", M.picked && M.later && state.step === "action");
		tile.setAttribute("aria-checked", String(M.picked && M.later));
		migBox.hidden = state.step !== "device" || state.screen !== "main";
		migNote.classList.toggle("on", M.picked && !M.later);
		if (state.step === "device") { const l = known(), t = l.length === 1 ? "Found: " + srcName(l[0]) + " card" + (l[0].card.name && l[0].card.name !== srcName(l[0]) ? " · " + l[0].card.name : "") + " · " + srcSize(l[0]) : l.length ? l.length + " cards to migrate from found" : "Insert the card you're migrating from, or use a backup later.", el = migNote.lastElementChild; if (el.textContent !== t) el.textContent = t; }
		// (on its pages the note below says what's chosen: the app's own line for that, a message of its own, stays empty)
		if (IMP.includes(state.step) || state.step === "action" && M.picked && M.later) $("note-pick").textContent = "";
		if (state.step === "action" && M.picked && M.later) {
			$("next").disabled = false;
			$("note").textContent = "Migration Assistant selected";
		}
		if (false && known().length && !state.cards.some((c) => choosable(c) && !cardLeftOut(c) && !known().some((s) => s.card.id === c.id))) $("note").textContent = (known().length === 1 ? "Only the " + srcName(known()[0]) + " card is in." : "Only cards to migrate from are in.") + " Insert the card you're migrating to.";
		if (newCard() && wfPage() && state.screen === "main" && M.install && !$("note").textContent) { $("note").textContent = eraseSay(); $("note").classList.add("warn"); }
		// Card Backup's swap: the old card out, a card to copy to in
		if (M.backup === "swap" && M.from && M.from.card && !state.cards.some(isOld)
			&& state.cards.some((c) => !!M.dest && cardKey(c) === M.dest.key)) M.backup = "done";
		drawMig();
		if (notice && M.from && M.from.card && !state.cards.some(isOld)) notice = false;
		if (notice && bgOn()) notice = false;
		if (notice && (state.step === "games" || IMP.includes(state.step)) && M.picked && M.from && M.backup !== "swap") {
			const n = $("note"), t = "Switched to the " + srcName(M.from) + " backup. You can remove the " + srcName(M.from) + " SD card.";
			if (n.textContent !== t) { n.textContent = t; n.classList.remove("err", "warn"); }
		}
		const main = M.picked && state.screen === "main", choosing = main && M.pick === "games" && state.step === "games", paged = main && M.pick === state.step;
		document.body.classList.toggle("mig-pick", choosing);
		document.body.classList.toggle("mig-av", choosing && !!M.plan && M.plan.items.some((it) => ["music", "menumusic", "audiobook", "video"].includes(it.kind)));
		document.body.classList.toggle("mig-flow-cz", main && M.pick === "compress");
		window.zMigPick = choosing ? pickNote : null;
		duoDraw(paged && ["games", "compress"].includes(state.step));
		const ends = () => { drawTwos(); drawPlaces(); landed(); endDraw(); }, late = on && state.step === "imp-sum"; endsNow = ends;
		if (!late) ends();
		if (paged) {
			$("add-mode").classList.add("off");
			$("back").hidden = true;
			footLabel($("next"), "Migration Settings", 1);
			$("next").dataset.tip = $("next").dataset.nextTip = "Back to Migration Settings";
			$("next").hidden = false;
			$("next").disabled = !state.games.scan || !!state.games.scanning;
			$("note").textContent = $("next").disabled && !state.games.error ? "Migration Settings open when indexing is done" : "";
		}
		if (!on) return;
		const key = JSON.stringify([state.step, M.picked, M.later, M.install, M.one, M.backup, M.pct, M.adv, M.on, M.sys, M.open, !!M.slide, M.pick, M.chose, !!state.games.scan, M.adv ? picked().length + avPicks().length : 0, M.reading, M.error,
			M.from && M.from.key, M.from && M.from.src, M.from && M.from.split, M.linuxBusy, M.plan && M.plan.items.length, state.cardId, state.release, sources().map((s) => s.key + s.os), looking.size, fromGone(), M.auto,
			state.step === "imp-review" ? picked().map((x) => x.id + x.make) : 0, free(),
			// (every amount it says: the box art is read after the games, with nothing else changed. The size slider writes its own)
			state.step === "imp-sum" && !M.slide && M.plan ? [need(), ...kinds().map((k) => k[3])] : 0]);
		if (S[state.step].dataset.key !== key) {
			S[state.step].dataset.key = key;
			drawNow();
		}
		if (late) ends();
		if (M.slide && state.step === "imp-sum") slDraw();
		if (state.step === "imp-sum") spotDraw();
		const nx = $("next");
		nx.hidden = false;
		$("back").hidden = false;
		$("back").disabled = false;
		if (state.step === "imp-src") {
			nx.disabled = !(M.from && (M.plan || M.from.ext4 && !M.reading)) && M.one !== "no";
			$("note").textContent = M.reading ? "Reading " + readName() + "…" : M.one === "no" ? "Card Backup selected"
				: M.from ? srcName(M.from) + (M.from.folder ? " backup" : " card") + " selected" : "";
		} else if (state.step === "imp-backup") {
			if (M.backup !== "done") footLabel(nx, "Back Up", 1);
			nx.disabled = M.backup === "running" || M.backup === "swap" || (M.backup === "ask" && !backupOld());
			$("note").textContent = { ask: backupOld() ? "" : backupOlds().length > 1 ? "Remove all but one card to migrate from." : "Waiting for the card you're migrating from…", running: "", swap: M.dest && M.dest.os ? "Waiting for the ZyperOS card…" : "Waiting for the card you're migrating to…", done: "" }[M.backup];
		} else if (state.step === "imp-new") {
			nx.disabled = M.install === null;
			$("note").textContent = M.install === null ? "" : (M.install ? "Erase and install" : "Keep ZyperOS") + " selected";
		} else if (state.step === "imp-sum") {
			nx.disabled = !M.plan || gone() || fromGone() || (free() != null && need() > free()) || slBusy() || M.slide && !slReady() || bgOn() && M.backup === "running";
			// (that it doesn't fit is said beside the cards)
			$("note").textContent = bgOn() && M.backup === "running" ? "You can swap cards when the backup is done." : !M.plan || over() && !M.slide ? ""
				: M.slide && !slReady() ? "Review opens when the space is calculated" : slBusy() && !state.games.error ? "Review opens when indexing is done" : "";
			$("note").classList.remove("warn");
			if (!$("note").textContent && M.plan && state.games.error && !state.games.scan) { $("note").textContent = sentence(state.games.error); $("note").classList.add("warn"); }
		} else if (state.step === "imp-swap") {
			const p = problem("imp-swap", selected()), big = !p && over();
			nx.disabled = !!p || big;
			$("note").textContent = p ? p.text : big ? "Not enough space on this card. Leave files out in Migration Settings" + (eraseFits() ? ", or choose Erase." : ".") : M.install ? eraseSay() : "";
			$("note").classList.toggle("warn", big || !!(p && p.warn) || !p && !!M.install);
		} else {
			// (named by the app's footer, as its own Review)
			nx.disabled = !M.plan || gone() || fromGone() || nx.disabled || over();
			$("note").textContent = "";
		}
		{ const c = selected(); if (c && M.dest && cardKey(c) === M.dest.key) { const o = [...seen.values()].find((s) => s.card.id === c.id && s.os), w = o ? o.os : c.os; M.dest.said = "Insert the " + (w ? w + " " : "") + "card you chose" + cardIs(c) + "."; } }
		if (gone() && ["imp-new", "imp-sum", "imp-review"].includes(state.step)) { nx.disabled = true; $("note").textContent = M.dest.said || "Insert the card you chose."; }
		if (!gone() && fromGone() && ["imp-sum", "imp-review"].includes(state.step)) $("note").textContent = "Insert the " + srcName(M.from) + " card again" + cardIs(M.from.card) + ".";
		drawMode();
	};
	// ---- one card reader: the backup under way, or made
	// what an erase takes from a card: the system on it, or how much of someone's own files
	const usedSay = (c) => c && !c.os && c.free_bytes != null && c.size_bytes - c.free_bytes > 1e8 ? gb(c.size_bytes - c.free_bytes) + " of files" : "";
	const eraseSay = () => { const c = selected(), o = c && [...seen.values()].find((s) => s.card.id === c.id && s.os), w = o ? o.os : usedSay(c); return "Erases everything on this card" + (w ? ", including " + w : "") + ", then installs ZyperOS."; };
	const bgOn = () => newCard() && wfOne() && (M.backup === "running" || !!(M.from && M.from.backedUp));
	// the card to come, by the size said: what the room is counted against until it's in
	let plan0 = null;
	const planned = () => { if (!plan0 || plan0.gb !== M.size) plan0 = { id: "planned", gb: M.size, name: M.size + " GB card", size_bytes: M.size * 998e6, reader: "", locked: false, device: null, labels: [], os: null, version: null, games: 0, songs: 0, books: 0, volume: null, free_bytes: null, started: false }; return plan0; };
	const isPlan = () => !!M.dest && !!plan0 && M.dest.key === cardKey(plan0);
	const sel0 = selected;
	selected = function () { const c = sel0(); return c || !bgOn() || !M.size || wfPage() || state.screen !== "main" || M.dest && !isPlan() ? c : planned(); };
	// its line over the footer
	const bkf = h("div", { class: "bkf", id: "bkf", hidden: true, role: "status" }); $("bottom").before(bkf);
	// Zyper piling up his own backup, on the line's top edge: while a card is copied, where the window has the room
	const zcv = h("canvas", { "aria-hidden": "true" }), hoard = h("div", { class: "hoard", hidden: true }, zcv), zh = window.zHoard(zcv), tall = matchMedia("(min-height: 720px)"); bkf.before(hoard); let zOn = false, zPc = 101;	// zPc: how far the backup was when he last came on; lower now, it's a new one
	function hoardDraw(on) {
		on = on && tall.matches; if (on === zOn) return; zOn = on;
		const g = getComputedStyle(hoard), at = hoard.hidden ? { height: "0px", opacity: 0 } : { height: g.height, opacity: g.opacity };
		hoard.getAnimations().forEach((a) => a.cancel()); if (on) { const pc = M.pct || 0; if (pc < zPc) zh.restart(); zPc = pc; hoard.hidden = false; zh.start(); }
		const end = () => { if (!zOn) { hoard.hidden = true; zh.stop(); } };
		if (still1()) end(); else hoard.animate([at, on ? { height: "84px", opacity: 1 } : { height: "0px", opacity: 0 }], { duration: 640, easing: REF_SPRING }).finished.then(end, () => {});
	}
	tall.addEventListener("change", () => bkDraw());
	let bkKey = "", bkAsk = false, bkOn = false;
	// How long the backup has left, by its own speed so far (nothing said for its first seconds): copied from the card,
	// then read back from this computer, each at its own (until the second has one, the card's)
	const leftSay = () => {
		const b = M.bk, now = performance.now();
		if (!b || now - b.first < 5000 || b.done <= b.from && !b.rate) return "";
		const rate = now - b.t0 > 3000 && b.done > b.from ? (b.done - b.from) / (now - b.t0) * 1000 : b.rate;
		if (!rate) return "";
		const m = Math.round((b.total - b.done) / rate / 60);
		return m < 1 ? "under 1 min left" : m < 60 ? "about " + m + " min left" : "about " + Math.floor(m / 60) + " hr " + (m % 60 ? m % 60 + " min " : "") + "left";
	};
	const dotLeft = () => { const l = leftSay(); return l ? " · " + l : ""; };
	function bkDraw() {
		const run = M.backup === "running", on = bgOn() && state.screen === "main" && run;
		if (!run) bkAsk = false;
		if (on !== bkOn) {
			bkOn = on; bkf.inert = !on;
			const g = getComputedStyle(bkf), at = bkf.hidden ? { height: "0px", opacity: 0 } : { height: g.height, opacity: g.opacity };
			bkf.getAnimations().forEach((a) => a.cancel());
			if (on) bkf.hidden = false;
			if (still1()) bkf.hidden = !on;
			else bkf.animate([at, on ? { height: "48px", opacity: 1 } : { height: "0px", opacity: 0 }], { duration: 420, easing: REF_SPRING }).finished.then(() => { bkf.hidden = !bkOn; }, () => {});
		}
		hoardDraw(on);
		if (!on) return;
		const nm = M.from.os ? M.from.os + " card" : "card", key = JSON.stringify([run, bkAsk, nm]);
		if (key !== bkKey) { bkKey = key;
			bkf.replaceChildren(...(bkAsk ? [h("b", { text: "Stop the backup?" }), h("span", { class: "bkf-t", text: "What's been copied is deleted." }), h("button", { type: "button", id: "bkf-no", text: "Keep Going" }), h("button", { type: "button", id: "bkf-yes", text: "Stop" })]
				: [h("b", { text: "Backing up the " + nm }), h("span", { class: "imp-bar bkf-bar" }, h("i")), h("span", { class: "bkf-t", id: "bkf-left" }), h("button", { type: "button", id: "bkf-stop", text: "Stop" })]));
			if (!still1()) for (const x of bkf.children) x.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260, easing: "ease-out" }); }
		const i = bkf.querySelector(".bkf-bar i"), l = $("bkf-left"), t = (M.pct || 0) + "%" + dotLeft();
		if (i) i.style.width = (M.pct || 0) + "%";
		if (l && l.textContent !== t) l.textContent = t;
	}
	bkf.addEventListener("click", (e) => {
		const b = e.target.closest("button"); if (!b) return; sfx("tap");
		bkAsk = b.id === "bkf-stop"; bkDraw();
		if (b.id !== "bkf-yes") { const f = $(bkAsk ? "bkf-no" : "bkf-stop"); if (f) f.focus({ preventScroll: true }); return; }
		// (what was chosen stays chosen, for the next one)
		invoke("import_backup_stop"); if (state.step !== "card") go("card");
	});
	listen("migration-backup-progress", () => { bkDraw(); renderStatus(); });
	// ---- its ring at the top left, with the app's other background jobs (the user, 2026-12-22: "any processes that are not
	// fast should have a progress ring"): the backup, a card being read, and the space being worked out. One that's over in
	// a moment shows none
	const since = {}, slow = (k, on) => { if (!on) { delete since[k]; return false; } if (!since[k]) { since[k] = performance.now(); setTimeout(() => renderStatus(), 620); } return performance.now() - since[k] > 600; };
	const jobs0 = statusJobs;
	statusJobs = function () {
		const l = jobs0();
		if (slow("image", !!state.imageReading)) l.push({ key: "img-read", state: "down", label: "Reading the image", pct: "", frac: 0.25, title: "Reading " + state.imageReading + "." });
		if (!M.picked) return l;
		const page = state.screen !== "main", run = M.backup === "running", nm = M.from && M.from.os ? M.from.os + " card" : "Card", c = nm === "Card" ? "the card" : "the " + nm;
		if (slow("read", !page && !run && (looking.size > 0 || M.reading || !!M.linuxBusy))) l.push({ key: "mig-read", state: "down", label: "Reading " + (M.reading ? readName() + (M.readN ? " ·" : "") : M.linuxBusy ? c : "the card"), pct: M.reading && M.readN ? many(M.readN, "file") : "", frac: 0.25, title: "Reading what's " + (M.reading && M.from && (M.from.folder || M.from.backedUp) ? "in the " + (M.from.os || M.from.backedUp ? "backup." : "folder.") : "on the card.") });
		if (run) l.push({ key: "backup", state: "down", label: "Backup ·", pct: (M.pct || 0) + "%", frac: (M.pct || 0) / 100, title: "Backing up " + c + " to this computer · " + (M.pct || 0) + "%" + dotLeft() });
		else if (!page && bgOn()) l.push({ key: "backup", state: "done", label: "Backup done", pct: "", frac: 1, title: gb(M.from.backedUp.bytes) + " saved in " + M.from.backedUp.path });
		const m = M.slide && !page && !slBusy() ? zMeasDone() : [0, 0];
		if (slow("space", m[0] < m[1])) l.push({ key: "space", state: "down", label: "Calculating space ·", pct: m[0] + " of " + m[1], frac: m[0] / Math.max(1, m[1]), title: "Compressing a sample of each game to work out the space saved." });
		return l;
	};
	// (Restore last session is for Add Files' choices: kept from a migration, its lists came back as games to add, without
	// the saves and the rest. Copied again, a game already on the card is known, and isn't copied twice)
	const sn = sessionNow;
	sessionNow = function () { return M.picked ? null : sn(); };
	const sm = sessionMark;
	sessionMark = function (unfinished) { if (!M.picked) sm(unfinished); };
	const rn2 = renderNow;
	renderNow = function () { rn2(); revDraw(); bkDraw(); };
	// Easy | Advanced, where Add Files has it (the same switch): Advanced opens Add Files' Advanced page, filled in
	const pickNote = () => { const n = need(), f = free(); document.body.classList.toggle("mig-over", f != null && n > f); return (compOn() ? "~ " : "") + gb(n) + " selected" + (f == null ? "." : n > f ? ", " + gb(n - f) + " will not fit." : " of " + gb(f) + " free."); };
	const openPage = (p) => { M.pick = p; M.adv = true; state.basic = false; fillFromOld(); go(p); };
	const openFiles = () => { if (!M.chose) state.games.sort = { key: "zall", dir: -1 }; M.chose = true; openPage("games"); };

	// ---- Files | Compression: the two pages of what's copied, as one (the user, 2026-12-23: "these lists affect each other,
	// so if a user is trying to free up space, they need both"). Above both, outside what scrolls, so it stays where it is
	// from one to the other: the total, what takes the space, and the kinds, each with its size as it's copied
	const duo = { tab: "games", el: null, sort: { key: "total", dir: -1 }, list: null };
	const KINDS = [["games", "Games"], ["art", "Box Art and Videos"], ["av", "Audio and Video"], ["other", "BIOS and Saves"]];
	// a game's box art and videos, [as they are, as they're copied]: its list's, and those named for it
	const artOf = (x) => {
		const g = state.games, m = x.media || { covers: 0, videos: 0 }, l = artLinks().byGame.get(x.id) || [], w = g.media;
		return [(w.covers ? m.covers : 0) + (w.videos ? m.videos : 0) + l.reduce((t, a) => t + whole(a.b), 0), m.covers * coversNow() + m.videos * videosNow() + l.reduce((t, a) => t + est(a.b), 0)];
	};
	const artIs = (x) => state.games.artOff.has(shelfOf(x)) ? [0, 0] : artOf(x);
	window.zSizeOf = (k) => k === "zart" ? (x) => artIs(x)[1] : (x) => sentBytes(x) + artIs(x)[1];
	window.zSizeKey = () => [[...state.games.artOff], coversNow(), videosNow(), artLevel(), shares && shares.wait, M.on.art];
	const about = (now, was) => !was ? "—" : (now < was - .5 ? "~ " : "") + gb(now);
	// Files' rows: the games, their box art and videos, and both together
	window.zSizeCells = (r, l, off) => {
		let cs = r.querySelectorAll(".gt-z");
		if (!cs.length) { r.append(...["", "", ""].map(() => h("span", { class: "gt-z gt-num" }))); cs = r.querySelectorAll(".gt-z"); }
		let a = 0, b = 0, c = 0, d = 0;
		for (const x of l) { const m = artIs(x); a += sentBytes(x); b += x.bytes; c += m[1]; d += m[0]; }
		[[a, b], [c, d], [a + c, b + d]].forEach(([now, was], i) => {
			const t = about(now, was); if (cs[i].textContent !== t) cs[i].textContent = t;
			cs[i].title = now < was - .5 ? gb(was) + " before compression" : "";
		});
		r.classList.toggle("z-off", !!off);
	};
	const artLeft = () => { const g = state.games; return M.on.art === false || !g.artOff.size ? 0 : new Set(picked().map((x) => x.tag).filter((t) => g.artOff.has(t))).size; };
	// what each kind takes as it's copied, and before compression
	function spaceOf() {
		const l = picked(), av = avPicks(), sum = (a, f) => a.reduce((t, x) => t + f(x), 0), o = est(own().bytes);
		const now = { games: sum(l, (x) => x.bytes), art: mediaBytes() + artOwn(est), av: sum(av, (x) => x.after), other: o };
		return { now, was: { games: sum(l, (x) => x.game.bytes), art: mediaBytesFull() + artOwn(whole), av: sum(av, (x) => x.bytes), other: o } };
	}
	const put = (el, t) => { if (el.textContent !== t) el.textContent = t; };
	function duoMake() {
		const tab = (cls, data, v, ...kids) => h("button", { type: "button", role: "tab", class: cls, [data]: v }, ...kids);
		duo.el = h("div", { id: "mig-duo", hidden: true },
			h("div", { class: "duo-top" },
				h("div", { class: "duo-seg", role: "tablist", "aria-label": "Files or compression" }, h("i"), tab("", "data-duo-page", "games", "Files"), tab("", "data-duo-page", "compress", "Compression")),
				h("span", { class: "duo-sum", role: "status" }, h("b"), h("span"))),
			h("div", { class: "duo-bar", "aria-hidden": "true" }, h("span", { class: "duo-fill" }, ...KINDS.map(([k]) => h("i", { class: "k-" + k }))), h("span", { class: "duo-free" }, h("small"))),
			h("div", { class: "duo-kinds", role: "tablist", "aria-label": "What's copied" }, ...KINDS.map(([k, n]) => tab("", "data-duo-kind", k, h("span", {}, h("i", { class: "k-" + k }), n), h("small")))));
		document.querySelector(".body").before(duo.el);
		duo.el.addEventListener("click", (e) => {
			const p = e.target.closest("[data-duo-page]"), k = e.target.closest("[data-duo-kind]");
			if (p && p.dataset.duoPage !== state.step) { sfx("tap"); popClose(); if (p.dataset.duoPage === "games") openFiles(); else openPage("compress"); }
			else if (k && k.dataset.duoKind !== duo.tab) { sfx("tap"); popClose(); duo.tab = k.dataset.duoKind; render(); }
		});
		// (left and right through the tabs of a list, as every tab list)
		duo.el.addEventListener("keydown", (e) => {
			if (!["ArrowLeft", "ArrowRight"].includes(e.key) || e.target.getAttribute("role") !== "tab") return;
			const l = [...e.target.parentNode.querySelectorAll("[role=tab]")].filter((x) => !x.hidden), n = l[(l.indexOf(e.target) + (e.key === "ArrowRight" ? 1 : -1) + l.length) % l.length];
			e.preventDefault(); n.focus(); n.click();
		});
	}
	function duoDraw(on) {
		if (!on && !duo.el) return;
		if (!duo.el) duoMake();
		if (duo.el.hidden === on && !matchMedia("(prefers-reduced-motion: reduce)").matches) {
			// (in with its page, and out over the next one: never there or gone at once)
			if (on) duo.el.animate([{ opacity: 0, transform: "translateY(-8px)" }, { opacity: 1, transform: "none" }], { duration: 320, easing: "ease-out" });
			else {
				const r = duo.el.getBoundingClientRect(), g = duo.el.cloneNode(true);
				g.classList.add("duo-ghost"); g.inert = true; g.style.top = r.top + "px"; g.style.left = r.left + "px"; g.style.width = r.width + "px";
				document.body.append(g);
				g.animate([{ opacity: 1 }, { opacity: 0, transform: "translateY(-8px)" }], { duration: 180, easing: "ease-in", fill: "forwards" }).finished.then(() => g.remove());
			}
		}
		duo.el.hidden = !on;
		document.body.classList.toggle("mig-duo", on);
		const files = state.step === "games", mine = on && files && ["art", "other"].includes(duo.tab);
		document.body.classList.toggle("mig-mine", mine);
		document.body.classList.toggle("mig-none", on && !files && duo.tab === "other");
		// (Add Files after a migration has no such columns)
		if (!on) { if (/^z/.test(state.games.sort.key) && state.step === "games") state.games.sort = { key: "name", dir: 1 }; return; }
		document.body.classList.toggle("mig-flat", !state.games.group);
		const { now, was } = spaceOf(), over1 = overThere(picked()), t = Object.values(now).reduce((a, b) => a + b, 0) - over1, f = free(), el = duo.el, over = f != null && t > f;
		el.querySelector(".duo-seg").classList.toggle("two", !files);
		for (const b of el.querySelectorAll("[data-duo-page]")) { const y = b.dataset.duoPage === state.step; b.setAttribute("aria-selected", String(y)); b.tabIndex = y ? 0 : -1; }
		const wait = slBusy() || compOn() && !slReady();
		put(el.querySelector(".duo-sum b"), wait ? slWait() : (compOn() ? "~ " : "") + gb(t) + " selected");
		const s = el.querySelector(".duo-sum span"); put(s, wait || f == null || over ? "" : gb(f - t) + " left"); s.className = over ? "over" : "";
		const full = Math.max(t, f || 0, 1) * 1.02;
		for (const [k] of KINDS) { const i = el.querySelector(".duo-fill .k-" + k); i.style.width = (now[k] - (k === "games" ? over1 : 0)) / full * 100 + "%"; }
		const fr = el.querySelector(".duo-free"); fr.hidden = f == null; if (f != null) { fr.style.left = f / full * 100 + "%"; put(fr.firstChild, gb(f) + " free"); fr.classList.toggle("low", f / full < .25); }
		for (const b of el.querySelectorAll("[data-duo-kind]")) {
			const k = b.dataset.duoKind, y = duo.tab === k, less = was[k] - now[k];
			b.hidden = k === "av" && !avItemsAny();
			b.setAttribute("aria-selected", String(y)); b.tabIndex = y ? 0 : -1;
			put(b.querySelector("small"), about(now[k], was[k]) + (!files && less > 5e5 ? " · ↓ " + gb(less) : ""));
		}
		if (duo.tab === "av" && !avItemsAny()) duo.tab = "games";
		// each page's own tabs, turned from here
		const at = files ? { games: "#src-files", av: "#src-av" }[duo.tab] : { games: '[data-cz="games"]', av: '[data-cz="av"]', art: '[data-cz="art"]' }[duo.tab];
		const b = at && document.querySelector(at);
		if (b && !b.classList.contains("mk-tabon") && duo.turn !== at) { duo.turn = at; queueMicrotask(() => { duo.turn = null; if (state.step === (files ? "games" : "compress")) b.click(); }); }
		if (mine) mineDraw();
		if (!files && duo.tab === "other" && !document.getElementById("duo-none")) document.querySelector('.step[data-step="compress"]').append(h("p", { id: "duo-none", text: "BIOS files and saves are copied as they are." }));
	}
	const avItemsAny = () => AV_ON.some((k) => avItems(k).length);
	// Files' Box Art and BIOS lists: a row a system, or a kind
	const tagsOf = () => { const by = new Map(); for (const x of picked()) { const t = x.tag; if (!by.has(t)) by.set(t, [0, 0, 0, 0]); const s = by.get(t), m = x.game.media, w = state.games.media;
			if (m) { s[0] += m.covers * coversShare(w.coverShrink ? w.coverLevel : "original"); s[1] += m.covers; s[2] += m.videos * (w.videoShrink && state.games.encoder !== null ? videosShare(w.videoLevel) : 1); s[3] += m.videos; } }
		for (const a of artLinks().all) if (by.has(a.shelf) && (!a.with.length || a.with.some((id) => state.games.on.has(id)))) { const s = by.get(a.shelf), v = { ...a.b, as: 0 }; s[0] += est(v); s[1] += whole(v); s[2] += a.b.as; s[3] += a.b.as; }
		return by; };
	function mineRows() {
		if (duo.tab === "art") {
			const g = state.games, on = M.on.art !== false;
			return [...tagsOf()].filter(([, s]) => s[1] + s[3] > 0).map(([t, s]) => ({ id: t, name: SHELF_NAME[t] || t, sys: SYS_COLOR.get(t), on: on && !g.artOff.has(t), a: s[0], a0: s[1], b: s[2], b0: s[3], total: s[0] + s[2], total0: s[1] + s[3] }));
		}
		// (a gamelist.xml goes as its games' entries, by Add Files: no size of its own)
		const c = counts(), size = (k) => k === "fav" && M.adv ? 0 : c[k].b;
		return kinds().filter(([k]) => !["games", "art", "music", "menu", "books", "videos"].includes(k)).map(([k, n, , txt]) => ({ id: k, name: n, on: M.on[k] !== false, say: txt.split(" · ")[0], total: size(k), total0: size(k) }));
	}
	// the BIOS row's files: what the games selected need, missing first, then every other
	const biosTo = (it) => it.to.replace(/^Bios\//i, "").toLowerCase();
	function biosFiles() {
		const items = M.plan.items.filter((it) => it.kind === "bios"), all = new Map(items.map((it) => [biosTo(it), it])), used = new Set(), out = [], on = M.on.bios !== false;
		for (const [b, n] of biosNeeded()) {
			const l = b.names.map((x) => all.get(x.toLowerCase())).filter(Boolean), it = l.find((x) => !b.sizes.length || b.sizes.includes(x.bytes)), mine = biosMine(b.key), card = biosOnCard(b.key);
			const say = [SHELF_NAME[b.tag] || b.tag, n ? many(n, "game") + (n === 1 ? " needs it" : " need it") : b.optional ? "optional" : ""].filter(Boolean).join(" · "), bad = card && !card.good ? "Replaces the card's copy, which is the wrong size" : "";
			if (mine && mine.good) out.push({ id: "bm:" + b.key, name: mine.name.split("/").pop(), say, on: !state.games.biosSkip.has(b.key), total: mine.bytes, note: bad || "Added" });
			else if (it) { used.add(it); const y = on && !M.biosOff.has(it.to); out.push({ id: "bf:" + it.to, name: it.to.split("/").pop(), say, on: y, total: it.bytes, note: y ? bad : "" }); }
			else if (card && card.good) { if (n) out.push({ id: "bc:" + b.key, name: card.name.split("/").pop(), say, on: null, note: "Already on the card", total: 0, amount: "" }); }
			else if (n && !b.optional) out.push({ id: "bx:" + b.key, name: b.names[0].split("/").pop(), say, on: null, miss: true, total: 0, amount: l.length || card || mine ? "Wrong size" : "Missing" });
		}
		out.sort((a, b) => !!b.miss - !!a.miss);
		const rest = items.filter((it) => !used.has(it));
		if (rest.length) out.push({ id: "br", name: many(rest.length, "other file"), say: "No game selected needs " + (rest.length === 1 ? "it" : "them"), on: on && rest.some((it) => !M.biosOff.has(it.to)), total: rest.reduce((t, it) => t + it.bytes, 0), rest });
		return out.map((r) => ({ ...r, file: true, total0: r.total }));
	}
	function biosTurn(id, on) {
		const g = state.games, items = M.plan.items.filter((it) => it.kind === "bios");
		if (id.startsWith("bm:")) return biosSelect(id.slice(3), on);
		const r = biosFiles().find((x) => x.id === id), to = id === "br" ? r.rest.map((it) => it.to) : [id.slice(3)];
		// (BIOS off as a whole: on again for these alone)
		if (M.on.bios === false) { if (!on) return render(); for (const it of items) M.biosOff.add(it.to); turn("bios"); }
		for (const x of to) if (on) M.biosOff.delete(x); else M.biosOff.add(x);
		if (items.length && items.every((it) => M.biosOff.has(it.to))) { M.biosOff.clear(); turn("bios"); }
		render();
	}
	function mineDraw() {
		const sec = document.querySelector('.step[data-step="games"]'), art = duo.tab === "art", rows = mineRows();
		if (!duo.list) {
			duo.list = h("div", { class: "gt", id: "mig-list" }, h("div", { class: "gt-row gt-head", role: "row" }), h("div", { class: "gt-body" }));
			sec.append(duo.list);
			duo.list.addEventListener("click", (e) => {
				if (e.target.closest("[data-bios-add]")) { sfx("tap"); duo.bios = true; return window.zAddBios(); }
				const r = e.target.closest('[data-duo-row="bios"]'); if (r && !e.target.closest("input")) { sfx("tap"); duo.bios = duo.bios === false; return render(); }
				const s = e.target.closest("[data-duo-sort]"); if (!s) return; const k = s.dataset.duoSort; duo.sort = duo.sort.key === k ? { key: k, dir: -duo.sort.dir } : { key: k, dir: k === "name" ? 1 : -1 }; render(); });
			duo.list.addEventListener("change", (e) => { const i = e.target; mineTurn(i.dataset.duoOn != null ? [i.dataset.duoOn] : mineRows().map((r) => r.id), i.checked); });
		}
		const [head, body] = duo.list.children, cols = art ? [["name", "Name"], ["a", "Pictures"], ["b", "Videos"], ["total", "Total"]] : [["name", "Name"], ["total", "Size"]];
		if (head.dataset.of !== duo.tab) {
			head.dataset.of = duo.tab;
			head.replaceChildren(h("label", { class: "gt-tick" }, h("input", { type: "checkbox", "aria-label": "Select everything shown" })), ...cols.map(([k, n], i) => h("button", { type: "button", class: "gt-sort" + (i ? " gt-num" : ""), "data-duo-sort": k, title: "Sort by " + n.toLowerCase(), text: n })));
			duo.list.classList.toggle("two", !art);
			if (!art && !["name", "total"].includes(duo.sort.key)) duo.sort = { key: "total", dir: -1 };
		}
		for (const b of head.querySelectorAll("[data-duo-sort]")) { const y = b.dataset.duoSort === duo.sort.key; b.classList.toggle("on", y); b.setAttribute("aria-sort", y ? duo.sort.dir > 0 ? "ascending" : "descending" : "none"); }
		const all = head.querySelector("input"), n = rows.filter((r) => r.on).length; all.checked = n > 0 && n === rows.length; all.indeterminate = n > 0 && n < rows.length;
		const { key, dir } = duo.sort;
		rows.sort((x, y) => dir * (key === "name" ? x.name.localeCompare(y.name) : x[key] - y[key]) || x.name.localeCompare(y.name));
		const at = art ? -1 : rows.findIndex((r) => r.id === "bios");
		if (at >= 0) { const l = biosFiles(), n = l.filter((r) => r.miss).length; Object.assign(rows[at], { files: l.length, miss: n }); if (duo.bios !== false) rows.splice(at + 1, 0, ...l); }
		const sig = duo.tab + rows.map((r) => r.id).join("\n"), was = new Map([...body.children].map((e) => [e.dataset.duoRow, e.offsetTop])), said = body.dataset.sig;
		if (body.dataset.sig !== sig) {
			body.dataset.sig = sig;
			body.replaceChildren(...(rows.length ? rows.map((r) => { const b = r.id === "bios", e = h(b || r.on === null ? "div" : "label", { class: "gt-row " + (r.file ? "bf-row" + (r.miss ? " miss" : "") : "gt-group"), "data-duo-row": r.id }, h("span", { class: "gt-tick" }, r.on === null ? "" : h("input", { type: "checkbox", "data-duo-on": r.id, "aria-label": "Copy " + r.name })),
				h("span", { class: "gt-name" }, b ? h("button", { type: "button", class: "gt-chev", "data-bios-open": "", "aria-label": "BIOS files", text: "›" }) : "", h("span", { class: "gt-title", text: (r.miss ? "⚠ " : "") + r.name }), h("span", { class: "gt-count" }), r.file ? h("span", { class: "bf-note" }) : "", b ? h("span", { class: "bf-lost" }) : "", b ? h("button", { type: "button", class: "src-btn bf-add", "data-bios-add": "", text: "Add BIOS Files…" }) : ""), ...cols.slice(1).map(() => h("span", { class: "gt-num" }))); e.style.setProperty("--sys", r.sys || "var(--text-dim)"); return e; })
				: [h("p", { class: "gt-empty", text: art ? "No box art for the games selected." : "No BIOS files or saves here." })]));
			// (the same list opened, closed or added to: rows glide to their places, new ones fade in)
			if (said && said.startsWith(duo.tab) && was.size && !still1()) for (const e of body.children) { const y = was.get(e.dataset.duoRow); if (y == null) e.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260 }); else if (y !== e.offsetTop) e.animate([{ transform: "translateY(" + (y - e.offsetTop) + "px)" }, { transform: "none" }], { duration: 380, easing: SPRING }); }
		}
		rows.forEach((r, i) => {
			const e = body.children[i], c = e.querySelectorAll(".gt-num");
			const box = e.querySelector("input"); if (box) box.checked = r.on; e.classList.toggle("z-off", r.on === false);
			if (r.file) { put(e.querySelector(".bf-note"), r.note || ""); if (r.amount != null) return put(e.querySelector(".gt-count"), r.say), put(c[0], r.amount); }
			if (r.id === "bios") { e.classList.toggle("open", duo.bios !== false); const x = e.querySelector("[data-bios-open]"); x.hidden = !r.files; x.setAttribute("aria-expanded", String(duo.bios !== false)); put(e.querySelector(".bf-lost"), r.miss ? "⚠ " + r.miss + " missing" : ""); }
			put(e.querySelector(".gt-count"), r.say || "");
			cols.slice(1).forEach(([k], j) => put(c[j], about(r[k], r[k + "0"])));
		});
	}
	function mineTurn(ids, on) {
		const g = state.games;
		if (duo.tab === "other" && ids.length === 1 && /^b[mfr]:|^br$/.test(ids[0])) return biosTurn(ids[0], on);
		if (duo.tab === "other") { for (const k of ids) if ((M.on[k] !== false) !== on) turn(k); return render(); }
		const all = mineRows().map((r) => r.id);
		// (box art off as a whole, on Migration Settings: on again for these alone)
		if (M.on.art === false) { if (!on) return render(); for (const t of all) g.artOff.add(t); turn("art"); }
		for (const t of ids) if (on) g.artOff.delete(t); else g.artOff.add(t);
		// (none left: off as a whole, and all of them when it's turned on again)
		if (all.every((t) => g.artOff.has(t))) { g.artOff.clear(); turn("art"); }
		render();
	}

	const AV_ON = ["music", "menu", "books", "videos"], held = {};
	let looked = null, avSeen = {};
	const avAll = (k) => avItems(k).flatMap((it) => it.tracks.map((t) => avTrackKey(k, it, t)));
	function follow() {
		if (!M.picked || !M.adv) { looked = null; avSeen = {}; for (const k in held) delete held[k]; return; }
		const g = state.games;
		if (g.scan && g.scan !== looked) { looked = g.scan; if (M.on.games === false) g.on.clear(); else if (g.thereDo === "overwrite") thereSet(true); }
		else if (g.scan && !g.scanning && addable().length) M.on.games = picked().length > 0;
		for (const k of AV_ON) {
			const all = avAll(k), sig = all.join("\\n");
			if (!all.length) continue;
			if (avSeen[k] !== sig) { avSeen[k] = sig; if (M.on[k] === false) for (const x of all) state.av.off.add(x); }
			else M.on[k] = avPicks().some((x) => x.kind === k);
		}
	}
	function turn(k) {
		const on = M.on[k] === false, g = state.games;
		M.on[k] = on;
		if (!M.adv) return;
		if (k === "art" || k === "fav") mediaTurn(k, on);
		else if (k === "games" && g.scan) {
			if (!on) { held.games = new Set(g.on); g.on.clear(); }
			else for (const x of addable()) if (held.games ? held.games.has(x.id) : x.card === "new") g.on.add(x.id);
		} else if (AV_ON.includes(k)) {
			if (!on) { held[k] = new Set(avAll(k).filter((x) => state.av.off.has(x))); for (const x of avAll(k)) state.av.off.add(x); }
			else for (const x of avAll(k)) if (!held[k] || !held[k].has(x)) state.av.off.delete(x);
		}
	}
	// The lists' files moved from the card to its backup: each place in `roots` [from, to] and all under it. The files are the
	// same, so what was chosen is kept by where each is; the games are read again there after, as they are sent by the
	// numbers of the last look (main.rs)
	let movedLook = false;
	function moveFiles(roots) {
		const g = state.games, a = state.av;
		const mv = (p) => { for (const [f, t] of roots) if (p === f || p.startsWith(f + "/") || p.startsWith(f + "\\")) return t + p.slice(f.length); return p; };
		// (a file's key: its part, its folder, its name)
		const key = (k) => { const l = k.split("\n"); if (l.length > 1) l[1] = mv(l[1]); return l.join("\n"); };
		const set = (s) => { const l = [...s]; s.clear(); for (const x of l) s.add(key(x)); };
		const had = g.paths, paths = had.map(mv);
		g.hand = new Map([...g.hand].map(([p, on]) => [mv(p), on]));
		for (const k of AV_KINDS) {
			const was = a.paths[k].join("\n");
			a.paths[k] = a.paths[k].map(mv);
			for (const it of a.items[k]) { it.source = mv(it.source); for (const t of it.tracks) t.path = mv(t.path); }
			// (a look still going is of the card: again, of the backup)
			if (a.looking[k] && was !== a.paths[k].join("\n")) avScan(k);
		}
		for (const s of [a.gone, a.off, a.open, a.shut]) set(s);
		for (const k of AV_ON) if (held[k]) set(held[k]);
		for (const k in avSeen) avSeen[k] = avAll(k).join("\\n");
		filled = { games: filled.games.map(mv), av: filled.av.map(([k, d]) => [k, mv(d)]) };
		if (paths.join("\n") === had.join("\n")) return;
		g.paths = paths;
		for (const [k, v] of [...MEASURED]) { const n = measureMoved(k, mv); if (n !== k) { MEASURED.delete(k); MEASURED.set(n, v); } }
		for (const k of [...measureNext.failed]) { const n = measureMoved(k, mv); if (n !== k) { measureNext.failed.delete(k); measureNext.failed.add(n); } }
		if (g.scan) {
			for (const x of g.scan.games) x.path = mv(x.path);
			const was = g.scan;
			g.scan = { ...was, folders: was.folders && was.folders.map(mv) };
			if (looked === was) looked = g.scan;
			movedLook = true;
		}
		scanGames();
	}
	const measureMoved = (k, mv) => { const i = k.lastIndexOf("\n"); return mv(k.slice(0, i)) + k.slice(i); };
	// The backup's games in the list: each as it was chosen up to now, by where it is, whatever its number
	const as0 = applyScan;
	applyScan = function (scan) {
		const g = state.games;
		if (!movedLook || !g.scan) { movedLook = false; return as0(scan); }
		movedLook = false;
		const at = new Map(g.scan.games.map((x) => [x.id, x.path])), by = (o) => Object.fromEntries(Object.entries(o).filter(([id]) => at.has(+id)).map(([id, v]) => [at.get(+id), v]));
		const paths = (s) => new Set([...s].map((id) => at.get(id)));
		const sel = paths(g.sel), discs = paths(g.discsOpen), open = new Set(g.open), off = held.games && paths(held.games);
		g.restore = { ticked: paths(g.on), shelf: by(g.shelf), own: by(g.own), carry: false };
		as0(scan);
		g.open = open;
		for (const x of scan.games) { if (sel.has(x.path)) g.sel.add(x.id); if (discs.has(x.path)) g.discsOpen.add(x.id); }
		if (off) held.games = new Set(scan.games.filter((x) => off.has(x.path)).map((x) => x.id));
		if (M.on.games === false) looked = scan;
	};
	function drawMode() {
		if (state.step !== "imp-sum") return;
		$("add-mode").classList.add("off");
		$("add-mode").hidden = true;
		for (const b of $("add-mode").querySelectorAll("button")) b.setAttribute("aria-pressed", String(b.dataset.mode === "basic"));
	}

	// ---- clicks --------------------------------------------------------------
	async function pickFolder() {
		const path = await invoke("import_pick_folder").catch((e) => { M.error = sentence(String(e)); return null; });
		if (!path) return render();
		const s = { key: "folder:" + path, folder: true, path, src: { kind: "folder", path }, card: null, os: null, det: null };
		s.det = await invoke("import_detect_in", { source: s.src, labels: [] }).catch(() => null);
		const top = s.det && s.det.candidates[0];
		s.os = top ? tileOs(top.name) : null;
		M.one = null; M.auto = false; other();
		await readSource(s);
		if (state.step === "games") fillFromOld();
	}
	document.addEventListener("click", (e) => {
		const t = e.target;
		if (!t.closest) return;
		if (t.closest("#next") && M.picked && M.pick && state.step === M.pick) { e.stopPropagation(); sfx("next"); popClose(); go("imp-sum"); M.pick = false; return render(); }
		const pk = t.closest("[data-one-pick]");
		if (pk) { e.stopPropagation(); sfx("next"); openFiles(); duo.tab = "games"; return; }
		if (t.closest("[data-one-comp]")) { e.stopPropagation(); return slTurn(); }
		const rb = t.closest("[data-one-row]");
		if (rb) {
			const k = rb.dataset.oneRow;
			e.stopPropagation(); sfx("next");
			duo.tab = ROW_LIST[k] || "games";
			if (k === "compress") return openPage("compress");
			// (Audio and Video's four are one list: the one asked for open, the others closed)
			if (duo.tab === "av") for (const x of AV_ON) if (x === k) state.av.shut.delete(x); else state.av.shut.add(x);
			return openFiles();
		}
		if (t.closest("#next") && state.step === "action" && M.picked && M.later) { e.stopPropagation(); sfx("next"); return go("imp-new"); }
		if (t.closest("#next") && IMP.includes(state.step)) {
			e.stopPropagation();
			if (state.step === "imp-backup" && M.backup !== "done") {
				if (M.backup !== "ask") return;
				sfx("next");
				const s = backupOld();
				M.from = s;
				return backUp(s);
			}
			if (state.step === "imp-review") {
				sfx("next");
				// New Install: the app's Add games now, the write started (installFirst), then Save to Card at once
				// (copyFiles): the working page waits for the write, and these files go on after it
				M.revGo = true;
				const b = begin();
				if (M.install && state.install) copyFiles();
				revDraw();
				return b.finally(() => { M.revGo = false; render(); });
			}
			const f = flow(selected());
			sfx("next");
			// an ext4 card picked: read now (on a Mac, the password)
			if (state.step === "imp-src" && M.from && !M.plan && !M.reading) readSource(M.from);
			return go(f[f.indexOf(state.step) + 1]);
		}
		if (t.closest("#back") && IMP.includes(state.step)) {
			e.stopPropagation();
			sfx("back");
			if (state.step === "imp-backup") { if (M.backup !== "done") Object.assign(M, { one: null, from: null, plan: null }); return go("imp-sum"); }
			const f = flow(selected());
			return go(f[f.indexOf(state.step) - 1]);
		}
		const ni = t.closest("[data-imp-inst]");
		if (ni) { M.fresh = ni.dataset.impInst === "true"; state.action = M.install ? "fresh" : "games"; sfx("tap"); return render(); }
		const c = t.closest("[data-imp]");
		if (c && (c.getAttribute("aria-disabled") === "true" || !c.dataset.imp)) return;
		if (c) {
			sfx("tap");
			if (c.dataset.imp === "folder") return pickFolder();
			const s = sources().find((x) => x.key === c.dataset.imp);
			if (!s) return;
			M.one = null; M.auto = false;
			if (M.from !== s) other();
			else if (M.plan || M.reading) return render();
			// a card this computer reads: read now; an ext4 one when Next is clicked (it may ask for the password)
			if (s.ext4 && !s.src) { M.from = s; M.plan = null; render(); }
			else readSource(s).then(() => { if (state.step === "games") fillFromOld(true); });
			return;
		}
		const o = t.closest("[data-imp-one]");
		if (o) { other(); Object.assign(M, { one: "no", from: null, plan: null, error: null, auto: false, backup: "ask" }); sfx("next"); return go("imp-backup"); }
		const on = t.closest("[data-imp-on]");
		if (on) { turn(on.dataset.impOn); return render(); }
		const sy = t.closest("[data-imp-sys]");
		if (sy) { e.preventDefault(); M.sys[sy.dataset.impSys] = M.sys[sy.dataset.impSys] === false; return render(); }
		if (t.closest("[data-imp-open]")) { M.open = !M.open; return render(); }
		if (t.closest("[data-imp-linux]") && !M.linuxBusy) { sfx("tap"); readLinux(); return; }
		if (t.closest('#add-mode [data-mode="adv"]') && state.step === "imp-sum") { e.stopPropagation(); fillFromOld(); M.adv = true; M.openMig = true; state.basic = false; go("games"); return; }
		if (t.closest('#add-mode [data-mode="basic"]') && state.step === "games" && M.picked && M.adv) { e.stopPropagation(); popClose(); M.adv = false; unfill(); go("imp-sum"); return; }
	}, true);

	// ---- Advanced: Add Files' lists filled from the old card, once a source
	// (what it added, and only that, taken off again when Easy is chosen or the source changes: Easy sends them
	// itself, so left there they went twice, once as added files and once in the migration's own)
	let filledFrom = null, filled = { games: [], av: [] };
	function unfill() {
		state.games.artOff.clear();
		for (const p of filled.games) removeGamePath(p);
		for (const [k, d] of filled.av) avRemoveSource(k, d);
		filled = { games: [], av: [] };
		filledFrom = null;
	}
	function fillFromOld(again) {
		if (!M.plan || !M.from || !M.from.src) return;
		if (filledFrom === M.from.key && !again) return;
		unfill();
		filledFrom = M.from.key;
		// a partition the installer reads itself (an old card's Linux one, an exFAT one this computer didn't
		// mount): its games looked through where the installer reads them into (main.rs, import_card_games),
		// named for the card
		if (M.from.src.kind !== "folder") {
			const from = M.from;
			const named = (srcName(from) || "Old") + " card";
			invoke("import_card_games", { source: from.src, games: from.games || "" }).then((at) => {
				if (filledFrom !== from.key) return;
				PATH_NAMES.set(at, named);
				if (!state.games.paths.includes(at)) { filled.games.push(at); from.homes = [...(from.homes || []), [at, String(from.games || "")]]; addGamePaths([at]); }
			}).catch((e) => { M.error = sentence(String(e && e.message || e)); render(); });
			// its music, menu music and videos the same way: each folder they're in, the outermost
			const cardDirs = (kind) => [...new Set(M.plan.items.filter((it) => it.kind === kind).map((it) => it.from.split("/").slice(0, -1).join("/")))];
			const outer = (list) => list.filter((d) => !list.some((o) => o !== d && d.startsWith(o + "/")));
			for (const [k, kind] of [["music", "music"], ["menu", "menumusic"], ["books", "audiobook"], ["videos", "video"]]) {
				for (const d of outer(cardDirs(kind))) {
					invoke("import_card_av", { source: from.src, dir: d }).then((at) => {
						if (filledFrom !== from.key) return;
						PATH_NAMES.set(at, named);
						if (state.av.paths[k].includes(at)) return;
						filled.av.push([k, at]); from.homes = [...(from.homes || []), [at, d]];
						avAdd(k, [at]);
					}).catch((e) => { M.error = sentence(String(e && e.message || e)); render(); });
				}
			}
			return;
		}
		const root = M.from.src.path.replace(/\/+$/, "");
		const games = M.from.games ? String(M.from.games) : root;
		const gp = games.startsWith("/") || /^[A-Z]:/i.test(games) ? games : root + "/" + games;
		if (!state.games.paths.includes(gp)) { filled.games.push(gp); addGamePaths([gp]); }
		const dirs = (kind) => [...new Set(M.plan.items.filter((it) => it.kind === kind).map((it) => root + "/" + it.from.split("/").slice(0, -1).join("/")))];
		const top = (list) => list.filter((d) => !list.some((o) => o !== d && d.startsWith(o + "/")));
		for (const [k, kind] of [["music", "music"], ["menu", "menumusic"], ["books", "audiobook"], ["videos", "video"]]) {
			const d = top(dirs(kind)).filter((x) => !state.av.paths[k].includes(x));
			for (const x of d) filled.av.push([k, x]);
			if (d.length) avAdd(k, d);
		}
	}

	// ---- the Migration tab: only in a migration's Advanced page, always the last tab (the user, 2026-12-21); Advanced
	// opens on it and it stays in the accent color
	const migBtn = h("button", { class: "src-btn src-mig", type: "button", id: "src-mig", role: "tab", "aria-selected": "false", hidden: true,
		"data-tip": "Saves, favorites and settings from the card you're migrating from" },
		h("span", { class: "tab-i imp-mig-i", "aria-hidden": "true" }, icon("card")), "Migration ", h("span", { class: "scope", id: "mig-sum" }));
	$("src-media").after(migBtn);
	const migPanel = h("div", { class: "imp-mig-panel", id: "mig-panel", role: "tabpanel", "aria-label": "Migration", hidden: true });
	$("src-row").after(migPanel);
	let migTab = false, pick = false;
	const gamesStep = document.querySelector('.step[data-step="games"]');
	window.addEventListener("click", (e) => {
		if (!migTab || !e.target.closest) return;
		if (e.target.closest("#src-files, #src-av, #src-bios, #src-media")) { migTab = false; drawMig(); }
	}, true);
	migBtn.addEventListener("click", () => { popClose(); migTab = true; drawMig(); });
	const MIG_KEYS = ["saves", "states", "library", "settings", "wifi", "accounts", "fav", "coll", "art", "bios"];
	// Add Files' two views during a migration, named for what each lists (the user, 2026-12-21): the old card, its
	// backup or a folder | the new card. Two cards of one name told apart by their sizes (by neither, if those match
	// too). The new card's side not there on a New Install: it's erased before anything is copied. Outside a
	// migration, null: This computer | Manage SD card
	window.zMigViews = () => {
		if (!(M.picked && M.adv) || !M.from) return null;
		const c = M.from, card = selected();
		const oldWord = c.backedUp ? "Backup" : c.folder ? "Folder" : "From";
		const oldName = c.folder && !c.backedUp ? (c.path || "").replace(/\/+$/, "").split("/").pop() : srcName(c);
		const newName = card ? card.name || "SD card" : "";
		const oldGB = c.card ? Math.round(c.card.size_bytes / 1e9) : c.backedUp ? Math.round(c.backedUp.bytes / 1e9) : null;
		const newGB = card ? Math.round(card.size_bytes / 1e9) : null;
		const same = !!newName && oldName.toLowerCase() === newName.toLowerCase();
		const bySize = same && oldGB != null && newGB != null && oldGB !== newGB;
		const add = same ? oldWord + (bySize ? " · " + oldGB + " GB" : "") : oldWord + ": " + oldName;
		const onCard = M.install ? null : same ? "To" + (bySize ? " · " + newGB + " GB" : "") : "To: " + newName;
		const tipAdd = oldWord + ": " + oldName + (c.backedUp ? " · " + c.backedUp.path : c.folder ? " · " + c.path : c.card ? " · " + (c.card.reader || "") + " · " + srcSize(c) : "");
		const tipCard = card ? "To: " + newName + " · " + (card.reader || "") + " · " + Math.round(card.size_bytes / 1e9) + " GB" : "";
		return { add, card: onCard, tipAdd, tipCard };
	};
	function drawMig() {
		// (only during a migration, its Advanced page: the user, 2026-12-21, reversing "always there in Advanced". Outside
		// one it was a second way into the same job that worked differently, and a migration left for Add games and files
		// opened on it, still selected)
		const flowing = M.picked && M.adv, on = false;
		if (!on) migTab = false;
		migBtn.hidden = !on;
		migBtn.classList.toggle("mig-flow", flowing);
		if (on && M.openMig) { M.openMig = false; migTab = true; }
		if (on && migTab && !howSeen && flowing) setTimeout(howOpen, 350);
		const sel = on && migTab;
		migBtn.setAttribute("aria-selected", String(sel));
		migBtn.classList.toggle("mk-tabon", sel);
		gamesStep.classList.toggle("mig-on", sel);
		migPanel.hidden = !sel;
		if (!on) return;
		const rows = kinds().filter(([k]) => MIG_KEYS.includes(k));
		const none = !M.from && !flowing;
		$("mig-sum").textContent = none || !M.plan ? "" : rows.filter(([k]) => M.on[k] !== false).length + " of " + rows.length;
		const key = JSON.stringify([M.on, M.sys, M.from && M.from.key, M.from && M.from.src, M.from && M.from.split, M.linuxBusy, M.plan && M.plan.items.length, M.reading, M.error, M.backup, M.pct, pick, none,
			sources().map((s) => s.key + s.os), free(),
			// (the room line counts the games selected in the other tabs: need)
			M.adv ? need() : 0]);
		if (migPanel.dataset.key === key) return;
		migPanel.dataset.key = key;
		if (none || !M.from) {
			migPanel.replaceChildren(
				h("p", { class: "imp-mig-empty", text: "Copy games, saves and settings from another system's SD card. Insert it, or choose a backup folder." }),
				h("div", { class: "tiles imp-tiles", role: "radiogroup", "aria-label": "Migrate from" }, ...srcTiles()));
			return;
		}
		const c = M.from, z = c.os === "ZyperOS";
		const bak = !!c.backedUp, gone = !!c.card && !state.cards.some((x) => x.id === c.card.id) && !bak;
		const slot = h("span", { class: "imp-slot" + (gone ? " empty" : ""), "aria-hidden": "true" },
			bak || c.folder ? h("span", { class: "imp-slot-pc" }, icon("computer")) : gone ? null : h("span", { class: "sd" + (z ? " zy" : " imp-label") }));
		if (!z && !bak && !gone && !c.folder) slot.firstChild.style.setProperty("--hue", hueOf(c.os));
		const name = srcName(c) + (bak || c.folder ? " backup" : "");
		const sub = bak ? c.backedUp.path + " · " + gb(c.backedUp.bytes) : c.folder ? c.path : gone ? "Not inserted" : srcLine(c) + " · " + srcSize(c);
		const lnk = (t, f) => { const b = h("button", { type: "button", class: "link", text: t }); b.addEventListener("click", (e) => { e.stopPropagation(); f(b); }); return b; };
		const others = sources().filter((x) => x !== c && !(state.cardId === x.card.id));
		const popEl = pick ? h("div", { class: "imp-pick-pop", role: "menu" },
			...others.map((x) => { const b = h("button", { type: "button", role: "menuitem" }, h("b", { text: srcName(x) }), h("small", { text: srcLine(x) + " · " + srcSize(x) }));
				b.addEventListener("click", (e) => { e.stopPropagation(); pick = false; readSource(x).then(() => fillFromOld(true)); });
				return b; }),
			(() => { const b = h("button", { type: "button", role: "menuitem" }, h("b", { text: "Choose a folder…" }), h("small", { text: "A card's backup on this computer" })); b.addEventListener("click", (e) => { e.stopPropagation(); pick = false; pickFolder(); }); return b; })(),
			others.length ? null : h("p", { class: "imp-pick-none", text: "Insert another card to see it here." })) : null;
		const busy = M.reading || M.backup === "running";
		const bar = h("span", { class: "imp-room-bar" }, (() => { const i = h("i"); i.style.width = M.pct + "%"; return i; })());
		const show = M.reading ? "read" : M.backup === "running" ? "run" : bak ? "done" : gone || c.folder ? "none" : "link";
		const bkLink = lnk("Back Up This Card…", () => backUp(c));
		const slotOf = (k, el) => { el.classList.add("imp-bk-st"); el.dataset.st = k; if (k !== show) { el.setAttribute("aria-hidden", "true"); if (el.tagName === "BUTTON") el.tabIndex = -1; } return el; };
		const bkSlot = h("span", { class: "imp-bk-slot", "data-show": show },
			slotOf("link", bkLink),
			slotOf("run", h("span", { class: "imp-bk-run" }, bar, h("span", { class: "imp-bk-pct", text: M.pct + "%" }))),
			slotOf("done", h("span", { class: "imp-mig-busy", text: "Backed Up" })),
			slotOf("read", h("span", { class: "imp-mig-busy", text: "Reading…" })),
			slotOf("none", h("span", {})));
		const change = lnk("Change Card…", () => { pick = !pick; drawMig(); });
		change.disabled = busy;
		const how = h("button", { type: "button", class: "imp-how-b", "aria-haspopup": "dialog" }, h("span", { class: "imp-how-q", "aria-hidden": "true", text: "?" }), "How It Works");
		how.addEventListener("click", (e) => { e.stopPropagation(); howOpen(); });
		const acts = h("span", { class: "imp-mig-acts" }, how, bkSlot, change);
		const strip = h("div", { class: "imp-mig-strip" + (gone ? " gone" : "") }, slot,
			h("span", { class: "imp-mig-strip-t" }, h("b", { text: name }),
				h("small", { text: sub }),
				h("small", { class: "imp-mig-runs", text: gone ? "Insert it again, or choose another card. Nothing from it can be copied until then."
					: c.ext4 && !bak ? EXT4_WARN : z ? "From another handheld, or a ZyperOS backup" : c.os && RUNS[c.os] ? "Runs on " + RUNS[c.os] : "Read by its folders' names" })),
			h("span", { class: "imp-mig-strip-r" }, acts),
			popEl);
		strip.style.setProperty("--hue", z ? 78 : hueOf(c.os));
		if (c.ext4 && !bak && !gone) strip.classList.add("imp-ext4");
		const b = busyLine();
		if (b) return migPanel.replaceChildren(strip, b);
		putIn(migPanel, [strip,
			h("div", { class: "sum-table" }, ...rows.map(([k, nm, what, total]) => h("div", { class: "sum-row imp-row" + (M.on[k] === false ? " off" : "") },
				h("span", { class: "sum-k" }, h("button", { type: "button", class: "sw", role: "switch", "aria-checked": String(M.on[k] !== false), "aria-label": nm, "data-imp-on": k }), icon(k), nm),
				h("span", { class: "sum-v", text: what, title: what }),
				h("span", { class: "sum-s", text: total }), h("span", { class: "imp-chev-gap" }))), linuxRow(true)),
			h("h2", { class: "cant-h", text: "Not copied" }),
			notTable("mig"),
			room()]);
		roomEase(migPanel);
	}
	// ---- How It Works: the steps with two SD card readers and with one, over the page, on the shared spring. Opens
	// on its own the first time the Migration tab opens during a migration (the user, 2026-12-20)
	let how = null, howSeen = false;
	const SPRING = (() => { const z = 0.6, wn = 8.5, wd = wn * Math.sqrt(1 - z * z), pts = []; for (let i = 0; i <= 60; i++) { const t = i / 60; pts.push((1 - Math.exp(-z * wn * t) * (Math.cos(wd * t) + (z * wn / wd) * Math.sin(wd * t))).toFixed(4)); } pts[60] = "1"; return "linear(" + pts.join(", ") + ")"; })();
	async function howOpen() {
		if (how) return;
		howSeen = true;
		const name = srcName(M.from) || "old";
		if (!parent) parent = await invoke("import_backup_parent", { folder: saveAt }).catch(() => null);
		const room = M.from && M.from.bytes ? gb(M.from.bytes) + (parent && parent[1] != null ? " of its " + gb(parent[1]) + " free" : "") : "";
		const steps = (list) => h("ol", { class: "imp-how-steps" }, ...list.map((li) => h("li", {}, ...li)));
		const close = h("button", { type: "button", class: "link", text: "Close" });
		const card = h("div", { class: "cu-card imp-how", role: "dialog", "aria-modal": "true", "aria-label": "How the migration works" },
			h("div", { class: "cu-top" }, h("b", { text: "How the migration works" }), close),
			h("p", { class: "imp-how-lead", text: "Your games, saves and settings are copied from the " + name + " card to your ZyperOS card. Nothing is copied until " + CLICK + ", and the " + name + " card is never changed." }),
			h("div", { class: "imp-how-cols" },
				h("section", {}, h("h3", {}, h("span", { class: "imp-how-n", text: "2" }), "With two SD card readers"),
					steps([["Insert the " + name + " card and the ZyperOS card."],
						["Choose the " + name + " card in the Migration tab. Every tab fills from it."],
						["Turn off anything you do not want copied."],
						["Click ", chip(SAVE), "."]])),
				h("section", {}, h("h3", {}, h("span", { class: "imp-how-n", text: "1" }), "With one SD card reader"),
					steps([["Insert the " + name + " card."],
						["Click ", chip("Back Up This Card…"), ". The card is copied to this computer, which needs room for it" + (room ? ": " + room : "") + "."],
						["When the footer says so, remove the " + name + " card and insert the ZyperOS card. The migration reads from the backup from then on."],
						["Turn off anything you do not want copied."],
						["Click ", chip(SAVE), ". Afterward, keep the backup or delete it."]]))),
			// (a card this computer can't read, or none chosen yet)
			!M.from || M.from.ext4 ? h("p", { class: "imp-how-warn" }, icon("warn"), h("span", { text: EXT4_WARN.replace("this card", "the " + name + " card") })) : "",
			h("p", { class: "imp-how-foot", text: "The installer cannot tell how many readers this computer has, only which cards are in them." }));
		how = h("div", { class: "cu-veil imp-how-veil" }, card);
		const shut = () => {
			if (!how) return;
			const v = how; how = null;
			document.removeEventListener("keydown", key, true);
			v.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 220, easing: "ease-out" });
			card.animate([{ transform: "none" }, { transform: "translateY(8px) scale(.98)" }], { duration: 220, easing: "ease-out" }).onfinish = () => v.remove();
		};
		const key = (e) => { if (e.key === "Escape") { e.stopPropagation(); e.preventDefault(); shut(); } else if (!e.metaKey && !e.ctrlKey) e.stopPropagation(); };
		close.addEventListener("click", shut);
		how.addEventListener("click", (e) => { if (e.target === how) shut(); });
		document.addEventListener("keydown", key, true);
		document.body.append(how);
		how.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260, easing: "ease-out" });
		card.animate([{ transform: "translateY(10px) scale(.97)" }, { transform: "none" }], { duration: 420, easing: SPRING });
		close.focus({ preventScroll: true });
	}

	const show1 = show;
	show = function (name) { if (name === "main") document.querySelectorAll(".imp-bk-after").forEach((x) => x.remove()); return show1(name); };
	function backupAsk(os, b, yes) {
		let el = null;
		const shut = () => { if (!el) return; const v = el; el = null; document.removeEventListener("keydown", key, true); if (still1()) return v.remove(); v.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 200 }).onfinish = () => v.remove(); };
		const key = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); shut(); } };
		const cancel = h("button", { type: "button", text: "Cancel", onclick: shut }), bytes = b.bytes || M.from && M.from.bytes;
		const box = h("div", { class: "cu-card sa-card", role: "dialog", "aria-modal": "true", "aria-label": "Delete Backup" },
			h("div", { class: "cu-top" }, h("b", { text: "Delete this backup?" }), h("span", { text: [(os || "SD") + " card backup", bytes && gb(bytes)].filter(Boolean).join(" · ") })),
			h("p", { class: "sa-lead", text: "Deletes the backup " + onPlace(b.path) + ". This cannot be undone." }),
			h("p", { class: "sa-note", text: "Both SD cards stay as they are." }),
			h("p", { class: "sa-note", style: "overflow-wrap: anywhere", text: b.path }),
			h("div", { class: "sa-acts" }, cancel, h("button", { type: "button", class: "go erase", text: "Delete Backup", onclick: () => { shut(); yes(); } })));
		el = h("div", { class: "cu-veil sa-veil", onclick: (e) => { if (e.target === el) shut(); } }, box);
		document.addEventListener("keydown", key, true); document.body.append(el);
		if (!still1()) { el.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200 }); box.animate([{ transform: "scale(.96)" }, { transform: "none" }], { duration: 420, easing: SPRING }); }
		cancel.focus({ preventScroll: true });
	}
	// ---- after the copy: the backup kept or deleted (the user, 2026-12-20)
	listen("migration-copied", () => {
		const b = M.from && M.from.backedUp;
		if (!b) return;
		const keep = h("button", { type: "button", class: "link", text: "Keep Backup" });
		const del = h("button", { type: "button", class: "link", text: "Delete Backup" });
		const said = h("span", { class: "imp-bk-said" });
		const line = h("p", { class: "imp-bk-after" }, h("span", { text: "The " + srcName(M.from) + " card's backup is in " + b.path + ". " }), keep, " ", del, said);
		keep.addEventListener("click", () => line.remove());
		// (asked first: it can't be taken back)
		del.addEventListener("click", () => backupAsk(srcName(M.from), b, () => invoke("import_backup_delete", { path: b.path }).then(() => { said.textContent = " Deleted."; keep.remove(); del.remove(); })
			.catch((e) => { said.textContent = " " + sentence(String(e)); })));
		document.querySelectorAll(".imp-bk-after").forEach((x) => x.remove());
		$("finished-how").after(line);
	});
})();
