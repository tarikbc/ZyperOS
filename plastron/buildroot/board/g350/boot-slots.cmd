# SPDX-License-Identifier: GPL-3.0-or-later
# The BatleXP G350's boot.scr tail: board/zyperos/boot-slots.cmd with panel
# overlay application (zy_panel=, overlays/mipi-panel.dtbo, or
# zy_panel_default) and optional zy_audio= override.
# zy_files: as board/zyperos/boot-slots.cmd says
setenv zy_files
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /${slot}/Image; then setenv zy_files 1; fi
if test -n "${zy_dtb}"; then
	setenv zy_fdt ${fdt_addr_r}
	if load ${devtype} ${devnum}:${distro_bootpart} ${fdt_addr_r} /${slot}/${zy_dtb}; then
		echo "boot: slot ${slot}, ${zy_dtb}"
	else
		setenv zy_files
	fi
else
	setenv zy_fdt ${fdtcontroladdr}
fi
setenv zy_ovl_ok
if test -n "${zy_overlay}"; then
	if load ${devtype} ${devnum}:${distro_bootpart} ${zy_ovl_addr} /${zy_overlay}; then
		setenv zy_ovl_ok 1
	fi
fi
if test -z "${zy_ovl_ok}"; then
	if test -n "${zy_panel_default}"; then
		if load ${devtype} ${devnum}:${distro_bootpart} ${zy_ovl_addr} /overlays/panel-${zy_panel_default}.dtbo; then
			setenv zy_ovl_ok 1
		fi
	fi
fi
if test -n "${zy_ovl_ok}"; then
	fdt addr ${zy_fdt}
	fdt resize 8192
	fdt apply ${zy_ovl_addr}
fi
setenv zy_charge_arg
if test "${zy_charge}" = "1"; then setenv zy_charge_arg zycharge=1; fi
setenv zy_audio_arg
if test -n "${zy_audio}"; then setenv zy_audio_arg zyaudio=${zy_audio}; fi
setenv zy_reset_arg
if test -n "${zy_reset}"; then setenv zy_reset_arg zyreset=${zy_reset}; fi
setenv bootargs "root=${zy_root}${zy_part} ${zy_args} zyperos.slot=${slot} zyperos.trial=${trial} ${zy_theme} ${zy_charge_arg} ${zy_audio_arg} ${zy_test} ${zy_reset_arg}"
if test -n "${zy_files}"; then
	booti ${kernel_addr_r} - ${zy_fdt}
fi
