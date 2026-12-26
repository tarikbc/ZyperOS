#@ skips: mac
CHECKS += check-gpu-upright
#@ slots: 1 if UPRIGHT_DOCKER
#@ handhelds
#| every picture Diatom's GPU ports draw, the right way up on the panel, on every handheld in
#| config/handhelds whose profile has Diatom draw on the GPU (`.gpu_shaders`; one with no half in
#| the check fails): the shared presenting code (`diatom/port/gles_*.h`) built as each port builds
#| it (`diatom/test/upright_test.c`, each port's `PRESENT_TOP_DOWN` read from its own file) and run
#| on Mesa's llvmpipe with no display, each frame read back as that device's display reads it: the
#| TrimUI Brick's page of fb0 (a texture under a framebuffer object, as `pages_start` makes it) from
#| its first byte, the same at the TrimUI Smart Pro's 1280x720 (the Brick's port, on a panel wider
#| than 4:3), the GKD Pixel 2's window surface (a pbuffer) from its top row, its portrait panel
#| turned, and the R36S's and the BatleXP G350's (the Pixel 2's port) at their 640x480, not turned. A frame at Nearest the
#| picture to the pixel; at Sharp, Sharp-Shimmerless, CRT, CRT Curved, Scanlines, LCD Grid and LCD
#| No Backlight, and under 100%, its bright quarter top left; a DS frame's top screen at the top; a
#| GPU core's frame, drawn GL's way up and top down, to the pixel; the Border's quarters, a notice,
#| the level bar, On-Screen Stats and the low-battery disc each in its place and nowhere else, the
#| bar and the line at the launcher's scale (the height over 768: 0.9375 on the Smart Pro); a
#| capture of a frame and of a GPU core's frame the right way up. Without the Brick's
#| `PRESENT_TOP_DOWN` every one of them but the captures came out upside down on its pages (issue
#| #419). And the launcher's CRT Curved, drawn from a target texture as the Brick's `bend_tex` is
#| and bent with `sfx_draw_curved` (`tools/gpu-upright-bend.c`), on SDL's OpenGL ES 2 renderer, the
#| Brick's: its bright quarter stays top left. Linux only; elsewhere it says it skipped, and `make
#| check-gpu-upright UPRIGHT_DOCKER=1` runs it in `tools/p8fx-gl.Dockerfile`'s Ubuntu
