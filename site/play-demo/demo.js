/* The handheld's side of the Player 2 page, for zyperos.com's demo: the page
 * in the demo phone is the play page itself (res/web/play, as the handheld
 * serves it; mk/site_play.py lays it out here), and this file, loaded before
 * play.js, stands where the handheld's WebSocket would be. It speaks p2d's
 * own messages (src/p2d/codec.h, told at the top of play.js): the status,
 * "playing" as player 2, then every frame the game draws as a KEY frame of
 * palette indices, raw deflate in stored blocks, sent only while fewer than
 * two wait for their ack, as p2d does. The pad comes back as 'P' and its
 * mask, which goes to the game.
 *
 * The game itself is the landing page's (site/player-two.js), one frame
 * above this one:
 *
 *   P2DEMO.onpad = (mask) => ...      the buttons held, RetroPad bits
 *   P2DEMO.frame(idx, w, h, rgb)      a frame; rgb only when the palette
 *                                     changed (R, G, B a color)
 *   P2DEMO.open                       the page is playing
 *
 * Nothing here reaches a network. */
(() => {
	'use strict';
	const demo = window.P2DEMO = { onpad: null, onopen: null, open: false, sent: 0, mask: 0 };
	const KEY = 1, PAL = 2, WAIT_MAX = 2;
	let sock = null, waiting = 0, number = 0, palette = null, palDue = true;

	class DemoSocket {
		constructor() {
			this.readyState = DemoSocket.CONNECTING;
			this.binaryType = 'blob';
			this.onopen = this.onmessage = this.onclose = this.onerror = null;
			setTimeout(() => {
				if (this.readyState !== DemoSocket.CONNECTING) return;
				this.readyState = DemoSocket.OPEN;
				sock = this;
				waiting = 0;
				palDue = true;
				if (this.onopen) this.onopen({});
				if (this.onmessage) this.onmessage({ data: 'S{"state":"playing","player":2}' });
				demo.open = true;
				if (demo.onopen) demo.onopen();
			}, 0);
		}
		send(data) {
			if (this.readyState !== DemoSocket.OPEN) return;
			const b = data instanceof Uint8Array ? data : new Uint8Array(data);
			if (b[0] === 0x41) {                    /* 'A': a frame drawn, or passed by */
				if (waiting > 0) waiting--;
			} else if (b[0] === 0x50) {             /* 'P': the buttons held */
				demo.mask = b[1] | b[2] << 8;
				if (demo.onpad) demo.onpad(demo.mask);
			} else if (b[0] === 0x4b) {             /* 'K': a KEY with its palette next */
				palDue = true;
			}
		}
		close() {
			if (this.readyState === DemoSocket.CLOSED) return;
			this.readyState = DemoSocket.CLOSED;
			if (sock === this) {
				sock = null;
				demo.open = false;
			}
			if (this.onclose) this.onclose({ code: 1000 });
		}
	}
	DemoSocket.CONNECTING = 0;
	DemoSocket.OPEN = 1;
	DemoSocket.CLOSING = 2;
	DemoSocket.CLOSED = 3;
	window.WebSocket = DemoSocket;

	/* A frame of w by h palette indices to the page; false when two wait
	 * already, so the game draws on and the next one goes */
	demo.frame = (idx, w, h, rgb) => {
		if (rgb) {
			palette = rgb;
			palDue = true;
		}
		if (!sock || !sock.onmessage || waiting >= WAIT_MAX || !palette) return false;
		const colors = palDue ? palette.length / 3 : 0;
		const head = 10 + (palDue ? 2 + colors * 3 : 0);
		/* Stored blocks: a block's size is 16 bits */
		const blocks = Math.max(1, Math.ceil(idx.length / 65535));
		const b = new Uint8Array(head + blocks * 5 + idx.length);
		const v = new DataView(b.buffer);
		b[0] = 0x46;
		b[1] = KEY | (palDue ? PAL : 0);
		v.setUint16(2, w, true);
		v.setUint16(4, h, true);
		v.setUint32(6, ++number, true);
		let at = 10;
		if (palDue) {
			v.setUint16(at, colors, true);
			b.set(palette, at + 2);
			at = head;
		}
		for (let from = 0, i = 0; i < blocks; i++) {
			const n = Math.min(65535, idx.length - from);
			b[at] = i === blocks - 1 ? 1 : 0;
			v.setUint16(at + 1, n, true);
			v.setUint16(at + 3, ~n & 0xffff, true);
			b.set(idx.subarray(from, from + n), at + 5);
			at += 5 + n;
			from += n;
		}
		palDue = false;
		waiting++;
		demo.sent++;
		sock.onmessage({ data: b.buffer });
		return true;
	};
})();
