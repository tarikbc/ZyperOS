// ZyperOS Installer's page: a few steps, one choice on each, Back and Next
// under them and the track at the top that says where the player is. The
// steps, in order (FLOW): the handheld (each one the newest release has a
// card image for, and an image file's own); the card (list_cards every two
// seconds, so a card put in or taken out shows by itself); what to do
// (update it, erase it and install, or add PICO-8 and PortMaster to a card
// that has started); the R36S's board; which ZyperOS (the latest release, or
// an image file on this computer); the extras (the player's own PICO-8, the
// Raspberry Pi zip they bought, which goes on this card only, and PortMaster
// for use without Wi-Fi, for a device that runs ports: PortMaster's own full
// installer onto a started card, which the handheld installs from with no
// network); and the review, which names the card and its size before
// anything is written, and for an erase has a box to select. A step with
// nothing to ask for the choices made is skipped, never shown greyed
// (applies()); Next waits until the step on screen, and every one before it,
// is complete (problem()). Then the write with its progress ("progress" and
// "finished" events from the app), and how it ended. In the header, a chip
// when a newer installer is out, which on macOS and Windows updates the
// installer itself.
//
// Opened in a plain browser (no Tauri), it runs on made-up cards and a
// made-up write, to look at the design: demo() at the end.

"use strict";

const $ = (id) => document.getElementById(id);
trPage();
const TAURI = window.__TAURI__ || null;
const invokeRaw = TAURI ? TAURI.core.invoke : demo().invoke;
// A line in the installer's log (applog.rs): what the page did that went wrong. Never waited on, and a log
// that can't take it says nothing
// A scene that comes back blank after another app was used: its stored pictures looked at as the window is back, and in the
// log if they were lost (nothing is changed: this is to find out why)
document.addEventListener("visibilitychange", () => {
	if (document.hidden) return;
	for (const c of document.querySelectorAll(".scene-canvas")) if (c.scene && c.offsetParent) {
		const [gone, all] = c.scene.blank();
		if (gone) logPage("scene: " + gone + " of " + all + " stored pictures are blank after the window was hidden (" + c.width + " x " + c.height + ")");
	}
});
function logPage(line) {
	if (TAURI) invokeRaw("log_page", { line: String(line) }).catch(() => {});
}
// Every command; one that fails is in the log with its error (its arguments are left out: they're the
// player's paths and picks, and can be large)
// This run's log shown in the file manager (the finished page's Show Log)
// (one that can't be shown says why beside the button)
function showLog(btn) {
	const said = btn.nextElementSibling;
	said.textContent = "";
	if (!TAURI) { said.textContent = " " + (isMac ? "(demo: the log opens in Finder here)" : "(demo: the log opens in the file manager here)"); return; }
	invoke("show_log").catch((e) => { said.textContent = " " + sentence(String(e)); });
}
const invoke = (cmd, args) => invokeRaw(cmd, args).catch((e) => { logPage(cmd + " failed: " + e); throw e; });
// what the app shows itself (the file choosers: say.rs) in the page's language
if (I18N.words) invoke("say_in", { words: Object.fromEntries(I18N.said.map((k) => [k, tr(k)])) }).catch(() => {});
// The page's own errors, and promises that failed with nothing to catch them
window.addEventListener("error", (e) => logPage("error: " + e.message + " at " + (e.filename || "").split("/").pop() + ":" + e.lineno + ":" + e.colno + (e.error && e.error.stack ? " | " + e.error.stack : "")));
window.addEventListener("unhandledrejection", (e) => logPage("unhandled: " + (e.reason && e.reason.stack ? e.reason.stack : String(e.reason))));
const listen = TAURI ? TAURI.event.listen : demo().listen;
// The Migration Assistant's files for start (migration.js sets it): its source and the plan's items kept, or null
let migrationSend = () => null;

// Every device the page knows, in its order: cards.rs's DEVICES, whose test
// the_page_has_the_same_devices holds this copy to it. Its name, its name in
// a sentence, whether its board is picked (boards), whether its system runs
// ports (ports: PortMaster's row), whether its images list closed files for
// the card (closed: the Brick's system's graphics and Wi-Fi files), the
// handheld whose card image it is written with (image: its own, or the one
// whose image carries it, the Brick's for the TrimUI Brick Pro, the R36S's for
// the Powkiddy RGB20S), and the line
// under its name (note). Which of them it offers is offered()'s
const DEVICES = /* devices */[
	{"id": "pixel2", "name": "GKD Pixel 2", "the": "the GKD Pixel 2", "boards": false, "panels": false, "ports": true, "closed": false, "image": "pixel2", "note": ""},
	{"id": "brick", "name": "TrimUI Brick", "the": "the TrimUI Brick", "boards": false, "panels": false, "ports": true, "closed": true, "image": "brick", "note": ""},
	{"id": "smartpro", "name": "TrimUI Smart Pro", "the": "the TrimUI Smart Pro", "boards": false, "panels": false, "ports": true, "closed": true, "image": "smartpro", "note": ""},
	{"id": "r36s", "name": "R36S", "the": "the R36S", "boards": true, "panels": false, "ports": true, "closed": false, "image": "r36s", "note": ""},
	{"id": "brickpro", "name": "TrimUI Brick Pro", "the": "the TrimUI Brick Pro", "boards": false, "panels": false, "ports": true, "closed": true, "image": "brick", "note": "TG4040 only"},
	{"id": "g350", "name": "BatleXP G350", "the": "the BatleXP G350", "boards": false, "panels": true, "ports": true, "closed": false, "image": "g350", "note": ""},
	{"id": "smartpros", "name": "TrimUI Smart Pro S", "the": "the TrimUI Smart Pro S", "boards": false, "panels": false, "ports": true, "closed": true, "image": "smartpros", "note": ""},
	{"id": "rgb20s", "name": "Powkiddy RGB20S", "the": "the Powkiddy RGB20S", "boards": false, "panels": false, "ports": true, "closed": false, "image": "r36s", "note": ""},
	{"id": "rg35xxsp", "name": "Anbernic RG35XX SP", "the": "the Anbernic RG35XX SP", "boards": false, "panels": true, "ports": false, "closed": false, "image": "rg35xxsp", "note": ""}
]/* /devices */;
const DEVICE = Object.fromEntries(DEVICES.map((d) => [d.id, d.name]));
const PORTS = Object.fromEntries(DEVICES.map((d) => [d.id, d.ports]));
const THE = Object.fromEntries(DEVICES.map((d) => [d.id, tr("the {device}", { device: d.name })]));
const BOARDS = Object.fromEntries(DEVICES.map((d) => [d.id, d.boards]));
// Each device whose screen panel is picked instead (panels.rs: the G350's, the
// RG35XX SP's): its units come with one of a few panels the card can't tell
// apart, and the Board step lists them
const PANELS = Object.fromEntries(DEVICES.map((d) => [d.id, d.panels]));
const IMAGE_OF = Object.fromEntries(DEVICES.map((d) => [d.id, d.image]));
// A card with ZyperOS for `has` is one for handheld `d`: the same, or the one
// whose image carries `d` (a Brick Pro's card is the Brick's system with a
// line naming it, so a Brick card can be made one). A card whose line names
// the Brick Pro reads as the Brick Pro's (cards.rs's named_on_boot), so it is
// never one for the Brick: its update would drop the line
const cardFor = (has, d) => has === d || has === IMAGE_OF[d];
// An image file is one for handheld `d`: its own, or one that carries it
// (its files for it are there: image.rs's carries)
const imageFor = (img, d) => img.device === d || (IMAGE_OF[d] === img.device && (img.carries || []).includes(d));
const CLOSED = Object.fromEntries(DEVICES.map((d) => [d.id, d.closed]));
// The devices this installer's own release carries (config/devices, which
// tools/release.sh builds an image of each for; cards.rs's test holds this
// copy to it). Every device stays in config/devices once it is there, so the
// newest release carries them too: they are released from the start, before
// GitHub answers and when it can't be reached, and the release only adds to
// them (a test kit's image of a device no release carries yet)
const CARRIED = /* carried-devices */["pixel2", "brick", "r36s", "smartpro", "g350", "smartpros", "rg35xxsp"]/* /carried-devices */;
// The card's own panel, when no board is picked (r36s.rs's DEFAULT_PANEL)
const DEFAULT_PANEL = "4";
// A card this big is likely a drive, not a card: said on its row
const LARGE = 256e9;

// The home's systems, in the home's order (config/systems.cfg's sys lines:
// each one's tag and name), for the Systems step. The engines and apps, the
// ones with no console of their own, are the step's second group. Ports is
// there only for a device that runs ports
const SYSTEMS = /* systems */[
	{"tag": "A2600", "name": "Atari 2600", "color": "#D9822B"},
	{"tag": "GW", "name": "Game & Watch", "color": "#B89A5E"},
	{"tag": "COLECO", "name": "ColecoVision", "color": "#B3B9C4"},
	{"tag": "A5200", "name": "Atari 5200", "color": "#B4B9C2"},
	{"tag": "VECTREX", "name": "Vectrex", "color": "#2F6DB5"},
	{"tag": "SG1000", "name": "SG-1000", "color": "#D02630"},
	{"tag": "NES", "name": "NES", "color": "#C4443A"},
	{"tag": "MSX2", "name": "MSX2", "color": "#5A6FD8"},
	{"tag": "A7800", "name": "Atari 7800", "color": "#C8323A"},
	{"tag": "SMS", "name": "Master System", "color": "#C12216"},
	{"tag": "GB", "name": "Game Boy", "color": "#7E9B47"},
	{"tag": "MD", "name": "Genesis", "color": "#3E82D6"},
	{"tag": "PCE", "name": "TurboGrafx-16", "color": "#E8641E"},
	{"tag": "LYNX", "name": "Atari Lynx", "color": "#E7A23B"},
	{"tag": "GG", "name": "Game Gear", "color": "#00B589"},
	{"tag": "NEOGEO", "name": "Neo Geo", "color": "#D9A928"},
	{"tag": "SFC", "name": "SNES", "color": "#816EBA"},
	{"tag": "SEGACD", "name": "Sega CD", "color": "#2FA6B8"},
	{"tag": "3DO", "name": "3DO", "color": "#E31B23"},
	{"tag": "DOOM", "name": "Doom", "app": true, "color": "#FBA437"},
	{"tag": "32X", "name": "32X", "color": "#EC1D25"},
	{"tag": "SATURN", "name": "Saturn", "color": "#5B6AA8"},
	{"tag": "VB", "name": "Virtual Boy", "color": "#D0021B"},
	{"tag": "PS1", "name": "PlayStation", "color": "#B4B1AA"},
	{"tag": "NEOCD", "name": "Neo Geo CD", "color": "#A8742E"},
	{"tag": "N64", "name": "Nintendo 64", "color": "#2E8B3E"},
	{"tag": "NGP", "name": "Neo Geo Pocket", "color": "#C2478F"},
	{"tag": "GBC", "name": "Game Boy Color", "color": "#E0B23A"},
	{"tag": "WS", "name": "WonderSwan", "color": "#4E7FC1"},
	{"tag": "NGPC", "name": "Neo Geo Pocket Color", "color": "#00AA4F"},
	{"tag": "DC", "name": "Dreamcast", "color": "#F26522"},
	{"tag": "WSC", "name": "WonderSwan Color", "color": "#E05A9A"},
	{"tag": "J2ME", "name": "J2ME", "app": true, "color": "#E76F00"},
	{"tag": "GBA", "name": "Game Boy Advance", "color": "#6B5BD6"},
	{"tag": "SCUMMVM", "name": "ScummVM", "app": true, "color": "#00C832"},
	{"tag": "PKMINI", "name": "Pokémon Mini", "color": "#F2C230"},
	{"tag": "OPENBOR", "name": "OpenBOR", "app": true, "color": "#C32C12"},
	{"tag": "NDS", "name": "Nintendo DS", "color": "#B8BEC9"},
	{"tag": "PSP", "name": "PSP", "color": "#969CA9"},
	{"tag": "PICO8", "name": "PICO-8", "app": true, "color": "#29ADFF"},
	{"tag": "TIC80", "name": "TIC-80", "app": true, "color": "#41A6F6"},
	{"tag": "ARCADE", "name": "Arcade", "color": "#8E5BD8"},
	{"tag": "MAME", "name": "MAME", "color": "#6C7A89"},
	{"tag": "NAOMI", "name": "NAOMI", "color": "#F28C28"},
	{"tag": "AW", "name": "Atomiswave", "color": "#3AA0D8"},
	{"tag": "PRT", "name": "Ports", "app": true, "color": "#FF6FAE"}
]/* /systems */;

// The steps, in their order, and their names on the track. Past the review,
// the track has one more, the write (working and finished)
const FLOW = ["action", "device", "card", "setup", "board", "source", "games", "compress", "summary", "review"];
const TRACK = { device: tr("Handheld"), setup: tr("Games"), card: tr("Card"), action: tr("What to do"), board: tr("Board"), source: "ZyperOS",
	games: tr("Add Files"), compress: tr("Compression Settings"), summary: tr("Review"), review: tr("Review"), write: tr("Write") };
// The last step's name: what the job does (Add for files, Install for ZyperOS)
function writeName() {
	return state.action === "games" || (state.action === "fresh" && state.setup === "now") ? tr("Add")
		: state.action === "fresh" ? tr("Install") : state.action === "drive" ? tr("Copy") : tr("Update");
}
// A shelf's name by its tag (SYSTEMS), for Add games
const SHELF_NAME = Object.fromEntries(SYSTEMS.map((s) => [s.tag, s.name]));
// A step's name on the track: the Board step is the Panel step for a device
// whose screen panel is picked
// (a New Install's last step in Setup, the erase, is on the page of the step before it, or on Review's: setup.js)
const atEraseNow = () => state.action === "fresh" && !!window.zAtErase && window.zAtErase();
const trackName = (s) => s === state.step && atEraseNow() || s === "review" && state.action === "fresh" ? tr("Erase and install") : s === "review" && (state.action === "update" || state.action === "drive") ? tr("Ready to update") : s === "board" && PANELS[state.device] ? tr("Panel") : TRACK[s];

// The device picks, a card a device, from DEVICES: its picture, to scale
// with the others (its poster, once the site's list is in: readSite()), and
// its name under it, with In testing for one no release carries
// (released()), or one the site's list calls a test handheld ("test": true,
// testing()) though a release candidate carries it. All of them from the
// first frame (offered()), In testing on those this installer's release
// does not carry until the newest release says it has them too. The chosen
// one's picture turns into its model (renderModel())
for (const d of DEVICES) {
	const b = document.createElement("button");
	b.className = "pick";
	b.dataset.value = d.id;
	b.setAttribute("role", "radio");
	const pic = document.createElement("span");
	pic.className = "pic";
	pic.setAttribute("aria-hidden", "true");
	const shot = document.createElement("span");
	shot.className = "shot";
	pic.append(shot);
	const name = document.createElement("span");
	name.className = "pick-name";
	const b2 = document.createElement("b");
	b2.textContent = d.name;
	const test = document.createElement("span");
	test.className = "test";
	test.hidden = CARRIED.includes(d.id);
	name.append(b2, test);
	// What a player checks before choosing it (the Brick Pro's TG4040): in
	// the one tag with In testing, or on its own line under a released one
	test.textContent = tr("In testing") + (d.note ? " · " + d.note : "");
	if (d.note && !test.hidden) test.title = d.note;
	else if (d.note) {
		const note = document.createElement("span");
		note.className = "pick-note";
		note.textContent = d.note;
		name.append(note);
	}
	b.append(pic, name);
	document.querySelector("[data-group=device]").append(b);
}

const state = {
	// The screen (main, working, finished), and on main the step on it
	screen: "main",
	step: "action",
	// What the player wants to do, the first page's answer: fresh, update, games, or migrate (chooseWant())
	want: null,
	cards: [],
	usage: {},
	// The Add games session kept as it goes (sessions, at the end): held
	// until the launch's question is answered; the last saved; a resume
	// under way ({ stage: "card" | "scan" | "review", card }); whether a send
	// of it is unfinished
	session: { held: true, saved: null, last: "", timer: 0, resume: null, unfinished: false },
	// No answer yet from the first look for cards: a slow system (diskutil
	// under load) can take seconds, and "put a card in" would be wrong
	listed: false,
	looking: false,
	// The card chosen. Past the Card step it stays chosen while it is out of
	// the computer, so the same card put back is the one chosen again
	cardId: null,
	// Which card that is, by the ids on it (cards.rs, Card's key): what is in
	// its place is written only while it is this one
	cardKey: "", cardSize: undefined,
	// It was out of the computer, or another card was in its place, since it was chosen (left)
	cardLeft: false,
	// A write of our own, which gives the card new ids: "on" while it runs, "done" until the card is seen with them (left)
	cardWrite: null,
	// The card the handheld came with, read for its board (readStock): what was found, one being read, the cards read, and
	// the one the player said to write ZyperOS to all the same
	stock: null, stockReading: false, stocks: [], stockOk: null,
	// None until one is chosen, or a card with ZyperOS on it names it
	device: null,
	deviceByHand: false,
	source: "release",
	// The image downloading while the player chooses (prefetchSync): for
	// which image, and where it is ("prefetch" events)
	prefetchFor: null,
	// The handheld the player went on from (Next, a later step, a restored
	// session, Done): its image downloads from then; another chosen stops it
	deviceOk: null,
	prefetch: null,
	release: null,
	// The devices the release row installs (latest_zyperos): null until it
	// answers, and while GitHub can't be reached
	devices: null,
	releaseError: null,
	image: null,
	imageError: null,
	// The player's PICO-8 zip as check_pico8 found it ({path, name, version,
	// refused, bytes}), the name of one being checked, and why the file dialog
	// couldn't open
	pico8: null,
	pico8Checking: null,
	// PortMaster for use without Wi-Fi: on or off (off until clicked), and
	// PortMaster's latest release as portmaster_latest found it ({version,
	// bytes}), or why it couldn't
	portmaster: false,
	pmRelease: null,
	pmError: null,
	// update, fresh or add; none until chosen, or update when the card can
	// take it. Never fresh by itself: erasing is always the player's choice
	action: null,
	// Erase and install: "later", the handheld's first start sets up the
	// card (faster, and the default), or "now", set up here so games and
	// BIOS files can go on as part of the install
	setup: "later",
	// The review's box, selected for this card ("id size"), for an erase
	eraseFor: null,
	// Update, as Fix a dark screen (install.rs, Dark): both start lines written too
	dark: false,
	// New Install's Verify data: the card read back once written
	verifyData: true,
	// The steps of the last write, for the track while it runs and after
	lastFlow: [],
	// The furthest step seen (its place in FLOW): the track goes back to any
	// step before it, and forward to one seen once every step before that one
	// is complete
	reached: 0,
	job: null,
	// Each device's boards (boards), by its id, for a device whose board is
	// picked; and the one picked: none until one is, which is the first row
	// ("Not sure", the card's own panel 4) on an erase, and the card's own
	// board on an update (boardKept)
	boards: {},
	board: null, boardFromRead: false,
	// A rumble motor the owner added (r36s.rs, MOTOR), and the board it was
	// answered for (motorKey)
	motor: false, motorAsked: null,
	// Update over Flash Drive: the ZyperOS the handheld takes on its Update
	// Channel (handheld_release), by "<device> <channel>": {version} or
	// {error}, and the key being asked
	drive: {},
	driveAsking: null,
	// Add games (games.rs): the folders and files picked; the last look
	// through them (scan_games) and the card it was for; a look running and
	// how many files it has seen; the games selected, by id; the shelf chosen
	// for a game that has none, and whether the card has it there; the
	// shelves open; what the last send did. Compressing, as Beehive's
	// Compress page asks it: whether to, what disc games are made into by
	// default, the quality on the slider, each game's own choice by id
	// ({make, preset}), and the folder the compressed files are kept in
	// (none: deleted once on the card)
	games: { paths: [], scan: null, scanCard: null, scanning: false, progress: null, error: null, on: new Set(), hand: new Map(),
		shelf: {}, there: {}, open: new Set(), copied: null, bios: {},
		sort: { key: "name", dir: 1 }, sel: new Set(), anchor: null, tickAnchor: null, search: "", hideThere: false,
		// Computer | Card: the games to add, or the card's own (card_games),
		// read for the card and the read named (cardFor), again after a
		// write or Check it again (cardAsk)
		view: "add", cardGames: null, cardFor: null, cardAsk: 0, cardError: null, cardSort: { key: "name", dir: 1 },
		// Group by system (both lists), and the one system shown alone in each
		group: true,
		cardOn: new Set(), cardSel: new Set(), cardAnchor: null, cardTickAnchor: null, just: new Set(), justFirst: new Map(),
		art: { on: true, how: "missing", dl: new Map(), running: false, stop: false, kept: null, ask: false, said: "", bad: false,
			// (from ScreenScraper, with an account: details and videos too)
			src: "ss", det: true, vid: true },
		refused: new Map(), discsOpen: new Set(), biosFound: [], biosSkip: new Set(), checkCopies: false, biosAll: false, biosLooking: false, biosNote: null, biosAsk: null, biosDeleting: false,
		// (off until it's turned on: games are copied as they are unless the player asks; the user, 2026-12-21)
		compress: false, make: "chd", preset: "handheld", own: {}, keep: false, keepDir: null, rest: null,
		// What of the EmulationStation lists beside the games goes with them
		media: { details: true, covers: true, videos: true, coverShrink: false, coverLevel: "balanced", videoShrink: false, videoLevel: "balanced" },
		// the systems whose games go without their box art and videos (a migration's Files page)
		artOff: new Set(),
		// The encoder this computer has for videos (video_encoder): undefined
		// until asked, null for none
		encoder: undefined, dlArt: false },
};
// Add Files, Basic (tiles, copied as they are) or Advanced (the list,
// compression): the one used last, Basic at first
// Add Files opens on Easy every time the app starts; Advanced is a click away (the choice isn't kept: the
// last run's Advanced was opening it there. The old key goes)
state.basic = true;
try { localStorage.removeItem("zyperos-installer.add-mode"); } catch (_) { /* nothing kept */ }

// The Settings dialog's choices (settings.js), kept between runs: each its key's own until changed
const PREFS = { notify: "on", view: "easy", verify: "off", region: "us", language: "auto", color: "keep", artSrc: "ss" };
const prefs = { ...PREFS };
for (const k of Object.keys(PREFS)) try { prefs[k] = localStorage.getItem("zyperos-installer.pref-" + k) || PREFS[k]; } catch (_) { /* none kept */ }
function setPref(k, v) {
	prefs[k] = v;
	try { localStorage.setItem("zyperos-installer.pref-" + k, v); } catch (_) { /* not kept */ }
}
state.basic = prefs.view !== "advanced";
state.games.checkCopies = prefs.verify === "on";
state.games.art.src = prefs.artSrc;

// The ScreenScraper account (sources.js), and whether games' artwork comes from there
const ssAcct = { ready: false, user: null, used: 0, most: 0 };
// TMDB (film and show posters and details, by lookup) is off until TMDB has answered about its use in this app: all of it
// stays in the code (tmdb.rs, addfiles.js, settings.js), and this one line puts it back on every page
const tmdbOn = () => false;
// What Download missing artwork while copying brings: "box art, game videos, game details and album art"
const artKinds = () => { const l = [tr("box art"), ...(ssOn() ? [tr("game videos"), tr("game details")] : []), tr("album art"), ...(tmdbOn() ? [tr("video posters")] : [])]; return trAnd(l); };
const cap1 = (t) => t.charAt(0).toUpperCase() + t.slice(1);
const ssOn = () => ssAcct.ready && !!ssAcct.user && state.games.art.src === "ss";
function setArtSrc(src) { state.games.art.src = src; setPref("artSrc", src); }
// (their codes: English where it has no text in the language, screenscraper.rs)
const SS_LANG = ["en", "zh", "es", "pt", "fr", "de", "ja", "it", "vi", "ko"];
function ssPrefer() {
	const l = prefs.language === "auto" ? (navigator.language || "en").slice(0, 2).toLowerCase() : prefs.language;
	return { region: prefs.region, language: SS_LANG.includes(l) ? l : "en" };
}

// ---- words ---------------------------------------------------------------

// (its keys are "{n} files", "{n} games" and so on, each said somewhere with its own trn too)
function plural(n, one, many) {
	return trn(n, "{n} " + one, "{n} " + many, { n: n.toLocaleString() });
}

// Decimal, as a card's label is
function size(bytes) {
	if (bytes >= 1e12) return tr("{bytes} TB", { bytes: (bytes / 1e12).toFixed(2) });
	if (bytes >= 1e9) return tr("{bytes} GB", { bytes: (bytes / 1e9).toFixed(1) });
	// A game can be a few KB (Add games); a card never is
	if (bytes > 0 && bytes < 1e6) return tr("{max} KB", { max: Math.max(1, Math.round(bytes / 1e3)) });
	return tr("{round} MB", { round: Math.round(bytes / 1e6) });
}
// A card by the size printed on it, wherever it is named: 32 GB, whatever is left of it once made (what is free on it is said exactly)
const cardGB = (b) => { const n = b / 1e9, p = [4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048].find((x) => n <= x * 1.01 && n >= x * 0.92) || Math.round(n); return p >= 1000 ? tr("{round} TB", { round: Math.round(p / 1000) }) : tr("{p} GB", { p }); };
const MB = (n) => Math.round(n / 1e6).toLocaleString();

function zyperos() {
	if (state.source === "file" && state.image) return state.image.name;
	return state.release ? tr("ZyperOS {release}", { release: state.release }) : "ZyperOS";
}

// "PICO-8 0.2.7", or "PICO-8" when neither its manual nor its zip's name says
function p8(version) {
	return version ? "PICO-8 " + version : "PICO-8";
}
// (a sentence's first word inside another; only English is sure to want it small)
const lower = (t) => (I18N.words ? t : t.charAt(0).toLowerCase() + t.slice(1));
// Whether version `a` ("1.1.0") comes before `b` ("1.1.1"); false when
// either isn't dotted numbers
function older(a, b) {
	const pa = a.split("."), pb = b.split(".");
	if (![...pa, ...pb].every((x) => /^\d+$/.test(x))) return false;
	for (let i = 0; i < Math.max(pa.length, pb.length); i++) {
		const x = +(pa[i] || 0), y = +(pb[i] || 0);
		if (x !== y) return x < y;
	}
	return false;
}
// A message from the app as a sentence, its full stop added when it has none
const sentence = (t) => { t = trSaid(t); return /[.!?。！？]$/.test(t) ? t : t + "."; };
const NOT_MOUNTED = tr("The card's ZYPEROS volume is not mounted.");
// A handheld's Flash Drive (cards.rs's flash_drive): only the ZYPEROS part of
// the card in it, never the card. Shown with this, never chosen (cards.rs's
// FLASH_DRIVE, held to it by a test)
const FLASH_DRIVE = tr("This is the handheld's Flash Drive, which shows only the card's ZYPEROS partition. To install or update, insert the card in a card reader.");
const PM_FOLDER = "Roms/Ports/PortMaster-offline";
// "1 game", "12 games"
const gamesN = (n) => trn(n, "{n} game", "{n} games", { n: n.toLocaleString() });
// What a card whose first start is still to come says of PortMaster's file

// A card not started yet has no games partition to name it by
function cardName(c) {
	if (c.device && !c.started) return tr("New {DEVICE} card", { DEVICE: DEVICE[c.device] });
	return c.name || c.reader || tr("Card");
}
// The card's name, with the reader it's in ("ZYPEROS · C200") only while
// another card of that name and size is in too, so the two are told apart
function cardFull(c) {
	const twin = !c.flash_drive && state.cards.some((x) => x.id !== c.id && cardName(x) === cardName(c) && cardGB(x.size_bytes) === cardGB(c.size_bytes));
	return cardName(c) + (twin && c.reader && c.reader !== cardName(c) ? " · " + c.reader : "");
}

// What a page that waits for a card says from the start
const CARD_WAIT = tr("Not showing up? Take it out and push it all the way in, or try another card reader.");

function contents(c) {
	const parts = [];
	if (c.games) parts.push((trn(c.games, "{games} game", "{games} games", { games: c.games.toLocaleString() })));
	if (c.songs) parts.push((trn(c.songs, "{songs} song", "{songs} songs", { songs: c.songs.toLocaleString() })));
	if (c.books) parts.push((trn(c.books, "{books} audiobook", "{books} audiobooks", { books: c.books.toLocaleString() })));
	return parts;
}

// A handheld's Flash Drive whose handheld says what it is and takes
// updates: chosen for Update over Flash Drive (drive.rs), and for nothing
// else. Its handheld's note is null before a ZyperOS that writes it
function updatable(c) {
	return !!(c && c.flash_drive && c.handheld && !c.handheld.off);
}

// The handheld a card is for: what its system says, or on a Flash Drive
// what the handheld says of itself
function cardDevice(c) {
	return c ? c.device || (c.handheld && c.handheld.device) || null : null;
}

// "Stable" or "Test": the handheld's Update Channel
const channel = (h) => (h.test ? tr("Test") : tr("Stable"));
const driveKey = (h) => h.device + " " + channel(h);

// A card that can be chosen: not locked, not a fixed disk, and no handheld's
// Flash Drive but one that can take an update
function choosable(c) {
	return !c.locked && !c.fixed && !c.unread && (!c.flash_drive || !!c.handheld) && (!isStock(c) || stockAgreed(c));
}

// One line for a card's row: what is on it (its reader is beside its name,
// cardFull)
function describe(c) {
	const parts = [];
	if (c.unread) return [tr("This card could not be read. Take it out, then insert it again."), true];
	if (isStock(c) && !stockAgreed(c)) return [tr("The card your handheld came with. Only read, for its board"), true];
	if (c.flash_drive && !c.handheld) return [FLASH_DRIVE, true];
	if (c.flash_drive && c.handheld.off) return [c.handheld.off, true];
	if (c.flash_drive)
		return [tr("ZyperOS {version} for {DEVICE}", { version: c.handheld.version, DEVICE: DEVICE[c.handheld.device] }) + " · " + tr("its Flash Drive") + " · " + tr("{channel} channel", { channel: channel(c.handheld) }), false];
	if (c.fixed) return [tr("This computer sees it as a hard drive, so it is never erased. If it is your card, try another card reader."), true];
	if (c.locked) return [tr("Locked: slide the switch on its side up"), true];
	if (c.device) {
		const os = c.os || "ZyperOS";
		parts.push((c.version ? tr("{os} {version} for {DEVICE}", { os, version: c.version, DEVICE: DEVICE[c.device] }) : tr("{os} for {DEVICE}", { os, DEVICE: DEVICE[c.device] })));
		if (!c.started) parts.push(tr("not started yet"));
		else if (!c.volume) parts.push(tr("games partition not mounted"));
		else if (c.blocked) parts.push(tr("cannot be read"));
		else parts.push(trList(contents(c)) || tr("no games yet"));
		if (typeof c.pico8 === "string") parts.push(p8(c.pico8));
		if (c.portmaster) parts.push(tr("PortMaster file"));
	} else {
		parts.push(tr("No ZyperOS on it"));
		const has = contents(c);
		if (has.length) parts.push(trList(has));
	}
	if (c.size_bytes > LARGE) return [tr("Large disk: make sure it is your card") + " · " + parts.join(" · "), true];
	return [parts.join(" · "), false];
}

function selected() {
	const c = inPlace();
	return c && !another(c) ? c : null;
}

// What is where the card chosen was: that card, or another one, as a computer
// names whatever is in a reader the same
function inPlace() {
	return state.cards.find((c) => c.id === state.cardId) || null;
}

// Whether that may be another card than the one chosen: other ids on it, ids
// that couldn't be read, the chosen one out (or another seen in its place,
// left) since it was chosen, or a card read as the stock card the player
// didn't say to write. It is chosen again by hand, never written as it is
function another(c) {
	// (our own write is what changes it: still the card chosen)
	if (state.cardWrite) return false;
	return !!c.unread || (state.cardLeft && !onlyAdds(c)) || (c.key || "") !== state.cardKey || (isStock(c) && !stockAgreed(c));
}
// Adding files erases nothing: a card taken out for it and put back is known by its ids, with no second pick
const onlyAdds = (c) => state.action === "games" && !!c.key;

// This card is the one chosen, from now
function holdCard(c) {
	state.cardId = c ? c.id : null;
	state.cardKey = (c && c.key) || "";
	state.cardSize = c ? c.size_bytes : undefined;
	state.cardLeft = false;
}

// A card read as the stock card in this window: by its key, so it is known
// again once it was out, even in another reader
function isStock(c) {
	return state.stocks.some((s) => (s.key ? s.key === c.key : s.id === c.id));
}

// The player said the stock card is the one to write: its own question, under
// the Card step's list
function stockAgreed(c) {
	return state.stockOk !== null && state.stockOk === (c.key || c.id);
}

// The board picked, while the device is one whose board is picked (the
// R36S) and a system is written: null for every other device and for Add
// games and more
function boardFor(device, action) {
	const boards = state.boards[device];
	if (action === "games" || !boards || !boards.length) return null;
	const pick = pickedBoard(device, action);
	if (pick) return pick;
	// An update with none picked keeps the card's own (boardKept): the row
	// its boot file picks where this computer has it mounted (cards.rs's
	// board), else none shown
	if (boardKept(device, action)) {
		const card = selected();
		return boards.find((b) => card && card.device === device && b.id === card.board) || null;
	}
	return boardNeeded(device, action) ? null : boards[0];
}

// A board inferred from a card is good for that read alone. Clicking the
// same board by hand is a choice too.
function setBoard(id, fromRead = false) {
	state.board = id;
	state.boardFromRead = fromRead;
}

// The boards of this device the stock card read fits, by their ids
function stockBoards(device) {
	return ((state.stock && state.stock.boards) || []).filter((id) => (state.boards[device] || []).some((b) => b.id === id));
}

// Whether what was read (`s`) is a card with ZyperOS's own system, also one whose boot file could not be read
function zyper(s) {
	return s.found === "zyperos" || state.cards.some((c) => c.device && (s.key ? c.key === s.key : c.id === s.card));
}

// A card about to be erased may have been set up for another handheld.
function installTarget(s, action = state.action) {
	return action === "fresh" && s.found === "zyperos" && !!s.card
		&& (s.key ? s.key === state.cardKey : s.card === state.cardId);
}

// A panel alone never picks a board, even where only one board has it.
function stockNames(action = state.action) {
	return !state.stock || state.stock.found !== "zyperos" || (state.stock.named && !installTarget(state.stock, action));
}

// The action and the destination can change after Read Card. Check the
// source at the point of use too, including a migration's New Install.
function pickedBoard(device, action) {
	if (state.boardFromRead && !stockNames(action)) return null;
	return (state.boards[device] || []).find((b) => b.id === state.board) || null;
}

// Whether the board has to be picked: the stock card fits several, and Not
// sure, which would drive panel 4, is then a choice too, never the default
function boardNeeded(device, action) {
	return stockBoards(device).length > (stockNames(action) ? 1 : 0) && !boardKept(device, action)
		&& !pickedBoard(device, action);
}

// An update of a device whose board or screen panel is picked, with none
// picked: the write reads the card's own boot file on the card itself and
// keeps its panel, or the R36S's board lines (cards.rs's KEEP), mounted or
// not. An erase never keeps
function boardKept(device, action) {
	return !!(BOARDS[device] || PANELS[device]) && action === "update"
		&& !pickedBoard(device, action);
}

// Whether a board can take a motor its owner added (r36s.rs, motor_fits): a
// genuine board on the R36S's own tree with no zy_board= line of its own and
// no handheld named, Not sure included
function motorFits(b) {
	return !!b && !!BOARDS[state.device] && !b.clone && !b.parts && !b.handheld;
}

// The board a write takes, or that the card's own is kept: what an answer is for
// (a migration's New Install picks its board before it is one: boardFor has none for Add games)
const motorBoard = () => boardFor(state.device, state.action === "update" ? "update" : "fresh");
const motorKey = () => state.device + "|" + (boardKept(state.device, state.action) ? "keep" : (motorBoard() || {}).id);
// Whether the motor is asked about: a board that can take one. A kept board the card doesn't name is asked about too: the
// write reads its lines, and refuses one that can't (r36s.rs, keep_into_boot)
function motorAsks() {
	const b = motorBoard();
	return boardKept(state.device, state.action) && !b ? !!BOARDS[state.device] : motorFits(b);
}
// The motor said to be there, for the board a write takes
const motorOn = () => state.motor && state.motorAsked === motorKey() && motorAsks();

// What the write is told: the board's id (or "keep"), and "+motor" when the motor
// goes (r36s.rs, pick)
function boardValue(b, motor) {
	return b ? b.id + (motor ? "+motor" : "") : null;
}

// The R36S's board by its name, with its panel where the name doesn't say it
// (a clone board's name always does)
function boardLabel(b) {
	return /panel/i.test(b.name) ? b.name : b.name + " · " + tr("panel {panel}", { panel: b.panel || DEFAULT_PANEL });
}


// The devices to choose from: every one the page knows, so a tester finds a
// test handheld without an image file chosen first. One no release carries
// is In testing on its pick (released()), and its card comes from an image
// file: the Source step says the release has none for it
function offered() {
	return Object.keys(DEVICE);
}

// A device a release has a card image for: this installer's own release, or
// the newest one once GitHub answers. One with neither (a test handheld's,
// as the BatleXP G350's is) is in testing, and its pick says so
function released(d) {
	return CARRIED.includes(d) || !!(state.devices && state.devices.includes(d));
}

// In testing on its pick: no release carries it, or the site's list (its
// copy in 3d/devices.json, once read: readSite()) says it is a test
// handheld, as it says of one a release candidate carries before anyone has
// run it
function testing(d) {
	return !released(d) || !!(state.siteTests && state.siteTests.includes(d));
}

// Why an update can't be done on this card, or null if it can (or there is
// no card yet to ask about)
function updateBlocked(card) {
	if (!card) return null;
	if (card.flash_drive) return tr("To update the card itself, insert it in a card reader.");
	if (!card.device) return tr("There is no ZyperOS on this card to update.");
	if (!cardFor(card.device, state.device)) return otherDevice(card);
	return null;
}

// The handheld a card is for, when it isn't the one chosen and can be
// chosen instead; else null
function otherHandheld(card) {
	const d = cardDevice(card);
	return d && state.device && !cardFor(d, state.device) && offered().includes(d) ? d : null;
}
// The card and handheld kept together on the Card step (Keep)
const cardKeptKey = () => { const c = selected(); return c ? c.id + " " + state.device : null; };

// A card with ZyperOS for another handheld than the one chosen
function otherDevice(card) {
	return tr("This card is for {THE}: go back to Handheld to choose it.", { THE: THE[cardDevice(card)] });
}

// Why this Flash Drive can't take the update, or null if it can
function driveBlocked(card) {
	if (!updatable(card)) return null;
	if (card.handheld.device !== state.device) return otherDevice(card);
	return null;
}

// A card Add games is offered for: a started card with ZyperOS, or a
// handheld's Flash Drive whose handheld left its note on it
// A card just set up here for its games (Add games now): its ZYPEROS
// partition opened where this computer doesn't open it itself, once it is
// seen, and once only; what went wrong said on the games step
function openGames(card) {
	if (!state.afterWrite || !card || card.volume || !card.started || state.opened) return;
	state.opened = true;
	invoke("open_games", { card: card.id }).then(
		() => refresh().then(() => { if (state.opened) state.opened = "done"; }),
		(e) => { state.openError = sentence(String(e)); render(); },
	);
}

// Add games now, ZyperOS just written: the working screen stays, the card's
// ZYPEROS partition is opened once this computer sees it (refresh, every
// two seconds as ever; openGames), and the games chosen before go on, the
// compressed ones taken as they are (resume: main.rs's Ahead)
function chainGames() {
	const job = state.job;
	state.chain = { picks: job.picks, job };
	state.afterWrite = true;
	state.games.cardAsk++;
	state.opened = false;
	state.openError = null;
	step("write");
	$("bar-fill").style.width = "100%";
	$("phase").textContent = $("copy-now").textContent = tr("Opening ZYPEROS");
	const only = !(job.picks || []).length && !(job.bios || []).length && !(job.audio || []).length && migrationSend();
	$("detail").textContent = (job.action === "update" ? tr("ZyperOS is updated.") : tr("ZyperOS is installed.")) + (only ? " " + tr("Copying from {zFrom} next.", { zFrom: window.zFrom() }) : " " + tr("Copying games next."));
	refresh();
}

// What it's waiting for, on the page's own lines and in the copying's panel
function chainSay() {
	const w = state.chain && state.chain.what;
	const [now, then] = w === "gone" ? [tr("The card was removed"), tr("Insert it again to copy your files.")]
		: w ? [tr("Waiting for the card"), tr("This computer has not opened the card yet. If it does not, remove the card, then insert it again.")]
			: [tr("Opening ZYPEROS"), tr("Copying your files next.")];
	$("phase").textContent = now;
	$("detail").textContent = then;
	$("copy-now").textContent = w ? now + ". " + then : now;
}
// It ends before its games: ZyperOS is on the card, and nothing else
function chainEnd(f) {
	const job = state.chain.job;
	state.chain = null;
	state.afterWrite = false;
	state.job = { ...job, action: "games", installed: true, updated: job.action === "update", copied: false };
	finish(f);
}

// Add games' working screen, for its own job and for the games after an
// erase (chainCard): its steps in the order they happen, the music's
// checkbox, and its headline. `pm`: PortMaster's download is a step of it
function gamesScreen(c, pm) {
	orderSteps();
	const li = (name) => $("steps").querySelector(`[data-step="${name}"]`);
	li("get").hidden = !pm;
	li("make").hidden = !c.made;
	li("write").hidden = false;
	$("step-write").textContent = tr("Copy");
	li("pico8").hidden = !(c.pico8 || c.gamesPico8);
	li("portmaster").hidden = !(c.portmaster || c.gamesPm);
	// each game's read-back is in its copy
	li("check").hidden = true;
	step(c.made && !makeOver() ? "make" : "write");
	gamesHead(c);
}

// Every game compressed (laneProgress)
function makeOver() {
	return !!(state.lanes && state.lanes.make && state.lanes.make.over);
}

// Add games' headline, as it stands: compressing and copying at once, then
// copying alone once every game is compressed (laneProgress), and again
// after PortMaster's download (progress)
function gamesHead(c) {
	if (!c.games.length && (c.bare || []).length) {
		$("phase").textContent = tr("Copying box art and videos");
		$("detail").textContent = trn(c.bare.length, "For {bare} game already on the card.", "For {bare} games already on the card.", { bare: c.bare.length.toLocaleString() });
	} else if (!c.games.length && (c.audio || []).length) {
		$("phase").textContent = trn(c.audio.length, "Copying {audio} audio or video file", "Copying {audio} audio and video files", { audio: c.audio.length.toLocaleString() });
		$("detail").textContent = tr("Copies to the card's Music, Menu Music, Audiobooks and Videos folders.");
	} else if (!c.games.length && !c.bios.length && migrationSend()) {
		// (nothing of Add Files' own: only the Migration Assistant's files, migration.js)
		[$("phase").textContent, $("detail").textContent] = WORDS.migrating;
	} else if (!c.games.length) {
		$("phase").textContent = trn(c.bios.length, "Copying {bios} BIOS file to Bios", "Copying {bios} BIOS files to Bios", { bios: c.bios.length.toLocaleString() });
		$("detail").textContent = tr("Copies to the card's Bios folder.");
	} else if (c.made && !makeOver()) {
		$("phase").textContent = (c.made === 1 ? trn(c.games.length, "Compressing {made} game and copying {games} game, at the same time", "Compressing {made} game and copying {games} games, at the same time", { made: c.made.toLocaleString(), games: c.games.length.toLocaleString() }) : trn(c.games.length, "Compressing {made} games and copying {games} game, at the same time", "Compressing {made} games and copying {games} games, at the same time", { made: c.made.toLocaleString(), games: c.games.length.toLocaleString() }));
		$("detail").textContent = tr("Converts games to .hive or .chd on this computer and verifies them. Other games are copied meanwhile.");
	} else {
		$("phase").textContent = trn(c.games.length, "Copying {games} game", "Copying {games} games", { games: c.games.length.toLocaleString() });
		$("detail").textContent = copyWords("gamecopy");
	}
}

// The card seen again after the write (refresh): its partition opened, then
// the games sent
function chainCard(card) {
	const ch = state.chain;
	if (!ch) return;
	// Gone, or here with its partition not opened: said, and this goes on by itself once the card is in and open
	const what = !card ? "gone" : !card.volume && state.opened === "done" ? "shut" : "";
	if (what !== (ch.what || "")) {
		ch.what = what;
		chainSay();
		if (what === "gone") sfx("warn");
	}
	if (!card) { state.opened = false; return; }
	if (state.openError) return chainEnd({ ok: false, cancelled: false, message: state.openError });
	if (!card.volume) return openGames(card);
	state.chain = null;
	state.afterWrite = false;
	const c = { ...ch.job, action: "games", card, gamesNow: false, sending: true, resume: true, installed: true,
		updated: ch.job.action === "update" };
	state.job = { ...c, wrote: true, copied: false, pmCopied: false, phase: null, samples: [], started: ch.job.started, step: null };
	state.games.copied = null;
	state.avDone = 0;
	$("working").classList.add("games");
	$("working-title").textContent = tr("Adding your files");
	// (PortMaster's file was got before the write: the games job finds it
	// kept, no step of its own)
	gamesScreen(c, false);
	renderTrack(selected());
	$("copy-now").textContent = tr("Starting");
	// The erase gave the card a new identity (its new ZYPEROS partition's
	// id): the session kept at Save to Card is saved again with it, or a
	// resume would take it for a different card. (sessionMark keeps the
	// saved session as it was when nothing of Add games is chosen now, and
	// the action here is the write's)
	const s = state.session;
	if (s.saved) s.saved = { ...s.saved, card: sessionCard(card) };
	sessionMark(true);
	invoke("start", { card: card.id, size: card.size_bytes, key: card.key, device: c.device, action: "games",
		image: null, pico8: c.gamesPico8 ? c.gamesPico8.path : null, portmaster: !!c.gamesPm, board: null,
		games: ch.picks || [], keep: c.keepDir, bios: c.bios, resume: true,
		scan: state.games.scan ? state.games.scan.id : null,
		media: mediaPick(), check: state.games.checkCopies, audio: (c.audio || []).map(avSend), migration: migrationSend(), artwork: artSource() })
		.catch((e) => finish({ ok: false, cancelled: false, message: String(e) }));
}

// No games now, after a card set up here: the finished screen
// a fresh install's, ZyperOS on it and the handheld's setup next
$("skip-games-b").addEventListener("click", () => {
	state.afterWrite = false;
	state.job = { ...(state.job || {}), action: "fresh", skipped: true, card: (state.job && state.job.card) || selected() };
	finish({ ok: true, cancelled: false, message: "" });
});

// After a write that set the card up here (Add games now): on to Add games
// for the same card, still in. The track starts again from the games
function toGames() {
	state.afterWrite = true;
	state.games.cardAsk++;
	state.opened = false;
	state.openError = null;
	onlyAdd();
	state.step = "games";
	state.reached = FLOW.indexOf("games");
	show("main");
	render();
	refresh();
}

function gamesAble(card) {
	return !!(card && !card.locked && (card.flash_drive ? card.handheld : card.device && card.started && (card.os === "ZyperOS" || !card.volume)));
}

// A ZyperOS card picked whose games partition isn't mounted (seen by its
// partitions' names alone): the installer opens it, once each time the card
// goes in. Until then, and where it can't be opened, its Add games tile is
// grayed and says why (gamesBlocked)
const CARD_OPEN = { id: null, state: "" };
function openCard(card) {
	const shut = card && !card.volume && !card.flash_drive && !card.locked && card.device && card.started;
	if (!shut) {
		if (!card || card.volume) CARD_OPEN.id = null;
		return;
	}
	// (ZyperOS being written to it while the files are chosen: unmounted for that, and left so)
	if (state.install && !state.install.over) return;
	if (state.afterWrite || state.screen !== "main" || CARD_OPEN.id === card.id) return;
	CARD_OPEN.id = card.id;
	CARD_OPEN.state = "opening";
	const done = () => { if (CARD_OPEN.id === card.id) { CARD_OPEN.state = "shut"; render(); } };
	// (opened: the next look has its volume, and what's on it)
	invoke("open_games", { card: card.id }).then(() => refresh(), () => {}).then(done);
}

// Why Add games can't be done on this card, or null if it can
function gamesBlocked(card) {
	if (!card) return null;
	const device = card.flash_drive ? card.handheld.device : card.device;
	if (!cardFor(device, state.device)) return otherDevice(card);
	if (!card.volume && !card.flash_drive) return CARD_OPEN.id === card.id && CARD_OPEN.state === "opening" ? tr("Opening the card…")
		: tr("This computer cannot open the card. Eject it, then insert it again.");
	if (!card.volume) return NOT_MOUNTED;
	return null;
}

// What the first page asks, by what the player calls it (the user, 2026-12-27: asked before the handheld and the card)
const WANTS = { fresh: tr("Install ZyperOS"), update: tr("Update ZyperOS"), games: tr("Add or manage games"), migrate: tr("Migrate from another system") };
// What is done to the card, from that answer: an update is copied over a handheld's Flash Drive where the card is in
// one. A migration's own steps say it (migration.js)
function defaultAction(card) {
	if (state.want === "update") return updatable(card) ? "drive" : "update";
	return state.want === "migrate" ? null : state.want;
}
function refreshAction(card) {
	state.action = defaultAction(card);
	if (state.boardFromRead && !stockNames()) setBoard(null);
}
// The first page's answer, or another one (Change)
function chooseWant(want) {
	if (state.want === want) return render();
	state.want = want;
	state.dark = false;
	state.eraseFor = null;
	window.zMig.migrate(want === "migrate");
	refreshAction(selected());
	render();
}
// On to adding files to a card this installer just did, whatever was asked for it: never the erase again. A
// migration's files go on being its own
function onlyAdd() {
	if (state.want !== "migrate") state.want = "games";
	state.action = "games";
}
// Why the card chosen can't have done to it what was asked, as problem() says it, or null. One with no ZyperOS is said
// in the box under the cards, with the way to install it (problems.js)
const noSystem = (card) => !!card && !card.device && !card.flash_drive && (state.want === "update" || state.want === "games");
function wantBlocked(card) {
	const warn = (text) => text ? { text, warn: true } : null;
	if (!card || !state.device || state.want === "migrate" || state.afterWrite) return null;
	if (noSystem(card)) return { text: "", warn: true };
	// (for another handheld: Zyper asks which, renderCardSay)
	if (otherHandheld(card) && (state.want !== "fresh" || state.cardKept !== cardKeptKey())) return { text: tr("Choose the handheld, or another card.") };
	if (state.want === "fresh") return card.flash_drive ? warn(tr("To install ZyperOS, insert the card in a card reader.")) : null;
	if (state.want === "update") return warn(updatable(card) ? driveBlocked(card) : updateBlocked(card));
	if (!gamesAble(card)) return warn(card.flash_drive ? FLASH_DRIVE : tr("This card has not been started in the handheld yet. Start the handheld with the card in it once, then add games."));
	const why = gamesBlocked(card);
	return why && why === tr("Opening the card…") ? { text: why, wait: true } : warn(why);
}

// The player's PICO-8: a zip checked and good
function pico8Ok() {
	return !!(state.pico8 && !state.pico8.refused && !state.pico8Checking);
}

// PortMaster for use without Wi-Fi asked for, on a device that runs ports
function pmWanted() {
	return state.portmaster && !!PORTS[state.device];
}

// "664 MB"
function pmSize() {
	return state.pmRelease ? size(state.pmRelease.bytes) : "";
}

// ---- PICO-8 and PortMaster on Add Files (Add games and files) ----------------

// Whether Add Files offers them: Add games onto a card in a reader (not a
// Flash Drive), and Add games now
function extrasHere() {
	if (gamesFirst()) return true;
	const card = selected();
	return state.action === "games" && !!card && !card.flash_drive;
}
// What is added, as the game table's rows show them: [{ key, ... }]
function extraRows() {
	if (!extrasHere()) return [];
	const out = [];
	if (state.pico8Checking || state.pico8) {
		const z = state.pico8;
		out.push({ key: "pico8", name: state.pico8Checking || (z.version ? p8(z.version) : z.name), sys: "PICO-8",
			kind: tr("Your zip"), ext: ".zip", bytes: z && z.bytes || 0,
			what: state.pico8Checking ? tr("Checking your PICO-8 zip") : z.refused || "",
			title: (z ? z.path : state.pico8Checking) + "\n" + tr("Into {folder}", { folder: "Bios/PICO-8" }), warn: !!(z && z.refused) });
	}
	if (state.portmaster && PORTS[state.device]) {
		const r = state.pmRelease;
		out.push({ key: "pm", name: r ? "PortMaster " + r.version : "PortMaster", sys: "Ports", kind: "Download", ext: "",
			bytes: r ? r.bytes : 0, what: r ? "" : state.pmError ? sentence(state.pmError) : tr("Looking for PortMaster on GitHub"),
			title: tr("PortMaster's full installer, from its GitHub") + "\n" + tr("Into {PM_FOLDER}, for use without Wi-Fi", { PM_FOLDER }), warn: !!state.pmError && !r });
	}
	return out;
}
// The player's PICO-8 zip and PortMaster, added, for the send
function pico8Sends() {
	return extrasHere() && pico8Ok();
}
function pmSends() {
	return extrasHere() && pmWanted() && !!state.pmRelease;
}
// Their bytes, for the space line
function extrasBytes() {
	return extraRows().reduce((n, x) => n + x.bytes, 0);
}
// Their links beside Add folders: "Add PICO-8" until added, then "PICO-8 ✓"
// (! while it can't go: a refused zip, PortMaster not found), a click then
// taking it off again; what it is on pointing at it
function renderExtraLinks() {
	const rows = extraRows();
	for (const [id, key, name] of [["games-pico8", "pico8", "PICO-8"], ["games-pm", "pm", "PortMaster"]]) {
		const b = $(id), x = rows.find((y) => y.key === key);
		b.classList.toggle("added", !!x);
		b.classList.toggle("warn", !!x && x.warn);
		// The sign first, in one place for every state, and what the card
		// has after the name, its two forms stacked: the link's width the
		// same added or not, so nothing beside it moves
		const m = document.createElement("span");
		m.className = "mark";
		m.textContent = !x ? "+" : x.warn ? "!" : x.what ? "…" : "✓";
		const card = gamesCard();
		const has = !card ? "" : key === "pico8" ? (typeof card.pico8 === "string" ? tr("{pico8} on the card", { pico8: card.pico8 }) : "")
			: card.portmaster ? tr("on the card") : "";
		b.replaceChildren(m, name);
		if (has) {
			const o = document.createElement("span");
			o.className = "on-card";
			for (const [t, on] of [[" · " + has, !x], [" · " + tr("replaces the card's"), !!x]]) {
				const v = document.createElement("span");
				v.textContent = t;
				if (!on) v.className = "off";
				o.append(v);
			}
			b.append(o);
		}
		b.title = !x ? (has ? tr("{name} {has}. Click to replace it.", { name, has }) : key === "pico8" ? tr("Add PICO-8 from its zip") : tr("Add PortMaster, for devices without Wi-Fi"))
			: x.warn ? tr("{name}: {sentence} Click to remove it.", { name: x.name, sentence: sentence(x.what) })
			: x.what ? x.what + "…" : (has ? tr("{name}, replacing the card's. Click to remove it.", { name: x.name + (x.bytes ? ", " + size(x.bytes) : "") }) : tr("{name}. Click to remove it.", { name: x.name + (x.bytes ? ", " + size(x.bytes) : "") }));
	}
}
// ---- the steps -------------------------------------------------------------

// Whether a step has anything to ask, for the choices made so far: the
// board for a device whose board is picked when a system is written; which
// ZyperOS when a system is written; Add Files and Compress for games
function applies(step, card) {
	const a = state.action;
	// How a new card is set up
	if (step === "setup") return a === "fresh";
	// Update over Flash Drive: the handheld's own channel, nothing else
	if (a === "drive") return ["action", "device", "card", "review"].includes(step);
	// The files' Review, after Add Files, Easy's and Advanced's alike: Add games' only one, and New Install's last
	// page (the erase, ZyperOS's, comes before Add Files)
	if (step === "summary") return a === "games" || gamesFirst();
	// Compression Settings is Advanced's: Easy has the switch and the slider (migration.js, ezDraw). On the way to Review
	// only with Compress files on; its links open it with the switch off too, and it stays while it is open
	if (step === "compress") {
		if (state.basic || a !== "games" && !gamesFirst()) return false;
		return state.step === "compress" || go.to === "compress" || window.zCompressOn() && compressible();
	}
	// Add games: the games, and how to compress those that can be
	if (a === "games") return ["action", "device", "card", "games"].includes(step);
	// New Install with games now: chosen while ZyperOS installs, and copied once it is on (one job)
	if (gamesFirst() && step === "games") return true;
	if (step === "games") return false;
	switch (step) {
	case "board": return !!(BOARDS[state.device] || PANELS[state.device]) && !!(state.boards[state.device] || []).length;
	case "source": return true;
	default: return true;
	}
}

// Whether anything chosen can be made smaller (all of it deselected on Compression Settings, the page stays, to select one
// again)
function compressible() {
	return pickedConvertible().length > 0 || avChanges() || avStays()
		|| (state.games.compressScan === state.games.scan && !!(state.games.compressIds || []).length);
}

// Add games now chosen for an erase: the games are chosen before the write
// and go on in the same job, the card read as erased (nothing on it)
// Each handheld's room ZyperOS takes on a card, from the last image seen
const SYSTEM_BYTES = "zyperos-installer.system-bytes.";

function gamesFirst() {
	return state.action === "fresh" && state.setup === "now";
}

// The card Add Files looks at: none for one about to be erased
function gamesCard() {
	return gamesFirst() ? null : selected();
}

function flow(card) {
	const f = FLOW.filter((s) => applies(s, card));
	// New Install with games now: Review (the erase) before Add Files, the
	// files chosen while ZyperOS installs
	if (gamesFirst() && f.includes("review") && f.includes("games")) {
		f.splice(f.indexOf("review"), 1);
		f.splice(f.indexOf("games"), 0, "review");
	}
	return f;
}

// ---- ZyperOS installed while the files are chosen -------------------------
// A New Install with games now: Erase and Install starts the write and goes
// on to Add Files (installFirst); the write goes on in the background, on
// its ring at the top left; Save to Card (copyFiles) opens the progress page,
// where ZyperOS has a panel above Compressing and Copying, and the copy
// waits for it. state.install: { card, device, release, how: write, check,
// done or failed, f (0 to 1), error, copy (Save to Card clicked), over }

// The write's phases, as one share of the whole: the image written, read
// back, then the games partition written and read back (writer.rs); with
// Verify data off, nothing read back
const INSTALL_PHASES = { reading: [0, 0], fetching: [0, 0], downloading: [0, 0], verifying: [0, 0], seed: [0, 0],
	writing: [0, 0.6], checking: [0.6, 0.8], formatting: [0.8, 1] };
const BEFORE_WRITE = { downloading: tr("Downloading ZyperOS"), verifying: tr("Checking the image"), reading: tr("Reading the image"),
	fetching: tr("Getting the graphics and Wi-Fi files"), seed: tr("Preparing ZyperOS") };
const INSTALL_PHASES_UNCHECKED = { ...INSTALL_PHASES, writing: [0, 0.75], checking: [0.75, 0.75], formatting: [0.75, 1] };
function installProgress(p) {
	const s = state.install;
	const [a, b] = (s.verify === false ? INSTALL_PHASES_UNCHECKED : INSTALL_PHASES)[p.phase];
	const part = p.total ? p.done / p.total : 0;
	s.f = Math.max(s.f, a + (b - a) * part);
	// (the time left measured from the first progress: the image's own
	// download and check before it count for nothing)
	if (s.f > 0 && !s.moving) s.moving = [Date.now(), s.f];
	s.part = p.total ? [p.done, p.total] : null;
	s.how = p.phase === "checking" || (p.phase === "formatting" && s.verify !== false && part >= 0.5) ? "check" : "write";
	if (p.phase === "writing" && p.total) s.bytes = [p.done, p.total];
	s.phase = p.phase;
	if (state.screen === "working" && s.copy) scenes.progress(s.f, p.phase === "writing" || p.phase === "checking" || p.phase === "formatting" ? p.done : 0, s.f);
	renderStatus();
	installPanel();
}

// The write ended: on to the copy if Save to Card was clicked, else the ring
// says so and the copy starts when it is
function installEnd(f) {
	const s = state.install;
	s.over = true;
	wroteCard(f);
	if (f.ok) { s.how = "done"; s.f = 1; }
	else { s.how = "failed"; s.error = f.cancelled ? tr("Stopped.") : sentence(f.message || tr("The card stopped answering.")); }
	if (s.copy && s.bytes) state.job.written = s.bytes[1];
	if (f.ok && s.copy) return installGoOn();
	// (Save to Card was clicked, so its page is up: the page a job ends on says it; Back is Review)
	if (s.copy) {
		if (state.queue) send.stop("failed");
		const job = { ...state.job, games: [] };
		endBack = installBack;
		state.finishedEject = null;
		renderStatus();
		installPanel();
		present(f, job, null, null, f.cancelled ? { title: tr("Stopped"), head: tr("ZyperOS is not installed"), what: tr("The card has no system on it now, and no files were copied.") }
			: { title: tr("Installing ZyperOS failed"), head: tr("The card is not ready to use"), what: tr("{error} No files were copied to it.", { error: s.error }) });
		return;
	}
	renderStatus();
	installPanel();
	render();
}

// The button that makes the SD card's changes, as the footer names it in this flow: Save to Card, Resume for a
// session taken up again, or with ZyperOS updated, Update Card
// An Update of a card that has the latest ZyperOS already, from the release: said, and it can still be made (an image file's
// version is not known)
const hasLatest = (card = selected()) => !!card && !card.flash_drive && state.source !== "file" && !!state.release && card.version === state.release;
const upToDate = (card = selected()) => state.action === "update" && !!card && state.source !== "file" && !!state.release && card.version === state.release;
const updateName = () => upToDate() ? tr("Update Again") : tr("Update Card");
function saveName() {
	return state.action === "update" ? updateName() : state.action === "drive" ? tr("Copy the Update")
		: state.action === "games" && state.session.resume ? tr("Resume") : tr("Save to Card");
}
// A New Install whose Review has nothing to copy or change: its last button only finishes
const saveNothing = () => state.install && !reviewNeed() && !cardStage.length && !soundWaits();
// A note about when a change is made carries SAVE ("…deleted at SAVE") or CLICK ("Nothing is copied until CLICK").
// Where the footer's button is the one that makes the changes (Review), they're that button made small, a chip
// (.btn-ref) with its name as the footer shows it: SAVE the chip, CLICK "you click" and the chip. Before it, a chip
// would send people looking for a button that isn't on the page (the user, 2026-12-21), so they're the track's last
// step: "the Add step" (Install, Copy, Update, as the track names it). Each is drawn in a span of its own
// (.save-ref), drawn again by chipsSync whenever the footer's button or the flow changes
const SAVE = "\u27e6save\u27e7", CLICK = "\u27e6click\u27e7";
const MARKS = /(\u27e6save\u27e7|\u27e6click\u27e7)/;
// where the changes are made: the footer's button there, or the step ahead
const saveAt = { here: false, name: tr("Save to Card") };
const stepAhead = () => tr("the {writeName} step", { writeName: writeName() });
function saveRefFill(e) {
	const k = (saveAt.here ? saveAt.name : stepAhead()) + "|" + e.dataset.save;
	if (e.dataset.k === k) return;
	e.dataset.k = k;
	if (!saveAt.here) { e.textContent = stepAhead(); return; }
	const chip = h("span", { class: "btn-ref", text: saveAt.name });
	if (e.dataset.save === "click") e.replaceChildren(...trKids("you click {button}", { button: chip })); else e.replaceChildren(chip);
}
function chipped(s) {
	return s.split(MARKS).filter((part) => part).map((part) => {
		if (part !== SAVE && part !== CLICK) return part;
		const e = h("span", { class: "save-ref", "data-save": part === CLICK ? "click" : "at" });
		saveRefFill(e);
		return e;
	});
}
const hasMarks = (s) => typeof s === "string" && MARKS.test(s);
// A chip clicked: the control it names glows, brought into view first where it's out of it (the user, 2026-12-21).
// The control: the chip's data-ref, else the button on the page with the chip's words. The glow eases in on the
// shared spring, pulses twice, and eases out
const REF_SPRING = (() => { const z = 0.6, wn = 8.5, wd = wn * Math.sqrt(1 - z * z), pts = []; for (let i = 0; i <= 60; i++) { const t = i / 60; pts.push((1 - Math.exp(-z * wn * t) * (Math.cos(wd * t) + (z * wn / wd) * Math.sin(wd * t))).toFixed(4)); } pts[60] = "1"; return sampledEase(pts.join(", ")); })();
// Something a click opened (a Why?, a section, a list) that ends out of its scroller's view: scrolled the least that
// shows it, never so far that the line clicked leaves the top (the user, 2026-12-21: as most apps do). Followed a
// frame at a time while it grows, so the scroll rides the opening's own spring (an opening can start a frame or two
// after the click, drawn by render). It stops once nothing is animating, or at the player's own scroll, click or key
let opening = null;
const openedStop = () => opening?.stop();
function showOpened(t) {
	opening?.stop();
	const anc = [];
	for (let e = t; e && e !== document.body; e = e.parentElement) anc.push([e, e.getBoundingClientRect().height]);
	// (what's moving in the scrolling part the click was in: the cue's arrow and the footer's marquee play on and on
	// outside it, and counted, kept this watching until a picker's folders filled the page, which then scrolled)
	const area = anc.map(([e]) => e).find((e) => /auto|scroll/.test(getComputedStyle(e).overflowY)) || document.body;
	const busy = () => document.getAnimations().some((a) => a.playState === "running" && a.effect && isFinite(a.effect.getComputedTiming().endTime)
		&& a.effect.target && area.contains(a.effect.target));
	const sysTag = t.closest("[data-cz-sys]")?.dataset.czSys;
	let quiet = 0, raf = 0;
	const stop = () => { cancelAnimationFrame(raf); for (const k of ["wheel", "pointerdown", "keydown"]) removeEventListener(k, stop, true); if (opening && opening.stop === stop) opening = null; };
	const frame = () => {
		if (window.zRiding && window.zRiding()) return stop();
		quiet = busy() ? 0 : quiet + 1;
		const grew = anc.find(([e, h0]) => e.isConnected && e.getBoundingClientRect().height > h0 + 4);
		if (grew) {
			let sc = grew[0].parentElement;
			while (sc && sc !== document.body) { const o = getComputedStyle(sc).overflowY; if ((o === "auto" || o === "scroll") && sc.scrollHeight > sc.clientHeight + 1) break; sc = sc.parentElement; }
			if (sc && sc !== document.body) {
				const own = t.matches("[data-imp-change]") && sc.querySelector(".imp-src-box"), r = (own || grew[0]).getBoundingClientRect(), view = sc.getBoundingClientRect(), v = { top: view.top, bottom: view.bottom };
				for (const p of sc.querySelectorAll(".cz-pin, .compress-end")) { const b = p.getBoundingClientRect(); if (!b.height) continue; if (p.matches(".cz-pin")) v.top = Math.max(v.top, b.bottom); else v.bottom = Math.min(v.bottom, b.top); }
				const line = ((t.isConnected ? t : sysTag && sc.querySelector('.cz-sys[data-cz-sys="' + sysTag + '"]')) || own || grew[0]).getBoundingClientRect();
				const by = Math.min(r.bottom - v.bottom + 8, line.top - v.top - 8, sc.scrollHeight - sc.clientHeight - sc.scrollTop);
				if (by >= 0.5) sc.scrollTop += by;
			}
		}
		// (two quiet frames: what render starts after the click has had its chance to begin)
		if (quiet >= 3) return stop();
		raf = requestAnimationFrame(frame);
	};
	opening = { stop };
	for (const k of ["wheel", "pointerdown", "keydown"]) addEventListener(k, stop, true);
	raf = requestAnimationFrame(frame);
}
document.addEventListener("click", (e) => {
	const t = e.target.closest && e.target.closest("button, summary, [role=button], label, .gt-sys, .av-item, [data-fold]");
	if (t && t.closest("#wf")) opening?.stop();
	else if (t && !t.closest("#bottom, #track, .cu-veil")) showOpened(t);
}, true);
function refTarget(chip) {
	const seen = (e) => !!e.offsetParent && !e.closest(".btn-ref, .btn-ref-toggle");
	if (chip.dataset.ref) return [...document.querySelectorAll(chip.dataset.ref)].find(seen) || null;
	const words = chip.textContent.trim();
	return [...document.querySelectorAll("button, a, [role=button], [role=tab]")].find((e) => seen(e) && e.textContent.trim() === words) || null;
}
// how strong: the ring's width and the inner light's reach (px), the light's and the tint's strength (%)
const REF_GLOW = { ring: 3, reach: 30, light: 60, tint: 28 };
function refGlow(el) {
	for (const a of el.getAnimations().filter((x) => x.id === "ref-glow")) a.cancel();
	const r = el.getBoundingClientRect();
	if (r.top < 0 || r.bottom > innerHeight) el.scrollIntoView({ block: "nearest", behavior: "smooth" });
	const accent = getComputedStyle(document.documentElement).getPropertyValue("--accent").trim() || "#c8f560";
	const cs = getComputedStyle(el), base = cs.boxShadow, bg = cs.backgroundColor;
	const g = REF_GLOW;
	// a control filled with the accent (Next, Add Folders…) hides an accent glow: there the ring is its own text's
	// color, a light spreads around it, and it brightens
	const probe = document.createElement("i");
	probe.style.color = accent; document.body.append(probe);
	// (an enabled green button counts even while its color is still easing in)
	const filled = getComputedStyle(probe).color === bg || el.matches(".go:not(:disabled):not(.erase)");
	probe.remove();
	const ink = cs.color;
	// (else drawn inside the control, with a tint over it: a row's cells clip what's drawn outside theirs)
	const glow = filled
		? (k) => ({ boxShadow: (base && base !== "none" ? "inset 0 0 0 " + (g.ring * k * 0.7) + "px color-mix(in srgb, " + ink + " 70%, transparent), 0 0 " + (g.reach * k * 0.6) + "px " + (g.reach * k / 7) + "px color-mix(in srgb, " + accent + " " + g.light + "%, transparent), " + base : "inset 0 0 0 " + (g.ring * k * 0.7) + "px color-mix(in srgb, " + ink + " 70%, transparent), 0 0 " + (g.reach * k * 0.6) + "px " + (g.reach * k / 7) + "px color-mix(in srgb, " + accent + " " + g.light + "%, transparent)"), filter: `brightness(${1 + 0.18 * k})` })
		: (k) => ({
			boxShadow: (base && base !== "none" ? "inset 0 0 0 " + (g.ring * k) + "px " + accent + ", inset 0 0 " + (g.reach * k) + "px " + (g.reach * k / 4) + "px color-mix(in srgb, " + accent + " " + g.light + "%, transparent), " + base : "inset 0 0 0 " + (g.ring * k) + "px " + accent + ", inset 0 0 " + (g.reach * k) + "px " + (g.reach * k / 4) + "px color-mix(in srgb, " + accent + " " + g.light + "%, transparent)"),
			backgroundColor: (bg === "rgba(0, 0, 0, 0)" ? "color-mix(in srgb, " + accent + " " + (g.tint * k) + "%, transparent)" : "color-mix(in srgb, " + accent + " " + (g.tint * k) + "%, " + bg + ")") });
	const rest = filled ? { boxShadow: base, filter: cs.filter } : { boxShadow: base, backgroundColor: bg };
	const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
	const frames = still
		? [rest, { ...glow(1), offset: 0.3 }, { ...glow(1), offset: 0.7 }, rest]
		: [{ ...rest, easing: REF_SPRING }, { ...glow(1), offset: 0.22, easing: "ease-in-out" }, { ...glow(0.55), offset: 0.42, easing: "ease-in-out" },
			{ ...glow(1), offset: 0.62, easing: "ease-in-out" }, { ...glow(0.55), offset: 0.8, easing: "ease-in-out" }, rest];
	el.animate(frames, { duration: still ? 900 : 1900, id: "ref-glow" });
}
document.addEventListener("click", (e) => {
	const chip = e.target.closest && e.target.closest(".btn-ref, .btn-ref-toggle");
	if (!chip) return;
	const el = refTarget(chip);
	if (!el) return;
	e.preventDefault();
	e.stopPropagation();
	refGlow(el);
}, true);
// ---- the pointer: the eye drawn to what's next ----------------------------
// (the user, 2026-12-21) A small arrow bobs toward the one thing the page waits for: what fixes a page that's too
// full (Systems), Add Folders… while there are no games, Done when it's finished, else Next once it's on. Nothing
// while the page waits on a pick among equals (an arrow on one would read as a recommendation), never on Erase
// and Install, and nothing while a dialog or menu is open. It repeats until anything's clicked, typed or scrolled,
// then waits a quiet spell and starts again; clicking the control itself ends it there. A new page's (or a newly
// turned-on) control is shown at once, the quiet spell or not: the click that brought it is what it answers. It sits below the control,
// as a tooltip does; above, left or right only where there's no room below or it would cover something
const CUE = { gap: 2500, quiet: 10000, size: 14, off: 10, bob: 4, play: 2200 };
function cueTarget() {
	const shown = (e) => {
		if (!e || !e.getClientRects().length || e.closest("[hidden], [inert], .gone")) return false;
		const r = e.getBoundingClientRect();
		return r.width > 0 && r.bottom > 0 && r.top < innerHeight && r.right > 0 && r.left < innerWidth;
	};
	const any = (sel) => [...document.querySelectorAll(sel)].find(shown) || null;
	if (any('[aria-modal="true"], .menu, .add-menu, .src-pop')) return null;
	if (any(".pb.stop .pb-f")) return any(".pb.stop .pb-f");
	const add = any(".go[data-sx-add], .go[data-mk-add]");
	if (add) return add;
	// Finished: Eject Card first, while the card can come out (green), then Done
	const end = any("#fin [data-eject].go:not(:disabled)") || any("#fin .fin-foot .go");
	if (end) return end;
	const next = $("next");
	return shown(next) && !next.disabled && !next.classList.contains("erase") && !next.classList.contains("dl") ? next : null;
}
const cue = { el: null, used: false, fresh: false, timer: 0, quietTill: 0, arrow: null, kick: 0 };
// what the arrow would cover at a point: a control, a picture, or words, not a panel's background
const covers = (x, y) => document.elementsFromPoint(x, y).some((e) => e !== cue.arrow && !cue.arrow.contains(e)
	&& (e.matches("button, a, input, select, textarea, label, img, svg, canvas, video")
		|| [...e.childNodes].some((n) => n.nodeType === 3 && n.textContent.trim())));
function cuePlay(el) {
	const r = el.getBoundingClientRect(), s = CUE.size, o = CUE.off;
	const at = { below: [r.left + r.width / 2 - s / 2, r.bottom + o, 0, -1, 0], above: [r.left + r.width / 2 - s / 2, r.top - o - s, 0, 1, 180],
		left: [r.left - o - s, r.top + r.height / 2 - s / 2, 1, 0, 90], right: [r.right + o, r.top + r.height / 2 - s / 2, -1, 0, -90] };
	if (!cue.arrow) {
		const t = document.createElement("template");
		t.innerHTML = '<span class="cue-arrow" aria-hidden="true"><svg viewBox="0 0 14 14"><path d="M7 2.5 12.5 11h-11z"/></svg></span>';
		cue.arrow = t.content.firstChild;
		document.body.append(cue.arrow);
	}
	const fits = ([x, y]) => x >= 0 && y >= 0 && x + s <= innerWidth && y + s <= innerHeight
		&& ![[x, y], [x + s, y], [x, y + s], [x + s, y + s], [x + s / 2, y + s / 2]].some(([px, py]) => covers(px, py));
	cue.arrow.hidden = true; // (not counted as covering anything while it's measured)
	const side = ["below", "above", "left", "right"].find((k) => fits(at[k])) || "below";
	cue.arrow.hidden = false;
	const [x, y, dx, dy, turn] = at[side];
	Object.assign(cue.arrow.style, { left: x + "px", top: y + "px", width: s + "px", height: s + "px", rotate: turn + "deg" });
	const go = (k) => `${dx * k}px ${dy * k}px`;
	const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
	cue.arrow.animate(still
		? [{ opacity: 0 }, { opacity: 1, offset: 0.2 }, { opacity: 1, offset: 0.8 }, { opacity: 0 }]
		: [{ opacity: 0, translate: go(-8) }, { opacity: 1, translate: go(0), offset: 0.15 }, { translate: go(CUE.bob), offset: 0.3 }, { translate: go(0), offset: 0.45 },
			{ translate: go(CUE.bob), offset: 0.6 }, { opacity: 1, translate: go(0), offset: 0.8 }, { opacity: 0, translate: go(0) }],
	{ duration: CUE.play, easing: "ease-in-out", id: "cue" });
	// Next's own arrow slides ahead with it
	const chev = el === $("next") && !still && el.querySelector("svg.chev");
	if (chev) chev.animate([{ translate: "0 0" }, { translate: "4px 0", offset: 0.25 }, { translate: "0 0", offset: 0.5 }, { translate: "4px 0", offset: 0.75 }, { translate: "0 0" }],
		{ duration: 1200, easing: "ease-in-out", id: "cue" });
}
function cueStop() {
	clearTimeout(cue.timer);
	for (const a of document.getAnimations()) if (a.id === "cue") a.cancel();
}
// the next play: now, or once the quiet spell's out; after whatever's moving on the page has settled, so the arrow
// lands where the control comes to rest
function cueLater(wait) {
	clearTimeout(cue.timer);
	cue.timer = setTimeout(async () => {
		const quiet = cue.quietTill - performance.now();
		if (quiet > 0 && !cue.fresh) return cueLater(quiet);
		const moving = document.getAnimations().filter((a) => a.id !== "cue" && a.playState === "running" && isFinite(a.effect?.getComputedTiming().endTime));
		if (moving.length) { await Promise.allSettled(moving.map((a) => a.finished)); return cueLater(0); }
		const el = cueTarget();
		if (el !== cue.el) { cue.el = el; cue.used = false; cue.fresh = true; }
		if (!el || cue.used) return;
		cuePlay(el);
		cue.fresh = false;
		cueLater(CUE.play + CUE.gap);
	}, Math.max(0, wait));
}
// what's pointed at, checked whenever the page changes (once a frame at most)
function cueCheck() {
	if (cue.kick) return;
	cue.kick = requestAnimationFrame(() => {
		cue.kick = 0;
		const el = cueTarget();
		keyDraw();
		if (el === cue.el) return;
		cueStop();
		cue.el = el; cue.used = false; cue.fresh = true;
		if (el) cueLater(0);
	});
}
// ---- Return presses what the pointer shows (the user, 2026-12-21): the default button, as in macOS dialogs and
// installers. Not from a text field, a menu or a control with the keyboard (they keep their own Return), and never
// the button that writes the card. With the keyboard in use it has a ring, and the marquee says so; mouse users aren't
// told about keys
const kb = { on: false, el: null };
const WRITES = new Set(["review", "summary", "imp-review"]);
function keyTarget() {
	const t = cueTarget();
	return t && !(t.id === "next" && state.screen === "main" && WRITES.has(state.step)) ? t : null;
}
function keyDraw() {
	const t = kb.on ? keyTarget() : null;
	if (kb.el !== t) { if (kb.el) kb.el.classList.remove("kb-ring"); if (t) t.classList.add("kb-ring"); kb.el = t; }
	const say = $("note-key");
	const name = t ? (t.textContent || "").trim() : "";
	const key = name ? tr("Press Return for {name}", { name }) : "";
	if (say.dataset.key !== key) {
		say.dataset.key = key;
		const ref = t ? (t.id ? "#" + t.id : t.matches("[data-mk-add]") ? ".go[data-mk-add]" : t.matches("[data-sx-add]") ? ".go[data-sx-add]" : "") : "";
		if (key) say.replaceChildren(...trKids("Press {key} for {name}", { key: Object.assign(document.createElement("kbd"), { textContent: tr("Return") }), name:
			Object.assign(document.createElement("span"), { className: "btn-ref", textContent: name }) }));
		else say.replaceChildren();
		if (ref) say.querySelector(".btn-ref").dataset.ref = ref;
	}
}
document.addEventListener("keydown", (e) => {
	if (e.key === "Tab") { kb.on = true; return keyDraw(); }
	if (e.key !== "Enter" || e.repeat || e.altKey || e.ctrlKey || e.metaKey || e.shiftKey || e.defaultPrevented || e.isComposing) return;
	if (e.target.closest && e.target.closest('input, textarea, select, button, a, summary, label, [contenteditable], [role="button"], [role="radio"], [role="checkbox"], [role="switch"], [role="tab"], [role="option"], [role="menuitem"]')) return;
	const t = keyTarget();
	if (!t) return;
	e.preventDefault();
	kb.on = true;
	t.click();
	keyDraw();
});
document.addEventListener("pointerdown", () => { if (kb.on) { kb.on = false; keyDraw(); } }, true);
new MutationObserver((list) => { if (!cue.kick && list.some((m) => !(cue.arrow && cue.arrow.contains(m.target)) && pageChange(m))) cueCheck(); })
	.observe(document.body, { subtree: true, childList: true, attributes: true, attributeOldValue: true, attributeFilter: ["hidden", "disabled", "class", "inert", "aria-modal"] });
addEventListener("resize", cueCheck);
// anything done: the pointer goes quiet; the control itself clicked: it's done there
for (const type of ["pointerdown", "keydown", "wheel"]) addEventListener(type, (e) => {
	if (type === "pointerdown" && cue.el && cue.el.contains(e.target)) cue.used = true;
	cue.quietTill = performance.now() + CUE.quiet;
	cue.fresh = false;
	cueStop();
	if (cue.el && !cue.used) cueLater(CUE.quiet);
}, { capture: true, passive: true });
// A note's words into an element (sayText); a tooltip or label, which can't hold a chip, with the name in quotes
function sayText(e, s) { if (hasMarks(s)) e.replaceChildren(...chipped(s)); else e.textContent = s; }
const plainSave = (s) => !hasMarks(s) ? s : s.split(MARKS).map((part) => part === SAVE ? (saveAt.here ? "'" + saveAt.name + "'" : stepAhead())
	: part === CLICK ? (saveAt.here ? tr("you click '{name}'", { name: saveAt.name }) : stepAhead()) : part).join("");
function chipsSync() { for (const e of document.querySelectorAll(".save-ref")) saveRefFill(e); }

// What the card has to stay in for, by name, never only "it" (the user, 2026-12-27)
function keepIn() {
	const j = state.screen === "main" ? { action: state.action, gamesNow: gamesFirst() } : state.job || {};
	return (window.zMig.twoIn() ? (j.action === "update" ? tr("Keep both cards plugged in until ZyperOS has been updated.") : (j.action === "fresh" && !j.gamesNow ? tr("Keep both cards plugged in until ZyperOS has been installed.") : tr("Keep both cards plugged in until the file copy has completed."))) : (j.action === "update" ? tr("Keep the card plugged in until ZyperOS has been updated.") : (j.action === "fresh" && !j.gamesNow ? tr("Keep the card plugged in until ZyperOS has been installed.") : tr("Keep the card plugged in until the file copy has completed."))));
}

// Update Card, and Update Again: asked first, with the version on the card and the one written over it. Nothing is written
// before its button is clicked
function updateAsk(card) {
	updateAskShut();
	const file = state.source === "file" && state.image, on = card.version ? tr("ZyperOS {version}", { version: card.version }) : "ZyperOS";
	const to = file ? state.image.name : tr("ZyperOS {release}", { release: state.release }) + (upToDate(card) ? " " + tr("(same version)") : "");
	const trs = (a, b) => h("tr", null, h("th", { text: a }), h("td", { text: b }));
	const cancel = h("button", { type: "button", text: tr("Cancel"), onclick: () => { sfx("back"); updateAskShut(); } });
	const go = h("button", { type: "button", class: "go", text: updateName(), onclick: () => { sfx("next"); updateAskShut(); begin(); } });
	const box = h("div", { class: "cu-card sa-card", role: "dialog", "aria-modal": "true", "aria-label": tr("Update ZyperOS on this card?") },
		h("div", { class: "cu-top" }, h("b", { text: tr("Update ZyperOS on this card?") })),
		h("table", { class: "s-facts sa-table" }, h("tbody", null, trs(tr("Card"), cardFull(card) + " · " + cardGB(card.size_bytes)), trs(tr("On it now"), on), trs(tr("Updates to"), to))),
		h("p", { class: "sa-lead", text: tr("The ZyperOS system on the card is replaced. Games, music and saves are kept.") }),
		h("p", { class: "sa-lead", text: keepIn() }),
		h("div", { class: "sa-acts" }, cancel, go));
	const u = updateAsk;
	u.card = card.id;
	u.el = h("div", { class: "cu-veil sa-veil", onclick: (e) => { if (e.target === u.el) updateAskShut(); } }, box);
	u.key = (e) => { if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); updateAskShut(); } };
	document.addEventListener("keydown", u.key, true);
	document.body.append(u.el);
	if (!matchMedia("(prefers-reduced-motion: reduce)").matches) {
		u.el.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200 });
		box.animate([{ transform: "scale(.96)" }, { transform: "none" }], { duration: 420, easing: REF_SPRING });
	}
	cancel.focus();
}
function updateAskShut() {
	const u = updateAsk;
	if (u.key) document.removeEventListener("keydown", u.key, true);
	u.el?.remove();
	u.el = u.key = null;
}

// What a copy takes beside its games, and what its last page says of them:
// the BIOS files, those still missing, a migration's files, and the games
// compressed on the way
function goesWith(c, picks) {
	c.bios = biosPicks();
	c.biosLeft = biosLeftSaid();
	c.migItems = (migrationSend() || { items: [] }).items.length;
	c.made = !state.games.compress ? 0 : picks.filter((p) => (p.make === "hive" || p.make === "chd" || p.make === "zip" || p.make === "unpack") && !p.reuse).length;
}

// Save to Card: what was chosen, checked as Add games checks it, and the
// progress page; compressing starts at once, the copy once ZyperOS is on
async function copyFiles() {
	const s = state.install;
	if (!s || s.copy || s.how === "failed") return;
	const card = s.card;
	const c = planFor(card);
	let picks = [];
	if (c.games.length) {
		picks = await askGames(card, c, null);
		if (!picks) return;
	}
	goesWith(c, picks);
	// (the Migration Assistant's files are something too, migration.js)
	const nothing = !picks.length && !c.bios.length && !c.gamesPico8 && !c.gamesPm && !(c.audio || []).length && !migrationSend();
	state.games.lastPicks = picks;
	if (picks.length) sessionMark(true);
	state.lastFlow = flow(card);
	state.job = { ...c, card, action: "fresh", gamesNow: true, picks, local: false, wrote: false, copied: false, pmCopied: false,
		phase: null, samples: [], release: s.release, started: s.started, skipped: nothing, verify: s.verify };
	s.copy = true;
	state.games.copied = null;
	state.avDone = 0;
	if (picks.length) queueStart(c); else { state.queue = null; state.lanes = null; $("lanes").hidden = true; }
	$("working").classList.toggle("games", picks.length > 0);
	$("working").classList.add("install");
	$("working-title").textContent = tr("New Install");
	$("working-card").textContent = cardFull(card) + " · " + cardGB(card.size_bytes) + " · " + tr("for {THE}", { THE: THE[c.device] });
	$("phase").textContent = "";
	$("detail").textContent = "";
	sceneStop();
	// (Copying's scene there while it waits, as the design has it; the copy
	// starts it again when it begins)
	if (picks.length) send.start(picks.length);
	$("cancel").disabled = false;
	show("working");
	installPanel();
	renderStatus();
	// Compressing starts at once (what Compress now made is taken as it is)
	if (picks.some((p) => p.make !== "same")) aheadSend(picks, c.keepDir);
	if (s.how === "done") installGoOn();
}

// ZyperOS on, Save to Card clicked: the files go on (chainGames), or with
// none chosen, the finished page
function installGoOn() {
	installPanel();
	const job = state.job;
	if (job.skipped) {
		state.afterWrite = false;
		return finish({ ok: true, cancelled: false, message: "" });
	}
	chainGames();
}

// Back to Review after the write failed: nothing was copied, the choices
// stay, compressing goes on (on its ring) and what it makes is kept; the
// card read again, the erase's checkbox cleared
function installBack() {
	state.install = null;
	state.job = null;
	state.chain = null;
	state.queue = null;
	state.lanes = null;
	$("lanes").hidden = true;
	$("working").classList.remove("install", "install-wait", "games");
	sceneHome();
	sceneStop();
	show("main");
	go("review");
	// ZyperOS's download, given back by the failed write: asked for again,
	// ready at once
	state.prefetchFor = null;
	prefetchSync();
	renderStatus();
	refresh();
}

// The ZyperOS panel on the progress page, and Copying held for it
// A box whose height changes glides there on the shared spring, never jumps: the ZyperOS panel
// losing its figures' line once installed, its scene fitted shorter when the copy panel comes
function glideHeights(els, done) {
	const last = new Map();
	const ro = new ResizeObserver((list) => {
		for (const e of list) {
			const el = e.target;
			if (el.getAnimations().some((x) => x.id === "glide-h" && x.playState === "running")) continue;
			const h = el.getBoundingClientRect().height, was = last.get(el);
			last.set(el, h);
			// (not from or to hidden, nor a pixel's change, nor with motion reduced)
			if (!was || !h || Math.abs(was - h) < 2 || matchMedia("(prefers-reduced-motion: reduce)").matches) continue;
			const a = el.animate([{ height: was + "px", overflow: "clip" }, { height: h + "px", overflow: "clip" }],
				{ duration: 420, easing: getComputedStyle(document.documentElement).getPropertyValue("--mk-spring").trim() || "ease-out" });
			a.id = "glide-h";
			a.finished.then(() => { last.set(el, el.getBoundingClientRect().height); if (done) done(); }, () => {});
		}
	});
	for (const el of els) ro.observe(el);
}
glideHeights([$("zy-lane")]);
// A box that glides to the height of what's in it, its inner box watched at its own height: watching the box itself
// as it glides, its own animation resized it within the frame (a ResizeObserver loop, 2026-12-21)
function glideTo(outer, inner) {
	let last = 0;
	new ResizeObserver(() => {
		const h = inner.getBoundingClientRect().height, was = last;
		last = h;
		if (!was || !h || Math.abs(was - h) < 2 || matchMedia("(prefers-reduced-motion: reduce)").matches) return;
		const from = outer.getAnimations().some((x) => x.id === "glide-to" && x.playState === "running") ? outer.getBoundingClientRect().height : was;
		for (const a of outer.getAnimations()) if (a.id === "glide-to") a.cancel();
		// (clip, not hidden: hidden makes the box a formatting context of its own, so the first line's top margin stops
		// collapsing through it while it glides, and that line dropped 4px, then jumped back as the glide ended)
		const a = outer.animate([{ height: from + "px", overflow: "clip" }, { height: h + "px", overflow: "clip" }], { duration: 420, easing: REF_SPRING });
		a.id = "glide-to";
	}).observe(inner);
}
// Compression Settings' panes: a tab, or the switch, changing them
glideTo($("cz-panes"), $("cz-panes-in"));

function installPanel() {
	const s = state.install;
	const on = !!s && s.copy && state.screen === "working";
	$("zy-lane").hidden = !on;
	if (!on) return;
	const failed = s.how === "failed", done = s.how === "done";
	// (until ZyperOS is on, the panel is the page's only progress: the old
	// page's lines and bar wait; after, a copy with no games uses them)
	$("working").classList.toggle("install-wait", !done);
	const pct = Math.round(s.f * 100) + "%";
	const set = (id, t) => { if ($(id).textContent !== t) $(id).textContent = t; };
	set("zy-release", s.release ? String(s.release).replace(/^v/, "") : "");
	// (the step it is on, by its own name: the image written, then read back,
	// then the games partition made)
	const step = s.phase === "formatting" ? tr("Making the games partition") : s.phase === "checking" ? tr("Verifying data")
		: s.phase && s.phase !== "writing" ? WORDS[s.phase][0] : tr("Installing ZyperOS");
	set("zy-now", failed ? tr("Installing ZyperOS failed: {error}. Nothing was copied to it.", { error: s.error.replace(/\.$/, "") })
		: done ? tr("Installed ✓") : step + " · " + pct);
	$("zy-now").classList.toggle("warn", failed);
	// (its figures' line kept only while there are figures to come)
	$("zy-lane").classList.toggle("over", failed || done);
	$("zy-bar").style.width = (failed ? 0 : s.f * 100) + "%";
	// (its MB where the step has them, the time so far, and about how long is
	// left of the whole, from how fast it has gone since it began to move)
	const mb = ["writing", "checking"].includes(s.phase) && s.part ? tr("{MB} of {MB2} MB", { MB: MB(s.part[0]), MB2: MB(s.part[1]) }) : "";
	const m = s.moving, left = m && s.f > m[1] ? (Date.now() - m[0]) / 1000 * (1 - s.f) / (s.f - m[1]) : NaN;
	set("zy-figs", failed || done ? "" : [mb, sofar((Date.now() - s.started) / 1000)].filter(Boolean).join(" · ") + eta(left));
	// The counters and Zyper's scenes for the install's phase (play.js): bones while it's written, the hydrant while
	// it's read back, the sock while the games partition is made; the counters stay once it's over
	const lane = $("scene-lane");
	if (lane.parentElement !== $("zy-lane")) { $("zy-lane").prepend(lane); }
	if (!failed && !(done && scenes.on)) scenes.start(WORK_SCENE[s.phase || "writing"]);
	if (failed || done) scenes.finish();
	// Copying waits for ZyperOS: no bars, nothing copied
	const held = !done;
	$("lane-copy").classList.toggle("held", held);
	if (held && state.queue) {
		set("copy-now", failed ? tr("Not copied") : tr("Waiting for ZyperOS"));
		set("copy-count", trn(state.queue.length, "0 of {queue} game{avCount}", "0 of {queue} games{avCount}", { queue: state.queue.length.toLocaleString(), avCount: avCount() }));
	}
	// Failed: Review where Back sits, in place of Pause and Stop
	document.querySelector("#work-ctl .work-buttons").hidden = failed;
	renderFoot();
}

// Zyper's scene strip, back above the old install page's bar once the
// ZyperOS panel is done with it
function sceneHome() {
	const lane = $("scene-lane");
	if (lane.parentElement !== $("working")) $("steps").after(lane);
}

// ---- compressing ahead: Compress now, and the games of a New Install ------
// The list given to the back end (compress_ahead) whenever it changes; its
// progress on its ring at the top left ("ahead" events: state.ahead)
// The folder's first use since the installer opened, or since a send that
// emptied it, empties it first
let aheadFresh = true;
let aheadKey = "";
function aheadSend(picks, keep) {
	// (every game, in the copy's order, so the back end's numbers for them
	// are the progress page's; those copied as they are, it skips)
	const any = picks.some((p) => p.make !== "same");
	const list = any ? picks.map((p) => ({ id: p.id, tag: p.tag, make: p.make, preset: p.preset })) : [];
	const key = JSON.stringify([list, keep || null]);
	if (key === aheadKey) return;
	aheadKey = key;
	const fresh = aheadFresh && !(state.session.resume && state.session.resume.carry);
	if (any) { aheadFresh = false; state.aheadUsed = true; }
	else state.ahead = null;
	invoke("compress_ahead", { games: list, scan: state.games.scan ? state.games.scan.id : null, keep: keep || null, fresh })
		.catch((e) => { state.ahead = { error: String(e) }; renderStatus(); });
	renderStatus();
}

// Compress now: the selected games to compress, made from now on with the
// Compression Settings page's choices, until it's switched off
function aheadSync() {
	if (!state.compressNow || state.screen !== "main") return;
	avAheadSend(avPicks().filter((p) => p.to || p.fit).map(avSend));
	if (!state.games.scan) return;
	const plan = gamesPlan();
	aheadSend(plan.games || [], plan.keepDir);
}
// Its audio and video (compress_ahead_av), made into the cache the copy
// takes them from; its progress on the same ring ("ahead-av" events)
let avAheadKey = "[]";
function avAheadSend(list) {
	const key = JSON.stringify(list);
	if (key === avAheadKey) return;
	avAheadKey = key;
	if (!list.length) state.aheadAv = null;
	invoke("compress_ahead_av", { av: list }).catch((e) => { state.aheadAv = { error: String(e) }; renderStatus(); });
	renderStatus();
}

// What keeps a step from being complete, as the note under it says it
// ({text, warn}); null when it is
function problem(step, card) {
	switch (step) {
	case "device":
		// (nothing said before one is chosen: the footer names the pick)
		return state.device ? null : { text: "" };
	case "card":
		if (state.session.resume && state.session.resume.stage === "card") return { text: tr("Waiting for the card from your last session.") };
		if (!card && inPlace()) return { text: isStock(inPlace()) && !stockAgreed(inPlace()) ? tr("This is the card your handheld came with, which is only read. Take it out, and insert the card for ZyperOS.")
			: state.step !== "card" && state.screen === "main" ? "" /* (the box at the top says it, problems.js) */ : state.cardLeft ? tr("The card was taken out. Choose it again.")
			: tr("This is not the card you chose. Choose the card again."), warn: true };
		if (!card && state.cardId) return { text: state.step !== "card" && state.screen === "main" ? "" : tr("The card is not there anymore. Insert it again, or choose another."), warn: true };
		if (!state.cards.some((c) => !cardLeftOut(c) && !c.fixed)) return state.listed ? { text: state.step === "card" ? "" /* (the page says it) */ : tr("Insert a card in this computer.") } : { text: tr("Looking for cards."), wait: true };
		// A handheld's Flash Drive and no card that can be chosen: the card
		// itself has to go in a reader
		if (!card && !state.cards.some(choosable) && state.cards.some((c) => c.flash_drive))
			return { text: tr("Insert the card in a card reader.") };
		if (!card) return { text: state.step === "card" ? "" : tr("Choose the card.") };
		if (card.flash_drive && !card.handheld) return { text: FLASH_DRIVE, warn: true };
		if (card.fixed) return { text: tr("This is a hard drive, not a card. Choose another."), warn: true };
		if (card.locked) return { text: tr("This card is locked: slide the switch on its side up."), warn: true };
		if (card.blocked) return { text: tr("macOS is blocking the SD card."), warn: true };
		{
			const why = wantBlocked(card);
			if (why) return why;
		}
		if (state.action === "drive") {
			const offer = card && state.drive[driveKey(card.handheld)];
			if (!offer) return { text: tr("Looking for ZyperOS on GitHub."), wait: true };
			if (offer.error) return { text: sentence(offer.error), warn: true };
			if (offer.version === card.handheld.version)
				return { text: tr("The handheld has ZyperOS {version}, the newest on its {channel} channel. There is no update to copy.", { version: offer.version, channel: channel(card.handheld) }) };
		}
		return null;
	case "action":
		return state.want ? null : { text: "" };
	case "board":
		// (the card chosen may be the stock card, which the read is to tell)
		if (state.stockReading) return { text: tr("Reading the card."), wait: true };
		return boardNeeded(state.device, state.action) ? { text: tr("Choose your board, or Not sure.") } : null;
	case "games": {
		const g = state.games;
		if (state.install && state.install.how === "failed")
			return { text: tr("Installing ZyperOS failed."), warn: true };
		// Just set up here: its games partition opened first
		if (card && !card.volume && state.afterWrite)
			return state.openError ? { text: state.openError, warn: true } : { text: tr("Opening the card's ZYPEROS partition."), wait: true };
		// PICO-8 or PortMaster added: checked first
		for (const x of extraRows()) if (x.warn) return { text: (x.key === "pm" ? tr("{name}: {sentence} Or click PortMaster to continue without it.", { name: x.name, sentence: sentence(x.what) }) : tr("{name}: {sentence} Or click PICO-8 to continue without it.", { name: x.name, sentence: sentence(x.what) })), warn: true };
		for (const x of extraRows()) if (x.what) return { text: x.what + ".", wait: true };
		// Games, BIOS files, or both: BIOS files alone go on too (and PICO-8
		// or PortMaster alone)
		// (and changes to the SD card alone go on too: they're made at Save to Card, so with nothing else
		// to copy, Next is still the way to them; addfiles.js, __mkPending, counts every one waiting)
		const cardWaits = (window.__mkPending ? window.__mkPending() : cardStage.length) + (soundWaits() ? 1 : 0) > 0;
		// (and the Migration Assistant's files from the old card, migration.js)
		const bios = biosPicks().length > 0 || pico8Sends() || pmSends() || cardArtList().length > 0 || avPicks().length > 0 || cardWaits || !!migrationSend()
			|| state.action === "games" && barePicks(card, []).length > 0;
		// (ZyperOS installing or installed: nothing has to be added)
		const optional = !!state.install;
		if (g.scanning) return { text: tr("Indexing games…") };
		if (avLooking()) return { text: tr("Indexing audio and video…") };
		if (state.av.error) return { text: sentence(state.av.error), warn: true };
		if (g.error) return { text: sentence(g.error), warn: true };
		if (!g.paths.length) return bios || optional ? null : { text: g.view === "card" ? tr("Change or add a file to continue") : tr("Add files to get started") };
		if (!g.scan) return { text: tr("Looking for games.") };
		if (!g.scan.games.length) return bios || optional ? null : AV_KINDS.some((k) => state.av.items[k].length) ? { text: tr("Select the files to add.") } : { text: tr("No games were found there. Add another folder."), warn: true };
		if (!picked().length) return bios || optional ? null : { text: tr("Select the games to add.") };
		const unsure = picked().find((x) => !x.tag);
		if (unsure) return { text: tr("Choose a shelf for {name}, or deselect it.", { name: unsure.name }), warn: true };
		if (g.mediaLooking) return { text: state.basic ? tr("Still finding box art and videos.") : tr("Still finding box art and videos. You can select games meanwhile.") };
		if (g.mediaError) return { text: tr("Box art and videos could not be found: {sentence} Turn them off to continue without them.", { sentence: sentence(g.mediaError) }), warn: true };
		return null;
	}
	case "compress":
		return null;
	case "source":
		if (state.source === "release") {
			if (!state.release)
				return state.releaseError ? { text: trSaid(state.releaseError), warn: true } : { text: tr("Looking for ZyperOS on GitHub."), wait: true };
			// Offered for its image file, chosen while the release row is
			if (state.devices && !state.devices.includes(state.device))
				return { text: tr("{zyperos} has no card image for {THE}. Choose an image file for it.", { zyperos: zyperos(), THE: THE[state.device] }), warn: true };
			return null;
		}
		// (Next can be clicked meanwhile: it goes on once the file is read)
		if (state.imageReading) return { text: (state.nextAfterRead ? tr("Reading {imageReading}, then on to the next step.", { imageReading: state.imageReading }) : tr("Reading {imageReading}.", { imageReading: state.imageReading })),
			wait: true, reading: true };
		if (state.imageError) return { text: tr("{sentence} Choose another file.", { sentence: sentence(state.imageError) }), warn: true };
		if (!state.image) return { text: tr("Choose an image file.") };
		// A Brick image from before the Brick Pro has none of its files
		if (state.image.device === IMAGE_OF[state.device] && !imageFor(state.image, state.device))
			return { text: tr("{name} is older than {THE}. Choose a newer image file.", { name: state.image.name, THE: THE[state.device] }),
				warn: true };
		if (!imageFor(state.image, state.device))
			return { text: tr("{name} is for {THE}. Choose the file for {THE2}, or go back and choose {THE}.", { name: state.image.name, THE: THE[state.image.device], THE2: THE[state.device] }), warn: true };
		return null;
	case "summary":
	case "review":
		if (easyOver()) return { text: "", warn: true }; // (said in the box at the top: problems.js)
		if (step === "summary" || state.install) return null;
		// Nothing starts while the installer is replacing itself, just
		// before it restarts
		if (update.state === "installing") return { text: tr("The installer is updating itself. It opens again in a moment.") };
		// (also for a handheld with no Board step, picked while the card was read)
		if (state.stockReading) return { text: tr("Reading the card."), wait: true };
		if (state.action === "fresh" && state.eraseFor !== eraseKey(card)) return { text: tr("Select the checkbox to erase this card.") };
		return null;
	}
	return null;
}

// What stops Next on this step: its own problem, or one a step before it has
// now (the card taken out, a file for another handheld), named by that step
function blocker(card) {
	const f = flow(card);
	for (const s of f) {
		// (installing: the steps up to Review are done with)
		if (state.install && f.indexOf(s) < f.indexOf("games")) continue;
		const p = problem(s, card);
		if (p && s !== state.step) return { text: p.text && trackName(s) + ": " + p.text, warn: true, step: s };
		if (p) return p;
		if (s === state.step) return null;
	}
	return null;
}

function eraseKey(card) {
	return card ? card.id + " " + card.size_bytes + " " + card.key : null;
}

// The last step that can't be gone back to: a New Install's Review, once ZyperOS is written ahead of its games (it
// can't be chosen again on that card); -1 otherwise
const lockWhy = () => (state.install && state.install.how === "done" ? tr("ZyperOS installed. Earlier steps unavailable.") : tr("ZyperOS is installing. Earlier steps unavailable."));
function lockedTo(f) {
	return gamesFirst() && state.install && state.install.how !== "failed" ? f.indexOf("review") : -1;
}
function go(step) {
	go.to = step;
	try { goTo(step); } finally { go.to = null; }
}
function goTo(step) {
	if (state.opening) return;
	if (gamesFirst() && state.screen === "main") {
		const f = flow(selected());
		const i = f.indexOf(step), rv = f.indexOf("review");
		if (state.install && i >= 0 && i <= rv) return;
		if (!state.install && i > rv && rv >= 0) return;
	}
	// Leaving Add Files: Compress lists what's selected there now (a game
	// deselected on Compress itself stays listed while it's there)
	if (state.step === "games" && step !== "games") state.games.compressIds = [];
	// On from the handheld page: its image downloads (prefetchSync)
	if (FLOW.indexOf(step) > FLOW.indexOf("device")) state.deviceOk = state.device;
	if (state.step !== step) logPage("step: " + step);
	// (a new visit from the steps before Add Files starts on Games; back from a page after it, the tab stays)
	const anew = step === "games" && FLOW.indexOf(state.step) < FLOW.indexOf("games") && FLOW.includes(state.step);
	if (anew) state.games.view = "add";
	state.step = step;
	if (step === "games" && state.games.paths.length && !state.games.scan && !state.games.scanning) scanGames();
	state.reached = Math.max(state.reached, FLOW.indexOf(step));
	state.eraseFor = null;
	render();
	if (anew && window.__mkTabGo) window.__mkTabGo("games");
	$("main").scrollTop = 0;
	const first = document.querySelector(`.step[data-step="${step}"] button:not(:disabled):not([hidden])`);
	if (first && document.activeElement && document.activeElement.id !== "next" && document.activeElement.id !== "back") first.focus({ preventScroll: true });
}

function next() {
	if (state.opening) return;
	const card = selected();
	const stop = blocker(card);
	// The image file still being read: on once it is (useImage)
	if (stop && stop.reading) { state.nextAfterRead = true; return render(); }
	if (stop) return;
	if (state.step === "review" && state.action === "update") { sfx("warn"); return updateAsk(card); }
	if (state.step === "review" || (state.step === "summary" && !state.install)) { sfx("next"); return begin(); }
	// (Compress as Add Files leaves it: go())
	if (state.step === "games") state.games.compressIds = [];
	const f = flow(card);
	const i = f.indexOf(state.step);
	// New Install: the last page's Save to Card
	if (state.install && i + 1 >= f.length) { sfx("next"); return copyFiles(); }
	if (i < 0 || i + 1 >= f.length) return;
	// on to the erase's warning: a bonk, not a chime
	sfx(f[i + 1] === "review" && state.action === "fresh" ? "warn" : "next");
	go(f[i + 1]);
}

function back() {
	if (state.install && state.install.how === "failed" && (state.screen === "working" || state.step === "games")) { sfx("back"); return installBack(); }
	const f = flow(selected());
	const i = f.indexOf(state.step);
	if (i > 0) { sfx("back"); go(f[i - 1]); }
}

// ---- drawing ---------------------------------------------------------------

function setOn(group, value) {
	for (const b of document.querySelectorAll(`[data-group=${group}] [data-value]`)) {
		const on = b.dataset.value === value;
		b.classList.toggle("on", on);
		b.setAttribute("aria-checked", on);
	}
}

const HEADS = {
	// (renderDevice sets its subtitle)
	device: () => [tr("Choose Your Handheld"), null],
	setup: () => [tr("Games: Now or Later"), null],
	// With no card, the empty box says what to do
	card: () => [tr("Choose Your Card"), state.cards.length ? tr("Cards appear here when inserted.") : null],
	// (its card's line runs in the marquee: the user, 2026-12-21)
	action: () => [tr("Choose What to Do"), null],
	board: () => [PANELS[state.device] ? tr("Choose Your Screen Panel") : tr("Choose Your Board"),
		// An update keeps what the card has (boardKept)
		state.action === "update" ? (PANELS[state.device] ? tr("An update keeps the card's panel. Choose one only to change it.") : tr("An update keeps the card's board. Choose one only to change it.")) : null],
	source: () => [tr("Choose Your ZyperOS"), !state.release && state.releaseError ? tr("No release can be downloaded now: choose an image file.")
		: state.release && state.devices && !state.devices.includes(state.device)
			? tr("The latest release has no card image for {THE}: choose an image file for it.", { THE: THE[state.device] })
			: null],
	games: () => state.basic ? [tr("Choose Your Files"), null] : [tr("Add Files"), tr("Add the folders your games and BIOS files are in. Each game is copied to its system's shelf, and each BIOS file to the card's Bios folder.")],
	compress: () => [tr("Compression Settings"), null],
	summary: () => [tr("Review"), null],
	review: () => [tr("Review"), null],
};

// The footer's words while choosing: the pick on this page, by name
// (`bare`: what it is alone, for a tooltip)
function pickSaid(card, step = state.step, bare = false) {
	const say = (x) => x ? bare ? x : tr("{x} selected", { x }) : "";
	switch (step) {
	case "device": return say(state.device && (DEVICES.find((x) => x.id === state.device) || {}).name);
	case "setup": return say(state.setup === "now" ? tr("Add games now") : state.setup === "later" ? tr("Add games later") : "");
	case "card": return say(card && (card.device ? tr("{os} card", { os: card.os || "ZyperOS" }) + " · " + cardGB(card.size_bytes) : cardFull(card)));
	case "action": return say(WANTS[state.want]);
	case "board": {
		const b = pickedBoard(state.device, state.action);
		const p = b && boardParts(b);
		return say(p && [p.name, p.panel, motorOn() && tr("Rumble motor")].filter(Boolean).join(" · "));
	}
	// (its last step, the erase, says its own)
	case "source": return window.zAtErase && window.zAtErase() ? "" : say(state.source === "release" ? state.release && tr("Latest release {release}", { release: state.release }) : state.image && state.image.name);
	case "summary": return basicSaid(card);
	case "games": {
		if (state.basic) return basicSaid(card);
		if (window.zMigPick) return window.zMigFoot();
		const n = picked().length, an = avPicks().length;
		// (and, when none of it can be compressed, that the Compress page is skipped for it)
		return n || an ? tr("{x} selected", { x: trAnd([n && (trn(n, "{n} game", "{n} games", { n: n.toLocaleString() })), an && (trn(an, "{an} audio or video file", "{an} audio and video files", { an: an.toLocaleString() }))].filter(Boolean)) }) + (applies("compress", card) ? "" : " · " + tr("nothing to compress")) + " · " + (state.action === "games" || state.install && state.install.how === "done" ? tr("copied after Review") : tr("copied once ZyperOS is installed")) : "";
	}
	// What goes to the card, and its room
	case "compress": {
		if (window.zMigPick || window.zMigFoot && document.body.classList.contains("mig-duo")) return window.zMigFoot();
		const to = picked().reduce((n, x) => n + estimateOf(x.game, makeOf(x.game), presetOf(x.game)), 0) + avBytes();
		const all = window.zMigTotals && window.zMigTotals(), room = card && card.free_bytes != null ? freeSaid(card.free_bytes + cardFreed()) : "";
		if (!window.zIndexed()) return room;
		const total = all ? all[1] : to + (window.zPictures || 0), fr = window.zFree();
		pickOver = fr != null && total > fr;
		return tr("~ {size} to copy", { size: size(total) }) + (room ? " · " + room : "");
	}
	}
	return "";
}
let pickOver = false;
// A screen panel by its name: "Panel 4", "Panel Plus", "Panel R46H V22"
function panelName(p) {
	return tr("Panel {x}", { x: { plus: tr("Plus"), r46h: "R46H", r46hv22: "R46H V22", r45hv22: "R45H V22", rgb20s: "RGB20S", "4v22": "4 V22" }[p] || p });
}

// What addable() and picked() found, kept for one redraw: every part of
// the page asks for them, and nothing a redraw does changes what they're
// made from, but a look started (which clears its games: stale())
let memo = null;
function stale() {
	if (memo) memo = {};
}
// Each redraw works the game lists out once (memo)
// What the background finds drawn once for the next frame, however many come in before it: a backup's games, music,
// menu music, audiobooks and videos are looked through at once, and the page drawn for each start and each end held up
// everything moving on it (five draws in one frame, 87 ms, the cards in midair). A draw before then has it all in it
let soon = 0;
function renderSoon() {
	if (soon) return;
	const mine = soon = ++renderSoon.n, run = () => { if (soon === mine) render(); };
	// (a window not shown has no frames)
	if (document.hidden) setTimeout(run); else requestAnimationFrame(run);
}
renderSoon.n = 0;
function render() {
	const outer = !memo;
	if (outer) { memo = {}; soon = 0; }
	// (the redraw's last parts read the same lists, so inside it too)
	try {
		renderNow();
		if (outer) { renderScenes(); toolLabels(); renderStatus(); soundFixFor(gamesCard()); }
	} finally { if (outer) memo = null; }
	// (the Add Files layer's checks of the lists run again only after this, or after the player acts: addfiles.js, onChange)
	if (outer && window.__mkDrawn) window.__mkDrawn();
}

// The toolbar's labels, each over its control, the list's count beside
// List; a faint line between the columns, from the label down through the
// control. Placed by measuring, again when the window's width changes
function toolLabels() {
	const tools = $("gt-tools"), tl = $("gt-labels");
	// (measured only on Add Files: nothing read off the page elsewhere)
	tl.hidden = state.screen !== "main" || state.step !== "games" || tools.hidden || !tools.offsetWidth;
	if (tl.hidden) return;
	const base = tools.getBoundingClientRect().left;
	const seen = (el) => el && el.offsetWidth && !el.hidden && getComputedStyle(el).visibility !== "hidden";
	for (const l of tl.querySelectorAll("span[data-for]")) {
		const el = $(l.dataset.for);
		l.hidden = !seen(el);
		if (!l.hidden) l.style.left = Math.round(el.getBoundingClientRect().left - base + 2) + "px";
	}
	$("gt-labels-n").textContent = $("gt-count").textContent;
	for (const i of tl.querySelectorAll("i")) i.remove();
	const first = [$("games-view"), $("list-kind")].find(seen);
	if (!first) return;
	const bottom = first.getBoundingClientRect().bottom - tl.getBoundingClientRect().top - 1;
	const kids = [...tools.children];
	for (const el of [$("list-kind"), $("cz")]) {
		if (!seen(el) || el === first) continue;
		const prev = kids.slice(0, kids.indexOf(el)).reverse().find(seen);
		const x = prev ? (prev.getBoundingClientRect().right + el.getBoundingClientRect().left) / 2 : el.getBoundingClientRect().left - 6;
		const line = document.createElement("i");
		line.style.left = Math.round(x - base) + "px";
		line.style.height = Math.round(bottom) + "px";
		tl.append(line);
	}
}
new ResizeObserver(() => toolLabels()).observe($("gt-tools"));
function renderNow() {
	prefetchSync();
	pmPrefetchSync();
	const card = selected();
	const devices = offered();
	if (state.device && !devices.includes(state.device)) {
		state.device = null;
		state.deviceByHand = false;
	}
	// Tab comes to the chosen card, or the first; the arrows go to the others
	const tabTo = devices.includes(state.device) ? state.device : devices[0];
	for (const b of document.querySelectorAll("[data-group=device] [data-value]")) {
		b.hidden = !devices.includes(b.dataset.value);
		b.querySelector(".test").hidden = !testing(b.dataset.value);
		b.tabIndex = b.dataset.value === tabTo ? 0 : -1;
	}
	askDrive(card);
	openCard(card);
	openGames(card);
	// A step with nothing to ask now: the one before it
	if (state.screen === "main" && !applies(state.step, card)) {
		const before = FLOW.slice(0, FLOW.indexOf(state.step)).filter((s) => applies(s, card));
		state.step = before[before.length - 1] || "action";
	}

	if (state.step !== "games" && document.querySelector(".src-pop:not([hidden])")) popClose();
	for (const s of document.querySelectorAll(".step")) s.hidden = s.dataset.step !== state.step;
	$("main").dataset.step = state.step;
	const [title, sub] = HEADS[state.step](card);
	$("step-title").textContent = title;
	$("step-sub").textContent = sub || "";
	$("step-sub").hidden = !sub;

	renderDevice(card);
	renderCards();
	setOn("action", state.want);
	setOn("setup", state.setup);
	renderBoards();
	renderSource();
	avCardChanged();
	renderAvTab();
	renderGames(card);
	renderCompress();
	renderMedia();
	renderReview(card);
	$("hero-restored").hidden = !restoredAs("device");
	renderBasic(card);
	renderSummary(card);
	renderMode();
	renderTrack(card);

	// Back and Next, and what keeps Next off
	const stop = blocker(card);
	const f = flow(card);
	const at = f.indexOf(state.step);
	const locked = !!state.install && state.install.how !== "failed" && at <= f.indexOf("games");
	// said in the marquee, a message of its own, while those steps are behind this one
	const lockSay = state.screen === "main" && lockedTo(f) >= 0 && at > lockedTo(f) ? lockWhy() : "";
	if ($("note-lock").textContent !== lockSay) $("note-lock").textContent = lockSay;
	// Review: that it's the last step, a message of its own (the user, 2026-12-21: Save to Card writes it all)
	const lastSay = state.screen === "main" && card && (state.step === "review" || state.step === "imp-review") && state.action !== "fresh" && !(state.step === "review" && easyOver()) ? state.action === "update" ? tr("Last step: ZyperOS is updated. Games, music, and saves stay on the card.") : tr("Last step: everything listed here is written to the card.") : "";
	if ($("note-last").textContent !== lastSay) $("note-last").textContent = lastSay;
	$("back").classList.toggle("gone", at <= 0 || locked);
	if (at > 0) footLabel($("back"), trackName(f[at - 1]), -1);
	// its tooltip: what's chosen on that page, so nobody goes back just to look (the user, 2026-12-21)
	const was = at > 0 ? pickSaid(card, f[at - 1], true) : "";
	if (was) $("back").dataset.tip = trackName(f[at - 1]) + ": " + was; else delete $("back").dataset.tip;
	// and Next's: the page it goes to and what that page asks (Help's words); on the last page, what it does
	const to = f[at + 1];
	const nextTip = to ? tr("Next page: {trackName}", { trackName: trackName(to) }) + (PAGE_ASKS[to] ? ". " + PAGE_ASKS[to] : "") : tr("Writes everything listed here to the card");
	$("next").dataset.nextTip = nextTip;
	if (!$("next").disabled || !$("next").dataset.tip) $("next").dataset.tip = nextTip;
	const nextB = $("next");
	// (the Migration Assistant's Review too, migration.js)
	const review = state.step === "review" || state.step === "imp-review" || (state.step === "summary" && !state.install);
	nextB.disabled = !!stop && !stop.reading;
	const writes = review ? (state.action === "games" ? saveName() : state.action === "fresh" ? tr("Erase and Install") : state.action === "drive" ? tr("Copy the Update") : updateName()) : null;
	// (to the erase, which has its own button there: nothing is erased by this one)
	const toErase = state.action === "fresh" && !state.install && (to === "review" || to === "source" && !!window.zSourceSaid && window.zSourceSaid());
	if (toErase) nextB.dataset.nextTip = tr("Next page: Erase and install. Nothing is erased yet.");
	footLabel(nextB, writes || toErase && tr("Erase and Install") || (f[at + 1] && trackName(f[at + 1])) || (state.install ? saveNothing() ? tr("Finish") : tr("Save to Card") : tr("Next")), 1);
	saveAt.here = !!writes; saveAt.name = writes || saveName();
	chipsSync();
	nextB.classList.toggle("erase", review && state.action === "fresh");
	// New Install: "Downloading ZyperOS" while the image downloads, filled
	// as it goes, and not clicked; one width either way
	const pf = state.prefetch;
	const dl = state.step === "review" && state.action === "fresh" && state.source === "release" && !!state.prefetchFor && (!pf || (!pf.ready && !pf.error));
	nextB.classList.toggle("dl", dl);
	if (dl) {
		footLabel(nextB, tr("Downloading ZyperOS"), 1);
		nextB.disabled = true;
		nextB.style.setProperty("--fill", (pf && pf.total ? 100 * pf.done / pf.total : 0).toFixed(1) + "%");
	}
	const note = $("note");
	note.classList.toggle("warn", !!(stop && stop.warn));
	$("note-spin").hidden = !(stop && stop.wait) || state.screen === "working";
	// Set only when it changes: it is read out when it does. What's in the
	// way (Indexing games…, Choose a card) and what's chosen on this page are
	// messages of their own in the marquee, side by side (marquee.js): one
	// slot they took turns in flipped back and forth as indexing came and went
	const text = stop ? stop.text : "";
	if (note.textContent !== text) note.textContent = text;
	pickOver = false;
	const pick = pickSaid(card), pickNow = pick && pick !== text ? pick : "";
	if ($("note-pick").textContent !== pickNow) $("note-pick").textContent = pickNow;
	$("note-pick").classList.toggle("warn", pickOver);
	const more = noteMore();
	if ($("note-more").textContent !== more) $("note-more").textContent = more;
	renderFoot();
	renderModel();
	sessionTick();
}

// A footer button's words, with a thin chevron the way it goes (-1 back,
// 1 on, 0 none), set only when they change
const CHEV = { "-1": '<svg class="chev" viewBox="0 0 16 16" aria-hidden="true"><path d="M10 3.5 5.5 8 10 12.5"/></svg>',
	"1": '<svg class="chev" viewBox="0 0 16 16" aria-hidden="true"><path d="M6 3.5 10.5 8 6 12.5"/></svg>' };
function footLabel(b, text, way) {
	if (b.dataset.label === text + way) return;
	b.dataset.label = text + way;
	const span = document.createElement("span");
	span.textContent = text;
	const chev = document.createElement("template");
	chev.innerHTML = CHEV[way] || "";
	if (way < 0) b.replaceChildren(chev.content, span); else b.replaceChildren(span, chev.content);
}

// ---- the background download and the status line ----------------------

// The ZyperOS image downloaded while the player chooses (main.rs, prefetch):
// from the handheld gone on from (deviceOk), for a write from the release; stopped for an
// image file of the player's, or for a job that writes no image. A write
// takes it (begin); none is asked again until another choice
// (none while a write has the download, a New Install's write running or its
// job still going: it was taken, so the Review after it asks again. Kept,
// that note said a download was on its way that never came, and New
// Install's button waited on it for good)
function prefetchWanted() {
	if (!state.device || state.deviceOk !== state.device || state.source !== "release") return null;
	if (state.install || state.job) return null;
	if (["games", "drive"].includes(state.action)) return null;
	return IMAGE_OF[state.device];
}
function prefetchSync() {
	if (state.screen !== "main") return;
	const want = prefetchWanted();
	if (want === state.prefetchFor) return;
	state.prefetchFor = want;
	state.prefetch = null;
	if (want) invoke("prefetch", { device: want }).catch((e) => { state.prefetch = { image: want, error: String(e) }; renderStatus(); renderReviewDl(); });
	else invoke("prefetch_stop").catch(() => {});
	renderStatus();
}

// PortMaster selected: its download begun now, in the background, the job
// waiting for it later; deselected, it stops (what came is kept). Only
// while choosing: a job that starts takes it as it is
function pmPrefetchSync() {
	if (state.screen !== "main") return;
	const want = pmWanted();
	if (want === !!state.pmFetchOn) return;
	state.pmFetchOn = want;
	if (want) invoke("pm_prefetch").catch((e) => { state.pmFetch = { error: String(e) }; renderStatus(); });
	else { invoke("pm_prefetch_stop").catch(() => {}); state.pmFetch = null; renderStatus(); }
}

// PortMaster's download, as the status line says it
function pmJob(p) {
	const name = "PortMaster" + (p.version ? " " + p.version : "");
	if (p.error) return { state: "failed", label: name + " · " + tr("stopped"), pct: "", frac: 0,
		title: tr("The download stopped: {sentence} Downloaded again at install.", { sentence: sentence(p.error) }) };
	if (p.ready) return { state: "done", label: tr("PortMaster ready"), pct: "", frac: 1,
		title: name + " · " + tr("Downloaded and checked") + " · " + tr("Kept for next time") };
	const frac = p.total ? p.done / p.total : 0;
	return { state: "down", label: tr("PortMaster ·"), pct: Math.floor(frac * 100) + "%", frac,
		title: tr("Downloading {name}", { name }) + " · " + (p.total ? tr("{size} of {size2}", { size: size(p.done), size2: size(p.total) }) : tr("starting")) };
}

// The image job, as the status line and the Review say it
function imageJob(p) {
	const name = "ZyperOS" + (p.version ? " " + p.version : "");
	if (p.error) return { state: "failed", label: name + " · " + tr("stopped"), pct: "", frac: 0,
		title: tr("The download stopped: {sentence} Downloaded again at install.", { sentence: sentence(p.error) }) };
	if (p.ready) return { state: "done", label: tr("{name} ready", { name }), pct: "", frac: 1,
		title: name + " · " + tr("Downloaded and checked") + " · " + tr("Removed once ZyperOS is installed") };
	const frac = p.total ? p.done / p.total : 0;
	const took = (Date.now() - (p.at || Date.now())) / 1000, went = p.done - (p.from || 0);
	const rate = took >= 2 && went > 0 ? went / took : 0;
	return { state: "down", label: tr("Downloading {name} ·", { name }), pct: Math.floor(frac * 100) + "%", frac,
		title: tr("Downloading {name}", { name }) + " · " + (p.total ? tr("{size} of {size2}", { size: size(p.done), size2: size(p.total) }) : tr("starting")) + (rate ? " · " + size(rate) + "/s" + eta((p.total - p.done) / rate) : "") };
}

// Each job running in the background, in the order it began
function statusJobs() {
	const jobs = [];
	if (state.prefetchFor && state.prefetch) jobs.push({ key: "image", ...imageJob(state.prefetch) });
	if (state.pmFetchOn && state.pmFetch) jobs.push({ key: "portmaster", ...pmJob(state.pmFetch) });
	// (on the progress page their panels say it)
	const page = state.screen === "working" && !!state.job;
	const s = state.install;
	if (s && !(page && s.copy)) {
		const pct = Math.round(s.f * 100) + "%", rel = s.release ? " " + String(s.release).replace(/^v/, "") : "";
		jobs.push({ key: "install", ...(s.how === "failed" ? { state: "failed", label: tr("Installing ZyperOS failed"), pct: "", frac: 0,
				title: s.error }
			: s.how === "done" ? { state: "done", label: tr("ZyperOS installed"), pct: "", frac: 1, title: tr("ZyperOS{rel} is on the card. Save to Card copies your files.", { rel }) }
			// (what comes before the write, each by its name with its own percent: it can take half a minute, and the write's stayed at 0%)
			: !s.phase ? { state: "down", label: tr("Preparing ZyperOS ·"), pct: "0%", frac: 0, title: tr("Preparing ZyperOS{rel}. The card is written after this.", { rel }) }
			: s.part && BEFORE_WRITE[s.phase] ? { state: "down", label: BEFORE_WRITE[s.phase] + " ·", pct: Math.floor(s.part[0] / s.part[1] * 100) + "%", frac: s.part[0] / s.part[1],
				title: tr("{doing}. The card is written after this.", { doing: BEFORE_WRITE[s.phase] + rel }) }
			: { state: "down", label: (s.how === "check" ? tr("Checking ZyperOS ·") : tr("Installing ZyperOS ·")), pct, frac: s.f,
				title: (s.how === "check" ? tr("Verifying ZyperOS's data{rel}", { rel }) : tr("Installing ZyperOS{rel}", { rel })) + " · " + tr("{pct}. Your files are copied once ZyperOS is on the card.", { pct }) }) });
	}
	// Adding files: each panel's whole job, its ring up top (the panel's bars
	// are its part and its game)
	const L = state.lanes;
	if (page && L && state.queue && state.queue.length) {
		const making = state.queue.filter((r) => r.make).length;
		if (making) {
			const f = L.make.over ? 1 : L.make.whole || 0, pct = Math.floor(f * 100) + "%";
			jobs.push({ key: "make", ...(L.make.over ? { state: "done", label: tr("Compressed"), pct: "", frac: 1, title: trn(making, "{making} game compressed.", "{making} games compressed.", { making: making.toLocaleString() }) }
				: { state: "down", label: tr("Compressing ·"), pct, frac: f, title: trn(making, "Compressing {making} game", "Compressing {making} games", { making: making.toLocaleString() }) + " · " + pct + "." }) });
		}
		const f = copyWhole(), pct = Math.floor(f * 100) + "%";
		jobs.push({ key: "copy", state: "down", label: tr("Copying ·"), pct, frac: f, title: tr("Copying to the card: games, then box art, videos and audio") + " · " + pct + "." });
	}
	// The added folders looked through: turning while its files are found
	// (how many there are isn't known), then filling as its games are read,
	// their count and about how long is left; then done, with a tick. The
	// full path on hover
	const g = state.games;
	if (!page && g.paths.length && (g.scanning || g.scan)) {
		const last = g.paths[g.paths.length - 1];
		const name = (window.zMig && window.zMig.addedFrom()) || (g.paths.length > 1 ? (trn(g.paths.length, "{paths} folder", "{paths} folders", { paths: g.paths.length.toLocaleString() })) : last.split(/[\\/]/).filter(Boolean).pop() || last);
		const at = g.scanning || g.mediaLooking ? indexAt() : null, title = tr("Indexing {paths} for games, BIOS files and media.", { paths: g.paths.join(", ") });
		jobs.push({ key: "index", ...(at && !at.known
			? { state: "down is-turn", label: tr("Finding files in {name}", { name }) + " · " + (g.indexFiles || 0).toLocaleString(), pct: "", frac: 0.25, title }
			: at ? { state: "down", label: tr("Indexing {name} ·", { name }), /* (a part of the whole look, never back: each of its stages counts other things) */ pct: Math.floor(100 * at.frac) + "%" + eta(at.left), most: eta(at.left) && "100%" + eta(55 * 60), frac: at.frac, title: title + (at.long ? " " + INDEX_LONG : "") }
			: { state: "done", short: g.paths.length > 1 ? tr("Files indexed") : "", label: tr("Indexed {name}", { name }) + " · " + trn(g.scan.games.length, "{games} game", "{games} games", { games: g.scan.games.length.toLocaleString() }), pct: "", frac: 1, title: tr("Indexed: {paths}", { paths: g.paths.join(", ") }) }) });
	}
	// The card's videos' sound fixed (soundfix.rs): MP3 sound labeled as MP4 audio, which the handheld plays silent
	const sf = state.soundFix;
	if (!page && sf && sf.show) jobs.push({ key: "sound", ...(sf.error ? { state: "failed", label: tr("Checking video and sound stopped"), pct: "", frac: 0, title: sentence(sf.error) }
		: sf.over ? { state: "done", label: sf.needs.length ? (sf.needs.length === 1 ? (sf.no ? tr("Sound fix for {needs} video reverted", { needs: sf.needs.length.toLocaleString() }) : tr("Sound fix for {needs} video at {SAVE}", { needs: sf.needs.length.toLocaleString(), SAVE })) : (sf.no ? tr("Sound fix for {needs} videos reverted", { needs: sf.needs.length.toLocaleString() }) : tr("Sound fix for {needs} videos at {SAVE}", { needs: sf.needs.length.toLocaleString(), SAVE }))) : tr("Video and sound checked"), pct: "", frac: 1,
			title: sf.needs.length ? (sf.needs.length === 1 ? (sf.no ? tr("{needs} video on the card have MP3 sound labeled so the handheld plays them silent: left as they are (reverted).", { needs: sf.needs.length.toLocaleString() }) : tr("{needs} video on the card have MP3 sound labeled so the handheld plays them silent: relabeled at {SAVE}.", { needs: sf.needs.length.toLocaleString(), SAVE })) : (sf.no ? tr("{needs} videos on the card have MP3 sound labeled so the handheld plays them silent: left as they are (reverted).", { needs: sf.needs.length.toLocaleString() }) : tr("{needs} videos on the card have MP3 sound labeled so the handheld plays them silent: relabeled at {SAVE}.", { needs: sf.needs.length.toLocaleString(), SAVE }))) : tr("Every video on the card plays with sound.") }
		: { state: "down", label: tr("Checking video and sound ·"), pct: tr("{min} of {all}", { min: Math.min(sf.done + 1, sf.all || 1), all: sf.all || "…" }), most: tr("{min} of {all}", { min: sf.all || "…", all: sf.all || "…" }), frac: sf.all ? sf.done / sf.all : 0, title: tr("Checking each video on the card for sound the handheld cannot play.") }) });
	// Compress now: games and audio on one ring, counted together
	const a = state.ahead, v = state.aheadAv;
	const err = (a && a.error) || (v && v.error);
	const ga = a && !a.error && a.total ? a : { done: 0, total: 0 }, va = v && !v.error && v.total ? v : { done: 0, total: 0 };
	if (!page && (err || ga.total || va.total)) {
		const total = ga.total + va.total, done = ga.done + va.done, name = ga.name || va.name;
		const made = trList([ga.total && (trn(ga.done, "{done} game", "{done} games", { done: ga.done.toLocaleString() })), va.total && (trn(va.done, "{done} audio or video file", "{done} audio and video files", { done: va.done.toLocaleString() }))].filter(Boolean));
		jobs.push({ key: "compress", ...(err ? { state: "failed", label: tr("Compressing stopped"), pct: "", frac: 0, title: sentence(err) }
			: name ? { state: "down", label: tr("Compressing ·"), pct: tr("{min} of {total}", { min: Math.min(done + 1, total), total }), most: tr("{min} of {total}", { min: total, total }), frac: ga.name ? ga.part : done / total,
				title: tr("Compressing {name}. Kept for the copy.", { name: name + (ga.name ? " · " + Math.round(ga.part * 100) + "%" : "") }) }
			: { state: "done", label: tr("Compressed") + " · " + made, pct: "", frac: 1, title: tr("{made} compressed, kept for the copy.", { made }) }) });
	}
	return jobs;
}

// The status line: each job's element made once and kept, only its words
// and ring changed, a new one put after the others, so nothing there moves
// as a job goes on, starts or ends
const RING = '<svg class="st-ring" viewBox="0 0 20 20" aria-hidden="true"><circle class="t" cx="10" cy="10" r="8"/><circle class="f" cx="10" cy="10" r="8" stroke-dasharray="50.27" stroke-dashoffset="50.27"/><path class="tick" d="M6 10.5l2.6 2.6L14 7.6"/><g class="bang"><rect x="9" y="5" width="2" height="7" rx="1"/><circle cx="10" cy="14.6" r="1.2"/></g></svg>';
const said = new WeakMap();
function renderStatus() {
	const line = $("status-line"), jobs = statusJobs();
	renderIndexNote();
	$("status-idle").hidden = jobs.length > 0;
	// (three at once, a backup's: each keeps its name and how far it is, and the rest is on hover. All of it ran off the window)
	if (jobs.length > 2) for (const j of jobs) {
		if (j.key === "index") j.pct = j.pct.replace(/ · .*/, "");
		if (j.key === "image") j.label = j.label.replace(/ZyperOS \S+ ·$/, "ZyperOS ·").replace(/ZyperOS v?\d\S* /, "ZyperOS ");
	}
	for (const e of line.querySelectorAll(".st-job")) if (!jobs.some((j) => j.key === e.dataset.key)) e.remove();
	for (const j of jobs) {
		let e = line.querySelector('.st-job[data-key="' + j.key + '"]');
		if (!e) {
			e = document.createElement("span");
			e.dataset.key = j.key;
			// the ring first: on this line, lined up to the left, it never moves
			e.innerHTML = RING + '<span class="st-label"></span><span class="pct"></span>';
			line.append(e);
		}
		const cls = "st-job is-" + j.state;
		if (e.className !== cls) {
			// (one that stops turning turns on to the top, where it fills from: never put there at once)
			const ring = e.querySelector(".st-ring"), turned = e.classList.contains("is-turn") && !/is-turn/.test(cls) && new DOMMatrix(getComputedStyle(ring).transform);
			e.className = cls;
			if (turned && !matchMedia("(prefers-reduced-motion: reduce)").matches) {
				const deg = (Math.atan2(turned.b, turned.a) * 180 / Math.PI + 360) % 360;
				ring.animate([{ transform: `rotate(${deg}deg)` }, { transform: "rotate(360deg)" }], { duration: 500, easing: "ease-out" });
			}
		}
		const set = (sel, text) => { const x = e.querySelector(sel); if (x.dataset.t !== text) { x.dataset.t = text; sayText(x, text); } };
		set(".st-label", j.label);
		e.dataset.short = j.short || "";
		set(".pct", j.pct);
		// ("9 of 276" in a slot as wide as "276 of 276", the longest it gets (the job's `most`): the count moves nothing after
		// it, and never runs into the next ring. And so for one that says how long is left)
		const pe = e.querySelector(".pct"); pe.classList.toggle("of", !!(j.most && j.pct)); if (pe.dataset.most !== (j.most || "")) pe.dataset.most = j.most || "";
		const off = (50.27 * (1 - j.frac)).toFixed(2), fill = e.querySelector(".f");
		if (fill.style.strokeDashoffset !== off) fill.style.strokeDashoffset = off;
		// (a title is made the tooltip's words and taken off: set again only when it, or the name said with it, is new)
		const says = plainSave(j.title), key = j.label + "\n" + says;
		if (said.get(e) !== key) { said.set(e, key); e.title = says; }
	}
}

// The Review's line for it: its spinner kept, its words alone changed
function renderReviewDl() {
	const box = $("review-dl");
	if (state.step !== "review") return;
	const p = state.prefetch;
	// (the ring at the top left says how the download goes: only a stopped
	// download is said here)
	const show = !!(state.prefetchFor && ["fresh", "update"].includes(state.action) && state.source === "release" && state.prefetch && state.prefetch.error);
	box.hidden = !show;
	if (!show) return;
	let text, spin = false;
	if (!p) { text = tr("Getting the ZyperOS download ready."); spin = true; }
	else {
		const name = "ZyperOS" + (p.version ? " " + p.version : "");
		if (p.error) text = tr("The download of {name} stopped: {sentence} Downloaded again at install.", { name, sentence: sentence(p.error) });
		else if (p.ready) text = tr("{name} is downloaded and checked.", { name });
		else { text = (p.total ? tr("Still downloading {name}, {size} of {size2}: the write starts as soon as the download is complete.", { name, size: size(p.done), size2: size(p.total) }) : tr("Still downloading {name}: the write starts as soon as the download is complete.", { name })); spin = true; }
	}
	$("review-dl-spin").hidden = !spin;
	const t = $("review-dl-text");
	if (t.textContent !== text) t.textContent = text;
}

// The track: each step that applies, the one on screen, and those seen and
// complete, with a tick. A click goes to a step seen: back to any, forward
// to one whose steps before it are all complete. A step before this one
// that is no longer complete (its card taken out) is in warning's color
// Zyper's speech bubbles ease to the size of what he says next (the user, 2026-12-21: they jumped to it), the words
// fading in once it's there: whatever sets a bubble's words, the bubble follows. Its size before is the one last seen.
const bubbleWas = new WeakMap();
function bubbleFollow(b) {
	// (its size kept as it's laid out, shown or not yet: a page shown for the first time had it at none)
	new ResizeObserver(() => {
		if (b.getAnimations().some((a) => a.id === "bubble-size" && a.playState === "running")) return;
		const r = b.getBoundingClientRect();
		if (r.width) bubbleWas.set(b, [r.width, r.height]);
	}).observe(b);
	new MutationObserver(() => {
		const was = bubbleWas.get(b), now = b.getBoundingClientRect();
		if (now.width) bubbleWas.set(b, [now.width, now.height]);
		if (!was || !was[0] || !now.width || matchMedia("(prefers-reduced-motion: reduce)").matches) return;
		if (Math.abs(was[0] - now.width) < 1 && Math.abs(was[1] - now.height) < 1) return;
		for (const a of b.getAnimations()) a.cancel();
		const box = (w, h) => ({ width: w + "px", height: h + "px", boxSizing: "border-box", overflow: "hidden" });
		b.animate([box(was[0], was[1]), box(now.width, now.height)], { duration: 420, easing: REF_SPRING }).id = "bubble-size";
		b.animate([{ color: "transparent" }, { color: "transparent", offset: 0.55 }, {}], { duration: 520 });
	}).observe(b, { childList: true, characterData: true, subtree: true });
}
for (const b of document.querySelectorAll(".bubble")) bubbleFollow(b);

// The jobs by their names, for the header
const WORKFLOW = { update: tr("Update"), fresh: tr("New Install"), drive: tr("Update over Flash Drive"), games: tr("Add games and files"), import: tr("Migration Assistant") };
function whereSay(wf, page) {
	const box = $("where-name");
	if (!box.firstElementChild) box.replaceChildren(...["where-wf", "where-page"].map((c) => Object.assign(document.createElement("span"), { className: c })));
	const [w, p] = box.children;
	const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
	// (the parts that stay slide to their new places: the line is right-aligned, so a new page name moved the job
	// beside it at once)
	const was = new Map([w, p].map((el) => [el, el.getBoundingClientRect().left]));
	const changed = new Set();
	for (const [el, t] of [[w, wf], [p, page]]) {
		if (el.textContent === t) continue;
		el.textContent = t;
		changed.add(el);
		if (t && !still) el.animate([{ opacity: 0, transform: "translateY(4px)" }, { opacity: 1, transform: "none" }], { duration: 420, easing: REF_SPRING });
	}
	if (still || !changed.size) return;
	for (const el of [w, p]) {
		if (changed.has(el) || !el.textContent) continue;
		const dx = was.get(el) - el.getBoundingClientRect().left;
		if (Math.abs(dx) > 0.5) el.animate([{ transform: `translateX(${dx}px)` }, { transform: "none" }], { duration: 520, easing: REF_SPRING });
	}
}
function renderTrack(card) {
	const main = state.screen === "main";
	const f = main ? flow(card) : state.lastFlow;
	const at = main ? f.indexOf(state.step) : f.length;
	const items = f.concat(["write"]);
	// The last step's name: what the job does (writeName), Add for files
	// (Add games and files, or a new install's games); the job's, once it runs
	const j = state.job;
	const adds = main ? writeName() : j && (j.action === "games" || j.gamesNow) ? tr("Add") : j ? { fresh: tr("Install"), drive: tr("Copy") }[j.action] || tr("Update") : writeName();
	const name = (s) => (s === "write" ? adds : trackName(s));
	const seen = items.map((s, i) => s !== "write" && (!main || FLOW.indexOf(s) <= state.reached || i < at));
	const ok = items.map((s, i) => seen[i] && (!main || !problem(s, card)));
	const bad = items.map((s, i) => main && i < at && !ok[i]);
	// ZyperOS written ahead of a New Install's games: the steps up to Review can't be gone back to (go), dimmed with no
	// hover and saying why (the user, 2026-12-21)
	const lockTo = main ? lockedTo(f) : -1;
	const open = items.map((s, i) => main && i !== at && i > lockTo && seen[i] && (i < at || ok.slice(0, i).every(Boolean)));
	// Drawn again only when it changes, so the focus stays on its buttons
	// through the look for cards every two seconds
	const key = JSON.stringify([items, at, main, ok, open, adds, lockTo, trackName("board")]);
	// The header says where: the step's number and name
	const where = Math.min(at, items.length - 1);
	$("where-n").textContent = tr("Step {where} of {items}", { where: where + 1, items: items.length });
	// and which job, once what to do is chosen: "New Install · Games" (the user, 2026-12-21: so they know where they are);
	// a part that changes fades in, the rest stays
	const ai = f.indexOf("action"), act = !main ? j && j.action : at <= ai ? null : f.includes("imp-sum") ? "import" : state.action;
	const wf = act ? WORKFLOW[act] || "" : "", page = name(items[where]);
	whereSay(wf === page ? "" : wf, page);
	const list = $("track-list");
	if (list.dataset.key === key) return;
	list.dataset.key = key;
	// Each step's bar kept from one drawing to the next (the user, 2026-12-21: it jumped): a step added or taken away,
	// the others slide and stretch to their new places on the spring, a new one grows in; a bar reached fills from the
	// left, one gone back from empties to it
	const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
	const was = new Map([...list.children].map((li) => [li.dataset.s, { li, r: li.getBoundingClientRect(), fill: li.dataset.fill }]));
	const lis = items.map((s, i) => {
		const li = (was.get(s) || {}).li || document.createElement("li");
		li.dataset.s = s;
		// Filled from the left up to the step that is on, and that one too;
		// a step after it is not, even one seen before going back
		li.classList.toggle("done", i < at && ok[i]);
		li.classList.toggle("now", i === at);
		li.classList.toggle("bad", bad[i]);
		let b = li.firstElementChild;
		if (!b) {
			b = document.createElement("button");
			b.type = "button";
			const n = document.createElement("span");
			n.className = "n";
			const label = document.createElement("span");
			label.className = "label";
			b.append(n, label);
			li.append(b);
		}
		b.dataset.step = s;
		b.disabled = !open[i];
		li.classList.toggle("locked", i <= lockTo);
		b.title = i <= lockTo ? name(s) + ": " + lockWhy() : name(s);
		// (a disabled button shows no tooltip of its own: its row's)
		if (i <= lockTo) li.title = b.title; else li.removeAttribute("title");
		if (i === at) b.setAttribute("aria-current", "step"); else b.removeAttribute("aria-current");
		b.querySelector(".n").textContent = i + 1;
		b.querySelector(".label").textContent = name(s);
		return li;
	});
	if (lis.length !== list.children.length || lis.some((li, i) => list.children[i] !== li)) list.replaceChildren(...lis);
	for (const li of lis) {
		const fill = li.classList.contains("done") || li.classList.contains("now") || li.classList.contains("bad") ? "1" : "0";
		const w = was.get(li.dataset.s);
		li.dataset.fill = fill;
		if (still) continue;
		const r = li.getBoundingClientRect();
		// to its new place and width, from its old; a new one grows from its left edge
		if (w && (Math.abs(w.r.left - r.left) > 0.5 || Math.abs(w.r.width - r.width) > 0.5))
			li.animate([{ transform: `translateX(${w.r.left - r.left}px) scaleX(${w.r.width / r.width})` }, { transform: "none" }],
				{ duration: 520, easing: REF_SPRING });
		else if (!w && was.size) li.animate([{ transform: "scaleX(0)", opacity: 0 }, { transform: "none", opacity: 1 }], { duration: 520, easing: REF_SPRING });
		// filled, or emptied, along its length
		const from = w ? w.fill : "0";
		if (from !== fill && (w || fill === "1"))
			li.firstElementChild.animate([{ backgroundSize: (from === "1" ? "100% 100%, 100% 100%" : "0% 100%, 100% 100%") }, { backgroundSize: (fill === "1" ? "100% 100%, 100% 100%" : "0% 100%, 100% 100%") }],
				{ duration: 520, easing: REF_SPRING });
	}
}

// Three facts under each handheld's name on the Handheld step, the installer's
// own (the site's list had them until zyperos.com's home page was redone)
const HERO_FACTS = {
	"pixel2": [{"value": tr("2 seconds"), "label": tr("From power on to play")}, {"value": "45", "label": tr("Game systems")}, {"value": "2", "label": tr("Players on one handheld")}],
	"brick": [{"value": "45", "label": tr("Game systems")}, {"value": "Wi-Fi", "label": tr("Built in")}, {"value": tr("Card only"), "label": tr("Internal storage is not modified")}],
	"smartpro": [{"value": "45", "label": tr("Game systems")}, {"value": "16:9", "label": tr("Wide screen")}, {"value": "2", "label": tr("Analog sticks")}],
	"smartpros": [{"value": "45", "label": tr("Game systems")}, {"value": "16:9", "label": tr("Wide screen")}, {"value": "2", "label": tr("Analog sticks")}],
	"r36s": [{"value": "45", "label": tr("Game systems")}, {"value": "2", "label": tr("Analog sticks")}, {"value": "Clones", "label": tr("Many clones of the R36 Family work too")}],
	"g350": [{"value": "45", "label": tr("Game systems")}, {"value": "2", "label": tr("Analog sticks")}, {"value": "Rumble", "label": tr("Built in")}],
	"rgb20s": [{"value": "45", "label": tr("Game systems")}, {"value": "2", "label": tr("Analog sticks")}, {"value": "Rumble", "label": tr("Built in")}],
	"brickpro": [{"value": "45", "label": tr("Game systems")}, {"value": "2", "label": tr("Analog sticks")}, {"value": tr("Card only"), "label": tr("Internal storage is not modified")}],
	"rg35xxsp": [{"value": "45", "label": tr("Game systems")}, {"value": "Clamshell", "label": tr("Closes over the screen")}, {"value": "Wi-Fi", "label": tr("Built in")}]
};

// The chosen handheld, large, with its facts (HERO_FACTS)
// and Zyper wagging beside it; the others a strip under it. Nothing until
// one is chosen, or until the site's list is in
function renderHero() {
	const d = state.device && site.info ? site.info[state.device] : null;
	const sec = document.querySelector("section[data-step=device]");
	sec.classList.toggle("chosen", !!d);
	$("hero").hidden = !d;
	if (!d || $("hero").dataset.id === d.id) return;
	$("hero").dataset.id = d.id;
	// As large as fits 280 x 270, in the poster's own proportions, so the
	// model lies exactly over it
	const r = frameOf(d).ratio, fit = Math.min(280, 270 * r);
	$("hero-shot").style.width = fit + "px";
	$("hero-shot").style.height = fit / r + "px";
	$("hero-poster").src = "3d/" + d.model.poster;
	$("hero-name").textContent = DEVICE[d.id];
	$("hero-facts").replaceChildren(...(HERO_FACTS[d.id] || []).map((f) => {
		const div = document.createElement("div");
		const b = document.createElement("b");
		b.textContent = f.value;
		div.append(b, f.label);
		return div;
	}));
	$("hero-say").textContent = testing(d.id)
		? tr("Good choice! It's still in testing on ZyperOS, so tell us how it goes.")
		: tr("Good choice! Next, the card you'll use with it.");
}

// The handheld: the one chosen, or the one a card with ZyperOS names until
// one is chosen by hand
function renderDevice(card) {
	setOn("device", state.device);
	renderHero();
	if (state.step !== "device") return;
	// The subtitle only when it says why one is chosen already, short
	const only = state.cards.length === 1 ? state.cards[0] : card;
	const name = state.device ? (DEVICES.find((x) => x.id === state.device) || {}).name : "";
	// (what the card or the last session says, whichever is picked, so a
	// click on another handheld doesn't take the line away and move the page)
	const sub = only && only.device && DEVICE[only.device] ? tr("This card: {DEVICE}", { DEVICE: DEVICE[only.device] })
		: updatable(only) && DEVICE[only.handheld.device] ? tr("This Flash Drive: {DEVICE}", { DEVICE: DEVICE[only.handheld.device] })
		: state.image && imageFor(state.image, state.device) && state.source === "file" ? tr("Image file {name}: {name2}", { name: state.image.name, name2: name })
		: DEVICE[lastHandheld()] ? tr("Last time: {DEVICE}", { DEVICE: DEVICE[lastHandheld()] })
		: "";
	$("step-sub").textContent = sub;
	$("step-sub").hidden = !sub;
}

// What fills each ZyperOS card, by system (card_usage), asked for once a
// card and again after it's written: state.usage, { id: usage }. Every one
// shows its key, so choosing a card moves nothing
function usageFor(c) {
	if (!c || !c.device || !c.volume) return null;
	if (!(c.id in state.usage)) {
		state.usage[c.id] = null;
		invoke("card_usage", { card: c.id }).then((u) => { state.usage[c.id] = u; renderCards(); }, () => {});
	}
	return state.usage[c.id];
}

// The bar's parts: each system's games (in its color), BIOS, then
// ZyperOS and other files (the rest used), of the whole card; the free room
// is the bar's track. The biggest systems named in its key
// (told apart: the systems named in the key have their own color where it is one the others do not have, or a spare; the
// rest of the systems share one)
const OTHER_FILES = "var(--text-dim)", BIOS_COLOR = "#e5a13a", MORE_COLOR = "#2fb7a8", SPARE = ["#4f8df5", "#d0509a", "#c4443a", "#a05cf0"], KEYED = 4;
const rgbOf = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16));
function barColor(c, used) {
	// how far a color is from the nearest one taken
	const near = (x) => Math.min(...used.map((u) => Math.hypot(...rgbOf(u).map((n, i) => n - x[i])))), v = c && rgbOf(c);
	return v && Math.max(...v) - Math.min(...v) > 45 && near(v) > 90 ? c : SPARE.reduce((a, s) => near(rgbOf(s)) > near(rgbOf(a)) ? s : a);
}
function capParts(c, u) {
	const used = c.size_bytes - c.free_bytes;
	const seen = [BIOS_COLOR, MORE_COLOR, "#7fae1e"];
	const parts = u.systems.map(([tag, bytes], i) => { const color = i < KEYED ? barColor(SYS_COLOR.get(tag), seen) : MORE_COLOR; if (i < KEYED) seen.push(color); return { name: SHELF_NAME[tag] || tr("Other games"), bytes, color }; });
	if (u.bios) parts.push({ name: "BIOS", bytes: u.bios, color: BIOS_COLOR });
	const rest = used - parts.reduce((n, x) => n + x.bytes, 0);
	if (rest > 0) parts.push({ name: tr("ZyperOS and other files"), bytes: rest, color: "var(--mark)", rest: true });
	return parts;
}

// A card the card page leaves out: none, but the Migration Assistant's old card, which can't be the new one, and
// a card with no ZyperOS where it adds to one (migration.js). Zyper says how many are left, not how many are in
let cardLeftOut = () => false;
function renderCards() {
	const list = $("cards");
	for (const c of state.cards) usageFor(c);
	const chosen = selected(), key = JSON.stringify([state.cards, chosen && chosen.id, state.usage, state.stocks, state.stockOk]);
	if (list.dataset.key !== key) list.replaceChildren(...state.cards.map((c) => {
		const b = document.createElement("button");
		b.className = "row card-row";
		b.dataset.id = c.id;
		b.setAttribute("role", "radio");
		b.disabled = !choosable(c);
		// Its line says only what's on it: the system and handheld are in its
		// tag, the reader beside its name
		const [said, warn] = describe(c);
		let what = said;
		if (!warn && !c.flash_drive && c.device) what = [!c.started ? tr("Not started yet") : !c.volume ? tr("Games partition not mounted")
			: contents(c).join(" · ") || tr("No games yet"), typeof c.pico8 === "string" ? p8(c.pico8) : "", c.portmaster ? tr("PortMaster file") : ""].filter(Boolean).join(" · ");
		else if (!warn && !c.flash_drive) what = [tr("No ZyperOS"), ...contents(c)].join(" · ");
		b.innerHTML = `<span class="sd" aria-hidden="true"></span>
			<span class="text"><b><span class="card-name"></span></b><span class="card-what"></span></span><span class="value"></span>`;
		b.querySelector(".sd").classList.toggle("zy", !!c.device);
		b.querySelector(".card-name").textContent = cardFull(c);
		if (c.device && c.version) {
			const badge = document.createElement("span");
			badge.className = "badge";
			badge.textContent = (c.os || "ZyperOS") + " " + c.version + " · " + DEVICE[c.device];
			b.querySelector("b").append(badge);
		}
		const line = b.querySelector(".card-what");
		line.textContent = what;
		line.classList.toggle("warn", warn);
		// How full its games partition is, where this computer can say
		if (c.free_bytes != null && c.size_bytes) {
			const cap = document.createElement("span");
			cap.className = c.device ? "cap" : "cap other";
			const legend = document.createElement("span");
			// a ZyperOS card's key has room for two lines from the start,
			// so it comes in without moving what's below
			legend.className = c.device && c.volume ? "legend keyed" : "legend";
			const u = state.usage[c.id];
			if (u) {
				// by system, each part named with its size on hover, and the
				// biggest in the key
				const parts = capParts(c, u);
				cap.append(...parts.map((x) => {
					const i = document.createElement("i");
					i.style.width = Math.max(0, 100 * x.bytes / c.size_bytes).toFixed(2) + "%";
					i.style.background = x.color;
					i.title = x.name + " · " + size(x.bytes);
					return i;
				}));
				const games = parts.filter((x) => x.name !== "BIOS" && !x.rest);
				const keyed = [...games.slice(0, KEYED), ...parts.filter((x) => x.name === "BIOS" || x.rest)];
				const more = games.slice(KEYED);
				legend.classList.add("cap-key");
				legend.append(...keyed.map((x) => {
					const k = document.createElement("span");
					k.style.setProperty("--key", x.color);
					k.textContent = x.name + " " + size(x.bytes);
					return k;
				}));
				if (more.length) {
					const k = document.createElement("span");
					k.className = "more";
					k.textContent = trn(more.length, "{more} other system {size}", "{more} other systems {size}", { more: more.length.toLocaleString(), size: size(more.reduce((n, x) => n + x.bytes, 0)) });
					k.title = more.map((x) => x.name + " · " + size(x.bytes)).join("\n");
					legend.append(k);
				}
				const free = document.createElement("span");
				free.className = "free";
				free.textContent = tr("{size} free of {cardGB}", { size: size(c.free_bytes), cardGB: cardGB(c.size_bytes) });
				legend.append(free);
			} else {
				const used = document.createElement("i");
				used.style.width = Math.max(0, Math.min(100, 100 * (1 - c.free_bytes / c.size_bytes))).toFixed(1) + "%";
				cap.append(used);
				legend.textContent = tr("{size} free of {cardGB}", { size: size(c.free_bytes), cardGB: cardGB(c.size_bytes) });
			}
			b.querySelector(".text").append(cap, legend);
		}
		// (its size is in the key: "free of"); one this computer can't
		// measure says its size here
		b.querySelector(".value").textContent = c.free_bytes != null && c.size_bytes ? "" : cardGB(c.size_bytes);
		b.classList.toggle("on", c === chosen);
		b.setAttribute("aria-checked", c === chosen);
		return b;
	}));
	list.dataset.key = key;
	// The stock card is written only once the player says so, here
	const stock = state.cards.find(isStock);
	$("stock-ok-row").hidden = !stock;
	if (stock) {
		$("stock-ok").checked = stockAgreed(stock);
		$("stock-ok-note").hidden = !stockAgreed(stock);
		$("stock-ok-text").textContent = tr("Use the card my handheld came with ({cardFull}, {cardGB})", { cardFull: cardFull(stock), cardGB: cardGB(stock.size_bytes) });
	}
	[...list.children].forEach((b, i) => { b.hidden = cardLeftOut(state.cards[i]); });
	const any = state.cards.some((c) => !cardLeftOut(c));
	list.hidden = !any;
	$("no-card").hidden = any;
	const r = resuming();
	const fresh = state.want === "fresh";
	$("no-card-title").textContent = r ? tr("Insert the card from your last session") : !state.listed ? tr("Looking for cards") : fresh ? tr("Insert the microSD card to install ZyperOS on") : tr("Insert your ZyperOS card");
	$("no-card-what").textContent = r ? tr("{card}. Your last session resumes once the card is in.", { card: sessionCardName(r.card) })
		: state.listed ? CARD_WAIT
		: tr("Asking this computer for its removable disks.");
	// which card, and what happens to it, before one is in
	const facts = $("no-card-facts"), say = r || !state.listed || !state.want ? "" : fresh ? "fresh" : "keep";
	facts.hidden = !say;
	if (say && facts.dataset.for !== say) {
		facts.dataset.for = say;
		facts.replaceChildren(...(fresh ? [[tr("Which card"), tr("A new one, or the one in your handheld. 4 GB or larger.")], [tr("It will be erased"), tr("Copy anything you want to keep to this computer first.")]]
			: [[tr("Which card"), tr("The microSD card from your handheld, with ZyperOS on it.")], [tr("It is not erased"), tr("The games and saves on it are kept.")]])
			.concat([[tr("If it does not fit"), tr("A microSD card needs an SD adapter to fit a full-size slot.")]])
			.map(([a, b], i) => h("li", { class: i === 1 && fresh ? "warn" : "" }, h("b", { text: a }), h("span", { text: b }))));
	}
	renderCardSay();
}

// Zyper beside the cards: a jump when one more goes in, then he wags and
// says what he found on the one chosen
function renderCardSay() {
	const shown = state.cards.filter((c) => !cardLeftOut(c)), n = shown.length;
	$("card-say").hidden = !n;
	if (state.cardsSeen !== undefined && n > state.cardsSeen && !stillZyper.matches) {
		const zy = $("card-zy");
		zy.dataset.zy = "jump";
		const [frames, ms] = ZYPER.jump;
		clearTimeout(state.jumpEnd);
		// Back to wagging once the jump's frames have played once
		state.jumpEnd = setTimeout(() => { zy.dataset.zy = "wag"; }, frames * ms);
	}
	state.cardsSeen = n;
	if (!n) return;
	const c = selected() || (n === 1 ? shown[0] : null);
	const r = resuming();
	const wrong = r ? wrongCards(r) : 0;
	// The card chosen is for another handheld: said here, with Use and Keep,
	// not a step on. Kept, it isn't asked again: for an install, as nothing else can be done to it for the one chosen
	const other = !r && selected() ? otherHandheld(selected()) : null;
	const asking = other && state.cardKept !== cardKeptKey();
	$("card-say").classList.toggle("wrong", wrong > 0 || !!asking);
	if (asking) {
		$("card-ask-use").textContent = tr("Use {DEVICE}", { DEVICE: DEVICE[other] });
		$("card-ask-keep").textContent = tr("Keep {DEVICE}", { DEVICE: DEVICE[state.device] });
		$("card-ask-keep").hidden = state.want !== "fresh" && state.want !== "migrate";
	}
	waitShow($("card-ask"), !!asking && ["card", "imp-swap"].includes(state.step));
	let said;
	if (r) said = wrong ? (wrong > 1 ? tr("None of these is the card from your last session. It was {sessionCardName}. Try another card, or start fresh.", { sessionCardName: sessionCardName(r.card) }) : tr("That's not the card from your last session. It was {sessionCardName}. Try another card, or start fresh.", { sessionCardName: sessionCardName(r.card) }))
		: tr("Insert the card from your last session, {sessionCardName}, to continue.", { sessionCardName: sessionCardName(r.card) });
	else if (asking) said = tr("This card is for {THE}. You chose {THE2}.", { THE: THE[other], THE2: THE[state.device] });
	else if (other) said = tr("Keeping {THE}. New Install sets this card up for it.", { THE: THE[state.device] });
	else if (!c) said = tr("{n} cards here. {x}", { n, x: { fresh: tr("Which one do you want to erase and install ZyperOS on?"), update: tr("Which one do you want to update?"), games: tr("Which one do you want to add games to?") }[state.want] || tr("Which one is it?") });
	else if (c.fixed || c.unread || isStock(c) && !stockAgreed(c)) said = describe(c)[0];
	else if (c.locked) said = tr("This one's locked. Slide the switch on its side up.");
	else if (c.device && c.started && c.games) said = trn(c.games, "Found it. Your {os} card already has {games} game on it.", "Found it. Your {os} card already has {games} games on it.", { os: c.os || "ZyperOS", games: c.games.toLocaleString() });
	else if (c.device) said = tr("Found it. This card already has {os} on it.", { os: c.os || "ZyperOS" });
	else said = tr("Found it.");
	if ($("card-said").textContent !== said) $("card-said").textContent = said;
}

// The ZyperOS a Flash Drive's handheld takes on its Update Channel, asked
// once for each handheld and channel (handheld_release), then drawn again
function askDrive(card) {
	if (!updatable(card)) return;
	const key = driveKey(card.handheld);
	if (state.drive[key] || state.driveAsking === key) return;
	state.driveAsking = key;
	invoke("handheld_release", { device: card.handheld.device, test: card.handheld.test }).then(
		(version) => { state.drive[key] = { version }; },
		(e) => { state.drive[key] = { error: String(e) }; },
	).finally(() => {
		state.driveAsking = null;
		render();
	});
}

// Fix a dark screen: offered for an R36S's card that Update card can take
function darkOffered(card) {
	return state.device === "r36s" && !!card && !updatable(card) && !updateBlocked(card);
}

// A board's name and its panel apart: "R36S-V12 · panel 4" is R36S-V12 on
// Panel 4; one whose name doesn't say its panel has its own, or the
// default's (a clone board without one in its name has its own tree)
function boardParts(b) {
	if (b.id === "not-sure" || b.group === "panel") return { name: b.group === "panel" && b.panel ? panelName(b.panel) : trSaid(b.name), panel: "" };
	// A board that uses another model's screen, e.g. the XiFan R36 Pro
	// (K36 · Panel 4 screen). Keep the donor's name with the panel.
	const shared = /^(.*?) \(([^()]+) · Panel ([^()]+) screen\)$/.exec(b.name);
	if (shared) return { name: shared[1], panel: shared[2] + " · " + panelName(shared[3]) };
	const m = /^(.*?)\s*(?:·\s*|\()[Pp]anel ([^)]*)\)?$/.exec(b.name);
	if (m) return { name: m[1], panel: tr("Panel {m}", { m: m[2] }) };
	return { name: b.name, panel: b.clone ? "" : panelName(b.panel || DEFAULT_PANEL) };
}

// A single board without a separate panel (RX6H) still needs a button
// label when the row heading has taken the entire name.
function boardChipText(part, prefix, byPanel) {
	const rest = byPanel ? part.name.replace(panelName(""), "") : part.name.slice(prefix.length).trim();
	return [rest, part.panel].filter(Boolean).join(" · ") || part.name;
}

// The R36S's boards (agreed 2026-12-18): "Not sure" on its own on top, then
// folder tabs, the open one joined to its page; on it one line per model,
// each board a button showing only what sets it apart (its full name on
// hover). Each tab's boards in r36s.rs's order
const BOARD_TABS = [
	[tr("Original Hardware"), (b) => b.group === "common" && !/^Powkiddy/.test(b.name) || b.group === "other" && /^R36XX/.test(b.name),
		[["V12", /^R36S-V12/], ["V21", /^R36S-V21/], ["V22", /^R36S-V22/], ["V30", /^R36S-V30/], [tr("Plus"), /^R36S Plus/],
			["R36H", /^HL-R36H/], ["R36H Pro Max", /^HL-R45H/], ["R46H", /^HL-R46H/], ["R36XX", /^R36XX/]]],
	[tr("Clone boards"), (b) => b.group === "clone",
		[["G80C", /^G80C/], ["K36", /^K36/], ["R36S-V12", /^R36S-V12 (Variant|Type|EE)/], [tr("Ultra"), /^R36 Ultra/], [tr("Soy Sauce (Y3506)"), /^Y3506/]]],
	[tr("Powkiddy"), (b) => b.group === "common" && /^Powkiddy/.test(b.name), []],
	[tr("Other boards"), (b) => b.group === "other" && !/^R36XX/.test(b.name), []],
	[tr("By panel"), (b) => b.group === "panel", []],
];
let boardTab = null;
function boardTabOf(id) {
	const b = (state.boards[state.device] || []).find((x) => x.id === id);
	const t = b && BOARD_TABS.find(([, mine]) => mine(b));
	return t ? t[0] : BOARD_TABS[0][0];
}
function renderBoards() {
	const box = $("boards");
	const boards = state.boards[state.device];
	if (!boards || !(BOARDS[state.device] || PANELS[state.device])) return;
	// (a board's name is printed on it, and Not sure says what to do; a panel has neither)
	$("board-hint").hidden = !PANELS[state.device];
	$("board-where").hidden = !!PANELS[state.device];
	const mk = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text != null) e.textContent = text; return e; };
	if (box.dataset.device !== state.device && PANELS[state.device]) {
		box.dataset.device = state.device;
		const list = mk("div", "list boards board-sure");
		list.setAttribute("role", "radiogroup");
		list.setAttribute("aria-label", tr("Screen panel"));
		for (const b of boards) {
			const o = mk("button", "row");
			o.dataset.value = b.id;
			o.setAttribute("role", "radio");
			const text = mk("span", "text");
			text.append(mk("b", "", trSaid(b.name)));
			if (b.what) text.append(mk("span", "", trSaid(b.what)));
			o.append(text, mk("span", "value"));
			list.append(o);
		}
		box.replaceChildren(list);
		boardTab = null;
	} else if (box.dataset.device !== state.device) {
		box.dataset.device = state.device;
		const sure = mk("div", "list boards board-sure");
		const ns = boards.find((b) => b.id === "not-sure");
		if (ns) {
			const o = mk("button", "row");
			o.dataset.value = ns.id;
			o.setAttribute("role", "radio");
			const text = mk("span", "text");
			text.append(mk("b", "", trSaid(ns.name)), mk("span", "", tr("Installs with {panelName}. If the screen stays black, choose another board and install again.", { panelName: panelName(DEFAULT_PANEL) })));
			o.append(text, mk("span", "value"));
			sure.append(o);
		}
		const tabs = mk("div", "board-tabs"), pages = mk("div", "board-pages");
		tabs.setAttribute("role", "tablist");
		for (const [title, mine, models] of BOARD_TABS) {
			const these = boards.filter((b) => b.id !== "not-sure" && mine(b));
			if (!these.length) continue;
			const t = mk("button", "", title);
			t.type = "button";
			t.dataset.tab = title;
			t.setAttribute("role", "tab");
			t.append(mk("span", "board-n", String(these.length)));
			tabs.append(t);
			const pg = mk("div", "board-page");
			pg.dataset.tab = title;
			pg.setAttribute("role", "tabpanel");
			// the lines: by model where the tab has them; By panel all on
			// one; otherwise one per name
			const lines = [];
			for (const b of these) {
				const part = boardParts(b);
				const model = models.find(([, re]) => re.test(b.name));
				const key = title === tr("By panel") ? tr("Panel") : model ? model[0] : part.name;
				let l = lines.find((x) => x.key === key);
				if (!l) lines.push(l = { key, boards: [] });
				l.boards.push({ b, part });
			}
			for (const l of lines) {
				const line = mk("div", "board-line");
				line.append(mk("span", "board-model", l.key));
				const chips = mk("div", "board-chips");
				chips.setAttribute("role", "radiogroup");
				chips.setAttribute("aria-label", l.key);
				// what the boards on a line share, up to a space or a dash, comes off
				const names = l.boards.map((x) => x.part.name);
				let pre = names.reduce((a, n) => { let i = 0; while (i < a.length && a[i] === n[i]) i++; return a.slice(0, i); });
				if (names.some((n) => n.length > pre.length && !/[\s-]/.test(n[pre.length]))) pre = pre.slice(0, Math.max(pre.lastIndexOf(" "), pre.lastIndexOf("-")) + 1);
				for (const { b, part } of l.boards) {
					const c = mk("button", "board-chip", boardChipText(part, pre, title === tr("By panel")));
					c.type = "button";
					c.dataset.value = b.id;
					c.setAttribute("role", "radio");
					c.title = [part.name, part.panel].filter(Boolean).join(" · ");
					if (b.clone) {
						c.classList.add(b.tested ? "runs" : "untested");
						c.title += b.tested ? " · " + tr("Tested with dArkOS, another system") : " · " + tr("Untested");
					}
					chips.append(c);
				}
				line.append(chips);
				pg.append(line);
			}
			if (these.some((b) => b.clone)) {
				const key = mk("p", "board-key");
				key.append(mk("span", "dot"), tr("Tested with dArkOS, another system"), mk("span", "dot off"), tr("Untested"));
				pg.append(key);
			}
			pages.append(pg);
		}
		box.replaceChildren(sure, tabs, pages);
		// the page opens on the selected board's tab, else Original Hardware
		boardTab = boardTabOf(state.board);
	}
	renderStock();
	const picked = boardFor(state.device, state.action);
	for (const b of document.querySelectorAll("#boards [data-value]")) {
		const on = !!picked && b.dataset.value === picked.id;
		b.classList.toggle("on", on);
		b.setAttribute("aria-checked", on);
	}
	const holds = boardTabOf(state.board);
	for (const t of box.querySelectorAll(".board-tabs > button")) {
		t.setAttribute("aria-selected", t.dataset.tab === boardTab);
		// a dot on the tab that holds the selected board while another is open
		t.classList.toggle("has", state.board !== "not-sure" && t.dataset.tab === holds && boardTab !== holds);
	}
	for (const pg of box.querySelectorAll(".board-page")) pg.hidden = pg.dataset.tab !== boardTab;
	renderMotor();
}

// The box over the boards, and its window: the boards the stock card's own
// device tree is the tree of. The only one is picked (readStock); what the
// card can't tell apart shows together, for the player to pick
let stockWin = null;
function renderStock() {
	$("stock-group").hidden = !BOARDS[state.device];
	if (stockWin && !stockWin.el.isConnected) stockWin = null;
	if (!stockWin) return;
	const s = state.stock, rows = stockBoards(state.device).map((id) => state.boards[state.device].find((b) => b.id === id));
	const picked = boardFor(state.device, state.action);
	const key = state.stockReading ? "reading" : s ? JSON.stringify([s, rows.map((b) => b.id), installTarget(s)]) : "";
	const { what, read, pick, again, done } = stockWin;
	if (what.dataset.key !== key) {
		what.dataset.key = key;
		what.replaceChildren(...(state.stockReading ? [h("p", { text: tr("Reading the card…") })]
			: !s ? [h("ol", {}, h("li", { text: tr("Insert the card your {DEVICE} came with in this computer.", { DEVICE: DEVICE[state.device] }) }), h("li", { text: tr("Click Read Card. The card is only read, never changed.") }))]
			: !rows.length ? [h("p", { text: stockText(s, rows) })]
			: [h("b", { text: trn(rows.length, "{rows} board fits this card", "{rows} boards fit this card", { rows: rows.length.toLocaleString() }) }), h("p", { text: stockText(s, rows) }),
				h("div", { class: "board-chips", role: "radiogroup", "aria-label": tr("Boards that fit this card") }, ...rows.map((b) => {
					const p = boardParts(b);
					return h("button", { type: "button", class: "board-chip", "data-value": b.id, role: "radio", text: [p.name, p.panel].filter(Boolean).join(" · "), onclick: () => { sfx("tap"); setBoard(b.id); stockWin.shut(); boardTab = boardTabOf(b.id); render(); } });
				}))]));
	}
	for (const b of what.querySelectorAll("[data-value]")) {
		const on = !!picked && b.dataset.value === picked.id;
		b.classList.toggle("on", on);
		b.setAttribute("aria-checked", on);
	}
	read.disabled = pick.disabled = state.stockReading;
	const found = !!rows.length && !state.stockReading;
	read.classList.toggle("go", !found);
	// One of them selected: Done takes Read Card's place, and Read Again goes beside the file's button
	const over = found && rows.some((b) => picked && b.id === picked.id), held = document.activeElement === read || document.activeElement === again;
	read.hidden = over;
	again.hidden = done.hidden = !over;
	if (held) (over ? done : read).focus({ preventScroll: true });
	read.textContent = s && !state.stockReading ? tr("Read Again") : tr("Read Card");
}
function stockAsk() {
	// (what a card that could not be read said is over; the boards one fitted stay)
	if (state.stock && !stockBoards(state.device).length) state.stock = null;
	const what = h("div", { class: "stock-what", "aria-live": "polite" });
	const read = h("button", { type: "button", class: "go", text: tr("Read Card"), onclick: () => { sfx("tap"); readStock("read_stock_card"); } });
	const pick = h("button", { type: "button", class: "src-btn", text: tr("Choose a .dtb File…"), onclick: () => { sfx("tap"); readStock("pick_stock_tree"); } });
	const again = h("button", { type: "button", class: "src-btn", text: tr("Read Again"), hidden: "", onclick: () => read.click() });
	const done = h("button", { type: "button", class: "go", text: tr("Done"), hidden: "", onclick: () => { sfx("tap"); stockWin.shut(); } });
	const win = window.zExplain.open({ title: tr("Find the board from its card"), body: [what], foot: [pick, again, h("i"), done, read] });
	if (!win) return;
	stockWin = { ...win, what, read, pick, again, done };
	renderStock();
}
function stockText(s, rows) {
	if (s.error) return sentence(s.error);
	switch (s.found) {
	case "no-card": return tr("That card was not found. Insert the card your handheld came with, then click Read Again.");
	case "several": return tr("There is more than one card with a handheld's own system in this computer. Leave only the one your handheld came with, then click Read Again.");
	case "several-zyperos": return tr("There is more than one ZyperOS card in this computer. Leave only one, or insert the card your handheld came with, then click Read Again.");
	case "unclear": return tr("The card has several .dtb files, and does not say which one your handheld starts.");
	case "unreadable": return tr("{file} could not be read.", { file: s.file });
	case "unread": return tr("This computer has not read that card yet. Take it out, insert it again, then click Read Again.");
	}
	const ours = s.found === "zyperos";
	if (installTarget(s)) return tr("This is the card you are installing on. Insert the card your handheld came with, then click Read Again.");
	if (ours && !s.boards.length) {
		const c = selected(), same = c && (s.key ? s.key === c.key : s.card === c.id);
		return (same ? (state.action === "update" ? tr("This is the card you are updating, and it does not name its board. Insert the card your {DEVICE} came with, then click Read Again.", { DEVICE: DEVICE[state.device] }) : tr("This is the card you are installing on, and it does not name its board. Insert the card your {DEVICE} came with, then click Read Again.", { DEVICE: DEVICE[state.device] })) : tr("This is a ZyperOS card, and it does not name its board. Insert the card your {DEVICE} came with, then click Read Again.", { DEVICE: DEVICE[state.device] }));
	}
	if (!rows.length) return tr("The card fits no board on this list.");
	if (ours && s.named) return tr("This ZyperOS card is set up for {name}. It is selected.", { name: boardParts(rows[0]).name });
	if (rows.length === 1 && !ours) return tr("It is selected.");
	const panel = rows.find((b) => b.group === "panel");
	return (ours ? (panel ? tr("This ZyperOS card names its screen panel, but not its board. Choose the name printed on your board, or {name} if you cannot see it.", { name: boardParts(panel).name }) : tr("This ZyperOS card names its screen panel, but not its board. Choose the name printed on your board, or your handheld's.")) : (panel ? tr("Choose the name printed on your board, or {name} if you cannot see it.", { name: boardParts(panel).name }) : tr("Choose the name printed on your board, or your handheld's.")));
}
// The stock card, or its .dtb kept as a file. A file chooser closed with
// nothing chosen changes nothing
async function readStock(command) {
	if (state.stockReading) return;
	state.stockReading = true;
	render();
	try {
		const s = await invoke(command);
		if (s) {
			state.stock = s;
			// (a ZyperOS card is no card to keep: it may be the one to write)
			if (s.card && !zyper(s)) state.stocks.push({ id: s.card, key: s.key || "" });
			// A new read replaces any inference. Keep a compatible manual
			// choice. An update with no choice keeps its own boot settings.
			const fits = stockBoards(state.device);
			if (fits.length === 1 && stockNames()) {
				if (state.board !== fits[0]) setBoard(fits[0], true);
				boardTab = boardTabOf(state.board);
			} else if (state.boardFromRead || (fits.length && state.action !== "update" && !fits.includes(state.board))) {
				setBoard(null);
			}
		}
	} catch (e) {
		if (state.boardFromRead) setBoard(null);
		state.stock = { error: String(e) };
	}
	state.stockReading = false;
	render();
}

// The rumble motor is asked about, not a switch under the boards, which people missed (the user, 2026-12-23): once a board
// that can take one is picked, or on the way on with Not sure. Its answer is for that board (motorKey): another asks again
function renderMotor() {
	const line = boardKept(state.device, state.action) && motorAsks(), on = line && motorOn();
	$("motor-line").hidden = !line;
	const text = on ? tr("On. The motor runs only when a game rumbles.") : tr("If a rumble motor was added to this {DEVICE}.", { DEVICE: DEVICE[state.device] });
	if (line && $("motor-said").textContent !== text) { $("motor-said").textContent = text; $("motor-ask").textContent = on ? tr("Turn Off") : tr("Rumble motor…"); }
}
// then(): on to what comes next, at once for a board that can't take one. Cancel stays on the boards
// The handheld, still, or with its motor turning and the whole of it buzzing (the user, 2026-12-23)
function motorPic(on) {
	const s = h("span", { class: "motor-pic" + (on ? " buzz" : ""), "aria-hidden": "true" });
	const waves = (d) => `<g class="mp-w"><path d="${d[0]}"/><path d="${d[1]}"/></g>`;
	s.innerHTML = `<svg class="lk-any" viewBox="40 4 250 224"><g class="mp-hh">${window.zHandheld}${on ? `<g transform="translate(165 199) scale(.92)"><circle class="mp-hole" r="17"/><g class="mp-turn"><circle class="mp-rim" r="12"/><path class="mp-mass" d="M-12 0a12 12 0 0 1 24 0z"/></g><circle class="mp-pin" r="2.500"/></g>` : ""}</g>${on
		? waves(["M88 92q-11 24 0 48", "M72 80q-17 36 0 72"]) + waves(["M242 92q11 24 0 48", "M258 80q17 36 0 72"]) : ""}</svg>`;
	return s;
}
// Files on their way from one place to another: dots, one after another (stages.css, .go-dots). They keep time with the
// clock, so a picture drawn again partway goes on from where the last one was
function goDots(cls) {
	const e = h("span", { class: "go-dots" + (cls ? " " + cls : ""), "aria-hidden": "true" }, h("i"), h("i"), h("i"), h("i"));
	e.style.setProperty("--t", -(performance.now() % 1600) + "ms");
	return e;
}
// What they go into takes each one in: it swells as a dot gets there (.go-in), by the same clock. `el` is the
// picture, or something with the picture in it
function goInto(el) {
	const e = el.matches(".sdp") ? el : el.querySelector(".sdp") || el;
	e.classList.add("go-in");
	e.style.setProperty("--t", -(performance.now() % 1600) + "ms");
	return el;
}
// A question in a window, answered by one of two pictures: opts is [{ on, pic, name, what }], had the answer it was given
// before. Picking one shuts it and hands the answer to `pick`; Cancel, Escape and a click beside it answer nothing
function askTwo(title, opts, had, pick) {
	if (document.querySelector(".cu-veil .ask-card") && document.querySelector(".cu-veil .ask-card").parentElement.style.pointerEvents !== "none") return;
	const from = document.activeElement, still = matchMedia("(prefers-reduced-motion: reduce)").matches;
	const shut = () => {
		document.removeEventListener("keydown", key, true);
		if (from && from.isConnected) from.focus({ preventScroll: true });
		if (still) return veil.remove();
		veil.style.pointerEvents = "none";
		veil.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, easing: "ease-in", fill: "forwards" }).onfinish = () => veil.remove();
	};
	const tile = (o) => h("button", { type: "button", class: "tile" + (had === o.on ? " on" : ""), onclick: () => { sfx("tap"); shut(); pick(o.on); } }, o.pic, h("b", { text: o.name }), h("span", { text: o.what }));
	const box = h("div", { class: "cu-card sa-card ask-card", role: "dialog", "aria-modal": "true", "aria-labelledby": "ask-t", tabindex: "-1" },
		h("div", { class: "cu-top" }, h("b", { id: "ask-t", text: title })),
		h("div", { class: "tiles" }, ...opts.map(tile)),
		h("div", { class: "sa-acts" }, h("button", { type: "button", text: tr("Cancel"), onclick: shut })));
	const veil = h("div", { class: "cu-veil sa-veil", onclick: (e) => { /* (not the second click of a double one that opened it) */ if (e.target === veil && e.detail < 2) shut(); } }, box);
	const key = (e) => {
		if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); return shut(); }
		if (e.key !== "Tab") return;
		const l = [...box.querySelectorAll("button")], i = l.indexOf(document.activeElement);
		e.preventDefault(); l[(i + (e.shiftKey ? i < 0 ? 0 : -1 : 1) + l.length) % l.length].focus();
	};
	document.addEventListener("keydown", key, true);
	document.body.append(veil);
	if (!still) {
		veil.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 200 });
		box.animate([{ transform: "scale(.96)" }, { transform: "none" }], { duration: 420, easing: REF_SPRING });
	}
	(box.querySelector(".tile.on") || box).focus({ preventScroll: true });
}
function askMotor(then) {
	if (!motorAsks()) return then();
	const kept = boardKept(state.device, state.action);
	askTwo(tr("Does this {DEVICE} have a rumble motor?", { DEVICE: DEVICE[state.device] }), [
		{ on: false, pic: motorPic(false), name: tr("No rumble motor"), what: kept ? tr("Changes nothing on the card.") : tr("An {DEVICE} does not come with one.", { DEVICE: DEVICE[state.device] }) },
		{ on: true, pic: motorPic(true), name: tr("Has a rumble motor"), what: tr("Runs the added motor only when a game rumbles. Without this, it runs all the time.") },
	], state.motorAsked === motorKey() ? state.motor : null, (on) => { state.motor = on; state.motorAsked = motorKey(); render(); then(); });
}
// Next with a board nothing was answered for (Not sure, as the step opens): asked first
const motorWaits = () => motorAsks() && !boardKept(state.device, state.action) && state.motorAsked !== motorKey();
addEventListener("click", (e) => {
	if (!e.target.closest || !e.target.closest("#next") || $("next").disabled || state.screen !== "main" || state.step !== "board" || !motorWaits()) return;
	e.stopPropagation(); e.preventDefault(); sfx("tap");
	askMotor(() => $("next").click());
}, true);

function renderSource() {
	const rel = document.querySelector('[data-group=source] [data-value="release"]');
	rel.disabled = !state.release && !!state.releaseError;
	const noImage = state.release && state.devices && state.device && !state.devices.includes(state.device);
	$("release-what").textContent = !state.release ? trSaid(state.releaseError) || tr("Looking on GitHub")
		: noImage ? tr("Has no card image for {THE}", { THE: THE[state.device] })
		: tr("Downloaded from GitHub and checked.");
	$("release-what").classList.toggle("warn", !!noImage && state.source === "release");
	$("release-value").textContent = state.release ? state.release : "";
	const line = $("file-what");
	let warn = false;
	if (state.image) {
		const img = state.image;
		$("file-title").textContent = img.name;
		line.textContent = tr("For {THE}", { THE: THE[img.device] }) + " · " + size(img.image_bytes) + (img.checksum ? " · " + tr("checked against the SHA256SUMS beside it") : " · " + tr("no SHA256SUMS beside it"));
		warn = !imageFor(img, state.device);
		$("file-value").textContent = tr("Change");
	} else {
		$("file-title").textContent = tr("Image file");
		line.textContent = tr("An .img or .img.xz on this computer, or drop one here.");
		$("file-value").textContent = tr("Choose");
	}
	if (state.imageError) {
		line.textContent = trSaid(state.imageError);
		warn = true;
	}
	if (state.imageReading) {
		$("file-title").textContent = state.imageReading;
		line.textContent = tr("Reading the image: which handheld it is for, and what it carries");
		$("file-value").textContent = "";
		warn = false;
	}
	line.classList.toggle("warn", warn && state.source === "file");
	setOn("source", state.source);
}

// The review: the card by name, reader, disk and size; each choice with a
// way back to its step; what happens to the card; for an erase, a box to
// checkbox that names the card and its size
// The games selected that the card has already (an erase has none)
function thereCount(plan) {
	if (plan.action === "fresh") return 0;
	return plan.games.filter((x) => x.game && x.game.card && x.game.card !== "new").length;
}
// What Save to Card copies, about: the games (those the card has already only when replaced), box art, PICO-8,
// PortMaster, and audio and video
// The games the card has: replacing one takes only what it adds, and room for the largest beside the copy it replaces
function overThere(l) {
	let t = 0, most = 0;
	for (const x of l) { const was = x.game.card === "new" ? 0 : Math.min(x.bytes, x.game.card_bytes || 0); t += was; most = Math.max(most, was); }
	return t - most;
}
function reviewNeed() {
	const over = state.games.thereDo === "overwrite";
	return picked().filter((x) => over || x.game.card !== "same").reduce((n, x) => n + x.bytes, 0) - (over ? overThere(picked()) : 0) + mediaBytes() + extrasBytes() + avBytes();
}
// What each page asks, in a few words: Help's Coming up, and Next's tooltip
const PAGE_ASKS = { card: tr("Choose the card"), action: tr("Choose what to do"), source: tr("Choose which ZyperOS"), board: tr("Choose the board"),
	setup: tr("Games now or later"), games: tr("Add your games"),
	compress: tr("Choose whether files are compressed. Optional: off unless you turn it on."),
	summary: tr("Check everything before it's written"), review: tr("Check everything before it's written"), "imp-review": tr("Check what's copied, before it starts"),
	"imp-src": tr("Choose what you're migrating from"), "imp-backup": tr("Back up the card you're migrating from"), "imp-sum": tr("Check what's copied"), "imp-swap": tr("Choose the card you're migrating to"), device: tr("Choose the handheld") };
// Whether a choice is still as Restore last session filled it in (sessionRestore): Review's row, and the handheld
function restoredAs(step) {
	const r = state.session.restored, g = state.games;
	if (!r) return false;
	switch (step) {
	case "device": return state.device === r.device && (!r.board || state.board === r.board);
	case "action": return state.action === "games";
	case "files": return JSON.stringify(g.paths.slice().sort()) === r.paths;
	case "compress": return JSON.stringify([g.compress, g.make, g.preset]) === r.makes;
	case "menu:verify": return !!g.checkCopies === r.verify;
	case "menu:keep": return JSON.stringify([!!g.keep, g.keepDir || null]) === r.keep;
	}
	return false;
}
function renderReview(card) {
	if (state.step === "review" && $("games-ask").parentElement.closest(".step").dataset.step !== "review") $("review-ask-home").after($("games-ask"));
	if (state.step !== "review") return;
	if (updateAsk.el && (!card || card.id !== updateAsk.card)) updateAskShut();
	for (const id of ["summary", "review-box", "review-hint", "review-left"]) $(id).hidden = !card;
	if (!card) {
		$("review-name").textContent = tr("The card is not there anymore");
		$("review-detail").textContent = tr("Insert it again, or go back to Card and choose another.");
		$("review-size").textContent = "";
		return;
	}
	const action = state.action;
	const fresh = action === "fresh";
	const drive = action === "drive";
	const plan = planFor(card);
	// The card with its reader; under it, what's on it before this
	$("review-name").textContent = cardFull(card);
	const [line, odd] = describe(card);
	$("review-detail").textContent = odd ? line : tr("On it now: {line}", { line });
	$("review-size").textContent = cardGB(card.size_bytes);

	const rows = [
		["device", tr("Handheld"), (plan.keep ? (PANELS[state.device] ? (plan.board ? tr("{DEVICE} · Panel: the card's own, {boardLabel}", { DEVICE: DEVICE[state.device], boardLabel: boardLabel(plan.board) }) : tr("{DEVICE} · Panel: the card's own", { DEVICE: DEVICE[state.device] })) : (plan.board ? tr("{DEVICE} · Board: the card's own, {boardLabel}", { DEVICE: DEVICE[state.device], boardLabel: boardLabel(plan.board) }) : tr("{DEVICE} · Board: the card's own", { DEVICE: DEVICE[state.device] }))) : (plan.board ? DEVICE[state.device] + " · " + boardLabel(plan.board) : DEVICE[state.device])) + (plan.motor ? " · " + tr("rumble motor added") : "")],
		["action", tr("What to do"), fresh ? tr("New Install")
			: drive ? tr("Update over Flash Drive") : tr("Update")],
	];
	if (fresh) rows.push(["setup", tr("Games"), plan.later ? tr("Later") : tr("Now")]);
	// The handheld's own Update Channel picks it: nothing to change here
	if (drive) rows.push([null, "ZyperOS", tr("ZyperOS {driveVersion}, from GitHub", { driveVersion: driveVersion(card) }) + " · " + tr("{channel} channel", { channel: channel(card.handheld) })]);
	else rows.push(["source", "ZyperOS", state.source === "file" && state.image
		? (state.image.checksum ? state.image.name : tr("{name}, no SHA256SUMS beside it", { name: state.image.name })) : tr("Latest release {release}", { release: state.release || "" })]);
	// Two to a line, each its label, value and Change on one line, the values
	// lined up; ZyperOS (an image file's name can be long) across both,
	// last, and so the last of an odd number
	const wideRow = (r) => r[0] === "source" || r[0] === null, last = wideRow;
	const order = ["device", "action", "setup"];
	rows.sort((a, b) => last(a) - last(b) || order.indexOf(a[0]) - order.indexOf(b[0]));
	// A half with no other beside it (an odd run between wide ones) is wide
	const alone = new Set();
	for (let i = 0, run = 0; i <= rows.length; i++) {
		if (i < rows.length && !wideRow(rows[i])) { run++; continue; }
		if (run % 2) alone.add(i - 1);
		run = 0;
	}
	const sum = $("summary");
	for (const r of rows) r[3] = restoredAs(r[0]);
	const key = JSON.stringify(rows);
	if (sum.dataset.key !== key) sum.replaceChildren(...rows.map(([step, key, value, restored], i) => {
		const r = document.createElement("div");
		r.className = "row" + (wideRow([step, key]) || alone.has(i) ? " wide" : "");
		const k = document.createElement("span");
		k.className = "key";
		k.textContent = key;
		const v = document.createElement("span");
		v.className = "text";
		const b = document.createElement("b");
		b.textContent = value;
		b.title = value;
		v.append(b);
		if (restored) v.append(Object.assign(document.createElement("span"), { className: "tag-restored", textContent: tr("Restored"), title: tr("From your last session") }));
		const change = document.createElement("button");
		change.className = "link";
		change.type = "button";
		change.dataset.goto = step;
		change.textContent = tr("Change");
		change.setAttribute("aria-label", tr("Change {key}", { key: trLow(key) }));
		change.hidden = !step;
		r.append(k, v, change);
		return r;
	}));
	if (sum.dataset.key !== key) { sum.dataset.key = key; fitSummary(); }

	const has = contents(card);
	// What happens, one sentence a line, in small groups; a warning ({ warn })
	// on its own line in the warning color
	const groups = drive
		? [[tr("Copies the {x} update to the handheld.", { x: ["ZyperOS", driveVersion(card)].filter(Boolean).join(" ") }), tr("Keeps the games, music and saves on the card.")]]
		: fresh
			// The warning alone, with its checkbox
			? [[{ warn: (has.length ? tr("Erases everything on the card, including {has}.", { has: trList(has) }) : tr("Erases everything on the card.")) }]]
			: [[tr("Keeps the games, music and saves on the card.")]];
	// What was chosen that can't go on this card, and why: above the box,
	// which says only what happens
	const left = [];
	// An update to a release older than the card's (an image file says no
	// version: not known)
	if (!drive && !fresh && state.source !== "file" && state.release && card.version && older(state.release, card.version))
		left.push({ warn: tr("ZyperOS {release} is older than the card's ZyperOS {version}.", { release: state.release, version: card.version }) });
	state.games.overSaid = null;
	$("review-left").hidden = !left.length;
	$("review-left").replaceChildren(...left.map((x) => {
		const p = document.createElement("p");
		p.className = "line warn";
		p.textContent = x.warn;
		return p;
	}));
	$("review-what").replaceChildren(...groups.map((g) => g.filter(Boolean)).filter((g) => g.length).map((g) => {
		const para = document.createElement("p");
		para.append(...g.map((line) => {
			const l = document.createElement("span");
			l.className = "line" + (line.warn ? " warn" : "");
			l.textContent = line.warn || line;
			return l;
		}));
		return para;
	}));
	$("review-box").classList.toggle("erase", fresh);
	$("erase-row").hidden = !fresh;
	$("verify-data-row").hidden = !fresh;
	$("verify-data").checked = state.verifyData;
	$("erase-check").checked = fresh && state.eraseFor === eraseKey(card);
	// (pulsing in red until it's selected)
	$("review-box").classList.toggle("arm", fresh && !$("erase-check").checked);
	$("erase-text").textContent = tr("Erase SD card: {cardFull}, {cardGB}", { cardFull: cardFull(card), cardGB: cardGB(card.size_bytes) });
	// a New Install with its games now: ZyperOS is written first, and the steps before can't be changed after
	$("erase-lock").hidden = !gamesFirst();
	renderReviewDl();
	$("review-hint").textContent = drive ? "" : gamesFirst()
		? tr("Next: Add Files while ZyperOS installs. Your computer may ask for your password or fingerprint.")
		: tr("Your computer may ask for your password or fingerprint.");
	$("review-hint").hidden = drive;
}

// The version Update over Flash Drive copies, once GitHub has said it
function driveVersion(card) {
	const offer = updatable(card) && state.drive[driveKey(card.handheld)];
	return offer && offer.version ? offer.version : "";
}

// What the write does, from the choices: the card, the device, the action,
// the PICO-8 zip and PortMaster's file when they go, where PICO-8 goes, the
// board, and whether the finished page says to add PortMaster later
function planFor(card) {
	const action = state.action;
	// Update over Flash Drive takes nothing but the update
	if (action === "drive")
		return { card, device: state.device, action, pico8: null, rides: false, board: null, portmaster: false,
			version: driveVersion(card) };
	// Add games takes nothing but the games
	if (action === "games") {
		const games = picked();
		return { card, device: state.device, action, pico8: pico8Sends() ? state.pico8 : null, rides: false, board: null, portmaster: pmSends(),
			games, bytes: games.reduce((n, g) => n + g.bytes, 0),
			made: games.filter((g) => g.make === "hive" || g.make === "chd").length,
			zips: games.filter((g) => g.make === "zip" || g.make === "unpack").length,
			keepDir: (state.games.compress || avChanges()) && state.games.keep ? state.games.keepDir : null, audio: avPicks() };
	}
	// (PICO-8 and PortMaster: on Add Files, with the games, after the write)
	const board = boardFor(state.device, action);
	return { card, device: state.device, action, pico8: null, rides: false, board, motor: motorOn(), keep: boardKept(state.device, action),
		portmaster: false,
		// The handheld's first start sets the card up (install.rs's FreshLater)
		later: action === "fresh" && state.setup === "later",
		// Add games now, and Update card with anything added: sent once
		// ZyperOS is on
		...(gamesFirst() ? gamesPlan() : {}) };
}

// The games part of a job: those selected, and how they are made
function gamesPlan() {
	const games = picked();
	return { games, gamesNow: true, bytes: games.reduce((n, g) => n + g.bytes, 0),
		gamesPico8: pico8Sends() ? state.pico8 : null, gamesPm: pmSends(),
		made: games.filter((g) => g.make === "hive" || g.make === "chd").length,
		zips: games.filter((g) => g.make === "zip" || g.make === "unpack").length,
		keepDir: (state.games.compress || avChanges()) && state.games.keep ? state.games.keepDir : null, audio: avPicks() };
}

// ---- Add games -------------------------------------------------------------

// A game's shelf: the one found. One with no shelf known is with the games
// that can't be added
function shelfOf(g) {
	return g.tag || null;
}

// `path` is `root` or in it
function under(path, root) {
	return path === root || path.startsWith(root + "/") || path.startsWith(root + "\\");
}

// The games that can be added: a shelf known, from a folder still picked
// (one taken away takes its games, with no new look), none refused
function addable() {
	const g = state.games;
	if (!g.scan) return [];
	if (memo && memo.addable) return memo.addable;
	// (kept while the look, its folders and the games Save to Card turned away are the same: the folder list and the
	// look are replaced, never changed in place; refused only grows, at Save to Card' check)
	const a = ADDABLE;
	if (a.scan !== g.scan || a.paths !== g.paths || a.refused !== g.refused || a.n !== g.refused.size) {
		Object.assign(a, { scan: g.scan, paths: g.paths, refused: g.refused, n: g.refused.size,
			out: g.scan.games.filter((x) => x.tag && g.paths.some((p) => under(x.path, p)) && !g.refused.has(x.id)) });
	}
	if (memo) memo.addable = a.out;
	return a.out;
}
const ADDABLE = { scan: null, paths: null, refused: null, n: 0, out: [] };

// The games selected, each with its shelf, what it is made into there, at
// which quality, and about how big that is: {id, name, tag, make, preset, bytes}
function picked() {
	const g = state.games;
	if (!g.scan) return [];
	if (memo && memo.picked) return memo.picked;
	// each game's entry kept from the last time, while what it's made from is the same: the choices for every
	// game (Compress, Basic, the format and quality chosen, the sizes measured) and its own (its game, its own
	// format and quality). A click then works out only the game it changed, not every one selected
	const all = [g.compress, g.make, g.preset, MEASURED.size].join("\n");
	if (PICK.all !== all) { PICK.all = all; PICK.of = new WeakMap(); }
	const out = addable().filter((x) => g.on.has(x.id)).map((x) => {
		const own = g.own[x.id], om = own ? own.make : null, op = own ? own.preset : null;
		let c = PICK.of.get(x);
		if (!c || c.om !== om || c.op !== op || c.name !== x.name || c.tag !== x.tag || c.bytes !== x.bytes || c.makes !== x.makes || c.info !== x.info) {
			const make = makeOf(x), preset = presetOf(x);
			c = { om, op, name: x.name, tag: x.tag, bytes: x.bytes, makes: x.makes, info: x.info,
				e: Object.freeze({ id: x.id, name: x.name, tag: shelfOf(x), make, preset, bytes: estimateOf(x, make, preset), conv: convertible(x), game: x }) };
			PICK.of.set(x, c);
		}
		return c.e;
	});
	if (memo) memo.picked = out;
	return out;
}
// (picked's entries, by game, and what every one was made with)
const PICK = { all: null, of: new WeakMap() };
// The games selected that can be compressed (picked's conv), kept for the redraw as picked is
function pickedConvertible() {
	if (memo && memo.conv) return memo.conv;
	const out = picked().filter((x) => x.conv);
	if (memo) memo.conv = out;
	return out;
}

// ---- BIOS ---------------------------------------------------------------
//
// The BIOS the selected games need on their shelves (games.rs's needs, from
// config/systems.cfg by bios.rs), then the optional ones of those shelves.
// Each: on the card already (a good copy), one of the player's to copy (a
// file the look found by its name, or one chosen), or missing. Never
// downloaded; a game is copied without its BIOS all the same

// Every BIOS file found: those the BIOS panel's Look in a folder gave, the
// only way BIOS files are added (the games' look takes nothing from a BIOS
// folder, and leaves BIOS files out)
function biosAllFound() {
	return state.games.biosFound;
}

// The BIOS rows: those the games selected need, the optional ones of their
// shelves, any other found among the player's files, suggested, and every
// one already in the card's Bios folder: [bios, games needing it]
function biosNeeded() {
	if (memo && memo.bios) return memo.bios;
	const out = biosNeededNow();
	if (memo) memo.bios = out;
	return out;
}
function biosNeededNow() {
	const known = biosKnown();
	if (!known) return [];
	const on = picked();
	const need = new Map();
	for (const x of on) {
		const k = x.tag && x.game.needs ? x.game.needs[x.tag] : null;
		if (k) need.set(k, (need.get(k) || 0) + 1);
	}
	const tags = new Set(on.map((x) => x.tag).filter(Boolean));
	const found = new Set(biosAllFound().map((f) => f.key));
	const g = state.games;
	const onCard = new Set(((g.scan && g.scanCard === g.biosInfoFor ? g.scan.bios_on_card : g.biosInfo && g.biosInfo.on_card) || []).map((x) => x[0]));
	return known
		.filter((b) => (b.with ? need.has(b.with) : b.optional ? tags.has(b.tag) : need.has(b.key)) || found.has(b.key) || onCard.has(b.key))
		.map((b) => [b, need.get(b.key) || 0]);
}

// Every BIOS the installer knows, and those on the card: the look's, else
// bios_info's, asked for the card chosen (the panel works with no game
// folder looked through)
window.zBiosKnown = () => biosKnown();
function biosKnown() {
	const g = state.games, card = gamesCard(), id = card ? card.id : null;
	if (g.biosInfoFor !== id) {
		g.biosInfoFor = id;
		invoke("bios_info", { card: id }).then((i) => { if (g.biosInfoFor === id) { g.biosInfo = i; render(); } }, () => {});
	}
	return (g.scan && g.scan.bios_known) || (g.biosInfo && g.biosInfo.known) || null;
}

// A BIOS's copy on the card, and the player's to copy, by key: none for
// one whose delete waits for Save to Card (biosGone)
function biosGone(key) {
	return cardStage.some((x) => x.key === "bios\n" + key);
}
function biosOnCard(key) {
	const g = state.games;
	if (biosGone(key)) return null;
	const list = g.scan && g.scanCard === g.biosInfoFor ? g.scan.bios_on_card : g.biosInfo && g.biosInfo.on_card;
	const c = list ? list.find((x) => x[0] === key) : null;
	return c ? { name: c[1], good: c[2], bytes: c[3] } : null;
}
function biosMine(key) {
	const g = state.games;
	if (g.bios[key]) return g.bios[key];
	// One the look found, a good copy first; not over a good one on the card
	const card = biosOnCard(key);
	if (card && card.good) return null;
	const found = biosAllFound().filter((f) => f.key === key);
	return found.find((f) => f.good) || found[0] || null;
}

// The BIOS files to copy: the player's good copies for the rows shown, but
// those the player said not to
function biosPicks() {
	return biosNeeded().filter(([b]) => !state.games.biosSkip.has(b.key)).map(([b]) => biosMine(b.key))
		.filter((f) => f && f.good).map((f) => ({ key: f.key, path: f.path }));
}

// What becomes of a BIOS file found, for its row in the BIOS list: what it says, whether its box is selected (null:
// it has none, nothing of it to copy), and whether it's a warning
function biosFate(f) {
	const mine = biosMine(f.key), card = biosOnCard(f.key);
	if (!f.good) return { text: tr("Wrong size: not copied"), on: null, warn: true };
	if (card && card.good && !(mine && mine.path === f.path)) return { text: tr("Already on the card"), on: null };
	if (!mine || mine.path !== f.path) return { text: tr("Second copy: not copied"), on: null };
	if (state.games.biosSkip.has(f.key)) return { text: tr("Not copied"), on: false };
	return { text: tr("Found") + " · " + tr("copied at {SAVE}", { SAVE }), on: true };
}
function biosSelect(key, on) {
	if (on) state.games.biosSkip.delete(key); else state.games.biosSkip.add(key);
	render();
}

// A good copy comes with the migration (migration.js: its BIOS files going to the card)
function biosComing(b) {
	return !!window.zMigBios && window.zMigBios(b) === "goes";
}

// The BIOS file a game needs, by key, or null. A look says it of each game; the card's list has only the game's file, which
// tells for all but a zipped Famicom Disk System game
const DISC_FILE = /\.(m3u|chd|cue|ccd|toc|iso|cso|img|pbp|mdf|cbn|bin|mds|hive|gdi|cdi)$/i;
function biosNeedOf(x, missing) {
	if (x.needs) return x.needs[x.tag] || null;
	const f = x.file || "", b = missing.find(([m]) => m.tag === x.tag && (m.key.endsWith("-disc") ? DISC_FILE.test(f) : m.key.endsWith("-fds") ? /\.fds$/i.test(f) : true));
	return b ? b[0].key : null;
}

function biosFile(b) {
	return b.names[0].split("/").pop();
}

// Add Files' sources, each a button with what it holds beside it, in the
// warning color when it needs the player (a BIOS file missing or the wrong
// size), and its pane under it: one open at a time, closed by Esc, a click
// outside it, or its button again
function foldSummaries() {
	const g = state.games;
	const out = {};
	out.sources = !g.paths.length ? [""]
		: !g.scan ? [(trn(g.paths.length, "{paths} place", "{paths} places", { paths: g.paths.length.toLocaleString() }))]
		: [(trn(addable().length, "{addable} game", "{addable} games", { addable: (addable().length).toLocaleString() }))];
	const w = g.media, m = mediaOf();
	const on = [w.details && "details", w.covers && tr("box art"), w.videos && "videos"].filter(Boolean);
	const bytes = (w.covers ? m.covers : 0) + (w.videos ? m.videos : 0);
	out.media = !g.scan || !picked().length ? [""] : !on.length ? ["off"] : [bytes ? size(bytes) : on.length === 3 ? "on" : on.join(", ")];
	let missing = 0, wrong = 0, copy = 0;
	for (const [b] of biosNeeded()) {
		const mine = biosMine(b.key), card = biosOnCard(b.key);
		if (mine && !mine.good) wrong++;
		else if (mine && mine.good) { if (!g.biosSkip.has(b.key)) copy++; }
		else if (biosComing(b)) continue;
		else if (card && !card.good) wrong++;
		else if (!card && !b.optional) missing++;
	}
	const parts = [missing && trn(missing, "{missing} missing", "{missing} missing", { missing }), wrong && tr("{wrong} wrong size", { wrong }), copy && tr("{copy} to copy", { copy })].filter(Boolean);
	out.bios = [parts.join(" · ") || tr("All set"), missing + wrong > 0, { missing, wrong }];
	return out;
}
function renderFolds() {
	if (state.step !== "games") return;
	const sums = foldSummaries();
	for (const k of ["sources", "media", "bios"]) {
		const sum = $(k + "-sum");
		sum.textContent = sums[k][0];
		sum.classList.toggle("warn", !!sums[k][1]);
		if (k === "bios") Object.assign(sum.dataset, sums[k][2]);
	}
	$("sources-none").hidden = state.games.paths.length > 0;
	$("src-files").title = !state.games.paths.length ? tr("Add the folders or files your games are in.") : tr("{pathsSaid} added", { pathsSaid: pathsSaid() }) + " · " + tr("See, add or remove");
	$("media-none").hidden = !$("media-pane").hidden;
}
// The pane under its button, at the button's left edge, moved left only as
// far as it must to fit
function popAt(pop, anchor) {
	pop.hidden = false;
	const host = pop.offsetParent || document.body;
	const h = host.getBoundingClientRect(), r = anchor.getBoundingClientRect();
	const room = document.documentElement.clientWidth - 8;
	const left = Math.max(8, Math.min(r.left, room - pop.offsetWidth));
	pop.style.left = (left - h.left + host.scrollLeft) + "px";
	pop.style.top = (r.bottom + 4 - h.top + host.scrollTop) + "px";
	// a tab's pane joins its tab with a square corner only when it starts
	// under it (one moved left to fit sits under nothing)
	pop.classList.toggle("under-tab", Math.abs(left - r.left) < 1);
}
function popClose() {
	for (const p of document.querySelectorAll(".src-pop:not([hidden])")) p.hidden = true;
	for (const b of document.querySelectorAll("[data-pop]")) b.setAttribute("aria-expanded", "false");
}
function popOpen(id, anchor) {
	const pop = $(id);
	popClose();
	popAt(pop, anchor);
	anchor.setAttribute("aria-expanded", "true");
	if (id === "pop-media") artKept();
	const f = pop.querySelector("button:not([disabled]), input:not([disabled]), select:not([disabled])");
	if (f) f.focus({ preventScroll: true });
}
document.addEventListener("click", (e) => {
	// Inside or outside by where the click landed: its path, taken as it was
	// sent, still holds what it was on when the click redrew that (a folder's
	// ×, a system's line in the list)
	const path = e.composedPath().filter((n) => n.nodeType === 1);
	const at = (sel) => path.find((n) => n.matches(sel));
	const b = at("[data-pop]");
	if (b) {
		if ($(b.dataset.pop).hidden) popOpen(b.dataset.pop, b); else popClose();
		return;
	}
	// Add: its menu, over the pane it's in
	const add = at("[data-addmenu]");
	const m = $("add-menu");
	if (add) {
		if (!m.hidden && m.anchor === add) { m.hidden = true; return; }
		m.anchor = add;
		const k = add.dataset.addmenu;
		$("games-folders").querySelector("small").textContent = tr("everything inside");
		$("games-files").querySelector("small").textContent = k ? (k === "videos" ? tr("single videos") : k === "books" ? tr("single books") : tr("single songs")) : tr("single games");
		popAt(m, add);
		m.querySelector("button").focus({ preventScroll: true });
		return;
	}
	if (at("#add-menu")) { m.hidden = true; return; }
	if (!at(".src-pop")) popClose();
	else m.hidden = true;
});
// Esc closes the top one: Add's menu, then the pane
document.addEventListener("keydown", (e) => {
	if (e.key !== "Escape") return;
	const m = $("add-menu");
	const open = [...document.querySelectorAll(".src-pop:not([hidden])")];
	if (!open.length) return;
	e.preventDefault();
	e.stopImmediatePropagation();
	if (!m.hidden) { m.hidden = true; if (m.anchor) m.anchor.focus({ preventScroll: true }); return; }
	const b = document.querySelector(`[data-pop="${open[0].id}"]`);
	popClose();
	if (b) b.focus({ preventScroll: true });
}, true);
$("add-menu").addEventListener("keydown", (e) => {
	if (e.key !== "ArrowDown" && e.key !== "ArrowUp") return;
	e.preventDefault();
	const items = [...$("add-menu").querySelectorAll("button")];
	const i = items.indexOf(document.activeElement);
	items[(i + (e.key === "ArrowDown" ? 1 : items.length - 1)) % items.length].focus();
});

function renderBios() {
	const g = state.games;
	const rows = biosNeeded();
	const panel = $("bios-panel");
	// From the start, so the page says it's where BIOS files go too: what
	// the games selected need once there are some
	panel.hidden = false;
	const forGames = rows.some(([b, n]) => n > 0 || b.optional);
	const carded = rows.some(([b]) => biosOnCard(b.key));
	$("bios-sub").textContent = !(g.scan && g.scan.games.length)
		? tr("Some games start only with their system's BIOS file. Find yours with Add.") + (carded ? " " + tr("Those already on the card are listed.") : "")
		: forGames ? ""
		: tr("None of your selected games needs a BIOS file.") + (carded ? " " + tr("Those listed are already on the card.") : "");
	renderFolds();
	const look = $("bios-look");
	look.disabled = g.biosLooking;
	look.classList.toggle("busy", !!g.biosLooking);
	// The good copies found that the card hasn't, suggested
	const fresh = new Set(biosAllFound().filter((f) => f.good && !(biosOnCard(f.key) || {}).good && !g.biosSkip.has(f.key)).map((f) => f.key));
	const note = $("bios-found");
	note.textContent = g.biosNote || (fresh.size ? (trn(fresh.size, "{fresh} found to copy", "{fresh} found to copy", { fresh: fresh.size.toLocaleString() })) : "");
	note.hidden = !note.textContent;
	note.classList.toggle("warn", !!g.biosNote);
	// Grouped: those the games selected need (the ones that need the player
	// first: missing, a wrong copy, one found to copy), those on the card,
	// then the optional ones, folded. Never by its box, so selecting one
	// leaves it where it is
	const need = ([b]) => {
		const mine = biosMine(b.key), card = biosOnCard(b.key);
		if (mine && !mine.good) return 0;
		if (!mine && !(card && card.good)) return 0;
		if (mine && mine.good) return 1;
		return 2;
	};
	const sorted = rows.slice().sort((x, y) => need(x) - need(y));
	const needed = sorted.filter(([b, n]) => !b.optional && n > 0);
	// (one whose delete waits for Save to Card stays here, saying so)
	const onCard = sorted.filter((r) => !needed.includes(r) && (biosOnCard(r[0].key) || biosGone(r[0].key)) && !biosMine(r[0].key));
	const optional = sorted.filter((r) => !needed.includes(r) && !onCard.includes(r));
	const groups = [[tr("Needed by the selected games"), needed], [tr("Already on the card"), onCard], [tr("Optional"), optional]];
	const shown = groups.flatMap(([, r]) => r);
	const key = JSON.stringify([g.biosAll, g.biosAsk, !!g.biosDeleting, groups.map(([, r]) => r.map(([b, n]) => [b.key, n, biosMine(b.key), biosOnCard(b.key), biosGone(b.key), g.biosSkip.has(b.key)]))]);
	const box = $("bios-rows");
	if (box.dataset.key === key) return;
	box.dataset.key = key;
	const row = ([b, n]) => {
		// The whole row chooses the player's copy of it (all but its box)
		const r = document.createElement("div");
		r.className = "bios-row";
		r.dataset.bios = b.key;
		r.setAttribute("role", "button");
		r.tabIndex = 0;
		r.style.setProperty("--sys", SYS_COLOR.get(b.key.split("-")[0]) || "var(--text-dim)");
		const name = document.createElement("span");
		name.className = "bios-name";
		name.textContent = biosFile(b);
		const what = document.createElement("span");
		what.className = "bios-what";
		what.textContent = b.optional ? tr("Optional, for {what}", { what: trSaid(b.what) }) : tr("For {what}", { what: trSaid(b.what) }) + (n ? " · " + trn(n, "{n} game selected", "{n} games selected", { n: n.toLocaleString() }) : "");
		const st = document.createElement("span");
		st.className = "bios-state";
		const card = biosOnCard(b.key), mine = biosMine(b.key);
		const skip = state.games.biosSkip.has(b.key);
		if (mine && mine.good && skip) {
			st.textContent = tr("Not copied");
			st.title = mine.path;
		} else if (mine && mine.good) {
			sayText(st, card && card.good ? tr("Replaces the card's") : tr("Copied from your files at {SAVE}", { SAVE }));
			st.classList.add("good");
			st.title = mine.path;
		} else if (mine) {
			st.textContent = tr("Wrong size: {size}", { size: size(mine.bytes) });
			st.classList.add("warn");
			st.title = tr("{path} is no size a good copy of {biosFile} is. It will not be copied.", { path: mine.path, biosFile: biosFile(b) });
		} else if (biosGone(b.key)) {
			sayText(st, tr("Deleted at {SAVE}", { SAVE }));
			st.classList.add("warn");
		} else if (card && card.good) {
			st.textContent = tr("On the card");
			st.classList.add("good");
		} else if (card) {
			st.textContent = tr("On the card, wrong size");
			st.classList.add("warn");
		} else {
			st.textContent = b.optional ? tr("Not on the card") : trn(n, "Missing: it will not start", "Missing: they will not start");
			if (!b.optional) st.classList.add("warn");
		}
		r.title = (mine ? tr("Click to choose another copy of {biosFile}", { biosFile: biosFile(b) }) : tr("Click to choose your copy of {biosFile}", { biosFile: biosFile(b) }));
		r.setAttribute("aria-label", r.title);
		// Its box: selected, the player's good copy goes onto the card (a new
		// one selected); greyed with nothing of theirs good to copy
		const tick = document.createElement("input");
		tick.type = "checkbox";
		tick.className = "bios-tick";
		tick.dataset.biosTick = b.key;
		const can = !!(mine && mine.good);
		tick.disabled = !can;
		tick.checked = can && !skip;
		tick.title = can ? (skip ? tr("Not copied onto the card: select to copy it") : plainSave(tr("Copied at {SAVE}: deselect to leave it out", { SAVE })))
			: tr("Nothing of yours to copy: click the row to choose your copy");
		tick.setAttribute("aria-label", tr("Copy {biosFile} onto the card", { biosFile: biosFile(b) }));
		r.append(tick, name, st, what);
		r.title = what.textContent + ". " + r.title;
		// On the card (and nothing of the player's to copy over it): Delete,
		// asking first in the row
		if (card && !mine) {
			const del = h("button", { type: "button", class: "link warn bios-del", "data-bios-del": b.key, text: tr("Delete"),
				title: tr("Delete {biosFile} from the card", { biosFile: biosFile(b) }), disabled: !!g.biosDeleting });
			r.append(del);
			if (g.biosAsk === b.key) r.append(h("div", { class: "bios-ask" },
				tr("Delete {biosFile} from the card?", { biosFile: biosFile(b) }) + (b.optional ? "" : " " + tr("Games that need it will not start.")),
				h("button", { type: "button", class: "link warn", "data-bios-yes": b.key, text: tr("Delete"), disabled: !!g.biosDeleting }),
				h("button", { type: "button", class: "link", "data-bios-no": b.key, text: tr("Cancel") })));
		}
		return r;
	};
	const out = [];
	for (const [title, r] of groups) {
		if (!r.length) continue;
		if (title === tr("Optional")) {
			const f = document.createElement("button");
			f.type = "button";
			f.className = "bm-fold";
			f.id = "bios-all";
			f.setAttribute("aria-expanded", String(!!g.biosAll));
			f.textContent = (g.biosAll ? tr("Optional ({r}) ▾", { r: r.length }) : tr("Optional ({r}) ▸", { r: r.length }));
			out.push(f);
			if (g.biosAll) out.push(...r.map(row));
			continue;
		}
		const h = document.createElement("div");
		h.className = "bm-h";
		h.textContent = title;
		out.push(h, ...r.map(row));
	}
	box.replaceChildren(...out);
}

$("card-check").addEventListener("click", async () => {
	const g = state.games, card = selected();
	g.cardChanged = false;
	g.cardAsk++;
	render();
	if (!card) return;
	try {
		await invoke("index_card", { card: card.id, again: true });
	} catch (err) {
		g.error = sentence(String(err));
	}
	// The BIOS panel and the games found, looked for again in what was read
	g.biosInfoFor = undefined;
	delete state.usage[card.id];
	if (g.paths.length) scanGames();
	else render();
});
$("bios-rows").addEventListener("click", (e) => {
	if (!e.target.closest("#bios-all")) return;
	e.stopPropagation();
	state.games.biosAll = !state.games.biosAll;
	render();
	$("bios-all").focus({ preventScroll: true });
}, true);
// Add BIOS Files…: one or several files from anywhere, each to the system it's for. Whether any was added
async function addBios() {
	const g = state.games, got = await invoke("add_bios").catch((e) => { window.zToast(sentence(String(e))); return null; });
	if (!got) return false;
	const [found, other] = got, have = new Set(biosAllFound().map((f) => f.path)), bad = found.filter((f) => !f.good);
	g.biosFound.push(...found.filter((f) => !have.has(f.path)));
	for (const f of found) g.biosSkip.delete(f.key);
	if (other.length) window.zToast(trn(other.length, "“{other}” is not a BIOS file ZyperOS uses", "{other2} of these are not BIOS files ZyperOS uses", { other: other[0], other2: other.length }));
	else if (bad.length) window.zToast(tr("“{pop}” is the wrong size, so it is not copied", { pop: bad[0].name.split("/").pop() }));
	render();
	return found.some((f) => f.good);
}
window.zAddBios = addBios;
$("bios-look").addEventListener("click", async () => {
	const g = state.games;
	if (g.biosLooking) return;
	g.biosLooking = true;
	render();
	try {
		const found = await invoke("find_bios");
		// (looked once: a file still missing after it is offered to choose by itself, Easy's BIOS row)
		if (found) g.biosLooked = true;
		if (found) {
			const have = new Set(biosAllFound().map((f) => f.path));
			g.biosFound.push(...found.filter((f) => !have.has(f.path)));
			g.biosNote = found.length ? null : tr("No BIOS files found in that folder.");
			// something found: the pane closes, as after any pick on this page
			if (found.length) popClose();
		}
	} catch (err) {
		g.biosNote = sentence(String(err));
	} finally {
		g.biosLooking = false;
		render();
	}
});

// Delete on a BIOS file on the card: asked in its row, then deleted, the
// card read again as Check it again reads it
$("bios-rows").addEventListener("click", async (e) => {
	const g = state.games;
	const ask = e.target.closest("[data-bios-del]"), yes = e.target.closest("[data-bios-yes]"), no = e.target.closest("[data-bios-no]");
	if (!ask && !yes && !no) return;
	if (ask) g.biosAsk = g.biosAsk === ask.dataset.biosDel ? null : ask.dataset.biosDel;
	if (no) g.biosAsk = null;
	if (!yes) return render();
	const card = selected();
	if (!card) return;
	// deleted at Save to Card, as every change to the card (its row says so; Undo takes it back)
	g.biosAsk = null;
	biosCardDelete(yes.dataset.biosYes);
});
function biosCardDelete(key) {
	const card = selected(); if (!card) return;
	const c = biosOnCard(key), b = (biosKnown() || []).find((x) => x.key === key);
	stageCard(tr("Delete BIOS file “{name}”", { name: c ? c.name : b ? biosFile(b) : key }), ["card_bios_delete", { card: card.id, key }], "bios\n" + key);
	if (window.cardToast) window.cardToast(tr("“{name}” deleted at {SAVE}", { name: c ? c.name : key, SAVE }));
}

// A row's box: copied or not; anywhere else in the row (or Enter or Space
// on it): the player's copy chosen
$("bios-rows").addEventListener("change", (e) => {
	const t = e.target.closest("[data-bios-tick]");
	if (!t) return;
	const s = state.games.biosSkip, k = t.dataset.biosTick;
	if (t.checked) s.delete(k); else s.add(k);
	render();
});
$("bios-rows").addEventListener("keydown", (e) => {
	if ((e.key === "Enter" || e.key === " ") && e.target.matches(".bios-row")) { e.preventDefault(); e.target.click(); }
});
$("bios-rows").addEventListener("click", async (e) => {
	if (e.target.closest("[data-bios-tick], .bios-del, .bios-ask")) return;
	const b = e.target.closest("[data-bios]");
	if (!b) return;
	try {
		const f = await invoke("pick_bios", { key: b.dataset.bios });
		if (f) { state.games.bios[f.key] = f; popClose(); }
	} catch (err) {
		state.games.error = String(err);
	}
	render();
});

// ---- compressing, as Beehive's Compress page does it ----------------------

// Beehive's quality steps, smallest first: the slider's positions
// (compress.js's STEPS, word for word)
const QUALITY = [
	{ id: "smallest", name: tr("Smallest"), desc: tr("~ 20 MB an hour · Muffled · Saves the most") },
	{ id: "tiny", name: tr("Tiny"), desc: tr("~ 34 MB an hour · Fine on the speaker") },
	{ id: "small", name: tr("Small"), desc: tr("~ 41 MB an hour · A little clearer") },
	{ id: "handheld", name: tr("Handheld"), desc: tr("~ 55 MB an hour · Good on headphones") },
	{ id: "balanced", name: tr("Balanced"), desc: tr("~ 80 MB an hour · Higher quality") },
	{ id: "high", name: tr("High"), desc: tr("~ 107 MB an hour · Close to the original") },
	{ id: "archival", name: tr("Lossless"), desc: tr("300–380 MB an hour") + " · " + tr("Exactly the original") },
];
const qualityName = (id) => (QUALITY.find((q) => q.id === id) || QUALITY[3]).name;
const MAKE_NAME = { same: tr("Original"), hive: ".hive", chd: ".chd", zip: ".zip", unpack: tr("Unpacked") };
// Game audio's codec and bitrate by quality (Beehive's packager/src/pack.rs
// Preset; Vorbis's usual rates for its quality, so "~")
const CODEC = { smallest: tr("Ogg Vorbis q-1") + " · " + tr("~45 kbps"), tiny: tr("Ogg Vorbis q1") + " · " + tr("~80 kbps"), small: tr("Ogg Vorbis q2") + " · " + tr("~96 kbps"),
	handheld: tr("Ogg Vorbis q4") + " · " + tr("~128 kbps"), balanced: tr("Ogg Vorbis q6") + " · " + tr("~192 kbps"), high: tr("Ogg Vorbis q8") + " · " + tr("~256 kbps"), archival: "FLAC · lossless" };
// What Beehive is, from its About page (beehive gui/ui/index.html), on the bee
const BEE_TIP = tr("Beehive") + "\n" + tr("Compresses MSU-1, MSU-MD, Sega CD, PC Engine CD and Saturn games into .hive files.") + "\n" + tr("Playing .hive games: Use the Beehive emulator cores.") + "\n" + tr("Made by Sean B. Moore") + " · " + tr("Free software under the MIT license");

// A slider the page moves (compression turned off or on) goes there, instead of jumping; one held by the user is his
window.zHeld = (r) => { r.zTo = null; if (r.zStep) r.step = r.zStep; };
window.zRange = (r, to) => {
	to = +to;
	if (r.zTo === to || r.zTo == null && +r.value === to) return;
	const first = r.zTo == null && !r.zSeen; r.zSeen = true;
	const from = +r.value, t0 = performance.now(), step = r.zStep ||= r.step || "1", mine = r.zTo = to;
	const done = () => { r.step = step; r.value = String(to); r.zTo = null; };
	if (first || !r.getClientRects().length || matchMedia("(prefers-reduced-motion: reduce)").matches) return done();
	r.step = "any";
	const f = (t) => {
		if (r.zTo !== mine) return;
		const p = Math.min(1, Math.max(0, (t - t0) / 380));
		if (p >= 1) return done();
		r.value = String(from + (to - from) * (1 - (1 - p) ** 3)); requestAnimationFrame(f);
	};
	requestAnimationFrame(f);
};

// What a game can be made into on its shelf (games.rs's makes_on)
function makesOf(x) {
	return (x.makes && x.makes[shelfOf(x)]) || [];
}
// A game that can be compressed: into a .hive or a .chd
function convertible(x) {
	return makesOf(x).some((m) => m === "hive" || m === "chd");
}
// What a game is made into: a .7z what its shelf needs; a disc its own
// choice, else the default if it can be that, else the one it can be; as it
// is when not compressing
function makeOf(x) {
	const m = makesOf(x), g = state.games;
	if (!m.length) return "same";
	if (!convertible(x)) return m[0];
	if (!g.compress) return m.includes("same") ? "same" : m.find((k) => k !== "same");
	const own = g.own[x.id] && g.own[x.id].make;
	if (own && m.includes(own)) return own;
	return m.includes(g.make) ? g.make : m.find((k) => k === "hive" || k === "chd");
}
// What .hive games selected means: which cannot be a .chd, with .chd chosen, and where a .hive plays
function hiveSaid(hive) {
	const only = state.games.make === "chd" ? hive.filter((x) => !makesOf(x.game).includes("chd")) : [];
	if (!only.length) return tr(".hive games play only in the Beehive cores, which are only in some versions of ZyperOS. Keep your originals.");
	const snes = only.every((x) => shelfOf(x.game) === "SFC"), md = only.every((x) => shelfOf(x.game) === "MD"), n = only.length, v = { n: n.toLocaleString() };
	return (snes ? trn(n, "Snes9x cannot play .chd, so 1 game will be a .hive.", "Snes9x cannot play .chd, so {n} games will be .hive files.", v)
		: md ? trn(n, "An MSU-MD game cannot be a .chd, so 1 game will be a .hive.", "An MSU-MD game cannot be a .chd, so {n} games will be .hive files.", v)
		: trn(n, "1 game will be a .hive.", "{n} games will be .hive files.", v))
		+ " " + trn(n, "It plays only in the Beehive cores, which are only in some versions of ZyperOS. Keep your originals.", "They play only in the Beehive cores, which are only in some versions of ZyperOS. Keep your originals.");
}
// A game's quality: its own, else the slider's; Lossless is High for a
// game whose core has no FLAC
function presetOf(x) {
	const own = state.games.own[x.id] && state.games.own[x.id].preset;
	const p = own || state.games.preset;
	return p === "archival" && x.info && x.info.noFlac ? "high" : p;
}
// About how big a game is once made into `make`
// A second message for the footer's marquee: a games list with games whose made size can't be known before they're
// copied (an old card's Linux partition: games.rs, from_card), on the pages that show those sizes
function noteMore() {
	const g = state.games;
	if (!["games", "compress"].includes(state.step)) return "";
	// what's there: games and videos on an old card's Linux partition (games.rs's from_card, audio.rs's listed)
	const games = !!g.scan && g.scan.games.some((x) => x.info && x.info.unknown);
	const videos = (state.av.items.videos || []).some((it) => it.tracks.some((t) => t.unread));
	if (!games && !videos) return "";
	return (games && videos ? tr("Compressed sizes appear as each game and video is copied: they're on this card's Linux partition and cannot be measured before. Space is counted at full size.") : (games ? tr("Compressed sizes appear as each game is copied: they're on this card's Linux partition and cannot be measured before. Space is counted at full size.") : tr("Compressed sizes appear as each video is copied: they're on this card's Linux partition and cannot be measured before. Space is counted at full size.")));
}

// A folder of games as the page names it: one standing for an old card's games (migration.js) by that card's name
const PATH_NAMES = new Map();
function pathShown(p) {
	for (const [root, name] of PATH_NAMES) if (p === root || p.startsWith(root + "/") || p.startsWith(root + "\\")) return name + p.slice(root.length);
	return p;
}

function estimateOf(x, make, preset) {
	const i = measuredOf(x) || x.info || {};
	if (make === "hive") return (i.hive && i.hive[preset]) || x.bytes;
	if (make === "chd") return i.chd || x.bytes;
	if (make === "zip" || make === "unpack") return i.unpacked || x.bytes;
	return x.bytes;
}

// What a game takes on the card as it's set now, compressed or not
const sentBytes = (x) => estimateOf(x, makeOf(x), presetOf(x));

// Each game measured on Compress (Beehive's measure_game): its sizes from
// samples of its own music and data, a second or so each, kept by its file
// for as long as the installer is open (a look again finds the same game)
const MEASURED = new Map();
const measureKey = (x) => x.path + "\n" + x.bytes;
// (one measured in an earlier run comes with its sizes: convert.rs, info)
function measuredOf(x) {
	return x.info && x.info.measured ? x.info : MEASURED.get(measureKey(x)) || null;
}
const measuredDone = (x) => !!measuredOf(x) || measureNext.failed.has(measureKey(x));
// The next game listed on Compress to become a .hive or .chd, not measured yet: one
// at a time, while the page is up
function measureNext() {
	const g = state.games;
	const sl = !!(window.zSlide && window.zSlide());
	if (state.step !== "compress" && !sl || measureNext.busy || !g.scan) return;
	const x = (sl ? zSlideGames() : (g.compressIds || []).map((id) => g.scan.games[id]))
		.find((x) => x && (sl || madeOf(makeOf(x))) && !(x.info && x.info.unknown) && !measuredDone(x));
	if (!x) return;
	measureNext.busy = true;
	const scan = g.scan.id;
	invoke("measure_game", { scan, id: x.id })
		.then((info) => MEASURED.set(measureKey(x), info))
		// (one that can't be measured keeps its first estimate)
		.catch(() => measureNext.failed.add(measureKey(x)))
		.finally(() => { measureNext.busy = false; render(); measureNext(); });
}
measureNext.failed = new Set();
// (a .chd's size is measured as a .hive's is: convert.rs)
const madeOf = (m) => m === "hive" || m === "chd";
const zSlideGames = () => picked().map((x) => x.game).filter((x) => makesOf(x).some(madeOf) && !(x.info && x.info.unknown));
const measCount = (l) => { const all = new Map(l.map((x) => [measureKey(x), x])); return [[...all.values()].filter(measuredDone).length, all.size]; };
const zMeasDone = () => measCount(zSlideGames());
window.zPlain = () => picked().filter((x) => !convertible(x.game)).reduce((n, x) => n + estimateOf(x.game, makeOf(x.game), presetOf(x.game)), 0);
let indexedFor = null;
// how many of the games to measure are done, [done, all]: null until they are known, or with only one
window.zMeasured = () => {
	const g = state.games;
	if (g.scanning || !g.scan || g.compressScan !== g.scan) return null;
	const all = measCount(g.compressIds.map((id) => g.scan.games[id]).filter((x) => x && madeOf(makeOf(x)) && !(x.info && x.info.unknown)));
	return all[1] > 1 ? all : null;
};
window.zIndexed = () => {
	const g = state.games;
	if (g.scanning || g.mediaLooking || avLooking()) return false;
	if (!g.scan) return !g.paths.length && AV_KINDS.some((k) => (state.av.items[k] || []).length > 0);
	if (indexedFor === g.scan) return true;
	if (g.compressScan !== g.scan || measureNext.busy) return false;
	if (g.compressIds.map((id) => g.scan.games[id]).some((x) => x && madeOf(makeOf(x)) && !(x.info && x.info.unknown) && !measuredDone(x))) return false;
	indexedFor = g.scan;
	return true;
};

// the systems whose games are shown on Compression Settings
const czShown = new Set();

// Find and Filter on Compression Settings. What a filter shows is worked out when it's applied, so a game changed or
// deselected in the list stays where it is
const czF = { raw: "", find: "", want: new Set(), ids: null, shut: new Set(), group: true }, avF = { raw: "", find: "", want: new Set(), ids: null, shut: new Set(), group: true };
const czIsAv = () => window.czTabNow === "av", czNow = () => czIsAv() ? avF : czF;
const czPlain = (x) => { const m = makesOf(state.games.scan.games[x.id]); return m.includes("same") ? "same" : m.find((k) => k !== "hive" && k !== "chd"); };
const czComp = (x) => { const o = state.games.own[x.id]; return !(o && o.make && o.make === czPlain(x)); };
const czHad = new Map();
function czSet(x, on) {
	if (on === czComp(x) || !czPlain(x)) return;
	const o = state.games.own[x.id] || (state.games.own[x.id] = {});
	delete o.auto;
	if (on) o.make = czHad.get(x.id) || null; else { czHad.set(x.id, o.make || null); o.make = czPlain(x); }
}
const CZ_CHIPS = [
	["comp", "", tr("Compressed"), (x) => x.make === "hive" || x.make === "chd"], ["same", "", tr("Not compressed"), (x) => x.make !== "hive" && x.make !== "chd"],
	["own", "✎", tr("Own format or quality"), (x) => { const o = state.games.own[x.id]; return czComp(x) && !!(o && !o.auto && (o.make || o.preset)); }],
	["hive", "", ".hive", (x) => x.make === "hive"], ["chd", "", ".chd", (x) => x.make === "chd"]];
const czGames = () => state.games.scan ? state.games.compressIds.map((id) => state.games.scan.games[id]).filter((x) => x && convertible(x)).map((x) => ({ id: x.id, name: x.name, make: makeOf(x) })) : [];
// Audio and Video's: every file, with its group and what it becomes
const avRows = () => Object.entries(avCzGroups()).flatMap(([g, l]) => l.map((x) => ({ ...x, g, id: avTrackKey(x.k, x.it, x.t) })));
const AVF_CHIPS = [
	["small", "", tr("Compressed"), (x) => !!x.to && !x.to.conv], ["same", "", tr("Not compressed"), (x) => !x.to && !x.t.wont],
	["own", "✎", tr("Own format or quality"), (x) => { const m = state.av.czAlbum, v = m && m.get(x.g + "|" + (x.it.dest ? x.it.name : "\u0001s")); return v != null && v !== state.av.cz[x.g]; }],
	["conv", "⚠", tr("Unsupported"), (x) => !!x.t.wont]];
const avFOn = () => !!(avF.find || avF.ids);
const avKeep = (x) => (!avF.find || (x.it.name + "\n" + x.t.rel.split("/").pop()).toLowerCase().includes(avF.find)) && (!avF.ids || avF.ids.has(avTrackKey(x.k, x.it, x.t)));
const czChips = () => czIsAv() ? AVF_CHIPS : CZ_CHIPS, czAll = () => czIsAv() ? avRows() : czGames();
const czOn = () => !!(czF.find || czF.ids);
const czKeep = (x) => (!czF.find || x.name.toLowerCase().includes(czF.find)) && (!czF.ids || czF.ids.has(x.id));
let czTools = null;
function czToolsDraw() {
	const row = $("mk-cz-tabs"), from = document.querySelector("#gt-tools .mk-fbtn");
	if (!row || !from) return;
	if (!czTools) {
		czTools = document.createElement("span");
		czTools.className = "cz-tools mk-filter";
		const find = document.createElement("input");
		Object.assign(find, { type: "search", id: "cz-find", placeholder: tr("Find a game"), autocomplete: "off", spellcheck: false });
		find.setAttribute("aria-label", tr("Find a game"));
		find.addEventListener("input", () => { const f = czNow(); f.raw = find.value; f.find = f.raw.trim().toLowerCase(); f.shut.clear(); czGlide(render, czIsAv()); });
		const b = from.cloneNode(true);
		b.classList.remove("on", "src-btn"); // (in the tabs' row a .src-btn is a tab)
		b.setAttribute("aria-label", tr("Filter"));
		b.addEventListener("click", (e) => { e.stopPropagation(); const m = document.querySelector(".mk-fmenu"); if (m) m.remove(); else czMenu(b); });
		// Group by system, as Add Files' own: off, every row in one list, put in order together
		const g = document.querySelector("#gt-tools .mk-gbtn").cloneNode(true);
		g.classList.remove("src-btn");
		g.addEventListener("click", () => { const f = czNow(); f.group = !f.group; czGlide(render, czIsAv()); });
		czTools.append(find, b, g);
	}
	if (czTools.parentNode !== row) row.append(czTools);
	const F = czNow(), box = czTools.querySelector("input"), say = czIsAv() ? tr("Find a file") : tr("Find a game");
	if (box.placeholder !== say) { box.placeholder = say; box.setAttribute("aria-label", say); }
	if (box.value !== F.raw) box.value = F.raw;
	const gb = czTools.querySelector(".mk-gbtn"), av = czIsAv(), gt = F.group ? av ? tr("Show all files in one list, to sort them together") : tr("Show all games in one list, to sort them together") : av ? tr("Group files by kind") : tr("Group games by system");
	gb.hidden = false; gb.classList.toggle("mk-gon", F.group); gb.setAttribute("aria-pressed", String(F.group));
	if (gb.dataset.tip !== gt) { gb.dataset.tip = gt; gb.setAttribute("aria-label", av ? tr("Group by kind") : tr("Group by system")); }
	const n = F.want.size, b = czTools.querySelector(".mk-fbtn"), f = b.querySelector(".mk-fn");
	b.classList.toggle("on", n > 0);
	f.hidden = !n; f.textContent = n || "";
	b.dataset.tip = n ? tr("Filter: {label}", { label: trList(czChips().filter(([k]) => F.want.has(k)).map((c) => c[2])) }) : tr("Filter");
}
function czMenu(b) {
	const F = czNow(), av = czIsAv(), chips = czChips(), all = czAll(), pick = new Set(F.want), menu = document.createElement("div");
	menu.className = "mv-menu mk-fmenu mk-fmenu-out";
	const el = (tag, cls, text) => { const x = document.createElement(tag); x.className = cls; if (text !== undefined) x.textContent = text; return x; };
	const clear = el("button", "mk-fall", tr("Clear||filters")), go = el("button", "mk-fgo", tr("Apply Filters"));
	clear.type = go.type = "button";
	clear.disabled = !pick.size;
	menu.append(el("div", "mk-fhead", tr("Show only")));
	for (const [k, mark, name, is] of chips) {
		const n = all.filter(is).length;
		if (!n && !pick.has(k)) continue;
		const l = el("label", "mk-fopt"), i = document.createElement("input");
		i.type = "checkbox"; i.checked = pick.has(k);
		i.addEventListener("change", () => { if (i.checked) pick.add(k); else pick.delete(k); clear.disabled = !pick.size; });
		l.append(i, el("i", "", mark), el("span", "", name), el("b", "", n.toLocaleString()));
		menu.append(l);
	}
	const foot = el("div", "mk-ffoot");
	foot.append(clear, go);
	menu.append(foot);
	menu.addEventListener("click", (e) => e.stopPropagation());
	clear.addEventListener("click", () => { pick.clear(); for (const i of menu.querySelectorAll("input")) i.checked = false; clear.disabled = true; });
	go.addEventListener("click", () => { F.want = pick; F.ids = pick.size ? new Set(all.filter((x) => chips.some(([k, , , is]) => pick.has(k) && is(x))).map((x) => x.id)) : null; F.shut.clear(); menu.remove(); czGlide(render, av); });
	document.body.append(menu);
	const at = b.getBoundingClientRect();
	menu.style.top = Math.round(at.bottom + 4) + "px";
	menu.style.left = Math.round(Math.max(8, Math.min(at.left, document.documentElement.clientWidth - menu.offsetWidth - 8))) + "px";
}
function czBar(s, open) {
	const bar = document.createElement("div");
	bar.className = "sys game cz-sys" + (open ? " open" : "");
	bar.dataset.czSys = s.tag;
	bar.style.setProperty("--sys", SYS_COLOR.get(s.tag) || "var(--text-dim)");
	const tick = document.createElement("input");
	tick.type = "checkbox";
	tick.dataset.czAll = s.tag;
	tick.setAttribute("aria-label", tr("Compress every {name} game", { name: s.name }));
	tick.dataset.tip = tr("Compresses every {system} game", { system: s.name });
	const name = document.createElement("button");
	name.type = "button";
	name.className = "cz-sys-name";
	name.setAttribute("aria-expanded", String(open));
	name.append(cell("gt-chev", "›"), cell("gt-title", s.name), cell("gt-count"));
	bar.append(tick, name, cell("game-meta cmp-now"), cell("game-meta cmp-arrow", "→"), cell("game-meta cmp-after"), cell("game-meta cmp-pct"));
	return bar;
}
// Sorted by its headings: the games in each system, and the systems too by a size or what's saved. The order is worked
// out at a click on a heading (or for other games), not as sizes change, so nothing moves under the pointer
const czSort = { key: "name", up: true };
let czOrder = null;
const CZ_HEADS = [["name", tr("Game")], ["make", tr("Format")], ["preset", tr("Quality")], ["now", tr("Now")], ["after", tr("Compressed")], ["saved", tr("Saved")]];
function czInOrder(groups) {
	const ids = JSON.stringify([czSort, czF.group, groups.flatMap((s) => s.rows.map((x) => x.id)).sort((a, b) => a - b)]);
	if (!czOrder || czOrder.ids !== ids) {
		const k = czSort.key, way = czSort.up ? 1 : -1;
		const made = (x) => x.make === "same" ? x.game.bytes : x.bytes;
		const sum = (l, f) => l.reduce((n, x) => n + f(x), 0);
		const val = (l) => { const now = sum(l, (x) => x.game.bytes), after = sum(l, made); return k === "now" ? now : k === "after" ? after : 1 - after / now; };
		const one = (x) => k === "make" ? MAKE_NAME[x.make] : k === "preset" ? (x.make === "hive" ? QUALITY.findIndex((q) => q.id === x.preset) : -1) : val([x]);
		const named = (a, b) => a.name.localeCompare(b.name, undefined, { numeric: true, sensitivity: "base" });
		const cmp = (a, b) => a < b ? -1 : a > b ? 1 : 0;
		const rows = (czF.group ? groups.map((s) => s.rows) : [groups.flatMap((s) => s.rows)]).flatMap((l) => [...l].sort((a, b) => k === "name" ? named(a, b) * way : cmp(one(a), one(b)) * way || named(a, b)));
		const sys = [...groups];
		if (["now", "after", "saved"].includes(k)) { const by = new Map(sys.map((s) => [s, val(s.rows)])); sys.sort((a, b) => cmp(by.get(a), by.get(b)) * way); }
		else if (k === "name" && !czSort.up) sys.reverse();
		czOrder = { ids, rows: new Map(rows.map((x, i) => [x.id, i])), sys: new Map(sys.map((s, i) => [s.tag, i])) };
	}
	for (const s of groups) s.rows.sort((a, b) => czOrder.rows.get(a.id) - czOrder.rows.get(b.id));
	return groups.sort((a, b) => czOrder.sys.get(a.tag) - czOrder.sys.get(b.tag));
}
$("compress-list").addEventListener("click", (e) => {
	const h = e.target.closest("[data-cz-sort]");
	if (!h) return;
	const k = h.dataset.czSort;
	// (a size or what's saved: the most first)
	if (czSort.key === k) czSort.up = !czSort.up; else { czSort.key = k; czSort.up = !["now", "after", "saved"].includes(k); }
	czGlide(render);
	$("compress-list").querySelector('[data-cz-sort="' + k + '"]').focus({ preventScroll: true });
});
// a bar opened or closed: what's under it glides to its new place, the games shown fade in
function czToggle(tag, every) {
	const box = $("compress-list");
	if (every) return czFold(czOn() ? czF.shut.has(tag) : !czShown.has(tag), tag);
	czGlide(() => { const l = czOn() ? czF.shut : czShown; if (!l.delete(tag)) l.add(tag); render(); });
	const bar = box.querySelector('[data-cz-sys="' + tag + '"]');
	bar.querySelector("button").focus({ preventScroll: true });
	if (matchMedia("(prefers-reduced-motion: reduce)").matches) return;
	const open = czOn() ? !czF.shut.has(tag) : czShown.has(tag);
	bar.querySelector(".gt-chev").animate([{ transform: open ? "none" : "rotate(90deg)" }, { transform: open ? "rotate(90deg)" : "none" }], { duration: 220, easing: "ease-out" });
}
// every system opened, or closed
function czFold(open, from) {
	const box = $("compress-list"), tags = [...box.querySelectorAll("[data-cz-sys]")].map((b) => b.dataset.czSys), l = czOn() ? czF.shut : czShown;
	czGlide(() => { for (const t of tags) if (open === (l === czShown)) l.add(t); else l.delete(t); render(); });
	(from ? box.querySelector('[data-cz-sys="' + from + '"] button') : box.querySelector(".gt-fold")).focus({ preventScroll: true });
}
function czGlide(change, av) {
	const box = $(av ? "cz-av-table" : "compress-list"), id = (r) => r.dataset.czSys || r.dataset.row || r.dataset.gl;
	const was = new Map([...box.children].filter(id).map((r) => [id(r), r.getBoundingClientRect().top]));
	change();
	if (matchMedia("(prefers-reduced-motion: reduce)").matches) return;
	const far = $("main").clientHeight;
	for (const r of box.children) {
		if (!id(r)) continue;
		const t = was.get(id(r)), dy = t === undefined ? 0 : t - r.getBoundingClientRect().top;
		// (new, or from far off: fades in where it lands)
		if (t === undefined || Math.abs(dy) > far) r.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 260, easing: "ease-out" });
		else if (Math.abs(dy) > .5) r.animate([{ transform: "translateY(" + dy + "px)" }, { transform: "none" }], { duration: 420, easing: REF_SPRING });
	}
}
$("compress-list").addEventListener("click", (e) => {
	const bar = e.target.closest("[data-cz-sys]");
	if (bar && !e.target.closest("input")) czToggle(bar.dataset.czSys, e.altKey);
	else if (e.target.closest(".gt-fold")) czFold(!e.target.closest(".gt-fold").classList.contains("open"));
});

// the room on the card for Compression Settings' total
window.zNeed = () => basicBytes();
window.zFree = () => { const c = selected(); return !c ? null : state.action === "fresh" ? gamesRoom(c).bytes : c.free_bytes == null ? null : c.free_bytes + cardFreed(); };
function renderCompress() {
	if (state.step !== "compress") { compressAsked = false; return; }
	renderSpace();
	const g = state.games;
	if (g.compress) compressAsked = false;
	$("compress-sw").parentElement.classList.toggle("ask", compressAsked);
	const list = pickedConvertible();
	// The games listed here: every one selected that can be compressed, and
	// stays listed when deselected here (deselected: neither compressed nor
	// added), until the games are looked through again
	if (g.compressScan !== g.scan) { g.compressScan = g.scan; g.compressIds = []; }
	for (const x of list) if (!g.compressIds.includes(x.id)) g.compressIds.push(x.id);
	const rowsOf = g.compressIds.map((id) => g.scan.games[id]).filter((x) => x && convertible(x)).map((x) => {
		const make = makeOf(x), preset = presetOf(x);
		return { id: x.id, name: x.name, tag: shelfOf(x), make, preset, bytes: estimateOf(x, make, preset), game: x };
	});
	$("compress-sw").setAttribute("aria-checked", String(!!g.compress));
	$("compress-opts").hidden = false;
	$("compress-opts").classList.toggle("cz-dim", !g.compress);
	$("compress-opts").inert = !g.compress;
	// A tab with nothing to make smaller says so, in place of its slider and an empty list (the user, 2026-12-28)
	{ const tab = window.czTabNow || "games", some = tab !== "av" || Object.values(avCzGroups()).some((l) => l.length), none = some && window.zCanShrink(tab) === false && !(tab === "games" && g.compressIds.length);
		$("cz-panes").classList.toggle("nothing", none); $("cz-nothing").hidden = !none; if (none) $("cz-nothing").textContent = tr("{x} They are copied as they are.", { x: { games: tr("No games here can be made smaller."), av: tr("No audio or video here can be made smaller."), art: tr("No box art or videos here can be made smaller.") }[tab] }); }
	// Off: the table goes, and a line says what happens instead
	const before = list.reduce((n, x) => n + x.game.bytes, 0);
	$("compress-off").hidden = g.compress;
	$("compress-off").textContent = trn(list.length, "{list} game", "{list} games", { list: list.length.toLocaleString() }) + " · " + size(before) + " · " + tr("copied as they are");
	$("compress-bee").dataset.tip = BEE_TIP;
	{ let n = $("hive-note"); if (!n) { n = document.createElement("span"); n.id = "hive-note"; n.append(document.createElement("div")); $("make-card").append(n); }
		const hive = g.compress ? list.filter((x) => x.make === "hive") : [];
		n.classList.toggle("on", hive.length > 0); if (hive.length) { const said = hiveSaid(hive), at = n.firstChild; if (at.textContent !== said) at.textContent = said; } }
	$("verify-copies").checked = !!g.checkCopies;
	// (kept or deleted: only for files compressed)
	// Audio and Video; with only those to change, the games' part goes
	renderCzAv();
	const games = rowsOf.length > 0;
	$("compress-games-head").hidden = false;
	$("compress-off").hidden = true;
	// The Make switch matters only for games that can be either
	const either = list.filter((x) => makesOf(x.game).includes("hive") && makesOf(x.game).includes("chd")).length;
	$("make-card").hidden = false;
	$("make-hive").checked = g.make !== "chd";
	$("make-chd").checked = g.make === "chd";
	$("make-count").textContent = trn(list.length, "applies to {either} of {list} game", "applies to {either} of {list} games", { either, list: list.length.toLocaleString() });
	// The slider, only for games made into a .hive (a .chd keeps the music)
	const hives = list.filter((x) => x.make === "hive");
	$("quality-card").hidden = false;
	$("quality-card").classList.toggle("no-hive", g.compress && !hives.length);
	const i = Math.max(0, QUALITY.findIndex((q) => q.id === g.preset));
	window.zRange($("quality"), g.compress ? i : QUALITY.length - 1);
	// (games with another quality than the slider's: said beside it)
	$("quality-name").textContent = !g.compress ? tr("Original") : QUALITY[i].name + (hives.some((x) => x.preset !== g.preset && !(g.preset === "archival" && x.game.info && x.game.info.noFlac)) ? " · " + tr("Mixed") : "");
	// The codec and bitrate on hover: the slider and its line
	$("quality-head").dataset.tip = CODEC[QUALITY[i].id];
	$("quality").dataset.tip = CODEC[QUALITY[i].id];
	const descs = $("quality-descs");
	// (its last: with compression off, what the slider at Original comes to)
	if (!descs.children.length) for (const q of [...QUALITY, { desc: tr("Original size") + " · " + tr("Nothing is compressed") }]) { const d = document.createElement("span"); d.className = "hint"; d.textContent = q.desc; descs.append(d); }
	[...descs.children].forEach((d, n) => d.classList.toggle("on", n === (g.compress ? i : QUALITY.length)));
	document.querySelectorAll(".quality-ticks i").forEach((t, n) => t.classList.toggle("on", !!g.compress && n === i));
	// The games' total under their table
	const on = list.filter((x) => g.on.has(x.id));
	$("compress-total").textContent = trn(on.length, "{on} game", "{on} games", { on: on.length.toLocaleString() }) + " · " + size(on.reduce((n, x) => n + x.game.bytes, 0)) + " → ~ " + size(on.reduce((n, x) => n + estimateOf(x.game, makeOf(x.game), presetOf(x.game)), 0));
	// Each game: its format and quality menus ("Default" follows the switch
	// and the slider), and its size made
	const box = $("compress-list");
	// (and its size, again once it's measured)
	const groups = czInOrder(SYSTEMS.map((s) => ({ tag: s.tag, name: s.name, rows: rowsOf.filter((x) => x.tag === s.tag && czKeep(x)) })).filter((s) => s.rows.length));
	czToolsDraw();
	const shut = (s) => czOn() ? czF.shut.has(s.tag) : groups.length > 1 && !czShown.has(s.tag);
	const key = JSON.stringify([czSort, czOn(), czF.group, groups.map((s) => [s.tag, shut(s), s.rows.map((x) => x.id)]), rowsOf.map((x) => [x.id, x.make, x.preset, g.own[x.id], x.bytes])]);
	if (box.dataset.key !== key) {
		box.dataset.key = key;
		// A header over the columns, each game's row lined up under it
		const head = document.createElement("div");
		head.className = "sys game cmp-head";
		for (const t of ["", "name", "make", "preset", "now", "", "after", "saved"]) {
			const c = document.createElement("span");
			if (t) {
				const b = document.createElement("button");
				b.type = "button";
				b.className = "gt-sort";
				b.dataset.czSort = t;
				b.textContent = CZ_HEADS.find(([k]) => k === t)[1];
				if (czSort.key === t) { b.classList.add("on"); b.setAttribute("aria-sort", czSort.up ? "ascending" : "descending"); }
				if (t === "name") { const f = document.createElement("button"); f.type = "button"; f.className = "gt-fold"; f.textContent = "›"; foldArrow(f, groups.some((s) => !shut(s)), !czF.group || groups.length < 2 && !czOn()); c.append(f); }
				c.append(b);
			}
			head.append(c);
		}
		head.firstChild.textContent = tr("Compress");
		head.firstChild.className = "cz-ch";
		head.firstChild.dataset.tip = tr("Deselected games are still copied, at their original size");
		const rowFor = (x) => {
			const row = document.createElement("label");
			row.className = "sys game";
			row.dataset.row = x.id;
			row.style.setProperty("--sys", SYS_COLOR.get(x.tag) || "var(--text-dim)");
			const tick = document.createElement("input");
			tick.type = "checkbox";
			tick.dataset.add = x.id;
			tick.setAttribute("aria-label", tr("Compress {name}", { name: x.name }));
			const name = document.createElement("span");
			name.className = "game-name";
			name.textContent = x.name;
			name.dataset.tip = x.name;
			if (!czF.group) { const t = document.createElement("span"); t.className = "cz-of"; t.textContent = SYSTEMS.find((s) => s.tag === x.tag).name; const w = document.createElement("span"); w.className = "cz-t"; w.textContent = x.name; name.replaceChildren(w, t); }
			row.append(tick);
			const own = g.own[x.id] || {};
			const fmt = document.createElement("select");
			fmt.dataset.id = x.id;
			fmt.dataset.what = "make";
			fmt.dataset.tk = "make"; fmt.setAttribute("aria-label", tr("What to make of {name}", { name: x.name }));
			// What it's made into, the page's choice until one is picked here
			// first "Page · <format>", the page's choice: selected unless the
			// game has its own; choosing it again puts the game back
			const m = makesOf(x.game);
			const pageMake = m.includes(g.make) ? g.make : m.find((k) => k === "hive" || k === "chd");
			fmt.append(...m.map((k) => new Option(MAKE_NAME[k], k === pageMake ? "" : k)));
			if (!g.compress && x.make === "same") fmt.replaceChildren(new Option(tr("Original"), ""));
			fmt.value = own.make && own.make !== pageMake && m.includes(own.make) ? own.make : "";
			row.append(name, fmt);
			if (x.make === "hive") {
				const q = document.createElement("select");
				q.dataset.id = x.id;
				q.dataset.what = "preset";
				q.setAttribute("aria-label", tr("Quality for {name}", { name: x.name }));
				// first "Slider · <quality>", as the format's menu
				const slid = g.preset === "archival" && x.game.info && x.game.info.noFlac ? "high" : g.preset;
				for (const st of QUALITY) {
					const o = new Option(st.name, st.id === slid ? "" : st.id);
					if (st.id === "archival" && x.game.info.noFlac) { o.disabled = true; o.textContent = tr("Lossless (not for this system)"); }
					q.append(o);
				}
				q.value = own.preset && own.preset !== slid ? own.preset : "";
				q.dataset.tip = CODEC[x.preset];
				row.append(q);
			} else row.append(document.createElement("span"));
			// Its size now → about what it will be, and how much smaller (Beehive's
			// Now → Compressed); one left as it is says "same", as the audio rows do
			const cell = (cls, text) => {
				const c = document.createElement("span");
				c.className = "game-meta " + cls;
				c.textContent = text;
				return c;
			};
			const same = x.make === "same";
			// (an old card's disc not read yet: its size made not known before it's copied)
			const unknown = !same && x.game.info && x.game.info.unknown && !measuredOf(x.game);
			const pct = Math.round((1 - x.bytes / x.game.bytes) * 100);
			row.append(cell("cmp-now", size(x.game.bytes)), cell("cmp-arrow", same && !g.compress ? "" : "→"),
				cell("cmp-after", same ? (g.compress ? "same" : "") : unknown ? tr("Unknown") : "~ " + size(x.bytes)),
				cell("cmp-pct" + (same || unknown || pct <= 0 ? " none" : ""), same || unknown ? "" : pct > 0 ? "↓ " + pct + "%" : pct < 0 ? "↑ " + -pct + "%" : ""));
			return row;
		};
		box.replaceChildren(head, ...(czF.group ? groups.flatMap((s) => [czBar(s, !shut(s)), ...(shut(s) ? [] : s.rows.map(rowFor))]) : groups.flatMap((s) => s.rows).sort((a, b) => czOrder.rows.get(a.id) - czOrder.rows.get(b.id)).map(rowFor)));
		if (!groups.length && czOn()) { const p = document.createElement("p"); p.className = "hint cz-none"; p.textContent = tr("No games match."); box.append(p); }
	}
	if (czF.group) for (const s of groups) {
		const bar = box.querySelector('[data-cz-sys="' + s.tag + '"]'), on = s.rows.filter(czComp), of = s.rows;
		const now = of.reduce((n, x) => n + x.game.bytes, 0), after = of.reduce((n, x) => n + (x.make === "same" ? x.game.bytes : x.bytes), 0), pct = Math.round((1 - after / now) * 100);
		const tick = bar.querySelector("input");
		tick.checked = on.length === s.rows.length;
		tick.indeterminate = on.length > 0 && on.length < s.rows.length;
		const say = (sel, t) => { const c = bar.querySelector(sel); if (c.textContent !== t) c.textContent = t; };
		say(".gt-count", !g.compress || on.length === s.rows.length ? (trn(s.rows.length, "{rows} game", "{rows} games", { rows: s.rows.length.toLocaleString() })) : trn(on.length, "{on} of {rows} compressed", "{on} of {rows} compressed", { on: on.length, rows: s.rows.length }));
		say(".cmp-now", size(now));
		say(".cmp-after", after === now ? (g.compress ? "same" : "") : "~ " + size(after));
		say(".cmp-pct", pct > 0 ? "↓ " + pct + "%" : pct < 0 ? "↑ " + -pct + "%" : "");
	}
	// As selected now: one deselected is greyed, its menus off
	for (const row of box.children) {
		if (!row.dataset.row) continue;
		const t = row.querySelector("input[data-add]"), on = czComp({ id: +row.dataset.row });
		t.checked = on;
		t.disabled = !czPlain({ id: +row.dataset.row });
		t.dataset.tip = t.disabled ? tr("Always compressed: ZyperOS cannot play the original file") : on ? tr("Compressed as it's copied") : tr("Copied at its original size");
	}
	const zips = picked().filter((x) => x.make === "zip" || x.make === "unpack").length;
	$("compress-zip").hidden = !zips;
	$("compress-zip").textContent = zips ? trn(zips, "{zips} game in .7z files is repacked as .zip, which ZyperOS opens.", "{zips} games in .7z files are repacked as .zip, which ZyperOS opens.", { zips: zips.toLocaleString() }) : "";
	measureNext();
}

// Sent here to make the files smaller (Fix It…) with Compress off: the page's settings are dimmed until it's on, so
// the switch is lit till it is, or the page is left
let compressAsked = false;
window.zAskCompress = () => { document.querySelector('#mk-cz-tabs [data-cz="games"]')?.click(); compressAsked = !state.games.compress; render(); };
$("compress-sw").addEventListener("click", () => { state.games.compress = !state.games.compress; render(); });
$("verify-copies").addEventListener("change", (e) => { state.games.checkCopies = e.target.checked; render(); });
$("foot-verify-box").addEventListener("change", (e) => { state.games.checkCopies = e.target.checked; render(); });
for (const id of ["make-hive", "make-chd"]) $(id).addEventListener("change", (e) => { state.games.make = e.target.value; for (const o of Object.values(state.games.own)) if (o.auto && o.make !== "same") o.make = null; render(); });
$("quality").addEventListener("input", (e) => { window.zHeld(e.target); for (const o of Object.values(state.games.own)) if (o.auto) o.preset = null; state.games.preset = QUALITY[+e.target.value].id; render(); });
$("compress-list").addEventListener("change", (e) => {
	const all = e.target.closest("input[data-cz-all]");
	if (all) {
		for (const id of state.games.compressIds) {
			const x = state.games.scan.games[id];
			if (x && convertible(x) && shelfOf(x) === all.dataset.czAll && czKeep(x)) czSet(x, all.checked);
		}
		return render();
	}
	const add = e.target.closest("input[data-add]");
	if (add) {
		czSet({ id: +add.dataset.add }, add.checked);
		const at = document.activeElement === add;
		render();
		// (its row is drawn again with what it's made into: the keyboard stays on it)
		if (at) $("compress-list").querySelector('[data-add="' + add.dataset.add + '"]')?.focus({ preventScroll: true });
		return;
	}
	const sel = e.target.closest("select[data-id]");
	if (!sel) return;
	const own = state.games.own[sel.dataset.id] || (state.games.own[sel.dataset.id] = {});
	// (set by Migration Settings' slider until now: only what's chosen here is the game's own, and the page's choice
	// again is none)
	if (own.auto && (!sel.value || sel.dataset.what === "make")) own.make = own.preset = null;
	own[sel.dataset.what] = sel.value || null; delete own.auto;
	render();
});
// A new look through the folders picked, for this card: what was there is
// forgotten, and the games selected again as found (those the card has, and a
// different file of the same name, left deselected)
// The card's files read in the background for the card chosen, once (the
// looks and the BIOS panel wait for that read where they need it); a read
// that fails says nothing here: the look says why
function cardIndexFor(card) {
	const g = state.games, id = card ? card.id : null;
	if (g.indexFor === id) return;
	g.indexFor = id;
	g.cardChanged = false;
	if (id) invoke("index_card", { card: id }).catch(() => {});
}

async function scanGames() {
	const g = state.games;
	stale();
	g.foldersLeft = g.foldersAll = null;
	const card = gamesCard();
	g.error = null;
	if (!g.paths.length) {
		g.scan = null;
		g.on = new Set();
		g.sel = new Set();
		g.anchor = g.tickAnchor = null;
		g.refused = new Map();
		g.discsOpen = new Set();
		return render();
	}
	// The games found so far stay in the table while a folder added is
	// looked through (main.rs keeps each folder's look: only the new one is
	// read), selected as the player leaves them
	g.scanning = true;
	g.indexFiles = 0;
	g.mediaLooking = false;
	g.mediaError = null;
	g.pace = null;
	g.progress = null;
	g.indexFrac = 0;
	g.indexLong = g.mediaAlone = false;
	g.scanCard = card ? card.id : null;
	const asked = (scanGames.asked = (scanGames.asked || 0) + 1);
	renderSoon();
	// The games first, with no covers or videos: the table comes as soon as
	// they're read, and those are looked for after (scanMedia)
	try {
		const scan = await invoke("scan_games", { paths: g.paths, card: g.scanCard, media: NO_MEDIA, look: asked });
		if (asked !== scanGames.asked) return;
		applyScan(scan);
	} catch (e) {
		if (asked !== scanGames.asked) return;
		g.error = String(e);
	}
	g.scanning = false;
	// (a look that kept every folder's earlier look counts none: the files
	// the games came from)
	if (!g.indexFiles && g.scan) g.indexFiles = (g.scan.games || []).reduce((n, x) => n + ((x.files && x.files.length) || 1), 0);
	renderSoon();
	if (!g.error) scanMedia(asked, true);
}

const NO_MEDIA = { details: false, covers: false, videos: false };

// Covers, videos and game lists, looked for once the games are in the table:
// main.rs keeps each folder's games, so this reads only those. The player
// ticks games meanwhile; Next waits for it (nextBlock). Another look begun
// since (a folder added, a switch turned on) takes its place
// `on`: straight on from the games' look, its ring going on from there
async function scanMedia(asked, on) {
	const g = state.games, want = mediaLook();
	if (!g.scan || !(want.details || want.covers || want.videos)) return;
	const had = g.scan.looked || NO_MEDIA;
	if ((had.details || !want.details) && (had.covers || !want.covers) && (had.videos || !want.videos)) return;
	g.mediaLooking = true;
	if (!on) { g.indexFrac = 0; g.indexLong = false; g.mediaAlone = true; }
	g.pace = null;
	g.progress = null;
	renderSoon();
	try {
		const scan = await invoke("scan_games", { paths: g.paths, card: g.scanCard, media: want, look: asked });
		if (asked !== scanGames.asked) return;
		// The same games, numbered the same: everything chosen stays as it
		// is. (Folders read again can number them otherwise: then as a new
		// look, selected by where each game is)
		const now = g.scan.games;
		if (scan.games.length === now.length && scan.games.every((x, i) => x.id === now[i].id && x.path === now[i].path)) g.scan = scan;
		else applyScan(scan);
	} catch (e) {
		if (asked !== scanGames.asked) return;
		g.mediaError = String(e);
	}
	g.mediaLooking = false;
	renderSoon();
}

// A look's games put in the table
function applyScan(scan) {
	const g = state.games;
	{
		// What was selected, by where each game is, as it is now (selected or
		// deselected while the new folder was read), kept for each game found
		// again; numbers can change, so the rest goes
		const kept = !g.scan && g.keepOn ? g.keepOn : null;
		const before = g.scan ? new Map(g.scan.games.map((x) => [x.path, g.on.has(x.id)])) : kept || new Map();
		g.keepOn = null;
		const wasOpen = g.scan ? g.open : null;
		g.scan = scan;
		g.on = new Set();
		g.sel = new Set();
		g.anchor = g.tickAnchor = null;
		g.refused = new Map();
		g.discsOpen = new Set();
		// Selected as before for a game found before; a new one selected when the
		// card hasn't it (nor a different file of its name). A session
		// restored: selected as it was, by where each game is, its shelf and
		// its own choices too, but not one the card has now (sent before
		// the stop)
		const r = g.restore;
		if (r) {
			g.shelf = {};
			g.own = {};
			for (const x of scan.games) {
				if (r.shelf[x.path]) g.shelf[x.id] = r.shelf[x.path];
				if (r.own[x.path]) g.own[x.id] = r.own[x.path];
			}
		}
		for (const x of scan.games) {
			if (!x.tag && !(r && g.shelf[x.id])) continue;
			if (r && r.carry && r.ticked.has(x.path) && x.card === "same") { r.done = (r.done || 0) + 1; (r.bare ||= []).push({ path: x.path }); continue; }
			if (r ? r.ticked.has(x.path) : before.has(x.path) ? before.get(x.path) && !(kept && x.card === "same") : x.card === "new") g.on.add(x.id);
		}
		if (r && r.carry && state.session.resume) state.session.resume.done = r.done || 0;
		// (those the card has may have no covers yet: how far their system's got is not known after a stop)
		if (r && r.bare) g.bare = { card: state.cardId, all: r.bare };
		g.restore = null;
		// Few systems' games: every group open; many: the player opens each.
		// Groups the player opened stay open
		g.open = new Set(scan.games.length <= 60 ? scan.games.map((x) => x.tag || "") : []);
		if (wasOpen) for (const t of wasOpen) g.open.add(t);
	}
}

// The folders picked are this run's only: a new run starts with none.
// (Those an older installer kept are forgotten.)
try { localStorage.removeItem("zyperos-installer.game-folders"); } catch (_) { /* none kept */ }

// The added paths, named: "2 folders", "1 folder and 1 file"; the scan
// says which are folders (games.rs), so until it has looked, only how many
function pathsSaid() {
	const g = state.games, n = g.paths.length;
	if (!g.scan || g.scanning || !g.scan.folders) return String(n);
	const dirs = g.paths.filter((p) => g.scan.folders.includes(p)).length;
	return trAnd([dirs && (trn(dirs, "{dirs} folder", "{dirs} folders", { dirs: dirs.toLocaleString() })), n - dirs && (trn(n - dirs, "{n} file", "{n} files", { n: (n - dirs).toLocaleString() }))].filter(Boolean));
}

// (files were chosen: a New Install after that copies them too, unless the player says later)
const filesAdded = () => { state.setup = "now"; };

// Folders or files added to the ones picked, each once, and looked through
// again (what was selected stays selected)
function addGamePaths(paths) {
	const g = state.games;
	const fresh = paths.filter((p) => !g.paths.includes(p));
	if (!fresh.length) return;
	// (the page fills with them: nothing the click opened, so not scrolled to)
	opening?.stop();
	g.paths = g.paths.concat(fresh);
	filesAdded();
	scanGames();
}

// A folder taken away: its games go, with no new look, and every other
// game stays as it was selected
function removeGamePath(path) {
	const g = state.games;
	g.paths = g.paths.filter((p) => p !== path);
	if (!g.paths.length) return scanGames();
	for (const x of g.scan ? g.scan.games : []) {
		if (under(x.path, path) && !g.paths.some((p) => under(x.path, p))) { g.on.delete(x.id); g.sel.delete(x.id); }
	}
	render();
}

// ---- Add Files, Basic --------------------------------------------------------
// The default Add Files: a tile for each kind of file, each one Add; no
// list, one switch for compression (a .7z is repacked as a .zip where its
// shelf needs one). Every game found is copied but those
// the card has; one with no system found is left out, and said so on its
// tile. Its Review (renderSummary) says what goes, and what can't

const BASIC_ICON = {
	games: "M3.5 7.5h17v10a2 2 0 0 1-2 2h-13a2 2 0 0 1-2-2z M3.5 7.5V5.5a1 1 0 0 1 1-1h5l2 2h8a1 1 0 0 1 1 1",
	bios: "M7 7h10v10H7z M10 10h4v4h-4z M9.5 3.5V7 M14.5 3.5V7 M9.5 17v3.5 M14.5 17v3.5 M3.5 9.5H7 M3.5 14.5H7 M17 9.5h3.5 M17 14.5h3.5",
	pico8: "M4.5 4.5h15v15h-15z M8 8.5h3v3H8z M13 8.5h3v3h-3z M8 14.5h8",
	pm: "M12 3.5l8 4v9l-8 4-8-4v-9z M4 7.5l8 4 8-4 M12 11.5v9",
	art: "M4.5 5.5h15v13h-15z M4.5 15l4-4 3 3 3-3.5 5 5 M9 9.5a1 1 0 1 1-2 0 1 1 0 0 1 2 0z",
	music: "M9 17.5V5.5l10-2v12 M9 17.5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z M19 15.5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z",
	menu: "M4.5 9.5h3l5-4v13l-5-4h-3z M16 9a4 4 0 0 1 0 6 M18.5 6.5a7.5 7.5 0 0 1 0 11",
	books: "M5 4.5h11a2 2 0 0 1 2 2v13H7a2 2 0 0 1-2-2z M5 17.5a2 2 0 0 1 2-2h11 M9 8.5h6",
	videos: "M4.5 6.5h15v11h-15z M10 9.5v5l4.5-2.5z",
};
// Review's rows: Add Files' pixel icons (px/, tools/design-files.py), at
// 20 px, one pixel a cell; the line mark for a row with none (PICO-8, PortMaster)
const SUM_PX = { games: "cart", bios: "bios", music: "songs", menu: "menu-music", books: "audiobook", videos: "video", art: "boxart", compress: "compress", verify: "verify", card: "sdcard" };
function sumIcon(k) {
	if (!SUM_PX[k]) return basicIcon(k);
	return h("img", { class: "px sum-px", src: "px/" + SUM_PX[k] + ".png", width: 20, height: 20, alt: "" });
}
function basicIcon(k) {
	const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
	svg.setAttribute("viewBox", "0 0 24 24");
	svg.setAttribute("aria-hidden", "true");
	const p = document.createElementNS("http://www.w3.org/2000/svg", "path");
	p.setAttribute("d", BASIC_ICON[k]);
	svg.append(p);
	return svg;
}
const lastPart = (p) => p.split(/[\\/]/).filter(Boolean).pop() || p;
const namesOf = (l, n = 3) => l.length <= n ? trList(l) : tr("{l} and {l2} more", { l: trList(l.slice(0, n)), l2: l.length - n });
const dirOf = (p) => p.replace(/[\\/][^\\/]*$/, "");

// The games copied from one added folder or file, and their bytes
function basicGamesIn(path) {
	const on = picked().filter((x) => under(x.game.path, path) && x.game.card !== "same");
	return [on.length, on.reduce((n, x) => n + x.bytes, 0)];
}
// The BIOS files found, by the folder they're in: [folder, files]
function basicBiosFolders() {
	const by = new Map();
	for (const f of biosAllFound()) {
		const d = dirOf(f.path);
		if (!by.has(d)) by.set(d, []);
		by.get(d).push(f);
	}
	return [...by];
}
// The BIOS the games need that nothing gives: on the card, or found
function basicBiosMissing() {
	return biosNeeded().filter(([b, n]) => !b.optional && n > 0 && !state.games.biosSkip.has(b.key)
		&& !(biosOnCard(b.key) || {}).good && !(biosMine(b.key) || {}).good && !biosComing(b));
}
// What Basic copies, in bytes: games, BIOS files, what came with the games,
// PICO-8 and PortMaster
function basicBytes() {
	const games = picked().filter((x) => x.game.card !== "same").reduce((n, x) => n + x.bytes, 0);
	const picks = new Set(biosPicks().map((b) => b.path));
	const bios = biosAllFound().filter((f) => picks.has(f.path)).reduce((n, f) => n + f.bytes, 0);
	return games + bios + mediaBytes() + extrasBytes() + avBytes();
}
// The footer on Basic's pages: what's copied, and the card's room
function basicSaid(card) {
	const n = picked().length + biosPicks().length + (pico8Sends() ? 1 : 0) + (pmSends() ? 1 : 0) + avPicks().length;
	if (!n) return "";
	const room = gamesFirst() && card ? gamesRoom(card) : null;
	const free = room ? (room.exact ? tr("{size} free", { size: size(room.bytes) }) : tr("~ {size} free", { size: size(room.bytes) })) : card && card.free_bytes != null ? freeSaid(roomLeft(card)) : "";
	return (window.zCompSaid && window.zCompSaid() ? tr("~ {size} to copy", { size: size(basicBytes()) }) : tr("{size} to copy", { size: size(basicBytes()) })) + (free ? " · " + free : "") + (state.step === "summary" && state.install && state.install.how !== "done" ? " · " + tr("copied once ZyperOS is installed") : "");
}

// The switch at the status line's right end: on Add Files only, its room
// kept everywhere else
function renderMode() {
	const on = state.screen === "main" && state.step === "games";
	const m = $("add-mode");
	m.classList.toggle("off", !on);
	for (const b of m.querySelectorAll("button")) {
		b.setAttribute("aria-pressed", String((b.dataset.mode === "basic") === state.basic));
		b.tabIndex = on ? 0 : -1;
	}
}
$("add-mode").addEventListener("click", (e) => {
	const b = e.target.closest("[data-mode]");
	if (!b || (b.dataset.mode === "basic") === state.basic) return;
	state.basic = b.dataset.mode === "basic";
	popClose();
	$("add-menu").hidden = true;
	render();
});

// The tiles. Drawn again only when what they say changes
function renderBasic(card) {
	const here = state.step === "games" && state.basic;
	document.querySelector('.step[data-step="games"]').classList.toggle("is-basic", state.basic);
	// + PICO-8 and + PortMaster: Advanced's own links, at the title's right
	const ex = $("head-extras"), row = $("src-row");
	for (const id of ["games-pico8", "games-pm"]) {
		const b = $(id);
		if (here && b.parentElement !== ex) ex.append(b);
		if (!here && b.parentElement !== row) row.append(b);
	}
	ex.hidden = !here;
	if (!here) return;
	const g = state.games;
	const looking = g.scanning || (!g.scan && g.paths.length > 0);
	const left = cantAdd(), untagged = left.filter((x) => x.noShelf).length;
	const missing = basicBiosMissing();
	const tiles = [
		{ k: "games", name: tr("Games"), what: tr("Folders with your games. Each game goes to its system."), add: tr("Add game folders"),
			items: g.paths.map((p) => { const [n, b] = basicGamesIn(p); return [pathShown(p), looking ? tr("Looking…") : trn(n, "{n} game", "{n} games", { n: n.toLocaleString() }) + " · " + size(b)]; }),
			left: looking || !left.length ? "" : (untagged === left.length ? trn(left.length, "{left} file left out: no system found for it", "{left} files left out: no system found for them", { left: left.length.toLocaleString() }) : trn(left.length, "{left} file left out", "{left} files left out", { left: left.length.toLocaleString() })),
			warn: false },
		{ k: "bios", name: "BIOS", what: tr("Files some systems need to start games."), add: tr("Add BIOS files"),
			items: basicBiosFolders().map(([d, fs]) => [d, trn(fs.length, "{fs} file", "{fs} files", { fs: fs.length.toLocaleString() }) + " · " + size(fs.reduce((n, f) => n + f.bytes, 0))]),
			left: g.biosLooking ? tr("Looking…") : g.biosNote || (missing.length ? trn(missing.length, "{SHELF_NAME}'s BIOS is still missing", "BIOS for {missing} systems are still missing", { SHELF_NAME: SHELF_NAME[missing[0][0].tag] || missing[0][0].tag, missing: missing.length }) : ""),
			warn: !g.biosLooking && (!!g.biosNote || missing.length > 0) },
		...AV_KINDS.map((k) => ({ k, name: AV_NAME[k], what: AV_TILE[k][0], add: AV_TILE[k][1],
			items: state.av.paths[k].map((p) => [pathShown(p), state.av.looking[k] ? tr("Looking…") : avSaid(k, p)]),
			left: state.av.looking[k] ? "" : avLeft(k), warn: !state.av.looking[k] && avWont(k).length > 0 })),
	];
	const key = JSON.stringify(tiles);
	const box = $("basic-tiles");
	$("basic-art").checked = !!g.dlArt;
	if (typeof zSrc !== "undefined") zSrc.easy();
	if (box.dataset.key === key) return;
	box.dataset.key = key;
	box.replaceChildren(...tiles.map((t) => {
		const has = t.items.length > 0;
		const items = h("div", { class: "bt-items" }, t.items.map(([path, said]) => h("div", { class: "bt-item", title: path },
			h("span", { class: "bt-n", text: lastPart(path) }), h("span", { class: "bt-s", text: said }),
			h("button", { type: "button", class: "bt-x", "aria-label": tr("Remove {lastPart}", { lastPart: lastPart(path) }), "data-basic-x": t.k, "data-path": path, text: "×" }))));
		return h("div", { class: "bt" + (has ? " has" : ""), "data-k": t.k },
			h("div", { class: "bt-top" }, basicIcon(t.k), h("b", { text: t.name }), h("span", { class: "bt-ok", hidden: !has, text: "✓" })),
			!has && h("p", { class: "bt-what", text: t.what }),
			items,
			h("p", { class: "bt-left" + (t.warn ? " warn" : ""), text: t.left }),
			h("button", { type: "button", class: "bt-add", "data-basic-add": t.k, ...(t.k === "games" ? { "data-addmenu": "" } : t.k === "bios" ? {} : { "data-addmenu": t.k }),
				disabled: t.k === "bios" && g.biosLooking, text: has ? tr("Add more") : t.add }));
	}));
}
$("basic-tiles").addEventListener("click", (e) => {
	const x = e.target.closest("[data-basic-x]");
	if (x) {
		if (x.dataset.basicX === "games") return removeGamePath(x.dataset.path);
		if (AV_KINDS.includes(x.dataset.basicX)) return avRemoveSource(x.dataset.basicX, x.dataset.path);
		const d = x.dataset.path;
		state.games.biosFound = biosAllFound().filter((f) => dirOf(f.path) !== d);
		return render();
	}
	// (the Games tile's Add opens Add's menu: data-addmenu)
	if (e.target.closest('[data-basic-add="bios"]')) $("bios-look").click();
});
$("basic-art").addEventListener("change", (e) => { state.games.dlArt = e.target.checked; render(); });

// The files' Review, Easy's and Advanced's: a row for each kind of file copied, by its name on Add Files, with its folders
// and size, and a Change to where it was chosen; in Advanced, how they're compressed and checked too. Last, one line for
// the files left out, its button opening them with the reasons
function renderSummary(card) {
	if (state.step !== "summary") return;
	// The questions before the copy (askGames: the card's room), asked here
	const ask = $("games-ask"), sec = document.querySelector('.step[data-step="summary"]');
	if (ask.parentElement !== sec) sec.append(ask);
	const g = state.games;
	const on = picked().filter((x) => gamesFirst() || g.thereDo === "overwrite" ? x.game.card !== "same" : x.game.card === "new");
	const rows = [];
	// (its picture, name, what it is, more under that, its size, where Change goes)
	const row = (k, name, what, more, total, to) => rows.push([k, name, what, more, total, to]);
	if (on.length) row("games", tr("Games"), (trn(on.length, "{on} game", "{on} games", { on: on.length.toLocaleString() })), g.paths.filter((p) => basicGamesIn(p)[0]).map(lastPart).join(", "),
		size(on.reduce((n, x) => n + x.bytes, 0)), "tab:games");
	// (the ones the card has: skipped or replaced, said here, not asked game by game)
	const there = card && !gamesFirst() ? addable().filter((x) => x.card !== "new" && !g.on.has(x.id)).length : 0;
	const asked = !gamesFirst() ? thereCount(planFor(card)) : 0;
	const picks = new Set(biosPicks().map((b) => b.path));
	const bios = biosAllFound().filter((f) => picks.has(f.path));
	if (bios.length) row("bios", tr("BIOS files||label"), bios.length > 2 ? (trn(bios.length, "{bios} file", "{bios} files", { bios: bios.length.toLocaleString() })) : bios.map((f) => lastPart(f.path)).join(", "),
		[...new Set(bios.map((f) => lastPart(dirOf(f.path))))].join(", "), size(bios.reduce((n, f) => n + f.bytes, 0)), "tab:bios");
	for (const k of AV_KINDS) {
		const on = avPicks().filter((p) => p.kind === k);
		if (on.length) row(k, k === "music" ? tr("Songs") : AV_NAME[k], avUnit(k, on.length) + avMade(k),
			state.av.paths[k].filter((p) => avItems(k).some((it) => it.source === p && it.tracks.some((t) => avOn(k, it, t)))).map(lastPart).join(", "), size(avBytes(on)), "tab:av");
	}
	for (const x of extraRows()) row(x.key === "pm" ? "pm" : "pico8", x.name, x.key === "pm" ? tr("For use without Wi-Fi") : state.pico8 ? lastPart(state.pico8.path) : "", "", x.bytes ? size(x.bytes) : "", "tab:games");
	// Artwork: what the computer has with the files, and what is downloaded, each kind by its name
	const m = mediaOf(), dl = window.zArtNeeds ? window.zArtNeeds() : [], got = g.dlArt ? 0 : artCopied(), kinds = (l) => l.filter(([n]) => n).map(([n, a, b]) => n.toLocaleString() + " " + (n === 1 ? a : b)).join(" · ");
	const mine = m.covers + m.videos > 0, dls = dl.reduce((n, [c]) => n + c, 0);
	if (on.length || dls) {
		const time = dls && ssOn() ? artLacks().length : 0;
		row("art", tr("Artwork"), dls ? kinds(dl) : mine ? tr("From this computer") : got ? trn(got, "Downloaded for {got} game", "Downloaded for {got} games", { got: got.toLocaleString() }) : tr("None"),
			dls ? (time ? tr("Downloaded while copying, {long}. Where there are several matches, the first is used.", { long: zSrc.long(5 * time) }) : tr("Downloaded while copying. Where there are several matches, the first is used.")) + (mine ? " " + tr("The rest is from this computer.") : "") : "",
			mine ? size(mediaBytes()) : "", "tab:media");
	}
	if (asked && g.thereDo === "overwrite") row("card", tr("On the card"), (trn(asked, "{asked} game", "{asked} games", { asked: asked.toLocaleString() })), tr("Replaced"), "", "menu:there");
	else if (asked + there) row("card", tr("On the card"), (trn(asked + there, "{asked} game", "{asked} games", { asked: (asked + there).toLocaleString() })), tr("Skipped"), "", asked ? "menu:there" : "");
	const comp = window.zCompSaid();
	if (!state.basic && (on.length || avPicks().length)) row("compress", tr("Compression"), comp ? comp[0] : window.zCompressOn() ? tr("Nothing can be made smaller") : tr("Off"), "", comp ? comp[1] : "", pickedConvertible().length || avPicks().length ? "compress" : "");
	else if (comp) row("compress", tr("Compression"), comp[0], "", comp[1], "tab:games");
	if (!state.basic && rows.length) row("verify", tr("Verify"), g.checkCopies ? tr("On (slower)") : tr("Off"), "", "", "menu:verify");
	// (the games' folders, as Restore last session filled them in: a Restored tag, until they're changed)
	for (const r of rows) r[6] = r[0] === "games" && restoredAs("files");
	const t = $("sum-table"), tk = JSON.stringify(rows);
	if (t.dataset.key !== tk) {
		t.dataset.key = tk;
		t.replaceChildren(...rows.map(([k, name, what, more, total, to, restored]) => h("div", { class: "sum-row" },
			h("span", { class: "sum-k" }, sumIcon(k), name, restored ? h("span", { class: "tag-restored", text: tr("Restored"), title: tr("From your last session") }) : false),
			h("span", { class: "sum-v two" }, h("b", { text: what }), more ? h("small", { text: more, title: more }) : false), h("span", { class: "sum-s", text: total }),
			to ? h("button", { type: "button", class: "link", "aria-label": tr("Change {name}", { name: trLow(name) }), text: tr("Change"), ...(to.startsWith("menu:") ? { "data-menu": to.slice(5) } : { "data-sum-go": to }) }) : h("span"))));
	}
	// (the card's own waiting changes, their rows after these: addfiles.js)
	if (window.zRvDraw) window.zRvDraw();
	// What can't be copied, by system: none found, or the system's
	// (and the audio and video files that won't play in their part). A game that was selected and refused is said by itself
	const left = [...cantAdd(), ...AV_KINDS.flatMap((k) => avWont(k).map(([name, why, path]) => ({ name, why, path, part: AV_NAME[k] })))];
	const bad = left.filter((x) => x.tag), none = notSupported();
	const by = new Map();
	for (const x of left) {
		// (a file the look left out says no system: "Other files")
		const sys = x.part || (x.tag ? SHELF_NAME[x.tag] || x.tag : x.noShelf ? tr("No system found") : tr("Other files"));
		if (!by.has(sys)) by.set(sys, []);
		by.get(sys).push(x);
	}
	const open = (renderSummary.open ||= new Set());
	$("cant-h").hidden = !bad.length;
	$("cant-n").textContent = (trn(bad.length, "{bad} game", "{bad} games", { bad: bad.length.toLocaleString() }));
	const rest = left.length - bad.length + none.reduce((n, x) => n + x.n, 0), all = open.has("");
	$("sum-left").hidden = !rest;
	if (rest) {
		$("sum-left-n").textContent = (rest === 1 ? (g.paths.length > 1 ? tr("Left out: {rest} other file in the folders that ZyperOS cannot use", { rest: rest.toLocaleString() }) : tr("Left out: {rest} other file in the folder that ZyperOS cannot use", { rest: rest.toLocaleString() })) : (g.paths.length > 1 ? tr("Left out: {rest} other files in the folders that ZyperOS cannot use", { rest: rest.toLocaleString() }) : tr("Left out: {rest} other files in the folder that ZyperOS cannot use", { rest: rest.toLocaleString() })));
		$("sum-left-b").textContent = all ? tr("Hide") : tr("Which files?");
		$("sum-left-b").setAttribute("aria-expanded", String(all));
	}
	const shown = [...by].filter(([, files]) => all || files.some((x) => x.tag)), more = all ? none : [];
	$("cant").hidden = !shown.length && !more.length;
	// (under the line whose button opened it, or under what was refused)
	if (all) $("sum-left").after($("cant")); else $("cant-h").after($("cant"));
	const ck = JSON.stringify([left, none, [...open]]);
	if ($("cant").dataset.key === ck) return;
	$("cant").dataset.key = ck;
	$("cant").replaceChildren(...shown.map(([sys, files]) => h("div", { class: "cant-row", "data-fold": sys },
		h("div", { class: "cant-head" }, h("b", { text: sys }), h("span", { text: (trn(files.length, "{files} file", "{files} files", { files: files.length.toLocaleString() })) }),
			h("button", { type: "button", class: "cant-why", "data-sys": sys, "aria-expanded": String(open.has(sys)), text: open.has(sys) ? tr("Hide") : tr("Why?") })),
		h("div", { class: "cant-files", hidden: !open.has(sys) }, files.map((f) => h("div", { class: "cant-file", "data-fold": sys + "\n" + (f.path || f.name) },
			h("span", { class: "cant-n", text: f.name, title: f.path }), h("span", { class: "cant-w", text: sentence(cap1(trSaid(f.why))) }),
			h("span", { class: "cant-fix", text: tr("Fix on your computer") })))))),
		...more.map((x) => h("div", { class: "cant-row", "data-fold": x.name }, h("div", { class: "cant-head" }, h("b", { text: x.name }), h("span", { text: x.unit === "game" ? (trn(x.n, "{n} game", "{n} games", { n: x.n.toLocaleString() })) : (trn(x.n, "{n} file", "{n} files", { n: x.n.toLocaleString() })), title: x.dirs.join(", ") }),
			h("span", { class: "cant-no", text: tr("ZyperOS does not have this system") })))));
}
$("cant").addEventListener("click", (e) => {
	const b = e.target.closest(".cant-why");
	if (!b) return;
	const open = (renderSummary.open ||= new Set());
	if (open.has(b.dataset.sys)) open.delete(b.dataset.sys); else open.add(b.dataset.sys);
	render();
});
$("sum-left-b").addEventListener("click", () => {
	const open = (renderSummary.open ||= new Set());
	if (open.has("")) open.clear(); else open.add("");
	render();
});
// Change: back to where that row was chosen, Add Files on its tab
$("sum-table").addEventListener("click", (e) => {
	const m = e.target.closest("[data-menu]"), b = e.target.closest("[data-sum-go]");
	if (m) return reviewMenu(m);
	if (!b) return;
	sfx("tap");
	const to = b.dataset.sumGo;
	if (!to.startsWith("tab:")) return go(to);
	goFiles(to.slice(4));
});
// Add Files, on this computer's files and the tab asked for
function goFiles(tab) {
	// (the tabs are Advanced's: Easy has none to open)
	state.basic = false;
	state.games.view = "add";
	go("games");
	if (window.__mkTabGo) window.__mkTabGo(tab);
}

// ---- Audio and Video -------------------------------------------------------

// Music, menu music, audiobooks and videos: the folders and files added for
// each part, as audio.rs lays them out on the card (scan_audio), each file
// selected unless cleared; the card's own, for the Card view (card_audio)
const AV_KINDS = ["music", "menu", "books", "videos"];
const AV_NAME = { music: tr("Music"), menu: tr("Menu Music"), books: tr("Audiobooks"), videos: tr("Videos") };
const AV_COLOR = { music: "#8FBF3F", menu: "#C9A23F", books: "#5FA8C9", videos: "#B46FC9" };
const AV_TILE = {
	music: [tr("Albums and songs for the Music app."), tr("Add music")],
	menu: [tr("MP3 or Ogg songs played in the menus."), tr("Add menu music")],
	books: [tr("A folder for each book."), tr("Add audiobooks")],
	videos: [tr("Films, or a folder for each series."), tr("Add videos")],
};
const AV_PLAYS = {
	music: tr("MP3, M4A, M4B, AAC, FLAC, Ogg, Opus and WAV."),
	menu: tr("MP3 and Ogg, two folders deep."),
	books: tr("A folder per book, or one M4B."),
	videos: tr("MP4, MKV, WebM, MOV and AVI. A film on its own, or a folder per series."),
};
state.av = {
	paths: { music: [], menu: [], books: [], videos: [] },
	items: { music: [], menu: [], books: [], videos: [] },
	looking: {}, error: "", for: undefined,
	// items taken off the list (× on its row), files cleared, folders opened,
	// parts folded
	gone: new Set(), off: new Set(), open: new Set(), shut: new Set(),
	// which list: "games" or "audio"; the card's, and those selected to delete
	kind: "games", card: null, cardFor: null, cardLooking: false, cardError: "", cdel: new Set(),
	play: null,
};
const avItemKey = (k, it) => k + "\n" + it.source + "\n" + it.name;
const avTrackKey = (k, it, t) => avItemKey(k, it) + "\n" + t.rel;
function avItems(k) {
	return state.av.items[k].filter((it) => !state.av.gone.has(avItemKey(k, it)));
}
// A file goes unless it won't play there (and isn't converted), the card
// has it, or it's cleared
const avOn = (k, it, t) => (!t.wont || avConverts(t)) && !t.there && !state.av.off.has(avTrackKey(k, it, t));
const AV_UNIT = { music: ["song", "songs"], menu: ["song", "songs"], books: ["file", "files"], videos: ["video", "videos"] };
function avUnit(k, n) {
	return k === "videos" ? (trn(n, "{n} video", "{n} videos", { n: n.toLocaleString() })) : k === "books" ? (trn(n, "{n} file", "{n} files", { n: n.toLocaleString() })) : (trn(n, "{n} song", "{n} songs", { n: n.toLocaleString() }));
}
// What's copied: a part, the file, the item's folder and its place in it
function avPicks() {
	const out = [];
	for (const k of AV_KINDS) for (const it of avItems(k)) for (const t of it.tracks)
		if (avOn(k, it, t)) {
			// and what it is made into first, and about its size as copied
			const b = avBecomes(k, t);
			out.push({ kind: k, path: t.path, dest: it.dest, rel: t.rel, bytes: t.bytes, after: b ? b.bytes : t.bytes, key: avTrackKey(k, it, t), item: it.name,
				to: b && !b.box ? { fmt: b.fmt, kbps: b.kbps } : null, fit: b && b.box || null });
		}
	return out;
}
// (with the tags changed in its info, its album art and a video's poster: Add Files' window.avExtras)
const avSend = (p) => ({ kind: p.kind, path: p.path, dest: p.dest, rel: p.rel, to: p.to, fit: p.fit, ...(window.avExtras ? window.avExtras(p) : {}) });
// (as copied: made smaller, where it will be)
const avBytes = (picks = avPicks()) => picks.reduce((n, p) => n + p.after, 0);
const avLooking = () => AV_KINDS.some((k) => state.av.looking[k]);
// The files of a part that won't play there: [name, why]
function avWont(k) {
	const out = [];
	for (const it of avItems(k)) for (const t of it.tracks) if (t.wont && !avConverts(t)) out.push([t.rel.split("/").pop(), t.wont, t.path]);
	return out;
}

// Compressing audio and video (audioconv.rs, shrink.rs's film), on
// Compression Settings and with Compress now: a choice for each kind of
// file, "keep" or "<format>-<kbps>"; Menu Music's files it can't play,
// converted ("leave": left out); Videos made to fit a box. A file at or
// under the bitrate chosen is kept as it is; a conversion never goes above
// the file's own. Basic converts them too
// (copied as they are until compressing is turned on, the user, 2026-12-21; files the menu can't play are still converted)
state.av.cz = { copy: true, lossless: "ogg-256", lossy: "keep", books: "keep", menu: "mp3-192", video: "fit" };
// the rows opened on the page; the handheld's screen, for Fit the screen
state.av.czOpen = new Set();
state.av.screen = null;
state.av.screenFor = undefined;
const avRates = (rates) => [["keep", tr("Keep as is")], ...rates.map((r) => ["mp3-" + r, tr("MP3") + " · " + tr("{r} kbps", { r })]), ...rates.map((r) => ["ogg-" + r, tr("Ogg") + " · " + tr("{r} kbps", { r })])];
// Five each, never below 48 kbps: the games' Smallest step (Beehive's Ogg
// Vorbis q-1)
const AV_CZ = [
	["lossless", tr("Lossless music"), "FLAC and WAV", avRates([256, 160, 96, 48])],
	["lossy", tr("Other music"), tr("MP3, AAC and Ogg"), avRates([192, 128, 96, 48])],
	["books", tr("Audiobooks"), "", avRates([128, 96, 64, 48])],
	["menu", tr("Convert unsupported files"), "", [["mp3-192", tr("To MP3") + " · " + tr("192 kbps")], ["mp3-128", tr("To MP3") + " · " + tr("128 kbps")], ["ogg-96", tr("To Ogg") + " · " + tr("96 kbps")], ["ogg-48", tr("To Ogg") + " · " + tr("48 kbps")], ["leave", tr("Leave out")]]],
	["video", tr("Videos"), "", [["keep", tr("Keep as is")], ["720p", "720p"], ["480p", "480p"], ["fit", tr("Fit the screen")]]],
];
const AV_BOX = { "720p": [1280, 720], "480p": [854, 480] };
// A file its part plays only once converted, and converted
const avConverts = (t) => !!t.converts && (state.basic || state.av.cz.menu !== "leave");
// Which row of the page a file is in
const avGroup = (k, t) => k === "books" ? "books" : k === "videos" ? "video" : t.wont ? "menu" : t.lossless ? "lossless" : "lossy";
// The box a video is made to fit
function avBox() {
	const v = state.av.cz.video;
	return v === "fit" ? state.av.screen || [640, 480] : AV_BOX[v];
}
// What a file becomes, and about its size: null where it goes as it is.
// From its own bitrate (scan_audio reads it); a video's picture at its
// box's rate (shrink.rs's film: 900 kbit/s at 640x480, by area, 700 to
// 2,500) and its sound at 128
function avBecomes(k, t) {
	const c = state.av.cz;
	if (t.wont) {
		if (!avConverts(t)) return null;
		const [fmt, br] = (c.menu === "leave" ? "mp3-192" : c.menu).split("-");
		const src = t.kbps || +br;
		return { fmt, kbps: +br, conv: true, bytes: Math.round(t.bytes * Math.min(+br, src) / src) };
	}
	if (c.copy) return null;
	if (k === "videos") {
		// (decodes: this computer can make it smaller, shrink.rs's film_reads)
		if (c.video === "keep" || !t.decodes) return null;
		const [w, h] = avBox();
		// (an old card's video, not read yet: made smaller once it's read for its copy, its size then not known)
		if (t.unread) return { fmt: "mp4", box: [w, h], bytes: t.bytes, unknown: true };
		if (!t.kbps) return null;
		const rate = Math.min(2500, Math.max(700, Math.round(900 * w * h / (640 * 480)))) + 128;
		return rate < t.kbps ? { fmt: "mp4", box: [w, h], bytes: Math.round(t.bytes * rate / t.kbps) } : null;
	}
	if (!t.decodes) return null;
	const v = k === "books" ? c.books : t.lossless ? c.lossless : c.lossy;
	if (v === "keep") return null;
	const [fmt, br] = v.split("-");
	const src = t.kbps || (t.lossless ? 900 : 256);
	if (src <= +br) return null;
	return { fmt, kbps: +br, bytes: Math.round(t.bytes * +br / src) };
}
// Something on the page would change a file
const avChanges = () => avPicks().some((p) => p.to || p.fit);
// Compression Settings on screen with audio on it stays, every choice made
// to change nothing, to change one again
const avStays = () => state.step === "compress" && !state.basic && avPicks().length > 0;
// The handheld's screen, asked once for each handheld and board
function avScreen() {
	const a = state.av, key = state.device + "|" + (state.board || "");
	if (a.screenFor === key) return;
	a.screenFor = key;
	invoke("handheld_screen", { device: state.device || "", board: state.board && state.board !== "not-sure" ? state.board : null })
		.then((s) => { if (a.screenFor === key) { a.screen = s; render(); } })
		.catch(() => {});
}

// Compression Settings' Audio and Video: a row for each kind found among
// the files selected, its choice, files, size now → about after, and how
// much smaller; each opens to its albums and folders (Albums and Singles
// where there are both). Drawn again only when it changes, as a menu
// redrawn under the pointer closes
// The files selected, by the page's rows (a converted one there even when
// left out, to be put back)
function avCzGroups() {
	const a = state.av, groups = { lossless: [], lossy: [], books: [], menu: [], video: [] };
	for (const k of AV_KINDS) for (const it of avItems(k)) for (const t of it.tracks) {
		const on = avOn(k, it, t) || (!state.basic && t.converts && !t.there && !a.off.has(avTrackKey(k, it, t)));
		if (on) groups[avGroup(k, t)].push({ k, it, t, to: avBecomes(k, t) });
	}
	return groups;
}
// A row's menu: MP3 and Ogg under their own headings, each just its
// bitrate there; the one chosen keeps its format, as a closed menu shows
// only it
function avOptions(os, cur) {
	const opt = ([v, t]) => `<option value="${v}"${cur === v ? " selected" : ""}>${cur === v ? t : t.replace(/^[^·]*(MP3|Ogg)[^·]* · /, "")}</option>`;
	const out = [], by = {};
	for (const o of os) {
		const f = /^[^·]*(MP3|Ogg)[^·]* · /.exec(o[1]);
		if (!f) { out.push(opt(o)); continue; }
		if (!by[f[1]]) { by[f[1]] = []; out.push(f[1]); }
		by[f[1]].push(opt(o));
	}
	return out.map((x) => by[x] ? `<optgroup label="${x}">${by[x].join("")}</optgroup>` : x).join("");
}

// Audio and Video's headings, as the games': the kinds and the files in each put in order at a click, not as sizes change
const avSort = { key: "name", up: true };
const AV_HEADS = [["name", tr("Name")], ["make", tr("Format")], ["files", tr("Files")], ["now", tr("Now")], null, ["after", tr("Compressed")], ["saved", tr("Saved")]];
let avOrder = null;
// what a row is put in order by: [name, files, now, after, format]
function avInOrder(kinds, lists) {
	const k = avSort.key, way = avSort.up ? 1 : -1;
	const fmt = (x) => x.to ? x.to.fmt + String(x.to.kbps || 0).padStart(4, "0") : x.t.ext.toLowerCase();
	const add = (m, key, name, x) => { const r = m.get(key) || [name, 0, 0, 0, fmt(x)]; r[1]++; r[2] += x.t.bytes; r[3] += x.to && !x.to.unknown ? x.to.bytes : x.t.bytes; m.set(key, r); };
	const tops = new Map(), subs = new Map();
	for (const [g, label] of kinds) for (const x of lists[g]) { add(tops, g, label, x); add(subs, g + "|" + (x.it.dest ? x.it.name : x.t.rel.split("/").pop().replace(/\.[^.]+$/, "")), x.it.dest ? x.it.name : x.t.rel.split("/").pop(), x); }
	const ids = JSON.stringify([avSort, [...tops.keys()], [...subs.keys()].sort()]);
	if (!avOrder || avOrder.ids !== ids) {
		const val = (r) => k === "files" ? r[1] : k === "now" ? r[2] : k === "after" ? r[3] : k === "saved" ? 1 - r[3] / (r[2] || 1) : k === "make" ? r[4] : 0;
		const cmp = (a, b) => a < b ? -1 : a > b ? 1 : 0, named = (a, b) => a[0].localeCompare(b[0], undefined, { numeric: true, sensitivity: "base" });
		const rank = (m, byName) => new Map([...m].sort((a, b) => (k === "name" ? byName(a, b) * way : cmp(val(a[1]), val(b[1])) * way || byName(a, b))).map(([key], i) => [key, i]));
		// (by name, the kinds keep the order they always had)
		const at = new Map(kinds.map(([g], i) => [g, i]));
		avOrder = { ids, tops: rank(tops, (a, b) => at.get(a[0]) - at.get(b[0])), subs: rank(subs, (a, b) => named(a[1], b[1])) };
	}
	return [...kinds].sort((a, b) => avOrder.tops.get(a[0]) - avOrder.tops.get(b[0]));
}
const avSub = (g, l) => l.sort((a, b) => avOrder.subs.get(g + "|" + a[0]) - avOrder.subs.get(g + "|" + b[0]));
function avHead() {
	let head = $("cz-av-head");
	if (!head) {
		head = document.createElement("div");
		head.id = "cz-av-head";
		for (const h of AV_HEADS) {
			const c = document.createElement("span");
			if (h) { const b = document.createElement("button"); b.type = "button"; b.className = "gt-sort"; b.dataset.avSort = h[0]; b.textContent = h[1]; c.append(b); }
			head.append(c);
		}
		head.addEventListener("click", (e) => {
			const b = e.target.closest("[data-av-sort]");
			if (!b) return;
			const k = b.dataset.avSort;
			if (avSort.key === k) avSort.up = !avSort.up; else { avSort.key = k; avSort.up = !["files", "now", "after", "saved"].includes(k); }
			czGlide(render, true);
		});
		$("cz-av-table").before(head);
	}
	for (const b of head.querySelectorAll("[data-av-sort]")) {
		const on = b.dataset.avSort === avSort.key;
		b.classList.toggle("on", on);
		if (on) b.setAttribute("aria-sort", avSort.up ? "ascending" : "descending"); else b.removeAttribute("aria-sort");
	}
}
function renderCzAv() {
	const a = state.av, c = a.cz;
	avScreen();
	const groups = avCzGroups();
	const shown = AV_CZ.filter(([g]) => groups[g].length);
	$("cz-av").hidden = !shown.length;
	$("cz-av-none").hidden = !!shown.length;
	if (!shown.length) return;
	const sz = (b, after, out) => c.copy && after === b ? `<span class="cpav-b">${size(b)}</span><span class="cpav-a"></span><span class="cpav-z"></span><span class="cpav-p"></span>` : out
		? `<span class="cpav-b">${size(b)}</span><span class="cpav-a">→</span><span class="cpav-z">${tr("Left out")}</span><span class="cpav-p"></span>`
		: "<span class=\"cpav-b\">" + size(b) + "</span><span class=\"cpav-a\">→</span><span class=\"cpav-z\">" + (Number.isNaN(after) ? tr("Unknown") : after !== b ? "~ " + size(after) : "same") + "</span><span class=\"cpav-p\">" + (b && after < b ? "↓ " + Math.round((1 - after / b) * 100) + "%" : "") + "</span>";
	const esc = (x) => String(x).replace(/[&<>"]/g, (ch) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[ch]);
	let before = 0, after = 0, files = 0;
	avHead();
	const flt = avFOn(), kept = {};
	for (const g in groups) kept[g] = flt ? groups[g].filter(avKeep) : groups[g];
	// (the total: everything copied, whatever the filter shows)
	for (const [g] of shown) if (g !== "menu" || c.menu !== "leave") { files += groups[g].length; for (const x of groups[g]) { before += x.t.bytes; after += x.to ? x.to.bytes : x.t.bytes; } }
	const flat = [], isOpen = (k) => flt ? !avF.shut.has(k) : a.czOpen.has(k);
	const rows = avInOrder(shown.filter(([g]) => kept[g].length), kept).map(([g, label, hint, os]) => {
		const list = kept[g], full = groups[g], out = g === "menu" && c.menu === "leave";
		const b = list.reduce((n, x) => n + x.t.bytes, 0), af = list.reduce((n, x) => n + (x.to ? x.to.bytes : x.t.bytes), 0);
		// what the unsupported row found, and what they become: "M4A in Menu Music → MP3"
		if (g === "menu") {
			const by = {};
			for (const x of list) (by[AV_NAME[x.k]] ||= new Set()).add(x.t.ext);
			hint = (out ? Object.entries(by).map(([part, f]) => tr("{x} in {part}", { x: [...f].join(", "), part })).join("; ") : (c.menu.startsWith("ogg") ? tr("{entries} → Ogg", { entries: Object.entries(by).map(([part, f]) => tr("{x} in {part}", { x: [...f].join(", "), part })).join("; ") }) : tr("{entries} → MP3", { entries: Object.entries(by).map(([part, f]) => tr("{x} in {part}", { x: [...f].join(", "), part })).join("; ") })));
		}
		// videos this computer can't make smaller: their types, copied as they are
		if (g === "video") {
			const as = [...new Set(list.filter((x) => !x.t.decodes).map((x) => x.t.ext))];
			if (as.length && !c.copy && c.video !== "keep") hint = trn(list.length, "{as} copied as it is", "{as} copied as they are", { as: as.join(", ") });
		}
		// opened: its albums and folders; Albums and Singles where there are both
		const albums = new Map(), singles = [];
		for (const x of list) {
			// (an old card's video, not read yet: its size made smaller not known)
			const af1 = x.to ? (x.to.unknown ? NaN : x.to.bytes) : x.t.bytes;
			if (!x.it.dest) { singles.push([x.t.rel.split("/").pop().replace(/\.[^.]+$/, ""), 1, x.t.bytes, af1, new Set([x.t.ext])]); continue; }
			const al = albums.get(x.it.name) || [x.it.name, 0, 0, 0, new Set()];
			al[1]++; al[2] += x.t.bytes; al[3] += af1; al[4].add(x.t.ext);
			albums.set(x.it.name, al);
		}
		const one = ([name, n, b1, a1, f], cls, song) => `<div class="cpav-sub${cls}" data-gl="${esc(g + "|" + name)}"><span class="cpav-n" title="${esc(name)}">${esc(name)}</span><span class="cpav-f">${song ? [...f][0] : n + " " + [...f].join(", ")}</span>${sz(b1, a1, out)}</div>`;
		const sum = (l) => l.reduce((m, x) => [m[0] + x[1], m[1] + x[2], m[2] + x[3]], [0, 0, 0]);
		const unit = g === "video" ? ["video", "videos"] : g === "books" ? ["file", "files"] : ["song", "songs"];
		const group = (key, name, l, song) => {
			const o = isOpen(g + "|" + key), [n, b1, a1] = sum(l);
			return "<div class=\"cpav-sub cpav-g\" data-gl=\"" + g + "||" + key + "\"><span class=\"cpav-n\"><button type=\"button\" class=\"cpav-o" + (o ? " open" : "") + "\" data-cz-open=\"" + g + "|" + key + "\" aria-expanded=\"" + o + "\">›</button>" + name + "</span><span class=\"cpav-f\">" + (song ? plural(n, unit[0], unit[1]) : trn(l.length, "{l} folder", "{l} folders", { l: l.length.toLocaleString() }) + " · " + trn(n, "{n} file", "{n} files", { n: n.toLocaleString() })) + "</span>" + sz(b1, a1, out) + "</div>" + (o ? l.map((x) => one(x, " cpav-in", song)).join("") : "");
		};
		const al = avSub(g, [...albums.values()]), open = isOpen(g);
		avSub(g, singles);
		const two = full.some((x) => x.it.dest) && full.some((x) => !x.it.dest);
		if (!avF.group) {
			const set = (key) => { const m = a.czAlbum, v = (m && m.get(g + "|" + key)) ?? c[g]; return c.copy && g !== "menu" ? tr("Original") : (os.find(([k]) => k === v) || ["", ""])[1]; };
			for (const [l, song] of [[al, false], [singles, true]]) for (const x of l) {
				const fixed = song || g === "menu";
				flat.push([g + "|" + x[0], `<div class="cpav-sub cpav-flat${fixed ? " mk-alb-row" : ""}" data-gl="${esc(g + "|" + x[0])}"${fixed ? "" : ' data-own="1"'}><span class="cpav-n" title="${esc(x[0])}"><span class="cz-t">${esc(x[0])}</span><span class="cz-of">${label}</span></span>`
					+ (fixed ? `<span class="cpav-set">${esc(set(song ? "\u0001s" : x[0]))}</span>` : "")
					+ `<span class="cpav-f">${song ? [...x[4]][0] : x[1] + " " + [...x[4]].join(", ")}</span>${sz(x[2], x[3], out)}</div>`]);
			}
			return "";
		}
		const sub = !open ? "" : two
			? (al.length ? group("a", g === "video" ? tr("Series") : g === "books" ? tr("Books") : tr("Albums"), al, false) : "") + (singles.length ? group("s", g === "video" ? tr("Films") : tr("Singles"), singles, true) : "")
			: (al.length ? al.map((x) => one(x, "", false)) : singles.map((x) => one(x, "", true))).join("");
		return "<div class=\"cpav-row\" data-gl=\"" + g + "\"><span class=\"cpav-n\"><button type=\"button\" class=\"cpav-o" + (open ? " open" : "") + "\" data-cz-open=\"" + g + "\" aria-expanded=\"" + open + "\" aria-label=\"" + tr("Show the folders of {label}", { label }) + "\">›</button><span>" + label + (hint ? `<small>${esc(hint)}</small>` : "") + "</span></span><select data-cz=\"" + g + "\" aria-label=\"" + label + "\"" + (c.copy && g !== "menu" ? " disabled" : "") + ">" + (c.copy && g !== "menu" ? "<option selected>" + tr("Original") + "</option>" : avOptions(os, c[g])) + "</select><span class=\"cpav-f\">" + (list.length < full.length ? trn(full.length, "{list} of {n} file", "{list} of {n} files", { list: list.length, n: full.length.toLocaleString() }) : trn(full.length, "{n} file", "{n} files", { n: full.length.toLocaleString() })) + "</span>" + sz(b, list.some((x) => x.to && x.to.unknown) ? NaN : af, out) + "</div>" + sub;
	}).join("") || flat.sort((x, y) => avOrder.subs.get(x[0]) - avOrder.subs.get(y[0])).map((x) => x[1]).join("") || ("<p class=\"hint cz-none\">" + tr("No files match.") + "</p>");
	const box = $("cz-av-table");
	if (box.dataset.html !== rows) { box.innerHTML = rows; box.dataset.html = rows; }
	$("cz-av-sw").setAttribute("aria-checked", String(!c.copy));
	const still = c.copy && groups.menu.length && c.menu !== "leave";
	$("cz-av-total").textContent = trn(files, "{files} file", "{files} files", { files: files.toLocaleString() }) + " · " + (after === before ? size(before) : size(before) + " → ~ " + size(after)) + (still ? " · " + tr("unsupported files still converted") : "");
}
$("cz-av-sw").addEventListener("click", () => { state.av.cz.copy = !state.av.cz.copy; render(); });
$("cz-av-table").addEventListener("click", (e) => {
	const o = e.target.closest("[data-cz-open]");
	if (!o) return;
	const s = avFOn() ? avF.shut : state.av.czOpen, k = o.dataset.czOpen;
	if (s.has(k)) s.delete(k); else s.add(k);
	render();
});
$("cz-av-table").addEventListener("change", (e) => {
	const sel = e.target.closest("select[data-cz]");
	if (!sel) return;
	state.av.cz[sel.dataset.cz] = sel.value;
	render();
});

// Loose files, each its own from the moment they are read: a file is deselected by its own name (avTrackKey), so read
// again on Review as one "Singles", those deselected were copied
const avLoose = (items) => items.flatMap((it) => !it.dest && it.tracks.length > 1 ? it.tracks.map((t) => ({ ...it, name: t.rel.split("/").pop(), tracks: [t] })) : [it]);
// Look through a part's folders again (scan_audio): the last look asked wins
async function avScan(k) {
	const a = state.av, seq = (avScan.seq ||= {});
	const my = seq[k] = (seq[k] || 0) + 1;
	const card = gamesCard();
	a.looking[k] = true;
	renderSoon();
	try {
		const items = a.paths[k].length ? await invoke("scan_audio", { kind: k, paths: a.paths[k], card: card ? card.id : null }) : [];
		if (seq[k] === my) a.items[k] = avLoose(items);
	} catch (e) {
		if (seq[k] === my) a.error = String(e);
	}
	if (seq[k] !== my) return;
	a.looking[k] = false;
	renderSoon();
}
// A pick closes the pane it came from; Cancel leaves it open
function avAdd(k, paths) {
	if (!paths || !paths.length) return;
	opening?.stop();
	popClose();
	const a = state.av;
	a.error = "";
	filesAdded();
	for (const p of paths) {
		if (!a.paths[k].includes(p)) a.paths[k].push(p);
		// (added again: what was taken off its list comes back)
		for (const key of [...a.gone]) if (key.startsWith(k + "\n" + p + "\n")) a.gone.delete(key);
	}
	avScan(k);
}
async function avPick(k, folders) {
	try { avAdd(k, await invoke("pick_av", { kind: k, folders })); } catch (e) { state.av.error = String(e); render(); }
}
// An added folder or file taken off, and everything found in it
function avRemoveSource(k, source) {
	const a = state.av;
	a.paths[k] = a.paths[k].filter((p) => p !== source);
	a.items[k] = a.items[k].filter((it) => it.source !== source);
	render();
}
// One item off the list; its folder too once nothing of it is left
function avRemoveItem(k, key) {
	const a = state.av;
	a.gone.add(key);
	const it = a.items[k].find((x) => avItemKey(k, x) === key);
	if (it && !avItems(k).some((x) => x.source === it.source)) avRemoveSource(k, it.source);
	else render();
}
// The card's files are looked for again with another card
function avCardChanged() {
	const a = state.av, card = gamesCard(), id = card ? card.id : null;
	if (a.for === id) return;
	a.for = id;
	a.card = null;
	a.cardFor = null;
	a.cdel.clear();
	for (const k of AV_KINDS) if (a.paths[k].length) avScan(k);
}
// The card's music, menu music, audiobooks and videos, for the Card view
async function avCardLoad(force) {
	const a = state.av, card = gamesCard();
	if (!card || !card.volume || (!force && (a.cardFor === card.id || a.cardLooking))) return;
	a.cardLooking = true;
	a.cardFor = card.id;
	try { a.card = await invoke("card_audio", { card: card.id }); a.cardError = ""; } catch (e) { a.card = []; a.cardError = String(e); }
	a.cardLooking = false;
	render();
}

// What a tile or the pane says of a folder added: its files to copy
function avSaid(k, source) {
	let n = 0, b = 0, there = 0, all = 0;
	for (const it of avItems(k)) if (it.source === source) for (const t of it.tracks) {
		all++;
		if (t.there) there++;
		if (avOn(k, it, t)) { n++; b += t.bytes; }
	}
	if (!all) return tr("Nothing found");
	if (!n && there === all) return tr("On the card already");
	return avUnit(k, n) + " · " + size(b) + avMade(k, (it) => it.source === source);
}
// how many of a kind are made into MP3 for the menu to play
function avMade(k, of = () => true) {
	let n = 0;
	for (const it of avItems(k)) if (of(it)) for (const t of it.tracks) if (avOn(k, it, t) && avConverts(t)) n++;
	return n ? " · " + trn(n, "{n} converted to MP3", "{n} converted to MP3", { n: n.toLocaleString() }) : "";
}
function avLeft(k) {
	const w = avWont(k);
	if (!w.length) return "";
	const why = [...new Set(w.map((x) => x[1]))];
	return why.length === 1 ? trn(w.length, "{w} file left out: {why}", "{w} files left out: {why}", { w: w.length.toLocaleString(), why: why[0].replace(/\.$/, "") }) : trn(w.length, "{w} file left out", "{w} files left out", { w: w.length.toLocaleString() });
}

// ---- Advanced: the Audio and Video tab and its pane

function renderAvTab() {
	const all = avPicks(), b = avBytes(all);
	$("av-sum").textContent = avLooking() ? tr("Looking…") : all.length ? size(b) : "";
	const pane = $("av-parts");
	const parts = AV_KINDS.map((k) => {
		const items = avItems(k), n = items.length;
		let sz = 0;
		for (const it of items) for (const t of it.tracks) if (avOn(k, it, t)) sz += t.bytes;
		const unit = k === "books" ? "book" : "folder";
		return [k, state.av.looking[k] ? tr("Looking…") : n ? trn(n, "{n} " + unit, "{n} " + unit + "s", { n }) + " · " + size(sz) : "", avLeft(k)];
	});
	const key = JSON.stringify(parts);
	if (pane.dataset.key === key) return;
	pane.dataset.key = key;
	pane.replaceChildren(...parts.map(([k, said, left]) => h("section", { class: "av-part" },
		h("div", { class: "av-top" }, h("b", { text: AV_NAME[k] }),
			h("button", { class: "link add-b", type: "button", "data-addmenu": k }, addIcon(), tr("Add")),
			said ? h("button", { class: "link av-show", type: "button", "data-av-show": k, title: tr("Show them in the list"), text: said })
				: h("span", { class: "av-none", text: tr("Nothing added yet") })),
		h("p", { class: "av-plays", text: AV_PLAYS[k] }),
		left && h("p", { class: "av-warn", text: tr("⚠ {left}. Those are not copied.", { left }) }))));
}
function addIcon() {
	const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
	svg.setAttribute("class", "add-i");
	svg.setAttribute("viewBox", "0 0 16 16");
	svg.setAttribute("aria-hidden", "true");
	svg.innerHTML = '<circle cx="8" cy="8" r="6.6" fill="none" stroke="currentColor" stroke-width="1.5"></circle><path d="M8 4.9v6.2M4.9 8h6.2" stroke="currentColor" stroke-width="1.5" stroke-linecap="round"></path>';
	return svg;
}
$("av-parts").addEventListener("click", (e) => {
	const sh = e.target.closest("[data-av-show]");
	if (!sh) return;
	popClose();
	const a = state.av;
	a.shut.delete(sh.dataset.avShow);
	a.kind = "audio";
	state.games.view = "add";
	render();
	const g = $("av-body").querySelector(`[data-av-part="${sh.dataset.avShow}"]`);
	if (g) g.scrollIntoView({ block: "start" });
});

// ---- the Audio and Video list (Games | Audio and Video)

// Which the web view plays, by asking it (canPlayType), for ▶
const AV_MIME = { MP3: "audio/mpeg", M4A: "audio/mp4", M4B: "audio/mp4", MP4: "audio/mp4", AAC: "audio/aac", FLAC: "audio/flac",
	OGG: 'audio/ogg; codecs="vorbis"', OGA: 'audio/ogg; codecs="vorbis"', OPUS: 'audio/ogg; codecs="opus"', WAV: "audio/wav" };
const avPlays = (ext) => !!AV_MIME[ext] && new Audio().canPlayType(AV_MIME[ext]) !== "";

function renderAvList() {
	const a = state.av, g = state.games, card = gamesCard();
	const audio = a.kind === "audio" && !$("gt-tools").hidden;
	document.querySelector('.step[data-step="games"]').classList.toggle("av-on", audio);
	for (const b of $("list-kind").querySelectorAll("button")) b.setAttribute("aria-pressed", String(b.dataset.kind === a.kind));
	$("gt-search").placeholder = a.kind === "audio" ? tr("Find a song, book or video") : tr("Find a game");
	$("gt-search").setAttribute("aria-label", $("gt-search").placeholder);
	$("gt-hide-label").textContent = a.kind === "audio" ? " " + tr("Hide files already on the card") : " " + tr("Hide games already on the card");
	const box = $("av-table");
	box.hidden = !audio;
	// (a preview stops once the list goes, or the page)
	if (!audio || state.screen !== "main" || state.step !== "games") { avStop(); if (!audio) return; }
	const onCard = g.view === "card";
	// nothing added yet, on this computer's list: the empty box saying what goes here, with its buttons, as Games has
	// (the user, 2026-12-21)
	const none = audio && !onCard && !g.search.trim() && !AV_KINDS.some((k) => a.paths[k].length || a.items[k].length);
	document.querySelector('.step[data-step="games"]').classList.toggle("av-empty", none);
	if (onCard) avCardLoad(false);
	box.classList.toggle("gt-oncard-av", onCard);
	const q = g.search.trim().toLowerCase();
	const rows = [];
	let files = 0, sel = 0, can = 0;
	if (onCard) {
		for (const k of AV_KINDS) {
			const items = avCardList().filter((x) => x.kind === k && (!q || x.name.toLowerCase().includes(q)));
			if (!items.length) continue;
			const shut = a.shut.has(k);
			const c = items.filter((x) => a.cdel.has(k + "\n" + x.name)).length;
			rows.push({ part: k, shut, n: items.length, on: c, said: plural(items.length, items.length === 1 && !items[0].dir ? "file" : "folder", items.length === 1 && !items[0].dir ? "files" : "folders") });
			if (!shut) for (const x of items) rows.push({ cardItem: x, k });
		}
	} else {
		for (const k of AV_KINDS) {
			const items = avItems(k).filter((it) => !(g.hideThere && it.tracks.every((t) => t.there))
				&& (!q || it.name.toLowerCase().includes(q) || it.tracks.some((t) => t.rel.toLowerCase().includes(q))));
			if (!items.length) continue;
			const shut = a.shut.has(k);
			let pn = 0, ps = 0, pb = 0, pt = 0, pc = 0;
			const sub = [];
			for (const it of items) {
				const trs = it.tracks.filter((t) => !(g.hideThere && t.there));
				const n = trs.length, on = trs.filter((t) => avOn(k, it, t));
				pn += n; ps += on.length; pt += trs.filter((t) => t.there).length; pc += trs.filter((t) => !t.there && (!t.wont || avConverts(t))).length; pb += on.reduce((m, t) => m + t.bytes, 0);
				// (a song that is converted is selected too: one more than those that play as they are)
				can += trs.filter((t) => avOn(k, it, t) || !t.wont && !t.there).length;
				const key = avItemKey(k, it);
				const nameHit = !q || it.name.toLowerCase().includes(q);
				const open = a.open.has(key) || !nameHit;
				sub.push({ item: it, k, key, tr: trs, n, s: on.length, b: on.reduce((m, t) => m + t.bytes, 0), open });
				if (open) for (const t of trs) if (nameHit || t.rel.toLowerCase().includes(q)) sub.push({ track: t, item: it, k });
			}
			files += pn; sel += ps;
			rows.push({ part: k, shut, n: pn, on: ps, there: pt, can: pc, bytes: pb, said: (ps === pn ? pn.toLocaleString() : tr("{ps} of {pn}", { ps: ps.toLocaleString(), pn: pn.toLocaleString() })) + " · " + size(pb) });
			if (!shut) rows.push(...sub);
		}
	}
	const playing = a.play && a.play.id;
	// (and what each becomes, for its Compressed: turned on or off, a row kept what it said before)
	const becomes = (k, it, trs) => trs.filter((t) => avOn(k, it, t)).map((t) => { const to = avBecomes(k, t); return to && [to.fmt, to.kbps, to.box, to.unknown, to.bytes]; });
	const key = JSON.stringify([onCard, !!window.zMigTo, rows.map((r) => r.part ? [r.part, r.shut, r.on, r.n, r.said, r.there] : r.cardItem ? [r.k, r.cardItem.name, a.cdel.has(r.k + "\n" + r.cardItem.name)]
		: r.track ? [avTrackKey(r.k, r.item, r.track), avOn(r.k, r.item, r.track), becomes(r.k, r.item, [r.track])] : [r.key, r.s, r.n, r.open, becomes(r.k, r.item, r.tr)]), playing, a.cardLooking, a.cardError]);
	const body = $("av-body");
	if (body.dataset.key !== key) {
		body.dataset.key = key;
		const kids = rows.map((r) => r.part ? avPartRow(r, onCard) : r.cardItem ? avCardRow(r) : r.track ? avTrackRow(r) : avItemRow(r));
		if (!kids.length) kids.push(cell("gt-empty", onCard ? (a.cardLooking ? tr("Looking at the card…") : a.cardError ? sentence(a.cardError) : q ? tr("Nothing matches.") : tr("No audio or video on the card."))
			: q ? tr("Nothing matches.") : tr("Nothing added yet. Add folders in the Audio and Video tab.")));
		body.replaceChildren(...kids);
		for (const c of body.querySelectorAll("[data-mixed]")) c.indeterminate = true;
	}
	avPlayDraw();
	// Select all, and the count
	const all = $("av-all");
	if (onCard) {
		const n = avCardList().length;
		all.checked = n > 0 && a.cdel.size === n;
		all.indeterminate = a.cdel.size > 0 && a.cdel.size < n;
		all.disabled = !n;
		$("gt-count").textContent = trn(n, "{n} folder on the card", "{n} folders on the card", { n: n.toLocaleString() }) + " · " + trn(a.cdel.size, "{cdel} selected", "{cdel} selected", { cdel: a.cdel.size.toLocaleString() });
	} else {
		all.checked = can > 0 && sel === can;
		all.indeterminate = sel > 0 && sel < can;
		all.disabled = !can;
		$("gt-count").textContent = trn(files, "{files} file", "{files} files", { files: files.toLocaleString() }) + " · " + trn(sel, "{sel} selected", "{sel} selected", { sel: sel.toLocaleString() });
	}
	$("av-h-made").hidden = onCard;
}
function avPartRow(r, onCard) {
	const box = h("input", { type: "checkbox", "data-av-ptick": r.part, "aria-label": (onCard ? tr("Select all of {AV_NAME}", { AV_NAME: AV_NAME[r.part] }) : tr("Add all of {AV_NAME}", { AV_NAME: AV_NAME[r.part] })) });
	const to = !onCard && window.zMigTo, of = to ? r.can : r.n;
	box.checked = of > 0 && r.on === of;
	if (r.on && r.on < of) box.dataset.mixed = "";
	if (to && !of) box.disabled = true;
	const row = h("div", { class: "gt-row gt-group" + (r.shut ? "" : " open"), "data-av-part": r.part, role: "row" },
		h("label", { class: "gt-tick" }, box),
		h("span", { class: "gt-name" }, cell("gt-chev", "›"), cell("gt-title", AV_NAME[r.part]), cell("gt-count", to ? "" : r.said)),
		to ? cell("gt-card", to.say(r.on, r.can, r.there)) : null, to ? cell("gt-num gt-size", r.on ? size(r.bytes) : "") : null);
	if (to && !of && r.there) row.classList.add("mig-have");
	row.style.setProperty("--sys", AV_COLOR[r.part]);
	return row;
}
function avItemRow(r) {
	const { item: it, k, key, tr: trs, n, s, b, open } = r;
	const box = h("input", { type: "checkbox", "data-av-itick": key, "aria-label": tr("Add {name}", { name: it.name }) });
	const can = (t) => (!t.wont || avConverts(t)) && !t.there;
	box.checked = s > 0 && s === trs.filter(can).length;
	if (s && !box.checked) box.dataset.mixed = "";
	box.disabled = !trs.some(can);
	const there = trs.length && trs.every((t) => t.there), some = trs.some((t) => t.there);
	const name = h("span", { class: "gt-name", title: it.source },
		n ? h("span", { class: "gt-discs" + (open ? " open" : ""), text: "›" }) : null,
		cell("gt-title", it.name),
		h("button", { type: "button", class: "av-rm", "data-av-rm": key, "aria-label": tr("Remove {name}", { name: it.name }), title: tr("Take off the list"), text: "×" }),
		cell("gt-count", s === n ? avUnit(k, n) : trn(n, "{s} of {n} " + AV_UNIT[k][0], "{s} of {n} " + AV_UNIT[k][1], { s: s.toLocaleString(), n: n.toLocaleString() })));
	const row = h("div", { class: "gt-row gt-game av-item", "data-av-item": key, role: "row" },
		h("label", { class: "gt-tick" }, box), name,
		h("span", { class: "gt-type" }, cell("gt-ext", trs[0] ? trs[0].ext : "")),
		cell("gt-num gt-size", size(b || trs.reduce((m, t) => m + t.bytes, 0))),
		avMadeCell(trs.filter((t) => avOn(k, it, t)).map((t) => [t, avBecomes(k, t)])),
		cell("gt-card", window.zMigTo ? window.zMigTo.say(s, trs.filter(can).length, trs.filter((t) => t.there).length, true) : there ? tr("Same") : some ? tr("Some") : tr("Not yet")));
	if (window.zMigTo && there) { row.classList.add("mig-have"); row.querySelector(".gt-size").textContent = ""; row.querySelector(".gt-count").textContent = avUnit(k, n); }
	row.style.setProperty("--sys", AV_COLOR[k]);
	return row;
}
// The Compressed column: about what the files come to, made smaller as
// Compression Settings says, and the share saved; "—" for none changed.
// One file's hover says what it's made into
function avMadeCell(pairs) {
	const made = cell("gt-made gt-num");
	const ch = pairs.filter(([, to]) => to);
	if (!ch.length) { made.textContent = "—"; return made; }
	if (ch.some(([, to]) => to.unknown)) {
		made.append(cell("gt-madesize", tr("Unknown")));
		made.title = tr("As MP4: its size shows once it's copied");
		return made;
	}
	// (all of them as copied, those left as they are too)
	const b = pairs.reduce((n, [t]) => n + t.bytes, 0), a = pairs.reduce((n, [t, to]) => n + (to ? to.bytes : t.bytes), 0);
	made.append(cell("gt-madesize", size(a)), cell("gt-pct", "· " + Math.max(0, Math.round((1 - a / b) * 100)) + "%"));
	const to = ch[0][1];
	made.title = (ch.length === 1 ? (to.box ? tr("As MP4, {box}: ~ {size}, {size2} smaller (estimate)", { box: to.box.join("x"), size: size(a), size2: size(b - a) }) : tr("As {fmt} · {kbps} kbps: ~ {size}, {size2} smaller (estimate)", { fmt: to.fmt.toUpperCase(), kbps: to.kbps, size: size(a), size2: size(b - a) })) : trn(ch.length, "{ch} file: ~ {size}, {size2} smaller (estimate)", "{ch} files: ~ {size}, {size2} smaller (estimate)", { ch: ch.length.toLocaleString(), size: size(a), size2: size(b - a) }));
	return made;
}
function avTrackRow(r) {
	const { track: t, item: it, k } = r;
	const id = avTrackKey(k, it, t), on = avOn(k, it, t);
	const box = h("input", { type: "checkbox", "data-av-tick": id, "aria-label": tr("Add {rel}", { rel: t.rel }) });
	box.checked = on;
	box.disabled = (!!t.wont && !avConverts(t)) || t.there;
	const pl = state.av.play && state.av.play.id === id;
	const to = avBecomes(k, t);
	const name = h("span", { class: "gt-name", title: t.path },
		k !== "videos" && avPlays(t.ext) ? h("button", { type: "button", class: "av-play" + (pl ? " on" : ""), "data-av-play": id, "data-path": t.path, "data-ext": t.ext,
			"aria-label": (pl ? tr("Stop {rel}", { rel: t.rel }) : tr("Play {rel}", { rel: t.rel })), title: pl ? tr("Stop") : tr("Play a preview"), text: pl ? "■" : "▶" }) : h("span", { class: "av-play-gap" }),
		cell("gt-title", t.rel),
		t.wont && to ? h("span", { class: "av-conv", title: t.wont, text: tr("Converted to {fmt}", { fmt: to.fmt.toUpperCase() }) })
			: t.wont ? h("span", { class: "av-bad", title: t.wont, text: tr("Cannot play here") }) : null,
		pl ? cell("av-time", "") : null);
	const row = h("div", { class: "gt-row gt-game av-track" + (on ? "" : " av-no") + (pl ? " playing" : ""), "data-av-track": id, role: "row" },
		h("label", { class: "gt-tick" }, box), name,
		h("span", { class: "gt-type" }, cell("gt-ext", t.ext)),
		cell("gt-num gt-size", size(t.bytes)),
		avMadeCell(on ? [[t, to]] : []),
		cell("gt-card", window.zMigTo ? window.zMigTo.say(on ? 1 : 0, t.there ? 0 : 1, t.there ? 1 : 0, true) : t.there ? tr("Same") : tr("Not yet")));
	if (window.zMigTo && t.there) { row.classList.add("mig-have"); row.querySelector(".gt-size").textContent = ""; }
	row.style.setProperty("--sys", AV_COLOR[k]);
	return row;
}
function avCardRow(r) {
	const { cardItem: x, k } = r, key = k + "\n" + x.name;
	const box = h("input", { type: "checkbox", "data-av-ctick": key, "aria-label": tr("Select {name}", { name: x.name }) });
	box.checked = state.av.cdel.has(key);
	const row = h("div", { class: "gt-row gt-game av-item", role: "row" },
		h("label", { class: "gt-tick" }, box),
		h("span", { class: "gt-name" }, cell("gt-title", x.name), cell("gt-count", avUnit(k, x.files))),
		h("span", { class: "gt-type" }),
		cell("gt-num gt-size", size(x.bytes)));
	row.style.setProperty("--sys", AV_COLOR[k]);
	return row;
}
$("list-kind").addEventListener("click", (e) => {
	const b = e.target.closest("[data-kind]");
	if (!b || b.dataset.kind === state.av.kind) return;
	state.av.kind = b.dataset.kind;
	render();
});
$("av-all").addEventListener("change", (e) => {
	const a = state.av, on = e.target.checked;
	if (state.games.view === "card") {
		a.cdel.clear();
		if (on) for (const x of avCardList()) a.cdel.add(x.kind + "\n" + x.name);
	} else {
		a.off.clear();
		if (!on) for (const k of AV_KINDS) for (const it of avItems(k)) for (const t of it.tracks) a.off.add(avTrackKey(k, it, t));
	}
	render();
});
$("av-body").addEventListener("click", (e) => {
	const a = state.av, t = e.target;
	const rm = t.closest("[data-av-rm]");
	if (rm) { e.stopPropagation(); return avRemoveItem(rm.dataset.avRm.split("\n")[0], rm.dataset.avRm); }
	const pl = t.closest("[data-av-play]");
	if (pl) return avToggle(pl.dataset.avPlay, pl.dataset.path, pl.dataset.ext);
	const set = (key, on) => { if (on) a.off.delete(key); else a.off.add(key); };
	if (t.matches("[data-av-tick]")) { set(t.dataset.avTick, t.checked); return render(); }
	if (t.matches("[data-av-itick]")) {
		const k = t.dataset.avItick.split("\n")[0], it = avItems(k).find((x) => avItemKey(k, x) === t.dataset.avItick);
		if (it) for (const trs of it.tracks) set(avTrackKey(k, it, trs), t.checked);
		return render();
	}
	if (t.matches("[data-av-ctick]")) { if (t.checked) a.cdel.add(t.dataset.avCtick); else a.cdel.delete(t.dataset.avCtick); return render(); }
	if (t.matches("[data-av-ptick]")) {
		const k = t.dataset.avPtick;
		if (state.games.view === "card") { for (const x of avCardList().filter((x) => x.kind === k)) if (t.checked) a.cdel.add(k + "\n" + x.name); else a.cdel.delete(k + "\n" + x.name); }
		else for (const it of avItems(k)) for (const trs of it.tracks) set(avTrackKey(k, it, trs), t.checked);
		return render();
	}
	if (t.closest(".gt-tick")) return;
	const f = t.closest("[data-av-item]");
	if (f && state.games.view !== "card") { const key = f.dataset.avItem; if (a.open.has(key)) a.open.delete(key); else a.open.add(key); return render(); }
	const p = t.closest("[data-av-part]");
	if (p) { const k = p.dataset.avPart; if (a.shut.has(k)) a.shut.delete(k); else a.shut.add(k); render(); }
});

// ▶: one song at a time, read whole (audio_bytes) and played here; its
// time and its progress across its row; ■ or another ▶ stops it
function avStop() {
	const p = state.av.play;
	if (!p) return;
	state.av.play = null;
	p.audio.pause();
	URL.revokeObjectURL(p.url);
	render();
}
async function avToggle(id, path, ext) {
	const was = state.av.play && state.av.play.id;
	avStop();
	if (was === id) return;
	const ask = (avToggle.ask = (avToggle.ask || 0) + 1);
	let bytes;
	try { bytes = await invoke("audio_bytes", { path }); } catch (e) { state.av.error = String(e); return render(); }
	if (ask !== avToggle.ask) return;
	const url = URL.createObjectURL(new Blob([bytes], { type: AV_MIME[ext].split(";")[0] }));
	const audio = new Audio(url);
	state.av.play = { id, audio, url };
	audio.addEventListener("timeupdate", avPlayDraw);
	audio.addEventListener("ended", () => { if (state.av.play && state.av.play.audio === audio) avStop(); });
	audio.addEventListener("error", () => { if (state.av.play && state.av.play.audio === audio) { avStop(); state.av.error = tr("That file could not be played here."); render(); } });
	audio.play().catch(() => {});
	render();
}
function avPlayDraw() {
	const p = state.av.play;
	if (!p) return;
	const row = [...$("av-body").querySelectorAll("[data-av-track]")].find((r) => r.dataset.avTrack === p.id);
	if (!row) return;
	const len = p.audio.duration || 0, t = p.audio.currentTime || 0;
	row.style.setProperty("--av-p", (len ? t / len * 100 : 0) + "%");
	const tm = row.querySelector(".av-time");
	if (tm) tm.textContent = (len ? clock(t) + " / " + clock(len) : clock(t));
}

// Delete… on the card's audio and video: the games' button and question
function renderAvDelete() {
	const a = state.av, b = $("ct-del"), card = gamesCard();
	const n = a.cdel.size;
	b.disabled = !n || !card || card.locked;
	b.textContent = tr("Delete") + (n ? " · " + n.toLocaleString() : "");
	b.title = card && card.locked ? tr("The card is locked.") : n ? tr("Delete the selected folders from the card.") : tr("Select the folders to delete.");
}
// The card's audio and video folders, those waiting to be deleted (avDelAsk) left out
function avGone(x) {
	return cardStage.some((c) => c.call[0] === "card_audio_delete" && c.call[1].names.some(([k, n]) => k === x.kind && n === x.name));
}
function avCardList() {
	return (state.av.card || []).filter((x) => !avGone(x));
}
function avDelAsk() {
	const a = state.av, card = gamesCard();
	const list = avCardList().filter((x) => a.cdel.has(x.kind + "\n" + x.name));
	if (!card || !list.length) return;
	const n = list.length;
	const frees = list.reduce((t, x) => t + x.bytes, 0);
	const six = list.slice(0, 6).map((x) => x.name).join(", "), names = n > 6 ? tr("{names}, and {n} more", { names: six, n: n - 6 }) : six;
	const said = h("span", { class: "s-said", role: "status" });
	const cancel = h("button", { type: "button", "data-cancel": "", text: tr("Cancel"), onclick: () => delClose() });
	const go = h("button", { type: "button", class: "go warn", text: tr("Delete") });
	// deleted at Save to Card, as every change to the card: gone from the list until then (avGone), Undo takes it back
	go.onclick = () => {
		const names = list.map((x) => [x.kind, x.name]);
		stageCard(trn(n, "Delete “{name}”", "Delete {n} audio and video folders", { name: list[0].name, n: n.toLocaleString() }),
			["card_audio_delete", { card: card.id, names }], "av\n" + names.map((x) => x.join("\t")).join("\n"), frees);
		a.cdel.clear();
		delClose();
		if (window.cardToast) window.cardToast(trn(n, "“{name}” deleted at {SAVE}", "{n} folders deleted at {SAVE}", { name: list[0].name, SAVE, n: n.toLocaleString() }));
	};
	$("del-box").replaceChildren(
		h("h2", { id: "del-title", text: trn(n, "Delete this folder from the card?", "Delete {n} folders from the card?", { n: n.toLocaleString() }) }),
		h("p", { class: "del-names", text: names }),
		h("p", { class: "s-note", text: tr("Frees about {size}. Deleted at {SAVE}.", { size: size(frees), SAVE }) }),
		h("div", { class: "p-foot" }, said, cancel, go));
	$("del-veil").hidden = false;
	go.focus();
}

// ---- the games table -------------------------------------------------------

// What a game is, by its file: a HuCard or a CD on the TurboGrafx-16's
// shelf, a disc, a UMD, a Beehive pack, an archive, else a cartridge; with
// its extension
const DISC_FILES = ["cue", "chd", "iso", "ccd", "toc", "gdi", "cdi", "m3u", "pbp", "cso", "img", "mds", "mdf", "bin"];
// A disc game's medium, by its shelf: the media the systems' games came on
// (Dreamcast and NAOMI on GD-ROMs, PSP on UMDs, the rest on CDs)
const MEDIUM = { DC: "GD-ROM", NAOMI: "GD-ROM", PSP: "UMD" };
function typeOf(x) {
	const ext = (x.path.match(/\.([^./\\]+)$/) || ["", ""])[1].toLowerCase();
	let kind;
	if (ext === "hive") kind = tr("Beehive pack");
	else if (DISC_FILES.includes(ext) && (ext !== "bin" || (x.discs > 0 && x.files > 1))) kind = MEDIUM[x.tag] || "CD";
	else if (x.tag === "PCE" && (ext === "pce" || ext === "sgx")) kind = tr("HuCard");
	else if (ext === "zip" || ext === "7z") kind = tr("Archive");
	else kind = ["PICO8", "TIC80", "LOWRES", "J2ME", "OPENBOR"].includes(x.tag) ? tr("Cart") : tr("Cartridge");
	// An MSU game: its ROM with what goes with it, as the look grouped them
	const stem = x.path.split(/[\\/]/).pop().replace(/\.[^.]*$/, "");
	if (x.msu && x.msu.kind === "MSU-1")
		return { kind: "MSU-1 · " + trn(x.msu.tracks, "{n} track", "{n} tracks", { n: x.msu.tracks.toLocaleString() }), ext: ext ? "." + ext : "",
			title: trn(x.msu.tracks, "An MSU-1 game: {stem}.{ext} with {stem}.msu and {tracks} .pcm track, {size} in all", "An MSU-1 game: {stem}.{ext} with {stem}.msu and {tracks} .pcm tracks, {size} in all", { stem, ext, tracks: x.msu.tracks.toLocaleString(), size: size(x.bytes) }) };
	if (x.msu && x.msu.kind === "MSU-MD")
		return { kind: "MSU-MD · with CD", ext: ext ? "." + ext : "",
			title: (x.msu.disc ? tr("An MSU-MD game: {stem}.{ext} with its disc, {disc}, {size} in all", { stem, ext, disc: x.msu.disc, size: size(x.bytes) }) : tr("An MSU-MD game: {stem}.{ext} with its disc, {size} in all", { stem, ext, size: size(x.bytes) })) };
	// A Famicom Disk System game, a .fds or a zip with one in it, as the
	// look said by the BIOS it needs: "FDS" (the full name doesn't fit)
	if (x.tag === "NES" && x.needs && x.needs.NES === "NES-fds")
		return { kind: "FDS", ext: ext ? "." + ext : "",
			title: (ext === "fds" ? tr("A Famicom Disk System game: it needs the Disk System BIOS (disksys.rom)") : tr("A Famicom Disk System game in a .{ext}: it needs the Disk System BIOS (disksys.rom)", { ext })) };
	return { kind: x.discs > 1 ? kind + " · " + tr("{discs} discs", { discs: x.discs }) : kind, ext: ext ? "." + ext : "" };
}

// What compressing makes of it: what it is made into, at its quality (its
// own, else the Compress page's switch and slider, Handheld at first), as
// the space bar and the Compress page count it; its size then and the share
// saved ({make, bytes, saves, pct}). Null when it isn't compressed
function savingOf(x) {
	if (!convertible(x)) return null;
	const make = makeOf(x);
	if (make !== "hive" && make !== "chd") return null;
	const preset = presetOf(x);
	// (an old card's disc not read yet: its size made isn't known, counted at its full size)
	if (x.info && x.info.unknown && !measuredOf(x)) return { make, preset, bytes: x.bytes, saves: 0, pct: 0, unknown: true };
	const bytes = estimateOf(x, make, preset);
	const saves = Math.max(0, x.bytes - bytes);
	return { make, preset, bytes, saves, pct: x.bytes ? Math.round(saves / x.bytes * 100) : 0 };
}

// A game's box art and videos that are copied with it, in bytes: as they are, and as they're copied (one on the card as
// it is: neither is copied, as in mediaOf). Not in the lists' Size and Compressed, which are the game alone (the user,
// 2026-12-25): the info pane's Will take has all of it
const artWhole = (x) => { const w = state.games.media, m = x.card !== "same" && x.media; return m ? (w.covers ? m.covers || 0 : 0) + (w.videos ? m.videos || 0 : 0) : 0; };
const wholeOf = (x) => x.bytes;

const SYS_ORDER = new Map(SYSTEMS.map((s, i) => [s.tag, i]));
const SYS_COLOR = new Map(SYSTEMS.map((s) => [s.tag, s.color]));
const CARD_ORDER = { new: 0, different: 1, same: 2 };

// The same game twice: one name on one shelf (a .cue and a .chd of it, or
// the same file in two folders), by id: how many there are
function duplicates() {
	const g = state.games;
	if (memo && memo.dups) return memo.dups;
	// Only games selected to copy: a copy left out (the Problem fixer's Keep the
	// selected copy) is no duplicate any more. (ScummVM games are their folders,
	// copied whole: never checked for problems)
	const games = addable().filter((x) => x.tag !== "SCUMMVM" && g.on.has(x.id));
	const count = new Map();
	for (const x of games) count.set(x.tag + "\n" + x.name.toLowerCase(), (count.get(x.tag + "\n" + x.name.toLowerCase()) || 0) + 1);
	const map = new Map();
	for (const x of games) {
		const n = count.get(x.tag + "\n" + x.name.toLowerCase());
		if (n > 1) map.set(x.id, n);
	}
	if (memo) memo.dups = map;
	return map;
}

// The games shown: those that can be added, found by the search, and not
// those on the card already when they are hidden
function shownGames() {
	const g = state.games;
	const q = g.search.trim().toLowerCase();
	return addable().filter((x) => (!q || x.name.toLowerCase().includes(q)) && !(g.hideThere && x.card === "same"));
}

const ART_ORDER = { missing: 0, none: 0, download: 1, replace: 1, got: 2, regot: 2, has: 3 };
function compareBy(key) {
	const name = (a, b) => a.name.localeCompare(b.name, undefined, { numeric: true, sensitivity: "base" });
	switch (key) {
	case "system": return (a, b) => (SYS_ORDER.get(a.tag) ?? 999) - (SYS_ORDER.get(b.tag) ?? 999) || name(a, b);
	case "type": return (a, b) => typeOf(a).kind.localeCompare(typeOf(b).kind) || typeOf(a).ext.localeCompare(typeOf(b).ext) || name(a, b);
	// (as it is now; a migration's one column, Games, is as it is copied)
	case "size": { const of = window.zMigPick ? sentBytes : wholeOf; return (a, b) => of(a) - of(b) || name(a, b); }
	// (a migration's Files page: a game's box art and videos, and all of it: migration.js)
	case "zart": case "zall": { const of = window.zSizeOf(key); return (a, b) => of(a) - of(b) || name(a, b); }
	case "made": return (a, b) => sentBytes(a) - sentBytes(b) || name(a, b);
	case "card": return (a, b) => CARD_ORDER[a.card] - CARD_ORDER[b.card] || name(a, b);
	case "art": return (a, b) => ART_ORDER[artState(a, false)] - ART_ORDER[artState(b, false)] || name(a, b);
	case "video": return (a, b) => !!(a.media && a.media.videos) - !!(b.media && b.media.videos) || name(a, b);
	default: return name;
	}
}

// A list's order. Grouped by system (Group by system on): the systems in
// their order, or by their games' total size when sorted by Size, and
// inside each by the heading chosen (`by`, of compareBy or cardCompare),
// either way; System itself, or none, by name. Not grouped: one list, by
// the heading chosen, System included
// Sorted by status (its ⚠ heading): the games with the most pressing status
// first, inside each system or in the one list (rankOf: addfiles.js)
function inSystems(list, compare, sort, grouped = state.games.group) {
	const g = state.games, card = compare === cardCompare;
	const rank = g.stSort && g.rankOf ? (a, b) => g.rankOf(a, card) - g.rankOf(b, card) : () => 0;
	if (!grouped) { const by = compare(sort.key); return list.sort((a, b) => rank(a, b) || sort.dir * by(a, b)); }
	const by = sort.key === "system" ? "name" : sort.key, dir = sort.key === "system" ? 1 : sort.dir;
	const by2 = compare(by), inner = (a, b) => rank(a, b) * dir || by2(a, b);
	let sys = (a, b) => (SYS_ORDER.get(a.tag) ?? 999) - (SYS_ORDER.get(b.tag) ?? 999);
	if (["size", "made", "zart", "zall"].includes(by)) {
		// (by Size, as the games are now; by Compressed, and in a migration, as they are copied)
		const total = new Map(), of = by === "made" ? sentBytes : by === "size" ? window.zMigPick ? sentBytes : wholeOf : window.zSizeOf(by);
		for (const x of list) total.set(x.tag, (total.get(x.tag) || 0) + (card ? x.bytes : of(x)));
		const order = sys;
		sys = (a, b) => dir * (total.get(a.tag) - total.get(b.tag)) || order(a, b);
	}
	return list.sort((a, b) => sys(a, b) || dir * inner(a, b));
}
// The headings' state: the one the games are sorted by inside their systems
// (Name for System), and what a click on one does
function sortHeads(heads, attr, sort) {
	const key = sort.key === "system" && state.games.group ? "name" : sort.key;
	for (const b of heads) {
		const k = b.dataset[attr], on = k === key;
		if (!b.dataset.tip && !b.title) b.title = k === "system" ? tr("Sort by system")
			: tr("Sort by {textContent}", { textContent: trLow(b.textContent) });
		b.setAttribute("aria-sort", on ? (sort.dir > 0 ? "ascending" : "descending") : "none");
		b.classList.toggle("on", on);
	}
}
function sortClick(sort, key, firstDown) {
	const grouped = state.games.group;
	const was = sort.key === "system" && grouped ? "name" : sort.key;
	if (key === "system" && grouped) { sort.key = "name"; sort.dir = 1; }
	else if (was === key) sort.dir = -sort.dir;
	else { sort.key = key; sort.dir = firstDown.includes(key) ? -1 : 1; }
	render();
}

// The rows in the order shown: in systems, a group closed showing only its
// heading (all open while searching)
function tableOrder() {
	const g = state.games;
	// (those the Filter keeps: keepOf, addfiles.js)
	const list = inSystems(shownGames().filter((x) => (!g.keepOf || g.keepOf(x, false))), compareBy, g.sort);
	const rows = [], games = [];
	if (!g.group) {
		for (const x of list) { rows.push({ game: x }); games.push(x); }
		return { rows, games };
	}
	let tag = null;
	for (const x of list) {
		if (x.tag !== tag) {
			tag = x.tag;
			rows.push({ group: tag, list: list.filter((y) => y.tag === tag) });
		}
		if (g.open.has(tag) || g.search.trim()) { rows.push({ game: x }); games.push(x); }
	}
	return { rows, games };
}

// ---- long lists: only the rows near the screen are drawn ----------------
// A games list's rows are made as they come within ROW_BUFFER screens of
// what shows, above and below; a spacer holds the room of the rest. (Every
// row drawn, 14,629 games made 43,700 elements, and each change to the page
// went over them all.) `items`: { key, kind, make } in order, each row made
// once until the list changes (setRows)
const ROW_BUFFER = 2;
const ROW_H = { game: 30, group: 40, disc: 24, empty: 30 };
const ROW_GAP = 4, GROUP_TOP = 12;
function setRows(body, items) {
	body._items = items;
	body._made = new Map();
	body._a = body._b = -1;
	if (!body._fills) {
		body._fills = [0, 1].map(() => { const f = document.createElement("div"); f.className = "gt-fill"; f.setAttribute("aria-hidden", "true"); return f; });
		body._hk = new Map();
		body._kh = {};
		// (once a frame, as it scrolls)
		body.addEventListener("scroll", () => {
			if (!body._raf) body._raf = requestAnimationFrame(() => { body._raf = 0; drawRows(body); });
		}, { passive: true });
		// (and as its box grows or shrinks: a pane above it closing, the window)
		new ResizeObserver(() => drawRows(body)).observe(body);
	}
}
// Each row's top, by what it measured when drawn (by its kind until then)
function rowTops(body) {
	const items = body._items, n = items.length, top = new Float64Array(n + 1);
	for (let i = 0; i < n; i++) {
		const it = items[i];
		top[i + 1] = top[i] + (body._hk.get(it.key) ?? body._kh[it.kind] ?? ROW_H[it.kind]) + (it.kind === "group" && i ? GROUP_TOP : 0) + ROW_GAP;
	}
	return top;
}
function drawRows(body) {
	const items = body._items;
	if (!items || body.closest("[hidden]")) return;
	const n = items.length, top = (body._top = rowTops(body));
	const st = body.scrollTop, vh = Math.min(body.clientHeight || innerHeight, innerHeight), pad = vh * ROW_BUFFER;
	// still covered, with half the buffer to spare: as it is, the rows drawn freshened
	const drawn = body._a >= 0 && top[body._a] <= Math.max(0, st - pad / 2) && (body._b >= n || top[body._b] >= st + vh + pad / 2);
	if (!drawn) {
		let a = 0, b = n;
		for (let lo = 0, hi = n; lo < hi;) { const m = (lo + hi) >> 1; if (top[m + 1] <= st - pad) lo = a = m + 1; else hi = m; }
		for (let lo = a, hi = n; lo < hi;) { const m = (lo + hi) >> 1; if (top[m] >= st + vh + pad) hi = b = m; else lo = m + 1; }
		const kids = [];
		const [over, under] = body._fills;
		if (a > 0) { over.style.height = top[a] - ROW_GAP + "px"; kids.push(over); }
		for (let i = a; i < b; i++) {
			let el = body._made.get(items[i].key);
			if (!el) body._made.set(items[i].key, (el = items[i].make()));
			el._rowKey = items[i].key;
			kids.push(el);
		}
		if (b < n) { under.style.height = Math.max(0, top[n] - top[b] - ROW_GAP) + "px"; kids.push(under); }
		body.replaceChildren(...kids);
		body._a = a;
		body._b = b;
	}
	const rows = [...body.children].filter((r) => r._rowKey);
	if (body._fresh) body._fresh(rows);
	if (!drawn) {
		// what each row drawn measures, for the rows' tops from now on
		for (const r of rows) {
			const kind = items[body._a + rows.indexOf(r)]?.kind, h = r.offsetHeight;
			if (!h) continue;
			body._hk.set(r._rowKey, h);
			if (kind && body._kh[kind] == null) body._kh[kind] = h;
		}
	}
}
// The row `key` brought on screen, as near as it is (the arrow keys)
function showRow(body, key) {
	const i = (body._items || []).findIndex((it) => it.key === key);
	if (i < 0) return;
	const top = rowTops(body), t = top[i], b = top[i + 1] - ROW_GAP, st = body.scrollTop, vh = body.clientHeight;
	if (t < st) body.scrollTop = t;
	else if (b > st + vh) body.scrollTop = b - vh;
	drawRows(body);
}

function cell(cls, text) {
	const c = document.createElement("span");
	c.className = cls;
	if (text != null) c.textContent = text;
	return c;
}

// The System column's chip: a short name where the shelf's doesn't fit it,
// and the add-on an MSU or CD game is for; the game stays on its shelf, as
// the chip's hover says
const SYS_SHORT = { PS1: "PSX", SMS: "SMS", GW: "G&W", PCE: "TG-16", GBC: "GBC", GBA: "GBA", NGP: "NGP", NGPC: "NGPC", WS: "WS", WSC: "WSC", PKMINI: tr("PokéMini") };
const extOf = (x) => (x.path.match(/\.([^./\\]+)$/) || ["", ""])[1].toLowerCase();
function sysLabel(tag, x) {
	const ext = x ? extOf(x) : "";
	if (x && tag === "SFC" && (ext === "hive" || (x.msu && x.msu.kind === "MSU-1"))) return "MSU-1";
	if (x && tag === "MD" && (ext === "hive" || (x.msu && x.msu.kind === "MSU-MD"))) return "MSU-MD";
	if (x && tag === "PCE" && ["cue", "ccd", "chd", "toc", "m3u", "iso", "hive"].includes(ext)) return "TG-16 CD";
	return SYS_SHORT[tag] || SHELF_NAME[tag] || tag;
}

function systemChip(tag, x) {
	const label = sysLabel(tag, x);
	const c = cell("gt-sys", label);
	c.style.setProperty("--sys", SYS_COLOR.get(tag) || "var(--text-dim)");
	if (label !== SHELF_NAME[tag]) c.title = tr("On the {SHELF_NAME} shelf.", { SHELF_NAME: SHELF_NAME[tag] });
	return c;
}

// The Type column's icon, by what the game came on: a disc, a cartridge, a
// floppy for computer games, an arcade cabinet for arcade boards, a Game &
// Watch's screen, a phone for J2ME
const ICON_SVG = {
	disc: '<circle cx="8" cy="8" r="6.5" fill="none" stroke="currentColor" stroke-width="1.4"/><circle cx="8" cy="8" r="1.8" fill="none" stroke="currentColor" stroke-width="1.4"/>',
	cart: '<path d="M2.5 1H11.3L13.5 3.2V15H2.5Z" fill="none" stroke="currentColor" stroke-width="1.2" stroke-linejoin="miter"/><path d="M4 3.6H11.5" stroke="currentColor" stroke-width=".9"/><rect x="4.2" y="5.3" width="7.6" height="6.2" fill="currentColor" opacity=".6"/><path d="M7 12.8H9L8 13.9Z" fill="currentColor"/>',
	floppy: '<path d="M2.2 2.2H12.4L13.8 3.6V13.8H2.2Z" fill="none" stroke="currentColor" stroke-width="1.2" stroke-linejoin="miter"/><rect x="5" y="2.2" width="5.6" height="3.6" fill="currentColor" opacity=".6"/><rect x="4.2" y="8.4" width="7.6" height="5.4" fill="none" stroke="currentColor" stroke-width=".9"/>',
	arcade: '<path d="M4 1.4H12V7L13 9.2V14.6H3V9.2L4 7Z" fill="none" stroke="currentColor" stroke-width="1.2" stroke-linejoin="miter"/><path d="M4 3.4H12M3 9.2H13" stroke="currentColor" stroke-width=".9"/><rect x="5.3" y="4.5" width="5.4" height="3.4" fill="currentColor" opacity=".6"/><path d="M6 10.2V11.6M9.2 11.2H10.8" stroke="currentColor" stroke-width="1.1" stroke-linecap="round"/>',
	lcd: '<rect x="1.6" y="3.6" width="12.8" height="8.8" rx=".6" fill="none" stroke="currentColor" stroke-width="1.2"/><rect x="5" y="5.4" width="6" height="5.2" fill="currentColor" opacity=".6"/><path d="M2.8 8H4.2M3.5 7.3V8.7" stroke="currentColor" stroke-width=".9"/><circle cx="12.6" cy="8" r=".8" fill="currentColor"/>',
	phone: '<rect x="4.4" y="1.4" width="7.2" height="13.2" rx=".8" fill="none" stroke="currentColor" stroke-width="1.2"/><rect x="5.8" y="3" width="4.4" height="4" fill="currentColor" opacity=".6"/><path d="M6.2 9H7M9 9H9.8M6.2 10.8H7M9 10.8H9.8M6.2 12.6H7M9 12.6H9.8" stroke="currentColor" stroke-width=".9"/>',
};
const COMPUTER_SHELVES = new Set(["MSX2", "DOOM", "SCUMMVM", "OPENBOR", "PRT"]);
const ARCADE_SHELVES = new Set(["ARCADE", "MAME", "NAOMI", "AW", "NEOGEO"]);
const DISC_SHELVES = new Set(["SEGACD", "3DO", "SATURN", "PS1", "NEOCD", "DC", "PSP"]);
function iconOf(x) {
	const ext = extOf(x);
	if (COMPUTER_SHELVES.has(x.tag) || ext === "fds" || (x.needs && x.needs.NES === "NES-fds")) return "floppy";
	if (ARCADE_SHELVES.has(x.tag)) return "arcade";
	if (x.tag === "GW") return "lcd";
	if (x.tag === "J2ME") return "phone";
	if (DISC_SHELVES.has(x.tag) || x.msu || ext === "hive" || (x.tag === "PCE" && ["cue", "ccd", "chd", "toc", "m3u", "iso"].includes(ext))) return "disc";
	return "cart";
}
function typeIcon(x) {
	const i = document.createElementNS("http://www.w3.org/2000/svg", "svg");
	i.setAttribute("viewBox", "0 0 16 16");
	i.setAttribute("aria-hidden", "true");
	i.innerHTML = ICON_SVG[iconOf(x)];
	const c = cell("gt-ico");
	c.append(i);
	return c;
}

// A game's box art or video as a mark: ✓ has one, • missing; no video is
// "—", as videos come only from the games' own game lists
function artMark(kind, bytes) {
	const c = cell((bytes ? "art has" : (kind === "video" ? "art none" : "art missing")), bytes ? "✓" : kind === "video" ? "—" : "•");
	c.title = bytes ? (kind === "video" ? tr("Has a video, {size}.", { size: size(bytes) }) : tr("Has box art, {size}.", { size: size(bytes) })) : kind === "video" ? tr("No video.") : tr("No box art.");
	return c;
}

function gameRow(x, dups) {
	const g = state.games;
	const r = document.createElement("div");
	r.className = "gt-row gt-game";
	r.dataset.id = x.id;
	r.style.setProperty("--sys", SYS_COLOR.get(x.tag) || "transparent");
	r.setAttribute("role", "row");
	const tick = document.createElement("label");
	tick.className = "gt-tick";
	const box = document.createElement("input");
	box.type = "checkbox";
	box.dataset.tick = x.id;
	box.setAttribute("aria-label", tr("Add {name}", { name: x.name }));
	tick.append(box);
	const name = cell("gt-name");
	if (x.disc_names && x.disc_names.length) {
		const open = document.createElement("button");
		open.type = "button";
		open.className = "gt-discs" + (g.discsOpen.has(x.id) ? " open" : "");
		open.dataset.discs = x.id;
		if (g.discsOpen.has(x.id)) delete open.dataset.tk; else open.dataset.tk = "discs";
		open.setAttribute("aria-label", (g.discsOpen.has(x.id) ? tr("Hide the discs of {name}", { name: x.name }) : tr("Show the discs of {name}", { name: x.name })));
		open.textContent = "›";
		name.append(open);
	}
	name.append(cell("gt-title", x.name));
	dupMark(name, x, dups);
	name.append(infoButton(x));
	name.title = "" + x.path + (x.why ? "\n" + tr("Found {why}", { why: trSaid(x.why) }) : "");
	const t = typeOf(x);
	const type = cell("gt-type");
	type.append(typeIcon(x), cell("gt-ext", t.ext));
	type.title = t.title || t.kind;
	const s = savingOf(x), art = artWhole(x);
	// compressed: about how big, and the share it saves
	const made = cell("gt-made gt-num");
	if (s && s.unknown) {
		made.append(cell("gt-madesize", tr("Unknown")));
		made.title = tr("As .{make}: its size shows once it's copied", { make: s.make });
	} else if (s) {
		made.append(cell("gt-madesize", size(s.bytes)), cell("gt-pct", "· " + s.pct + "%"));
		made.title = (s.make === "hive" ? tr("As .{make}, {qualityName} quality: ~ {size}, {size2} smaller (estimate)", { make: s.make, qualityName: qualityName(s.preset), size: size(s.bytes), size2: size(s.saves) }) : tr("As .{make}: ~ {size}, {size2} smaller (estimate)", { make: s.make, size: size(s.bytes), size2: size(s.saves) }));
	} else {
		made.textContent = "—";
	}
	const card = cell("gt-card", x.card === "same" ? tr("Same") : x.card === "different" ? tr("Different") : tr("Not yet"));
	card.title = x.card === "same" ? (x.card_as ? tr("On the card as .{card_as}", { card_as: x.card_as }) : tr("On the card")) : x.card === "different" ? tr("A different file of this name is on the card") : tr("Not on the card");
	const m = x.media || {};
	const full = cell("gt-size gt-num", size(x.bytes));
	if (art) full.title = tr("With its box art and video: {size}", { size: size(x.bytes + art) });
	r.append(tick, name, systemChip(x.tag, x), type, full, made, card, artCell(x, false), artMark("video", m.videos));
	return r;
}

function discRows(x) {
	return x.disc_names.map((n) => {
		const r = document.createElement("div");
		r.className = "gt-row gt-disc";
		r.append(cell("gt-tick"), cell("gt-name", n));
		return r;
	});
}

function groupRow(tag, list) {
	const g = state.games;
	const r = document.createElement("div");
	r.className = "gt-row gt-group" + (g.open.has(tag) || g.search.trim() ? " open" : "");
	r.dataset.group = tag;
	r.title = tr("Open or close {SHELF_NAME}", { SHELF_NAME: SHELF_NAME[tag] });
	r.style.setProperty("--sys", SYS_COLOR.get(tag) || "var(--text-dim)");
	const tick = document.createElement("label");
	tick.className = "gt-tick";
	const box = document.createElement("input");
	box.type = "checkbox";
	box.dataset.groupTick = tag;
	box.dataset.tk = "group"; box.setAttribute("aria-label", tr("Add every {SHELF_NAME} game shown", { SHELF_NAME: SHELF_NAME[tag] }));
	tick.append(box);
	const head = cell("gt-name");
	head.append(cell("gt-chev", "›"), cell("gt-title", SHELF_NAME[tag]), cell("gt-count"));
	r.append(tick, head);
	return r;
}

function renderTable() {
	const g = state.games;
	const scan = g.scan;
	const table = $("games-table");
	const onCard = !!gamesCard();
	if (!onCard) g.view = "add";
	const has = !!(scan && addable().length);
	table.hidden = g.view !== "add" || !has;
	$("gt-tools").hidden = !has && !onCard && !AV_KINDS.some((k) => state.av.paths[k].length);
	renderCardTable();
	if (table.hidden) return renderSpace();
	const body = $("gt-body");
	const dups = duplicates();
	// (and what compressing makes of each, for its Compressed)
	const key = JSON.stringify([g.sort, g.group, g.stSort, g.keepKey, g.search, g.hideThere, [...g.open], [...g.discsOpen], g.paths, scan.id, [...g.refused.keys()],
		g.compress, g.make, g.preset, g.own, scan.looked, MEASURED.size, window.zMigPick ? window.zSizeKey() : null, coversNow(), videosNow(), g.mediaLooking, !!scan.lists]);
	// The order kept while nothing it's made from changes: a click on a box
	// sorted all 14,500 games again. (By box art or video, worked out each
	// time: downloads change those without the rest)
	const by = g.sort.key;
	const order = renderTable.order && renderTable.orderKey === key && renderTable.orderOf === scan && by !== "art" && by !== "video"
		? renderTable.order : tableOrder();
	renderTable.order = order;
	renderTable.orderKey = key;
	renderTable.orderOf = scan;
	if (body.dataset.key !== key) {
		const items = [];
		for (const row of order.rows) {
			if (row.group) items.push({ key: "s" + row.group, kind: "group", make: () => groupRow(row.group, row.list) });
			else {
				const x = row.game;
				items.push({ key: "g" + x.id, kind: "game", make: () => gameRow(x, dups) });
				if (g.discsOpen.has(x.id)) discRows(x).forEach((el, i) => items.push({ key: "d" + x.id + "." + i, kind: "disc", make: () => el }));
			}
		}
		if (!items.length && g.search.trim()) items.push({ key: "none", kind: "empty", make: () => cell("gt-empty", tr("No game matches.")) });
		setRows(body, items);
		body.dataset.key = key;
		renderTable.games = order.games;
	}
	// Ticks, choices and counts, as they stand: of the rows drawn, now and
	// as each is drawn
	let byId = null;
	body._fresh = (rows) => { byId = byId || new Map(order.games.map((x) => [x.id, x])); freshGames(rows, byId, order); };
	drawRows(body);
	const to = window.zMigTo, shown = to ? shownGames().filter((x) => !to.have(x)) : shownGames();
	const onShown = shown.filter((x) => g.on.has(x.id)).length;
	$("gt-all").checked = onShown > 0 && onShown === shown.length;
	$("gt-all").indeterminate = onShown > 0 && onShown < shown.length;
	$("gt-all").disabled = !!to && !shown.length;
	// (a search has them all open)
	foldArrow($("gt-fold"), !!g.search.trim() || shown.some((x) => g.open.has(x.tag)), !g.group || !!g.search.trim() || !shown.length);
	sortHeads(document.querySelectorAll(".gt-sort[data-sort]"), "sort", g.sort);
	$("gt-hide-there").checked = g.hideThere;
	if ($("gt-search").value !== g.search) $("gt-search").value = g.search;
	renderSpace();
}
// A game's Duplicate? mark, in its name cell after the title: there while
// another selected game has its name and system. Which games those are
// changes with every tick (duplicates() counts only the selected), so a row
// kept from before gets it, or loses it, as it's ticked (freshGames)
// (Add Files' status column may have moved it out of the name cell: looked
// for in the whole row)
function dupMark(name, x, dups) {
	let d = (name.closest(".gt-row") || name).querySelector(".gt-dup");
	if (!dups.has(x.id)) { if (d) d.remove(); return; }
	if (!d) { d = cell("gt-dup", tr("Duplicate?")); name.querySelector(".gt-title").after(d); }
	d.title = tr("{get} games named {name} for {SHELF_NAME} were found: select only the one you want.", { get: dups.get(x.id), name: x.name, SHELF_NAME: SHELF_NAME[x.tag] });
}
function freshGames(rows, byId, order) {
	const g = state.games;
	const dups = duplicates();
	for (const r of rows) {
		if (r.dataset.id != null) {
			const id = +r.dataset.id;
			r.querySelector("input").checked = g.on.has(id);
			const nm = r.querySelector(".gt-name");
			if (nm && byId.get(id)) dupMark(nm, byId.get(id), dups);
			r.classList.toggle("on", g.sel.has(id));
			r.classList.toggle("there", byId.get(id)?.card === "same");
			const x = byId.get(id), old = r.querySelector(".art");
			if (x && old) old.replaceWith(artCell(x, false));
			if (x && window.zMigPick) window.zSizeCells(r, [x]);
			const have = !!(x && window.zMigTo && window.zMigTo.have(x));
			r.classList.toggle("mig-have", have); r.querySelector("input").disabled = have;
		} else if (r.dataset.group != null) {
			const list = order.rows.find((x) => x.group === r.dataset.group).list;
			const sel = list.filter((x) => g.on.has(x.id)), on = sel.length;
			const box = r.querySelector("input");
			const to = window.zMigTo, can = to ? list.filter((x) => !to.have(x)).length : list.length;
			box.checked = on > 0 && on === can;
			box.indeterminate = on > 0 && on < can;
			box.disabled = !!to && !can; r.classList.toggle("mig-have", !!to && !can);
			// what's selected as it's copied, compressed or not; with none selected, what's there
			const was = (on ? sel : list).reduce((n, x) => n + wholeOf(x), 0), now = on ? sel.reduce((n, x) => n + sentBytes(x), 0) : was, smaller = now < was;
			const c = r.querySelector(".gt-count");
			if (window.zMigPick) { window.zSizeCells(r, on ? sel : list, !on); c.textContent = to ? "" : tr("{on} of {list}", { on: on.toLocaleString(), list: list.length.toLocaleString() }); if (to) to.put(r, to.say(on, can, list.length - can)); continue; }
			c.textContent = tr("{on} of {list}", { on, list: list.length }) + " · " + (smaller ? "~ " + size(now) : size(now));
			c.title = smaller ? tr("{size} before compression", { size: size(was) }) : "";
		}
	}
}

// ---- the card's games (Computer | Card) ---------------------------------

// The card's games read for `card` (card_games): once for each card, and
// again after a write or Check it again (cardAsk). None for a card about to
// be erased
function cardGamesFor(card) {
	const g = state.games, want = card ? card.id + "\n" + g.cardAsk + (card.blocked ? "\nblocked" : "") : null;
	if (g.cardFor === want) return;
	g.cardFor = want;
	g.cardGames = null;
	g.cardError = null;
	if (!want) return;
	invoke("card_games", { card: card.id }).then((list) => {
		if (g.cardFor !== want) return;
		g.cardGames = list.map((x, i) => ({ ...x, id: i, name: cardWait.to.get(ckey(x)) || x.name }));
		// its systems open, as the Computer list's, when there are few games
		// (on each read, as the Computer list on each look: the ones opened stay)
		const was = g.cardOpenFor === card.id && g.cardOpen ? g.cardOpen : null;
		g.cardOpen = new Set(list.length <= 60 ? list.map((x) => x.tag) : []);
		if (was) for (const t of was) g.cardOpen.add(t);
		g.cardOpenFor = card.id;
		render();
	}, (e) => {
		if (g.cardFor !== want) return;
		g.cardError = sentence(String(e));
		render();
	});
}

// The date a game came onto the card: "Dec 16", with the year when it isn't this one
function addedText(secs) {
	if (secs == null) return "—";
	const d = new Date(secs * 1000);
	const opts = d.getFullYear() === new Date().getFullYear() ? { month: "short", day: "numeric" } : { month: "short", day: "numeric", year: "numeric" };
	return d.toLocaleDateString("en-US", opts);
}

function cardCompare(key) {
	const name = (a, b) => a.name.localeCompare(b.name, undefined, { numeric: true, sensitivity: "base" });
	switch (key) {
	case "system": return (a, b) => (SYS_ORDER.get(a.tag) ?? 999) - (SYS_ORDER.get(b.tag) ?? 999) || name(a, b);
	case "type": return (a, b) => typeOf(a).kind.localeCompare(typeOf(b).kind) || typeOf(a).ext.localeCompare(typeOf(b).ext) || name(a, b);
	case "size": return (a, b) => a.bytes - b.bytes || name(a, b);
	case "added": return (a, b) => (a.added ?? 0) - (b.added ?? 0) || name(a, b);
	case "media": return (a, b) => ((a.art || 0) + (a.video || 0)) - ((b.art || 0) + (b.video || 0)) || name(a, b);
	case "saves": return (a, b) => a.saves - b.saves || name(a, b);
	case "art": return (a, b) => ART_ORDER[artState(a, true)] - ART_ORDER[artState(b, true)] || name(a, b);
	case "video": return (a, b) => !!a.video - !!b.video || name(a, b);
	default: return name;
	}
}

// A row's ⓘ: the game's info sheet (also a double-click, or Return)
function infoButton(x) {
	const b = document.createElement("button");
	b.type = "button";
	b.className = "row-i";
	b.dataset.info = x.id;
	b.title = tr("Info") + " · " + tr("Also double-click or Return");
	b.setAttribute("aria-label", tr("Info about {name}", { name: x.name }));
	b.textContent = "ⓘ";
	return b;
}
// The rows' games in their order, and the one at `id`
// The rows drawn (a folded system's games aren't), and every game the
// search and Problems let through, folded or not: what counts, Select all
// and Delete go by
function cardShown() { return renderCardTable.list || []; }
function cardMatching() { return renderCardTable.all || []; }
function openSheetFor(card, id) {
	const list = card ? cardShown() : renderTable.games || [];
	const at = list.findIndex((x) => x.id === id);
	if (at >= 0) sheetOpen(list, at, card);
}

// A card game a favorite on the handheld: a Favorite waiting for Save to Card shown as made
function favOf(x) {
	const fav = stagedFor(x).filter((c) => c.call[0] === "card_set" && c.call[1].change.what === "favorite").pop();
	return !!(fav ? fav.call[1].change.value : x.favorite);
}
const favStar = () => h("span", { class: "gt-fav", title: tr("A favorite on the handheld."), text: "★" });
// A card game's key: its shelf's folder and launch path, kept across reads
const ckey = (x) => x.folder + "\n" + x.file;
function cardRow(x) {
	const r = document.createElement("div");
	r.className = "gt-row gt-game";
	r.style.setProperty("--sys", SYS_COLOR.get(x.tag) || "transparent");
	r.setAttribute("role", "row");
	const tick = h("label", { class: "gt-tick" }, h("input", { type: "checkbox", "data-ctick": x.id, "aria-label": tr("Select {name}", { name: x.name }) }));
	const name = cell("gt-name");
	if (x.missing && x.missing.length) name.append(h("button", { type: "button", class: "gt-prob", "data-prob": x.id, title: tr("A problem. Click to see it and fix it."), "aria-label": tr("A problem"), text: "⚠" }));
	if (favOf(x)) name.append(favStar());
	name.append(cell("gt-title", x.name), infoButton(x));
	name.title = x.folder + "/" + x.file;
	r.dataset.cid = x.id;
	r.dataset.key = ckey(x);
	const t = typeOf(x);
	const type = cell("gt-type");
	type.append(typeIcon(x), cell("gt-ext", t.ext));
	type.title = t.title || t.kind;
	const sz = cell("gt-size gt-num", size(x.bytes));
	sz.title = (trn(x.files, "{files} file", "{files} files", { files: x.files.toLocaleString() }));
	const media = (x.art || 0) + (x.video || 0);
	const mc = cell("gt-num gt-media", media ? size(media) : "—");
	const sv = cell("gt-num gt-saves", x.saves ? String(x.saves) : "—");
	sv.title = x.saves ? trn(x.saves, "{saves} save or state on the card.", "{saves} saves and states on the card.", { saves: x.saves.toLocaleString() }) : tr("No saves.");
	r.append(tick, name, systemChip(x.tag, x), type, sz, cell("gt-added", addedText(x.added)), mc, sv, artCell(x, true), artMark("video", x.video));
	return r;
}

// The Card view: the card's games, found and sorted as the Computer list's
function renderCardTable() {
	const g = state.games, card = gamesCard();
	const table = $("card-table");
	for (const b of document.querySelectorAll(".gt-view [data-view]")) b.setAttribute("aria-pressed", String(b.dataset.view === g.view));
	// (written only when it changes: the same count written again is new words to the fields that ease their
	// width, which cut the ease going and started it again from mid-swing)
	for (const [id, n] of [["gt-vn-add", g.scan ? String(addable().length) : ""], ["gt-vn-card", g.cardGames ? String(g.cardGames.length) : ""]])
		if ($(id).textContent !== n) $(id).textContent = n;
	$("gt-hide-there").closest("label").hidden = g.view !== "add" || gamesFirst();
	$("games-view").hidden = !card;
	// (a New Install's Add Files has no card list, the card being erased, but its empty page and Add button show)
	$("gt-add-empty").hidden = g.view !== "add" || (!card && !gamesFirst()) || !!(g.scan && addable().length) || g.scanning;
	table.hidden = g.view !== "card" || !card;
	if (table.hidden) return;
	const body = $("ct-body");
	const q = g.search.trim().toLowerCase();
	if (g.probs && !(g.cardGames || []).some(hasProb)) g.probs = false;
	const all = inSystems((g.cardGames || []).filter((x) => !cardGone(x) && (!g.keepOf || g.keepOf(x, true)) && (!q || x.name.toLowerCase().includes(q)) && (!g.probs || hasProb(x))), cardCompare, g.cardSort);
	const open = g.cardOpen || new Set(), every = !!q || !!g.probs || !g.group;
	const list = every ? all : all.filter((x) => open.has(x.tag));
	renderCardTable.all = all;
	renderCardTable.list = list;
	const key = JSON.stringify([g.cardFor, g.cardError, !!g.cardGames, [...cardWait.del], [...cardWait.to], q, g.cardSort, g.group, g.stSort, g.keepKey, !!g.probs, [...open], g.cardGames && g.cardGames.filter(hasProb).map((x) => x.missing.length)]);
	if (body.dataset.key !== key) {
		body.dataset.key = key;
		const empty = (text) => [{ key: "none", kind: "empty", make: () => cell("gt-empty", text) }];
		// by system: each system's heading, with how many
		const rows = [];
		let tag = null;
		for (const x of all) {
			if (x.tag !== tag && g.group) {
				const tag2 = (tag = x.tag);
				rows.push({ key: "s" + tag2, kind: "group", make: () => cardGroupRow(tag2, every, open) });
			}
			if (every || open.has(x.tag)) rows.push({ key: "c" + ckey(x), kind: "game", make: () => cardRow(x) });
		}
		setRows(body, g.cardError ? empty(g.cardError) : !g.cardGames ? empty(tr("Reading the card…"))
			: !g.cardGames.length ? empty(tr("No games on the card yet.")) : !all.length ? empty(tr("No game on the card matches.")) : rows);
	}
	body._fresh = (rows) => freshCard(rows, all, card);
	drawRows(body);
	const onShown = all.filter((x) => g.cardOn.has(ckey(x))).length;
	$("ct-all").checked = onShown > 0 && onShown === all.length;
	$("ct-all").indeterminate = onShown > 0 && onShown < all.length;
	sortHeads(table.querySelectorAll(".gt-sort[data-csort]"), "csort", g.cardSort);
}
// A system's heading on the card's list
function cardGroupRow(tag, every, open) {
	const g = state.games;
	const name = SHELF_NAME[tag] || tag;
	const gr = h("div", { class: "gt-row gt-group" + (every || open.has(tag) ? " open" : ""), "data-cgroup": tag,
					title: tr("Open or close {name}", { name }) },
					h("label", { class: "gt-tick" }, h("input", { type: "checkbox", "data-cgroup-tick": tag, "aria-label": tr("Select every {name} game shown", { name }) })),
					h("span", { class: "gt-name" }, cell("gt-chev", "›"), cell("gt-title", name), cell("gt-count")));
	gr.style.setProperty("--sys", SYS_COLOR.get(tag) || "var(--text-dim)");
	return gr;
}
// The card list's rows drawn, as they stand: selected and highlighted
function freshCard(rows, all, card) {
	const g = state.games;
	const byKey = new Map(cardShown().map((y) => [ckey(y), y]));
	for (const r of rows) {
		if (r.dataset.cid == null) continue;
		const k = r.dataset.key;
		r.querySelector("input").checked = g.cardOn.has(k);
		r.classList.toggle("on", g.cardSel.has(k));
		const x = byKey.get(k);
		const old = r.querySelector(".art");
		if (x && old) old.replaceWith(artCell(x, true));
		// (its star: a Favorite waiting for Save to Card)
		const star = r.querySelector(".gt-fav"), on = x && favOf(x);
		if (x && !!star !== on) { if (star) star.remove(); else r.querySelector(".gt-name > .gt-title").before(favStar()); }
		// once, from when the row was first drawn: drawn again (a sort, a
		// search), it carries on from there and doesn't play again
		const jk = x && x.tag + "\n" + x.name, first = x && g.justCard === card.id && g.just.has(jk) ? (g.justFirst.get(jk) ?? g.justFirst.set(jk, Date.now()).get(jk)) : null;
		const just = first != null && Date.now() - first < 4000;
		r.classList.toggle("just", just);
		r.style.animationDelay = just ? -(Date.now() - first) + "ms" : "";
	}
	// each system's box: every game of it shown selected, some, or none
	for (const b of rows.map((r) => r.querySelector("[data-cgroup-tick]")).filter(Boolean)) {
		const of = all.filter((x) => x.tag === b.dataset.cgroupTick), on = of.filter((x) => g.cardOn.has(ckey(x))).length;
		b.checked = on > 0 && on === of.length;
		b.indeterminate = on > 0 && on < of.length;
		b.closest("[data-cgroup]").querySelector(".gt-count").textContent = trn(of.length, "{of} game", "{of} games", { of: of.length.toLocaleString() }) + " · " + size(of.reduce((n, x) => n + x.bytes, 0));
	}
}


// ---- the Card table: selecting and highlighting, as the Computer one ------

function cardKeys() { return cardShown().map(ckey); }
// The games of the last copy to this card that are on it
function justN() {
	const g = state.games, card = gamesCard();
	if (!card || g.justCard !== card.id || !g.cardGames) return 0;
	return g.cardGames.filter((x) => g.just.has(x.tag + "\n" + x.name)).length;
}
function cardTick(keys, on) {
	const g = state.games;
	if (on === undefined) on = keys.some((k) => !g.cardOn.has(k));
	for (const k of keys) if (on) g.cardOn.add(k); else g.cardOn.delete(k);
}
function chooseCardRow(k, e) {
	const g = state.games, keys = cardKeys();
	if (e.shiftKey && g.cardAnchor != null && keys.includes(g.cardAnchor)) {
		const a = keys.indexOf(g.cardAnchor), b = keys.indexOf(k);
		if (!(e.metaKey || e.ctrlKey)) g.cardSel.clear();
		for (const x of keys.slice(Math.min(a, b), Math.max(a, b) + 1)) g.cardSel.add(x);
	} else if (e.metaKey || e.ctrlKey) {
		if (g.cardSel.has(k)) g.cardSel.delete(k); else g.cardSel.add(k);
		g.cardAnchor = k;
	} else {
		g.cardSel = new Set([k]);
		g.cardAnchor = k;
	}
}
$("ct-body").addEventListener("click", (e) => {
	const g = state.games;
	// a system's box selects every game of it shown; its row folds it
	const gt = e.target.closest("[data-cgroup-tick]");
	if (gt) {
		cardTick(cardMatching().filter((x) => x.tag === gt.dataset.cgroupTick).map(ckey), gt.checked);
		return render();
	}
	const grp = e.target.closest("[data-cgroup]");
	if (grp) {
		if (e.target.closest(".gt-tick")) return;
		const open = g.cardOpen || (g.cardOpen = new Set()), tag = grp.dataset.cgroup;
		// as the computer's list: anywhere on it opens or closes it
		if (open.has(tag)) open.delete(tag); else open.add(tag);
		return render();
	}
	const row = e.target.closest("[data-cid]");
	if (!row) return;
	const k = row.dataset.key;
	const tick = e.target.closest("[data-ctick]");
	if (tick) {
		// a box of a game among several highlighted selects them all;
		// shift-click every game from the last box clicked
		const keys = cardKeys();
		if (g.cardSel.has(k) && g.cardSel.size > 1) cardTick([...g.cardSel], tick.checked);
		else if (e.shiftKey && g.cardTickAnchor != null && keys.includes(g.cardTickAnchor)) {
			const a = keys.indexOf(g.cardTickAnchor), b = keys.indexOf(k);
			cardTick(keys.slice(Math.min(a, b), Math.max(a, b) + 1), tick.checked);
		} else cardTick([k], tick.checked);
		g.cardTickAnchor = k;
		return render();
	}
	if (e.target.closest(".gt-tick")) return;
	chooseCardRow(k, e);
	$("ct-body").focus({ preventScroll: true });
	render();
});
$("ct-body").addEventListener("keydown", (e) => {
	const g = state.games, keys = cardKeys();
	if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "a") {
		e.preventDefault();
		g.cardSel = new Set(keys);
		return render();
	}
	if (e.key === " " && g.cardSel.size) {
		e.preventDefault();
		cardTick([...g.cardSel]);
		return render();
	}
	if ((e.key === "ArrowDown" || e.key === "ArrowUp") && keys.length) {
		e.preventDefault();
		const at = keys.indexOf(g.cardAnchor);
		const next = keys[Math.max(0, Math.min(keys.length - 1, at < 0 ? 0 : at + (e.key === "ArrowDown" ? 1 : -1)))];
		if (e.shiftKey) g.cardSel.add(next); else g.cardSel = new Set([next]);
		g.cardAnchor = next;
		render();
		showRow($("ct-body"), "c" + next);
	}
});
$("ct-all").addEventListener("change", (e) => {
	cardTick(cardMatching().map(ckey), e.target.checked);
	render();
});

// The highlighted games (two or more): selected or deselected at once
function hlKeys() {
	const g = state.games;
	return g.view === "card" ? [...g.cardSel] : [...g.sel];
}
function renderHl() {
	const n = hlKeys().length;
	$("hl-bar").hidden = n < 2 || $("gt-tools").hidden;
	$("hl-n").textContent = trn(n, "{n} highlighted", "{n} highlighted", { n });
}
for (const [id, on] of [["hl-sel", true], ["hl-desel", false]]) $(id).addEventListener("click", () => {
	if (state.games.view === "card") cardTick(hlKeys(), on); else tickAll(hlKeys(), on);
	render();
});
// Esc, with nothing over the page: the highlights cleared
document.addEventListener("keydown", (e) => {
	if (e.key !== "Escape" || state.step !== "games" || !$("sheet-veil").hidden || document.querySelector(".src-pop:not([hidden])")) return;
	const g = state.games;
	if (!g.sel.size && !g.cardSel.size) return;
	g.sel.clear();
	g.cardSel.clear();
	render();
});

// A row's right-click menu: select it (or the highlighted ones), select its
// system's, its info, Show in Finder, and on Card Rename
function rowMenu(e, items) {
	e.preventDefault();
	const m = $("row-menu");
	popClose();
	delete m.dataset.legend;
	m.replaceChildren(...items.map((it) => it instanceof Node ? it : it === "-" ? h("div", { class: "sep" })
		: h("button", { type: "button", role: "menuitem", onclick: () => { popClose(); it[1](); } }, it[0], it[2] ? h("small", { text: it[2] }) : null)));
	m.hidden = false;
	const host = m.offsetParent || document.body, hr = host.getBoundingClientRect();
	const left = Math.max(8, Math.min(e.clientX, document.documentElement.clientWidth - m.offsetWidth - 8));
	const top = Math.min(e.clientY, document.documentElement.clientHeight - m.offsetHeight - 8);
	m.style.left = (left - hr.left + host.scrollLeft) + "px";
	m.style.top = (top - hr.top + host.scrollTop) + "px";
	m.querySelector("button")?.focus({ preventScroll: true });
}
for (const card of [false, true]) {
	$(card ? "ct-body" : "gt-body").addEventListener("contextmenu", (e) => {
		const g = state.games;
		const grp = e.target.closest(card ? "[data-cgroup]" : "[data-group]");
		const list = card ? cardShown() : renderTable.games || [];
		const of = (tag) => (card ? cardMatching() : shownGames()).filter((x) => x.tag === tag);
		const selAll = (tag) => () => { if (card) cardTick(of(tag).map(ckey), true); else tickAll(shownGames().filter((x) => x.tag === tag).map((x) => x.id), true); render(); };
		if (grp) {
			const tag = card ? grp.dataset.cgroup : grp.dataset.group;
			return rowMenu(e, [[tr("Select all {SHELF_NAME}", { SHELF_NAME: SHELF_NAME[tag] || tag }), selAll(tag), "(" + (card ? of(tag).length : shownGames().filter((x) => x.tag === tag).length) + ")"]]);
		}
		const row = e.target.closest(card ? "[data-cid]" : "[data-id]");
		if (!row) return;
		const id = +(card ? row.dataset.cid : row.dataset.id), x = list.find((y) => y.id === id);
		if (!x) return;
		const k = card ? ckey(x) : id, hl = card ? g.cardSel : g.sel;
		if (!hl.has(k)) { if (card) { g.cardSel = new Set([k]); g.cardAnchor = k; } else { g.sel = new Set([k]); g.anchor = k; } render(); }
		const many = (card ? g.cardSel : g.sel).size > 1;
		const keys = [...(card ? g.cardSel : g.sel)];
		const on = card ? keys.every((y) => g.cardOn.has(y)) : keys.every((y) => g.on.has(y));
		const word = (on ? (many ? trn(keys.length, "Deselect {keys} highlighted", "Deselect {keys} highlighted", { keys: keys.length }) : tr("Deselect")) : (many ? trn(keys.length, "Select {keys} highlighted", "Select {keys} highlighted", { keys: keys.length }) : tr("Select")));
		const items = [[word, () => { if (card) cardTick(keys, !on); else tickAll(keys, !on); render(); }],
			[tr("Select all {SHELF_NAME}", { SHELF_NAME: SHELF_NAME[x.tag] || x.tag }), selAll(x.tag), "(" + of(x.tag).length + ")"]];
		// what acts on one game only, for one highlighted
		if (!many) {
			items.push("-", [tr("Info…"), () => openSheetFor(card, id), isMac ? "⌘I" : tr("Ctrl+I")],
				[isMac ? tr("Show in Finder") : tr("Show in folder"), () => invoke("show_game", { card: card ? gamesCard().id : null, path: x.path }).catch(() => {})]);
			if (card) items.push([tr("Rename…"), () => { openSheetFor(true, id); sheetPane(tr("Rename"), x, sheetRenameAsk(x)); }]);
		}
		rowMenu(e, items);
		$("row-menu").firstElementChild.dataset.k = "select";
	});
}
$("row-menu").addEventListener("keydown", (e) => {
	if (e.key !== "ArrowDown" && e.key !== "ArrowUp") return;
	e.preventDefault();
	const items = [...$("row-menu").querySelectorAll("button")];
	const i = items.indexOf(document.activeElement);
	items[(i + (e.key === "ArrowDown" ? 1 : items.length - 1)) % items.length].focus();
});
// The marks' meaning, from the ⓘ by Art
document.addEventListener("click", (e) => {
	const b = e.target.closest("[data-legend]");
	if (!b) return;
	e.stopPropagation();
	const m = $("row-menu");
	if (!m.hidden && m.dataset.legend) { popClose(); return; }
	const r = b.getBoundingClientRect();
	rowMenu({ preventDefault() {}, clientX: r.left, clientY: r.bottom + 4 }, [h("div", { class: "mh legend" },
		h("p", null, h("span", { class: "art has", text: "✓" }), " " + tr("Has one")),
		h("p", null, h("span", { class: "art missing", text: "•" }), " " + tr("Missing")),
		h("p", null, h("span", { class: "art got", text: "✓" }), " " + tr("Downloaded") + " · " + tr("copied with the games at {SAVE}", { SAVE })),
		h("p", null, h("span", { class: "art none", text: "—" }), " " + tr("No video. Videos come only from your game lists.")))]);
	m.dataset.legend = "1";
}, true);



// ---- box art downloaded now, put on the card by Install --------------------
//
// From libretro-thumbnails (art.rs), one game at a time, into the
// installer's cache on this computer. Install copies each with its game,
// or alone beside a game already on the card. Keep downloads only for
// games with none; Replace downloads for every game selected, over theirs

const artKey = (x, card) => (card ? "k\n" + ckey(x) : "c\n" + x.path);
function artHas(x, card) {
	return card ? !!x.art : !!(x.media && x.media.covers);
}
// A game's box art as it stands: has / missing, downloading or replacing,
// downloaded (got, regot), none in the library
function artState(x, card) {
	const d = state.games.art.dl.get(artKey(x, card));
	return d && d.st ? d.st : artHas(x, card) ? "has" : "missing";
}
// What of a game's artwork there is to download: its box art, and from ScreenScraper its details and video too, for
// one on this computer. One looked for already isn't again, unless it is looked for somewhere else
function artNeeds(x, card) {
	const a = state.games.art, d = a.dl.get(artKey(x, card)) || {}, all = a.how === "all", from = ssOn() ? "ss" : "free", m = x.media || {}, mine = (!card && MINE.get(x.path)) || {};
	const again = (got) => !got && d.tried !== from;
	return { cover: a.on && !mine.art && !["got", "regot"].includes(d.st) && again(false) && (all || !artHas(x, card)),
		details: !card && ssOn() && a.det && !mine.det && again(d.details) && (all || !m.entry),
		video: !card && ssOn() && a.vid && !mine.vid && again(d.video) && (all || !m.videos) };
}
// How many of the games selected have each kind, and how many lack it
function artCounts() {
	const { card, list } = artScope(), n = { of: list.length, details: 0, covers: 0, videos: 0 };
	for (const x of list) {
		const d = state.games.art.dl.get(artKey(x, card)) || {}, m = x.media || {}, mine = (!card && MINE.get(x.path)) || {};
		if (mine.det || d.details || m.entry) n.details++;
		if (mine.art ? mine.art !== "none" : d.path || artHas(x, card)) n.covers++;
		if (mine.vid ? mine.vid !== "none" : d.video || (card ? x.video : m.videos)) n.videos++;
	}
	return n;
}
const artAny = () => state.games.art.on || (ssOn() && (state.games.art.det || state.games.art.vid));
const ART_WORD = { has: "✓", missing: "•", download: "↓", replace: "↻", got: "✓", regot: "✓", none: "•" };
const ART_TIP = { has: tr("Has box art"), missing: tr("No box art"), download: tr("Downloading"), replace: tr("Downloading a replacement"),
	got: tr("Downloaded") + " · " + tr("copied at {SAVE}", { SAVE }), regot: tr("Downloaded") + " · " + tr("replaces the old box art at {SAVE}", { SAVE }), none: tr("None in the free box art library") };
function artCell(x, card) {
	const st = artState(x, card);
	const c = cell((st === "none" ? "art missing" : "art " + st), ART_WORD[st]);
	const d = state.games.art.dl.get(artKey(x, card));
	c.title = ART_TIP[st] + (st === "has" ? ", " + size(card ? x.art : x.media.covers) : d && d.bytes ? ", " + size(d.bytes) : "") + ".";
	return c;
}
// The games selected in the view shown: those the pane downloads for
function artScope() {
	const g = state.games, card = g.view === "card";
	return { card, list: card ? cardPicked() : picked().map((p) => p.game).filter((x) => x.card !== "same") };
}
function artTodo() {
	const { card, list } = artScope();
	return list.filter((x) => Object.values(artNeeds(x, card)).some(Boolean));
}
function artKept() {
	invoke("art_kept").then((n) => { state.games.art.kept = n; renderDl(); }, () => {});
}
function renderDl() {
	const g = state.games, a = g.art, pane = $("dl-pane");
	if (!pane) return;
	const { card, list } = artScope();
	const todo = artTodo();
	$("media-pane").hidden = card;
	const n = list.length;
	$("dl-scope").replaceChildren(...(n ? trKids("{selected} from the games list.", { selected: h("b", { text: trn(n, "{n} game selected", "{n} games selected", { n: n.toLocaleString() }) }) }) : [h("b", { text: tr("No games selected.") }), " " + tr("Select from the games list.")]));
	$("dl-art").checked = a.on;
	$("dl-art").disabled = a.running;
	for (const b of pane.querySelectorAll("[data-how]")) {
		b.setAttribute("aria-pressed", String(b.dataset.how === a.how));
		b.disabled = a.running;
	}
	const kept = $("dl-kept");
	if (a.ask && a.kept) {
		kept.replaceChildren(h("span", { text: tr("Delete {size} of downloaded box art from this Mac? It downloads again when needed.", { size: size(a.kept) }) }),
			h("span", null, h("button", { type: "button", class: "link warn", "data-kept": "yes", text: tr("Delete") }), " ", h("button", { type: "button", class: "link", "data-kept": "no", text: tr("Cancel") })));
	} else {
		// Box art downloaded before, kept so it isn't downloaded again: one
		// link to clear it, its size beside it (nothing kept, no line)
		kept.replaceChildren(...(a.kept ? [h("span", { class: "dl-clear", title: tr("Box art downloaded before, kept on this computer so it is not downloaded again.") },
			h("button", { type: "button", class: "link", "data-kept": "ask", text: tr("Clear Download Cache"), disabled: a.running }),
			h("span", { text: size(a.kept) }))] : []));
	}
	const go = $("dl-go");
	// (not while the games and their media are indexed: which have box art
	// isn't known yet)
	const indexing = state.games.scanning || state.games.mediaLooking;
	go.hidden = a.running;
	go.disabled = !artAny() || !todo.length || indexing;
	go.textContent = todo.length ? trn(todo.length, "Download Media for {todo} game", "Download Media for {todo} games", { todo: todo.length.toLocaleString() }) : tr("Download Media");
	// Why it can't download, said under it
	$("dl-why").textContent = a.running ? "" : indexing ? tr("Available once indexing is done.")
		: !artAny() ? tr("Select Box art to download it.")
		: !n ? tr("Select games in the list.")
		: !todo.length ? (a.how === "missing" ? tr("Every selected game has box art. Choose Replace to download it again.") : tr("Downloaded already.")) : "";
	$("dl-stop").hidden = !a.running;
	$("dl-said").textContent = a.said || "";
	$("dl-said").className = "s-said" + (a.bad ? " bad" : "");
}
async function dlRun() {
	const g = state.games, a = g.art, { card } = artScope();
	const todo = artTodo();
	if (!todo.length || g.scanning || g.mediaLooking) return;
	a.running = true;
	a.stop = false;
	a.bad = false;
	const needs = new Map(todo.map((x) => [x, artNeeds(x, card)])), was = new Map(todo.map((x) => [x, a.dl.get(artKey(x, card))])), from = ssOn() ? "ss" : "free";
	for (const x of todo) if (needs.get(x).cover) a.dl.set(artKey(x, card), { ...was.get(x), st: artHas(x, card) ? "replace" : "download" });
	const undo = (x, k) => { if (was.get(x)) a.dl.set(k, was.get(x)); else a.dl.delete(k); };
	let got = 0, none = 0, done = 0;
	render();
	for (const x of todo) {
		const k = artKey(x, card);
		if (a.stop) { undo(x, k); continue; }
		a.at = [0, done + 1, todo.length, x.name];
		a.said = tr("Downloading {done} of {todo}: {name}", { done: done + 1, todo: todo.length, name: x.name });
		renderDl();
		try {
			const n = needs.get(x), d = { ...was.get(x), tried: from };
			// ScreenScraper's first; the free library for the box art it has none of
			const f = from === "ss" ? await invoke("ss_fetch", { tag: x.tag, file: (card ? x.file : x.path).split(/[\\/]/).pop(), want: n, prefer: ssPrefer() }) : null;
			if (f && f.video) d.video = f.video;
			if (f && f.details) d.details = f.details;
			if (n.cover) {
				const r = f && f.cover ? [f.cover, 0] : await invoke("art_fetch", { tag: x.tag, name: x.name });
				if (r) { d.st = artHas(x, card) ? "regot" : "got"; d.path = r[0]; d.bytes = r[1]; }
				else d.st = artHas(x, card) ? undefined : "none";
			}
			a.dl.set(k, d);
			if (n.cover && d.path || f && (f.video || f.details)) got++; else none++;
		} catch (e) {
			undo(x, k);
			a.bad = true;
			a.said = sentence(String(e));
			a.stop = true;
		}
		done++;
		render();
	}
	a.running = false;
	if (from === "ss") zSrc.load();
	a.at = null;
	a.gotArt = !a.bad && from !== "ss" ? got : 0;
	if (!a.bad) a.said = (got ? (from === "ss" ? trn(got, "Downloaded artwork for {got} game. Install copies it to the card.", "Downloaded artwork for {got} games. Install copies it to the card.", { got: got.toLocaleString() }) : trn(got, "Downloaded box art for {got} game. Install copies it to the card.", "Downloaded box art for {got} games. Install copies it to the card.", { got: got.toLocaleString() })) : tr("Nothing downloaded.")) + (none ? " " + trn(none, "None found for {none} game.", "None found for {none} games.", { none: none.toLocaleString() }) : "") + (a.stop ? " " + tr("Stopped.") : "");
	artKept();
	render();
}
// The downloads Install takes: for each Computer game copied, and for
// games already on the card
// A computer's game's box art and video as its sheet set them (sheetComputer): its own removed, or a file chosen in its
// place. Kept by the game's path, so a look through the folders again keeps them
const MINE = new Map();
function mineFor(x) {
	if (state.games.artOff.has(shelfOf(x))) return { no_cover: true, cover: null, no_video: true, video: null, details: null };
	const m = MINE.get(x.path);
	if (!m) return {};
	return { ...(m.art === "none" ? { no_cover: true, cover: null } : m.art ? { cover: m.art, replace_cover: true } : {}),
		...(m.vid === "none" ? { no_video: true, video: null } : m.vid ? { video: m.vid } : {}), ...(m.det ? { details: m.det } : {}) };
}
function artFor(x) {
	const d = state.games.art.dl.get(artKey(x, false));
	return { ...(d && d.path ? { cover: d.path, replace_cover: d.st === "regot" } : { cover: null, replace_cover: false }), video: d && d.video || null, details: d && d.details || null };
}
// The downloads kept are deleted: those not copied yet are to download again, and what was chosen of them with them
function artGone() {
	state.games.art.dl.clear();
	for (const [k, m] of MINE) {
		if (!m.got) continue;
		const n = { ...m };
		for (const w of m.got) { delete n[w]; delete n[w + "What"]; delete n[w + "Data"]; }
		delete n.got;
		if (n.art || n.vid || n.det) MINE.set(k, n); else MINE.delete(k);
	}
}
$("dl-art").addEventListener("change", (e) => { state.games.art.on = e.target.checked; renderDl(); });
$("dl-go").addEventListener("click", dlRun);
$("dl-stop").addEventListener("click", () => { state.games.art.stop = true; });
$("dl-pane").addEventListener("click", (e) => {
	const a = state.games.art;
	const how = e.target.closest("[data-how]");
	if (how && !a.running) { a.how = how.dataset.how; return renderDl(); }
	const k = e.target.closest("[data-kept]");
	if (!k) return;
	if (k.dataset.kept === "ask") a.ask = true;
	else if (k.dataset.kept === "no") a.ask = false;
	else if (k.dataset.kept === "yes") {
		a.ask = false;
		invoke("art_forget").then(() => {
			// downloads not yet copied go with them
			artGone();
			a.said = tr("Deleted the downloads.");
			artKept();
			render();
		}, (err) => { a.said = sentence(String(err)); a.bad = true; renderDl(); });
	}
	renderDl();
});

function cardArtList() {
	const g = state.games;
	if (!gamesCard() || !g.cardGames) return [];
	const out = [];
	for (const x of g.cardGames) {
		const d = g.art.dl.get(artKey(x, true));
		if (d && d.path) out.push({ folder: x.folder, file: x.file, name: x.name, cover: d.path, replace: d.st === "regot" });
	}
	return out;
}
function artCopied() {
	const g = state.games;
	return picked().filter((p) => p.game.card !== "same" && artFor(p.game).cover).length;
}

// ---- Delete, for the games selected on Card ---------------------------------

// The card's games selected, as shown
function cardPicked() {
	const g = state.games;
	return cardMatching().filter((x) => g.cardOn.has(ckey(x)));
}
function renderDelete() {
	const g = state.games, card = gamesCard(), b = $("ct-del");
	b.hidden = g.view !== "card" || !card || $("gt-tools").hidden;
	if (b.hidden) return;
	if (state.av.kind === "audio") return renderAvDelete();
	const n = cardPicked().length;
	b.disabled = !n || card.locked;
	b.textContent = tr("Delete") + (n ? " · " + n.toLocaleString() : "");
	b.title = card.locked ? tr("The card is locked.") : n ? tr("Delete the selected games from the card, with their box art, videos and saves.") : tr("Select the games to delete.");
}
$("ct-del").addEventListener("click", () => state.av.kind === "audio" ? avDelAsk() : delAsk(cardPicked()));

// ---- SD card changes wait for Save to Card ---------------------------------
//
// Nothing on the card changes before Save to Card: each change is a line for
// Review and the call that makes it ([command, its arguments]), made in order
// before the copy (begin). Audio and Video's moves, renames and deletes are
// kept apart (addfiles.js) and made first (window.cardOpsRun). Every change is
// in the SD card list's one undo history (addfiles.js, window.cardRecord):
// Undo, Redo, ⌘Z and Reset take games' changes back as they do the others
const cardStage = [];
// a change to the SD card, as one step of that history
function cardChange(label, fn) {
	if (window.cardRecord) window.cardRecord(lower(label), fn);
	else fn();
	render();
}
function stageCard(line, call, key, bytes) {
	cardChange(line, () => cardStage.push({ line, call, key, /* (what a deletion frees) */ bytes }));
}
// As stageCard, taking the place of the change waiting under the same key
// (a game's file compressed, then replaced: only the last is made)
function stageOnce(line, call, key) {
	cardChange(line, () => {
		for (let i = cardStage.length - 1; i >= 0; i--) if (cardStage[i].key === key) cardStage.splice(i, 1);
		cardStage.push({ line, call, key });
	});
}
// A card game's changes waiting for Save to Card, in the order made
function stagedFor(x) {
	return cardStage.filter((c) => c.call[1] && c.call[1].folder === x.folder && c.call[1].file === x.file);
}
// The change waiting under `key` taken out (a setting put back as the card has it)
function unstage(line, key) {
	if (!cardStage.some((c) => c.key === key)) return;
	cardChange(line, () => { for (let i = cardStage.length - 1; i >= 0; i--) if (cardStage[i].key === key) cardStage.splice(i, 1); });
}
// What the card says of a game (card_game_info) with its settings, name and
// details waiting for Save to Card laid over it; the card's own in .base
function infoWaiting(x, info) {
	if (!info.record) return info;
	const r = { ...info.record }, hand = { ...info.hand };
	for (const c of stagedFor(x)) {
		const [cmd, a] = c.call;
		if (cmd === "card_title") r.user_title = a.name.trim().replace(/\s+/g, " ") || null;
		else if (cmd === "card_details") r.details = { ...(r.details || {}), ...a.details };
		else if (cmd === "card_set") {
			const { what, value } = a.change;
			if (what === "favorite") r.favorite = value;
			else if (what === "rumble") r.rumble = value || null;
			else if (what === "pak") r.pak = value || null;
			else if (what === "reset_buttons") r.own_buttons = false;
			else if (what === "clear_plays") r.sessions = [];
			else if (what === "core") { hand.core = value; hand.core_differs = false; }
		}
	}
	return { ...info, record: r, hand, base: info.base || info };
}
// a card game's waiting changes: deleted ones leave the list, renamed ones show their new name;
// `was`, each renamed game's name on the card, kept through undo and redo (the list shows it again)
const cardWait = { del: new Set(), ren: new Map(), to: new Map(), was: new Map() };
const cardGone = (x) => cardWait.del.has(ckey(x));
// the waiting game changes, for the undo history: kept and put back whole
// (and whether the sound fix found was turned down: the waiting changes' Revert, addfiles.js)
function cardWaitSnap() {
	return { s: cardStage.map((x) => ({ ...x })), del: [...cardWait.del], ren: [...cardWait.ren], to: [...cardWait.to], noSound: !!(state.soundFix && state.soundFix.no) };
}
function cardWaitLoad(o) {
	cardStage.splice(0, cardStage.length, ...o.s.map((x) => ({ ...x })));
	cardWait.del = new Set(o.del);
	cardWait.ren = new Map(o.ren);
	cardWait.to = new Map(o.to);
	if (state.soundFix) state.soundFix.no = !!o.noSound;
	for (const x of state.games.cardGames || []) {
		const key = ckey(x);
		if (cardWait.to.has(key)) x.name = cardWait.to.get(key);
		else if (cardWait.was.has(key)) x.name = cardWait.was.get(key);
	}
	render();
}
// The card's videos whose sound waits to be fixed (soundFixFor): their Review line
function soundWaits() {
	const sf = state.soundFix, card = gamesCard();
	return sf && sf.over && !sf.no && sf.needs && sf.needs.length && card && sf.card === card.id ? sf : null;
}
function soundLine() {
	const sf = soundWaits();
	return sf ? trn(sf.needs.length, "Fix the sound of {needs} video", "Fix the sound of {needs} videos", { needs: sf.needs.length.toLocaleString() }) : null;
}
async function cardStageRun() {
	// (how many, for the finished page)
	const sf = soundWaits();
	state.cardChangesMade = cardStage.length + (window.cardOpsCount ? window.cardOpsCount() : 0) + (sf ? 1 : 0);
	if (sf) {
		const r = await invoke("card_sound_fix", { cardRoot: sf.root, videos: sf.needs });
		if (r.failed.length) throw new Error(r.failed.map(([p, err]) => p.split("/").pop() + ": " + err).join("; "));
		sf.needs = [];
		sf.fixed = r.fixed;
	}
	state.cardLeft = 0;
	if (window.cardOpsRun) await window.cardOpsRun();
	// a game's file renamed by one change (a rename, Compress, Replace): the changes after it name the new one
	const moved = new Map();
	while (cardStage.length) {
		const [cmd, args] = cardStage[0].call;
		const was = args.folder != null && args.file != null ? args.folder + "\n" + args.file : null;
		const now = was && moved.has(was) ? { ...args, file: moved.get(was) } : args;
		const r = await invoke(cmd, now);
		if (was && r && r.new_file && r.new_file !== now.file) moved.set(was, r.new_file);
		// (Delete and Rename count in done, Compress and Replace in their answer)
		const left = r ? (r.done && typeof r.done === "object" ? r.done.failed : r.failed) : 0;
		if (typeof left === "number") state.cardLeft += left;
		cardStage.shift();
	}
	cardWait.del.clear();
	cardWait.ren.clear();
	cardWait.to.clear();
	cardWait.was.clear();
	state.games.cardAsk++;
	// (the card's audio and video read again)
	state.av.cardFor = null;
}

// Problems: what is wrong with a card game, found exactly (cardprob.rs): a
// sheet naming a file that isn't on the card
// (a ScummVM game is its folder, copied whole: never checked for problems)
const hasProb = (x) => x.tag !== "SCUMMVM" && !!(x.missing && x.missing.length);
function probText(x) {
	const sh = "." + x.file.split(".").pop().toLowerCase(), names = x.missing.map((n) => n.split("/").pop());
	return trn(names.length, "{names}, named in the {sh}, is not on the card.", "{names2} files named in the {sh} are not on the card: {names3}.", { names: names[0], sh, names2: names.length, names3: names.join(", ") });
}
function renderProbs() {
	const g = state.games, card = gamesCard(), b = $("ct-probs");
	const n = (g.cardGames || []).filter(hasProb).length;
	b.hidden = g.view !== "card" || !card || $("gt-tools").hidden || !n;
	if (b.hidden) return;
	b.textContent = tr("⚠ Problems") + " · " + n.toLocaleString();
	b.setAttribute("aria-pressed", String(!!g.probs));
	b.title = g.probs ? tr("Show every game.") : tr("Show only games with a problem.");
}
$("ct-probs").addEventListener("click", () => { state.games.probs = !state.games.probs; render(); });
// The problem, how it's fixed, and the fix: in a box by the row's ⚠, and
// at the top of the game's sheet. `done`: after a file is added
function probParts(x, said, done) {
	const choose = h("button", { type: "button", class: "go", text: tr("Choose the File…"), title: (isMac ? tr("Choose {pop} on this Mac. It's copied to the card under that name and checked.", { pop: x.missing[0].split("/").pop() }) : tr("Choose {pop} on this computer. It's copied to the card under that name and checked.", { pop: x.missing[0].split("/").pop() })) });
	choose.onclick = async () => {
		const name = x.missing[0];
		const path = await invoke("pick_missing_file", { name }).catch((e) => { said.className = "s-said bad"; said.textContent = sentence(String(e)); });
		if (!path) return;
		// (copied to the card, under the name the sheet gives it, and checked, at Save to Card)
		const card = gamesCard().id, { folder, file } = x;
		stageCard(tr("Add “{pop}” to “{name}”", { pop: name.split("/").pop(), name: x.name }), ["card_add_missing", { card, folder, file, name }]);
		x.missing = x.missing.filter((n) => n !== name);
		done(tr("{pop} is added at {SAVE}.", { pop: name.split("/").pop(), SAVE }));
	};
	const replace = h("button", { type: "button", text: tr("Replace the game…"), title: (isMac ? tr("Replace the game with a complete copy from this Mac.") : tr("Replace the game with a complete copy from this computer.")) });
	const where = " " + (isMac ? tr("on this Mac") : tr("on this computer"));
	return { text: probText(x), how: (x.missing.length > 1 ? tr("Choose each missing file{where}, one at a time, or replace the game with a complete copy.", { where }) : tr("Choose the missing file{where}, or replace the game with a complete copy.", { where })), choose, replace };
}
function probBox(anchor, x) {
	const box = $("prob-box"), said = h("span", { class: "s-said", role: "status" });
	const draw = (msg) => {
		const p = probParts(x, said, (m) => { render(); if (hasProb(x)) draw(m); else { sayText(said, m); box.replaceChildren(h("p", null, said), h("div", { class: "pb-go" }, close())); } });
		p.replace.onclick = () => { popClose(); sheet.then = "replace"; openSheetFor(true, x.id); };
		said.textContent = msg || "";
		box.replaceChildren(h("div", { class: "pb-h", text: "⚠ " + x.name }), h("p", null, p.text), h("div", { class: "pb-k", text: tr("How to fix it") }), h("p", null, p.how),
			h("p", null, said), h("div", { class: "pb-go" }, close(), p.replace, p.choose));
	};
	const close = () => h("button", { type: "button", text: tr("Close"), onclick: popClose });
	draw();
	popOpen("prob-box", anchor);
}
$("ct-body").addEventListener("click", (e) => {
	const b = e.target.closest("[data-prob]");
	if (!b) return;
	e.stopPropagation();
	const x = cardShown().find((y) => String(y.id) === b.dataset.prob);
	if (x) probBox(b, x);
}, true);
// In the sheet
function sheetProb(x) {
	if (!hasProb(x)) return null;
	const said = h("span", { class: "s-said", role: "status" });
	const p = probParts(x, said, (m) => { sheet.said = m; sheetDraw(); });
	p.replace.onclick = () => $("sheet").querySelector('.s-ico[data-i="replace"]')?.click();
	return h("div", { class: "s-prob" }, h("b", null, tr("⚠ Problem") + " "), p.text,
		h("div", { class: "s-prob-how" }, h("b", null, tr("How to fix it") + " "), p.how),
		h("div", { class: "s-prob-go" }, said, p.replace, p.choose));
}
$("ct-body").addEventListener("keydown", (e) => {
	if ((e.key === "Delete" || e.key === "Backspace") && !$("ct-del").disabled && !$("ct-del").hidden) {
		e.preventDefault();
		delAsk(cardPicked());
	}
});

const del = { list: [], stop: false, running: false };
function delClose() {
	if (del.running) return;
	$("del-veil").hidden = true;
	$("ct-body").focus({ preventScroll: true });
}
// The games to delete, what goes with them, and Delete
function delAsk(list) {
	const card = gamesCard();
	if (!list.length || !card) return;
	// (no question: it waits for Save to Card, in the SD card list's undo history)
	const what = trn(list.length, "“{name}”", "{list} games", { name: list[0].name, list: list.length.toLocaleString() });
	cardChange(tr("Delete {what}", { what }), () => { for (const x of list) delStage(card.id, x); });
	if (window.cardToast) window.cardToast(tr("{what} will be deleted", { what }));
}
document.addEventListener("keydown", (e) => {
	if (e.key !== "Escape" || $("del-veil").hidden) return;
	e.stopImmediatePropagation();
	e.preventDefault();
	if (!del.running) delClose();
}, true);

// The games selected don't fit, said over the table. (No card, a locked
// one or another card: the Card step's note, the flow back there)
// What the deletions waiting for Save to Card free (they're made first, before copying), and the room there is then: every
// sum counts them, or someone who deleted games to make room would still be told the files don't fit
const cardFreed = () => window.zFreed ? window.zFreed() : 0;
function roomLeft(c) {
	if (!c) return null;
	if (gamesFirst()) return gamesRoom(c).bytes;
	return c.free_bytes == null ? null : c.free_bytes + cardFreed();
}
const freeSaid = (n) => (!gamesFirst() && cardFreed() ? tr("{size} free after deletions", { size: size(n) }) : tr("{size} free", { size: size(n) }));
// Whether anything added can be compressed: the step Advanced would have
function canCompress() {
	return (state.action === "games" || gamesFirst()) && compressible();
}
// (Easy's own sum, as its footer says it: it never said they don't fit until Review)
function easyOver() {
	const free = roomLeft(selected());
	easyOver.free = free;
	return free != null && basicBytes() > free;
}
for (const b of document.querySelectorAll(".gt-view [data-view]")) {
	b.addEventListener("click", () => {
		state.games.view = b.dataset.view;
		render();
	});
}
for (const b of document.querySelectorAll(".gt-sort[data-csort]")) {
	b.addEventListener("click", () => sortClick(state.games.cardSort, b.dataset.csort, ["size", "added", "media", "saves"]));
}

// ---- a game's info sheet ----------------------------------------------------

// An element: its tag, its attributes (class, text, on<event>), its children
// ---- one look for a button at work (the user, 2026-12-21): the same spinner and a word on what it's doing; both labels
// stacked in one cell, so the button keeps the wider of its two widths and nothing beside it moves
function busyButton(attrs, idle, working) {
	return h("button", { type: "button", ...attrs, class: ((attrs && attrs.class) || "") + " bz" },
		h("span", { class: "bz-a", text: idle }), h("span", { class: "bz-b", "aria-hidden": "true" }, h("i", { class: "spin" }), working));
}
function busySet(b, on) {
	b.setAttribute("aria-busy", String(on));
	b.disabled = on;
	b.querySelector(".bz-a").setAttribute("aria-hidden", String(on));
	b.querySelector(".bz-b").setAttribute("aria-hidden", String(!on));
	return b;
}
function h(tag, attrs, ...kids) {
	const e = document.createElement(tag);
	for (const [k, v] of Object.entries(attrs || {})) {
		if (v == null || v === false) continue;
		if (k === "class") e.className = v;
		else if (k === "text") sayText(e, v);
		else if (k.startsWith("on")) e.addEventListener(k.slice(2), v);
		// (through the element's style: the app's security policy drops a style attribute set as one)
		else if (k === "style") e.style.cssText = v;
		else e.setAttribute(k, v === true ? "" : plainSave(v));
	}
	for (const c of kids.flat()) if (c != null && c !== false) { if (hasMarks(c)) e.append(...chipped(c)); else e.append(c); }
	return e;
}

const sheet = { list: [], at: 0, card: false, info: null, ask: 0, urls: [] };
const dateText = (secs, year) => secs == null ? "—" : new Date(secs * 1000).toLocaleDateString("en-US", year === false
	? { month: "short", day: "numeric" } : { month: "short", day: "numeric", year: "numeric" });
const minutes = (s) => s < 60 ? tr("under a minute") : s < 3600 ? tr("{round} min", { round: Math.round(s / 60) }) : tr("{hours} h", { hours: (s / 3600).toFixed(1).replace(/\.0$/, "") });

// The info sheet of the game `at` of `list` (the rows shown): the card's
// games or the computer's
function sheetOpen(list, at, card) {
	// over the page: a pane open on it closes (its ⓘ's click stops short of
	// the page's own, which closes them)
	popClose();
	Object.assign(sheet, { list, at, card });
	$("sheet-veil").hidden = false;
	sheetDraw();
	$("sheet").querySelector(".s-close").focus({ preventScroll: true });
}
// `x`'s drawn again, if it is still the one shown (a download may end after the pane is closed or on another game)
function sheetAgain(x) {
	if (!$("sheet-veil").hidden && sheet.list[sheet.at] === x) sheetDraw();
}
function sheetClose() {
	closeUpShut();
	$("sheet-veil").hidden = true;
	sheetFree();
	$("sheet").replaceChildren();
}
function sheetFree() {
	sheet.ask++;
	sheetStop();
	for (const u of sheet.urls) URL.revokeObjectURL(u);
	sheet.urls = [];
}
function sheetStep(by) {
	const to = sheet.at + by;
	if (to < 0 || to >= sheet.list.length) return;
	sheet.at = to;
	sheetDraw();
}

// Bytes from a command as a URL the page may show: a data: URL for a
// picture, a blob: one for a video
async function bytesUrl(cmd, args, type) {
	let b = await invoke(cmd, args);
	if (!(b instanceof ArrayBuffer)) b = new Uint8Array(b).buffer;
	const blob = new Blob([b], { type });
	if (type.startsWith("video/")) { const u = URL.createObjectURL(blob); sheet.urls.push(u); return u; }
	return new Promise((ok) => { const r = new FileReader(); r.onload = () => ok(r.result); r.readAsDataURL(blob); });
}

// A picture box: box art, or a video, read by `load` (a URL), or none.
// One there: a click (or Return) opens its close-up, `open` given its URL;
// the video a still of its start, played in the close-up. None: `links`,
// what puts one there, in its empty box
function picBox(name, has, video, load, open, links) {
	const box = h("div", { class: "s-pic-box" + (has ? "" : " empty") }, h("span", { class: "s-none", text: has ? tr("Loading…") : tr("No {name}", { name: trLow(name) }) }));
	// a video this computer can't play: said in its box, which is no longer a ▶ with a close-up to open (the ▶ sat on
	// the words, and the close-up showed nothing)
	let dead = false;
	const cant = () => {
		dead = true;
		box.replaceChildren(h("span", { class: "s-none", text: tr("Cannot be played") }));
		box.classList.add("s-pic-still");
		box.classList.remove("s-pic-open");
		box.removeAttribute("tabindex"); box.removeAttribute("role"); box.removeAttribute("aria-label"); box.removeAttribute("title");
	};
	if (has) load().then((u) => {
		box.replaceChildren(video
			? h("video", { src: u + "#t=0.1", muted: true, preload: "metadata", playsinline: true, tabindex: -1, onerror: cant })
			: h("img", { src: u, alt: "" }));
		if (!open || dead) return;
		box.classList.add("s-pic-open");
		if (video) box.classList.add("s-pic-vid");
		box.tabIndex = 0;
		box.setAttribute("role", "button");
		box.setAttribute("aria-label", tr("{name}: close-up", { name }));
		box.title = tr("{name}: click for a close-up and its options", { name });
		box.addEventListener("click", () => { if (!dead) open(u); });
		box.addEventListener("keydown", (e) => { if (!dead && (e.key === "Enter" || e.key === " ")) { e.preventDefault(); open(u); } });
	}, () => box.replaceChildren(h("span", { class: "s-none", text: tr("Cannot be read") })));
	else if (links && links.length) box.append(h("div", { class: "s-pic-acts" }, links));
	return h("figure", { class: "s-pic" + (video ? "" : " tall") }, box, h("figcaption", { text: name + (has ? " · " + size(has) : "") }));
}

// A picture or video close up, over the sheet: its size and where it is on
// the card, what can be done with it (Delete asking first, in place of the
// others), and full screen. Esc leaves full screen, then the close-up
const closeUp = { el: null, full: null };
function closeUpShut() {
	closeUp.full?.remove();
	closeUp.el?.remove();
	closeUp.full = closeUp.el = null;
}
const FS_ICON = ['<path d="M2 6V2h4M10 2h4v4M14 10v4h-4M6 14H2v-4"', '<path d="M6 2v4H2M14 6h-4V2M10 14v-4h4M2 10h4v4"'];
function fsButton(out, run) {
	const b = h("button", { type: "button", class: "cu-fs", title: out ? tr("Exit full screen (Esc)") : tr("Full screen"), "aria-label": out ? tr("Exit full screen") : tr("Full screen"),
		onclick: (e) => { e.stopPropagation(); run(); } });
	b.innerHTML = "<svg viewBox=\"0 0 16 16\" aria-hidden=\"true\">" + FS_ICON[out ? 1 : 0] + " fill=\"none\" stroke=\"currentColor\" stroke-width=\"1.6\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>" + "</svg>";
	return b;
}
// `o`: title, bytes, where (on the card), url, video, acts ([text, run(said),
// warn, the question asked first]), note
function closeUpOpen(o) {
	closeUpShut();
	const media = () => o.video ? h("video", { src: o.url, controls: true, loop: true, autoplay: true, playsinline: true }) : h("img", { src: o.url, alt: "" });
	const full = () => {
		closeUp.full = h("div", { class: "cu-full", role: "dialog", "aria-label": tr("{title}, full screen", { title: o.title }),
			onclick: (e) => { if (!e.target.closest("video")) { closeUp.full.remove(); closeUp.full = null; } } },
			media(), fsButton(true, () => { closeUp.full.remove(); closeUp.full = null; }));
		document.body.append(closeUp.full);
		closeUp.full.querySelector(".cu-fs").focus({ preventScroll: true });
	};
	const said = h("p", { class: "s-said cu-said", role: "status", text: o.note || "" });
	const row = h("div", { class: "cu-acts" });
	const link = (text, onclick, warn) => h("button", { type: "button", class: "link" + (warn ? " warn" : ""), text, onclick });
	const go = (run) => { closeUp.el.querySelectorAll(".cu-acts button, .cu-said button").forEach((b) => { b.disabled = true; }); run(said); };
	for (const [text, run, warn, ask] of (o.acts || []).filter(Boolean)) row.append(link(text, () => {
		if (!ask) return go(run);
		row.hidden = true;
		said.className = "s-said cu-said";
		said.replaceChildren(ask + " ", link(text, () => go(run), true), " ", link(tr("Cancel"), () => { said.textContent = o.note || ""; row.hidden = false; }));
	}, warn));
	const card = h("div", { class: "cu-card", role: "dialog", "aria-label": o.title },
		h("div", { class: "cu-top" }, h("b", { text: o.title }), o.bytes ? h("span", { text: size(o.bytes) }) : null,
			link(tr("Close"), closeUpShut)),
		h("div", { class: "cu-big" }, media(), fsButton(false, full)),
		o.where ? h("div", { class: "cu-where", text: o.where }) : null,
		row.childElementCount ? row : null, said);
	closeUp.el = h("div", { class: "cu-veil", onclick: (e) => { if (e.target === closeUp.el) closeUpShut(); } }, card);
	document.body.append(closeUp.el);
	card.querySelector(".cu-top .link").focus({ preventScroll: true });
}

// What the sheet can do with the game: icons under its pictures, each
// opening its own pane over the sheet (sheetPane); Delete set apart
const CHECKABLE = new Set(["hive", "chd", "m3u"]);
const isMac = /Mac/.test(navigator.userAgent);
const ICONS = {
	ren: [tr("Rename. Its box art, video, saves, states, achievements and settings on the handheld follow it."), '<path d="M4 14.5V16h1.5l8.4-8.4-1.5-1.5L4 14.5Zm11.2-7.8a.6.6 0 0 0 0-.9l-1-1a.6.6 0 0 0-.9 0l-.8.8 1.9 1.9.8-.8Z"/>'],
	compress: [tr("Compress, to .chd or a Beehive pack. Shows the space it frees first."), '<path d="M7 3v4H3m10-4v4h4M7 17v-4H3m10 4v-4h4" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>'],
	replace: [tr("Replace the game file with another version. Its box art, video and saves stay with it."), '<path d="M15.5 8A6 6 0 0 0 4.6 6.3M4.5 12a6 6 0 0 0 10.9 1.7M4.4 3.5v3h3m8.2 10v-3h-3" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>'],
	backup: [(isMac ? tr("Copy to this Mac: the game, box art, video, achievements and saves, to a folder you choose.") : tr("Copy to this computer: the game, box art, video, achievements and saves, to a folder you choose.")), '<path d="M10 3.5v8m-3.2-3.2L10 11.5l3.2-3.2M4 13v3h12v-3" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>'],
	finder: [isMac ? tr("Show in Finder.") : tr("Show in its folder."), '<path d="M3 5.5h5l1.5 1.5H17v8.5H3z" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linejoin="round"/><circle cx="10" cy="11.3" r="2" fill="none" stroke="currentColor" stroke-width="1.3"/>'],
	del: [tr("Delete from the card, with its box art, video, achievements, saves and states, as the handheld's Delete Game."), '<path d="M5.5 5.5l9 9m0-9-9 9" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/>'],
};
function icon(id, onclick, label) {
	const b = h("button", { type: "button", class: "s-ico" + (label ? " s-ico-l" : ""), "data-i": id, title: ICONS[id][0], "aria-label": ICONS[id][0], onclick });
	b.innerHTML = '<svg viewBox="0 0 20 20" aria-hidden="true">' + ICONS[id][1] + "</svg>";
	if (label) b.append(label);
	return b;
}
// The game's icons, under its name in the sheet's head: apart from its
// pictures, which have their own
function headActs(acts) {
	acts.classList.add("s-head-acts");
	$("sheet").querySelector(".s-head > div").append(acts);
}
function sheetActs(card, path, ext, x, info) {
	const ask = sheet.ask;
	const said = h("p", { class: "s-said s-msg", role: "status", text: sheet.said || "" });
	sheet.said = "";
	const show = () => invoke("show_game", { card, path }).catch((e) => { said.className = "s-said s-msg bad"; said.textContent = sentence(String(e)); });
	if (!(card && x && info)) return h("div", { class: "s-acts" }, h("div", { class: "s-icons" }, icon("finder", show, isMac ? tr("Show in Finder") : tr("Show in folder"))), said);
	const comp = icon("compress", null);
	comp.hidden = true;
	invoke("card_compress_offer", { card, tag: x.tag, folder: x.folder, file: x.file }).then((o) => {
		if (ask !== sheet.ask || !o.makes.length) return;
		comp.hidden = false;
		comp.onclick = () => sheetPane(tr("Compress"), x, sheetCompress(x, info, o));
	}, () => {});
	const row = h("div", { class: "s-icons" },
		icon("ren", () => sheetPane(tr("Rename"), x, sheetRenameAsk(x))),
		comp,
		/\.m3u$/i.test(x.file) ? null : icon("replace", () => sheetPane(tr("Replace the game file"), x, sheetReplace(x, info))),
		icon("backup", () => sheetPane(isMac ? tr("Copy to this Mac") : tr("Copy to this computer"), x, sheetBackup(x, info))),
		icon("finder", show),
		h("span", { class: "s-gap" }),
		// (no question: it waits for Save to Card, with Undo)
		icon("del", () => sheetDelete(x)));
	// Replace asked for from a problem's box
	if (sheet.then === "replace") {
		sheet.then = null;
		queueMicrotask(() => row.querySelector('[data-i="replace"]')?.click());
	}
	return h("div", { class: "s-acts" }, row, said);
}

// Check: a facts row for a .hive or .chd (or a .m3u of them), read whole
// and every hash compared, as Beehive's Check does
function checkFact(card, path, ext) {
	ext = (ext || "").replace(/^\./, "");
	if (!CHECKABLE.has(ext)) return null;
	const ask = sheet.ask;
	const say = h("span", { text: tr("Not checked yet") });
	const go = h("button", { type: "button", class: "link", text: tr("Check now"), title: tr("Reads the whole file and compares every hash, as Beehive's Check does."), onclick: () => {
		go.hidden = true;
		say.className = "";
		say.textContent = tr("Checking…");
		invoke("game_check", { card, path }).then((r) => {
			if (ask !== sheet.ask) return;
			say.textContent = (r.tracks ? (r.tracks === 1 ? (r.codec ? tr("No damage found: {tracks} track, {codec}.", { tracks: r.tracks.toLocaleString(), codec: r.codec }) : tr("No damage found: {tracks} track.", { tracks: r.tracks.toLocaleString() })) : (r.codec ? tr("No damage found: {tracks} tracks, {codec}.", { tracks: r.tracks.toLocaleString(), codec: r.codec }) : tr("No damage found: {tracks} tracks.", { tracks: r.tracks.toLocaleString() }))) : tr("No damage found."));
		}, (e) => {
			if (ask !== sheet.ask) return;
			say.className = "bad";
			say.textContent = tr("Damaged: {sentence}", { sentence: sentence(String(e)) });
		}).finally(() => { go.hidden = false; go.textContent = tr("Check again"); });
	} });
	return fact(tr("Check"), h("span", null, say, " · ", go));
}

// An action's own pane over the sheet: its title, the game's name, what it
// asks, then its buttons; Esc or × is its Cancel (none while it runs)
function sheetPane(title, x, row) {
	for (const p of $("sheet").querySelectorAll(".s-pane")) p.remove();
	row.classList.add("p-body");
	row.lastElementChild.classList.add("p-foot");
	const pane = h("div", { class: "s-pane", role: "dialog", "aria-label": title },
		h("div", { class: "p-head" }, h("h3", { text: title }), h("span", { class: "p-of", text: x.name }),
			h("button", { type: "button", class: "s-nav s-close", "aria-label": tr("Cancel"), title: tr("Cancel (Esc)"), onclick: () => paneEsc(pane) }, "×")),
		row);
	$("sheet").append(pane);
	const f = row.querySelector("input:not([disabled]), select:not([disabled])") || row.querySelector(".p-foot button:not([disabled])");
	if (f) { f.focus({ preventScroll: true }); if (f.select && f.type === "text") f.select(); }
	return pane;
}
function paneClose(el) {
	const p = el.closest(".s-pane");
	if (p) p.remove();
	const b = $("sheet").querySelector(".s-ico");
	if (b) b.focus({ preventScroll: true });
}
// (its Cancel, or Done once it's done; nothing while it runs)
function paneEsc(p) {
	const c = p.querySelector("[data-cancel]");
	if (c && !c.disabled) c.click();
}
function cancelBtn(text = tr("Cancel")) {
	const b = h("button", { type: "button", "data-cancel": "", text });
	b.onclick = () => paneClose(b);
	return b;
}

// Rename: the name it has, to change; Return renames
function sheetRenameAsk(x) {
	const ext = (x.file.match(/\.[^.\/]*$/) || [""])[0];
	const input = h("input", { type: "text", class: "p-in", value: x.name, spellcheck: "false", "aria-label": tr("New name") });
	const go = h("button", { type: "button", class: "go", text: tr("Rename"), onclick: () => sheetRename(x, input.value, row) });
	input.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); go.click(); } });
	const row = h("div", null,
		h("p", null, input, h("span", { class: "p-ext", text: ext })),
		h("p", { class: "s-note", text: tr("Its box art, video, saves, states, achievements and settings on the handheld are renamed with it, so they stay linked.") }),
		h("div", null, h("span", { class: "s-said", role: "status" }), cancelBtn(), go));
	return row;
}

// Compress: the formats the shelf takes with the space each frees, then
// the job, made on this computer, copied to the card and checked there
function sheetCompress(x, info, o) {
	const ask = sheet.ask;
	let make = o.makes.includes("chd") ? "chd" : o.makes[0];
	let preset = o.no_flac && state.games.preset === "archival" ? "high" : state.games.preset;
	const after = () => make === "chd" ? o.chd : o.hive[preset];
	const line = h("span");
	let measuring = o.makes.includes("hive");
	const draw = () => {
		const a = after();
		line.textContent = size(o.bytes) + " → ~ " + size(a) + (o.bytes > a ? " · " + tr("frees ~ {size}", { size: size(o.bytes - a) }) : "") + (measuring && make === "hive" ? " · measuring…" : "");
	};
	// The .hive sizes measured from the game's own music and data, as the
	// Computer list's Compress measures one
	if (measuring) invoke("card_compress_offer", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, measure: true })
		.then((m) => { o.hive = m.hive; o.no_flac = m.no_flac; }, () => {})
		.finally(() => { measuring = false; if (ask === sheet.ask) draw(); });
	const opts = h("div", { class: "s-bks" }, o.makes.map((m) => h("label", { class: "s-bk" },
		h("input", { type: "radio", name: "s-make", value: m, checked: m === make, onchange: () => { make = m; qual.hidden = m !== "hive"; draw(); } }), " " + MAKE_NAME[m])));
	const qual = h("label", { hidden: make !== "hive" }, tr("Music quality") + " ",
		h("select", { class: "s-name", style: "width:auto", onchange: (e) => { preset = e.target.value; draw(); } },
			QUALITY.filter((q) => !(o.no_flac && q.id === "archival")).map((q) => h("option", { value: q.id, text: q.name, selected: q.id === preset }))));
	const said = h("span", { class: "s-said", role: "status" });
	const cancel = cancelBtn();
	const go = h("button", { type: "button", class: "go", text: tr("Compress"), onclick: () => {
		// made at Save to Card, as every change to the card (a later Compress or Replace of the game takes its place)
		{
			const as = make === "hive" ? tr(".hive, {name} quality", { name: (QUALITY.find((q) => q.id === preset) || { name: preset }).name }) : "." + make;
			stageOnce(tr("Compress “{name}” to {as}", { name: x.name, as }), ["card_compress", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, make, preset }], "file\n" + ckey(x));
			if (window.cardToast) window.cardToast(tr("“{name}” compressed at {SAVE}", { name: x.name, SAVE }));
			sheet.said = tr("Compressed to {as} at {SAVE}.", { as, SAVE });
			return sheetDraw();
		}
		row.querySelectorAll("input, select, button").forEach((e) => { e.disabled = true; });
		const stop = h("button", { type: "button", class: "warn", text: tr("Stop"), onclick: () => { stop.disabled = true; invoke("card_compress_stop"); } });
		go.replaceWith(stop);
		said.className = "s-said";
		said.textContent = tr("Compressing…");
		const off = listen("compress-progress", (e) => {
			if (ask === sheet.ask) said.textContent = (e.payload.step === "make" ? tr("Compressing… {floor}%", { floor: Math.floor(e.payload.done * 100) }) : tr("Copying to the card and checking… {floor}%", { floor: Math.floor(e.payload.done * 100) }));
		});
		invoke("card_compress", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, make, preset }).then((r) => {
			if (r.new_file !== x.file) {
				x.path = x.path.slice(0, x.path.length - x.file.length) + r.new_file;
				x.file = r.new_file;
			}
			state.games.cardAsk++;
			render();
			if (ask !== sheet.ask) return;
			sheet.said = tr("Compressed: {size}", { size: size(r.before) }) + " → " + (r.before > r.after ? (r.failed ? trn(r.failed, "{size}, {size2} freed. {failed} old file could not be deleted.", "{size}, {size2} freed. {failed} old files could not be deleted.", { size: size(r.after), size2: size(r.before - r.after), failed: r.failed.toLocaleString() }) : tr("{size}, {size2} freed.", { size: size(r.after), size2: size(r.before - r.after) })) : (r.failed ? trn(r.failed, "{size}. {failed} old file could not be deleted.", "{size}. {failed} old files could not be deleted.", { size: size(r.after), failed: r.failed.toLocaleString() }) : size(r.after) + "."));
			sheetDraw();
		}, (e) => {
			if (ask !== sheet.ask) return;
			stop.replaceWith(go);
			row.querySelectorAll("input, select, button").forEach((el) => { el.disabled = false; });
			said.className = "s-said" + (/^Stopped/.test(String(e)) ? "" : " bad");
			said.textContent = sentence(String(e));
		}).finally(() => Promise.resolve(off).then((f) => f && f()));
	} });
	const row = h("div", { class: "s-ask s-backup" },
		opts, qual, h("p", null, line),
		h("p", { class: "s-note", text: (isMac ? tr("Made at {SAVE}, on this Mac, copied to the card and checked there. Only then are the old files deleted. Saves, states and box art stay with it.", { SAVE }) : tr("Made at {SAVE}, on this computer, copied to the card and checked there. Only then are the old files deleted. Saves, states and box art stay with it.", { SAVE })) }),
		h("div", null, said, cancel, go));
	draw();
	return row;
}

// Replace: a file chosen on this computer, what it would copy shown, then
// the copy, checked, and the old files deleted
function sheetReplace(x, info) {
	const ask = sheet.ask;
	const picked = h("span", { class: "s-note", text: tr("No file chosen.") });
	const cmp = h("div");
	const said = h("span", { class: "s-said", role: "status" });
	const cancel = cancelBtn();
	const args = { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, picked: null };
	const go = h("button", { type: "button", class: "go", text: tr("Replace"), disabled: true, onclick: () => {
		// made at Save to Card, as every change to the card (a later Compress or Replace of the game takes its place)
		{
			const name = args.picked.split(/[\\/]/).pop();
			stageOnce(tr("Replace “{name}” with “{name2}”", { name: x.name, name2: name }), ["card_replace", { ...args }], "file\n" + ckey(x));
			if (window.cardToast) window.cardToast(tr("“{name}” replaced at {SAVE}", { name: x.name, SAVE }));
			sheet.said = tr("Replaced with “{name}” at {SAVE}.", { name, SAVE });
			return sheetDraw();
		}
		row.querySelectorAll("button").forEach((e) => { e.disabled = true; });
		const stop = h("button", { type: "button", class: "warn", text: tr("Stop"), onclick: () => { stop.disabled = true; invoke("card_replace_stop"); } });
		go.replaceWith(stop);
		said.className = "s-said";
		said.textContent = tr("Copying to the card…");
		const off = listen("replace-progress", (e) => { if (ask === sheet.ask) said.textContent = tr("Copying to the card and checking… {floor}%", { floor: Math.floor(e.payload * 100) }); });
		invoke("card_replace", args).then((r) => {
			if (r.new_file !== x.file) {
				x.path = x.path.slice(0, x.path.length - x.file.length) + r.new_file;
				x.file = r.new_file;
			}
			state.games.cardAsk++;
			render();
			if (ask !== sheet.ask) return;
			sheet.said = (r.failed ? trn(r.failed, "Replaced. {failed} file could not be moved.", "Replaced. {failed} files could not be moved.", { failed: r.failed.toLocaleString() }) : tr("Replaced."));
			sheetDraw();
		}, (e) => {
			if (ask !== sheet.ask) return;
			stop.replaceWith(go);
			row.querySelectorAll("button").forEach((el) => { el.disabled = false; });
			said.className = "s-said" + (/^Stopped/.test(String(e)) ? "" : " bad");
			said.textContent = sentence(String(e));
		}).finally(() => Promise.resolve(off).then((f) => f && f()));
	} });
	const choose = h("button", { type: "button", text: tr("Choose a file…"), onclick: () => invoke("pick_replace_file", { tag: x.tag }).then((p) => {
		if (!p || ask !== sheet.ask) return;
		args.picked = p;
		picked.textContent = p.split(/[\\/]/).pop();
		go.disabled = true;
		cmp.replaceChildren();
		said.className = "s-said";
		said.textContent = "";
		return invoke("card_replace_preview", args).then((v) => {
			if (ask !== sheet.ask) return;
			cmp.replaceChildren(h("table", { class: "s-facts" },
				fact(tr("Now"), x.file + " · " + size(v.old_bytes)),
				fact(tr("New"), v.files.map((f) => f[0]).join(", ") + " · " + size(v.bytes))));
			go.disabled = false;
		}, (e) => { if (ask === sheet.ask) { said.className = "s-said bad"; said.textContent = sentence(String(e)); } });
	}) });
	const row = h("div", { class: "s-ask s-backup" },
		h("p", null, choose, " ", picked), cmp,
		h("p", { class: "s-note", text: tr("The new file takes this game's name, so its box art, video and saves stay with it. At {SAVE} it's copied to the card and checked before the old files are deleted.", { SAVE }) }),
		h("div", null, said, cancel, go));
	return row;
}

// Copy to Mac: what to copy and where, then the copy with its progress
function sheetBackup(x, info) {
	const ask = sheet.ask, saves = info.saves.length, sets = (info.set_bytes || 0) + (info.pack_bytes || 0);
	const filesBytes = info.files.reduce((n, f) => n + (f.bytes || 0), 0);
	const box = (k, label, bytes, on) => h("label", { class: "s-bk" }, h("input", { type: "checkbox", "data-k": k, checked: on, onchange: count }), " " + label + " · " + size(bytes));
	const kinds = h("div", { class: "s-bks" },
		box("game", tr("The game"), filesBytes, true),
		info.art ? box("art", tr("Box art"), info.art, true) : null,
		info.video ? box("video", tr("Video"), info.video, true) : null,
		sets ? box("cheevos", tr("Achievements"), sets, true) : null,
		saves ? box("saves", (trn(saves, "{saves} save", "{saves} saves", { saves: saves.toLocaleString() })), info.saves.reduce((n, v) => n + v.bytes, 0), true) : null);
	const where = h("span", { class: "s-mono", text: "…" });
	let dest = null;
	invoke("backup_folder").then((d) => { dest = d; where.textContent = d || tr("Choose a folder."); count(); });
	const choose = h("button", { type: "button", text: tr("Choose…"), onclick: () => invoke("pick_backup_folder").then((d) => { if (d) { dest = d; where.textContent = d; count(); } }) });
	const said = h("span", { class: "s-said", role: "status" });
	const cancel = cancelBtn();
	const what = () => Object.fromEntries(["game", "art", "video", "cheevos", "saves"].map((k) => [k, !!(kinds.querySelector(`[data-k=${k}]`) || {}).checked]));
	const go = h("button", { type: "button", class: "go", text: tr("Copy"), onclick: () => {
		row.querySelectorAll("input, button").forEach((e) => { e.disabled = true; });
		const stop = h("button", { type: "button", class: "warn", text: tr("Stop"), onclick: () => { stop.disabled = true; invoke("card_backup_stop"); } });
		go.replaceWith(stop);
		said.className = "s-said";
		said.textContent = tr("Copying…");
		const off = listen("backup-progress", (e) => { if (ask === sheet.ask && e.payload.total) said.textContent = tr("Copying… {floor}%", { floor: Math.floor(e.payload.done / e.payload.total * 100) }); });
		invoke("card_backup", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, name: x.name, own: !!x.own, what: what(), dest }).then((b) => {
			if (ask !== sheet.ask) return;
			stop.remove();
			cancel.textContent = tr("Done");
			cancel.disabled = false;
			said.replaceChildren(trn(b.files, "Copied {files} file, {size}, to {dir}.", "Copied {files} files, {size}, to {dir}.", { files: b.files.toLocaleString(), size: size(b.bytes), dir: b.dir }) + " ",
				h("button", { type: "button", class: "link", text: isMac ? tr("Show in Finder") : tr("Show in folder"), onclick: () => invoke("show_backup", { dir: b.dir }) }));
		}, (e) => {
			if (ask !== sheet.ask) return;
			stop.replaceWith(go);
			row.querySelectorAll("input, button").forEach((el) => { el.disabled = false; });
			count();
			said.className = "s-said" + (/^Stopped/.test(String(e)) ? "" : " bad");
			said.textContent = /^Stopped/.test(String(e)) ? tr("Stopped. Nothing was kept.") : sentence(String(e));
		}).finally(() => Promise.resolve(off).then((f) => f && f()));
	} });
	function count() {
		const w = what();
		if (go) go.disabled = !dest || !Object.values(w).some(Boolean);
	}
	const row = h("div", { class: "s-ask s-backup" },
		kinds,
		h("p", null, tr("To||place") + " ", where, " ", choose),
		h("p", { class: "s-note", text: tr("In a folder named after the game, at their paths on the card.") }),
		h("div", null, said, cancel, go));
	count();
	return row;
}

// The game renamed on the card, its sheet read again under its new name
function sheetRename(x, typed, row) {
	const ask = sheet.ask, was = x.name;
	{
		// (made at Save to Card; its file's new name read back then)
		const key = ckey(x), { tag, folder, file } = x, card = gamesCard().id, name = typed.trim();
		if (!cardWait.was.has(key)) cardWait.was.set(key, was);
		cardChange(tr("Rename “{was}” to “{name}”", { was, name }), () => {
			for (let i = cardStage.length - 1; i >= 0; i--) if (cardStage[i].key === key) cardStage.splice(i, 1);
			if (!cardWait.ren.has(key)) cardWait.ren.set(key, was);
			if (name !== cardWait.ren.get(key)) stageCard(tr("Rename “{get}” to “{name}”", { get: cardWait.ren.get(key), name }), ["card_rename", { card, tag, folder, file, name }], key);
			else cardWait.ren.delete(key);
			if (cardWait.ren.has(key)) cardWait.to.set(key, name); else cardWait.to.delete(key);
			x.name = name;
		});
		if (window.cardToast) window.cardToast(tr("Renamed to “{name}” at {SAVE}", { name, SAVE }));
		sheet.said = tr("Renamed at {SAVE}.", { SAVE });
		render();
		return sheetDraw();
	}
	let said = row.querySelector(".s-said");
	if (!said) row.append(" ", said = h("span", { class: "s-said", role: "status" }));
	said.className = "s-said";
	said.textContent = tr("Renaming…");
	row.querySelectorAll("button, input").forEach((e) => { e.disabled = true; });
	invoke("card_rename", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, name: typed }).then((r) => {
		const d = r.done;
		if (!r.shown) {
			x.path = x.path.slice(0, x.path.length - x.file.length) + r.new_file;
			x.file = r.new_file;
			x.name = r.new_name;
		}
		state.games.cardAsk++;
		render();
		if (ask !== sheet.ask) return;
		sheet.said = r.shown ? tr("Shown on the handheld as {typed}. Its file keeps its name.", { typed: typed.trim() })
			: (d.failed ? trn(d.failed, "Renamed {was}. {failed} file could not be renamed.", "Renamed {was}. {failed} files could not be renamed.", { was, failed: d.failed.toLocaleString() }) : tr("Renamed {was}.", { was }));
		sheetDraw();
	}, (e) => {
		if (ask !== sheet.ask) return;
		row.querySelectorAll("button, input").forEach((el) => { el.disabled = false; });
		said.className = "s-said bad";
		said.textContent = sentence(String(e));
		row.querySelector("input").focus();
	});
}

// A card game's delete, made at Save to Card; a rename waiting for it gives way
function delStage(card, x) {
	const key = ckey(x), g = state.games;
	// (its waiting changes go: a rename, its box art and video)
	for (let i = cardStage.length - 1; i >= 0; i--) if ([key, "art\n" + key, "video\n" + key].includes(cardStage[i].key)) cardStage.splice(i, 1);
	cardWait.ren.delete(key);
	cardWait.to.delete(key);
	cardWait.del.add(key);
	g.cardOn.delete(key);
	g.cardSel.delete(key);
	const { tag, folder, file } = x;
	stageCard(tr("Delete “{name}”", { name: x.name }), ["card_delete", { card, tag, folder, file }], key, x.bytes + (x.art || 0) + (x.video || 0));
}
// The game deleted from the card, then the next one's sheet, the card read again
function sheetDelete(x, said, row) {
	const ask = sheet.ask;
	{
		cardChange(tr("Delete “{name}”", { name: x.name }), () => delStage(gamesCard().id, x));
		if (window.cardToast) window.cardToast(tr("“{name}” deleted at {SAVE}", { name: x.name, SAVE }));
		sheet.list = sheet.list.filter((y) => y !== x);
		if (!sheet.list.length) return sheetClose();
		sheet.at = Math.min(sheet.at, sheet.list.length - 1);
		sheet.said = tr("{name} is deleted at {SAVE}.", { name: x.name, SAVE });
		return sheetDraw();
	}
	row.querySelectorAll("button").forEach((e) => { e.disabled = true; });
	said.className = "s-said";
	said.textContent = tr("Deleting…");
	invoke("card_delete", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file }).then((r) => {
		const d = r.done;
		const left = d.failed ? " " + trn(d.failed, "{failed} file could not be deleted.", "{failed} files could not be deleted.", { failed: d.failed.toLocaleString() }) : "";
		const text = tr("Deleted {name}: {size} freed.{left}", { name: x.name, size: size(d.bytes), left });
		state.games.cardAsk++;
		render();
		if (ask !== sheet.ask) return;
		sheet.list = sheet.list.filter((y) => y !== x);
		if (!sheet.list.length) return sheetClose();
		sheet.at = Math.min(sheet.at, sheet.list.length - 1);
		sheet.said = text;
		sheetDraw();
	}, (e) => {
		if (ask !== sheet.ask) return;
		row.querySelectorAll("button").forEach((el) => { el.disabled = false; });
		said.className = "s-said bad";
		said.textContent = sentence(String(e));
	});
}

// The game's music (a .hive's tracks, a .chd's CD audio): a list, each
// track played by its ▶ or a double-click, and a small player under the
// sheet that goes on to the next track (Space plays or pauses)
function sheetMusic(body, card, path, ext) {
	ext = (ext || "").replace(/^\./, "");
	const ask = sheet.ask, at = h("div");
	body.append(at);
	if (ext !== "hive" && ext !== "chd") return;
	invoke("game_tracks", { card, path }).then((list) => {
		if (ask !== sheet.ask || !list.length) return;
		const total = list.reduce((n, t) => n + t[1], 0);
		sm.list = list.map(([number, secs]) => ({ hive: path, number, secs }));
		sm.rows = list.map(([n, secs], i) => {
			const b = h("button", { type: "button", class: "s-play", "aria-label": tr("Play track {n}", { n }), title: tr("Play this track."), text: "▶", onclick: () => smToggle(i) });
			return h("tr", { class: "s-track", ondblclick: () => smPlay(i, 0) },
				h("td", null, b), h("td", { class: "num", text: String(n) }), h("td", { text: tr("Track {n}", { n }) }), h("td", { class: "num", text: clock(secs) }));
		});
		at.replaceChildren(sec(tr("Music ({list})", { list: list.length }), false, h("table", { class: "s-parts s-tracks" },
			h("tr", null, h("th"), h("th", { class: "num", text: "#" }), h("th", { text: tr("Track") }), h("th", { class: "num", text: tr("Length") })), sm.rows),
			h("span", null, tr("{clock} in all", { clock: clock(total) }), ext === "hive" ? [" · ", musicSave(card, path)] : null)));
		$("sheet").append(smBar());
		smDraw();
	}, () => {});
	sheetInside(body, card, path, ext);
}

// Save all to Mac: the game's music into a new folder where Copy to Mac
// puts games, as Beehive saves a playlist's (game_save_music)
function musicSave(card, path) {
	const ask = sheet.ask, x = sheet.list[sheet.at];
	const b = busyButton({ class: "link", title: tr("Save every track into a new folder, with a playlist, as stored: Ogg Vorbis or FLAC.") }, (isMac ? tr("Save all to Mac") : tr("Save all to computer")), tr("Saving…"));
	b.onclick = (e) => {
		e.preventDefault();
		busySet(b, true);
		invoke("backup_folder").then((dest) => invoke("game_save_music", { card, path, game: x.name, dest })).then((dir) => {
			if (ask !== sheet.ask) return;
			b.replaceWith(h("span", null, tr("Saved.") + " ", h("button", { type: "button", class: "link", text: isMac ? tr("Show in Finder") : tr("Show in its folder"), onclick: (e) => { e.preventDefault(); invoke("show_backup", { dir }); } })));
		}, (err) => { if (ask !== sheet.ask) return; busySet(b, false); b.classList.remove("bz"); b.textContent = sentence(String(err)); b.classList.add("bad"); });
	};
	return b;
}

// Files inside a .hive, as Beehive's info lists them, read when opened
function sheetInside(body, card, path, ext) {
	if (ext !== "hive") return;
	const ask = sheet.ask, at = h("div", null, h("p", { class: "s-note", text: tr("Reading…") }));
	const s = sec(tr("Files inside"), false, at);
	let read = false;
	s.addEventListener("toggle", () => {
		if (!s.open || read) return;
		read = true;
		invoke("game_parts", { card, path }).then((parts) => {
			if (ask !== sheet.ask) return;
			s.querySelector("summary").firstChild.textContent = tr("Files inside ({parts})", { parts: parts.length });
			at.replaceChildren(h("table", { class: "s-parts" },
				h("tr", null, h("th"), h("th", { text: tr("Stored as") }), h("th", { class: "num", text: tr("Size") }), h("th", { class: "num", text: tr("Uncompressed") })),
				parts.map((p) => h("tr", null, h("td", { text: trSaid(p.label) }), h("td", { class: "s-mono", text: p.entry }), h("td", { class: "num", text: size(p.bytes) }), h("td", { class: "num", text: p.original ? size(p.original) : "" })))));
		}, (e) => { if (ask === sheet.ask) at.replaceChildren(h("p", { class: "s-note bad", text: sentence(String(e)) })); });
	});
	body.append(s);
}

// The sheet's player: Beehive's way of playing a track (musicLoad's pieces,
// scheduled a few seconds ahead), apart from the installer's own music,
// which it pauses
const sm = { list: [], rows: [], index: -1, td: null, playing: false, cursor: 0, at: 0, segs: [], timer: 0, endT: 0, out: null, vol: 0.8, bar: null };
function smBar() {
	const range = (cls, label, max, value, on) => h("input", { type: "range", class: cls, min: "0", max, value, "aria-label": label, title: label + ".", oninput: on });
	const pos = range("mp-pos", tr("Move through the track"), "1000", "0", (e) => {
		const it = sm.list[sm.index < 0 ? 0 : sm.index];
		if (!it) return;
		const to = Math.min(it.secs - 0.1, e.target.value / 1000 * it.secs);
		if (sm.playing) smPlay(Math.max(0, sm.index), to); else { if (sm.index < 0) sm.index = 0; sm.cursor = to; smDraw(); }
	});
	sm.bar = h("div", { class: "s-mp" },
		h("button", { type: "button", class: "mp-prev", title: tr("Previous track."), "aria-label": tr("Previous track"), text: "⏮", onclick: () => smSkip(-1) }),
		h("button", { type: "button", class: "mp-big", title: tr("Play or pause (Space)."), "aria-label": tr("Play"), text: "▶", onclick: () => smToggle(Math.max(0, sm.index)) }),
		h("button", { type: "button", class: "mp-next", title: tr("Next track."), "aria-label": tr("Next track"), text: "⏭", onclick: () => smSkip(1) }),
		h("span", { class: "mp-name" }), pos, h("span", { class: "mp-t" }),
		h("span", { class: "mp-v", "aria-hidden": "true", text: "🔈" }),
		range("mp-vol", tr("Volume"), "100", String(Math.round(sm.vol * 100)), (e) => { sm.vol = e.target.value / 100; if (sm.out) sm.out.gain.value = sm.vol; }));
	return sm.bar;
}
function smDraw() {
	if (!sm.bar || !sm.bar.isConnected) return;
	const i = Math.max(0, sm.index), it = sm.list[i], p = sm.playing ? smPos() : sm.cursor;
	// A button's symbol set only when it changes: this runs four times a
	// second, and its text swapped under the pointer between a press and
	// its release loses the click
	const big = sm.bar.querySelector(".mp-big");
	setText(big, sm.playing ? "❚❚" : "▶");
	big.setAttribute("aria-label", sm.playing ? tr("Pause") : tr("Play"));
	sm.bar.querySelector(".mp-prev").disabled = sm.index <= 0 && !sm.playing;
	sm.bar.querySelector(".mp-next").disabled = i >= sm.list.length - 1;
	sm.bar.querySelector(".mp-name").textContent = it ? tr("Track {number}", { number: it.number }) : "";
	sm.bar.querySelector(".mp-t").textContent = it ? clock(p) + " / " + clock(it.secs) : "";
	const pos = sm.bar.querySelector(".mp-pos");
	if (document.activeElement !== pos) pos.value = it ? Math.round(p / it.secs * 1000) : 0;
	sm.rows.forEach((r, k) => {
		const on = k === sm.index && (sm.playing || sm.cursor > 0);
		r.classList.toggle("on", on);
		r.style.setProperty("--p", on ? Math.min(100, p / sm.list[k].secs * 100).toFixed(1) + "%" : "0%");
		const b = r.querySelector(".s-play");
		setText(b, k === sm.index && sm.playing ? "❚❚" : "▶");
		b.title = k === sm.index && sm.playing ? tr("Pause.") : tr("Play this track.");
	});
}
function setText(el, t) {
	if (el.textContent !== t) el.textContent = t;
}
function smToggle(i) {
	if (i === sm.index && sm.playing) smPause();
	else smPlay(i, i === sm.index ? sm.cursor : 0);
}
function smClear() {
	for (const s of sm.segs) { try { s.src.stop(); } catch (e) { /* not started */ } s.src.disconnect(); }
	sm.segs = [];
	clearTimeout(sm.endT);
	sm.endT = 0;
}
function smPos() {
	if (!sm.segs.length) return sm.cursor;
	const now = musicAudio().currentTime;
	const s = sm.segs.find((x) => x.start <= now && now < x.end);
	if (s) return s.pos + (now - s.start);
	return now < sm.segs[0].start ? sm.segs[0].pos : sm.cursor;
}
function smFill() {
	const td = sm.td;
	if (!td || !sm.playing) return;
	const ctx = musicAudio();
	while (sm.at < ctx.currentTime + AHEAD) {
		const frame = Math.floor(sm.cursor * RATE + 1e-6);
		let ci = -1;
		for (let i = td.chunks.length - 1; i >= 0; i--) if (td.starts[i] <= frame) { ci = frame < td.starts[i] + td.chunks[i].length ? i : -1; break; }
		if (ci < 0) {
			// its end: the next track once this one has played out
			if ((td.done || td.error) && !sm.endT) sm.endT = setTimeout(() => { sm.endT = 0; smSkip(1, true); }, (Math.max(sm.at, ctx.currentTime) - ctx.currentTime) * 1000);
			return;
		}
		if (sm.at < ctx.currentTime) sm.at = ctx.currentTime + 0.02;
		const buf = td.chunks[ci], cs = td.starts[ci] / RATE;
		const dur = cs + buf.duration - sm.cursor;
		if (dur <= 1e-5) { sm.cursor = cs + buf.duration; continue; }
		const src = ctx.createBufferSource();
		src.buffer = buf;
		src.connect(sm.out);
		src.start(sm.at, sm.cursor - cs, dur);
		sm.segs.push({ src, start: sm.at, end: sm.at + dur, pos: sm.cursor });
		sm.at += dur;
		sm.cursor += dur;
	}
}
function smPlay(index, pos) {
	const it = sm.list[index];
	if (!it) return;
	const ctx = musicAudio();
	if (music.playing) musicPause();
	smClear();
	if (!sm.out) { sm.out = ctx.createGain(); sm.out.connect(ctx.destination); }
	sm.out.gain.value = sm.vol;
	if (sm.index !== index || !sm.td) {
		if (sm.td) sm.td.closed = true;
		sm.index = index;
		sm.td = musicLoad(it);
	}
	sm.cursor = Math.max(0, Math.min(pos, it.secs));
	sm.at = ctx.currentTime + 0.05;
	sm.playing = true;
	musicWake();
	smFill();
	clearInterval(sm.timer);
	sm.timer = setInterval(() => {
		if (!sm.playing) { clearInterval(sm.timer); return; }
		smFill();
		smDraw();
	}, 250);
	smDraw();
}
function smPause() {
	sm.cursor = smPos();
	smClear();
	sm.playing = false;
	clearInterval(sm.timer);
	smDraw();
}
function smSkip(by, ended) {
	const to = sm.index + by;
	if (to < 0) return smPlay(Math.max(0, sm.index), 0);
	if (to >= sm.list.length) {
		if (ended) { smPause(); sm.cursor = 0; smDraw(); }
		return;
	}
	if (sm.td) { sm.td.closed = true; sm.td = null; }
	if (sm.playing) smPlay(to, 0);
	else { sm.index = to; sm.cursor = 0; smDraw(); }
}
// The sheet closed or another game's drawn: it stops
function sheetStop() {
	smClear();
	if (sm.td) sm.td.closed = true;
	clearInterval(sm.timer);
	Object.assign(sm, { list: [], rows: [], index: -1, td: null, playing: false, cursor: 0, bar: null });
}

function fact(k, v, mono) {
	return h("tr", null, h("th", { text: k }), h("td", { class: mono ? "s-mono" : null }, v));
}
function sec(title, open, body, side) {
	return h("details", { class: "s-sec", open }, h("summary", null, title, side ? h("span", { class: "s-sa" }, side) : null), body);
}
function stars(n) {
	const f = Math.round(n / 4);
	return h("span", { class: "s-stars", title: tr("Score: {n} of 20", { n }) }, "★".repeat(f), h("i", { text: "★".repeat(5 - f) }));
}

// The SHA-1 of the game's file, worked out as the sheet opens; a big one
// only when asked, as it reads the whole file
function sha1Cell(card, path, bytes) {
	const td = h("span", { text: tr("Reading…") });
	const ask = sheet.ask;
	const read = () => {
		td.textContent = tr("Reading…");
		invoke("game_sha1", { card, path }).then((v) => { if (ask === sheet.ask) td.textContent = v; },
			(e) => { if (ask === sheet.ask) td.textContent = sentence(String(e)); });
	};
	if (bytes > 256e6) td.replaceChildren(h("button", { type: "button", class: "link", text: tr("Read it ({size})", { size: size(bytes) }), onclick: read }));
	else read();
	return td;
}

function sheetDraw() {
	closeUpShut();
	sheetFree();
	const x = sheet.list[sheet.at];
	if (!x) return sheetClose();
	const t = typeOf(x), card = sheet.card;
	const head = h("div", { class: "s-head" },
		h("div", null,
			h("div", { class: "s-eyebrow" }, systemChip(x.tag, x), h("span", { class: "s-vchip", text: t.ext || "—" }),
				card ? null : h("label", { class: "s-copy", title: tr("Selected: copied at {SAVE}.", { SAVE }) },
					h("input", { type: "checkbox", id: "s-copy", checked: state.games.on.has(x.id),
						onchange: (e) => { tickAll([x.id], e.target.checked); render(); } }), tr("Copy to the card"))),
			h("h2", { id: "sheet-name" }, card ? h("span", { class: "s-fav", id: "s-fav", hidden: true, title: tr("A favorite on the handheld.") }, "★ ") : null, x.name)),
		h("div", { class: "s-navs" },
			h("button", { type: "button", class: "s-nav", title: tr("Previous game (←)"), "aria-label": tr("Previous game"), disabled: sheet.at === 0, onclick: () => sheetStep(-1) }, "‹"),
			h("span", { class: "s-pos", text: tr("{at} of {list}", { at: (sheet.at + 1).toLocaleString(), list: sheet.list.length.toLocaleString() }) }),
			h("button", { type: "button", class: "s-nav", title: tr("Next game (→)"), "aria-label": tr("Next game"), disabled: sheet.at >= sheet.list.length - 1, onclick: () => sheetStep(1) }, "›"),
			h("button", { type: "button", class: "s-nav s-close", title: tr("Close (Esc)"), "aria-label": tr("Close"), onclick: sheetClose }, "×")));
	const body = h("div", { class: "s-scroll" });
	$("sheet").replaceChildren(head, body);
	if (card) sheetCard(x, body); else sheetComputer(x, body, t);
}

// A computer's game's box art and video on its sheet, each with Change… and Remove under it and in its close-up
// (the user, 2026-12-21, as an album's cover has): Change… copies a file chosen here in place of its own; Remove
// copies none (its own file on the computer stays). Both undone by Put back
function minePics(x, m, scan) {
	const mine = MINE.get(x.path) || {};
	const set = (k, v) => {
		const n = { ...(MINE.get(x.path) || {}) };
		if (v == null) delete n[k]; else n[k] = v;
		if (k === "art" && v !== undefined) delete n.artData;
		if (v === undefined || v === "none") { delete n[k + "What"]; delete n[k + "Data"]; if (n.got) n.got = n.got.filter((w) => w !== k); }
		if (n.art || n.vid || n.det) MINE.set(x.path, n); else MINE.delete(x.path);
		closeUpShut();
		sheetDraw();
	};
	const pickArt = async () => {
		const pc = await invoke("pick_cover_file").catch((e) => { toast(sentence(String(e))); });
		if (pc) { const was = MINE.get(x.path) || {}; MINE.set(x.path, { ...was, art: pc.path, artData: pc.data, artWhat: null, got: (was.got || []).filter((w) => w !== "art") }); closeUpShut(); sheetDraw(); }
	};
	const pickVid = async () => {
		const p = await invoke("pick_video_file").catch((e) => { toast(sentence(String(e))); });
		if (p) { set("vid", undefined); set("vid", p); }
	};
	// what the search downloaded for it: kept until it is copied, and until the downloads are deleted
	const found = async (f) => {
		const was = MINE.get(x.path) || {}, n = { ...was, got: [...new Set([...(was.got || []), ...["art", "vid", "det"].filter((k) => f[k])])] };
		if (f.art) { n.art = f.art.path; n.artWhat = f.art.what; n.artData = await bytesUrl("picked_picture", { path: f.art.path }, "image/png").catch(() => ""); }
		if (f.vid) { n.vid = f.vid.path; n.vidWhat = f.vid.what; }
		if (f.det) n.det = f.det;
		MINE.set(x.path, n);
		sheetAgain(x);
		render();
	};
	const look = (from) => () => zSrc.find(x, from, found);
	const dl = state.games.art.dl.get(artKey(x, false)) || {};
	const artRows = () => [[tr("Free box art library"), tr("No account needed"), look("free")], zSrc.ssRow(look("ss")), [tr("Choose a File…"), tr("A picture on this computer"), pickArt],
		mine.art && (m.covers || dl.path) ? [m.covers ? tr("Your Files") : tr("Downloaded"), m.covers ? tr("Box art") + " · " + size(m.covers) : tr("Downloaded box art"), () => set("art", undefined)] : null, mine.art === "none" ? null : [tr("None"), tr("No picture on the card"), () => set("art", "none")]];
	const vidRows = () => [zSrc.ssRow(look("ss")), [tr("Choose a File…"), tr("A video on this computer"), pickVid],
		mine.vid && (m.videos || dl.video) ? [m.videos ? tr("Your Files") : tr("Downloaded"), m.videos ? tr("Video") + " · " + size(m.videos) : tr("Downloaded video"), () => set("vid", undefined)] : null, mine.vid === "none" ? null : [tr("None"), tr("No video on the card"), () => set("vid", "none")]];
	const none = (word) => h("div", { class: "s-pic-box ss-none-pic" }, h("span", { class: "s-none", text: word }));
	// (Remove and Put back are in a picture's close-up too (the user, 2026-12-21); every source is in "Choose Source…")
	const fig = (word, box, caption, rows) => h("figure", { class: "s-pic" + (word === tr("Box art") ? " tall" : "") }, zSrc.bar(box, tr("{word} source", { word }), rows), h("figcaption", { text: caption }));
	// its own: picBox's figure, its box given the sources
	const own = (f, word, rows) => { zSrc.bar(f.querySelector(".s-pic-box"), tr("{word} source", { word }), rows); return f; };
	// box art: none, chosen or downloaded (its picture shown), or its own
	let art;
	const shown = mine.art && mine.art !== "none" ? { path: mine.art, data: mine.artData, what: mine.artWhat || tr("{pop}, chosen", { pop: mine.art.split(/[\\/]/).pop() }) } : !mine.art && dl.path ? { path: dl.path, what: "downloaded" } : null;
	if (mine.art === "none") art = fig(tr("Box art"), none(tr("None")), tr("Box art") + " · " + tr("none"), artRows);
	else if (shown) {
		const img = h("img", { src: shown.data || "", alt: "" }), box = h("div", { class: "s-pic-box s-pic-open", tabindex: 0, role: "button", "aria-label": tr("Box art: close-up"), title: tr("Box art: click for a close-up and its options") }, img);
		if (!shown.data) bytesUrl("picked_picture", { path: shown.path }, "image/png").then((u) => { img.src = u; }, () => { img.replaceWith(h("span", { class: "s-none", text: tr("Cannot be read") })); });
		const open = () => closeUpOpen({ title: tr("Box art"), url: img.src, video: false, where: shown.path,
			acts: [[tr("Change…"), pickArt], [tr("Remove"), () => set("art", "none")], mine.art && (m.covers || dl.path) ? [tr("Put back"), () => set("art", undefined)] : null] });
		box.addEventListener("click", open);
		box.addEventListener("keydown", (e) => { if (e.key === "Enter" || e.key === " ") { e.preventDefault(); open(); } });
		art = fig(tr("Box art"), box, tr("Box art") + " · " + shown.what, artRows);
	} else art = own(picBox(tr("Box art"), m.covers, false, () => bytesUrl("scan_media", { scan, id: x.id, video: false }, "image/png"),
		(url) => closeUpOpen({ title: tr("Box art"), bytes: m.covers, url, video: false, acts: [[tr("Change…"), pickArt], [tr("Remove"), () => set("art", "none")]] })), tr("Box art"), artRows);
	// video: none, chosen or downloaded (a still of it), or its own
	let vid;
	const clip = mine.vid && mine.vid !== "none" ? { path: mine.vid, what: mine.vidWhat || mine.vid.split(/[\\/]/).pop() } : !mine.vid && dl.video ? { path: dl.video, what: "downloaded" } : null;
	if (mine.vid === "none") vid = fig(tr("Video"), none(tr("None")), tr("Video") + " · " + tr("none"), vidRows);
	else if (clip) {
		vid = own(picBox(tr("Video"), 1, true, () => bytesUrl("picked_video", { path: clip.path }, "video/mp4"),
			(url) => closeUpOpen({ title: tr("Video"), url, video: true, where: clip.path, acts: [[tr("Change…"), pickVid], [tr("Remove"), () => set("vid", "none")], mine.vid && (m.videos || dl.video) ? [tr("Put back"), () => set("vid", undefined)] : null] })), tr("Video"), vidRows);
		vid.querySelector("figcaption").textContent = tr("Video") + " · " + clip.what;
	} else vid = own(picBox(tr("Video"), m.videos, true, () => bytesUrl("scan_media", { scan, id: x.id, video: true }, "video/mp4"),
		(url) => closeUpOpen({ title: tr("Video"), bytes: m.videos, url, video: true, acts: [[tr("Change…"), pickVid], [tr("Remove"), () => set("vid", "none")]] })), tr("Video"), vidRows);
	const has = (k, own) => mine[k] ? mine[k] !== "none" : !!own;
	const lack = { cover: !has("art", m.covers || dl.path), video: !has("vid", m.videos || dl.video), details: !(mine.det || dl.details || m.entry) };
	const all = zSrc.all(x, x.path.split(/[\\/]/).pop(), lack, found);
	const detRows = () => [zSrc.ssRow(look("ss")), mine.det && (m.entry || dl.details) ? [m.entry ? tr("Your Files") : tr("Downloaded"), m.entry ? tr("From gamelist.xml") : tr("Downloaded details"), () => set("det", undefined)] : null];
	// (an entry in the list that has none of them: missing too)
	return { pics: [art, vid], all, detRows, noDet: () => { lack.details = true; if (all) all.draw(); } };
}

// A computer's game: what it is, where, and what it takes on the card
function sheetComputer(x, body, t) {
	const s = savingOf(x);
	const facts = h("table", { class: "s-facts" },
		fact(tr("Location"), x.path, true),
		fact(tr("Type"), t.kind + (t.ext ? " · " + t.ext : "")),
		fact(tr("Size"), "" + size(x.bytes) + (x.files > 1 ? " · " + trn(x.files, "{files} file", "{files} files", { files: x.files.toLocaleString() }) : "")),
		s ? fact(tr("Compressed"), tr("~ {size} as a .{make}, {pct}% less", { size: size(s.bytes), make: s.make, pct: s.pct })) : null,
		fact(tr("On the card"), x.card === "same" ? (x.card_as ? tr("Yes, as .{card_as}", { card_as: x.card_as }) : tr("Yes, the same file")) : x.card === "different" ? tr("A different file of this name") : tr("Not yet")),
		willTake(x, s),
		checkFact(null, x.path, t.ext),
		fact("SHA-1", sha1Cell(null, x.path, x.bytes), true));
	const files = x.disc_names && x.disc_names.length ? x.disc_names : [x.path.split(/[\\/]/).pop()];
	const m = x.media || {}, scan = state.games.scan.id;
	const mp = minePics(x, m, scan), left = h("div", { class: "s-left" }, h("div", { class: "s-pics" }, ...mp.pics), mp.all);
	headActs(sheetActs(null, x.path, t.ext));
	// Details, from its folder's gamelist.xml, as the handheld will import them
	const got = (MINE.get(x.path) || {}).det || (state.games.art.dl.get(artKey(x, false)) || {}).details;
	const det = h("div", null, h("p", { class: "s-note", text: m.entry ? tr("Reading…") : tr("No details: no gamelist.xml entry names it.") }));
	const ask = sheet.ask;
	if (got) det.replaceChildren(h("table", { class: "s-facts" }, ...[[tr("Name"), got.title], [tr("Year"), got.year], [tr("Developer"), got.developer], [tr("Publisher"), got.publisher], [tr("Genre"), got.genres], [tr("Players"), got.players]].map(([k, v]) => v ? fact(k, v) : null)),
		...(got.synopsis ? [h("p", { class: "s-text", text: got.synopsis })] : []), h("p", { class: "s-note", text: tr("From ScreenScraper. The handheld shows them once the game is on the card.") }));
	else if (m.entry) invoke("scan_details", { scan, id: x.id }).then((d) => {
		if (ask !== sheet.ask) return;
		if (!d) mp.noDet();
		det.replaceChildren(...(d ? [h("table", { class: "s-facts" },
			d.title ? fact(tr("Name in gamelist.xml"), d.title) : null, d.year ? fact(tr("Year"), d.year) : null, d.developer ? fact(tr("Developer"), d.developer) : null,
			d.publisher ? fact(tr("Publisher"), d.publisher) : null, d.genres ? fact(tr("Genre"), d.genres) : null, d.players ? fact(tr("Players"), d.players) : null,
			d.score != null ? fact(tr("Score"), stars(d.score)) : null),
			d.synopsis ? h("p", { class: "s-text", text: d.synopsis }) : null,
			h("p", { class: "s-note", text: tr("From gamelist.xml. The handheld shows them once the game is on the card.") })]
			: [h("p", { class: "s-note", text: tr("Its gamelist.xml entry has no details.") })]));
	}, () => det.replaceChildren(h("p", { class: "s-note", text: tr("The details could not be read.") })));
	body.append(h("div", { class: "s-top" }, left, h("div", { class: "s-right" }, sec(tr("Details"), true, det, zSrc.link(tr("Details source"), mp.detRows)), facts)));
	sheetMusic(body, null, x.path, t.ext);
	if (x.tag === "SCUMMVM") return sheetScummComputer(x, body, ask);
	body.append(sec(tr("Files ({files})", { files: files.length }), false, h("table", { class: "s-parts" },
			h("tr", null, h("th", { text: tr("Name") })), files.map((n) => h("tr", null, h("td", { class: "s-mono", text: n }))))));
}

// A ScummVM game's .scummvm edited on its sheet, by its path here: the card gets the text at Save to Card, in
// place of the file's own; the file here is left as it is
const SCUMM_EDITS = new Map();

// A ScummVM game's .scummvm: its text in a box, saved or put back. `own` the file's own text, `now` the text
// the card gets, `save(text)` keeps an edit (the file's own text: no edit)
function scummBox(name, own, now, save, note) {
	const box = h("textarea", { class: "s-scumm s-mono", rows: 3, spellcheck: false, "aria-label": name });
	box.value = now;
	const saveB = h("button", { type: "button", class: "go s-scumm-save", text: tr("Save") });
	const backB = h("button", { type: "button", class: "s-scumm-back", text: tr("Revert"), title: tr("Put back the file's own text.") });
	const said = h("p", { class: "s-note s-scumm-note" });
	let kept = now;
	const sync = () => {
		saveB.disabled = box.value === kept;
		backB.disabled = box.value === own && kept === own;
		said.textContent = kept === own ? note[0] : note[1];
	};
	box.addEventListener("input", sync);
	saveB.onclick = () => { kept = box.value; save(kept === own ? null : kept); sync(); };
	backB.onclick = () => { box.value = own; if (kept !== own) { kept = own; save(null); } sync(); };
	sync();
	return h("div", { class: "s-scumm-ed" }, box, h("div", { class: "s-scumm-acts" }, said, backB, saveB));
}

// A ScummVM game on this computer: its folder's files as they go on the card, and its .scummvm
function sheetScummComputer(x, body, ask) {
	const files = h("div", null, h("p", { class: "s-note", text: tr("Reading…") }));
	const hook = h("div");
	body.append(sec(trn(x.files, "{files} file", "{files} files", { files: x.files }), true, files), hook);
	invoke("scummvm_info", { scan: state.games.scan.id, id: x.id }).then((i) => {
		if (ask !== sheet.ask) return;
		files.replaceChildren(h("table", { class: "s-parts" },
			h("tr", null, h("th", { text: tr("On the card, in Roms/ScummVM") }), h("th", { class: "s-num", text: tr("Size") })),
			i.files.map(([n, b]) => h("tr", null, h("td", { class: "s-mono", text: n }), h("td", { class: "s-num", text: size(b) })))));
		if (!i.hook) return;
		const [name, own] = i.hook;
		const now = SCUMM_EDITS.has(x.path) ? SCUMM_EDITS.get(x.path) : own;
		hook.replaceChildren(sec(name, true, scummBox(name, own, now,
			(t) => { if (t == null) SCUMM_EDITS.delete(x.path); else SCUMM_EDITS.set(x.path, t); },
			[tr("The game's ScummVM ID. An edit goes to the card only; the file here stays as it is."),
				tr("Edited: the card gets this text at {SAVE}. The file here stays as it is.", { SAVE })])));
	}, (e) => { if (ask === sheet.ask) files.replaceChildren(h("p", { class: "s-note", text: sentence(String(e)) })); });
}

// A ScummVM game on the card: its .scummvm, the edit written at Save to Card (as the card's other changes)
function sheetScummCard(x, body, cardId) {
	const ask = sheet.ask, hook = h("div");
	body.append(hook);
	invoke("card_scummvm", { card: cardId, file: x.file }).then((i) => {
		if (ask !== sheet.ask || !i.hook) return;
		const [name, own] = i.hook, key = "scummvm\n" + ckey(x);
		const waiting = stagedFor(x).filter((c) => c.call[0] === "card_scummvm_save").pop();
		hook.replaceChildren(sec(name, true, scummBox(name, own, waiting ? waiting.call[1].text : own, (t) => {
			if (t == null) unstage(tr("Put back “{name}” of “{name2}”", { name, name2: x.name }), key);
			else stageOnce(tr("Edit “{name}” of “{name2}”", { name, name2: x.name }), ["card_scummvm_save", { card: cardId, folder: x.folder, file: x.file, text: t }], key);
		}, [tr("The game's ScummVM ID, which the handheld starts it by."), tr("Edited: written to the card at {SAVE}.", { SAVE })])));
	}, () => {});
}

// " with its box art, video and saves": what of those there is, or nothing
function withIts(parts) {
	const p = parts.filter(Boolean);
	return p.length ? " " + (p.length > 1 ? tr("with its {p} and {p2}", { p: trList(p.slice(0, -1)), p2: p[p.length - 1] }) : tr("with its {p}", { p: p[0] })) : "";
}

// What it takes on the card, as it'll be copied: the game (compressed, if
// it's to be), and the box art and video switched on
function willTake(x, s) {
	const w = state.games.media, m = x.media || {};
	const game = s ? s.bytes : x.bytes;
	const art = w.covers ? m.covers || 0 : 0, vid = w.videos ? m.videos || 0 : 0;
	return fact(tr("Will take"), (s ? "~ " : "") + size(game + art + vid) + withIts([art && tr("box art"), vid && "video"]));
}

// A card's game: what the handheld keeps of it, read from the card
function sheetCard(x, body) {
	const ask = sheet.ask;
	body.append(h("p", { class: "s-note", text: tr("Reading the card…") }));
	invoke("card_game_info", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, name: x.name, own: !!x.own }).then(
		(info) => { if (ask === sheet.ask) sheetCardInfo(x, body, infoWaiting(x, info)); },
		(e) => { if (ask === sheet.ask) body.replaceChildren(h("p", { class: "s-note", text: sentence(String(e)) })); });
}

// A card game's box art and video. Box art: downloaded, or a picture chosen
// on this computer, put where the handheld looks first; a video chosen, put
// in ZyperOS's own .media as it is. Each there: a click for its close-up,
// where it's changed or deleted (only ZyperOS's own .media one, as the
// handheld's Delete Game deletes it). Each missing: its links in its box
function sheetCardPics(x, info, cardId) {
	const ask = sheet.ask, media = "Roms/" + x.folder + "/.media/" + x.name;
	const ownArt = info.art_at === media + ".png", ownVid = info.video_at === media + ".mp4";
	const said = h("p", { class: "s-said", role: "status" });
	const at = { card: cardId, tag: x.tag, folder: x.folder, file: x.file, name: x.name };
	// (as every change to the SD card, made at Save to Card, in the card list's undo history: a later
	// change to the same game's box art, or video, takes the place of the one waiting)
	const stageMedia = (what, line, call, toast) => {
		const key = what + "\n" + ckey(x);
		cardChange(line, () => {
			for (let i = cardStage.length - 1; i >= 0; i--) if (cardStage[i].key === key) cardStage.splice(i, 1);
			cardStage.push({ line, call, key });
		});
		if (window.cardToast) window.cardToast(tr("{toast} at {SAVE}", { toast, SAVE }));
		if (ask !== sheet.ask) return;
		closeUpShut();
		sheet.said = tr("{toast} at {SAVE}.", { toast, SAVE });
		sheetDraw();
	};
	const artDownload = () => stageMedia("art", tr("Download box art for “{name}”", { name: x.name }), ["card_art_put", { ...at, download: true, from: null }], tr("Box art downloaded"));
	const artFile = async (out) => {
		const p = await invoke("pick_art_file").catch((e) => { out.className = "s-said bad"; out.textContent = sentence(String(e)); });
		if (p) return stageMedia("art", tr("Add box art to “{name}”", { name: x.name }), ["card_art_put", { ...at, download: false, from: p }], tr("Box art added"));
		closeUp.el?.querySelectorAll("button").forEach((b) => { b.disabled = false; });
	};
	const artDelete = () => stageMedia("art", tr("Delete the box art of “{name}”", { name: x.name }), ["card_art_remove", { card: cardId, folder: x.folder, name: x.name }], tr("Box art deleted"));
	const vidFile = async (out) => {
		const p = await invoke("pick_video_file").catch((e) => { out.className = "s-said bad"; out.textContent = sentence(String(e)); });
		if (p) return stageMedia("video", tr("Add a video to “{name}”", { name: x.name }), ["card_video_put", { card: cardId, folder: x.folder, name: x.name, from: p }], tr("Video added"));
		closeUp.el?.querySelectorAll("button").forEach((b) => { b.disabled = false; });
	};
	const vidDelete = () => stageMedia("video", tr("Delete the video of “{name}”", { name: x.name }), ["card_video_remove", { card: cardId, folder: x.folder, name: x.name }], tr("Video deleted"));
	const theirs = (video) => video ? tr("This video came with the shelf's gamelist.xml. Only ZyperOS's own can be deleted here.") : tr("This box art came with the shelf's gamelist.xml. Only ZyperOS's own can be deleted here.");
	const load = (video) => () => bytesUrl("card_media", { card: cardId, folder: x.folder, file: x.file, name: x.name, video }, video ? "video/mp4" : "image/png");
	// one waiting for Save to Card: shown as it will be, and put back as the card has it with "The Card's Own"
	const waits = (what) => (cardStage.find((c) => c.key === what + "\n" + ckey(x)) || {}).call;
	const back = (what, word) => () => { unstage(tr("Put back the {word} of “{name}”", { word, name: x.name }), what + "\n" + ckey(x)); closeUpShut(); sheet.said = ""; sheetDraw(); };
	const wa = waits("art"), wv = waits("video"), SOON = " · " + tr("added at {SAVE}", { SAVE });
	const gone = (word) => h("figure", { class: "s-pic" + (word === tr("Box art") ? " tall" : "") }, h("div", { class: "s-pic-box ss-none-pic" }, h("span", { class: "s-none", text: tr("None") })), h("figcaption", { text: word + " · " + tr("deleted at {SAVE}", { SAVE }) }));
	const soon = (word, from, video, change, undo) => {
		const f = picBox(word, 1, video, () => bytesUrl(video ? "picked_video" : "picked_picture", { path: from }, video ? "video/mp4" : "image/png"),
			(url) => closeUpOpen({ title: word, where: from, url, video, acts: [[tr("Change…"), change], [tr("Put back"), undo]] }));
		sayText(f.querySelector("figcaption"), word + SOON);
		return f;
	};
	const art = wa && wa[0] === "card_art_remove" ? gone(tr("Box art")) : wa && wa[1].from ? soon(tr("Box art"), wa[1].from, false, artFile, back("art", tr("box art"))) : picBox(tr("Box art"), info.art, false, load(false),
		(url) => closeUpOpen({ title: tr("Box art"), bytes: info.art, where: info.art_at, url, video: false,
			acts: [info.art_library ? [tr("Download again"), artDownload] : null, [tr("Change…"), artFile], ownArt ? [tr("Remove"), artDelete, true, tr("Remove this box art from the card at {SAVE}?", { SAVE })] : null],
			note: ownArt ? "" : theirs(false) }),
		[]);
	const vid = wv && wv[0] === "card_video_remove" ? gone(tr("Video")) : wv ? soon(tr("Video"), wv[1].from, true, vidFile, back("video", "video")) : picBox(tr("Video"), info.video, true, load(true),
		(url) => closeUpOpen({ title: tr("Video"), bytes: info.video, where: info.video_at, url, video: true,
			acts: [[tr("Change…"), vidFile], ownVid ? [tr("Remove"), vidDelete, true, tr("Remove this video from the card at {SAVE}?", { SAVE })] : null],
			note: ownVid ? "" : theirs(true) }),
		[]);
	// every source, on each picture; what is downloaded is put on the card at Save to Card
	const found = (f) => {
		const add = [f.art && ["art", tr("Add box art to “{name}”", { name: x.name }), ["card_art_put", { ...at, download: false, from: f.art.path }], tr("Box art added")],
			f.vid && ["video", tr("Add a video to “{name}”", { name: x.name }), ["card_video_put", { card: cardId, folder: x.folder, name: x.name, from: f.vid.path }], tr("Video added")]].filter(Boolean);
		const det = f.det && { ...Object.fromEntries([["year", 7], ["developer", 95], ["publisher", 95], ["genres", 127], ["players", 7]].map(([k, n]) => [k, String(f.det[k] || "").slice(0, n)])), synopsis: String(f.det.synopsis || "").slice(0, 4000), es: null };
		if (!add.length) return det ? detWrite(x, det, tr("Details added.")) : undefined;
		if (det) add.push(["det", tr("Change the details of “{name}”", { name: x.name }), ["card_details", { card: cardId, folder: x.folder, file: x.file, details: det }]]);
		if (add.length === 1) return stageMedia(...add[0]);
		// (all of it together: one change, undone together)
		cardChange((det ? tr("Add artwork and details to “{name}”", { name: x.name }) : tr("Add artwork to “{name}”", { name: x.name })), () => { for (const [what, line, call] of add) { const key = what + "\n" + ckey(x); for (let i = cardStage.length - 1; i >= 0; i--) if (cardStage[i].key === key) cardStage.splice(i, 1); cardStage.push({ line, call, key }); } });
		const said = (det ? tr("Artwork and details added at {SAVE}", { SAVE }) : tr("Artwork added at {SAVE}", { SAVE }));
		if (window.cardToast) window.cardToast(said);
		sheet.said = said + ".";
		sheetAgain(x);
	};
	const look = (from) => () => zSrc.find(x, from, found);
	const file = (job) => () => job(said);
	zSrc.bar(art.querySelector(".s-pic-box"), tr("Box art source"), () => [[tr("Free box art library"), tr("No account needed"), look("free")], zSrc.ssRow(look("ss")), [tr("Choose a File…"), isMac ? tr("A picture on this Mac") : tr("A picture on this computer"), file(artFile)],
		wa ? [tr("The Card's Own"), info.art ? tr("Box art") + " · " + size(info.art) : tr("No box art"), back("art", tr("box art"))] : null, ownArt && !(wa && wa[0] === "card_art_remove") ? [tr("None"), tr("Removes the picture from the card"), artDelete] : null]);
	zSrc.bar(vid.querySelector(".s-pic-box"), tr("Video source"), () => [zSrc.ssRow(look("ss")), [tr("Choose a File…"), isMac ? tr("A video on this Mac") : tr("A video on this computer"), file(vidFile)], wv ? [tr("The Card's Own"), info.video ? tr("Video") + " · " + size(info.video) : tr("No video"), back("video", "video")] : null,
		ownVid && !(wv && wv[0] === "card_video_remove") ? [tr("None"), tr("Removes the video from the card"), vidDelete] : null]);
	const rec = info.record, det = waits("det"), lack = { cover: wa ? wa[0] === "card_art_remove" : !info.art, video: wv ? wv[0] === "card_video_remove" : !info.video, details: !!rec && !rec.details };
	return { pics: h("div", { class: "s-pics" }, art, vid, said), all: zSrc.all(x, x.file.split("/").pop(), lack, found),
		detRows: () => rec ? [zSrc.ssRow(look("ss")), det ? [tr("The Card's Own"), tr("Details"), back("det", "details")] : null] : [] };
}

// The demo's saves for a game: a save with two backups, Auto and three slots with pictures, slot 2 with a backup an older version made
function demoSaves(now) {
	const dir = ".userdata/shared/.zyperos/SNES/Chrono Trigger (USA).hive", day = 86400;
	const st = (slot, ago, bak) => ({ path: dir + "." + slot + ".state", kind: slot, bytes: 28e3, modified: now - ago * day, picture: dir + "." + slot + ".png",
		backups: bak ? [{ path: dir + "." + slot + ".state.bak", bytes: 27e3, modified: now - bak * day, picture: dir + "." + slot + ".bmp.bak" }] : [] });
	return [
		{ path: "Saves/SNES/Chrono Trigger (USA).srm", kind: "battery", bytes: 8192, modified: now - day, picture: null,
			backups: [{ path: "Saves/SNES/Chrono Trigger (USA).srm.bak", bytes: 8192, modified: now - 9 * day, picture: null },
				{ path: "Saves/SNES/Chrono Trigger (USA).srm.bak2", bytes: 8192, modified: now - 30 * day, picture: null }] },
		st("auto", 1), st("1", 2), st("2", 5, 12), st("4", 7)];
}
// A state's picture in the demo: a PNG of its slot, made here
function demoPicture(path) {
	const c = document.createElement("canvas");
	c.width = 256; c.height = 192;
	const g = c.getContext("2d"), slot = (path.match(/\.(\w+)\.(bmp|png)/) || [])[1] || "?";
	const hue = { auto: 200, 1: 30, 2: 120, 3: 280, 4: 340 }[slot] || 60;
	const sky = g.createLinearGradient(0, 0, 0, 192);
	sky.addColorStop(0, "hsl(" + hue + ",60%,55%)"); sky.addColorStop(1, "hsl(" + hue + ",50%,25%)");
	g.fillStyle = sky; g.fillRect(0, 0, 256, 192);
	g.fillStyle = "hsl(" + hue + ",40%,15%)"; g.fillRect(0, 150, 256, 42);
	g.fillStyle = "#fff"; g.font = "bold 28px sans-serif"; g.fillText(/\.bak/.test(path) ? slot + " (backup)" : slot, 14, 40);
	return new Promise((ok) => c.toBlob((b) => b.arrayBuffer().then(ok), "image/png"));
}

function sheetCardInfo(x, body, info) {
	const cardId = gamesCard().id, t = typeOf(x), r = info.record, d = r && r.details, shelf = SHELF_NAME[x.tag] || x.tag;
	$("s-fav").hidden = !(r && r.favorite);
	// Pictures: box art and video, from the card; the game's icons in the head
	const cp = sheetCardPics(x, info, cardId), left = h("div", { class: "s-left" }, cp.pics, cp.all);
	headActs(sheetActs(cardId, x.path, t.ext, x, info));
	// Details, as the handheld downloaded or imported them
	const region = (x.name.match(/\(((?:USA|Japan|Europe|World|Asia|Korea|Brazil|Germany|France|Spain|Italy)[^)]*)\)/) || [])[1];
	const detail = d ? [h("table", { class: "s-facts" },
		d.year ? fact(tr("Year"), d.year) : null, d.developer ? fact(tr("Developer"), d.developer) : null, d.publisher ? fact(tr("Publisher"), d.publisher) : null,
		d.genres ? fact(tr("Genre"), d.genres) : null, d.players ? fact(tr("Players"), d.players) : null, region ? fact(tr("Region"), region) : null,
		d.score != null ? fact(tr("Score"), stars(d.score)) : null, d.esrb ? fact(tr("Rating"), d.esrb) : null,
		d.es ? fact(tr("Name in gamelist.xml"), d.es) : null, d.scraped ? fact(tr("Downloaded"), dateText(d.scraped)) : null),
		d.synopsis ? h("p", { class: "s-text", text: d.synopsis }) : null]
		: [h("p", { class: "s-note", text: r ? tr("No details yet.") : tr("The card has no library yet: the handheld makes it at its first start.") })];
	if (r && r.ss_miss) detail.push(h("p", { class: "s-note", text: tr("Not found by the handheld's scraper, {dateText}.", { dateText: dateText(r.ss_miss) }) }));
	// What it takes on the card: its files, pictures, list and saves
	const savesBytes = info.saves.reduce((n, v) => n + v.bytes, 0);
	const filesBytes = info.files.reduce((n, f) => n + (f.bytes || 0), 0);
	const all = filesBytes + (info.art || 0) + (info.video || 0) + (info.set_bytes || 0) + (info.pack_bytes || 0) + savesBytes;
	const facts = h("table", { class: "s-facts" },
		fact(tr("Location"), x.folder + "/" + x.file, true),
		fact(tr("Type"), t.kind + (t.ext ? " · " + t.ext : "")),
		fact(tr("Size"), "" + size(filesBytes) + (info.files.length > 1 ? " · " + trn(info.files.length, "{files} file", "{files} files", { files: info.files.length.toLocaleString() }) : "")),
		fact(tr("Added"), dateText(x.added)),
		fact(tr("On the card"), size(all) + withIts([info.art && tr("box art"), info.video && "video", info.set_bytes && "achievements", info.saves.length && "saves"])),
		checkFact(cardId, x.path, t.ext),
		fact("SHA-1", sha1Cell(cardId, x.path, x.bytes), true));
	// (the card's own details, under those waiting for Save to Card)
	const baseD = (info.base && info.base.record && info.base.record.details) || d;
	const hist = detHist(x), detSec = sec(tr("Details"), true, detail, [zSrc.link(tr("Details source"), cp.detRows), ...(r && d ? [
		hist.length ? h("button", { type: "button", class: "link", text: tr("Undo"), title: tr("Put back the details as they were before your last change."), onclick: (e) => { e.preventDefault(); detWrite(x, hist[hist.length - 1], tr("Undone."), () => hist.pop(), baseD); } }) : null,
		h("button", { type: "button", class: "link", text: tr("Edit"), onclick: (e) => { e.preventDefault(); detEdit(x, d, detSec, baseD); } })] : [])]);
	body.replaceChildren(h("div", { class: "s-top" }, left, h("div", { class: "s-right" }, sheetProb(x), detSec, facts)));
	// On the handheld: its own settings, or its shelf's, changed as its rows change them
	if (r) body.append(...sheetHand(x, info));
	sheetMusic(body, cardId, x.path, t.ext);
	if (x.tag === "SCUMMVM") sheetScummCard(x, body, cardId);
	// Its files, then what goes with it
	const rows = info.files.map((f) => [f === info.files[0] ? tr("Game") : "", f.name, f.bytes]);
	// (from the shelf's folder: its own .media, or a scraped list's folder)
	const inShelf = (at) => at.replace(/^Roms\/[^/]+\//, "");
	if (info.art) rows.push([tr("Box art"), inShelf(info.art_at), info.art]);
	if (info.video) rows.push([tr("Video"), inShelf(info.video_at), info.video]);
	if (info.set_bytes) rows.push([tr("Achievements"), ".cheevos/" + x.name + ".set", info.set_bytes]);
	if (info.pack_bytes) rows.push([tr("Badges"), ".cheevos/badges/" + x.name + ".pack", info.pack_bytes]);
	body.append(sec(tr("Files ({rows})", { rows: rows.length }), false, h("table", { class: "s-parts" },
		h("tr", null, h("th"), h("th", { text: tr("Name") }), h("th", { text: tr("Size") })),
		rows.map(([w, n, b]) => h("tr", { class: b == null ? "bad" : null }, h("td", { text: w }), h("td", { class: "s-mono", text: n }), h("td", { class: "num", text: b == null ? tr("Missing") : size(b) }))))));
	// its save file and states, with their backups (saves.js)
	body.append(sheetSaves(x, info, cardId));
}

// The details' undo list, for this run of the installer, by card and game
const DET_HIST = new Map();
function detHist(x) {
	const k = gamesCard().id + "\n" + x.folder + "\n" + x.file;
	if (!DET_HIST.has(k)) DET_HIST.set(k, []);
	return DET_HIST.get(k);
}
const DET_FIELDS = [["year", tr("Year"), 7], ["developer", tr("Developer"), 95], ["publisher", tr("Publisher"), 95], ["genres", tr("Genre"), 127], ["players", tr("Players"), 7]];
const detOf = (d) => ({ year: d.year, publisher: d.publisher, developer: d.developer, players: d.players, genres: d.genres, synopsis: d.synopsis, es: d.es || null });

// The details written to the card, then the sheet read again
function detWrite(x, details, said, done, base) {
	const ask = sheet.ask;
	// written at Save to Card, as every change to the card; put back as the card has them, nothing waits
	{
		const key = "det\n" + ckey(x), line = tr("Change the details of “{name}”", { name: x.name });
		const same = base && JSON.stringify(detOf(base)) === JSON.stringify(detOf({ ...base, ...details }));
		if (same) unstage(line, key);
		else stageOnce(line, ["card_details", { card: gamesCard().id, folder: x.folder, file: x.file, details }], key);
		if (done) done();
		sheet.said = same ? said : tr("{said} at {SAVE}.", { said: said.replace(/[.。]$/, ""), SAVE });
		return sheetAgain(x);
	}
	invoke("card_details", { card: gamesCard().id, folder: x.folder, file: x.file, details }).then(() => {
		if (done) done();
		if (ask !== sheet.ask) return;
		sheet.said = said;
		sheetDraw();
	}, (e) => {
		if (ask !== sheet.ask) return;
		const m = $("s-det-said");
		if (m) {
			m.className = "s-said bad";
			m.textContent = sentence(String(e));
			m.closest(".s-edit").querySelectorAll("input, textarea, button").forEach((el) => { el.disabled = false; });
		}
		else { sheet.said = sentence(String(e)); sheetDraw(); }
	});
}

// Edit: the details as fields, saved to the card's library
function detEdit(x, d, secEl, baseD) {
	const ins = DET_FIELDS.map(([k, label, max]) => [k, h("input", { type: "text", class: "s-name", value: d[k] || "", maxlength: max, "aria-label": label, spellcheck: "false" })]);
	const text = h("textarea", { class: "s-name s-syn", rows: 5, maxlength: 4095, "aria-label": tr("Description") });
	text.value = d.synopsis || "";
	const back = () => sheetDraw();
	const save = () => {
		const now = detOf(d), want = { ...Object.fromEntries(ins.map(([k, el]) => [k, el.value.trim()])), synopsis: text.value.trim(), es: null };
		if (DET_FIELDS.every(([k]) => want[k] === (now[k] || "")) && want.synopsis === (now.synopsis || "")) return back();
		form.querySelectorAll("input, textarea, button").forEach((e) => { e.disabled = true; });
		detWrite(x, want, tr("Details saved."), () => detHist(x).push(now), baseD);
	};
	const form = h("div", { class: "s-ask s-edit" },
		h("table", { class: "s-facts" }, ins.map(([k, el]) => fact(DET_FIELDS.find((f) => f[0] === k)[1], el)), fact(tr("Description"), text)),
		h("p", null, h("button", { type: "button", class: "link", text: tr("Save"), onclick: save }), " ", h("button", { type: "button", class: "link", text: tr("Cancel"), onclick: back }), " ",
			h("span", { class: "s-said", id: "s-det-said", role: "status" })));
	form.addEventListener("keydown", (e) => {
		if (e.key === "Escape") { e.preventDefault(); back(); }
		else if (e.key === "Enter" && e.target.tagName === "INPUT") { e.preventDefault(); save(); }
	});
	secEl.open = true;
	secEl.querySelector(".s-sa").hidden = true;
	[...secEl.children].slice(1).forEach((c) => c.remove());
	secEl.append(form);
	ins[0][1].focus();
}

const RUMBLE = { off: tr("Off"), low: tr("Low"), medium: tr("Medium"), full: tr("Full") };
const PAK = { memory: tr("Controller Pak"), rumble: tr("Rumble Pak") };

// The game's settings on the handheld and its play history, as sections
// that read the card again after each change
function sheetHand(x, info) {
	const r = info.record, hd = info.hand, shelf = SHELF_NAME[x.tag] || x.tag, ask = sheet.ask;
	const said = h("p", { class: "s-said", role: "status" });
	const parts = [];
	const again = () => invoke("card_game_info", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, name: x.name, own: !!x.own }).then((i) => {
		if (ask !== sheet.ask) return;
		i = infoWaiting(x, i);
		const open = parts.map((p) => p.open);
		const fresh = sheetHand(x, i);
		fresh.forEach((p, k) => { if (p.tagName === "DETAILS" && open[k] != null) p.open = open[k]; });
		parts[0].before(...fresh);
		parts.forEach((p) => p.remove());
		$("s-fav").hidden = !(i.record && i.record.favorite);
		return fresh;
	});
	const set = (change, value, done) => {
		// made at Save to Card, as every change to the card; put back as the card has it, nothing waits
		{
			const key = "set\n" + ckey(x) + "\n" + change, b = info.base || info, br = b.record, what = {
				favorite: value ? tr("Add “{name}” to Favorites", { name: x.name }) : tr("Take “{name}” off Favorites", { name: x.name }),
				core: tr("Start “{name}” with {value}", { name: x.name, value: value || tr("its shelf's core") }),
				rumble: tr("Rumble for “{name}”: {RUMBLE}", { name: x.name, RUMBLE: RUMBLE[value] || tr("same as {shelf}", { shelf }) }),
				pak: tr("Pak for “{name}”: {PAK}", { name: x.name, PAK: PAK[value] || tr("same as {shelf}", { shelf }) }),
				reset_buttons: tr("Give “{name}” {shelf}'s buttons", { name: x.name, shelf }),
				clear_plays: tr("Clear the play history of “{name}”", { name: x.name }) }[change];
			const now = { favorite: br.favorite, core: b.hand.core_differs ? null : b.hand.core || "", rumble: br.rumble || "", pak: br.pak || "" }[change];
			if (now !== undefined && now === value) unstage(what, key);
			else stageOnce(what, ["card_set", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, change: value === undefined ? { what: change } : { what: change, value } }], key);
			return again().then((f) => { if (f && done) sayText(f[0].querySelector(".s-said") || h("p"), tr("{said} at {SAVE}.", { said: done.replace(/[.。]$/, ""), SAVE })); });
		}
		parts[0].querySelectorAll("select, input, button").forEach((e) => { e.disabled = true; });
		invoke("card_set", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, change: value === undefined ? { what: change } : { what: change, value } })
			.then(() => again().then((f) => { if (f && done) (f[0].querySelector(".s-said") || {}).textContent = done; }), (e) => {
				if (ask !== sheet.ask) return;
				again().then((f) => { const m = f && f[0].querySelector(".s-said"); if (m) { m.className = "s-said bad"; m.textContent = sentence(String(e)); } });
			});
	};
	const select = (label, value, opts, change) => h("select", { "aria-label": label, onchange: (e) => set(change, e.target.value) },
		opts.map(([v, t]) => h("option", { value: v, text: t, selected: v === value })));
	const link = (text, onclick, warn) => h("button", { type: "button", class: "link" + (warn ? " warn" : ""), text, onclick });
	// The name the shelf shows, the file keeping its own (db_user_title)
	const title = (name, done) => {
		// made at Save to Card, as every change to the card; put back as the card has it, nothing waits
		{
			const key = "title\n" + ckey(x), clean = name.trim().replace(/\s+/g, " ");
			const line = clean ? tr("Show “{name}” as “{clean}”", { name: x.name, clean }) : tr("Show “{name}” by its file's name", { name: x.name });
			const same = clean === ((info.base || info).record.user_title || "");
			if (same) unstage(line, key);
			else stageOnce(line, ["card_title", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, name }], key);
			return again().then((f) => { if (f) sayText(f[0].querySelector(".s-said"), same ? done : tr("{said} at {SAVE}.", { said: done.replace(/[.。]$/, ""), SAVE })); });
		}
		parts[0].querySelectorAll("select, input, button").forEach((e) => { e.disabled = true; });
		invoke("card_title", { card: gamesCard().id, tag: x.tag, folder: x.folder, file: x.file, name }).then(() => { state.games.cardAsk++; render(); return again(); },
			(e) => { e = String(e); return again().then((f) => { const m = f && f[0].querySelector(".s-said"); if (m) { m.className = "s-said bad"; m.textContent = sentence(e); } }); })
			.then((f) => { if (f && !f[0].querySelector(".s-said.bad")) f[0].querySelector(".s-said").textContent = done; });
	};
	const nameLink = (text) => {
		const b = link(text, () => {
			const input = h("input", { type: "text", class: "s-name", value: r.user_title || x.name, maxlength: 255, "aria-label": tr("Name") });
			const save = () => title(input.value, input.value.trim() ? tr("Name saved.") : tr("The shelf shows the file's name again."));
			input.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); save(); } else if (e.key === "Escape") { e.stopPropagation(); again(); } });
			// (an .s-ask: Esc is this edit's Cancel, not the sheet's close)
			b.closest("td").replaceChildren(h("span", { class: "s-ask" }, input, " ", link(tr("Save"), save), " ", link(tr("Cancel"), () => again())));
			input.select();
		});
		b.title = tr("Type the name the shelf shows. The file keeps its name.");
		return b;
	};
	const cores = hd.cores.length > 1 ? select(tr("Core"), hd.core_differs ? "differs" : hd.core || "",
		[...(hd.core_differs ? [["differs", tr("Differs by handheld")]] : []), ...hd.cores.map((c) => [c, c ? c : tr("Shelf's choice ({shelf_core})", { shelf_core: hd.shelf_core })])], "core") : null;
	const rows = h("table", { class: "s-facts s-hand" },
		fact(tr("Favorite"), h("label", null, h("input", { type: "checkbox", checked: r.favorite, onchange: (e) => set("favorite", e.target.checked) }), " " + tr("Show on Favorites"))),
		fact(tr("Core"), cores || (hd.core || hd.shelf_core || "—")),
		fact(tr("Name"), r.user_title ? h("span", null, r.user_title + " ", nameLink(tr("Edit")), " ", link(tr("Use the file's"), () => title("", tr("The shelf shows the file's name again."))))
			: h("span", null, tr("The file's") + " ", nameLink(tr("Give it a name")))),
		fact(tr("Buttons"), r.own_buttons ? h("span", null, tr("Its own") + " ", link(tr("Use {shelf}'s", { shelf }), () => set("reset_buttons", undefined, tr("Its buttons are {shelf}'s again.", { shelf })))) : tr("Same as {shelf}", { shelf })),
		fact(tr("Rumble"), select(tr("Rumble"), r.rumble || "", [["", tr("Same as {shelf}", { shelf })], ...Object.entries(RUMBLE)], "rumble")),
		x.tag === "N64" ? fact(tr("Pak"), select(tr("Pak"), r.pak || "", [["", tr("Same as {shelf}", { shelf })], ...Object.entries(PAK)], "pak")) : null);
	const note = hd.no_handheld ? h("p", { class: "s-note", text: tr("No handheld has started from this card yet: Core cannot be saved.") }) : null;
	// Play history, then Achievements: what the handheld keeps of its play
	const hist = h("div", { class: "s-hist" });
	const ss = r.sessions;
	if (ss.length) {
		const total = ss.reduce((n, v) => n + v.seconds, 0), by = ss.slice().sort((a, b) => a.start - b.start);
		const table = h("table", { class: "s-facts" },
			fact(tr("Times played"), ss.length.toLocaleString()),
			fact(tr("Play time"), minutes(total) + " · " + tr("about {minutes} a time", { minutes: minutes(total / ss.length) })),
			fact(tr("First played"), dateText(by[0].start)),
			fact(tr("Last played"), dateText(by[by.length - 1].start)),
			fact(tr("Recent"), by.slice(-5).reverse().map((v) => dateText(v.start, false) + ", " + minutes(v.seconds)).join(" · ")));
		const clear = link(tr("Clear"), () => {
			const row = h("p", { class: "s-ask" }, tr("Clear the play history of {name}?", { name: x.name }) + " ",
				link(tr("Clear"), () => { row.querySelectorAll("button").forEach((b) => { b.disabled = true; }); set("clear_plays", undefined, tr("Play history cleared.")); }, true), " ",
				link(tr("Cancel"), () => row.remove()));
			hist.querySelector(".s-ask")?.remove();
			hist.append(row);
		}, true);
		hist.append(h("div", { class: "s-hist-h" }, tr("Play history"), h("span", { class: "s-sa" }, clear)), table);
	} else hist.append(h("div", { class: "s-hist-h" }, tr("Play history")), h("p", { class: "s-note", text: tr("Never played.") }));
	parts.push(sec(tr("On the handheld"), false, h("div", null, rows, note, said, hist, sheetAch(x, info))));
	return parts;
}

// Achievements, from the card's list and what the library says is earned
function sheetAch(x, info) {
	if (!(info.set && info.set.achievements.length)) return null;
	const list = info.set.achievements, got = list.filter((a) => a.earned).length;
	const shown = h("div", { hidden: true });
	const toggle = h("button", { type: "button", class: "link", text: tr("Show"), onclick: () => {
		shown.hidden = !shown.hidden;
		toggle.textContent = shown.hidden ? tr("Show") : tr("Close");
		if (!shown.hidden && !shown.childElementCount) shown.append(achList(x, list, gamesCard().id));
	} });
	return h("div", { class: "s-hist" },
		h("div", { class: "s-ach-h" }, tr("Achievements: {got} of {list} earned", { got, list: list.length }), h("span", { class: "s-sa" }, toggle)),
		h("div", { class: "s-ach-bar" }, h("i", { style: "width:" + Math.round(got / list.length * 100) + "%" })), shown);
}

// The list of achievements, their badges read from the card as shown
function achList(x, list, cardId) {
	const grid = h("div", { class: "s-ach-list" });
	for (const a of list) {
		const img = h("img", { class: "s-badge", alt: "" });
		if (a.badge) bytesUrl("card_badge", { card: cardId, folder: x.folder, name: x.name, badge: a.badge }, "image/png").then((u) => { img.src = u; }, () => {});
		grid.append(h("div", { class: "s-ach" + (a.earned ? "" : " locked"), title: a.description },
			img, h("div", null, h("b", { text: a.title }), a.description),
			h("em", null, String(a.points), a.earned ? h("small", { text: tr("Earned") }) : null)));
	}
	return h("div", null, h("p", { class: "s-note", text: tr("From the card: .cheevos/{name}.set. A badge missing from the card shows blank.", { name: x.name }) }), grid);
}

$("sheet-veil").addEventListener("click", (e) => { if (e.target.id === "sheet-veil") sheetClose(); });
// Opening it: a row's ⓘ, a double-click on a row, or Return on the
// highlighted one
for (const [body, card] of [["gt-body", false], ["ct-body", true]]) {
	$(body).addEventListener("click", (e) => {
		const b = e.target.closest("[data-info]");
		if (!b) return;
		e.stopPropagation();
		openSheetFor(card, +b.dataset.info);
	}, true);
	$(body).addEventListener("dblclick", (e) => {
		const r = e.target.closest(card ? "[data-cid]" : "[data-id]");
		if (!r || e.target.closest("input, label, button")) return;
		openSheetFor(card, +(card ? r.dataset.cid : r.dataset.id));
	});
}
// Return on the table, or ⌘I anywhere on Add Files, opens the highlighted
// game's (the one the arrows and clicks last chose); nothing with several
// highlighted, as the right-click menu has no Info… then
function sheetKey(e) {
	const card = state.games.view === "card";
	if ((card ? state.games.cardSel : state.games.sel).size > 1) return false;
	const id = card ? (cardShown().find((x) => ckey(x) === state.games.cardAnchor) || {}).id : state.games.anchor;
	if (id == null) return false;
	e.preventDefault();
	openSheetFor(card, id);
	return true;
}
for (const body of ["gt-body", "ct-body"]) $(body).addEventListener("keydown", (e) => {
	if (e.key === "Enter" && !e.target.closest("input, button")) sheetKey(e);
});
document.addEventListener("keydown", (e) => {
	if (state.step !== "games" || !$("sheet-veil").hidden || !(e.metaKey || e.ctrlKey) || e.key.toLowerCase() !== "i") return;
	if (e.target.closest && e.target.closest("input[type=search], input[type=text], textarea")) return;
	sheetKey(e);
});
document.addEventListener("keydown", (e) => {
	if ($("sheet-veil").hidden) return;
	// A close-up over it: Esc leaves its full screen, then it; the sheet's
	// keys wait
	if (closeUp.el) {
		if (e.key !== "Escape") return;
		e.preventDefault();
		e.stopPropagation();
		if (closeUp.full) { closeUp.full.remove(); closeUp.full = null; } else closeUpShut();
		return;
	}
	// (Esc in a rename's name is that rename's Cancel)
	const pane = $("sheet").querySelector(".s-pane");
	if (e.key === " " && !pane && sm.list.length && !(e.target.closest && e.target.closest("input, select, textarea, button, video, summary"))) {
		e.preventDefault();
		smToggle(Math.max(0, sm.index));
		return;
	}
	if (e.key === "Escape" && pane) { e.preventDefault(); e.stopPropagation(); paneEsc(pane); }
	else if (pane) return;
	else if (e.key === "Escape" && !(e.target.closest && e.target.closest(".s-ask"))) { e.preventDefault(); e.stopPropagation(); sheetClose(); }
	else if ((e.key === "ArrowLeft" || e.key === "ArrowRight") && !(e.target.closest && e.target.closest("input, select, textarea, video"))) {
		e.preventDefault();
		sheetStep(e.key === "ArrowLeft" ? -1 : 1);
	}
}, true);

// The EmulationStation lists over the games selected (games.rs's media): how
// many lists, how many games have media, and the covers' and videos' bytes;
// a list whose every game is selected brings all its media (esmedia.rs)
// Each gamelist's games in a look, counted once for it
const LIST_SIZES = new WeakMap();
function listSizes(scan) {
	let m = LIST_SIZES.get(scan);
	if (!m) {
		m = new Map();
		for (const x of scan.games) if (x.media) m.set(x.media.list, (m.get(x.media.list) || 0) + 1);
		LIST_SIZES.set(scan, m);
	}
	return m;
}
function mediaOf() {
	const scan = state.games.scan;
	if (memo && memo.media) return memo.media;
	const out = { lists: 0, games: 0, entries: 0, covers: 0, videos: 0 };
	if (memo) memo.media = out;
	if (!scan || !scan.lists) return out;
	const on = picked().filter((x) => x.game.card !== "same" && x.game.media);
	const by = new Map();
	for (const x of on) {
		const li = x.game.media.list;
		if (!by.has(li)) by.set(li, []);
		by.get(li).push(x.game);
	}
	for (const [li, games] of by) {
		const all = listSizes(scan).get(li) || 0, art = games.filter((x) => !state.games.artOff.has(shelfOf(x)));
		out.lists++;
		out.games += art.length;
		if (art.length === all) {
			const l = scan.lists[li];
			out.entries += l.entries;
			out.covers += l.covers;
			out.videos += l.videos;
		} else {
			out.entries += games.filter((x) => x.media.entry).length;
			out.covers += art.reduce((n, x) => n + x.media.covers, 0);
			out.videos += art.reduce((n, x) => n + x.media.videos, 0);
		}
	}
	return out;
}

// What the media step asks the job for (esmedia.rs's Bring)
function mediaPick() {
	const w = state.games.media;
	return { details: w.details, covers: w.covers, videos: w.videos,
		coverLevel: w.coverShrink ? w.coverLevel : null,
		videoLevel: w.videoShrink && state.games.encoder ? w.videoLevel : null,
		downloadArt: !!state.games.dlArt };
}

// The games copied that lack artwork to download while copying, and how many kinds each lacks
function artLacks() {
	const a = state.games.art, ss = ssOn();
	return picked().filter((x) => x.game.card !== "same").map((x) => {
		const m = x.game.media || {}, mine = MINE.get(x.game.path) || {}, d = a.dl.get(artKey(x.game, false)) || {}, st = artState(x.game, false);
		const box = !mine.art && (st === "missing" || (st === "none" && ss)) ? 1 : 0, det = ss && a.det && !mine.det && !m.entry && !d.details ? 1 : 0, vid = ss && a.vid && !mine.vid && !m.videos && !d.video ? 1 : 0;
		return { x, box, det, vid, n: box + det + vid };
	}).filter((x) => x.n);
}
// Where missing artwork comes from while copying (artwork.rs)
function artSource() {
	return { ss: ssOn(), video: state.games.art.vid, details: state.games.art.det, prefer: ssPrefer() };
}

// How small box art and videos get at each level: measured from a sample of the look's own (main.rs, media_shares), the
// videos' only once they're to be made smaller, as it takes a while. Until then, and for videos that can't be read
// before they're copied, the usual: the videos' as 24 of a backup's 20,089 came to, the box art's about
const COVERS_USUAL = { original: 1, lossless: .85, sharp: .55, balanced: .4, smallest: .25 };
const VIDEOS_USUAL = { light: .9, balanced: .83, small: .67, smallest: .56 };
// (wait: the box art's only. The videos' start as the size slider moves and take up to minutes: nothing waits for them,
// the usual shown until they're in)
const mediaShares = { of: null, covers: null, videos: null, wait: 0 };
function askShares() {
	const g = state.games, w = g.media, s = mediaShares;
	if (!g.scan || g.scanning || g.mediaLooking) return;
	if (s.of !== g.scan.id) Object.assign(s, { of: g.scan.id, covers: null, videos: null, wait: 0, asked: {} });
	const lists = g.scan.lists || [];
	const ask = (what, on, videos) => {
		if (!on || s.asked[what] || !lists.some((l) => l[what])) return;
		const of = s.of;
		s.asked[what] = true; if (!videos) s.wait += 1;
		const end = (r) => { if (s.of !== of) return; s[what] = r && Object.keys(r).length ? r : null; if (!videos) s.wait -= 1; render(); };
		invoke("media_shares", { scan: of, videos }).then(end, () => end(null));
	};
	ask("covers", w.covers, false);
	// (whether this computer can make videos smaller is known first)
	if (g.encoder === undefined) askEncoder();
	ask("videos", w.videos && w.videoShrink && g.encoder, true);
}
const coversShare = (level) => (mediaShares.covers || COVERS_USUAL)[level] ?? 1;
const videosShare = (level) => (mediaShares.videos || VIDEOS_USUAL)[level] ?? 1;

// What the media step brings, in bytes as copied, for the space bar; and as it is in the games' folders
const coversNow = () => { const w = state.games.media; return w.covers ? coversShare(w.coverShrink ? w.coverLevel : "original") : 0; };
const videosNow = () => { const w = state.games.media; return w.videos ? w.videoShrink && state.games.encoder !== null ? videosShare(w.videoLevel) : 1 : 0; };
function mediaBytes() {
	const m = mediaOf();
	return m.covers * coversNow() + m.videos * videosNow();
}
function mediaBytesFull() {
	const w = state.games.media, m = mediaOf();
	return (w.covers ? m.covers : 0) + (w.videos ? m.videos : 0);
}
// (none until it answers; one that can't answer has none to offer)
function askEncoder() {
	const g = state.games;
	if (g.encoder !== undefined) return;
	g.encoder = null;
	invoke("video_encoder").then((e) => { g.encoder = e; render(); }, () => {});
}

// Each level's words (shrink.rs's CoverLevel, VideoLevel): a cover shrunk
// to the 512 ZyperOS draws it at, at most (src/artshrink.c); a video fitted
// inside its box at its own shape, 30 frames a second at most
const COVER_LEVELS = {
	lossless: tr("Shrunk to the size ZyperOS draws a cover at, 512 on its longest edge, every color kept."),
	sharp: tr("Shrunk to the size ZyperOS draws it at, 256 colors at high quality. A JPEG at 88."),
	balanced: tr("Shrunk to the size ZyperOS draws it at, 256 colors, as pngquant's quality 40–60. On a handheld's screen you cannot tell them apart."),
	smallest: tr("Shrunk to the size ZyperOS draws it at, the fewest colors pngquant's quality 20–45 allows: some banding in skies."),
};
// (box, x264's crf, sound kbit/s): shrink.rs's VideoLevel::how
// The same, in a line under the pane's switches
// (all drawn at the size ZyperOS shows a cover, 512 on its longest edge)
const COVER_SHORT = { lossless: tr("512 px, every color"), sharp: tr("512 px, 256 colors"), balanced: tr("512 px, 256 colors"), smallest: tr("512 px, fewest colors") };
const VIDEO_LEVELS = { light: ["640×480", 23, 128], balanced: ["640×480", 26, 96], small: ["480×360", 28, 96], smallest: ["320×240", 28, 96] };

function renderMedia() {
	const w = state.games.media, m = mediaOf();
	const g = state.games;
	// From the start, and with no game folder: what to bring is chosen
	// before the look, which reads only what's switched on
	$("media-pane").hidden = false;
	renderFolds();
	renderMediaLooking();
	const looked = mediaLooked();
	askEncoder();
	const enc = g.encoder;
	// Before a look, or one that didn't read it: nothing to say yet
	const known = (k) => g.scan && picked().length && looked[k] && w[k];
	// Found: how many of the selected games have each, its size in its hover
	const sel = picked().filter((x) => x.game.card !== "same" && x.game.media).map((x) => x.game.media);
	const n = { details: sel.filter((d) => d.entry).length, covers: sel.filter((d) => d.covers).length, videos: sel.filter((d) => d.videos).length };
	const what = {
		details: !known("details") ? "" : String(n.details),
		covers: !known("covers") ? "" : String(n.covers),
		videos: !known("videos") ? "" : String(n.videos),
	};
	const whatTip = {
		details: !known("details") ? "" : m.lists ? trn(m.lists, "From {lists} game list.", "From {lists} game lists.", { lists: m.lists.toLocaleString() }) : tr("No game lists found."),
		covers: !known("covers") ? "" : m.covers ? tr("{size} of box art.", { size: size(m.covers) }) : tr("None found."),
		videos: !known("videos") ? "" : m.videos ? tr("{size} of videos.", { size: size(m.videos) }) : tr("None found."),
	};
	for (const b of document.querySelectorAll("#media-pane [data-media]")) {
		const k = b.dataset.media;
		// (one read and not there can't be brought; else it can be chosen)
		const has = !known(k) || (k === "details" ? !!m.lists : !!m[k]);
		b.disabled = !has;
		b.setAttribute("aria-checked", has && w[k]);
		b.closest(".media-row").classList.toggle("off", !has || !w[k]);
		const wh = b.closest(".media-row").querySelector("[data-what]");
		wh.textContent = what[k];
		wh.title = whatTip[k];
	}
	$("media-pane").querySelector("[data-media=details]").title = tr("Merged into the card's own game list, paths fixed for games compressed to .chd or .hive.");
	const cl = $("cover-level");
	cl.hidden = false;
	cl.disabled = !w.covers;
	cl.value = w.coverShrink ? w.coverLevel : "";
	cl.title = w.coverShrink ? COVER_LEVELS[w.coverLevel] : tr("As they are in the games' folders.");
	const vl = $("video-level");
	vl.hidden = false;
	vl.disabled = !w.videos;
	for (const o of vl.options) if (o.value) o.disabled = !enc;
	vl.value = enc && w.videoShrink ? w.videoLevel : "";
	const [box, , abr] = VIDEO_LEVELS[w.videoLevel];
	vl.title = !enc ? tr("Videos cannot be made smaller on this system.") : !w.videoShrink ? tr("As they are in the games' folders.")
		: tr("H.264 at 30 frames a second, fitted inside {box} the way each is shaped, never stretched or padded. Sound at most {abr} kbit/s. Never more bits a second than the original.", { box, abr });
	const say = [];
	if (w.covers && w.coverShrink) say.push(tr("box art {COVER_SHORT}", { COVER_SHORT: COVER_SHORT[w.coverLevel] }));
	if (w.videos && enc && w.videoShrink) say.push(tr("videos {box}", { box }));
	$("media-level-what").textContent = say.length ? tr("Smaller: {say}", { say: say.join(" · ") }) : "";
	$("media-note").textContent = w.videos && enc === null ? tr("Videos stay Original on this system.") : "";
	renderDl();
	$("media-head").title = tr("Manuals and screenshots stay behind: ZyperOS shows neither. Each cover and video made smaller is kept, so a second card takes them from there.");
}

// The games selected against the card's free room, and what compressing
// saves of it
function renderSpace() {
	const g = state.games;
	const card = selected();
	const on = picked().filter((x) => x.game.card !== "same");
	const need = basicBytes();
	// (Compression Settings has it too, always for what's being added)
	const onCard = g.view === "card" && state.step === "games";
	const saved = on.reduce((n, x) => n + Math.max(0, x.game.bytes - x.bytes), 0);
	const box = $("gt-free");
	// A card about to be erased: the room ZyperOS will leave for games
	const room = gamesFirst() && card ? gamesRoom(card) : null;
	renderSpace.over = false;
	box.hidden = $("gt-tools").hidden || !card || (room ? false : card.free_bytes == null);
	renderDelete();
	renderProbs();
	if (box.hidden) return;
	const total = card.size_bytes, free = room ? room.bytes : card.free_bytes + cardFreed(), used = total - free;
	const pct = (n) => Math.max(0, Math.min(100, n / total * 100)) + "%";
	// (one bar, kept: its parts ease to their new widths on the spring as games are selected, never jumping)
	const bar = box.querySelector(":scope > .free-bar") || h("span", { class: "free-bar" }, h("i", { class: "used" }), h("i", { class: "need" }));
	const [usedI, needI] = bar.children;
	const ease = (el, left, width) => {
		const from = [el.style.left, el.style.width];
		if (from[0] === left && from[1] === width) return;
		const was = el.isConnected ? [getComputedStyle(el).left, getComputedStyle(el).width] : null;
		el.style.left = left; el.style.width = width;
		if (was && !matchMedia("(prefers-reduced-motion: reduce)").matches)
			el.animate([{ left: was[0], width: was[1] }, { left, width }], { duration: 520, easing: REF_SPRING });
	};
	ease(usedI, "0%", pct(used));
	let text, tip, near = false;
	if (onCard) {
		// (Audio and Video's list: its folders selected)
		const sel = state.av.kind === "audio" ? (state.av.card || []).filter((x) => state.av.cdel.has(x.kind + "\n" + x.name)) : cardPicked();
		const frees = sel.reduce((t, x) => t + x.bytes + (x.art || 0) + (x.video || 0), 0);
		text = sel.length ? tr("{size} free", { size: size(free) }) + " · " + trn(sel.length, "deleting {sel} frees {size}", "deleting {sel} frees {size}", { sel: sel.length.toLocaleString(), size: size(frees) }) : (cardFreed() ? tr("{size} free after deletions", { size: size(free) }) : tr("{size} free of {cardGB}", { size: size(free), cardGB: cardGB(total) }));
		tip = tr("Space on the card. Deleting the selected games frees their files, box art, videos and saves.");
		ease(needI, pct(used), "0%");
	} else {
		renderSpace.over = need > free;
		// amber once what's selected fills the card past 85%, red past full (the user, 2026-12-21)
		near = !renderSpace.over && used + need > total * 0.85;
		ease(needI, pct(used), pct(Math.min(need, free)));
		const of = room ? (room.exact ? tr("{size} free", { size: size(free) }) : tr("~ {size} free", { size: size(free) })) : freeSaid(free);
		text = renderSpace.over ? tr("{size} will not fit", { size: size(need - free) }) : of + " · " + tr("{size} selected", { size: size(need) });
		tip = (renderSpace.over ? tr("Needs {size}, {of}. Card space and the size of what's selected, compressed", { size: size(need), of }) : tr("Card space and the size of what's selected, compressed")) + (saved > 0 ? " · " + tr("Compressing saves ~ {size}", { size: size(saved) }) : "");
	}
	box.classList.toggle("over", renderSpace.over);
	box.classList.toggle("near", near);
	// (the words alone change when the bar's already there)
	if (bar.parentNode !== box || box.lastChild === bar) box.replaceChildren(bar, text);
	else if (box.dataset.said !== text) box.lastChild.textContent = text;
	box.dataset.said = text;
	// (what of it is the free space alone: all the Games list shows, addfiles.js freeShort)
	box.dataset.short = !onCard && (renderSpace.over || room && !room.exact) ? "" : tr("{size} free", { size: size(free) });
	box.title = tip;
}

// The room for games ZyperOS leaves on `card` once erased ({bytes, exact}):
// worked out from the image the write takes once it is here (games_room),
// and till then about the card's size less the last image seen for this
// handheld; asked once for each card, image and size
function gamesRoom(card) {
	const g = state.games;
	// (ZyperOS on it: what is left is read from the card itself)
	if (state.install && state.install.how === "done" && card.volume && card.free_bytes != null) return { bytes: card.free_bytes, exact: true };
	const image = state.source === "file" && state.image ? state.image.path : null;
	const key = [state.device, card.id, card.size_bytes, image, !!(state.prefetch && state.prefetch.ready)].join("|");
	// (with no handheld chosen yet, there is no image to ask about)
	if (state.device && g.roomKey !== key) {
		g.roomKey = key;
		invoke("games_room", { device: state.device, size: card.size_bytes, image }).then((r) => {
			if (g.roomKey !== key || r == null) return;
			g.room = { key, bytes: r };
			try { localStorage.setItem(SYSTEM_BYTES + state.device, String(card.size_bytes - r)); } catch (_) {}
			renderSoon();
		}, () => {});
	}
	if (g.room && g.room.key === key) return { bytes: g.room.bytes, exact: true };
	let system = 0;
	try { system = Number(localStorage.getItem(SYSTEM_BYTES + state.device)) || 0; } catch (_) {}
	return { bytes: Math.max(0, card.size_bytes - system), exact: false };
}

// The BIOS files the games selected need that are neither on the card nor going on it: [system, file, how many games]
function biosLeftSaid() {
	return biosNeeded().filter(([b, n]) => {
		if (b.optional || !n) return false;
		const mine = biosMine(b.key), there = biosOnCard(b.key);
		return !(mine && mine.good && !state.games.biosSkip.has(b.key)) && !(there && there.good) && !biosComing(b);
	}).map(([b, n]) => [b.tag, biosFile(b), n]);
}

// What can't be added, and why: a game no shelf is known for, a file left
// out, a game refused when it was checked
function cantAdd() {
	const g = state.games;
	const scan = g.scan;
	if (!scan) return [];
	const inPaths = (p) => g.paths.some((r) => under(p, r));
	const out = [];
	for (const x of scan.games) {
		if (!inPaths(x.path)) continue;
		if (!x.tag) out.push({ path: x.path, name: x.name, noShelf: true, why: x.choices.length
			? tr("could be for {choices}: move it to a folder named for its system, then add the folder again", { choices: trList(x.choices.map((t) => SHELF_NAME[t])) })
			: tr("is for no shelf the card has") });
		else if (g.refused.has(x.id)) out.push({ path: x.path, name: x.name, tag: x.tag, why: g.refused.get(x.id) });
	}
	for (const l of scan.left_out) if (inPaths(l.path) && !holdsNone(l)) out.push({ path: l.path, name: l.path.split(/[\\/]/).pop(), why: l.why });
	return out;
}
// (an archive with nothing in it for a system ZyperOS has: there is nothing to put right)
const holdsNone = (l) => l.why.endsWith("no game ZyperOS can play");
// What was added that ZyperOS has no system for, the most first: { name, n, unit, dirs }, by system where the folder and
// its files say which (foreign.rs), else by folder. No problem: none of it can be fixed
function notSupported() {
	const g = state.games, by = new Map(), add = (key, name, unit, dir, n) => { const x = by.get(key) || { name, unit, n: 0, dirs: [] }; x.n += n; if (!x.dirs.includes(dir)) x.dirs.push(dir); by.set(key, x); };
	if (!g.scan) return [];
	const inPaths = (p) => g.paths.some((r) => under(p, r));
	for (const f of g.scan.foreign || []) if (inPaths(f.dir) || g.paths.some((r) => under(r, f.dir))) add("s" + f.system, f.system, "game", f.dir, f.files);
	for (const l of g.scan.left_out) if (holdsNone(l) && inPaths(l.path)) { const d = dirOf(l.path); add("d" + d, lastPart(d), "file", d, 1); }
	return [...by.values()].sort((a, b) => b.n - a.n);
}
const notSupportedN = (l) => { const n = l.reduce((t, x) => t + x.n, 0); return l.every((x) => x.unit === "game") ? (trn(n, "{n} game", "{n} games", { n: n.toLocaleString() })) : (trn(n, "{n} file", "{n} files", { n: n.toLocaleString() })); };
const notSupportedWhy = (l) => l.every((x) => x.unit === "game") ? trn(l.length, "ZyperOS does not have this system, so its games will not be copied.", "ZyperOS does not have these systems, so their games will not be copied.")
	: tr("ZyperOS does not have a system for these files, so they will not be copied.");

// Rows by place, for the Finder-like choosing
function tableIds() {
	return (renderTable.games || []).map((x) => x.id);
}

function chooseRow(id, e) {
	const g = state.games;
	const ids = tableIds();
	if (e.shiftKey && g.anchor != null && ids.includes(g.anchor)) {
		const a = ids.indexOf(g.anchor), b = ids.indexOf(id);
		if (!(e.metaKey || e.ctrlKey)) g.sel.clear();
		for (const k of ids.slice(Math.min(a, b), Math.max(a, b) + 1)) g.sel.add(k);
	} else if (e.metaKey || e.ctrlKey) {
		if (g.sel.has(id)) g.sel.delete(id); else g.sel.add(id);
		g.anchor = id;
	} else {
		g.sel = new Set([id]);
		g.anchor = id;
	}
}

// Ticks a set of games all one way: on unless every one is on already
function tickAll(ids, on) {
	const g = state.games;
	// (a migration's games that are on the card already have no box: they are not copied again)
	if (window.zMigTo) { const have = new Set(g.scan.games.filter(window.zMigTo.have).map((x) => x.id)); ids = ids.filter((id) => !have.has(id)); }
	if (on === undefined) on = ids.some((id) => !g.on.has(id));
	// (by hand: a migration's Review replaces no game the player took out)
	const at = new Map(g.scan ? g.scan.games.map((x) => [x.id, x.path]) : []);
	for (const id of ids) { if (on) g.on.add(id); else g.on.delete(id); g.hand.set(at.get(id), on); }
}

// A pick closes the pane it came from; Cancel leaves it open
function pickedGames(paths) {
	if (paths && paths.length) popClose();
	addGamePaths(paths);
}
$("games-folders").addEventListener("click", async () => {
	const k = $("add-menu").anchor && $("add-menu").anchor.dataset.addmenu;
	if (k) { $("add-menu").hidden = true; return avPick(k, true); }
	try { pickedGames(await invoke("pick_games", { folders: true })); } catch (e) { state.games.error = String(e); render(); }
});
// PICO-8: the same picker and check as Extras' row; PortMaster: on, its
// release asked for again if GitHub didn't answer before
// Add PICO-8 picks the zip; PICO-8 ✓ (or !) takes it off again
$("games-pico8").addEventListener("click", async () => {
	if (state.pico8Checking) return;
	if (state.pico8) { state.pico8 = null; return render(); }
	window.zExplain.pico8(async () => {
		let path;
		try { path = await invoke("pick_pico8"); } catch (e) { state.games.error = String(e); render(); return; }
		if (path) usePico8(path);
	});
});
$("games-pm").addEventListener("click", () => {
	if (state.portmaster) { state.portmaster = false; return render(); }
	// (its size, for the window: asked for as it opens)
	if (!state.pmRelease) findPortMaster();
	window.zExplain.portmaster(() => {
		state.portmaster = true;
		if (!state.pmRelease) findPortMaster();
		render();
	});
});
$("games-files").addEventListener("click", async () => {
	const k = $("add-menu").anchor && $("add-menu").anchor.dataset.addmenu;
	if (k) { $("add-menu").hidden = true; return avPick(k, false); }
	try { pickedGames(await invoke("pick_games", { folders: false })); } catch (e) { state.games.error = String(e); render(); }
});
$("game-sources").addEventListener("click", (e) => {
	const x = e.target.closest("[data-path]");
	if (x) removeGamePath(x.dataset.path);
});
$("gt-search").addEventListener("input", (e) => { state.games.search = e.target.value; render(); });
$("gt-hide-there").addEventListener("change", (e) => { state.games.hideThere = e.target.checked; render(); });
$("gt-all").addEventListener("change", (e) => {
	tickAll(shownGames().map((x) => x.id), e.target.checked);
	render();
});
for (const b of document.querySelectorAll(".gt-sort[data-sort]")) {
	b.addEventListener("click", () => sortClick(state.games.sort, b.dataset.sort, ["size", "made", "zart", "zall"]));
}
for (const b of ["gt-body", "ct-body"]) $(b).addEventListener("mousedown", (e) => { if (e.shiftKey) e.preventDefault(); });
// Every system shown opened, or closed: the arrow over theirs, and Option with one's own
function foldGames(open) {
	const g = state.games;
	for (const t of new Set(shownGames().map((x) => x.tag))) if (open) g.open.add(t); else g.open.delete(t);
}
function foldArrow(b, open, off) {
	b.classList.toggle("open", open);
	b.classList.toggle("off", off);
	b.disabled = off;
	b.setAttribute("aria-expanded", String(open));
	b.title = open ? tr("Close every system") : tr("Open every system");
	b.setAttribute("aria-label", b.title);
}
$("gt-fold").addEventListener("click", () => { foldGames(!$("gt-fold").classList.contains("open")); render(); });
$("gt-body").addEventListener("click", (e) => {
	const g = state.games;
	const discs = e.target.closest("[data-discs]");
	if (discs) {
		const id = +discs.dataset.discs;
		if (g.discsOpen.has(id)) g.discsOpen.delete(id); else g.discsOpen.add(id);
		return render();
	}
	const groupTick = e.target.closest("[data-group-tick]");
	if (groupTick) {
		const tag = groupTick.dataset.groupTick;
		tickAll(shownGames().filter((x) => x.tag === tag).map((x) => x.id), groupTick.checked);
		return render();
	}
	const group = e.target.closest(".gt-group");
	if (group) {
		if (e.target.closest(".gt-tick")) return;
		const tag = group.dataset.group;
		// anywhere on it opens or closes it (with Option, every system as it). Its name used to show it alone, which
		// took every other system off the list with nothing saying so (the user, 2026-12-23); the Filter shows one alone
		if (e.altKey) foldGames(!g.open.has(tag)); else if (g.open.has(tag)) g.open.delete(tag); else g.open.add(tag);
		return render();
	}
	const row = e.target.closest(".gt-game");
	if (!row) return;
	const id = +row.dataset.id;
	const tick = e.target.closest("[data-tick]");
	if (tick) {
		// A box of a game among several chosen ticks them all; shift-click
		// ticks every game from the last box clicked, as Beehive's queue
		const ids = tableIds();
		if (g.sel.has(id) && g.sel.size > 1) tickAll([...g.sel], tick.checked);
		else if (e.shiftKey && g.tickAnchor != null && ids.includes(g.tickAnchor)) {
			const a = ids.indexOf(g.tickAnchor), b = ids.indexOf(id);
			tickAll(ids.slice(Math.min(a, b), Math.max(a, b) + 1), tick.checked);
		} else tickAll([id], tick.checked);
		g.tickAnchor = id;
		return render();
	}
	if (e.target.closest(".gt-tick")) return;
	chooseRow(id, e);
	$("gt-body").focus({ preventScroll: true });
	render();
});
// ⌘A chooses every game shown; Space ticks (or unticks) the games chosen;
// the arrows move the choice, shift with them adding to it
$("gt-body").addEventListener("keydown", (e) => {
	const g = state.games;
	const ids = tableIds();
	if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === "a") {
		e.preventDefault();
		g.sel = new Set(ids);
		return render();
	}
	if (e.key === " " && g.sel.size) {
		e.preventDefault();
		tickAll([...g.sel]);
		return render();
	}
	if ((e.key === "ArrowDown" || e.key === "ArrowUp") && ids.length) {
		e.preventDefault();
		const at = ids.indexOf(g.anchor);
		const next = ids[Math.max(0, Math.min(ids.length - 1, at < 0 ? 0 : at + (e.key === "ArrowDown" ? 1 : -1)))];
		if (e.shiftKey) g.sel.add(next); else g.sel = new Set([next]);
		g.anchor = next;
		render();
		showRow($("gt-body"), "g" + next);
	}
});

// Compress now, in the list's toolbar: off each time the installer opens
function renderCompressNow() {
	const g = state.games;
	const can = (!!g.scan && pickedConvertible().length > 0) || avChanges();
	$("cz").hidden = g.view !== "add" || (!g.scan && !avPicks().length) || state.basic;
	$("cz-sw").setAttribute("aria-checked", String(!!state.compressNow));
	$("cz-sw").disabled = !can && !state.compressNow;
	aheadSync();
}
$("cz-sw").addEventListener("click", () => {
	state.compressNow = !state.compressNow;
	if (!state.compressNow) { aheadSend([], null); avAheadSend([]); }
	render();
});
// Its options: the games' music quality, as the Compression Settings
// page's slider sets it
$("cz-opt").addEventListener("click", (e) => {
	e.stopPropagation();
	const pop = $("cz-pop");
	if (!pop.hidden) { pop.hidden = true; return; }
	// One choice per kind, never per game or album: the games' music (its
	// game count), and each kind of audio and video selected (its files)
	const rows = [];
	const hives = picked().filter((x) => x.make === "hive").length;
	if (hives) {
		const sel = h("select", { "aria-label": tr("Game music") });
		for (const q of QUALITY) sel.append(h("option", { value: q.id, text: q.name }));
		sel.value = state.games.preset;
		sel.addEventListener("change", () => { state.games.preset = sel.value; render(); });
		rows.push(h("label", { class: "cz-row" }, h("span", { text: tr("Game music") }, h("small", { text: (trn(hives, "{hives} game", "{hives} games", { hives: hives.toLocaleString() })) })), sel));
	}
	const groups = avCzGroups();
	for (const [g, label, , os] of AV_CZ) {
		if (!groups[g].length) continue;
		const sel = h("select", { "aria-label": label });
		sel.innerHTML = avOptions(os, state.av.cz[g]);
		sel.disabled = state.av.cz.copy && g !== "menu";
		sel.addEventListener("change", () => { state.av.cz[g] = sel.value; render(); });
		rows.push(h("label", { class: "cz-row" }, h("span", { text: label }, h("small", { text: (trn(groups[g].length, "{groups} file", "{groups} files", { groups: (groups[g].length).toLocaleString() })) })), sel));
	}
	pop.replaceChildren(h("p", { class: "cz-h", text: tr("Compress options") }), ...rows,
		h("p", { class: "menu-note", text: tr("Smaller files remain unchanged") }),
		h("p", { class: "menu-note", text: tr("More options on the Compression Settings page") }));
	const r = e.currentTarget.getBoundingClientRect();
	pop.style.top = r.bottom + 6 + "px";
	pop.hidden = false;
	// (inside the window, at its own width)
	pop.style.left = Math.max(8, Math.min(r.left - 8, innerWidth - pop.offsetWidth - 8)) + "px";
});
document.addEventListener("click", (e) => { const pop = $("cz-pop"); if (!pop.hidden && !e.composedPath().includes(pop)) pop.hidden = true; });
document.addEventListener("keydown", (e) => { if (e.key === "Escape") $("cz-pop").hidden = true; });

function renderGames(card) {
	renderCompressNow();
	$("skip-games").hidden = !state.afterWrite;
	if (state.step !== "games") return;
	renderBios();
	const g = state.games;
	// The card's files read once, as Add Files opens or the card changes:
	// each folder's games are looked for in them (cardindex.rs)
	// (none for a card about to be erased: nothing on it)
	const first = gamesFirst();
	if (first) card = null;
	cardIndexFor(card);
	cardGamesFor(card);
	$("card-changed").hidden = !g.cardChanged;
	$("games-table").classList.toggle("erased", first);
	$("gt-hide-there").closest("label").hidden = first;
	$("games-pico8").hidden = !extrasHere();
	$("games-pm").hidden = !extrasHere() || !PORTS[state.device];
	renderExtraLinks();
	// Looked through for another card: again, for this one
	if (g.scan && (card ? g.scanCard !== card.id : g.scanCard != null) && !g.scanning) scanGames();
	// The folders picked, each with its x
	const sources = $("game-sources");
	const key = JSON.stringify(g.paths);
	if (sources.dataset.key !== key) {
		sources.replaceChildren(...g.paths.map((path) => {
			const r = document.createElement("div");
			r.className = "game-source";
			const t = document.createElement("span");
			t.textContent = pathShown(path);
			const x = document.createElement("button");
			x.className = "x";
			x.type = "button";
			x.dataset.path = path;
			x.title = tr("Remove");
			x.setAttribute("aria-label", tr("Remove {pathShown}", { pathShown: pathShown(path) }));
			x.innerHTML = "&times;";
			t.title = pathShown(path);
			r.append(t, x);
			return r;
		}));
		sources.dataset.key = key;
	}
	$("games-drop").textContent = TAURI ? tr("folders or files, or drop them on this window") : tr("folders or files");
	$("drop-hint").textContent = $("games-drop").textContent;
	$("drop-sub").textContent = tr("Each game is copied to its system's shelf, and each BIOS file to the card's Bios folder.");
	const status = $("games-status");
	const scan = g.scan;
	status.hidden = !scan;
	if (scan) {
		const all = addable(), on = picked();
		status.textContent = trn(all.length, "{all} game", "{all} games", { all: all.length.toLocaleString() }) + " · " + trn(on.length, "{on} selected", "{on} selected", { on: on.length.toLocaleString() }) + (scan.cut ? " · " + tr("The look stopped at 500,000 files: pick fewer folders.") : "");
	}
	renderFolds();
	renderWait();
	renderTable();
	// With the table, the count goes on its search line
	const tools = !$("gt-tools").hidden;
	$("gt-count").textContent = !tools ? "" : g.view === "card" ? (g.cardGames ? tr("{cardMatching} on the card", { cardMatching: cardMatching().length.toLocaleString() }) + " · " + trn(cardMatching().filter((x) => g.cardOn.has(ckey(x))).length, "{cardMatching} selected", "{cardMatching} selected", { cardMatching: cardMatching().filter((x) => g.cardOn.has(ckey(x))).length.toLocaleString() }) + (justN() ? " · " + tr("{justN} just added", { justN: justN() }) : "") : "") : status.textContent;
	renderAvList();
	renderHl();
	if (tools) status.hidden = true;
	// What ZyperOS has no system for: nothing to fix, so only named
	const none = notSupported(), noKey = JSON.stringify(none);
	// (the computer's: not over the card's own list)
	const onCard = g.view === "card";
	$("games-none").hidden = onCard || !none.length;
	if ($("games-none").dataset.key !== noKey) {
		$("games-none").dataset.key = noKey;
		$("games-none-title").textContent = none.length ? tr("{notSupportedN} not supported: {namesOf}", { notSupportedN: notSupportedN(none), namesOf: namesOf(none.map((x) => x.name)) }) : "";
		$("games-none-list").replaceChildren(...none.map((x) => h("li", { text: x.name + " · " + plural(x.n, x.unit, x.unit + "s"), title: x.dirs.join("\n") })), ...(none.length ? [h("li", { text: notSupportedWhy(none) })] : []));
	}
	// What can't be added, and why
	const left = cantAdd();
	$("games-left").hidden = onCard || !left.length;
	$("games-left-title").textContent = trn(left.length, "{left} file cannot be added", "{left} files cannot be added", { left: left.length.toLocaleString() });
	const leftKey = JSON.stringify([left.length, left[0] && left[0].path, left[left.length - 1] && left[left.length - 1].why]);
	const ul = $("games-left-list");
	if (ul.dataset.key !== leftKey) {
		ul.replaceChildren(...left.slice(0, 500).map((l) => {
			const li = document.createElement("li");
			li.textContent = l.name + " " + trSaid(l.why);
			li.title = l.path;
			return li;
		}));
		ul.dataset.key = leftKey;
	}
}

// ---- choices ---------------------------------------------------------------

// The device, chosen by hand or named by a card or an image file: what to do
// is chosen again for it
function setDevice(id, byHand) {
	state.device = id;
	// (the card said its handheld past the handheld page: gone on with it)
	if (FLOW.indexOf(state.step) > FLOW.indexOf("device")) state.deviceOk = id;
	state.deviceByHand = byHand;
	refreshAction(selected());
	if (byHand) try { localStorage.setItem(LAST_HANDHELD, id); } catch (_) { /* not kept */ }
}

// The handheld last chosen by hand, chosen again when the installer opens.
// Not as by hand: a card put in that says its handheld still chooses it
const LAST_HANDHELD = "zyperos-installer.handheld";
function lastHandheld() {
	let id = null;
	try { id = localStorage.getItem(LAST_HANDHELD); } catch (_) { /* none kept */ }
	return id && offered().includes(id) ? id : null;
}

// A card chosen: its device, unless the device was chosen by hand or isn't
// offered; and what to do, again
function cardChanged() {
	state.cardLeft = false;
	state.cardKey = (inPlace() || {}).key || "";
	state.cardSize = (inPlace() || {}).size_bytes;
	state.cardWrite = null;
	// The stock card's question is for that card as the card chosen: another
	// card chosen, or none, unticks it
	if (!inPlace() || !stockAgreed(inPlace())) state.stockOk = null;
	const card = selected();
	// GitHub asked again for a Flash Drive's update, once it couldn't answer
	for (const k of Object.keys(state.drive)) if (state.drive[k].error) delete state.drive[k];
	const d = cardDevice(card);
	if (d && !state.deviceByHand && offered().includes(d)) state.device = d;
	refreshAction(card);
	state.dark = false;
	render();
}

async function refresh() {
	// (the card is being opened for a write, its volumes unmounted: not a change of the player's)
	if (state.opening) return;
	// One look at a time: a look that takes longer than the two seconds
	// between them is waited for, not piled on
	// (the finished page too: how full the card is, one taken out, one put back)
	const waiting = () => state.screen === "finished"
		|| (state.screen === "working" && state.chain);
	if ((state.screen !== "main" && !waiting()) || state.looking) return;
	state.looking = true;
	let cards;
	try { cards = await invoke("list_cards"); } catch (_) { return; } finally { state.looking = false; }
	const again = state.listed;
	state.listed = true;
	if (waiting()) {
		state.cards = cards;
		left(cards);
		if (state.chain) return chainCard(cards.find((c) => c.id === state.chain.job.card.id));
		zEnd.cards();
		return;
	}
	if (state.screen !== "main") return;
	// A card put in or taken out since the last look (not the first look's)
	if (again) {
		const was = new Set(state.cards.map((c) => c.id)), now = new Set(cards.map((c) => c.id));
		if (cards.some((c) => !was.has(c.id))) sfx("cardIn");
		else if (state.cards.some((c) => !now.has(c.id))) sfx("cardOut");
	}
	// (the cards as they were: the page is drawn again only when what the look found differs,
	// not every two seconds; a page with thousands of rows was drawn again each time)
	const same = again && JSON.stringify(cards) === JSON.stringify(state.cards), gone = state.cardLeft;
	if (looked(cards)) cardChanged(); else if (!same || gone !== state.cardLeft) render();
}

// The card chosen out of the computer, or another seen in its place (other
// ids, another size, ids that couldn't be read), since it was chosen: it is
// chosen again by hand, even if it comes back, and the review's box is
// unticked. Our own write gives it new ids: the card is known by those once
// the write is over
function left(cards) {
	const c = cards.find((x) => x.id === state.cardId);
	if (state.cardWrite) {
		if (state.cardWrite === "done" && c && !c.unread) {
			state.cardWrite = null;
			state.cardKey = c.key || "";
			state.cardSize = c.size_bytes;
		}
		return;
	}
	if (state.cardId && (!c || c.unread || (c.key || "") !== state.cardKey || c.size_bytes !== state.cardSize)) {
		state.cardLeft = true;
		state.eraseFor = null;
		state.stockOk = null;
	}
}

// The cards listed now, taken in: whether the card chosen changed with them
function looked(cards) {
	const before = state.cardId;
	state.cards = cards;
	left(cards);
	// A stock card known only by its id, taken out again
	state.stocks = state.stocks.filter((s) => s.key || cards.some((c) => c.id === s.id));
	const [only, more] = cards.filter((c) => !c.fixed);
	// Up to the Card step, the only card is chosen, unless it is a large disk
	// with no ZyperOS on it, which may be no card; with several, none until
	// one is clicked, and another card in its place is the only card as well,
	// until a later step was seen: from then on it is clicked. Past it, the
	// card chosen stays chosen while it is out, and nothing else is chosen in
	// its place
	// The stock card is never chosen by the page, even once the player said
	// it is to be written: by its question, or by a click on its row
	const was = inPlace();
	const swapped = !!was && another(was) && state.reached <= FLOW.indexOf("card");
	if ((!was || was.fixed || swapped) && FLOW.indexOf(state.step) <= FLOW.indexOf("card"))
		state.cardId = only && choosable(only) && !isStock(only) && (cardDevice(only) || only.size_bytes <= LARGE) && !more
			? only.id : null;
	return state.cardId !== before || swapped;
}

// A zip chosen or dropped: checked (check_pico8), "Checking the zip"
// meanwhile. Only the latest one counts
let pico8Asked = 0;
async function usePico8(path) {
	if (!path) return;
	const ask = ++pico8Asked;
	state.pico8 = null;
	state.pico8Checking = path.split(/[\\/]/).pop();
	render();
	let z;
	try {
		z = await invoke("check_pico8", { path });
	} catch (e) {
		z = { path, name: state.pico8Checking, version: "", refused: String(e) };
	}
	if (ask !== pico8Asked) return;
	state.pico8Checking = null;
	state.pico8 = z;
	// A PICO-8 added is one to play: on the home, until turned off there
	render();
}

// An image file chosen or dropped. On the Handheld step (or before one is
// chosen) the handheld becomes the file's; later, a file for another
// handheld says so on the ZyperOS step, and nothing chosen changes by itself
// The file chooser, then the file read (check_image): the row says which
// file is being read, and takes no click, until it is done
async function pickImage() {
	if (state.imageReading || state.imagePicking) return;
	let path;
	state.imagePicking = true;
	try { path = await invoke("pick_image"); } catch (e) {
		state.imageError = String(e);
		return render();
	} finally { state.imagePicking = false; }
	if (path) useImage(invoke("check_image", { path }), path);
}

async function useImage(promise, path) {
	state.imageError = null;
	// The file is the choice at once, lit, while it is read (an .xz is
	// unpacked from its start to read it, which takes a few seconds)
	if (path) { state.imageReading = path.split(/[\\/]/).pop(); state.source = "file"; render(); }
	try { await readImage(promise); } finally { state.imageReading = null; render(); }
	// Next clicked while it was read: on now, unless the file stops it
	if (state.nextAfterRead) {
		state.nextAfterRead = false;
		if (state.step === "source" && state.screen === "main" && !blocker(selected())) next();
		else render();
	}
}

async function readImage(promise) {
	try {
		const img = await promise;
		if (!img) return;
		state.image = img;
		state.source = "file";
		if ((state.step === "device" || !state.device) && !imageFor(img, state.device)) setDevice(img.device, true);
	} catch (e) {
		state.image = null;
		state.source = "file";
		state.imageError = String(e);
	}
}

// Choosing and deselecting a handheld as one movement, on the real
// pictures (no snapshots, which were choppy): each is measured, the page
// redrawn, and each glides from where it was to where it is now. The big
// picture grows out of the tile clicked; deselected (the chosen one clicked
// again in the strip, or the big picture's pane), its tile's picture comes
// back out of the big one and the others slide to their places
const HH_EASE = "cubic-bezier(.22, .9, .25, 1)", HH_MS = 480;
let hhBusy = false;
function handheldGo(id) {
	if (hhBusy) return;
	const grp = document.querySelector("[data-group=device]");
	const now = state.device, off = !id || id === now;
	const rects = () => new Map([...grp.querySelectorAll("[data-value]")].map((b) => [b.dataset.value, b.querySelector(".pic").getBoundingClientRect()]));
	const before = rects();
	const heroWas = $("hero").hidden ? null : $("hero-shot").getBoundingClientRect();
	if (off) { state.device = null; state.deviceByHand = false; } else setDevice(id, true);
	render();
	if (matchMedia("(prefers-reduced-motion: reduce)").matches) return;
	hhBusy = true;
	document.documentElement.classList.add("hh-moving");
	// from rect a to rect b, as a transform on b's element
	const glide = (el, a, b) => {
		if (!a || !b || !a.width || !b.width) return;
		const s = Math.min(a.width / b.width, a.height / b.height);
		const dx = a.left + a.width / 2 - (b.left + b.width / 2), dy = a.top + a.height / 2 - (b.top + b.height / 2);
		if (Math.abs(dx) < 1 && Math.abs(dy) < 1 && Math.abs(s - 1) < 0.01) return;
		el.animate([{ transform: `translate(${dx}px, ${dy}px) scale(${s})` }, { transform: "none" }], { duration: HH_MS, easing: HH_EASE });
	};
	const fade = (els, delay) => { for (const el of els) el.animate([{ opacity: 0, transform: "translateY(6px)" }, { opacity: 1, transform: "none" }],
		{ duration: 260, delay, easing: "ease-out", fill: "backwards" }); };
	const after = rects();
	for (const b of grp.querySelectorAll("[data-value]")) {
		const v = b.dataset.value;
		glide(b.querySelector(".pic"), off && v === now && heroWas ? heroWas : before.get(v), after.get(v));
	}
	fade(grp.querySelectorAll(".pick-name"), HH_MS * 0.55);
	if (!off) {
		glide($("hero-shot"), before.get(id), $("hero-shot").getBoundingClientRect());
		fade(document.querySelectorAll("#hero .hero-text > *"), HH_MS * 0.45);
	}
	setTimeout(() => { document.documentElement.classList.remove("hh-moving"); hhBusy = false; }, HH_MS + 40);
}
document.querySelector("[data-group=device]").addEventListener("click", (e) => {
	const b = e.target.closest("[data-value]");
	if (!b || b.disabled) return;
	handheldGo(b.dataset.value);
});
// Anywhere on the big picture's pane deselects (not a link or button in it)
$("hero").addEventListener("click", (e) => { if (!e.target.closest("a, button, input, select")) handheldGo(null); });
$("cards").addEventListener("click", (e) => {
	const b = e.target.closest("[data-id]");
	if (!b || b.disabled) return;
	state.cardId = b.dataset.id;
	cardChanged();
});
// The stock card's own question: ticked, it is the card chosen
function answerStock(ticked) {
	const c = state.cards.find(isStock);
	if (!c) return;
	state.stockOk = ticked ? c.key || c.id : null;
	if (!ticked) return render();
	state.cardId = c.id;
	cardChanged();
}
$("stock-ok").addEventListener("change", (e) => answerStock(e.target.checked));
document.querySelector("[data-group=action]").addEventListener("click", (e) => {
	const b = e.target.closest("[data-value]");
	if (b && !b.disabled) chooseWant(b.dataset.value);
});
document.querySelector("[data-group=setup]").addEventListener("click", (e) => {
	const b = e.target.closest("[data-value]");
	if (!b) return;
	state.setup = b.dataset.value;
	render();
});
$("stock-open").addEventListener("click", () => { sfx("tap"); stockAsk(); });
$("motor-ask").addEventListener("click", () => { sfx("tap"); if (!motorOn()) return askMotor(render); state.motor = false; render(); });
$("boards").addEventListener("click", (e) => {
	const tab = e.target.closest("[data-tab]");
	if (tab && tab.tagName === "BUTTON") {
		const pages = $("boards").querySelector(".board-pages"), was = pages.offsetHeight;
		boardTab = tab.dataset.tab;
		renderBoards();
		const now = pages.offsetHeight;
		if (was !== now && !matchMedia("(prefers-reduced-motion: reduce)").matches)
			pages.animate([{ height: was + "px", overflow: "clip" }, { height: now + "px", overflow: "clip" }], { duration: 420, easing: "ease-out" });
		return;
	}
	const b = e.target.closest("[data-value]");
	if (!b) return;
	setBoard(b.dataset.value);
	render();
});
document.querySelector("[data-group=source]").addEventListener("click", (e) => {
	const b = e.target.closest("[data-value]");
	if (!b || b.disabled) return;
	if (b.dataset.value === "file" && (!state.image || state.source === "file")) {
		pickImage();
		return;
	}
	state.source = b.dataset.value;
	state.imageError = null;
	render();
});
// What of the games' lists and media a look reads: the switches on
function mediaLook() {
	const w = state.games.media;
	return { details: w.details, covers: w.covers, videos: w.videos };
}
// What the look read of them (all, from one that doesn't say)
function mediaLooked() {
	const s = state.games.scan;
	return (s && s.looked) || { details: true, covers: true, videos: true };
}
$("media-pane").addEventListener("click", (e) => {
	const b = e.target.closest("[data-media]");
	if (!b) return;
	const g = state.games, w = g.media, k = b.dataset.media;
	w[k] = !w[k];
	// Switched on, and the folders looked through without it: that read
	// now, and only that (main.rs keeps each folder's games)
	if (w[k] && g.scan && !mediaLooked()[k] && !g.scanning) return scanGames();
	render();
});
// Original, or made smaller at a level
for (const [id, on, level] of [["cover-level", "coverShrink", "coverLevel"], ["video-level", "videoShrink", "videoLevel"]]) {
	$(id).addEventListener("change", (e) => {
		const w = state.games.media;
		w[on] = !!e.target.value;
		if (e.target.value) w[level] = e.target.value;
		render();
	});
}

$("verify-data").addEventListener("change", (e) => {
	state.verifyData = e.target.checked;
	render();
});
$("erase-check").addEventListener("change", (e) => {
	state.eraseFor = e.target.checked ? eraseKey(selected()) : null;
	render();
});
// The review's choices two to a line, each column as wide as its values
// need; one to a line when two would cut a value short, as the window's
// width and the values have it
function fitSummary() {
	const sum = $("summary");
	sum.classList.remove("one");
	if ([...sum.querySelectorAll(".row:not(.wide) b")].some((b) => b.scrollWidth > b.clientWidth)) sum.classList.add("one");
}
new ResizeObserver(fitSummary).observe($("summary"));

$("summary").addEventListener("click", (e) => {
	const b = e.target.closest("[data-goto]");
	if (b) go(b.dataset.goto);
	const m = e.target.closest("[data-menu]");
	if (m) reviewMenu(m);
});
// A Review row's own menu, under its Change: Verify's two settings, or
// where the compressed files go. A click elsewhere, or Esc, closes it
function reviewMenu(btn) {
	const menu = $("review-menu");
	const g = state.games;
	const items = btn.dataset.menu === "verify"
		? [[tr("Off"), !g.checkCopies, () => { g.checkCopies = false; }],
			[tr("On (slower)"), g.checkCopies, () => { g.checkCopies = true; }, tr("Each file is read back from the card and compared.")]]
		: btn.dataset.menu === "there"
		? [[tr("Skip"), g.thereDo !== "overwrite", () => { g.thereDo = "skip"; }, tr("The card keeps the games it has.")],
			[tr("Replace"), g.thereDo === "overwrite", () => { g.thereDo = "overwrite"; }, tr("Each is copied again, over the card's.")]]
		: [];
	menu.replaceChildren(...items.flatMap(([label, on, act, note]) => {
		const b = document.createElement("button");
		b.type = "button";
		b.setAttribute("role", "menuitemradio");
		b.setAttribute("aria-checked", String(!!on));
		b.textContent = label;
		b.addEventListener("click", async () => { menu.hidden = true; await act(); render(); });
		if (!note) return [b];
		const n = document.createElement("div");
		n.className = "menu-note";
		n.textContent = note;
		return [b, n];
	}));
	const r = btn.getBoundingClientRect();
	menu.hidden = false;
	menu.style.top = r.bottom + 4 + "px";
	menu.style.left = Math.max(8, r.right - menu.offsetWidth) + "px";
	menu.firstChild.focus();
}
document.addEventListener("click", (e) => {
	const menu = $("review-menu");
	if (!menu.hidden && !menu.contains(e.target) && !e.target.closest("[data-menu]")) menu.hidden = true;
});
document.addEventListener("keydown", (e) => { if (e.key === "Escape" && !$("review-menu").hidden) $("review-menu").hidden = true; });
$("track-list").addEventListener("click", (e) => {
	const b = e.target.closest("[data-step]");
	if (b && !b.disabled) go(b.dataset.step);
});
$("next").addEventListener("click", next);
// The clicks that start adding games, any of them making a .hive: the sound
// woken by them (musicWake), as WebKit asks, for the music to start itself
document.addEventListener("click", (e) => {
	const starts = (state.screen === "main" && state.step === "review") || e.target.closest("#games-ask, #fin [data-rest]");
	if (starts && state.games.scan && picked().some((x) => x.make === "hive")) musicWake();
}, true);
$("back").addEventListener("click", back);

// ---- screens -------------------------------------------------------------

function show(name) {
	for (const s of ["main", "working"]) $(s).hidden = s !== name;
	$("bottom").hidden = name === "finished";
	if (name !== "working") { musicFadeOut(); scenes.stop(); }
	if (name === "working") compressPaused = false;
	state.screen = name;
	// (a run that ended without its ending sound, stopped: the next starts its own count)
	if (name === "finished") state.runStarted = null;
	renderFoot();
	renderUpdate();
	renderTrack(selected());
	renderModel();
	// (the Easy | Advanced switch is Add Files' only: a screen that isn't the main one puts it away)
	renderMode();
}

// ---- the write -----------------------------------------------------------

const STEPS = ["get", "pico8", "portmaster", "make", "write", "check"];
// Add games': PortMaster's download first, then the games, and PICO-8 and
// PortMaster copied after them (main.rs's Job::Games)
const GAME_STEPS = ["get", "make", "write", "pico8", "portmaster", "check"];
function stepOrder() {
	return state.job && state.job.action === "games" ? GAME_STEPS : STEPS;
}
// The steps row in the job's order
function orderSteps() {
	const ol = $("steps");
	for (const s of stepOrder()) ol.append(ol.querySelector(`[data-step="${s}"]`));
}
const STEP_OF = { reading: "get", fetching: "get", downloading: "get", verifying: "get", pmdownload: "get", pico8: "pico8",
	pico8check: "pico8", pmcopy: "portmaster", pmcheck: "portmaster", seed: "get", writing: "write", checking: "check", gamecopy: "write", gameart: "write", gamemake: "make",
	formatting: "check", migrating: "write" };

function step(now) {
	// Add games compresses and copies at once: both lit while both go
	if ((now === "make" || now === "write") && (beeOn || sendOn)) now = sendOn ? "write" : "make";
	const order = stepOrder();
	const at = order.indexOf(now);
	const both = now === "write" && beeOn;
	for (const li of $("steps").children) {
		const i = order.indexOf(li.dataset.step);
		const on = i === at || (both && li.dataset.step === "make");
		li.classList.toggle("done", i < at && !on);
		li.classList.toggle("now", on);
	}
}

// Where the PICO-8 step says the files go
function pico8Where(job) {
	return job.rides ? tr("Copies to the boot partition. The first start moves it to Bios/PICO-8.")
		: tr("Copies to Bios/PICO-8 on {cardFull}.", { cardFull: cardFull(job.card) });
}

// Asks, below the review, what to do (Beehive's inline questions): `text`,
// and buttons [label, answer, primary]. Resolves the answer
function askInline(text, buttons) {
	return new Promise((resolve) => {
		const box = document.createElement("div");
		box.className = "what inline-ask";
		const q = document.createElement("p");
		q.textContent = text;
		const row = document.createElement("div");
		row.className = "ask-actions";
		let first = null;
		for (const [label, answer, primary] of buttons) {
			const b = document.createElement("button");
			b.type = "button";
			b.textContent = label;
			if (primary) { b.className = "go"; first = b; }
			b.addEventListener("click", () => { box.remove(); resolve(answer); });
			row.append(b);
		}
		box.append(q, row);
		$("games-ask").replaceChildren(box);
		if (!box.offsetParent) { const s = [...document.querySelectorAll("#main .step:not([hidden])")].find((x) => x.offsetParent); if (s) { s.prepend(box); box.scrollIntoView({ block: "nearest" }); } }
		sfx("warn");
		(first || row.firstChild).focus();
	});
}

// Add games, before the send: as Beehive's Send to Device asks, each game
// on the card already (Skip first; Skip all and Overwrite all when there
// are several), each compressed game already in the folder kept (use it,
// or make it again), and the room. Returns the picks, or null to go back
// `resume`, carrying on an unfinished session: {reuse}, the games on the
// card skipped and, with reuse, those compressed used, with no question
async function askGames(card, c, resume) {
	const g = state.games;
	// BIOS files only: nothing to check
	if (!c.games.length) return [];
	// Copied a system at a time, each one's games by name: the list's own order is by name alone, every
	// system mixed, and the progress page's bar for a system then started again at almost every game
	const by = (x) => SHELF_NAME[x.tag] || x.tag || "";
	c.games = [...c.games].sort((a, b) => by(a).localeCompare(by(b), undefined, { sensitivity: "base" })
		|| a.name.localeCompare(b.name, undefined, { numeric: true, sensitivity: "base" }));
	const picks = c.games.map((x) => ({ id: x.id, tag: x.tag, make: x.make, preset: x.preset, overwrite: false, reuse: false, ...artFor(x.game), ...mineFor(x.game),
		scummvm: x.tag === "SCUMMVM" && SCUMM_EDITS.has(x.game.path) ? SCUMM_EDITS.get(x.game.path) : null }));
	let check;
	try {
		check = await invoke("games_check", { scan: g.scan.id, picks, card: card.id, keep: c.keepDir, erased: c.action === "fresh" && !!c.gamesNow });
	} catch (e) {
		g.error = String(e);
		render();
		return null;
	}
	// A game that can't be sent: listed with the games that can't be added,
	// and the rest go on without it
	const refused = check.refused.map((why, i) => (why ? i : -1)).filter((i) => i >= 0);
	if (refused.length) {
		for (const i of refused) { g.refused.set(picks[i].id, check.refused[i]); g.on.delete(picks[i].id); }
		const ok = check.refused.map((why) => !why);
		const keep = (_, i) => ok[i];
		for (const k of ["onCard", "madeThere", "bytes", "refused"]) check[k] = check[k].filter(keep);
		const left = picks.filter(keep);
		c.games = c.games.filter(keep);
		picks.length = 0;
		picks.push(...left);
		if (!picks.length) { render(); return null; }
	}
	$("next").disabled = true;
	try {
		for (let i = 0; i < picks.length; i++) {
			if (!check.onCard[i]) continue;
			// resumed: sent before the stop, skipped with no question; Basic
			// skips the games the card has, as its Review says
			if (resume || state.basic) continue;
			// (as Review's On the card row says: Skip unless Replace was chosen there)
			picks[i].overwrite = g.thereDo === "overwrite";
		}
		for (let i = 0; i < picks.length; i++) {
			if (!check.madeThere[i]) continue;
			if (resume && resume.reuse) { picks[i].reuse = true; continue; }
			// (as Compression Settings says: used, unless 'Use copies made before' was turned off there)
			picks[i].reuse = g.reuseKept !== false;
		}
		// Room on the card for what isn't there yet, and PICO-8's files and
		// PortMaster's going with them
		const p8 = c.pico8 || c.gamesPico8;
		// (and the audio and video files, those the card hasn't already)
		const extras = (p8 && p8.bytes || 0) + ((c.portmaster || c.gamesPm) && state.pmRelease ? state.pmRelease.bytes : 0) + avBytes(c.audio || []);
		// (one replaced: what it adds, and room for the largest beside the copy it replaces, which goes after it)
		const over = picks.map((p, i) => p.overwrite ? [check.bytes[i], check.there[i]] : null).filter(Boolean);
		const need = check.bytes.reduce((n, b, i) => n + (check.onCard[i] ? 0 : b), 0) + extras
			+ over.reduce((n, [b, was]) => n + Math.max(0, b - was), 0) + over.reduce((n, [b, was]) => Math.max(n, Math.min(b, was)), 0);
		// (said on Review already, when its count saw it: then not asked again)
		const room = check.free == null ? null : check.free + (gamesFirst() ? 0 : cardFreed());
		if (room != null && need > room) {
			const go = await askInline((extras ? tr("What's selected needs about {size}, and only {size2} is free on the card. Nothing was copied.", { size: size(need), size2: size(room) }) : tr("These games need about {size}, and only {size2} is free on the card. Nothing was copied.", { size: size(need), size2: size(room) })), [["OK", false, true]]);
			if (!go) return null;
		}
		return picks;
	} finally {
		$("games-ask").replaceChildren();
		render();
	}
}

// ---- the card opened, before the page goes on -----------------------------
// A write of ZyperOS asks the computer for the card, and that may ask for a
// password or a fingerprint. The page stays as it is until the card is open
// (the user, 2026-12-24), and the next one comes then (turn.js). Canceled, or
// anything else before the card was opened: nothing was written, so the page
// is still here with every choice, and says why at its top (openWhyDraw).
// The card is open at "writing", the writer's first word after it (writer.rs)
//
// state.opening: { phase, part, last, end, held (open, the next page on its
// way), stopping, opened(done), failed() }
function openFirst(args, opened, failed) {
	state.openWhy = null;
	state.opening = { phase: null, part: 0, last: null, end: null, held: false, stopping: false, opened, failed };
	render();
	invoke("start", args).catch((e) => finish({ ok: false, cancelled: false, message: String(e) }));
}
function openProgress(p) {
	const o = state.opening;
	// (an update's games, compressed from now: their panel is drawn already)
	if (p.phase === "gamemake") { if (state.queue && state.queue.length) laneProgress(p); return; }
	if (p.phase !== "writing" && !o.held) {
		o.phase = p.phase;
		o.part = p.total ? p.done / p.total : 0;
		if (state.job && o.part === 1 && p.phase === "pico8check") state.job.copied = true;
		if (state.job && o.part === 1 && p.phase === "pmcheck") state.job.pmCopied = true;
		return openDraw();
	}
	o.last = p;
	if (o.held) return;
	o.held = true;
	state.cardWrite = "on";
	openDraw();
	// (what came while the next page was on its way is its own from here)
	o.opened((go) => {
		state.opening = null;
		openDraw();
		go();
		progress(o.last);
		if (o.end) finish(o.end);
	});
}
function openEnd(f) {
	const o = state.opening;
	if (o.held) { o.end = f; return; }
	state.opening = null;
	openDraw();
	const job = state.job || {};
	const copied = [job.copied && job.pico8 && tr("your {p8}", { p8: p8(job.pico8.version) }), job.pmCopied && tr("PortMaster's file")].filter(Boolean);
	o.failed();
	// ZyperOS's download, given back by the write that didn't start: asked for again, ready at once
	state.prefetchFor = null;
	if (!f.cancelled || copied.length) state.openWhy = { step: state.step, text: [f.cancelled ? tr("Stopped.") : sentence(f.message || tr("The card was not opened.")),
		copied.length ? (copied.length > 1 ? tr("Only {copied} were copied.", { copied: trAnd(copied) }) : tr("Only {copied} was copied.", { copied: trAnd(copied) })) : ""].filter(Boolean).join(" ") };
	if (state.openWhy) sfx("warn");
	render();
	refresh();
}
function openStop() {
	const o = state.opening;
	if (o.held || o.stopping) return;
	o.stopping = true;
	sfx("back");
	openDraw();
	invoke("cancel");
}
// The footer while the card is being opened: Next says what's happening,
// Back is Stop, and nothing on the page can be changed under the write
const OPEN_SAYS = { downloading: tr("Downloading ZyperOS"), verifying: tr("Checking ZyperOS"), reading: tr("Checking ZyperOS"), fetching: tr("Getting Wi-Fi Files"),
	seed: tr("Preparing ZyperOS"), pmdownload: tr("Getting PortMaster"), pmcopy: tr("Copying PortMaster"), pmcheck: tr("Checking PortMaster"), pico8: tr("Copying PICO-8"), pico8check: tr("Checking PICO-8") };
function openDraw() {
	const o = state.opening;
	for (const el of [$("main"), $("track")]) {
		if (o && !el.inert) { el.inert = true; el.dataset.opening = "1"; }
		if (!o && el.dataset.opening) { el.inert = false; delete el.dataset.opening; }
	}
	if (!o) $("back").disabled = false;
	if (!o || state.screen !== "main") return;
	const n = $("next"), b = $("back"), waits = o.held || !OPEN_SAYS[o.phase] || o.phase === "seed" && o.part === 1;
	n.disabled = true;
	n.classList.toggle("dl", !waits);
	if (!waits) n.style.setProperty("--fill", (100 * o.part).toFixed(1) + "%");
	footLabel(n, o.stopping ? tr("Stopping") : !waits ? OPEN_SAYS[o.phase] : o.phase ? tr("Opening the Card") : tr("Starting"), 0);
	b.classList.remove("gone");
	b.disabled = o.stopping || o.held;
	footLabel(b, tr("Stop"), 0);
	delete b.dataset.tip;
	const say = o.stopping || o.held ? "" : tr("Your computer may ask for your password or fingerprint.");
	if ($("note").textContent !== say) $("note").textContent = say;
	$("note").classList.remove("warn");
	$("note-spin").hidden = !say;
}
// Why the card wasn't opened: a box at the top of the page (or of the
// migration's Review, a window over it), with the button that tries again
function openWhyDraw() {
	const y = state.openWhy, was = document.querySelector(".open-why");
	if (y && (state.screen !== "main" || state.step !== y.step)) state.openWhy = null;
	const at = state.openWhy && (document.querySelector(".imp-rev") || $("main"));
	if (!at) { if (was) was.remove(); return; }
	if (was && was.parentElement === at && was.dataset.why === y.text) return;
	if (was) was.remove();
	const again = () => $("next").click(), box = h("div", { class: "open-why", role: "alert" }, ...(() => { const b = window.zAccess(y.text, again); return b ? [b] : [h("p", { text: y.text }),
		h("button", { type: "button", class: "go", text: tr("Try Again"), onclick: again })]; })());
	box.dataset.why = y.text;
	at.prepend(box);
	at.scrollTop = 0;
	if (!was && !matchMedia("(prefers-reduced-motion: reduce)").matches)
		box.animate([{ height: "0px", marginBottom: "0px", opacity: 0, overflow: "hidden" }, { height: box.offsetHeight + "px", opacity: 1, overflow: "hidden" }], { duration: 520, easing: REF_SPRING });
}

// Erase and Install, with games now: the write alone, started here and
// left running while the files are chosen. `then`: what comes once the card
// is open, in place of Add Files (a migration's files, chosen already)
function installFirst(card, then) {
	const c = planFor(card);
	const local = state.source === "file" && state.image;
	const install = { card, device: c.device, release: local ? null : state.release, how: "write", f: 0, error: "",
		started: Date.now(), copy: false, over: false, bytes: null, verify: state.verifyData };
	state.job = null;
	// The image downloaded while the player chose is the write's now
	if (!local) state.prefetch = null, state.prefetchFor = null;
	const on = () => {
		state.install = install;
		state.runStarted ||= install.started;
		if (then) then(); else go("games");
		renderStatus();
	};
	openFirst({ card: card.id, size: card.size_bytes, key: card.key, device: c.device, action: "fresh",
			image: local ? state.image.path : null, pico8: c.pico8 ? c.pico8.path : null,
			portmaster: !!c.portmaster, board: boardValue(c.board, c.motor),
			games: [], keep: null, bios: null, resume: null, scan: null, media: null, check: null, cardArt: null,
			verify: state.verifyData },
	(done) => then ? done(on) : Turn.spin(() => done(on)), () => {});
}

// The system's leave for the notification at the end (Settings, General), asked when the first copy or install starts:
// it asks only once, and says nothing after
const allowDone = () => { if (prefs.notify === "on") invoke("notify_allow").catch((e) => logPage("notify_allow: " + e)); };

async function begin(then) {
	const card = selected();
	if (state.opening || !card || blocker(card) || (state.step !== "review" && state.step !== "imp-review" && state.step !== "summary")) return;
	allowDone();
	if (gamesFirst()) return installFirst(card, then);
	const c = planFor(card);
	// (a plan with no games has no list: a New Install with games later, an Update with nothing added)
	logPage("start clicked: " + c.action + (c.gamesNow ? " with games" : "") + ", " + (c.games ? c.games.length : 0) + " games");
	let picks = null;
	if (c.action === "games" || c.gamesNow) {
		// The rest of a send the card's removal stopped, as asked then
		const rest = state.games.rest;
		state.games.rest = null;
		if (rest) {
			const at = new Map(state.games.scan ? state.games.scan.games.map((x) => [x.path, x.id]) : []);
			rest.picks = rest.picks.map((p, i) => ({ ...p, id: at.has(rest.paths[i]) ? at.get(rest.paths[i]) : -1 })).filter((p) => c.games.some((x) => x.id === p.id));
			c.games = rest.picks.map((p) => c.games.find((x) => x.id === p.id));
		}
		const r = state.session.resume;
		const resume = r && r.carry ? { reuse: resumeMakesSame() } : null;
		picks = rest ? rest.picks : await askGames(card, c, resume);
		if (!picks) return;
		// (after them, the games there already whose covers and videos were still to come)
		c.bare = barePicks(card, picks);
		if (c.bare.length) { const on = new Set(c.bare.map((p) => p.id)); picks = picks.filter((p) => !on.has(p.id)); c.games = c.games.filter((x) => !on.has(x.id)); }
		c.resume = !!(resume && resume.reuse) || !!state.aheadUsed;
		if (state.aheadUsed && c.games.length) { aheadKey = ""; aheadSend(picks, c.keepDir); }
		// The session's send under way: unfinished until every game is on
		state.session.resume = null;
		sessionMark(true);
		state.games.lastPicks = [...picks, ...c.bare];
		goesWith(c, picks);
	}
	const drive = c.action === "drive";
	const games = c.action === "games";
	// (and Add games now's games, beside the write)
	const sends = games || !!c.gamesNow;
	const local = !drive && !games && state.source === "file" && state.image;
	state.lastFlow = flow(card);
	state.job = { ...c, picks, local: !!local, wrote: false, copied: false, pmCopied: false, phase: null, samples: [],
		// Which ZyperOS, for the finished page (an image file's isn't known)
		release: drive ? c.version : games || local ? null : state.release,
		verify: c.action === "fresh" ? state.verifyData : true };
	// (a New Install done earlier in this run is not this job's: its panel stood under the next one's)
	if (state.install && state.install.over) { state.install = null; sceneHome(); }
	state.games.copied = null;
	state.migrated = null;
	state.endKeep = null;
	state.avDone = 0;
	state.job.started = Date.now();
	// (the whole run's start: a New Install's write, then its games, is one run)
	state.runStarted ||= state.job.started;
	if (sends && c.games.length) queueStart(c); else { state.queue = null; state.lanes = null; $("lanes").hidden = true; }
	if (c.gamesNow && state.queue) $("copy-now").textContent = tr("Copied after ZyperOS is installed");
	$("working").classList.toggle("games", !!games && c.games.length > 0);
	$("working").classList.remove("install", "install-wait");
	// (an erase with games added now compresses them during the write: the
	// music can start then)
	$("working-title").textContent = games ? (c.games.length || (c.bare || []).length || (c.audio || []).length || migrationSend() ? tr("Adding your files") : c.pico8 || c.portmaster ? tr("Adding {pico8}", { pico8: trAnd([c.pico8 && "PICO-8", c.portmaster && "PortMaster"].filter(Boolean)) }) : tr("Copying your BIOS files")) : c.action === "fresh" ? tr("Installing ZyperOS") : drive ? tr("Copying the update") : tr("Updating the card");
	$("working-card").textContent = cardFull(c.card) + " · " + cardGB(c.card.size_bytes) + " · " + tr("for {THE}", { THE: THE[c.device] });
	// A local image without a SHA256SUMS has nothing to check first; Add
	// games and more gets PortMaster only
	const unchecked = local && !state.image.checksum;
	$("step-get").textContent = local && !c.portmaster ? tr("Check") : tr("Download");
	sceneStop();
	$("bar-fill").style.width = "0";
	if (games) gamesScreen(c, !!c.portmaster);
	else {
		orderSteps();
		const li = (name) => $("steps").querySelector(`[data-step="${name}"]`);
		li("get").hidden = unchecked && !c.portmaster;
		li("pico8").hidden = !c.pico8;
		li("portmaster").hidden = !c.portmaster;
		// Update over Flash Drive's files are checked as they download, onto
		// the card: no write or read-back of their own
		li("write").hidden = drive;
		$("step-write").textContent = tr("Write");
		li("check").hidden = drive;
		li("make").hidden = true;
		step(c.portmaster ? "get" : unchecked ? (c.pico8 ? "pico8" : "write") : "get");
		$("phase").textContent = c.portmaster ? tr("Getting PortMaster")
			: local ? tr("Opening the card") : drive ? tr("Getting ZyperOS {version}", { version: c.version }) : tr("Getting {zyperos}", { zyperos: zyperos() });
		$("detail").textContent = "";
	}
	$("cancel").disabled = false;
	// The image downloaded while the player chose is the write's now: it
	// says how the rest of it goes
	if (!drive && !games && !local) state.prefetch = null, state.prefetchFor = null;
	// (a write of ZyperOS: the page stays till the card is open)
	const write = !drive && !games, ran = state.runStarted === state.job.started;
	if (!write) { show("working"); renderStatus(); }
	try {
		// the downloads this copy takes: done with once it ends well (finish)
		state.games.art.sent = games ? [...picks.filter((p) => p.cover || p.video || p.details).map((p) => artKey(state.games.scan.games[p.id], false)),
			...cardArtList().map((a) => "k\n" + a.folder + "\n" + a.file)] : [];
		// the SD card's own changes first (an erase makes them moot)
		state.cardChangesMade = 0;
		state.cardLeft = 0;
		if (games && cardStage.length + (window.cardOpsCount ? window.cardOpsCount() : 0) + (soundWaits() ? 1 : 0)) {
			$("phase").textContent = tr("Making the SD card's changes");
			await cardStageRun();
		} else if (!games) cardStage.length = 0;
		const args = { card: c.card.id, size: c.card.size_bytes, key: c.card.key, device: c.device,
			action: c.later ? "fresh-later" : c.dark ? "dark" : c.action,
			image: local ? state.image.path : null, pico8: c.pico8 ? c.pico8.path : null,
			portmaster: !!c.portmaster || !!c.gamesPm, board: c.keep ? boardValue({ id: "keep" }, c.motor) : boardValue(c.board, c.motor),
			games: picks && c.bare ? [...picks, ...c.bare] : picks, keep: sends ? c.keepDir : null, bios: sends ? c.bios : null, resume: sends ? !!c.resume : null,
			scan: sends && state.games.scan ? state.games.scan.id : null,
			media: sends ? mediaPick() : null, check: sends ? state.games.checkCopies : null,
			cardArt: games ? cardArtList() : null, audio: games ? (c.audio || []).map(avSend) : null,
			migration: games ? migrationSend() : null, verify: c.action === "fresh" ? state.verifyData : null, artwork: sends ? artSource() : null };
		if (!write) return await invoke("start", args);
		openFirst(args, (done) => done(() => { show("working"); renderStatus(); }), () => {
			state.job = state.queue = state.lanes = null;
			$("lanes").hidden = true;
			if (ran) state.runStarted = null;
		});
	} catch (e) {
		finish({ ok: false, cancelled: false, message: String(e) });
	}
}

// Speed over the last few seconds of a phase, in bytes a second
function rate(job, done) {
	const now = performance.now();
	job.samples.push([now, done]);
	while (job.samples.length > 2 && now - job.samples[0][0] > 3000) job.samples.shift();
	const [t0, d0] = job.samples[0];
	return now - t0 > 400 ? ((done - d0) * 1000) / (now - t0) : 0;
}

// How long something has run: "45 s so far", "3 min so far"
function sofar(seconds) {
	if (!isFinite(seconds) || seconds < 1) return "";
	return seconds < 60 ? tr("{round} s so far", { round: Math.round(seconds) }) : tr("{round} min so far", { round: Math.round(seconds / 60) });
}
function eta(seconds) {
	if (!isFinite(seconds) || seconds <= 0) return "";
	if (seconds < 60) return " · " + tr("about {max} s left", { max: Math.max(5, Math.round(seconds / 5) * 5) });
	return " · " + tr("about {round} min left", { round: Math.round(seconds / 60) });
}

const WORDS = {
	reading: [tr("Reading the image"),
		tr("Reads the list of graphics and Wi-Fi files this image needs.")],
	fetching: [tr("Getting the graphics and Wi-Fi files"),
		tr("Downloads each file from its source. ZyperOS cannot include these files itself.")],
	downloading: [tr("Downloading"), tr("Downloads ZyperOS from GitHub.")],
	verifying: [tr("Checking the image"), tr("Verifies the image before anything is written.")],
	writing: [tr("Installing ZyperOS"), null],
	checking: [tr("Verifying data"), tr("Reads back everything written and compares it.")],
	seed: [tr("Reading ZyperOS from the image"), tr("Reads ZyperOS's files from the image, to write them to the card.")],
	gamecopy: [tr("Copying games"), tr("Copies each game to its system's folder in Roms/.")],
	gamemake: [tr("Compressing"), tr("Converts each game to .hive or .chd on this computer and verifies it before copying.")],
	gameart: [tr("Getting box art"), tr("Downloads box art from the free box art library and adds it to each system's game list.")],
	migrating: [tr("Copying your migrated files"), tr("Copies saves, box art, music and the rest to the ZyperOS card.")],
	formatting: [tr("Making the games partition"),
		tr("Formats the remaining space on the card as ZYPEROS, writes ZyperOS's files to it, and reads them back to verify.")],
};

// What the installer is at, for Zyper's scenes and the counters over the bar (play.js): the paper fetched while something
// downloads, a bone buried while the card is written, the hydrant inspected while it is read back, a sock stolen while the
// games partition is made
const WORK_SCENE = {
	downloading: "paper", fetching: "paper", pmdownload: "paper",
	writing: "bone", seed: "bone", pico8: "bone", pmcopy: "bone",
	reading: "hydrant", verifying: "hydrant", checking: "hydrant", pico8check: "hydrant", pmcheck: "hydrant",
	formatting: "sock",
};
function progress(p) {
	if (state.opening) return openProgress(p);
	if (state.install && !state.install.over && INSTALL_PHASES[p.phase]) return installProgress(p);
	const job = state.job;
	if (!job || state.screen !== "working") return;
	// Add games: its two panels only (the bar and Zyper's lane are hidden)
	if ((job.action === "games" || job.gamesNow) && state.queue && state.queue.length && (p.phase === "gamemake" || p.phase === "gamecopy" || p.phase === "gameart" || p.phase === "migrating" || p.phase === "avmake" || p.phase === "avcopy")) {
		if (p.phase === "gamecopy" && p.done > 0) job.wrote = true;
		return laneProgress(p);
	}
	scenes.start(WORK_SCENE[p.phase] || "bone");
	if (p.phase !== job.phase) {
		job.phase = p.phase;
		job.samples = [];
	}
	// On Linux the writer reads the image's list again itself, after PICO-8
	// or PortMaster may have gone onto the card: the steps never go back
	const now = STEP_OF[p.phase];
	// How much was written (or, onto a Flash Drive, copied), for the
	// finished page
	if (p.total && (p.phase === "writing" || (job.action === "drive" && p.phase === "downloading"))) job.written = p.total;
	if (p.phase !== "reading" || stepOrder().indexOf(now) >= stepOrder().indexOf(job.step)) job.step = now;
	step(job.step);
	const bar = $("bar-fill");
	if (p.phase === "writing" || p.phase === "checking" || p.phase === "formatting" || (p.phase === "gamecopy" && p.done > 0)) job.wrote = true;
	// (audio and video with no game: one bar for all of them, by their bytes; what is made smaller first has moved nothing yet)
	const av = p.phase === "avmake" || p.phase === "avcopy", avAll = av ? job.audio || [] : [], bytes = (l) => l.reduce((n, a) => n + (a.after || 0), 0), avAt = av ? state.avDone || 0 : 0;
	if (av) p = { ...p, done: bytes(avAll.slice(0, avAt)) + (p.phase === "avcopy" && p.total ? p.done / p.total * bytes(avAll.slice(avAt, avAt + 1)) : 0), total: bytes(avAll) };
	const part = p.total ? p.done / p.total : 0;
	bar.style.width = part * 100 + "%";
	// (the counters: this phase's part, its bytes, and the whole's. The migration's files are counted, not weighed)
	const span = INSTALL_PHASES[p.phase];
	job.whole = Math.max(job.whole || 0, job.action === "games" || job.action === "drive" ? part : span && span[1] ? span[0] + (span[1] - span[0]) * part : 0);
	scenes.progress(part, p.phase === "migrating" ? 0 : p.done, job.whole);
	// The player's PICO-8, by its two files: copied (into Bios/PICO-8, or the
	// image's boot partition), then read back from Bios/PICO-8
	if (p.phase === "pico8" || p.phase === "pico8check") {
		const add = job.action === "games";
		if (p.phase === "pico8check" && p.done === p.total) job.copied = true;
		$("phase").textContent = p.phase === "pico8check" ? tr("Verifying data") + " · " + tr("2 files")
			: p.done === 0 ? tr("Copying pico8_64") + " · " + tr("1 of 2") : tr("Copying pico8.dat") + " · " + tr("2 of 2");
		$("detail").textContent = p.phase !== "pico8check" ? pico8Where(job)
			: add ? tr("Compares each file with the zip.")
			: pico8Where(job);
		return;
	}
	// PortMaster's file: downloaded (or the one kept from before), copied
	// to the card, read back
	if (p.phase === "pmdownload" || p.phase === "pmcopy" || p.phase === "pmcheck") {
		if (p.phase === "pmcheck" && p.done === p.total) job.pmCopied = true;
		const speed = rate(job, p.done);
		const verb = { pmdownload: tr("Downloading PortMaster"), pmcopy: tr("Copying PortMaster"), pmcheck: tr("Verifying data") }[p.phase];
		$("phase").textContent = verb + " · " + tr("{MB} of {MB2} MB", { MB: MB(p.done), MB2: MB(p.total) }) + (speed > 0 ? " · " + (speed / 1e6).toFixed(1) + " MB/s" + eta((p.total - p.done) / speed) : "");
		$("detail").textContent = {
			pmdownload: tr("Downloads the full installer from PortMaster's GitHub. Kept on this computer for the next card."),
			pmcopy: tr("Copies to {PM_FOLDER} on {cardFull}.", { PM_FOLDER, cardFull: cardFull(job.card) }),
			pmcheck: tr("Reads back from the card and compares."),
		}[p.phase];
		// Add games: PortMaster's file got (or found kept) before the games,
		// the games' headline and step again
		if (p.phase === "pmdownload" && p.done === p.total && job.action === "games") {
			job.step = job.made && !makeOver() ? "make" : "write";
			step(job.step);
			gamesHead(job);
		}
		return;
	}
	// Add games: its two panels, not the bar and Zyper's lane
	if (job.action === "games" && state.queue && state.queue.length) return laneProgress(p);
	// (its words are avStep's: the file it is on)
	if (av) return step("write");
	// the Migration Assistant's files from the old card, counted by file (migcopy.rs)
	if (p.phase === "migrating") {
		$("phase").textContent = WORDS.migrating[0] + " · " + trn(p.total, "{done} of {total} file", "{done} of {total} files", { done: p.done.toLocaleString(), total: p.total.toLocaleString() });
		$("detail").textContent = WORDS.migrating[1];
		$("bar-fill").style.width = (p.total ? p.done / p.total * 100 : 100) + "%";
		step("write");
		return;
	}
	const speed = rate(job, p.done);
	const [verb, what] = WORDS[p.phase];
	// The games partition's bytes go on, then are read back: said, as the
	// MB count both (writer.rs's write_volume)
	const twice = p.phase === "formatting" && job.verify !== false ? (p.done * 2 < p.total ? " · writing" : " · checking") : "";
	$("phase").textContent = verb + " · " + tr("{MB} of {MB2} MB{twice}", { MB: MB(p.done), MB2: MB(p.total), twice }) + (speed > 0 ? " · " + (speed / 1e6).toFixed(1) + " MB/s" + eta((p.total - p.done) / speed) : "");
	$("detail").textContent = what || (job.action === "fresh"
		? tr("Writes ZyperOS to the whole card.")
		: tr("Writes the system partition only. Games, music and saves are not touched."));
	if (job.action === "games") return laneProgress(p);
	if (job.action === "drive") {
		$("detail").textContent = p.phase === "fetching" ? WORDS.fetching[1]
			: tr("Copies the update to the handheld's card.");
		return;
	}
}

// Beehive's bee animations on the Write screen (beehive/): its Compress
// page's while games are compressed, its Send to Device's while they are
// copied
// (each star twinkles from a time of its own. The app's policy takes no style written in the page: set here)
for (const e of document.querySelectorAll(".star[data-at]")) e.style.animationDelay = e.dataset.at + "s";
const bee = new BeeScene($("bee-scene"));
const send = new SendScene($("send-scene"));
// Each on its panel, both at once: the bees compressing, the bees copying
let beeOn = false, sendOn = false;
// The compressing over while the copy goes on: Zyper naps by the bees' hive
let makeRested = false;
function sceneStop() {
	if (beeOn) bee.stop();
	if (sendOn) send.stop();
	beeOn = sendOn = false;
	makeRested = false;
	frolic.stop();
	$("bee-scene").classList.add("idle");
	$("send-scene").classList.add("idle");
	renderFoot();
}

// ---- the bottom bar ----------------------------------------------------
// On the steps: Back, the note, Next. While a job runs: Stop, and Pause
// while games are compressed, with what they control over them, and the bees
// compressing beside them. Beehive's credit and its bee, left of Next, on
// the page about compressing and while games are made or their music plays
function renderFoot() {
	const working = state.screen === "working";
	// Add games' compressing or copying: Pause holds both
	// (and New Install's, the write with them)
	const adding = working && !!state.job && (state.job.action === "games" || (state.job.gamesNow && !!state.install)) && !!state.queue && state.queue.length > 0;
	const making = working && beeOn;
	// (New Install's write failed: Back goes to Review, in place of Pause and Stop)
	const failed = working && !!state.install && state.install.how === "failed";
	$("back").hidden = working && !failed;
	if (failed) { $("back").classList.remove("gone"); footLabel($("back"), trackName("review"), -1); }
	$("next").hidden = working;
	// Add Files, Advanced, with no Compress page after it: Verify here
	const fv = !working && state.screen === "main" && state.step === "games" && !state.basic && !flow().includes("compress")
		&& FLOW.indexOf("compress") >= 0 && picked().length > 0;
	$("foot-verify").hidden = !fv;
	$("foot-verify-box").checked = !!state.games.checkCopies;
	// (its room kept, between the job's buttons and Beehive's credit)
	$("note").classList.toggle("gone", working);
	$("work-ctl").hidden = !working;
	frolic.nap((making && compressPaused) || (working && makeRested));
	const pause = $("pause");
	pause.hidden = !adding;
	pause.classList.toggle("paused", adding && compressPaused);
	pause.setAttribute("aria-label", compressPaused ? tr("Resume") : tr("Pause"));
	laneFigsShow("make-figs");
	laneFigsShow("copy-figs");
	// (Compression Settings has it on its Games heading)
	const beehive = making || (working && music.list.length > 0);
	$("powered").hidden = !beehive;
	$("beehive-mark").hidden = !beehive;
	$("beehive-mark").dataset.tip = BEE_TIP;
}

// Pausing the compressing: the game being made waits where it is (main.rs,
// pause_compressing), and the bees with it; Stop still stops
let compressPaused = false;
const frolic = new Frolic($("make-scene"));
// (Zyper's part of the installing page: play.js fills it in, once it has loaded)
const scenes = { on: false, kind: "", start() {}, progress() {}, finish() {}, stop() {} };
$("pause").addEventListener("click", async () => {
	const to = !compressPaused;
	try { await invoke("pause_compressing", { paused: to }); } catch (e) { return; }
	compressPaused = to;
	// Compressing's clock stops while paused (makeClock)
	const mk = state.lanes && state.lanes.make;
	if (mk) {
		if (to) mk.pauseAt = performance.now();
		else if (mk.pauseAt != null) { mk.pausedMs = (mk.pausedMs || 0) + performance.now() - mk.pauseAt; mk.pauseAt = null; }
	}
	sfx(to ? "pause" : "resume");
	$("bee-scene").classList.toggle("paused", to);
	$("send-scene").classList.toggle("paused", to);
	renderFoot();
});

// ---- the music player -------------------------------------------------
// Each game made into a .hive with music joins the list as it is finished
// (games-step "made"); its tracks play while the rest are made, as Beehive's
// Music Player plays a pack's (gui/ui/player.js): the Rust side decodes a
// track a few seconds at a time (track_open, track_read) and the pieces are
// played back to back, through an analyser the dancing bee listens to
// (beehive/dance.js). It starts by itself with the first game's music:
// WebKit lets a page's sound start only from a click, so the click that
// starts a job making a .hive wakes the sound then (musicWake), silent
// until there is music; a sound suspended since (another app's, a headset
// unplugged) waits for Play
const RATE = 44100, FIRST_PIECE = RATE, PIECE = RATE * 3, AHEAD = 6;
const music = { list: [], index: -1, playing: false, ctx: null, an: null, td: null, segs: [], cursor: 0, at: 0, timer: 0, live: new Map(), looker: 0, asked: false, slept: false, dozing: false };
// What dance.js reads: the player and its one setting
const player = { get ctx() { return music.ctx; }, get an() { return music.an; }, get playing() { return music.playing; },
	current() { return music.list[music.index]; } };
const settings = { danceBee: true, autoMusic: true, sfx: true };
// Kept between runs: whether a game's music plays as it comes (the music
// note in the header, and the switch on the Adding games page), and the
// sound effects (the speaker), the ending's sounds with them
try {
	settings.autoMusic = localStorage.getItem("zyperos-installer.auto-music") !== "off";
	settings.sfx = localStorage.getItem("zyperos-installer.sfx") !== "off";
} catch (_) { /* none kept */ }
function renderSound() {
	$("auto-music").setAttribute("aria-checked", String(settings.autoMusic));
	for (const [id, on, what] of [["tg-music", settings.autoMusic, tr("Music")], ["tg-sfx", settings.sfx, tr("Sound effects")]]) {
		$(id).setAttribute("aria-pressed", String(on));
		$(id).title = (on ? tr("{what}: on", { what }) : tr("{what}: off", { what }));
	}
}
function setMusic(on) {
	settings.autoMusic = on;
	try { localStorage.setItem("zyperos-installer.auto-music", on ? "on" : "off"); } catch (_) { /* not kept */ }
	// at once: the music there started, or stopped
	if (on && !music.playing && music.list.length) { musicWake(); musicPlayFrom(music.index, music.cursor); }
	else if (!on && music.playing) musicPause();
	renderSound();
}
$("auto-music").addEventListener("click", () => setMusic(!settings.autoMusic));
$("tg-music").addEventListener("click", () => setMusic(!settings.autoMusic));
$("tg-sfx").addEventListener("click", () => {
	settings.sfx = !settings.sfx;
	try { localStorage.setItem("zyperos-installer.sfx", settings.sfx ? "on" : "off"); } catch (_) { /* not kept */ }
	renderSound();
	sfx("tick");
});
renderSound();
// A tick for each tick box and choice the player makes, on its click. Not on
// "change": a box whose own click handler redraws its list is off the page
// by then, and gets no "change". Caught on the way down, before any handler:
// a label's click and Space come as the box's
document.addEventListener("click", (e) => { if (e.target.matches("input[type=checkbox], input[type=radio]")) sfx("tick"); }, true);
document.addEventListener("click", (e) => { if (e.target.closest("[data-group] [data-value], [role=radio]")) sfx("tick"); });

// A sound effect (sfx.js), when they're on. WebKit lets audio start only in
// something the player did (a click, a key, a box selected): the audio is made,
// or woken, in such a sound, not only when the music plays; once it has run, the
// ones that come by themselves (a card put in) play too. One wanted before it
// can start is left out, not saved up to play late
function sfx(name) {
	if (!settings.sfx) return;
	const now = !navigator.userActivation || navigator.userActivation.isActive;
	if (!music.ctx && !now) return;
	if (!musicReady() && !now) return;
	musicWake();
	Sfx.play(music.ctx, music.ctx.destination, name);
}
// (as the button goes down, so it runs by the time the click's own sound comes)
for (const ev of ["pointerdown", "keydown"]) document.addEventListener(ev, () => {
	if (settings.sfx || music.ctx) musicWake();
}, { capture: true });

// The one audio engine. Running, it works out its sound over and over even when
// there is none: more than all the page's own work together, in a window left
// open. So it sleeps when there is nothing to hear, and the next sound wakes
// it. Its clock stands still while it sleeps, so a sound handed to it then
// starts when it wakes and none of it is lost
function musicAudio() {
	if (!music.ctx) {
		const ctx = music.ctx = new AudioContext({ sampleRate: RATE });
		// everything goes out through here, so silence can be seen
		music.all = ctx.createAnalyser();
		music.all.fftSize = 32768;
		music.all.connect(ctx.destination);
		Object.defineProperty(ctx, "destination", { value: music.all });
		for (const make of ["createOscillator", "createBufferSource"]) {
			const real = ctx[make].bind(ctx);
			ctx[make] = () => musicSource(ctx, real());
		}
		ctx.addEventListener("statechange", () => {
			if (ctx.state === "running") { if (!music.dozing) music.slept = false; }
			// asked for again while it was on its way to sleep
			else if (ctx.state === "suspended" && music.slept && !music.dozing) ctx.resume().catch(() => {});
			musicLook();
		});
		music.an = ctx.createAnalyser();
		music.an.fftSize = 1024;
		music.an.smoothingTimeConstant = 0.3;
		// the music's own level, to fade it out at the end
		music.out = ctx.createGain();
		music.an.connect(music.out).connect(ctx.destination);
	}
	return music.ctx;
}

// Each sound's source, with when it is over on the engine's clock: a loop, or
// a tone not told to stop yet, is never over
function musicSource(ctx, n) {
	const start = n.start.bind(n), stop = n.stop.bind(n);
	let from = 0;
	n.start = (at = 0, off = 0, dur) => {
		from = Math.max(at, ctx.currentTime);
		const len = n.buffer && !n.loop ? (dur ?? n.buffer.duration - off) / (n.playbackRate.value || 1) : Infinity;
		music.live.set(n, from + len);
		if (n.buffer) start(at, off, ...(dur === undefined ? [] : [dur])); else start(at);
	};
	n.stop = (at = 0) => {
		stop(at);
		if (music.live.has(n)) music.live.set(n, Math.min(music.live.get(n), Math.max(at, ctx.currentTime)));
	};
	n.addEventListener("ended", () => music.live.delete(n));
	return n;
}

// Whether a sound asked for now is heard: it runs, or it only sleeps, and is
// woken by this
function musicReady() {
	const ctx = musicAudio();
	music.asked = true;
	if (music.slept) musicWake();
	return ctx.state === "running" || music.slept;
}

function musicWake() {
	const ctx = musicAudio();
	music.asked = true;
	music.dozing = false;
	if (ctx.state === "suspended") ctx.resume().catch(() => {});
}

// Every few seconds while it runs: asleep once nothing plays or is to come,
// nothing asked for it since the last look, and what went out over the last
// 3/4 second (an echo dying away) was silence. A look this far apart keeps it
// awake while someone clicks about
const music0 = new Float32Array(32768);
function musicLook() {
	const ctx = music.ctx;
	if (ctx.state !== "running") { clearInterval(music.looker); music.looker = 0; return; }
	if (music.looker) return;
	music.asked = true;
	music.looker = setInterval(() => {
		const asked = music.asked;
		music.asked = false;
		for (const [n, end] of music.live) if (end < ctx.currentTime) music.live.delete(n);
		if (asked || music.live.size || music.playing || sm.playing) return;
		music.all.getFloatTimeDomainData(music0);
		if (music0.some((v) => Math.abs(v) > 1e-4)) return;
		music.slept = music.dozing = true;
		ctx.suspend().catch(() => { music.slept = music.dozing = false; });
	}, 5000);
}

// The end of a write or a send (ending.js): gone well, the quest fanfare
// and a big dog's happy barks; gone wrong, the losing tune, a low bell and
// the dog whimpering
const ENDING = { tune: "quest", bark: "happy", size: 0.65 };
const FAILING = { after: "both", size: 0.65 };
const FADE = 2;

// A write or a send over, `won` or not: the music faded out over FADE
// seconds and its list gone, then its ending, at once if no music was playing
function musicFinale(won, quiet) {
	const ctx = musicAudio();
	musicWake();
	const now = ctx.currentTime;
	const fading = musicFadeOut();
	const at = fading ? now + FADE : now + 0.05;
	// only after a long one, 30 s or more from Save to Card: a short copy's over before anyone's walked away, and a
	// sound each few seconds was too much (the user, 2026-12-21)
	const took = state.runStarted ? Date.now() - state.runStarted : 0;
	state.runStarted = null;
	if (quiet || !settings.sfx || took < 30000) return took >= 30000;
	if (won) Ending.play(ctx, ctx.destination, { ...ENDING, at });
	else Ending.sad(ctx, ctx.destination, { ...FAILING, at });
}

// The job over: the track playing fades out, and the player goes. Whether
// one was playing
function musicFadeOut() {
	if (!music.list.length && !music.td) return false;
	const ctx = musicAudio();
	musicWake();
	const now = ctx.currentTime;
	const fading = music.playing && music.segs.length > 0;
	if (fading) {
		Ending.fade(ctx, music.out, FADE);
		for (const s of music.segs) {
			s.src.onended = () => s.src.disconnect();
			s.src.stop(now + FADE);
		}
		music.segs = [];
	}
	musicClose();
	return fading;
}

function musicAdd(st) {
	const m = st.music;
	// A game whose music came while ZyperOS was written, made again by the
	// send that takes it: only its cover, which the send put in it
	const had = music.list.filter((t) => t.job === st.job);
	if (had.length) {
		if (m.cover) for (const t of had) { t.cover = m.cover; t.art = null; }
		if (m.cover && had.includes(music.list[music.index])) musicCover(music.list[music.index]);
		renderPlayer();
		renderMusicMenu();
		return;
	}
	// (the first music, or the first since every game's file was not found)
	const first = music.list.every((x) => x.gone), at = music.list.length;
	m.tracks.forEach(([number, secs], n) => music.list.push({ hive: m.path, number, secs, name: st.name, n: n + 1, of: m.tracks.length, cover: m.cover, art: null, job: st.job }));
	if (first) {
		music.index = at;
		musicCover(music.list[at]);
		if (settings.autoMusic && music.ctx && musicReady()) musicPlayFrom(at, 0);
	}
	renderPlayer();
	renderMusicMenu();
	renderFoot();
}

// Every pack's music so far, to choose from: a pack's first track each
function renderMusicMenu() {
	const menu = $("player-menu");
	const packs = [];
	music.list.forEach((it, i) => { if (it.n === 1) packs.push(i); });
	const key = packs.length + ":" + music.index + ":" + packs.map((i) => (music.list[i].art ? 1 : 0) + (music.list[i].gone || "")).join("");
	if (menu.dataset.key === key) return;
	menu.dataset.key = key;
	const now = music.list[music.index];
	menu.replaceChildren(...packs.map((i) => {
		const it = music.list[i];
		const b = document.createElement("button");
		b.setAttribute("role", "menuitem");
		b.dataset.at = i;
		b.classList.toggle("on", !!now && now.hive === it.hive);
		// a game whose file wasn't found: dimmed, not clickable, back when
		// it is (musicRecheck)
		b.classList.toggle("mk-gone", !!it.gone);
		if (it.gone) b.setAttribute("aria-disabled", "true");
		const art = it.art ? Object.assign(document.createElement("img"), { src: it.art, alt: "" }) : Object.assign(document.createElement("i"), { className: "none" });
		const name = document.createElement("span");
		name.textContent = it.name;
		const n = document.createElement("small");
		n.textContent = it.gone ? it.gone[0].toUpperCase() + it.gone.slice(1) : (trn(it.of, "{of} track", "{of} tracks", { of: it.of.toLocaleString() }));
		b.append(art, name, n);
		return b;
	}));
}
function musicMenu(open) {
	const menu = $("player-menu");
	if (open == null) open = menu.hidden;
	if (open) { renderMusicMenu(); musicRecheck(); }
	menu.hidden = !open;
	$("player-name").setAttribute("aria-expanded", String(open));
}
$("player-name").addEventListener("click", (e) => { e.stopPropagation(); musicMenu(); });
$("player-menu").addEventListener("click", (e) => {
	const b = e.target.closest("button[data-at]");
	if (!b || b.classList.contains("mk-gone")) return;
	musicMenu(false);
	const to = +b.dataset.at;
	if (music.td) { music.td.closed = true; music.td = null; }
	musicPlayFrom(to, 0);
});
document.addEventListener("click", (e) => { if (!e.target.closest("#player-menu")) musicMenu(false); });
document.addEventListener("keydown", (e) => { if (e.key === "Escape" && !$("player-menu").hidden) musicMenu(false); });

// Scrubbing: dragging along the bar shows where it goes, and it plays from
// there when let go; the arrow keys move 5 seconds
let scrubbing = null;
function scrubAt(e) {
	const r = $("scrub").getBoundingClientRect(), it = music.list[music.index];
	return it ? Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)) * it.secs : 0;
}
$("scrub").addEventListener("pointerdown", (e) => {
	if (!music.list[music.index]) return;
	$("scrub").setPointerCapture(e.pointerId);
	scrubbing = scrubAt(e);
	renderPlayer();
});
$("scrub").addEventListener("pointermove", (e) => { if (scrubbing != null) { scrubbing = scrubAt(e); renderPlayer(); } });
const scrubEnd = (e) => {
	if (scrubbing == null) return;
	const to = Math.min(scrubAt(e), music.list[music.index].secs - 0.1);
	scrubbing = null;
	if (music.playing) musicPlayFrom(music.index, to); else { music.cursor = to; renderPlayer(); }
};
$("scrub").addEventListener("pointerup", scrubEnd);
$("scrub").addEventListener("pointercancel", () => { scrubbing = null; renderPlayer(); });
$("scrub").addEventListener("keydown", (e) => {
	const by = e.key === "ArrowRight" ? 5 : e.key === "ArrowLeft" ? -5 : 0;
	if (!by || !music.list[music.index]) return;
	e.preventDefault();
	const to = Math.max(0, Math.min(musicPos() + by, music.list[music.index].secs - 0.1));
	if (music.playing) musicPlayFrom(music.index, to); else { music.cursor = to; renderPlayer(); }
});

// Its box art, as the page may show it (a data: URL; the page takes no others)
async function musicCover(it) {
	if (!it.cover || it.art) return;
	try {
		let b = await invoke("cover_bytes", { path: it.cover });
		if (!(b instanceof ArrayBuffer)) b = new Uint8Array(b).buffer;
		const url = await new Promise((ok) => { const r = new FileReader(); r.onload = () => ok(r.result); r.readAsDataURL(new Blob([b], { type: "image/png" })); });
		for (const x of music.list) if (x.cover === it.cover) x.art = url;
	} catch (e) { /* no cover: the plain square */ }
	renderPlayer();
}

// A track opened and read a piece at a time, as Beehive's loadTrack
function musicLoad(it) {
	const td = { it, chunks: [], starts: [], loaded: 0, done: false, closed: false, error: null };
	(async () => {
		let id = null;
		try {
			const r = await invoke("track_open", { path: it.hive, number: it.number });
			id = r.id;
			while (!td.done && !td.closed) {
				let data = await invoke("track_read", { id, frames: td.chunks.length ? PIECE : FIRST_PIECE });
				if (!(data instanceof ArrayBuffer)) data = new Uint8Array(data).buffer;
				if (td.closed) break;
				if (!data.byteLength) { td.done = true; break; }
				const f = new Float32Array(data), n = f.length / 2;
				const buf = musicAudio().createBuffer(2, n, RATE);
				buf.copyToChannel(f.subarray(0, n), 0);
				buf.copyToChannel(f.subarray(n), 1);
				td.starts.push(td.loaded);
				td.chunks.push(buf);
				td.loaded += n;
				musicFill();
			}
		} catch (e) {
			td.error = String(e);
			// (its end, or the skip, at once: not at the next tick)
			if (music.td === td) musicFill();
		} finally {
			if (id !== null) invoke("track_close", { id });
		}
	})();
	return td;
}

// Schedules the decoded pieces back to back, a few seconds ahead
function musicFill() {
	const td = music.td;
	if (!td || !music.playing) return;
	const ctx = music.ctx;
	while (music.at < ctx.currentTime + AHEAD) {
		const frame = Math.floor(music.cursor * RATE + 1e-6);
		let ci = -1;
		for (let i = td.chunks.length - 1; i >= 0; i--) if (td.starts[i] <= frame) { ci = frame < td.starts[i] + td.chunks[i].length ? i : -1; break; }
		if (ci < 0) {
			// Its end: the next track when this one has played out
			if (td.done || td.error) {
				const end = Math.max(music.at, ctx.currentTime);
				// (one it couldn't open or read: its game's tracks skipped)
				if (!music.endTimer) music.endTimer = setTimeout(() => { music.endTimer = 0; if (td.error) musicGone(td); else musicSkip(1, true); }, (end - ctx.currentTime) * 1000);
			}
			return;
		}
		if (music.at < ctx.currentTime) music.at = ctx.currentTime + 0.02;
		const buf = td.chunks[ci], cs = td.starts[ci] / RATE;
		const dur = cs + buf.duration - music.cursor;
		if (dur <= 1e-5) { music.cursor = cs + buf.duration; continue; }
		const src = ctx.createBufferSource();
		src.buffer = buf;
		src.connect(music.an);
		src.start(music.at, music.cursor - cs, dur);
		music.segs.push({ src, start: music.at, end: music.at + dur, pos: music.cursor });
		music.at += dur;
		music.cursor += dur;
	}
}

function musicClear() {
	for (const s of music.segs) { try { s.src.stop(); } catch (e) { /* not started */ } s.src.disconnect(); }
	music.segs = [];
	clearTimeout(music.endTimer);
	music.endTimer = 0;
}

// Where in the track it is, in seconds
function musicPos() {
	if (!music.ctx || !music.segs.length) return music.cursor;
	const now = music.ctx.currentTime;
	const s = music.segs.find((x) => x.start <= now && now < x.end);
	if (s) return s.pos + (now - s.start);
	return now < music.segs[0].start ? music.segs[0].pos : music.cursor;
}

// Plays list item `index` from `pos` seconds
function musicPlayFrom(index, pos) {
	const ctx = musicAudio();
	musicClear();
	const it = music.list[index];
	if (!it) return;
	if (music.index !== index || !music.td) {
		if (music.td) music.td.closed = true;
		music.index = index;
		music.td = musicLoad(it);
		musicCover(it);
	}
	music.cursor = Math.max(0, Math.min(pos, it.secs));
	music.at = ctx.currentTime + 0.05;
	music.playing = true;
	// (at full level again, after an ending's fade)
	music.out.gain.cancelScheduledValues(ctx.currentTime);
	music.out.gain.setValueAtTime(1, ctx.currentTime);
	musicWake();
	musicFill();
	musicTick();
	renderPlayer();
	// (the game playing marked in the list, whichever way it changed)
	if (state.queue) renderLanes();
	if (typeof danceUpdate === "function") danceUpdate();
}

function musicPause() {
	music.cursor = musicPos();
	musicClear();
	music.playing = false;
	renderPlayer();
	if (typeof danceUpdate === "function") danceUpdate();
}

// The track before or after (a game whose file wasn't found passed over);
// at the list's end it stops
function musicSkip(by, ended) {
	let to = music.index + by;
	while (music.list[to] && music.list[to].gone) to += by;
	if (to < 0) return musicPlayFrom(music.index, 0);
	if (to >= music.list.length) {
		if (ended) { musicPause(); music.cursor = 0; renderPlayer(); }
		return;
	}
	if (music.td) { music.td.closed = true; music.td = null; }
	if (music.playing) musicPlayFrom(to, 0);
	else { music.index = to; music.cursor = 0; musicCover(music.list[to]); renderPlayer(); }
}

// A track it couldn't open or read (build 19's: its game's .hive in the cache
// the copy deleted): every track of that game skipped at once, and the next
// game it can open played (on from this one, then from the top); the line
// under the name says so until the track after. Nothing left: the player
// says so, its buttons off
function musicGone(td) {
	const it = td.it;
	const why = /no such file|not found|os error 2/i.test(td.error || "") ? tr("file not found") : tr("could not be opened");
	for (const x of music.list) if (x.hive === it.hive) x.gone = why;
	if (music.td === td) music.td = null;
	const n = music.list.length;
	let to = -1;
	for (let k = 1; k <= n && to < 0; k++) if (!music.list[(music.index + k) % n].gone) to = (music.index + k) % n;
	music.note = to < 0 ? null : { text: tr("Skipped {name}: {why}", { name: it.name, why }), at: to };
	if (to < 0) { musicPause(); music.cursor = 0; }
	else if (music.playing) musicPlayFrom(to, 0);
	else { music.index = to; music.cursor = 0; musicCover(music.list[to]); }
	renderPlayer();
	renderMusicMenu();
}

// A game copied ("sent"): its tracks play from where it went on the card,
// so they keep playing once the cache it was made in goes (add_games). The
// track playing reads on from the file it has open
function musicMoved(to) {
	const at = new Map(to);
	for (const x of music.list) if (at.has(x.hive)) { x.hive = at.get(x.hive); x.gone = null; }
	renderPlayer();
	renderMusicMenu();
}

// The games whose file wasn't found, looked for again (the card put back
// in): back in the list, and playable, when it is there
function musicRecheck() {
	const gone = [...new Set(music.list.filter((x) => x.gone).map((x) => x.hive))];
	if (!gone.length) return;
	invoke("music_there", { paths: gone }).then((there) => {
		const back = new Set(gone.filter((_, i) => there[i]));
		if (!back.size) return;
		for (const x of music.list) if (back.has(x.hive)) x.gone = null;
		// (nothing was left: the first one back is the one to play)
		if (music.list[music.index] && music.list[music.index].gone) music.index = music.list.findIndex((x) => !x.gone);
		renderPlayer();
		renderMusicMenu();
	}, (e) => console.error("Looking for the music's files: " + e));
}

// While it plays: the next pieces scheduled, and the time shown
function musicTick() {
	clearInterval(music.timer);
	music.timer = setInterval(() => {
		if (!music.playing) { clearInterval(music.timer); music.timer = 0; return; }
		musicFill();
		renderPlayer();
	}, 250);
}

// The job over: the music stops and the list goes
function musicClose() {
	if (!music.list.length && !music.td) return;
	musicClear();
	if (music.td) music.td.closed = true;
	music.td = null;
	music.list = [];
	music.index = -1;
	music.note = null;
	music.playing = false;
	music.cursor = 0;
	clearInterval(music.timer);
	music.timer = 0;
	renderPlayer();
	if (typeof danceUpdate === "function") danceUpdate();
}

const clock = (s) => Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0");
function renderPlayer() {
	const it = music.list[music.index];
	$("player").hidden = !it || state.screen !== "working";
	if (!it) return;
	// Nothing left to open (musicGone): said, and the buttons off
	const none = music.list.every((x) => x.gone);
	for (const id of ["pl-play", "pl-rew", "pl-ff"]) $(id).disabled = none;
	if (none) {
		$("player-name").textContent = tr("No music to play");
		$("player-sub").textContent = tr("Its files were not found");
		$("player-at").textContent = $("player-len").textContent = clock(0);
		$("player-bar").style.width = $("scrub-knob").style.left = "0%";
		$("player-art").hidden = true;
		$("player-none").hidden = false;
		$("pl-play").classList.remove("on");
		$("pl-prev").disabled = $("pl-next").disabled = true;
		return;
	}
	$("player-name").textContent = it.name;
	const packs = new Set(music.list.filter((x) => !x.gone).map((x) => x.hive)).size;
	// A game skipped: said until the track after the one played instead
	if (music.note && music.note.at !== music.index) music.note = null;
	const sub = (music.note ? tr("Track {n} of {of}", { n: it.n, of: it.of }) + " · " : (packs > 1 ? tr("Track {n} of {of} · {packs} games' music to choose from", { n: it.n, of: it.of, packs }) : tr("Track {n} of {of} · from its finished .hive", { n: it.n, of: it.of })));
	if (music.note) $("player-sub").replaceChildren(sub, Object.assign(document.createElement("span"), { className: "skip", textContent: music.note.text }));
	else $("player-sub").textContent = sub;
	const at = scrubbing != null ? scrubbing : Math.min(musicPos(), it.secs);
	const share = (it.secs ? at / it.secs * 100 : 0) + "%";
	$("player-at").textContent = clock(at);
	$("player-len").textContent = clock(it.secs);
	$("player-bar").style.width = share;
	$("scrub-knob").style.left = share;
	$("scrub").setAttribute("aria-valuetext", tr("{clock} of {clock2}", { clock: clock(at), clock2: clock(it.secs) }));
	$("player-art").hidden = !it.art;
	if (it.art && $("player-art").src !== it.art) $("player-art").src = it.art;
	$("player-none").hidden = !!it.art;
	const play = $("pl-play");
	play.classList.toggle("on", music.playing);
	play.title = music.playing ? tr("Pause") : tr("Play");
	play.setAttribute("aria-label", play.title);
	$("pl-prev").disabled = !music.list.slice(0, music.index).some((x) => !x.gone) && at < 2;
	$("pl-next").disabled = !music.list.slice(music.index + 1).some((x) => !x.gone);
}
$("pl-play").addEventListener("click", () => music.playing ? musicPause() : musicPlayFrom(music.index, music.cursor));
$("pl-prev").addEventListener("click", () => musicPos() > 2 ? (music.playing ? musicPlayFrom(music.index, 0) : (music.cursor = 0, renderPlayer())) : musicSkip(-1));
$("pl-next").addEventListener("click", () => musicSkip(1));
for (const [id, by] of [["pl-rew", -10], ["pl-ff", 10]]) $(id).addEventListener("click", () => {
	const to = Math.max(0, Math.min(musicPos() + by, music.list[music.index].secs - 0.1));
	if (music.playing) musicPlayFrom(music.index, to); else { music.cursor = to; renderPlayer(); }
});
// ---- Add games: compressing and copying at once ------------------------
//
// Two panels (index.html, lanes): compressing, one game at a time, and
// copying, the games that need nothing first, then each compressed one as
// it is ready (main.rs, add_games). Each has its scene, what it is at, a bar
// for all of it and one for this game, its speed and time left, and its
// queue behind Details: a row a game, Waiting, then at work, then Done or
// Failed (games.rs's failed, by name, at the end). games-step names the
// game by its place in the picks

const Q_ICON = { wait: "○", run: "●", ok: "✓", bad: "✗" };
const LANES = ["make", "copy"];

function laneNew() {
	return { at: null, k: 0, n: 0, base: 0, bytes: 0, done: 0, total: 0, samples: [], shown: null, follow: false, open: false, over: false };
}

function queueStart(c) {
	state.queue = c.games.map((x) => ({ name: x.name, tag: x.tag, sub: SHELF_NAME[x.tag] + " · " + (x.make === "hive" ? MAKE_NAME[x.make] + ", " + (QUALITY.find((q) => q.id === x.preset) || { name: "" }).name : MAKE_NAME[x.make]),
		// (with Compress files off, one made another way on its way there is part of copying it)
		make: state.games.compress && x.make !== "same", bytes: x.bytes || 0, mk: "wait", cp: "wait", share: 0 }));
	state.lanes = { make: laneNew(), copy: laneNew() };
	const making = state.queue.some((r) => r.make);
	$("lanes").hidden = !state.queue.length;
	$("lanes").classList.toggle("one", !making);
	$("lane-make").hidden = !making;
	for (const k of LANES) {
		$(k + "-rows").hidden = true;
		$(k + "-rows").scrollTop = 0;
		$(k + "-more").setAttribute("aria-expanded", "false");
		$(k + "-all").style.width = "0";
		$(k + "-one").style.width = "0";
		$(k + "-figs").textContent = "";
		laneBarText(k + "-all", "", "");
		laneBarText(k + "-one", "", "");
	}
	// The copy's ring, its parts by their bytes: the games, then covers and
	// videos, the audio (copyWhole)
	state.lanes.copy.w = { g: state.queue.reduce((n, r) => n + r.bytes, 0), m: mediaBytes(), a: avBytes() };
	for (const id of ["make-all-eta", "make-one-eta", "copy-all-eta"]) setEta(id, 0);
	$("make-now").textContent = tr("Starting");
	$("copy-head").textContent = tr("Copying");
	$("copy-all").parentElement.classList.remove("busy");
	makeRested = false;
	$("copy-now").textContent = making ? tr("Waiting for a game to copy") : tr("Starting");
	// (the artwork's own bar there from the start, so nothing under it moves when the first arrives)
	zSrc.lane(state.games.dlArt ? artLacks().length : 0);
	renderLanes();
}

// A game's compressing done, on its row
function madeOk(r) {
	if (r.mk === "run") r.mk = "ok";
}

// A games stage, on its panel: a game starting to compress or to copy, or
// the BIOS files, covers and videos, box art at the end of the copy
function laneStep(st) {
	const q = state.queue, L = state.lanes;
	if (!q || !L) return;
	const r = st.job != null ? q[st.job] : null;
	if (st.stage === "make") {
		const before = L.make.at != null ? q[L.make.at] : null;
		if (before && before !== r) madeOk(before);
		if (!r) return;
		r.mk = "run";
		r.share = 0;
		L.make.at = st.job;
		L.make.k = st.index;
		L.make.n = st.total;
		$("make-now").textContent = r.name + " · " + tr("{index} of {total}", { index: st.index + 1, total: st.total });
		return renderLanes();
	}
	// The copy: the game before it done, this one at work
	const before = L.copy.at != null ? q[L.copy.at] : null;
	if (before && before !== r && before.cp === "run") before.cp = "ok";
	if (before && before !== r) L.copy.fin = (L.copy.fin || 0) + 1;
	L.copy.at = r ? st.job : null;
	if (r) {
		// (a game copied the moment it is compressed: its compressing done;
		// one copied already, its box art after: still counted done)
		madeOk(r);
		if (r.cp !== "ok" && r.cp !== "bad") r.cp = "run";
		r.cpStage = st.stage;
	}
	if (st.stage === "wait") {
		$("copy-now").textContent = tr("Waiting for compression");
		figText("copy-figs", "");
		$("copy-one").style.width = "0";
		laneBarText("copy-one", tr("Game"), "");
		L.copy.bytes = 0;
		return renderLanes();
	}
	// While the copy waits for the compressing: the covers and videos of a
	// game on the card already, or its box art, in the copy's own lane
	// (and every cover and video a list's entries name, once all its games
	// are on: by its system)
	if (st.stage === "side" || st.stage === "side-art" || st.stage === "side-list") {
		$("copy-now").textContent = st.stage === "side-art" ? tr("Box art") + " · " + st.name
			: tr("Box art and videos") + " · " + (st.stage === "side-list" ? SHELF_NAME[st.name] || st.name : st.name);
		figText("copy-figs", "");
		$("copy-one").style.width = (st.total ? st.index / st.total * 100 : 0) + "%";
		laneBarText("copy-one", st.stage === "side-art" ? tr("Box art") : tr("Files"), st.stage !== "side-art" && st.total > 1 ? tr("{index} of {total}", { index: st.index + 1, total: st.total }) : "", true);
		L.copy.bytes = 0;
		return renderLanes();
	}
	if (st.stage === "send") {
		L.copy.base = L.copy.done;
		L.copy.bytes = st.bytes || 0;
		$("copy-now").textContent = (SHELF_NAME[r.tag] || r.tag) + " · " + r.name;
		// The system's bar, then the game's, as compressing's are (the whole copy is counted beside its title, and under
		// them). The system's by its games' bytes: its others are added up here, once a game
		const sys = state.queue.filter((x) => x.tag === r.tag), sum = (l) => l.reduce((a, x) => a + x.bytes, 0);
		const over = sys.filter((x) => x !== r && (x.cp === "ok" || x.cp === "bad"));
		L.copy.sys = { r, all: sum(sys), done: sum(over) };
		copyBars(0);
		laneBarText("copy-all", SHELF_NAME[r.tag] || r.tag, tr("{over} of {sys}", { over: (over.length + 1).toLocaleString(), sys: sys.length.toLocaleString() }), true);
		laneBarText("copy-one", tr("Game"), L.copy.bytes ? sizeOf(0, L.copy.bytes) : "");
	} else {
		// A system's covers and videos and box art, after its games; and
		// after every game, the BIOS files: a part of its own, its bars from
		// its own start (not the games' full bar)
		const rest = st.stage !== "bios" && q.some((x) => !x.skipped && !["ok", "bad", "skip"].includes(x.cp));
		if (L.copy.avOn) { L.copy.avOn = false; L.copy.extras = false; L.copy.fA = 1; }
		if (!rest && !L.copy.extras) {
			L.copy.extras = true;
			L.copy.fG = 1;
			setEta("copy-all-eta", 0);
			$("copy-head").textContent = tr("Box Art, Videos and BIOS");
			$("copy-all").style.width = "0";
		}
		L.copy.bytes = 0;
		figText("copy-figs", "");
		$("copy-one").style.width = "0";
		laneBarText("copy-one", "", "");
		const all = $("copy-all").parentElement;
		all.classList.toggle("busy", st.stage === "bios");
		if (st.stage === "bios") {
			L.copy.fM = 1;
			$("copy-now").textContent = trn(st.total, "{total} BIOS file into Bios", "{total} BIOS files into Bios", { total: st.total.toLocaleString() });
			laneBarText("copy-all", tr("BIOS files||label"), "", true);
		} else if (st.stage === "media") {
			const [k, n] = st.of || [0, 1];
			const part = st.total ? st.index / st.total : 0;
			$("copy-now").textContent = tr("Box art and videos for {SHELF_NAME}", { SHELF_NAME: SHELF_NAME[st.name] || st.name }) + (n > 1 ? " · " + tr("list {k} of {n}", { k: k + 1, n }) : "");
			$("copy-all").style.width = part * 100 + "%";
			// (the ring: each system's part by its games, as far as it got)
			const got = L.copy.tags ||= {};
			got[st.name] = Math.max(got[st.name] || 0, (k + part) / n);
			L.copy.fM = q.reduce((a, x) => a + (got[x.tag] || 0), 0) / q.length;
			laneBarText("copy-all", tr("Box art and videos"), tr("{index} of {total} files", { index: st.index.toLocaleString(), total: st.total.toLocaleString() }), true);
		} else if (st.stage === "art") {
			$("copy-now").textContent = tr("Box art for {name}", { name: st.name }) + " · " + tr("{index} of {total}", { index: st.index + 1, total: st.total });
			$("copy-all").style.width = st.index / st.total * 100 + "%";
			laneBarText("copy-all", tr("Box art"), tr("{index} of {total}", { index: st.index + 1, total: st.total }), true);
		}
	}
	laneRings();
	renderLanes();
}

// "1.8 of 2.1 GB", the unit once when both share it
// (one unit for both: "0 of 128 KB", "0.4 of 2.1 GB")
function sizeOf(a, b) {
	const y = size(b), u = y.split(" ")[1], n = size(a).split(" ");
	const x = !a ? "0" : n[1] === u ? n[0] : { KB: a / 1e3, MB: a / 1e6, GB: a / 1e9, TB: a / 1e12 }[u].toFixed(1);
	return tr("{x} of {y}", { x, y });
}
// The copy's bars: its system's, and its game's, `share` done
function copyBars(share) {
	const s = state.lanes.copy.sys;
	$("copy-all").style.width = (s.all ? (s.done + s.r.bytes * share) / s.all : 0) * 100 + "%";
	$("copy-one").style.width = share * 100 + "%";
}
// A bar's words: what it measures at its left, how far at its right (null:
// left as it is)
// A bar's name and figures, set only when they change. `roll`: a name that
// changes now and then (a part, a system) scrolls up, the old one out above
// and the new one in from below, on the shared spring; figures, and names
// that change many times a second, change in place
function laneBarText(id, left, right, roll) {
	const l = $(id + "-l"), r = $(id + "-r");
	if (left != null && (l.dataset.text ?? l.textContent) !== left) barRoll(l, left, roll);
	if (right != null && r.textContent !== right) r.textContent = right;
}
function barRoll(l, text, roll) {
	const was = l.dataset.text ?? l.textContent;
	l.dataset.text = text;
	l.getAnimations({ subtree: true }).forEach((a) => a.cancel());
	if (!roll || !was || !text || !l.getClientRects().length || matchMedia("(prefers-reduced-motion: reduce)").matches) { l.textContent = text; return; }
	const old = document.createElement("span"), nu = document.createElement("span");
	old.className = "roll-old"; old.textContent = was;
	nu.className = "roll-new"; nu.textContent = text;
	l.replaceChildren(nu, old);
	old.animate([{ transform: "none", opacity: 1 }, { transform: "translateY(-100%)", opacity: 0 }], { duration: 260, easing: "ease-in", fill: "forwards" });
	nu.animate([{ transform: "translateY(100%)", opacity: 0 }, { transform: "none", opacity: 1 }], { duration: 520, delay: 90, easing: getComputedStyle(document.documentElement).getPropertyValue("--mk-spring").trim() || "ease-out", fill: "backwards" })
		.finished.then(() => { if (l.dataset.text === text) l.textContent = text; }, () => {});
}
// The copy's whole job, for its ring: each part's share by its bytes
function copyWhole() {
	const c = state.lanes.copy, w = c.w || { g: 1, m: 0, a: 0 }, all = w.g + w.m + w.a;
	return all ? Math.min(1, (w.g * (c.fG || 0) + w.m * (c.fM || 0) + w.a * (c.fA || 0)) / all) : 0;
}
// The rings up top drawn again when a whole percent of either changes
let ringsKey = "";
function laneRings() {
	const L = state.lanes;
	if (!L) return;
	const key = Math.floor((L.make.whole || 0) * 100) + "|" + Math.floor(copyWhole() * 100) + "|" + L.make.over;
	if (key === ringsKey) return;
	ringsKey = key;
	renderStatus();
}

// Its speed from the last few seconds: bytes a second
function laneRate(lane, x) {
	const now = performance.now();
	lane.samples.push([now, x]);
	while (lane.samples.length > 2 && now - lane.samples[0][0] > 4000) lane.samples.shift();
	const [t0, x0] = lane.samples[0];
	return now - t0 > 400 ? ((x - x0) * 1000) / (now - t0) : 0;
}

// Its bytes and speed (its time left is beside its bar: laneTimes)
function laneFigs(id, done, total, speed) {
	// (the time left has the audio and video after the games in it, so the size has too)
	if (id === "copy-figs") total += ((state.job || {}).audio || []).reduce((n, a) => n + (a.after || 0), 0);
	figText(id, tr("{MB} of {MB2} MB", { MB: MB(done), MB2: MB(total) }) + (speed >= 5e4 ? " · " + (speed / 1e6).toFixed(1) + " MB/s" : ""));
}
// Each lane's figures line: what it moved, then its times left (setEta),
// as the write's line has them ("… · about 5 s left")
const FIGS = { "make-figs": { text: "", all: "", one: "" }, "copy-figs": { text: "", all: "", one: "" } };
function figText(id, text) {
	FIGS[id].text = text;
	laneFigsShow(id);
}
function laneFigsShow(id) {
	const f = FIGS[id];
	let t = [f.text, compressPaused ? tr("Paused") : f.all && (f.all === "…" ? f.all : tr("about {all} left", { all: f.all }))].filter(Boolean).join(" · ");
	// (compressing's game: its time left at its bar's right)
	if (id === "make-figs") laneBarText("make-one", null, !f.one ? "" : f.one === "…" ? "…" : tr("about {one}", { one: f.one }));
	// (nothing to say yet: blank, its room kept)
	if (t === "…") t = "";
	if ($(id).textContent !== t) $(id).textContent = t;
}

// ---- the lanes' times left --------------------------------------------------

// Compressing's speed: the bytes of game compressed so far (as they were
// before) over the time it has been compressing, a pause left out (the
// whole time, so a CD game, whose share moves only as each of its tracks
// is done, counts as it really goes). Copying's: the bytes on the card over
// the time spent copying them, the waits for the compressing left out (its
// progress comes a few times a second while it copies; a longer gap is a
// wait or a pause)
function makeClock(lane) {
	const now = performance.now();
	if (lane.t0 == null) lane.t0 = now;
	const paused = (lane.pausedMs || 0) + (compressPaused && lane.pauseAt != null ? now - lane.pauseAt : 0);
	return (now - lane.t0 - paused) / 1000;
}
function copyClock(lane, done) {
	const now = performance.now();
	if (lane.lastT != null && now - lane.lastT < 2000 && done >= lane.lastX) {
		lane.ms = (lane.ms || 0) + (now - lane.lastT);
		lane.moved = (lane.moved || 0) + (done - lane.lastX);
		copyFit(lane, now - lane.lastT, done - lane.lastX, (lane.fin || 0) - (lane.lastF || 0));
	}
	lane.lastF = lane.fin || 0;
	lane.lastT = now;
	lane.lastX = done;
	return lane.ms > 1500 && lane.moved > 0 ? lane.moved / (lane.ms / 1000) : 0;
}

// What a card takes for a file, however small, and for each MB of it: both measured, by least squares over each second
// of the copy. By bytes alone, a system of small games (thousands of 8 KB) said hours for a copy of minutes
function copyFit(lane, ms, bytes, files) {
	const w = lane.win ||= { ms: 0, b: 0, f: 0 }, s = lane.fit ||= { ff: 0, fb: 0, bb: 0, ft: 0, bt: 0 };
	w.ms += ms; w.b += bytes / 1e6; w.f += files;
	if (w.ms < 1000) return;
	s.ff += w.f * w.f; s.fb += w.f * w.b; s.bb += w.b * w.b; s.ft += w.f * w.ms; s.bt += w.b * w.ms;
	lane.win = null;
}
// The seconds left for these. Files all of a size cannot tell the two apart: then by bytes, when those left are of
// about that size too, and not known otherwise (nor from next to nothing: a few KB do not say how long a GB takes)
function copyLeft(lane, bytes, files) {
	const s = lane.fit, mb = bytes / 1e6;
	if (s && s.ff * s.bb > 0 && bytes < 500 * lane.moved && s.ff * s.bb - s.fb * s.fb > .05 * s.ff * s.bb) {
		const det = s.ff * s.bb - s.fb * s.fb, each = (s.bt * s.ff - s.ft * s.fb) / det, per = (s.ft * s.bb - s.bt * s.fb) / det;
		if (each > 0) return (per > 0 ? per * files + each * mb : s.bt / s.bb * mb) / 1000;
	}
	const like = !lane.fin || !files || bytes / files <= 4 * lane.moved / lane.fin;
	return lane.rate && like ? bytes / lane.rate : Infinity;
}

// A time left, short, for beside a bar: "~40 s", "~12 min", "~1 h 5 min";
// "…" while there's no speed to go on yet
function shortTime(seconds) {
	if (seconds === 0) return "";
	if (!isFinite(seconds) || seconds < 0) return "…";
	if (seconds < 60) return tr("~{s} s", { s: Math.max(5, Math.round(seconds / 5) * 5) });
	const m = Math.round(seconds / 60);
	return m < 60 ? tr("~{m} min", { m }) : tr("~{floor} h {m} min", { floor: Math.floor(m / 60), m: m % 60 });
}
// A lane's time left ("make-all-eta", "make-one-eta", "copy-all-eta"),
// into its figures line
function setEta(id, seconds) {
	const t = shortTime(seconds);
	const [lane, which] = id.split("-");
	FIGS[lane + "-figs"][which] = t && t !== "…" ? t.slice(1) : t;
	laneFigsShow(lane + "-figs");
}

// Each lane's times, again: Compressing, all and this game; Copying, all:
// the bytes still to copy at the card's speed, or, while games are still
// being compressed, the compressing left and then about a game's copy,
// whichever is later
function laneTimes() {
	const q = state.queue, L = state.lanes;
	if (!q || !L) return;
	const mk = L.make, cp = L.copy;
	const making = q.some((x) => x.make) && !mk.over;
	if (making) {
		const rows = q.filter((x) => x.make);
		const all = rows.reduce((a, x) => a + x.bytes, 0);
		const done = rows.reduce((a, x) => a + (x.mk === "ok" || x.mk === "bad" ? x.bytes : x.mk === "run" ? x.bytes * x.share : 0), 0);
		const secs = makeClock(mk);
		const rate = secs > 3 && done > 0 ? done / secs : 0;
		const r = mk.at != null ? q[mk.at] : null;
		mk.left = rate ? (all - done) / rate : Infinity;
		setEta("make-all-eta", mk.left);
		setEta("make-one-eta", r && r.mk === "run" ? (rate ? r.bytes * (1 - r.share) / rate : Infinity) : 0);
	} else {
		mk.left = 0;
		setEta("make-all-eta", 0);
		setEta("make-one-eta", 0);
	}
	// (the audio and video after the games, in the time too. A film made smaller first takes as long as it takes:
	// said once its own speed is known)
	const list = (state.job || {}).audio || [], av = cp.av, avLeft = list.reduce((n, a) => n + (a.after || 0), 0) - (av ? av.base + av.got : 0);
	if (av) return setEta("copy-all-eta", avLeft <= 0 ? 0 : av.rate ? avLeft / av.rate : Infinity);
	const avTime = avLeft <= 0 ? 0 : cp.rate && !list.some((a) => a.fit) ? copyLeft(cp, avLeft, list.length) : Infinity;
	if (cp.extras || !cp.total) return setEta("copy-all-eta", cp.extras ? avTime : Infinity);
	const left = cp.total - cp.done;
	if (left <= 0) return setEta("copy-all-eta", avTime);
	if (!cp.rate) return setEta("copy-all-eta", Infinity);
	const games = Math.max(1, q.filter((x) => x.cp !== "ok" && x.cp !== "bad" && x.cp !== "skip").length);
	setEta("copy-all-eta", Math.max(copyLeft(cp, left, games), making ? mk.left + copyLeft(cp, left / games, 1) : 0) + avTime);
}

// The two progresses, on their panels. Compressing's is the games to make,
// a thousand each: in bytes, the games' sizes before, for its speed
function laneProgress(p) {
	const q = state.queue, L = state.lanes;
	if (!q || !L || !p.total) return;
	if (p.phase === "gamemake") {
		const lane = L.make;
		const r = lane.at != null ? q[lane.at] : null;
		if (r) {
			r.share = Math.max(0, Math.min(1, p.done / 1000 - lane.k));
			$("make-one").style.width = r.share * 100 + "%";
		}
		// The bar by bytes of game, as its time left counts them: a big CD
		// game moves it more than a small cartridge
		const rows = q.filter((x) => x.make);
		if (!rows.length) return;
		const all = rows.reduce((a, x) => a + x.bytes, 0);
		const done = rows.reduce((a, x) => a + (x.mk === "ok" || x.mk === "bad" ? x.bytes : x.mk === "run" ? x.bytes * x.share : 0), 0);
		const part = p.done >= p.total ? 1 : all ? done / all : p.done / p.total;
		lane.whole = part;
		// The system's bar: its games' bytes, as the whole job's
		if (r) {
			const sys = rows.filter((x) => x.tag === r.tag);
			const sAll = sys.reduce((a, x) => a + x.bytes, 0);
			const sDone = sys.reduce((a, x) => a + (x.mk === "ok" || x.mk === "bad" ? x.bytes : x.mk === "run" ? x.bytes * x.share : 0), 0);
			$("make-all").style.width = (sAll ? sDone / sAll : 0) * 100 + "%";
			laneBarText("make-all", SHELF_NAME[r.tag] || r.tag, tr("{indexOf} of {sys}", { indexOf: sys.indexOf(r) + 1, sys: sys.length }), true);
			laneBarText("make-one", tr("Game"), null);
		}
		laneFigs("make-figs", done, all, laneRate(lane, done));
		laneRings();
		laneTimes();
		if (beeOn) bee.progress(part);
		// All made: the bees' work is done, the copy goes on
		if (p.done >= p.total && !lane.over) {
			lane.over = true;
			if (r) madeOk(r);
			lane.at = null;
			$("make-now").textContent = tr("All compressed");
			figText("make-figs", "");
			$("make-all").style.width = "100%";
			$("make-one").style.width = "100%";
			laneBarText("make-all", null, "");
			laneRings();
			// The bees' victory loop, then the finished meadow left still and
			// Zyper napping in front of it while the copy goes on
			if (beeOn) { bee.gameDone(); bee.finish(true); beeOn = false; frolic.cheer(); setTimeout(() => { if (lane.over) { makeRested = true; renderFoot(); } }, 3600); }
			step(sendOn ? "write" : "make");
			// (Add games' own job; an erase's headline is the write's)
			if (state.job && state.job.action === "games") gamesHead(state.job);
			renderFoot();
		}
		return renderLanesSoon();
	}
	if (p.phase === "avmake" || p.phase === "avcopy") return avProgress(p);
	if (p.phase === "gameart") {
		$("copy-all").parentElement.classList.remove("busy");
		$("copy-all").style.width = p.done / p.total * 100 + "%";
		laneBarText("copy-all", tr("Box art"), null, true);
		return;
	}
	// the Migration Assistant's files from the old card, after the games (migration.js)
	if (p.phase === "migrating") {
		$("copy-all").parentElement.classList.remove("busy");
		$("copy-all").style.width = (p.total ? p.done / p.total * 100 : 100) + "%";
		laneBarText("copy-all", tr("From {zFrom}", { zFrom: window.zFrom() }), tr("{done} of {total}", { done: p.done.toLocaleString(), total: p.total.toLocaleString() }), true);
		return;
	}
	if (p.phase === "gamecopy") {
		const lane = L.copy;
		if (lane.extras) return;
		lane.done = p.done;
		lane.total = p.total;
		lane.rate = copyClock(lane, p.done) || lane.rate || 0;
		laneTimes();
		if (lane.bytes) {
			const got = Math.min(lane.bytes, Math.max(0, p.done - lane.base));
			copyBars(got / lane.bytes);
			laneBarText("copy-one", null, sizeOf(got, lane.bytes));
		}
		lane.w.g = p.total;
		lane.fG = p.done / p.total;
		laneFigs("copy-figs", p.done, p.total, laneRate(lane, p.done));
		laneRings();
		if (sendOn) send.overall(p.done / p.total);
	}
}

// The times left again each second while games are added: between a CD
// game's progress, which comes as each of its tracks is done, time still
// passes
setInterval(() => { if (state.screen === "working" && state.queue) laneTimes(); }, 1000);

// The queue lists in view drawn at most once a frame
let lanesFrame = 0;
// A lane's list: its height and where it's scrolled to, kept from the
// browser's own resize and scroll events
const laneViews = new Map();
const laneSized = new ResizeObserver((list) => {
	for (const e of list) { const v = laneViews.get(e.target); if (v) v.h = e.contentRect.height; }
	renderLanesSoon();
});
function laneView(box) {
	let v = laneViews.get(box);
	if (!v) {
		v = { h: 0, top: 0 };
		laneViews.set(box, v);
		laneSized.observe(box);
	}
	return v;
}
function renderLanesSoon() {
	if (!lanesFrame) lanesFrame = requestAnimationFrame(() => { lanesFrame = 0; renderLanes(); });
}

function renderLanes() {
	const q = state.queue;
	if (!q) return;
	const made = q.filter((r) => r.make);
	const count = (rows, key) => {
		const done = rows.filter((r) => r[key] === "ok").length, bad = rows.filter((r) => r[key] === "bad").length, left = rows.length - done - bad;
		return [done && tr("{done} done", { done: done.toLocaleString() }), bad && tr("{bad} failed", { bad }), left && tr("{left} to go", { left: left.toLocaleString() })].filter(Boolean).join(" · ");
	};
	$("make-count").textContent = count(made, "mk");
	// Copying: how many of the games are on the card
	const on = q.filter((r) => r.cp === "ok").length, bad = q.filter((r) => r.cp === "bad").length;
	$("copy-count").textContent = trn(q.length, "{on} of {q} game{avCount}", "{on} of {q} games{avCount}", { on: on.toLocaleString(), q: q.length.toLocaleString(), avCount: avCount() }) + (bad ? " · " + tr("{bad} failed", { bad }) : "");
	for (const k of LANES) if (!$(k + "-rows").hidden) renderLaneRows(k);
}

// A queue draws only the rows in view, each at its place in a box as tall
// as the whole list, so two thousand games cost what a dozen do: a row's
// height and the gap under it (style.css, .q-row)
const Q_ROW = 46, Q_GAP = 4;
function renderLaneRows(kind) {
	const q = state.queue, lane = state.lanes[kind];
	const list = kind === "make" ? q.map((r, i) => i).filter((i) => q[i].make) : q.map((r, i) => i);
	const box = $(kind + "-rows");
	let space = box.firstElementChild;
	if (!space || !space.classList.contains("q-space")) { box.replaceChildren(); space = document.createElement("div"); space.className = "q-space"; box.append(space); }
	space.style.height = Math.max(0, list.length * (Q_ROW + Q_GAP) - Q_GAP) + "px";
	// The one at work in view, once when it changes (the player may scroll)
	const atPos = lane.at != null ? list.indexOf(lane.at) : -1;
	if (atPos >= 0 && (lane.follow || lane.shown !== lane.at)) {
		lane.shown = lane.at;
		lane.follow = false;
		const v = laneView(box);
		box.scrollTop = v.top = Math.max(0, Math.min(list.length * (Q_ROW + Q_GAP) - v.h, atPos * (Q_ROW + Q_GAP) - v.h / 2 + Q_ROW / 2));
	}
	// (its height and scroll as the browser last told them: read off the
	// list after its rows changed, they made the page lay out again)
	const v = laneView(box);
	const first = Math.max(0, Math.floor(v.top / (Q_ROW + Q_GAP)) - 2);
	const last = Math.min(list.length, Math.ceil((v.top + (v.h || 200)) / (Q_ROW + Q_GAP)) + 2);
	const need = Math.max(0, last - first);
	while (space.children.length < need) {
		const r = document.createElement("div");
		r.innerHTML = '<span class="q-ic"></span><div class="q-name"><div></div><div class="q-sub"></div></div><div class="q-st"></div>';
		space.append(r);
	}
	while (space.children.length > need) space.lastChild.remove();
	// A game made into a .hive: click it to listen to it (its first track)
	const now = music.list[music.index];
	for (let k = 0; k < need; k++) {
		const i = list[first + k], x = q[i], el = space.children[k];
		const st = kind === "make" ? x.mk : x.cp;
		const can = music.list.some((t) => t.job === i);
		el.className = "q-row " + st + (can ? " can-play" : "") + (now && now.job === i ? " playing" : "");
		el.dataset.job = i;
		el.title = can ? (now && now.job === i ? tr("Playing now") : tr("Click to listen")) : "";
		el.style.top = (first + k) * (Q_ROW + Q_GAP) + "px";
		el.style.setProperty("--sys", SYS_COLOR.get(x.tag) || "var(--text-dim)");
		el.querySelector(".q-ic").textContent = Q_ICON[st];
		el.querySelector(".q-name div").textContent = x.name;
		// (a game compressed: what it was, what it is now, and the share saved)
		const subEl = el.querySelector(".q-sub");
		if (st !== "bad" && x.sizes) {
			const [before, after] = x.sizes;
			const pct = before ? Math.round((1 - after / before) * 100) : 0;
			const saved = document.createElement("span");
			saved.className = "q-saved";
			saved.textContent = size(before) + " → " + size(after) + (pct > 0 ? " · " + tr("saves {pct}%", { pct }) : "");
			subEl.replaceChildren(x.sub + " · ", saved);
		} else subEl.textContent = st === "bad" ? trSaid(x.why) : x.sub;
		const stEl = el.querySelector(".q-st");
		if (kind === "make" && st === "run") {
			stEl.replaceChildren(Math.round(x.share * 100) + "%");
			const bar = document.createElement("div");
			bar.className = "q-mini";
			bar.innerHTML = "<i></i>"; bar.firstChild.style.width = x.share * 100 + "%";
			stEl.append(bar);
		} else if (kind === "make") {
			stEl.textContent = st === "ok" ? tr("Compressed") : st === "bad" ? tr("Failed") : tr("Waiting");
		} else {
			stEl.textContent = st === "run" ? (x.cpStage === "art" ? tr("Box art") : tr("Copying"))
				: st === "ok" ? (x.skipped ? tr("On the card, skipped") : tr("Done")) : st === "bad" ? tr("Failed")
				: x.make && x.mk === "ok" ? tr("Compressed, to copy") : x.make ? tr("To compress") : tr("Waiting");
		}
	}
}

for (const k of LANES) {
	$(k + "-more").addEventListener("click", () => {
		const rows = $(k + "-rows");
		rows.hidden = !rows.hidden;
		$(k + "-more").setAttribute("aria-expanded", String(!rows.hidden));
		if (!rows.hidden && state.lanes) { state.lanes[k].follow = true; renderLaneRows(k); }
	});
	$(k + "-rows").addEventListener("scroll", (e) => { laneView(e.currentTarget).top = e.currentTarget.scrollTop; renderLaneRows(k); }, { passive: true });
	$(k + "-rows").addEventListener("click", (e) => {
		const row = e.target.closest(".q-row.can-play");
		if (!row) return;
		const at = music.list.findIndex((t) => t.job === Number(row.dataset.job));
		if (at < 0) return;
		// (the click wakes the sound, as WebKit asks)
		musicWake();
		musicPlayFrom(at, 0);
	});
}

// The send's failures, on their rows: by name, compressing's or copying's
function laneFailed(failed) {
	const q = state.queue;
	if (!q) return;
	for (const [n, why] of failed || []) {
		const r = q.find((x) => x.name === n && x.cp !== "ok");
		if (!r) continue;
		if (r.make && r.mk !== "ok") r.mk = "bad"; else r.cp = "bad";
		if (r.mk === "bad") r.cp = "bad";
		r.why = why;
	}
	for (const r of q) { if (r.mk === "run") r.mk = "ok"; if (r.cp === "run") r.cp = "ok"; }
	renderLanes();
}

// A games stage's words, saying the read-back when the Review page's switch
// asked for it
function copyWords(phase) {
	return "" + WORDS[phase][1] + (phase === "gamecopy" && state.games.checkCopies ? " " + tr("Reads back each file and compares it before it is put in place.") : "");
}

function took(ms) {
	const s = Math.max(1, Math.round(ms / 1000));
	return s < 60 ? tr("{s} s", { s }) : s < 3600 ? tr("{round} min", { round: Math.round(s / 60) }) : tr("{floor} h {round} min", { floor: Math.floor(s / 3600), round: Math.round(s % 3600 / 60) });
}

function gamesStep(st) {
	if (st.stage === "made") return musicAdd(st);
	if (st.stage === "sent" && st.to) musicMoved(st.to);
	if (state.screen !== "working" || !state.job) return;
	const q = state.queue;
	// Add games now, while ZyperOS is written: the compressing on its panel
	// only (the steps and Zyper's lane are the write's)
	const job = state.job || {};
	if (job.gamesNow && job.action !== "games" && (st.stage === "make" || st.stage === "sized")) {
		if (st.stage === "sized") { if (q && q[st.job]) q[st.job].sizes = st.sizes; renderLanes(); return; }
		// the bees over the compressing, as Add games has them: the day
		// moving with it, their ending when it's done (laneProgress), stopped
		// with the job (sceneStop)
		if (!beeOn) { bee.start(); beeOn = true; } else bee.gameDone();
		return laneStep(st);
	}
	// The copy after the write taking the games compressed while it was
	// written, all of them: their compressing is over, its panel left done
	if (st.stage === "make" && state.lanes && state.lanes.make.over) return;
	// A game the card has, skipped as asked: not compressed, not copied
	if (st.stage === "skipped") {
		const r = q && q[st.job];
		if (r) { r.cp = "ok"; r.skipped = true; r.make = false; renderLanes(); }
		return;
	}
	// A game's copy over: counted now (its row "bad" until the end says why)
	if (st.stage === "sent" || st.stage === "unsent") {
		const r = q && q[st.job];
		if (r && r.cp !== "bad") { r.cp = st.stage === "sent" ? "ok" : "bad"; renderLanes(); }
		return;
	}
	// A game just compressed: its real sizes, before and after, on its row
	if (st.stage === "sized") {
		if (q && q[st.job]) { q[st.job].sizes = st.sizes; renderLanes(); }
		return;
	}
	if (st.stage === "audio") return avStep(st);
	state.games.step = st;
	// (no game to copy: the box art and videos of those there already)
	if ((st.stage === "media" || st.stage === "art") && (!q || !q.length)) {
		$("phase").textContent = tr("Copying box art and videos");
		$("detail").textContent = (SHELF_NAME[st.name] || st.name) + " · " + (st.stage === "media" ? tr("{min} of {total} files", { min: Math.min(st.index + 1, st.total).toLocaleString(), total: st.total.toLocaleString() }) : tr("{min} of {total}", { min: Math.min(st.index + 1, st.total).toLocaleString(), total: st.total.toLocaleString() }));
		return;
	}
	if (st.stage === "bios" && (!q || !q.length)) {
		$("phase").textContent = trn(st.total, "Copying {total} BIOS file to Bios", "Copying {total} BIOS files to Bios", { total: st.total.toLocaleString() });
		$("detail").textContent = tr("Copies to the card's Bios folder.");
		return;
	}
	laneStep(st);
	if (st.stage === "make") {
		if (!q || !q.some((r) => r.make)) return;
		if (!beeOn) { bee.start(); beeOn = true; frolic.start(); renderFoot(); }
		else { bee.gameDone(); frolic.cheer(); }
		return;
	}
	if (!sendOn && st.stage !== "wait") { send.start(q ? q.filter((r) => !r.skipped).length : st.total); sendOn = true; renderFoot(); }
	if (st.stage !== "wait") step("write");
	if (st.stage === "send") send.game(st.index);
}

// Copying: the audio and video files copied of those sent (games-step "audio")
function avCount() {
	const n = state.job && state.job.audio ? state.job.audio.length : 0;
	return n ? " · " + trn(n, "{avDone} of {n} audio or video file", "{avDone} of {n} audio and video files", { avDone: (state.avDone || 0).toLocaleString(), n: n.toLocaleString() }) : "";
}
function avStep(st) {
	state.avDone = Math.min(st.index, st.total);
	if (!state.queue) {
		$("phase").textContent = trn(st.total, "Copying {total} audio or video file", "Copying {total} audio and video files", { total: st.total.toLocaleString() });
		$("detail").textContent = st.name ? st.name + " · " + tr("{index} of {total}", { index: (st.index + 1).toLocaleString(), total: st.total.toLocaleString() }) : "";
		return;
	}
	const L = state.lanes;
	if (L && !L.copy.avOn) {
		L.copy.avOn = true;
		L.copy.fG = 1;
		if (L.copy.extras) L.copy.fM = 1;
		L.copy.av = { base: 0, got: 0, rate: L.copy.rate || 0, t0: performance.now(), clock: {} };
		$("copy-head").textContent = tr("Audio and video");
		figText("copy-figs", "");
	}
	$("copy-all").parentElement.classList.remove("busy");
	$("copy-now").textContent = st.name;
	$("copy-one").style.width = "0";
	if (L) {
		const list = (state.job || {}).audio || [];
		L.copy.av.base = list.slice(0, st.index).reduce((n, a) => n + (a.after || 0), 0);
		L.copy.av.size = (list[st.index] || {}).after || 0;
		L.copy.av.got = 0;
		avBar();
		// (how many are done is counted above: here, which part it is)
		const at = ((state.job || {}).audio || [])[Math.min(st.index, st.total - 1)];
		laneBarText("copy-all", AV_NAME[at && at.kind] || tr("Audio and video"), "", true);
		laneBarText("copy-one", "", "");
	}
	renderLanes();
}
// How far the audio and video are, in bytes, as the games' bar counts them; their speed with what is made smaller first
function avBar() {
	const cp = state.lanes.copy, av = cp.av, list = (state.job || {}).audio || [], all = list.reduce((n, a) => n + (a.after || 0), 0), done = av.base + av.got, secs = (performance.now() - av.t0) / 1000;
	av.rate = list.some((a) => a.fit) ? (av.base && secs > 5 ? done / secs : 0) : copyClock(av.clock, done) || av.rate;
	cp.fA = all ? Math.min(1, done / all) : 1;
	$("copy-all").style.width = cp.fA * 100 + "%";
	laneFigs("copy-figs", (cp.total || 0) + done, cp.total || 0, av.rate);
	laneTimes();
	laneRings();
}
// One of them on its way (main.rs): made smaller first, in thousandths, then copied, in bytes. A song is over before its
// bar could be read, so only a long one has its own
function avProgress(p) {
	const av = state.lanes.copy.av;
	if (!av) return;
	const make = p.phase === "avmake", f = p.total ? p.done / p.total : 1;
	if (!make) av.got = av.size * f;
	if (make || p.total > 5e7) {
		$("copy-one").style.width = f * 100 + "%";
		laneBarText("copy-one", make ? tr("Compressing") : tr("Copying"), make ? Math.floor(f * 100) + "%" : sizeOf(p.done, p.total));
	}
	avBar();
}

// Our write is over: the next look has the card with its new ids (left). One that failed left it as no one knows, so it is
// chosen again by hand
function wroteCard(f) {
	if (state.cardWrite !== "on") return;
	state.cardWrite = f.ok ? "done" : null;
	if (!f.ok) { state.cardLeft = true; state.eraseFor = null; }
}
function finish(f) {
	if (state.opening) return openEnd(f);
	endBack = endReview;
	if (state.install && !state.install.over) return installEnd(f);
	wroteCard(f);
	// ZyperOS on the card before this ended (a New Install's write done, its
	// files after it): Back from a stop goes on to Add games, not the erase
	state.finishedOsOn = !!((state.job && state.job.installed) || (state.install && state.install.over));
	// (the copy after a New Install's write, or ZyperOS alone: the install's over)
	if (state.install) { state.install = null; renderStatus(); $("working").classList.remove("install-wait"); }
	sceneHome();
	const job = state.job || {};
	// A send done: the compressing folder emptied by it, so the next use of
	// it starts afresh
	if (f.ok && job.action === "games") { aheadFresh = true; aheadKey = ""; state.aheadUsed = false; state.ahead = null; }
	// ZyperOS on the card, on to its games: the ending as it goes
	if (f.ok && (job.action === "fresh" || job.action === "update") && job.gamesNow && !job.skipped) return chainGames();
	if (f.ok && job.action === "fresh" && !job.later && !job.skipped) { musicFinale(true); return toGames(); }
	if (job.action === "games") state.afterWrite = false;
	// What the card has now, for Audio and Video's list
	if (job.action === "games") state.av.for = undefined;
	// The card, still in: the Eject button's (endEject), whatever the end
	const ejCard = job.card || selected();
	state.finishedEject = ejCard ? { id: ejCard.id, flash: job.action === "drive" || !!ejCard.flash_drive, ok: !!f.ok, done: false, error: "" } : null;
	// The page it ends on (result.js, play.js): `head` and `what` for one that stopped, `lines` behind Details, `notes`
	// always shown, and what was read of the folders, for the games to copy again
	const say = { title: "", head: "", what: "", lines: [], notes: [], keep: state.endKeep, scan: state.games.scan };
	const yours = job.pico8 ? tr("your {p8}", { p8: p8(job.pico8.version) }) : "";
	// Only an update's copies (into Bios/PICO-8, and PortMaster's file) are
	// on the card before its write
	const copied = [job.copied && yours, job.pmCopied && tr("PortMaster's file")].filter(Boolean);
	const onlyCopies = copied.length > 0 && job.action !== "games" && !job.wrote;
	const copiedLine = (copied.length > 1 ? tr("Only {copied} were copied.", { copied: trAnd(copied) }) : tr("Only {copied} was copied.", { copied: trAnd(copied) }));
	const sent = state.games.copied;
	if (job.action === "games") {
		// What went, what was there, what failed
		const parts = [];
		if (sent && sent.copied) parts.push(trn(sent.copied, "Copied {copied} game ({size})", "Copied {copied} games ({size})", { copied: sent.copied.toLocaleString(), size: size(sent.bytes) }));
		if (sent && sent.made) parts.push(tr("{made} compressed", { made: sent.made }));
		if (sent && sent.alreadyThere) parts.push(tr("{alreadyThere} already there", { alreadyThere: sent.alreadyThere }));
		// the audio and video files next: "82 audio and video files"
		if (sent && sent.audio) parts.push((trn(sent.audio, "{audio} audio or video file", "{audio} audio and video files", { audio: sent.audio.toLocaleString() })));
		if (sent && sent.audioMade) parts.push((sent.audioBytesBefore > sent.audioBytesAfter ? tr("{audioMade} compressed, {size} smaller", { audioMade: sent.audioMade, size: size(sent.audioBytesBefore - sent.audioBytesAfter) }) : tr("{audioMade} compressed", { audioMade: sent.audioMade })));
		if (sent && sent.audioThere) parts.push(trn(sent.audioThere, "{audioThere} audio or video file already there", "{audioThere} audio and video files already there", { audioThere: sent.audioThere.toLocaleString() }));
		const md = sent && sent.media;
		const covers = (sent ? sent.covers : 0) + (md ? md.covers : 0), videos = md ? md.videos : 0;
		if (covers && covers === videos) parts.push(trn(covers, "box art and videos for {covers} game", "box art and videos for {covers} games", { covers: covers.toLocaleString() }));
		else {
			if (covers) parts.push(trn(covers, "box art for {covers} game", "box art for {covers} games", { covers: covers.toLocaleString() }));
			if (videos) parts.push(trn(videos, "videos for {videos} game", "videos for {videos} games", { videos: videos.toLocaleString() }));
		}
		if (md && md.bytesBefore > md.bytesAfter) parts.push(tr("box art and videos {size} smaller", { size: size(md.bytesBefore - md.bytesAfter) }));
		if (sent && sent.bios && sent.bios.length) parts.push(trn(sent.bios.length, "{bios} BIOS file copied", "{bios} BIOS files copied", { bios: sent.bios.length.toLocaleString() }));
		// PICO-8 and PortMaster: copied after the games, so on when it ended well
		const p8z = job.pico8 || job.gamesPico8, pmOn = job.portmaster || job.gamesPm;
		if (f.ok && p8z) parts.push("PICO-8");
		if (f.ok && pmOn) parts.push("PortMaster");
		// the Migration Assistant's files from the old card (migcopy.rs's Sent)
		const mig = state.migrated;
		if (mig && mig.copied) {
			const more = mig.copied - (mig.saves || 0) - (mig.bios || []).length;
			parts.push(tr("{saves} from {zFrom}", { saves: trList([mig.saves && (trn(mig.saves, "{saves} save", "{saves} saves", { saves: mig.saves.toLocaleString() })), mig.bios && mig.bios.length && (trn(mig.bios.length, "{bios} BIOS file", "{bios} BIOS files", { bios: mig.bios.length.toLocaleString() })), more > 0 && trn(more, "{more} file of settings and collections", "{more} files of settings and collections", { more: more.toLocaleString() })].filter(Boolean)), zFrom: window.zFrom() }));
		}
		if (mig && mig.favorites) parts.push(trn(mig.favorites, "{favorites} game made favorites", "{favorites} games made favorites", { favorites: mig.favorites.toLocaleString() }));
		if (mig && mig.backups) parts.push(trn(mig.backups, "{backups} older save kept as .bak", "{backups} older saves kept as .bak", { backups: mig.backups.toLocaleString() }));
		if (mig && mig.biosReplaced && mig.biosReplaced.length) parts.push(trn(mig.biosReplaced.length, "{biosReplaced} BIOS file replaced: the card's was the wrong size", "{biosReplaced} BIOS files replaced: the card's were the wrong size", { biosReplaced: mig.biosReplaced.length.toLocaleString() }));
		if (mig && mig.left.length) parts.push(trn(mig.left.length, "{left} file left as the card had it", "{left} files left as the card had them", { left: mig.left.length.toLocaleString() }));
		if (mig && mig.dreamcastFull && mig.dreamcastFull.length) say.notes.push(trn(mig.dreamcastFull.length, "{dreamcastFull} Dreamcast save not copied: the memory card is full", "{dreamcastFull} Dreamcast saves not copied: the memory card is full", { dreamcastFull: mig.dreamcastFull.length.toLocaleString() }));
		if (mig && mig.dreamcastGames && mig.dreamcastGames.length) say.notes.push(trn(mig.dreamcastGames.length, "{dreamcastGames} VMU game not copied", "{dreamcastGames} VMU games not copied", { dreamcastGames: mig.dreamcastGames.length.toLocaleString() }));
		if (mig && mig.playstationFull && mig.playstationFull.length) say.notes.push(trn(mig.playstationFull.length, "{playstationFull} PlayStation save not copied: memory card 2 is full", "{playstationFull} PlayStation saves not copied: memory card 2 is full", { playstationFull: mig.playstationFull.length.toLocaleString() }));
		const noFav = (mig && mig.favoritesNone) || [];
		if (noFav.length) {
			say.notes.push(trn(noFav.length, "{noFav} favorite not copied: no game of that name on the card", "{noFav} favorites not copied: no game of that name on the card", { noFav: noFav.length.toLocaleString() }));
			logPage("favorites not copied: " + noFav.map(([d, f]) => d + "/" + f).join("; ").slice(0, 3700));
		}
		if (mig && mig.unreadable && mig.unreadable.length) say.notes.push(trn(mig.unreadable.length, "{unreadable} picture not copied: cannot be read", "{unreadable} pictures not copied: cannot be read", { unreadable: mig.unreadable.length.toLocaleString() }));
		const failed = sent ? sent.failed : [];
		// Games with no cover, and why: none that fits, or GitHub not reached
		const noCover = sent && sent.noCover && sent.noCover.length ? " " + tr("No box art for {noCover}.", { noCover: sent.noCover.map(([n, why]) => n + " (" + why + ")").join("; ") }) : "";
		const biosLine = sent && sent.biosFailed && sent.biosFailed.length ? " " + tr("Not copied to Bios: {biosFailed}.", { biosFailed: sent.biosFailed.map(([n, why]) => n + " (" + why + ")").join("; ") }) : "";
		const mediaLine = md && md.failed && md.failed.length ? " " + (md.failed.length > 5 ? tr("Not copied: {failed} and {failed2} more.", { failed: md.failed.slice(0, 5).map(([n, why]) => n.split("/").pop() + " (" + why + ")").join("; "), failed2: md.failed.length - 5 }) : tr("Not copied: {failed}.", { failed: md.failed.slice(0, 5).map(([n, why]) => n.split("/").pop() + " (" + why + ")").join("; ") })) : "";
		const asWas = md && md.asTheyWere && md.asTheyWere.length ? " " + (md.asTheyWere.length > 3 ? tr("Copied without compressing: {asTheyWere} and {asTheyWere2} more.", { asTheyWere: md.asTheyWere.slice(0, 3).map(([n, why]) => n.split("/").pop() + " (" + why + ")").join("; "), asTheyWere2: md.asTheyWere.length - 3 }) : tr("Copied without compressing: {asTheyWere}.", { asTheyWere: md.asTheyWere.slice(0, 3).map(([n, why]) => n.split("/").pop() + " (" + why + ")").join("; ") })) : "";
		const avAs = sent && sent.audioAsTheyWere && sent.audioAsTheyWere.length ? " " + (sent.audioAsTheyWere.length > 3 ? tr("Copied without compressing: {audioAsTheyWere} and {audioAsTheyWere2} more.", { audioAsTheyWere: sent.audioAsTheyWere.slice(0, 3).map(([n, why]) => n + " (" + why + ")").join("; "), audioAsTheyWere2: sent.audioAsTheyWere.length - 3 }) : tr("Copied without compressing: {audioAsTheyWere}.", { audioAsTheyWere: sent.audioAsTheyWere.slice(0, 3).map(([n, why]) => n + " (" + why + ")").join("; ") })) : "";
		const avLine = sent && sent.audioFailed && sent.audioFailed.length ? " " + (sent.audioFailed.length > 5 ? tr("Not copied: {audioFailed} and {audioFailed2} more.", { audioFailed: sent.audioFailed.slice(0, 5).map(([n, why]) => n + " (" + why + ")").join("; "), audioFailed2: sent.audioFailed.length - 5 }) : tr("Not copied: {audioFailed}.", { audioFailed: sent.audioFailed.slice(0, 5).map(([n, why]) => n + " (" + why + ")").join("; ") })) : "";
		const failLine = failed.length ? " " + trn(failed.length, "{failed} game could not be added: {failed2}.", "{failed} games could not be added: {failed2}.", { failed: failed.length.toLocaleString(), failed2: failed.map(([n, why]) => n + " (" + why + ")").join("; ") }) : "";
		laneFailed(failed);
		if (sendOn) { if (f.ok && !failed.length) send.done(); else send.stop(f.ok ? "failed" : sent && (sent.cardRemoved || sent.cardFull) ? "removed" : "user"); }
		if (beeOn) { if (f.ok) bee.finish(); else bee.stop(); }
		beeOn = sendOn = false;
		makeRested = false;
		frolic.stop();
		if (f.ok) {
			const biosOnly = sent && !sent.copied && !sent.audio && sent.bios && sent.bios.length;
			say.title = job.updated ? (sent && sent.copied ? tr("ZyperOS is updated and your games are copied") : tr("ZyperOS is updated"))
				: job.installed ? tr("ZyperOS Installed")
				: mig && mig.copied ? tr("Files Migrated")
				: !failed.length && sent && !sent.copied && !sent.audio && (covers || videos || job.bare && job.bare.length) ? tr("Box Art and Videos Added")
				: biosOnly && !p8z && !pmOn ? tr("The BIOS files are on the card")
				: !sent || (!sent.copied && !sent.audio) ? (p8z || pmOn ? (p8z && pmOn ? tr("{p8z} are on the card", { p8z: trAnd([p8z && "PICO-8", pmOn && "PortMaster"].filter(Boolean)) }) : tr("{p8z} is on the card", { p8z: trAnd([p8z && "PICO-8", pmOn && "PortMaster"].filter(Boolean)) }))
					: failed.length ? tr("No games were added") : state.cardChangesMade ? tr("SD card changed") : tr("Already on the device"))
				: tr("Files Added");
			// (changes made to the SD card: said first when they were all there was)
			const cardLine = state.cardChangesMade && !(sent && (sent.copied || sent.audio)) ? trn(state.cardChangesMade, "{n} SD card change made.", "{n} SD card changes made.", { n: state.cardChangesMade.toLocaleString() }) + " " : "";
			const leftLine = state.cardLeft ? trn(state.cardLeft, "{cardLeft} file on the SD card could not be changed or deleted.", "{cardLeft} files on the SD card could not be changed or deleted.", { cardLeft: state.cardLeft.toLocaleString() }) : "";
			const made = parts.join(" · ");
			say.lines = [cardLine, leftLine, made && made.charAt(0).toUpperCase() + made.slice(1), failLine, biosLine, avLine, avAs, mediaLine, asWas, noCover].map((x) => x.trim()).filter(Boolean);
			state.games.scan = null;
			state.games.bios = {};
			state.games.biosFound = [];
			state.games.biosInfoFor = undefined;
			for (const id in state.usage) delete state.usage[id];
			state.games.biosSkip = new Set();
		} else if (sent && sent.cardFull) {
			// The card filled up: stopped cleanly, the rest named
			say.title = tr("The card is full");
			say.what = failLine.trim();
		} else if (sent && sent.cardRemoved) {
			// The card went away: when it is back, the rest can be sent
			say.title = tr("The card was removed");
			say.what = failLine.trim();
		} else {
			say.title = f.cancelled ? tr("Stopped") : tr("That did not work");
			say.head = f.cancelled ? (parts.length ? tr("Stopped: {parts}.", { parts: parts.join(" · ") }) : job.updated ? tr("ZyperOS is updated. No files were copied.") : job.installed ? tr("ZyperOS is installed. No files were copied.") : tr("Nothing was written."))
				: trSaid(f.message) || tr("Something went wrong.");
			// (after an install or an update that ended before its files: chainEnd)
			say.what = !f.cancelled && !sent && !mig && (job.updated || job.installed)
				? (job.updated ? tr("ZyperOS is updated. No files were copied.") : tr("ZyperOS is installed. No files were copied."))
				: (failLine ? tr("{failLine} A game cut short leaves nothing behind.", { failLine: failLine.trim() }) : tr("{failLine}A game cut short leaves nothing behind.", { failLine: failLine.trim() }));
			// what was selected, kept for the folders' next read (applyScan): the
			// games now on the card come back deselected, the rest as they were
			const gs = state.games;
			if (gs.scan) gs.keepOn = new Map(gs.scan.games.map((x) => [x.path, gs.on.has(x.id)]));
			gs.scan = null;
		}
		// The downloads it took are on the card now
		if (f.ok) for (const k of state.games.art.sent || []) state.games.art.dl.delete(k);
		state.games.art.sent = [];
		// The games copied: marked "just added" on Card, for this card
		if (sent && sent.copied && job.card) {
			const bad = new Set((failed || []).map((x) => Array.isArray(x) ? x[0] : x));
			state.games.just = new Set((job.games || []).filter((x) => !bad.has(x.name)).map((x) => x.tag + "\n" + x.name));
			state.games.justCard = job.card.id;
			state.games.justFirst = new Map();
		}
		state.finishedOk = !!f.ok;
		state.finishedWrote = !!job.wrote;
		state.job = null;
		// Every game on the card (sent, or there already): nothing left to resume
		if (f.ok && !failed.length) sessionMark(false);
		present(f, job, sent, mig, say);
		return;
	}
	if (f.ok) {
		say.title = job.action === "drive" ? tr("ZyperOS is ready to update") : job.action === "fresh" ? tr("ZyperOS Installed") : tr("ZyperOS is updated");
		if (job.action === "drive") say.notes.push(tr("The games, music and saves are kept."));
		if (job.action === "fresh" && job.later) say.notes.push(tr("After the first start, insert the card here again and choose Add or manage games."));
		if (job.board) say.notes.push((PANELS[job.device] ? tr("If the screen stays black or white, pick another panel and install again.") : tr("If the screen stays black, pick another board and install again.")));
	} else if (f.cancelled && onlyCopies) {
		say.title = tr("Stopped");
		say.head = copiedLine;
		say.what = tr("The system on the card is unchanged.");
	} else if (f.cancelled && !job.wrote) {
		say.title = tr("Stopped");
		say.head = tr("Nothing was written");
		say.what = tr("The card is unchanged.");
	} else if (f.cancelled) {
		say.title = tr("Stopped partway");
		say.head = job.action === "fresh" ? tr("The card has no system on it now") : tr("The card will not start until the update is finished");
		say.what = job.action === "fresh" ? tr("Go back and install again to finish.")
			: tr("Go back and update again. The games, music and saves are still there.");
	} else {
		say.title = tr("That did not work");
		say.head = trSaid(f.message) || tr("Something went wrong.");
		say.what = job.action === "drive" ? tr("Nothing of the update is left on the card.")
			: job.wrote ? tr("Nothing on the card is to be trusted now. Install again.")
			: onlyCopies ? tr("{copiedLine} The system on the card is unchanged.", { copiedLine })
				: tr("Nothing was written to the card.");
	}
	state.finishedOk = !!f.ok;
	state.finishedWrote = !!job.wrote;
	state.job = null;
	present(f, job, null, null, say);
}

// The page a job ends on, put up: Done and Back go where endBack says
function present(f, job, sent, mig, say) {
	const loud = musicFinale(!!f.ok, true), e = { ...endOf(say, f, job, sent, mig), loud, keep: say.keep, sent, job, scan: say.scan };
	// (its games there with no covers yet: the next copy to this card brings them)
	const bare = e.sent && e.sent.bare || [], last = state.games.lastPicks || [], found = e.scan || state.games.scan;
	if (e.sent && e.job && e.job.card) state.games.bare = bare.length && found ? { card: e.job.card.id, all: bare.map((i) => last[i]).filter(Boolean).map((p) => ({ path: found.games[p.id].path, pick: p })) } : null;
	state.end = e;
	// (its fixes were this copy's: the next one's Review starts with none)
	window.__mkFixRes = [];
	show("finished");
	zEnd.present(e);
	// (how full the card is now: the last look at it was before the copy)
	refresh();
	// its list on Add Files is read again too, and its videos looked at
	state.games.cardAsk++;
	state.soundFix = null;
	// (Settings, Notifications)
	if (f.ok && prefs.notify === "on") invoke("notify_done", { title: sent ? tr("Copying is complete") : tr("Installing is complete"), body: say.title || tr("The SD card is ready.") });
}

$("cancel").addEventListener("click", () => {
	$("cancel").disabled = true;
	// Between ZyperOS and its files (chainGames) no job runs: stopped here
	if (state.chain && (!state.install || state.install.over)) {
		chainEnd({ ok: false, cancelled: true, message: "" });
		return;
	}
	$("phase").textContent = tr("Stopping");
	invoke("cancel");
});
// The finished page's Eject: the only eject there is, when the player says. One that could not be says why
async function endEject() {
	const e = state.finishedEject;
	e.busy = true;
	e.error = "";
	try {
		await invoke("eject_card", { card: e.id });
		e.done = true;
	} catch (err) {
		e.error = sentence(String(err));
		logPage("the card was not ejected: " + err);
	}
	e.busy = false;
}

// Its other buttons: the games not copied again, Manage SD Card, or the review. `leave` takes the page away, then goes there
function endGo(kind, leave) {
	const e = state.end, s = e.sent || {}, g = state.games;
	if (kind === "failed") return leave(endBack);
	// (the card as it is now: a New Install gave it a new name, and it is only added to from here, never erased again)
	const same = () => {
		againCard(e.job.card.id);
		onlyAdd();
		state.eraseFor = null;
		state.deviceOk = state.device;
		if (e.job.installed && window.zMigAdd) window.zMigAdd();
		g.scan = e.scan || g.scan;
	};
	if (kind === "full") return leave(() => {
		same();
		show("main");
		window.zMakeRoom((s.cardFull || []).length);
		if (migrationSend()) go("imp-sum"); else { g.view = "add"; go("games"); }
		// (what is on the card now, and what is left to copy: read again, what was selected kept)
		if (g.paths.length) scanGames();
		refresh();
	});
	const at = kind === "again" ? s.failedAt : kind === "rest" ? s.left : s.cardRemoved, picks = at.map((i) => g.lastPicks[i]);
	leave(() => {
		same();
		// (each by its file: read again, a folder changed meanwhile numbers its games anew)
		g.rest = { card: e.job.card.id, picks, paths: picks.map((p) => ((g.scan || { games: [] }).games[p.id] || {}).path) };
		const f = flow(selected());
		state.step = ["imp-review", "review", "summary"].find((x) => f.includes(x)) || "review";
		show("main");
		state.goOn = state.step;
		render();
	});
}
// The rest of a copy, from its finished page: it starts by itself. The files are looked through again first, since the
// card has changed, and it starts once that is done; leaving Review meanwhile leaves it to its button
const renderGo = render;
render = (...a) => {
	const r = renderGo(...a), c = selected();
	if (!state.goOn) return r;
	if (state.screen !== "main" || state.step !== state.goOn) state.goOn = null;
	else if (c && !state.opening && !blocker(c)) { state.goOn = null; queueMicrotask(() => begin()); }
	return r;
};

// The card a job was for, chosen again from its finished page: as it is known there (left), or as it is now
function againCard(id) {
	if (state.cardId !== id) holdCard(state.cards.find((c) => c.id === id) || { id });
}

// Add More Files: Add Files again, for the card just done
function endMore() {
	const e = state.end;
	if (window.zMigOff) window.zMigOff();
	state.deviceOk = state.device;
	againCard(e.job.card.id);
	onlyAdd();
	state.eraseFor = null;
	state.games.rest = null;
	state.reached = FLOW.indexOf("games");
	state.step = "games";
	show("main");
	render();
	go("games");
	refresh();
}

// Done: the next card, for the same handheld. Back (a stop, a problem): the
// review again, every choice as it was
let endBack = endReview;
function endReview() {
	state.games.rest = null;
	state.deviceOk = state.device;
	if (state.finishedOk) {
		state.cardId = null;
		state.stockOk = null;
		refreshAction(null);
		state.step = "card";
		state.reached = FLOW.indexOf("card");
	} else if (state.finishedOsOn) {
		// A New Install stopped once ZyperOS was on the card: on to Add games
		// for it, what was selected kept, never the erase again
		state.eraseFor = null;
		toGames();
		const g = state.games;
		if (g.paths.length && !g.scan && !g.scanning) scanGames();
		return;
	} else if (state.finishedWrote && state.action !== "games") {
		// (a write of ZyperOS had begun: the card is no longer the one it was, so it is chosen again)
		state.cardId = null;
		state.stockOk = null;
		state.step = "card";
		state.reached = FLOW.indexOf("card");
		state.prefetchFor = null;
	} else {
		state.step = "review";
		// (a blank card is chosen again: nothing tells it from another, and the readers were not looked at meanwhile)
		if (!state.cardKey) state.cardLeft = true;
		// The look was let go once games went on the card (finish): read
		// the folders again, for what is on the card now
		const g = state.games;
		if (applies("games") && g.paths.length && !g.scan && !g.scanning) scanGames();
		// ZyperOS's download, given back by the write that stopped: asked for
		// again (ready at once), or New Install's button waits on it forever
		state.prefetchFor = null;
	}
	state.eraseFor = null;
	show("main");
	render();
	refresh();
}

// ---- an image or a PICO-8 zip dropped on the window ----------------------

const isZip = (path) => /\.zip$/i.test(path || "");

function dropEvents(handler) {
	const wv = TAURI && TAURI.webview && TAURI.webview.getCurrentWebview && TAURI.webview.getCurrentWebview();
	if (wv && wv.onDragDropEvent) return wv.onDragDropEvent((e) => handler(e.payload));
	// Plain browser: nothing to drop paths from
}
dropEvents((p) => {
	if (state.screen !== "main" || state.opening) return;
	const games = state.step === "games";
	if (p.type === "enter" && p.paths && p.paths.length)
		$("drop-what").textContent = games ? tr("Drop to add them")
			: isZip(p.paths[0]) ? tr("Drop your PICO-8 zip to use it") : tr("Drop the card image to use it");
	if (p.type === "enter" || p.type === "over") $("drop").hidden = false;
	else $("drop").hidden = true;
	if (p.type !== "drop" || !p.paths || !p.paths.length) return;
	// On the Games step, anything dropped is where games are
	if (games) return addGamePaths(p.paths);
	// A .zip is the player's PICO-8; an .img or .img.xz the card image
	if (isZip(p.paths[0])) usePico8(p.paths[0]);
	else useImage(invoke("check_image", { path: p.paths[0] }), p.paths[0]);
});

// ---- the installer's own update ------------------------------------------
//
// One look on open (installer_update). Nothing shows while it runs, when this
// is the newest installer, or when GitHub can't be asked: a notice, never in
// the way. A newer one is a chip in the header:
// - "Update to 1.0.7" where the installer can replace itself (macOS, Windows):
//   it downloads the new one and checks its signature ("Downloading 1.0.7 ·
//   42%", a line under the words), then waits for "Restart to update", so it
//   never restarts under the hand. That click puts the new one in place and
//   opens it.
// - "Installer 1.0.7 is out" where it can't (Linux's packages; a Mac app
//   macOS runs from a read-only copy, when the original can't be found): the
//   releases page, as before.
// - An update that didn't work says so, and its click is the releases page
//   too.
// Never during a write: the chip is hidden on the working screen, and the app
// refuses to restart while a card is being written.

const update = { state: null, version: null, part: null, error: null, why: null };

function renderUpdate() {
	const chip = $("newer");
	const u = update;
	chip.hidden = !u.state || state.screen === "working";
	if (!u.state) return;
	const v = u.version;
	chip.classList.toggle("ready", u.state === "ready");
	chip.classList.toggle("failed", u.state === "failed");
	chip.classList.toggle("loading", u.state === "downloading");
	chip.disabled = u.state === "downloading" || u.state === "installing";
	chip.style.setProperty("--part", (u.part || 0) * 100 + "%");
	chip.textContent = {
		available: tr("Update to {v}", { v }),
		downloading: tr("Downloading {v}", { v }) + (u.part != null ? " · " + Math.floor(u.part * 100) + "%" : ""),
		ready: tr("Restart to update"),
		installing: tr("Installing {v}", { v }),
		failed: tr("Could not update") + " · " + tr("Get {v} on GitHub", { v }),
		page: tr("Installer {v} is out", { v }),
	}[u.state];
	chip.title = {
		available: tr("Downloads ZyperOS Installer {v}, checks its signature, then asks to restart into it.", { v }),
		downloading: tr("The card choices still work meanwhile."),
		ready: tr("ZyperOS Installer {v} is downloaded and its signature checked. Restart to use it.", { v }),
		installing: "",
		failed: u.error || "",
		page: u.why || tr("Opens the releases page, to download it."),
	}[u.state];
}

async function downloadUpdate() {
	update.state = "downloading";
	update.part = null;
	renderUpdate();
	try {
		await invoke("download_update");
		update.state = "ready";
	} catch (e) {
		update.state = "failed";
		update.error = String(e);
	}
	renderUpdate();
}

async function restartToUpdate() {
	update.state = "installing";
	renderUpdate();
	render();
	try {
		// Ends this window when it works
		await invoke("restart_to_update");
	} catch (e) {
		// A card being written: the restart waits for it, still offered
		if (/being written/.test(String(e))) update.state = "ready";
		else { update.state = "failed"; update.error = String(e); }
	}
	renderUpdate();
	render();
}

$("newer").addEventListener("click", () => {
	switch (update.state) {
	case "available": return downloadUpdate();
	case "ready": return restartToUpdate();
	case "failed": case "page": return invoke("open_installer_releases");
	}
});
listen("update-progress", (e) => {
	if (update.state !== "downloading") return;
	update.part = e.payload.total ? Math.min(1, e.payload.done / e.payload.total) : null;
	renderUpdate();
});

async function findUpdate() {
	let offer = null;
	try { offer = await invoke("installer_update"); } catch (_) { return "error"; }
	if (!offer) return;
	update.version = offer.version;
	update.why = offer.why || null;
	update.state = offer.in_place ? "available" : "page";
	renderUpdate();
}

// ---- the handheld's model ------------------------------------------------
//
// The handheld the card is for, as zyperos.com shows it, from the site's own
// files: its renderer (3d/pixel2.js), each handheld's model and poster, the
// ZyperOS screen the site puts on it, and the list that frames and lights
// each one (3d/devices.json), all copied in by tools/design-files.py. On
// the Handheld step each card has its poster, all to scale, and the chosen
// card's picture is its model; no other step has one. In its card it turns
// slowly, as on the site: a drag turns it,
// a hover pauses it, and reduced motion, a hidden window or a model out of
// sight stop it. One canvas and one WebGL context, moved to where the model
// is: three.js and each model are loaded the first time they are needed,
// then kept (pixel2.js's show()). The poster shows until the model draws,
// and stays when the web view has no WebGL or a model can't load: the window
// never waits for it.

const site = {
	// The site's list by id, once it is read; null until then, and when it
	// can't be: the cards have only their names then
	info: null,
	// The view (pixel2.js's mount()) once it is up, and its promise meanwhile
	view: null,
	mounting: null,
	// Handhelds whose model can't be drawn here: their poster stays
	broken: new Set(),
	// The handheld asked for, and the one the view shows
	shown: null,
	drawn: null,
};

// A handheld's poster frame and the body in it, in millimetres, as
// mk/site_devices.py's frame() has them, for the pictures to scale
function frameOf(d) {
	const [pw, ph] = d.model.poster_px;
	const fh = d.model.frame_mm;
	return { fw: fh * pw / ph, fh, bw: d.size_mm[0], bh: d.size_mm[1], ratio: pw / ph };
}
// The screen the site's model shows first (site/landing.js, shot()): the
// handheld's own home capture, or the page's own. From pixel2.js's folder
function homeShot(d) {
	const name = (d.swap && d.swap.systems) || "systems";
	return "img/" + (d.captures ? d.captures + "/" : "") + name + ".png";
}

// The site's list: each card's poster
async function readSite() {
	try {
		const r = await fetch("3d/devices.json");
		if (!r.ok) return;
		site.info = Object.fromEntries((await r.json()).devices.map((d) => [d.id, d]));
		state.siteTests = Object.values(site.info).filter((d) => d.test).map((d) => d.id);
	} catch (_) { return; }
	for (const b of document.querySelectorAll("[data-group=device] [data-value]")) {
		const d = site.info[b.dataset.value];
		if (!d) continue;
		const shot = b.querySelector(".shot");
		const img = document.createElement("img");
		img.className = "pick-poster";
		img.src = "3d/" + d.model.poster;
		img.alt = "";
		img.draggable = false;
		shot.replaceChildren(img);
		b.classList.add("pictured");
	}
	render();
}

// The model is in the hero's picture on the Handheld step; nowhere else. It
// shows once that handheld's model has drawn, over its poster
let modelCanvas = newModelCanvas();
function newModelCanvas() {
	const c = document.createElement("canvas");
	c.id = "model-canvas";
	c.setAttribute("role", "img");
	// The system can take a page's graphics away at any time (its graphics
	// process restarted, the computer switched graphics cards or slept), and
	// a canvas that lost them stays blank. The poster shows at once, and when
	// the browser says the graphics are back the model is made again on a
	// canvas of its own: its reflections were drawn on the old graphics, and
	// three.js does not draw those again
	c.addEventListener("webglcontextlost", () => {
		if (c !== modelCanvas) return;
		site.drawn = null;
		$("hero").classList.remove("ready");
		if (site.view) site.view.setTurntable(false);
	});
	c.addEventListener("webglcontextrestored", () => {
		if (c !== modelCanvas) return;
		modelCanvas = newModelCanvas();
		c.remove();
		c.getContext("webgl2")?.getExtension("WEBGL_lose_context")?.loseContext();
		site.view = site.mounting = site.shown = site.drawn = null;
		renderModel();
	});
	return c;
}
function renderModel() {
	const id = state.device;
	const d = id && site.info ? site.info[id] || null : null;
	if (!d) {
		$("hero").classList.remove("ready");
		return;
	}
	if (state.screen !== "main" || state.step !== "device") return;
	if (site.shown !== id) {
		site.shown = id;
		modelCanvas.setAttribute("aria-label", tr("{label} running ZyperOS. Drag it to turn it.", { label: d.model.label }));
		drawModel(id, d);
	}
	const host = $("hero-shot");
	if (modelCanvas.parentNode !== host) host.append(modelCanvas);
	$("hero").classList.toggle("ready", site.drawn === id);
	// The card's name says it all
	modelCanvas.setAttribute("aria-hidden", "true");
	if (site.view) site.view.setFrameRate(0);
}

async function drawModel(id, d) {
	if (site.broken.has(id)) return;
	const options = { glb: d.model.glb, frameMm: d.model.frame_mm, studio: d.model.studio, shots: [homeShot(d)] };
	try {
		if (!site.view) {
			site.mounting = site.mounting || import("./3d/pixel2.js")
				.then((m) => m.mount(modelCanvas, options));
			site.view = await site.mounting;
		}
		if (!(await site.view.show(options))) return;
	} catch (_) {
		// No WebGL, no import maps, or a model that can't load: its poster
		site.mounting = null;
		site.broken.add(id);
		return;
	}
	if (site.shown !== id) return;
	site.drawn = id;
	renderModel();
}

// Arrow keys go from card to card; Enter or Space chooses the one in focus
document.querySelector("[data-group=device]").addEventListener("keydown", (e) => {
	const step = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[e.key];
	if (!step) return;
	const picks = [...document.querySelectorAll("[data-group=device] [data-value]")].filter((b) => !b.hidden);
	const i = picks.indexOf(document.activeElement);
	if (i < 0) return;
	e.preventDefault();
	picks[(i + step + picks.length) % picks.length].focus();
});


// ---- Zyper -----------------------------------------------------------------

// His scenes on the choice tiles (tools/installer-zyper-scenes.py, into
// zyper/scenes.json): each frame a stack of layers, [picture, x, y, w, h,
// flipped, opacity], in his cells; played at 2 px a cell, always, from the
// first frame each time the tile shows. With less motion asked for, the
// last frame stays (where each scene ends: the card fixed, the castle
// built, the rosette won)
// What's on screen, told by the browser as it lays the page out anyway:
// asking an element (offsetParent, its box) on every frame made the page
// work out all its styles and layout again each time, which made the
// whole window choppy, worst while a copy redraws the progress
const shown = new Set();
const seenWatch = new IntersectionObserver((list) => {
	for (const e of list) if (e.isIntersecting) shown.add(e.target); else shown.delete(e.target);
});
const watched = new WeakSet();
function watch(el) {
	if (watched.has(el)) return;
	watched.add(el);
	seenWatch.observe(el);
}
const SCENE_SCALE = 2;
let SCENES = null, sceneArt = null;
const scenePlayers = new Map();
fetch("zyper/scenes.json").then((r) => r.json()).then(async (s) => {
	sceneArt = await sceneSheet([...new Set(Object.values(s).flatMap((sc) => sc.frames.flat().map((l) => l[0])))]);
	SCENES = s;
	renderScenes();
}).catch((e) => console.error("The tiles' scenes: " + e)); // (the tiles keep their space, empty)
// Every picture the scenes show, drawn once, a pixel for a pixel, on one sheet: they are pixel drawings, of filled paths
// alone (tools/installer-zyper.py). Each as an <img> was a document of its own to the browser, some 300 of them, 40 MB
async function sceneSheet(srcs) {
	const texts = await Promise.all(srcs.map((src) => fetch(src).then((r) => r.text())));
	const W = 1024, at = new Map();
	let x = 0, y = 0, tall = 0;
	const list = texts.map((t, i) => {
		const svg = new DOMParser().parseFromString(t, "image/svg+xml").documentElement, { width: w, height: h } = svg.viewBox.baseVal;
		if (x + w > W) { x = 0; y += tall; tall = 0; }
		const p = { svg, x, y, w, h };
		at.set(srcs[i], p);
		x += w;
		tall = Math.max(tall, h);
		return p;
	});
	const sheet = document.createElement("canvas"), g = sheet.getContext("2d");
	sheet.width = W;
	sheet.height = y + tall;
	for (const p of list) {
		g.setTransform(1, 0, 0, 1, p.x, p.y);
		for (const e of p.svg.querySelectorAll("path")) { g.fillStyle = e.getAttribute("fill"); g.fill(new Path2D(e.getAttribute("d"))); }
		delete p.svg;
	}
	return { px: new Uint32Array(g.getImageData(0, 0, W, sheet.height).data.buffer), W, at };
}
// A frame put together in memory and handed over as one picture: many small ones drawn on the canvas took 20 times as long
function drawScene(p) {
	const { px, W, at } = sceneArt, { w: SW, h: SH } = p.sc, out = p.px;
	out.fill(0);
	for (const [src, x, y, w, h, flip, alpha] of p.sc.frames[p.i % p.sc.frames.length]) {
		const a = at.get(src), clear = alpha == null ? 1 : alpha;
		for (let r = Math.max(0, -y); r < h && y + r < SH; r++) for (let c = Math.max(0, -x); c < w && x + c < SW; c++) {
			const v = px[(a.y + r) * W + a.x + (flip ? w - 1 - c : c)], to = (y + r) * SW + x + c;
			if (!(v >>> 24)) continue;
			out[to] = clear === 1 ? v : seeThrough(v, out[to], clear);
		}
	}
	// each pixel a square of four: the page shows it at sizes that are not whole pixels, and smooths its edges
	const { big } = p, row = SW * 2;
	for (let y = 0, from = 0; y < SH; y++) {
		const to = y * row * 2;
		for (let x = to; x < to + row; x += 2) big[x] = big[x + 1] = out[from++];
		big.copyWithin(to + row, to, to + row);
	}
	p.g.putImageData(p.im, 0, 0);
}
// one color over another, or over none
function seeThrough(v, under, a) {
	const b = (under >>> 24) / 255, all = a + b * (1 - a);
	let to = Math.round(all * 255) << 24;
	for (const k of [0, 8, 16]) to |= Math.round(((v >> k & 255) * a + (under >> k & 255) * b * (1 - a)) / all) << k;
	return to >>> 0;
}
let sceneTick = 0;
function sceneFrame(now) {
	sceneTick = 0;
	const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
	for (const [el, p] of scenePlayers) {
		if (!el.isConnected) { scenePlayers.delete(el); seenWatch.unobserve(el); shown.delete(el); continue; }
		// off screen (its step hidden): starts again from the top when shown
		if (!shown.has(el)) { p.i = -1; continue; }
		if (p.i < 0) { p.i = still ? p.sc.frames.length - 1 : 0; p.last = now; drawScene(p); continue; }
		if (!still && now - p.last >= p.sc.ms) { p.last = now; p.i++; drawScene(p); }
	}
	if (scenePlayers.size) sceneTick = requestAnimationFrame(sceneFrame);
}
function renderScenes() {
	if (!SCENES) return;
	for (const el of document.querySelectorAll(".tile-scene[data-scene]")) {
		if (scenePlayers.has(el)) continue;
		const sc = SCENES[el.dataset.scene];
		if (!sc) continue;
		const box = document.createElement("span"), pic = document.createElement("canvas");
		box.className = "scene";
		pic.width = sc.w * 2;
		pic.height = sc.h * 2;
		pic.style.width = sc.w * SCENE_SCALE + "px";
		pic.style.height = sc.h * SCENE_SCALE + "px";
		box.append(pic);
		el.replaceChildren(box);
		const g = pic.getContext("2d"), im = g.createImageData(pic.width, pic.height);
		scenePlayers.set(el, { g, im, big: new Uint32Array(im.data.buffer), px: new Uint32Array(sc.w * sc.h), sc, i: -1, last: 0 });
		watch(el);
	}
	if (scenePlayers.size && !sceneTick) sceneTick = requestAnimationFrame(sceneFrame);
}

// What keeps where things were on the page, to ease them from there when they
// change (addfiles.js): done in each frame while the page changes, moves or is
// scrolled, and in none while it stands still. pageKeep.n says whether it has
// changed since someone last looked
const pageKept = [];
let pageKeepTick = 0;
function pageKeep(f) { pageKept.push(f); pageChanged(); }
pageKeep.n = 0;
// What fills in the place it has, a bar or a ring, and what changes only how a thing is painted: a copy does both all the
// time, and neither moves anything
const FILLS = ".bar > *, .st-ring", PAINTED = /^(?:color|background-color|opacity|fill|stroke|stroke-dashoffset|box-shadow|text-shadow|filter|outline-color|border(?:-\w+)*-color)$/;
function pageChanged() { if (!pageKeepTick) pageKeepTick = requestAnimationFrame(pageKeepFrame); }
// (the footer's line, always walking, the pointer's arrow and the score move nothing else, nor does what never ends)
const pageMoves = () => document.getAnimations().some((a) => a.id !== "cue" && a.playState === "running" && !(a.transitionProperty && PAINTED.test(a.transitionProperty)) && !(a.effect && a.effect.target && a.effect.target.closest(FILLS)) && a.effect && a.effect.getComputedTiming().endTime !== Infinity && !(a.effect.target && a.effect.target.closest(".mq, .fun-score")));
function pageKeepFrame() {
	pageKeepTick = 0;
	pageKeep.n++;
	for (const f of pageKept) f();
	if (pageMoves()) pageChanged();
}
// Whether it changes a place on the page: not a picture's next frame, not what is drawn over the page, not a value
// written again as it was (the timers do, several times a second), and not a thing pushed about where it stands, which
// keeps its place, until it is let go
const PUSHED = /(?:^|;)\s*(?:transform|transform-origin|translate|rotate|scale|z-index|visibility|will-change)\s*:[^;]*/g;
function pageChange(m) {
	if (m.type !== "attributes") return true;
	const e = m.target, was = m.oldValue || "", now = e.getAttribute(m.attributeName) || "";
	if (m.oldValue === e.getAttribute(m.attributeName) || e.matches("img, canvas, .fin-zy, .fin-fx, .fun-bg, .fun-score, .fun-score *, .mq, .mq *")) return false;
	if (m.attributeName !== "style") return true;
	if (e.closest(FILLS)) return false;
	const bare = (v) => v.replace(PUSHED, "").replace(/[;\s]+/g, " ").trim();
	return bare(was) !== bare(now) || /transform|translate/.test(was) && !/transform|translate/.test(now);
}
new MutationObserver((all) => { if (!pageKeepTick && all.some(pageChange)) pageChanged(); })
	.observe(document.documentElement, { subtree: true, childList: true, characterData: true, attributes: true, attributeOldValue: true });
for (const ev of ["scroll", "input", "change", "click", "toggle", "load", "animationstart"]) document.addEventListener(ev, pageChanged, { capture: true, passive: true });
document.addEventListener("transitionrun", (e) => { if (!PAINTED.test(e.propertyName) && !e.target.closest(FILLS)) pageChanged(); }, { capture: true, passive: true });
addEventListener("resize", pageChanged);
document.fonts.addEventListener("loadingdone", pageChanged);

// His poses, as tools/installer-zyper.py draws them into zyper/: how many
// frames each has and how long a frame shows, ms. An <img data-zy="pose">
// on screen goes through them; with less motion asked for, its first stays
const ZYPER = {
	walk: [12, 75], "carry-card": [12, 75], "carry-game": [12, 75], run: [8, 70], wag: [6, 110],
	sleep: [6, 400], fly: [6, 90], jump: [8, 70], dig: [6, 90], tired: [6, 320],
};
const stillZyper = matchMedia("(prefers-reduced-motion: reduce)");
setInterval(() => {
	if (stillZyper.matches) return;
	const now = performance.now();
	// (the page's pictures, a list the page keeps, not a search of every element: 25 times a second, over thousands of rows)
	for (const img of document.images) {
		if (!img.dataset.zy) continue;
		watch(img);
		if (!shown.has(img)) continue;
		const [n, ms] = ZYPER[img.dataset.zy];
		// (crossing a lane: by the ground he covers)
		let s = null;
		if (img.parentElement.classList.contains("pace") && !img.parentElement.classList.contains("still") && img.naturalWidth && img.clientWidth) {
			const x = img.offsetLeft; if (img._x !== undefined) img._d = (img._d || 0) + Math.abs(x - img._x) * img.naturalWidth / img.clientWidth;
			img._x = x; s = zyStep(img.dataset.zy, img._d || 0);
		}
		const src = "zyper/" + img.dataset.zy + "-" + (s === null ? Math.floor(now / ms) % n : s) + ".svg";
		if (img.getAttribute("src") !== src) img.setAttribute("src", src);
	}
}, 40);


// ---- hover boxes -----------------------------------------------------------

// What each control does, where its own code gives it no hover text
const TIPS = [
	["#src-files", tr("Add the folders or files your games are in, see them, or remove one.")],
	["#src-bios", tr("BIOS files: needed, on the card and optional")],
	["#src-media", tr("Box art, videos and game details")],
	["[data-addmenu]", tr("Add game folders (every game inside them) or single game files.")],
	["#games-folders", tr("Choose folders: every game inside them is listed.")],
	["#games-files", tr("Choose single game files.")],
	["#game-sources [data-path]", tr("Remove from the list. Nothing is deleted.")],
	['[data-media="details"]', tr("Copy game names, descriptions and other details from gamelist.xml files in the added game folders to the card.")],
	['[data-media="covers"]', tr("Copy box art images found in the added game folders to the card.")],
	['[data-media="videos"]', tr("Copy video previews found in the added game folders to the card.")],
	['[data-view="add"]', tr("Games in the added folders and files, to copy to the card.")],
	['[data-view="card"]', tr("Games already on the card.")],
	["#gt-search", tr("Filter by name")],
	["#gt-hide-there", tr("Hide games that are already on the card.")],
	["#bios-all", tr("BIOS files no selected game needs. Some games use them when present.")],
];
// Given to `root` and what is inside it, only: the selectors still match by
// where it is in the page
function applyTips(root) {
	for (const [q, t] of TIPS) {
		for (const el of [root, ...root.querySelectorAll(q)]) if (el.matches(q) && !el.title && !el.dataset.tip) el.title = t;
	}
	// A media row's name says what its switch does
	for (const row of [root.closest(".media-row"), ...root.querySelectorAll(".media-row")].filter(Boolean)) {
		const sw = row.querySelector(".sw"), nm = row.querySelector(".media-name");
		if (sw && nm) nm.dataset.tip = sw.title || sw.dataset.tip || "";
	}
}
// The browser's own hover box never shows: every title, set at load, by a
// redraw or on a new row, becomes this box's text at once, shown after a
// second, one at a time
const untitle = (n) => {
	if (n.nodeType !== 1) return;
	for (const el of [n, ...n.querySelectorAll("[title]")]) {
		if (!el.hasAttribute("title")) continue;
		const t = el.getAttribute("title");
		if (t) {
			el.dataset.tip = t;
			// (still named for a screen reader where it had no other name)
			if (!el.hasAttribute("aria-label") && !el.textContent.trim()) el.setAttribute("aria-label", t);
		} else delete el.dataset.tip;
		el.removeAttribute("title");
	}
};
const tip = document.createElement("div");
tip.className = "tip";
tip.setAttribute("role", "tooltip");
tip.hidden = true;
document.body.append(tip);
let tipT = 0, tipEl = null;
function tipHide() { clearTimeout(tipT); tip.hidden = true; tipEl = null; }
// Whether a tooltip only repeats what is on the page: every word of it in the control's own words, or in those of the row
// it is in, with nothing cut short. Such a one never opens; a button with no words, a name cut off and anything more does
const tipWords = (t) => t.toLowerCase().replace(/[^\p{L}\p{N}]+/gu, " ").trim();
const tipCut = (el) => [el, ...el.querySelectorAll("*")].some((e) => e.scrollWidth > e.clientWidth + 1 && e.clientWidth && getComputedStyle(e).textOverflow === "ellipsis");
function tipSaid(el) {
	const row = el.closest(".tile, .card-row, .sum-row, .gt-game, .gt-group, .media-row, .mk-bt-row, .st-row, label") || el;
	const t = tipWords(el.dataset.tip);
	return !t || (tipWords(el.innerText).includes(t) || row !== el && tipWords(row.innerText).includes(t)) && !tipCut(el);
}
function tipArm(el) {
	if (el === tipEl) return;
	tipHide();
	if (!el || !el.dataset.tip) return;
	tipEl = el;
	tipT = setTimeout(() => {
		if (!el.isConnected || !el.dataset.tip || tipSaid(el)) return;
		sayText(tip, el.dataset.tip);
		tip.hidden = false;
		const r = el.getBoundingClientRect(), t = tip.getBoundingClientRect();
		const below = r.bottom + 6 + t.height < innerHeight;
		tip.style.left = Math.max(6, Math.min(innerWidth - t.width - 6, r.left + r.width / 2 - t.width / 2)) + "px";
		tip.style.top = (below ? r.bottom + 6 : r.top - 6 - t.height) + "px";
	}, 1000);
}
function tipsStart() {
	applyTips(document.body);
	untitle(document.body);
	new MutationObserver((ms) => {
		for (const m of ms) {
			if (m.type === "attributes") {
				untitle(m.target);
				// (a media switch's new words, its row's name's too)
				const row = m.target.closest(".media-row");
				if (row) applyTips(row);
			}
			// (each new element and what is in it, not all of its parent again:
			// a scene adding hundreds of pixels was hundreds of searches of
			// its lane, which kept the page from drawing)
			else m.addedNodes.forEach((n) => { if (n.nodeType === 1 && n.isConnected) { applyTips(n); untitle(n); } });
		}
	}).observe(document.body, { subtree: true, childList: true, attributes: true, attributeFilter: ["title"] });
	document.addEventListener("mouseover", (e) => tipArm(e.target.closest("[data-tip]")));
	document.addEventListener("focusin", (e) => { if (e.target.matches(":focus-visible")) tipArm(e.target.closest("[data-tip]")); });
	for (const ev of ["mousedown", "keydown", "scroll", "focusout"]) document.addEventListener(ev, (e) => { if (ev !== "keydown" || e.key !== "Shift") tipHide(); }, true);
}
tipsStart();

// ---- start ---------------------------------------------------------------

// Which ZyperOS the release row installs, and for which devices, asked once;
// again every half minute while GitHub can't be reached. No release at all:
// the image file is the way, and is chosen.
async function findRelease() {
	try {
		const latest = await invoke("latest_zyperos");
		state.release = latest.version;
		state.devices = latest.devices;
		state.releaseError = null;
	} catch (e) {
		state.releaseError = String(e);
		if (state.source === "release") state.source = "file";
		if (!/available on GitHub/.test(state.releaseError)) setTimeout(findRelease, 30000);
	}
	if (state.screen === "main") render();
}

// PortMaster's latest release, for its row: asked once, and again when the
// row is turned on while GitHub hasn't answered
let pmAsked = 0;
async function findPortMaster() {
	const ask = ++pmAsked;
	state.pmError = null;
	try {
		const r = await invoke("portmaster_latest");
		if (ask !== pmAsked) return;
		state.pmRelease = r;
	} catch (e) {
		if (ask !== pmAsked) return;
		state.pmError = String(e);
	}
	if (state.screen === "main") render();
}

// What a look through the folders is doing now, a count that moves at
// every stage (games.rs's ScanProgress): finding files, reading each game
// found, then sorting them and looking at the card
// The folders still to look through, as main.rs counts them down: said
// where there was more than one
function foldersText() {
	const g = state.games;
	if (!(g.foldersAll > 1) || g.foldersLeft == null) return "";
	return g.foldersLeft > 1 ? " · " + tr("{foldersLeft} folders left", { foldersLeft: g.foldersLeft }) : " · last folder";
}

// How long the rest of the look's stage takes, by its pace over the last 15
// seconds (stages with a count of a total only): the games read before go by
// at once, so its pace from the start would say too little
function scanPace(p) {
	const g = state.games, now = Date.now();
	if (!g.pace || g.pace.stage !== p.stage || p.done < g.pace.was[g.pace.was.length - 1][1]) g.pace = { stage: p.stage, was: [[now, p.done || 0]] };
	const was = g.pace.was;
	if (was[was.length - 1][1] !== p.done) was.push([now, p.done]);
	while (was.length > 2 && now - was[1][0] > 15000) was.shift();
	const went = p.done - was[0][1], took = (now - was[0][0]) / 1000;
	return p.total && went >= 3 && took >= 1.5 ? ((p.total - p.done) * took) / went : 0;
}

// How far the whole look is, for its ring: { known: whether its games are counted yet, frac, count, left (seconds),
// long: a first look that takes minutes }. Each stage's part of it is about its share of the time (a backup's 15,341
// games: 61 of 67 s reading them, the rest its card and media); the media looked for alone is a look of its own
const INDEX_PARTS = { reading: [0, .9], sorting: [.9, .9], checking: [.9, .93], media: [.93, 1] };
const INDEX_LONG = tr("Indexing a large backup takes several minutes the first time. It's saved for next time.");
function indexAt() {
	const g = state.games, p = g.progress, part = p && INDEX_PARTS[p.stage];
	if (!part) return g.scanning ? { known: false } : { known: true, frac: g.indexFrac || 0, count: "", left: 0, long: !!g.indexLong };
	const done = p.total ? Math.min(1, p.done / p.total) : 0;
	let frac = g.mediaAlone ? done : part[0] + (part[1] - part[0]) * done;
	// (several folders, each looked through in turn)
	if (g.foldersAll > 1 && g.foldersLeft != null) frac = (g.foldersAll - g.foldersLeft + frac) / g.foldersAll;
	// (never back: a playlist's discs come off the count once it's read)
	g.indexFrac = Math.max(g.indexFrac || 0, frac);
	const left = scanPace(p);
	if (p.stage === "reading" && left >= 120) g.indexLong = true;
	const all = p.total || p.games || 0;
	return { known: true, frac: g.indexFrac, count: tr("{min} of {all}", { min: Math.min(p.total ? p.done + 1 : all, all).toLocaleString(), all: all.toLocaleString() }), left, long: !!g.indexLong };
}

// The footer's message while a large backup is looked through for the first time (marquee.js), on every page
function renderIndexNote() {
	const g = state.games, say = (g.scanning || g.mediaLooking) && g.indexLong ? INDEX_LONG : "";
	if ($("note-index").textContent !== say) $("note-index").textContent = say;
}

// The covers and videos look, in their pane, while the table is up: how far
// it has got, and about how long is left
function renderMediaLooking() {
	const g = state.games, p = g.progress;
	const box = $("media-looking");
	waitShow(box, !!g.mediaLooking);
	if (!g.mediaLooking) return;
	const counted = !!(p && p.stage === "media" && p.total);
	$("media-looking-what").textContent = counted
		? tr("Searching for media") + " · " + trn(p.total, "{done} of {total} game{foldersText}{eta}", "{done} of {total} games{foldersText}{eta}", { done: (p.done + 1).toLocaleString(), total: p.total.toLocaleString(), foldersText: foldersText(), eta: eta(scanPace(p)) })
		: tr("Searching for media{foldersText}", { foldersText: foldersText() });
	const bar = $("media-looking-bar");
	bar.parentElement.classList.toggle("unknown", !counted);
	bar.style.width = counted ? ((p.done + 1) / p.total * 100) + "%" : "";
}

// The wait box slides open and shut on the shared spring, so what's under it glides down and back, never jumps
function waitShow(box, on) {
	const shutting = box.dataset.shutting === "1";
	if (on ? !box.hidden && !shutting : box.hidden || shutting) return;
	const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
	for (const a of box.getAnimations()) if (a.id === "wait-fold") a.cancel();
	const shut = { height: "0px", paddingTop: "0px", paddingBottom: "0px", marginTop: "0px", marginBottom: "0px", borderTopWidth: "0px", borderBottomWidth: "0px", opacity: 0, overflow: "clip" };
	if (on) {
		delete box.dataset.shutting;
		box.hidden = false;
		if (still) return;
		const h = box.getBoundingClientRect().height;
		box.animate([shut, { height: h + "px", opacity: 1, overflow: "clip" }], { duration: 420, easing: REF_SPRING }).id = "wait-fold";
		return;
	}
	if (still) { box.hidden = true; return; }
	box.dataset.shutting = "1";
	const a = box.animate([{ height: box.getBoundingClientRect().height + "px", opacity: 1, overflow: "clip" }, shut], { duration: 420, easing: REF_SPRING, fill: "forwards" });
	a.id = "wait-fold";
	a.finished.then(() => { delete box.dataset.shutting; box.hidden = true; a.cancel(); }, () => {});
}

function waitLine(p, stage) {
	if (stage === "looking") return tr("{p} files found so far", { p: ((p && p.files) || 0).toLocaleString() });
	const of = p.total ? tr("{done} of {total}", { done: (p.done + 1).toLocaleString(), total: p.total.toLocaleString() }) : "", sys = p.system ? SHELF_NAME[p.system] || p.system : "";
	const parts = stage === "reading" ? [sys, of, p.name] : stage === "checking" ? [tr("Which games are on it already"), of] : stage === "media" ? [sys, of, tr("This can take a while")] : [(trn(p.games, "{games} game", "{games} games", { games: p.games.toLocaleString() }))];
	return parts.filter(Boolean).join(" · ");
}
// The wait, where the games will be: the look's stage, its bar, about how
// long is left, with Zyper digging
// Easy shows only its own box (#basic: style.css, .step.is-basic), so there the wait goes in it, above its list (the
// user, 2026-12-21: Easy had only the status line's ring, nothing that said files were being found), and is shown
// while BIOS files or audio and video are looked through too: those have their own lines in Advanced's lists
const waitHome = { parent: null, next: null };
function renderWait() {
	const g = state.games, p = g.progress;
	const box = $("games-wait");
	if (!waitHome.parent) { waitHome.parent = box.parentElement; waitHome.next = box.nextSibling; }
	const easy = state.basic;
	if (easy && box.parentElement !== $("basic")) $("basic").insertBefore(box, $("basic-tiles"));
	if (!easy && box.parentElement !== waitHome.parent) waitHome.parent.insertBefore(box, waitHome.next);
	const other = easy && !g.scanning && (g.biosLooking || avLooking());
	waitShow(box, g.scanning || other);
	if (other) {
		$("wait-title").textContent = tr("Finding your files");
		$("wait-what").textContent = g.biosLooking ? tr("Looking for BIOS files") : tr("Looking through your audio and video");
		$("wait-bar").parentElement.classList.add("unknown");
		$("wait-bar").style.width = "";
		return;
	}
	if (!g.scanning) return;
	const stage = (p && p.stage) || "looking";
	const counted = stage === "reading" || stage === "checking" || stage === "media";
	// (what's being done is the title; the line under it says how far, not the same again)
	$("wait-title").textContent = { looking: tr("Finding your games"), reading: tr("Reading your games"), checking: tr("Checking your card"), media: tr("Finding box art and videos") }[stage] || tr("Sorting your games");
	$("wait-what").textContent = waitLine(p, stage) + foldersText() + (counted ? eta(scanPace(p)) : "");
	const bar = $("wait-bar");
	bar.parentElement.classList.toggle("unknown", !counted);
	bar.style.width = counted ? ((p.done + 1) / p.total * 100) + "%" : "";
}

listen("progress", (e) => progress(e.payload));
// Add Files on a ZyperOS card: its videos' sound checked once (soundfix.rs), the card not written; those labeled
// wrong fixed at Save to Card, first of its changes (cardStageRun). Not in the undo history: found, not chosen
listen("sound-fix", (e) => { if (state.soundFix) { Object.assign(state.soundFix, e.payload); renderStatus(); } });
function soundFixFor(card) {
	// (what was found on a card macOS then blocks, or could not be: checked again once it can be read)
	if (card && card.blocked && state.soundFix && state.soundFix.card === card.id) state.soundFix = null;
	if (!TAURI || !card || !card.volume || card.locked || card.blocked || card.os !== "ZyperOS" || state.step !== "games") return;
	if (state.soundFix && state.soundFix.card === card.id) return;
	const sf = state.soundFix = { card: card.id, done: 0, all: 0, show: false };
	// (the ring shows once there's a video to check)
	invoke("card_sound_check", { cardRoot: card.volume }).then((r) => {
		Object.assign(sf, { over: true, needs: r.needs, root: card.volume, show: sf.show || r.needs.length > 0 });
		render();
		if (r.failed && r.failed.length) sf.error = r.failed.map(([p, err]) => p.split("/").pop() + ": " + err).join("; ");
		renderStatus();
	}, (err) => { sf.error = String(err); sf.show = true; renderStatus(); });
}
listen("sound-fix", (e) => { if (state.soundFix && e.payload.all) { state.soundFix.show = true; renderStatus(); } });
listen("scan-folders", (e) => {
	const g = state.games, [look, left] = e.payload;
	if (look !== scanGames.asked) return;
	g.foldersLeft = left;
	if (g.foldersAll == null) g.foldersAll = left;
	if (state.step === "games") renderWait();
});
// The card changed under the installer: the page asks to read it again
listen("card-changed", () => {
	state.games.cardChanged = true;
	render();
});
listen("pm-prefetch", (e) => {
	// (one stopped since says nothing)
	if (!state.pmFetchOn) return;
	state.pmFetch = e.payload;
	renderStatus();
});
listen("prefetch", (e) => {
	// one stopped since (another handheld picked) says nothing
	if (e.payload.image !== state.prefetchFor || state.prefetch === null && state.screen !== "main") return;
	const p = e.payload;
	if (!state.prefetch || !state.prefetch.at || p.done < state.prefetch.from) p.at = Date.now(), p.from = p.done;
	else p.at = state.prefetch.at, p.from = state.prefetch.from;
	state.prefetch = p;
	renderStatus();
	renderReviewDl();
	// (New Install's button fills with it)
	if (state.screen === "main" && state.step === "review") render();
});
listen("scanning", (e) => {
	// (a look stopped can still send its last after the next has begun: that one is not of this look)
	if (e.payload.look !== scanGames.asked) return;
	state.games.progress = e.payload;
	if (e.payload.stage === "looking") state.games.indexFiles = e.payload.files;
	renderStatus();
	if (state.step === "games") { renderWait(); renderMediaLooking(); }
});
listen("games-copied", (e) => { state.games.copied = e.payload; });
listen("migration-copied", (e) => { state.migrated = e.payload; });
listen("games-step", (e) => gamesStep(e.payload));
listen("ahead", (e) => { state.ahead = e.payload; renderStatus(); });
listen("ahead-av", (e) => { state.aheadAv = e.payload.total ? e.payload : null; renderStatus(); });
listen("finished", (e) => finish(e.payload));
// The version, and a test build's number (main.rs, test_build): "1.0.6 · test 2"
if (TAURI) Promise.all([TAURI.app.getVersion(), invoke("test_build").catch(() => null)])
	.then(([v, test]) => { $("ver").textContent = test ? v + " · test " + test : v; });
findUpdate();
findRelease();
findPortMaster();
readSite();
for (const d of DEVICES.filter((d) => d.boards)) {
	invoke("boards", { device: d.id }).then((boards) => { state.boards[d.id] = boards; render(); }, () => {});
}
if (lastHandheld()) setDevice(lastHandheld(), false);
for (const d of DEVICES.filter((d) => d.panels)) {
	invoke("panels", { device: d.id }).then((rows) => { state.boards[d.id] = rows; render(); }, () => {});
}
render();
refresh();
setInterval(refresh, 2000);
// (the demo's ?autorun starts clean: no last session of an earlier run, cut
// off part way, to offer)
if (!TAURI && new URLSearchParams(location.search).has("autorun")) localStorage.removeItem("zyperos-installer.demo-session");
sessionLaunch();
// The demo's ?autorun (no app): Add Files with its sample games and audio,
// on through the steps to the copy, the ZyperOS panel over it as a New
// Install's, so a browser's own profiler can watch the busiest page
if (!TAURI && new URLSearchParams(location.search).has("autorun")) (async () => {
	const w = (ms) => new Promise((r) => setTimeout(r, ms));
	await w(1500);
	state.cards = await invoke("list_cards"); state.cardId = "disk29"; cardChanged();
	onlyAdd(); go("games"); render();
	for (const k of ["music", "menu", "books", "videos"]) avAdd(k, DEMO_AV_PICK[k]);
	addGamePaths(await invoke("pick_games", { folders: true }));
	for (let i = 0; i < 50 && !(picked().length >= 3 && !state.games.scanning); i++) await w(200);
	await w(2500);
	for (let i = 0; i < 6 && state.screen !== "working"; i++) {
		$("next").click(); await w(1200);
		const anyway = [...document.querySelectorAll("button")].find((b) => b.offsetParent && b.textContent.trim().startsWith("Copy Anyway"));
		if (anyway) { anyway.click(); await w(500); }
	}
	// (?autorun=downloading: the scene of the download's phase, not the write's)
	const phase = new URLSearchParams(location.search).get("autorun") || "writing";
	state.install = { copy: true, how: phase, f: 0.4, phase, release: "1.1.2" }; installPanel();
	// (&off=bee,send,zy,bars: those parts hidden, to weigh each one apart)
	const off = (new URLSearchParams(location.search).get("off") || "").split(",");
	const hide = { bee: "#make-scene", send: "#copy-scene", zy: "#scene-lane", bars: ".lane-bars" };
	for (const k of off) if (hide[k]) for (const el of document.querySelectorAll(hide[k])) el.style.display = "none";
	// (&nohas: the progress page's :has() rule taken out, the same done by
	// a class, to weigh what WebKit's checks of it cost)
	if (new URLSearchParams(location.search).has("nohas")) {
		for (const sh of document.styleSheets) {
			let rules; try { rules = sh.cssRules; } catch { continue; }
			for (let i = rules.length - 1; i >= 0; i--) if (rules[i].selectorText && rules[i].selectorText.startsWith("#working:has(")) sh.deleteRule(i);
		}
		const st = document.createElement("style");
		st.textContent = "#working.has-lanes :is(#steps, #phase, #detail) { display: none; }";
		document.head.append(st);
		$("working").classList.toggle("has-lanes", !$("lanes").hidden);
	}
	// (&seq=0: the cases of DEMO_SEQ one after another in this one tab, so
	// a profiler watches one page: 2 s into each copy scene a request for
	// mark-N, the sign to sample, then on to the next; mark-end after the
	// last. A case's folder, old/, is one a test server gives another copy
	// scene in)
	const DEMO_SEQ = [["oldzy/", ""], ["", ""], ["", "off=zy"]];
	const seq = new URLSearchParams(location.search).get("seq");
	if (seq !== null) {
		const i = +seq, scene = $("send-scene");
		while (!scene.classList.contains("run")) await w(100);
		// the compressing's bee beside it, on its panel: its sky on, a
		// flower each 4 s
		$("lanes").classList.remove("one"); $("lane-make").hidden = false;
		bee.start();
		let bp = 0;
		setInterval(() => { bp = Math.min(1, bp + 0.004); bee.progress(bp); }, 250);
		setInterval(() => bee.gameDone(), 4000);
		await w(2000);
		fetch(`mark-${i}`).catch(() => {});
		await w(4000);
		// that it moved: a canvas's pixels changed in a second, or an SVG's
		// running animations
		const pair = [scene, $("bee-scene")];
		const cvs = pair.map((s) => s.querySelector("canvas"));
		const px = (cv) => cv.getContext("2d").getImageData(0, 0, cv.width, cv.height).data;
		const was = cvs.map((cv) => cv && px(cv)); await w(1000);
		const report = pair.map((s, k) => {
			const cv = cvs[k], moved = cv ? px(cv).filter((v, j) => v !== was[k][j]).length : 0;
			const live = s.getAnimations({ subtree: true }).filter((a) => a.playState !== "idle").length;
			return `${s.id}-${cv ? "canvas" : "svg"}-moved-${moved}-live-${live}-wide-${s.clientWidth}`;
		}).join("-");
		fetch(`mark-${i}-${report}-zy-${scenes.kind}-${$("scene-lane").clientWidth}-win-${innerWidth}`).catch(() => {});
		const next = DEMO_SEQ[i + 1];
		if (next) location.replace(`/${next[0]}index.html?release&autorun&seq=${i + 1}&${next[1]}`);
		else fetch("mark-end").catch(() => {});
	}
})();

// ---- sessions ----------------------------------------------------------------

// The Add games session, kept as the player goes (session.rs), so a quit
// or a crash loses nothing: the handheld, the card (its games partition's
// id, so the same card is known again), the folders, the games selected and
// each game's shelf and own choice (by where it is: numbers change from
// one look to the next), the BIOS picks, and the compress and send
// choices. `unfinished` from a send's start till every game is on the
// card. At launch an unfinished one is asked about (Resume, Start Fresh);
// any other is a quiet link on the first page
const SESSION_V = 1;

function sessionCard(c) {
	return { name: c.name, size: c.size_bytes, volume: c.volume_id || null };
}
// The card the session was for: by its games partition's id; one with no
// id to read (none was read then) by its name and size
function sameCard(want, c) {
	if (!want || !c || !c.volume) return false;
	return want.volume ? c.volume_id === want.volume : c.name === want.name && c.size_bytes === want.size;
}
// A card known again once taken out and put back (its disk's name, disk4,
// can go to the next card put in)
function cardKey(c) {
	return c.volume_id || c.name + " " + c.size_bytes;
}
function sessionCardName(want) {
	return (want.name || tr("the card")) + ", " + size(want.size);
}

// What is chosen now, or null when there is no Add games session to keep
// Each game's path in a look, by its id, made once for it
const PATHS_BY_ID = new WeakMap();
function pathsById(scan) {
	let m = PATHS_BY_ID.get(scan);
	if (!m) PATHS_BY_ID.set(scan, m = new Map(scan.games.map((x) => [String(x.id), x.path])));
	return m;
}
function sessionNow() {
	const g = state.games, card = selected();
	const a = state.av, av = AV_KINDS.some((k) => a.paths[k].length);
	if (state.action !== "games" || !g.paths.length && !av || !card || g.paths.length && (!g.scan || g.scanning) || avLooking()) return null;
	const at = g.scan ? pathsById(g.scan) : new Map();
	const byPath = (o) => Object.fromEntries(Object.entries(o).map(([id, v]) => [at.get(id), v]).filter(([p]) => p));
	return {
		v: SESSION_V, unfinished: state.session.unfinished, at: Date.now(),
		device: state.device, board: state.board, card: sessionCard(card),
		paths: g.paths, ticked: [...g.on].map((id) => at.get(String(id))).filter(Boolean),
		shelf: byPath(g.shelf), own: byPath(g.own), bios: g.bios, biosSkip: [...g.biosSkip], biosAll: g.biosAll,
		compress: g.compress, make: g.make, preset: g.preset, keep: g.keep, keepDir: g.keepDir,
		media: g.media, checkCopies: g.checkCopies, hideThere: g.hideThere,
		// (the BIOS files found or added by hand: read again when they are put back)
		biosFiles: g.biosFound.map((f) => f.path),
		// music, menu music, audiobooks and videos: where they are, those taken off the list or deselected, what each
		// kind is made into, and how many were selected
		av: { paths: a.paths, gone: [...a.gone], off: [...a.off], cz: a.cz, n: avPicks().length },
	};
}
// What a session had selected: "12 games and 64 other files"
function sessionFiles(o) {
	const n = (o.ticked || []).length, m = (o.av || {}).n || 0;
	return m ? (n ? (n === 1 ? trn(m, "{n} game and {m} other file", "{n} game and {m} other files", { n: n.toLocaleString(), m: m.toLocaleString() }) : trn(m, "{n} games and {m} other file", "{n} games and {m} other files", { n: n.toLocaleString(), m: m.toLocaleString() })) : (trn(m, "{m} file", "{m} files", { m: m.toLocaleString() }))) : (trn(n, "{n} game", "{n} games", { n: n.toLocaleString() }));
}

function sessionWrite(s, now) {
	const text = JSON.stringify(now);
	if (text === s.last) return;
	s.last = text;
	s.saved = now;
	invoke("session_save", { text }).catch((e) => console.error("Keeping the session: " + e));
}

// After each render: the session kept when it changed, and a resume
// carried along (the card found, the look done)
function sessionTick() {
	const s = state.session;
	const offer = !s.held && s.offer && !s.resume && state.step === "action" && !state.want;
	$("restore-last").hidden = !offer;
	if (offer) {
		const when = new Date(s.offer.at).toLocaleDateString(undefined, { month: "short", day: "numeric" });
		$("restore-last-what").textContent = tr("Last session, {when}: {sessionFiles} for {sessionCardName}", { when, sessionFiles: sessionFiles(s.offer), sessionCardName: sessionCardName(s.offer.card) });
		// The games compressed for it and kept, with a way to delete them
		if (s.kept === undefined) {
			s.kept = null;
			invoke("made_kept").then((b) => { s.kept = b; render(); }, (e) => { s.kept = null; console.error("Measuring the kept games: " + e); });
		}
	}
	$("restore-kept").hidden = !(offer && s.kept);
	if (offer && s.kept) $("restore-kept-what").textContent = s.keptError ? tr("Compressed games kept: {size}, could not be deleted: {sentence}", { size: size(s.kept), sentence: sentence(s.keptError) })
		: tr("Compressed games kept: {size}", { size: size(s.kept) });
	// Waiting for the card: Zyper says so (renderCardSay, the empty
	// list's words), and these answer him
	const waiting = resuming();
	$("resume-card").hidden = !waiting || state.step !== "card";
	$("resume-card-other").hidden = !waiting || !wrongCards(waiting);
	if (s.held) return;
	if (s.resume) return resumeStep();
	const now = sessionNow();
	if (!now) return;
	// The player's own new session: the last is no longer offered
	s.offer = null;
	sessionWrite(s, now);
}

// A send of it starting (unfinished) or every game on the card
function sessionMark(unfinished) {
	const s = state.session;
	s.unfinished = unfinished;
	const now = sessionNow() || (s.saved && { ...s.saved, unfinished });
	if (now) sessionWrite(s, now);
}

async function sessionLaunch() {
	const s = state.session;
	let saved = null;
	try {
		const text = await invoke("session_load");
		saved = text ? JSON.parse(text) : null;
	} catch (e) {
		console.error("Reading the last session: " + e);
	}
	if (!saved || saved.v !== SESSION_V || !(saved.paths || []).length && !(saved.av && AV_KINDS.some((k) => saved.av.paths[k].length)) || !saved.card) {
		s.held = false;
		return render();
	}
	s.saved = saved;
	if (!saved.unfinished) {
		s.held = false;
		s.offer = saved;
		return render();
	}
	const lines = [
		(DEVICE[saved.device] ? tr("Adding {sessionFiles} to {sessionCardName}, for {THE}.", { sessionFiles: sessionFiles(saved), sessionCardName: sessionCardName(saved.card), THE: THE[saved.device] }) : tr("Adding {sessionFiles} to {sessionCardName}.", { sessionFiles: sessionFiles(saved), sessionCardName: sessionCardName(saved.card) })),
		tr("It stopped before every file was on the card. Resume continues where it left off: files already on the card are skipped, and games already compressed are not compressed again."),
	];
	$("resume-what").replaceChildren(...lines.map((t) => Object.assign(document.createElement("span"), { className: "line", textContent: t })));
	$("resume-ask").hidden = false;
	$("resume-go").focus();
}

$("resume-go").addEventListener("click", () => {
	$("resume-ask").hidden = true;
	sessionRestore(state.session.saved, true);
});
$("resume-fresh").addEventListener("click", () => {
	$("resume-ask").hidden = true;
	sessionFresh();
});
$("restore-last-go").addEventListener("click", () => {
	sfx("next");
	sessionRestore(state.session.offer, false);
});
$("resume-card-fresh").addEventListener("click", () => sessionFresh());
// The card's own handheld chosen in place of the one chosen, the card kept;
// or the handheld kept, for a New Install
$("card-ask-use").addEventListener("click", () => {
	const d = otherHandheld(selected());
	if (d) setDevice(d, true);
	render();
});
$("card-ask-keep").addEventListener("click", () => {
	state.cardKept = cardKeptKey();
	render();
});
// The kept games deleted, the session's choices kept: a restore compresses
// them again
$("restore-kept-delete").addEventListener("click", async () => {
	const s = state.session;
	try {
		await invoke("made_clear");
		s.kept = 0;
		s.keptError = null;
	} catch (e) {
		s.keptError = String(e);
	}
	render();
});
// The card in isn't the one: out with it, and the next one put in looked at
$("resume-card-other").addEventListener("click", () => {
	const r = state.session.resume;
	if (!r) return;
	for (const c of state.cards) r.tried.add(cardKey(c));
	state.cardId = null;
	render();
});

// Start Fresh: nothing chosen, the session gone, and the games the cache
// compressed for it (never a folder kept)
function sessionFresh() {
	state.session.restored = null;
	const s = state.session, g = state.games;
	s.held = false;
	s.resume = null;
	s.offer = null;
	s.saved = null;
	s.last = "";
	s.unfinished = false;
	g.restore = null;
	g.paths = [];
	g.scan = null;
	g.on = new Set();
	g.bios = {};
	g.biosFound = [];
	g.biosSkip = new Set();
	invoke("session_clear", { made: true }).catch((e) => console.error("Starting fresh: " + e));
	render();
}

// The games on the card that have no box art there, where the card migrated from has some: a migration brings that too, and
// leaves a picture the card has as it is (the user, 2026-12-28). Each with what it is made into there, as its file on the
// card says. Worked out once for a look at each and what is turned on
const LACK = { key: [], out: [] };
function artLacking(card) {
	const g = state.games, on = window.zMigArt && window.zMigArt();
	if (!on || !g.scan || !card || !g.media.covers || state.action === "fresh") return [];
	cardGamesFor(card);
	const key = [g.scan, g.cardGames, g.refused.size, JSON.stringify([on, [...g.artOff], g.shelf])];
	if (key.every((k, i) => k === LACK.key[i])) return LACK.out;
	const base = (p) => p.split(/[\\/]/).pop(), stem = (n) => n.replace(/\.[^.]*$/, "").toLowerCase(), type = (n) => (/\.([^.]*)$/.exec(n) || ["", ""])[1].toLowerCase();
	const lacks = new Map();
	for (const c of g.cardGames || []) if (!c.art && on[c.folder] !== false) lacks.set(c.tag + "\n" + stem(base(c.file)), type(c.file));
	const out = !lacks.size ? [] : addable().map((x) => {
		if (x.card === "new" || g.artOff.has(shelfOf(x))) return null;
		const is = [stem(base(x.path)), x.name.toLowerCase()].map((n) => lacks.get(shelfOf(x) + "\n" + n)).find((t) => t != null);
		if (is == null) return null;
		const makes = makesOf(x), make = makes.includes(is) ? is : makes.includes("same") ? "same" : null;
		return make && { x, make };
	}).filter(Boolean);
	Object.assign(LACK, { key, out });
	return out;
}

// The games on the card from a copy that stopped before their covers and videos went (main.rs, Sent::bare), as picks
// of the copy after it: only those go. `picks`: that copy's own, a game replaced there not among them
// (and, in a migration, those the card has with no box art: artLacking)
function barePicks(card, picks) {
	const g = state.games, b = g.bare && card && g.bare.card === card.id ? g.bare : null;
	if (!g.scan || !card) return [];
	const lack = artLacking(card).filter((l) => l.x.media && l.x.media.covers).map(({ x, make }) => ({ path: x.path, pick: { tag: shelfOf(x), make, preset: presetOf(x), scummvm: null, no_video: true } }));
	const all = b ? [...b.all, ...lack.filter((l) => !b.all.some((y) => y.path === l.path))] : lack, goes = new Set(picks.map((p) => p.id));
	if (!all.length) return [];
	const at = new Map(g.scan.games.map((x) => [x.path, x])), whole = new Set(picks.filter((p) => p.overwrite).map((p) => p.id));
	return all.map(({ path, pick }) => {
		const x = at.get(path);
		if (x && goes.has(x.id) && !(b && b.all.some((y) => y.path === path))) return null;
		return !x || !x.tag && !pick || whole.has(x.id) ? null : { ...(pick || { tag: shelfOf(x), make: makeOf(x), preset: presetOf(x), scummvm: null, ...artFor(x), ...mineFor(x) }), id: x.id, overwrite: false, reuse: false, bare: true };
	}).filter(Boolean);
}

// The session's choices back. `carry`: an unfinished send, carried on
// from the review; else its choices only, from the games
function sessionRestore(saved, carry) {
	if (!saved) return;
	const s = state.session, g = state.games;
	s.held = false;
	s.offer = null;
	s.unfinished = !!saved.unfinished;
	state.device = saved.device;
	state.deviceOk = saved.device;
	state.deviceByHand = true;
	if (saved.board) setBoard(saved.board);
	onlyAdd();
	Object.assign(g, {
		compress: saved.compress, make: saved.make, preset: saved.preset, keep: false, keepDir: null,
		media: { ...g.media, ...saved.media }, checkCopies: !!saved.checkCopies, hideThere: !!saved.hideThere,
		bios: saved.bios || {}, biosSkip: new Set(saved.biosSkip || []), biosAll: !!saved.biosAll,
	});
	g.paths = [];
	g.scan = null;
	const a = state.av, av = saved.av || { paths: {}, gone: [], off: [], cz: {} };
	for (const k of AV_KINDS) { a.paths[k] = (av.paths[k] || []).slice(); a.items[k] = []; }
	a.gone = new Set(av.gone);
	a.off = new Set(av.off);
	Object.assign(a.cz, av.cz);
	a.for = undefined; // (looked through once the card is in: avCardChanged)
	g.biosFound = [];
	if ((saved.biosFiles || []).length) invoke("bios_files", { paths: saved.biosFiles }).then((found) => {
		const have = new Set(g.biosFound.map((f) => f.path));
		g.biosFound.push(...found.filter((f) => !have.has(f.path)));
		render();
	}, (e) => { g.error = sentence(String(e)); render(); });
	g.restore = { ticked: new Set(saved.ticked || []), shelf: saved.shelf || {}, own: saved.own || {}, carry };
	// what Restore last session filled in, so each shows a Restored tag until it's changed (the user, 2026-12-21)
	s.restored = { device: saved.device, board: saved.board || null, paths: JSON.stringify(saved.paths.slice().sort()),
		makes: JSON.stringify([saved.compress, saved.make, saved.preset]), verify: !!saved.checkCopies, keep: JSON.stringify([!!saved.keep, saved.keepDir || null]) };
	s.resume = { stage: "card", card: saved.card, paths: saved.paths.slice(), carry, tried: new Set(), makes: makesKey(saved) };
	state.cardId = null;
	state.step = "card";
	state.reached = Math.max(state.reached, FLOW.indexOf("card"));
	show("main");
	render();
}

// The resume waiting for its card, if one is
function resuming() {
	const r = state.session.resume;
	return r && r.stage === "card" ? r : null;
}
// The cards in that aren't its card, less those the player said to try
// another for
function wrongCards(r) {
	return state.cards.filter((c) => !c.flash_drive && !r.tried.has(cardKey(c)) && !sameCard(r.card, c)).length;
}

// What the compressed files were made as: reused on Carry on only when
// these are as they were
function makesKey(o) {
	return JSON.stringify([o.compress, o.make, o.preset, o.keep, o.keepDir, o.own]);
}
function resumeMakesSame() {
	const r = state.session.resume, g = state.games, s = sessionNow();
	return !!(r && s) && makesKey({ ...g, own: s.own }) === r.makes;
}

// A resume, a step at a time: the card (asked for by name; one that isn't
// it said so), then the look through the folders, then the review (carry
// on) or the games (restored)
function resumeStep() {
	const s = state.session, r = s.resume, g = state.games;
	if (r.stage === "card") {
		const right = state.cards.find((c) => sameCard(r.card, c));
		if (right) {
			holdCard(right);
			r.stage = "scan";
			g.paths = r.paths.slice();
			// render() again from the look, not from within this one
			queueMicrotask(scanGames);
			return;
		}
		return;
	}
	if (r.stage === "scan") {
		if (g.scanning || g.mediaLooking || g.paths.length && !g.scan || avLooking() || r.going) return;
		r.going = true;
		queueMicrotask(() => {
			r.stage = "done";
			go(r.carry ? "summary" : "games");
		});
		return;
	}
	// Done: the review's Carry on until the send starts or the player goes
	// off it; then it's a session like any
	if (r.carry && state.step === "summary") return;
	s.resume = null;
	sessionTick();
}

// ---- demo: the page in a plain browser -----------------------------------

// bios.rs's table, the rows the demo's games show
const DEMO_BIOS = [
	{ key: "SEGACD-disc", tag: "SEGACD", names: ["bios_CD_U.bin"], sizes: [131072], what: "Sega CD games", optional: false },
	{ key: "PS1-disc", tag: "PS1", names: ["scph5501.bin"], sizes: [524288], what: "PlayStation games", optional: false },
	{ key: "GB-boot", tag: "GB", names: ["gb_bios.bin"], sizes: [256], what: "the Game Boy's start-up logo", optional: true },
];

// audio.rs's look, over sample folders (names and sizes of real albums)
const DEMO_T = (ext, list) => list.map(([t, b], i) => [String(i + 1).padStart(2, "0") + " " + t + "." + ext.toLowerCase(), b, ext]);
const DEMO_AV_TREE = {
	"/Users/you/Music/Albums": [
		["Carpenter Brut - Trilogy", DEMO_T("MP3", [["Escape from Midwich Valley", 16159207], ["Disco Zombi Italia", 12707909], ["L.A. Venice Bitch 80's", 10079991], ["Wake Up the President", 10271207], ["Roller Mobster", 8585787], ["Turbo Killer", 8369493]])],
		["Portishead - Third", DEMO_T("MP3", [["Silence", 10057585], ["Hunter", 6559575], ["Nylon Smile", 5837558], ["The Rip", 8080508], ["Plastic", 6748647], ["Machine Gun", 9084561]])],
		["Natalie Merchant - The House Carpenter's Daughter", DEMO_T("FLAC", [["Sally Ann", 39131980], ["Which Side Are You On", 30650517], ["Crazy Man Michael", 27762094]])],
		["", [["Daft Punk - One More Time.mp3", 10650000, "MP3"], ["Röyksopp - Eple.m4a", 6600000, "M4A"], ["Boards of Canada - Roygbiv.flac", 29900000, "FLAC"]]],
	],
	"/Users/you/Music/Beck - Morning Phase": [["Beck - Morning Phase", DEMO_T("MP3", [["Cycle", 1734324], ["Morning", 12930409], ["Heart Is a Drum", 10982735], ["Say Goodbye", 8508409]])]],
	"/Users/you/Music/Daft Punk - Around the World.mp3": [["", [["Daft Punk - Around the World.mp3", 9200000, "MP3"]]]],
	"/Users/you/Music/Menu": [
		["Gunship - Gunship (2015)", DEMO_T("MP3", [["The Mountain", 10645504], ["Revel in Your Time", 9961472], ["Tech Noir", 11952128], ["Shadow Fury", 10174464]])],
		["Coldplay - A Rush of Blood to the Head", DEMO_T("M4A", [["Politik", 10353002], ["In My Place", 7401246], ["Clocks", 9988793]])],
	],
	"/Users/you/Music/Kavinsky - Nightcall.mp3": [["", [["Kavinsky - Nightcall.mp3", 8800000, "MP3"]]]],
	"/Users/you/Audiobooks/Peter And The Wolf": [["Peter And The Wolf", [["Peter And The Wolf.mp3", 27648204, "MP3"]]]],
	"/Users/you/Audiobooks/The Hobbit.m4b": [["", [["The Hobbit.m4b", 310e6, "M4B"]]]],
	"/Users/you/Videos/Planet Earth": [["Planet Earth", DEMO_T("MKV", [["From Pole to Pole", 390e6], ["Mountains", 380e6], ["Fresh Water", 385e6]])]],
	"/Users/you/Videos/Arrival (2016).mp4": [["", [["Arrival (2016).mp4", 2.1e9, "MP4"]]]],
};
const DEMO_AV_PICK = { music: ["/Users/you/Music/Albums", "/Users/you/Music/Beck - Morning Phase"], menu: ["/Users/you/Music/Menu"],
	books: ["/Users/you/Audiobooks/Peter And The Wolf"], videos: ["/Users/you/Videos/Planet Earth"] };
const DEMO_AV_FILE = { music: ["/Users/you/Music/Daft Punk - Around the World.mp3"], menu: ["/Users/you/Music/Kavinsky - Nightcall.mp3"],
	books: ["/Users/you/Audiobooks/The Hobbit.m4b"], videos: ["/Users/you/Videos/Arrival (2016).mp4"] };
function demoAvScan(kind, paths, cardId) {
	const out = [];
	for (const source of paths) for (const [dest, tracks] of DEMO_AV_TREE[oldRoot([source]) ? source.replace(oldRoot([source]), "/Volumes/ROMS") : source] || []) {
		const file = source.endsWith("." + (tracks[0][2] || "").toLowerCase());
		const there = !!cardId && demo.cardAv.some((x) => x.kind === kind && x.name === dest);
		out.push({ kind, name: dest || (file ? tracks[0][0] : "Singles"), dest, source, tracks: tracks.map(([rel, bytes, ext]) => ({
			path: (file ? source : source + "/" + (dest && source.endsWith(dest) ? "" : dest ? dest + "/" : "") + rel).replace(/\/+/g, "/"), rel, bytes, ext, there,
			wont: kind === "menu" && ext !== "MP3" && ext !== "OGG" ? "Menu Music plays MP3 and Ogg, not " + ext + "." : null,
			// its bitrate, as audioconv.rs's probe reads it (a video's whole)
			kbps: DEMO_KBPS[ext] || null, lossless: ext === "FLAC" || ext === "WAV",
			// (a video: one AVFoundation opens, as on a Mac)
			decodes: kind === "videos" ? ["MP4", "MOV", "M4V"].includes(ext) : ext !== "OPUS",
			converts: kind === "menu" && ext !== "MP3" && ext !== "OGG" && ext !== "OPUS" })) });
	}
	// an old card's folders (import_card_av): its songs read in, its videos listed unread (audio.rs's listed)
	for (const source of paths.filter((p) => p.includes("/old-card/"))) {
		const video = kind === "videos";
		const files = video ? [["Show", "S01/Episode 1.mp4", 412e6], ["Show", "S01/Episode 2.mp4", 398e6], ["", "Film.mkv", 1.4e9]]
			: [["Album", "01 Intro.mp3", 6.1e6], ["Album", "02 Theme.mp3", 7.4e6]];
		for (const dest of [...new Set(files.map((f) => f[0]))]) out.push({ kind, name: dest || "Singles", dest, source, tracks: files.filter((f) => f[0] === dest).map(([d, rel, bytes]) => {
			const ext = rel.split(".").pop().toUpperCase();
			return { path: source + "/" + (d ? d + "/" : "") + rel, rel, bytes, ext, there: kind !== "books" && /[?&]again/.test(location.search), wont: null, kbps: video ? null : 256, lossless: false,
				decodes: true, converts: false, unread: video };
		}) });
	}
	return out;
}
const DEMO_KBPS = { FLAC: 900, WAV: 1411, MP3: 256, M4A: 256, M4B: 64, OGG: 192, OPUS: 128, AAC: 256, MP4: 4000, MKV: 6000, MOV: 8000, AVI: 3000 };
demo.cardAv = [{ kind: "music", name: "Daft Punk - Discovery", dir: true, files: 14, bytes: 118e6 },
	{ kind: "music", name: "Portishead - Third", dir: true, files: 11, bytes: 88e6 },
	{ kind: "books", name: "The Hobbit", dir: true, files: 1, bytes: 310e6 }];
// Three seconds of a soft tone, as a WAV file's bytes
function demoTone() {
	const rate = 22050, n = rate * 3, b = new ArrayBuffer(44 + n * 2), v = new DataView(b);
	const str = (o, t) => [...t].forEach((c, i) => v.setUint8(o + i, c.charCodeAt(0)));
	str(0, "RIFF"); v.setUint32(4, 36 + n * 2, true); str(8, "WAVEfmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true);
	v.setUint32(24, rate, true); v.setUint32(28, rate * 2, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true); str(36, "data"); v.setUint32(40, n * 2, true);
	for (let i = 0; i < n; i++) v.setInt16(44 + i * 2, Math.sin(i / rate * 2 * Math.PI * 440) * 3000 * Math.min(1, (n - i) / 2000), true);
	return b;
}

// a made-up cover, and a game's made-up details
const demoCover = (hue) => new Promise((ok) => {
	const c = document.createElement("canvas"), x = c.getContext("2d");
	c.width = 90; c.height = 120;
	x.fillStyle = "hsl(" + hue + ",45%,42%)"; x.fillRect(0, 0, 90, 120);
	x.fillStyle = "#fff"; x.fillRect(12, 16, 66, 10); x.fillRect(25, 50, 40, 40);
	c.toBlob((b) => b.arrayBuffer().then(ok), "image/png");
});
const demoDetails = (title, year) => ({ title, year: String(year), publisher: "Nintendo", developer: "Ape", players: "1", genres: "Role-playing", synopsis: "A boy, his dog and a meteorite." });
function demo() {
	if (demo.api) return demo.api;
	const handlers = {};
	const emit = (name, payload) => (handlers[name] || []).forEach((h) => h({ payload }));
	const q = new URLSearchParams(location.search);
	// ?cardbios: the card's Sega CD BIOS, and the Game Boy's the wrong size;
	// each gone once deleted
	demo.biosGone = new Set();
	const demoBiosOnCard = () => (q.has("cardbios") ? [["SEGACD-disc", "bios_CD_U.bin", true, 131072], ["GB-boot", "gb_bios.bin", false, 512], ["PS1-disc", "scph5501.bin", false, 1000]] : [])
		.filter(([k]) => !demo.biosGone.has(k));
	// ?no3d: a web view with no WebGL (as WebKitGTK can be), so the cards
	// show each handheld's poster
	if (q.has("no3d")) {
		const get = HTMLCanvasElement.prototype.getContext;
		HTMLCanvasElement.prototype.getContext = function (type, ...rest) {
			return /webgl/.test(type) ? null : get.call(this, type, ...rest);
		};
	}
	// ?more: a started Brick card with PICO-8 and PortMaster's file on it, a
	// new R36S card, a Pixel 2 card whose games partition isn't mounted, a
	// locked card and a handheld's Flash Drive, beside the two; ?flash: the
	// Flash Drive alone, as a handheld on the cable with no card reader shows.
	// ?handheld: its handheld's note on it, a Pixel 2 with 1.1.1 on Stable
	// (?handheld=test for Test, =off for one that takes no update, =brick
	// for a Brick), for Update over Flash Drive
	const hh = q.get("handheld");
	const flash = { id: "disk35", name: "ZYPEROS", size_bytes: 59861106688, reader: "Games partition", locked: false,
		flash_drive: true, device: null, os: null, version: null, games: 0, songs: 0, books: 0, volume: null, started: true,
		handheld: hh === null ? null : { device: hh === "brick" ? "brick" : "pixel2", version: "1.1.1", system: "1.1.1",
			slots: true, test: hh === "test", off: hh === "off"
				? "This handheld's system has no key to check an update with, so it takes none this way. Put its card in a card reader to update it."
				: null } };
	if (flash.handheld) flash.volume = "/Volumes/ZYPEROS";
	const cards = q.has("nocard") ? [] : q.has("flash") ? [flash] : [
		{ id: "disk29", name: "ZYPEROS", size_bytes: 31914983424, reader: "USB3.0 CRW -SD", locked: false, device: "pixel2",
			os: "ZyperOS", version: "0.1.0", games: 142, songs: 380, books: 3, volume: "/Volumes/ZYPEROS", free_bytes: q.has("tight") ? (+q.get("tight") || 14) * 1e9 : 21474836480, started: true,
				portmaster: false, volume_id: "1ADACA77-0EAE-3D21-9E34-981E24EB9DC4" },
		{ id: "disk28", name: "ROMS", size_bytes: 127865454592, reader: "Built In SDXC Reader", locked: false, device: null,
			os: null, version: null, games: 0, songs: 0, books: 0, volume: "/Volumes/ROMS", free_bytes: 51539607552, started: true, volume_id: "5E1F-09A2" },
	].concat(!q.has("ext4") ? [] : [
		// ?ext4: an old ROCKNIX card, its games partition one this computer can't read (migration.js)
		{ id: "disk30", name: "ROCKNIX", size_bytes: 63864569856, reader: "USB Reader", locked: false, device: null, labels: ["ROCKNIX", "STORAGE"],
			os: null, version: null, games: 0, songs: 0, books: 0, volume: null, started: true },
	]).concat(!q.has("split") ? [] : [
		// ?split: an AURKNIX card with a GAMES partition this computer mounts, its STORAGE one it can't (migration.js)
		{ id: "disk35", name: "GAMES", size_bytes: 63864569856, reader: "USB Reader", locked: false, device: null, labels: ["AURKNIX", "GAMES"],
			os: null, version: null, games: 0, songs: 0, books: 0, volume: "/Volumes/GAMES", free_bytes: 20e9, started: true },
	]).concat(!q.has("aurknix") ? [] : [
		// ?aurknix: an AURKNIX card on a Mac: its exFAT GAMES partition marked FAT32, which a Mac never mounts, and its
		// STORAGE (migration.js reads both itself, as a split card)
		{ id: "disk36", name: "", size_bytes: 62500000000, reader: "USB Reader", locked: false, device: null, labels: ["AURKNIX"],
			os: null, version: null, games: 0, songs: 0, books: 0, volume: null, started: true },
	]).concat(!q.has("g350") ? [] : [
		// ?g350: a started G350 card whose g350-boot.txt picks Panel 1, which
		// an update starts on
		{ id: "disk36", name: "ZYPEROS", size_bytes: 63864569856, reader: "USB Reader", locked: false, device: "g350",
			os: "ZyperOS", version: "1.1.1", games: 20, songs: 0, books: 0, volume: "/Volumes/ZYPEROS", started: true,
			board: "g350-panel1" },
	]).concat(!q.has("r36s") ? [] : [
		// ?r36s: a started R36S card whose r36s-boot.txt names its board,
		// R36S-V21, which an update starts on
		{ id: "disk37", name: "ZYPEROS", size_bytes: 31914983424, reader: "USB Reader", locked: false, device: "r36s",
			os: "ZyperOS", version: "1.1.1", games: 80, songs: 0, books: 0, volume: "/Volumes/ZYPEROS", started: true,
			board: "v21" },
	]).concat(!q.has("more") ? [] : [
		{ id: "disk31", name: "ZYPEROS", size_bytes: 63864569856, reader: "Card Reader", locked: false, device: "brick",
			os: "ZyperOS", version: "0.1.0", games: 57, songs: 0, books: 0, volume: "/Volumes/ZYPEROS 1", started: true,
			pico8: "0.2.6", portmaster: true },
		{ id: "disk32", name: "R36SBOOT", size_bytes: 31914983424, reader: "USB Reader", locked: false, device: "r36s",
			os: "ZyperOS", version: "0.1.0", games: 0, songs: 0, books: 0, volume: null, started: false },
		{ id: "disk33", name: "ZYPEROS", size_bytes: 15931539456, reader: "USB Reader 2", locked: false, device: "pixel2",
			os: "ZyperOS", version: "0.1.0", games: 12, songs: 0, books: 0, volume: null, started: true },
		{ id: "disk34", name: "NO NAME", size_bytes: 7948206080, reader: "USB Reader 3", locked: true, device: null,
			os: null, version: null, games: 0, songs: 0, books: 0, volume: null, started: true },
		flash,
	]);
	// ?shut: the ZyperOS card's games partition not mounted by this computer, seen by its partitions' names (app.js, openCard)
	if (q.has("shut")) Object.assign(cards[0], { volume: null, os: null, version: null, free_bytes: null, games: 0, songs: 0, books: 0 });
	let stop = false;
	// The R36S's boards for the demo: r36s.rs's BOARDS, as JSON
	const boards = /* r36s-boards */[
		{"id": "not-sure", "name": "Not sure", "group": "common", "panel": null},
		{"id": "v12-panel4", "name": "R36S-V12 · panel 4", "group": "common", "panel": "4"},
		{"id": "v12-panel0", "name": "R36S-V12 · panel 0", "group": "common", "panel": "0"},
		{"id": "v21", "name": "R36S-V21", "group": "common", "panel": "4v22", "light": "green"},
		{"id": "v21-2537", "name": "R36S-V21 2537 or 2547", "group": "common", "panel": "4"},
		{"id": "v22", "name": "R36S-V22", "group": "common", "panel": "4v22"},
		{"id": "v22-2534", "name": "R36S-V22 2534", "group": "common", "panel": "4v22"},
		{"id": "v30", "name": "R36S-V30", "group": "common", "panel": "4v22"},
		{"id": "plus-v20", "name": "R36S Plus-V20", "group": "common", "panel": "plus"},
		{"id": "rgb20s", "name": "Powkiddy RGB20S", "group": "common", "panel": "rgb20s", "parts": "rgb20s"},
		{"id": "hl-r36h-v20", "name": "HL-R36H-V20", "group": "common", "panel": "4", "handheld": "r36h"},
		{"id": "hl-r36h-v21", "name": "HL-R36H-V21", "group": "common", "panel": "4v22", "handheld": "r36h"},
		{"id": "hl-r45h-v22", "name": "HL-R45H-V22 (R36H Pro Max)", "group": "common", "panel": "r45hv22", "handheld": "r36hpromax", "parts": "r45hv22"},
		{"id": "hl-r46h-v20", "name": "HL-R46H-V20", "group": "common", "panel": "r46h", "handheld": "r46h", "parts": "r46h"},
		{"id": "hl-r46h-v22", "name": "HL-R46H-V22", "group": "common", "panel": "r46hv22", "handheld": "r46h", "parts": "r46hv22"},
		{"id": "y02", "name": "R36S-Y02", "group": "other", "panel": "0"},
		{"id": "r36xx-v21", "name": "R36XX-V21", "group": "other", "panel": "4v22", "parts": "r36xx"},
		{"id": "rk3326-d3", "name": "RK3326-D3", "group": "other", "panel": "4"},
		{"id": "v1p3a", "name": "R36S-V12 Variant 1 · Panel 3 A", "group": "clone", "panel": null, "clone": "v1p3a"},
		{"id": "v1p8a", "name": "R36S-V12 Variant 1 · Panel 8 A", "group": "clone", "panel": null, "clone": "v1p8a"},
		{"id": "t2p1a", "name": "R36S-V12 Type 2 · Panel 1 A", "group": "clone", "panel": null, "clone": "t2p1a"},
		{"id": "v2p1", "name": "R36S-V12 Variant 2 · Panel 1", "group": "clone", "panel": null, "clone": "v2p1", "tested": true},
		{"id": "v2p1a", "name": "R36S-V12 Variant 2 · Panel 1 A", "group": "clone", "panel": null, "clone": "v2p1a"},
		{"id": "v3p3", "name": "R36S-V12 Variant 3 · Panel 3", "group": "clone", "panel": null, "clone": "v3p3", "tested": true},
		{"id": "v3pa", "name": "R36S-V12 Variant 3 · Panel A", "group": "clone", "panel": null, "clone": "v3pa", "tested": true},
		{"id": "g80p8", "name": "G80C-MB or G80CA-MB · Panel 8", "group": "clone", "panel": null, "clone": "g80p8", "tested": true},
		{"id": "g80p9", "name": "G80C-MB or G80CA-MB · Panel 9", "group": "clone", "panel": null, "clone": "g80p9"},
		{"id": "eep1", "name": "R36S-V12 EE clone · Panel 1", "group": "clone", "panel": null, "clone": "eep1"},
		{"id": "k36p1", "name": "K36 · Panel 1", "group": "clone", "panel": null, "clone": "k36p1"},
		{"id": "eep4", "name": "R36S EE clone · Panel 4", "group": "clone", "panel": null, "clone": "eep4"},
		{"id": "k36p4", "name": "K36 · Panel 4", "group": "clone", "panel": null, "clone": "k36p4"},
		{"id": "r36prop4", "name": "XiFan R36 Pro (K36 · Panel 4 screen)", "group": "clone", "panel": null, "clone": "r36prop4"},
		{"id": "rx6h", "name": "RX6H", "group": "clone", "panel": null, "clone": "rx6h"},
		{"id": "ultrav1", "name": "R36 Ultra · V1", "group": "clone", "panel": null, "clone": "ultrav1"},
		{"id": "ultrav2", "name": "R36 Ultra · V2", "group": "clone", "panel": null, "clone": "ultrav2"},
		{"id": "ultrax", "name": "R36 Ultra X", "group": "clone", "panel": null, "clone": "ultrax"},
		{"id": "r36maxt1", "name": "R36Max · Type 1", "group": "clone", "panel": null, "clone": "r36maxt1"},
		{"id": "r36maxt2", "name": "R36Max · Type 2", "group": "clone", "panel": null, "clone": "r36maxt2"},
		{"id": "r36maxt3", "name": "R36Max · Type 3", "group": "clone", "panel": null, "clone": "r36maxt3"},
		{"id": "ss2551", "name": "Y3506_V05_20251215 · 2551 (Panel 3)", "group": "clone", "panel": null, "clone": "ss2551"},
		{"id": "ss2601", "name": "Y3506_V05_20251215 · 2601 (Panel 5)", "group": "clone", "panel": null, "clone": "ss2601"},
		{"id": "ssp1", "name": "Y3506 · Panel 1", "group": "clone", "panel": null, "clone": "ssp1"},
		{"id": "ssp2", "name": "Y3506 · Panel 2", "group": "clone", "panel": null, "clone": "ssp2"},
		{"id": "ssp4", "name": "Y3506 · Panel 4", "group": "clone", "panel": null, "clone": "ssp4"},
		{"id": "ss2548", "name": "Y3506_V04_20250529 · 2548 (Panel 2)", "group": "clone", "panel": null, "clone": "ss2548"},
		{"id": "ssv06", "name": "Y3506_V06_20260120 (Panel 2)", "group": "clone", "panel": null, "clone": "ssv06"},
		{"id": "panel-0", "name": "Panel 0", "group": "panel", "panel": "0"},
		{"id": "panel-1", "name": "Panel 1", "group": "panel", "panel": "1"},
		{"id": "panel-2", "name": "Panel 2", "group": "panel", "panel": "2"},
		{"id": "panel-3", "name": "Panel 3", "group": "panel", "panel": "3"},
		{"id": "panel-4", "name": "Panel 4", "group": "panel", "panel": "4"},
		{"id": "panel-4v22", "name": "Panel 4v22", "group": "panel", "panel": "4v22"},
		{"id": "panel-plus", "name": "Panel Plus (720x720)", "group": "panel", "panel": "plus"},
		{"id": "panel-r45hv22", "name": "Panel R45H V22", "group": "panel", "panel": "r45hv22"},
		{"id": "panel-r46h", "name": "Panel R46H (1024x768)", "group": "panel", "panel": "r46h"},
		{"id": "panel-r46hv22", "name": "Panel R46H V22", "group": "panel", "panel": "r46hv22"}
	]/* /r36s-boards */;
	// The panels for the demo: panels.rs's, as JSON, by handheld
	const panels = /* panels */{
		"g350": [
			{"id": "g350-panel0", "name": "Panel 0 · ST7703", "what": "The card's own default.", "panel": null},
			{"id": "g350-panel1", "name": "Panel 1 · NV3051D", "what": "If the screen stays black with Panel 0, install again with this one.", "panel": "1"}
		],
		"rg35xxsp": [
			{"id": "rg35xxsp-plus", "name": "Plus panel", "what": "The card's own default, the panel most units have.", "panel": null},
			{"id": "rg35xxsp-v2", "name": "V2 panel", "what": "If the screen stays black or white with the plus panel, install again with this one.", "panel": "v2"}
		]
	}/* /panels */;
	$("ver").textContent = q.get("ver") || "1.0.6";
	demo.api = {
		listen: (name, h) => { (handlers[name] = handlers[name] || []).push(h); return Promise.resolve(); },
		invoke: (cmd, args) => {
			switch (cmd) {
			// (window.demoIn: the ids of the cards that are in, for one reader's swap)
			// (each look its own, as from the app: one changed since is seen as changed)
			case "list_cards": return Promise.resolve((window.demoIn ? cards.filter((c) => window.demoIn.includes(c.id)) : q.has("all") ? cards : cards.filter((c) => ["disk29", "disk28"].includes(c.id))).map((c) => ({ key: c.id, ...c })));
			// ?release for a release to download, with every handheld's image, as
			// ZyperOS's releases have; ?images=pixel2,brick for one with only
			// those (release.rs's devices: each handheld whose image it has)
			case "latest_zyperos": {
				// ?offline: GitHub out of reach, until demo.online
				if (q.has("offline") && !demo.online) return Promise.reject("GitHub cannot be reached: check this computer's connection.");
				if (!q.has("release")) return Promise.reject("ZyperOS 0.1.0 is not available on GitHub. Choose an image file, or download the newest installer from zyperos.com.");
				const images = q.has("images") ? q.get("images").split(",") : null;
				return Promise.resolve({ version: "0.1.0", devices: DEVICES.filter((d) => !images || images.includes(d.image)).map((d) => d.id) });
			}
			// ?update=available (or page, for Linux's chip) shows a newer
			// installer; downloading, ready, installing and failed show that
			// state and stay in it, for a look at each
			case "installer_update": {
				const u = q.get("update");
				if (!u) return Promise.resolve(null);
				if (["downloading", "ready", "installing", "failed"].includes(u)) {
					setTimeout(() => {
						Object.assign(update, { state: u, part: 0.42,
							error: "The download's signature did not match ZyperOS's key, so it was not used." });
						renderUpdate();
						render();
					});
				}
				return Promise.resolve({ version: "1.0.7", in_place: u !== "page" });
			}
			case "download_update":
				return new Promise((resolve) => {
					const total = 6.1e6;
					let done = 0;
					const tick = () => {
						done = Math.min(total, done + total / 25);
						emit("update-progress", { done, total });
						if (done < total) setTimeout(tick, 80); else resolve();
					};
					tick();
				});
			case "restart_to_update":
				setTimeout(() => { location.search = q.has("release") ? "?release" : ""; }, 700);
				return new Promise(() => {});
			// PortMaster's latest release; ?pm=offline for GitHub not answering
			case "portmaster_latest": return q.get("pm") === "offline"
				? Promise.reject("Could not reach GitHub, where PortMaster is downloaded from: no network")
				: Promise.resolve({ version: "2026.11.17-0700", bytes: 663978984 });
			// ?zip=windows for a zip that isn't the Raspberry Pi one
			case "pick_pico8":
				return Promise.resolve("/tmp/pico-8_0.2.7_" + (q.get("zip") === "windows" ? "windows" : "raspi") + ".zip");
			case "check_pico8": {
				const name = args.path.split("/").pop();
				return new Promise((resolve) => setTimeout(() => resolve(/windows/.test(name)
					? { path: args.path, name, version: "", bytes: 0, refused: "This is PICO-8 for Windows. Choose the Raspberry Pi zip: only it has pico8_64, the build the handheld runs." }
					: { path: args.path, name, version: "0.2.7", refused: null, bytes: 4.1e6 }), 600));
			}
			// ?r36s: the image file is the R36S's test card; ?image=smartpro,
			// the TrimUI Smart Pro's (a device offered only for its file);
			// ?image=brickpro, a Brick image that carries the TrimUI Brick
			// Pro (offered for it); ?image=bad, a file that isn't ZyperOS's
			// (?ejectfail: another app holding a file on it)
			case "eject_card":
				return new Promise((ok, no) => setTimeout(() => q.has("ejectfail")
					? no("Another app is using a file on the card. Close it, then eject again.") : ok(), 500));
			// The compressing waits while paused (the ticks below)
			// Compress now, and a New Install's games: as main.rs's ahead_set,
			// the list given again whenever it changes, made one at a time
			case "compress_ahead": {
				if (args.fresh || !demo.ahead) demo.ahead = new Set();
				const list = args.games;
				const same = (a, b) => a && b && a.id === b.id && a.make === b.make && a.preset === b.preset;
				if (demo.aheadCur && !list.some((p) => same(p, demo.aheadCur))) { demo.aheadCur = null; demo.aheadD = 0; }
				demo.aheadList = list;
				demo.aheadStop = false;
				if (!demo.aheadTimer) {
					const tick = () => {
						demo.aheadTimer = 0;
						const L = demo.aheadList, M = L.filter((p) => p.make !== "same");
						const tell = (name, part) => emit("ahead", { done: M.filter((p) => demo.ahead.has(p.id)).length, total: M.length, name, part });
						if (demo.aheadStop) return;
						if (demo.paused) { demo.aheadTimer = setTimeout(tick, 120); return; }
						if (!demo.aheadCur) {
							demo.aheadCur = M.find((p) => !demo.ahead.has(p.id)) || null;
							demo.aheadD = 0;
							if (!demo.aheadCur) { if (M.length) tell(null, 0); return; }
							emit("games-step", { stage: "make", index: M.indexOf(demo.aheadCur), total: M.length, name: demo.lastScan.games[demo.aheadCur.id].name, job: L.indexOf(demo.aheadCur) });
						}
						const p = demo.aheadCur, g = demo.lastScan.games[p.id], k = M.indexOf(p), i = L.indexOf(p);
						demo.aheadD = Math.min(1000, demo.aheadD + 20);
						emit("progress", { phase: "gamemake", done: k * 1000 + demo.aheadD, total: M.length * 1000 });
						tell(g.name, demo.aheadD / 1000);
						if (demo.aheadD >= 1000) {
							emit("games-step", { stage: "sized", index: k, total: M.length, name: g.name, job: i, sizes: [g.bytes, Math.round(g.bytes * (p.make === "hive" ? 0.19 : 0.65))] });
							if (p.make === "hive") emit("games-step", { stage: "made", index: k, total: M.length, name: g.name, job: i,
								music: { path: "/demo/" + p.id + ".hive", cover: null, tracks: [[2, 40], [3, 40], [4, 40]] } });
							demo.ahead.add(p.id);
							demo.aheadCur = null;
						}
						demo.aheadTimer = setTimeout(tick, 120);
					};
					demo.aheadTimer = setTimeout(tick, 200);
				}
				return Promise.resolve();
			}
			case "pause_compressing":
				demo.paused = args.paused;
				return Promise.resolve();
			// A made game's music: a drum beat at 120 to 150 a minute, for the
			// player and the dancing bee
			case "video_encoder": return Promise.resolve(q.get("encoder") === "none" ? null : "ffmpeg");
			case "track_open": {
				const id = (demo.tracks = demo.tracks || []).length;
				demo.tracks.push({ at: 0, frames: 44100 * 40, bpm: 120 + 10 * (args.number % 4) });
				return Promise.resolve({ id, frames: 44100 * 40 });
			}
			case "track_read": {
				const t = demo.tracks[args.id];
				const n = Math.max(0, Math.min(args.frames, t.frames - t.at));
				const f = new Float32Array(n * 2), beat = 44100 * 60 / t.bpm;
				for (let i = 0; i < n; i++) {
					const k = (t.at + i) % beat, d = Math.exp(-k / 1800);
					const v = 0.5 * d * Math.sin(2 * Math.PI * 60 * k / 44100) + 0.04 * Math.sin(2 * Math.PI * 220 * (t.at + i) / 44100);
					f[i] = v; f[n + i] = v;
				}
				t.at += n;
				return Promise.resolve(f.buffer);
			}
			case "track_close":
				return Promise.resolve();
			case "cover_bytes":
				return Promise.reject("no cover in the demo");
			// The session in the browser's storage: ?session=clear starts
			// with none
			case "session_load":
				if (q.get("session") === "clear") localStorage.removeItem("zyperos-installer.demo-session");
				return Promise.resolve(localStorage.getItem("zyperos-installer.demo-session"));
			case "session_save":
				localStorage.setItem("zyperos-installer.demo-session", args.text);
				return Promise.resolve();
			case "session_clear":
				localStorage.removeItem("zyperos-installer.demo-session");
				return Promise.resolve();
			case "made_kept":
				return Promise.resolve(localStorage.getItem("zyperos-installer.demo-cleared") ? 0 : 1288490189);
			case "made_clear":
				localStorage.setItem("zyperos-installer.demo-cleared", "1");
				return Promise.resolve();
			case "card_usage":
				return Promise.resolve({ systems: [["PS1", 6.2e9], ["SFC", 1.1e9], ["GBA", 0.9e9], ["MD", 0.5e9], ["GB", 0.2e9], ["NES", 0.08e9], ["other", 0.05e9]], bios: 0.03e9 });
			// The room an erase leaves for games, once the image is here
			// ?nohive: a ZyperOS without the Beehive cores; ?hivefail: it can't be looked at
			case "hive_shelves": return new Promise((r, no) => setTimeout(() => q.has("hivefail") ? no("GitHub cannot be reached.") : r(q.has("nohive") ? [] : ["SFC", "MD", "SEGACD", "PCE", "SATURN"]), 300));
			case "games_room": return new Promise((r) => setTimeout(() => r(args.size - 1.8e9), 700));
			// Measured: smaller than the first guess, as a disc's data mostly is
			case "measure_game": return new Promise((r) => setTimeout(() => {
				const i = demo.lastScan.games[args.id].info;
				r({ ...i, hive: Object.fromEntries(Object.entries(i.hive || {}).map(([k, v]) => [k, Math.round(v * 0.6)])) });
			}, /[?&]fast/.test(location.search) ? 60 : 800));
			case "bios_info":
				return Promise.resolve({ known: DEMO_BIOS, on_card: demoBiosOnCard() });
			case "card_bios_delete":
				demo.biosGone.add(args.key);
				return new Promise((r) => setTimeout(r, 300));
			case "bios_files": return Promise.resolve([["SEGACD-disc", "bios_CD_U.bin", 131072], ["GB-boot", "gb_bios.bin", 256], ["PCE-cd3", "syscard3.pce", 262144]]
				.flatMap(([key, name, bytes]) => args.paths.filter((p) => p.endsWith("/" + name)).map((path) => ({ key, name, path, bytes, good: true }))));
			case "add_bios": return Promise.resolve([[{ key: "PCE-cd3", name: "syscard3.pce", path: "/Users/you/BIOS/syscard3.pce", bytes: 262144, good: true }], []]);
			case "find_bios":
				return new Promise((resolve) => setTimeout(() => resolve([
					{ key: "SEGACD-disc", name: "bios_CD_U.bin", path: "/Users/you/BIOS/Sega/bios_CD_U.bin", bytes: 131072, good: true },
					{ key: "GB-boot", name: "gb_bios.bin", path: "/Users/you/BIOS/Nintendo/gb_bios.bin", bytes: 256, good: true },
				]), 600));
			case "pick_bios": {
				const sizes = { "SEGACD-disc": 131072, "PS1-disc": 524288, "GB-boot": 256 };
				const name = { "SEGACD-disc": "bios_CD_U.bin", "PS1-disc": "scph5501.bin", "GB-boot": "gb_bios.bin" }[args.key];
				return Promise.resolve({ key: args.key, name, path: "/Users/you/Downloads/" + name, bytes: sizes[args.key], good: true });
			}
			case "open_games": {
				const c = cards.find((x) => x.id === args.card);
				// (as main.rs refuses it; one mounted again while the password is asked is busy, and is not opened)
				if (demo.writing) { console.error("open_games while a card is written"); return Promise.reject("A card is being written."); }
				if (q.get("open") === "fail")
					return Promise.reject("This computer cannot see the card's ZYPEROS partition. Remove the card, insert it again, and choose Add or manage games.");
				if (q.get("open") === "wait") return new Promise(() => {});
				if (c) Object.assign(c, { os: "ZyperOS", version: "1.1.1", volume: "/Volumes/ZYPEROS", free_bytes: c.size_bytes - 2e9 });
				return Promise.resolve();
			}
			case "pick_image":
				return Promise.resolve("/tmp/" + (q.get("image") === "bad" ? "photo.img" : "ZyperOS-v0.1.0-pixel2.img.xz"));
			case "check_image":
				if (q.get("image") === "bad")
					return Promise.reject("ZyperOS was not found in “photo.img”.");
				if (q.get("image") === "brickpro")
					return Promise.resolve({ path: "/tmp/ZyperOS-v0.1.0-brick.img.xz", name: "ZyperOS-v0.1.0-brick.img.xz",
						file_bytes: 92e6, image_bytes: 1610612736, device: "brick", carries: ["brickpro"], checksum: true });
				if (q.get("image") === "smartpro")
					return Promise.resolve({ path: "/tmp/ZyperOS-v0.1.0-smartpro.img.xz", name: "ZyperOS-v0.1.0-smartpro.img.xz",
						file_bytes: 90e6, image_bytes: 1610612736, device: "smartpro", checksum: false });
				return Promise.resolve(q.has("r36s")
					? { path: "/tmp/ZyperOS-v0.1.0-r36s.img.xz", name: "ZyperOS-v0.1.0-r36s.img.xz",
						file_bytes: 71e6, image_bytes: 1090519040, device: "r36s", checksum: true }
					: { path: "/tmp/ZyperOS-v0.1.0-pixel2.img.xz", name: "ZyperOS-v0.1.0-pixel2.img.xz",
						file_bytes: 74e6, image_bytes: 352321536, device: "pixel2", checksum: true });
			// r36s.rs's BOARDS, as the app gives them (its test
			// the_pages_demo_has_the_same_boards keeps the two the same)
			case "boards": return Promise.resolve(args.device === "r36s" ? boards : []);
			case "panels": return Promise.resolve(panels[args.device] || []);
			// ?stock=clone for a stock card of one board, =k36 for one of two,
			// =other for none on the list, =no-card, =several or =unclear for a
			// card not found; else a genuine board's, which share a panel
			case "read_stock_card": case "pick_stock_tree": {
				const s = q.get("stock") || "v21";
				const boards = { clone: ["v3p3"], k36: ["eep1", "k36p1"], other: [],
					v21: ["v21", "v22", "v22-2534", "v30", "hl-r36h-v21", "r36xx-v21", "panel-4v22"] }[s];
				// (=zy-board, =zy-panel, =zy-one and =zy-none for a ZyperOS card, by what it names; &chosen for the one picked)
				const zy = { "zy-board": ["v21"], "zy-panel": ["v21", "v22", "v22-2534", "v30", "hl-r36h-v21", "r36xx-v21", "panel-4v22"], "zy-one": ["plus-v20"], "zy-none": [] }[s];
				if (zy) return Promise.resolve({ found: "zyperos", boards: zy, named: s === "zy-board", file: "", card: q.has("chosen") ? state.cardId : "disk28", key: q.has("chosen") ? state.cardKey : null });
				return new Promise((resolve) => setTimeout(() => resolve(boards
					? { found: "read", boards, file: "rk3326-r36s-linux.dtb", card: "disk28" }
					: { found: s, boards: [], file: "", card: null }), 400));
			}
			case "cancel": stop = true; return Promise.resolve();
			// The image downloaded while the player chooses (main.rs, prefetch):
			// 352 MB over about 15 s; ?fail=prefetch stops it part way
			case "prefetch": {
				// (the one coming or here: where it stands, as prefetch.rs's start tells it)
				if (demo.pfFor === args.device) { if (demo.pfLast) emit("prefetch", demo.pfLast); return Promise.resolve(); }
				clearInterval(demo.pf);
				demo.pfFor = args.device;
				const total = 352e6, image = args.device;
				let done = 0;
				const tell = (x) => emit("prefetch", demo.pfLast = { image, version: "0.1.0", done, total, ready: false, error: null, ...x });
				tell({});
				demo.pf = setInterval(() => {
					done = Math.min(total, done + total / 75);
					if (q.get("fail") === "prefetch" && done > total * 0.4) { clearInterval(demo.pf); demo.pfFor = null; return tell({ error: "GitHub stopped answering" }); }
					if (done >= total) { clearInterval(demo.pf); return tell({ ready: true }); }
					tell({});
				}, 200);
				return Promise.resolve();
			}
			case "prefetch_stop": clearInterval(demo.pf); demo.pfFor = null; return Promise.resolve();
			// PortMaster's download: a few seconds, as the image's is
			case "pm_prefetch": {
				clearInterval(demo.pm);
				let d = 0; const total = 664e6;
				demo.pm = setInterval(() => {
					d = Math.min(total, d + 40e6);
					emit("pm-prefetch", { version: "2026.11.17-0700", done: d, total, ready: d >= total, error: null });
					if (d >= total) clearInterval(demo.pm);
				}, 250);
				return Promise.resolve();
			}
			case "pm_prefetch_stop": clearInterval(demo.pm); return Promise.resolve();
			// Add games: two made-up folders, and what a look through them
			// finds, a few files at a time; ?games=none for nothing found
			// Audio and Video (audio.rs): sample folders, laid out as scan_audio
			// lays them out, the card's own, and a short tone for ▶
			case "pick_av": return Promise.resolve(args.folders ? DEMO_AV_PICK[args.kind] : DEMO_AV_FILE[args.kind]);
			case "scan_audio": return new Promise((r) => setTimeout(() => r(demoAvScan(args.kind, args.paths, args.card)), 400));
			case "card_audio": return new Promise((r) => setTimeout(() => r(demo.cardAv.slice()), 200));
			case "card_audio_delete": {
				let freed = 0;
				for (const [k, name] of args.names) {
					const i = demo.cardAv.findIndex((x) => x.kind === k && x.name === name);
					if (i >= 0) { freed += demo.cardAv[i].bytes; demo.cardAv.splice(i, 1); }
				}
				return new Promise((r) => setTimeout(() => r(freed), 300));
			}
			case "audio_bytes": return Promise.resolve(demoTone());
			case "handheld_screen": return Promise.resolve({ pixel2: [640, 480], brick: [1024, 768], smartpro: [1280, 720], smartpros: [1280, 720], brickpro: [1024, 768] }[args.device] || [640, 480]);
			case "compress_ahead_av": {
				// each file made in half a second, told as the back end tells it
				clearInterval(demo.avTimer);
				const L = args.av;
				if (!L.length) return Promise.resolve();
				let i = 0;
				const tell = () => emit("ahead-av", { done: i, total: L.length, name: i < L.length ? L[i].path.split("/").pop() : null });
				tell();
				demo.avTimer = setInterval(() => { i++; tell(); if (i >= L.length) clearInterval(demo.avTimer); }, 500);
				return Promise.resolve();
			}
			case "pick_save_file": return Promise.resolve("/Users/you/Saves/Chrono Trigger (USA).srm");
			case "pick_state_files": return Promise.resolve(["/Users/you/States/Chrono Trigger (USA).hive.3.state", "/Users/you/States/Chrono Trigger (USA).hive.3.png"]);
			case "card_state_picture": return demoPicture(args.path);
			case "picked_picture": return demoPicture(args.path);
			case "pick_games": return Promise.resolve(args.folders ? ["/Users/you/Games/SNES", "/Users/you/Games/PlayStation"]
				: ["/Users/you/Downloads/Tetris (World).gb"]);
			case "stop_scan": return Promise.resolve();
			case "game_on_card": return Promise.resolve("new");
			// A card game's sheet (cardinfo.rs): Chrono Trigger with everything,
			// the others with little
			case "card_game_info": {
				const full = args.name.startsWith("Chrono");
				const now = Math.floor(Date.now() / 1000);
				return Promise.resolve({
					record: { details: full ? { title: "Chrono Trigger", year: "1995", publisher: "Square", developer: "Square", players: "1", genres: "Role-playing", esrb: "E", score: 19,
						synopsis: "A boy, a princess and a robot travel through time to stop the end of the world.", scraped: now - 86400 * 30, es: "" } : null,
						user_title: full ? "Chrono Trigger MSU" : null, favorite: full, ss_miss: full ? null : now - 86400 * 3,
						sessions: full ? [1, 3, 8, 12].map((d) => ({ start: now - 86400 * d, seconds: 1800 + d * 300 })) : [],
						rumble: full ? "low" : null, pak: null, own_buttons: full, ...(demo.set && demo.set[args.file]) },
					set: full ? { game: 319, achievements: [1, 2, 3, 4, 5].map((i) => ({ id: i, points: i * 5, title: "Achievement " + i, description: "Do thing " + i + ".", badge: "b" + i, earned: i < 3 })) } : null,
					files: full ? [{ name: args.file, bytes: 43e6 }] : [{ name: args.file, bytes: 3e6 }, ...(args.file.endsWith(".m3u") ? [{ name: "Disc 1.chd", bytes: 6e8 }, { name: "Disc 2.chd", bytes: null }] : [])],
					art: demo.art && args.name in demo.art ? demo.art[args.name] || null : full ? 300e3 : null,
					video: demo.vid && args.name in demo.vid ? demo.vid[args.name] || null : full ? 4.2e6 : null, set_bytes: full ? 6e3 : null, pack_bytes: full ? 40e3 : null,
					art_at: (demo.art && args.name in demo.art ? demo.art[args.name] : full) ? "Roms/" + args.folder + "/.media/" + args.name + ".png" : null,
					video_at: (demo.vid && args.name in demo.vid ? demo.vid[args.name] : full) ? "Roms/" + args.folder + "/.media/" + args.name + ".mp4" : null,
					art_library: !["PICO-8", "OpenBOR", "J2ME"].includes(args.folder),
					hand: { core: (demo.set && demo.set[args.file] && demo.set[args.file].core) || null, core_differs: false, cores: args.tag === "SFC" ? ["", "snes9x", "bsnes"] : [], shelf_core: args.tag === "SFC" ? "snes9x" : "", no_handheld: false, ...(demo.set && demo.set[args.file] && demo.set[args.file].hand) },
					saves: full ? demoSaves(now) : [],
				});
			}
			// a card's video: two seconds of colors, made once (a picture else)
			case "picked_video": case "card_media": if (args.video || cmd === "picked_video") return demo.video || (demo.video = new Promise((ok) => {
				const c = document.createElement("canvas");
				c.width = 320; c.height = 240;
				const x = c.getContext("2d"), rec = new MediaRecorder(c.captureStream(30)), parts = [];
				let t = 0;
				const tick = setInterval(() => { x.fillStyle = "hsl(" + (t += 6) + ",50%,40%)"; x.fillRect(0, 0, 320, 240); }, 33);
				rec.ondataavailable = (e) => parts.push(e.data);
				rec.onstop = () => { clearInterval(tick); new Blob(parts).arrayBuffer().then(ok); };
				rec.start();
				setTimeout(() => rec.stop(), 2000);
			}));
			// falls through
			case "card_badge": return new Promise((ok) => {
				const c = document.createElement("canvas");
				c.width = 60; c.height = 80;
				const x = c.getContext("2d");
				x.fillStyle = cmd === "card_badge" ? "#c8a040" : "#3a6ea5"; x.fillRect(0, 0, 60, 80);
				c.toBlob((b) => b.arrayBuffer().then(ok), "image/png");
			});
			case "game_tracks": return Promise.resolve(/Chrono|\.chd$/.test(args.path) ? [1, 2, 3, 4, 5].map((n) => [n, 60 + n * 17.5]) : []);
			case "game_check": return new Promise((ok, no) => setTimeout(() => /Final/.test(args.path) ? no("disc 2: hunk 812 does not match its CRC") : ok({ tracks: 5, codec: "opus", bytes: 43e6 }), 400));
			case "show_game": return Promise.resolve();
			case "card_compress_offer": return Promise.resolve(/\.(m3u|cue|chd)$/.test(args.file)
				? { makes: args.tag === "PS1" ? ["chd"] : args.file.endsWith(".chd") ? ["hive"] : ["hive", "chd"], chd: 1.3e9, hive: { smallest: 6e8, tiny: 6.2e8, small: 6.4e8, handheld: 6.8e8, balanced: 7.4e8, high: 8e8, archival: 1.5e9 }, bytes: 1.9e9, no_flac: true }
				: { makes: [], chd: 0, hive: {}, bytes: 0, no_flac: false });
			case "card_compress_stop": demo.compStop = true; return Promise.resolve();
			case "card_compress": return new Promise((ok, no) => {
				demo.compStop = false;
				let n = 0;
				const tick = setInterval(() => {
					n += 1;
					emit("compress-progress", { step: n <= 6 ? "make" : "copy", done: n <= 6 ? n / 6 : (n - 6) / 4 });
					if (demo.compStop) { clearInterval(tick); no("Stopped. The card is as it was."); }
					else if (n === 10) {
						clearInterval(tick);
						const nf = args.file.endsWith(".m3u") ? args.file : args.file.replace(/\.[^.]*$/, "." + args.make);
						if (nf !== args.file) (demo.renamed = demo.renamed || {})[args.file] = nf;
						ok({ new_file: nf, before: 1.9e9, after: args.make === "chd" ? 1.3e9 : 6.8e8, rows: 2, lists: 0, kept: 0, failed: 0 });
					}
				}, 80);
			});
			case "pick_replace_file": return Promise.resolve(args.tag === "PS1" ? "/Users/you/Games/PlayStation/Other.cue" : "/Users/you/Games/SNES/Super Metroid (Japan, USA) (Rev 1).smc");
			case "card_replace_preview": return new Promise((ok, no) => setTimeout(() => args.tag === "PS1"
				? no("Other.bin is on the card already, and is not this game's.")
				: ok({ new_file: args.file.replace(/\.[^.]*$/, ".smc"), files: [[args.file.replace(/\.[^.]*$/, ".smc"), 3145728]], bytes: 3145728, old_bytes: 3145728 }), 150));
			case "card_replace_stop": demo.repStop = true; return Promise.resolve();
			case "card_replace": return new Promise((ok, no) => {
				demo.repStop = false;
				let n = 0;
				const tick = setInterval(() => {
					n += 1;
					emit("replace-progress", n / 8);
					if (demo.repStop) { clearInterval(tick); no("Stopped. The card is as it was."); }
					else if (n === 8) {
						clearInterval(tick);
						const nf = args.file.replace(/\.[^.]*$/, ".smc");
						(demo.renamed = demo.renamed || {})[args.file] = nf;
						ok({ new_file: nf, bytes: 3145728, old_bytes: 3145728, rows: 1, failed: 0 });
					}
				}, 80);
			});
			case "backup_folder": return Promise.resolve("/Users/you/Documents/ZyperOS backups");
			// a ScummVM game's files and .scummvm (games.rs, Scan::scummvm; cardscumm.rs)
			case "scummvm_info": return Promise.resolve({ files: [["Monkey Island/monkey.scummvm", 7], ["Monkey Island/MONKEY.000", 8e3], ["Monkey Island/MONKEY.001", 8.8e6], ["Monkey Island/CD/track1.bin", 9e4]],
				hook: ["monkey.scummvm", "monkey\n"] });
			case "card_scummvm": return Promise.resolve({ files: [], hook: ["loom.scummvm", (demo.scumm && demo.scumm[args.file]) || "loom\n"] });
			case "card_scummvm_save": (demo.scumm = demo.scumm || {})[args.file] = args.text; return Promise.resolve();
			case "scan_details": return Promise.resolve(args.id === 0 ? { title: "", synopsis: "Crono travels through time to save the world.", year: "1995", genres: "Role-playing", players: "1", developer: "Square", publisher: "Square", score: 18 } : null);
			case "game_parts": return new Promise((ok) => setTimeout(() => ok([
				{ label: "Table of contents", entry: "manifest.json", bytes: 6338, original: null },
				{ label: "Disc data track", entry: "disc/data.zst", bytes: 5787367, original: 13002752 },
				...[2, 3, 4].map((n) => ({ label: "Track " + n, entry: "tracks/" + n + ".ogg", bytes: 1.4e6, original: 4.2e7 }))]), 200));
			case "game_save_music": return new Promise((ok) => setTimeout(() => ok(args.dest + "/" + args.game), 500));
			case "pick_backup_folder": return Promise.resolve("/Users/you/Desktop");
			// the Migration Assistant (migration.js): the ROMS card is NextUI's, ?ext4's ROCKNIX's
			case "import_detect_in": {
				const src = args.source;
				const rock = src.kind === "ext4" || src.kind === "split" || /ROCKNIX|GAMES/.test(src.path || "");
				const top = src.kind === "split" || /GAMES/.test(src.path || "");
				const zy = /ZYPEROS/.test(src.path || "");
				if (/PHOTOS/.test(src.path || "")) return new Promise((ok) => setTimeout(() => ok({ candidates: [], sure: false, games: "" }), 300));
				if (zy) return Promise.resolve({ candidates: [{ os: "zyperos", name: "ZyperOS", points: 20, signs: ["ZyperOS"] }], sure: true, games: "Roms" });
				return new Promise((ok) => setTimeout(() => ok(rock
					? { candidates: [{ os: "rocknix", name: top ? "AURKNIX" : "ROCKNIX", points: 14, signs: ["roms/imageviewer", "partition ROCKNIX"] }], sure: true, games: top ? src.path || "" : "roms" }
					: { candidates: [{ os: "minui", name: "NextUI", points: 17, signs: [".system", "Roms/* (TAG)"] }, { os: "spruce", name: "spruceOS", points: 3, signs: ["Saves"] }], sure: true, games: "Roms" }), 300));
			}
			case "import_card_parts":
				// (a Mac asks for the password here)
				return new Promise((ok) => setTimeout(() => ok([{ slot: 1, label: "STORAGE", fs: "ext4", bytes: 7.8e9, mounted: null }]
					.concat(args.card === "disk36" ? [{ slot: 2, label: "GAMES", fs: "exfat", bytes: 52.5e9, mounted: null }] : [])), 600));
			// (?again: a second migration, most of it on the card)
			case "import_there": return new Promise((ok) => setTimeout(() => ok(!q.has("again") ? [] : args.items.map((it, i) => it.kind === "save" && i % 9 === 0 || it.kind === "vmu" ? -1 : i).filter((i) => i >= 0)), 300));
			case "import_plan": {
				// (?slowread: a backup on a network share, its files counted for eight seconds)
				if (/[?&]slowread/.test(location.search) && !args.counted) {
					for (let k = 1; k < 32; k++) setTimeout(() => emit("import-reading", k * 1480), k * 250);
					return new Promise((ok) => setTimeout(() => ok(invoke(cmd, { ...args, counted: true })), 8000));
				}
				if (/PHOTOS/.test(args.source.path || "")) return new Promise((ok) => setTimeout(() => ok({ items: [], skipped: [], rows: [], notes: [] }), 400));
				const rock = args.os === "rocknix";
				const r = rock ? "roms/" : "Roms/";
				const sys = rock ? [["snes", "Super Nintendo (SFC)", 212], ["gba", "Game Boy Advance (GBA)", 340], ["psx", "PlayStation (PS)", 41], ["n64", "Nintendo 64 (N64)", 28]]
					: [["Super Nintendo (SFC)", "Super Nintendo (SFC)", 1188], ["Game Boy Advance (GBA)", "Game Boy Advance (GBA)", 1296], ["PlayStation (PS)", "PlayStation (PS)", 37], ["Sega Genesis (MD)", "Sega Genesis (MD)", 154], ["Sega CD (SEGACD)", "Sega CD (SEGACD)", 6]];
				const items = [], rows = [];
				const add = (kind, from, to, bytes, shelf) => items.push({ kind, from, to, bytes, modified: 1766300000, convert: null, shelf: shelf ? shelf.match(/\((\w+)\)$/)[1].replace(/^PS$/, "PS1") : null });
				for (const [f, shelf, n] of sys) {
					let sum = 0;
					for (let i = 0; i < n; i++) { const o = oldGame(shelf, i); sum += o.bytes; add("game", r + f + "/" + o.name + ".zip", "Roms/" + shelf + "/" + o.name + ".zip", o.bytes, shelf); }
					rows.push({ from: r + f, becomes: "Roms/" + shelf, kind: "game", files: n, bytes: sum });
					for (let i = 0; i < Math.ceil(n / 6); i++) add("save", (rock ? r + f : ".userdata/shared/" + f) + "/Game " + (i + 1) + ".srm", "Saves/" + shelf + "/Game " + (i + 1) + ".srm", 32768, shelf);
					for (let i = 0; i < Math.ceil(n / 2); i++) { const o = oldGame(shelf, i); add("art", r + f + (rock ? "/images/" : "/.media/") + o.name + ".png", "Roms/" + shelf + "/.media/" + o.name + ".png", 90000, shelf); }
				}
				if (args.os === "zyperos") {
					// its states (a picture each), and PSP saves, a folder each (migplan.rs's Item.whole)
					const st = ".userdata/shared/.zyperos/Game Boy Advance (GBA)/";
					for (let i = 1; i <= 9; i++) for (const x of ["state", "png"]) add("state", st + "Game " + i + ".1." + x, st + "Game " + i + ".1." + x, x === "state" ? 196608 : 46000, "Game Boy Advance (GBA)");
					add("library", ".userdata/shared/.zyperos/library.db", ".userdata/shared/.zyperos/library.db", 2400000);
					for (const f of ["zyperos.db", "language", "boot-theme", "boot.env"]) add("settings", ".userdata/r36s/" + f, ".userdata/r36s/" + f, f === "zyperos.db" ? 40960 : 40);
					add("accounts", ".userdata/r36s/zyperos.db", ".userdata/r36s/zyperos.db", 40960);
					add("wifi", ".userdata/r36s/wifi/wpa_supplicant.conf", ".userdata/r36s/wifi/wpa_supplicant.conf", 300);
					for (const id of ["ULUS10041DATA00", "ULES00151SYS"]) for (const f of ["PARAM.SFO", "DATA.BIN", "ICON0.PNG"]) {
						add("save", "Saves/PSP/SAVEDATA/" + id + "/" + f, "Saves/PSP/SAVEDATA/" + id + "/" + f, 80000);
						items[items.length - 1].whole = "Saves/PSP/SAVEDATA/" + id;
					}
				}
				for (const b of ["scph5501.bin", "gba_bios.bin"]) add("bios", (rock ? "bios/" : "Bios/PS/") + b, "Bios/" + b, 524288);
				// a Dreamcast memory card with 4 saves (migplan.rs, Item.holds)
				// DuckStation's shared memory card with 3 saves, into slot 2's
				// (on a split card's Linux partition: only once it's read, migration.js's Read)
				if (rock && args.source.kind !== "folder") items.push({ kind: "pscard", from: ".config/duckstation/memcards/shared_card_1.mcd", to: "Saves/pcsx-card2.mcd", bytes: 131072, modified: 1766300000, convert: null, shelf: null, holds: 3 });
				items.push({ kind: "vmu", from: rock ? "bios/dc/vmu_save_A1.bin" : "Bios/dc/vmu_save_A1.bin", to: "Bios/dc/vmu_save_A1.bin", bytes: 131072, modified: 1766300000, convert: null, shelf: null, holds: 4 });
				for (let i = 0; i < (rock ? 24 : 0); i++) add("music", "roms/music/Song " + (i + 1) + ".mp3", "Music/Song " + (i + 1) + ".mp3", 6e6);
				if (rock) add("video", "roms/mplayer/Film.mkv", "Videos/Film.mkv", 1.4e9);
				if (rock) { add("gamelist", "roms/snes/gamelist.xml", "Roms/Super Nintendo (SFC)/gamelist.xml", 40000); items[items.length - 1].favs = Array.from({ length: 12 }, (_, i) => "Game " + (i + 1) + ".sfc"); }
				else for (const [kind, dir] of [["music", "Music"], ["menumusic", "Menu Music"], ["audiobook", "Audiobooks"], ["video", "Videos"]])
					for (const [, ts] of DEMO_AV_TREE["/Volumes/ROMS/" + dir]) for (const [rel, bytes] of ts) add(kind, dir + "/" + rel, dir + "/" + rel, bytes);
				if (!rock) add("collection", "Collections/RPGs.txt", "Collections/RPGs.txt", 900);
				const skipped = rock ? [{ path: "roms/ports", reason: "Ports run only on ROCKNIX", files: 31 }, { path: "roms/imageviewer", reason: "Not a games folder", files: 12 }]
					: [{ path: ".system", reason: "NextUI's own files", files: 812 }, { path: "Roms/Pico-8 (P8)", reason: "Systems ZyperOS does not support", files: 9 }];
				// (?more: a long list, and every kind of reason migplan.rs gives)
				if (q.has("more")) {
					for (let i = 1; i <= 60; i++) skipped.push({ path: "roms/x68000/Game " + i + " (Japan) (Disk " + i + " of 60).zip", reason: "No game for this save", files: 1 });
					for (const [a, b] of [["snesh", "SNES"], ["gbah", "Game Boy Advance"], ["mame", "Arcade"]]) skipped.push({ path: "roms/" + a, reason: "Older copies of the same save", files: 12, to: "Roms/" + b });
					for (const [path, reason, files] of [["nes/images", "Extra box art and videos", 41], ["mame/saves", "High scores from other versions of MAME", 7], ["Roms/Ports", "Ports", 0], ["gba/states", "Save states", 23], ["Music/Mix", "Second copies of the same file", 3], ["Homework", "Folders ZyperOS does not use", 0]]) skipped.push({ path, reason, files });
					skipped.push({ path: "Collections", reason: "ArkOS keeps its collections on its system partition, which cannot be read", files: 0 });
				}
				return new Promise((ok) => setTimeout(() => ok({ items, skipped, rows, notes: [] }), 400));
			}
			case "media_shares": return new Promise((ok) => setTimeout(() => ok(args.videos ? { light: .9, balanced: .83, small: .67, smallest: .56 } : { original: 1, lossless: .8, sharp: .45, balanced: .35, smallest: .22 }), args.videos ? 1500 : 400));
			case "import_art_shares": return new Promise((ok) => setTimeout(() => ok({ png: { original: 1, lossless: 0.8, sharp: 0.45, balanced: 0.35, smallest: 0.22 }, jpeg: { original: 1.4, lossless: 1.4, sharp: 0.7, balanced: 0.55, smallest: 0.35 } }), 500));
			case "import_backup_parent": return Promise.resolve(args && args.folder ? [args.folder, 812e9] : ["/Users/you/ZyperOS Backups", /[?&]tight/.test(location.search) ? 41e9 : 182536110080]);
			case "import_backup_pick": return Promise.resolve(["/Volumes/Samsung T7/Backups", 812e9]);
			case "import_pick_folder": return Promise.resolve("/Users/you/ZyperOS Backups/NextUI card 2026-12-20");
			case "import_backup": {
				demo.migStop = false;
				return new Promise((ok, no) => {
					let n = 0;
					const t = setInterval(() => {
						if (demo.migStop) { clearInterval(t); return no("cancelled"); }
						n++;
						const N = /[?&]fast/.test(location.search) ? 40 : /[?&]long/.test(location.search) ? 3000 : 750;
						emit("migration-backup-progress", { done: n, total: N });
						if (n >= N) { clearInterval(t); ok({ path: args.parent + "/" + args.name, files: 1904, bytes: 76325847040 }); }
					}, 80);
				});
			}
			case "import_backup_stop": demo.migStop = true; return Promise.resolve();
			case "import_backup_delete": return Promise.resolve();
			case "card_backup_stop": demo.bakStop = true; return Promise.resolve();
			case "show_backup": return Promise.resolve();
			case "save_logs": return Promise.resolve("the Desktop");
			case "report_facts": return Promise.resolve([["Installer", $("ver").textContent], ["System", "macOS 27.0, aarch64"], ...args.facts, ["Last error this time", "none"]]);
			case "report_bug": (demo.said = demo.said || []).push([cmd, args]); return new Promise((ok, no) => setTimeout(() => args.logs && /[?&]nonet/.test(location.search) ? no("Could not reach the ZyperOS Board: no connection") : ok(), 900));
			// Settings, and where artwork comes from (settings.js, sources.js)
			case "settings_load": return Promise.resolve({ theme: "auto", tmdb_own: !!demo.tmdbOwn, tmdb: true });
			case "settings_theme": document.documentElement.style.colorScheme = args.theme === "auto" ? "" : args.theme; return Promise.resolve();
			case "settings_tmdb_key": return new Promise((ok, no) => setTimeout(() => {
				if (args.key === "bad") return no("TMDB did not accept that key.");
				demo.tmdbOwn = !!args.key;
				ok();
			}, 300));
			case "art_region": case "color_games": case "notify_allow": case "notify_done": case "open_page": (demo.said = demo.said || []).push([cmd, args]); return Promise.resolve();
			case "artwork_skip": if (demo.art) demo.art.stop(); return Promise.resolve();
			case "cache_sizes": return new Promise((ok) => setTimeout(() => ok(Object.entries(demo.boxes = demo.boxes || { index: 41e6, art: 182e6, made: 2.6e9, migration: 0, system: 310e6 })), 250));
			case "cache_clear": return new Promise((ok) => setTimeout(() => { demo.boxes[args.id] = 0; if (args.id === "art") demo.kept = 0; ok(); }, 200));
			case "ss_state": return Promise.resolve({ ready: q.get("ss") !== "none", user: demo.ssUser ?? q.get("ss-user"), used: 412, most: 20000 });
			case "ss_sign_in": return new Promise((ok, no) => setTimeout(() => {
				if (args.password === "bad") return no("ScreenScraper did not accept that user name and password.");
				demo.ssUser = args.user;
				ok({ ready: true, user: args.user, used: 412, most: 20000 });
			}, 400));
			case "ss_sign_out": demo.ssUser = ""; return Promise.resolve({ ready: true, user: null, used: 0, most: 0 });
			case "ss_search": return new Promise((ok) => setTimeout(() => ok(/^zz/.test(args.query) ? [] : ["", " II", " Zero"].map((s, i) => ({ name: args.query + s, details: demoDetails(args.query + s, 1994 + i),
				pics: i === 2 ? [] : [["box", "us"], ["box", "eu"], ["box3d", ""], ["shot", ""]], video: i ? null : 3.4e6 }))), 500));
			case "ss_picture": return new Promise((ok) => setTimeout(() => demoCover((args.game || 0) * 90 + (args.pic || 0) * 40).then(ok), 120));
			case "ss_take": return new Promise((ok) => setTimeout(() => ok({ cover: args.pic == null ? null : "/Users/you/Library/Caches/zyperos/art/ss-" + args.pic + ".png",
				video: args.video ? "/Users/you/Library/Caches/zyperos/art/ss.mp4" : null, details: args.details ? demoDetails("EarthBound", 1994) : null }), 500));
			case "ss_fetch": return new Promise((ok) => setTimeout(() => ok({ cover: args.want.cover ? "/Users/you/Library/Caches/zyperos/art/ss-g.png" : null,
				video: args.want.video ? "/Users/you/Library/Caches/zyperos/art/ss.mp4" : null, details: args.want.details ? demoDetails(args.file, 1995) : null }), 200));
			case "art_search": return new Promise((ok) => setTimeout(() => ok(/^zz/.test(args.query) ? [] : [args.query + " (USA)", args.query + " (Europe)", args.query + " (Japan)"]), 300));
			case "art_one": return new Promise((ok) => setTimeout(() => ok(args.kind === "title" ? null : ["/Users/you/Library/Caches/zyperos/art/" + args.kind + ".png", 90e3]), 150));
			case "card_backup": return new Promise((ok, no) => {
				demo.bakStop = false;
				let n = 0;
				const tick = setInterval(() => {
					n += 1;
					emit("backup-progress", { done: n * 10, total: 100 });
					if (demo.bakStop) { clearInterval(tick); no("Stopped."); }
					else if (n === 10) { clearInterval(tick); ok({ dir: args.dest + "/" + args.name, files: Object.values(args.what).filter(Boolean).length, bytes: 43e6 }); }
				}, 80);
			});
			case "card_details": return new Promise((ok, no) => setTimeout(() => {
				if (args.details.year.length > 7) return no("Year is too long: 7 characters at most.");
				const g = ((demo.set = demo.set || {})[args.file] = demo.set[args.file] || {});
				g.details = { title: "Chrono Trigger", esrb: "E", score: 19, scraped: Math.floor(Date.now() / 1000) - 86400 * 30, ...args.details, es: args.details.es || "" };
				ok();
			}, 200));
			case "card_set": return new Promise((ok, no) => setTimeout(() => {
				const g = ((demo.set = demo.set || {})[args.file] = demo.set[args.file] || {}), c = args.change;
				if (c.what === "rumble" && /Final/.test(args.file)) return no("The card could not be written: attempt to write a readonly database");
				if (c.what === "favorite") g.favorite = c.value;
				else if (c.what === "core") g.hand = { core: c.value || null };
				else if (c.what === "rumble") g.rumble = c.value || null;
				else if (c.what === "pak") g.pak = c.value || null;
				else if (c.what === "reset_buttons") g.own_buttons = false;
				else if (c.what === "clear_plays") g.sessions = [];
				ok();
			}, 200));
			case "card_title": return new Promise((ok) => setTimeout(() => {
				((demo.set = demo.set || {})[args.file] = demo.set[args.file] || {}).user_title = args.name.trim().replace(/\s+/g, " ") || null;
				ok();
			}, 200));
			case "card_rename": return new Promise((ok, no) => setTimeout(() => {
				const t = args.name.trim();
				if (!t && /Chrono/.test(args.file)) {
					((demo.set = demo.set || {})[args.file] = demo.set[args.file] || {}).user_title = null;
					return ok({ done: { game_moved: false, moved: 0, copied: 0, failed: 0, es_list: false }, new_file: args.file, new_name: args.file.replace(/\.[^.]*$/, ""), rows: 1, lists: 0, shown: true });
				}
				if (!t || /[\/\\:*?"<>|]/.test(t) || /^\.|\.$/.test(t)) return no("That name cannot be a file's: no / \\ : * ? \" < > |, and no dot first or last.");
				if (t === args.file.replace(/\.[^.]*$/, "")) return no("That's its name already.");
				if (/^tetris/i.test(t)) return no("Another game, or one of its files, has that name.");
				if (/mslug/.test(args.file)) return ok({ done: { game_moved: false, moved: 0, copied: 0, failed: 0, es_list: false }, new_file: args.file, new_name: "mslugx", rows: 1, lists: 0, shown: true });
				const ext = (args.file.match(/\.[^.]*$/) || [""])[0];
				(demo.renamed = demo.renamed || {})[args.file] = t + ext;
				ok({ done: { game_moved: true, moved: 5, copied: 0, failed: 0, es_list: false }, new_file: t + ext, new_name: t, rows: 3, lists: 0, shown: false });
			}, 300));
			case "card_delete": return new Promise((ok, no) => setTimeout(() => /mslug/.test(args.file) ? no("mslugx is a BIOS set the other games need. It stays.")
				: (demo.deleted = (demo.deleted || new Set()).add(args.file), ok({ done: { game_gone: true, files: 6, folders: 1, bytes: 43e6, failed: 0, kept: 0 }, rows: 4, lists: 0 })), 300));
			case "scan_media": return new Promise((ok) => {
				const c = document.createElement("canvas");
				c.width = 60; c.height = 80;
				const x = c.getContext("2d");
				x.fillStyle = "#6a8f3a"; x.fillRect(0, 0, 60, 80);
				c.toBlob((b) => b.arrayBuffer().then(ok), "image/png");
			});
			case "game_sha1": return new Promise((ok) => setTimeout(() => ok("a9993e364706816aba3e25717850c26c9cd0d89d"), 300));
			// The card's games: a few of each kind (cardgames.rs)
			// Box art downloads: one a moment, none for arcade boards
			case "art_fetch": return new Promise((ok) => setTimeout(() => {
				demo.kept = (demo.kept ?? 182e6) + 120e3;
				ok(args.tag === "ARCADE" ? null : ["/Users/you/Library/Caches/zyperos/art/" + args.name + ".png", 120e3]);
			}, 250));
			case "art_kept": return Promise.resolve(demo.kept ?? 182e6);
			case "pick_art_file": return Promise.resolve("/Users/you/Pictures/cover.jpg");
			case "card_art_put": return new Promise((ok, no) => setTimeout(() => {
				if (args.download && args.tag === "ARCADE") return no("The free box art library has none for this game.");
				((demo.art = demo.art || {})[args.name] = 150000); ok(150000);
			}, 400));
			case "card_art_remove": (demo.art = demo.art || {})[args.name] = 0; return Promise.resolve();
			case "pick_video_file": return Promise.resolve("/Users/you/Movies/preview.mp4");
			case "pick_cover_file": return Promise.resolve((() => { const c = document.createElement("canvas"); c.width = 300; c.height = 400; const g = c.getContext("2d");
				g.fillStyle = "#2b5d8a"; g.fillRect(0, 0, 300, 400); g.fillStyle = "#fff"; g.font = "bold 34px sans-serif"; g.fillText("cover.jpg", 60, 210);
				return { path: "/Users/you/Pictures/cover.jpg", data: c.toDataURL("image/jpeg") }; })());
			case "card_video_put": return new Promise((ok) => setTimeout(() => { (demo.vid = demo.vid || {})[args.name] = 3.1e6; ok(3.1e6); }, 400));
			case "card_video_remove": (demo.vid = demo.vid || {})[args.name] = 0; return Promise.resolve();
			case "art_forget": demo.kept = 0; return Promise.resolve();
			case "card_games": return Promise.resolve([
				["SFC", "SNES", "Super Metroid (Japan, USA).sfc", "Super Metroid (Japan, USA)", 3145728, 1, 1, 1734300000],
				["SFC", "SNES", "Chrono Trigger (USA).hive", "Chrono Trigger (USA)", 43e6, 1, 1, 1765800000],
				["PS1", "PlayStation", "Final Fantasy VII (USA).m3u", "Final Fantasy VII (USA)", 1.9e9, 4, 3, 1765900000],
				["PCE", "TurboGrafx-16", "Ys Book I & II (Japan).chd", "Ys Book I & II (Japan)", 380e6, 1, 1, 1765700000],
				["GB", "Game Boy", "Tetris (World).gb", "Tetris (World)", 32768, 1, 1, 1700000000],
				["N64", "Nintendo 64", "Super Mario 64 (USA).z64", "Super Mario 64 (USA)", 8388608, 1, 1, 1760000000],
				["SEGACD", "Sega CD", "Lunar - The Silver Star (USA).cue", "Lunar - The Silver Star (USA)", 612e6, 21, 1, 1765600000],
				["ARCADE", "Arcade", "mslugx.zip", "mslugx", 50e6, 1, 1, 1765000000],
				["PICO8", "PICO-8", "celeste.p8.png", "celeste", 32768, 1, 1, 1764000000],
				["SCUMMVM", "ScummVM", "Loom/loom.scummvm", "Loom", 9.4e6, 4, 1, 1763000000],
			].filter((r) => !(demo.deleted && demo.deleted.has(r[2]))).map((r) => demo.renamed && demo.renamed[r[2]] ? [r[0], r[1], demo.renamed[r[2]], demo.renamed[r[2]].replace(/\.[^.]*$/, ""), ...r.slice(4)] : r).map(([tag, folder, file, name, bytes, files, discs, added], i) => ({ tag, folder, file, name, path: "/Volumes/ZYPEROS/Roms/" + folder + "/" + file, bytes, files, discs, added,
				art: i % 3 === 2 ? null : 180000 + i * 41000, video: i < 2 ? 4.2e6 + i * 1e6 : null, saves: [2, 0, 5, 1, 0, 3, 0][i] || 0, favorite: i === 0 || i === 3,
				// a sheet naming files the card hasn't (cardprob.rs)
				missing: /\.cue$/.test(file) ? ["Lunar - The Silver Star (USA) (Track 14).bin", "Lunar - The Silver Star (USA) (Track 15).bin"].filter((n) => !(demo.added || new Set()).has(n)) : [] })));
			// the SD card's changes at Save to Card: each made
			case "card_apply_changes": return Promise.resolve(args.ops.map((o) => ({ what: o.op, done: true, error: null })));
			case "tags_write": case "card_make_m3u": return Promise.resolve(null);
			case "pick_missing_file": return Promise.resolve("/Users/you/Games/" + args.name.split("/").pop());
			case "card_add_missing": return new Promise((ok) => setTimeout(() => { (demo.added = demo.added || new Set()).add(args.name); ok(); }, 400));
			// What the card has: the games found on it, and 2 GB free
			// (?full for 200 MB)
			// (as main.rs: the look asked for, or it changed; a game not in it, refused)
			case "games_check": {
				if (!demo.lastScan || args.scan !== demo.scanId)
					return Promise.reject(demo.lastScan ? "The games found changed since this list was made. Look through your folders again." : "Look through your folders first.");
				const G = (p) => demo.lastScan.games[p.id];
				return Promise.resolve({
					refused: args.picks.map((p) => !G(p) ? "That game is not in the list anymore. Look through the folders again."
						: q.has("refuse") && G(p).tag === "GB" ? "Tetris (World) cannot be copied to that shelf." : null),
					onCard: args.picks.map((p) => !args.erased && !!G(p) && G(p).card !== "new"),
					there: args.picks.map((p) => G(p) && G(p).card !== "new" ? G(p).card_bytes || G(p).bytes : 0),
					madeThere: args.picks.map(() => false),
					bytes: args.picks.map((p) => { const g = G(p); return !g ? 0 : p.make === "same" ? g.bytes : estimateOf(g, p.make, p.preset); }),
					// (none for a card about to be erased, as main.rs has it)
					free: args.erased ? null : q.has("full") ? 2e8 : (state.cards.find((c) => c.id === args.card) || {}).free_bytes ?? 2e9 });
			}
			case "import_card_games": return Promise.resolve("/Users/you/Library/Caches/ZyperOS Installer/old-card/disk4-1/roms");
			case "import_card_av": return Promise.resolve("/Users/you/Library/Caches/ZyperOS Installer/old-card/disk4-1/" + args.dir);
			case "scan_games": return new Promise((resolve) => {
				let files = 0, done = 0;
				// What to bring: none on the first look (app.js, scanGames), the
				// covers and videos after, from games already read (main.rs)
				const m = args.media || { details: true, covers: true, videos: true };
				const any = m.details || m.covers || m.videos;
				if (any && demo.lastScan) files = 300, done = 10;
				const tick = () => {
					if (files < 300) {
						files += 37;
						emit("scanning", { look: args.look, stage: "looking", files });
						return setTimeout(tick, 120);
					}
					if (done < 10) {
						emit("scanning", { look: args.look, stage: "reading", done, total: 10, name: ["Tetris (World)", "Chrono Trigger (USA)", "Sonic CD (USA)"][done % 3], system: ["GB", "SNES", null][done % 3] });
						done += 1;
						return setTimeout(tick, 250);
					}
					if (any && demo.lastScan) {
						if (done < 22) {
							emit("scanning", { look: args.look, stage: "media", done: done - 10, total: 12, system: ["PCE", "SNES", "MD"][done % 3] });
							done += 1;
							return setTimeout(tick, 400);
						}
					} else {
						emit("scanning", { look: args.look, stage: "sorting", games: 10 });
						for (let k = 0; k < 10; k++) setTimeout(() => emit("scanning", { look: args.look, stage: "checking", done: k, total: 10, system: ["PCE", "SNES", "MD"][k % 3] }), 150 * k);
					}
					// What each can be made into (games.rs's makes, convert.rs's
					// info): Beehive's sizes for a .hive at each step, a .chd
					const hive = (fixed, hours) => Object.fromEntries(QUALITY.map((st, i) =>
						[st.id, Math.round(fixed + hours * 3600 * [6000, 10200, 12300, 16500, 23500, 32000, 111000][i])]));
					const EXT = { SFC: "sfc", PS1: "cue", SEGACD: "cue", N64: "7z", PSP: "iso", GB: "gb", PCE: "pce" };
					const g = (name, tag, bytes, extra = {}) => ({ name, tag, choices: tag ? [tag] : [], why: tag ? "by folder: " + SHELF_NAME[tag] : "",
						bytes, files: 1, discs: 1, card: q.has("again") && name.length % 5 ? "same" : "new", makes: { [tag]: ["same"] }, disc_names: [],
						path: "/Users/you/Games/" + (tag ? SHELF_NAME[tag] : "Misc") + "/" + name + "." + (extra.ext || EXT[tag] || "a26"),
						info: { makes: [], hive: {}, chd: 0, unpacked: 0, noFlac: false }, ...extra });
					const games = oldRoot(state.games.paths) ? oldScan(g, hive) : q.get("games") === "none" ? [] : [
						g("Chrono Trigger (USA)", "SFC", 4194304),
						g("Zelda no Densetsu (Japan)", "NES", 131000, { ext: "zip", why: "by folder: NES", needs: { NES: "NES-fds" } }),
						g("Super Metroid (Japan, USA)", "SFC", 3145728, { card: "same" }),
						g("Zelda - A Link to the Past (MSU-1)", "SFC", 1048576 * 312, { files: 64, why: "by extension: .sfc", msu: { kind: "MSU-1", tracks: 62 },
							makes: { SFC: ["same", "hive"] }, info: { makes: ["hive"], hive: hive(1.2e6, 1.6), chd: 0, unpacked: 0, noFlac: false } }),
						g("Final Fantasy VII (USA)", "PS1", 2101e6, { discs: 3, files: 6, why: "by reading the disc", needs: { PS1: "PS1-disc" },
							disc_names: ["Final Fantasy VII (USA) (Disc 1).cue", "Final Fantasy VII (USA) (Disc 2).cue", "Final Fantasy VII (USA) (Disc 3).cue"],
							makes: { PS1: ["same", "chd"] }, info: { makes: ["chd"], hive: {}, chd: 1366e6, unpacked: 0, noFlac: true } }),
						g("Castlevania - Symphony of the Night (USA)", "PS1", 734e6, { files: 3, why: "by reading the disc", card: "different", needs: { PS1: "PS1-disc" },
							makes: { PS1: ["same", "chd"] }, info: { makes: ["chd"], hive: {}, chd: 470e6, unpacked: 0, noFlac: true } }),
						g("Sonic CD (USA)", "SEGACD", 562e6, { files: 36, why: "by reading the disc", needs: { SEGACD: "SEGACD-disc" },
							makes: { SEGACD: ["same", "hive", "chd"] }, info: { makes: ["hive", "chd"], hive: hive(90e6, 0.75), chd: 330e6, unpacked: 0, noFlac: true } }),
						g("Super Mario 64 (USA)", "N64", 4.2e6, { why: "by folder: Nintendo 64", makes: { N64: ["zip"] },
							info: { makes: ["zip", "unpack"], hive: {}, chd: 0, unpacked: 8388608, noFlac: false } }),
						g("Daxter (USA)", "PSP", 1.1e9, { why: "by reading the disc", makes: { PSP: ["same", "chd"] },
							info: { makes: ["chd"], hive: {}, chd: 0.8e9, unpacked: 0, noFlac: true } }),
						g("Tetris (World)", "GB", 32768, { why: "by extension: .gb" }),
						g("Monkey Island", "SCUMMVM", 8.9e6, { files: 4, why: "by folder: a ScummVM game, copied whole", path: "/Users/you/Games/ScummVM/Monkey Island/monkey.scummvm" }),
						g("Bonk's Adventure (USA)", "PCE", 393216, { why: "by extension: .pce" }),
						g("Dracula X - Rondo of Blood (Japan)", "PCE", 612e6, { ext: "cue", files: 24, why: "by reading the disc", needs: { PCE: "PCE-disc" },
							makes: { PCE: ["same", "hive", "chd"] }, info: { makes: ["hive", "chd"], hive: hive(60e6, 0.9), chd: 380e6, unpacked: 0, noFlac: true } }),
						g("Sonic CD (USA)", "SEGACD", 410e6, { ext: "chd", path: "/Users/you/Games/Sega CD/chd/Sonic CD (USA).chd", why: "by reading the disc", needs: { SEGACD: "SEGACD-disc" } }),
						g("Pitfall!", null, 4096, { choices: ["A2600", "COLECO", "A5200", "VECTREX", "A7800", "MD"] }),
					];
					// an old card's Linux partition (import_card_games): its discs not read, their sizes made not known
					const old = (args.paths || []).find((p) => p.includes("/old-card/"));
					if (old) games.push(
						g("Final Fantasy IX (USA)", "PS1", 3.2e9, { discs: 4, files: 8, why: "by folder: psx", path: old + "/psx/Final Fantasy IX (USA) (Disc 1).cue",
							disc_names: [1, 2, 3, 4].map((d) => "Final Fantasy IX (USA) (Disc " + d + ").cue"),
							makes: { PS1: ["same", "chd"] }, info: { makes: ["chd"], hive: {}, chd: 0, unpacked: 0, noFlac: true, unknown: true } }),
						g("Lunar - The Silver Star (USA)", "SEGACD", 540e6, { files: 30, why: "by folder: segacd", path: old + "/segacd/Lunar - The Silver Star (USA).cue",
							makes: { SEGACD: ["same", "hive", "chd"] }, info: { makes: ["hive", "chd"], hive: {}, chd: 0, unpacked: 0, noFlac: true, unknown: true } }),
						g("Pokemon - Emerald Version (USA)", "GBA", 16777216, { why: "by folder: gba", path: old + "/gba/Pokemon - Emerald Version (USA).gba" }));
					games.forEach((x, id) => { x.id = id; });
					// EmulationStation lists beside the SNES and PlayStation
					// games (games.rs's media, esmedia.rs)
					const MEDIA = { SFC: 0, PS1: 1 };
					// (a NextUI card has none)
					const es = any && !oldRoot(state.games.paths);
					for (const x of games) if (es && x.tag in MEDIA)
						x.media = { list: MEDIA[x.tag], entry: true, covers: 180000 + x.id * 7000, videos: x.tag === "PS1" ? 6.2e6 : 3.1e6 };
					const lists = [
						{ dir: "/Users/you/Games/Super Nintendo", entries: 412, covers: 74e6, videos: 1.2e9 },
						{ dir: "/Users/you/Games/PlayStation", entries: 96, covers: 21e6, videos: 640e6 },
					];
					demo.lastScan = { games };
					demo.scanId = (demo.scanId || 0) + 1;
					if (!es) lists.length = 0;
					resolve({ id: demo.scanId, games, lists, looked: m, folders: (args.paths || []).filter((p) => !/\.[a-z0-9]{2,4}$/i.test(p)), bios_known: DEMO_BIOS, bios_on_card: demoBiosOnCard(), other: 12, cut: false, foreign: !q.has("foreign") ? [] : [{ dir: (args.paths || [])[0] + "/Commodore 64 - Games", system: "Commodore 64", files: 2291 }, { dir: (args.paths || [])[0] + "/Amiga ADF", system: "Amiga", files: 412 }], left_out: q.get("games") === "none" ? [] : [
						{ path: "/Users/you/Games/PlayStation/Broken.cue", why: "Broken.bin is missing" },
					] });
				};
				setTimeout(tick, 120);
			});
			// The release a Flash Drive's handheld takes: 1.1.2 on Stable,
			// 1.1.3-rc.2 on Test; ?offline for GitHub not answering
			case "handheld_release": return q.has("offline")
				? Promise.reject("Could not reach GitHub: no network")
				: new Promise((resolve) => setTimeout(() => resolve(args.test ? "1.1.3-rc.2" : "1.1.2"), 400));
			// ?fail=get for a download that fails before anything is
			// written, ?fail=write for a write that fails partway
			case "start": {
				stop = false;
				// (?blocked: macOS refuses the card the first time it is asked for)
				if (q.has("blocked") && !demo.unblocked) { demo.unblocked = true; return new Promise((r) => { r(); setTimeout(() => emit("finished", { ok: false, cancelled: false, message: "macOS is blocking the SD card. Nothing was written to the card." }), 900); }); }
				// The card's volumes unmounted while ZyperOS is written, mounted again if it isn't (device.rs)
				const wc = args.action === "fresh" && cards.find((x) => x.id === args.card), had = wc && wc.volume;
				// (the card's ids checked, as the write does, and new ones given it by a write: cards.rs, Card's key)
				const kc = cards.find((x) => x.id === args.card);
				if (args.key !== (kc.key || kc.id)) return Promise.reject("The card changed. Nothing was written.");
				if (args.action !== "games" && args.action !== "drive") kc.key = kc.id + "-" + Date.now();
				if (wc) { demo.writing = true; wc.volume = null; }
				const emit0 = emit, emit1 = (n, p) => {
					// (artwork downloaded beside the copy, artwork.rs: the run ends once it has, or is skipped)
					if (n === "finished" && demo.art && demo.art.done < demo.art.total) { demo.art.end = p.ok ? p : null; if (p.ok) return emit0("artwork-step", { ...demo.art, left: true }); demo.art.stop(); }
					if (n === "finished" && wc) { demo.writing = false; if (!p.ok) wc.volume = had; } emit0(n, p); };
				demo.art = null;
				if (args.artwork && args.media && args.media.downloadArt) {
					const a = demo.art = { done: 0, total: Math.max(1, args.games.length) };
					const end = () => { clearInterval(tick); demo.art = null; if (a.end) emit1("finished", a.end); };
					const tick = setInterval(() => { a.done++; emit0("artwork-step", { done: a.done, total: a.total, left: !!a.end }); if (a.done >= a.total) end(); }, +(q.get("slowart") || 500));
					a.stop = end;
				}
				let phase = 0, done = 0;
				const p8 = args.pico8 ? ["pico8", "pico8check"] : [];
				const closed = CLOSED[args.device] ? ["reading", "fetching"] : [];
				// (those compressed beside the write, Add games now, taken as they are)
				const made = args.action === "games" ? args.games.filter((p) => p.make !== "same" && !p.reuse && !p.bare && !(args.resume && demo.ahead && demo.ahead.has(p.id))) : [];
				// Add games now: the games compressed beside the write, as
				// main.rs's Ahead, one at a time until the send takes over
				if ((args.action === "fresh" || args.action === "update") && args.games && args.games.length) {
					demo.ahead = new Set();
					const toMake = args.games.filter((p) => p.make !== "same");
					let k = 0, d = 0;
					const ahead = () => {
						if (stop || k >= toMake.length || demo.aheadStop) return;
						if (demo.paused) return setTimeout(ahead, 120);
						const p = toMake[k], g = demo.lastScan.games[p.id], i = args.games.indexOf(p);
						if (d === 0) emit("games-step", { stage: "make", index: k, total: toMake.length, name: g.name, job: i });
						d = Math.min(1000, d + 20);
						emit("progress", { phase: "gamemake", done: k * 1000 + d, total: toMake.length * 1000 });
						if (d < 1000) return setTimeout(ahead, 120);
						emit("games-step", { stage: "sized", index: k, total: toMake.length, name: g.name, job: i, sizes: [g.bytes, Math.round(g.bytes * (p.make === "hive" ? 0.19 : 0.65))] });
						// its music to the player now, as main.rs's Ahead gives it
						if (p.make === "hive") emit("games-step", { stage: "made", index: k, total: toMake.length, name: g.name, job: i,
							music: { path: "/demo/" + p.id + ".hive", cover: null, tracks: [[2, 40], [3, 40], [4, 40]] } });
						demo.ahead.add(p.id);
						k++; d = 0;
						setTimeout(ahead, 120);
					};
					demo.aheadStop = false;
					setTimeout(ahead, 300);
				}
				if (args.action === "games") { demo.aheadStop = true; clearTimeout(demo.aheadTimer); demo.aheadTimer = 0; demo.aheadCur = null; }
				// Add games: compressing and copying at once, as main.rs's
				// add_games: the games as they are copied first, each made
				// one as it is ready; ?fail=full for a card that fills up
				if (args.action === "games" && (args.games.length || (args.audio || []).length)) {
					const G = (p) => demo.lastScan.games[p.id];
					const every = args.games, bareOnes = every.filter((p) => p.bare);
					args = { ...args, games: every.filter((p) => !p.bare) };	// (after them: main.rs copies those games' covers alone)
					const job = (p) => every.indexOf(p);
					const asIs = args.games.filter((p) => !made.includes(p));
					const ready = asIs.slice();
					// (one made ahead is on as made, and counted made, as main.rs's send counts it)
					const ahead = (p) => p.make !== "same" && args.resume && demo.ahead && demo.ahead.has(p.id);
					const est = (p) => made.includes(p) || ahead(p) ? G(p).bytes * (p.make === "hive" ? 0.19 : 0.65) : G(p).bytes;
					let total = args.games.reduce((a, p) => a + est(p), 0), copied = 0, sentN = 0, mk = 0, mkDone = 0;
					let cur = null, curAt = 0, makeOver = !made.length, copyOver = false, waiting = false;
					const bareTags = [...new Set(bareOnes.map((p) => p.tag))], doneTags = new Set();
					const sent = { audio: 0, failedAt: [], left: [], bare: [], audioThere: 0, audioFailed: [], copied: 0, alreadyThere: 0, bytes: 0, failed: [], stopped: false, cardRemoved: null, cardFull: null, made: args.games.filter(ahead).length,
						bios: (args.bios || []).map((b) => b.path.split("/").pop()), biosFailed: [], sourceBytes: 0,
						media: args.media && every.length ? { entries: args.media.details ? 4 : 0, covers: args.media.covers ? 4 : 0, videos: args.media.videos ? 4 : 0, failed: [] } : null };
					const end = () => {
						if (stop) {
							// (stopped: what is on the card stays, the rest named, as main.rs's send says it)
							const at = [cur, ...ready, ...made.slice(mk)].filter(Boolean).map(job);
							const left = [...new Set(at)].sort((a, b) => a - b), bare = !args.media ? [] : every.map((p, i) => i).filter((i) => !left.includes(i) && !doneTags.has(every[i].tag));
							emit("games-copied", { ...sent, media: null, stopped: true, left, bare });
							return emit1("finished", { ok: false, cancelled: true, message: "cancelled" });
						}
						if (args.migration && !demo.migDone) {
							// the old card's files, after the games (main.rs: migcopy::write)
							const n = args.migration.items.length;
							demo.migDone = true;
							for (let k = 1; k <= 10; k++) setTimeout(() => emit("progress", { phase: "migrating", done: Math.round(n * k / 10), total: n }), 200 * k);
							return setTimeout(() => { emit("migration-copied", { copied: n, backups: 2, left: [], favorites: 11, favoritesNone: [["NES", "Gone.nes"]] }); end(); }, 2200);
						}
						demo.migDone = false;
						emit("games-copied", sent);
						if (sent.cardFull || sent.cardRemoved) return emit1("finished", { ok: false, cancelled: false, message: "" });
						emit1("finished", { ok: true, cancelled: false, message: "" });
					};
					// After the games: the BIOS files, then audio and video
					const extras = () => {
						let biosSent = false, avAt = 0;
						const tick = () => {
							if (stop) return end();
							if ((args.bios || []).length && !biosSent) {
								biosSent = true;
								emit("games-step", { stage: "bios", index: 0, total: args.bios.length, name: "", job: null });
								return setTimeout(tick, 1200);
							}
							const av = args.audio || [];
							if (avAt <= av.length && av.length) {
								emit("games-step", { stage: "audio", index: avAt, total: av.length, name: avAt < av.length ? av[avAt].path.split("/").pop() : "", job: null });
								if (avAt < av.length) {
									const a = av[avAt];
									// (a film, a tenth at a time)
									const film = ((state.job || {}).audio || [])[avAt], big = film ? film.after : 0;
									if (big > 1e9 && (a.tenth || 0) < 10) { a.tenth = (a.tenth || 0) + 1; emit("progress", { phase: "avcopy", done: a.tenth / 10 * big, total: big }); return setTimeout(tick, 200); }
									sent.audio++;
									if (a.to || a.fit) { sent.audioMade = (sent.audioMade || 0) + 1; sent.audioBytesBefore = (sent.audioBytesBefore || 0) + 3e7; sent.audioBytesAfter = (sent.audioBytesAfter || 0) + 1e7; }
								}
								avAt++;
								return setTimeout(tick, 60);
							}
							end();
						};
						tick();
					};
					const makeTick = () => {
						if (stop || copyOver) return;
						if (demo.paused) return setTimeout(makeTick, 120);
						if (mkDone === 0) emit("games-step", { stage: "make", index: mk, total: made.length, name: G(made[mk]).name, job: job(made[mk]) });
						mkDone = Math.min(1000, mkDone + (/[?&]long/.test(location.search) ? 1.5 : 25));
						emit("progress", { phase: "gamemake", done: mk * 1000 + mkDone, total: made.length * 1000 });
						if (mkDone < 1000) return setTimeout(makeTick, 120);
						const p = made[mk], g = G(p), after = Math.round(est(p));
						emit("games-step", { stage: "sized", index: mk, total: made.length, name: g.name, job: job(p), sizes: [g.bytes, after] });
						if (p.make === "hive") emit("games-step", { stage: "made", index: mk, total: made.length, name: g.name, job: job(p),
							music: { path: "/demo/" + p.id + ".hive", cover: null, tracks: [[2, 40], [3, 40], [4, 40]] } });
						sent.made++;
						ready.push(p);
						mk++; mkDone = 0;
						if (mk < made.length) setTimeout(makeTick, 120); else makeOver = true;
					};
					let side = 0, tagNow = null;
					const copyTick = () => {
						if (stop) return end();
						if (demo.paused) return setTimeout(copyTick, 120);
						if (!cur) {
							// A system's covers and videos, a file at a time, once none of its games is still to copy (main.rs, system_media)
							if (tagNow && args.media && !ready.some((p) => p.tag === tagNow)) {
								if (demo.artAt == null) demo.artAt = 0;
								emit("games-step", { stage: "media", index: demo.artAt, total: 12, name: tagNow, job: null, of: [0, 1] });
								if (++demo.artAt > 12) { demo.artAt = null; doneTags.add(tagNow); tagNow = null; }
								return setTimeout(copyTick, 120);
							}
							if (!ready.length) {
								if (makeOver && args.media && bareTags.some((t) => !doneTags.has(t))) { tagNow = bareTags.find((t) => !doneTags.has(t)); return setTimeout(copyTick, 120); }
								if (makeOver) { copyOver = true; return extras(); }
								// The copy's spare time: the last game's covers and video, as main.rs's Side
								if (sentN && side < sentN) {
									const n = Math.floor(Date.now() / 256) % 3;
									emit("games-step", { stage: "side", index: n, total: 3, name: "Game " + sentN, job: null });
									if (n === 2) side = sentN;
									return setTimeout(copyTick, 300);
								}
								if (!cur && sentN && !waiting) { waiting = true; emit("games-step", { stage: "wait", index: 0, total: 0, name: "", job: null }); }
								return setTimeout(copyTick, 120);
							}
							waiting = false;
							cur = ready.shift(); curAt = 0; tagNow = cur.tag;
							// ?fail=some: one game not copied; ?fail=gone: the card taken out halfway, once each
							if (q.get("fail") === "some" && !demo.failed && sentN === Math.floor(args.games.length / 2)) {
								demo.failed = true; sentN++;
								sent.failed.push([G(cur).name, "The file could not be read: it may be damaged."]); sent.failedAt.push(job(cur));
								cur = null;
								return setTimeout(copyTick, 120);
							}
							if (q.get("fail") === "gone" && !demo.failed && sentN === Math.floor(args.games.length / 2)) {
								demo.failed = true; sent.media = null;
								sent.cardRemoved = args.games.filter((p) => p === cur || ready.includes(p) || (made.includes(p) && made.indexOf(p) >= mk)).map(job);
								copyOver = true;
								return end();
							}
							if (q.get("fail") === "full" && sentN === Math.floor(args.games.length / 2)) {
								sent.media = null;
								{ const c = cards.find((x) => x.id === args.card); if (c) c.free_bytes = 1.78e10; }
								sent.cardFull = args.games.filter((p) => p === cur || ready.includes(p) || (made.includes(p) && made.indexOf(p) >= mk)).map(job);
								copyOver = true;
								return end();
							}
							emit("games-step", { stage: "send", index: sentN++, total: args.games.length, name: G(cur).name, job: job(cur), bytes: Math.round(est(cur)) });
						}
						const b = Math.round(est(cur));
						const step = Math.max(1, total / (/[?&]long/.test(location.search) ? 25000 : 60));
						curAt = Math.min(b, curAt + step);
						emit("progress", { phase: "gamecopy", done: copied + curAt, total });
						if (curAt >= b) {
							copied += b; sent.copied++; sent.bytes += b; sent.sourceBytes += G(cur).bytes;
							cur = null;
						}
						setTimeout(copyTick, 120);
					};
					if (made.length) setTimeout(makeTick, 300);
					setTimeout(copyTick, 300);
					return Promise.resolve();
				}
				const phases = args.action === "games" ? (made.length ? ["gamemake"] : []).concat(["gamecopy"])
					: args.action === "drive" ? (CLOSED[args.device] ? ["fetching"] : []).concat(["downloading"])
					// (PortMaster's file only downloaded: copied with the games, after)
					: (args.portmaster ? ["pmdownload"] : []).concat(["verifying"], closed, p8,
						args.action === "fresh" ? ["seed", "writing"].concat(args.verify === false ? [] : ["checking"], ["formatting"])
						: ["writing"].concat(args.verify === false ? [] : ["checking"]));
				const fail = q.get("fail");
				const tick = () => {
					if (stop) return emit1("finished", { ok: false, cancelled: true, message: "cancelled" });
					if (fail === "get" && phase === 0 && done > 0)
						return emit1("finished", { ok: false, cancelled: false,
							message: "Could not download from GitHub: the connection was cut. Check the network and try again." });
					if (fail === "write" && phases[phase] === "writing" && done > 0)
						return emit1("finished", { ok: false, cancelled: false,
							message: "The card stopped answering while it was written (Input/output error). Try another reader or card." });
					// (Pause holds the write too, as main.rs's pause_point does)
					if (demo.paused && ["gamemake", "writing", "checking", "formatting", "seed"].includes(phases[phase])) return setTimeout(tick, 120);
					// PICO-8's two files, PortMaster's file, or the image's bytes
					const total = phases[phase].startsWith("pico8") ? 2 : phases[phase].startsWith("pm") ? 663978984 : 352321536;
					done = Math.min(total, done + (total === 2 ? 1 : total / (phases[phase] === "gamemake" ? 240 : phase === 0 ? 8 : 40)));
					// Add games: which game is being compressed or sent, for
					// the bees
					if (args.action === "games" && args.games.length) {
						const list = phases[phase] === "gamemake" ? made : args.games;
						const i = Math.min(list.length - 1, Math.floor(done / total * list.length));
						if (i !== demo.gameAt || phases[phase] !== demo.stageAt) {
							// The game before made into a .hive: its music
							const was = demo.stageAt === "gamemake" && demo.gameAt != null ? made[demo.gameAt] : null;
							if (was) emit("games-step", { stage: "sized", index: demo.gameAt, total: made.length, name: demo.lastScan.games[was.id].name,
								job: args.games.indexOf(was), sizes: [demo.lastScan.games[was.id].bytes, Math.round(demo.lastScan.games[was.id].bytes * (was.make === "hive" ? 0.19 : 0.65))] });
							if (was && was.make === "hive")
								emit("games-step", { stage: "made", index: demo.gameAt, total: made.length, name: demo.lastScan.games[was.id].name,
									job: args.games.indexOf(was), music: { path: "/demo/" + was.id + ".hive", cover: null,
										tracks: [[2, 40], [3, 40], [4, 40]] } });
							demo.gameAt = i; demo.stageAt = phases[phase];
							emit("games-step", { stage: phases[phase] === "gamemake" ? "make" : "send", index: i, total: list.length,
								name: demo.lastScan.games[list[i].id].name, job: args.games.indexOf(list[i]) });
						}
					}
					emit("progress", { phase: phases[phase], done, total });
					if (done >= total) { phase++; done = 0; }
					if (phase < phases.length) return setTimeout(tick, 120);
					if (args.action === "games" && args.migration && !demo.migDone) {
						// the old card's files, after the games (main.rs: migcopy::write)
						const n = args.migration.items.length;
						demo.migDone = true;
						for (let k = 1; k <= 10; k++) setTimeout(() => emit("progress", { phase: "migrating", done: Math.round(n * k / 10), total: n }), 200 * k);
						// (on past the last stage: the copy's end)
						return setTimeout(() => { emit("migration-copied", { copied: n, backups: 2, left: [], favorites: 11, favoritesNone: [["NES", "Gone.nes"]] }); phase--; done = Infinity; tick(); }, 2200);
					}
					demo.migDone = false;
					if (args.action === "games") {
						demo.gameAt = demo.stageAt = null;
						const skipped = args.games.filter((p) => demo.lastScan.games[p.id].card !== "new" && !p.overwrite).length;
						emit("games-copied", { copied: args.games.length - skipped, alreadyThere: skipped, bytes: 3e9, failed: [], failedAt: [], left: [],
							stopped: false, cardRemoved: null, made: made.length,
							bios: (args.bios || []).map((b) => b.path.split("/").pop()), biosFailed: [], sourceBytes: 4.6e9,
							media: args.media ? { entries: args.media.details ? 4 : 0, covers: args.media.covers ? 4 : 0, videos: args.media.videos ? 4 : 0, failed: [] } : null });
					}
					// Set up here (Add games now): the card stays in, as a Mac
					// leaves it after a write, its volumes unmounted; open_games
					// mounts its ZYPEROS, and then it reads as ZyperOS's
					if (args.action === "fresh") {
						const c = cards.find((x) => x.id === args.card);
						if (c) Object.assign(c, { device: args.device, os: null, version: null, name: "ZYPEROS", games: 0, songs: 0,
							books: 0, volume: null, started: true });
						return emit1("finished", { ok: true, cancelled: false, message: "" });
					}
					emit1("finished", { ok: true, cancelled: false, message: "" });
				};
				setTimeout(tick, 300);
				return Promise.resolve();
			}
			default: return Promise.resolve(null);
			}
		},
	};
	return demo.api;
}

const OLD_NAMES = { PS: ["Ape Escape", "Castlevania - Symphony of the Night", "Chrono Cross", "Crash Bandicoot", "Crash Team Racing", "Dino Crisis", "Driver", "Einhander", "Final Fantasy IX", "Final Fantasy Tactics", "Final Fantasy VII", "Final Fantasy VIII", "Gran Turismo 2", "Grandia", "Intelligent Qube", "Klonoa", "Legend of Mana", "Mega Man Legends", "Mega Man X4", "Metal Gear Solid", "MediEvil", "Oddworld - Abe's Oddysee", "PaRappa the Rapper", "Parasite Eve", "R4 - Ridge Racer Type 4", "Rayman", "Resident Evil 2", "Silent Hill", "Soul Reaver", "Spyro the Dragon", "Suikoden II", "Tekken 3", "Tomba!", "Tony Hawk's Pro Skater 2", "Vagrant Story", "Wipeout XL", "Xenogears"],
	SFC: ["ActRaiser", "Chrono Trigger", "Contra III", "Donkey Kong Country", "EarthBound", "F-Zero", "Final Fantasy VI", "Kirby Super Star", "Mega Man X", "Secret of Mana", "Star Fox", "Super Mario World", "Super Metroid", "Zelda - A Link to the Past"],
	GBA: ["Advance Wars", "Astro Boy", "Castlevania - Aria of Sorrow", "Fire Emblem", "Golden Sun", "Mario Kart - Super Circuit", "Metroid Fusion", "Metroid - Zero Mission", "Mother 3", "Wario Land 4", "WarioWare", "Zelda - The Minish Cap"],
	SEGACD: ["Lunar - Eternal Blue", "Lunar - The Silver Star", "Popful Mail", "Shining Force CD", "Snatcher", "Sonic CD"],
	MD: ["Comix Zone", "Contra - Hard Corps", "Ecco the Dolphin", "Golden Axe", "Gunstar Heroes", "Phantasy Star IV", "Ristar", "Shining Force II", "Sonic the Hedgehog 2", "Streets of Rage 2", "Vectorman"] };
function oldGame(shelf, i) {
	const t = (/\((\w+)\)$/.exec(shelf) || [])[1], r = ((i * 7919 + 13) % 101) / 100, l = OLD_NAMES[t] || [];
	return { name: l[i] || t + " Game " + (i + 1), bytes: Math.round(t === "PS" || t === "SEGACD" ? 2.6e8 + r * 4.4e8 : t === "N64" ? 8e6 + r * 3e7 : t === "GBA" ? 2e6 + r * 6e6 : 3e5 + r * 2.4e6) };
}
// where the sample card's files are: the card itself, or its backup on this computer, which holds the same ones
function oldRoot(paths) { for (const p of paths) { const m = /^(\/Volumes\/ROMS|\/Users\/you\/ZyperOS Backups\/[^/]+|\/Volumes\/Samsung T7\/Backups\/[^/]+)(?=\/|$)/.exec(p); if (m) return m[1]; } return null; }
function oldScan(g, hive) {
	const out = [];
	for (const [shelf, tag, n, ext] of [["Super Nintendo (SFC)", "SFC", 1188, "sfc"], ["Game Boy Advance (GBA)", "GBA", 1296, "gba"], ["PlayStation (PS)", "PS1", 37, "cue"], ["Sega Genesis (MD)", "MD", 154, "md"], ["Sega CD (SEGACD)", "SEGACD", 6, "cue"]])
		for (let i = 0; i < n; i++) { const o = oldGame(shelf, i); out.push(g(o.name, tag, o.bytes, { path: oldRoot(state.games.paths) + "/Roms/" + shelf + "/" + o.name + "." + ext,
			...(tag === "PS1" ? { needs: { PS1: "PS1-disc" }, makes: { PS1: ["same", "chd"] }, info: { makes: ["chd"], hive: {}, chd: Math.round(o.bytes * .63), unpacked: 0, noFlac: true } }
				: tag === "SEGACD" ? { needs: { SEGACD: "SEGACD-disc" }, makes: { SEGACD: ["same", "hive", "chd"] }, info: { makes: ["hive", "chd"], hive: hive(o.bytes * .12, .75), chd: Math.round(o.bytes * .63), unpacked: 0, noFlac: true } } : {}) })); }
	// ?there=200: that many on the ZyperOS card already, a few in another format
	const n = +new URLSearchParams(location.search).get("there") || 0, disc = out.filter((x) => x.tag === "SEGACD");
	for (const x of [...disc.slice(0, n > 5 ? 6 : 1), ...out].slice(0, n)) Object.assign(x, { card: "same", card_as: x.tag === "SEGACD" ? "chd" : null, card_bytes: x.bytes });
	return out;
}

for (const [dir, from] of [["Music", ["/Users/you/Music/Albums", "/Users/you/Music/Daft Punk - Around the World.mp3"]], ["Menu Music", ["/Users/you/Music/Kavinsky - Nightcall.mp3"]], ["Audiobooks", ["/Users/you/Audiobooks/Peter And The Wolf", "/Users/you/Audiobooks/The Hobbit.m4b"]], ["Videos", ["/Users/you/Videos/Planet Earth"]]])
	DEMO_AV_TREE["/Volumes/ROMS/" + dir] = from.flatMap((x) => DEMO_AV_TREE[x]).filter(([n]) => !/Portishead/.test(n));
