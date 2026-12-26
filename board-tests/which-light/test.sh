#!/bin/sh
# Which light is which, on the R36S clones. It turns on one light at a time
# and asks what you see. ZyperOS holds each light and lets it go after: this
# script writes no file and no pin itself.

# The lights, as the boards' stock files name them.
# The blue light is an LED where the kernel has it as one, else its bare line
blue=GPIO:0:0
[ -e /sys/class/leds/blue:status ] && blue=LED:blue:status
lights="LED:red:status $blue"
total=2
# The R36 Ultra has three more, for its RGB lights
case $(tr -d '\0' < /proc/device-tree/model) in
"R36S clone: R36 Ultra"*)
	lights="$lights GPIO:2:2 GPIO:2:1 GPIO:2:0"
	total=5 ;;
esac

# The question about light $1. Each has its key written out, so that Your
# Answers can say Not run for one that was not reached
question() {
	light=$1
	set -- "Which color is lit?" Red Blue Green "Another Color" Nothing
	case $light in
	LED:red:status) ask light-1 "$@" ;;
	LED:blue:status | GPIO:0:0) ask light-2 "$@" ;;
	GPIO:2:2) ask light-3 "$@" ;;
	GPIO:2:1) ask light-4 "$@" ;;
	GPIO:2:0) ask light-5 "$@" ;;
	esac
}

run_test() {
	# Dark first, so the light asked about is the only one lit. One that is
	# not free is said at its turn
	for l in $lights; do
		line_off "$l"
	done
	n=0
	for l in $lights; do
		n=$((n + 1))
		# For the log: which light each answer is about
		note "light-$n is $l"
		# Round again when the player asks to see the light again
		while :; do
			line_on "$l"
			# 4: the light is not there, or something else uses it
			if [ $? = 4 ]; then
				note "light-$n, $l: not free"
				break
			fi
			step $n $total "Look at the lights on your handheld."
			sleep 1.4
			question "$l"
			answered=$?
			if ! line_off "$l"; then
				note "light-$n, $l: still lit, so the answers after it do not count"
				exit 1
			fi
			# 3: again
			[ $answered = 3 ] || break
		done
	done
}

case $1 in
test) run_test ;;
# However the test ended: every light let go
undo) lines_release ;;
esac
