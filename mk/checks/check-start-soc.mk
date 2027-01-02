CHECKS += check-start-soc
#| the GKD Pixel 2's battery level at a start (plastron's `9-px2-rk817-start-soc.patch`), as
#| plastron's `make start-soc-check` holds it: `rk817_rest_uv`, `rk817_start_from` and the
#| charger's start limit taken out of the patches, the OCV table, the 111 mOhm internal resistance
#| and the 300 mA charge end out of the device tree; the sample has its current's drop taken out
#| (none without a resistance, 5 A through 1 Ohm without overflow); under 30 min off, and at a
#| charger's start (over 300 mA in, the device tree's charge-term-current;
#| `9-px2-rk817-wear3-charger-start.patch`), the level kept before the power-off, not the counter
#| that fell while off, and the counter only when it rose over it (a charge while off); from 30 min
#| the voltage, unless the counter counts from a full charge and the voltage at rest is over 50%
#| (`9-px2-rk817-wear4-kept-level.patch`'s `rk817_start_soc` and `rk817_start_keeps_full`); a
#| 1.1.1 player's starts as the kernel logged them: charged full and 40 min off at 4.299 V, which
#| the table reads as 97%, 100%; 10 min off, 100% and 93% where the counter said 98 and 92%;
#| another Pixel 2 charged full, 320 min off at 4.281 V (95%), 100%; ten times 15 min off keep
#| 99% where the counter walks down to 83%; the level kept gives the counter back its mAh; a
#| 1.0.6 player's ten starts, whose starts from POWER read +108 to +114 mA with no cable in, each
#| from the voltage after 30 min off (93% where the counter said 64, 38 and 30%, and 79% where it
#| said 0%); the 1.0.5 case (a cable's start at 1.5 A, the path twice the device tree's
#| resistance) still never from its sample; a battery at rest at 49% sampled at 250 mA out reads
#| 42% alone and 49% corrected; the full charge a start measures (`9-px2-rk817-wear.patch`'s
#| `rk817_learn_fcc`); and the empty end (`9-px2-rk817-wear2-empty.patch`'s `rk817_empty_due`, the
#| patches checked to sort in the order they need): under 3.55 V at rest, which the table reads as
#| 2% or less (ZyperOS's `BATT_EMPTY_PCT`, read from src/status.h), with the counter 10 points or
#| more over, on the third 8 s update in a row the counter is set to the voltage's level; spikes of
#| one or two updates, a sag under 1 to 1.5 A at 20 to 50% through twice the device tree's
#| resistance, a counter that is right, the cable and the charge limit set nothing; a battery that
#| holds 1200 mAh measures 1465 and then 1333 at its empty ends; and a full charge from another
#| charger (`9-px2-rk817-wear5-external-charger.patch`'s `rk817_external_full_due`): an R36S on its
#| DC port, the RK817's charger off, over its design's 4.1 V with under 500 mA going in, on the
#| third 8 s update in a row (where the R36S's own OCV table reads 100% at rest); never mid-charge
#| (4.05 V, 740 mA), under 4.1 V, with the battery giving, on the RK817's own charger (a Pixel 2, a
#| clone), or for a clone's cable pulled near its end; and the battery's status on that charger
#| (`9-px2-rk817-wear6-external-status.patch`'s `rk817_external_status`): Charging with current
#| going in, Discharging with the battery giving, never Not charging under 100% on either, and Full
#| at 100% while the current stays under 100 mA either way, the launcher's own limit
#| (`CH_MA_OVER`); and a level the voltage rules out (`9-px2-rk817-wear7-ruled-out.patch`'s
#| `rk817_most_uv`, `rk817_ruled_out_due` and `rk817_follow_due`), over the battery of every RK3326
#| device tree: an R36S clone's starts as its logs have them, 80 and 81% said by an empty battery on
#| the charger, 10% at most on the third 8 s update; no level raised, whatever is read; a counter
#| that is right left alone, 1.2 A out to 2 A in, on a usual cell up to four times the device tree's
#| resistance, on the tree's own table up to three times and where it rests over 3.55 V; an empty
#| battery with a wrong high level, played to its end on a usual cell: no tree, charger or level
#| saves fewer games than the empty end alone, and more are saved in all; the driver's own update
#| (`rk817_empty_cal`), put together from its patches by `plastron/scripts/rk817-text.py`, marks
#| such a level, keeps the mark over a start and lets it go at a full charge, and until then the
#| level follows the voltage off the charger, from the third update on; and the R36S's, the clones'
#| and the G350's trees ask for it (`zyperos,level-ruled-out`), the Pixel 2's does not; and the
#| log's line as the RK817's own charger ends a charge (`9-px2-rk817-wear9-charge-end.patch`'s
#| `rk817_log_charge_end`): the counter's level before the 100% that comes right after it, the
#| battery's voltage and current, the charge voltage and each of the chip's four end currents, and
#| a register that cannot be read said as that, with the level as before; and an empty battery's
#| level (`9-px2-rk817-wear9-empty-follows.patch`): an R36S's log played again, 23% set to 13% by
#| the empty end and followed down from there, 7% over the table's 0% set to 0% on the third update
#| in a row, never on the charger nor without the trees' property, its starts at 2.98 V with 6 and
#| 7% kept begun at 0% and its others not; and in every tree no start of a usual cell with 10% or
#| more in it refused, and each game of a counter 3 to 9 points high saved before 3.0 V, with 10%
#| or less left
