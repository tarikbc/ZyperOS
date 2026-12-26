#@ skips: mac
CHECKS += check-cli
#| the launcher's command line, typed over SSH beside a launcher that runs (tools/cli-check.py): an
#| option this build does not have, or one with its value missing, says so and exits with 2,
#| starting nothing; and on Linux a stand-in for an SSH session (a process in a namespace) is alive
#| after --dump, --set, --meta, --titles, --game-rows, --coreopts and an unknown option, and ended
#| by a launcher that really starts, which leaves a port alone whose namespace got the number of a
#| session's that had ended (builds the host launcher)
