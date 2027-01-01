import subprocess
from collections.abc import Iterator

import pytest
from server_harness import (
    READER_BIN,
    SERVER_BIN,
    ServerHandle,
    running_server,
)

from overbug_client.protocol import ButtonMask

# ---------------------------------------------------------------------------
# Server Lifecycle Fixtures
# ---------------------------------------------------------------------------


@pytest.fixture
def live_server() -> Iterator[ServerHandle]:
    with running_server(players=3) as srv:
        yield srv


# ---------------------------------------------------------------------------
# CLI Help Smoke Tests
# ---------------------------------------------------------------------------


def test_server_and_reader_cli_help_succeed():
    if not SERVER_BIN.exists():
        pytest.fail(f"Server binary not found at {SERVER_BIN}; run `make build` first")
    if not READER_BIN.exists():
        pytest.fail(f"Reader binary not found at {READER_BIN}; run `make build` first")

    server_help = subprocess.run(
        [str(SERVER_BIN), "--help"],
        capture_output=True,
        text=True,
        timeout=3.0,
        check=False,
    )
    assert server_help.returncode == 0
    assert "--players" in server_help.stdout
    assert "--cpus" in server_help.stdout

    reader_help = subprocess.run(
        [str(READER_BIN), "--help"],
        capture_output=True,
        text=True,
        timeout=3.0,
        check=False,
    )
    assert reader_help.returncode == 0
    assert "--server" in reader_help.stdout
    assert "--device" in reader_help.stdout


# ---------------------------------------------------------------------------
# Live Server Integration Tests
# ---------------------------------------------------------------------------


def test_server_emits_self_describing_obst_and_moves_player(live_server: ServerHandle):
    initial = live_server.recv_latest_snapshot(min_tick=1)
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
    live_server.send_obin(1, ButtonMask.RIGHT)
    moved = live_server.recv_latest_snapshot(min_tick=initial.tick_id + 5)

    assert moved.players[0].x > start_x + 25.0
    assert abs(moved.players[0].y - start_y) < 0.2
    assert abs(moved.players[1].x - p2_start_x) < 0.2

    # Stop input and confirm player halts cleanly without crossing floor bounds.
    live_server.send_obin(1, ButtonMask.NONE)
    stopped = live_server.recv_latest_snapshot(min_tick=moved.tick_id + 2)
    settled = live_server.recv_latest_snapshot(min_tick=stopped.tick_id + 2)
    assert abs(settled.players[0].x - stopped.players[0].x) < 0.2
    assert (
        initial.world.floor.x
        <= settled.players[0].x
        <= (initial.world.floor.x + initial.world.floor.w)
    )


def test_server_clamps_floor_bounds_and_station_collision(live_server: ServerHandle):
    initial = live_server.recv_latest_snapshot(min_tick=1)
    # Player 1 spawns at (560, 370) directly above welder_2 (y=542).
    # Player 3 spawns at (500, 370) with a clear corridor up to the top floor wall (y=96).
    welder_2 = next(st for st in initial.stations if st.id == "welder_2")

    target_tick = initial.tick_id + 32
    blocked = initial
    while blocked.tick_id < target_tick:
        live_server.send_obin(1, ButtonMask.DOWN)
        live_server.send_obin(3, ButtonMask.UP)
        blocked = live_server.recv_latest_snapshot(
            min_tick=min(target_tick, blocked.tick_id + 4), timeout=2.0
        )

    assert blocked.players[0].y > initial.players[0].y + 120.0
    assert blocked.players[0].y <= welder_2.y - 18.0 + 0.2
    assert abs(blocked.players[2].y - (initial.world.floor.y + 18.0)) < 0.2

    live_server.send_obin(1, ButtonMask.NONE)
    live_server.send_obin(3, ButtonMask.NONE)
