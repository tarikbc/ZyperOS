CHECKS += check-pkfb
#| the in-game menu over a port on a framebuffer panel (`tools/pkfb.h`, the Brick's fb0): the page the pan
#| shows is the frame kept, whatever padding ends each row; a pan mid-page or past the last page keeps nothing;
#| the still is the launcher's (`src/portmenu.h`: ZPST, width, height, rows packed) and none for pixels in
#| another form; the frame put back fills every page, page 0 (the menu's closing flip) included
