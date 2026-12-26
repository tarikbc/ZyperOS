#@ skips: mac
CHECKS += check-diatom-ports
#| each Diatom port's power ceilings, On-Screen Stats zones and sound controls are its own device's
#| (`tools/diatom-ports-check.py`): `port/pixel2.c`, `r36s.c` and `rg35xxsp.c` preprocessed with
#| the device build's headers, their joined string literals read: the GPU's devfreq node and its
#| steps, the DDR ceiling file, the thermal zones, the codec's volume control and route. Linux
#| only (EGL, GLES, GBM and libdrm's headers); it says it skipped elsewhere

check-diatom-ports:
	@if [ "$$(uname -s)" != Linux ]; then echo "skipped: Diatom's ports preprocess against Linux's EGL, GBM and libdrm headers"; exit 0; fi; \
	python3 tools/diatom-ports-check.py "$(CC)" "-std=gnu11 -D_GNU_SOURCE -Idiatom/include -Idiatom/src -Idiatom/vendor/rcheevos/include -Idiatom/vendor/lz4 $$(pkg-config --cflags sdl2 egl glesv2 gbm libdrm)"
