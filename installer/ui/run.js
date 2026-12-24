// Copying and Finish as one page: ZyperOS, the files, then the card ready, a numbered step each as
// Setup's. A step done rolls up to a line with what it came to; the last opens in place of the old finished page. Compressing
// and copying run at once, so they're one step; a New Install installs beside them, so then two are open. Anything not
// copied is said in red under its step, never rolled up. After setup.js.
(() => {
	const W = $("working"), F = $("finished"), still = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
	const mk = (k, ...kids) => {
		const x = { k, n: h("span", { class: "wf-n" }), t: h("span", { class: "wf-t" }), a: h("span", { class: "wf-a" }), ch: h("span", { class: "wf-ch", text: "Details" }), in: h("div", { class: "wf-in" }, ...kids), bad: h("div", { class: "rn-bad", role: "alert" }) };
		x.head = h("button", { type: "button", class: "wf-head", "data-rn": k, disabled: true }, x.n, x.t, x.a, x.ch);
		x.body = h("div", { class: "wf-body" }, x.in); x.bad.hidden = true;
		x.li = h("li", { class: "wf-step", "data-run": k }, h("div", { class: "wf-w" }, x.head, x.body, x.bad)); return x;
	};
	// (the old page's scene, bar and lines: whichever step is using them)
	const line = h("div", { id: "rn-line" }, $("steps"), $("scene-lane"), $("work-lane"), $("bar-fill").parentElement, $("phase"), $("detail"));
	const rec = h("p", { class: "rn-rec" }), os = mk("os", line, $("zy-lane")), files = mk("files", $("lanes"), rec), end = mk("end", F), X = [os, files, end];
	const ol = h("ol", { class: "wf", id: "rn" }, ...X.map((x) => x.li)); ol.style.setProperty("--spring", REF_SPRING);
	W.append(ol); if ($("bee-credit")) W.append($("bee-credit")); W.classList.add("rn"); F.classList.remove("screen", "center"); F.append(h("div", { class: "rn-acts" }, $("finished-rest"), $("finished-eject"), $("finished-back")), $("finished-log").parentElement);
	// (this page scrolls, so the scene keeps one height: fitting it here resized the boxes being watched within the frame, the browser's "ResizeObserver loop")
	sceneFit = () => { const h = SCENE_MAX + "px", l = $("scene-lane"); if ($("zy-lane").contains(l) && l.style.height !== h) l.style.height = h; };
	let R = null, open = false, T = 0;
	const hh = () => DEVICE[R.device] || "handheld";
	function begin() {
		const j = state.job || {}, i = state.install;
		if (!R || R.over) R = { os: null, files: false, over: null, rel: "" };
		const act = i ? "fresh" : ["fresh", "update", "drive"].includes(j.action) ? j.action : null;
		if (act) R.os = act; R.files = R.files || j.action === "games" || !!j.gamesNow && !j.skipped;
		R.device = j.device || i && i.device || state.device; R.rel = i && i.release || j.release || R.rel; if (act) R.verify = act !== "fresh" || !!(i ? i.verify : j.verify); open = false; rec.textContent = "";
	}
	const plain = (v) => String(v || "").replace(/^v/, "");
	function draw() {
		if (!R || state.screen === "main") return;
		const j = state.job || {}, i = state.install, fin = R.over, osDone = !!R.os && (fin ? fin.os : i ? i.how === "done" : j.action === "games"), osBad = !!R.os && !osDone && (i && i.how === "failed" || fin && !fin.ok), filesDone = R.files && !!fin && fin.ok, filesBad = R.files && !!fin && !fin.ok && !osBad;
		const making = !!(state.queue && state.queue.some((r) => r.make)) || R.made; R.made = making;
		// (compressing starts beside a New Install's write; copying alone waits for it, closed)
		const run = { os: !!R.os && !fin && !osDone, files: R.files && !fin && (osDone || !R.os || making && !!state.queue && !$("lanes").hidden), end: !!fin };
		const say = { os: (R.os === "update" ? "Update to ZyperOS" : R.os === "drive" ? "Copy the update" : "Install ZyperOS") + (plain(R.rel) ? " " + plain(R.rel) : ""), files: making ? "Compress and copy your files" : "Copy your files", end: fin ? $("finished-title").textContent : R.os === "drive" ? "Update your " + hh() : "Put the card in your " + hh() };
		const ans = { os: osDone ? R.os === "drive" ? "Copied" : (R.os === "update" ? "Updated" : "Installed") + (R.verify ? " · Verified" : "") : osBad ? (fin && fin.cancelled ? "Stopped" : "Failed") : "", files: filesDone ? fin.said : filesBad ? (fin.cancelled ? "Stopped" : "Not finished") : osBad && R.files ? "Not copied" : "", end: "" };
		// the shared scene and bar go to the step that's using them
		const at = run.files && !run.os ? files.in : os.in; if (line.parentElement !== at) at.prepend(line);
		line.hidden = !run.os && !run.files;
		let n = 0;
		for (const x of X) {
			const has = x.k === "os" ? !!R.os : x.k === "files" ? R.files : true, done = x.k === "os" ? osDone : x.k === "files" ? filesDone : !!fin && fin.ok, bad = x.k === "os" ? osBad : x.k === "files" ? filesBad || !!(fin && fin.bad.length) : !!fin && !fin.ok, see = x.k === "files" && !!fin && !!rec.textContent, on = run[x.k] || see && open;
			x.li.classList.toggle("wf-off", !has); x.li.inert = !has; if (has) { const t = bad ? "!" : done && x.k === "end" ? "\u2713" : String(n + 1); n++; if (x.n.textContent !== t) x.n.textContent = t; }
			x.li.classList.toggle("on", on); x.li.classList.toggle("done", done && !on || done && x.k === "end"); x.li.classList.toggle("rn-warn", bad); x.li.classList.toggle("can", see); x.head.disabled = !see; x.head.setAttribute("aria-expanded", String(on)); x.body.inert = !on;
			if (x.t.textContent !== say[x.k]) x.t.textContent = say[x.k]; if (x.a.textContent !== ans[x.k]) x.a.textContent = ans[x.k];
			x.ch.textContent = open ? "Hide" : "Details";
		}
		$("lanes").classList.toggle("rn-over", !!fin);
		// (two panels: one over the other, large; a third, ZyperOS's, is the large one over the two side by side; the user, 2026-12-22)
		tall(run.files && !run.os);
		const bad = fin ? fin.bad : []; files.bad.hidden = !bad.length;
		if (files.bad.dataset.n !== String(bad.length) + (fin ? fin.t : "")) { files.bad.dataset.n = String(bad.length) + (fin ? fin.t : ""); files.bad.replaceChildren(...(bad.length ? [h("b", { text: plural(bad.length, "file was not copied", "files were not copied") }), h("ul", {}, ...bad.slice(0, 5).map(([a, w]) => h("li", {}, h("span", { text: String(a).split("/").pop() }), h("small", { text: w }))), bad.length > 5 ? h("li", {}, h("small", { text: "and " + (bad.length - 5).toLocaleString() + " more" })) : "")] : [])); }
	}
	// from side by side to stacked as ZyperOS is done: each panel glides from where it was
	function tall(on) {
		const L = $("lanes"), two = !L.classList.contains("one"); if (!!R.over || L.classList.contains("rn-tall") === on) return;
		const ps = [$("lane-make"), $("lane-copy")], b = ps.map((p) => p.getBoundingClientRect()), hw = L.offsetHeight;
		L.classList.toggle("rn-tall", on); if (!two || L.hidden || still() || !hw) return;
		const t = { duration: 520, easing: REF_SPRING }, hn = L.offsetHeight;
		L.animate([{ height: hw + "px" }, { height: hn + "px" }], t);
		ps.forEach((p, i) => { const n = p.getBoundingClientRect(); if (!b[i].width || !n.width) return;
			p.animate([{ transform: `translate(${b[i].left - n.left}px, ${b[i].top - n.top}px) scale(${b[i].width / n.width})`, transformOrigin: "0 0" }, { transform: "none", transformOrigin: "0 0" }], t); });
	}
	files.head.addEventListener("click", () => { sfx("tap"); open = !open; draw(); });
	const fn = finish;
	finish = (f) => {
		const j = state.job || {}, s = state.games.copied, m = state.migrated, i = state.install, md = s && s.media;
		const osOn = !!(j.installed || j.updated || i && (i.over || i.how === "done") || j.action === "games" && R && R.os || f.ok && j.action !== "games");
		const over = { t: Date.now(), ok: !!f.ok, cancelled: !!f.cancelled, os: osOn, bad: [...(s && s.failed || []), ...(s && s.biosFailed || []), ...(s && s.audioFailed || []), ...(md && md.failed || [])],
			said: [s && s.copied ? gamesN(s.copied) : "", s && s.audio ? plural(s.audio, "audio or video file", "audio and video files") : "", m && m.copied ? plural(m.copied, "migrated file", "migrated files") : "", s && s.bytes ? size(s.bytes) : ""].filter(Boolean).join(" · ") || (s && s.alreadyThere ? "Already on the card" : "Copied") };
		const was = R; if (was) was.next = over;
		return fn(f);
	};
	const sh = show;
	show = (name) => {
		const from = state.screen;
		if (name === "working") begin();
		if (name === "finished" && R) {
			R.over = R.next || { ok: false, os: false, bad: [], said: "", t: Date.now() };
			// what was copied, under its step; what wasn't is in red there; the end says only what to do next
			const w = $("finished-what"), txt = w.textContent; w.hidden = R.files && R.over.ok;
			if (R.files && R.over.ok) rec.textContent = txt.split(/ (?=[\d,]+ games? could not be added: |Not copied|Copied without compressing: |No box art for )/)[0].trim();
		}
		const hs = X.map((x) => x.li.getBoundingClientRect().top);
		sh(name); W.hidden = name === "main"; clearInterval(T);
		if (name === "main") { if (R && R.over) R = null; return; }
		draw(); if (name === "working") { if (from === "main") W.scrollTop = 0; T = setInterval(draw, 200); }
		// (the footer goes: what's above stays where it is)
		if (name === "finished" && !still()) F.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 420, easing: "ease-out" });
		return hs;
	};
	const ip = installPanel; installPanel = (...a) => { const r = ip(...a); draw(); return r; };
})();
