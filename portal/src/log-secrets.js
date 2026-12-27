// What a person signs in with, out of a text log before it is kept. The
// handheld hides these in its own logs (src/logpack.c), but people also send
// what they wrote or copied by hand: the settings, a list of them, a Wi-Fi file.
//
// The settings' own rule (secret_key in src/db.c): a key that ends in .token,
// .password or .key holds a secret. The names of the two accounts go too, as
// they do from the handheld's logs. Beside the settings only what is surely a
// password goes: password=..., psk="...", a sign-in in an address. "token
// expired" and "wrong password" are a log's own words, and stay. What is found
// is counted and nothing else: it is in no log, answer or row.

export const HIDDEN = "[hidden]";
// The settings' keys as they are named today, found with nothing between the
// key and its value too, as a program that prints a database's words shows them
const OURS = "(?:ss\\.password|ss\\.user|ra\\.token|ra\\.user|sgdb\\.key|sync\\.api\\.key)";
// Any key that follows the rule, the ones of a later version with it
const RULE = "[a-z][\\w-]*(?:\\.[\\w-]+)*\\.(?:token|password|key)";
const NAMED = "(?:[\\w-]*[_-])?(?:password|passwd|passphrase|psk)";
const OURS_IN = new RegExp(OURS, "i");
const QUOTED = `'(?:[^'\\r\\n]|'')*'|"(?:[^"\\\\\\r\\n]|\\\\.)*"`;
// A key with its closing quote, then what stands between it and the value. A
// gap has a bound, since two without one, side by side, take minutes on a long
// run of spaces. No run is longer than it: hideSecrets makes those short first
const GAP = "[\\t\\v\\f ]{0,60}", HEAD = key => `((?<![\\w./-])${key}["'\`]?)`, MARK = `(${GAP}[=:,|\\t]${GAP})`;
const re = (s, flags = "gi") => new RegExp(s, flags);
// The spaces of plain text, inside [ ]. Not \s: a file is read one byte a
// character here, and \s has the byte A0 in it, which is the end of a letter
// like \u00e0 in UTF-8, and such a letter can be in a password
const SP = "\\t-\\r ";

// The value ends by itself: a quoted one, or a word of an address
const VALUES = [
  // {"key":"ss.password","value":"..."}: a row, with its columns' names
  re(`${HEAD(`(?:${OURS}|${RULE})`)}(${GAP},${GAP}["'\`]?value["'\`]?${GAP}[=:]${GAP})(${QUOTED}|[^${SP},}]+)`),
  // 'ss.password','...' and "ss.password": "..." : the value alone, and the rest of the line stays.
  // Words with a ":" after them are the next name, not a value
  re(`${HEAD(`(?:${OURS}|${RULE}|${NAMED})`)}${MARK}(${QUOTED})(?!${GAP}:)`),
  // ?password=...&: ScreenScraper's is ?ssid=name&sspassword=...
  re(`([?&](?:ssid|sspassword|devpassword|${NAMED}))(=)([^${SP}&"']+)`),
  // An address with a sign-in in it: https://name:password@host
  re(`(:)(\\/\\/)([^${SP}/@:]+:[^${SP}/@]+)(?=@)`),
];
// SET value='...' WHERE key='ss.password': the value stands before its key, so
// what is before the last key of a line is looked at, however far that is
const KEYS = re(`(?<![\\w./-])${OURS}`), BEFORE = re(`((?<![\\w.-])value["'\`]?)(${GAP}[=:]${GAP})(${QUOTED})`);
// Nothing says where the value ends, since a password can have spaces and any
// mark in it: it goes to the end of its line
const LINES = [
  // The key at the end of its line: the value is the next one, with "value =" before it or not
  re(`${HEAD(OURS)}${GAP},?${GAP}\\r?\\n${GAP}(?:["'\`]?value["'\`]?${GAP}[=:]${GAP})?`),
  // One of the settings' own, with a mark after it or with none
  re(`(?<![\\w./-])${OURS}["'\`]?${GAP}(?:,${GAP}["'\`]?value["'\`]?${GAP}[=:]|[=:,|]?)${GAP}`),
  // A later one, with a mark after it
  re(`${HEAD(RULE)}${GAP}[=|\\t]${GAP}`),
  re(`(?<![\\w./?&-])${NAMED}["'\`]?${GAP}=${GAP}`),
  // password: ... , where it starts its line. In a line it is a log's own word
  re(`^${GAP}["'\`]?${NAMED}["'\`]?${GAP}:${GAP}`, "gim"),
];
// Hidden already, here or on the handheld: "[hidden, 8 characters]" by its
// settings' list, a...c and *** in its logs
const GONE = /["'`]?(?:\[hidden(?:, \d+ characters)?\]|\*{3,}|[^\t-\r ]\.\.\.[^\t-\r ])["'`]?(?=[\t-\r ,;:|)\]}&]|$)/y;
// No value: marks and quotes alone, up to the end of the line
const NONE = /["'`=:,|()[\]{};\t-\r ]*?(?=[\r\n]|$)/y;
const at = (r, text, i) => { r.lastIndex = i; return r.test(text) ? r.lastIndex : -1; };

// The text with its secrets hidden, and how many there were
const WIDE = /[\t\v\f ]{61,}/g;
export function hideSecrets(whole) {
  let n = 0, text = whole.replace(WIDE, run => run.includes("\t") ? "\t" : " ");
  const value = (all, key, mark, v) => {
    if (at(GONE, v, 0) === v.length || !/[^\t-\r "'`=:,|()[\]{};]/.test(v)) return all;
    n++;
    const q = /^(["'])[^"']*\1$/.test(v) ? v[0] : "";
    return key + mark + q + HIDDEN + q;
  };
  for (const r of VALUES) text = text.replace(r, value);
  text = text.replace(/[^\r\n]+/g, line => {
    let last = 0;
    for (const m of line.matchAll(KEYS)) last = m.index;
    return last ? line.slice(0, last).replace(BEFORE, value) + line.slice(last) : line;
  });
  for (const r of LINES) {
    const out = [];
    let done = 0;
    r.lastIndex = 0;
    while (r.test(text)) {
      const from = r.lastIndex, past = at(GONE, text, from);
      // One that is hidden: the search goes on right after it, for another one on its line
      if (past > 0) { r.lastIndex = past; continue; }
      if (at(NONE, text, from) >= 0) continue;
      LINE_END.lastIndex = from;
      const to = LINE_END.exec(text).index;
      out.push(text.slice(done, from), HIDDEN);
      n++; r.lastIndex = done = to;
    }
    if (done) text = out.join("") + text.slice(done);
  }
  return { text: n ? text : whole, n };
}
const LINE_END = /[\r\n]|$/g;

// The same for a file's bytes. A log can have 10 MB, and a line with one of
// these words is rare in it: only such a line, with the next one, is worked
// on. One byte is one character here, so what is not UTF-8 stays as it was,
// and the names looked for are plain ASCII. "ssid=" and ".user" alone are a
// thousand lines of a handheld's logs, so they stand here as the rules want them
const MAYBE = /passw|passphrase|psk|\.(?:token|key)|(?:ss|ra)\.user|[?&]ssid=|:\/\/[^\t-\r /@]+@/gi;
export function hideInBytes(b) {
  const text = new TextDecoder("latin1").decode(b), parts = [];
  let done = 0, n = 0;
  MAYBE.lastIndex = 0;
  for (let m; (m = MAYBE.exec(text));) {
    const from = Math.max(done, text.lastIndexOf("\n", m.index) + 1);
    let to = text.indexOf("\n", m.index);
    if (to >= 0) to = text.indexOf("\n", to + 1);
    if (to < 0) to = b.length;
    // The next line can have a key of its own, whose value is on the line after it
    for (let k; to < b.length && (k = text.lastIndexOf("\n", to - 1) + 1, OURS_IN.test(text.slice(k, to)));) { const e = text.indexOf("\n", to + 1); to = e < 0 ? b.length : e; }
    let s = "";
    for (let i = from; i < to; i += 32768) s += String.fromCharCode(...b.subarray(i, Math.min(to, i + 32768)));
    const r = hideSecrets(s);
    if (r.n) { n += r.n; parts.push(b.subarray(done, from), Uint8Array.from(r.text, c => c.charCodeAt(0))); done = to; }
    MAYBE.lastIndex = Math.max(to, m.index + 1);
  }
  if (!n) return { bytes: b, n };
  parts.push(b.subarray(done));
  const out = new Uint8Array(parts.reduce((a, x) => a + x.length, 0));
  let o = 0;
  for (const x of parts) { out.set(x, o); o += x.length; }
  return { bytes: out, n };
}

// The handheld's settings file itself, or a copy of it (zyperos.db, library.db):
// a database, whose words cannot be taken out here without breaking it
const SQLITE = "SQLite format 3";
export const isDatabase = b => b.length > 16 && String.fromCharCode(...b.subarray(0, 15)) === SQLITE;
export const DB_NAME = /\.(?:db|sqlite3?)(?:-wal|-journal)?$/i;
// One of its names, or a Wi-Fi file's, in an archive
export const secretName = n => /(?:^|[\\/])(?:(?:zyperos|library)\.db|wpa_supplicant|[^\\/]*\.nmconnection)[^\\/]*$/i.test(n);

// A text file of an archive, looked at as it unpacks: a piece at a time, each
// with the last lines of the one before, so a key and its value stay together.
// found: "secret", "database", or null. room: how much text of the whole archive is
// read, for all its Looks together: the Worker has little processor time for a
// request. Under 0 the archive has more, and archiveProblem refuses it: nobody is
// left to think that all of it was searched. A handheld's own pack must always go
// in: test/log-secrets.test.js makes the largest one from the limits in
// src/logcap.h and src/logpack.h, and is red when it does not
export const LOOK_MB = 32;
export const lookRoom = (bytes = LOOK_MB * 1048576) => ({ left: bytes });
// What is searched while the sender waits. A Worker has about 10 ms of processor
// time for a request, so what has more is kept first and searched in a request of
// its own (searchLog in src/media.js): an upload cannot end for the search
export const SOON = 128 * 1024;
const PIECE = 1024 * 1024;
const noZeros = b => { const out = new Uint8Array(b.length); let n = 0; for (let i = 0; i < b.length; i++) if (b[i]) out[n++] = b[i]; return out.subarray(0, n); };
export class Look {
  constructor(room = lookRoom()) { this.room = room; this.parts = []; this.n = 0; this.first = true; this.found = null; }
  push(b) {
    if (this.found) return;
    this.room.left -= b.length;
    // Its end is missing here: half a line could look like a sign-in that is hidden whole
    if (this.room.left < 0) { this.cut = true; return; }
    this.parts.push(b.slice()); this.n += b.length;
    if (this.n >= PIECE) this.read(false);
  }
  end() { if (!this.found && this.n && !this.cut) this.read(true); return this.found; }
  read(last) {
    const b = new Uint8Array(this.n);
    let o = 0;
    for (const x of this.parts) { b.set(x, o); o += x.length; }
    if (this.first && isDatabase(b)) { this.found = "database"; return; }
    this.first = false;
    // A piece can end inside "[hidden]", and half of it looks like a sign-in: a line that
    // is not whole is read with the next piece, unless it is too long to be kept for it
    const end = b.lastIndexOf(10) + 1, whole = last || b.length - end > 65536 ? b : b.subarray(0, end);
    // Windows' Notepad can save text as UTF-16: without its zero bytes it is the
    // same words. As it came too, since a zero can also stand between two words
    if (hideInBytes(whole).n || (whole.includes(0) && hideInBytes(noZeros(whole)).n)) { this.found = "secret"; return; }
    if (last) return;
    // The last two lines go with the next piece, and at most 64 KB of them
    let at = b.length;
    for (let k = 0; k < 3 && at > 0; k++) at = b.lastIndexOf(10, at - 1);
    const rest = b.slice(Math.max(at + 1, b.length - 65536));
    this.parts = [rest]; this.n = rest.length;
  }
}
