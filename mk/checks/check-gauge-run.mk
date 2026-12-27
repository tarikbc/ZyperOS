#@ skips: mac
CHECKS += check-gauge-run
#| plastron's gauge built as it runs on the R36S, against stand-in files: the R36S's own board file
#| with each path moved under the run's folder, its light a plain file for `red:status`'s
#| brightness (what gpio-leds puts on gpio2 PB5: `1` high, red; `0` low, green, as the stock
#| scripts write gpio 77) beside a stand-in of the LED's device-tree node; green with no setting,
#| red at once on `one=red` and SIGHUP (MENU > LED Lights' Color), green while it charges and red
#| when full, green again without the word, red from the start when the card says so, a part from
#| the FIFO (files moving) in green on the red, and the colour at rest left on the light at a
#| shutdown's TERM; on a clone's node, which names no colours, dark at rest whatever the card says,
#| lit while it charges; on the R36 Ultra's, red and blue each an LED of its own, the blue lit
#| whenever the red is not; on the trees whose light can go dark, `one=off` (Color on Off) dark at
#| rest at once and from the start with each part as ever, on a tree that names blue alone each part
#| on the blue too, on one that names red alone dark as it ships, and on the genuine R36S's green
#| whatever the card says; and dark at rest where the node names one colour only; a charge's status
#| is the kernel driver's own word (`rk817_external_status`, out of its patch), and a Y3506's, with no `dc-charger`, comes from
#| the RK817's own input; Not charging on the cable is a hold only with a charge limit set, not at a
#| current of 0 nor before a charge starts; and both inputs in at once, as on a clone; Linux only
