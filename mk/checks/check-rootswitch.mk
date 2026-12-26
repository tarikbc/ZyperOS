#@ skips: mac
CHECKS += check-rootswitch
#| how the Brick's initramfs (plastron's `brick-rootswitch`) reads the kernel's line: the slot's
#| root partition the boot script names (`zyperos.root=`), the name lookup when there is none or it
#| is not a device, and a developer's `rootupdate=1` only as a word of its own; and that both boards'
#| `rootswitch.c` build, the Brick's with its defaults and the RG35XX SP's with the two defines its
#| package passes; and that root update's write on a slow stand-in card with a stand-in watchdog:
#| petted before every chunk written and read back (the longest stretch without a pet one chunk's,
#| not the copy's), each write on the card before it returns, and the magic close's V only once the
#| root is written and checked
