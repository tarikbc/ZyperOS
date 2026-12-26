CHECKS += check-r36s-boardreport
#| the R36S's board report, `zyperos-board.txt` on `R36SBOOT`: `boardreport` run on stand-in sysfs
#| and proc (the pick in use as U-Boot takes `r36s-boot.txt`'s lines, each pick tried in its
#| order, the tree, ADC inputs 0 and 2 five times each, the memory's lines from setuplog's last
#| start, the parts on the MMC buses), the whole text line by line, so no serial number, Wi-Fi
#| name, address or file name; a start that mounts the boot partition read-only and writes it for
#| a new pick alone; nothing to read, a read-only card and a busy boot partition no
#| failure; a write that is stopped leaving no half file; setuplog saving it before the copy and
#| each start running it after the home, never beside the launcher's load; and no
#| R36S tree or kernel patch reading the panel's ID, which leaves a silent panel dark. Host
#| shell, no device

# What an R36S's board says about itself (tools/r36s-boardreport-check.sh)
check-r36s-boardreport:
	@sh tools/r36s-boardreport-check.sh
