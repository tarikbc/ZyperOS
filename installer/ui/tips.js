// ---- A tooltip for every control (the user, 2026-12-21: "everything in the app needs to be explained"). Each control
// with none of its own gets one here, by what it is; one the app gives itself (data-tip, or a title) is left as it is.
// Said as what the control does, in a few plain words
(() => {
	const name = (e) => (e.getAttribute("aria-label") || "").replace(/^(Add|Copy|Download|Change) /, "");
	const TIPS = [
		// the header and the footer
		["#help-btn", "What this page asks, step by step, and the pages still ahead"],
		// Handheld
		["#restore-last-go", "Brings back your last session: its handheld, games and settings"],
		["#restore-kept-delete", "Deletes the games compressed in earlier sessions, freeing space on this computer"],
		["#su-mig-b", (e) => e.textContent === "Turn Off" ? "Goes back to setting up one card" : "Copies your games, saves and settings from another system's card, or a card backup"],
		["#su-motor-b", (e) => e.textContent === "Turn Off" ? "Sets up the handheld without a rumble motor" : "Asks again whether a rumble motor was added"],
		[".picks > .pick", (e) => "Installs ZyperOS for the " + (e.querySelector(".pick-name > b")?.textContent || "handheld").trim()],
		// Card and What to do
		["#cards > .card-row", "The card ZyperOS and your files are written to"],
		["[data-group=action] .tile", (e) => { const w = e.querySelector(":scope > b + span"); return w ? w.textContent.trim() : ""; }],
		// Add Files, Easy
		[".go[data-sx-add]", "Choose folders on this computer with your games, music and videos. They're sorted for you."],
		["button[data-sx-add]:not(.go)", "Choose single files on this computer to add"],
		["[data-mk-add].go", "Choose folders on this computer with your files"],
		["button[data-mk-add]:not(.go)", "Choose single files on this computer to add"],
		["#basic-art", "Covers for your games, from a free box art library, downloaded as they're copied"],
		// Add Files, Advanced: the lists
		['input[aria-label^="Add every "], input[aria-label^="Add all of "]', "Selects or clears everything in this group"],
		['input[data-av-itick], input[data-av-tick], .gt input[type=checkbox][aria-label^="Add "]', "Selected ones are copied to the card"],
		['[aria-label^="Show the discs of "]', "Shows each disc of this game"],
		["#games-left-title", "Files found that cannot be copied, and why"],
		['input[aria-label^="Copy "]', "Selected ones are copied to the card's Bios folder"],
		['button', (e) => /^Find…$/.test(e.textContent.trim()) ? "Looks for this BIOS file on this computer" : ""],
		['input[aria-label^="Download "]', (e) => "Downloads the missing " + name(e).toLowerCase()],
		["#mk-art-sw, #mk-pst-sw", "Copies these to the card"],
		["#mk-mgo", "Downloads the missing artwork now"],
		["#mk-mcgo", "Some games matched more than one entry: choose the right ones"],
		['button', (e) => /^Which files\?$/.test(e.textContent.trim()) ? "Shows the files found in each folder" : /^Why\?$/.test(e.textContent.trim()) ? "Shows why these cannot be copied" : /^Add BIOS files…$/.test(e.textContent.trim()) ? "Choose the BIOS files some systems need to start games" : ""],
		// Compression Settings
		[".src-row > .src-btn", (e) => "Shows the settings for " + e.textContent.replace(/[−+].*$/, "").replace("▾", "").trim()],
		["#compress-sw", "Compresses games so more fit on the card"],
		[".mk-fi", "What each format is, and where it plays"],
		['select[aria-label^="What to make of "]', "The format this game is compressed to"],
		["#keep-no", "Deletes the compressed copies once they're on the card"],
		["#keep-yes", "Keeps the compressed copies in a folder, so the next card is faster"],
		["#keep-pick", "Chooses the folder they're kept in"],
		["#reuse-kept", "Uses games compressed before and kept in the folder, rather than compressing them again"],
		// Review
		['#summary button[data-goto]', (e) => "Goes back to change it"],
		['#summary button[data-menu]', "Chooses another setting"],
		// Finished
		["#finished-eject", "Ejects the card, so it can come out safely"],
		["#finished-back", (e) => e.textContent.trim() === "Done" ? "Starts again, for another card" : "Goes back to try again"],
		["#finished-rest", "Copies the games that were not copied"],
	];
	let k = 0;
	function apply() {
		k = 0;
		for (const [sel, tip] of TIPS) for (const e of document.querySelectorAll(sel)) {
			// (the app's own tip wins; ours is marked, so it's ours to change)
			// (the app's own tip wins: ours is the one whose words we put there)
			if ((e.dataset.tip && e.dataset.tip !== e.dataset.tipOwn) || e.title) continue;
			const t = typeof tip === "function" ? tip(e) : tip;
			if (!t) continue;
			if (e.dataset.tip !== t) { e.dataset.tip = t; e.dataset.tipOwn = t; }
		}
	}
	apply();
	new MutationObserver(() => { if (!k) k = requestAnimationFrame(apply); }).observe(document.body, { subtree: true, childList: true });
})();
