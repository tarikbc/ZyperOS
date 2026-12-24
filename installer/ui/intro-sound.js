// The opening scene's sound (intro.js): each thing that moves has its own, on the scene's own clock, so a slow frame never
// puts them out of step. Only with the sound effects on, and only while the audio runs: WebKit may hold it until a click
// or a key, and what has gone by then is left out, never played late.
(() => {
	const hz = (m) => 440 * 2 ** ((m - 69) / 12);
	// the installer's own soft blip (sfx.js), with a length and a loudness; [from, to] slides
	function note(ctx, m, len, v) {
		const at = ctx.currentTime + .005, o = ctx.createOscillator(), g = ctx.createGain(), lp = ctx.createBiquadFilter(), [a, b] = Array.isArray(m) ? m : [m, m];
		o.setPeriodicWave(ctx.createPeriodicWave(new Float32Array(4), new Float32Array([0, 1, .25, .08]))); lp.type = "lowpass"; lp.frequency.value = 3000; lp.Q.value = .5;
		o.frequency.setValueAtTime(hz(a), at); if (b !== a) o.frequency.exponentialRampToValueAtTime(hz(b), at + len);
		g.gain.setValueAtTime(.0001, at); g.gain.exponentialRampToValueAtTime(v, at + .012); g.gain.exponentialRampToValueAtTime(.0001, at + .012 + len * 1.4);
		o.connect(g).connect(lp).connect(ctx.destination); o.start(at); o.stop(at + .04 + len * 1.4);
	}
	// a held chord that swells and goes: the sunrise
	function swell(ctx, ms, len, v) {
		const at = ctx.currentTime;
		for (const m of ms) { const o = ctx.createOscillator(), g = ctx.createGain(); o.frequency.value = hz(m); g.gain.setValueAtTime(.0001, at); g.gain.linearRampToValueAtTime(v, at + len * .7); g.gain.linearRampToValueAtTime(.0001, at + len); o.connect(g).connect(ctx.destination); o.start(at); o.stop(at + len + .05); }
	}
	// air: the page flying in
	function air(ctx, len, v) {
		const at = ctx.currentTime, n = Math.round(ctx.sampleRate * len), b = ctx.createBuffer(1, n, ctx.sampleRate), d = b.getChannelData(0), s = ctx.createBufferSource(), q = ctx.createBiquadFilter(), g = ctx.createGain();
		for (let i = 0; i < n; i++) d[i] = Math.random() * 2 - 1;
		s.buffer = b; q.type = "bandpass"; q.Q.value = .8; q.frequency.setValueAtTime(400, at); q.frequency.exponentialRampToValueAtTime(2200, at + len);
		g.gain.setValueAtTime(.0001, at); g.gain.linearRampToValueAtTime(v, at + len * .4); g.gain.linearRampToValueAtTime(.0001, at + len); s.connect(q).connect(g).connect(ctx.destination); s.start(at);
	}
	const byTime = (a, b) => a[0] - b[0];
	// [when, what]: his name's 7 letters, the sunrise, him waking, the hop, the landing, the wink, the page, the 1
	const score = (T) => [
		...[69, 73, 76, 78, 81, 85, 88].map((m, i) => [T.word + i * .12, (c) => note(c, m, .12, .045)]),
		[T.dawn + .05, (c) => swell(c, [57, 64, 69], 1.9, .022)], [T.wake, (c) => note(c, [76, 83], .07, .05)], [T.hop, (c) => note(c, [57, 74], .3, .06)],
		[T.land, (c) => { note(c, [45, 33], .16, .12); for (const m of [57, 64, 69, 73, 76]) note(c, m, .75, .045); }],
		[T.wink, (c) => note(c, 93, .18, .035)], [T.out, (c) => air(c, .8, .05)], [T.one, (c) => { note(c, 81, .3, .05); note(c, 88, .5, .045); }],
	].sort(byTime);
	// each handheld popping out, and landing on the page
	const pops = (T, n) => Array.from({ length: n }, (_, i) => [[T.burst + i * .045, (c) => note(c, [64 + i * 2, 71 + i * 2], .04, .025)], [T.out + T.fly + i * .06, (c) => note(c, 76 + [0, 2, 5, 7, 9, 12][i % 6], .05, .03)]]).flat();
	let list = null, had = false;
	window.zIntroSound = (t, T, n) => {
		if (!list) list = score(T);
		if (!had && n) { had = true; list = [...list, ...pops(T, n)].sort(byTime); } // (counted once the scene has them, just before they come out)
		while (list.length && list[0][0] <= t) { const [at, go] = list.shift(); if (!settings.sfx || t - at > .1) continue; const c = musicAudio(); if (c.state === "running") go(c); }
	};
})();
