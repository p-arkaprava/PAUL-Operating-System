#!/bin/sh
# Boot Paul OS. Serial (the shell) on this terminal, the screen on VNC :0.
# Extra arguments go to QEMU, e.g. `docker run ... -m 256M`.
echo "Paul OS: shell below; screen + desktop on VNC port 5900; Ctrl-A X quits."
exec qemu-system-i386 \
    -cdrom /paulos/paulos.iso \
    -m 128M \
    -display none \
    -vnc 0.0.0.0:0 \
    -serial mon:stdio \
    "$@"
