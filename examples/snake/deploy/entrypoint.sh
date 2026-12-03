#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Starts the snake server with the settings in the SNAKE_* variables (all optional). Anything after the image name in
# `docker run` is passed on to the server, for example `--stop-after=10`.
set -eu

if [ -n "${SNAKE_SEED:-}" ]; then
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
