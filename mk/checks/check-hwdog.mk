#@ skips: mac
CHECKS += check-hwdog
#@ quiet
#| plastron's hwdog against stand-in files: armed at once from init's first line, stopped at a
#| shutdown's TERM (the magic close), nothing with no device, and its two tests (zytest=hang holds
#| init, zytest=stall never pets); and the launcher's heartbeat (`src/wdog.h`), with short times: one
#| that changes, none, or one that goes away is petted on, one that stands still gets sysrq w and no
#| more petting, which a shutdown's TERM no longer undoes; a sleep longer than that time, hwdog and
#| the launcher frozen together, is not one; and its note across a reset (`-n`, a
#| 32-byte file for the A133's RTC registers): the session before's said first at a `-b` start
#| (`hwdS` a shutdown, `hwdA` no shutdown while petted, `hwdL` a stuck launcher, else none), then
#| `hwdA` once armed, `hwdL` when the heartbeat stands still, `hwdS` at a shutdown's TERM, the other
#| words untouched, and the respawn line's copy says nothing of the session before; and POWER
#| held (`-p`): the card made safe, then off, nothing for a shorter press, a slow save given the
#| later time while a power-off is under way, with the card written again and again until then, one
#| write at a time, the key still read after a stuck launcher, and a board's own times built in as
#| `hwdog.mk` builds them; and on a board that only looks at a hold, the log's lines and nothing
#| else; Linux only
