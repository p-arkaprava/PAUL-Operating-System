# docker/Dockerfile - Paul OS in a container: QEMU booting the release ISO.
#
#   docker run -it --rm -p 5900:5900 ghcr.io/p-arkaprava/paulos
#
# The shell appears in your terminal (serial line); the screen, including
# the graphical desktop (type `gui`), is on VNC at localhost:5900.
# Quit QEMU with Ctrl-A then X.
FROM debian:bookworm-slim

RUN apt-get update \
 && apt-get install -y --no-install-recommends qemu-system-x86 \
 && rm -rf /var/lib/apt/lists/*

COPY paulos.iso /paulos/paulos.iso
COPY entrypoint.sh /paulos/entrypoint.sh
RUN chmod +x /paulos/entrypoint.sh

EXPOSE 5900
ENTRYPOINT ["/paulos/entrypoint.sh"]
