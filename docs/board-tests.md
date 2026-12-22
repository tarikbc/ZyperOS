# Writing a test

A test finds out something about a handheld that only the handheld can say:
which light is on which pin, whether the rumble motor runs. It is a shell
script that ZyperOS runs on a player's handheld, asks its questions with,
and then undoes. The script runs as root, so it is signed by a person who
has read all of it, and **Tests and Fixes** runs no file that is not signed
with a key the handheld's system image trusts.

[The guide](guide.md#controls-and-menus) has what the player sees, under
**Tests and Fixes**. The first test, [which light is
which](../board-tests/which-light/test.sh), is the one to copy.

## A test's two files

A test is written as two files: the header's lines and the script.

```
kind test
item 220
id 220-lights-1
name Which Light Is Which
says It turns on one light at a time and asks which color you see. At the end it lets every light go; a restart sets all of them as at any start.
handheld r36s
board R36S clone: R36 Ultra
version 1.1.3-rc.1 1.2.0
ends 2027-01-31
limit 300
```

| Line | What it holds |
|---|---|
| `kind` | `test`. A `fix` is in the format already, but ZyperOS does not run one yet |
| `item` | the number of the Board's item, 1 to 99999 |
| `id` | the test's own name, `a-z`, `0-9` and `-`, 40 at most. Give each change a new one: of two files with one id, the list shows one |
| `name` | its row and its page's title, 40 bytes at most |
| `says` | what it does, on its page, 200 bytes at most |
| `handheld` | a device id (`config/handhelds`); one line for each |
| `board` | the start of the board's model, as `/proc/device-tree/model` has it, one line for each. With none, every board of the handhelds |
| `version` | the first and the last ZyperOS it runs on |
| `ends` | the last day it runs, `YYYY-MM-DD`. A handheld whose clock was never set does not check it |
| `limit` | the most the test may take, in seconds, 1 to 900, the player's time to answer included |

All of these but `board` must be there, and only `handheld` and `board`
may come more than once, 16 times at most. A line this ZyperOS does not
know is refused, and so is the whole file. The header is 16 KB at most and
the script 256 KB.

**Versions.** `1.1.3-rc.1` is older than `1.1.3`. A test that starts at
`1.1.3` is not for the release candidates of 1.1.3: when testers on them
are to run it too, start at `1.1.3-rc.1`. The signing command says when the
first version has no suffix. The words of two suffixes compare by their
bytes, so `1.1.3-lights.1` is older than `1.1.3-rc.1`.

## The script

The first line is `#!/bin/sh`, for BusyBox's shell. It is run as
`sh script test`, and then, however that ended, as `sh script undo`:

```sh
#!/bin/sh
case $1 in
test)
	line_on LED:red:status
	step 1 1 "Look at the light."
	sleep 1.4
	# X, Again, ends ask with 3: ask once more
	until ask light-1 "Which color is lit?" Red Blue Nothing; do
		sleep 1
	done
	;;
undo)
	lines_release
	;;
esac
```

It starts in `/` with no input, with `HOME=/tmp` and a `PATH` of the test's
words and the system's programs. What it prints goes to the test's log, of
which the first 64 KB are kept. A part that ends with another status than 0
is a test that failed.

### Its words

| Word | What it does |
|---|---|
| `step N TOTAL "words"` | shows step N of TOTAL (999 at most) with its words and a bar, 200 bytes at most |
| `ask KEY "question" ANSWER...` | asks, and waits. 1 to 6 answers of 48 bytes at most each; **Not Sure** is added, and is not one of yours. It prints the answer chosen and ends with 0, or prints nothing and ends with 3 when the player pressed **X**, Again: show the thing once more and ask again. KEY is 1 to 32 of `a-z`, `0-9`, `_` and `-`; the question 200 bytes at most |
| `note "words"` | a line in the log, 200 bytes at most |
| `line_on NAME` | turns a light or a free line on. Ends with 4 when it is not there or something else uses it, and the log says why |
| `line_off NAME` | turns it off, ending the same way |
| `lines_release` | lets go of every light and line: a light as it was, a line as an input |

`step` and `ask` are for `test` alone: in `undo`, and once the test is being
ended, they do nothing and end with 2. A word used wrongly (too long, a
control character, a seventh answer) makes it a test that failed, and in
`test` the script is ended there. In `undo` it counts as an undo that
failed, so ZyperOS asks for a restart. The script's words are shown as it
writes them, in no other language.

**Write each question's key out**, `ask light-1`, not `ask light-$n`. ZyperOS
reads the keys in the script's text, so that **Your Answers** has a row for
each, and says **Not run** for one the test did not get to. A key the shell
makes has a row only once it is answered. The player reads the keys there:
keep them short and plain. A test has 32 questions at most.

### Lights and lines

A NAME is `LED:<name>`, an LED of `/sys/class/leds`, or `GPIO:<bank>:<line>`,
a line of a GPIO bank (`GPIO:2:1` is line 1 of `gpio2`). ZyperOS holds them,
not the script, 32 at once at most:

- A line is taken only when no driver holds it and the pin controller says
  nothing uses its pin. Where that cannot be told, it is not taken.
- An LED's trigger is taken off while it is held, and the LED is written
  again each second, on or off, as other programs write the red and the
  blue one.
- On is `1` for an LED's brightness and high for a line.
- Each is let go after `undo`, however the test ended: an LED to the
  brightness and trigger it had. A line is left an input, no longer
  exported, which may not be what the bootloader had set.

Turn lights and lines on with these words only, never by writing to `/sys`
yourself: only what ZyperOS holds is given back.

## How a test ends

The player can stop it at any question or step, and it is stopped when its
`limit` is up or the handheld is to go off (**POWER**, or an empty battery).
The script gets `TERM`, and `KILL` 3 seconds later. Then `undo` runs, for 20 seconds at
most, and then the lights and lines are let go. Programs the script started
and left are ended after each part.

When something was not put back (an `undo` that failed or was ended, a
light or line that was not let go, the program that runs the test killed
under it), ZyperOS asks
the player to restart the handheld, after that test and after each later
one, until there has been a restart.

A forced restart, a crash or a power cut in the middle runs no `undo`. That
is why a test may change nothing that lives through a restart.

The answers are kept when the player chooses **Keep**, in `board-tests.log`
in the card's `.userdata/<id>/logs/`, with the test, the handheld, the board,
the version, how it ended and the script's log. **Report a Bug** sends that
file with the logs. Network addresses and quoted words are masked in the
script's log there, but not in the answers: print and ask nothing that is
private.

## What the protection does not do

While the script runs, the cards with the games are read-only to it, and so
is every other place they are mounted, and it has no `debugfs`. This is
against mistakes, an `rm -rf` of the wrong folder. **It is not against a
script that means harm, or that is wrong about what it writes: the script
is root.** It can mount a card for writing again or write to its device, and
all else is open to it as to any root program: the running system, `/sys`,
the card's other partitions, a USB drive. Nothing it changes there itself is
put back. A program it starts with an environment of its own can outlive a
killed test run.

The signature guards against a bad `.zytest` file, not against a card whose
`ZyperOS` folder someone else wrote: the program that checks it is in that
folder.

## Signing

```sh
tools/board-test.sh sign HEAD SCRIPT OUT [KEY]   # makes OUT, a .zytest
tools/board-test.sh show FILE                    # reads a signed one
```

The key is the [System Update key](updates.md#keys): a handheld checks a
test against the public keys in its system image. The command wants a real
terminal. It shows the words the player reads and the whole script with its
lines numbered, and signs when the item's number is typed. It refuses a file
with anything but plain ASCII text, tabs and newlines (the script and the
header both), a file that does not end with a newline, and an `OUT` that is
there already.

Before typing the number, check:

- **Nothing in it lives through a restart.** No write to a disk, a partition
  or a flash, to the bootloader or to a chip that remembers (a battery
  gauge's, a clock's).
- **Only named lines.** Each `LED:` and `GPIO:` name is one that the board's
  own files give for what the test is about. A free pin is not a safe one.
- Everything it writes itself, `undo` writes back.
- `says` is what the script does, and nothing it prints or asks is private.
- It prints no Wi-Fi or Bluetooth names, as `iw` and `bluetoothctl` give
  them: those are not masked in the log.
- `handheld` and `board` name no more boards than the lines are right for,
  and `version` and `ends` are no wider than the test needs.

The player copies the `.zytest` file into the card's `Tests` folder, and
finds it in **MENU > Help > Tests and Fixes**. What runs is the file that was
listed there, byte for byte: after another one is copied over it, ZyperOS says
that the test has changed and reads the folder again.

To check the reader, the helper and the signing after a change to them:
`make check-board-test check-board-test-walk`.
