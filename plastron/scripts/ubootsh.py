# SPDX-License-Identifier: GPL-2.0-or-later
"""The part of U-Boot's hush that plastron's boot scripts use, enough for a
check to run one on a made-up card and read what it leaves: the variables
(the kernel's line in bootargs) and the files it loaded where.

Statements a line, or several split by "; "; a condition may run over lines
that end in "&&". Commands: setenv, setexpr (a register read gives what the
check says that address holds; & | + - on numbers, kept in hex without 0x,
as U-Boot keeps them), itest (== and != on numbers), test (-n, -z, =, !=),
load and size (true when the card has the file; load keeps what went to each
address), mw.b (one byte in or right behind such a file), env import -t (the
KEY=VALUE lines of the file last loaded at that address, as many bytes as the
line says, only the names given when there are any, a name given but not in
the file removed, as U-Boot's himport_r does; -r after it takes Windows' line
ends too, whose mark else stays in the value, and leaves as many old bytes
behind the text, which a last line without its line end gets), and unlz4. Any
other command (mw.l, fdt, booti, zypmicrst) changes nothing here. A condition
with a command this does not know raises, so a check never passes on a line
it could not run.

    sh = Hush({'slot': 'a'}, card={'/brick-boot.txt': 'zy_handheld=brickpro\\n'},
              mem={'0x07000114': 0}).run(open('boot.cmd').read())
    sh.env['bootargs'], sh.loaded['${fdt_addr_r}']
"""
import re


class Hush:
    def __init__(self, env=None, card=None, mem=None):
        self.env = dict(env or {})
        self.card = dict(card or {})      # path on the boot partition -> text
        self.mem = dict(mem or {})        # address -> value, for setexpr's *ADDR
        self.loaded = {}                  # the address as written -> path loaded there
        self.loads = []                   # every file loaded, in order
        self._at = {}                     # the address as expanded -> its text, as mw.b left it

    def expand(self, text):
        return re.sub(r'\$\{(\w+)\}', lambda m: self.env.get(m.group(1), ''), text)

    def words(self, text):
        out = []
        for m in re.finditer(r'"([^"]*)"|\'([^\']*)\'|(\S+)', text):
            out.append(m.group(2) if m.group(2) is not None else self.expand(m.group(1) if m.group(1) is not None else m.group(3)))
        return out

    @staticmethod
    def _num(s):
        return int(s, 16) if not s.startswith('0x') else int(s, 0)

    def _file(self, path):
        return path if path in self.card else None

    def command(self, text):
        """Run one command; its result, as hush's condition would take it"""
        w = self.words(text)
        raw = re.findall(r'"[^"]*"|\S+', text)
        if not w:
            return True
        op = w[0]
        if op == 'setenv':
            if len(w) == 2:
                self.env.pop(w[1], None)
            else:
                self.env[w[1]] = ' '.join(w[2:])
            return True
        if op.startswith('setexpr'):
            name, args = w[1], w[2:]
            if len(args) == 1:
                a = args[0]
                v = self.mem.get(a[1:], 0) if a.startswith('*') else self._num(a)
            elif len(args) == 3:
                a, o, b = self._num(args[0]), args[1], self._num(args[2])
                v = {'&': a & b, '|': a | b, '+': a + b, '-': a - b}[o]
            else:
                raise ValueError('a setexpr the check cannot run: %s' % text)
            self.env[name] = '%x' % v
            return True
        if op == 'itest':
            a, o, b = w[1], w[2], w[3]
            eq = self._num(a) == self._num(b)
            return eq if o == '==' else (not eq if o == '!=' else self._bad(text))
        if op == 'test':
            a = w[1:]
            if len(a) == 2 and a[0] in ('-n', '-z'):
                return (a[1] != '') == (a[0] == '-n')
            if len(a) == 3 and a[1] in ('=', '!='):
                return (a[0] == a[2]) == (a[1] == '=')
            return self._bad(text)
        if op in ('load', 'size'):
            path = w[-1]
            f = self._file(path)
            if f is None:
                return False
            self.env['filesize'] = '%x' % len(self.card[f])
            if op == 'load':
                self.loaded[raw[3]] = f
                self.loads.append(f)
                self._at[w[3]] = self.card[f]
            return True
        if op == 'mw.b' and len(w) == 3:
            at = self._num(w[1])
            for addr, t in self._at.items():
                i = at - self._num(addr)
                if 0 <= i <= len(t):
                    self._at[addr] = t[:i] + chr(self._num(w[2])) + t[i + 1:]
            return True
        if w[:2] == ['env', 'import']:
            a = w[2:]
            if a[:1] != ['-t']:
                return self._bad(text)
            crlf = a[1:2] == ['-r']
            if crlf:
                a = a[1:]
            addr, names = a[1], a[3:]
            text_in = self._at.get(addr, '')
            if len(a) > 2 and a[2] != '-':
                text_in = text_in[:self._num(a[2])]
            size, at, got = len(text_in), 0, {}
            if crlf:
                short = text_in.replace('\r\n', '\n')
                size = len(short)
                text_in = short + text_in[size:]
            while at < size:
                end = text_in.find('\n', at)
                end = len(text_in) if end < 0 else end
                k, eq, v = text_in[at:end].partition('=')
                at = end + 1
                if eq and k and not k.startswith('#'):
                    got[k] = v
            for k, v in got.items():
                if not names or k in names:
                    self.env[k] = v
            for k in names:
                if k not in got:
                    self.env.pop(k, None)
            return True
        if op == 'unlz4':
            return True
        if op in ('mw.l', 'fdt', 'booti', 'zypmicrst', 'source', 'echo'):
            return True
        return self._bad(text)

    @staticmethod
    def _bad(text):
        raise ValueError('a command the check cannot run: %s' % text)

    def cond(self, text):
        """A condition: commands joined by &&, each run in turn"""
        for part in re.split(r'\s*&&\s*', text.strip()):
            if not self.command(part):
                return False
        return True

    def statements(self, text):
        out, pend = [], ''
        for line in text.split('\n'):
            s = line.strip()
            if not s or s.startswith('#'):
                continue
            s = pend + s
            if s.endswith('&&'):
                pend = s + ' '
                continue
            pend = ''
            out += [t.strip() for t in re.split(r';\s+(?=(?:[^"\']|"[^"]*"|\'[^\']*\')*$)', s) if t.strip()]
        return out

    def run(self, text):
        stack = []          # each open if: (its branch runs, a branch of it ran)
        live = lambda: all(r for r, _ in stack)
        for t in self.statements(text):
            if t.startswith('if '):
                c = t[3:]
                c = c[:-1] if c.endswith(';') else c
                ran = live() and self.cond(c)
                stack.append((ran, ran))
            elif t == 'then':
                continue
            elif t.startswith('then '):
                if live():
                    self.command(t[5:])
            elif t == 'else':
                _, took = stack.pop()
                outer = live()
                stack.append((outer and not took, True))
            elif t == 'fi':
                stack.pop()
            elif live():
                self.command(t)
        if stack:
            raise ValueError('an if with no fi')
        return self
