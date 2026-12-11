CHECKS += check-drivehold
#| the second card left held by a usbdrive that did not end is given back at the launcher's start
#| (src/usbdrive_screen.c usb_drive_start): the real launcher in desk mode with a stand-in for
#| cardslot's state file and FIFO; as the R36S with "held", "release" written once before the
#| home is up; every other state (mounted, ejected, unreadable, reading, absent) and no state file,
#| nothing written; as the Pixel 2 (one slot) with "held", nothing written; a launcher from before
#| writes nothing and fails
