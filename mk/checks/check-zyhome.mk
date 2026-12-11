CHECKS += check-zyhome
#| MENU+START's chord (tools/zychord.h): held a second in either order it fires once, again only
#| after both are let go, and a tap of both does nothing; HOME (the Brick Pro's) fires at its
#| press, once a press; and MENU, START and HOME are the codes the input table of each handheld
#| whose payload carries zyhome (DEV_HELPER_ZYHOME, every one in config/handhelds today) maps to
#| them, read from its profile: a handheld that carries it and has no row of codes in the check
#| fails, and the Brick's image's Home reads the Brick Pro's HOME too; and the MENU Button: R3's or
#| L3's press is MENU, SELECT held a second then START is Home, SELECT+START together and a button
#| under SELECT first are not
