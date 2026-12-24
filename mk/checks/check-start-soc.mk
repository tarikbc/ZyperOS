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
#| (`CH_MA_OVER`)
