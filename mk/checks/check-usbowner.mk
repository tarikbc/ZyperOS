CHECKS += check-usbowner
#| only the link's owner writes the USB controller where the board gives it one (the TrimUI Brick, the
#| Smart Pro: plastron's usbrole with `LINK_GADGET`): the launcher's link (`src/gadget.c` with an owner,
#| `src/cablefresh.c`) with the Brick's settings on fake files asks every bind, unbind and fresh link
#| as a request `<verb> <plug> <id>` in the owner's `linkreq` and never writes the gadget's `UDC` file or
#| `soft_connect`, says each end at the owner's `done=<id>`, runs after_bind on a done bind, keeps the
#| retry rule after a failed one, never takes an answer from before it for its own, says a late job,
#| asks nothing with no owner, and makes File Transfer's fresh link a `reconnect` request; usbdrive's
#| binds (`gbind.c`) are asked and waited for, the `UDC` file never written, and written as before with
#| no owner (the Pixel 2); and plastron's Brick and Smart Pro (`tools/usbowner-board-check.sh`): no other
#| writer of the controller there, usbrole in both images with the Brick's defaults

check-usbowner: build-native/usbowner-check
	@./build-native/usbowner-check
	@sh tools/usbowner-board-check.sh

build-native/usbowner-check: tools/usbowner-check.c src/gadget.c src/gadget.h src/hwput.c src/hwput.h src/klog.c \
		src/cablefresh.c src/cablefresh.h src/linkowner.c src/linkowner.h src/linksteps.c \
		plastron/buildroot/package/usbdrive/src/gbind.c plastron/buildroot/package/usbdrive/src/gbind.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g -o $@ tools/usbowner-check.c src/gadget.c \
		src/hwput.c src/klog.c src/cablefresh.c src/linkowner.c src/linksteps.c \
		plastron/buildroot/package/usbdrive/src/gbind.c -lpthread
