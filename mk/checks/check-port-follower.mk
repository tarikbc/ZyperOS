CHECKS += check-port-follower
#@ skips: mac
#| The kernel's log goes on past a port with the in-game menu, and the menu still ends with
#| portkeys: launch.sh's run_port with stand-ins (killall's ends by name, as busybox's does), a port
#| with the menu's tag and one without, the follower started at the session's start
#| (`zyperos.elf --kernel-follow`) the same process, never TERMed, when the launcher is back after
#| each (run_port's `killall -TERM zyperos.elf` ended it before, so the log had no kernel lines from
#| the first such port on); `tools/portkeys.c`'s own `menu_spawn`, compiled, its menu TERMed once
#| the portkeys that started it is gone without waiting for it (PR_SET_PDEATHSIG); and no script on
#| the card (sd/) ends zyperos.elf by its name. Linux only for the first two (/proc, prctl); elsewhere
#| the name check alone, and `PORT_FOLLOWER_DOCKER=1` runs it all in tools/p8fx-gl.Dockerfile's
#| Ubuntu 24.04
