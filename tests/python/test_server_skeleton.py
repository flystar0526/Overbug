import os
import signal
import socket
import subprocess
import time
from pathlib import Path

import pytest

from overbug_client.protocol import ButtonMask, GameSnapshot, pack_obin, parse_obst

# ---------------------------------------------------------------------------
# Test Configuration
# ---------------------------------------------------------------------------

REPO_ROOT = Path(__file__).resolve().parents[2]
SERVER_BIN = Path(os.environ.get("OVERBUG_SERVER_BIN", REPO_ROOT / "build" / "overbug-server"))


# ---------------------------------------------------------------------------
# UDP & Snapshot Helpers
# ---------------------------------------------------------------------------


def _reserve_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def _recv_latest_snapshot(
    sock: socket.socket,
    timeout: float = 2.0,
    min_tick: int = 0,
) -> GameSnapshot:
    deadline = time.monotonic() + timeout
    latest: GameSnapshot | None = None
    while time.monotonic() < deadline:
        remaining = max(0.01, deadline - time.monotonic())
        sock.settimeout(remaining)
        try:
            data, _ = sock.recvfrom(65535)
        except TimeoutError:
            break
        snap = parse_obst(data)
        if snap.tick_id >= min_tick:
            latest = snap
            # Drain any already-queued newer datagrams without blocking.
            sock.setblocking(False)
            try:
                while True:
                    newer, _ = sock.recvfrom(65535)
                    parsed = parse_obst(newer)
                    if parsed.tick_id >= latest.tick_id:
                        latest = parsed
            except BlockingIOError:
                pass
            finally:
                sock.setblocking(True)
            return latest
    raise AssertionError(f"Did not receive OBST with tick_id >= {min_tick} within {timeout}s")


# ---------------------------------------------------------------------------
# Server Lifecycle Fixtures
# ---------------------------------------------------------------------------


@pytest.fixture
def live_server():
    if not SERVER_BIN.exists():
        pytest.fail(f"Server binary not found at {SERVER_BIN}; run `make build` first")

    input_port = _reserve_udp_port()
    display_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    display_sock.bind(("127.0.0.1", 0))
    display_port = display_sock.getsockname()[1]

    proc = subprocess.Popen(
        [
            str(SERVER_BIN),
            "--players",
            "3",
            "--input-port",
            str(input_port),
            "--display-host",
            "127.0.0.1",
            "--display-port",
            str(display_port),
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    input_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    try:
        yield proc, input_sock, ("127.0.0.1", input_port), display_sock
    finally:
        input_sock.close()
        display_sock.close()
        if proc.poll() is None:
            proc.send_signal(signal.SIGTERM)
            try:
                proc.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=2.0)


# ---------------------------------------------------------------------------
# Live Server Integration Tests
# ---------------------------------------------------------------------------


def test_server_emits_self_describing_obst_and_moves_player(live_server):
    _, input_sock, input_addr, display_sock = live_server

    initial = _recv_latest_snapshot(display_sock, min_tick=1)
    assert initial.players_count == 3
    assert initial.world.width == 1280.0
    assert initial.world.height == 720.0
    assert len(initial.stations) == 16
    assert any(st.type == "verifier" for st in initial.stations)
    assert all(st.type != "verification_computer" for st in initial.stations)

    start_x = initial.players[0].x
    start_y = initial.players[0].y

    # Hold RIGHT for ~300 ms and verify player 1 moves right while player 2 stays put.
    p2_start_x = initial.players[1].x
    input_sock.sendto(pack_obin(1, ButtonMask.RIGHT), input_addr)
    moved = _recv_latest_snapshot(display_sock, min_tick=initial.tick_id + 5)

    assert moved.players[0].x > start_x + 25.0
    assert abs(moved.players[0].y - start_y) < 0.2
    assert abs(moved.players[1].x - p2_start_x) < 0.2

    # Stop input and confirm player halts cleanly without crossing floor bounds.
    input_sock.sendto(pack_obin(1, ButtonMask.NONE), input_addr)
    stopped = _recv_latest_snapshot(display_sock, min_tick=moved.tick_id + 2)
    settled = _recv_latest_snapshot(display_sock, min_tick=stopped.tick_id + 2)
    assert abs(settled.players[0].x - stopped.players[0].x) < 0.2
    assert (
        initial.world.floor.x
        <= settled.players[0].x
        <= (initial.world.floor.x + initial.world.floor.w)
    )


def test_server_clamps_floor_bounds_and_station_collision(live_server):
    _, input_sock, input_addr, display_sock = live_server

    initial = _recv_latest_snapshot(display_sock, min_tick=1)
    # Player 1 spawns at (560, 370) directly above welder_2 (y=542).
    # Player 3 spawns at (500, 370) with a clear corridor up to the top floor wall (y=96).
    welder_2 = next(st for st in initial.stations if st.id == "welder_2")

    target_tick = initial.tick_id + 32
    blocked = initial
    while blocked.tick_id < target_tick:
        input_sock.sendto(pack_obin(1, ButtonMask.DOWN), input_addr)
        input_sock.sendto(pack_obin(3, ButtonMask.UP), input_addr)
        blocked = _recv_latest_snapshot(
            display_sock, min_tick=min(target_tick, blocked.tick_id + 4), timeout=2.0
        )

    assert blocked.players[0].y > initial.players[0].y + 120.0
    assert blocked.players[0].y <= welder_2.y - 18.0 + 0.2
    assert abs(blocked.players[2].y - (initial.world.floor.y + 18.0)) < 0.2

    input_sock.sendto(pack_obin(1, ButtonMask.NONE), input_addr)
    input_sock.sendto(pack_obin(3, ButtonMask.NONE), input_addr)
