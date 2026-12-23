CHECKS += check-hdmi-walk
#| a hotplug in the real launcher in desk mode, including Now Playing, video, the lock, charging,
#| System Update and File Transfer: each requests the display handover, charging is restored
check-hdmi-walk: native
	@python3 tools/hdmi-walk-check.py
