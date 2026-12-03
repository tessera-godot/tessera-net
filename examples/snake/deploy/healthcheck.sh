#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Succeeds when a UDP socket is open on the port of the server. That tells that the server is running and got as far as
# opening its port; it does not tell that the game loop is running, nor that the port can be reached from outside.
set -eu

port="${SNAKE_PORT:-7777}"
hex=$(printf '%04X' "$port")
grep -qi ":${hex} " /proc/net/udp
