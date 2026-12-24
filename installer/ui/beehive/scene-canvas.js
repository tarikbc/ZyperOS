// Beehive · a pixel-art SVG scene and its CSS animations, drawn into one canvas.
//   const art = new SceneCanvas(el, { onIteration(name) {} });
//   art.animate(node, frames, options)   el.animate, drawn here (the scene's own moves)
//   art.transform(node), art.opacity(node)   a part's transform and opacity as now drawn
//   art.flush()   take in the style changes made so far, as a style flush would
//
// Why: a web view restyles every running CSS animation every frame, wanted or
// not, so a scene of some 140 stepped animations kept WebKit's main thread
// busy restyling (measured in Safari: half the page's style work, gone
// with the animations). Here the SVG and its stylesheet stay the scene: the
// SVG is not shown (display: none runs no animations), its parts' styles are
// read from it when something changes (a class, a time of day, a part added),
// the animations those styles name are worked out from their @keyframes, as a
// web view does, and the picture is painted into a canvas when a step changes
// it. The SVG is plain: rects, groups, <use>s, translations.
"use strict";
(() => {
const SVGNS = "http://www.w3.org/2000/svg";

// ---- timing functions -------------------------------------------------------

function bezier(x1, y1, x2, y2) {
  const a = (p1, p2) => 1 - 3 * p2 + 3 * p1, b = (p1, p2) => 3 * p2 - 6 * p1, c = (p1) => 3 * p1;
  const at = (t, p1, p2) => ((a(p1, p2) * t + b(p1, p2)) * t + c(p1)) * t;
  const slope = (t, p1, p2) => 3 * a(p1, p2) * t * t + 2 * b(p1, p2) * t + c(p1);
  return (x) => {
    if (x <= 0 || x >= 1) return x;
    let t = x;
    for (let i = 0; i < 8; i++) {
      const s = slope(t, x1, x2);
      if (Math.abs(s) < 1e-6) break;
      t -= (at(t, x1, x2) - x) / s;
    }
    let lo = 0, hi = 1;
    for (let i = 0; i < 20 && Math.abs(at(t, x1, x2) - x) > 1e-7; i++) {
      if (at(t, x1, x2) < x) lo = t; else hi = t;
      t = (lo + hi) / 2;
    }
    return at(t, y1, y2);
  };
}
const NAMED = {
  linear: (t) => t, ease: bezier(0.25, 0.1, 0.25, 1), "ease-in": bezier(0.42, 0, 1, 1),
  "ease-out": bezier(0, 0, 0.58, 1), "ease-in-out": bezier(0.42, 0, 0.58, 1),
};
const eases = new Map();
// As CSS Easing's step and cubic-bezier functions (the before flag left out:
// no part here starts mid-step with a backwards fill)
function easing(s) {
  s = (s || "linear").trim();
  if (eases.has(s)) return eases.get(s);
  let f = NAMED[s];
  let m;
  if (s === "step-end") f = steps(1, "end");
  else if (s === "step-start") f = steps(1, "start");
  else if ((m = /^steps\(\s*(\d+)\s*(?:,\s*(?:jump-)?(start|end|none|both)\s*)?\)$/.exec(s))) f = steps(+m[1], m[2] || "end");
  else if ((m = /^cubic-bezier\(([^)]+)\)$/.exec(s))) f = bezier(...m[1].split(",").map(Number));
  f = f || NAMED.linear;
  eases.set(s, f);
  return f;
}
function steps(n, pos) {
  const jumps = pos === "none" ? n - 1 : pos === "both" ? n + 1 : n;
  return (t) => {
    let step = Math.floor(t * n);
    if (pos === "start" || pos === "both") step++;
    if (t >= 0 && step < 0) step = 0;
    if (t <= 1 && step > jumps) step = jumps;
    return step / jumps;
  };
}

// ---- values -------------------------------------------------------------------

// A 2-D matrix as [a, b, c, d, e, f]
const ID = [1, 0, 0, 1, 0, 0];
const mul = (m, n) => [
  m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1],
  m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
  m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5],
];
const same = (m, n) => m === n || (m[0] === n[0] && m[1] === n[1] && m[2] === n[2] && m[3] === n[3] && m[4] === n[4] && m[5] === n[5]);
const isId = (m) => same(m, ID);
const matrices = new Map();
// A CSS transform (or the translate property, `x y`) as a matrix
function matrix(v, prop = "transform") {
  if (v == null || v === "" || v === "none") return ID;
  const key = prop + v;
  if (matrices.has(key)) return matrices.get(key);
  let m;
  if (prop === "translate") {
    const [x, y] = v.trim().split(/\s+/).map(parseFloat);
    m = [1, 0, 0, 1, x || 0, y || 0];
  } else {
    const d = new DOMMatrixReadOnly(v);
    m = [d.a, d.b, d.c, d.d, d.e, d.f];
  }
  matrices.set(key, m);
  return m;
}
// Between two values, `t` of the way: translations by their offsets, anything
// else (a scale, a flip) as a step at the middle
function mix(prop, a, b, t) {
  if (t === 0) return a;
  if (t === 1) return b;
  if (prop === "opacity") return a + (b - a) * t;
  if (a[0] === b[0] && a[1] === b[1] && a[2] === b[2] && a[3] === b[3]) return [a[0], a[1], a[2], a[3], a[4] + (b[4] - a[4]) * t, a[5] + (b[5] - a[5]) * t];
  return t < 0.5 ? a : b;
}
const PROPS = ["transform", "translate", "opacity"];
const value = (prop, v) => (prop === "opacity" ? parseFloat(v) : matrix(v, prop));

// ---- keyframes ----------------------------------------------------------------

// Each property's keyframes: [{ at, v, ease }] in order, the 0% and 100% ones
// left to the part's own value where none is given
function tracks(frames, fallback) {
  const out = {};
  for (const prop of PROPS) {
    const list = frames.filter((f) => f[prop] != null).map((f) => ({ at: f.at, v: value(prop, f[prop]), ease: f.ease }));
    if (!list.length) continue;
    list.sort((x, y) => x.at - y.at);
    if (list[0].at > 0) list.unshift({ at: 0, v: null, ease: fallback });
    if (list[list.length - 1].at < 1) list.push({ at: 1, v: null, ease: fallback });
    for (const f of list) f.ease = easing(f.ease || fallback);
    out[prop] = list;
  }
  return out;
}
const sheetFrames = new Map();
// A @keyframes rule's frames, as written: [{ at, transform, opacity, translate, ease }]
function cssFrames(name) {
  if (sheetFrames.has(name)) return sheetFrames.get(name);
  let rule = null;
  const look = (rules) => {
    for (const r of rules) {
      if (r.type === CSSRule.KEYFRAMES_RULE && r.name === name) rule = r;
      else if (r.cssRules && r.type !== CSSRule.KEYFRAMES_RULE) look(r.cssRules);
    }
  };
  for (const sh of document.styleSheets) {
    let rules;
    try { rules = sh.cssRules; } catch { continue; }
    look(rules);
  }
  let frames = null;
  if (rule) {
    frames = [];
    for (const k of rule.cssRules) {
      const f = {};
      for (const p of PROPS) { const v = k.style.getPropertyValue(p); if (v) f[p] = v; }
      const e = k.style.getPropertyValue("animation-timing-function");
      for (const at of k.keyText.split(",")) {
        const t = at.trim();
        frames.push({ ...f, at: t === "from" ? 0 : t === "to" ? 1 : parseFloat(t) / 100, ease: e || null });
      }
    }
  }
  sheetFrames.set(name, frames);
  return frames;
}

// Where in its keyframes a CSS animation is `t` ms after it began: the
// iteration and its progress, or null when it has no effect then
function phase(a, t) {
  const local = t - a.delay, dur = a.dur, iters = a.iters;
  let it, p;
  if (local < 0) {
    if (a.fill !== "backwards" && a.fill !== "both") return null;
    it = 0; p = 0;
  } else if (dur <= 0 || local >= dur * iters) {
    if (a.fill !== "forwards" && a.fill !== "both") return null;
    if (iters === Infinity) return null;
    it = Math.max(0, Math.ceil(iters) - 1); p = iters - it;
    if (p === 0) { it = Math.max(0, it - 1); p = 1; }
  } else {
    it = Math.floor(local / dur); p = (local - it * dur) / dur;
  }
  const back = a.dir === "reverse" || (a.dir === "alternate" && it % 2 === 1) || (a.dir === "alternate-reverse" && it % 2 === 0);
  return [it, back ? 1 - p : p];
}
// A property's value at progress p, its own value standing in for missing ends
function at(list, p, own) {
  let k = list.length - 2;
  while (k > 0 && list[k].at > p) k--;
  const f = list[k], g = list[k + 1];
  const span = g.at - f.at;
  const t = span > 0 ? f.ease(Math.min(1, Math.max(0, (p - f.at) / span))) : 1;
  return mix(list.prop, f.v ?? own, g.v ?? own, t);
}

// An animation run to its end, held: its last frame, where it fills
// forwards, set as the part's own
function hold(n, a) {
  const ph = phase(a, Infinity);
  if (!ph) return;
  const k = a.tracks, b = n.base;
  if (k.transform) b.transform = at(k.transform, ph[1], b.transform);
  if (k.translate) b.translate = at(k.translate, ph[1], b.translate);
  if (k.opacity) b.opacity = at(k.opacity, ph[1], b.opacity);
}

// ---- the scene ----------------------------------------------------------------

class SceneCanvas {
  constructor(el, { onIteration } = {}) {
    this.el = el;
    this.svg = el.querySelector("svg");
    this.onIteration = onIteration || (() => {});
    const vb = this.svg.viewBox.baseVal;
    this.vw = vb.width; this.vh = vb.height;
    this.canvas = document.createElement("canvas");
    this.canvas.className = "scene-canvas";
    this.canvas.setAttribute("aria-hidden", "true");
    this.svg.after(this.canvas);
    el.classList.add("canvas");
    if (!document.getElementById("scene-canvas-probe")) {
      const st = document.createElement("style");
      st.id = "scene-canvas-probe";
      st.textContent = "svg[data-probe] { display: block !important; visibility: hidden !important; position: absolute !important; }"
        + " svg[data-probe], svg[data-probe] * { animation: none !important; transition: none !important; }";
      document.head.append(st);
    }
    this.ctx = this.canvas.getContext("2d");
    this.nodes = new WeakMap();
    this.scripted = new Set(); this.targets = new Set(); this.live = []; this.layout = null;
    this.raf = 0; this.dirty = true; this.shown = false;
    this.root = this.build(this.svg);
    this.refresh(this.svg);
    this.watch = new MutationObserver((records) => this.changed(records));
    this.watch.observe(el, { attributes: true, attributeFilter: ["class", "style", "data-tod", "data-tired"] });
    this.watch.observe(this.svg, { attributes: true, attributeFilter: ["class", "style", "transform"], childList: true, subtree: true });
    // drawn only while it is on screen
    new IntersectionObserver((es) => {
      this.shown = es[es.length - 1].isIntersecting;
      if (this.shown && this.stale) this.refresh(this.svg);
      if (this.shown) { this.dirty = true; this.wake(); }
    }).observe(this.canvas);
  }

  // A part of the SVG as drawn: its children, or a rect's place
  build(e) {
    const tag = e.tagName.toLowerCase();
    if (tag === "defs" || tag === "title" || tag === "desc") return null;
    const n = { el: e, rect: tag === "rect", kids: [], anims: [], ended: [], base: null, m: ID, op: 1 };
    if (n.rect) {
      n.x = +e.getAttribute("x") || 0; n.y = +e.getAttribute("y") || 0;
      n.w = +e.getAttribute("width") || 0; n.h = +e.getAttribute("height") || 0;
    } else if (tag === "use") {
      const ref = this.svg.querySelector(e.getAttribute("href") || e.getAttribute("xlink:href"));
      n.at = [1, 0, 0, 1, +e.getAttribute("x") || 0, +e.getAttribute("y") || 0];
      n.use = ref ? this.build(ref) : null;
      if (n.use) this.refresh(ref);
    } else {
      for (const c of e.children) { const k = this.build(c); if (k) n.kids.push(k); }
    }
    this.nodes.set(e, n);
    return n;
  }

  // Each part's own style read again, from `top` down: its place, opacity,
  // fill, whether it shows, and the CSS animations it runs. An animation
  // still named keeps its start, as a web view keeps it
  refresh(tops) {
    const now = performance.now();
    // Rects side by side alike in class, style and fill are styled alike
    // (no rule here looks at a part's place among its siblings): one read
    // for them all, the first's
    const alike = new Map(), seen = [];
    const walk = (n) => {
      const e = n.el;
      let key = null;
      if (n.rect && !n.anims.length && !n.ended.length) {
        key = (e.getAttribute("class") || "") + "|" + (e.getAttribute("style") || "") + "|" + (e.getAttribute("fill") || "");
        let mine = alike.get(e.parentNode);
        if (!mine) alike.set(e.parentNode, (mine = new Map()));
        const first = mine.get(key);
        // (one that runs animations is read alone: each runs its own)
        if (first && !first.anims.length && !first.ended.length) { n.hidden = first.hidden; n.base = first.base; n.fill = first.fill; return; }
        if (!first) mine.set(key, n);
      }
      const cs = getComputedStyle(e);
      seen.push(n);
      // (the SVG itself is not shown: the canvas is)
      n.hidden = n !== this.root && cs.display === "none";
      n.base = { transform: ID, translate: matrix(cs.translate, "translate"), opacity: parseFloat(cs.opacity) };
      if (n.rect) n.fill = cs.fill;
      const named = cs.animationName;
      if (named === "none" && !n.anims.length && !n.ended.length) { n.kids.forEach(walk); return; }
      const names = named.split(",").map((s) => s.trim());
      const list = (p) => cs.getPropertyValue(p).split(/,(?![^(]*\))/).map((s) => s.trim());
      const durs = list("animation-duration"), delays = list("animation-delay"), counts = list("animation-iteration-count");
      const dirs = list("animation-direction"), fillm = list("animation-fill-mode"), timing = list("animation-timing-function"), plays = list("animation-play-state");
      const pick = (arr, i) => arr[i % arr.length];
      const old = n.anims, over = n.ended;
      n.anims = []; n.ended = [];
      names.forEach((name, i) => {
        if (name === "none") return;
        // (one run to its end stays ended while its style names it, as a
        // web view's does)
        const done = over.find((a) => a.name === name);
        if (done) { n.ended.push(done); return; }
        const frames = cssFrames(name);
        if (!frames) return;
        const was = old.find((a) => a.name === name);
        const a = was || { name, start: now, iter: -1, held: null };
        a.dur = parseFloat(pick(durs, i)) * (pick(durs, i).endsWith("ms") ? 1 : 1000);
        a.delay = parseFloat(pick(delays, i)) * (pick(delays, i).endsWith("ms") ? 1 : 1000);
        const c = pick(counts, i);
        a.iters = c === "infinite" ? Infinity : parseFloat(c);
        a.dir = pick(dirs, i); a.fill = pick(fillm, i);
        const paused = pick(plays, i) === "paused";
        if (paused && a.held == null) a.held = now;
        if (!paused && a.held != null) { a.start += now - a.held; a.held = null; }
        a.tracks = tracks(frames, pick(timing, i));
        for (const p in a.tracks) a.tracks[p].prop = p;
        n.anims.push(a);
      });
      n.kids.forEach(walk);
    };
    for (const top of [].concat(tops)) { const n = this.nodes.get(top); if (n) walk(n); }
    // A part's transform is read only from one drawn (a web view gives an
    // undrawn one's as none): the SVG drawn for the reading, unseen and
    // with no animations, and hidden again before any frame. Inside a
    // hidden scene there is nothing to read: read again once it shows
    this.svg.setAttribute("data-probe", "");
    this.stale = !this.svg.getClientRects().length;
    // (an animated part's opacity and translate too: a web view gives an
    // undrawn part's as its animation's first frame, not its own)
    if (!this.stale) for (const k of seen) {
      const cs = getComputedStyle(k.el);
      k.base.transform = matrix(cs.transform);
      if (k.anims.length || k.ended.length) { k.base.opacity = parseFloat(cs.opacity); k.base.translate = matrix(cs.translate, "translate"); }
    }
    for (const k of seen) for (const a of k.ended) hold(k, a);
    this.svg.removeAttribute("data-probe");
    this.settle();
    this.wake();
  }

  // After a style read, or a part's script animation begun or ended: the
  // parts that move (this.live, worked out each frame), every other one's
  // values as they stand, and the picture's plan made again
  settle() {
    this.live = [];
    // (a part's own reading while the scene is being built: settled once
    // it is whole)
    if (!this.root) return;
    const walk = (n) => {
      const live = n.anims.length > 0 || this.targets.has(n.el);
      if (!live) {
        const b = n.base;
        n.mt = b.transform; n.op = b.opacity;
        n.m = isId(b.translate) ? b.transform : isId(b.transform) ? b.translate : mul(b.translate, b.transform);
      } else this.live.push(n);
      let moves = live;
      for (const k of n.kids) if (walk(k)) moves = true;
      if (n.use && walk(n.use)) moves = true;
      n.moves = moves;
      // whole in one picture: no group in it faded (a faded group is drawn
      // on a layer of its own, as one, see draw)
      n.flat = n.rect || (n.op >= 1 && n.kids.every((k) => k.flat) && (!n.use || n.use.flat));
      return moves;
    };
    walk(this.root);
    this.layout = null;
    this.dirty = true;
  }

  changed(records) {
    let all = false, gone = false;
    const tops = new Set();
    for (const r of records) {
      if (r.type === "childList") {
        const p = this.nodes.get(r.target);
        if (!p) continue;
        p.kids = [];
        for (const c of r.target.children) { const k = this.nodes.get(c) || this.build(c); if (k) p.kids.push(k); }
        for (const c of r.addedNodes) if (c.nodeType === 1) tops.add(c);
        if (r.removedNodes.length) gone = true;
      } else if (r.target === this.el) all = true;
      else tops.add(r.target);
    }
    if (all) return this.refresh(this.svg);
    // only the highest parts changed, once each, read in one pass
    const read = [...tops].filter((t) => {
      let up = t.parentNode;
      while (up && up !== this.svg) { if (tops.has(up)) return false; up = up.parentNode; }
      return t.isConnected;
    });
    if (read.length) this.refresh(read);
    // (only parts taken out: what is drawn, settled again)
    else if (gone) this.settle();
  }

  // The style changes made so far taken in now, as a forced style flush
  // takes them: a class taken off and put back between two flushes starts
  // its animations again
  flush() {
    const r = this.watch.takeRecords();
    if (r.length) this.changed(r);
  }

  // el.animate on a part, drawn here
  animate(node, frames, options) {
    const a = node.animate(frames, options);
    this.scripted.add(a);
    this.wake();
    return a;
  }

  // A part's transform and opacity as drawn now (its CSS transform, the
  // translate property apart)
  transform(node) {
    this.step(performance.now());
    const m = this.nodes.get(node)?.mt || ID;
    return `matrix(${m.join(", ")})`;
  }
  opacity(node) {
    this.step(performance.now());
    return this.nodes.get(node)?.op ?? 1;
  }

  wake() {
    if (!this.raf && this.shown) this.raf = requestAnimationFrame((t) => this.frame(t));
  }

  frame() {
    this.raf = 0;
    const moving = this.step(performance.now());
    if (this.dirty) this.draw();
    if (moving) this.wake();
  }

  // Every part's values at `t`: dirty when one changed; true while any moves
  step(t) {
    let moving = false;
    const scripted = new Map();
    for (const a of this.scripted) {
      if (a.playState === "idle" || !a.effect || !a.effect.target) { this.scripted.delete(a); continue; }
      const timing = a.effect.getComputedTiming();
      if (a.playState === "running") moving = true;
      if (timing.progress == null) continue;
      if (!a.tracksOf) {
        a.tracksOf = tracks(a.effect.getKeyframes().map((f) => ({ ...f, at: f.computedOffset, ease: f.easing })), "linear");
        for (const p in a.tracksOf) a.tracksOf[p].prop = p;
      }
      const list = scripted.get(a.effect.target) || [];
      list.push([a.tracksOf, timing.progress]);
      scripted.set(a.effect.target, list);
    }
    if (scripted.size !== this.targets.size || [...scripted.keys()].some((e) => !this.targets.has(e))) {
      this.targets = new Set(scripted.keys());
      this.settle();
    }
    const ended = [];
    for (const n of this.live) {
      let tf = n.base.transform, tr = n.base.translate, op = n.base.opacity;
      for (const a of n.anims) {
        const tt = a.held != null ? a.held : t;
        const ph = phase(a, tt - a.start);
        if (a.held == null && (a.iters === Infinity || tt - a.start < a.delay + a.dur * a.iters)) moving = true;
        else if (a.held == null) ended.push([n, a]);
        if (!ph) continue;
        if (ph[0] !== a.iter) { if (a.iter >= 0) this.onIteration(a.name, ph[0]); a.iter = ph[0]; }
        const k = a.tracks;
        if (k.transform) tf = at(k.transform, ph[1], n.base.transform);
        if (k.translate) tr = at(k.translate, ph[1], n.base.translate);
        if (k.opacity) op = at(k.opacity, ph[1], n.base.opacity);
      }
      const s = scripted.get(n.el);
      if (s) for (const [k, p] of s) {
        if (k.transform) tf = at(k.transform, p, tf);
        if (k.translate) tr = at(k.translate, p, tr);
        if (k.opacity) op = at(k.opacity, p, op);
      }
      const m = isId(tr) ? tf : isId(tf) ? tr : mul(tr, tf);
      if (!same(m, n.m) || op !== n.op) this.dirty = true;
      n.m = m; n.mt = tf; n.op = op;
    }
    // Run to their end: the last frame, where they fill forwards, is the
    // part's own state from now on, a still part drawn in its picture (a
    // flower grown is grass and petals as any other)
    if (ended.length) {
      for (const [n, a] of ended) {
        n.anims.splice(n.anims.indexOf(a), 1);
        n.ended.push(a);
        hold(n, a);
      }
      this.settle();
    }
    return moving;
  }

  draw() {
    this.dirty = false;
    const c = this.canvas, dpr = window.devicePixelRatio || 1;
    const w = Math.round(c.clientWidth * dpr), h = Math.round(c.clientHeight * dpr);
    if (!w || !h) return;
    if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
    let ctx = this.ctx;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.globalAlpha = 1;
    ctx.clearRect(0, 0, w, h);
    const S = [w / this.vw, 0, 0, h / this.vh, 0, 0];
    // Squares on whole pixels, as the SVG's crispEdges draws them: an edge
    // at the nearest pixel line, a half rounded up (a part moving by part
    // of a pixel, as a bee on a slant, steps a whole one)
    const edge = (v) => Math.floor(v + 0.5);
    // A group faded as a web view fades it: drawn whole on a layer, the
    // layer then put down at its opacity (where its parts overlap, the top
    // one shows, not both)
    const pool = this.layers || (this.layers = []);
    let depth = 0;
    const layer = (op, fn) => {
      if (op >= 1) return fn();
      const L = pool[depth] || (pool[depth] = document.createElement("canvas"));
      if (L.width !== w || L.height !== h) { L.width = w; L.height = h; }
      const g = L.getContext("2d");
      g.setTransform(1, 0, 0, 1, 0, 0); g.globalAlpha = 1; g.clearRect(0, 0, w, h);
      const outer = ctx;
      ctx = g; depth++;
      fn();
      depth--; ctx = outer;
      ctx.globalAlpha = op;
      ctx.drawImage(L, 0, 0);
    };
    const paint = (n, m, alpha) => {
      if (n.hidden) return;
      const a = alpha * n.op;
      if (a <= 0) return;
      const mm = isId(n.m) ? m : mul(m, n.m);
      if (!n.rect && n.op < 1) return layer(n.op, () => {
        for (const k of n.kids) paint(k, mm, alpha);
        if (n.use) paint(n.use, mul(mm, n.at), alpha);
      });
      if (n.rect) {
        if (!n.fill || n.fill === "none") return;
        ctx.globalAlpha = a;
        ctx.fillStyle = n.fill;
        if (mm[1] === 0 && mm[2] === 0) {
          let x0 = edge(mm[0] * n.x + mm[4]), x1 = edge(mm[0] * (n.x + n.w) + mm[4]);
          let y0 = edge(mm[3] * n.y + mm[5]), y1 = edge(mm[3] * (n.y + n.h) + mm[5]);
          if (x1 < x0) [x0, x1] = [x1, x0];
          if (y1 < y0) [y0, y1] = [y1, y0];
          if (x1 > x0 && y1 > y0) ctx.fillRect(x0, y0, x1 - x0, y1 - y0);
        } else {
          ctx.setTransform(...mm);
          ctx.fillRect(n.x, n.y, n.w, n.h);
          ctx.setTransform(1, 0, 0, 1, 0, 0);
        }
        return;
      }
      for (const k of n.kids) paint(k, mm, a);
      if (n.use) paint(n.use, mul(mm, n.at), a);
    };
    if (!this.layout || this.layout.w !== w || this.layout.h !== h) this.layout = this.plan(w, h);
    if (!this.layout.items) return paint(this.root, S, 1);
    // the still parts as pictures made once, placed on whole pixels
    const place = (items, m, alpha) => {
      for (const it of items) {
        if (it.img) {
          ctx.globalAlpha = alpha;
          if (m[1] === 0 && m[2] === 0 && m[0] === S[0] && m[3] === S[3]) ctx.drawImage(it.img, edge(m[0] * it.bx + m[4]), edge(m[3] * it.by + m[5]));
          else {
            ctx.setTransform(m[0] / S[0], m[1] / S[0], m[2] / S[3], m[3] / S[3], m[0] * it.bx + m[2] * it.by + m[4], m[1] * it.bx + m[3] * it.by + m[5]);
            ctx.drawImage(it.img, 0, 0);
            ctx.setTransform(1, 0, 0, 1, 0, 0);
          }
          continue;
        }
        const n = it.node, mo = it.at ? mul(m, it.at) : m;
        if (!it.items) { paint(n, mo, alpha); continue; }
        if (n.hidden || n.op <= 0) continue;
        layer(n.op, () => place(it.items, isId(n.m) ? mo : mul(mo, n.m), alpha));
      }
    };
    place(this.layout.items, S, 1);
  }

  // The picture's plan at this size: the parts that move, each to be placed
  // each frame, and between them the still ones, drawn once into pictures
  // (a run of still siblings one picture, in their parent's place). Only
  // at whole pixels to a unit: elsewhere every square is painted each time
  plan(w, h) {
    const sx = w / this.vw, sy = h / this.vh;
    if (!Number.isInteger(sx) || !Number.isInteger(sy)) return { w, h, items: null };
    const still = (k, m, alpha, rects) => {
      if (k.hidden) return;
      const a = alpha * k.op;
      if (a <= 0) return;
      const mm = isId(k.m) ? m : mul(m, k.m);
      if (k.rect) {
        if (!k.fill || k.fill === "none") return;
        rects.push([mm[0] * k.x + mm[4], mm[3] * k.y + mm[5], mm[0] * (k.x + k.w) + mm[4], mm[3] * (k.y + k.h) + mm[5], k.fill, a]);
        return;
      }
      for (const c of k.kids) still(c, mm, a, rects);
      if (k.use) still(k.use, mul(mm, k.at), a, rects);
    };
    const picture = (rects) => {
      let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
      for (const r of rects) {
        x0 = Math.min(x0, r[0], r[2]); y0 = Math.min(y0, r[1], r[3]);
        x1 = Math.max(x1, r[0], r[2]); y1 = Math.max(y1, r[1], r[3]);
      }
      x0 = Math.floor(x0); y0 = Math.floor(y0); x1 = Math.ceil(x1); y1 = Math.ceil(y1);
      const img = document.createElement("canvas");
      img.width = Math.max(1, (x1 - x0) * sx); img.height = Math.max(1, (y1 - y0) * sy);
      const g = img.getContext("2d");
      for (const r of rects) {
        g.globalAlpha = r[5]; g.fillStyle = r[4];
        const a = Math.round((Math.min(r[0], r[2]) - x0) * sx), b = Math.round((Math.min(r[1], r[3]) - y0) * sy);
        g.fillRect(a, b, Math.round((Math.max(r[0], r[2]) - x0) * sx) - a, Math.round((Math.max(r[1], r[3]) - y0) * sy) - b);
      }
      return { img, bx: x0, by: y0 };
    };
    const items = (n) => {
      const out = [];
      let run = [];
      const end = () => { if (run.length) out.push(picture(run)); run = []; };
      const add = (k, at) => {
        if (!k.moves && k.flat) { still(k, at || ID, 1, run); return; }
        end();
        out.push({ node: k, at, items: k.rect ? null : items(k) });
      };
      for (const k of n.kids) add(k);
      if (n.use) add(n.use, n.at);
      end();
      return out;
    };
    if (this.root.moves || !this.root.flat) return { w, h, items: items(this.root) };
    const all = [];
    still(this.root, ID, 1, all);
    return { w, h, items: all.length ? [picture(all)] : [] };
  }
}

window.SceneCanvas = SceneCanvas;
})();
