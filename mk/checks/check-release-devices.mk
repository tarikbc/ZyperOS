CHECKS += check-release-devices
#@ handhelds
#| the devices a release carries (`config/devices`, `tools/release-devices.sh`): the release notes'
#| `Tested on <id>: <who, on what>` lines read on sample notes (every device tested passes; a
#| device missing, a misspelled or unlisted id, or a Tested line in another form fails) and sample
#| lists; each listed device with its `src/device/<id>_profile.c` and its
#| `res/update/min-system-<id>`, which `tools/update-pack.py` puts in that device's lists, and no lower than
#| the system whose parts the folder counts on with no way round (the Brick's and the Smart Pro's: 1.1.2-rc.2, for
#| the USB cable's link and LED Lights)
