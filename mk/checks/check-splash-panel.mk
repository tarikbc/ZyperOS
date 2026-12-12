CHECKS += check-splash-panel
#| plastron's splash plays the boot pictures of the mode the panel came up in: an image that runs a
#| handheld with another panel (`config/handhelds`: the R36S's card on an R36S Plus or an R46H) carries that
#| panel's frames and first start pictures in a folder named for its size (`package/splash/r36s/720x720`, `1024x768`),
#| listed in its board's `BR2_PACKAGE_SPLASH_PANELS`, each frame that size and each first start inside
#| it, and its slow start's lines (`package/splash/slow/720x720`, `1024x768`, in its folder's `slow/`); `src/paneldir.h`
#| takes that folder for that mode and the top one for any other, Beard's where
#| the folder has them

check-splash-panel: build-native/splashpanel-check
	@./build-native/splashpanel-check
	@python3 tools/splashpanel-check.py

build-native/splashpanel-check: tools/splashpanel-check.c plastron/buildroot/package/splash/src/paneldir.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g -o $@ tools/splashpanel-check.c
