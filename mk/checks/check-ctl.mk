#@ skips: mac
CHECKS += check-ctl
#| the launcher's command channel, the one `px2-open` talks to: the command lines, good and bad; a
#| game's path split into its system's folder and the file, and anything else turned away (outside
#| `Roms`, relative, `..`, a link that leads out); the system found by its folder in either case
#| and the game by its launch path or its disc folder; a core by its name or its Core row's; the
#| socket in a folder in `/tmp`, closed to others, a command in and an answer out, the port record,
#| and a client that connects the moment `ctl.sock` is there never refused (the name appears only
#| once the socket listens); and `px2-open` itself at a launcher that takes no connection: it gives
#| up, and says busy once the socket's queue is full (that row on Linux)
