# SPDX-License-Identifier: Apache-2.0
# The snake server in a container, built from the source of this repository.
#
#   docker build -f examples/snake/deploy/Dockerfile -t snake-server .
#   docker run --rm -p 7777:7777/udp snake-server
#
# Run the build from the root of the repository: the example reads the library and two test helpers from it, so the
# whole repository is the build context (Dockerfile.dockerignore leaves out what the build does not need). The build
# downloads packages and ENet, so the machine that builds needs internet.

# Build stage: Release build of the server, nothing else.
FROM ubuntu:24.04 AS build

# How many compiler processes run at once. A small machine can run out of memory with many; raise it on a big one.
ARG BUILD_JOBS=2

# ENet is written in C, so the build needs a C compiler as well as a C++ one. git and ca-certificates are for
# fetching ENet.
RUN apt-get update \
    && apt-get install -y --no-install-recommends gcc-13 g++-13 cmake ninja-build git ca-certificates \
    && rm -rf /var/lib/apt/lists/*

COPY . /src

# The C++ runtime is linked into the binary, so the final image needs only the C library. There is no -Werror here: a
# new compiler warning should not stop someone from deploying.
RUN cmake -S /src/examples/snake -B /build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=gcc-13 \
        -DCMAKE_CXX_COMPILER=g++-13 \
        -DSNAKE_WITH_ENET=ON \
        -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" \
    && cmake --build /build --target snake_server --parallel "${BUILD_JOBS}" \
    && strip /build/snake_server

# Runtime stage: the same Ubuntu as the build, so the C library is the one the binary was linked against.
FROM ubuntu:24.04

LABEL org.opencontainers.image.title="snake-server" \
      org.opencontainers.image.description="The multiplayer snake game server of Tessera Net" \
      org.opencontainers.image.source="https://github.com/tessera-godot/tessera-net" \
      org.opencontainers.image.licenses="Apache-2.0"

# The server does not run as root and writes nothing to disk: it logs to the standard output.
RUN groupadd --gid 10001 snake \
    && useradd --uid 10001 --gid 10001 --no-create-home --shell /usr/sbin/nologin snake

COPY --from=build /build/snake_server /usr/local/bin/snake_server
COPY --chmod=0755 examples/snake/deploy/entrypoint.sh examples/snake/deploy/healthcheck.sh /usr/local/bin/
# The binary carries ENet (MIT license) and this repository's code (Apache-2.0): keep both notices with it. The folder
# is made first so that it keeps the usual permissions.
RUN mkdir -p /usr/share/doc/snake-server
COPY --chmod=0644 LICENSE NOTICE /usr/share/doc/snake-server/
COPY --from=build --chmod=0644 /build/_deps/enet-src/LICENSE /usr/share/doc/snake-server/LICENSE.enet

USER 10001:10001

# UDP, not TCP: publish it with -p 7777:7777/udp.
EXPOSE 7777/udp

# Only checks that the UDP port is open (see healthcheck.sh).
HEALTHCHECK --interval=30s --timeout=3s --start-period=10s --retries=3 CMD ["/usr/local/bin/healthcheck.sh"]

STOPSIGNAL SIGTERM
ENTRYPOINT ["/usr/local/bin/entrypoint.sh"]
