// Zyper in the background of the bees' scenes (the compressing and the
// copying, beehive/bee-scene.js and send-scene.js), being a goofy good boy
// while the bees do their work: zoomies with a skid, bunny hops, Super Zyper
// flights, digging a hole and filling it in again, a pounce. Drawn with his
// own poses (zyper/*.svg, tools/installer-zyper.py), smaller, on the far
// ground. A game finished: a victory flight. Compressing paused: he naps.
//
//   const z = new Frolic(sceneBox);   z.start()   z.stop()
//   z.cheer()   a game done            z.nap(true|false)   paused or not
"use strict";

// His walking or running picture once he has covered `cells` of ground (a cell: one of his pictures' own): a walk's step
// is 12 cells in 12 pictures, a gallop's 26.1 in 8 (src/zyperbody.c). null: a pose that doesn't travel, or creeps
function zyStep(pose, cells) {
	if (/^(run|pose-runcarry|dash-\w+)$/.test(pose)) return Math.floor(Math.abs(cells) / 26.1 * 8) % 8;
	return /^(walk|prance|sniff|carry-\w+)$/.test(pose) ? Math.floor(Math.abs(cells)) % 12 : null;
}

class Frolic {
	constructor(box) {
		this.box = box;
		this.run = 0;            // which run of the routine is current: a stop ends the one before
		this.cheers = 0;
		this.napping = false;
		this.reduce = window.matchMedia ? matchMedia("(prefers-reduced-motion: reduce)") : { matches: false };
		const el = (cls, tag = "span") => { const e = document.createElement(tag); e.className = cls; e.setAttribute("aria-hidden", "true"); box.append(e); return e; };
		this.hole = el("fz-hole");
		this.pile = el("fz-pile");
		this.dust = el("fz-dust");
		this.zz = el("fz-zz");
		this.zz.innerHTML = "<i>z</i><i>z</i><i>z</i>";
		this.img = el("fz", "img");
		this.img.alt = "";
		// Every frame loaded once, so a frame change never waits on a file
		this.frames = {};
		for (const [pose, n] of Object.entries(Frolic.FRAMES))
			this.frames[pose] = Array.from({ length: n }, (_, i) => { const im = new Image(); im.src = "zyper/" + pose + "-" + i + ".svg"; return im.src; });
		this.x = 40; this.y = 0; this.dir = 1;
	}

	// His box, in px, and a picture cell's size in px (his pictures are
	// 48 x 42 cells): the scene's height sets his
	get w() { return Math.round(this.box.clientHeight * 0.47); }
	get h() { return Math.round(this.w * 42 / 48); }
	get cell() { return this.w / 48; }
	get room() { return Math.max(0, this.box.clientWidth - this.w); }

	start() {
		const me = ++this.run;
		this.img.hidden = false;
		this.loop(me);
	}

	stop() {
		this.run++;
		this.img.hidden = true;
		this.hole.style.display = this.pile.style.display = this.zz.style.display = "none";
	}

	cheer() { this.cheers++; }
	nap(on) { this.napping = on; }

	// ---- drawing --------------------------------------------------------

	put(pose, f) {
		if (this.lx !== undefined) this.gone = (this.gone || 0) + Math.abs(this.x - this.lx) / this.cell;
		this.lx = this.x;
		const st = pose === "sniff" ? null : zyStep(pose, this.gone || 0); if (st !== null) f = st;
		const list = this.frames[pose];
		const src = list[((f % list.length) + list.length) % list.length];
		if (this.img.getAttribute("src") !== src) this.img.setAttribute("src", src);
		const s = this.img.style;
		s.width = this.w + "px"; s.height = this.h + "px";
		s.left = Math.round(this.x) + "px";
		s.bottom = Math.round(Frolic.GROUND + this.y) + "px";
		this.img.classList.toggle("flip", this.dir < 0);
	}

	// A puff of dust at x (px from the left), on the ground
	puff(x) {
		const p = this.dust.cloneNode();
		p.style.left = Math.round(x) + "px";
		p.style.bottom = Frolic.GROUND + "px";
		p.style.display = "block";
		this.box.append(p);
		setTimeout(() => p.remove(), 600);
	}

	// The hole, `size` 0..1 of its whole, its middle at x; and the pile of
	// earth beside it, drawn in cells twice his picture's
	drawHole(x, size) {
		const u = this.cell * 2, s = this.hole.style;
		if (size <= 0.02) { s.display = "none"; return; }
		const wu = Math.max(2, Math.round(9 * size)), hu = Math.max(1, Math.round(2.4 * size));
		s.display = "block";
		s.width = wu * u + "px"; s.height = hu * u + "px";
		s.left = Math.round(x - wu * u / 2) + "px"; s.bottom = (Frolic.GROUND - hu * u * 0.55) + "px";
	}

	drawPile(x, size) {
		const u = this.cell * 2, s = this.pile.style;
		if (size <= 0.02) { s.display = "none"; return; }
		const wu = Math.max(2, Math.round(10 * size)), hu = Math.max(1, Math.round(5 * size));
		s.display = "block";
		s.width = wu * u + "px"; s.height = hu * u + "px";
		s.left = Math.round(x - wu * u / 2) + "px"; s.bottom = Frolic.GROUND + "px";
		// rounder as it grows: its top cells in from its sides
		s.borderRadius = (hu * u * 0.9) + "px " + (hu * u * 0.9) + "px " + u + "px " + u + "px";
	}

	// ---- the routine ----------------------------------------------------

	async wait(ms, me) {
		await new Promise((r) => setTimeout(r, ms));
		// Hidden window or scene: wait for it, the routine where it was
		while (me === this.run && (document.hidden || !this.box.offsetParent))
			await new Promise((r) => setTimeout(r, 400));
		return me === this.run;
	}

	async loop(me) {
		if (this.reduce.matches) { this.img.hidden = true; return; }
		this.x = Math.min(this.room, 40 + Math.random() * 60);
		const bits = [this.zoomies, this.hops, this.flight, this.digFill, this.pounce, this.zoomies, this.flight];
		let last = null;
		while (me === this.run) {
			if (this.napping) { if (!(await this.napTime(me))) return; continue; }
			if (this.cheers) { this.cheers = 0; if (!(await this.flight(me, true))) return; continue; }
			let bit;
			do bit = bits[Math.floor(Math.random() * bits.length)]; while (bit === last);
			last = bit;
			if (!(await bit.call(this, me))) return;
		}
	}

	// Steps of `pose` moving `speed` px a step, turning at the ends
	async go(me, pose, steps, speed, ms) {
		for (let f = 0; f < steps; f++) {
			this.x += this.dir * speed;
			if (this.x < 0 || this.x > this.room) { this.dir = -this.dir; this.x = Math.max(0, Math.min(this.room, this.x)); }
			this.put(pose, f);
			if (!(await this.wait(ms, me))) return false;
		}
		return true;
	}

	// Zoomies: flat out to the far side, a skid in a cloud of dust, and
	// straight back again
	async zoomies(me) {
		for (let lap = 0; lap < 2; lap++) {
			this.dir = this.x > this.room / 2 ? -1 : 1;
			const to = this.dir > 0 ? this.room - 6 : 6;
			let f = 0;
			while ((to - this.x) * this.dir > 18) {
				this.x += this.dir * 7; this.put("run", f++);
				if (!(await this.wait(45, me))) return false;
			}
			// the skid: his legs braced, slowing, dust off his paws
			for (let k = 0, v = 6; k < 6; k++, v *= 0.6) {
				this.x = Math.max(0, Math.min(this.room, this.x + this.dir * v));
				this.put("pose-skid", Math.min(3, k));
				if (k % 2 === 0) this.puff(this.x + (this.dir > 0 ? this.w * 0.2 : this.w * 0.8));
				if (!(await this.wait(60, me))) return false;
			}
		}
		return this.go(me, "wag", 8, 0, 100);
	}

	// Bunny hops, each a little higher, then a big one
	async hops(me) {
		this.dir = this.x > this.room / 2 ? -1 : 1;
		for (const top of [0.25, 0.4, 0.55, 0.9]) {
			const high = (this.box.clientHeight - this.h - Frolic.GROUND) * top;
			for (let f = 0; f < 8; f++) {
				this.y = Math.sin(f / 7 * Math.PI) * high;
				this.x = Math.max(0, Math.min(this.room, this.x + this.dir * 3.5));
				this.put("jump", f);
				if (!(await this.wait(60, me))) return false;
			}
			this.y = 0;
			this.puff(this.x + this.w / 2);
		}
		return this.go(me, "wag", 10, 0, 100);
	}

	// Super Zyper: a crouch, up and away across the sky in a long arc, cape
	// flying, a loop at the top when it is a victory flight, and down to a
	// landing with a bounce
	async flight(me, victory = false) {
		this.dir = this.x > this.room / 2 ? -1 : 1;
		this.put("jump", 0);
		if (!(await this.wait(240, me))) return false;
		this.puff(this.x + this.w / 2);
		const sky = this.box.clientHeight - this.h - Frolic.GROUND - 2;
		const from = this.x, to = this.dir > 0 ? this.room : 0, steps = 34;
		for (let k = 0; k <= steps; k++) {
			const t = k / steps;
			this.x = from + (to - from) * t;
			this.y = Math.sin(t * Math.PI) * sky + Math.sin(k / 2) * 1.5;
			if (victory && t > 0.4 && t < 0.6) this.y += Math.sin((t - 0.4) / 0.2 * Math.PI * 2) * 6;
			this.put("fly", k);
			if (!(await this.wait(55, me))) return false;
		}
		this.y = 0;
		for (let f = 5; f < 8; f++) { this.put("jump", f); if (!(await this.wait(70, me))) return false; }
		this.puff(this.x + this.w / 2);
		this.y = 3; this.put("jump", 7); if (!(await this.wait(80, me))) return false;
		this.y = 0;
		return this.go(me, "wag", victory ? 14 : 8, 0, 100);
	}

	// A walk to x, at his walking pace: every move of his is walked, run or jumped, never a jump cut
	async walkTo(me, to) {
		const d = Math.sign(to - this.x);
		if (!d) return true;
		this.dir = d;
		for (let f = 0; (to - this.x) * d > 3.5; f++) { this.x += d * 3.5; this.put("walk", f); if (!(await this.wait(80, me))) return false; }
		this.x = to;
		return true;
	}

	// Digging a hole and filling it in again, seriously: he digs, the hole
	// opening under his front paws and the earth he throws back piling up
	// behind him; a look in; round behind the pile, nosing it back into the
	// hole as both get smaller; and on top, tamping it down with little hops
	async digFill(me) {
		this.dir = this.x > this.room / 2 ? -1 : 1;
		// room for the pile behind him: walked to (the user, 2026-12-21: he had jumped there)
		const facing = this.dir;
		if (this.dir > 0 && this.x < this.w * 1.1 && !(await this.walkTo(me, this.w * 1.1))) return false;
		if (this.dir < 0 && this.x > this.room - this.w * 1.1 && !(await this.walkTo(me, this.room - this.w * 1.1))) return false;
		this.dir = facing;
		const front = (d = this.dir) => this.x + (d > 0 ? this.w * 0.72 : this.w * 0.28);
		const holeX = front(), pileX = this.x + (this.dir > 0 ? -this.w * 0.05 : this.w * 1.05);
		for (let f = 0; f < 30; f++) {
			const done = (f + 1) / 30;
			this.put("dig", f);
			this.drawHole(holeX, done);
			this.drawPile(pileX, done);
			if (!(await this.wait(90, me))) return false;
		}
		// a proud look at it
		if (!(await this.go(me, "wag", 8, 0, 110))) return false;
		// round behind the pile, facing the hole
		const dig = this.dir;
		this.dir = -dig;
		// his nose just short of the pile, on its far side from the hole
		const behind = Math.max(0, Math.min(this.room, dig > 0 ? pileX - this.w * 0.95 : pileX - this.w * 0.05));
		let f = 0;
		while ((behind - this.x) * this.dir > 3) { this.x += this.dir * 3.5; this.put("walk", f++); if (!(await this.wait(80, me))) return false; }
		this.dir = dig;
		// nosing the earth in: each push a step, the pile sliding on and
		// shrinking, the hole filling
		for (let k = 0; k < 12; k++) {
			const t = (k + 1) / 12;
			this.x += this.dir * ((holeX - pileX) / 12) * 0.9;
			this.put("walk", k);
			this.drawPile(pileX + (holeX - pileX) * t, 1 - t * 0.85);
			this.drawHole(holeX, 1 - t);
			if (k % 3 === 2) this.puff(pileX + (holeX - pileX) * t);
			if (!(await this.wait(130, me))) return false;
		}
		// on top of it: little hops to tamp it flat (walked onto: he had jumped there)
		if (!(await this.walkTo(me, holeX - this.w / 2))) return false;
		this.dir = dig;
		for (let n = 0; n < 4; n++) {
			for (let fr = 0; fr < 8; fr++) {
				this.y = Math.sin(fr / 7 * Math.PI) * 6;
				this.put("jump", fr);
				if (!(await this.wait(45, me))) return false;
			}
			this.y = 0;
			this.drawPile(holeX, 0.15 * (1 - (n + 1) / 4));
			this.puff(this.x + this.w * 0.3); this.puff(this.x + this.w * 0.7);
		}
		this.drawPile(0, 0);
		return this.go(me, "wag", 12, 0, 100);
	}

	// A pounce at something in the grass: still, his tail going, then a
	// leap, a landing nose down, and a look round for where it went
	async pounce(me) {
		this.dir = this.x > this.room / 2 ? -1 : 1;
		if (!(await this.go(me, "wag", 10, 0, 90))) return false;
		this.put("jump", 0);
		if (!(await this.wait(320, me))) return false;
		const high = (this.box.clientHeight - this.h - Frolic.GROUND) * 0.7;
		for (let f = 0; f < 12; f++) {
			this.y = Math.sin(f / 11 * Math.PI) * high;
			this.x = Math.max(0, Math.min(this.room, this.x + this.dir * 5));
			this.put("jump", Math.min(7, Math.round(f * 7 / 11)));
			if (!(await this.wait(55, me))) return false;
		}
		this.y = 0;
		this.puff(this.x + this.w / 2);
		this.put("dig", 0);
		if (!(await this.wait(300, me))) return false;
		for (let k = 0; k < 2; k++) { this.dir = -this.dir; this.put("wag", k); if (!(await this.wait(380, me))) return false; }
		return this.go(me, "walk", 10, 2.5, 100);
	}

	// Compressing paused: he naps where he is, z's rising, until it goes on
	async napTime(me) {
		this.y = 0;
		const z = this.zz.style;
		z.display = "block";
		z.left = Math.round(this.x + (this.dir > 0 ? this.w * 0.75 : this.w * 0.05)) + "px";
		z.bottom = Math.round(Frolic.GROUND + this.h * 0.7) + "px";
		let f = 0;
		while (this.napping && me === this.run) {
			this.put("sleep", Math.floor(f++ / 3));
			if (!(await this.wait(160, me))) return false;
		}
		z.display = "none";
		// waking with a stretch
		return this.go(me, "tired", 6, 0, 140);
	}
}
// Each pose's frames (app.js's ZYPER has the same), and his feet's height
// over the scene's bottom: on its far ground, behind the bees
Frolic.FRAMES = { run: 8, walk: 12, "pose-skid": 4, jump: 8, wag: 6, dig: 6, fly: 6, sleep: 6, tired: 6 };
Frolic.GROUND = 4;
