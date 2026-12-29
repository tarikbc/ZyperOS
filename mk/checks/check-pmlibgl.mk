CHECKS += check-pmlibgl
#| what a port that draws with desktop OpenGL gets (`res/portmaster/libgl_ZyperOS.txt`), run in bash in a
#| port's folder with each handheld's own facts (`sd/<image>/portmaster.txt`): a port on its list gets
#| the driver's OpenGL where the handheld has it (`PM_DESKTOP_GL`, held to the images on Mesa) and
#| gl4es elsewhere, and gl4es too on a system without `libOpenGL.so.0` (a new folder over a system from
#| before 1.1.2-rc.3), any other port gets gl4es everywhere, and the port's own `libs` folder comes either
#| way; and gl4es is told not to try the GPU (`LIBGL_NOTEST`) on the Smart Pro S alone, whose driver has
#| no default EGL display; the 1.1.2 file, gl4es for every port, fails on the first

check-pmlibgl:
	@sh tools/pmlibgl-check.sh
