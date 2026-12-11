CHECKS += check-canvasfit
#| the launcher's canvas on a panel (src/canvasfit.h) as the launcher, its copy onto the panel
#| (src/device/pixel2.c), Diatom and portkeys take it: each handheld's canvas from its profile the
#| one its panel makes, a unit the pixels it always was (0.625 on the Pixel 2 and the R36S, 1 on the
#| Brick, 0.9375 on the Smart Pro), the R36S Plus's 720x720 panel its 1024x1024 canvas whole at
#| 0.703, a canvas of another shape at its own shape in the middle, and none of those programs
#| with a panel size or scale of its own (the 640x480 box, 0.625, a width over 1024)
