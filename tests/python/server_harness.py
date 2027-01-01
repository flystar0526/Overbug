"""Shared live-server UDP harness for Overbug Python integration tests."""

from __future__ import annotations

import os
import signal
import socket
import subprocess
import time
from collections.abc import Iterator, Sequence
from contextlib import ExitStack, contextmanager, suppress
from dataclasses import dataclass
from pathlib import Path

import pytest

from overbug_client.protocol import ButtonMask, GameSnapshot, pack_obin, parse_obst

# ---------------------------------------------------------------------------
# Test Paths & Network Defaults
# ---------------------------------------------------------------------------

REPO_ROOT = Path(__file__).resolve().parents[2]
SERVER_BIN = Path(os.environ.get("OVERBUG_SERVER_BIN", REPO_ROOT / "build" / "overbug-server"))
READER_BIN = Path(os.environ.get("OVERBUG_READER_BIN", REPO_ROOT / "build" / "overbug-reader"))
TEST_HOST = os.environ.get("OVERBUG_TEST_HOST", "127.0.0.1")
UDP_BUFFER_SIZE = 65535


# ---------------------------------------------------------------------------
# Live Server Handle & UDP Helpers
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class ServerHandle:
    proc: subprocess.Popen[bytes]
    input_sock: socket.socket
    input_addr: tuple[str, int]
    display_sock: socket.socket

    def send_obin(self, player_id: int, buttons: ButtonMask) -> None:
        """Encodes and sends one 6-byte OBIN packet to the live server."""
        self.input_sock.sendto(pack_obin(player_id, buttons), self.input_addr)

    def try_recv_snapshot(self, timeout: float = 2.0) -> GameSnapshot | None:
        """Receives and parses one OBST datagram within timeout, or returns None."""
        if timeout <= 0:
            return None
        self.display_sock.settimeout(timeout)
        with suppress(TimeoutError):
            data, _ = self.display_sock.recvfrom(UDP_BUFFER_SIZE)
            return parse_obst(data)
        return None

    def recv_next_snapshot(self, timeout: float = 2.0) -> GameSnapshot:
        """Receives the next OBST snapshot or fails the test on timeout."""
        snap = self.try_recv_snapshot(timeout=timeout)
        if snap is None:
            raise AssertionError(f"Did not receive OBST packet within {timeout:.2f}s")
        return snap

    def drain_snapshots(self) -> GameSnapshot | None:
        """Drains all currently buffered OBST datagrams and returns the highest-tick snapshot."""
        latest: GameSnapshot | None = None
        with ExitStack() as cleanup:
            self.display_sock.setblocking(False)
            cleanup.callback(self.display_sock.setblocking, True)
            with suppress(BlockingIOError):
                while True:
                    data, _ = self.display_sock.recvfrom(UDP_BUFFER_SIZE)
                    snap = parse_obst(data)
                    if latest is None or snap.tick_id >= latest.tick_id:
                        latest = snap
        return latest

    def recv_latest_snapshot(self, timeout: float = 2.0, min_tick: int = 0) -> GameSnapshot:
        """Waits until an OBST snapshot with tick_id >= min_tick arrives and drains newer ones."""
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            snap = self.try_recv_snapshot(timeout=max(0.01, remaining))
            if snap is None:
                break
            if snap.tick_id < min_tick:
                continue
            drained = self.drain_snapshots()
            if drained is not None and drained.tick_id >= snap.tick_id:
                return drained
            return snap
        raise AssertionError(f"Did not receive OBST with tick_id >= {min_tick} within {timeout}s")


def reserve_udp_port() -> int:
    """Returns an available ephemeral UDP port on TEST_HOST."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((TEST_HOST, 0))
        return int(sock.getsockname()[1])


# ---------------------------------------------------------------------------
# Live Server Process Context Manager
# ---------------------------------------------------------------------------


def _stop_server(proc: subprocess.Popen[bytes]) -> None:
    if proc.poll() is not None:
        return
    with suppress(ProcessLookupError):
        os.kill(proc.pid, signal.SIGCONT)
        proc.send_signal(signal.SIGTERM)
    try:
        proc.wait(timeout=3.0)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=2.0)


@contextmanager
def running_server(
    players: int = 2,
    extra_args: Sequence[str] | None = None,
) -> Iterator[ServerHandle]:
    """Starts overbug-server bound to ephemeral UDP ports and terminates it cleanly on exit."""
    if not SERVER_BIN.exists():
        pytest.fail(f"Server binary not found at {SERVER_BIN}; run `make build` first")

    with ExitStack() as cleanup:
        display_sock = cleanup.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        display_sock.bind((TEST_HOST, 0))
        display_port = display_sock.getsockname()[1]

        input_port = reserve_udp_port()
        while input_port == display_port:
            input_port = reserve_udp_port()

        cmd = [
            str(SERVER_BIN),
            "--players",
            str(players),
            "--input-port",
            str(input_port),
            "--display-host",
            TEST_HOST,
            "--display-port",
            str(display_port),
        ]
        if extra_args:
            cmd.extend(extra_args)

        proc = cleanup.enter_context(
            subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        )
        cleanup.callback(_stop_server, proc)

        input_sock = cleanup.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        yield ServerHandle(proc, input_sock, (TEST_HOST, input_port), display_sock)
