CHECKS += check-report-walk
#| what Report a Bug saved on the card leaves with the next logs, in the real launcher
#| (tools/report-walk-check.py), desk mode's dummy window as the Pixel 2: File Transfer's page gives
#| the logs of that moment with the saved ones in them at each press, from the box and from Download
#| logs, its "sent" takes the card's copy of what went and no other, one that cannot go in stays with
#| the file's name saying so; and Report a Bug with a way out sends both to a stand-in Board and puts
#| the card's copy aside (builds the host launcher)

check-report-walk: native transfer-walk-launcher
	@python3 tools/report-walk-check.py
