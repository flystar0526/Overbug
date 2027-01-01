import json
import socket
import subprocess
import sys
import time
from contextlib import ExitStack
from dataclasses import replace
from pathlib import Path

import pygame
import pytest

from overbug_client.display.app import (
    DisplayConfig,
    bind_display_socket,
    parse_args,
    receive_latest_snapshot,
    run_display,
)
from overbug_client.display.hud import format_remaining_time, stamina_bar_color
from overbug_client.display.primitives import draw_component
from overbug_client.display.renderer import DisplayRenderer
from overbug_client.display.theme import (
    DEFAULT_WELDER_ICON_SIZE,
    PALETTE,
    DisplayFonts,
    DisplayTheme,
    load_fonts,
    load_theme,
    load_welder_icon,
)
from overbug_client.protocol import (
    BoardItem,
    GameSnapshot,
    MaterialItem,
    OrderState,
    PlayerState,
    StationState,
    WorldRect,
    WorldSpec,
)

# ---------------------------------------------------------------------------
# Headless Pygame Fixture
# ---------------------------------------------------------------------------


@pytest.fixture
def headless_pygame(monkeypatch):
    monkeypatch.setenv("SDL_VIDEODRIVER", "dummy")
    with ExitStack() as cleanup:
        pygame.init()
        cleanup.callback(pygame.quit)
        screen = pygame.display.set_mode((1280, 720))
        yield pygame, screen


# ---------------------------------------------------------------------------
# Bundled Asset Loading Tests
# ---------------------------------------------------------------------------


def test_load_welder_icon_from_unrelated_working_directory(headless_pygame, tmp_path, monkeypatch):
    pg, _ = headless_pygame
    monkeypatch.chdir(tmp_path)

    icon = load_welder_icon(pg)

    assert icon is not None
    assert icon.get_size() == DEFAULT_WELDER_ICON_SIZE


def test_load_welder_icon_falls_back_when_missing_or_corrupt(headless_pygame, tmp_path):
    pg, _ = headless_pygame
    missing = tmp_path / "does_not_exist.png"
    corrupt = tmp_path / "corrupt.png"
    corrupt.write_bytes(b"not a valid png")

    assert load_welder_icon(pg, asset_path=missing) is None
    assert load_welder_icon(pg, asset_path=corrupt) is None


# ---------------------------------------------------------------------------
# Snapshot Builders
# ---------------------------------------------------------------------------


def _full_station_layout() -> tuple[StationState, ...]:
    return (
        StationState("bin_resistor", "material_bin", 92, 160, 92, 62, component="resistor"),
        StationState("bin_capacitor", "material_bin", 92, 246, 92, 62, component="capacitor"),
        StationState("bin_inductor", "material_bin", 92, 332, 92, 62, component="inductor"),
        StationState("trash", "trash", 92, 542, 112, 68),
        StationState("intake", "intake", 1058, 542, 112, 68),
        StationState("shipping", "shipping", 1092, 286, 92, 84),
        StationState(
            "welder_1",
            "welder",
            304,
            542,
            132,
            68,
            board=BoardItem(1, "soldering", (1, 0, 0), 0),
            pending_material=MaterialItem("capacitor"),
            progress=0.5,
        ),
        StationState("welder_2", "welder", 474, 542, 132, 68, progress=0.0),
        StationState("welder_3", "welder", 574, 118, 132, 68, progress=0.0),
        StationState(
            "verifier_1",
            "verifier",
            786,
            118,
            136,
            68,
            item=BoardItem(2, "ready_to_test", (1, 1, 0), 0),
            progress=0.75,
        ),
        StationState(
            "verifier_2",
            "verifier",
            954,
            118,
            136,
            68,
            item=BoardItem(3, "failed", (0, 2, 0), 0),
            progress=0.0,
        ),
        StationState("table_1", "table", 230, 118, 100, 60, item=None),
        StationState("table_2", "table", 354, 118, 100, 60, item=MaterialItem("resistor")),
        StationState(
            "table_3",
            "table",
            646,
            542,
            100,
            68,
            item=BoardItem(4, "passed", (1, 1, 1), 1),
        ),
        StationState("table_4", "table", 776, 542, 100, 68, item=None),
        StationState("table_5", "table", 906, 542, 100, 68, item=None),
    )


def _sample_snapshot(*, game_over: bool = False) -> GameSnapshot:
    return GameSnapshot(
        tick_id=42,
        round_id=2,
        players_count=3,
        remaining_ms=95000,
        score=120,
        completed=4,
        recycled=2,
        game_over=game_over,
        world=WorldSpec(
            width=1280.0,
            height=720.0,
            floor=WorldRect(x=70.0, y=96.0, w=1140.0, h=540.0),
        ),
        stations=_full_station_layout(),
        players=(
            PlayerState(1, 320.0, 340.0, 1500, 2000, False, False, MaterialItem("inductor")),
            PlayerState(
                2,
                520.0,
                340.0,
                1200,
                2000,
                True,
                False,
                BoardItem(5, "passed", (1, 0, 1), 1),
            ),
            PlayerState(
                3,
                720.0,
                340.0,
                400,
                2000,
                False,
                True,
                BoardItem(6, "failed", (0, 0, 1), 0),
            ),
        ),
        orders=(
            OrderState(id=1, req=(1, 0, 1), locked_board_id=5),
            OrderState(id=2, req=(2, 1, 0), locked_board_id=0),
        ),
    )


def _surface_has_color_in_rect(
    surface: pygame.Surface,
    rect: tuple[int, int, int, int],
    target: tuple[int, int, int],
) -> bool:
    x0, y0, w, h = rect
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            if surface.get_at((x, y))[:3] == target:
                return True
    return False


def _count_ink_regions(
    surface: pygame.Surface,
    bg: tuple[int, int, int],
) -> tuple[int, list[tuple[int, int]]]:
    """Counts 8-connected non-background pixel regions to detect broken strokes."""
    w, h = surface.get_size()
    inked = {(x, y) for y in range(h) for x in range(w) if surface.get_at((x, y))[:3] != bg}
    visited: set[tuple[int, int]] = set()
    regions = 0
    for start in inked:
        if start in visited:
            continue
        regions += 1
        stack = [start]
        visited.add(start)
        while stack:
            cx, cy = stack.pop()
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    nxt = (cx + dx, cy + dy)
                    if nxt in inked and nxt not in visited:
                        visited.add(nxt)
                        stack.append(nxt)
    return regions, list(inked)


# ---------------------------------------------------------------------------
# Component Vector Primitive Tests
# ---------------------------------------------------------------------------


@pytest.mark.parametrize(
    ("component", "expected_regions"),
    [
        ("resistor", 1),
        ("capacitor", 2),
        ("inductor", 1),
    ],
)
@pytest.mark.parametrize("scale", [0.58, 0.75, 1.0])
def test_draw_component_is_connected_and_horizontally_centered(
    headless_pygame,
    component,
    expected_regions,
    scale,
):
    pg, _ = headless_pygame
    bg = PALETTE["white"]
    canvas = pg.Surface((64, 48))
    canvas.fill(bg)

    draw_component(pg, canvas, component, 32, 24, scale)

    regions, inked = _count_ink_regions(canvas, bg)
    assert regions == expected_regions
    assert inked

    xs = [x for x, _ in inked]
    assert abs((min(xs) + max(xs)) / 2 - 32.0) <= 1.0


def test_draw_component_ignores_non_positive_scale(headless_pygame):
    pg, _ = headless_pygame
    bg = PALETTE["white"]
    canvas = pg.Surface((64, 48))
    canvas.fill(bg)

    draw_component(pg, canvas, "resistor", 32, 24, 0.0)
    draw_component(pg, canvas, "inductor", 32, 24, -1.0)

    regions, inked = _count_ink_regions(canvas, bg)
    assert regions == 0
    assert not inked


# ---------------------------------------------------------------------------
# Scene, HUD, & Overlay Rendering Tests
# ---------------------------------------------------------------------------


def test_renderer_draws_waiting_screen_without_hardcoded_map(headless_pygame):
    pg, screen = headless_pygame
    renderer = DisplayRenderer(pg, screen)

    renderer.draw(None)

    assert screen.get_at((80, 110))[:3] == PALETTE["bg"]
    assert _surface_has_color_in_rect(screen, (340, 280, 600, 160), PALETTE["ink"])


def test_renderer_draws_floor_and_station_from_snapshot_geometry(headless_pygame):
    pg, screen = headless_pygame
    custom_snap = GameSnapshot(
        tick_id=1,
        round_id=1,
        players_count=0,
        remaining_ms=180000,
        score=0,
        completed=0,
        recycled=0,
        game_over=False,
        world=WorldSpec(
            width=1280.0,
            height=720.0,
            floor=WorldRect(x=240.0, y=200.0, w=500.0, h=300.0),
        ),
        stations=(StationState("custom_shipping", "shipping", 300.0, 260.0, 100.0, 80.0),),
        players=(),
        orders=(),
    )
    renderer = DisplayRenderer(pg, screen)

    renderer.draw(custom_snap)

    # Area outside the snapshot floor (where legacy hardcoded map sat) stays background.
    assert screen.get_at((90, 120))[:3] == PALETTE["bg"]
    # Area inside the snapshot floor is rendered with floor color.
    assert screen.get_at((260, 220))[:3] in (PALETTE["floor"], PALETTE["tile"])
    # Custom station renders at its snapshot coordinates.
    assert _surface_has_color_in_rect(screen, (300, 260, 100, 80), PALETTE["green"])


def test_renderer_draws_all_16_stations_and_welder_fallback(headless_pygame):
    pg, screen = headless_pygame
    snap = _sample_snapshot()

    renderer_with_icon = DisplayRenderer(pg, screen, theme=load_theme(pg))
    renderer_with_icon.draw(snap)
    for station in snap.stations:
        rect = (int(station.x), int(station.y), int(station.w), int(station.h))
        assert not all(
            screen.get_at((rect[0] + dx, rect[1] + dy))[:3] == PALETTE["floor"]
            for dx in (10, rect[2] // 2)
            for dy in (10, rect[3] // 2)
        )

    fallback_theme = DisplayTheme(fonts=load_fonts(pg), welder_icon=None)
    renderer_fallback = DisplayRenderer(pg, screen, theme=fallback_theme)
    renderer_fallback.draw(snap)
    assert _surface_has_color_in_rect(screen, (474, 542, 132, 68), PALETTE["ink"])


def test_renderer_draws_dash_halo_and_three_stamina_states(headless_pygame):
    pg, screen = headless_pygame
    snap = _sample_snapshot()
    renderer = DisplayRenderer(pg, screen)

    assert stamina_bar_color(dashing=False, exhausted=False) == PALETTE["accent"]
    assert stamina_bar_color(dashing=True, exhausted=False) == PALETTE["gold"]
    assert stamina_bar_color(dashing=False, exhausted=True) == PALETTE["red"]
    assert format_remaining_time(180000) == "03:00"
    assert format_remaining_time(95000) == "01:35"
    assert format_remaining_time(-500) == "00:00"

    renderer.draw(snap)

    # Player 1 (320, 340): normal stamina bar (accent), no golden Dash halo.
    assert _surface_has_color_in_rect(screen, (301, 364, 38, 6), PALETTE["accent"])
    assert not _surface_has_color_in_rect(screen, (341, 336, 6, 8), PALETTE["gold_glow"])

    # Player 2 (520, 340): dashing stamina bar (gold) + golden Dash halo.
    assert _surface_has_color_in_rect(screen, (501, 364, 38, 6), PALETTE["gold"])
    assert _surface_has_color_in_rect(screen, (494, 314, 52, 52), PALETTE["gold_glow"])

    # Player 3 (720, 340): exhausted stamina bar (red).
    assert _surface_has_color_in_rect(screen, (701, 364, 38, 6), PALETTE["red"])


def test_renderer_draws_orders_hud_and_game_over_overlay(headless_pygame):
    pg, screen = headless_pygame
    rendered_texts: list[str] = []

    class RecordingFont:
        def __init__(self, inner):
            self._inner = inner

        def render(self, text, antialias, color):
            rendered_texts.append(text)
            return self._inner.render(text, antialias, color)

    base_fonts = load_fonts(pg)
    spy_fonts = DisplayFonts(
        regular=RecordingFont(base_fonts.regular),
        small=RecordingFont(base_fonts.small),
        mid=RecordingFont(base_fonts.mid),
        big=RecordingFont(base_fonts.big),
    )
    theme = DisplayTheme(fonts=spy_fonts, welder_icon=load_welder_icon(pg))
    renderer = DisplayRenderer(pg, screen, theme=theme)

    snap = _sample_snapshot(game_over=True)
    renderer.draw(snap)

    # Verify Material Bin badges use canonical R/C/L symbols (inductor -> L, not I).
    assert "R" in rendered_texts
    assert "C" in rendered_texts
    assert "L" in rendered_texts

    # Verify HUD, Order labels, and Game Over stats + restart hint were rendered.
    assert "Score 120" in rendered_texts
    assert "Round 2" in rendered_texts
    assert "01:35" in rendered_texts
    assert "Order 1" in rendered_texts
    assert "Order 2" in rendered_texts
    assert "Final score: 120" in rendered_texts
    assert "Boards shipped: 4" in rendered_texts
    assert "Recycled items: 2" in rendered_texts
    assert "Hold ACTION + SOLDER to play again" in rendered_texts

    # Verify Game Over panel fills its interior with white and darkens the backdrop.
    assert screen.get_at((350, 220))[:3] == PALETTE["white"]
    assert screen.get_at((20, 20))[:3] != PALETTE["bg"]

    # Also verify non-game-over snapshot renders locked order highlight without panel.
    rendered_texts.clear()
    renderer.draw(replace(snap, game_over=False))
    assert "Hold ACTION + SOLDER to play again" not in rendered_texts
    assert _surface_has_color_in_rect(screen, (292, 18, 184, 64), PALETTE["order_locked_fill"])


# ---------------------------------------------------------------------------
# CLI Parsing, UDP Draining, & Entry Point Tests
# ---------------------------------------------------------------------------


def _obst_payload(tick_id: int) -> bytes:
    return json.dumps(
        {
            "packet_id": "OBST",
            "tick_id": tick_id,
            "round_id": 1,
            "players_count": 1,
            "remaining_ms": 180000,
            "score": 10,
            "completed": 0,
            "recycled": 0,
            "game_over": False,
            "world": {
                "width": 1280.0,
                "height": 720.0,
                "floor": {"x": 70.0, "y": 96.0, "w": 1140.0, "h": 540.0},
            },
            "stations": [
                {
                    "id": "verifier_1",
                    "type": "verifier",
                    "x": 786.0,
                    "y": 118.0,
                    "w": 136.0,
                    "h": 68.0,
                    "item": None,
                    "progress": 0.0,
                }
            ],
            "players": [
                {
                    "id": 1,
                    "x": 560.0,
                    "y": 370.0,
                    "stamina_ms": 2000,
                    "stamina_max_ms": 2000,
                    "dashing": False,
                    "exhausted": False,
                    "held": None,
                }
            ],
            "orders": [{"id": 1, "req": [1, 0, 0], "locked_board_id": 0}],
        }
    ).encode("utf-8")


def test_parse_args_defaults_and_overrides():
    assert parse_args([]) == DisplayConfig(host="0.0.0.0", port=17667)
    assert parse_args(["--host", "127.0.0.1", "--port", "18000"]) == DisplayConfig(
        host="127.0.0.1", port=18000
    )


@pytest.mark.parametrize(
    "argv",
    [
        ["--port", "0"],
        ["--port", "-1"],
        ["--port", "65536"],
        ["--port", "not-a-port"],
        ["--host", ""],
        ["--host", "   "],
    ],
)
def test_parse_args_rejects_invalid_options(argv):
    with pytest.raises(SystemExit) as exc_info:
        parse_args(argv)
    assert exc_info.value.code != 0


def test_receive_latest_snapshot_drains_queue_to_newest_packet():
    with (
        bind_display_socket("127.0.0.1", 0) as recv_sock,
        socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as send_sock,
    ):
        addr = recv_sock.getsockname()
        for tick in (10, 11, 12):
            send_sock.sendto(_obst_payload(tick), addr)
        time.sleep(0.02)

        latest = receive_latest_snapshot(recv_sock, None)
        assert latest is not None
        assert latest.tick_id == 12

        # Empty subsequent drain preserves the current snapshot.
        assert receive_latest_snapshot(recv_sock, latest) is latest


def test_receive_latest_snapshot_ignores_malformed_datagrams():
    with (
        bind_display_socket("127.0.0.1", 0) as recv_sock,
        socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as send_sock,
    ):
        addr = recv_sock.getsockname()
        legacy_station = json.dumps(
            {
                **json.loads(_obst_payload(4).decode("utf-8")),
                "stations": [
                    {
                        "id": "v1",
                        "type": "verification_computer",
                        "x": 0.0,
                        "y": 0.0,
                        "w": 10.0,
                        "h": 10.0,
                    }
                ],
            }
        ).encode("utf-8")

        non_finite = json.dumps(
            {
                **json.loads(_obst_payload(6).decode("utf-8")),
                "world": {
                    "width": float("nan"),
                    "height": 720.0,
                    "floor": {"x": 70.0, "y": 96.0, "w": 1140.0, "h": 540.0},
                },
            }
        ).encode("utf-8")
        extreme_world = json.dumps(
            {
                **json.loads(_obst_payload(7).decode("utf-8")),
                "world": {
                    "width": 999999.0,
                    "height": 720.0,
                    "floor": {"x": 70.0, "y": 96.0, "w": 1140.0, "h": 540.0},
                },
            }
        ).encode("utf-8")

        for raw in (
            b"\xff\xfe\xfd",
            b"{broken json",
            b'{"packet_id":"OTHER"}',
            legacy_station,
            _obst_payload(5),
            non_finite,
            extreme_world,
            b"OBIN\x01\x00",
            b"trailing garbage",
        ):
            send_sock.sendto(raw, addr)
        time.sleep(0.02)

        snap = receive_latest_snapshot(recv_sock, None)
        assert snap is not None
        assert snap.tick_id == 5

        send_sock.sendto(b"still malformed", addr)
        time.sleep(0.02)
        assert receive_latest_snapshot(recv_sock, snap) is snap


def test_run_display_headless_and_cli_help(monkeypatch):
    monkeypatch.setenv("SDL_VIDEODRIVER", "dummy")

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]

    exit_code = run_display(DisplayConfig(host="127.0.0.1", port=port), max_frames=2)
    assert exit_code == 0

    script_bin = Path(sys.executable).parent / "overbug-display"
    cmd = (
        [str(script_bin), "--help"]
        if script_bin.exists()
        else [
            sys.executable,
            "-m",
            "overbug_client.display.app",
            "--help",
        ]
    )
    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    assert proc.returncode == 0
    assert "--host" in proc.stdout
    assert "--port" in proc.stdout
