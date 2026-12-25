CHECKS += check-lid
#| a clamshell's lid (`src/lid.h`): what each frame asks for (dark at once, a sleep when no music, download
#| or update keeps it awake, POWER's ten seconds of light, a refused sleep asked again a minute later, a minute of covered keys
#| proof that the switch is wrong); one
#| sleep however many times it wakes: asleep again while the lid is shut, over for the lid or POWER, turned off
#| at 5% or after its time (longer for a game not proven saved) on the battery and never on the charger, and not one second after another for
#| ever; and the kernel's half against files: `mem` with the wakeup count's handshake, so a lid opened on the
#| way down is seen, the clock that wakes it found by its name and set, and POWER's interrupt counted,
#| and a wakeup source that never ends named and not waited for; and every task that holds
#| Auto Off (`src/taskhold.h`) still ticking while the lid is shut over a game (tools/lid-holds-check.py)
