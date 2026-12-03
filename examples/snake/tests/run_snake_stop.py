# SPDX-License-Identifier: Apache-2.0
"""Starts snake_server, sends it a stop signal and checks that it leaves cleanly and quickly.

    python -I run_snake_stop.py <snake_server> [--sigint]

The signal is SIGTERM on Linux (SIGINT with --sigint) and Ctrl+Break on Windows. The server must exit with code 0 within
a few seconds, print no error, and say that it stopped. The server is started with --stop-after, so if it ignores the
signal it still ends by itself: this script never kills it.
"""

import queue
import socket
import subprocess
import sys
import threading
import time

READY_LINE = "listening on port"
STOPPED_LINE = "stopped"  # the last line of a server that shut down by itself, not one that was cut short
SETTLE_S = 0.3  # lets the loop of ticks start, so that the signal also arrives while it runs
START_TIMEOUT_S = 10.0
STOP_TIMEOUT_S = 3.0
SAFETY_STOP_AFTER_S = 30


def free_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def read_lines(stream, lines: "queue.Queue[str | None]") -> None:
    for line in stream:
        lines.put(line.rstrip("\r\n"))
    lines.put(None)


def main(argv: list) -> int:
    if not argv or argv[0].startswith("--"):
        print("usage: run_snake_stop.py <snake_server> [--sigint]")
        return 2
    server = argv[0]
    use_sigint = "--sigint" in argv[1:]
    windows = sys.platform == "win32"
    if windows and use_sigint:
        print("--sigint is for Linux; on Windows the signal is Ctrl+Break")
        return 2

    import signal

    if windows:
        stop_signal = signal.CTRL_BREAK_EVENT
        flags = subprocess.CREATE_NEW_PROCESS_GROUP
    else:
        stop_signal = signal.SIGINT if use_sigint else signal.SIGTERM
        flags = 0

    command = [server, f"--port={free_udp_port()}", "--bind=127.0.0.1", f"--stop-after={SAFETY_STOP_AFTER_S}"]
    process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                               creationflags=flags)
    lines: "queue.Queue[str | None]" = queue.Queue()
    threading.Thread(target=read_lines, args=(process.stdout, lines), daemon=True).start()

    output = []
    deadline = time.monotonic() + START_TIMEOUT_S
    ready = False
    while not ready and time.monotonic() < deadline:
        try:
            line = lines.get(timeout=0.1)
        except queue.Empty:
            continue
        if line is None:
            break
        output.append(line)
        ready = READY_LINE in line
    if not ready:
        print(f"FAIL the server did not say '{READY_LINE}' in {START_TIMEOUT_S} s")
        print("\n".join(output))
        return 1

    time.sleep(SETTLE_S)
    sent_at = time.monotonic()
    process.send_signal(stop_signal)
    try:
        code = process.wait(timeout=STOP_TIMEOUT_S)
    except subprocess.TimeoutExpired:
        # Not killed on purpose: --stop-after ends it by itself in a few seconds.
        print(f"FAIL the server was still running {STOP_TIMEOUT_S} s after the signal")
        return 1
    elapsed = time.monotonic() - sent_at

    while True:
        try:
            line = lines.get(timeout=1.0)
        except queue.Empty:
            break
        if line is None:
            break
        output.append(line)

    if code != 0:
        print(f"FAIL the server exited with code {code} after the signal, not 0")
        print("\n".join(output))
        return 1
    if any("error" in line.lower() for line in output):
        print("FAIL the server printed an error")
        print("\n".join(output))
        return 1
    if not any(line.endswith(STOPPED_LINE) for line in output):
        print(f"FAIL the server did not print '{STOPPED_LINE}': it did not shut down on its own")
        print("\n".join(output))
        return 1
    print(f"OK stopped in {elapsed:.2f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
