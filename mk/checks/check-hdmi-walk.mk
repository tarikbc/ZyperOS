CHECKS += check-hdmi-walk
#| a hotplug in the real launcher in desk mode, including MP4's Library, a song's lyrics,
#| Now Playing, video, Album (its page, a picture, the slideshow, its shortcuts, Immich), the lock, charging, System Update and File Transfer: each requests the display handover, charging is restored
check-hdmi-walk: native transfer-walk-launcher
	@python3 tools/hdmi-walk-check.py
