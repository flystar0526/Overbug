import time
from collections.abc import Iterator

from server_harness import ServerHandle, running_server

from overbug_client.protocol import ButtonMask, GameSnapshot, PlayerState

# ---------------------------------------------------------------------------
# Test Configuration
# ---------------------------------------------------------------------------

SEND_INTERVAL_S = 0.02
STEP_MS = 50
ROUND_MS = 180_000
STAMINA_MAX_MS = 2000
STAMINA_RECOVER_MS = 600
DASH_CLEARANCE_MAX_X = 950.0


# ---------------------------------------------------------------------------
# Snapshot Streaming Helpers
# ---------------------------------------------------------------------------


def _stream_snapshots(
    srv: ServerHandle,
    buttons: ButtonMask,
    duration_s: float,
) -> Iterator[GameSnapshot]:
    """Streams OBIN input for duration_s and yields each received OBST snapshot."""
    deadline = time.monotonic() + duration_s
    next_send = time.monotonic()

    while time.monotonic() < deadline:
        now = time.monotonic()
        if now >= next_send:
            srv.send_obin(1, buttons)
            next_send = now + SEND_INTERVAL_S

        snap = srv.try_recv_snapshot(timeout=0.015)
        if snap is not None:
            yield snap


def _sample_eastward_dx(
    prev_snap: GameSnapshot | None,
    snap: GameSnapshot,
    *,
    expect_dashing: bool,
) -> float | None:
    """Returns single-tick eastward displacement when both snapshots match expect_dashing."""
    if prev_snap is None or snap.tick_id - prev_snap.tick_id != 1:
        return None

    prev_player = prev_snap.players[0]
    player = snap.players[0]
    if (
        prev_player.dashing != expect_dashing
        or player.dashing != expect_dashing
        or player.x >= DASH_CLEARANCE_MAX_X
    ):
        return None

    dx = player.x - prev_player.x
    return dx if dx > 0.0 else None


# ---------------------------------------------------------------------------
# Dash & Stamina Live UDP Integration Tests
# ---------------------------------------------------------------------------


def _assert_opposite_keys_no_dash(srv: ServerHandle) -> None:
    opposite_mask = ButtonMask.LEFT | ButtonMask.RIGHT | ButtonMask.SOLDER
    saw_snap = False
    for snap in _stream_snapshots(srv, opposite_mask, 0.25):
        saw_snap = True
        player = snap.players[0]
        assert not player.dashing
        assert not player.exhausted
        assert player.stamina_ms == STAMINA_MAX_MS
    assert saw_snap, "Expected OBST snapshots while holding opposite keys"


def _collect_walk_dx(srv: ServerHandle) -> list[float]:
    samples: list[float] = []
    prev_snap: GameSnapshot | None = None
    for snap in _stream_snapshots(srv, ButtonMask.RIGHT, 0.35):
        dx = _sample_eastward_dx(prev_snap, snap, expect_dashing=False)
        if dx is not None:
            samples.append(dx)
        prev_snap = snap
    return samples


def _dash_to_exhaustion(srv: ServerHandle, dash_mask: ButtonMask) -> list[float]:
    samples: list[float] = []
    saw_dashing = False
    exhausted_player: PlayerState | None = None
    prev_snap: GameSnapshot | None = None

    for snap in _stream_snapshots(srv, dash_mask, 3.0):
        player = snap.players[0]
        if player.dashing:
            saw_dashing = True
        dx = _sample_eastward_dx(prev_snap, snap, expect_dashing=True)
        if dx is not None:
            samples.append(dx)
        prev_snap = snap

        if player.stamina_ms == 0 and player.exhausted:
            exhausted_player = player
            break

    assert saw_dashing, "Expected dashing=True while holding RIGHT | SOLDER"
    assert len(samples) >= 3, f"Not enough dash samples: {samples}"
    assert exhausted_player is not None, "Stamina did not reach 0 ms / exhausted within 3.0s"
    assert not exhausted_player.dashing, "Expected dashing=False once exhausted at 0 ms"
    return samples


def _assert_exhausted_recovery(srv: ServerHandle, dash_mask: ButtonMask) -> None:
    last_stamina = 0
    saw_hold_snap = False
    for snap in _stream_snapshots(srv, dash_mask, 0.40):
        saw_hold_snap = True
        player = snap.players[0]
        assert not player.dashing, f"Exhausted player dashed at {player.stamina_ms} ms"
        assert player.stamina_ms >= last_stamina, (
            f"Expected monotonic Stamina regen, dropped {last_stamina} -> {player.stamina_ms}"
        )
        if player.stamina_ms < STAMINA_RECOVER_MS:
            assert player.exhausted
        last_stamina = player.stamina_ms
    assert saw_hold_snap, "Expected OBST snapshots while holding Dash when exhausted"

    recovered_at_ms: int | None = None
    for snap in _stream_snapshots(srv, ButtonMask.NONE, 2.5):
        player = snap.players[0]
        assert player.stamina_ms >= last_stamina, (
            f"Expected monotonic Stamina regen, dropped {last_stamina} -> {player.stamina_ms}"
        )
        last_stamina = player.stamina_ms

        if player.stamina_ms < STAMINA_RECOVER_MS:
            assert player.exhausted, (
                f"Exhausted cleared prematurely at {player.stamina_ms} ms "
                f"(< {STAMINA_RECOVER_MS} ms)"
            )
        elif not player.exhausted:
            recovered_at_ms = player.stamina_ms
            break

    assert recovered_at_ms is not None, "Exhausted did not clear during Stamina recovery"
    assert recovered_at_ms >= STAMINA_RECOVER_MS


def test_live_dash_speed_exhaustion_and_hysteresis_recovery():
    with running_server(players=1) as srv:
        initial = srv.recv_next_snapshot()
        player0 = initial.players[0]
        assert player0.stamina_max_ms == STAMINA_MAX_MS
        assert player0.stamina_ms == STAMINA_MAX_MS
        assert not player0.dashing
        assert not player0.exhausted

        _assert_opposite_keys_no_dash(srv)

        walk_samples = _collect_walk_dx(srv)
        assert len(walk_samples) >= 2, f"Not enough walk samples: {walk_samples}"
        avg_walk = sum(walk_samples) / len(walk_samples)

        dash_mask = ButtonMask.RIGHT | ButtonMask.SOLDER
        dash_samples = _dash_to_exhaustion(srv, dash_mask)
        avg_dash = sum(dash_samples) / len(dash_samples)
        speed_ratio = avg_dash / avg_walk
        assert speed_ratio >= 1.6, (
            f"Expected Dash speed >= 1.6x walk, got {speed_ratio:.2f}x "
            f"({avg_dash:.2f} vs {avg_walk:.2f} px/tick)"
        )

        _assert_exhausted_recovery(srv, dash_mask)


# ---------------------------------------------------------------------------
# Timed Round Status Live UDP Integration Tests
# ---------------------------------------------------------------------------


def test_live_obst_reports_round_metadata_and_decreasing_remaining_ms():
    with running_server(players=2) as srv:
        first = srv.recv_next_snapshot()
        assert first.round_id == 1
        assert not first.game_over
        assert 0 < first.remaining_ms <= ROUND_MS
        assert len(first.players) == 2
        for player in first.players:
            assert player.stamina_max_ms == STAMINA_MAX_MS
            assert player.stamina_ms == STAMINA_MAX_MS
            assert not player.dashing
            assert not player.exhausted

        later = first
        deadline = time.monotonic() + 2.0
        while later.tick_id - first.tick_id < 5 and time.monotonic() < deadline:
            snap = srv.try_recv_snapshot(timeout=0.5)
            if snap is not None:
                later = snap

        tick_delta = later.tick_id - first.tick_id
        assert tick_delta >= 5, f"Expected at least 5 ticks to advance, got {tick_delta}"
        assert later.round_id == 1
        assert not later.game_over
        assert later.remaining_ms < first.remaining_ms
        assert first.remaining_ms - later.remaining_ms == tick_delta * STEP_MS
