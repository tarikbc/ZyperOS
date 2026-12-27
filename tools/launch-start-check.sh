#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# launch.sh's start on a card a power cut broke, on each device: a copy of
# the card script (sd/zyperos/launch.sh) and of each device's device.sh beside
# it, with the card's paths, /tmp and the system's own file (/etc/zyperos/
# system, its device line: the Brick's device.sh is the Smart Pro's too) moved
# under a scratch folder and the device's commands stubbed (poweroff, reboot,
# pidof), run by sh. Each device's log is looked for in its own folder
# (.userdata/<id>), so a device.sh that names another's fails here.
#
#   1. boot.env is junk (what a power cut can leave): read, not sourced, so
#      the script goes on to the launcher, where a syntax error in a sourced
#      file ended it before ZyperOS (2026-11-15).
#   2. the launcher stops at once, five times: launch.sh is set aside, so the
#      next start copies ZyperOS again (plastron's zyperos.init), a marker
#      says so, and the handheld goes off.
#   3. it does again after that copy: left as it is, and off.
#   4. a power-off asked for (the launcher's /tmp/zyperos_poweroff) takes the
#      marker away.
#   5. launch.sh with no device.sh beside it (a file the card check took
#      away): launch.sh is set aside as in 2, and the handheld goes off,
#      where `.` on the missing file would have ended the script before
#      ZyperOS.
#   6. on the Pixel 2, the kernel's line about the battery's level at the
#      start (plastron's 9-px2-rk817-start-soc.patch) is in the start's log.
#   7. a fresh install's first start copies your PICO-8, which ZyperOS
#      Installer left in the boot partition's pico8/, into Bios/PICO-8; a
#      later start never reads the boot partition, and a first start with
#      no PICO-8 there makes nothing.
#   8. the same first start copies zyperos-home.txt, the systems ZyperOS
#      Installer's Systems step turned off, beside the device database as
#      home-setup.txt for the launcher (src/homesys.h); a later start never
#      copies it, and with none in the boot partition there is no copy.
#   9. on the Brick and the Smart Pro, Wi-Fi left on whose radio does not
#      come up at boot: the log says so, and after that what the Wi-Fi
#      script (a stand-in for /etc/init.d/wpa_supplicant) said on its
#      standard error, its why, and nothing of its standard output.
#  10. a launcher that the image's first program started (package/zystart) is
#      there already: launch.sh starts none beside it, leaves its own number
#      for it (src/startparent.h), and goes on as soon as it has ended, home
#      shown or not.
D=${TMPDIR:-/tmp}/zyperos-launch-check.$$
trap 'rm -rf "$D"' EXIT
fails=0
fail() { echo "FAIL $dev: $*"; fails=$((fails + 1)); }

# The copies of launch.sh and device.sh, and a check that each edit found its
# line in launch.sh: an edit that finds nothing would test the device's paths
# instead. device.sh names the card only through launch.sh's SDCARD.
# /tmp/ first: sed runs each -e on what the ones before it wrote, and $D is
# itself under /tmp where TMPDIR is not set (Linux), so a /tmp/ edit after
# the others moved their scratch paths too, and nothing ran
edit() {
	sed -e "s#/tmp/#$D/tmp/#g" -e "s#/mnt/SDCARD#$D/card#g" -e "s#/usr/share/zyperos/card#$D/seed#g" \
	    -e "s#/dev/kmsg#$D/kmsg#g" -e 's#( sleep 8$#( exit#' \
	    -e "s#/dev/early#$D/early/early#g" \
	    -e "s#/etc/init.d/wpa_supplicant#$D/wpa_supplicant#g" \
	    -e "s#/etc/zyperos/system#$D/system#g" "$1"
}
prepare() {
	rm -rf "$D"
	mkdir -p "$D/card/ZyperOS" "$D/card/.userdata/$dev" "$D/seed/ZyperOS" "$D/bin" "$D/tmp" "$D/early"
	printf 'version 1.0.6\ndevice %s\n' "$dev" > "$D/system"
	for p in '/mnt/SDCARD' '/usr/share/zyperos/card' '( sleep 8$' '/dev/kmsg' \
	         '^device_radios &$' '/etc/init.d/wpa_supplicant start'; do
		grep -q -- "$p" sd/zyperos/launch.sh || { fail "launch.sh no longer has '$p'"; return 1; }
	done
	edit sd/zyperos/launch.sh > "$D/card/ZyperOS/launch.sh"
	# The radios: none here. The Pixel 2's Wi-Fi follower loops for good in
	# the background; the Brick's radios start only with boot.env saying so,
	# which junk does not
	{ edit "sd/$dev/device.sh"; echo 'device_radios() { :; }'; } > "$D/card/ZyperOS/device.sh"
	cp "$D/card/ZyperOS/launch.sh" "$D/card/ZyperOS/device.sh" "$D/seed/ZyperOS/"
	for c in poweroff reboot; do
		printf '#!/bin/sh\necho %s >> "%s/calls"\n' "$c" "$D" > "$D/bin/$c"
	done
	printf '#!/bin/sh\nexit 1\n' > "$D/bin/pidof"
	# The kernel's log, with the gauge's two lines among others: the level,
	# and the full charge it measured (9-px2-rk817-wear.patch)
	printf '#!/bin/sh\necho "[    0.5] mmc0: new card"\necho "[    1.2] %s"\necho "[    1.2] %s"\necho "[    1.3] usb 1-1: new device"\n' \
	       'rk817-charger rk817-charger: battery at start: 49% from the voltage; off 120 min, on 0x80, sampled 3815 mV at -250 mA, at rest 3843 mV (49%), counter 85%' \
	       'rk817-charger rk817-charger: battery at start: full charge 1565 mAh of the design'"'"'s 1730, was 1730, measures 1; measured now: 700 mAh out since full, to 49% at rest' \
	       > "$D/bin/dmesg"
	printf '#!/bin/sh\nexit 0\n' > "$D/card/ZyperOS/diatom"
	chmod +x "$D"/bin/* "$D/card/ZyperOS/diatom"
}

# The launcher: $1 is what it does, "stop" (at once, an error) or "off" (a
# power-off asked for)
launcher() {
	if [ "$1" = off ]; then
		printf '#!/bin/sh\n[ "$1" = --kernel-follow ] && exit 0\necho "the launcher runs"\n: > "%s/tmp/zyperos_poweroff"\nexit 0\n' "$D" > "$D/card/ZyperOS/zyperos.elf"
	else
		printf '#!/bin/sh\n[ "$1" = --kernel-follow ] && exit 0\necho "the launcher stops"\nexit 1\n' > "$D/card/ZyperOS/zyperos.elf"
	fi
	chmod +x "$D/card/ZyperOS/zyperos.elf"
}

run() {
	rm -f "$D/calls"
	PATH="$D/bin:$PATH" sh "$D/card/ZyperOS/launch.sh" < /dev/null > "$D/out" 2>&1
	LOG=$D/card/.userdata/$dev/logs/zyperos.log
}

# every handheld in config/handhelds with an image of its own, each with its
# sd/<id>/device.sh (one another's image carries starts on that image's card)
for dev in $(python3 tools/handhelds.py images); do
	prepare || continue
	U=$D/card/.userdata/$dev
	printf "WIFI='1\nBLU\001\377'\"\`)(" > "$U/boot.env"
	launcher stop
	run
	grep -q 'the launcher stops' "$LOG" 2>/dev/null ||
		fail "the launcher never ran with a broken boot.env: $(tail -n 3 "$D/out")"
	[ "$(grep -c 'the launcher stops' "$LOG" 2>/dev/null)" = 5 ] ||
		fail "the launcher ran $(grep -c 'the launcher stops' "$LOG" 2>/dev/null) times, not 5"
	[ ! -f "$D/card/ZyperOS/launch.sh" ] && [ -f "$D/card/ZyperOS/launch.sh.failed" ] ||
		fail "launch.sh was not set aside after five fast stops"
	[ -f "$U/start-failed" ] || fail "no start-failed marker"
	grep -q 'copies ZyperOS onto the card again' "$LOG" || fail "the log does not say a copy comes"
	grep -q poweroff "$D/calls" 2>/dev/null || fail "no power-off after five fast stops"
	# The battery's line, copied in the background: a moment for it
	if [ "$dev" = pixel2 ]; then
		i=0
		while [ $i -lt 20 ] && ! grep -q '^kernel: battery at start: ' "$LOG"; do
			sleep 0.1
			i=$((i + 1))
		done
		[ "$(grep -c '^kernel: battery at start: 49% from the voltage; off 120 min, on 0x80, sampled 3815 mV at -250 mA, at rest 3843 mV (49%), counter 85%$' "$LOG")" = 1 ] ||
			fail "the start's log has not the kernel's battery line once: $(grep battery "$LOG")"
		[ "$(grep -c "^kernel: battery at start: full charge 1565 mAh of the design's 1730, was 1730, measures 1; measured now: 700 mAh out since full, to 49% at rest$" "$LOG")" = 1 ] ||
			fail "the start's log has not the kernel's full charge line once: $(grep battery "$LOG")"
	fi

	# The next start's copy, as zyperos.init makes it: launch.sh back
	cp "$D/seed/ZyperOS/launch.sh" "$D/card/ZyperOS/launch.sh"
	run
	[ -f "$D/card/ZyperOS/launch.sh" ] || fail "launch.sh set aside a second time"
	grep -q 'after a fresh copy too; left as it is' "$LOG" || fail "the second time is not said"
	grep -q poweroff "$D/calls" 2>/dev/null || fail "no power-off the second time"

	launcher off
	run
	[ ! -f "$U/start-failed" ] || fail "a power-off asked for left the marker"

	# device.sh gone: launch.sh set aside for the next start's copy, and off,
	# with the launcher never started
	rm -f "$D/card/ZyperOS/device.sh" "$D/card/ZyperOS/launch.sh.failed" "$LOG"
	launcher stop
	run
	[ ! -f "$D/card/ZyperOS/launch.sh" ] && [ -f "$D/card/ZyperOS/launch.sh.failed" ] ||
		fail "launch.sh was not set aside with no device.sh: $(tail -n 3 "$D/out")"
	grep -q 'the next start copies ZyperOS' "$D/kmsg" 2> /dev/null ||
		fail "the kernel's log does not say a copy comes with no device.sh"
	grep -q poweroff "$D/calls" 2>/dev/null || fail "no power-off with no device.sh"
	! grep -q 'the launcher stops' "$LOG" 2>/dev/null ||
		fail "the launcher ran with no device.sh"
	[ "$fails" = 0 ] && echo "ok $dev: a junk boot.env read as off, five fast stops or no device.sh set launch.sh aside once"

	# A fresh install's first start: your PICO-8, which ZyperOS Installer
	# left in the boot partition's pico8/, copied into Bios/PICO-8. The boot
	# partition is a folder here: the Pixel 2 mounts it (mount, stubbed,
	# copies the folder to the mount point), the Brick has it at /boot, and
	# so has the Smart Pro, whose device.sh is the Brick's, and every
	# device.sh that says it has it there (the Smart Pro S's)
	prepare || continue
	U=$D/card/.userdata/$dev
	rm -rf "$U"
	mkdir -p "$D/bootfs/pico8"
	printf '# the installer\nhidden=N64,DC\n' > "$D/bootfs/zyperos-home.txt"
	printf 'program' > "$D/bootfs/pico8/pico8_64"
	printf 'data' > "$D/bootfs/pico8/pico8.dat"
	echo 0.2.7 > "$D/bootfs/pico8/version.txt"
	# debugfs (the R36S's jack log, sd/r36s/device.sh) is no read of the
	# boot partition: said apart, and nothing copied into it
	printf '#!/bin/sh\ncase " $* " in *" -t debugfs "*) echo "mount debugfs" >> "%s/calls"; exit 0 ;; esac\nfor a; do m=$a; done\necho mount >> "%s/calls"\ncp -R "%s/bootfs/." "$m/"\n' "$D" "$D" "$D" > "$D/bin/mount"
	printf '#!/bin/sh\nfor a; do m=$a; done\necho umount >> "%s/calls"\nrm -rf "$m/"*\n' "$D" > "$D/bin/umount"
	chmod +x "$D/bin/mount" "$D/bin/umount"
	if grep -q '\[ -d /boot \] && BOOT_DIR=/boot' "$D/card/ZyperOS/device.sh"; then
		sed "s#\[ -d /boot \] \&\& BOOT_DIR=/boot#[ -d $D/bootfs ] \&\& BOOT_DIR=$D/bootfs#" \
			"$D/card/ZyperOS/device.sh" > "$D/device.sh" && mv "$D/device.sh" "$D/card/ZyperOS/device.sh"
	elif [ "$dev" = brick ] || [ "$dev" = smartpro ]; then
		fail "device.sh no longer has its /boot"
	fi
	launcher off
	run
	[ "$(cat "$D/card/Bios/PICO-8/pico8_64" 2> /dev/null)" = program ] &&
		[ "$(cat "$D/card/Bios/PICO-8/pico8.dat" 2> /dev/null)" = data ] &&
		[ "$(cat "$D/card/Bios/PICO-8/version.txt" 2> /dev/null)" = 0.2.7 ] ||
		fail "the first start did not copy PICO-8 into Bios/PICO-8: $(tail -n 3 "$D/out")"
	[ -x "$D/card/Bios/PICO-8/pico8_64" ] || fail "pico8_64 was copied not runnable"
	grep -q 'pico8: your PICO-8 copied from the boot partition into Bios/PICO-8' "$LOG" ||
		fail "the log does not say PICO-8 was copied"
	[ "$(cat "$U/home-setup.txt" 2> /dev/null)" = "$(printf '# the installer\nhidden=N64,DC')" ] ||
		fail "the first start did not copy zyperos-home.txt for the launcher: $(tail -n 3 "$D/out")"
	grep -q "home: the installer's Home Systems copied for the launcher" "$LOG" ||
		fail "the log does not say the home's systems were copied"
	if [ "$dev" = pixel2 ]; then
		grep -q umount "$D/calls" 2> /dev/null || fail "the boot partition was not let go of"
	fi
	# Any later start, the boot partition never read again
	printf 'newer' > "$D/bootfs/pico8/pico8_64"
	rm -f "$D/card/Bios/PICO-8/pico8_64" "$U/home-setup.txt"
	run
	[ ! -f "$D/card/Bios/PICO-8/pico8_64" ] && [ ! -f "$U/home-setup.txt" ] &&
		! grep -q -x mount "$D/calls" 2> /dev/null ||
		fail "a start after the first read the boot partition"
	# A first start with no PICO-8 in the boot partition: nothing made; and
	# with no zyperos-home.txt, no copy of it
	rm -rf "$U" "$D/bootfs/pico8" "$D/card/Bios/PICO-8" "$D/bootfs/zyperos-home.txt"
	run
	[ ! -d "$D/card/Bios/PICO-8" ] || fail "a first start with no PICO-8 made Bios/PICO-8"
	[ ! -f "$U/home-setup.txt" ] || fail "a first start with no zyperos-home.txt made home-setup.txt"
	rm -rf "$D/bootfs"
	[ "$fails" = 0 ] && echo "ok $dev: a fresh install's PICO-8 and home's systems copied from the boot partition at the first start only"

	# Wi-Fi left on and its radio not coming up at boot, on the handhelds
	# whose device.sh starts it as the splash ends: the log says so, and then
	# what the Wi-Fi script said on its standard error, its why (the
	# Brick's names the chip driver's kernel lines and its firmware files),
	# never what it said on its standard output
	if [ "$dev" = brick ] || [ "$dev" = smartpro ]; then
		prepare || continue
		U=$D/card/.userdata/$dev
		edit "sd/$dev/device.sh" > "$D/card/ZyperOS/device.sh"
		echo "WIFI=1" > "$U/boot.env"
		cat > "$D/wpa_supplicant" << 'EOF'
#!/bin/sh
[ "$1" = start ] || exit 0
echo "Successfully initialized wpa_supplicant"
echo "insmod: can't insert '/usr/lib/brick/xr829_wlan.ko': Connection timed out" >&2
echo "kernel: [   42.300000] [SBUS] sdio probe timeout!" >&2
echo "wifi: the chip's fw_xr829.bin is damaged on the card" >&2
exit 1
EOF
		chmod +x "$D/wpa_supplicant"
		launcher off
		run
		# The radios come up in the background: a moment for them
		i=0
		while [ $i -lt 30 ] && ! grep -q "^wifi: the chip's fw_xr829.bin is damaged on the card$" "$LOG" 2> /dev/null; do
			sleep 0.1
			i=$((i + 1))
		done
		down=$(grep -n '^wifi: the radio did not come up$' "$LOG" | cut -d: -f1)
		why=$(grep -nF "insmod: can't insert '/usr/lib/brick/xr829_wlan.ko': Connection timed out" "$LOG" | cut -d: -f1)
		[ -n "$down" ] && [ -n "$why" ] && [ "$why" -gt "$down" ] &&
			grep -qxF 'kernel: [   42.300000] [SBUS] sdio probe timeout!' "$LOG" &&
			grep -qx "wifi: the chip's fw_xr829.bin is damaged on the card" "$LOG" &&
			! grep -q 'Successfully initialized' "$LOG" &&
			echo "ok $dev: Wi-Fi not up at boot: the log says so, then the script's why" ||
			fail "Wi-Fi not up at boot: the log's wifi lines '$(grep -i 'wifi\|kernel\|insmod\|Success' "$LOG" 2> /dev/null)'"
	fi

	# The times below: launch.sh's own wait for a word is 60 s, and a busy
	# computer took 29 s for what takes 2
	# A launcher there before launch.sh: a second in, it asks for a power-off
	# and ends, and the program that started it says so in early.end
	for shown in 1 0; do
		prepare || continue 2
		launcher stop
		E=$D/early/early
		mkdir "$E.own"
		mkfifo "$E.end"
		[ $shown = 0 ] || : > "$E.shown"
		(
			sh -c 'sleep 1; : > "$1"' early "$D/tmp/zyperos_poweroff" &
			echo $! > "$E.pid"
			mkdir "$E.over"
			wait
			echo 1 <> "$E.end" 1>&0
		) &
		t=$(date +%s)
		rm -f "$D/calls"
		PATH="$D/bin:$PATH" sh -c 'echo $$ > "$1"; exec sh "$2"' run "$D/number" "$D/card/ZyperOS/launch.sh" < /dev/null > "$D/out" 2>&1
		t=$(($(date +%s) - t))
		LOG=$D/card/.userdata/$dev/logs/zyperos.log
		wait
		! grep -q 'the launcher stops' "$LOG" || fail "a second launcher beside the first program's (home shown: $shown)"
		[ "$(cat "$E.done" 2> /dev/null)" = "$(cat "$D/number")" ] || fail "launch.sh left '$(cat "$E.done" 2> /dev/null)' as its number, not $(cat "$D/number")"
		grep -q poweroff "$D/calls" 2> /dev/null || fail "no power-off after the first program's launcher (home shown: $shown)"
		[ $t -le 45 ] || fail "launch.sh went on $t s after a launcher that ended in 1 s (home shown: $shown)"
	done
	# One that has ended before launch.sh comes to it: what it asked for is
	# served, and with nothing asked the next launcher starts at once
	for asked in poweroff nothing; do
		prepare || continue 2
		launcher off
		E=$D/early/early
		mkdir "$E.own" "$E.over"
		mkfifo "$E.end"
		sh -c 'exit 0' &
		echo $! > "$E.pid"
		wait
		[ $asked = nothing ] || : > "$D/tmp/zyperos_poweroff"
		t=$(date +%s)
		run
		t=$(($(date +%s) - t))
		LOG=$D/card/.userdata/$dev/logs/zyperos.log
		n=$(grep -c 'the launcher runs' "$LOG")
		[ $asked = nothing ] && want=1 || want=0
		[ "$n" = $want ] || fail "after a launcher that had ended by then ($asked asked): $n started, not $want"
		grep -q poweroff "$D/calls" 2> /dev/null || fail "after a launcher that had ended by then ($asked asked): no power-off"
		[ $t -le 45 ] || fail "after a launcher that had ended by then ($asked asked): $t s"
	done
	[ "$fails" = 0 ] && echo "ok $dev: a launcher that was there first is waited for, and only that long"
done
[ "$fails" = 0 ] || exit 1
