# Diatom's RG35XX SP port (port/rg35xxsp.c): the Pixel 2's libraries and
# shared files, as the R36S's are (port/pixel2.mk), with the SP's keys and its
# display. Its gamma table is the CRTC's GAMMA_LUT, as theirs are
# (port/panelgamma.c); the rumble is the joypad's force feedback, as on the
# Pixel 2.
include port/pixel2.mk
