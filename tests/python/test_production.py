import os
import signal
import socket
import subprocess
import time
from collections.abc import Iterator
from contextlib import ExitStack, suppress
from pathlib import Path

import pytest

from overbug_client.protocol import (
    BoardItem,
    ButtonMask,
    GameSnapshot,
    MaterialItem,
    StationState,
    pack_obin,
    parse_obst,
)

# ---------------------------------------------------------------------------
# Test Configuration
# ---------------------------------------------------------------------------

REPO_ROOT = Path(__file__).resolve().parents[2]
SERVER_BIN = Path(os.environ.get("OVERBUG_SERVER_BIN", REPO_ROOT / "build" / "overbug-server"))
TEST_HOST = os.environ.get("OVERBUG_TEST_HOST", "127.0.0.1")

OPEN_MIN_X = 206.0
OPEN_MAX_X = 1068.0
COMP_NAMES = ("resistor", "capacitor", "inductor")


# ---------------------------------------------------------------------------
# UDP Harness & Navigation Helpers
# ---------------------------------------------------------------------------


def _reserve_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((TEST_HOST, 0))
        return sock.getsockname()[1]


def _recv_latest_snapshot(
    sock: socket.socket,
    timeout: float = 2.0,
    min_tick: int = 0,
) -> GameSnapshot:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        remaining = max(0.01, deadline - time.monotonic())
        sock.settimeout(remaining)
        try:
            data, _ = sock.recvfrom(65535)
        except TimeoutError:
            break
        snap = parse_obst(data)
        if snap.tick_id < min_tick:
            continue
        latest = snap
        with ExitStack() as stack:
            sock.setblocking(False)
            stack.callback(sock.setblocking, True)
            with suppress(BlockingIOError):
                while True:
                    newer, _ = sock.recvfrom(65535)
                    parsed = parse_obst(newer)
                    if parsed.tick_id >= latest.tick_id:
                        latest = parsed
        return latest
    raise AssertionError(f"Did not receive OBST with tick_id >= {min_tick} within {timeout}s")


def _station_by_id(snap: GameSnapshot, station_id: str) -> StationState:
    return next(st for st in snap.stations if st.id == station_id)


def _approach_point(station: StationState) -> tuple[float, float]:
    cx = station.x + station.w * 0.5
    cy = station.y + station.h * 0.5
    if station.x < 120.0 and station.y < 500.0:
        # Stand right beside the bin's lower half so bin_resistor is much closer than table_1.
        return (station.x + station.w + 22.0, station.y + station.h - 10.0)
    if station.x > 1050.0 and station.y < 400.0:
        return (station.x - 24.0, cy)
    if station.y < 200.0:
        return (cx, max(206.0, station.y + station.h + 24.0))
    return (cx, station.y - 24.0)


class _ProductionClient:
    """Drives a live overbug-server over UDP OBIN/OBST for integration testing."""

    def __init__(
        self,
        input_sock: socket.socket,
        input_addr: tuple[str, int],
        display_sock: socket.socket,
    ) -> None:
        self.input_sock = input_sock
        self.input_addr = input_addr
        self.display_sock = display_sock
        self.snap = _recv_latest_snapshot(display_sock, min_tick=1)

    def send(self, player_id: int, buttons: ButtonMask) -> None:
        self.input_sock.sendto(pack_obin(player_id, buttons), self.input_addr)

    def wait_ticks(self, ticks: int = 1, timeout: float = 2.0) -> GameSnapshot:
        self.snap = _recv_latest_snapshot(
            self.display_sock,
            timeout=timeout,
            min_tick=self.snap.tick_id + ticks,
        )
        return self.snap

    def move_to(
        self,
        player_id: int,
        x: float | None = None,
        y: float | None = None,
    ) -> None:
        deadline = time.monotonic() + 8.0
        while time.monotonic() < deadline:
            player = self.snap.players[player_id - 1]
            mask = ButtonMask.NONE
            if x is not None and abs(player.x - x) > 5.5:
                mask |= ButtonMask.RIGHT if player.x < x else ButtonMask.LEFT
            if y is not None and abs(player.y - y) > 5.5:
                mask |= ButtonMask.DOWN if player.y < y else ButtonMask.UP
            if mask == ButtonMask.NONE:
                self.send(player_id, ButtonMask.NONE)
                return
            self.send(player_id, mask)
            self.wait_ticks(1)
        self.send(player_id, ButtonMask.NONE)
        raise AssertionError(
            f"Player {player_id} failed to reach ({x}, {y}); "
            f"stuck at ({self.snap.players[player_id - 1].x}, {self.snap.players[player_id - 1].y})"
        )

    def walk_to_station(self, player_id: int, station_id: str) -> GameSnapshot:
        tx, ty = _approach_point(_station_by_id(self.snap, station_id))
        player = self.snap.players[player_id - 1]
        # Exit side pockets (trash / intake) into the obstacle-free central rectangle first.
        if player.x < OPEN_MIN_X:
            self.move_to(player_id, x=OPEN_MIN_X)
        elif player.x > OPEN_MAX_X:
            self.move_to(player_id, x=OPEN_MAX_X)

        # Diagonal travel inside the obstacle-free rectangle [206..1068] x [206..518].
        mid_x = min(max(tx, OPEN_MIN_X), OPEN_MAX_X)
        self.move_to(player_id, x=mid_x, y=ty)
        if tx != mid_x:
            self.move_to(player_id, x=tx)
        return self.wait_ticks(1)

    def tap_action(self, player_id: int) -> GameSnapshot:
        # Send press and immediate release to also exercise rising-edge queueing live.
        self.send(player_id, ButtonMask.ACTION)
        self.send(player_id, ButtonMask.NONE)
        return self.wait_ticks(2)

    def solder_pending(self, player_id: int, station_id: str) -> GameSnapshot:
        saw_mid_progress = False
        deadline = time.monotonic() + 5.0
        with ExitStack() as stack:
            stack.callback(self.send, player_id, ButtonMask.NONE)
            while time.monotonic() < deadline:
                self.send(player_id, ButtonMask.SOLDER)
                snap = self.wait_ticks(1)
                welder = _station_by_id(snap, station_id)
                if 0.0 < welder.progress < 1.0:
                    saw_mid_progress = True
                if welder.pending_material is None:
                    break
        assert saw_mid_progress
        return self.snap

    def wait_verifier(
        self,
        station_id: str,
        *,
        require_progress: bool = False,
    ) -> GameSnapshot:
        saw_progress = False
        deadline = time.monotonic() + 7.0
        while time.monotonic() < deadline:
            snap = self.wait_ticks(2)
            verifier = _station_by_id(snap, station_id)
            if 0.0 < verifier.progress < 1.0:
                saw_progress = True
            if isinstance(verifier.item, BoardItem) and verifier.item.state in ("passed", "failed"):
                break
        if require_progress:
            assert saw_progress
        return self.snap


# ---------------------------------------------------------------------------
# Server Fixture
# ---------------------------------------------------------------------------


def _stop_server(proc: subprocess.Popen[bytes]) -> None:
    if proc.poll() is not None:
        return
    with suppress(ProcessLookupError):
        proc.send_signal(signal.SIGTERM)
    try:
        proc.wait(timeout=3.0)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=2.0)


@pytest.fixture
def live_client() -> Iterator[_ProductionClient]:
    if not SERVER_BIN.exists():
        pytest.fail(f"Server binary not found at {SERVER_BIN}; run `make build` first")

    input_port = _reserve_udp_port()
    with ExitStack() as stack:
        display_sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        display_sock.bind((TEST_HOST, 0))
        display_port = display_sock.getsockname()[1]

        proc = stack.enter_context(
            subprocess.Popen(
                [
                    str(SERVER_BIN),
                    "--players",
                    "2",
                    "--input-port",
                    str(input_port),
                    "--display-host",
                    TEST_HOST,
                    "--display-port",
                    str(display_port),
                ],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
        )
        stack.callback(_stop_server, proc)

        input_sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        yield _ProductionClient(input_sock, (TEST_HOST, input_port), display_sock)


# ---------------------------------------------------------------------------
# Live Production Loop Integration Tests
# ---------------------------------------------------------------------------


def test_live_material_table_staging_and_trash_recycling(live_client: _ProductionClient):
    initial = live_client.snap
    assert len(initial.orders) == 3
    for idx, order in enumerate(initial.orders, start=1):
        assert order.id == idx
        assert order.locked_board_id == 0
        assert 1 <= sum(order.req) <= 4
    assert initial.score == 0
    assert initial.completed == 0
    assert initial.recycled == 0

    # Pick up resistor from bin_resistor.
    live_client.walk_to_station(1, "bin_resistor")
    snap = live_client.tap_action(1)
    assert snap.players[0].held == MaterialItem(component="resistor")

    # Stage onto table_1 and verify OBST reflects station item.
    live_client.walk_to_station(1, "table_1")
    snap = live_client.tap_action(1)
    assert snap.players[0].held is None
    assert _station_by_id(snap, "table_1").item == MaterialItem(component="resistor")

    # Retrieve back from table_1.
    snap = live_client.tap_action(1)
    assert snap.players[0].held == MaterialItem(component="resistor")
    assert _station_by_id(snap, "table_1").item is None

    # Discard at trash and verify recycled counter increments.
    live_client.walk_to_station(1, "trash")
    snap = live_client.tap_action(1)
    assert snap.players[0].held is None
    assert snap.recycled == 1


def _assemble_order_board(
    live_client: _ProductionClient,
    req: tuple[int, int, int],
) -> None:
    expected_counts = [0, 0, 0]
    for comp_idx, needed in enumerate(req):
        component = COMP_NAMES[comp_idx]
        for _ in range(needed):
            live_client.walk_to_station(1, f"bin_{component}")
            snap = live_client.tap_action(1)
            assert snap.players[0].held == MaterialItem(component=component)

            live_client.walk_to_station(1, "welder_1")
            snap = live_client.tap_action(1)
            assert snap.players[0].held is None
            assert _station_by_id(snap, "welder_1").pending_material == MaterialItem(
                component=component
            )

            snap = live_client.solder_pending(1, "welder_1")
            expected_counts[comp_idx] += 1
            welder = _station_by_id(snap, "welder_1")
            assert welder.pending_material is None
            assert welder.progress == 0.0
            assert welder.board == BoardItem(
                board_id=1,
                state="ready_to_test",
                counts=(expected_counts[0], expected_counts[1], expected_counts[2]),
                locked_order_id=0,
            )


def test_live_end_to_end_weld_verify_trash_guard_and_ship(live_client: _ProductionClient):
    # Pick the initial order with the fewest components to keep wall-clock runtime short.
    target_order = min(live_client.snap.orders, key=lambda o: sum(o.req))
    expected_score = 10 + 5 * sum(target_order.req)

    # Spawn a raw board at intake and place it onto welder_1.
    live_client.walk_to_station(1, "intake")
    snap = live_client.tap_action(1)
    assert snap.players[0].held == BoardItem(
        board_id=1, state="raw", counts=(0, 0, 0), locked_order_id=0
    )

    live_client.walk_to_station(1, "welder_1")
    snap = live_client.tap_action(1)
    assert snap.players[0].held is None
    welder = _station_by_id(snap, "welder_1")
    assert welder.board == BoardItem(
        board_id=1, state="soldering", counts=(0, 0, 0), locked_order_id=0
    )
    assert welder.pending_material is None
    assert welder.progress == 0.0

    # Fetch and solder every required component for target_order.
    _assemble_order_board(live_client, target_order.req)

    # Retrieve assembled board and place on verifier_1.
    snap = live_client.tap_action(1)
    assert isinstance(snap.players[0].held, BoardItem)
    assert snap.players[0].held.state == "ready_to_test"

    live_client.walk_to_station(1, "verifier_1")
    snap = live_client.tap_action(1)
    assert snap.players[0].held is None
    assert _station_by_id(snap, "verifier_1").item is not None

    # Walk outside interact distance while verifier inspects automatically for 4s.
    live_client.move_to(1, y=285.0)
    snap = live_client.wait_verifier("verifier_1", require_progress=True)
    verifier = _station_by_id(snap, "verifier_1")
    assert verifier.progress == 0.0
    assert isinstance(verifier.item, BoardItem)
    assert verifier.item.state == "passed"
    assert verifier.item.locked_order_id == target_order.id
    locked_order = next(o for o in snap.orders if o.id == target_order.id)
    assert locked_order.locked_board_id == 1

    # Retrieve passed board and verify trash blocks disposal of order-locked board.
    live_client.walk_to_station(1, "verifier_1")
    snap = live_client.tap_action(1)
    assert isinstance(snap.players[0].held, BoardItem)
    assert snap.players[0].held.state == "passed"

    live_client.walk_to_station(1, "trash")
    snap = live_client.tap_action(1)
    assert isinstance(snap.players[0].held, BoardItem)
    assert snap.players[0].held.board_id == 1
    assert snap.recycled == 0

    # Ship at shipping dock and verify score, completed count, and replacement order.
    live_client.walk_to_station(1, "shipping")
    snap = live_client.tap_action(1)
    assert snap.players[0].held is None
    assert snap.score == expected_score
    assert snap.completed == 1
    assert all(o.id != target_order.id for o in snap.orders)
    assert any(o.id == 4 and o.locked_board_id == 0 for o in snap.orders)


def test_live_verifier_fails_unmatched_board_and_allows_recycling(
    live_client: _ProductionClient,
):
    # Spawn a raw board (0 components, cannot match any 1..4 component order) and verify it.
    live_client.walk_to_station(1, "intake")
    live_client.tap_action(1)
    live_client.walk_to_station(1, "verifier_2")
    live_client.tap_action(1)

    snap = live_client.wait_verifier("verifier_2")
    verifier = _station_by_id(snap, "verifier_2")
    assert isinstance(verifier.item, BoardItem)
    assert verifier.item.state == "failed"
    assert verifier.item.locked_order_id == 0
    assert verifier.progress == 0.0

    # Retrieve failed board and recycle it at trash.
    snap = live_client.tap_action(1)
    assert isinstance(snap.players[0].held, BoardItem)
    assert snap.players[0].held.state == "failed"

    live_client.walk_to_station(1, "trash")
    snap = live_client.tap_action(1)
    assert snap.players[0].held is None
    assert snap.recycled == 1
