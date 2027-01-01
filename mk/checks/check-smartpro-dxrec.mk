CHECKS += check-smartpro-dxrec
#| the Smart Pro's DX delays found once per unit and kept on its card, as TrimUI's boot0 keeps its
#| own: boot loader patch 0003's record code on a made-up unit and card (the record's format and
#| CRC; a scan and a save on the first start, the saved values with no scan and no write after;
#| another unit, SPL or DRAM values, or a damaged record, scanned and saved again; a sector not
#| ours, a partial scan, a card that does not read or keep it, never written; saved values that
#| fail the check, a scan at once from the configured values, saved when it passes, never when
#| partial; FEL or no chip ID, no card I/O), and failing when changed to scan at every start,
#| take another unit's record, not scan again when the saved values fail, or scan again from
#| them; the committed boot loader the one that has started on a real Smart Pro from a freshly
#| written card, by its SHA-256, and patch 0003 that one's; the record on in the defconfig, in sector 8191 between the boot loader and the boot
#| partition, none of it in the Brick's boot loader, which scans at every start (patch 0014) from the
#| values it had, LPDDR3 at 672 MHz, with an end for each wait and those values after any bad search
#| (patch 0015), says how it ended, and is one that has started on a real Brick, by its SHA-256
