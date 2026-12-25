	# Here only when nothing started: a file of the slot did not load, or
	# booti refused what did (a kernel that is none, a device tree an overlay
	# could not go on). U-Boot would end at its prompt, which feeds the
	# watchdog: on and dark until the player held POWER (Board 383).
	echo "boot: slot ${slot} did not start (${zy_turn})"
	if test "${zy_turn}" = "again"; then
		if test "${slot}" = "a"; then
			setenv zy_over b
			setenv zy_over_has ${b}
		else
			setenv zy_over a
			setenv zy_over_has ${a}
		fi
		# The other slot, as the third start of a trial takes it (bootstate.cmd):
		# fell= names this one, for the launcher to say and to forget. Not when
		# it holds no system, nor when this start is on a slot the last one
		# already fell back to (fell= is there until the launcher took it):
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
			env export -t ${zy_state} slot trial try fell a b
			fatwrite ${devtype} ${devnum}:${distro_bootpart} ${zy_state} /bootstate.txt ${filesize}
		fi
	fi
done
echo "boot: neither system starts: off"
run zy_off
