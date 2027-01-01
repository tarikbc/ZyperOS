CHECKS += check-app-run
#@ quiet
#@ handhelds
#| an app from the Apps shelf handed to launch.sh (`run_app`), on a copy with the card, /tmp and
#| the system's /usr/lib/zyperos in a scratch folder and stand-ins for the launcher, zyapp, the app
#| and portkeys, run by sh, and by dash and busybox's sh where the computer has them, never by
#| bash: the request (the id, a tab, the Display word) starts `zyapp start <card>/Apps <id>
#| <card>` in a session of its own with SDL's renderer and the Display word as a port has them,
#| after `zyapp extract` put its manifest where the in-game menu reads it; portkeys beside it with
#| `--app`, `--menu` and the Apps tag; its output in `Apps/<id>/log.txt` and in the launcher's log;
#| the shelf back after it, the request, the menu's folder and the log's pipe gone, its play time
#| closed once after it as a port's is (`--port-played`); Quit in the in-game menu (USR2) and POWER (USR1) its TERM within a second, POWER
#| powering off after it; an app that takes no TERM killed 2 s later with the log saying so; one
#| that ends by itself; one zyapp refuses (status 125) said with zyapp's own line; and what starts
#| nothing, each said in the log with the launcher back, and one that was refused or did not start
#| handed to that launcher, which says so once over the shelf (`zyperos_app_no`): a system image with no zyapp, a handheld
#| whose system starts no apps (`HAS_APPS=0`), an id that is no id (`../Roms`, a capital, a space,
#| none), an app that is not on the card; whether the kernel holds a box asked when the first app
#| is started, never before the launcher (`zyrun --probe`, launch.sh's `apps_probe`), and the answer
#| kept on the card under the kernel's own line, the image's version, the level asked and the
#| version asked of the box, so a
#| start with a kept answer asks nobody and one kept for another kernel, version, level or box is asked
#| again; on a system whose box is older than the card's ZyperOS folder asks for, on each open
#| handheld, Books, Files and Limit Test start and any other app is refused as one that needs a
#| newer ZyperOS, and after System Update any app starts; and a no of one start alone (the question not asked, no cgroup2 mounted, zyrun killed) is
#| not kept; on each handheld that has the tools, with its own device.sh and zyrun's own reader
#| (`tools/zyrun-level.c`), nothing starts and there are no Apps on a kernel that states no level,
#| on one that states less than `APPS_KERNEL`, and with no such line; with each handheld's own
#| `APPS_OPEN` as its device.sh has it, a release, a release candidate and a test card's build each
#| start any app of the store on the images of the check's own list, and none of them on a kernel
#| with no word; and with `APPS_OPEN` not 1, a new handheld, a release has no Apps, where a test
#| build (the versions `src/reportlink.c` calls one) can have them
#| on a kernel that states the level alone, a test card's with every app and a release candidate
#| with the store and with no app started but Books, Files and Limit Test, each known by the sum of
#| its one pack: yes, the launcher
#| reads the image's own system file and the app starts; no (a kernel with no system call filter, or
#| a zyrun from before the question), the launcher that comes back is given the system file this
#| start wrote, the image's but for `apps` and `store` in its "has" line and with `apps-closed`
#| first in that line, the request is refused
#| with the kernel's reason in the log, nothing started and the request dropped, and a later start
#| with that kept no gives the launcher that file from its first frame; an image that names no apps
#| given the word alone, one with no "has" line no other file, and one with no zyapp the file
#| without the word, since System Update is the answer there; a handheld whose device.sh says no
#| apps not asked, and its launcher given the same file; the frame buffer's node asked of zyapp
#| (`--fb`) only where device.sh says `APP_FB=1`; the store's word where the image has zystore
#| (`zystore gate`, asked with the id and the card before anything of the app is started): a build
#| the store stopped (status 5) starts nothing and the log has the store's reason, any other status
#| holds no app, an image with no zystore starts apps as before, and the app's id is in
#| `/tmp/zyperos_app_running` from before the question until the app has ended; and no bash run
#| for any of it; what the launcher left of the player's settings given to zyapp (`--env`) and gone
#| after, the equalizer's files written as a port's and given with the bands' file (`--eq`) where
#| the image has the plugin, the hook after alsa.conf in the app's `ALSA_CONFIG_PATH`, which names
#| no file that its box lacks (the headsets', with and without one in it: no "Cannot access file" in
#| the app's log), cardslot's state file given where there is one (`--card2`), and none of them
#| where there is none; the motor's pipe (`src/zyrun.h`, "The motor") made in a folder of the run
#| before portkeys and the app are started, given to portkeys (`--rumble`, the pipe) and to zyapp
#| (`--rumble`, the folder), there again for a start after the folder picker and gone after the app,
#| and none made or given on a handheld with no portkeys; and the
#| folder picker: an app that ends with its status (86) and its request has portkeys ended, the
#| launcher started for the list alone (`--pick-folder`) and the app started again with the same
#| words, its play time closed once, where the status with no request, or the request with another
#| status, is the app's own end; and the picker is never an app's way to stay: Quit or POWER
#| answered with the picker's status and a request ends the app with no list, a request after the
#| player's B in the list is ended, one run shows four lists at the most, POWER in the list powers
#| off, a list not shown ends the run, and a Quit from outside while the list is up ends it at once.
#| And the launcher's half,
#| the real one in desk mode's dummy window: an open of `<card>/Apps/<id>` on its command channel
#| (`src/ctl.h`, as `px2-open` sends it) answered ok with the app's id, the request written (the
#| id, a tab, the Display word), the port record `px2-open --status` reads naming the app's folder,
#| MENU's screenshot going to `Screenshots/Apps/<id>`, the launcher ending for it, Apps on that
#| launcher's home (the system file of a kernel that holds a box), and on the file launch.sh wrote
#| for a kernel that holds none the same card with nothing of its own on Apps and its Apps folder
#| not read; a folder with
#| no pack, a name that is no id, a dot folder and a path beyond the pack each refused with its
#| code and nothing written; with the request, what the player set (`src/appenv.h`), every line one
#| zyapp takes; and the launcher started for the folder picker (`src/pickfolder.h`): the card's own
#| folders by name under its heading, none of the system's, A writing the folder under the cursor
#| to the app's folders file as its newest (status 0), B leaving it (1), and a card with none to
#| pick showing the picker's page with one line that says so, which A leaves up and B closes with
#| B's status (1). An app starts on `zystore gate`'s yes alone: a crash, a kill or any other
#| status starts nothing. `zyapp sweep` before the start and after every end (its own, Quit, a
#| kill, POWER, a refused start), before the folder picker and before the launcher is back. MP4's
#| player and a Sync left behind ended and gone before the app. No pipe for its output: no log,
#| never the launcher's own. Quit over an app that names its process with a new line, a `) ` and
#| numbers, or brackets: ended as any other, by the kernel's own word for its parent; a line of
#| `/proc` that cannot be read said in the log, the end going on. And the real launcher started
#| as the in-game menu over an app starts no UI sounds, and over a port does. An app's group of
#| processes: its `cgroup.kill` written beside the signals where the kernel has that file, at
#| the kill after a TERM and after every end; nothing made or written under `/sys/fs/cgroup`
#| where it has none; and no group named by a port's start or end. What the panel shows between two
#| programs (`src/kernelfb.h`), on a file for the frame buffer: the loading screen around the folder
#| picker, the shelf from the app's end or refused start until the launcher draws, black at POWER, and
#| nothing written where the handheld has no DRM splash

check-app-run: native
	@python3 tools/app-run-check.py
