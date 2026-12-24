// The end of a send that went well, in sound: the music faded out over two
// seconds, then a short "battle won" fanfare and Zyper's happy barks, all
// made here with Web Audio (no recording, no download): the barks from a
// pitched buzz and a breath of noise through a mouth-like filter, the tune an
// original one on two square-wave voices and a triangle bass, as an old
// console played it.
//
//   Ending.fade(ctx, gain, 2)                  the music's gain to silence
//   Ending.bark(ctx, out, at, style)           "happy" | "yip" | "woof"
//   Ending.fanfare(ctx, out, at, tune)         "quest" | "level"
//   Ending.play(ctx, out, {bark, tune, size, at})  the fanfare, then barks: its length
"use strict";

const Ending = (() => {
	// A note's frequency from its MIDI number (69 is A 440)
	const hz = (m) => 440 * Math.pow(2, (m - 69) / 12);

	// A short burst of white noise, made once a context
	const noises = new WeakMap();
	function noise(ctx) {
		let b = noises.get(ctx);
		if (!b) {
			b = ctx.createBuffer(1, ctx.sampleRate * 0.5, ctx.sampleRate);
			const d = b.getChannelData(0);
			for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
			noises.set(ctx, b);
		}
		return b;
	}

	// A soft clipping curve, for the voice's grit
	const grits = new WeakMap();
	function grit(ctx, amount) {
		let m = grits.get(ctx);
		if (!m) { m = {}; grits.set(ctx, m); }
		if (!m[amount]) {
			const c = new Float32Array(1024);
			for (let i = 0; i < c.length; i++) {
				const x = (i / (c.length - 1)) * 2 - 1;
				c[i] = Math.tanh(x * amount) / Math.tanh(amount);
			}
			m[amount] = c;
		}
		const w = ctx.createWaveShaper();
		w.curve = m[amount];
		return w;
	}

	// One bark at `at`, as a dog's is made: a rough voice (two slightly
	// apart buzzes, fluttering, a little gritty) and breath through it all,
	// shaped by the mouth's two resonances opening fast and closing slower.
	// `p` its pitch, `len` its length in seconds, `f1`/`f2` the mouth's
	// resonances, `rough` how throaty
	function arf(ctx, out, at, p, len, f1, f2, rough) {
		const env = ctx.createGain();
		env.gain.setValueAtTime(0.0001, at);
		env.gain.exponentialRampToValueAtTime(1, at + 0.006);
		env.gain.exponentialRampToValueAtTime(0.5, at + len * 0.3);
		env.gain.exponentialRampToValueAtTime(0.0001, at + len);
		// the voice: pitch jumps up at the start and falls away
		const voice = ctx.createGain();
		voice.gain.value = 0.5;
		for (const detune of [-18, 14]) {
			const o = ctx.createOscillator();
			o.type = "sawtooth";
			o.detune.value = detune;
			o.frequency.setValueAtTime(p * 0.9, at);
			o.frequency.exponentialRampToValueAtTime(p * 1.3, at + len * 0.12);
			o.frequency.exponentialRampToValueAtTime(p * 0.62, at + len);
			o.connect(voice);
			o.start(at);
			o.stop(at + len + 0.03);
		}
		// the throat's flutter: the voice's loudness shaken 50-70 times a second
		const flutter = ctx.createOscillator();
		flutter.frequency.value = 52 + rough * 18;
		const depth = ctx.createGain();
		depth.gain.value = 0.35 * rough;
		const shaken = ctx.createGain();
		shaken.gain.value = 1;
		flutter.connect(depth).connect(shaken.gain);
		flutter.start(at);
		flutter.stop(at + len + 0.03);
		voice.connect(shaken);
		// breath, all through the bark, loudest at its start
		const breath = ctx.createBufferSource();
		breath.buffer = noise(ctx);
		breath.playbackRate.value = 0.9 + Math.random() * 0.2;
		const air = ctx.createGain();
		air.gain.setValueAtTime(0.0001, at);
		air.gain.exponentialRampToValueAtTime(0.9, at + 0.005);
		air.gain.exponentialRampToValueAtTime(0.25, at + 0.05);
		air.gain.exponentialRampToValueAtTime(0.0001, at + len);
		breath.connect(air);
		breath.start(at);
		breath.stop(at + len + 0.03);
		// voice and breath together, made a little gritty
		const mix = ctx.createGain();
		shaken.connect(mix);
		air.connect(mix);
		const rasp = grit(ctx, 1 + rough * 3);
		mix.connect(rasp);
		// the mouth: two resonances, opening fast, closing slower
		const mouth = ctx.createGain();
		for (const [f, q, g] of [[f1, 4, 1], [f2, 6, 0.55]]) {
			const bp = ctx.createBiquadFilter();
			bp.type = "bandpass";
			bp.Q.value = q;
			bp.frequency.setValueAtTime(f * 0.55, at);
			bp.frequency.exponentialRampToValueAtTime(f, at + len * 0.18);
			bp.frequency.exponentialRampToValueAtTime(f * 0.6, at + len);
			const lvl = ctx.createGain();
			lvl.gain.value = g * 2.2;
			rasp.connect(bp).connect(lvl).connect(mouth);
		}
		// and its body: the low end of the chest
		const chest = ctx.createBiquadFilter();
		chest.type = "lowpass";
		chest.frequency.value = p * 2.5;
		const body = ctx.createGain();
		body.gain.value = 0.35;
		rasp.connect(chest).connect(body).connect(mouth);
		mouth.connect(env).connect(out);
	}

	// Zyper's barks: three ways of being happy. Each a list of [when, pitch,
	// length]; the length of the whole
	const BARKS = {
		// a medium dog, glad: "arf, arf, ARF!"
		happy: { gain: 0.4, f1: 750, f2: 1700, rough: 0.6, out: [[0, 380, 0.17], [0.24, 420, 0.16], [0.55, 400, 0.24]] },
		// a small dog, excited: quick and high
		yip: { gain: 0.36, f1: 1100, f2: 2500, rough: 0.35, out: [[0, 640, 0.1], [0.14, 690, 0.1], [0.28, 720, 0.1], [0.5, 680, 0.14]] },
		// a big dog: two deep, throaty woofs
		woof: { gain: 0.75, f1: 520, f2: 1150, rough: 1, out: [[0, 210, 0.28], [0.42, 190, 0.32]] },
	};
	// `size`: the dog's size, 1 as written; under 1 a bigger dog (lower voice
	// and mouth, longer barks), over 1 a smaller one
	function bark(ctx, out, at, style = "happy", size = 1) {
		const b0 = BARKS[style] || BARKS.happy;
		const b = { ...b0, f1: b0.f1 * Math.sqrt(size), f2: b0.f2 * Math.sqrt(size),
			out: b0.out.map(([t, p, len]) => [t / Math.sqrt(size), p * size, len / Math.sqrt(size)]) };
		const level = ctx.createGain();
		level.gain.value = b.gain;
		level.connect(out);
		for (const [t, p, len] of b.out) arf(ctx, level, at + t, p, len, b.f1, b.f2, b.rough);
		const last = b.out[b.out.length - 1];
		return last[0] + last[2];
	}

	// One chiptune note: a square (or triangle) at `m` from `at` for `len`,
	// with a quick attack and a short tail, `vol` loud
	function note(ctx, out, at, m, len, type, vol, duty, slide = 0, wobble = 0) {
		const o = ctx.createOscillator();
		if (type === "pulse" && ctx.createPeriodicWave) {
			// a 25% pulse, the bright lead of an old console
			const n = 32, re = new Float32Array(n), im = new Float32Array(n);
			for (let k = 1; k < n; k++) im[k] = (2 / (k * Math.PI)) * Math.sin(k * Math.PI * duty);
			o.setPeriodicWave(ctx.createPeriodicWave(re, im));
		} else o.type = type === "pulse" ? "square" : type;
		o.frequency.setValueAtTime(hz(m), at);
		// a slide of `slide` semitones over the note's second half
		if (slide) {
			o.frequency.setValueAtTime(hz(m), at + len * 0.4);
			o.frequency.exponentialRampToValueAtTime(hz(m + slide), at + len);
		}
		// a sad wobble, six times a second, `wobble` semitones deep
		if (wobble) {
			const lfo = ctx.createOscillator(), d = ctx.createGain();
			lfo.frequency.value = 6;
			d.gain.value = hz(m) * (Math.pow(2, wobble / 12) - 1);
			lfo.connect(d).connect(o.frequency);
			lfo.start(at + len * 0.25);
			lfo.stop(at + len + 0.02);
		}
		const g = ctx.createGain();
		g.gain.setValueAtTime(0.0001, at);
		g.gain.exponentialRampToValueAtTime(vol, at + 0.008);
		g.gain.setValueAtTime(vol, at + Math.max(0.01, len - 0.04));
		g.gain.exponentialRampToValueAtTime(0.0001, at + len);
		o.connect(g).connect(out);
		o.start(at);
		o.stop(at + len + 0.02);
	}

	// A drum: a snap of noise
	function snare(ctx, out, at, vol) {
		const s = ctx.createBufferSource();
		s.buffer = noise(ctx);
		const f = ctx.createBiquadFilter();
		f.type = "highpass";
		f.frequency.value = 1200;
		const g = ctx.createGain();
		g.gain.setValueAtTime(vol, at);
		g.gain.exponentialRampToValueAtTime(0.0001, at + 0.12);
		s.connect(f).connect(g).connect(out);
		s.start(at);
		s.stop(at + 0.15);
	}

	// The tunes, written for ZyperOS: each a tempo (a beat's seconds) and
	// its voices as [beat, MIDI note, beats long]; drums as beats
	const TUNES = {
		// Up a C major arpeggio, a held high G, a turn, and home on a bright
		// C chord
		quest: {
			beat: 0.11,
			lead: [[0, 67, 1], [1, 72, 1], [2, 76, 1], [3, 79, 3], [6, 77, 1], [7, 79, 1], [8, 81, 2], [10, 79, 1], [11, 84, 6]],
			harm: [[0, 60, 1], [1, 64, 1], [2, 67, 1], [3, 71, 3], [6, 72, 1], [7, 74, 1], [8, 77, 2], [10, 76, 1], [11, 79, 6]],
			bass: [[0, 48, 3], [3, 43, 3], [6, 53, 2], [8, 50, 3], [11, 48, 6]],
			drums: [0, 3, 6, 8, 11],
		},
		// Two quick rising runs and a jump to a held F chord, a level-clear
		// shout
		level: {
			beat: 0.1,
			lead: [[0, 65, 0.5], [0.5, 69, 0.5], [1, 72, 0.5], [1.5, 77, 1.5], [3, 76, 0.5], [3.5, 77, 0.5], [4, 79, 0.5], [4.5, 81, 1.5], [6, 84, 1], [7, 81, 1], [8, 89, 6]],
			harm: [[0, 60, 0.5], [0.5, 65, 0.5], [1, 69, 0.5], [1.5, 72, 1.5], [3, 72, 0.5], [3.5, 74, 0.5], [4, 76, 0.5], [4.5, 77, 1.5], [6, 81, 1], [7, 77, 1], [8, 84, 6]],
			bass: [[0, 41, 1.5], [1.5, 41, 1.5], [3, 43, 1.5], [4.5, 45, 1.5], [6, 46, 2], [8, 41, 6]],
			drums: [0, 1.5, 3, 4.5, 6, 7, 8],
		},
	};
	// When it went wrong: down by halves of a minor scale, slowing, onto a
	// low note that wobbles and sags (the last two numbers of a note: its
	// slide in semitones, its wobble)
	TUNES.lose = {
		beat: 0.15,
		lead: [[0, 72, 1], [1, 70, 1], [2, 67, 1.2], [3.2, 63, 1.4], [4.6, 62, 4, -3, 0.35]],
		harm: [[0, 67, 1], [1, 65, 1], [2, 63, 1.2], [3.2, 60, 1.4], [4.6, 55, 4, -3, 0.35]],
		bass: [[0, 48, 2], [2, 44, 1.2], [3.2, 43, 1.4], [4.6, 36, 4, -2]],
		drums: [0, 4.6],
	};

	function fanfare(ctx, out, at, tune = "quest") {
		const t = TUNES[tune] || TUNES.quest;
		const b = t.beat;
		for (const [s, m, l, sl, wb] of t.lead) note(ctx, out, at + s * b, m, l * b, "pulse", 0.11, 0.25, sl, wb);
		for (const [s, m, l, sl, wb] of t.harm) note(ctx, out, at + s * b, m, l * b, "pulse", 0.06, 0.5, sl, wb);
		for (const [s, m, l, sl] of t.bass) note(ctx, out, at + s * b, m, l * b, "triangle", 0.22, 0, sl);
		for (const s of t.drums) snare(ctx, out, at + s * b, 0.12);
		return Math.max(...[...t.lead, ...t.bass].map(([s, , l]) => s + l)) * b;
	}

	// A sad dog's whine at `at`: a thin nasal voice rising a little and
	// sagging, wavering; `p` its pitch, `len` its length
	function whine(ctx, out, at, p, len) {
		const env = ctx.createGain();
		env.gain.setValueAtTime(0.0001, at);
		env.gain.exponentialRampToValueAtTime(0.8, at + len * 0.15);
		env.gain.setValueAtTime(0.8, at + len * 0.6);
		env.gain.exponentialRampToValueAtTime(0.0001, at + len);
		const o = ctx.createOscillator();
		o.type = "sawtooth";
		o.frequency.setValueAtTime(p, at);
		o.frequency.exponentialRampToValueAtTime(p * 1.12, at + len * 0.3);
		o.frequency.exponentialRampToValueAtTime(p * 0.72, at + len);
		const lfo = ctx.createOscillator(), d = ctx.createGain();
		lfo.frequency.value = 7;
		d.gain.value = p * 0.03;
		lfo.connect(d).connect(o.frequency);
		const nose = ctx.createBiquadFilter();
		nose.type = "bandpass";
		nose.frequency.value = p * 2.2;
		nose.Q.value = 5;
		const soft = ctx.createBiquadFilter();
		soft.type = "lowpass";
		soft.frequency.value = p * 4;
		o.connect(nose).connect(soft).connect(env).connect(out);
		const breath = ctx.createBufferSource();
		breath.buffer = noise(ctx);
		const air = ctx.createBiquadFilter();
		air.type = "bandpass";
		air.frequency.value = p * 3;
		air.Q.value = 2;
		const ag = ctx.createGain();
		ag.gain.value = 0.12;
		breath.connect(air).connect(ag).connect(env);
		for (const n of [o, lfo, breath]) { n.start(at); n.stop(at + len + 0.02); }
	}
	// Zyper sad: two whines, the second longer and lower; the length
	function whimper(ctx, out, at, size = 1) {
		const level = ctx.createGain();
		level.gain.value = 0.9;
		level.connect(out);
		const p = 620 * size;
		whine(ctx, level, at, p, 0.45);
		whine(ctx, level, at + 0.6, p * 0.9, 0.9);
		return 1.5;
	}

	// A low bell's "dong": a few out-of-tune partials, the high ones dying
	// first; the length
	function dong(ctx, out, at) {
		const f = hz(43);
		for (const [r, v, d] of [[0.5, 0.35, 3], [1, 0.5, 2.6], [1.19, 0.2, 2], [1.56, 0.18, 1.6], [2, 0.16, 1.3], [2.74, 0.1, 0.9], [3.76, 0.06, 0.6]]) {
			const o = ctx.createOscillator();
			o.frequency.value = f * r * 2;
			const g = ctx.createGain();
			g.gain.setValueAtTime(0.0001, at);
			g.gain.exponentialRampToValueAtTime(v * 0.5, at + 0.005);
			g.gain.exponentialRampToValueAtTime(0.0001, at + d);
			o.connect(g).connect(out);
			o.start(at);
			o.stop(at + d + 0.02);
		}
		return 3;
	}

	// When a write failed: the losing tune, then `after` ("whimper", "dong"
	// or "both"), from `at`: how long it all takes
	function sad(ctx, out, { after = "whimper", size = 1, at = ctx.currentTime + 0.05 } = {}) {
		const next = at + fanfare(ctx, out, at, "lose") + 0.15;
		// "both": the bell, and the whimper as it rings
		if (after === "both") return next - ctx.currentTime + Math.max(dong(ctx, out, next), 0.9 + whimper(ctx, out, next + 0.9, size));
		const len = after === "dong" ? dong(ctx, out, next) : whimper(ctx, out, next, size);
		return next - ctx.currentTime + len;
	}

	// The music's gain to silence over `secs`, from where it is
	function fade(ctx, gain, secs = 2) {
		const now = ctx.currentTime;
		gain.gain.cancelScheduledValues(now);
		gain.gain.setValueAtTime(Math.max(0.0001, gain.gain.value), now);
		gain.gain.exponentialRampToValueAtTime(0.0001, now + secs);
	}

	// The fanfare, a breath, then Zyper's barks, from now: how long it all takes
	function play(ctx, out, { bark: style = "happy", tune = "quest", size = 1, at = ctx.currentTime + 0.05 } = {}) {
		const barkAt = at + fanfare(ctx, out, at, tune) + 0.2;
		return barkAt - ctx.currentTime + bark(ctx, out, barkAt, style, size);
	}

	return { fade, bark, fanfare, play, whimper, dong, sad, BARKS: Object.keys(BARKS), TUNES: Object.keys(TUNES) };
})();
