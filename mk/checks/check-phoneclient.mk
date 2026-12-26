CHECKS += check-phoneclient
#| The phone's DHCP client (src/phoneclient.c), on stand-ins for `/proc`, `/sys/class/net` and
#| udhcpc: one client for each plug, asked again none; a quick replug (the same name, another
#| index) ends the one before and starts its own; a pid file whose number is another program's by
#| now starts one and ends nothing; the phone gone, its client ended and its name server asked out,
#| Wi-Fi's left; a route over a phone that shares no more does not count, its name server goes with
#| the link and the lease is asked for again when the link is back; and an interface that did not
#| get the phone's name is not used

check-phoneclient:
	@mkdir -p build-native && $(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) \
		-DPHONECLIENT_RUN='"run"' -DPHONECLIENT_PROC='"proc"' -DPHONECLIENT_NET='"net"' \
		-DPHONECLIENT_RESOLV='"resolv.conf"' -DPHONECLIENT_DHCP='"./udhcpc"' \
		-o build-native/phoneclient-check tools/phoneclient-check.c src/phoneclient.c src/phonelink.c src/rmtree.c && \
		build-native/phoneclient-check
