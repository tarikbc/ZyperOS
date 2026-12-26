#@ skips: linux
CHECKS += check-simulator
#| the simulator's Swift tests: its D-Bus display client (the wire format, and a fake QEMU's login,
#| properties call, frame in shared memory and frame over the socket), its VNC client, the px2sim
#| link, the state lines and the control socket's commands (skips without Swift)
