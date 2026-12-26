	# Here only when nothing started: a file of the slot did not load, or
	# booti refused what did (a kernel that is none, a device tree an overlay
	# could not go on). U-Boot would end at its prompt, which feeds the
	# watchdog: on and dark until the player held POWER (Board 383).
	echo "boot: slot ${slot} did not start (${zy_turn})"
	if test -z "${zy_files}"; then setenv zy_unread 1; fi
	if test "${zy_turn}" = "again"; then
		if test "${slot}" = "a"; then
			setenv zy_over b
			setenv zy_over_has ${b}
		else
			setenv zy_over a
			setenv zy_over_has ${a}
		fi
		# The other slot. Files that loaded and were refused, both times, are
		# damaged: it is taken as the third start of a trial takes it
		# (bootstate.cmd), and fell= names this one, for the launcher to say and
		# to forget. Files that did not load say only that the card did not read
		# them now, and the system in the other slot can be a much older one: it
		# is taken for this start only, with nothing written. The next start tries
		# this slot again, and one on trial is counted as ever.
		# zyperos.once=1 tells Linux of such a start: the card's ZyperOS folder
		# waits for the slot too (update/apply.sh, zyperos.init, src/shelf_draw.c).
		# It rides in zy_theme, which every board's kernel line carries.
		# Not when it holds no system, nor when this start is on a slot the last
		# one already fell back to (fell= is there until the launcher took it):
		# neither starts, and the handheld turns off.
		if test "${zy_over_has}" = "-" || test "${fell}" != "-"; then
			echo "boot: no other system to start: off"
			run zy_off
		else
			setenv fell ${slot}
			setenv slot ${zy_over}
			setenv trial 0
			setenv try 0
			if test "${slot}" = "b"; then setenv zy_part 4; else setenv zy_part 2; fi
			if test -n "${zy_unread}"; then
				echo "boot: slot ${fell} did not load: slot ${slot} for this start"
				setenv zy_theme "${zy_theme} zyperos.once=1"
			else
				env export -t ${zy_state} slot trial try fell a b
				fatwrite ${devtype} ${devnum}:${distro_bootpart} ${zy_state} /bootstate.txt ${filesize}
			fi
		fi
	fi
done
echo "boot: neither system starts: off"
run zy_off
