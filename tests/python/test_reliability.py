import os
import signal
import socket
import subprocess
import time
from collections.abc import Iterator
from contextlib import ExitStack, contextmanager, suppress
from dataclasses import dataclass
from pathlib import Path

import pytest

from overbug_client.protocol import ButtonMask, GameSnapshot, pack_obin, parse_obst

# ---------------------------------------------------------------------------
# Test Configuration
# ---------------------------------------------------------------------------

REPO_ROOT = Path(__file__).resolve().parents[2]
SERVER_BIN = Path(os.environ.get("OVERBUG_SERVER_BIN", REPO_ROOT / "build" / "overbug-server"))
TEST_HOST = os.environ.get("OVERBUG_TEST_HOST", "127.0.0.1")

SEND_INTERVAL_S = 0.02
MAX_CATCHUP_TICKS = 10


# ---------------------------------------------------------------------------
# UDP & Process Harness
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class _ServerHandle:
    proc: subprocess.Popen[bytes]
    input_sock: socket.socket
    input_addr: tuple[str, int]
    display_sock: socket.socket

    def send_obin(self, player_id: int, buttons: ButtonMask) -> None:
        self.input_sock.sendto(pack_obin(player_id, buttons), self.input_addr)


def _reserve_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((TEST_HOST, 0))
        return sock.getsockname()[1]


def _try_recv_snapshot(sock: socket.socket, timeout: float = 2.0) -> GameSnapshot | None:
    if timeout <= 0:
        return None
    sock.settimeout(timeout)
    with suppress(TimeoutError):
        data, _ = sock.recvfrom(65535)
        return parse_obst(data)
    return None


def _recv_next_snapshot(sock: socket.socket, timeout: float = 2.0) -> GameSnapshot:
    snap = _try_recv_snapshot(sock, timeout=timeout)
    if snap is None:
        raise AssertionError(f"Did not receive OBST packet within {timeout:.2f}s")
    return snap


def _drain_snapshots(sock: socket.socket) -> GameSnapshot | None:
    latest: GameSnapshot | None = None
    with ExitStack() as stack:
        sock.setblocking(False)
        stack.callback(sock.setblocking, True)
        with suppress(BlockingIOError):
            while True:
                data, _ = sock.recvfrom(65535)
                snap = parse_obst(data)
                if latest is None or snap.tick_id >= latest.tick_id:
                    latest = snap
    return latest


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
def _running_server(
    players: int = 2,
    extra_args: list[str] | None = None,
) -> Iterator[_ServerHandle]:
    if not SERVER_BIN.exists():
        pytest.fail(f"Server binary not found at {SERVER_BIN}; run `make build` first")

    with ExitStack() as stack:
        display_sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        display_sock.bind((TEST_HOST, 0))
        display_port = display_sock.getsockname()[1]

        input_port = _reserve_udp_port()
        while input_port == display_port:
            input_port = _reserve_udp_port()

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

        proc = stack.enter_context(
            subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        )
        stack.callback(_stop_server, proc)

        input_sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        yield _ServerHandle(proc, input_sock, (TEST_HOST, input_port), display_sock)


# ---------------------------------------------------------------------------
# Watchdog, Bounded Catch-Up, and Lifecycle Tests
# ---------------------------------------------------------------------------


def test_watchdog_halts_player_after_obin_stops():
    with _running_server(players=2) as srv:
        initial = _recv_next_snapshot(srv.display_sock, timeout=2.0)
        start_x = initial.players[0].x
        _drain_snapshots(srv.display_sock)

        # Stream RIGHT for 250 ms, then abruptly stop sending OBIN.
        hold_end = time.monotonic() + 0.25
        while time.monotonic() < hold_end:
            srv.send_obin(1, ButtonMask.RIGHT)
            time.sleep(SEND_INTERVAL_S)

        t_stop = time.monotonic()
        last_snap = _drain_snapshots(srv.display_sock) or _recv_next_snapshot(srv.display_sock)
        prev_x = last_snap.players[0].x
        last_move_delay = 0.0
        x_at_650ms: float | None = None
        x_final = prev_x

        observe_end = t_stop + 1.20
        while True:
            remaining = observe_end - time.monotonic()
            if remaining <= 0:
                break
            snap = _try_recv_snapshot(srv.display_sock, timeout=min(0.10, remaining))
            if snap is None:
                continue

            elapsed = time.monotonic() - t_stop
            cur_x = snap.players[0].x
            if cur_x > prev_x + 1e-3:
                last_move_delay = elapsed

            prev_x = cur_x
            x_final = cur_x
            if x_at_650ms is None and elapsed >= 0.65:
                x_at_650ms = cur_x

        assert x_final > start_x + 30.0, (
            f"Expected player 1 to move right, delta={x_final - start_x:.1f}"
        )
        assert x_at_650ms is not None, "Did not observe OBST snapshots after t_stop + 0.65s"
        assert last_move_delay <= 0.65, (
            f"Expected watchdog to halt motion within 0.65s, last move at {last_move_delay:.3f}s"
        )
        assert x_final == x_at_650ms, (
            f"Expected zero drift after 0.65s, drifted by {x_final - x_at_650ms:.3f} px"
        )


def test_bounded_catchup_caps_sigstop_jump_and_resyncs_cadence():
    with _running_server(players=1) as srv:
        last_snap = _recv_next_snapshot(srv.display_sock, timeout=2.0)
        for _ in range(2):
            last_snap = _recv_next_snapshot(srv.display_sock, timeout=1.0)

        os.kill(srv.proc.pid, signal.SIGSTOP)
        time.sleep(0.10)
        drained = _drain_snapshots(srv.display_sock)
        if drained is not None:
            last_snap = drained
        tick_before = last_snap.tick_id

        # Pause for > 1.0 s total so > 20 ticks elapse while stopped.
        time.sleep(0.95)
        os.kill(srv.proc.pid, signal.SIGCONT)

        post_snaps = [_recv_next_snapshot(srv.display_sock, timeout=1.0) for _ in range(6)]
        post_ticks = [snap.tick_id for snap in post_snaps]

        # Account for a rare pre-SIGSTOP snapshot flushed by the tx thread on SIGCONT.
        if post_ticks[0] == tick_before + 1:
            catchup_jump = post_ticks[1] - post_ticks[0]
            cadence_ticks = post_ticks[1:]
        else:
            catchup_jump = post_ticks[0] - tick_before
            cadence_ticks = post_ticks[:5]

        assert 2 <= catchup_jump <= MAX_CATCHUP_TICKS, (
            f"Expected resume tick jump in [2, {MAX_CATCHUP_TICKS}], got {catchup_jump} "
            f"(before={tick_before}, post={post_ticks})"
        )

        cadence_steps = [b - a for a, b in zip(cadence_ticks, cadence_ticks[1:], strict=False)]
        assert all(step >= 1 for step in cadence_steps), f"Non-monotonic ticks: {cadence_ticks}"
        assert max(cadence_steps) <= 2, (
            f"Expected normal single-tick cadence after resync, got steps={cadence_steps}"
        )


def test_sigterm_exits_cleanly_with_status_zero():
    with _running_server(players=2, extra_args=["--cpus", "0"]) as srv:
        snap = _recv_next_snapshot(srv.display_sock, timeout=2.0)
        assert snap.tick_id >= 1

        srv.proc.send_signal(signal.SIGTERM)
        rc = srv.proc.wait(timeout=3.0)
        assert rc == 0, f"Expected exit code 0 on SIGTERM, got {rc}"


def test_invalid_cpus_cli_returns_error_status():
    if not SERVER_BIN.exists():
        pytest.fail(f"Server binary not found at {SERVER_BIN}; run `make build` first")

    result = subprocess.run(
        [str(SERVER_BIN), "--cpus", "0,1,2"],
        capture_output=True,
        text=True,
        timeout=3.0,
        check=False,
    )
    assert result.returncode == 2
    assert "--cpus" in result.stderr
