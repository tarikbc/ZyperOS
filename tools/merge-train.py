#!/usr/bin/env python3
"""A merge train: several pull requests merged onto main at once, checked once.

    python3 tools/merge-train.py 281 283 284
                    merges each PR's head onto origin/main, in that order, in
                    a scratch worktree of its own; joins the check lists they
                    all add to (the Makefile's CHECKS and .PHONY, the table in
                    docs/building.md) and writes again what is generated
                    (tools/i18n.py, design/tools/designdef.py, Diatom's copies);
                    runs the gate: make preflight, which stops it at a quick
                    failure, then one make check, then CI's Linux job and its
                    device compile in Ubuntu 24.04 in Docker, under a check
                    slot; keeps the branch train-281-283-284 here
    python3 tools/merge-train.py --go-on DIR 281 283 284
                    after a gate of this very tree stopped with no verdict
                    (a time limit, a kill, a computer that went off): only
                    the checks with no verdict in DIR's logs run, once
    python3 tools/merge-train.py --second-run DIR --cause FILE 281 283 284 290
                    after a gate that was red in a check's own test script,
                    repaired by #290: that check runs again, the others
                    stand on DIR's logs (second_run has the conditions)
    python3 tools/merge-train.py --integrate-only 281 283 284
                    the merges alone, the worktree kept and its path printed:
                    what a test card is built from, before anything is checked
    python3 tools/merge-train.py --merge 281 283 284
                    the gate, then each PR merged on GitHub in that order
                    (gh pr merge N --merge), each still at the head the gate
                    took; a PR that needed its lists joined, or that GitHub
                    calls conflicting where git does not, gets main merged
                    into its branch first, as the train joined them, so main
                    ends at the tree the gate checked; stopped between two of
                    them, the same with the numbers left goes on from there,
                    the gate not run again when they make the tree it passed
    python3 tools/merge-train.py --push 281 283 284
                    the gate, then the branch pushed and its own pull request
                    opened, which merged with a merge commit lands the PRs
                    together
    --no-check      the merges and the generated files, no gate
    --no-docker     the gate without its Linux half (make check alone)
    --recheck       run the gate even when the tree they make passed it
    --keep          the worktree stays (its path is printed)
    --name NAME     the train's branch (train-<numbers>, -2 and on if taken)

Merged one at a time, every merge to main sent each other open pull request
back to merge main, write the strings again and run the whole make check
(twenty minutes and more on a loaded Mac, 35 on CI), and the files they all
add a line to conflicted after each merge: on 2026-11-20 #421 twice, #422 and
#428 once, each a new CI run. The train merges them in one go. A conflict in
a file a generator writes whole (src/i18n_ids.h, res/web/i18n/,
src/design.h ...) is settled by writing the file again from the merged
sources; one in a check list (the Makefile's CHECKS and .PHONY, made only of
names, or docs/building.md's rows of checks) by keeping both sides' names and
rows, the table written again after the merges where tools/building-doc.py
writes it; a conflict anywhere else, or in a list's prose or rules, stops
the train at that PR, which then needs main merged in by hand.

The gate is the CI the PRs would have had, here and once for all: a fresh
worktree, so a fresh build-native/ (no object of another tree's), every
screen in English on every handheld first (tools/i18n-shots.py --english),
make preflight on this Mac (every check whose usual time is under a minute,
on every core: a few minutes), either of which ends it at a failure, then
make check on this Mac, and the Linux
job's own commands (read from
.github/workflows/check.yml: check-linux's make check with its CHECKS_SKIP,
and the devices job's make check-device-compile) in ubuntu:24.04 set up by
tools/ubuntu-setup.sh, the image built once and kept (zyperos-ubuntu-ci,
tagged by that script's hash), on a copy of the tree, as a user that is not
root as on CI's runner, under Docker's default seccomp profile
(tools/vendor/moby-seccomp) with the one rule Playwright's Docker guide adds
for Chrome's sandbox (check-portal, check-play): user namespaces, which the
runner's VM allows and the default profile refuses a container, and with
--init, which reaps the processes Chrome leaves. arm64 on an Apple Mac,
where CI is x86_64. It takes
one of the check slots first (/tmp/zyperos-check-1 or -2, an owner file,
looking every 30 s while both are taken, saying who holds them every 5
minutes, and stopping the train after 15, --slot-wait MIN), and lets it go
when it ends; a heavy check's wait inside make check, which check-run says
in its log with who holds the slot, is said here too, every 5 minutes. CHECK_JOBS goes to both as it is (Docker: 4 unless it is set).
Under that slot and before make check it builds Gambatte for this Mac if
this user's cache has none for the pinned commit and patches
(tools/gblink-core.sh; built once, then found by every worktree), so
check-gblink and check-link-core run in the gate and do not skip; the
report names each check that said it skipped (check-run's "skip" lines).
While it runs it says whether checks that measure time do (tools/calm.py), so
others' small jobs may run beside the rest of it: the runner says it for this
Mac, the train for the runner in Ubuntu, whose lane waits for the answer. A
train that is killed leaves nothing that counts.

check-i18n-shots, every screen in every language on every handheld, was 90
of a gate's 150 minutes, shot whole on this Mac and again in Ubuntu
(2026-12-24). A gate with both halves shoots each once: one part in Ubuntu,
the other here (SHOTS_PARTS; tools/i18n-shots.py --part), every other check
whole in both. Each half says what it shot, and the gate holds that to what
the tree's own list gives each part (--parts, which fails unless the parts
together are the whole list), so a half that skipped, or shot another list,
fails the train; the report says which half shot what. What only one of the
two systems would show, in what the other shot, is not seen here: of 26
gates that shot both whole, the two gave another verdict once, for one
pixel in English, which Ubuntu still shoots whole. --no-docker shoots them
all here.

Each half is held to the tree's own list of checks, asked of its Makefile
before the gate (CHECKS, without what the Linux job's command leaves out): a
check with no line of its own in the half's log, or a count at the run's end
that is not the list's, fails the gate, whatever status the run ended with.
The record keeps the numbers of both halves; one from before they were counted
is not taken for a gate that passed.
CHECKS_SKIP, CHECK_SHARD and SHOTS_PART in the train's own environment are
taken out, and that is said.

A failed preflight stops the train there, every failure of it said at
once with its check's log: five of seven failed trains of one night were
checks that fail in under three seconds, each found only at the end of a
75-minute train. The checks it ran run again in make check; it replaces
none. Each check has a time limit (tools/check-run.py), so a check that
hangs fails at its limit and the rest still say their verdicts; the Docker
half keeps its checks' times between trains in a record of its own
(linux-times/ in the folder below), as a check there takes longer than here.

Every check that fails a train goes in the flake register (failures.tsv in
the folder below: the check, the date, the train, where, the first FAIL line
of its log). One that failed a train before within SEEN_DAYS (14) days is
said in the report and at the end, "SEEN BEFORE: root-fix required", with
the earlier dates: a second failure is a cause to find and fix, never a
train to run again until it passes. Nothing here runs a check twice.

What it found is kept (~/Library/Caches/ZyperOS/merge-train, a report and
its record): the base, each PR's head, the train's tree, each part's verdict
and time. --merge with the same main and heads as a gate that passed merges
without running it again, so the gate can run before a test card is built
and the merge after the card is tested. --merge refuses if a PR's head
moved since, and stops at the first PR whose merge does not land the tree
the gate checked.

If main moved since, --merge looks at what moved. The Board's files
(RECHECKED below) are read by a few quick checks alone, a few seconds
together, so when nothing else differs (a renamed file counts under both its
names) the train merges its PRs again onto the new main, holds the result to
the tree the gate checked, runs those checks on it, and merges, saying so in
its report; main moving again is looked at again. Anything else that moved
stops it: run it again. RECHECKED is held to the gate by every gate: the
Linux half runs make check without the checks listed there, looks at which
of those files were read all the same (their access times), then runs the
listed ones, and a file read by a check that is not listed fails the train.
It sees a file opened, not one only named (git ls-files), nor the checks
only a Mac runs. A gate without that half (--no-docker), or kept from before
it looked, has proved nothing of the list: then any move stops the train.

Small trains: --merge takes SMALL (4) PRs a train at most (--small N), the
rest in trains of their own after it, one after the other. A failed gate
is looked into PR by PR (--no-bisect leaves it): each failed check runs
again where it failed (here, or in Ubuntu) on main alone and on main with
each PR alone; a PR whose tree fails it, where main's does not, is its
cause, said in the report and left out (check-i18n-shots in English alone,
a tenth of its pictures, when all it failed was English's own: a string no
shot draws, or an English shot; whole, its look took five to seven hours on
2026-12-20 and 2026-12-24), and with --merge a train of the
rest runs from the start, the whole gate again. A check main fails too, or
one no PR fails alone (a flake, or two PRs together), leaves out nothing:
its cause is a root fix, never a run again until it passes. Each tree runs
each check once.

Nothing is pushed without --push or --merge, and main is never pushed to:
--merge merges each PR on GitHub, and pushes only a merge of main into a
PR's own branch. Merged with a merge commit (gh pr merge N --merge; not a
squash or a rebase), each PR's commits are in main and GitHub marks each PR
merged. Needs git 2.38 or later and gh, and Docker for the Linux half.
"""
import argparse
import contextlib
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import platform
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import calm  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]

# The files a generator writes whole, by the generator: a conflict in one of
# these is settled by running it over the merged sources. Not the files it
# writes a part of (DESIGN.md's tables, the pages' CSS blocks): a conflict
# there may be in the prose around, and is a hand's.
GENERATED = {
    ("python3", "tools/i18n.py"): ("src/i18n_ids.h", "src/i18n_tables.c", "res/web/i18n/"),
    ("python3", "design/tools/designdef.py"): ("src/design.h", "src/ds/layout.h", "design/mock/tokens.js",
                                        "diatom/port/design.h"),
    # Diatom's copies of the launcher's files, from their merged sources
    ("python3", "diatom/tools/check-copies.py", "--write"): (
        "diatom/port/osdbar.c", "diatom/port/osdbar.h", "diatom/port/themefile.c", "diatom/port/themefile.h",
        "diatom/port/panelgamma.c", "diatom/port/panelgamma.h", "diatom/port/panelgamma_sunxi.h",
        "diatom/src/p2share.h", "diatom/src/eqdsp.h", "diatom/port/boost.h", "diatom/port/xrunburst.h",
        "diatom/port/canvasfit.h", "diatom/src/homehold.h"),
}

# The lists every PR that adds a check adds a line to, side by side: joined
# (join_makefile, join_rows), never chosen between
LISTS = ("Makefile", "docs/building.md")

# Written after the merges, not to settle a conflict: a part of a file, whose
# other parts are a hand's. docs/building.md's table of checks, once each
# check has its own file in mk/checks (tools/building-doc.py), joined rows
# put back in the names' order
AFTER = [(("python3", "tools/building-doc.py", "--write"), ("docs/building.md",))]

# What may move on main while a gate runs, and each gated check that reads
# it: the Board (its own tests are make check-board, not in the gate), the
# script that reports to it and its pull request workflow. The one list of
# them: the merges on a main that moved go by it (merge_on_github), the
# Linux half proves it (reads_script), check-mergetrain holds its names
RECHECKED = {
    "portal/": ("check-design", "check-design-files", "check-writer-names", "check-db-close",
                "check-scratch"),
    "tools/board-report.py": ("check-writer-names", "check-db-close", "check-scratch"),
    ".github/workflows/pr-board.yml": ("check-writer-names",),
}
# The gate's part that says no other check read them
PROOF = "the files RECHECKED lists, read by its checks alone"

# The language pictures' check and the part of them each half of a gate
# shoots. The first part, every English shot in it, is Ubuntu's: the strings
# no shot draws are read there, and the room on a taller canvas is measured
# with Pillow, which the image has and a Mac may not
SHOTS = "check-i18n-shots"
SHOTS_PARTS = {"Linux": (1, 2), "macOS": (2, 2)}
# The gate's part that says the two shot the whole list
SHOTS_PROOF = "the language pictures, each once"

# In the train's own folder (zyperos-train-...) while it rests on the gate of
# another: that gate's record, so who watches the folder waits for no gate here
RESTS_ON = "rests-on"

SLOTS = [Path("/tmp/zyperos-check-1"), Path("/tmp/zyperos-check-2")]
# While a slot is waited for: who holds them said every SAY_EVERY s; the
# train stops after SLOT_WAIT s (--slot-wait MIN)
# A train's PRs at most with --merge (--small N): the rest go in trains of
# their own after it
SMALL = 4
SAY_EVERY = 300
SLOT_WAIT = 15 * 60
POLL = 30
IMAGE = "zyperos-ubuntu-ci"
if sys.platform == "darwin":
    KEPT = Path.home() / "Library" / "Caches" / "ZyperOS" / "merge-train"
else:
    KEPT = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "zyperos" / "merge-train"
# Every check that failed a train, a line each (the flake register), and
# how far back a second failure of the same check counts
FAILURES = KEPT / "failures.tsv"
SEEN_DAYS = 14
# The Docker half's own record of its checks' times (tools/check-run.py's
# limits): a check in Ubuntu on this Mac's Docker takes longer than here
LINUX_TIMES = KEPT / "linux-times"


class Stop(Exception):
    """The train stops here, said why"""


def git(*args, cwd=None, check=True, capture=True, env=None):
    r = subprocess.run(["git", *args], cwd=cwd or ROOT, text=True, env=env,
                       stdout=subprocess.PIPE if capture else None,
                       stderr=subprocess.PIPE if capture else None)
    if check and r.returncode:
        raise Stop("git %s: %s" % (" ".join(args), (r.stderr or "").strip()))
    return r


def main_ref(name):
    """Where this train keeps the main it fetched. Every worktree of a
    repository shares refs/remotes/origin/main, and git stops a fetch that
    finds it written by another one in between ("cannot lock ref ... is at
    X but expected Y"), so nothing but this train writes here"""
    return "refs/train/%s/main" % name


def fetch_main(name, *more, base="main"):
    """The base branch as GitHub has it now, with more refs beside it: its
    commit. An empty --refmap keeps the shared ref out of it, which git
    writes too whatever ref is asked for; --no-tags the shared tags"""
    git("fetch", "-q", "--no-tags", "--refmap=", "origin", "+refs/heads/%s:%s" % (base, main_ref(name)), *more)
    return git("rev-parse", main_ref(name)).stdout.strip()


def gh_json(*args):
    r = subprocess.run(["gh", *args], cwd=ROOT, text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE)
    if r.returncode:
        raise Stop("gh %s: %s" % (" ".join(args), r.stderr.strip()))
    return json.loads(r.stdout)


def generated(path):
    """The generator whose output path is, or None"""
    for gen, outs in GENERATED.items():
        if any(path == o or (o.endswith("/") and path.startswith(o)) for o in outs):
            return gen
    return None


def regenerate(tree, gens):
    for gen in gens:
        if (tree / gen[1]).is_file():
            r = subprocess.run(list(gen), cwd=tree, text=True, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT)
            if r.returncode:
                print(r.stdout[-2000:], file=sys.stderr)
                raise Stop("%s failed" % " ".join(gen))


def ignored(tree, path):
    """Whether the train's .gitignore keeps path out (src/i18n_tables.c,
    since the build writes it)"""
    return git("check-ignore", "-q", "--no-index", "--", path, cwd=tree, check=False).returncode == 0


# ---- the check lists ----------------------------------------------------------

# A conflict as git writes it with merge.conflictStyle=diff3: ours, the
# merge base's lines, theirs
HUNK = re.compile(r"^<<<<<<< [^\n]*\n(.*?)^\|\|\|\|\|\|\|[^\n]*\n(.*?)^=======\n(.*?)^>>>>>>> [^\n]*\n",
                  re.S | re.M)
# A line of a make list: names, a continuation, at most the list's own start
LIST_LINE = re.compile(r"^\s*(?:\.PHONY:|CHECKS\s*=)?\s*(?:[\w.$()-]+(?:\s+[\w.$()-]+)*)?\s*\\?\s*$")
LIST_START = re.compile(r"^(?:\.PHONY:|CHECKS\s*=)")
MARK = re.compile(r"^(?:<<<<<<<|\|\|\|\|\|\|\||=======|>>>>>>>)")
ROW = re.compile(r"^\| `([\w-]+)` \|.*\|\s*$")


def words(text):
    return [w for w in re.findall(r"\S+", re.sub(r"^\s*(?:\.PHONY:|CHECKS\s*=)", "", text, flags=re.M))
            if w != "\\"]


def join_makefile(text):
    """The Makefile with every conflict between two check lists joined: our
    side as it is, each name theirs added (not in the merge base) put after
    the name it follows there (first, when it is first). None when a
    conflict is anything but names, so a rule or a variable is never
    joined, or when theirs took out a name ours still has."""
    def in_list(m):
        """The hunk starts one of the two lists, or is inside one: the lines
        before it run on (a backslash) back to the list's start"""
        if any(LIST_START.match(side) for side in (m.group(1), m.group(2), m.group(3))):
            return True
        before = m.string[:m.start()].splitlines()
        k = len(before)
        while k > 0 and (before[k - 1].rstrip().endswith("\\") or MARK.match(before[k - 1])):
            k -= 1
        return k < len(before) and bool(LIST_START.match(before[k]))

    def one(m):
        ours, base, theirs = m.group(1), m.group(2), m.group(3)
        lines = (ours + base + theirs).splitlines()
        if not lines or not all(LIST_LINE.match(line) for line in lines) or not in_list(m):
            raise Stop("not a list")
        have, bw, tw = words(ours), set(words(base)), words(theirs)
        if (bw - set(tw)) & set(have):
            raise Stop("theirs took a name out")
        if not ours.strip():
            return theirs
        out = ours
        for i, w in enumerate(tw):
            if w in have or w in bw:
                continue
            before = next((tw[j] for j in range(i - 1, -1, -1) if tw[j] in have), None)
            if before is None:
                # first of the hunk: before our first name
                at = re.match(r"\s*(?:\.PHONY:\s*|CHECKS\s*=\s*)?", out).end()
                out = out[:at] + w + " " + out[at:]
            else:
                out = re.sub(r"(?<!\S)%s(?!\S)" % re.escape(before), lambda _: before + " " + w, out, count=1)
            have.insert(have.index(before) + 1 if before else 0, w)
        return out
    try:
        return HUNK.sub(one, text)
    except Stop:
        return None


def join_rows(text):
    """docs/building.md with every conflict between rows of the checks' table
    joined, row by row against the merge base: a row only one side changed
    (or added, or took out) as that side has it, our rows in their order and
    then theirs that are new. None when a conflict holds prose, or both
    sides wrote the same check's row differently (a real conflict, a
    hand's)."""
    def one(m):
        sides = [m.group(k).splitlines(True) for k in (1, 2, 3)]
        if not all(ROW.match(line) for side in sides for line in side):
            raise Stop("not rows")
        ours, base, theirs = ({ROW.match(line).group(1): line for line in side} for side in sides)
        order = [ROW.match(line).group(1) for line in sides[0]]
        order += [ROW.match(line).group(1) for line in sides[2] if ROW.match(line).group(1) not in ours]
        out = []
        for name in order:
            o, b, t = ours.get(name), base.get(name), theirs.get(name)
            if o == t or t == b:
                got = o
            elif o == b:
                got = t
            else:
                raise Stop("the same row twice")
            if got is not None:
                out.append(got)
        return "".join(out)
    try:
        return HUNK.sub(one, text)
    except Stop:
        return None


def make_lists(text):
    """The names in the Makefile's .PHONY and CHECKS lists"""
    flat = text.replace("\\\n", " ")
    got = {}
    for key, pat in (("phony", r"^\.PHONY:(.*)$"), ("checks", r"^CHECKS = (.*)$")):
        m = re.search(pat, flat, re.M)
        got[key] = set(m.group(1).split()) if m else set()
    return got


def join_lists(tree, path):
    """Join path's conflicts if it is a check list and each is only names or
    rows; True when it was, the file written and staged. Each side's names
    and rows must all be in what it makes."""
    if path not in LISTS:
        return False
    text = (tree / path).read_text()
    joined = join_makefile(text) if path == "Makefile" else join_rows(text)
    if joined is None or "<<<<<<<" in joined or ">>>>>>>" in joined:
        return False
    sides = [git("show", ":%d:%s" % (stage, path), cwd=tree, check=False).stdout for stage in (2, 3)]
    if path == "Makefile":
        got = make_lists(joined)
        for side in sides:
            for key, names in make_lists(side).items():
                if not names <= got[key]:
                    return False
    else:
        got = set(ROW.match(line).group(1) for line in joined.splitlines() if ROW.match(line))
        for side in sides:
            if not {ROW.match(line).group(1) for line in side.splitlines() if ROW.match(line)} <= got:
                return False
    (tree / path).write_text(joined)
    git("add", "--", path, cwd=tree)
    return True


def merge_one(tree, ref, message):
    """Merge ref into tree's HEAD with a merge commit; conflicts in the check
    lists joined and in generated files written again. What was settled, a
    list of (path, how); Stop naming the files when another conflict is
    left."""
    r = git("-c", "merge.conflictStyle=diff3", "merge", "--no-ff", "-m", message, ref, cwd=tree, check=False)
    if r.returncode == 0:
        return []
    conflicted = git("diff", "--name-only", "--diff-filter=U", cwd=tree).stdout.split()
    if not conflicted:
        git("merge", "--abort", cwd=tree, check=False)
        raise Stop("did not merge: %s" % (r.stderr.strip() or r.stdout.strip()))
    settled, gens, hand = [], [], []
    for p in conflicted:
        gen = generated(p)
        if gen:
            if gen not in gens:
                gens.append(gen)
            if ignored(tree, p):
                git("rm", "-q", "--cached", "--ignore-unmatch", "--", p, cwd=tree)
            else:
                git("checkout", "--ours", "--", p, cwd=tree, check=False)
            settled.append((p, "written again"))
        elif join_lists(tree, p):
            settled.append((p, "both sides' checks kept"))
        else:
            hand.append(p)
    if hand:
        git("merge", "--abort", cwd=tree, check=False)
        raise Stop("conflicts in %s: merge main (and the PRs before it here) into it by hand, "
                   "or leave it out" % ", ".join(hand))
    # Only generated files and lists: each generated one written again from
    # the merged sources. The string tables are no longer committed: where
    # the train's main ignores them, a PR from before that carries them
    # loses them here.
    regenerate(tree, gens)
    for p, how in settled:
        if how == "written again" and (tree / p).exists() and not ignored(tree, p):
            git("add", "--", p, cwd=tree)
    git("commit", "-q", "--no-edit", cwd=tree)
    return settled


def integrate(tree, prs, refs):
    """Each PR merged onto tree's HEAD in order, then whatever merged cleanly
    but is stale written again (two PRs that each added a string merge
    without a conflict and leave the IDs a step behind). The train's commit
    after each PR (its tree is what main must hold after that PR merges),
    and what was settled."""
    after, notes = [], []
    for pr, ref in zip(prs, refs):
        n = pr["number"]
        owner = (pr.get("headRepositoryOwner") or {}).get("login", "")
        message = "Merge pull request #%d from %s/%s" % (n, owner, pr["headRefName"])
        try:
            settled = merge_one(tree, ref, message)
        except Stop as e:
            raise Stop("#%d %s" % (n, e))
        said = ("merged" if not settled else "merged, " + "; ".join("%s %s" % (p, how) for p, how in settled))
        print("merge train: #%d %s: %s" % (n, pr["title"], said), flush=True)
        notes.append("#%d %s (head %s): %s" % (n, pr["title"], pr["headRefOid"][:12], said))
        after.append(git("rev-parse", "HEAD", cwd=tree).stdout.strip())
    regenerate(tree, list(GENERATED) + [gen for gen, _ in AFTER])
    outs = [o for outs in list(GENERATED.values()) + [outs for _, outs in AFTER] for o in outs
            if (tree / o).exists() and not ignored(tree, o.rstrip("/"))]
    git("add", "-A", "--", *outs, cwd=tree)
    if git("diff", "--cached", "--quiet", cwd=tree, check=False).returncode:
        git("commit", "-q", "-m", "Write the generated files again after the train's merges", cwd=tree)
        print("merge train: the generated files written again (a commit of their own)")
        notes.append("the generated files written again after the merges (a commit of their own)")
        after[-1] = git("rev-parse", "HEAD", cwd=tree).stdout.strip()
    return after, notes


# ---- the gate -----------------------------------------------------------------

def holders():
    """Who holds each check slot, and for how long"""
    got = []
    for slot in SLOTS:
        try:
            owner = (slot / "owner").read_text().splitlines()[0]
            got.append("%s: %s, %.0f min" % (slot, owner, (time.time() - slot.stat().st_mtime) / 60))
        except (OSError, IndexError):
            got.append("%s: ?" % slot)
    return "; ".join(got)


def take_slot(name, what):
    """One of the check slots (helpers' rule: mkdir, an owner file, never
    take one over), looked at every 30 s while both are taken; who holds
    them said every SAY_EVERY s, and after SLOT_WAIT s the train stops,
    saying so: a train once waited 4 h 42 min behind a hung check, and
    said nothing (2026-12-13)"""
    start = said = time.time()
    while True:
        for slot in SLOTS:
            try:
                slot.mkdir()
            except FileExistsError:
                continue
            (slot / "owner").write_text("merge train %s (pid %d)\n%s\n%s\n" % (
                name, os.getpid(), what, time.strftime("%a %b %d %H:%M:%S %Z %Y")))
            print("merge train: took %s" % slot, flush=True)
            return slot
        now = time.time()
        if now - start >= SLOT_WAIT:
            raise Stop("waited %.0f min for a check slot, both held: %s" % ((now - start) / 60, holders()))
        if now - said >= SAY_EVERY:
            print("merge train: %.0f min waiting for a check slot: %s" % ((now - start) / 60, holders()), flush=True)
            said = now
        time.sleep(POLL)


def give_slot(slot):
    if slot:
        shutil.rmtree(slot, ignore_errors=True)


def ci_commands(tree):
    """The Linux jobs' make commands, as .github/workflows/check.yml has
    them: check-linux's make check (its CHECKS_SKIP) and the devices job's
    make check-device-compile, each its job's name and the line"""
    got, job, lines = [], None, (tree / ".github/workflows/check.yml").read_text().splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        m = re.match(r"^  ([\w-]+):\s*$", line)
        if m:
            job = m.group(1)
        m = re.match(r"^(\s*(?:- )?)run:\s*(.*)$", line)
        if m and job in ("check-linux", "devices"):
            indent, value = len(m.group(1)), m.group(2).strip()
            if value[:1] in (">", "|"):
                body = []
                while i + 1 < len(lines) and (not lines[i + 1].strip() or
                                              len(lines[i + 1]) - len(lines[i + 1].lstrip()) > indent):
                    i += 1
                    body.append(lines[i].strip())
                value = (" " if value[0] == ">" else "\n").join(b for b in body if b)
            if value.startswith("make "):
                got.append((job, value))
        i += 1
    if not any(n == "check-linux" for n, _ in got) or not any(n == "devices" for n, _ in got):
        raise Stop("could not read check-linux's and devices' make commands from check.yml")
    return got


def linux_jobs(tree):
    """The Linux jobs in the order the gate runs them: the devices job
    first. It takes four minutes, and its failure fails the gate: known
    before the hour of checks, not after it (train 6c's was said at the
    very end, 2026-12-25). Both still run, whichever failed"""
    return sorted(ci_commands(tree), key=lambda job: job[0] != "devices")


def leave_out(line, checks):
    """A make line with these checks in its CHECKS_SKIP too"""
    m = re.search(r'\bCHECKS_SKIP=(?:"([^"]*)"|(\S*))', line)
    names = " ".join(((m.group(1) or m.group(2) or "").split() if m else []) + list(checks))
    new = 'CHECKS_SKIP="%s"' % names
    return line[:m.start()] + new + line[m.end():] if m else line + " " + new


def readers(paths=None):
    """The checks RECHECKED lists for these paths (for all of them, None)"""
    return sorted({c for at, checks in RECHECKED.items() for c in checks
                   if paths is None or any(is_at(p, at) for p in paths)})


def is_at(path, at):
    return path.startswith(at) if at.endswith("/") else path == at


# What the check said it shot, from its log in the container, which goes with it
SHOTS_SAY = "grep -h '^shots: part ' build-native/check-logs/%s.log || true" % SHOTS

READ = "merge train: read by a check not listed: "
READS_END = "merge train: looked at who read the listed files"
READS_UNSEEN = "merge train: no read is seen here"


def shots_plan(tree):
    """What each half is to say it shot, {where: line}, by the tree's own
    list (tools/i18n-shots.py --parts, which fails unless the parts are the
    whole list together); asked before the gate, so a tree whose tool cannot
    say it stops the train at once"""
    n = len(SHOTS_PARTS)
    r = subprocess.run([sys.executable, "tools/i18n-shots.py", "--parts", str(n)], cwd=tree, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    lines = [l for l in r.stdout.splitlines() if l.startswith("shots: part ")]
    want = {w: [l for l in lines if l.startswith("shots: part %d/%d: " % part)] for w, part in SHOTS_PARTS.items()}
    if r.returncode or any(len(l) != 1 for l in want.values()):
        raise Stop("the language pictures' parts (tools/i18n-shots.py --parts %d): %s" % (
            n, (r.stdout.strip().splitlines() or ["it says nothing"])[-1]))
    return {w: l[0] for w, l in want.items()}


def shots_said(log):
    """What a half said it shot: its check's own line, "" for none"""
    try:
        lines = Path(log).read_text(errors="replace").splitlines()
    except OSError:
        return ""
    # The check's log is in the Linux half's twice when it failed
    said = list(dict.fromkeys(l for l in lines if l.startswith("shots: part ")))
    return "; ".join(said)


def shots_part(want, said):
    """The gate's part for the language pictures, (what, ok, s, log): each
    half shot its part of the list and nothing else"""
    short = {w: re.sub(r"^shots: |, sum \w+$", "", l) for w, l in want.items()}
    bad = ["%s %s, not %s" % (w, "said \"%s\"" % said[w] if said.get(w) else "did not say what it shot", short[w])
           for w in want if said.get(w) != want[w]]
    if bad:
        return (SHOTS_PROOF + ": " + "; ".join(bad), False, 0.0, None)
    return (SHOTS_PROOF + ": " + "; ".join("%s %s" % (w, short[w]) for w in want) +
            "; together the whole list", True, 0.0, None)


def shots_arg(where):
    return "SHOTS_PART=%d/%d" % SHOTS_PARTS[where]


def reads_script(tree, line, after="true"):
    """make check's line as sh, in the gated tree's copy: RECHECKED's files
    get an old access time, the checks run without the listed ones, the
    files read since are said (READ), then the listed checks run. A file
    system that keeps no access times would say none was read: the listed
    checks read them all, so none read after those either is said too
    (READS_UNSEEN). git goes by a file's other times, not the one set here
    (core.trustctime), or its next look would read each one. after: run
    once the first checks ended, while their logs are there."""
    paths = " ".join(p.rstrip("/") for p in RECHECKED if (tree / p).exists())
    since = "find %s -type f -newerat 2000-01-02" % paths
    run = "%s || rc=1; %s; " % (leave_out(line, readers()), after)
    # The listed checks run whole even in a gate that goes on from another
    # (GO_ON): the look is at what the others read before them
    listed = "env -u %s python3 tools/check-run.py %s || rc=1; " % (GO_ON, " ".join(readers()))
    if not paths:
        return "rc=0; " + run + listed + "exit $rc"
    return ("rc=0; git config core.trustctime false; "
            "find %s -type f -exec touch -a -t 200001010000 {} +; " % paths + run +
            "%s | sed 's|^|%s|'; " % (since, READ) + listed +
            "[ -n \"$(%s)\" ] || echo '%s'; echo '%s'; exit $rc" % (since, READS_UNSEEN, READS_END))


def unlisted_reads(log):
    """The listed files a check that is not listed read, from the Linux
    half's log; None when the look was not made to its end or saw nothing"""
    lines = Path(log).read_text(errors="replace").splitlines()
    if READS_END not in lines or READS_UNSEEN in lines:
        return None
    return [l[len(READ):] for l in lines if l.startswith(READ)]


DOCKERFILE = """FROM ubuntu:24.04
COPY ubuntu-setup.sh /tmp/ubuntu-setup.sh
RUN bash /tmp/ubuntu-setup.sh && rm -rf /var/lib/apt/lists/* /tmp/ubuntu-setup.sh \\
 && useradd -m -s /bin/bash ci
"""


def ubuntu_image(tree):
    """ubuntu:24.04 with tools/ubuntu-setup.sh run, built once a version of
    the script and kept"""
    setup = (tree / "tools/ubuntu-setup.sh").read_bytes()
    tag = "%s:%s" % (IMAGE, hashlib.sha256(setup + DOCKERFILE.encode()).hexdigest()[:12])
    if subprocess.run(["docker", "image", "inspect", tag], capture_output=True).returncode == 0:
        return tag
    print("merge train: building %s (ubuntu:24.04 and tools/ubuntu-setup.sh, once)" % tag, flush=True)
    with tempfile.TemporaryDirectory(prefix="zyperos-ubuntu-ci-") as ctx:
        (Path(ctx) / "ubuntu-setup.sh").write_bytes(setup)
        (Path(ctx) / "Dockerfile").write_text(DOCKERFILE)
        if subprocess.run(["docker", "build", "-q", "-t", tag, ctx]).returncode:
            raise Stop("could not build %s" % tag)
    return tag


# Playwright's rule for Chromium's sandbox in Docker
# (https://playwright.dev/docs/docker, utils/docker/seccomp_profile.json):
# clone, setns and unshare whatever their flags, so a user that is not root
# can make the user namespaces Chrome's sandbox needs. Docker's default
# profile allows them only to a container with CAP_SYS_ADMIN, a much wider
# grant; without them Chrome stops, "No usable sandbox!" (its setuid sandbox
# too: "failed to move to new namespaces"). clone3 stays as the default
# profile has it, ENOSYS, so glibc makes its threads with clone
USERNS_RULE = {"comment": "Allow create user namespaces",
               "names": ["clone", "setns", "unshare"],
               "action": "SCMP_ACT_ALLOW", "args": [], "includes": {}, "excludes": {}}


def seccomp_profile(tree, tmp):
    """Docker's default seccomp profile, as Docker Engine has it built in
    (moby/profiles, tools/vendor/moby-seccomp/default.json), with
    USERNS_RULE: the file docker run's --security-opt takes"""
    profile = json.loads((tree / "tools/vendor/moby-seccomp/default.json").read_text())
    profile["syscalls"].append(USERNS_RULE)
    path = tmp / "seccomp.json"
    path.write_text(json.dumps(profile, indent=1) + "\n")
    return path


# Whether checks that measure time run, for others' small jobs: the runner
# says it on this Mac, the train for the runner in Ubuntu (tools/calm.py)
SAY = calm.Calm("a merge train", silent=bool(os.environ.get("CI")))


def to_run(tree, line="make check"):
    """The checks this make line has to run in the tree: make's own CHECKS
    without the line's CHECKS_SKIP. Asked of the tree, not of the run"""
    m = re.search(r'\bCHECKS_SKIP=(?:"([^"]*)"|(\S*))', line)
    env = {k: v for k, v in os.environ.items() if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL") + SMALLER}
    r = subprocess.run(["make", "-s", "--no-print-directory", "-f", "Makefile", "-f", "-", "say-the-checks"] +
                       (["CHECKS_SKIP=" + (m.group(1) or m.group(2) or "")] if m else []), cwd=tree, env=env, text=True,
                       input="say-the-checks:\n\t@echo $(filter-out $(CHECKS_SKIP),$(CHECKS))\n", capture_output=True)
    if r.returncode or not r.stdout.split():
        raise Stop("could not read the tree's list of checks from its Makefile: %s" %
                   ((r.stderr.strip().splitlines() or ["it is empty"])[-1]))
    return r.stdout.split()


class Counted(str):
    """A part's words, with the numbers its record keeps beside them"""
    more = {}


def may_skip(tree, check, where):
    """Whether the check's own file in the tree says it may skip, all of it or
    a part, in this half ("#@ skips: mac", tools/check-run.py)"""
    f = Path(tree) / "mk/checks" / (check + ".mk")
    m = re.search(r"^#@ skips: (.*)$", f.read_text(), re.M) if f.is_file() else None
    return bool(m) and {"macOS": "mac", "Ubuntu": "linux"}[where] in m.group(1).split()


# ---- a gate that goes on from one that stopped ------------------------------------
# tools/check-run.py's own words: the log a run goes on from, what a
# release's gate sets (there no gate goes on), what a container is told of
# the computer and the image it is in, and a run's lines that say what it
# took from the earlier one
GO_ON = "CHECK_GO_ON"
RELEASE = "CHECK_RELEASE_GATE"
COMPUTER = "CHECK_RUN_COMPUTER"
# A gate draws the language pictures itself: no pass kept by an earlier run of
# tools/i18n-shots.py counts in it, on this computer or in a container
SHOTS_KEPT_OFF = "ZYPEROS_SHOTS_CACHE=0"
IMAGE_SAID = "CHECK_RUN_IMAGE"
WENT_ON = re.compile(r"^check-run: going on from .* \(sha256 ([0-9a-f]{64})\): \d+ of \d+ checks passed there; "
                     r"\d+ run now$", re.M)
TAKEN = re.compile(r"^check-run: passed there, not run again: (.*)$", re.M)
# What a half said it shot, kept beside its log for a gate that goes on
SHOTS_KEPT = "shots-macos.said"
# In a gate's folder once another went on from it: there is no second time,
# whatever became of that one
WENT_ON_MADE = "went-on-made"
GO_ON_LOGS = "CHECK_GO_ON_LOGS"
# A check-run run's first line, where its verdicts end (its failed checks'
# logs come next, with lines of their own), and a failed check's words for
# no verdict of its own: stopped at its time limit, or never run
RUN_SAID = "check-run: this run: "
VERDICTS_END = re.compile(r"^=== \S+ \(.*\) ===$|^\d+ checks in [\d.]+ s with ")
NO_VERDICT = ("timed out after ", "never ran", "not run to its end", "its heavy slot")
# A Linux job's end, said in the half's log
JOB_ENDED = "merge train: %s ended with %d"


def failed_itself(log, names):
    """The checks of names that failed of themselves in a stopped half's
    log, and its Linux jobs that are no run of checks and failed (the
    devices job): what no gate goes on from. A second try is no repair"""
    bad, reading = [], True
    for line in Path(log).read_text(errors="replace").splitlines():
        if line.startswith(RUN_SAID):
            reading = True
        elif VERDICTS_END.match(line):
            reading = False
        m = re.match(r"^FAIL (\S+) +[\d.]+ s(?:  \(waited [^)]*\))?(?:  \((.*)\))?$", line) if reading else None
        if m and m.group(1) in names and not (m.group(2) or "").startswith(NO_VERDICT):
            bad.append(m.group(1))
        m = re.match(r"^merge train: (\S+) ended with (\d+)$", line)
        if m and m.group(1) != "check-linux" and m.group(2) != "0":
            bad.append("the %s job" % m.group(1))
    return list(dict.fromkeys(bad))


def verdicts(log):
    """Each check's verdict in a log, from the lines of the runs' own (not
    the failed checks' logs printed after them): {check: [(passed, why)]}"""
    got, reading = {}, True
    for line in Path(log).read_text(errors="replace").splitlines():
        if line.startswith(RUN_SAID):
            reading = True
        elif VERDICTS_END.match(line):
            reading = False
        m = re.match(r"^(ok  |FAIL) (\S+) +[\d.]+ s(?:  \(waited [^)]*\))?(?:  \((.*)\))?$", line) if reading else None
        if m:
            got.setdefault(m.group(2), []).append((m.group(1) == "ok  ", m.group(3) or ""))
    return got


def went_on(log, before, want, seen):
    """A half that went on from a stopped one, held to that one's log:
    (taken, problems). taken: the checks it did not run, as they passed
    there. Each is a check of the list with its own "ok" line and no FAIL
    line in the earlier log, and no line in this one; and the run names
    the very bytes of the log it went on from"""
    text = Path(log).read_text(errors="replace") if Path(log).is_file() else ""
    try:
        first = Path(before).read_bytes()
    except OSError as e:
        return set(), ["the log it goes on from cannot be read (%s)" % e]
    sha, old = hashlib.sha256(first).hexdigest(), first.decode(errors="replace")
    sums = WENT_ON.findall(text)
    taken = {c for line in TAKEN.findall(text) for c in line.split()}
    said = verdicts(before)
    passed = {c for c, lines in said.items() if any(ok for ok, _ in lines)}
    failed = {c for c, lines in said.items() if any(not ok for ok, _ in lines)}
    problems = []
    if not sums:
        problems.append("the run does not say which run it goes on from")
    elif any(x != sha for x in sums):
        problems.append("the run went on from another log than %s" % before)
    for what, names in (("not on the list", taken - set(want)), ("with no \"ok\" line there", taken - passed),
                        ("failed there", taken & failed), ("run here too", taken & seen)):
        if names:
            problems.append("taken as passed in the earlier run, and %s: %s" % (what, some(sorted(names))))
    return taken, problems


def ran_all(tree, where, want, log, whole_list=None, before=None):
    """A gate's part: every check that had to run has its own line in the
    log, passed or failed, and the run's own count ("ran: N of M checks", one
    for each run in the log) is the list's. A run that ends with 0 is not
    believed without: a check that never started has failed nothing. Nor is a
    check that skipped here without saying it may (may_skip). Its record
    says, for the half: listed (the tree's whole list, whole_list, before what
    the half's command leaves out), ran, left_out (by that command), skipped
    (the checks that said they skipped) and missing, 20 names of each at most,
    their number in left_out_n, skipped_n and missing_n.

    before: the log of the stopped half this one went on from. Then each
    check has its line here or passed there (went_on), never both, and the
    count is of the ones that ran here; went_on in the record is how many
    were taken from there"""
    text = Path(log).read_text(errors="replace") if Path(log).is_file() else ""
    seen = set(re.findall(r"^(?:ok  |FAIL) (\S+) +[\d.]+ s", text, re.M))
    # The devices job, in the same log, runs no check through the runner: it
    # adds no count to the sum
    counts = [(int(a), int(b)) for a, b in re.findall(r"^ran: (\d+) of (\d+) checks$", text, re.M)]
    ran, of = sum(a for a, _ in counts), sum(b for _, b in counts)
    taken, problems = went_on(log, before, want, seen) if before else (set(), [])
    never = [c for c in want if c not in seen and c not in taken]
    skipped = re.findall(r"^skip (\S+)", text, re.M)
    unsaid = [c for c in skipped if not may_skip(tree, c, where)]
    ok = not never and ran == of == len(want) - len(taken) and not unsaid and not problems
    what = "every check on the list ran (%s): %d of %d%s" % (
        where, ran + len(taken), len(want),
        "; %d of them in the gate this one goes on from, %d now" % (len(taken), ran) if before else "") if ok else \
        "NOT every check on the list ran (%s): the list has %d, the run said %s; %s" % (
            where, len(want), "%d of %d" % (ran, of) if counts else "no count",
            "no line for " + ", ".join(never[:5]) + (" and %d more" % (len(never) - 5) if len(never) > 5 else "")
            if never else "each has its line")
    if unsaid:
        what += "; skipped, and no \"#@ skips\" in mk/checks says it may here: " + ", ".join(unsaid)
    if problems:
        what += "; " + "; ".join(problems)
    print("merge train: " + ("" if ok else "FAILED: ") + what, flush=True)
    what = Counted(what)
    listed = whole_list or want
    what.more = {"half": where, "listed": len(listed), "ran": len(want) - len(never)}
    if before:
        what.more["went_on"] = len(taken)
    for key, names in (("left_out", [c for c in listed if c not in set(want)]),
                       ("skipped", skipped), ("missing", never)):
        what.more[key], what.more[key + "_n"] = names[:20], len(names)
    return (what, ok, 0.0, log)


# What makes a make check smaller, from the environment of whoever starts the
# train: a gate's own command sets what it leaves out, nothing else does
SMALLER = ("CHECKS_SKIP", "CHECK_SHARD", "SHOTS_PART")


def whole():
    # GO_ON too: a gate goes on from another only when asked itself (gate's before)
    for k in SMALLER + (GO_ON,):
        if k in os.environ:
            print("merge train: %s=%s in the environment is not the gate's: taken out" % (k, os.environ.pop(k)),
                  flush=True)


def linux_half(tree, tmp, log, before=None):
    """The Linux jobs' commands in Ubuntu 24.04, on a copy of the tree
    (Docker Desktop's mounts are no place to build: the tree goes in
    read-only as a tar and is a git repository of its own in there, for
    the checks that ask git about it). Each command's (job, line, rc, s).
    before: the log of a stopped Linux half the checks go on from (GO_ON);
    the container is told which computer and image it is in, as its own
    name and system say neither (tools/check-run.py holds a run that goes
    on to both)."""
    tag = ubuntu_image(tree)
    seccomp = seccomp_profile(tree, tmp)
    (tmp / "in").mkdir(exist_ok=True)
    tar = tmp / "in" / "train.tar"
    with open(tar, "wb") as f:
        subprocess.run(["git", "archive", "--format=tar", "HEAD"], cwd=tree, stdout=f, check=True)
    jobs = os.environ.get("CHECK_JOBS") or "4"
    results = []
    for job, line in linux_jobs(tree):
        script = ("set -e; mkdir -p /home/ci/work && cd /home/ci/work && tar -xf /in/train.tar && "
                  "git init -q && git add -A && git -c user.name=train -c user.email=train@localhost "
                  "commit -qm train && " +
                  (reads_script(tree, line + " " + shots_arg("Linux"), SHOTS_SAY) if job == "check-linux" else line))
        t0 = time.time()
        print("merge train: %s in %s: %s" % (job, tag, line if len(line) < 90 else line[:87] + "..."),
              flush=True)
        # No --shm-size or --ipc=host, which Playwright's Docker guide gives
        # for a Chromium that ran out of /dev/shm: this one keeps its shared
        # memory in memfds, and check-portal and check-play at once wrote
        # nothing to /dev/shm (2026-12-06, Chrome for Testing 159, sampled
        # every 5 ms), so Docker's 64 MB is more than it takes
        # The checks' time limits there from that half's own record, kept
        # here between trains (tools/check-run.py's CHECK_TIMES_FILE)
        LINUX_TIMES.mkdir(parents=True, exist_ok=True)
        go_on = ["-e", "%s=/before/%s" % (GO_ON, Path(before).name), "-v", "%s:/before:ro" % Path(before).parent] \
            if before and job == "check-linux" else []
        with SAY.in_box(tree) as said:
            rc = run_group(["docker", "run", "--rm", "--init", "-u", "ci", "-e", "CHECK_JOBS=" + jobs,
                            "-e", "CHECK_TIMES_FILE=/times/check-times.tsv",
                            "-e", SHOTS_KEPT_OFF, "-e", "%s=%s" % (COMPUTER, platform.node()), "-e", "%s=%s" % (IMAGE_SAID, tag)] + go_on +
                           ["--security-opt", "seccomp=%s" % seccomp,
                            "-v", "%s:/in:ro" % tar.parent, "-v", "%s:/times" % LINUX_TIMES] + said +
                           [tag, "bash", "-c", script], None, log)
        results.append((job, line, rc, time.time() - t0))
        # Said in the log too: a gate that goes on from this one reads it there
        log.write("\n" + JOB_ENDED % (job, rc) + "\n")
        log.flush()
    tar.unlink()
    return results


def tail(path, n=60):
    try:
        return "".join(Path(path).read_text(errors="replace").splitlines(True)[-n:])
    except OSError:
        return ""


def gblink_core(tree, tmp):
    """Gambatte for this computer, for check-gblink and check-link-core
    (tools/gblink-core.sh: nothing to do once this user's cache has it, a
    minute's build and a download when not); the part's (what, ok, s, log)"""
    log = tmp / "gblink-core.log"
    t0 = time.time()
    with open(log, "w") as f:
        r = subprocess.run(["sh", "tools/gblink-core.sh"], cwd=tree, stdout=f, stderr=subprocess.STDOUT)
    said = tail(log, 1).strip()
    print("merge train: Gambatte for check-gblink: %s" % (said or "rc %d" % r.returncode), flush=True)
    return ("Gambatte for check-gblink (tools/gblink-core.sh)", r.returncode == 0, time.time() - t0, log)


# A check's failure as tools/check-run.py says it, and the line under it, why
FAILED_NOW = re.compile(r"^(?:FAIL check-\S+ +[\d.]+ s.*|     check-\S+: .*)$")


def run_group(cmd, cwd, log):
    """cmd's exit status, its output in log (a path, or a file open for it
    already), run in a process group of its own: a train stopped (TERM, ^C)
    stops it with TERM to the group, so make check's runner stops every
    check it started (tools/check-run.py).

    What check-run says as it goes is said here too, a few seconds after: a
    check that failed and why, at once, as a repair can start then and not
    when the gate ends; and a heavy check waiting on a slot (with who holds
    it), every SAY_EVERY s at most. In the log alone both are silence"""
    f = open(log, "w") if isinstance(log, (str, Path)) else log
    seen, said = os.path.getsize(f.name), [0.0]

    def say_new(seen, last=False):
        try:
            with open(f.name, "rb") as r:
                r.seek(seen)
                new = r.read()
        except OSError:
            return seen
        # Whole lines alone: the rest of one comes with the next look
        new = new if last else new[:new.rfind(b"\n") + 1]
        lines = new.decode(errors="replace").splitlines()
        for l in lines:
            if FAILED_NOW.match(l):
                print("merge train:   %s (%s)" % (l.strip(), Path(f.name).name) if l.startswith("FAIL") else
                      "merge train:     " + l.strip(), flush=True)
        waits = [l for l in lines if "waiting for a heavy slot" in l]
        if waits and time.time() - said[0] >= SAY_EVERY:
            print("merge train: " + waits[-1], flush=True)
            said[0] = time.time()
        return seen + len(new)
    try:
        p = subprocess.Popen(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            while True:
                try:
                    rc = p.wait(timeout=5)
                    say_new(seen, last=True)
                    return rc
                except subprocess.TimeoutExpired:
                    seen = say_new(seen)
        except BaseException:
            try:
                os.killpg(p.pid, signal.SIGTERM)
                p.wait(timeout=30)
            except (OSError, subprocess.TimeoutExpired):
                try:
                    os.killpg(p.pid, signal.SIGKILL)
                except OSError:
                    pass
            raise
    finally:
        if f is not log:
            f.close()


def check_logs(text):
    """Each failed check's own log in a check-run's output, by its name"""
    got = {}
    for m in re.finditer(r"^=== (\S+) \(.*\) ===$", text, re.M):
        got[m.group(1)] = re.split(r"^=== \S+ \(.*\) ===$|^\d+ checks in [\d.]+ s", text[m.end():], maxsplit=1,
                                   flags=re.M)[0]
    return got


# A failure of SHOTS that English alone shows: one of an English shot, or a
# string no shot draws, which is read from the English shots
ENGLISHS = re.compile(r"^FAIL (?:(?:[\w-]+:)?en/|\S+: drawn in no shot )")


def shots_english(log):
    """Whether all SHOTS failed for in a log is English's own, so English
    alone (SHOTS_ENGLISH=1) asks the same of another tree"""
    text = Path(log).read_text(errors="replace") if log and Path(log).is_file() else ""
    bad = [l for l in check_logs(text).get(SHOTS, "").splitlines() if l.startswith("FAIL ")]
    return bool(bad) and all(ENGLISHS.match(l) for l in bad)


def failures(log):
    """The checks tools/check-run.py says failed in a log, each with its
    log's first FAIL line (for one stopped at its time limit, or measured with
    a small job beside it, what its line said, and then its own first FAIL line
    if it failed of itself too), in the order they failed"""
    text = Path(log).read_text(errors="replace") if log and Path(log).is_file() else ""
    got = {}
    for m in re.finditer(r"^FAIL (\S+)\s+[\d.]+ s(?:  \(waited [^)]*\))?(?:  \((.*)\))?\s*$", text, re.M):
        got.setdefault(m.group(1), m.group(2) or "")
    logs = check_logs(text)
    for name, said in got.items():
        if said.startswith("timed out") or said.startswith(calm.BESIDE) and not said.endswith(calm.ALSO):
            continue
        body = logs.get(name, "")
        line = next((l.strip() for l in body.splitlines() if "FAIL" in l), None)
        if said.startswith(calm.BESIDE):
            got[name] = said + (": " + line if line else "")
            continue
        got[name] = line or said or next((l.strip() for l in reversed(body.splitlines()) if l.strip()),
                                         "(its log says nothing)")
    return got


def register(name, parts, when=None):
    """Every check that failed this train, put in the flake register
    (FAILURES: check, date, train, where, its first FAIL line), and a line
    for each that had failed before within SEEN_DAYS: a second failure is a
    root fix to make now, never a run again until it passes. One that failed
    for the small job beside it (calm.BESIDE) is that job's failure, not the
    check's: said, and not put in"""
    when = when or time.strftime("%Y-%m-%dT%H:%MZ", time.gmtime())
    rows, said = [], []
    for what, ok, _, log in parts:
        if ok or not log:
            continue
        where = ("macOS preflight" if what.startswith("make preflight") else
                 "macOS English first" if what.startswith("make " + SHOTS) else
                 "macOS" if what.startswith(("make check", "the second run (macOS)")) else
                 "Linux" if what.startswith(("check-linux", "the second run (Ubuntu)")) else
                 "Linux devices" if what.startswith("devices") else None)
        if where == "Linux devices":
            text = Path(log).read_text(errors="replace") if Path(log).is_file() else ""
            line = next((l.strip() for l in text.splitlines() if re.search(r"\berror:|^make: \*\*\*", l)), what)
            rows.append(("check-device-compile", where, line))
        elif where:
            for c, line in failures(log).items():
                if line.startswith(calm.BESIDE):
                    said.append("%s (%s) measured time, and %s: look at that job%s" % (
                        c, where, line, " first, then at the check" if calm.ALSO in line else ", not at the check"))
                else:
                    rows.append((c, where, line))
    try:
        before = [l.split("\t") for l in FAILURES.read_text().splitlines() if l and not l.startswith("#")]
    except OSError:
        before = []
    for check, where, line in dict.fromkeys(rows):
        seen = []
        for row in before:
            if len(row) >= 3 and row[0] == check:
                try:
                    days = (time.mktime(time.strptime(when, "%Y-%m-%dT%H:%MZ")) -
                            time.mktime(time.strptime(row[1], "%Y-%m-%dT%H:%MZ"))) / 86400
                except ValueError:
                    continue
                if 0 <= days <= SEEN_DAYS:
                    seen.append("%s (%s)" % (row[1], row[2]))
        if seen:
            said.append("SEEN BEFORE: root-fix required: %s failed (%s: %s) and failed before on %s"
                        % (check, where, line, ", ".join(dict.fromkeys(seen))))
    if rows:
        KEPT.mkdir(parents=True, exist_ok=True)
        new = not FAILURES.exists()
        with open(FAILURES, "a") as f:
            if new:
                f.write("# check\tdate (UTC)\ttrain\twhere\tits first FAIL line\n")
            for check, where, line in dict.fromkeys(rows):
                f.write("\t".join([check, when, name, where, re.sub(r"\s+", " ", line)[:300]]) + "\n")
    return said


def skips(log):
    """check-run's "skip" lines: the checks that passed but said they skipped"""
    return [" ".join(l.split()[1:]) for l in tail(log, 400).splitlines() if l.startswith("skip ")]


def gate(tree, tmp, name, docker, before=None):
    """make check here, then the Linux half; each part's (what, ok, s,
    log).

    before: the folder of a gate of this very tree that stopped (its tmp:
    make-check.log, linux.log). This gate goes on from it once: in each half
    the checks that passed there are not run again, the ones with no verdict
    are (a time limit, a run that was killed, a computer that went off).
    tools/check-run.py refuses another tree, computer, image or runner, a
    check that failed there of itself and a run that went on already, and
    that half is red; ran_all holds the two logs together to the list. The
    preflight is not run again (make check began there, so it had passed,
    and it would take the checks' logs away). A Linux half whose look at
    who read RECHECKED's files did not come to its end there is made whole
    again. Never in a release's gate"""
    parts = []
    whole()
    first = {}
    if before:
        before = Path(before).resolve()
        if os.environ.get(RELEASE):
            raise Stop("a release's gate does not go on from another (%s is set): the whole gate is made again" % RELEASE)
        if before == Path(tmp).resolve():
            raise Stop("the gate to go on from is in this gate's own folder, %s: give this one another" % tmp)
        first = {w: before / f for w, f in (("macOS", "make-check.log"), ("Linux", "linux.log")) if (before / f).is_file()}
        if not first:
            raise Stop("no make-check.log or linux.log of a gate in %s to go on from" % before)
        if (before / WENT_ON_MADE).exists():
            raise Stop("a gate went on from the one in %s already (%s): once, then the whole gate"
                       % (before, (before / WENT_ON_MADE).read_text().strip()))
        if (before / SECOND).exists() or (before / SECOND_MADE).exists():
            raise Stop("the gate in %s is a short second run, or one was made from it: the whole gate is made again"
                       % before)
        if "Linux" in first and unlisted_reads(first["Linux"]) != []:
            print("merge train: the Linux half is made whole again: the one in %s did not come to the end of its "
                  "look at who read the files RECHECKED lists, or a check not listed read one" % before, flush=True)
            del first["Linux"]
    for stale in ("make-check.log", "linux.log", SHOTS_KEPT):
        if (Path(tmp) / stale).is_file():
            (Path(tmp) / stale).unlink()
    # With both halves, each language picture is shot in one of them
    shots, said = shots_plan(tree) if docker else {}, {}
    # What each half has to run, asked of the tree before either starts
    every = to_run(tree)
    want = {"macOS": every}
    if docker:
        want["Ubuntu"] = to_run(tree, next(line for job, line in ci_commands(tree) if job == "check-linux"))
    for w, f in first.items():
        bad = failed_itself(f, set(every))
        if bad:
            raise Stop("no gate goes on from the one in %s: %s failed there of itself (%s). Its cause comes first, then "
                       "the whole gate" % (before, some(bad), w))
    if before:
        (before / WENT_ON_MADE).write_text("%s %s\n" % (time.strftime("%Y-%m-%d %H:%M"), tmp))
    slot = take_slot(name, "make check" + (", the Linux job and check-device-compile in Docker" if docker else ""))
    try:
        parts.append(gblink_core(tree, tmp))
        # Every screen in English on every handheld first, a tenth of the
        # language pictures: most of the trains they failed since 2026-12-15
        # failed for a string no shot draws, which this half's part does not
        # look for and the Linux half's would say an hour later
        if "macOS" in first:
            # The checks' logs of the gate it goes on from stay as they are
            print("merge train: going on from the gate in %s: every screen in English passed there, not shot again"
                  % before, flush=True)
            parts.append(("make %s (macOS), in English first: passed in the gate this one goes on from" % SHOTS,
                          True, 0.0, None))
        else:
            print("merge train: every screen in English, before the rest", flush=True)
            t0 = time.time()
            failed, log = run_checks(tree, tmp, [SHOTS], "macOS", english=True)
            ok = not failed[SHOTS]
            parts.append(("make %s (macOS), in English first" % SHOTS, ok, time.time() - t0, log))
            print("merge train: every screen in English %s in %.0f s" % ("passed" if ok else "FAILED", time.time() - t0),
                  flush=True)
            if not ok:
                print("merge train: English failed: %s (log %s): nothing else run" % (
                    failures(log).get(SHOTS, "it did not run"), log), flush=True)
                return parts
        # Then the preflight: every quick check, on every core, in a few
        # minutes; its failures stop the train before the slow checks, all
        # of them said at once
        log = tmp / "preflight.log"
        t0 = time.time()
        if "macOS" in first:
            print("merge train: going on from the gate in %s: make preflight passed there, not run again" % before,
                  flush=True)
            rc = 0
            parts.append(("make preflight (macOS): passed in the gate this one goes on from", True, 0.0, None))
        else:
            print("merge train: make preflight, log %s" % log, flush=True)
            # The quick checks alone (the whole suite comes next), on this Mac
            # and in Ubuntu (make preflight's Linux half)
            rc = run_group(["make", "preflight", "PREFLIGHT_BASE="] + ([] if docker else ["PREFLIGHT_LINUX=0"]),
                           tree, log)
            last = [l for l in tail(log, 400).splitlines() if " checks in " in l]
            parts.append(("make preflight (macOS)" + (": " + last[-1] if last else ""), rc == 0, time.time() - t0, log))
            print("merge train: make preflight %s in %.0f s" % ("passed" if rc == 0 else "FAILED", time.time() - t0),
                  flush=True)
        if rc:
            for check, line in failures(log).items():
                print("merge train:   FAIL %s: %s (log %s)" % (check, line, tree / "build-native/check-logs" /
                                                                ("%s.log" % check)), flush=True)
            print("merge train: the preflight failed: make check and the Linux half not run", flush=True)
            return parts
        log = tmp / "make-check.log"
        print("merge train: make check (CHECK_JOBS=%s), log %s" % (os.environ.get("CHECK_JOBS") or "all", log),
              flush=True)
        t0 = time.time()
        if "macOS" in first:
            os.environ[GO_ON] = str(first["macOS"])
            # A train's own run has a worktree of its own each time: the
            # first one's checks' logs are in its folder
            there = before / "train" / "build-native" / "check-logs"
            if there.is_dir() and there.resolve() != (Path(tree) / "build-native" / "check-logs").resolve():
                os.environ[GO_ON_LOGS] = str(there)
        try:
            rc = run_group(["make", "check"] + ([shots_arg("macOS")] if docker else []), tree, log)
        finally:
            os.environ.pop(GO_ON, None)
            os.environ.pop(GO_ON_LOGS, None)
        # What it shot: its check's own log; in a gate that goes on in
        # another folder than the first, what the first kept
        said["macOS"] = shots_said(tree / "build-native/check-logs" / (SHOTS + ".log"))
        if not said["macOS"] and "macOS" in first and (before / SHOTS_KEPT).is_file():
            said["macOS"] = (before / SHOTS_KEPT).read_text().strip()
        (tmp / SHOTS_KEPT).write_text(said["macOS"] + "\n")
        last = [l for l in tail(log, 400).splitlines() if " checks in " in l]
        skipped = skips(log)
        parts.append(("make check (macOS)" + (": " + last[-1] if last else "")
                      + ("; %d said they skipped: %s" % (len(skipped), "; ".join(skipped)) if skipped else ""),
                      rc == 0, time.time() - t0, log))
        print("merge train: make check %s in %.0f s" % ("passed" if rc == 0 else "FAILED",
                                                       time.time() - t0), flush=True)
        for l in skipped:
            print("merge train:   skipped  %s" % l, flush=True)
        parts.append(ran_all(tree, "macOS", want["macOS"], log, before=first.get("macOS")))
        if docker:
            if not shutil.which("docker") or subprocess.run(["docker", "info"], capture_output=True).returncode:
                parts.append(("the Linux job in Docker: Docker is not running (--no-docker leaves it out)",
                              False, 0.0, None))
            else:
                log = tmp / "linux.log"
                with open(log, "w") as f:
                    for job, line, rc, took in linux_half(tree, tmp, f, first.get("Linux")):
                        parts.append(("%s in Ubuntu 24.04: %s" % (job, line.split(" CHECKS_SKIP")[0]),
                                      rc == 0, took, log))
                        print("merge train: %s %s in %.0f s" % (job, "passed" if rc == 0 else "FAILED", took),
                              flush=True)
                parts.append(ran_all(tree, "Ubuntu", want["Ubuntu"], log, every, before=first.get("Linux")))
                said["Linux"] = shots_said(log) or ("Linux" in first and shots_said(first["Linux"])) or ""
                parts.append(shots_part(shots, said))
                print("merge train: %s%s" % ("" if parts[-1][1] else "FAILED: ", parts[-1][0]), flush=True)
                read = unlisted_reads(log)
                parts.append(proof(read == [], log))
                if read != []:
                    print("merge train: FAILED: %s" % (
                        "could not see who read the files RECHECKED lists (log %s)" % log if read is None else
                        "a check RECHECKED does not list reads %s: add it there (tools/merge-train.py)" %
                        some(read)), flush=True)
    finally:
        give_slot(slot)
    return parts


# ---- the short second run of a gate that was red ----------------------------------
# Where a short second run's repair may be: the checks' own test scripts
# are there. Nothing else: not the firmware, the Board, the design, a rule
REPAIRED_IN = ("tools/",)
# What says how the checks are made and run: a file here that names a
# repaired script is never one that "only names it"
RULES = ("Makefile", "mk/", ".github/")
# In the first gate's folder once a second run was made from it, and in a
# second run's own: there is no third
SECOND_MADE = "second-run-made"
SECOND = "second-run"
# The cause file's line for a file that names a repaired script and does not
# load it (a comment, a row of the docs): the person says so, by its path
ONLY_NAMES = "only names it: "
# What the train this gate is of was made from, kept in its folder
TRAIN_SAID = "train.json"




def run_said(log):
    """What a half's first run said it was (tools/check-run.py's first
    line), {} for none"""
    for line in Path(log).read_text(errors="replace").splitlines() if log and Path(log).is_file() else []:
        if line.startswith(RUN_SAID):
            try:
                return dict(json.loads(line[len(RUN_SAID):]))
            except ValueError:
                return {}
    return {}


def gated_tree(log):
    """The tree a half's run said it was of, "" for none"""
    return str(run_said(log).get("tree") or "")


def loaders(tree, path):
    """The files, other than path, with a line that loads it: imports it by
    its module's name, runs or sources it, or, in a program, has its file's
    name on any line that is not a comment (module("x", ROOT / "tools/x.py"),
    an open, a name handed over in the environment). Nobody's word makes
    such a file one that only names it. A document (.md, .txt) and a
    check's own file in mk/checks are no programs"""
    def plain(word):
        return re.sub(r"([.+*?(){}|^$\\\[\]])", r"\\\1", word)
    stem, name = plain(Path(path).stem), plain(Path(path).name)
    forms = (r"(^|[^A-Za-z0-9_])(import|from)[[:space:]]+([A-Za-z0-9_., ]*[^A-Za-z0-9_])?%s([^A-Za-z0-9_]|$)" % stem,
             r"(importlib|runpy|import_module|spec_from_file_location|subprocess|os\.system|popen|exec).*%s" % stem,
             r"(^|[^A-Za-z0-9_])(sh|bash|python3?|source|\.)[[:space:]]+[^[:space:];|&]*%s" % name)
    got = set(git("grep", "-l", "-E", *[x for f in forms for x in ("-e", f)], cwd=tree, check=False).stdout.split("\n"))
    for row in git("grep", "-n", "-F", "-e", Path(path).name, cwd=tree, check=False).stdout.splitlines():
        f, _, line = (row.split(":", 2) + ["", ""])[:3]
        if f.endswith((".md", ".txt")) or f.startswith("mk/checks/"):
            continue
        if not line.strip().startswith(("#", "//", "/*", "*")):
            got.add(f)
    return sorted(f for f in got if f and f != path)



def repairs(tree, gated, reds, cause):
    """The files a short second run's tree differs in from the gated one,
    each with the red check it is of: {path: check}. Stop unless each is a
    file changed in place, in REPAIRED_IN and not one RECHECKED lists, that
    one check's own file in mk/checks names and no other file does (but the
    docs' table, the file itself, and the ones the cause file says only name
    it; a file that loads it, loaders, and a file of RULES are never one of
    those); that check was red; and each red check has one"""
    now = git("rev-parse", "HEAD^{tree}", cwd=tree).stdout.strip()
    if git("status", "--porcelain", "--untracked-files=no", cwd=tree).stdout.strip():
        raise Stop("the tree has changes that are not committed: a second run is of a tree with a name")
    if git("cat-file", "-e", gated + "^{tree}", cwd=tree, check=False).returncode:
        raise Stop("the gated tree %s is not in this repository any more: the whole gate" % gated[:12])
    rows = [l.split("\t") for l in git("diff", "--name-status", "--no-renames", gated, now, cwd=tree).stdout.splitlines()]
    if not rows:
        raise Stop("this is the gated tree itself, nothing is repaired: a gate that stopped with no verdict goes on "
                   "(--go-on), a red one has its cause found first")
    said = Path(cause).read_text(errors="replace").splitlines()
    owner = {}
    for how, path in rows:
        if how != "M":
            raise Stop("%s is %s, not changed in place: the whole gate" % (path, {"A": "new", "D": "gone"}.get(how, how)))
        if git("rev-parse", "%s:%s" % (gated, path), cwd=tree).stdout == git("rev-parse", "%s:%s" % (now, path),
                                                                                  cwd=tree).stdout:
            raise Stop("%s has the same words as in the gated tree (its mode alone changed): that repairs nothing. "
                       "The whole gate" % path)
        if not path.startswith(REPAIRED_IN):
            raise Stop("%s is no test script of one check (a repair is under %s, nowhere else): the whole gate"
                       % (path, ", ".join(REPAIRED_IN)))
        if any(is_at(path, at) for at in RECHECKED):
            raise Stop("%s is a file RECHECKED lists: the whole gate" % path)
        named = git("grep", "-l", "-F", "-e", Path(path).name, cwd=tree, check=False).stdout.split("\n")
        named = [f for f in named if f and f not in (path, "docs/building.md")]
        checks = [Path(f).stem for f in named if f.startswith("mk/checks/") and f.endswith(".mk")]
        other = [f for f in named if not f.startswith("mk/checks/") and ONLY_NAMES + f not in said]
        rules = [f for f in named if not f.startswith("mk/checks/") and (f.startswith(RULES) or f in RULES)]
        if len(checks) != 1:
            raise Stop("%s is %s: a repair is in one check's own test script: the whole gate" % (
                path, "named by %s" % some(checks) if checks else "named by no check's file in mk/checks"))
        loads = [f for f in loaders(tree, path) if f not in ("mk/checks/%s.mk" % checks[0], "docs/building.md")]
        if loads:
            raise Stop("%s is loaded by %s (an import, or a line that runs it): it is no check's own. The whole gate"
                       % (path, some(loads)))
        if rules:
            raise Stop("%s is named by %s, which says how the checks are made and run: nobody's word makes that "
                       "a file that only names it. The whole gate" % (path, some(rules)))
        if other:
            raise Stop("%s is named by %s too. A file more than one program loads is no check's own: the whole "
                       "gate. If each only names it (a comment, a row), say so in %s, a line each: \"%s%s\"" % (
                           path, some(other), cause, ONLY_NAMES, other[0]))
        if checks[0] not in reds:
            raise Stop("%s is %s's, which was not red in the first gate: the whole gate" % (path, checks[0]))
        owner[path] = checks[0]
    bare = sorted(set(reds) - set(owner.values()))
    if bare:
        raise Stop("red in the first gate, and nothing of its own is repaired in this tree: %s. The whole gate (or, "
                   "for a stop with no verdict, --go-on)" % some(bare))
    return owner


# The checks that read every check's own script, and say so nowhere make
# can see: they run with any repair
EVERY_SCRIPT = ("check-handheld-list",)


def reading(tree, owner):
    """The checks of the tree that read a repaired file ({path: its
    check}), by what make says each goes through (the tree's own
    tools/checkdeps.py), with the ones RECHECKED keeps for the whole tree and
    EVERY_SCRIPT: a repaired script is a file of the tree, and these look
    at every file. Stop when make's word does not even name a repaired
    file's own check: then it said nothing that can be gone by"""
    spec = importlib.util.spec_from_file_location("checkdeps_of_tree", Path(tree) / "tools/checkdeps.py")
    deps = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(deps)
    got = set(deps.touched(deps.all_checks(), list(owner)))
    unseen = sorted(set(owner.values()) - got)
    if unseen:
        raise Stop("which checks read the repaired files cannot be told: make does not say that %s reads its own "
                   "script. The whole gate" % some(unseen))
    return sorted(got | set(readers()) | set(EVERY_SCRIPT))



def second_run(tree, tmp, name, docker, first, cause, same=None):
    """The short second run of a gate that was red in a check's own test
    script: the repaired checks run, whole, in both halves, with every
    check that reads a repaired file and the ones that look at the whole
    tree (reading), and every other check stands on its green line in the
    first gate's logs. Each part's
    (what, ok, s, log), as gate's.

    first: the first gate's folder (make-check.log, linux.log), read only.
    cause: the file with the proof of each red's cause (the red comes back
    when the cause is made, and goes when it is taken away). That proof is
    a person's work: this asks for the file, holds it to naming each red
    check, and says its sum in the report; it does not judge it.
    same: the train this tree is of, (main, {PR: head}), held to the first's.

    Stop, and the whole gate, unless all of these hold: each red check has
    a repair, and each repair is a file changed in place that its check's
    own file in mk/checks names and nothing else loads (repairs); the tree
    differs from the gated one in those files alone; every other check has
    its "ok" line in the first gate's log, in both halves, by name, with the
    count of the list; main and each head are the first's; the first gate's
    Linux jobs, its look at RECHECKED and its language pictures were whole.
    The repaired checks are held as a gate's are (ran_all: a line each, the
    count, no skip their files do not allow). The look at who reads
    RECHECKED's files is not made again and not taken over: the parts say
    nothing of it, so the record is no kept gate and a main that moves
    while the PRs merge stops the merges.
    Never a change outside REPAIRED_IN, never a red from a time limit or a loaded
    computer (that is a condition, not a cause: no repair), never from a
    gate that went on or was a second run itself, never twice from one
    gate, never in a release's gate. A red here: the cause first, then the
    whole gate"""
    parts, first, cause = [], Path(first).resolve(), Path(cause)
    whole()
    if os.environ.get(RELEASE):
        raise Stop("a release's gate has no short second run (%s is set): the whole gate is made again" % RELEASE)
    if first == Path(tmp).resolve():
        raise Stop("the first gate is in this run's own folder, %s: give this one another" % tmp)
    logs = {"macOS": first / "make-check.log"}
    if docker:
        logs["Ubuntu"] = first / "linux.log"
    elif (first / "linux.log").exists():
        raise Stop("the first gate had a Linux half (%s), and this run has none (--no-docker): a second run is of "
                   "the halves the first had" % (first / "linux.log"))
    gone = [str(f) for f in logs.values() if not f.is_file()]
    if gone:
        raise Stop("the first gate's log is not there: %s" % some(gone))
    for mark, why in ((SECOND_MADE, "a second run was made from this gate already"),
                      (SECOND, "the gate in it is a second run itself"),
                      (WENT_ON_MADE, "a gate went on from this one")):
        if (first / mark).exists():
            raise Stop("%s (%s): no other run rests on it. The cause first, then the whole gate" % (why, first / mark))
    if any(WENT_ON.search(f.read_text(errors="replace")) for f in logs.values()):
        raise Stop("the first gate went on from another: its checks are in two logs. The whole gate")
    try:
        proof_said = cause.read_text(errors="replace")
    except OSError as e:
        raise Stop("the file with the proof of each red's cause: %s" % e)
    if not proof_said.strip():
        raise Stop("the file with the proof of each red's cause, %s, is empty" % cause)

    every = to_run(tree)
    want = {"macOS": every}
    if docker:
        want["Ubuntu"] = to_run(tree, next(line for job, line in ci_commands(tree) if job == "check-linux"))
    # The first gate: every check of the list has its line, the count is the
    # list's, and what is no check was whole
    seen, reds, loaded = {}, {}, []
    for w, f in logs.items():
        with contextlib.redirect_stdout(io.StringIO()):
            what, ok, _, _ = ran_all(tree, w, want[w], f, every)
        if not ok:
            raise Stop("the first gate: %s. A check without a line did not run, and that is a red one: the whole gate"
                       % what)
        seen[w] = verdicts(f)
        for c in want[w]:
            lines = seen[w].get(c, [])
            if len(lines) != 1:
                raise Stop("%s has %d lines in the first gate's log (%s): the whole gate" % (c, len(lines), w))
            if not lines[0][0]:
                reds.setdefault(c, []).append(w)
                if lines[0][1].startswith(NO_VERDICT) or lines[0][1].startswith(calm.BESIDE):
                    loaded.append("%s (%s: %s)" % (c, w, lines[0][1]))
    if not reds:
        raise Stop("no check was red in the first gate's logs: nothing for a second run")
    if loaded:
        raise Stop("stopped at a time limit or measured beside another job, which is a condition and not a cause: %s. "
                   "No repair of a test script answers it: --go-on, or the whole gate" % some(loaded))
    if docker:
        bad = [b for b in failed_itself(logs["Ubuntu"], set()) if b.startswith("the ")]
        if bad:
            raise Stop("%s failed in the first gate: the whole gate" % some(bad))
        ended = set(logs["Ubuntu"].read_text(errors="replace").splitlines())
        unsaid = [job for job, _ in ci_commands(tree) if job != "check-linux" and JOB_ENDED % (job, 0) not in ended]
        if unsaid:
            raise Stop("the first gate's log does not say that the %s job ended with 0: the whole gate" % some(unsaid))
        if unlisted_reads(logs["Ubuntu"]) != []:
            raise Stop("the first gate's look at who read the files RECHECKED lists was not whole: the whole gate")
        said = {"Linux": shots_said(logs["Ubuntu"]),
                "macOS": (first / SHOTS_KEPT).read_text().strip() if (first / SHOTS_KEPT).is_file() else ""}
        pictures = shots_part(shots_plan(tree), said)
        if not pictures[1] and SHOTS not in reds:
            raise Stop("the first gate: %s: the whole gate" % pictures[0])
    unnamed = [c for c in reds if not re.search(r"(?<![\w-])%s(?![\w-])" % re.escape(c), proof_said)]
    if unnamed:
        raise Stop("%s does not name %s: each red check's cause is proven there, by its name" % (cause, some(unnamed)))
    gated = gated_tree(logs["macOS"])
    if not gated:
        raise Stop("the first gate's log does not say which tree it was of (a run of an older tools/check-run.py): "
                   "the whole gate")
    owner = repairs(tree, gated, reds, cause)
    if same is not None:
        try:
            was = json.loads((first / TRAIN_SAID).read_text())
        except (OSError, ValueError) as e:
            raise Stop("what the first gate's train was made from (%s): %s: the whole gate" % (first / TRAIN_SAID, e))
        if was.get("base") != same[0]:
            raise Stop("main is %s, the first gate's was %s: the whole gate" % (same[0][:12], str(was.get("base"))[:12]))
        moved = [n for n, h in (was.get("heads") or {}).items() if same[1].get(n) != h]
        if moved:
            raise Stop("not at the first gate's head, or not in this train: #%s: the whole gate" % ", #".join(moved))

    beside = [c for c in reading(tree, owner) if c in every and c not in owner.values()]
    again = sorted(set(owner.values()) | set(beside), key=every.index)
    files = ", ".join("%s (%s)" % (p, c) for p, c in sorted(owner.items()))
    sha = hashlib.sha256(proof_said.encode()).hexdigest()
    print("merge train: a short second run: the gated tree %s with %s repaired; the cause of each red in %s "
          "(sha256 %s), a person's proof; %s run again, whole (%d of them read a repaired file or the whole "
          "tree), the other %d checks stand on the first gate's logs in %s"
          % (gated[:12], files, cause, sha[:16], " ".join(again), len(beside), len(every) - len(again), first), flush=True)
    parts.append(("a short second run on the gate in %s: %s repaired; each red's cause in %s (sha256 %s)" % (
        first, files, cause, sha[:16]), True, 0.0, None))
    slot = take_slot(name, "a short second run: " + " ".join(again))
    # Only now is the one second run spent: nothing above ran a check
    (first / SECOND_MADE).write_text("%s %s\n" % (time.strftime("%Y-%m-%d %H:%M"), tmp))
    (Path(tmp) / SECOND).write_text("%s\n" % first)
    jobs = os.environ.get("CHECK_JOBS")
    # One check at a time: a long check beside the others made a fixed wait
    # of one of them late in the first second run there was (2026-12-25)
    os.environ["CHECK_JOBS"] = "1"
    try:
        for w, where in (("macOS", "macOS"), ("Ubuntu", "Linux")):
            if w not in want:
                continue
            run = [c for c in again if c in want[w]]
            failed, log, t0 = {}, None, time.time()
            if run:
                failed, log = run_checks(tree, tmp, run, where)
            bad = [c for c in run if failed[c]]
            # Held as a gate's half is: each has its line, the count is
            # theirs, and none skipped where its file does not say it may
            counted, skipped = None, []
            if run:
                with contextlib.redirect_stdout(io.StringIO()):
                    counted = ran_all(tree, w, run, log)
                skipped = counted[0].more["skipped"]
            parts.append(("the second run (%s): %s" % (w, " ".join(run) or "none of the repaired checks is on its list"),
                          not bad, time.time() - t0, log))
            print("merge train: the second run (%s) %s in %.0f s%s" % (
                w, "FAILED" if bad else "passed", time.time() - t0, ": " + " ".join(bad) if bad else ""), flush=True)
            # Each check of the list: green in the first log, or run here and green
            lost = [c for c in want[w] if c not in run and not seen[w][c][0][0]]
            # The greens of the first gate and these are of one computer and
            # one system, compiler and Python, or they say nothing together
            was, now = run_said(logs[w]), run_said(log) if run else {}
            other = [k for k in ("computer", "image") if run and (not was.get(k) or was.get(k) != now.get(k))]
            ok = not bad and not lost and not other and (counted is None or counted[1])
            what = Counted("every check on the list ran (%s): %d of %d; %d of them in the second run, the others "
                           "green in the first gate's log" % (w, len(want[w]), len(want[w]), len(run)) if ok else
                           "NOT every check on the list is green (%s): %s" % (w, "; ".join(filter(None, (
                               "failed in the second run: " + some(bad) if bad else "",
                               "red in the first gate and not run again: " + some(lost) if lost else "",
                               "not the first gate's %s, or one of them did not say it" % " and ".join(other)
                               if other else "",
                               "the second run: " + counted[0] if counted and not counted[1] else "")))))
            what.more = {"half": w, "listed": len(every), "ran": len(want[w]), "second_run": len(run),
                         "left_out": [c for c in every if c not in set(want[w])][:20],
                         "left_out_n": len(every) - len(want[w]), "skipped": skipped[:20], "skipped_n": len(skipped),
                         "missing": lost[:20], "missing_n": len(lost)}
            print("merge train: %s%s" % ("" if ok else "FAILED: ", what), flush=True)
            parts.append((what, ok, 0.0, log))
        if docker:
            parts.append(pictures if SHOTS not in reds else
                         (SHOTS_PROOF + ": shot whole in each half of the second run", True, 0.0, None))
            # No part says RECHECKED held: the first gate's look was at the
            # checks as they were, and the repaired ones had none here. So
            # this is no kept gate (whole_gate), and a main that moved
            # during the merges stops them, for a whole gate
    finally:
        give_slot(slot)
        if jobs is None:
            os.environ.pop("CHECK_JOBS", None)
        else:
            os.environ["CHECK_JOBS"] = jobs
    if not all(ok for _, ok, _, _ in parts):
        print("merge train: a red in the second run: its cause first, then the whole gate. There is no third run",
              flush=True)
    return parts


# ---- a failed train: which PR -----------------------------------------------------

def alone_tree(tmp, base, pr, name):
    """A worktree of main with this PR alone merged (or main alone, pr None)"""
    tree = tmp / ("alone-%s" % (pr["number"] if pr else "main"))
    git("worktree", "add", "-q", "--detach", str(tree), base, cwd=ROOT)
    if pr:
        merge_one(tree, "refs/train/%s/%d" % (name, pr["number"]), "alone")
        regenerate(tree, list(GENERATED))
    return tree


def run_checks(tree, tmp, checks, where, prep=True, english=False):
    """The checks alone in tree, here (macOS) or in Ubuntu (Linux): whether
    each failed, {check: bool}, and the log. prep: what more than one check
    builds, built first (RECHECKED's need none of it). The language pictures
    are shot whole: another tree has another list, whose parts are dealt
    otherwise, so the picture that failed may be in the other part of it;
    or, english, every one of them in English alone"""
    tag = tree.name
    log = tmp / ("%s-%s.log" % (tag, "linux" if where == "Linux" else "mac"))
    line = ("make --no-print-directory check-prep && " if prep else "") + ("SHOTS_ENGLISH=1 " if english else "") + \
        "python3 tools/check-run.py " + " ".join(checks)
    if where == "Linux":
        image = ubuntu_image(tree)
        seccomp = seccomp_profile(tree, tmp)
        box = tmp / ("in-" + tag)
        box.mkdir(exist_ok=True)
        with open(box / "tree.tar", "wb") as f:
            subprocess.run(["git", "archive", "--format=tar", "HEAD"], cwd=tree, stdout=f, check=True)
        script = ("set -e; mkdir -p /home/ci/work && cd /home/ci/work && tar -xf /in/tree.tar && "
                  "git init -q && git add -A && git -c user.name=train -c user.email=train@localhost "
                  "commit -qm train && " + line)
        LINUX_TIMES.mkdir(parents=True, exist_ok=True)
        with open(log, "w") as f, SAY.in_box(tree) as said:
            r = subprocess.run(["docker", "run", "--rm", "--init", "-u", "ci",
                                "-e", "CHECK_JOBS=" + (os.environ.get("CHECK_JOBS") or "4"),
                                "-e", "CHECK_TIMES_FILE=/times/check-times.tsv",
                                "-e", SHOTS_KEPT_OFF, "-e", "%s=%s" % (COMPUTER, platform.node()), "-e", "%s=%s" % (IMAGE_SAID, image),
                                "--security-opt", "seccomp=%s" % seccomp,
                                "-v", "%s:/in:ro" % box, "-v", "%s:/times" % LINUX_TIMES] + said +
                               [image, "bash", "-c", script], stdout=f, stderr=subprocess.STDOUT)
        rc = r.returncode
    else:
        rc = run_group(["sh", "-c", line], tree, log)
    failed = failures(log)
    text = Path(log).read_text(errors="replace")
    # A check with no line of its own, whole name, never ran and counts as
    # failed (its build failed, the run died); so do all of a run that failed
    # and names none
    passed = set(re.findall(r"^ok   (\S+) +[\d.]+ s", text, re.M))
    return {c: c in failed or c not in passed or (rc != 0 and not failed) for c in checks}, log


def culprits(base, prs, name, tmp, parts):
    """The PRs that fail a train's failed checks alone. Each failed check
    is run again, where it failed (here or in Ubuntu), on main alone and on
    main with each PR alone; a PR whose tree fails it, where main's does
    not, is that check's cause. Lines for the report, and the culprits'
    numbers. Nothing is run twice to see it pass: each tree runs each
    check once, and a check main fails too, or no PR fails alone (a flake,
    or two PRs together), drops nothing"""
    asked, english = {}, {}
    for what, ok, _, log in parts:
        if ok or not log:
            continue
        where = "Linux" if what.startswith("check-linux") else "macOS" if what.startswith("make ") else None
        if where:
            for c, line in failures(log).items():
                if not line.startswith(calm.BESIDE):
                    asked.setdefault(where, []).append(c)
                    if c == SHOTS:
                        english[where] = english.get(where, True) and shots_english(log)
    if not asked:
        return ["no check of its own failed (a build, Docker, a small job beside a timing check): "
                "nothing to look for"], []
    said, bad = [], set()
    trees = {}
    try:
        for p in [None] + list(prs):
            trees[p["number"] if p else 0] = alone_tree(tmp, base, p, name)
        for where, checks in asked.items():
            checks = list(dict.fromkeys(checks))
            en = english.get(where, False)
            on_main, _ = run_checks(trees[0], tmp, checks, where, english=en)
            if en:
                said.append("%s (%s): only English's own failures, so asked in English alone" % (SHOTS, where))
            for c in [c for c in checks if on_main[c]]:
                said.append("%s fails on main alone too (%s): no PR is its cause" % (c, where))
            checks = [c for c in checks if not on_main[c]]
            if not checks:
                continue
            found = {c: [] for c in checks}
            for p in prs:
                got, log = run_checks(trees[p["number"]], tmp, checks, where, english=en and SHOTS in checks)
                for c in checks:
                    if got[c]:
                        found[c].append(p["number"])
            for c, ns in found.items():
                if ns:
                    said.append("%s (%s) fails with %s alone" % (c, where, ", ".join("#%d" % n for n in ns)))
                    bad.update(ns)
                else:
                    said.append("%s (%s) passes on main with each PR alone: a flake, or two PRs together; "
                                "nothing dropped for it" % (c, where))
    finally:
        for tree in trees.values():
            git("worktree", "remove", "--force", str(tree), cwd=ROOT, check=False)
    return said, sorted(bad)


# ---- what was found, kept --------------------------------------------------------

def record_path(base, prs, whole=True):
    """One file for a main and its PRs, a gate without its Linux half in
    one of its own: it says nothing of what Ubuntu said, so it never takes
    the place of a whole gate's, passed or failed"""
    return KEPT / ("%s-%s%s" % (base[:12], "-".join(str(p["number"]) for p in prs), "" if whole else "-no-docker"))


def records():
    """The kept records, the newest first"""
    for p in sorted(KEPT.glob("*.json"), key=lambda p: p.stat().st_mtime, reverse=True):
        try:
            yield dict(json.loads(p.read_text()), file=p.stem)
        except (OSError, ValueError):
            continue


def whole_gate(rec, docker=True):
    """Whether a kept record is a gate of all that a run asks for: the count of
    what ran (ran_all) in this Mac's half, and with docker in Ubuntu's and
    RECHECKED proved. One from before the count is none. A record that rests on
    another's gate (kept_from) has no count of its own: it was written because
    that one had"""
    halves = {p.get("half") for p in rec.get("parts") or [] if p.get("ok") and "listed" in p}
    counted = rec.get("kind") == "kept" or {"macOS"} | ({"Ubuntu"} if docker else set()) <= halves
    return counted and (proved(rec.get("parts") or []) or not docker)


def kept_parts(rec):
    """A kept gate's parts for the report of a train that rests on it: when it
    ran, and of the numbers beside them the list RECHECKED was alone"""
    parts = []
    for p in rec["parts"]:
        what = Counted(p["what"] + " (kept from %s)" % rec["when"])
        what.more = {k: p[k] for k in ("rechecked",) if k in p}
        parts.append((what, p["ok"], p["s"], None))
    return parts


def release_sets(script):
    """Whether a release's script (tools/release.sh's text) sets RELEASE for
    all it runs: an export of its own, outside every function and condition,
    before its first check"""
    lines = script.splitlines()
    first = next((i for i, line in enumerate(lines) if re.match(r"(sh|bash|python3|make) ", line)), len(lines))
    return any(line == "export %s=1" % RELEASE for line in lines[:first])


def short_gate(rec):
    """Whether a kept gate went on from another or was a short second run:
    a release rests on neither"""
    return any("went_on" in p or "second_run" in p for p in rec.get("parts") or [])


def passed_before(tree_sha, docker=True):
    """The kept record of a gate that passed on this very tree: the same
    heads on the same main again, or, after a train that stopped between two
    of its merges, the PRs left on the main it had come to. The newest gate
    of the tree speaks for it. One without its Linux half (it proved no
    RECHECKED) stands only for a run without one (docker False: whole_gate)"""
    for rec in records():
        if rec.get("tree") != tree_sha:
            continue
        if rec.get("verdict") != "pass":
            return None
        if whole_gate(rec, docker) and not (os.environ.get(RELEASE) and short_gate(rec)):
            return rec
    return None


def passed_on_older(base, prs):
    """The kept record of a gate that passed with these heads on an older
    main, when what moved since is in RECHECKED alone (look_again then holds
    the train's new tree to that gate's); the newest, and none once a gate
    with these heads failed after it, whatever main that was on"""
    heads = {str(pr["number"]): pr["headRefOid"] for pr in prs}
    for rec in records():
        if rec.get("heads") != heads:
            continue
        if rec.get("verdict") != "pass":
            return None
        if not whole_gate(rec):
            continue
        try:
            # Its train's tree is in no branch by now: git may have dropped
            # it, or a part of it
            changed(rec["base"], rec["tree"])
            if not strays(changed(rec["base"], base)):
                return rec
        except Stop:
            continue
    return None


def keep(base, prs, name, tree_sha, notes, parts, verdict, merged=(), docker=True, kept_from=""):
    """The report (and, for a gate, its record: an integration alone never
    stands for a gate). docker: whether this run has a Linux half; one
    without may have taken a whole gate's kept parts, which stay a whole
    gate's. kept_from: the record (its file's name, no .json) of the gate the
    parts are from. The record's kind is "full", "no-docker" or "kept"; that
    gate's own record, when this is the same main with the same PRs, stays as
    the gate wrote it, with what merged since"""
    KEPT.mkdir(parents=True, exist_ok=True)
    rec = {"base": base, "heads": {str(p["number"]): p["headRefOid"] for p in prs}, "name": name,
           "kind": "kept" if kept_from else "full" if docker else "no-docker",
           "tree": tree_sha, "verdict": verdict, "when": time.strftime("%Y-%m-%d %H:%M"),
           "parts": [{"what": w, "ok": ok, "s": round(s), **getattr(w, "more", {})} for w, ok, s, _ in parts],
           "merged": list(merged)}
    if kept_from:
        rec["kept_from"] = kept_from
    path = record_path(base, prs, docker or not parts or proved(parts))
    if parts:
        if kept_from == path.name:
            rec = dict(json.loads(path.with_suffix(".json").read_text()), merged=list(merged))
        path.with_suffix(".json").write_text(json.dumps(rec, indent=1))
    else:
        path = path.with_name(path.name + "-integration")
    lines = ["merge train %s, %s" % (name, time.strftime("%Y-%m-%d %H:%M")), "main %s" % base[:12]]
    lines += notes
    lines.append("the train's tree %s" % tree_sha[:12])
    for w, ok, s, log in parts:
        lines.append("%s: %s in %.0f s%s" % (w, "passed" if ok else "FAILED", s, "" if ok or not log else
                                             " (log %s)" % log))
    lines.append("verdict: %s" % verdict)
    lines += list(merged)
    path.with_suffix(".txt").write_text("\n".join(lines) + "\n")
    return path.with_suffix(".txt")


# ---- a main that moved -------------------------------------------------------------

def changed(a, b):
    """The files that differ between two trees, a renamed one under both its
    names"""
    return [p for p in git("diff", "--name-only", "--no-renames", "-z", a, b).stdout.split("\0") if p]


def strays(paths):
    """Those RECHECKED does not list"""
    return [p for p in paths if not any(is_at(p, at) for at in RECHECKED)]


def some(paths):
    return ", ".join(paths[:5]) + (" and %d more" % (len(paths) - 5) if len(paths) > 5 else "")


def proof(ok, log=None):
    """A gate's part: whether RECHECKED held, with the list it was held to"""
    what = Counted(PROOF)
    what.more = {"rechecked": {at: list(checks) for at, checks in RECHECKED.items()}}
    return (what, ok, 0.0, log)


def proved(parts):
    """Whether a gate's parts (its own, or a record's) say RECHECKED held, as
    it is now: a list that got a path or lost a check since was not proved"""
    now = {at: list(checks) for at, checks in RECHECKED.items()}
    return any(what.startswith(PROOF) and ok and more.get("rechecked") == now for what, ok, more in (
        (p["what"], p["ok"], p) if isinstance(p, dict) else (p[0], p[1], getattr(p[0], "more", {})) for p in parts))


def look_again(tree, was, main, gated, tmp):
    """tree, the train's merges made again on a main that moved from was,
    held to the gated tree: only files RECHECKED lists may differ, and their
    checks pass on it. A line for the report; Stop otherwise."""
    moved = changed(was, main)
    differ = changed(gated, git("rev-parse", "HEAD^{tree}", cwd=tree).stdout.strip())
    other = strays(moved + differ)
    if other:
        raise Stop("with the new main it differs from the tree the gate checked in %s; run again" %
                   some(sorted(set(other))))
    checks = readers(moved + differ)
    failed, log = run_checks(tree, tmp, checks, "macOS", prep=False)
    bad = [c for c in checks if failed[c]]
    if bad:
        raise Stop("main moved in %s, and on it with the train %s failed (log %s)" % (
            some(moved), ", ".join(bad), log))
    said = "main moved to %s in %s alone: %s passed on it with the train's PRs" % (
        git("rev-parse", main).stdout.strip()[:12], some(moved), ", ".join(checks))
    print("merge train: " + said, flush=True)
    return said


def merge_again(prs, was, main, gated, name, tmp):
    """The PRs still to merge, merged again onto a main that moved
    (integrate, in a worktree of its own) and looked at (look_again): the
    train's commit after each, and a line for the report"""
    tree = Path(tempfile.mkdtemp(prefix="again-", dir=tmp)) / "train"
    git("worktree", "add", "-q", "--detach", str(tree), main)
    try:
        after = integrate(tree, prs, ["refs/train/%s/%d" % (name, p["number"]) for p in prs])[0] if prs else []
        return after, look_again(tree, was, main, gated, tmp)
    finally:
        git("worktree", "remove", "--force", str(tree), check=False)


# ---- merging on GitHub -----------------------------------------------------------

def plan_update(main, head, target, cwd=None):
    """Whether head merged onto main lands target's tree as it is: None if
    it does, else the files that would come out otherwise (a conflict in a
    list, a generated file stale). Stop when any of those is neither a list
    nor generated: then main merged into the branch would carry the train's
    own change to it, which is a hand's."""
    r = git("merge-tree", "--write-tree", "--name-only", "--no-messages", main, head, cwd=cwd, check=False)
    out = r.stdout.split()
    natural = out[0] if out else ""
    if r.returncode == 0 and natural == target:
        return None
    differ = set(out[1:]) if r.returncode else set()
    if natural:
        differ |= set(git("diff", "--name-only", natural, target, cwd=cwd).stdout.split())
    stray = sorted(p for p in differ if p not in LISTS and not generated(p))
    if stray:
        raise Stop("merged on main it would differ from the train in %s" % ", ".join(stray))
    return sorted(differ)


def update_commit(main, head, target, branch, differ, cwd=None):
    """main merged into a PR's branch, its tree the train's: the PR's head
    and main its parents, so the branch moves on and main merges it as it
    is. With nothing in differ it is git's own merge, for GitHub's sake
    (github_differs)"""
    why = ("The check lists joined as tools/merge-train.py joined them (%s)." % ", ".join(differ) if differ else
           "git merges the two with no conflict; GitHub found one, as they have several common ancestors.")
    return git("commit-tree", target, "-p", head, "-p", main, "-m",
               "Merge branch 'main' into %s\n\n%s" % (branch, why), cwd=cwd).stdout.strip()


def is_ours(pr, repo):
    """Whether pr's branch is in repo itself, so main can be merged into it"""
    return pr.get("headRepositoryOwner", {}).get("login") == repo.split("/")[0] and \
        (pr.get("headRepository") or {}).get("name") == repo.split("/")[1]


def github_differs(n, base, head):
    """Whether GitHub finds a conflict in PR n where git, on the base the
    train has, finds none. Seen on 2026-12-25 with the PRs that have several
    common ancestors with main, whose merge is a conflict on one of them
    alone: git takes them all, and GitHub's answer was that of one. The
    train stopped at the seventh of 25, main then a mix no gate had seen."""
    if git("merge-tree", "--write-tree", "--no-messages", base, head, check=False).returncode:
        return False
    # UNKNOWN until GitHub has worked it out, which being asked starts
    for attempt in range(10):
        says = gh_json("pr", "view", str(n), "--json", "mergeable")["mergeable"]
        if says != "UNKNOWN":
            break
        time.sleep(3)
    else:
        print("merge train: #%d: GitHub has not said in 30 s whether it merges" % n, flush=True)
    return says == "CONFLICTING"


def look_ahead(prs, after, base, repo):
    """Before a long gate, and before the first merge: which PRs will need
    main merged into their branch, each on main as the train has it at its
    turn, and by GitHub's own answer on main as it is. One whose branch is
    in another repository stops the train here, with nothing merged.
    GitHub's answer can still change as main moves on (merge_on_github)."""
    main = base
    for pr, train in zip(prs, after):
        n, head = pr["number"], pr["headRefOid"]
        try:
            differ = plan_update(main, head, git("rev-parse", train + "^{tree}").stdout.strip())
        except Stop as e:
            raise Stop("#%d %s: not merging it" % (n, e))
        main = train
        if differ is None:
            if not github_differs(n, base, head):
                continue
            why = "GitHub finds a conflict where git finds none"
        else:
            why = ", ".join(differ)
        if not is_ours(pr, repo):
            raise Stop("#%d needs main merged into its branch (%s), which is in another repository: "
                       "merge it by hand" % (n, why))
        print("merge train: #%d will get main merged into %s first (%s)" % (n, pr["headRefName"], why), flush=True)


def merge_on_github(prs, after, base_tree, repo, name, tmp, listed):
    """Each PR merged on GitHub in order, each landing its train tree on
    main. When main moved in files RECHECKED lists alone (and the gate
    proved the list: listed), the PRs left are merged again on it first
    (merge_again), as often as it moves; moved elsewhere, Stop. A PR whose
    own merge would land another tree (its lists needed joining, or the
    generated files writing again), or in which GitHub finds a conflict that
    git does not (github_differs), gets a merge of main into its branch
    first whose tree is the train's, pushed to the branch. Lines for the
    report."""
    said = []
    want = base_tree
    gated = git("rev-parse", after[-1] + "^{tree}").stdout.strip()
    left = list(zip(prs, after))

    def moved(main, n):
        other = strays(changed(want, main))
        if other or not listed:
            raise Stop("main (%s) is not the tree the gate checked before #%d: it moved%s; run again" % (
                main[:12], n, " in " + some(other) if other else
                ", and this gate did not prove which checks read what moved"))

    def main_into(pr, now, main, target, differ, why):
        """main merged into pr's branch, its tree the train's, and pushed:
        the head to merge"""
        n = pr["number"]
        if not is_ours(dict(pr, headRepository=now.get("headRepository")), repo):
            raise Stop("#%d needs main merged into its branch (%s), which is in another repository: "
                       "merge it by hand" % (n, why))
        head = update_commit(main, pr["headRefOid"], target, pr["headRefName"], differ)
        git("-c", "credential.helper=", "-c", "credential.helper=!gh auth git-credential",
            "push", "-q", "origin", "%s:refs/heads/%s" % (head, pr["headRefName"]))
        print("merge train: #%d: main merged into %s (%s), pushed at %s" % (
            n, pr["headRefName"], why, head[:12]), flush=True)
        said.append("#%d: main merged into its branch first (%s), at %s" % (n, why, head[:12]))
        return head

    while left:
        pr, train = left[0]
        n = pr["number"]
        now = gh_json("pr", "view", str(n), "--json", "state,headRefOid,headRefName,headRepository")
        if now["state"] != "OPEN" or now["headRefOid"] != pr["headRefOid"]:
            raise Stop("#%d is %s at %s, not open at the head the gate took (%s): run again" % (
                n, now["state"].lower(), now["headRefOid"][:12], pr["headRefOid"][:12]))
        main = fetch_main(name)
        if git("rev-parse", main + "^{tree}").stdout.strip() != want:
            moved(main, n)
            again, line = merge_again([p for p, _ in left], want, main, gated, name, tmp)
            said.append(line)
            left = [(p, t) for (p, _), t in zip(left, again)]
            want = git("rev-parse", main + "^{tree}").stdout.strip()
            # The checks took a while: main is looked at once more
            continue
        target = git("rev-parse", train + "^{tree}").stdout.strip()
        head = pr["headRefOid"]
        try:
            differ = plan_update(main, head, target)
        except Stop as e:
            raise Stop("#%d %s: not merging it" % (n, e))
        if differ is not None:
            head = main_into(pr, now, main, target, differ, ", ".join(differ))
        for attempt in range(10):
            r = subprocess.run(["gh", "pr", "merge", str(n), "--merge", "--match-head-commit", head],
                               cwd=ROOT, text=True, capture_output=True)
            if r.returncode == 0:
                break
            # GitHub takes a pushed head, and works out its mergeability, a
            # moment after the push: until then a merge at that head is refused
            said_now = (r.stderr + r.stdout).lower()
            if differ is None and ("merge conflicts" in said_now or "cannot be cleanly created" in said_now):
                # plan_update has just seen git merge it to the train's tree
                differ = []
                head = main_into(pr, now, main, target, differ, "GitHub finds a conflict where git finds none")
                continue
            if differ is None and "not mergeable" not in said_now and "head branch was modified" not in said_now:
                raise Stop("gh pr merge %d: %s" % (n, r.stderr.strip()))
            time.sleep(6)
        else:
            raise Stop("gh pr merge %d: %s" % (n, r.stderr.strip()))
        for attempt in range(20):
            now_main = fetch_main(name)
            if now_main != main:
                break
            time.sleep(3)
        got = git("rev-parse", now_main + "^{tree}").stdout.strip()
        left.pop(0)
        want = target
        if got == target:
            print("merge train: #%d merged on GitHub; main %s, the train's tree" % (n, now_main[:12]), flush=True)
            said.append("#%d merged on GitHub (main's tree the train's)" % n)
            continue
        # Another merge landed beside this one
        other = strays(changed(target, now_main))
        if other or not listed:
            raise Stop("#%d merged, but main's tree (%s) is not the train's (%s)%s: look before merging more"
                       % (n, got[:12], target[:12], ", it differs in " + some(other) if other else ""))
        print("merge train: #%d merged on GitHub; main %s, moved beside it" % (n, now_main[:12]), flush=True)
        said.append("#%d merged on GitHub (main moved beside it)" % n)
        if not left:
            said.append(merge_again([], target, now_main, gated, name, tmp)[1])
    return said


# ---- the train ------------------------------------------------------------------

def claim(name):
    """Where a train's name is held from the moment it is taken: its refs
    (refs/train/NAME/) and its branch come later"""
    return "refs/train/%s/name" % name


def gone(blob):
    """Whether the train that wrote this claim runs no more. A claim that says
    no pid (one from before they did) may be anybody's: held"""
    said = re.fullmatch(r"(\d+) (\S.*)", git("cat-file", "-p", blob, check=False).stdout.strip())
    return bool(said) and not calm.lives(said.group(1), said.group(2))


def free_name(name):
    """The first of NAME, NAME-2 ... that no branch and no other running
    train has, held for this one: git makes the claim only where there is
    none, so of two trains started together one gets the next name, and
    neither fetches into the other's refs or removes them. The claim says who
    made it (its pid, and when that began): a train killed outright leaves
    it, and the next takes it over, in one step again. The branch it may have
    left keeps its name"""
    me = subprocess.run(["git", "hash-object", "-w", "--stdin"], cwd=ROOT, text=True, capture_output=True, check=True,
                        input="%d %s\n" % (os.getpid(), calm.born(os.getpid()))).stdout.strip()
    for one in [name] + ["%s-%d" % (name, k) for k in range(2, 100)]:
        old = git("rev-parse", "--verify", "-q", claim(one), check=False).stdout.strip()
        if (old and not gone(old)) or git("update-ref", claim(one), me, old or "0" * 40, check=False).returncode:
            continue
        if git("rev-parse", "--verify", "-q", "refs/heads/" + one, check=False).returncode:
            return one
        git("update-ref", "-d", claim(one))
    raise Stop("branches %s-2 to -99 are all taken: --name another" % name)


def main():
    global SLOT_WAIT
    os.environ.update([SHOTS_KEPT_OFF.split("=")])        # for every check this train runs on this computer
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("prs", nargs="+", type=int, help="pull request numbers, in merge order")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--integrate-only", action="store_true",
                      help="the merges alone, the worktree kept and its path printed (a test card's tree)")
    mode.add_argument("--merge", action="store_true", help="after the gate, merge each PR on GitHub")
    mode.add_argument("--push", action="store_true", help="after the gate, push the train and open its pull request")
    ap.add_argument("--no-check", action="store_true", help="no gate")
    ap.add_argument("--no-docker", action="store_true", help="the gate without its Linux half")
    ap.add_argument("--recheck", action="store_true", help="the gate even if this tree passed it")
    ap.add_argument("--go-on", metavar="DIR", type=Path,
                    help="go on, once, from the gate of this very tree that stopped: DIR is its folder (the one of "
                         "its make-check.log); only the checks with no verdict there run. Not for a release")
    ap.add_argument("--second-run", metavar="DIR", type=Path,
                    help="the short second run of the gate in DIR that was red in checks' own test scripts, repaired "
                         "in this train's tree: those checks run, the others stand on that gate's logs. With "
                         "--cause. Not for a release")
    ap.add_argument("--cause", metavar="FILE", type=Path,
                    help="with --second-run: the file with the proof of each red check's cause")
    ap.add_argument("--keep", action="store_true", help="keep the worktree")
    ap.add_argument("--name", help="the branch (train-<numbers>)")
    ap.add_argument("--base", default="main", help="the branch the train is for (main)")
    ap.add_argument("--small", type=int, default=SMALL, metavar="N",
                    help="with --merge, N PRs a train at most, the rest in trains after it (4)")
    ap.add_argument("--no-bisect", action="store_true",
                    help="a failed gate is not looked into PR by PR")
    ap.add_argument("--slot-wait", type=float, default=15.0, metavar="MIN",
                    help="stop after MIN minutes waiting for a check slot (15)")
    args = ap.parse_args()
    SLOT_WAIT = args.slot_wait * 60
    asked_keep = args.keep
    if args.integrate_only:
        args.no_check = args.keep = True
    if args.merge and args.no_check:
        ap.error("--merge merges only what the gate passed: no --no-check")
    if args.merge and args.base != "main":
        ap.error("--merge is for main")
    if bool(args.second_run) != bool(args.cause) or args.second_run and args.go_on:
        ap.error("--second-run takes --cause FILE, and not --go-on")
    # Small trains: the first N now, the rest each in a train of its own
    # turn after (train_of_the_rest), so one PR's failure costs the PRs of
    # its own train, and they are found by the bisect in minutes
    OPTS[:] = (["--merge"] if args.merge else []) + (["--no-docker"] if args.no_docker else []) + \
        (["--no-bisect"] if args.no_bisect else []) + ["--small", str(args.small), "--slot-wait",
                                                       "%g" % args.slot_wait, "--base", args.base]
    later = []
    if args.merge and args.small > 0 and len(args.prs) > args.small and not (args.go_on or args.second_run):
        later = args.prs[args.small:]
        args.prs = args.prs[:args.small]
        print("merge train: %d PRs: this train %s, then %s" % (
            len(args.prs) + len(later), " ".join("#%d" % n for n in args.prs),
            " ".join("#%d" % n for n in later)), flush=True)

    def stop(signum, frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGHUP, stop)

    SAY.off()
    prs, tmp, tree, name, pushed, done, again = [], None, None, None, False, False, []
    try:
        name = free_name(args.name or "train-" + "-".join(str(n) for n in args.prs))
        repo = gh_json("repo", "view", "--json", "nameWithOwner")["nameWithOwner"]
        for n in args.prs:
            pr = gh_json("pr", "view", str(n), "--json",
                         "number,title,state,isDraft,baseRefName,headRefName,headRefOid,headRepository,"
                         "headRepositoryOwner")
            if pr["state"] != "OPEN":
                raise Stop("#%d is %s" % (n, pr["state"].lower()))
            if pr["baseRefName"] != args.base:
                raise Stop("#%d is for %s, not %s" % (n, pr["baseRefName"], args.base))
            if pr["isDraft"]:
                if args.merge:
                    raise Stop("#%d is a draft: mark it ready first" % n)
                print("merge train: #%d is a draft; it goes in anyway" % n)
            prs.append(pr)

        t0 = time.time()
        refs = ["+refs/pull/%d/head:refs/train/%s/%d" % (pr["number"], name, pr["number"]) for pr in prs]
        print("merge train: fetching %s and %d heads" % (args.base, len(prs)), flush=True)
        base = fetch_main(name, *refs, base=args.base)
        for pr in prs:
            got = git("rev-parse", "refs/train/%s/%d" % (name, pr["number"])).stdout.strip()
            if got != pr["headRefOid"]:
                raise Stop("#%d moved while it was fetched; run again" % pr["number"])

        tmp = Path(tempfile.mkdtemp(prefix="zyperos-train-"))
        tree = tmp / "train"
        git("worktree", "add", "-q", "-b", name, str(tree), base)
        after, notes = integrate(tree, prs, ["refs/train/%s/%d" % (name, pr["number"]) for pr in prs])
        head = git("rev-parse", "HEAD", cwd=tree).stdout.strip()
        tree_sha = git("rev-parse", "HEAD^{tree}", cwd=tree).stdout.strip()
        print("merge train: %d PRs merged in %.0f s; %s at %s" % (len(prs), time.time() - t0, name, head[:12]),
              flush=True)

        if args.merge:
            look_ahead(prs, after, base, repo)

        parts, verdict = [], "not checked (--no-check)"
        kept_from = ""
        if not args.no_check:
            before = None if args.recheck else passed_before(tree_sha, not args.no_docker)
            if before:
                print("merge train: this very tree passed the gate at %s; not run again "
                      "(--recheck runs it)" % before["when"], flush=True)
                parts, verdict, kept_from = kept_parts(before), "pass", before["file"]
                (tmp / RESTS_ON).write_text(kept_from + "\n")
            older = None if args.recheck or verdict == "pass" else passed_on_older(base, prs)
            if older:
                (tmp / RESTS_ON).write_text(older["file"] + "\n")
                try:
                    notes.append(look_again(tree, older["base"], base, older["tree"], tmp))
                    print("merge train: these heads passed the gate at %s on main %s; not run again "
                          "(--recheck runs it)" % (older["when"], older["base"][:12]), flush=True)
                    parts, verdict, kept_from = kept_parts(older), "pass", older["file"]
                except Stop as e:
                    (tmp / RESTS_ON).unlink()
                    print("merge train: the gate kept from %s is not this train's: %s" % (older["when"], e),
                          flush=True)
            # What this train is made from, for a second run that is held to it
            (tmp / TRAIN_SAID).write_text(json.dumps({"base": base, "tree": tree_sha, "heads": {
                str(p["number"]): p["headRefOid"] for p in prs}}) + "\n")
            if verdict != "pass" and args.second_run:
                parts = second_run(tree, tmp, name, not args.no_docker, args.second_run, args.cause,
                                   (base, {str(p["number"]): p["headRefOid"] for p in prs}))
                verdict = "pass" if all(ok for _, ok, _, _ in parts) else "FAIL"
                # No look PR by PR after it: the cause first, then the whole gate
                args.no_bisect = True
            elif verdict != "pass":
                parts = gate(tree, tmp, name, not args.no_docker, before=args.go_on)
                verdict = "pass" if all(ok for _, ok, _, _ in parts) else "FAIL"
        seen = register(name, parts) if verdict == "FAIL" else []
        report = keep(base, prs, name, tree_sha, notes + seen, parts, verdict, docker=not args.no_docker,
                      kept_from=kept_from)
        if verdict == "FAIL":
            args.keep = True
            for w, ok, _, log in parts:
                if not ok and log:
                    print("\n=== %s (%s) ===\n%s" % (w, log, tail(log)), file=sys.stderr)
            for line in seen:
                print("merge train: " + line, file=sys.stderr)
            # Which PR: each failed check on main with each PR alone. With
            # --merge, a train of the rest then runs from the start: the
            # whole gate again, nothing of this one's kept for it
            if len(prs) > 1 and not args.no_bisect:
                print("merge train: the failed checks on main with each PR alone", flush=True)
                said, bad = culprits(base, prs, name, tmp, parts)
                for line in said:
                    print("merge train:   " + line, flush=True)
                keep(base, prs, name, tree_sha, notes + seen + said, parts, verdict,
                     docker=not args.no_docker)
                rest = [p["number"] for p in prs if p["number"] not in bad]
                if args.merge and bad and rest:
                    print("merge train: left out %s; a train of the rest: %s" % (
                        " ".join("#%d" % n for n in bad), " ".join("#%d" % n for n in rest)), flush=True)
                    again.extend(rest)
            print("merge train: the gate FAILED; the train is in %s; report %s" % (tree, report), file=sys.stderr)
            return 1
        if parts:
            print("merge train: the gate passed: " + "; ".join("%s %.0f s" % (w, s) for w, _, s, _ in parts))

        if args.merge:
            look_ahead(prs, after, base, repo)
            merged = merge_on_github(prs, after, git("rev-parse", base + "^{tree}").stdout.strip(), repo,
                                     name, tmp, proved(parts))
            report = keep(base, prs, name, tree_sha, notes, parts, verdict, merged,
                          docker=not args.no_docker, kept_from=kept_from)
            print("merge train: all %d merged; report %s" % (len(prs), report))
        elif args.push:
            git("-c", "credential.helper=", "-c", "credential.helper=!gh auth git-credential",
                "push", "-q", "origin", "HEAD:refs/heads/" + name, cwd=tree, capture=False)
            pushed = True
            body = ["Merges these pull requests onto `%s` together, in this order:" % args.base, ""]
            body += ["- #%d %s (head `%s`)" % (p["number"], p["title"], p["headRefOid"][:12]) for p in prs]
            body += ["", "Built with `tools/merge-train.py`: %s." % (
                "; ".join("%s %s" % (w, "passed" if ok else "failed") for w, ok, _, _ in parts) or verdict), "",
                "Merge it with a merge commit (`gh pr merge --merge`), not a squash or a rebase: "
                "then each pull request's own commits are in `%s`, and GitHub marks each one "
                "merged. A PR that got a new commit after this train was built is not in it." % args.base]
            title = "Merge train: " + ", ".join("#%d" % p["number"] for p in prs)
            r = subprocess.run(["gh", "pr", "create", "--base", args.base, "--head", name, "--title", title,
                                "--body", "\n".join(body)], cwd=ROOT, text=True, stdout=subprocess.PIPE)
            print("merge train: pushed %s at %s; its pull request: %s" % (name, head[:12], r.stdout.strip()))
        elif args.integrate_only:
            print("merge train: the integration is %s (branch %s at %s); report %s" % (tree, name, head[:12], report))
            print(tree)
        else:
            print("merge train: %s at %s, here only; report %s. --merge merges the PRs, --push opens "
                  "the train's own pull request" % (name, head[:12], report))
        done = True
        return 0
    except Stop as e:
        print("merge train: %s" % e, file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("merge train: stopped", file=sys.stderr)
        return 130
    finally:
        SAY.end()
        for ref in ["refs/train/%s/%d" % (name, pr["number"]) for pr in prs] + \
                ([main_ref(name), claim(name)] if name else []):
            git("update-ref", "-d", ref, check=False)
        # An integration that stopped at a PR is nothing to build from
        if args.integrate_only and not done and not asked_keep:
            args.keep = False
        RERUN[:] = again + later
        if tree is not None:
            # A gate stopped in its checks: its folder is what --go-on takes
            if not done and tmp is not None and (tmp / "make-check.log").is_file():
                args.keep = True
            if args.keep:
                if not args.integrate_only:
                    print("merge train: the worktree is %s (git worktree remove %s when done)" % (tree, tree))
            else:
                git("worktree", "remove", "--force", str(tree), check=False)
                shutil.rmtree(tmp, ignore_errors=True)
                # Pushed, the branch is the remote's; failed, it is nothing
                if pushed or not done or args.merge:
                    git("branch", "-q", "-D", name, check=False)


def train_of_the_rest():
    """main(), and after a failed train with culprits found, a train of the
    rest (main() leaves their numbers in RERUN), as a new process: the gate
    from the start"""
    rc = main()
    if RERUN:
        return subprocess.call([sys.executable, "-u", __file__] + OPTS + [str(n) for n in RERUN])
    return rc


# The PRs a train of the rest takes (main() leaves them), and the options it
# runs with, this one's (but its name and --keep)
RERUN, OPTS = [], []

if __name__ == "__main__":
    sys.exit(train_of_the_rest())
