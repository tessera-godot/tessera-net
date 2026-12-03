#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Starts the snake server with the settings in the SNAKE_* variables (all optional).
#
# Extra arguments after the image name in `docker run` are passed on to the server, for example `--stop-after=10`. The
# settings this script already sets (port, max_players, threads, log_level, summary_interval) cannot be repeated there:
# use the SNAKE_* variables. The speed of the game (tick_rate) is not a setting of the image, because the Godot client
# copies 30 ticks per second, so it is refused.
set -eu

fail() {
    echo "error: $1" >&2
    exit 2
}

# The most threads the image accepts: the container allows 64 processes and threads (pids_limit in the Compose file).
max_threads=16

for arg in "$@"; do
    case "$arg" in
    --tick_rate | --tick_rate=*) fail "tick_rate: the client copies 30 ticks per second, so it is not a setting of this image" ;;
    --config | --config=*) fail "config: use the SNAKE_* variables" ;;
    esac
done

case "${SNAKE_THREADS:-1}" in
'' | *[!0-9]*) ;; # not a number: the server says so
*) [ "${SNAKE_THREADS:-1}" -le "$max_threads" ] || fail "SNAKE_THREADS: at most $max_threads (the container allows 64 processes and threads)" ;;
esac

if [ -n "${SNAKE_SEED:-}" ]; then
    case "$SNAKE_SEED" in
    *[!0-9]*) fail "SNAKE_SEED: must be a whole number, 0 or more, not \"$SNAKE_SEED\"" ;;
    esac
    [ "${#SNAKE_SEED}" -le 19 ] || fail "SNAKE_SEED: too long, at most 19 digits"
    set -- "--seed=${SNAKE_SEED}" "$@"
fi

# exec: the server takes the place of this script and becomes the main process of the container, so it receives the
# stop signal of `docker stop` itself.
exec /usr/local/bin/snake_server \
    --bind=0.0.0.0 \
    --port="${SNAKE_PORT:-7777}" \
    --max_players="${SNAKE_MAX_PLAYERS:-128}" \
    --threads="${SNAKE_THREADS:-1}" \
    --log_level="${SNAKE_LOG_LEVEL:-info}" \
    --summary_interval="${SNAKE_SUMMARY_INTERVAL:-60}" \
    "$@"
