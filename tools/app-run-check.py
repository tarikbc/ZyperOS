#!/usr/bin/env python3
"""make check-app-run: an app from the Apps shelf, handed to launch.sh.

launch.sh's run_app, on a copy with the card, /tmp and the system's
/usr/lib/zyperos in a scratch folder, and stand-ins for the launcher, zyapp,
the app and portkeys (as check-pico8-quit runs run_port). Run by sh, and by
dash and busybox's sh where the computer has them, never by bash: an app
needs none, and a handheld whose image has no bash starts apps too.

- The launcher's request (the id, a tab, the Display word) starts
  `zyapp start <card>/Apps <id> <card>` in a session of its own, with SDL's
  renderer and the Display word as a port has them, after `zyapp extract` put
  the manifest where the in-game menu reads it; portkeys beside it with
  --app, --menu and the Apps tag; its output in Apps/<id>/log.txt and in the
  launcher's log; its play time closed once after it (--port-played, as a
  port's); the shelf back after it, the request and the menu's folder gone.
- Quit in the in-game menu (USR2) and POWER (USR1): TERM at once; an app
  that takes no TERM is killed 2 s later, and the log says so; POWER powers
  off after it. Each signal is sent only while the kernel says the app is
  launch.sh's own child still, read past the name the app gave its process:
  an app whose name holds a new line, a ") " and numbers, or spaces and
  brackets is ended as any other; a line that cannot be read is said in
  the log and the end goes on.
- Whether the system holds a box is asked of its kernel (`zyrun --probe`)
  when the first app is started, never before the launcher: a start of the
  handheld runs no program for apps. The answer is kept in the system's own
  folder on the card, under the kernel's own line and the image's version
  line (apps_ask, apps_probe), and a start with a kept answer for this
  system asks nobody; one kept for another kernel or version, or a file
  that is no answer, is asked again. Yes: the launcher reads the image's
  own system file, and the app starts. No, with zyrun's line (a kernel
  with no system call filter) or from a zyrun that does not know the
  question: the launcher that comes back is given the system file as this
  start writes it, the image's but for `apps` and `store` in its "has"
  line, every other line and word as it was; the request is refused with
  the kernel's reason in the log, nothing started, the request dropped;
  and a later start with that kept no shows no Apps from its first frame.
  A handheld whose device.sh says no apps asks nothing, and its launcher
  is given the same file.
- What starts nothing, each said in the log with the launcher back: a system
  image with no zyapp, a handheld whose system starts no apps (HAS_APPS=0),
  a kernel that holds no box, an id that is no id, an app that is not on
  the card; and an app that zyapp refuses (status 125) is said too.
- The store's word (zystore gate, store/store.h), where the system image has
  zystore: asked with the id and the card before anything is started, the
  app's id in /tmp/zyperos_app_running from before the question until the
  app has ended; an app starts on its yes alone (status 0): a build the
  store stopped (status 5) starts nothing, and the log says the store's
  reason, and so does every other status (a zystore that crashed or was
  killed has not said yes); an image with no zystore starts apps as before.
- System V shared memory and semaphores, which the sound's mix is made of
  and which are the whole system's: zyapp sweep removes what there is
  before the app starts and after every end of it (its own end, Quit, a
  kill, POWER, a refused start), before the folder picker and before the
  launcher is back; nothing is looked for where no app ran.
- A kernel with no limit for an app's processes holds no box: the reason goes
  into the log, and no app starts there.
- The level a kernel states about apps and whether a handheld is open
  (device.sh's APPS_KERNEL and APPS_OPEN), on each handheld whose
  image has the tools: a kernel with no word, one that states less than the
  line asks and a device.sh with no line each start nothing and have no apps,
  by zyrun's own answer (tools/zyrun-level.c); with each handheld's own
  APPS_OPEN as its device.sh has it, a release, a release candidate and a
  test card's build each start any app of the store on the images of the
  list here (OPEN), and not on a kernel with no word; not open yet, a
  release has no Apps and a test card's build has, on a kernel that states the
  level alone; a release candidate has them only with Limit Test's pack on the
  card, known by its SHA-256 and not by its folder, with no store, and starts
  that pack, Books' and Files' and no other; and which versions are a test build, as
  src/reportlink.c says.
- An app's group of processes (the kernel's pids controller, where it has
  it): where the group has the kernel's file to kill it by, launch.sh
  writes it beside its signals, at the kill 2 s after a TERM and after
  every end; where there is none nothing under /sys/fs/cgroup is made or
  written; and nothing of a port's start or end names a group.
- With no pipe for its output an app runs with no log: its output is never
  the launcher's own log. With one, zyapp log is given the app's id.
- What the launcher left of the player's settings (/tmp/zyperos_app_env)
  goes to zyapp as --env, and is gone once the app has ended; with none
  there is no --env. --picker says this launch.sh shows the folder picker.
- The folder picker (the SDK's zy_pick_folder): an app that ends with its
  status (86) and its request in its own folder has the launcher started
  for the list alone (--pick-folder, the card and the app's folder), with
  portkeys ended first, then is started again with the same words, its
  play time closed once after it all; the status with no request file, or
  the file with another status, is the app's own end.
- The picker is the player's, never an app's way to stay: an app the
  player ended (Quit, POWER) that answers with the picker's status and a
  request is ended, with no list; a request after the player's B in the
  list, in the same run, is ended; one run shows four lists at the most;
  POWER in the list powers off, a list that was not shown ends the run, and
  a Quit from outside while the list is up ends the list at once.
- The equalizer over its sound, where the image has the plugin and the
  launcher's bands are there: the app's PCMs and their hook written as a
  port's are, given to zyapp (--eq) with the bands' file, the hook after
  alsa.conf in the app's ALSA_CONFIG_PATH, and both gone after it; with no
  plugin, no --eq and no ALSA_CONFIG_PATH. On a handheld with a second card
  slot, cardslot's state file goes to zyapp too (--card2).
- The sound settings of the system's programs name the headsets' file too
  (a USB adapter's in /run/usb-bt, the Brick's in .userdata), which no box
  has: with and without a headset in it the app's name only files its box
  has, so alsa-lib says of none that it cannot be read; zyapp is not given
  it, and the launcher has it as before.
- The motor's pipe (src/zyrun.h, "The motor"): a folder for this run with
  the pipe in it, made before portkeys and the app are started, given to
  portkeys (--rumble, the pipe) and to zyapp (--rumble, the folder), there
  again for a start after the folder picker, and gone once the app has
  ended; on a handheld with no portkeys there is none, and zyapp is not
  given one.
- The frame buffer's node, on a handheld whose device.sh says its SDL asks
  it for the screen's size (APP_FB=1): zyapp is given --fb; on any other,
  no such word.
- No bash was run for any of it.

And the launcher's half, the real one (build-native/zyperos, make native) in
desk mode's dummy window, on a card with an app's folder: an open of
<card>/Apps/<id> on its command channel (src/ctl.h), as px2-open sends it,
is answered ok with the app's id, writes the request launch.sh reads (the
id, a tab, the Display word: whether the app starts is launch.sh's to say,
which asked the kernel), leaves the port record px2-open's status
reads and where MENU's screenshot goes, and the launcher ends for it; a
folder with no pack, a name that is no id and a path beyond the pack are
each refused with their code, nothing written. With the request it leaves
what the player set (src/appenv.h): the theme that is on, its tone and
accent, the language, the clock's form, the motor's level and the battery
icon as the settings have them, every line one zyapp takes. That launcher
reads the system file of a start whose kernel holds a box, and has Apps on
its home; started again on the file launch.sh wrote for a kernel that holds
none, with the same card, its Apps has none of the card's apps and it reads
no app's folder.

And the in-game menu, the launcher started for it as portkeys starts it
(--port-menu): over an app (the tag APPS) it starts no UI sounds and says
so, never opening the sound's device beside an app; over a port it does.

And the folder picker, the launcher started for it as launch.sh starts it
(--pick-folder, src/pickfolder.h): the list is the card's folders that may
be picked, by name, none of the system's own (ZyperOS and a staged one,
Roms, Emulators, Apps); A writes the folder under the cursor to the app's
folders file as its newest (status 0); B leaves the file as it was (1); a
card with no folder to pick shows the picker's own page, its heading with
one line that says so, which A does not close and B does, with B's status
(1), so the app is started again as after a B in the list.
"""
import hashlib
import importlib.machinery
import importlib.util
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

import scratch

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
SOON = 1.0
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def put(path, text, run=True):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if run:
        path.chmod(0o755)


# The app: runs until it is TERMed (or not at all: `mode`), says when, and
# writes a line of its own. `pick` asks for the folder picker at its first
# start, as the SDK's zy_pick_folder does (its request in its own folder,
# status 86), and ends by itself at its second; `pick2` asks at its first
# two starts and `pickall` at every one; `quitpick` runs until it is TERMed
# and answers that with a request and the picker's status; `fake86` ends
# with that status and no request; `request` leaves the request and ends
# with 0.
PROGRAM = '''#!/usr/bin/env python3
import os, signal, sys, time
calls, mode, running = sys.argv[1], sys.argv[2], sys.argv[3]
# On a computer with no /proc, this process's own line where launch.sh's
# copy reads it (port_ours): its parent, which is launch.sh's shell
# The name it gives itself, where the check has one for it: what the kernel
# then says between the brackets of its line in /proc (PR_SET_NAME, 15)
comm = os.environ.get('APP_CHECK_NAME', 'program')
if comm != 'program':
    try:
        import ctypes
        ctypes.CDLL(None).prctl(15, comm.encode(), 0, 0, 0)
    except (OSError, AttributeError):
        pass
proc = os.path.join(os.path.dirname(calls), 'proc')
if os.path.isdir(proc):
    os.makedirs(os.path.join(proc, str(os.getpid())), exist_ok=True)
    with open(os.path.join(proc, str(os.getpid()), 'stat'), 'w') as f:
        if comm == 'no line':
            f.write('nothing the kernel would write\\n')
        else:
            f.write('%d (%s) S %d %d 0\\n' % (os.getpid(), comm, os.getppid(), os.getpgrp()))
def say(what):
    with open(calls, 'a') as f:
        f.write('%s %.3f\\n' % (what, time.time()))
def term(*_):
    say('program TERM')
    if mode == 'quitpick':
        os.makedirs(data, exist_ok=True)
        open(os.path.join(data, '.zy-pick'), 'w').close()
        sys.exit(86)
    if mode != 'deaf':
        sys.exit(0)
data = os.path.join(os.path.dirname(calls), 'card', 'Apps', 'block-drop', 'data')
signal.signal(signal.SIGTERM, term)
if mode == 'refused':
    print('zyapp: block-drop needs API level 2, and this system gives 1', flush=True)
    sys.exit(125)
if mode == 'nobox':
    # zyrun on a kernel that holds no box: its own line for the step that
    # failed, its status, and nothing of the app run
    print('zyrun: the system call filter (seccomp): Invalid argument', file=sys.stderr, flush=True)
    sys.exit(125)
say('program leads' if os.getpgrp() == os.getpid() else 'program follows')
say('program env %s|%s|%s' % (os.environ.get('SDL_RENDER_DRIVER'), os.environ.get('ZYPEROS_DISPLAY'),
                               os.environ.get('SDL_KMSDRM_ROTATION')))
say('program alsa %s' % os.environ.get('ALSA_CONFIG_PATH', '-'))
# What alsa-lib writes each time it reads its settings (conf.c), for each file
# of them that is not in the box: the system's /usr is, and the hook that
# zyrun puts there (src/zyrun.h, ZYRUN_EQ_HOOK)
for f in os.environ.get('ALSA_CONFIG_PATH', '').split(':'):
    if f and f not in ('/usr/share/alsa/alsa.conf', os.path.join(os.path.dirname(calls), 'tmp/zyperos_port_eq.hook')):
        print('ALSA lib conf.c: Cannot access file ' + f, flush=True)
again = os.path.join(os.path.dirname(calls), 'again')
asks = {'pick': 1, 'pick2': 2, 'pickall': 99, 'request': 1, 'fake86': 1}.get(mode, 0)
if asks:
    starts = int(open(again).read()) if os.path.exists(again) else 0
    open(again, 'w').write(str(starts + 1))
    if starts < asks:
        # Once portkeys is beside it, as an app asks some time into its run
        t0 = time.time()
        while time.time() - t0 < 4 and sum(1 for l in open(calls) if l.startswith('portkeys ')) <= starts:
            time.sleep(0.02)
        os.makedirs(data, exist_ok=True)
        if mode != 'fake86':
            open(os.path.join(data, '.zy-pick'), 'w').close()
        say('program start')
        say('program asks')
        sys.exit(0 if mode == 'request' else 86)
    mode = 'ends'
print('block-drop says hello', flush=True)
say('program named %s' % (open(running).read().strip() if os.path.exists(running) else '-'))
say('program start')
t0 = time.time()
while time.time() - t0 < (0.4 if mode == 'ends' else 15):
    time.sleep(0.02)
'''


# The launcher's worker of the shared output. Its line in /proc is its own on
# Linux; where there is no /proc it writes one into the check's folder.
WORKER = r'''import os, shutil, sys, time
d, calls, how = sys.argv[1:4]
proc = f'{d}/proc/{os.getpid()}' if os.path.isdir(f'{d}/proc') else None
if proc:
    os.mkdir(proc)
    open(proc + '/cmdline', 'w').write('exe\0--audio-mix\0')
    open(proc + '/environ', 'w').write('A=1\0ZYPEROS_MIX_V1=' + os.environ['ZYPEROS_MIX_V1'] + '\0')
open(f'{d}/worker.up', 'w').close()
end = time.time() + 20
while time.time() < end and (how == 'stays' or os.path.exists(f'{d}/up.mp4d')):
    time.sleep(0.02)
time.sleep(0.4)
open(calls, 'a').write('worker gone\n')
if proc:
    shutil.rmtree(proc)
'''


def tools_for_apps():
    """The images that carry zyapp, by their own device.sh"""
    found = [p.parent.name for p in sorted((ROOT / 'sd').glob('*/device.sh'))
             if any(l.startswith('HAS_APPS=1') for l in p.read_text().split('\n'))]
    check(len(found) > 0, 'some handheld has the tools for apps')
    return found


IMAGE = 'version 9.9.9\nupdate 1\ndevice pixel2\ntable mbr\nhas usbdrive hostapd apps cardslot store\n'
# ...and what launch.sh gives the launcher in its place where its answer is
# no: without apps and store, and with the word that says so
CLOSED = IMAGE.replace(' apps', '').replace(' store', '').replace('has ', 'has apps-closed ')
# The running kernel's own line (launch.sh reads /proc/version), and the key
# launch.sh keeps the kernel's answer under: that line, the image's version
# line and the level asked of the kernel
NO_WORD = 'Linux version 6.1.99 (build@host) (gcc 13.2.0) #1 SMP PREEMPT Thu Dec 24 2026'
KERNEL = NO_WORD.replace('#1 ', '#1 zyapps=1 ')
# The packs of a handheld's first test, as launch.sh knows them: by their sums
LIMIT_PACK, BOOKS_PACK, FILES_PACK = 'the pack of Limit Test\n', 'the pack of Books\n', 'the pack of Files\n'
KEY = KERNEL + '|version 9.9.9|1|2'
# What zyrun's stand-in writes down for the question
ASKED = 'zyrun --probe --kernel 1 --box 2'
# And for the question after it, where the box is older: the kernel's alone
ALONE = 'zyrun --probe --kernel 1'
# zyrun's own answer about a level (tools/zyrun-level.c, src/zyrun.c)
LEVEL = ROOT / 'build-native/zyrun-level'
# The images that start any app of the store, in a release as in a release
# candidate (docs/apps.md, "Which handhelds start apps"). Written here by
# hand, so that a line of a device.sh that is lost or changed closes no
# handheld, and opens none, without a word: an image opens with its APPS_OPEN
# and with this list, together
OPEN = ('brick', 'g350', 'pixel2', 'r36s', 'rg35xxsp', 'smartpro', 'smartpros')
NO_FILTER = 'zyrun: no box on this system: its kernel takes no system call filter (seccomp, CONFIG_SECCOMP_FILTER): Invalid argument'


def sha(text):
    return hashlib.sha256(text.encode()).hexdigest()


def run(tmp, shell, signal_name, mode='runs', has_apps=True, zyapp=True, request='block-drop\taspect',
        on_card=True, store=None, said=None, eq=False, card2=False, picker='a', keys=True, probe=None,
        image=IMAGE, fb=False, pipe=True, comm=None, left=(), group=False, kernel=KERNEL, kept=None,
        device='pixel2', asks=1, opened='1', ca=False, first=None, sums=True, books=None, files=None, gap=False,
        worker=None, more_packs=None, ports=True, box=2, usb_bt=None):
    """launch.sh with one app request; portkeys's stand-in sends
    `signal_name` (None: nothing) once the app runs. `store` is zystore's
    stand-in in the system image: None for an image with none, else gate's
    status and what it prints. `said` is the file the launcher left of the
    player's settings (None: none). `eq`: the image has the equalizer's
    plugin and the launcher's bands are there. `card2`: cardslot's state
    file is there. `picker` is how the launcher's list ends: 'a' a folder
    chosen (0), 'b' none (1), 'fail' not shown (2), 'power' POWER in it (the
    power-off asked for, 3), 'quit' a Quit from outside while it is up
    (USR2 to launch.sh, then it waits to be ended). `keys`: the handheld
    has portkeys. `probe` is what zyrun --probe says of the kernel: None for
    a box held (status 0, no word), else its status and what it prints.
    Where it holds one, the level is zyrun's own to answer: `kernel` is read
    by its reader. `device` is whose device.sh this is, `asks` its
    APPS_KERNEL line (None: the line is not there) and `opened` its
    APPS_OPEN (None: what the file says itself). `image` is the image's own system file. `first`: what Limit
    Test is on the card: 'pack' as it should be, 'empty' its folder alone,
    'huge' its pack with 16 MiB after it, 'link' a link to its folder, 'packlink' a link to its pack, 'foreign'
    another app's pack in its folder (None: not there). `sums`: launch.sh
    names the packs of the test, as a release candidate's does; `books`: Books'
    folder is there with that pack, with the next build ('new'), or with
    'foreign'. The 'other' fixture puts the Files fixture in the Books
    folder. `more_packs` puts the next builds before or after the first.
    `box`: the version of the image's box, None for a zyrun that knows no
    --box and ends with its usage. `fb`: device.sh says APP_FB=1.
    `pipe`: the pipe for the app's output can be made (False: mkfifo fails
    for it, as on a /tmp that takes none). `comm`: the name the app gives
    its own process (None: its program's). `left`: programs of the
    launcher's that are still up when the app is asked for (pidof finds
    each until killall has named it). `group`: the kernel has the pids
    controller and a file to kill a group by, so zyapp's stand-in makes the
    app's group of processes as the real one does, with that file in it
    (a folder of the check's stands for /sys/fs/cgroup). `gap`: a file
    stands for the kernel's frame buffer, with the word HOME in it as the
    start left it, the launcher left its loading screen and its shelf
    (LOADING and SHELF), and splash's stand-in says what the frame buffer
    holds as it ends: what the panel shows until the next program draws.
    `worker`: the launcher's worker of the shared output is still up as it
    ends, held by MP4's connection ('ends': it goes 0.4 s after MP4 has;
    'stays': it does not). `ports`: what the RG35XX SP's device.sh is told of
    its ports' files, whole or not, where a real one reads its own.
    `usb_bt`: the image has a USB Bluetooth adapter's service, and this is
    in its file of the headset's sound (None: an image with none).
    The stand-ins' lines, the launcher's log, and the scratch folder"""
    # A handheld's image names it: one device.sh can be two handhelds'
    image = image.replace('device pixel2\n', f'device {device}\n')
    d = tmp / 'sh'
    card, bin_, lib = d / 'card', d / 'bin', d / 'syslib'
    calls = d / 'calls'
    zy = card / 'ZyperOS'

    def edit(src):
        text = src.read_text()
        for pat in ('/mnt/SDCARD', '/tmp/', 'APP_REQUEST=/tmp/zyperos_app', 'ZYAPP=/usr/lib/zyperos/zyapp',
                    'ZYRUN=/usr/lib/zyperos/zyrun', 'set -- start "$APPS_PATH" "$id" "$SDCARD" --kernel "$APPS_KERNEL" --picker',
                    'exec setsid "$ZYAPP" "$@"', 'APP_ENV=/tmp/zyperos_app_env', 'APP_PICK=86',
                    'APP_PICKS_MOST=4',
                    '[ -s /usr/lib/ladspa/zyperos_eq.so ]', 'APP_EQ_CONF=/run/zyperos/app_eq.conf',
                    'APP_EQ_HOOK=/run/zyperos/app_eq.hook', 'APP_CARD2=/run/cardslot/state',
                    'APP_RUMBLE=/run/zyperos/app_rumble',
                    'APP_LIGHTS=/run/zyperos/app_lights',
                    'ZYSTORE=/usr/lib/zyperos/zystore', 'APP_RUNNING=/tmp/zyperos_app_running',
                    'SYSTEM_FILE=/etc/zyperos/system', 'SYSTEM_NOW=/tmp/zyperos_system',
                    'said=$("$ZYRUN" --probe --kernel "$APPS_KERNEL" --box "$APPS_BOX" 2>&1)', 'APPS_KERNEL_LINE=/proc/version'):
            if src.name == 'launch.sh' and pat not in text:
                check(False, f'launch.sh has {pat!r}')
        # A computer with no /proc (a Mac): launch.sh asks /proc whether the
        # app is its own child still (port_ours), so its copy reads a folder
        # here, where the app's stand-in writes its own line
        # /tmp/ first: the scratch folder is itself under /tmp on Linux
        text = text.replace('/tmp/', f'{d}/tmp/')
        text = text.replace('=/dev/fb0', f'={d}/fb0')
        text = text.replace('APPS_KERNEL_LINE=/proc/version', f'APPS_KERNEL_LINE={d}/kernel-line')
        if not Path('/proc/self/stat').exists():
            text = text.replace('/proc/', f'{d}/proc/')
        return (text.replace('/mnt/SDCARD', str(card))
                .replace('/usr/share/zyperos/card', str(d / 'seed')).replace('/dev/kmsg', str(d / 'kmsg'))
                .replace('/usr/lib/zyperos/', f'{lib}/').replace('/usr/lib/ladspa/', f'{d}/ladspa/')
                .replace('/etc/zyperos/', f'{d}/etc/')
                .replace('/run/usb-bt', f'{d}/usb-bt')
                .replace('/run/zyperos/', f'{d}/run/').replace('/run/cardslot/', f'{d}/cardslot/')
                .replace('/sys/fs/cgroup/', f'{d}/cgroup/'))

    shutil.rmtree(d, ignore_errors=True)
    for p in (zy, bin_, lib, d / 'tmp', d / 'run', card / '.userdata' / device, card / 'Apps/block-drop'):
        p.mkdir(parents=True, exist_ok=True)
    if not Path('/proc/self/stat').exists():
        (d / 'proc').mkdir()
    launch = edit(ROOT / 'sd/zyperos/launch.sh')
    named = [l for l in launch.split('\n') if l.startswith('APPS_FIRST_PACKS=')]
    pins = re.fullmatch(r'APPS_FIRST_PACKS="([^"]+)"', named[0]) if len(named) == 1 else None
    pairs = pins.group(1).split(' ') if pins else []
    ids = [pair.partition('=')[0] for pair in pairs]
    check(set(ids) == {'limit-test', 'books', 'files'} and ids.count('limit-test') == 1 and
          all(re.fullmatch(r'(?:books|files|limit-test)=[0-9a-f]{64}', pair) for pair in pairs),
          'one whole hash per entry, including each supported build of Books and Files')
    current = [('limit-test', LIMIT_PACK), ('books', BOOKS_PACK), ('files', FILES_PACK)]
    if books in ('limit', 'over'):
        boundary = 'x' * 16777216
        current[1] = ('books', boundary)
    if more_packs:
        more = [('books', BOOKS_PACK + 'new\n'), ('files', FILES_PACK + 'new\n')]
        current = more + current if more_packs == 'before' else current + more
    values = ' '.join(key + '=' + (sha(data) if sums else '') for key, data in current)
    put(zy / 'launch.sh', launch.replace(named[0], f'APPS_FIRST_PACKS="{values}"') if named else launch, False)
    put(zy / 'eq-port.sh', (ROOT / 'sd/zyperos/eq-port.sh').read_text(), False)
    if eq:
        # The plugin in the image and the launcher's bands (src/eqdsp.h's
        # eq_share: "ZEQ1" and what follows)
        put(d / 'ladspa/zyperos_eq.so', 'the plugin\n', False)
        (d / 'run/eq').write_bytes(b'ZEQ1' + bytes(12))
    if usb_bt is not None:
        put(lib / 'usb-bt', '#!/bin/sh\nexit 0\n')
        put(d / 'usb-bt/alsa.conf', usb_bt, False)
    put(zy / 'bt-alsa.sh', edit(ROOT / 'sd/zyperos/bt-alsa.sh'), False)
    if card2:
        put(d / 'cardslot/state', 'seq 1\nstate absent\n', False)
    if ca:
        # The certificates the system trusts, as the card has them
        put(zy / 'cacert.pem', '-----BEGIN CERTIFICATE-----\n', False)
    # Its own two lines for apps go, and the check's come in their place
    script = '\n'.join(l for l in edit(ROOT / 'sd' / device / 'device.sh').split('\n')
                       if not l.startswith(('APPS_KERNEL=',) + (() if opened is None else ('APPS_OPEN=',))))
    if device == 'rg35xxsp':
        script, asked = re.subn(r'(?m)^if ! rg35xxsp_ports_ready .*; then$', f'if ! {"true" if ports else "false"}; then', script)
        check(asked == 1, 'the RG35XX SP asks once whether its ports\' files are whole')
    put(zy / 'device.sh', script + '\ndevice_radios() { :; }\n' +
        ('' if asks is None else f'APPS_KERNEL={asks}\n') + ('' if opened is None else f'APPS_OPEN={opened}\n') +
        ('' if has_apps else 'HAS_APPS=0\n') + ('' if keys else 'HAS_PORTKEYS=0\n') +
        ('APP_FB=1\n' if fb else '') + ('HAS_PORT_TURN=0\n' if gap else ''), False)
    put(d / 'etc/system', image, False)
    put(d / 'kernel-line', kernel + '\n', False)
    if kept is not None:
        put(card / '.userdata' / device / 'apps-box', kept, False)
    if on_card:
        put(card / 'Apps/block-drop/app.zyper', 'a pack\n', False)
    if first:
        there = d / 'elsewhere' if first == 'link' else card / 'Apps/limit-test'
        there.mkdir(parents=True)
        if first == 'packlink':
            put(d / 'elsewhere/app.zyper', LIMIT_PACK, False)
            (there / 'app.zyper').symlink_to(d / 'elsewhere/app.zyper')
        elif first != 'empty':
            put(there / 'app.zyper', 'a pack\n' if first == 'foreign' else LIMIT_PACK, False)
            if first == 'huge':
                with open(there / 'app.zyper', 'ab') as f:
                    f.truncate(len(LIMIT_PACK) + (16 << 20))
        if first == 'link':
            (card / 'Apps/limit-test').symlink_to(there)
    for name, its, pack in (('books', books, BOOKS_PACK), ('files', files, FILES_PACK)):
        if its:
            (card / 'Apps' / name).mkdir()
            data = {'foreign': 'a pack\n', 'new': pack + 'new\n', 'other': FILES_PACK}.get(its, pack)
            if name == 'books' and its in ('limit', 'over'):
                data = boundary + ('!' if its == 'over' else '')
            put(card / 'Apps' / name / 'app.zyper', data, False)
    if not shutil.which('sha256sum'):
        # A Mac before macOS 15 has the same program under another name
        put(bin_ / 'sha256sum', '#!/bin/sh\nexec shasum -a 256 "$@"\n')
    for c in ('poweroff', 'reboot', 'sync'):
        put(bin_ / c, f'#!/bin/sh\necho {c} >> "{calls}"\n')
    put(bin_ / 'pidof', f'#!/bin/sh\n[ -e "{d}/up.$1" ]\n')
    for n in left:
        (d / f'up.{n}').write_text('up\n')
    if worker:
        put(zy / 'mix-v1', '', False)
        put(d / 'worker', WORKER, False)
    if not pipe:
        real = shutil.which('mkfifo')
        put(bin_ / 'mkfifo', f'#!/bin/sh\ncase $1 in */zyperos_app_out) echo "mkfifo: no pipes here" >&2; exit 1 ;; esac\n'
                             f'exec {real} "$@"\n')
    put(bin_ / 'dmesg', '#!/bin/sh\n:\n')
    put(bin_ / 'killall', f'#!/bin/sh\necho "killall $*" >> "{calls}"\nfor n; do rm -f "{d}/up.$n"; done\n')
    # An image with no bash: one that is asked for all the same is said
    put(bin_ / 'bash', f'#!/bin/sh\necho "bash $*" >> "{calls}"\nexit 127\n')
    put(bin_ / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\n'
                         'os.execvp(sys.argv[1], sys.argv[1:])\n')
    put(zy / 'diatom', '#!/bin/sh\nexit 0\n')
    put(d / 'program', PROGRAM)
    # zyrun: the question alone, answered as `probe` says
    answer = f'exec "{LEVEL}" "$(cat "{d}/kernel-line")" "$3" > /dev/null' if probe is None else "cat >&2 << 'SAID'\n%s\nSAID\nexit %d" % (probe[1], probe[0])
    says = ('[ $# -lt 4 ] || { echo "zyrun: an option it does not know: --probe" >&2; echo "usage: zyrun [--net]" >&2; exit 125; }'
            if box is None else
            f'[ "$4" != --box ] || [ "$5" -le {box} ] || {{ echo "zyrun: no box on this system: its box is older" >&2; exit 21; }}')
    put(lib / 'zyrun', f'#!/bin/sh\n[ "$1" = --probe ] || exit 0\necho "zyrun $*" >> "{calls}"\n{says}\n{answer}\n')
    # zyapp: start becomes the app, as the real one becomes zyrun and then
    # the app; extract leaves a manifest; log is tee
    if zyapp:
        put(lib / 'zyapp', f'''#!/bin/sh
case $1 in
start) echo "zyapp $*" >> "{calls}"
	{'mkdir -p "%s/cgroup/zyperos-apps/app.$$" && : > "%s/cgroup/zyperos-apps/app.$$/cgroup.kill"' % (d, d) if group else ':'}
	[ -p "{d}/run/app_rumble/ask" ] && echo "pipe there for zyapp" >> "{calls}"
	exec "{d}/program" "{calls}" {mode} "{d}/tmp/zyperos_app_running" ;;
extract) echo "zyapp $*" >> "{calls}"; echo "zyper-pack 1" > "$3/zyper.manifest" ;;
log) echo "zyapp $*" >> "{calls}"; exec tee -a "$2" ;;
sweep) echo "zyapp $*" >> "{calls}"; echo "zyapp: sweep $2: nothing there" >&2 ;;
esac
''')
    # zystore: gate alone, which says what it was asked, whether the app was
    # named as running by then, and its reason
    if store is not None:
        put(lib / 'zystore', f'''#!/bin/sh
echo "zystore $*" >> "{calls}"
echo "gate named $(cat "{d}/tmp/zyperos_app_running" 2> /dev/null)" >> "{calls}"
echo "zystore: a line of its own" >&2
[ -z "{store[1]}" ] || echo "{store[1]}"
exit {store[0]}
''')
    if gap:
        put(d / 'fb0', 'HOME', False)
        put(d / 'tmp/zyperos_loading.raw', 'LOADING', False)
        put(d / 'tmp/zyperos_back.raw', 'SHELF', False)
        # A handheld's launcher tells every process of this name about its
        # first frame (SIGUSR1), and that ends neither splash --still nor this
        put(lib / 'splash', f'''#!/bin/sh
trap '' USR1
trap 'echo "gap $(tr "\\0" 0 < "{d}/fb0")" >> "{calls}"; exit 0' TERM
echo "splash $2" >> "{calls}"
while :; do sleep 0.02; done
''')
    said_line = f'printf \'%s\\n\' \'{said}\' > "{d}/tmp/zyperos_app_env"' if said else ':'
    put(zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in
--kernel-follow) exit 0 ;;
--port-menu) exit 10 ;;
--port-played) echo "played" >> "{calls}"; exit 0 ;;
esac
if [ "$1" = --pick-folder ]; then
	echo "picker $2 $3" >> "{calls}"
	[ ! -f "{d}/fb0" ] || {{ echo "picker over $(cat "{d}/fb0")" >> "{calls}"; printf PICKER > "{d}/fb0"; }}
	echo "picker keys $(grep -c '^portkeys ' "{calls}") $(pgrep -f "{zy}/portkeys" > /dev/null && echo up || echo gone)" >> "{calls}"
	case {picker} in
	a) exit 0 ;;
	b) exit 1 ;;
	fail) exit 2 ;;
	power) : > "{d}/tmp/zyperos_poweroff"; exit 3 ;;
	quit)
		trap 'echo "picker TERM" >> "{calls}"; exit 2' TERM
		kill -USR2 $PPID
		i=0
		while [ $i -lt 100 ]; do sleep 0.05; i=$((i + 1)); done
		echo "picker left up" >> "{calls}"
		exit 0 ;;
	esac
fi
n=$(cat "{d}/runs" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/runs"
echo "launcher $n" >> "{calls}"
[ ! -f "{d}/fb0" ] || echo "over $(tr '\\0' 0 < "{d}/fb0")" >> "{calls}"
echo "system file ${{ZYPEROS_SYSTEM_FILE:-image}}" >> "{calls}"
echo "launcher alsa ${{ALSA_CONFIG_PATH:--}}" >> "{calls}"
[ -z "$ZYPEROS_APPS_FIRST" ] || echo "first packs $ZYPEROS_APPS_FIRST" >> "{calls}"
if [ $n = 1 ]; then
	{said_line}
	printf '%s\\n' '{request}' > "{d}/tmp/zyperos_app"
	{f'python3 "{d}/worker" "{d}" "{calls}" {worker} --audio-mix & while [ ! -e "{d}/worker.up" ]; do sleep 0.02; done' if worker else ':'}
else
	: > "{d}/tmp/zyperos_poweroff"
fi
exit 0
''')
    press = f'kill -{signal_name} $PPID' if signal_name else ':'
    put(zy / 'portkeys', f'''#!/bin/sh
echo "portkeys $*" >> "{calls}"
[ "$2" = --rumble ] && [ -p "$3" ] && echo "pipe there for portkeys" >> "{calls}"
[ -f "{d}/tmp/zyperos_app.d/zyper.manifest" ] && echo "menu manifest there" >> "{calls}"
trap 'exit 0' TERM
i=0
while [ $i -lt 200 ] && ! grep -q '^program start ' "{calls}" 2> /dev/null; do sleep 0.02; i=$((i + 1)); done
sleep 0.3
echo "sent $(python3 -c 'import time; print("%.3f" % time.time())')" >> "{calls}"
{press}
while :; do sleep 0.05; done
''')
    env = dict(os.environ, PATH=f'{bin_}:{os.environ["PATH"]}', ZYPEROS_EQ_FILE=str(d / 'run/eq'))
    env.pop('ALSA_CONFIG_PATH', None)
    env.pop('APP_CHECK_NAME', None)
    if comm:
        env['APP_CHECK_NAME'] = comm
    try:
        subprocess.run(shell + [str(zy / 'launch.sh')], env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=40)
    except subprocess.TimeoutExpired:
        check(False, 'launch.sh ended (it ran 40 s)')
    lines = calls.read_text().splitlines() if calls.exists() else []
    log = ''
    for f in (card / '.userdata' / device).rglob('*.log*'):
        log += f.read_text(errors='replace')
    return lines, log, d


def when(lines, word):
    for l in lines:
        if l.startswith(word + ' '):
            return float(l.split()[-1])
    return None


def ran(lines):
    return any(l.startswith('program start ') for l in lines)


def back(lines):
    return 'launcher 2' in lines and 'poweroff' in lines[lines.index('launcher 2'):]


def said_no(d):
    """What the launcher that comes back is given to say of an app that did not start"""
    f = d / 'tmp/zyperos_app_no'
    return f.read_text().rstrip('\n') if f.exists() else ''


def closed(lines, d):
    """Nothing of the app ran, and the last launcher was given the system file with no Apps"""
    return (not any(l.startswith(('zyapp', 'portkeys', 'program', 'played')) for l in lines) and
            [l for l in lines if l.startswith('system file ')][-1:] == [f'system file {d}/tmp/zyperos_system'])


def gates(tmp, shell, name):
    # A failed first start on the Brick image (also the Brick Pro). The
    # result belongs to that image, even when the next one uses the same
    # kernel. Never discard a refusal on the image that recorded it.
    why = 'this system holds no box (zyrun --probe: 17): zyrun: /proc was not mounted'
    old = IMAGE.replace('9.9.9', '9.9.9-rc.1')
    new = IMAGE.replace('9.9.9', '9.9.9-rc.2')
    opts = dict(device='brick', opened='', files='pack', request='files\taspect', mode='ends')
    lines, log, d = run(tmp, shell, None, image=old, probe=(17, 'zyrun: /proc was not mounted'), **opts)
    kept = d / 'card/.userdata/brick/apps-box'
    refusal = f'{KERNEL}|version 9.9.9-rc.1|1|2\nno {why}\n'
    check(closed(lines, d) and kept.read_text() == refusal, 'the failed procfs probe closes Apps for this image')
    lines, log, d = run(tmp, shell, None, image=old, kept=refusal, **opts)
    check(ASKED not in lines and closed(lines, d), 'the same image still honors the refusal')
    lines, log, d = run(tmp, shell, None, image=new, kept=refusal, **opts)
    check(lines.count(ASKED) == 1 and ran(lines) and back(lines) and
          kept.read_text() == f'{KERNEL}|version 9.9.9-rc.2|1|2\nyes\n',
          'the next image asks once and starts Files only after the new probe succeeds')
    print(f'launch.sh run by {name}, the kernel\'s level and the open line, on each handheld with the tools:')
    for dev in tools_for_apps():
        lines, log, d = run(tmp, shell, None, mode='ends', device=dev)
        check(ASKED in lines and ran(lines) and 'app: ended, 0' in log,
              f'{dev}, a kernel that states the level its line asks: the app starts')
        lines, log, d = run(tmp, shell, None, device=dev, kernel=NO_WORD)
        check(ASKED in lines and 'its kernel states no level for apps' in log and closed(lines, d) and back(lines),
              f'{dev}, a kernel with no word: zyrun refuses, nothing starts, and there are no Apps')
        lines, log, d = run(tmp, shell, None, device=dev, asks=2)
        check('zyrun --probe --kernel 2 --box 2' in lines and 'states level 1 for apps, and apps on this handheld need level 2' in log
              and closed(lines, d) and back(lines),
              f'{dev}, a kernel that states less than its line asks: refused, nothing starts, no Apps')
        lines, log, d = run(tmp, shell, None, device=dev, asks=None, kept=None)
        check(not any(l.startswith('zyrun ') for l in lines) and 'names no level its apps need of a kernel' in log and
              closed(lines, d) and 'system file image' not in lines and back(lines),
              f'{dev}, a device.sh with no line: nobody is asked, and no Apps from the first frame')
        lines, log, d = run(tmp, shell, None, device=dev, opened='')
        check('apps are not open on this handheld yet' in log and closed(lines, d) and
              'system file image' not in lines and not any(l.startswith('zyrun ') for l in lines) and back(lines),
              f'{dev}, not open yet, in a release: no Apps from the first frame')
        card_build, rc = IMAGE.replace('9.9.9', '9.9.9-test.2'), IMAGE.replace('9.9.9', '9.9.9-rc.2')
        lines, log, d = run(tmp, shell, None, mode='ends', device=dev, opened='', image=card_build)
        check('apps: open here because this is a test build' in log and ran(lines) and 'app: ended, 0' in log and
              not any(l.startswith('first packs ') for l in lines) and
              'system file image' in lines,
              f'{dev}, the same in a test card\'s build: the app starts, the store is there, and the log says why')
        lines, log, d = run(tmp, shell, None, device=dev, opened='', kernel=NO_WORD, image=card_build)
        check('its kernel states no level for apps' in log and closed(lines, d) and back(lines) and
              said_no(d).startswith('closed	'),
              f'{dev}, a test card\'s build on a kernel with no word: no Apps there either')
        lines, log, d = run(tmp, shell, None, device=dev, opened='', image=rc)
        check('apps: open here for the first packs alone' in log and not ran(lines) and back(lines) and
              'starts only the first packs' in log,
              f'{dev}, a release candidate: Apps is open, and an app that is none of the first packs does not start')
        lines, log, d = run(tmp, shell, None, mode='ends', device=dev, opened='', image=rc, files='pack',
                              request='files	aspect')
        now = d / 'tmp/zyperos_system'
        wrote = now.read_text() if now.exists() else ''
        check('apps: open here for the first packs alone' in log and ran(lines) and 'app: ended, 0' in log and
              lines.count(f'system file {now}') == 2 and 'system file image' not in lines and
              any(l.startswith('first packs ') and sha(FILES_PACK) in l for l in lines) and
              wrote == rc.replace('device pixel2\n', f'device {dev}\n').replace('has ', 'has apps-first ') and ' store' in wrote,
              f'{dev}, a release candidate with Files on the card: it starts, and the launcher is given the '
              f'system file with the store, with apps-first and with nothing else changed ({wrote!r})')
        lines, log, d = run(tmp, shell, None, device=dev, opened='', kernel=NO_WORD, image=rc, files='pack', request='files	aspect')
        check('its kernel states no level for apps' in log and closed(lines, d) and back(lines) and
              said_no(d).startswith('closed	'),
              f'{dev}, the same on a kernel with no word: no Apps there either')
        lines, log, d = run(tmp, shell, None, mode='ends', device=dev, image=rc)
        check(ran(lines) and 'apps: open here' not in log and 'system file image' in lines,
              f'{dev}, a release candidate where it is open: Apps and the store, as in the release after it')
    print(f'launch.sh run by {name}, each handheld\'s own APPS_OPEN, as its card has the line:')
    images = tools_for_apps()
    check(set(OPEN) <= set(images), 'each image of the list here (OPEN) has the tools for apps')
    for dev in images:
        for what, version in (('a release', '9.9.9'), ('a release candidate', '9.9.9-rc.3'), ('a test card\'s build', '9.9.9-test.1')):
            image = IMAGE.replace('9.9.9', version)
            lines, log, d = run(tmp, shell, None, mode='ends', device=dev, opened=None, image=image)
            any_app = (ASKED in lines and ran(lines) and 'app: ended, 0' in log and 'system file image' in lines and
                       'apps: open here' not in log and not any(l.startswith('first packs ') for l in lines))
            if dev in OPEN:
                check(any_app, f'{dev}, {what}: the kernel is asked, and any app of the store starts')
                lines, log, d = run(tmp, shell, None, device=dev, opened=None, image=image, kernel=NO_WORD)
                check('its kernel states no level for apps' in log and closed(lines, d) and back(lines),
                      f'{dev}, {what} on a kernel with no word: open or not, nothing starts, and there are no Apps')
            else:
                check(not any_app, f'{dev}, not in the list here, {what}: not open')
    # Its portkeys go with its ports' files (sd/rg35xxsp/device.sh), and an app has no MENU and no POWER without them
    lines, log, d = run(tmp, shell, None, device='rg35xxsp', opened=None, ports=False)
    check(closed(lines, d) and not any(l.startswith('zyrun ') for l in lines),
          'rg35xxsp whose ports\' files are not whole: no portkeys, so nobody is asked, and there are no Apps')
    print(f'launch.sh run by {name}, on a system whose box is older than the card\'s ZyperOS folder:')
    said = re.findall(r'^#define ZYRUN_BOX (\d+)$', (ROOT / 'src/zyrun.h').read_text(), re.M)
    check(said == re.findall(r'^APPS_BOX=(\d+)$', (ROOT / 'sd/zyperos/launch.sh').read_text(), re.M) == ['2'],
          'launch.sh asks for the version that zyrun of this tree is (APPS_BOX, ZYRUN_BOX)')
    old = IMAGE.replace('9.9.9', '9.9.9-rc.2')
    for dev in OPEN:
        mine = old.replace('device pixel2\n', f'device {dev}\n')
        key = f'{KERNEL}|version 9.9.9-rc.2|1|2\n'
        # A yes that the folder before this one kept is no answer to this question
        for box, kept in ((None, None), (None, f'{KERNEL}|version 9.9.9-rc.2|1\nyes\n'), (1, None)):
            lines, log, d = run(tmp, shell, None, device=dev, opened=None, image=old, box=box, kept=kept)
            now, at = d / 'tmp/zyperos_system', d / f'card/.userdata/{dev}/apps-box'
            check(lines.count(ASKED) == 1 and lines.count(ALONE) == 1 and not ran(lines) and back(lines) and
                  not any(l.startswith(('zyapp', 'zystore', 'portkeys')) for l in lines) and
                  said_no(d) == 'newer\tblock-drop' and 'box is older than this ZyperOS folder asks for' in log and
                  at.read_text() == key + 'first\n' and now.exists() and
                  now.read_text() == mine.replace('has ', 'has apps-first ') and
                  [l for l in lines if l.startswith('system file ')] == ['system file image', f'system file {now}'],
                  f'{dev}, a box {"with no version" if box is None else "of version 1"}, {"a yes kept by an older folder" if kept else "nothing kept"}: '
                  'an app of another maker does not start, and the launcher is told that it needs a newer ZyperOS')
        lines, log, d = run(tmp, shell, None, device=dev, opened=None, image=old, box=None, kept=key + 'first\n')
        check(not any(l.startswith('zyrun ') for l in lines) and not ran(lines) and back(lines) and
              said_no(d) == 'newer\tblock-drop' and lines.count(f'system file {now}') == 2 and 'system file image' not in lines,
              f'{dev}, the next start: nobody is asked, and the first packs alone are open from the first frame')
        for app_id, more in (('files', dict(files='pack')), ('books', dict(books='pack')), ('limit-test', dict(first='pack'))):
            lines, log, d = run(tmp, shell, None, mode='ends', device=dev, opened=None, image=old, box=None,
                                request=app_id + '\taspect', **more)
            check(ran(lines) and 'app: ended, 0' in log, f'{dev}, a box with no version: {app_id} starts')
        lines, log, d = run(tmp, shell, None, device=dev, opened=None, image=old, box=None, kernel=NO_WORD, files='pack',
                            request='files\taspect')
        check('its kernel states no level for apps' in log and closed(lines, d) and back(lines),
              f'{dev}, the same on a kernel with no word: no Apps')
        lines, log, d = run(tmp, shell, None, mode='ends', device=dev, opened=None, image=old.replace('rc.2', 'rc.3'),
                            kept=key + 'first\n')
        check(lines.count(ASKED) == 1 and ALONE not in lines and ran(lines) and 'app: ended, 0' in log and
              at.read_text() == key.replace('rc.2', 'rc.3') + 'yes\n',
              f'{dev}, after System Update: asked again, and any app of the store starts')
    print(f'launch.sh run by {name}, the two lines\' other forms:')
    for asks in ('', '0', '01', '1x', '-1', '10000', '"1 2"'):
        lines, log, d = run(tmp, shell, None, asks=asks, kept=f'{KERNEL}|version 9.9.9|{asks.strip(chr(34))}|2\nyes\n')
        check(closed(lines, d) and not any(l.startswith('zyrun ') for l in lines),
              f'APPS_KERNEL={asks}: no level, so no Apps, over a kept yes too')
    for opened in ('0', '01', '11', '124', 'no', 'yes', '-1', '"1 2"'):
        lines, log, d = run(tmp, shell, None, opened=opened)
        check(closed(lines, d) and 'apps are not open on this handheld yet' in log and
              not any(l.startswith('zyrun ') for l in lines),
              f'APPS_OPEN={opened}: not 1, so a release has no Apps')
    # In a release candidate (each of these was refused before it opened Apps, and is refused at its start now)
    for first, what in (('empty', 'its folder with no pack'), ('link', 'a link to its folder'), ('packlink', 'a link to its pack'),
                        ('foreign', 'another app\'s pack'), ('huge', 'its pack with 16 MiB after it')):
        lines, log, d = run(tmp, shell, None, opened='', image=IMAGE.replace('9.9.9', '9.9.9-rc.2'), first=first,
                              request='limit-test	aspect')
        check(not ran(lines) and 'app: limit-test not started' in log and back(lines) and
              not any(l.startswith(('zyapp', 'zystore', 'portkeys')) for l in lines),
              f'a release candidate with {what} in Limit Test\'s place: nothing of it is opened or started')
    rc = IMAGE.replace('9.9.9', '9.9.9-rc.2')
    lines, log, d = run(tmp, shell, None, opened='', image=rc, first='pack', sums=False)
    check(closed(lines, d) and not any(l.startswith('zyrun ') for l in lines),
          'a release candidate that names no pack of the test: no Apps, with Limit Test on the card too')
    lines, log, d = run(tmp, shell, None, mode='ends', opened='', image=rc, first='pack', books='pack', request='books	aspect')
    check(ran(lines) and 'app: ended, 0' in log, 'a release candidate with Limit Test and Books: Books starts')
    lines, log, d = run(tmp, shell, None, mode='ends', opened='', image=rc, first='pack', files='pack', request='files	aspect')
    check(ran(lines) and 'app: ended, 0' in log, 'a release candidate with Limit Test and Files: Files starts')
    lines, log, d = run(tmp, shell, None, mode='ends', opened='', image=rc, books='pack', request='books	aspect')
    check(ran(lines) and 'app: ended, 0' in log, 'a release candidate with Books and no Limit Test: Books starts')
    # A valid pack must reach gate and start regardless of the order
    # in which the system lists the builds. Keep the kernel probe as well.
    for size_case in ('limit', 'over'):
        lines, log, d = run(tmp, shell, None, mode='ends', image=rc, opened='', books=size_case,
                            store=(0, ''), request='books\taspect')
        check(bool(ran(lines)) == (size_case == 'limit') and
              ('gate named books' in lines) == (size_case == 'limit'),
              'the whole pack must match, including the byte after 16 MiB: ' + size_case)
    for order in ('before', 'after'):
        for app_id in ('books', 'files'):
            for build in ('pack', 'new'):
                lines, log, d = run(tmp, shell, None, mode='ends', image=rc, opened='', more_packs=order,
                                    store=(0, ''), request=app_id + '\taspect', **{app_id: build})
                check(ASKED in lines and f'gate named {app_id}' in lines and ran(lines) and 'app: ended, 0' in log,
                      f'{app_id}, {build} pack with new records {order} the old ones reaches gate and starts')
    lines, log, d = run(tmp, shell, None, mode='ends', image=rc, opened='', books='other', more_packs='after',
                        store=(0, ''), request='books\taspect')
    check(not ran(lines) and back(lines) and said_no(d) == 'newer\tbooks' and
          not any(l.startswith(('zyapp', 'zystore', 'portkeys')) for l in lines),
          'a valid Files pack in Books does not pass the Books check')
    lines, log, d = run(tmp, shell, None, mode='ends', image=rc, opened='', books='new', more_packs='before',
                        store=(5, 'Stopped for this test'), request='books\taspect')
    check(not ran(lines) and 'gate named books' in lines and back(lines),
          'a store stop still blocks a matching build')
    for req, more, what in (('block-drop	aspect', {}, 'another app'), ('books	aspect', {'books': 'foreign'}, 'another pack in Books\' folder'),
                            ('files	aspect', {'files': 'foreign'}, 'another pack in Files\' folder')):
        lines, log, d = run(tmp, shell, None, opened='', image=rc, first='pack', request=req, **more)
        check(not ran(lines) and 'starts only the first packs' in log and back(lines) and
              said_no(d) == 'newer	' + req.split('	')[0] and
              not any(l.startswith(('zyapp', 'zystore', 'portkeys')) for l in lines),
              f'a release candidate with Limit Test on the card and {what} asked for: nothing of it is opened or started')
    lines, log, d = run(tmp, shell, None, opened='', first='pack')
    check(closed(lines, d) and 'apps are not open on this handheld yet' in log and
          not any(l.startswith('zyrun ') for l in lines), 'a release with Limit Test on the card: no Apps')
    # The launcher's own word for a test build (tools/reportlink-check.c)
    for version, opens in (('1.1.3-rc.12', True), ('1.1.1-r36s-test.7', True), ('1.1.2-test.1', True), ('1.1.2', False),
                           ('1.1.2-int.2', False), ('1.1.2-kit.1', False), ('1.1.1-memtest.2', False),
                           ('1.1.1-smartpro.features.1', False), ('1.1.2-rc', False), ('1.1.2-rc.3-fix', False),
                           ('1.1.2-', False), ('dev', False)):
        lines, log, d = run(tmp, shell, None, mode='ends', opened='', image=IMAGE.replace('9.9.9', version), first='pack',
                              request='limit-test	aspect')
        check(ran(lines) == opens and ('apps: open here' in log) == opens,
              f'{version}, not open yet: ' + ('a test build, open' if opens else 'closed'))


def one_shell(tmp, shell, name):
    card = tmp / 'sh/card'
    print(f'launch.sh run by {name}, Quit in the in-game menu over an app:')
    lines, log, d = run(tmp, shell, 'USR2')
    sent, term = when(lines, 'sent'), when(lines, 'program TERM')
    rum = f'{tmp}/sh/run/app_rumble'
    lit = f'{tmp}/sh/run/app_lights'
    check(f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit}' in lines,
          'the request starts zyapp start with the Apps folder, the id and the card')
    ex = f'zyapp extract {card}/Apps/block-drop/app.zyper {d}/tmp/zyperos_app.d'
    check(ex in lines and 'menu manifest there' in lines and
          lines.index(ex) < lines.index(f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit}'),
          'its manifest is out of the pack for the in-game menu before it starts')
    check(any(l.startswith(f'portkeys --app --rumble {rum}/ask --lights {lit}/ask --menu {card}/ZyperOS/zyperos.elf APPS '
                           f'{card}/Apps/block-drop ') for l in lines),
          'portkeys beside it with --app, the motor\'s pipe, the menu, the Apps tag and the app\'s folder')
    check('pipe there for portkeys' in lines and 'pipe there for zyapp' in lines and not Path(rum).exists(),
          'the motor\'s pipe is there as each of them starts, a pipe in a folder of this run, and gone after the app')
    check(any(l.startswith('program leads') for l in lines), 'the app leads a session of its own (setsid)')
    check(any(l.startswith('program env opengles2|aspect|') for l in lines),
          'SDL\'s renderer and the Display word as a port has them')
    check(sent is not None and term is not None and term - sent < SOON,
          f'Quit: its TERM within {SOON:.0f} s '
          f'({"none" if term is None or sent is None else "%.2f s" % (term - sent)})')
    ended = 'app: ended, 0' in log and 'killing it' not in log
    check(ended, 'it ends by its own TERM (status 0), never killed')
    if not ended:
        print(f'    {name}:', [line for line in log.splitlines() if 'app:' in line or 'killing it' in line])
    own = card / 'Apps/block-drop/log.txt'
    check(own.exists() and 'block-drop says hello' in own.read_text() and 'app: block-drop, ' in own.read_text(),
          'its output is in Apps/<id>/log.txt, under the start\'s own line')
    check('block-drop says hello' in log, 'and in the launcher\'s log')
    check(back(lines), 'the shelf comes back after it')
    check(not (d / 'tmp/zyperos_app').exists() and not (d / 'tmp/zyperos_app.d').exists() and
          not (d / 'tmp/zyperos_app_out').exists(),
          'the request, the menu\'s folder and the log\'s pipe are gone')
    # Its play time, handed over by the launcher with the app (src/stats.h,
    # "a program of its own"), is closed once, after the app and before the
    # launcher is back, as a port's is
    check(lines.count('played') == 1 and
          lines.index('played') > max(i for i, l in enumerate(lines) if l.startswith('program')),
          'its play time is closed once, after it has ended (--port-played), as a port\'s is')
    check(not any(l.startswith('bash') for l in lines), 'no bash was run')
    check(any(l.startswith('program named block-drop ') for l in lines) and
          not (d / 'tmp/zyperos_app_running').exists(),
          'the running app is named in /tmp/zyperos_app_running while it runs, and not after')
    check(not any(l.startswith('zystore') for l in lines) and 'zystore' not in log,
          'a system image with no zystore: nothing asked, the app started as before')
    check(any(l.startswith('program alsa - ') for l in lines) and not any('--eq' in l or '--env' in l or '--card2' in l for l in lines),
          'no settings file, no equalizer plugin and no second slot: zyapp is given none of them, '
          'and the app no ALSA_CONFIG_PATH')

    print(f'launch.sh run by {name}, what the launcher left for an app, the equalizer and the second slot:')
    lines, log, d = run(tmp, shell, None, mode='ends', said='ZY_THEME dark', eq=True, card2=True)
    want = (f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit} --env {d}/tmp/zyperos_app_env '
            f'--eq {d}/run/eq {d}/run/app_eq.conf {d}/run/app_eq.hook --card2 {d}/cardslot/state')
    check(want in lines, 'zyapp is given the settings file (--env), the equalizer\'s three files (--eq) and '
                         'cardslot\'s state file (--card2)')
    check(any(l.startswith(f'program alsa /usr/share/alsa/alsa.conf:{d}/tmp/zyperos_port_eq.hook ') for l in lines) and
          'app: the equalizer over its sound (into mixed)' in log,
          'the app\'s ALSA_CONFIG_PATH has the hook after alsa.conf, where the box has it, and the log says so')
    check(not (d / 'tmp/zyperos_app_env').exists() and not (d / 'run/app_eq.conf').exists() and
          not (d / 'run/app_eq.hook').exists() and (d / 'run/eq').exists() and back(lines),
          'after it the settings file and the app\'s two ALSA files are gone, the launcher\'s bands stay')
    check(not any(' --ca ' in l for l in lines), 'a card with no certificates file: zyapp is given none (no --ca)')
    lines, log, d = run(tmp, shell, None, mode='ends', ca=True)
    check(f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit} --ca {card}/ZyperOS/cacert.pem' in lines,
          'the card\'s certificates file is named to zyapp (--ca), which hands it on only for an app with the internet')
    conf = tmp / 'eq-conf'
    hook = tmp / 'eq-hook'
    subprocess.run(['sh', str(ROOT / 'sd/zyperos/eq-port.sh'), 'mixed'], stdout=open(conf, 'w'), check=True)
    subprocess.run(['sh', str(ROOT / 'sd/zyperos/eq-port.sh'), '--after', '/tmp/zyperos_port_eq.conf'],
                   stdout=open(hook, 'w'), check=True)
    check('pcm "zyperos_eq"' in conf.read_text() and 'slave.pcm "plug:mixed"' in conf.read_text() and
          'files [ "/tmp/zyperos_port_eq.conf" ]' in hook.read_text(),
          'the two files are a port\'s own: its PCMs into the mix, and a hook that names them where the '
          'box has them')

    print(f'launch.sh run by {name}, an app where the system has a file of the headsets\' sound:')
    headset = 'pcm.bt_AA_BB_CC_DD_EE_FF {\n type bluealsa\n device "AA:BB:CC:DD:EE:FF"\n profile "a2dp"\n}\n'
    for more, its, what in (
            (dict(usb_bt='', eq=True), f'{d}/usb-bt/alsa.conf', 'a USB adapter\'s, no headset in it'),
            (dict(usb_bt=headset, eq=True), f'{d}/usb-bt/alsa.conf', 'a USB adapter\'s, with a headset'),
            (dict(usb_bt=headset), f'{d}/usb-bt/alsa.conf', 'the same, and no equalizer'),
            (dict(device='brick'), f'{card}/.userdata/brick/.asoundrc', 'the Brick\'s')):
        lines, log, d = run(tmp, shell, None, mode='ends', **more)
        own = (card / 'Apps/block-drop/log.txt').read_text()
        check('block-drop says hello' in own and 'Cannot access file' not in own,
              what + ': no line in the app\'s log of a file that its box lacks')
        alsa = f'/usr/share/alsa/alsa.conf:{d}/tmp/zyperos_port_eq.hook' if 'eq' in more else '-'
        check(any(l.startswith(f'program alsa {alsa} ') for l in lines) and
              not any(w in l for l in lines if l.startswith('zyapp') for w in ('usb-bt', 'asoundrc', 'AA:BB')),
              what + ': the app has ' + ('the equalizer\'s hook and no other file' if 'eq' in more else 'no ALSA_CONFIG_PATH') +
              ', and zyapp is given none')
        check(f'launcher alsa /usr/share/alsa/alsa.conf:{its}' in lines, what + ': the launcher has it as before')

    print(f'launch.sh run by {name}, an app that asks for the folder picker:')
    lines, log, d = run(tmp, shell, None, mode='pick', said='ZY_THEME dark')
    start = f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit} --env {d}/tmp/zyperos_app_env'
    pick = f'picker {card} {card}/Apps/block-drop'
    starts = [i for i, l in enumerate(lines) if l == start]
    check(pick in lines and len(starts) == 2 and starts[0] < lines.index(pick) < starts[1],
          'its status and its request: the launcher for the list alone, with the card and its folder, '
          'then the app again with the same words')
    check('picker keys 1 gone' in lines and sum(1 for l in lines if l.startswith('portkeys ')) == 2,
          'portkeys has ended before the list, which has the keys to itself, and is started again with the app')
    check(lines.count('pipe there for portkeys') == 2 and lines.count('pipe there for zyapp') == 2 and
          not Path(rum).exists(),
          'the motor\'s pipe is there for the start after the list too, and gone after the run')
    check('app: ended, 86' in log and 'app: block-drop asks for the folder picker' in log and
          'app: block-drop again, after the folder picker' in log and 'app: ended, 0' in log,
          'the log says each step')
    check(not (card / 'Apps/block-drop/data/.zy-pick').exists() and not (d / 'tmp/zyperos_app_env').exists() and
          lines.count('played') == 1 and lines.index('played') > starts[1] and back(lines),
          'the request is taken away, the settings file kept through both starts and gone after, its play '
          'time closed once, and the shelf back')
    own = (card / 'Apps/block-drop/log.txt').read_text()
    check(own.count('app: block-drop, ') == 2 and own.count('block-drop says hello') == 1 and
          own.index('block-drop says hello') > own.rindex('app: block-drop, '),
          'its log has both starts, each under its own line, and the second one\'s output')
    lines, log, d = run(tmp, shell, None, mode='fake86')
    check('app: ended, 86' in log and not any(l.startswith('picker') for l in lines) and back(lines) and
          sum(1 for l in lines if l.startswith('zyapp start')) == 1,
          'the picker\'s status with no request in its folder is the app\'s own end: no list, no second start')
    lines, log, d = run(tmp, shell, None, mode='request')
    check('app: ended, 0' in log and not any(l.startswith('picker') for l in lines) and back(lines) and
          not (card / 'Apps/block-drop/data/.zy-pick').exists(),
          'a request left with another status is no request: no list, and the file is taken away')

    print(f'launch.sh run by {name}, the folder picker is the player\'s, never an app\'s way to stay:')
    started = lambda ls: sum(1 for l in ls if l.startswith('zyapp start'))
    shown = lambda ls: sum(1 for l in ls if l.startswith('picker /'))
    gone = lambda: not (card / 'Apps/block-drop/data/.zy-pick').exists()
    lines, log, d = run(tmp, shell, 'USR2', mode='quitpick')
    check('app: Quit in the in-game menu, ending it' in log and 'app: ended, 86' in log and
          'asks for the folder picker as it is ended; it is ended' in log and shown(lines) == 0 and
          started(lines) == 1 and back(lines) and gone(),
          'Quit, answered by the picker\'s status and a request: it is ended, no list, no second start')
    lines, log, d = run(tmp, shell, 'USR1', mode='quitpick')
    check('app: powering off' in log and shown(lines) == 0 and started(lines) == 1 and 'poweroff' in lines and
          'launcher 2' not in lines, 'POWER, answered the same way: the handheld powers off')
    lines, log, d = run(tmp, shell, None, mode='pick2', picker='b')
    check(shown(lines) == 1 and started(lines) == 2 and
          'asks for the folder picker again after the player\'s B in it; ended' in log and
          back(lines) and gone(),
          'a request, B in the list, and a request again in the same run: no second list, ended, the shelf back')
    lines, log, d = run(tmp, shell, None, mode='pick2')
    check(shown(lines) == 2 and started(lines) == 3 and 'app: ended, 0' in log and back(lines),
          'a request, a folder chosen, and a request again: the list again')
    lines, log, d = run(tmp, shell, None, mode='pickall')
    check(shown(lines) == 4 and started(lines) == 5 and
          'asks for the folder picker a time more than the 4 of one run; ended' in log and back(lines),
          'an app that asks at every start: four lists in one run, as many as its folders file holds, then ended')
    lines, log, d = run(tmp, shell, None, mode='pick', picker='power')
    check(shown(lines) == 1 and started(lines) == 1 and 'poweroff' in lines and 'launcher 2' not in lines and
          lines.count('played') == 1,
          'POWER while the list is up: not started again, its play time closed, the handheld powers off')
    lines, log, d = run(tmp, shell, None, mode='pick', picker='fail')
    check(shown(lines) == 1 and started(lines) == 1 and
          'app: the folder picker ended with 2 and no answer; block-drop is not started again' in log and
          back(lines), 'a list that could not be shown: not started again, said, the shelf back')
    lines, log, d = run(tmp, shell, None, mode='pick', picker='quit')
    check(shown(lines) == 1 and started(lines) == 1 and 'picker TERM' in lines and 'picker left up' not in lines and
          'was ended while the folder picker was up; not started again' in log and back(lines),
          'a Quit from outside while the list is up: the list is ended at once, and the app not started again')

    print(f'launch.sh run by {name}, POWER over an app:')
    lines, log, d = run(tmp, shell, 'USR1')
    sent, term = when(lines, 'sent'), when(lines, 'program TERM')
    check(sent is not None and term is not None and term - sent < SOON, 'its TERM at once')
    check('app: powering off' in log and 'poweroff' in lines and 'launcher 2' not in lines,
          'the handheld powers off, no launcher after it')

    print(f'launch.sh run by {name}, Quit over an app that takes no TERM:')
    lines, log, d = run(tmp, shell, 'USR2', mode='deaf')
    sent = when(lines, 'sent')
    check('app: still there 2 s after TERM, killing it' in log, 'killed 2 s after the TERM, and the log says so')
    check('app: ended, 137' in log and back(lines), 'it ends by the kill (137), and the shelf comes back')
    check(sent is not None, 'portkeys sent its Quit')

    # The name in a process's line in /proc is the process's own to set. An
    # app that names itself so that its line reads as another process's, or
    # as no line at all, is still the app launch.sh started, and is ended.
    print(f'launch.sh run by {name}, Quit over an app that gives itself a name of its own:')
    for what, comm in (('a new line, then ") 1 1"', 'a\n) 1 1 x'), ('") S 1 1 (" in it', 'b) S 1 1 (c'),
                       ('spaces and brackets', 'my (app) v 2')):
        lines, log, d = run(tmp, shell, 'USR2', comm=comm)
        sent, term = when(lines, 'sent'), when(lines, 'program TERM')
        check(sent is not None and term is not None and term - sent < SOON and 'app: ended, 0' in log and
              'no signal sent' not in log and back(lines),
              f'a name with {what}: its TERM at once, as any app\'s, and the shelf back')
    lines, log, d = run(tmp, shell, 'USR2', mode='deaf', comm='a\n) 1 1 x')
    check('app: still there 2 s after TERM, killing it' in log and 'app: ended, 137' in log and back(lines),
          'and one of them that takes no TERM is killed 2 s later, as any app is')
    if not Path('/proc/self/stat').exists():
        # Only where the app's line is the check's own to write (a computer
        # with no /proc): one that cannot be read at all
        lines, log, d = run(tmp, shell, 'USR2', comm='no line')
        check('stat cannot be read' in log and 'its end goes on' in log and 'program TERM' in ' '.join(lines) and
              'app: ended, 0' in log,
              'a line of /proc that cannot be read: said in the log, and the app this shell started is ended '
              'all the same')

    print(f'launch.sh run by {name}, an app that ends by itself, and one zyapp refuses:')
    lines, log, d = run(tmp, shell, None, mode='ends')
    check('app: ended, 0' in log and back(lines) and 'program TERM' not in ' '.join(lines),
          'one that ends by itself: the shelf back, nothing TERMed')
    lines, log, d = run(tmp, shell, None, mode='refused')
    check('app: ended, 125' in log and 'app: block-drop did not start' in log and
          'zyapp: block-drop needs API level 2' in log and back(lines) and said_no(d) == 'failed	block-drop',
          'one zyapp refuses (125): said, with zyapp\'s own line, and the shelf back')

    print(f'launch.sh run by {name}, a handheld with no portkeys:')
    lines, log, d = run(tmp, shell, None, mode='ends', keys=False)
    check(f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker' in lines and
          not any(l.startswith('portkeys') or 'pipe there' in l for l in lines) and
          not Path(rum).exists() and 'app: ended, 0' in log,
          'nothing would read the motor\'s pipe: none is made, zyapp is given none, and the app runs')

    print(f'launch.sh run by {name}, System V memory and semaphores around an app:')
    before, after = 'zyapp sweep before block-drop', 'zyapp sweep after block-drop'
    go = f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit}'
    last = lambda ls, word: max(i for i, l in enumerate(ls) if l.startswith(word))
    lines, log, d = run(tmp, shell, None, mode='ends')
    check(lines.count(before) == 1 and lines.index(before) < lines.index(go),
          'what was there before it is removed (zyapp sweep) before the app starts, once')
    check(lines.count(after) == 1 and last(lines, 'program') < lines.index(after) < lines.index('launcher 2') and
          'zyapp: sweep after block-drop' in log,
          'what it left is removed once it has ended, before the launcher is back, and zyapp\'s line is in the log')
    lines, log, d = run(tmp, shell, 'USR2')
    check(lines.count(after) == 1 and lines.index(after) < lines.index('launcher 2'), 'after Quit too')
    lines, log, d = run(tmp, shell, 'USR2', mode='deaf')
    check('app: ended, 137' in log and lines.count(after) == 1 and lines.index(after) < lines.index('launcher 2'),
          'after an app that had to be killed')
    lines, log, d = run(tmp, shell, 'USR1')
    check(lines.count(after) == 1 and 'poweroff' in lines[lines.index(after):], 'after POWER, before the power-off')
    lines, log, d = run(tmp, shell, None, mode='refused')
    check('app: ended, 125' in log and lines.count(before) == 1 and lines.count(after) == 1,
          'around a start zyapp refused')
    lines, log, d = run(tmp, shell, None, mode='pick')
    pick = f'picker {card} {card}/Apps/block-drop'
    afters = [i for i, l in enumerate(lines) if l == after]
    check(lines.count(before) == 1 and len(afters) == 2 and afters[0] < lines.index(pick) < afters[1] and
          afters[1] < lines.index('launcher 2'),
          'an app that asks for the folder picker: removed after its first end, before the list is shown (the '
          'list is the system\'s own program, and makes sound), and after its second')
    lines, log, d = run(tmp, shell, None, mode='ends', store=(5, 'stopped'))
    check(not any(l.startswith('zyapp sweep') for l in lines),
          'a build the store stopped: nothing of an app ran, so nothing is looked for')

    lines, log, d = run(tmp, shell, None, mode='ends', left=('mp4d', 'syncthing'))
    check('killall -TERM mp4d' in lines and 'killall -TERM syncthing' in lines and
          max(lines.index('killall -TERM mp4d'), lines.index('killall -TERM syncthing')) < lines.index(before) < lines.index(go),
          'MP4\'s player and a Sync the launcher left behind are ended and gone before anything is removed and '
          'before the app starts: no program of the system\'s is in the sound\'s mix, and none listens on the '
          'handheld\'s own address for the launcher alone')
    lines, log, d = run(tmp, shell, None, mode='ends', left=('mp4d',), worker='ends')
    check('worker gone' in lines and lines.index('killall -TERM mp4d') < lines.index('worker gone') < lines.index(before),
          'the worker of the shared output, which MP4 still held, has let it go before anything is removed')
    lines, log, d = run(tmp, shell, None, mode='ends', left=('mp4d',), worker='stays')
    check('worker gone' not in lines and before in lines and go in lines and "the shared output's worker did not end; killed" in log,
          'and one that never does is ended, and the app starts')

    lines, log, d = run(tmp, shell, None, mode='ends')
    check(not any(l.startswith('killall') and ('mp4d' in l or 'syncthing' in l) for l in lines),
          'with neither up, nothing is sent')

    print(f'launch.sh run by {name}, an app\'s group of processes:')
    killed = lambda d: sorted(p.read_text() for p in (d / 'cgroup').glob('zyperos-apps/app.*/cgroup.kill'))
    lines, log, d = run(tmp, shell, 'USR2', mode='deaf', group=True)
    check(killed(d) == ['1\n'] and 'app: still there 2 s after TERM, killing it' in log and 'app: ended, 137' in log,
          'where the kernel has a file to kill a group by (cgroup.kill), an app that takes no TERM has it written, '
          'beside the kill of its process group, which ends it')
    lines, log, d = run(tmp, shell, None, mode='ends', group=True)
    check(killed(d) == ['1\n'] and 'app: ended, 0' in log and back(lines),
          'and after an app that ended by itself it is written too, for what the app left running')
    lines, log, d = run(tmp, shell, 'USR2', mode='deaf')
    check(not (d / 'cgroup').exists() and 'app: ended, 137' in log,
          'on a kernel with no such group nothing is made or written under /sys/fs/cgroup, and the app is ended '
          'by its signals as before')
    src = (ROOT / 'sd/zyperos/launch.sh').read_text()
    ports = src[src.index('\nPORT_REQUEST='):src.index('\n# An app from the Apps shelf')]
    check('run_port() {' in ports and 'port_end() {' in ports and 'port_strays() {' in ports and
          not any(w in ports for w in ('cgroup', 'APP_TASKS', 'app_group_kill', 'app_sweep')) and
          src.count('/sys/fs/cgroup') == 1 and 'mount -t cgroup' not in src and 'cgroup.procs' not in src,
          'a port\'s start and end name no group of processes: launch.sh has the groups\' folder once, for an '
          'app\'s, mounts none and moves no process into one')

    print(f'launch.sh run by {name}, an app whose output has no pipe:')
    lines, log, d = run(tmp, shell, None, mode='ends', pipe=False)
    check('app: ended, 0' in log and back(lines) and 'app: no pipe for its output' in log and
          'block-drop runs with no log' in log, 'the app runs all the same, and the log says it has no log')
    check('block-drop says hello' not in log and not any(l.startswith('zyapp log') for l in lines),
          'its output is not written into the launcher\'s log by its own hand: none of it is there')
    lines, log, d = run(tmp, shell, None, mode='ends')
    check(f'zyapp log {card}/Apps/block-drop/log.txt block-drop' in lines,
          'with a pipe, zyapp log is given the app\'s id, which marks each line it passes into the launcher\'s log')

    print(f'launch.sh run by {name}, the store\'s word before a start:')
    start = f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit}'
    lines, log, d = run(tmp, shell, None, mode='ends', store=(0, ''))
    gate = f'zystore gate block-drop --card {card}'
    check(gate in lines and start in lines and lines.index(gate) < lines.index(start) and
          not any(l.startswith(('zyapp', 'portkeys', 'program')) for l in lines[:lines.index(gate)]),
          'zystore gate is asked with the id and the card, before anything of the app is started')
    check('gate named block-drop' in lines, 'the app is named as running before the question')
    check('app: ended, 0' in log and back(lines) and 'zystore: a line of its own' in log,
          'a yes (status 0): the app runs, and zystore\'s own lines are in the log')
    why = 'It sent data it did not say it would.'
    lines, log, d = run(tmp, shell, None, mode='ends', store=(5, why))
    check(f'app: block-drop not started: the store stopped this version: {why}' in log,
          'a build the store stopped (status 5): the log says so, with the store\'s reason')
    check(gate in lines and back(lines) and
          not any(l.startswith(('zyapp', 'portkeys', 'program', 'killall')) for l in lines),
          'nothing of it started, nothing of the launcher\'s stopped for it, and the shelf back')
    check(not (d / 'tmp/zyperos_app_running').exists() and not (d / 'tmp/zyperos_app').exists(),
          'no app named as running after it, and the request gone')
    for status, what in ((2, 'a zystore that took its words for wrong (2)'), (139, 'one that crashed (139)'),
                         (137, 'one killed for memory (137)'), (1, 'any other status (1)')):
        lines, log, d = run(tmp, shell, None, mode='ends', store=(status, ''))
        check(f'app: block-drop not started: zystore gate ended {status}, which is no yes' in log and
              gate in lines and back(lines) and
              not any(l.startswith(('zyapp', 'portkeys', 'program', 'killall')) for l in lines) and
              not (d / 'tmp/zyperos_app_running').exists(),
              f'{what} has not said yes: nothing started, said in the log, the shelf back')

    print(f'launch.sh run by {name}, whether the kernel holds a box:')
    now = d / 'tmp/zyperos_system'
    kept_at = card / '.userdata/pixel2/apps-box'
    lines, log, d = run(tmp, shell, None, mode='ends')
    check(lines.count(ASKED) == 1 and 'launcher 1' in lines and
          lines.index('launcher 1') < lines.index(ASKED) < lines.index(start),
          'a system with no answer kept: no program is run before the launcher starts, and the kernel is asked '
          'once (zyrun --probe) when the first app is started, before it')
    check('apps: this system holds an app\'s box' in log and lines.count('system file image') == 2 and
          not now.exists() and start in lines and 'app: ended, 0' in log,
          'yes: said in the log, the launcher reads the image\'s own system file, and the app starts')
    check(kept_at.exists() and kept_at.read_text() == KEY + '\nyes\n',
          'and the answer is kept in the system\'s own folder on the card, under the kernel\'s line, the '
          'image\'s version and the level asked')
    lines, log, d = run(tmp, shell, None, mode='ends', kept=KEY + '\nyes\n')
    check(ASKED not in lines and start in lines and 'app: ended, 0' in log and 'apps:' not in log and
          lines.count('system file image') == 2,
          'a start with a kept yes for this system: nobody is asked and nothing is written to the log for it, '
          'and the app starts')
    no_limit = ('zyrun: no box on this system: nothing limits how many processes an app makes: its kernel has '
                'no pids controller (CONFIG_CGROUPS, CONFIG_CGROUP_PIDS)')
    lines, log, d = run(tmp, shell, None, probe=(18, no_limit))
    check(f'apps: none: this system holds no box (zyrun --probe: 18): {no_limit}' in log and
          closed(lines, d) and back(lines),
          'no, on a kernel with no limit for an app\'s processes: the reason is in the log, nothing started, and '
          'the launcher that comes back has no apps')
    for rc, what in ((16, 'a question that could not be asked'), (20, 'a start that mounted no cgroup2'),
                     (137, 'a zyrun that was killed')):
        lines, log, d = run(tmp, shell, None, probe=(rc, 'zyrun: no box on this system: this time'))
        check(f'(zyrun --probe: {rc})' in log and closed(lines, d) and back(lines) and not kept_at.exists(),
              f'no, for {what}: nothing started and no Apps for the rest of this start, and the answer is not '
              'kept, so the next start asks again')
    for other, what in ((('Linux version 5.10.1 (other) #7', 'version 9.9.9', '1', '2'), 'another kernel'),
                        ((KERNEL, 'version 9.9.8', '1', '2'), 'another version of the system'),
                        ((KERNEL, 'version 9.9.9', '2', '2'), 'another level'),
                        ((KERNEL, 'version 9.9.9', '1', '1'), 'another version of the box'),
                        ((KERNEL, 'version 9.9.9', '1'), 'a launch.sh that asked for no version of the box'),
                        ((KERNEL, 'version 9.9.9'), 'a launch.sh that asked for none')):
        lines, log, d = run(tmp, shell, None, mode='ends', kept='|'.join(other) + '\nno it held no box\n')
        check(lines.count(ASKED) == 1 and start in lines and kept_at.read_text() == KEY + '\nyes\n' and
              lines.count('system file image') == 2,
              f'an answer kept for {what} is nobody\'s: the launcher shows what the image says, the kernel is '
              f'asked at the first app, and its answer is kept in the old one\'s place')
    for bad in (KEY + '\nmaybe\n', KEY + '\n', KEY, '\nyes\n', 'yes\n', ''):
        lines, log, d = run(tmp, shell, None, mode='ends', kept=bad)
        check(lines.count(ASKED) == 1 and start in lines and kept_at.read_text() == KEY + '\nyes\n',
              f'a kept file that is no answer ({bad!r}): asked again')
    lines, log, d = run(tmp, shell, None, mode='ends', kernel='', probe=(0, ''))
    check(lines.count(ASKED) == 1 and start in lines and not kept_at.exists(),
          'a kernel that gives no line of its own: asked at the first app of each start, and nothing is kept')
    lines, log, d = run(tmp, shell, None, probe=(11, NO_FILTER))
    why = f'this system holds no box (zyrun --probe: 11): {NO_FILTER}'
    check(f'apps: none: {why}' in log and lines.count(ASKED) == 1 and
          kept_at.read_text() == f'{KEY}\nno {why}\n',
          'no, a kernel with no system call filter: asked once at the first app, the log has zyrun\'s own '
          'line, and the no is kept with its reason')
    wrote = now.read_text() if now.exists() else ''
    files = [l for l in lines if l.startswith('system file ')]
    check(files == ['system file image', f'system file {now}'] and
          wrote == CLOSED and 'has apps-closed usbdrive hostapd cardslot\n' in wrote,
          f'the launcher that comes back is given the system file this start wrote: the image\'s but for apps '
          f'and store in its has line and apps-closed first in it, every other line and word as it was ({wrote!r})')
    check(f'app: block-drop not started: {why}' in log and back(lines) and
          not any(l.startswith(('zyapp', 'portkeys', 'program', 'played')) for l in lines) and
          not (d / 'tmp/zyperos_app').exists(),
          'the request that asked: refused with the kernel\'s reason in the log, nothing started, '
          'the request dropped, the launcher back')
    lines, log, d = run(tmp, shell, None, kept=f'{KEY}\nno {why}\n')
    wrote = now.read_text() if now.exists() else ''
    check(ASKED not in lines and f'apps: none on this start: {why}' in log and
          lines.count(f'system file {now}') == 2 and 'system file image' not in lines and
          wrote == CLOSED and f'app: block-drop not started: {why}' in log and
          not any(l.startswith(('zyapp', 'portkeys', 'program')) for l in lines),
          'a start with a kept no for this system: nobody is asked, the launcher is told so (apps-closed) from its '
          'first start on, and a request is refused with the kept reason')
    # The kept answer is a file on the card, which anybody can write. It
    # decides what the launcher shows and whether a start is tried, and
    # nothing more: zyrun makes the box at every start or ends
    lines, log, d = run(tmp, shell, None, mode='nobox', kept=KEY + '\nyes\n')
    check(ASKED not in lines and start in lines and 'app: ended, 125' in log and
          'app: block-drop did not start' in log and 'zyrun: the system call filter (seccomp)' in log and
          not any(l.startswith('program') for l in lines) and back(lines),
          'a yes written into the kept file on a kernel that holds no box: nobody is asked and the start is '
          'tried, zyrun itself makes no box and ends (125) with its own line in the log, nothing of the app '
          'ran, and the shelf is back')
    usage = 'zyrun: an option it does not know: --probe\nusage: zyrun [--net] [--folder SRC NAME]...\n       more of it'
    lines, log, d = run(tmp, shell, None, probe=(125, usage))
    check('apps: none: this system holds no box (zyrun --probe: 125): zyrun: an option it does not '
          'know: --probe\n' in log and 'usage: zyrun' not in log and lines.count(f'system file {now}') == 1 and
          not any(l.startswith(('zyapp', 'portkeys', 'program')) for l in lines) and
          len(kept_at.read_text().splitlines()) == 2,
          'a zyrun from before the question (its usage, 125): no apps, its first line alone in the log and '
          'in the kept answer')
    lines, log, d = run(tmp, shell, None, probe=(11, NO_FILTER), image='version 9.9.9\nhas usbdrive\n')
    wrote = now.read_text() if now.exists() else ''
    check(lines.count('system file image') == 1 and closed(lines, d) and
          wrote == 'version 9.9.9\nhas apps-closed usbdrive\n' and f'app: block-drop not started: {why}' in log,
          f'an image whose has line names no apps: nothing to take out, and apps-closed first in it ({wrote!r})')
    lines, log, d = run(tmp, shell, None, probe=(11, NO_FILTER), image='version 9.9.9\nupdate 1\n')
    check(lines.count('system file image') == 2 and not now.exists() and
          f'app: block-drop not started: {why}' in log,
          'an image with no has line at all: none is made, the launcher reads the image\'s own file')
    lines, log, d = run(tmp, shell, None, has_apps=False)
    wrote = now.read_text() if now.exists() else ''
    check(ASKED not in lines and lines.count(f'system file {now}') == 2 and
          wrote == CLOSED,
          'a handheld whose device.sh says no apps: the kernel is not asked, and its launcher is given the same '
          'file, with no apps in it and apps-closed')
    lines, log, d = run(tmp, shell, None, mode='ends', fb=True)
    check(f'zyapp start {card}/Apps block-drop {card} --kernel 1 --picker --rumble {rum} --lights {lit} --fb' in lines,
          'a handheld whose SDL asks the frame buffer (APP_FB=1): zyapp is given --fb')
    lines, log, d = run(tmp, shell, None, mode='ends')
    check(not any(l.startswith('zyapp start') and '--fb' in l for l in lines), 'and on any other, no such word')

    print(f'launch.sh run by {name}, what starts nothing:')
    lines, log, d = run(tmp, shell, None, zyapp=False)
    check('app: block-drop not started: this system has no' in log and back(lines) and
          not any(l.startswith(('zyapp', 'portkeys', 'program')) for l in lines),
          'a system image with no zyapp: said, nothing started, the shelf back')
    wrote = now.read_text() if now.exists() else ''
    check(lines.count(f'system file {now}') == 2 and wrote == IMAGE.replace(' apps', '').replace(' store', ''),
          f'and its launcher is given the file with no apps and without apps-closed: there the answer is System '
          f'Update ({wrote!r})')
    lines, log, d = run(tmp, shell, None, has_apps=False)
    check('app: block-drop not started: this handheld\'s system starts no apps' in log and back(lines) and
          not any(l.startswith(('zyapp', 'portkeys', 'program')) for l in lines) and
          not (d / 'tmp/zyperos_app').exists(),
          'a handheld whose system starts no apps (HAS_APPS=0): said, the request dropped')
    for bad in ('../Roms', 'Block-Drop', 'block drop', 'block-drop/../x', ''):
        lines, log, d = run(tmp, shell, None, request=bad + '\taspect')
        check('is no app\'s id; nothing started' in log and back(lines) and
              not any(l.startswith(('zyapp', 'portkeys', 'program')) for l in lines),
              f'the id {bad!r}: said, nothing started')
    lines, log, d = run(tmp, shell, None, on_card=False)
    check('app: block-drop not started: no ' in log and back(lines) and
          not any(l.startswith(('zyapp', 'portkeys', 'program')) for l in lines),
          'an app that is not on the card: said, nothing started')


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def launcher(tmp):
    """The real launcher: an app opened on its command channel, on a start
    whose kernel holds a box; then the same card on one whose kernel holds
    none"""
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    card, flags = tmp / 'card', tmp / 'flags'
    flags.mkdir(parents=True)
    rs.media_card(card)
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    (card / 'Apps/block-drop').mkdir(parents=True)
    (card / 'Apps/block-drop/app.zyper').write_bytes(b'a pack')
    (card / 'Apps/dice-tray').mkdir()
    short = Path(tempfile.gettempdir())
    dsock = short / f'zyapp-{os.getpid()}.sock'
    cdir = short / f'zyappc-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir))
    env.pop('ZYPEROS_HEADLESS', None)
    request = flags / 'zyperos_app'
    # What the launcher reads as the system's file on each kind of start:
    # the image's own, and the one launch.sh writes where zyrun --probe says
    # no (one_shell holds that it is exactly this)
    holds, none = tmp / 'system', tmp / 'system-none'
    holds.write_text(IMAGE)
    none.write_text(CLOSED)
    env['ZYPEROS_SYSTEM_FILE'] = str(holds)

    def ask(line):
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(dw.CEILING)
        s.connect(str(cdir / 'ctl.sock'))
        s.sendall((line + '\n').encode())
        said = s.makefile().readline().strip()
        s.close()
        return said

    log = open(tmp / 'launcher.log', 'w')
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=log, stderr=subprocess.STDOUT)
    try:
        w = dw.Walk(dsock, p, tmp / 'launcher.log')
        check(dw.until(lambda: w.sock.exists() and w.state().get('ok')), 'the launcher started')
        check(dw.until(lambda: 'scan: Apps' in w.text() or p.poll() is not None) and 'scan: Apps' in w.text(),
              'a kernel that holds a box (the image\'s own system file): Apps is on the home')
        for path, code, what in ((f'{card}/Apps/dice-tray', 'no-file', 'a folder with no pack'),
                                 (f'{card}/Apps/Block-Drop', 'bad-path', 'a name that is no id'),
                                 (f'{card}/Apps/.store', 'bad-path', 'a dot folder'),
                                 (f'{card}/Apps/block-drop/data', 'bad-path', 'a path beyond its pack')):
            said = ask(f'open\tpath={path}')
            check(said.startswith('error') and f'code={code}' in said and not request.exists() and
                  p.poll() is None, f'{what}: refused, {code}, nothing written ({said[:70]!r})')
        said = ask(f'open\tpath={card}/Apps/block-drop')
        check(said.startswith('ok') and 'app=block-drop' in said and 'port=1' in said,
              f'an app\'s folder: opened by its id ({said[:70]!r})')
        check(w.ends() == 0, 'the launcher ends for it')
        mode = request.read_text() if request.exists() else ''
        check(mode.startswith('block-drop\t') and mode.endswith('\n') and mode.count('\t') == 1 and
              mode[11:-1].isalpha(), f'the request is the id, a tab and the Display word ({mode!r})')
        rec = (cdir / 'port').read_text() if (cdir / 'port').exists() else ''
        check(rec.rstrip('\n').endswith(f'\t{card}/Apps/block-drop'),
              f'the port record names the app\'s folder, for px2-open\'s status ({rec!r})')
        keys = (flags / 'zyperos-port-keys').read_text() if (flags / 'zyperos-port-keys').exists() else ''
        check(f'shots\t{card}/Screenshots/Apps/block-drop' in keys and 'hotkeys' not in keys,
              f'MENU\'s screenshot goes to Screenshots/Apps, and no hotkeys of a program before it ({keys!r})')
        said = (flags / 'zyperos_app_env').read_text() if (flags / 'zyperos_app_env').exists() else ''
        got = dict(l.split(' ', 1) for l in said.splitlines() if ' ' in l)
        check(got.get('ZY_THEME') in ('light', 'dark') and got.get('ZY_TONE', '').isalpha() and
              got.get('ZY_ACCENT', '').isalpha() and got.get('ZY_LANG') == 'en' and
              got.get('ZY_CLOCK') in ('12', '24') and got.get('TZ') == 'America/New_York' and got.get('ZY_RUMBLE_LEVEL') == '100' and
              got.get('ZY_BATTERY_ICON') == 'percentage' and said.endswith('\n'),
              f'with the request, what the player set: the theme, its tone and accent, the language, the '
              f'clock, the motor\'s level and the battery icon ({said!r})')
        known = {'ZY_FACTS', 'ZY_THEME', 'ZY_TONE', 'ZY_ACCENT', 'ZY_LANG', 'ZY_SOUNDS', 'ZY_SOUND_LEVEL',
                 'ZY_CLOCK', 'TZ', 'ZY_RUMBLE_LEVEL', 'ZY_BATTERY_ICON', 'card2'}
        check(set(got) <= known and 'card2' not in got and
              all(v.startswith('/usr/share/zyperos/') for k, v in got.items() if k in ('ZY_FACTS', 'ZY_SOUNDS')),
              'every line is one of the names zyapp takes; no second card named where there is none; '
              'a file named only under the system image\'s own folder')
        # The same card, a start whose kernel holds no box
        for f in (dsock, request):
            if f.exists():
                f.unlink()
        log.close()
        no = flags / 'zyperos_app_no'
        no.write_text('closed	block-drop\n')
        log = open(tmp / 'launcher-none.log', 'w')
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=dict(env, ZYPEROS_SYSTEM_FILE=str(none)),
                             stdout=log, stderr=subprocess.STDOUT)
        w = dw.Walk(dsock, p, tmp / 'launcher-none.log')
        check(dw.until(lambda: w.sock.exists() and w.state().get('ok')), 'the launcher started again')
        said = w.text()
        check(f"scan: {'Apps':<16} 0 apps, the store's entry" in said and 'apps: block-drop' not in said and
              p.poll() is None,
              'a kernel that holds no box (the system file launch.sh wrote): Apps is on the home with nothing of '
              'the card\'s on it, and the card\'s Apps folder is not read')
        check(dw.until(lambda: 'app: block-drop was not started (closed), said' in w.text()) and
              not no.exists() and p.poll() is None,
              'the app launch.sh could not start is said over the shelf, once: its file is gone')
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        for f in (dsock, cdir / 'ctl.sock', cdir / 'port', cdir / 'menubutton'):
            if f.exists():
                f.unlink()
        if cdir.exists():
            shutil.rmtree(cdir, ignore_errors=True)


def menu_sounds(tmp):
    """The in-game menu, the real launcher started as portkeys starts it
    (--port-menu, the tag, the game): over an app it starts no UI sounds, so
    it never opens the sound's device, whose mix the stopped app shares;
    over a port it sounds as ever"""
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    card = tmp / 'menu-card'
    rs.media_card(card)
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    (card / 'Apps/block-drop').mkdir(parents=True)
    (card / 'Apps/block-drop/app.zyper').write_bytes(b'a pack')
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software', ZYPEROS_HEADLESS='1')
    said = {}
    for tag, game in (('APPS', card / 'Apps/block-drop'), ('PRT', card / 'Roms/Ports/x.sh')):
        p = subprocess.Popen([str(BINARY), '--port-menu', tag, str(game)], env=env, stdin=subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        try:
            said[tag] = p.communicate(timeout=20)[0].decode(errors='replace').splitlines()
        except subprocess.TimeoutExpired:
            p.kill()
            said[tag] = p.communicate()[0].decode(errors='replace').splitlines()
    print('the in-game menu over an app and over a port, the real launcher:')
    quiet = 'port menu: over an app, no UI sounds'
    ready = [i for i, l in enumerate(said['APPS']) if 'ready in' in l]
    check(quiet in said['APPS'] and ready and said['APPS'].index(quiet) < ready[0],
          'over an app (the tag portkeys gives it, APPS): its UI sounds are never started, said before the menu is '
          'up, so the sound\'s device is not opened by a program outside the box while an app has the mix')
    check(quiet not in said['PRT'] and any('ready in' in l for l in said['PRT']),
          'over a port the menu starts its sounds as ever')


def picker(tmp):
    """The real launcher started for the folder picker alone"""
    desk = module('desk', ROOT / 'tools/desk')
    dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
    card, flags = tmp / 'card', tmp / 'flags'
    flags.mkdir(parents=True)
    for name in ('Roms/GBA', 'Roms/Ports', 'ZyperOS', 'ZyperOS.next', 'Emulators', 'Bios', 'Apps/block-drop',
                 'Developer', 'my comics', 'Books', 'Fotos 2024'):
        (card / name).mkdir(parents=True, exist_ok=True)
    os.symlink(card / 'Roms/Ports', card / 'a link')
    (card / 'a file').write_text('x')
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    sock = Path(tempfile.gettempdir()) / f'zypick-{os.getpid()}.sock'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags))
    env.pop('ZYPEROS_HEADLESS', None)
    folders = card / 'Apps/block-drop/folders'
    procs = []

    def start(name):
        if sock.exists():
            sock.unlink()
        log = open(tmp / f'{name}.log', 'w')
        p = subprocess.Popen([str(BINARY), '--pick-folder', str(card), str(card / 'Apps/block-drop')], env=env,
                             stdout=log, stderr=subprocess.STDOUT)
        procs.append(p)
        return dw.Walk(sock, p, tmp / f'{name}.log')

    try:
        w = start('pick')
        ok = w.up('Choose a Folder', 'Books')
        rows = w.rows() if ok else []
        mine = [r for r in rows if r in ('Books', 'Fotos 2024', 'my comics')]
        check(ok and mine == ['Books', 'Fotos 2024', 'my comics'],
              f'the list opens under its heading, the card\'s own folders by name ({rows})')
        check(not any(r in rows for r in ('Roms', 'ZyperOS', 'ZyperOS.next', 'Emulators', 'Bios', 'Apps',
                                          'Developer', 'a link', 'a file')),
              'none of the system\'s own, nothing the system runs programs from, no link and no file')
        check(w.to('down', 'my comics'), 'Down moves the cursor')
        rc = w.ends('a')
        check(rc == 0 and folders.exists() and folders.read_text() == 'my comics\n',
              f'A chooses the folder under the cursor: the app\'s folders file has it ({rc})')
        w = start('again')
        check(w.up('Choose a Folder', 'Books'), 'the list again')
        rc = w.ends('a')
        check(rc == 0 and folders.read_text() == 'my comics\nBooks\n', 'a second choice goes last, the newest')
        w = start('back')
        check(w.up('Choose a Folder', 'Books'), 'and once more')
        rc = w.ends('b')
        check(rc == 1 and folders.read_text() == 'my comics\nBooks\n',
              f'B leaves the file as it was, and its status says none was chosen ({rc})')
        # No folder to pick: no list to show, so the picker's own page says
        # so, and B there is the player's no, as B in the list is
        for name in ('my comics', 'Books', 'Fotos 2024', 'userdata', 'shared'):
            shutil.rmtree(card / name, ignore_errors=True)
        w = start('none')
        line = 'This card has no folder to choose.'
        ok = w.up('Choose a Folder')
        check(ok and dw.until(lambda: line in w.drawn() or w.proc.poll() is not None) and line in w.drawn(),
              'a card with no folder to pick: the picker\'s page under its heading, with one line that says so')
        w.press('a')
        check(not dw.until(lambda: w.proc.poll() is not None, 1.0) and w.at('Choose a Folder'),
              'A chooses nothing there, and the page stays')
        rc = w.ends('b')
        check(rc == 1 and folders.read_text() == 'my comics\nBooks\n',
              f'B closes it with B\'s own status, none chosen, the file as it was ({rc})')
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()
                p.wait()
        if sock.exists():
            sock.unlink()


def gaps(tmp, shell, name):
    """What the panel shows between two programs (src/kernelfb.h)"""
    print(f'launch.sh run by {name}, the kernel\'s frame buffer between two programs:')

    def shown(**more):
        lines, _, d = run(tmp, shell, more.pop('signal', None), gap=True, **more)
        return ([l for l in lines if l.split()[0] in ('gap', 'over') or l.startswith(('picker over', 'splash '))],
                [p.name for p in (d / 'tmp').glob('zyperos_*.raw')])

    still = 'splash ' + str(tmp / 'sh/tmp/zyperos_loading.raw')
    got, left = shown(mode='ends')
    check(got == ['over HOME', still, 'gap SHELF', 'over SHELF'],
          f'an app that ends: the shelf from its end until the launcher draws ({got})')
    check(left == [], 'and none of the pictures left for the next program')
    got, _ = shown(mode='pick')
    check(got == ['over HOME', still, 'gap LOADING', 'picker over LOADING', still, 'gap SHELF', 'over SHELF'],
          f'the folder picker: the loading screen before it and after it, the shelf at the end ({got})')
    got, _ = shown(signal='USR1')
    check(got == ['over HOME', still, 'gap 00000'], f'POWER over an app: black, never the home or the shelf ({got})')
    got, _ = shown(on_card=False)
    check(got == ['over HOME', 'over SHELF'], f'an app that is not started: the shelf, not its loading screen ({got})')
    off = [p.parent.name for p in sorted((ROOT / 'sd').glob('*/device.sh'))
           if 'HAS_PORT_STILL=0' in p.read_text() and 'HAS_APPS=1' in p.read_text()]
    for dev in off:
        got, _ = shown(mode='ends', device=dev)
        check(got == ['over HOME', 'over HOME'], f'{dev}, with no DRM splash: its frame buffer is never written ({got})')


def main():
    shells = [(['sh'], 'sh')]
    if shutil.which('dash'):
        shells.append((['dash'], 'dash'))
    else:
        print('  skipped: launch.sh run by dash, no dash here')
    if not shutil.which('busybox'):
        print('  skipped: launch.sh run by the handhelds\' own shell, no busybox here')
    # In a function: outside one, local ends busybox's shell
    elif subprocess.run(['busybox', 'sh', '-c', 'f() { local x; }; f'], capture_output=True).returncode == 0:
        shells.append((['busybox', 'sh'], 'busybox sh'))
    else:
        print('  skipped: launch.sh run by the handhelds\' own shell, the busybox here has no shell with local')
    LEVEL.parent.mkdir(exist_ok=True)
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-O1', '-Isrc', '-o',
                    str(LEVEL), 'tools/zyrun-level.c', 'src/zyrun.c'], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory() as t:
        scratch.programs()
        for shell, name in shells:
            one_shell(Path(t), shell, name)
            gaps(Path(t), shell, name)
            gates(Path(t), shell, name)
        print('the launcher, an app opened on its command channel, and a kernel that holds no box:')
        if BINARY.is_file():
            launcher(Path(t) / 'launcher')
            print('the launcher, started for the folder picker:')
            picker(Path(t) / 'picker')
            menu_sounds(Path(t) / 'menu')
        else:
            check(False, 'build-native/zyperos is there (make native)')
    print('check-app-run:', 'FAIL ' + str(len(fails)) if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
