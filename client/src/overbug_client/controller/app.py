"""CLI entry point and Pygame/UDP application loop for overbug-controller."""

from __future__ import annotations

import argparse
import socket
import sys
from collections.abc import Sequence
from contextlib import ExitStack, suppress
from dataclasses import dataclass
from typing import Any

from overbug_client.controller.keymap import (
    FONT_SIZE,
    WINDOW_TITLE,
    build_key_map,
    draw_controller_window,
    window_size,
)
from overbug_client.controller.state import ControllerState
from overbug_client.protocol import DEFAULT_INPUT_PORT, MAX_PLAYERS

# ---------------------------------------------------------------------------
# Configuration Constants & Model
# ---------------------------------------------------------------------------

DEFAULT_HZ = 60
MIN_HZ = 1
MAX_HZ = 1000
MIN_PORT = 1
MAX_PORT = 65535
DEFAULT_PLAYERS = "1,2,3,4"


@dataclass(frozen=True)
class ControllerConfig:
    server: str
    port: int
    hz: int
    players: tuple[int, ...]


# ---------------------------------------------------------------------------
# CLI Parsing & Validation
# ---------------------------------------------------------------------------


def parse_players(raw: str) -> tuple[int, ...]:
    """Parses a comma-separated subset of player IDs (1..4) into a sorted tuple."""
    parts = [part.strip() for part in raw.split(",")]
    if not parts or any(not part for part in parts):
        raise ValueError("--players must be a comma-separated list such as 2,3,4")

    player_ids: set[int] = set()
    for part in parts:
        try:
            player_id = int(part)
        except ValueError as exc:
            raise ValueError("--players must be a comma-separated list such as 2,3,4") from exc
        if not 1 <= player_id <= MAX_PLAYERS:
            raise ValueError(f"--players IDs must be between 1 and {MAX_PLAYERS}")
        player_ids.add(player_id)

    return tuple(sorted(player_ids))


def parse_args(argv: Sequence[str] | None = None) -> ControllerConfig:
    """Parses and validates CLI arguments for overbug-controller."""
    parser = argparse.ArgumentParser(
        prog="overbug-controller",
        description="Send simultaneous Overbug OBIN input for up to four keyboard players.",
    )
    parser.add_argument("--server", required=True, help="server IP address or hostname")
    parser.add_argument(
        "--port",
        type=int,
        default=DEFAULT_INPUT_PORT,
        help=f"server UDP input port (default: {DEFAULT_INPUT_PORT})",
    )
    parser.add_argument(
        "--hz",
        type=int,
        default=DEFAULT_HZ,
        help=f"frame rate for resending unchanged player masks (default: {DEFAULT_HZ})",
    )
    parser.add_argument(
        "--players",
        default=DEFAULT_PLAYERS,
        help="comma-separated player IDs (1..4) controlled by this window (default: 1,2,3,4)",
    )
    args = parser.parse_args(argv)

    server = args.server.strip()
    if not server or any(ch.isspace() for ch in server):
        parser.error("--server must be a non-empty host or IP without spaces")
    if not MIN_PORT <= args.port <= MAX_PORT:
        parser.error(f"--port must be between {MIN_PORT} and {MAX_PORT}")
    if not MIN_HZ <= args.hz <= MAX_HZ:
        parser.error(f"--hz must be between {MIN_HZ} and {MAX_HZ}")

    try:
        players = parse_players(args.players)
    except ValueError as exc:
        parser.error(str(exc))

    return ControllerConfig(
        server=server,
        port=args.port,
        hz=args.hz,
        players=players,
    )


# ---------------------------------------------------------------------------
# Pygame Event Dispatch
# ---------------------------------------------------------------------------


def dispatch_pygame_event(event: Any, state: ControllerState, pygame_mod: Any) -> bool:
    """Routes one Pygame event to ControllerState; returns False when the app should exit."""
    if event.type == pygame_mod.QUIT:
        return False
    if event.type == pygame_mod.KEYDOWN and event.key == pygame_mod.K_ESCAPE:
        return False
    if event.type == pygame_mod.KEYDOWN:
        state.on_key_down(event.key)
        return True
    if event.type == pygame_mod.KEYUP:
        state.on_key_up(event.key)
        return True
    if event.type == pygame_mod.WINDOWFOCUSLOST:
        state.on_focus_lost()
        return True
    if event.type == pygame_mod.WINDOWFOCUSGAINED:
        state.on_focus_gained(pygame_mod.key.get_pressed())
        return True
    return True


# ---------------------------------------------------------------------------
# Application Loop & Entry Point
# ---------------------------------------------------------------------------


def _import_pygame() -> Any | None:
    try:
        import pygame
    except ImportError:
        print(
            "pygame-ce is required. Install dependencies with: uv sync --project client",
            file=sys.stderr,
        )
        return None
    return pygame


def _release_on_exit(state: ControllerState) -> None:
    with suppress(OSError):
        state.release_all()


def _run_event_loop(
    screen: Any,
    font: Any,
    clock: Any,
    state: ControllerState,
    hz: int,
    pygame_mod: Any,
) -> None:
    while True:
        for event in pygame_mod.event.get():
            if not dispatch_pygame_event(event, state, pygame_mod):
                return
        state.end_frame()
        draw_controller_window(screen, font, state.player_ids, state.masks, pygame_mod)
        clock.tick(hz)


def run_controller(config: ControllerConfig) -> int:
    """Runs the Pygame controller window and sends OBIN packets over UDP."""
    pygame = _import_pygame()
    if pygame is None:
        return 1

    server_addr = (config.server, config.port)
    with ExitStack() as cleanup:
        sock = cleanup.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        pygame.init()
        cleanup.callback(pygame.quit)

        pygame.display.set_caption(WINDOW_TITLE)
        screen = pygame.display.set_mode(window_size(len(config.players)))
        font = pygame.font.Font(None, FONT_SIZE)
        clock = pygame.time.Clock()

        def _send_udp(payload: bytes) -> None:
            sock.sendto(payload, server_addr)

        key_map = build_key_map(config.players, pygame)
        state = ControllerState(config.players, _send_udp, key_map)
        cleanup.callback(_release_on_exit, state)

        with suppress(KeyboardInterrupt):
            _run_event_loop(screen, font, clock, state, config.hz, pygame)

    return 0


def main(argv: Sequence[str] | None = None) -> int:
    """CLI entry point for overbug-controller."""
    config = parse_args(argv)
    return run_controller(config)


if __name__ == "__main__":
    raise SystemExit(main())
