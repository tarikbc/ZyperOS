CHECKS += check-datapart
#| where the Brick's first start puts the games partition (its `datapart`), over a made-up `/sys`:
#| right after root B on a 4 MiB boundary as partition 5, nothing on a card without root B, and a
#| games partition already there found by its name; and each datapart's mount of it (the Pixel 2's,
#| the Brick's): a clean one mounted with no check, one the kernel refuses repaired with
#| fsck.exfat -p and mounted, one still refused after one repair left unmounted, never a loop, a
#| dirty one repaired first, and the report saying why the repair ran; the clock set back from
#| TrimUI's 2076 at any start whose RTC reads past 2070, not only the one that makes the partition
