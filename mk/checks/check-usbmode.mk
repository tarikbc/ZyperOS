CHECKS += check-usbmode
#| MENU > USB File Transfer asks Web Portal or Flash Drive first only when Flash Drive can take the
#| card (DESIGN.md 11.18, src/usbport.h's usbport_drive_ask): the real launcher in desk mode's dummy
#| window as the Pixel 2, with desk mode's stand-in cable and a stand-in /etc/zyperos/system. A
#| computer on the cable with usbdrive in the image: A on the row closes the menu and the question is
#| up over the shelf, the row's name its heading, the cursor on Web Portal, Down on Flash Drive and
#| round again, B to the shelf with nothing opened, asked again on the next A, and Web Portal opening
#| File Transfer over the cable; a computer with no usbdrive in the image, a charger and nothing on
#| the port: A opens File Transfer at once and asks nothing, as before. And as the R36S, and as the
#| R36S Plus, the R36H and the R46H its image carries (the same board and port), whose port is a host until
#| File Transfer holds it (src/usbport.h's usbport_xfer_ask), with a stand-in usbrole and
#| computer beside it: the row opens File Transfer, which holds the port and asks nothing until the
#| computer configures the link, then the same question in its way in's place; Web Portal brings the
#| way in back and is not asked again, B lets the port go, the link going takes the question down and
#| its return asks again, B on it closes File Transfer, and Flash Drive goes the tile's way
#| (usb_drive). Every wait is for an event (tools/deskwalk.py: desk's `state`, a line of the
#| launcher's log)

# The question as first written showed on every A on the row, a charger on
# the cable or none, and with no usbdrive in the image; and the R36S had a Y
# key for Flash Drive in its place, with no Web Portal to choose
check-usbmode: native
	@python3 tools/usbmode-check.py
