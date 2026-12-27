#!/bin/sh
# The Pixel 2's Wi-Fi watcher (plastron's px2 /usr/lib/zyperos/wifi-watch)
# against a stand-in wpa_cli and log, with its times cut to seconds: the
# signal lines, the line when the link drops, and the one retry after a drop
# that cut a handshake, never more, and never for a network that has not
# joined.
#
# The device's shell is busybox 1.37's ash, and the watcher waits on its log
# with `read -t`, which ash and bash have and POSIX does not: Ubuntu's sh is
# dash, which stops at it ("read: Illegal option -t"). So the watcher runs
# under busybox's ash where there is one (CI's Ubuntu installs it), else the
# first of sh and bash whose read takes -t (a Mac's sh is bash).
set -u
WATCH=plastron/buildroot/board/px2/rootfs-overlay/usr/lib/zyperos/wifi-watch
if command -v busybox > /dev/null 2>&1 && echo | busybox sh -c 'read -r -t 1 x' 2> /dev/null; then
	WSH="busybox sh"
elif echo | sh -c 'read -r -t 1 x' 2> /dev/null; then
	WSH=sh
elif command -v bash > /dev/null 2>&1; then
	WSH=bash
else
	echo "wifi-watch: FAIL no shell here whose read takes -t (busybox's ash, or bash)"
	exit 1
fi
T=$(mktemp -d "${TMPDIR:-/tmp}/wifi-watch-check.XXXXXX")
fails=0
pid=

cleanup() {
	[ -n "$pid" ] && kill "$pid" 2> /dev/null
	rm -rf "$T"
}
trap cleanup EXIT

ok() { echo "  ok   $1"; }
# Every wait ends at what it waits for. One that ends without it is a red row,
# so it goes on for a minute, longer than a busy computer stalls; after a first
# red row they are short
tries=600
bad() { echo "  FAIL $1"; fails=$((fails + 1)); tries=40; }

# The stand-in: signal_poll answers what $T/signal holds and pktcnt_poll what
# $T/pktcnt does; anything else is written to $T/cli.log, one call a line. Each
# question for the signal is a line in $T/asked
cat > "$T/wpa_cli" << EOF
#!/bin/sh
shift 2
if [ "\$1" = signal_poll ]; then
	echo >> "$T/asked"
	cat "$T/signal"
elif [ "\$1" = pktcnt_poll ]; then
	cat "$T/pktcnt"
else
	echo "\$*" >> "$T/cli.log"
	echo OK
fi
EOF
chmod +x "$T/wpa_cli"
: > "$T/wifi.log"
: > "$T/cli.log"
: > "$T/asked"
# The watcher's clock stands still between two ticks, so how busy the computer
# is changes nothing: it looks at the signal once a tick (LOOK=1), and once at a
# join, and EVERY is 4 ticks. It does one thing at a time: a look is over, with
# the line it wrote, once the next one asks
mkdir "$T/bin"
printf '#!/bin/sh\ncat "%s"\n' "$T/clock" > "$T/bin/date"
# The log is empty as the watcher starts: read from its first line, not from
# where it ends once a slow tail has opened it, or the first join could be lost
printf '#!/bin/sh\n[ "$1 $2 $3" = "-n 0 -F" ] && exec %s -n +1 -F "$4"\necho "tail: other words: $*" >&2\n' "$(command -v tail)" > "$T/bin/tail"
chmod +x "$T/bin/date" "$T/bin/tail"
clock=1000
echo $clock > "$T/clock"
asked() { grep -c '' "$T/asked"; }
wait_asked() {
	i=0
	while [ "$(asked)" -lt "$1" ] && [ $i -lt $tries ]; do sleep 0.1; i=$((i + 1)); done
	[ "$(asked)" -ge "$1" ] || bad "the watcher did not ask for the signal"
}
# $1 ticks at once: one look, begun when this returns
tick() {
	next=$(($(asked) + 1))
	clock=$((clock + $1))
	echo $clock > "$T/clock.new" && mv "$T/clock.new" "$T/clock"
	wait_asked $next
}
join() {
	next=$(($(asked) + 1))
	say "CTRL-EVENT-CONNECTED - Connection to aa:bb:cc:dd:ee:ff completed [id=0 id_str=]"
	wait_asked $next
}
signal() { printf 'RSSI=%s\nLINKSPEED=72\nNOISE=9999\nFREQUENCY=2442\n' "$1" > "$T/signal"; }
# The packets so far: sent, received (the interface's own counts, as
# /sys/class/net has them) and failed. RXGOOD counts the router's beacons
# too, so it goes up on a link that brings nothing
STATS=$T/net/wlan0/statistics
mkdir -p "$STATS"
packets() {
	echo "$1" > "$STATS/tx_packets"
	echo "$2" > "$STATS/rx_packets"
	printf 'TXGOOD=%s\nTXBAD=%s\nRXGOOD=%s\n' "$1" "$3" "$(($2 + 100000 + $1))" > "$T/pktcnt"
}
# The controller that the radio hangs on: $1 the device under $T/sys, $2 the
# controller's own interrupt as the device tree has it (three cells)
MMC=soc/4021000.mmc USB=ff300000.usb
hangs_on() {
	rm -f "$T/net/wlan0/device"
	mkdir -p "$T/sys/$1"
	ln -s "$T/sys/$1" "$T/net/wlan0/device"
}
# $1 the node's folder, $2 the interrupt's number there: no private one, level high
node() {
	mkdir -p "$T/sys/$1/of_node"
	printf "\\000\\000\\000\\000\\000\\000\\000\\$(printf %03o "$2")\\000\\000\\000\\004" > "$T/sys/$1/of_node/interrupts"
}
# /proc/interrupts, $1 so far of the radio's controller on the second processor.
# Its name is no help: this chip has three of them
irqs() {
	cat > "$T/interrupts.new" << EOF
           CPU0       CPU1
 25:       9000          0     GICv2  67 Level     sunxi-mmc
 26:        100 $1     GICv2  68 Level     sunxi-mmc
 27:       7000          0     GICv2  70 Level     sunxi-mmc
 28:         50          0  sunxi_pio_edge  68 Edge      a button
 29:       $1          5     GICv2  94 Level     ff300000.usb, dwc2_hsotg:usb1
Err:          0
EOF
	mv "$T/interrupts.new" "$T/interrupts"
}
say() { printf '%s.000000: wlan0: %s\n' "$(date +%s)" "$1" >> "$T/wifi.log"; }

# Wait for $1 lines matching $2 in the log
lines() { grep -c -- "$1" "$T/wifi.log"; }
wait_lines() {
	i=0
	while [ "$(lines "$2")" -lt "$1" ] && [ $i -lt $tries ]; do
		sleep 0.1
		i=$((i + 1))
	done
	[ "$(lines "$2")" -ge "$1" ]
}
calls() { grep -c -- "$1" "$T/cli.log"; }

signal -60
packets 1000 2000 5
irqs 400
# On a card's controller, whose radio has a wake line of its own in the tree
node $MMC 36
node $MMC/mmc_host/mmc1/mmc1:0001/mmc1:0001:1 35
hangs_on $MMC/mmc_host/mmc1/mmc1:0001/mmc1:0001:1
# shellcheck disable=SC2086
WIFI_LOG="$T/wifi.log" WPA_CLI="$T/wpa_cli" WIFI_FIFO="$T/fifo" WIFI_NET="$T/net" WIFI_IRQS="$T/interrupts" LOOK=1 EVERY=4 JUMP=8 \
	PATH="$T/bin:$PATH" $WSH "$WATCH" < /dev/null > "$T/out" 2>&1 &
pid=$!

echo "wifi-watch: under $WSH"
# Not joined yet: no signal line, though the signal answers
wait_asked 1
tick 1
tick 1
[ "$(lines 'zyperos: signal')" -eq 0 ] && ok "no signal line before a join" || bad "a signal line before any join"

join
wait_lines 1 'zyperos: signal -60 dBm, 72 Mbps, 2442 MHz' \
	&& ok "a signal line soon after the join" || bad "no signal line after the join"
[ "$(lines 'MHz$')" -eq 1 ] && ok "the first one after a join counts no packets" || bad "packets counted from before the join"

packets 1040 2035 7
irqs 90400
signal -75
tick 1
wait_lines 1 'zyperos: signal -75 dBm' && ok "a jump of 15 dB is told at once" || bad "the jump was not told"
[ "$(lines 'signal -75 dBm, 72 Mbps, 2442 MHz; since the last line 40 packets sent, 35 received, 2 failed, 90000 bus interrupts$')" -eq 1 ] \
	&& ok "with the packets and the bus's interrupts since the last line" || bad "not the packets and interrupts since the last line"
packets 1052 2035 7

# Two looks are over once the third asks, and the fourth is EVERY after the line
signal -77
tick 1
tick 1
tick 1
[ "$(lines 'zyperos: signal -77')" -eq 0 ] && ok "2 dB is not a jump" || bad "a 2 dB move was told before EVERY"
tick 1
wait_lines 1 "^$clock.000000: zyperos: signal -77 dBm" && ok "a line again after EVERY" || bad "no line after EVERY"
[ "$(lines 'signal -77 dBm, .*; since the last line 12 packets sent, 0 received, 0 failed, 0 bus interrupts$')" -eq 1 ] \
	&& ok "a link that hears the router and gets no answer: 0 received" || bad "a link with no answer was not told"

say "CTRL-EVENT-DISCONNECTED bssid=aa:bb:cc:dd:ee:ff reason=0"
wait_lines 1 'zyperos: link lost; last look [0-9]* s before: -77 dBm, 72 Mbps' \
	&& ok "the drop says the last look" || bad "no line for the drop"

n=$(lines 'zyperos: signal')
tick 4
tick 1
[ "$(lines 'zyperos: signal')" -eq "$n" ] && ok "no signal lines while not joined" || bad "signal lines while not joined"

say 'CTRL-EVENT-SSID-TEMP-DISABLED id=0 ssid="Home reason=WRONG_KEY" auth_failures=1 duration=10 reason=WRONG_KEY'
wait_lines 1 'zyperos: network 0 joined with this password before' \
	&& ok "a cut handshake on a network that joined: tried again" || bad "the cut handshake was not tried again"
[ "$(calls '^disable_network 0$')" -eq 1 ] && [ "$(calls '^enable_network 0$')" -eq 1 ] \
	&& [ "$(sed -n 1p "$T/cli.log")" = "disable_network 0" ] \
	&& ok "disable_network, then enable_network" || bad "wrong calls: $(tr '\n' ';' < "$T/cli.log")"

say 'CTRL-EVENT-SSID-TEMP-DISABLED id=0 ssid="Home" auth_failures=2 duration=20 reason=WRONG_KEY'
sleep 1.5
[ "$(calls 'enable_network 0')" -eq 1 ] && ok "once per join: the second one waits" || bad "tried again twice without a join"

say 'CTRL-EVENT-SSID-TEMP-DISABLED id=3 ssid="Cafe" auth_failures=1 duration=10 reason=WRONG_KEY'
sleep 1.5
[ "$(calls 'network 3')" -eq 0 ] && ok "a network that never joined keeps its wait" || bad "a never-joined network was retried"

say 'CTRL-EVENT-SSID-TEMP-DISABLED id=0 ssid="Home" auth_failures=1 duration=10 reason=CONN_FAILED'
sleep 1.5
[ "$(calls 'enable_network 0')" -eq 1 ] && ok "another reason keeps its wait" || bad "a CONN_FAILED wait was cut"

join
wait_lines 2 'MHz$'
say 'CTRL-EVENT-SSID-TEMP-DISABLED id=0 ssid="Home" auth_failures=1 duration=10 reason=WRONG_KEY'
wait_lines 2 'zyperos: network 0 joined' && [ "$(calls 'enable_network 0')" -eq 2 ] \
	&& ok "a new join arms it again" || bad "not armed again after a join"
[ "$(lines 'MHz$')" -eq 2 ] && ok "and its first line counts no packets" || bad "packets counted over a new join"

# The adapter taken out and put in again counts from nothing, and a driver
# with no counts has the signal alone
packets 3 2 0
signal -50
tick 1
wait_lines 1 'signal -50 dBm, 72 Mbps, 2442 MHz$' && ok "counts begun again: none told" || bad "counts begun again were told"
packets 10 6 0
echo FAIL > "$T/pktcnt"
irqs 90450
signal -60
tick 1
wait_lines 1 'signal -60 dBm, .*; since the last line 7 packets sent, 4 received, 50 bus interrupts$' \
	&& ok "no count of the failed ones: the other two" || bad "no line without the failed ones"

# On USB, then where the tree names no interrupt
node $USB 62
hangs_on $USB/usb1/1-1/1-1:1.0
packets 20 10 0
irqs 90460
signal -50
tick 1
wait_lines 1 'since the last line 10 packets sent, 4 received$' \
	&& ok "another controller than at the last line: no interrupts told" || bad "two controllers' counts compared"
signal -60
packets 21 11 0
irqs 90500
tick 1
wait_lines 1 'since the last line 1 packets sent, 1 received, 0 failed, 40 bus interrupts$' \
	&& ok "an adapter on USB: its controller's" || bad "not the USB controller's interrupts"
signal -70
rm "$T/sys/$USB/of_node/interrupts"
packets 23 13 0
tick 1
wait_lines 1 'since the last line 2 packets sent, 2 received, 0 failed$' \
	&& ok "no interrupt in the tree: the packets alone" || bad "no line without an interrupt"
rm -r "$T/net"
signal -50
tick 1
wait_lines 2 'signal -50 dBm, 72 Mbps, 2442 MHz$' && ok "no counts at all: the signal alone" || bad "no line without counts"

n=$(lines 'zyperos: signal')
signal -9999
join
tick 4
tick 1
[ "$(lines 'zyperos: signal')" -eq "$n" ] && ok "the drivers' -9999 is no signal" || bad "-9999 was told as a signal"

! grep 'zyperos:' "$T/wifi.log" | grep -q -i 'home\|cafe' && ok "no network name in its lines" || bad "a network name in its lines"

say "CTRL-EVENT-TERMINATING"
i=0
while kill -0 "$pid" 2> /dev/null && [ $i -lt $tries ]; do sleep 0.1; i=$((i + 1)); done
if kill -0 "$pid" 2> /dev/null; then bad "still running after the supplicant ended"; else ok "ends with the supplicant"; pid=; fi
[ ! -e "$T/fifo" ] && ok "its pipe is gone" || bad "its pipe is left"
[ ! -s "$T/out" ] && ok "nothing on its output" || bad "it printed: $(head -3 "$T/out")"

if [ $fails -gt 0 ]; then
	echo "wifi-watch: $fails check(s) failed"
	sed 's/^/  log: /' "$T/wifi.log" | tail -20
	exit 1
fi
echo "wifi-watch: every check passed"
