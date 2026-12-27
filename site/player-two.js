/* Fetch: the Player 2 section's game. An original game of this page, not
 * emulation and not a link to a handheld: Zyper and his friend Shurastey,
 * a golden retriever, each in a cape of his own color, fetch the pack's toys
 * out of bubbles in the dogs' heaven, a meadow over the clouds. Shurastey
 * is Player 1 and plays by himself on the handheld; the visitor is Zyper,
 * Player 2, on the phone.
 *
 * The phone's page is the Player 2 page itself (res/web/play, laid out at
 * /play-demo/ by mk/site_play.py) in a frame, with play-demo/demo.js where
 * the handheld would be: this game gives it each picture as the handheld
 * does, palette indices, and takes the pad's buttons back from it. So the
 * pad the visitor tries is the one a friend gets.
 *
 * The art is player-two-art.js (design/tools/genfetch.py): Zyper from the
 * launcher's own drawing of him, Shurastey from his definition
 * (design/tools/shurasteydef.py), design/pixel's toys, and the meadow, whose
 * colors are a day's on a light page and a night's on a dark one. Both it
 * and the phone's page load when the section comes near, never before. */
(() => {
  'use strict';
  // The page's language's words for the ones this script writes (mk/site_i18n.py; none on the English page)
  const t = (() => { let w = {}; try { w = JSON.parse(document.getElementById('page-words')?.textContent || '{}'); } catch { /* English */ } return s => w[s] || s; })();
  const section = document.querySelector('.player-two');
  if (!section) return;
  const phone = section.querySelector('.p2-phone');
  const guide = section.querySelector('[data-p2-keys]'), lamp = section.querySelector('[data-p2-lamp]');
  const page = section.querySelector('[data-p2-page]');
  const scrollPane = section.querySelector('.p2-phone-scroll');
  const play = section.querySelector('[data-p2-play]');
  const reset = section.querySelector('[data-p2-reset]');
  const status = section.querySelector('[data-p2-status]');
  const progress = section.querySelector('[data-p2-progress]');
  const handheld = section.querySelector('.p2-handheld');
  const handheldScreen = section.querySelector('[data-p2-screen="handheld"]');
  const screen = handheldScreen?.getContext('2d');
  if (!phone || !page || !screen) return;
  // The handheld the page follows (<html data-device>, set by landing.js from
  // the hero, ?device= or #<id>, or the last visit; site/devices.json, in
  // #device-data): each one has its poster and canvas here
  // (mk/site_devices.py), the chosen one shown. Its model loads the first time
  // it is chosen while the section is in view; one that fails leaves its
  // poster and the plain game screen.
  const deviceList = JSON.parse(document.querySelector('#device-data')?.textContent || '{"devices":[]}').devices;
  const chosen = () => {
    const id = document.documentElement.dataset.device;
    return deviceList.some(d => d.id === id) ? id : deviceList[0]?.id;
  };
  const views = new Map();
  let modelView = null, modelWanted = false;
  const reduce = matchMedia('(prefers-reduced-motion: reduce)');
  const night = matchMedia('(prefers-color-scheme: dark)');

  /* ---- the pad: RetroPad bits, as the play page sends them ---- */
  const B = 1, SELECT = 4, START = 8, UP = 16, DOWN = 32, LEFT = 64, RIGHT = 128, A = 256;
  // `hit`: the ones pressed since the last step, held still or let go already.
  // A slow phone draws a frame in more time than a tap takes, and a tap counts.
  // `down`: what the play page said last. It says so again every tenth of a
  // second while a button is held, so a press is new against `down`, never
  // against `pad`, which a pause empties under a thumb that is still there
  let pad = 0, hit = 0, down = 0;

  /* ---- the game's state ---- */
  const W = 288, H = 216, GROUND = 188, STEP = 1 / 60;
  const LEFT_EDGE = 22, RIGHT_EDGE = W - 22, TOP = 48;
  const WALK = 52, RUN = 96, RUN_AFTER = 0.3, JUMP = 165, GRAVITY = 480, FLY = 84, GLIDE = 250, GLIDE_MAX = 105;
  const WAG_MS = 285.6, RIPPLE_MS = 166.7, PARTY = 6, CRAWL = 22, EGG = 5, DOZE = 0.6, STRETCH = 1, BREATH = 4;
  // The two dogs: each one's frames and their grid, where his nose and his
  // middle are from his paws, how far a step and a stride carry him, how
  // near a bubble has to be, and where his halo floats
  const DOGS = [
    { art: 'sh-', w: 76, h: 54, nose: 22, top: 30, mid: 17, walk: 23, run: 42, shadow: 18, reach: 17, halo: [17, 43], low: [16, 19] },
    { art: 'zy-', w: 48, h: 42, nose: 14, top: 21, mid: 13, walk: 12, run: 22, shadow: 12, reach: 15, halo: [12, 34], low: [12, 19] },
  ];
  // Each player's four toys, in their order: where the bubble is. Player 2's
  // teach the pad: a walk, a jump, a flight, a longer flight.
  const TOYS = [
    [{ toy: 'stick', x: 52, y: GROUND - 17 }, { toy: 'rope', x: 256, y: GROUND - 58 }, { toy: 'bone', x: 120, y: 80 }, { toy: 'ball', x: 236, y: 60 }],
    [{ toy: 'bone', x: 234, y: GROUND - 17 }, { toy: 'ball', x: 92, y: GROUND - 46 }, { toy: 'frisbee', x: 196, y: 92 }, { toy: 'duck', x: 70, y: 52, drift: 16 }],
  ];
  let art = null, S = null, ix = null, fb = null, image = null, words = null;
  let colors = null, pal32 = null, palDue = true, sky = null, behind = null, cape1 = null;
  let players, bubbles, fx, score, elapsed, ai, partyAt, hint;
  let running = false, started = false, complete = false, visible = true, loaded = false;
  let motionBlocked = document.documentElement.classList.contains('motion-paused') && !reduce.matches;
  let raf = 0, previous = 0, accumulator = 0, slow = false, leaving = 0, awayAtEnd = false, idleTimer = 0, demo = null;

  /* ---- words ---- */
  const HINTS = [
    t('Move with the d-pad. Walk to the bone.'),
    t('Press A to jump for the ball.'),
    t('Hold A to fly. Steer with the d-pad.'),
    t('One more. Fly to the duck.'),
    t('Shurastey fetches the last toy.'),
  ];
  function showControls(message) {
    showKeys();
    play.replaceChildren(document.createTextNode(complete ? t('Play again') : running ? t('Pause demo') : started ? t('Resume demo') : t('Start demo')));
    const symbol = document.createElement('span');
    symbol.setAttribute('aria-hidden', 'true'); symbol.textContent = running ? 'Ⅱ' : '▷'; play.append(symbol);
    play.disabled = motionBlocked;
    section.dataset.p2State = complete ? 'complete' : running ? 'playing' : started ? 'paused' : 'ready';
    if (message) status.textContent = message;
  }
  function showScore() {
    progress.replaceChildren(document.createTextNode(`${score} / 8`));
    const label = document.createElement('span'); label.textContent = t('toys'); progress.append(label);
  }
  function showHint() {
    const next = players[1].count < 4 ? players[1].count : 4;
    if (next === hint || complete || partyAt) return;
    hint = next;
    status.textContent = HINTS[next];
  }

  /* ---- the art ---- */
  function decode([w, h, text]) {
    const bytes = atob(text), d = new Uint8Array(w * h);
    for (let i = 0, at = 0; i < bytes.length; i += 2) {
      const n = bytes.charCodeAt(i), v = bytes.charCodeAt(i + 1);
      if (v) d.fill(v, at, at + n);
      at += n;
    }
    return { w, h, d };
  }
  function setArt(source) {
    art = source; ix = art.ix; S = {};
    for (const name in art.s) S[name] = decode(art.s[name]);
    fb = new Uint8Array(W * H);
    handheldScreen.width = W; handheldScreen.height = H;
    image = screen.createImageData(W, H);
    words = new Uint32Array(image.data.buffer);
    // What the sky's things are drawn over: the sky itself, and for the
    // rainbow the mountains too, so it stands behind the hills
    sky = new Uint8Array(256); behind = new Uint8Array(256);
    for (const n of ['sky1', 'sky2', 'sky3', 'sky4', 'sky5', 'glow', 'star']) sky[ix[n]] = behind[ix[n]] = 1;
    for (const n of ['far', 'far2', 'snow', 'snow2', 'bank', 'bank2', 'bank3', 'cloud', 'cloud2']) behind[ix[n]] = 1;
    // Player 1's bubbles: the same cells in his own color
    cape1 = new Uint8Array(256).map((_, i) => i);
    cape1[ix.cape] = ix.cape1; cape1[ix.capein] = ix.cape1in;
    setColors();
  }
  let isNight = false;       // what the colors are now
  function setColors() {
    isNight = night.matches;
    const hex = isNight ? art.night : art.day, n = hex.length / 6;
    colors = new Uint8Array(n * 3); pal32 = new Uint32Array(256);
    for (let i = 0; i < n; i++) {
      const v = parseInt(hex.substr(i * 6, 6), 16);
      colors[i * 3] = v >> 16; colors[i * 3 + 1] = v >> 8 & 255; colors[i * 3 + 2] = v & 255;
      pal32[i] = (0xff000000 | (v & 255) << 16 | (v >> 8 & 255) << 8 | v >> 16) >>> 0;
    }
    palDue = true;
  }
  function blit(s, x, y, flip, map, over) {
    x = Math.round(x); y = Math.round(y);
    const { w, h, d } = s;
    for (let j = 0; j < h; j++) {
      const yy = y + j;
      if (yy < 0 || yy >= H) continue;
      const row = j * w, o = yy * W;
      for (let i = 0; i < w; i++) {
        const v = d[row + (flip ? w - 1 - i : i)];
        if (!v) continue;
        const xx = x + i;
        if (xx < 0 || xx >= W || (over && !over[fb[o + xx]])) continue;
        fb[o + xx] = map ? map[v] : v;
      }
    }
  }
  const centered = (s, x, y, flip, map, over) => blit(s, x - (s.w >> 1), y - (s.h >> 1), flip, map, over);

  /* ---- the players ---- */
  const newPlayer = (i, x, face) => ({ i, dog: DOGS[i], x, y: GROUND, vx: 0, vy: 0, face, mode: 'ground', held: 0, dist: 0, land: 0, bark: 0, barked: -1, hop: 0, count: 0, next: 0, moved: false, flew: false, lie: false, up: false, sleep: 0, waking: 0, fast: 0, runs: false, shown: 0, pitch: 0, duck: 0, down: 0, woke: 0 });
  const head = p => ({ x: p.x + p.face * p.dog.nose, y: p.y - p.dog.top });

  function bark(p) {
    if (p.bark > 0 || p.mode === 'nap') return false;
    p.bark = 0.22; p.barked = elapsed;
    const h = head(p);
    fx.push({ kind: 'woof', x: h.x + p.face * 9, y: h.y + 2, face: p.face, t: 0, life: 0.34 });
    return true;
  }
  function glad(p) { if (p.mode === 'ground') p.hop = 0.32; }

  /* A player for `dt` at what his pad says: x and y, -1 to 1, A held, and
   * A and B pressed just now */
  function move(p, dt, input) {
    p.bark = Math.max(0, p.bark - dt);
    p.land = Math.max(0, p.land - dt);
    p.hop = Math.max(0, p.hop - dt);
    if (p.mode === 'nap') return;
    if (input.x) { p.face = input.x; p.moved = true; }
    if (input.bPress && bark(p)) p.moved = true;
    if (p.mode === 'ground') {
      p.held = input.x ? p.held + dt : 0;
      // Down, he lies; with a side as well he crawls, as in Try It
      p.lie = input.y > 0;
      const want = input.x * (p.lie ? CRAWL : p.held > RUN_AFTER ? RUN : WALK) * input.pace;
      p.vx += (want - p.vx) * Math.min(1, dt * 14);
      p.up = input.y < 0 && !input.x;
      if (input.aPress) { p.mode = 'air'; p.vy = -JUMP; p.lie = p.up = false; p.moved = true; }
    } else if (p.mode === 'air') {
      // A held past the top of the jump, or pressed again in the air: the cape
      if (input.aPress || (input.a && p.vy >= 0)) {
        p.mode = 'fly';
      } else {
        p.vy = Math.min(p.vy + (p.flew ? GLIDE : GRAVITY) * dt, p.flew ? GLIDE_MAX : 400);
        p.vx += (input.x * WALK * 1.2 * input.pace - p.vx) * Math.min(1, dt * 6);
      }
    }
    if (p.mode === 'fly') {
      p.flew = true;
      if (!input.a) {
        p.mode = 'air';
      } else {
        const length = Math.hypot(input.x, input.y) || 1;
        p.vx += (input.x / length * FLY * input.pace - p.vx) * Math.min(1, dt * 7);
        p.vy += (input.y / length * FLY * input.pace - p.vy) * Math.min(1, dt * 7);
      }
    }
    p.x = Math.max(LEFT_EDGE, Math.min(RIGHT_EDGE, p.x + p.vx * dt));
    if (p.mode !== 'ground') {
      p.y += p.vy * dt;
      if (p.y < TOP) { p.y = TOP; p.vy = Math.max(0, p.vy); }
      if (p.y >= GROUND) { p.y = GROUND; p.vy = 0; p.mode = 'ground'; p.flew = false; p.land = 0.09; p.held = RUN_AFTER; }
    }
    if (p.mode === 'ground') p.dist += Math.abs(p.vx) * dt;
    // He goes down and comes up by steps, not at once
    p.duck += ((p.mode === 'ground' && p.lie ? 1 : 0) - p.duck) * Math.min(1, dt * 16);
    // His gait and, off the ground, his nose's pitch are kept from step to
    // step, so neither is ever two or three frames of one pose in another: a
    // run shows once he has been at a run's speed for a tenth of a second,
    // and then for 0.15 s at the least; his nose goes up or down past 36
    // px a second and comes level again under 24
    const quick = p.mode === 'ground' && Math.abs(p.vx) > 72 * (p.i ? 1 : 0.82);
    p.fast = quick ? p.fast + dt : 0;
    p.shown += dt;
    const runs = p.runs ? quick || p.shown < 0.15 : p.fast > 0.1;
    if (runs !== p.runs) { p.runs = runs; p.shown = 0; }
    if (p.mode === 'ground') p.pitch = 0;
    else if (Math.abs(p.vy) > 36) p.pitch = Math.sign(p.vy);
    else if (Math.abs(p.vy) < 24) p.pitch = 0;
  }
  function pose(p) {
    const now = elapsed * 1000;
    if (p.mode === 'nap') {
      // Player 1 lies, lays his head down and sleeps. Zyper dozes off as in
      // Try It: his head goes down over zyper-doze (out), his eyes shut at
      // 60% of it, then he is curled up, a breath over zyper-sleep
      if (!p.i) return p.sleep > 1.1 ? (Math.floor(elapsed / 1.3) & 1 ? 'sleep1' : 'sleep0') : p.sleep > 0.6 ? 'doze' : 'lie';
      const u = p.sleep / DOZE;
      if (u < 1) return u >= 0.6 ? 'dozeshut' : 'doze' + Math.round((1 - (1 - u) ** 5) * 7);
      return 'nap' + Math.round((0.5 - 0.5 * Math.cos(2 * Math.PI * (p.sleep - DOZE) / BREATH)) * 4);
    }
    // Waking, Zyper's stretch: a play bow with a yawn, his hind legs back, up
    if (p.woke > 0) return 'stretch' + Math.min(11, Math.floor((1 - p.woke / STRETCH) * 12));
    if (p.mode === 'fly' || (p.mode === 'air' && p.flew && p.vy < 40)) {
      const frame = Math.floor(now / (RIPPLE_MS / 6)) % 6;
      // Let go, he glides level until he falls (the jump's frames): a nose
      // down there would show for one frame between the two
      const pitch = p.mode === 'fly' ? p.pitch : Math.min(0, p.pitch);
      return (pitch < 0 ? 'flyu' : pitch > 0 ? 'flyd' : 'fly') + frame;
    }
    if (p.mode === 'air') return p.vy < -70 ? 'jump0' : p.vy < 70 ? 'jump1' : 'jump2';
    if (p.land > 0) return 'squash';
    if (p.bark > 0) return 'bark';
    if (p.waking > 0) return 'bow';
    const speed = Math.abs(p.vx);
    if (p.i && p.duck > 0.15) {
      if (p.duck < 0.85) return p.duck < 0.5 ? 'duck1' : 'duck2';
      return speed > 3 ? 'crawl' + Math.floor(p.dist / 9 * 12) % 12 : 'lie';
    }
    if (p.lie) return 'lie';
    if (p.runs && speed > 5) return 'run' + Math.floor(p.dist / p.dog.run * 12) % 12;
    if (speed > 5) return 'walk' + Math.floor(p.dist / p.dog.walk * 12) % 12;
    if (p.up) return 'up';
    return 'stand' + Math.floor(now / (WAG_MS / 8)) % 8;
  }

  /* ---- the toys ---- */
  function bubbleFor(i) {
    const p = players[i];
    if (bubbles[i] || p.count > 3) return;
    bubbles[i] = { ...TOYS[i][p.count], owner: i, born: elapsed, phase: i * 1.7 };
  }
  function bubbleAt(b) {
    return { x: b.x + (b.drift ? Math.sin((elapsed - b.born) * 0.9) * b.drift : 0), y: b.y + Math.sin(elapsed * 2.2 + b.phase) * 2 };
  }
  function slot(i, n) { return { x: (i ? W - 84 : 8) + n * 19 + 9, y: 12 }; }
  function fetched(p, b) {
    const at = bubbleAt(b), to = slot(p.i, p.count);
    bubbles[p.i] = null;
    fx.push({ kind: 'pop', x: at.x, y: at.y, owner: p.i, t: 0, life: 0.24 });
    for (let k = 0; k < 6; k++) fx.push({ kind: 'spark', x: at.x, y: at.y, vx: Math.cos(k * 1.05 + 0.4) * 42, vy: Math.sin(k * 1.05 + 0.4) * 42 - 12, t: 0, life: 0.45 + (k & 1) * 0.12 });
    fx.push({ kind: 'toy', toy: b.toy, x0: at.x, y0: at.y, x1: to.x, y1: to.y, owner: p.i, n: p.count, t: 0, life: 0.5 });
    p.count++; p.next = elapsed + 0.9;
    score++; showScore(); glad(p);
    if (score === 8) { partyAt = elapsed; hint = -1; status.textContent = t('All eight toys. You did it together.'); }
    else showHint();
  }
  function reaches(p, b) {
    if (elapsed - b.born < 0.25) return false;
    // Anywhere along him, from his middle to his nose: no gap for a bubble to
    // sit in as he turns round under it
    const at = bubbleAt(b), h = head(p), mx = p.x, my = p.y - p.dog.mid, REACH = p.dog.reach;
    const along = Math.max(0, Math.min(1, ((at.x - mx) * (h.x - mx) + (at.y - my) * (h.y - my)) / ((h.x - mx) ** 2 + (h.y - my) ** 2)));
    if (Math.hypot(at.x - (mx + (h.x - mx) * along), at.y - (my + (h.y - my) * along)) < REACH) return true;
    // A bark bursts a bubble that is near his nose
    return p.barked === elapsed && Math.hypot(at.x - h.x, at.y - h.y) < 40;
  }

  /* ---- Player 1, who plays by himself ---- */
  /* He keeps the visitor's pace: he fetches a toy only while he is not ahead
   * (his first at once, and all of his once the visitor has all four), and
   * waits near by, wagging, the rest of the time. Left to wait a long time he
   * lies down and sleeps; a bark, or the visitor's next toy, wakes him. */
  /* Which way he steers for a toy at `at`: -1, 0 or 1. His reach is from his
   * middle to his nose, so a toy anywhere along it is his: he goes on while
   * it is past his nose, turns only when it is well behind his middle, and
   * else keeps his way. (Steering by his nose alone turned him at every step
   * under a toy: his nose changes sides as he turns, so the toy was always
   * on the other side of it.) */
  const aim = (p, at) => {
    const ahead = (at.x - p.x) * p.face;
    // Once he goes he goes until the toy is well inside his reach, and he
    // sets off again only for one past his nose: never a step of three frames
    if (ahead < -6) ai.going = true;
    else if (ai.going) ai.going = ahead > p.dog.nose * 0.6;
    else ai.going = ahead > p.dog.nose + 3;
    return ahead < -6 ? -p.face : ai.going ? p.face : 0;
  };
  /* He turns to the other dog only when that one is clearly to a side, so
   * two dogs at one place do not turn back and forth */
  const toward = (p, other) => { if (Math.abs(other.x - p.x) > 6) p.face = Math.sign(other.x - p.x); };
  function playerOne(dt) {
    const p = players[0], you = players[1], b = bubbles[0];
    const input = { x: 0, y: 0, a: false, aPress: false, bPress: false, pace: 0.82 };
    const may = b && elapsed - b.born > 0.7 && (p.count === 0 || p.count <= you.count || you.count === 4);
    p.waking = Math.max(0, p.waking - dt);
    if (p.mode === 'nap') {
      p.sleep += dt;
      if (may || you.barked === elapsed || partyAt) { p.mode = 'ground'; p.waking = 0.55; ai.idle = 0; ai.answer = elapsed + 0.75; }
      return input;
    }
    if (p.waking > 0) return input;
    // A bark for a bark, a moment after
    if (ai.answer && elapsed >= ai.answer) { ai.answer = 0; input.bPress = true; }
    else if (!ai.answer && you.barked === elapsed) ai.answer = elapsed + 0.42;
    if (partyAt) {
      // The end: toward the visitor, then hops and barks beside him
      const dx = you.x - p.x, beat = Math.floor(elapsed * 1.4);
      if (p.mode !== 'ground') return input;
      if (Math.abs(dx) > 58) input.x = Math.sign(dx);
      else {
        toward(p, you);
        if (p.hop === 0 && beat !== ai.hopped) { ai.hopped = beat; glad(p); if (beat % 3 === 0) input.bPress = true; }
      }
      return input;
    }
    if (!may) {
      if (p.mode !== 'ground') return input;         // down from a flight first
      ai.idle += dt;
      toward(p, you);
      input.y = you.y < GROUND - 50 && Math.abs(p.vx) < 5 ? -1 : 0;   // he watches a flight
      if (ai.idle > 13) { p.mode = 'nap'; p.sleep = 0; p.vx = 0; }
      else if (b && ai.idle > 4 && Math.floor(ai.idle / 4.5) !== ai.called) { ai.called = Math.floor(ai.idle / 4.5); input.bPress = true; }
      return input;
    }
    ai.idle = 0; ai.called = 0;
    // How far over his head it is: he walks into a low one, jumps for one a
    // jump away, and flies to the rest
    const at = bubbleAt(b), h = head(p), dx = at.x - p.x, height = GROUND - at.y - p.dog.top, way = aim(p, at);
    if (height < 8) {
      input.x = way;
    } else if (height < 34) {
      if (p.mode === 'ground' && !way) input.aPress = true;
      else input.x = way;
    } else if (p.mode === 'ground') {
      if (Math.abs(dx) > 34) input.x = Math.sign(dx);
      else { input.aPress = true; input.a = true; }
    } else {
      input.a = true;
      input.x = way;
      input.y = Math.abs(at.y - h.y) > 4 ? Math.sign(at.y - h.y) : 0;
    }
    return input;
  }

  /* ---- a step of the game ---- */
  let lastPad = 0;
  function update(dt) {
    elapsed += dt;
    const you = players[1], held = pad | hit, pressed = hit | (pad & ~lastPad);
    hit = 0; lastPad = pad;
    const mine = {
      x: (held & RIGHT ? 1 : 0) - (held & LEFT ? 1 : 0), y: (held & DOWN ? 1 : 0) - (held & UP ? 1 : 0),
      a: Boolean(held & A), aPress: Boolean(pressed & A), bPress: Boolean(pressed & B), pace: 1,
    };
    // Zyper's secret, as in Try It: Down held for hold-egg and he falls
    // asleep where he is. The push that put him to sleep does not wake him;
    // any new one does, and he stretches over zyper-stretch before he plays on
    if (you.mode === 'nap') {
      you.sleep += dt;
      if (pressed && !partyAt) { you.mode = 'ground'; you.woke = STRETCH; you.down = 0; }
    } else if (you.mode === 'ground' && mine.y > 0 && !partyAt) {
      you.down += dt;
      if (you.down >= EGG) { you.mode = 'nap'; you.sleep = 0; you.vx = 0; you.down = 0; }
    } else you.down = 0;
    if (you.woke > 0) {
      you.woke = Math.max(0, you.woke - dt);
      mine.x = mine.y = 0; mine.a = mine.aPress = mine.bPress = false;
    }
    if (partyAt && you.mode === 'nap') { you.mode = 'ground'; you.woke = STRETCH; }
    // The visitor first: Player 1 answers what he did in this same step
    move(you, dt, mine);
    move(players[0], dt, playerOne(dt));
    for (const p of players) {
      const b = bubbles[p.i];
      if (b && p.mode !== 'nap' && reaches(p, b)) fetched(p, b);
      if (!bubbles[p.i] && p.count < 4 && elapsed >= p.next) bubbleFor(p.i);
    }
    ambience(dt);
    if (partyAt) {
      if (Math.floor(elapsed * 5) !== Math.floor((elapsed - dt) * 5)) {
        const mid = (players[0].x + you.x) / 2;
        fx.push({ kind: 'heart', x: mid + Math.sin(elapsed * 7) * 22, y: GROUND - 34, vx: Math.sin(elapsed * 3) * 6, vy: -26, t: 0, life: 1.5 });
        fx.push({ kind: 'spark', x: 30 + (elapsed * 97 % 1) * (W - 60), y: 26 + (elapsed * 61 % 1) * 70, vx: 0, vy: 6, t: 0, life: 0.6 });
      }
      // Left alone, Zyper turns to his friend and hops with him
      const beat = Math.floor(elapsed * 1.4 + 0.5), still = you.mode === 'ground' && !mine.x && Math.abs(you.vx) < 5;
      if (still) toward(you, players[0]);
      if (still && you.hop === 0 && beat !== ai.youHopped) { ai.youHopped = beat; glad(you); }
      if (elapsed - partyAt > PARTY) { complete = true; stop(t('All eight toys. You did it together.')); }
    }
  }
  /* What moves whether the game runs or waits: every mark's own time */
  function ambience(dt) {
    for (const f of fx) { f.t += dt; if (f.vx !== undefined) { f.x += f.vx * dt; f.y += f.vy * dt; } }
    fx = fx.filter(f => f.t < f.life);
  }

  /* ---- the picture ---- */
  const CLOUDS = [['cloud0', 30, 20, 3.2], ['cloud1', 150, 46, 2.1], ['cloud2', 96, 31, 1.4], ['cloud1', 250, 12, 2.6]];
  const STARS = Array.from({ length: 34 }, (_, i) => [(i * 73 + 11) % W, (i * 41 + 5) % 104, i]);
  function drawDog(p) {
    const name = pose(p), s = S[p.dog.art + name];
    const hop = p.hop > 0 ? Math.sin((1 - p.hop / 0.32) * Math.PI) * 8 : 0;
    // His shadow stays on the meadow, an oval round his paws: smaller the
    // higher he is, and thin (every second cell) once he is off the ground
    const high = GROUND - p.y + hop, x0 = Math.round(p.x);
    const wide = Math.max(4, Math.round(p.dog.shadow * (1 - high / 200)));
    for (let row = -1; row <= 1; row++) {
      const half = row ? wide - (wide > 6 ? 3 : 2) : wide;
      for (let x = -half; x <= half; x++) {
        if (high > 3 && (x0 + x + row) & 1) continue;
        fb[(GROUND + row) * W + x0 + x] = ix.shadow;
      }
    }
    blit(s, p.x - p.dog.w / 2, p.y - (p.dog.h - 1) - hop, p.face < 0);
    // His halo, over his head wherever his head is
    const curled = /^(sleep|nap)/.test(name);
    const lying = curled || /^(lie|bow|crawl|doze|duck2)/.test(name) || /^stretch[0-3]$/.test(name);
    const [hx, hy] = lying ? p.dog.low : p.dog.halo;
    centered(S.halo, p.x + p.face * hx, p.y - (curled ? hy - 4 : /^stretch/.test(name) && !lying ? hy - 5 : hy) - hop + Math.round(Math.sin(elapsed * 2.4 + p.i * 2)));
    if (p.mode === 'nap' && p.sleep > 1.4) {
      for (let z = 0; z < 3; z++) {
        const life = ((p.sleep - 1.4) / 2.4 + z / 3) % 1;
        if (life > 0.08 && life < 0.9) blit(S['zee' + z], p.x + p.face * (p.dog.low[0] + 6 + life * 9 + z * 2), p.y - p.dog.low[1] - 8 - life * 16 - z * 2, false);
      }
    }
  }
  function draw() {
    if (!loaded) return;
    // Asked at each picture, not only when the browser says that it changed:
    // to ask can take the change in before it is told, and it is never told then
    if (night.matches !== isNight) setColors();
    const now = elapsed, dark = isNight;
    fb.set(S.valley.d);
    if (dark) for (const [x, y, i] of STARS) { if (sky[fb[y * W + x]] && (now * 1.7 + i * 0.37) % 3 > 0.2) fb[y * W + x] = ix.star; }
    for (const [name, x0, y, speed] of CLOUDS) blit(S[name], (x0 + now * speed) % (W + 60) - 50, y, false, null, sky);
    for (let k = 0; k < 3; k++) {
      const life = (now / 3.2 + k / 3) % 1;
      blit(S[life < 0.6 ? 'smoke0' : 'smoke1'], art.chimney[0] - 1 + Math.sin(life * 5 + k) * 2 + life * 5, art.chimney[1] - 2 - life * 20, false);
    }
    if (partyAt && !dark) {
      // The rainbow comes up from its left foot to its right
      const s = S.rainbow, shown = Math.min(1, (now - partyAt) / 1.3), x0 = (W - s.w) >> 1, y0 = art.meadow - 12 - s.h;
      const cx = s.w >> 1, cy = s.h - 1;
      for (let j = 0; j < s.h; j++) for (let i = 0; i < s.w; i++) {
        const v = s.d[j * s.w + i], x = x0 + i, y = y0 + j;
        if (!v || x < 0 || x >= W || y < 0 || !behind[fb[y * W + x]]) continue;
        if (Math.atan2(cy - j, cx - i) / Math.PI <= shown) fb[y * W + x] = v;
      }
    }
    // The air's small things: butterflies by day, fireflies at night
    for (let k = 0; k < 4; k++) {
      const x = 40 + k * 62 + Math.sin(now * 0.5 + k * 2.1) * 26, y = 158 - k % 2 * 14 + Math.sin(now * 0.9 + k) * 9;
      if (dark) { const glow = (now * 0.8 + k * 0.6) % 2; if (glow < 1.2) centered(S[glow > 0.3 && glow < 0.9 ? 'glow1' : 'glow0'], x, y); }
      else if (k < 2) centered(S[Math.floor(now * 9 + k) & 1 ? 'fly1' : 'fly0'], x, y);
    }
    // The toys' places at the top, and each player's color under his
    for (let i = 0; i < 2; i++) {
      for (let n = 0; n < 4; n++) {
        const at = slot(i, n), got = n < players[i].count && !fx.some(f => f.kind === 'toy' && f.owner === i && f.n === n);
        centered(S[(got ? 'toy-' : 'ghost-') + TOYS[i][n].toy], at.x, at.y);
      }
      const x0 = slot(i, 0).x - 9, color = i ? ix.cape : ix.cape1;
      for (let x = 0; x < 76; x++) { fb[21 * W + x0 + x] = color; fb[22 * W + x0 + x] = ix.out; }
    }
    for (const b of bubbles) {
      if (!b) continue;
      const at = bubbleAt(b), map = b.owner ? null : cape1;
      if (now - b.born < 0.12) { centered(S.pop1, at.x, at.y, false, map); continue; }
      centered(S['toy-' + b.toy], at.x, at.y + 1);
      centered(S.bubble, at.x, at.y, false, map);
    }
    drawDog(players[0]); drawDog(players[1]);
    for (const f of fx) {
      const k = f.t / f.life;
      if (f.kind === 'pop') centered(S['pop' + Math.min(2, Math.floor(k * 3))], f.x, f.y, false, f.owner ? null : cape1);
      else if (f.kind === 'spark') centered(S[k < 0.35 ? 'spark0' : k < 0.7 ? 'spark1' : 'spark2'], f.x, f.y);
      else if (f.kind === 'heart') { if (k < 0.85 || Math.floor(f.t * 20) & 1) centered(S.heart, f.x, f.y); }
      else if (f.kind === 'woof') { centered(S.woof0, f.x + f.face * k * 3, f.y, f.face < 0); if (k > 0.3) centered(S.woof1, f.x + f.face * (5 + k * 5), f.y, f.face < 0); }
      else if (f.kind === 'toy') { const e = 1 - (1 - k) * (1 - k); centered(S['toy-' + f.toy], f.x0 + (f.x1 - f.x0) * e, f.y0 + (f.y1 - f.y0) * e - Math.sin(k * Math.PI) * 14); }
    }
    // Which one is the visitor's, until he has moved
    const you = players[1];
    if (!you.moved && !complete && (Math.floor(now * 2.5) & 1 || !running)) centered(S.you, you.x, you.y - 50);
    if (!running) centered(S[complete || !started ? 'play' : 'pause'], W / 2, complete ? 60 : 96);
    show();
  }
  function show() {
    for (let i = 0; i < fb.length; i++) words[i] = pal32[fb[i]];
    screen.putImageData(image, 0, 0);
    if (demo && demo.open && demo.frame(fb, W, H, palDue ? colors : null)) palDue = false;
    if (modelView) {
      try { modelView.updateScreen(); } catch { modelFallback(); }
    }
  }

  /* ---- start, pause, again ---- */
  function releaseAll() { pad = 0; lastPad = 0; hit = 0; }
  function stop(message) {
    running = false;
    cancelAnimationFrame(raf); raf = 0; previous = 0; accumulator = 0;
    releaseAll();
    showControls(message);
    draw();
    idle();
  }
  function fresh() {
    running = false; started = false; complete = false; awayAtEnd = false;
    cancelAnimationFrame(raf); raf = 0; previous = 0; accumulator = 0;
    releaseAll(); score = 0; elapsed = 0; partyAt = 0; hint = -1;
    players = [newPlayer(0, 98, 1), newPlayer(1, 170, -1)];
    bubbles = [null, null]; fx = []; ai = { idle: 0, called: 0, answer: 0, hopped: 0, youHopped: 0, going: false };
    showScore();
    showControls(motionBlocked ? t('Press Play under the handhelds at the top to start.') : t('Start the demo. You are Zyper, in the green cape.'));
    draw();
    idle();
  }
  function start() {
    // Whoever starts it sees it: a section the browser has not yet said is in
    // view (a press right after a scroll) plays all the same
    if (motionBlocked || document.hidden || !loaded) return;
    if (complete) fresh();
    clearInterval(idleTimer); idleTimer = 0;
    running = true; started = true; previous = 0; accumulator = 0; slow = false;
    pad = down & ~START; lastPad = pad;
    showControls();
    if (partyAt) status.textContent = t('All eight toys. You did it together.'); else { hint = -1; showHint(); }
    raf = requestAnimationFrame(tick);
  }
  function toggle() { if (running) stop(t('Paused. Resume when you are ready.')); else start(); }
  function tick(time) {
    raf = 0;
    if (!running) return;
    // One stalled frame never jumps the players across the valley. Frames that
    // are slow one after another are a slow phone's: the game keeps the clock's
    // time there, down to four frames a second, in steps of the same length, so
    // it is the same game with fewer pictures.
    const past = previous ? (time - previous) / 1000 : 0;
    const delta = Math.min(past, slow ? .25 : .05);
    slow = past > .05;
    previous = time; accumulator += delta;
    while (accumulator >= STEP && running) { update(STEP); accumulator -= STEP; }
    if (running) { draw(); raf = requestAnimationFrame(tick); }
  }
  /* Waiting for a start, the valley is alive, a few pictures a second: the
   * clouds, the tails. Never with Reduce Motion or with the page's motion
   * paused, and never out of view. */
  function idle() {
    clearInterval(idleTimer); idleTimer = 0;
    if (running || !loaded || !visible || document.hidden || reduce.matches || motionBlocked) return;
    idleTimer = setInterval(() => {
      if (running || !visible || document.hidden) { clearInterval(idleTimer); idleTimer = 0; return; }
      elapsed += 0.1; ambience(0.1); draw();
    }, 100);
  }

  /* ---- the handheld's model ---- */
  function modelFallback(id = chosen()) {
    views.set(id, 'failed');
    section.querySelector(`.p2-device[data-model="${id}"] [data-p2-model-view]`)?.setAttribute('aria-hidden', 'true');
    if (id !== chosen()) return;
    modelView = null;
    handheld.dataset.p2Model = 'fallback';
  }
  async function loadModel() {
    const id = chosen();
    const canvas = section.querySelector(`.p2-device[data-model="${id}"] [data-p2-model-view]`);
    if (!canvas || !handheldScreen) return;
    const known = views.get(id);
    modelView = known && known !== 'failed' && known !== 'loading' ? known : null;
    handheld.dataset.p2Model = modelView ? 'ready' : known === 'failed' ? 'fallback' : 'loading';
    if (modelView) { modelView.updateScreen(); return; }
    if (known) return;
    views.set(id, 'loading');
    canvas.addEventListener('webglcontextlost', () => modelFallback(id));
    try {
      const d = deviceList.find(item => item.id === id) || {};
      const { mount } = await import('./pixel2.js');
      const view = await mount(canvas, {
        glb: d.glb, studio: d.studio, screenSource: handheldScreen, turntable: false, interactive: false, needsGpu: true,
        pose: { pitch: 0.035, yaw: -0.28, roll: -0.015 }
      });
      if (views.get(id) === 'failed') return;
      views.set(id, view);
      canvas.removeAttribute('aria-hidden');
      if (id !== chosen()) return;
      modelView = view;
      modelView.updateScreen();
      handheld.dataset.p2Model = 'ready';
    } catch { modelFallback(id); }
  }
  new MutationObserver(() => { if (modelWanted) loadModel(); })
    .observe(document.documentElement, { attributes: true, attributeFilter: ['data-device'] });

  /* ---- the phone: the Player 2 page, and its pad ---- */
  /* The buttons the page says are held. START starts and pauses, SELECT
   * begins again, and while the game waits any button starts it: a thumb
   * that lands on the pad plays. */
  function onPad(mask) {
    const pressed = mask & ~down;
    down = mask;
    if (down !== capsHeld) drawCaps();
    if (!loaded) return;
    if (pressed & SELECT) { fresh(); return; }
    if (!running) { if (pressed) { start(); if (running) hit = pressed & (A | B); } return; }
    pad = mask & ~START; hit |= pressed & ~START;
    if (pressed & START) toggle();
  }
  /* ---- the keyboard's guide ----
   * Its caps are the play page's: which key is which button from its table
   * (pad.js, KEYS), the drawing from its pixel art (art.js). So a key that is
   * shown is the key the phone's page takes. A cap lights with its button,
   * whatever holds it, a key here or a finger on the pad. */
  const CAP_CELL = 2;
  const caps = section.querySelectorAll('[data-p2-cap]');
  let capsHeld = -1;
  function drawCaps(all) {
    const inside = page.contentWindow, art = inside && inside.P2ART, table = inside && inside.P2PAD;
    if (!art || !table || !table.KEYS) return;
    const ratio = Math.max(1, Math.round(window.devicePixelRatio || 1)), set = night.matches ? 'ink' : 'beard';
    for (const cap of caps) {
      const key = table.KEYS.find(k => k.id === cap.dataset.p2Cap), bit = key ? table.BIT[key.id] : 0;
      const held = (down & bit) !== 0;
      if (!all && held === ((capsHeld & bit) !== 0)) continue;
      const name = key ? key.cap : cap.dataset.p2Cap;
      const rows = (art.s[held ? `cap-${name}-held` : `${set}-cap-${name}`] || []).map(r => r.replace(/(\D)(\d+)/g, (m, c, n) => c.repeat(+n)));
      if (!rows.length) continue;
      cap.dataset.held = held ? 'yes' : 'no';
      const cell = CAP_CELL * ratio, g = cap.getContext('2d');
      cap.width = rows[0].length * cell; cap.height = rows.length * cell;
      cap.style.width = `${rows[0].length * CAP_CELL}px`; cap.style.height = `${rows.length * CAP_CELL}px`;
      rows.forEach((row, y) => [...row].forEach((c, x) => {
        if (c === '.') return;
        g.fillStyle = c === 'X' ? art.pal.s : art.pal[c];
        g.fillRect(x * cell, y * cell, cell, cell);
      }));
    }
    capsHeld = down;
  }
  function showKeys() {
    if (!guide) return;
    guide.classList.toggle('on', running);
    lamp.textContent = running ? t('Playing with your keyboard') : t('Press X to play with your keyboard');
    lamp.parentElement.style.visibility = motionBlocked ? 'hidden' : '';
    // The caps on the phone's pad with it
    const inside = page.contentWindow;
    if (demo && inside) inside.dispatchEvent(new inside.CustomEvent('keyslamp', { detail: running }));
  }

  // Esc: the game waits, and the keyboard is the site's page's again. With the
  // focus left on the phone, after a click on its pad, the arrows were the
  // pad's still and scrolled nothing
  function giveBack() {
    if (running) stop(t('Paused. Resume when you are ready.'));
    if (phone.contains(document.activeElement)) { document.activeElement.blur(); window.focus(); }
  }
  function pageReady() {
    const inside = page.contentWindow;
    demo = inside && inside.P2DEMO;
    if (!demo) return;
    demo.onpad = onPad;
    demo.onopen = () => { palDue = true; draw(); };
    // A touch on the picture is the site's page's, so a thumb there scrolls
    // it: a pane of this page over the picture's place in the phone's
    const view = inside.document.getElementById('view');
    const cover = () => {
      const r = view.getBoundingClientRect();
      scrollPane.style.cssText = r.width ? `left:${page.offsetLeft + r.left}px;top:${page.offsetTop + r.top}px;width:${r.width}px;height:${r.height}px` : 'display:none';
    };
    if (view && scrollPane && inside.ResizeObserver) {
      new inside.ResizeObserver(cover).observe(view);
      new inside.ResizeObserver(cover).observe(inside.document.documentElement);
    }
    // The keyboard in the phone's page; leaving it lets go
    inside.addEventListener('blur', left);
    // A press on the pad plays, and the pad keeps a press from moving the
    // focus: where the browser left it outside the phone's page, the
    // phone's frame takes it once the press is done, so the keys follow
    inside.document.addEventListener('pointerdown', () => setTimeout(() => {
      if (!inside.document.hasFocus() && document.activeElement !== phone) phone.focus({ preventScroll: true });
    }, 0));
    inside.document.addEventListener('keydown', event => {
      if (event.code === 'Escape') giveBack();
      // A keyboard is there after all, on a tablet: its guide with it
      if (guide && inside.P2PAD.keyBit(event)) guide.classList.add('used');
    });
    section.dataset.p2Demo = 'ready';
    drawCaps(true);
    showKeys();
    if (demo.open) demo.onopen();
  }
  function left() {
    setTimeout(() => {
      if (document.hasFocus()) return;
      if (running) stop(t('Paused when you left the page.')); else releaseAll();
      // The keys went on to the phone's page from here, so that page had no
      // focus to lose and holds them still: it is told to let go
      const inside = page.contentWindow;
      // (once: its answer, the empty pad, comes at once, if it can answer)
      if (down && demo && inside) { down = 0; inside.dispatchEvent(new inside.Event('blur')); }
    }, 0);
  }
  // The keyboard: its keys go to the page in the phone, which knows them
  // (the arrows, X and Z, Enter, Shift). With the focus on the phone's frame
  // they always do, so a key there starts the game. Once the game runs they
  // do from anywhere on this page: a click on the pad plays but leaves the
  // focus where it was (the pad keeps a press from moving it), and the
  // arrows must steer Zyper then, not scroll this page under him. A field
  // keeps its typing, and a link or a button its own Enter and Space. A key
  // let go always goes on, so none stays held in the phone's page.
  const field = el => Boolean(el && el.closest && el.closest('input, textarea, select, [contenteditable]'));
  const control = el => Boolean(el && el.closest && el.closest('a[href], button, summary'));
  // With the phone in view, X, Z and Enter start the game with no click
  // first: they do nothing else on this page. The arrows and Space scroll it
  // until the game runs, and Shift is half of other keys.
  const inView = () => { const r = phone.getBoundingClientRect(); return Math.min(r.bottom, innerHeight) - Math.max(r.top, 0) > r.height / 2; };
  const starts = event => {
    const pads = page.contentWindow && page.contentWindow.P2PAD;
    return Boolean(pads && pads.keyBit) && !event.repeat && !event.shiftKey && (pads.keyBit(event) & (A | B | START)) !== 0 && inView();
  };
  for (const kind of ['keydown', 'keyup']) document.addEventListener(kind, event => {
    if (event.altKey || event.ctrlKey || event.metaKey) return;
    if (event.target !== phone && kind === 'keydown') {
      if (field(event.target) || !(running || starts(event))) return;
      if (control(event.target) && (event.code === 'Enter' || event.code === 'Space')) return;
    }
    if (kind === 'keydown' && event.code === 'Escape') { event.preventDefault(); giveBack(); return; }
    const inside = page.contentWindow;
    if (!demo || !inside) return;
    const copy = new inside.KeyboardEvent(kind, { key: event.key, code: event.code, repeat: event.repeat, bubbles: true, cancelable: true });
    inside.document.dispatchEvent(copy);
    if (copy.defaultPrevented) event.preventDefault();
  });
  // The focus gone from the phone lets go of its keys; not when it went into
  // the phone's own page, which holds them itself from there
  phone.addEventListener('focusout', event => {
    if (phone.contains(event.relatedTarget)) return;
    setTimeout(() => {
      const inside = page.contentWindow;
      if (document.activeElement !== page && document.activeElement !== phone && demo && inside) inside.dispatchEvent(new inside.Event('blur'));
    }, 0);
  });
  play.addEventListener('click', () => { toggle(); if (running) phone.focus({ preventScroll: true }); });
  reset.addEventListener('click', fresh);
  window.addEventListener('blur', left);
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) idle();
    else if (running) stop(t('Paused when you left the page.'));
    else { clearInterval(idleTimer); idleTimer = 0; }
  });
  document.addEventListener('zyperos-motion', event => {
    motionBlocked = Boolean(event.detail?.paused) && !reduce.matches;
    if (!loaded) return;
    if (event.detail?.paused) stop(motionBlocked ? t('Press Play under the handhelds at the top to resume.') : t('Motion is paused. Select Start to play.'));
    else { showControls(t('Select Start to play.')); idle(); }
  });
  reduce.addEventListener('change', () => {
    motionBlocked = document.documentElement.classList.contains('motion-paused') && !reduce.matches;
    if (loaded) stop(t('Motion settings changed. Select Start to play.'));
  });
  night.addEventListener('change', () => { drawCaps(true); if (loaded) { setColors(); draw(); } });

  /* ---- the load: when the section comes near ---- */
  function script(src) {
    return new Promise((resolve, reject) => {
      const s = document.createElement('script');
      s.src = src; s.onload = resolve; s.onerror = reject;
      document.head.append(s);
    });
  }
  async function load() {
    section.dataset.p2Demo = 'loading';
    page.addEventListener('load', pageReady);
    const lang = document.documentElement.lang || 'en';
    page.src = new URL(`play-demo/${page.dataset.p2Langs.split(' ').includes(lang) ? lang : 'en'}.html`, document.baseURI).href;
    try {
      await script(new URL('player-two-art.js', document.baseURI).href);
      setArt(window.P2FETCH);
    } catch {
      status.textContent = t('The demo could not load. Reload the page to try again.');
      return;
    }
    loaded = true;
    phone.tabIndex = 0;
    section.querySelector('.p2-demo-actions').hidden = false;
    if (guide) guide.hidden = false;
    section.querySelectorAll('.p2-game-fallback').forEach(fallback => { fallback.hidden = true; });
    handheldScreen.hidden = false;
    fresh();
    // What tools/site-p2-check.py reads and steps; the page itself never does
    window.p2fetch = {
      get state() {
        return {
          running, started, complete, visible, motionBlocked, score, party: Boolean(partyAt), elapsed, pad, sent: demo ? demo.sent : 0,
          players: players.map(p => ({ x: p.x, y: p.y, face: p.face, mode: p.mode, count: p.count, pose: pose(p) })),
          bubbles: bubbles.map(b => b && { toy: b.toy, ...bubbleAt(b) }),
        };
      },
      step(seconds, unseen) { for (let s = 0; s < seconds && running; s += STEP) update(STEP); if (!unseen) draw(); },
      pixels: () => fb,
    };
  }
  status.textContent = t('The demo loads when you reach it.');
  if ('IntersectionObserver' in window) {
    new IntersectionObserver(entries => {
      // Out of view and back between two reports comes as two entries, the oldest
      // first: the last one is how it is now
      visible = entries[entries.length - 1].isIntersecting;
      clearTimeout(leaving); leaving = 0;
      if (visible) {
        // At the end there is nothing to press: it goes on where it was
        if (awayAtEnd) { awayAtEnd = false; start(); } else if (!running) idle();
      } else if (running) {
        // Not for a moment's: a phone turned round, or its address bar
        leaving = setTimeout(() => {
          if (visible || !running) return;
          awayAtEnd = Boolean(partyAt);
          stop(t('Paused while the demo is out of view.'));
        }, 300);
      }
    }, { threshold: 0 }).observe(section.querySelector('.p2-stage'));
    const near = new IntersectionObserver(entries => {
      if (!entries.some(entry => entry.isIntersecting)) return;
      near.disconnect(); load(); modelWanted = true; loadModel();
    }, { rootMargin: '600px' });
    near.observe(section);
  } else { load(); modelWanted = true; loadModel(); }
})();
