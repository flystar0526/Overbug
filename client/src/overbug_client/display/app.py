"""CLI entry point, UDP OBST receiver, and Pygame event loop for overbug-display."""

from __future__ import annotations

import argparse
import math
import socket
import sys
from collections.abc import Sequence
from contextlib import ExitStack, suppress
from dataclasses import dataclass
from typing import Any

from overbug_client.display.renderer import DisplayRenderer
from overbug_client.display.theme import DEFAULT_WINDOW_SIZE
from overbug_client.protocol import (
    DEFAULT_DISPLAY_PORT,
    GameSnapshot,
    ProtocolError,
    parse_obst,
)

# ---------------------------------------------------------------------------
# Runtime Defaults & Configuration
# ---------------------------------------------------------------------------

DEFAULT_LISTEN_HOST = "0.0.0.0"
DEFAULT_FPS = 60
UDP_BUFFER_SIZE = 65535
MIN_UDP_PORT = 1
MAX_UDP_PORT = 65535
MAX_WINDOW_DIMENSION = 8192


@dataclass(frozen=True)
class DisplayConfig:
    host: str
    port: int


def parse_args(argv: Sequence[str] | None = None) -> DisplayConfig:
    """Parses and validates CLI options for the Overbug display client."""
    parser = argparse.ArgumentParser(
        prog="overbug-display",
        description="Overbug stateless display client",
    )
    parser.add_argument(
        "--host",
        default=DEFAULT_LISTEN_HOST,
        help=f"UDP host interface to bind (default: {DEFAULT_LISTEN_HOST})",
    )
    parser.add_argument(
        "--port",
        type=int,
        default=DEFAULT_DISPLAY_PORT,
        help=f"UDP port for OBST snapshots (default: {DEFAULT_DISPLAY_PORT})",
    )
    args = parser.parse_args(argv)

    host = args.host.strip()
    if not host:
        parser.error("--host must not be empty")
    if not MIN_UDP_PORT <= args.port <= MAX_UDP_PORT:
        parser.error(f"--port must be between {MIN_UDP_PORT} and {MAX_UDP_PORT}, got {args.port}")

    return DisplayConfig(host=host, port=args.port)


# ---------------------------------------------------------------------------
# Non-Blocking UDP OBST Receiver
# ---------------------------------------------------------------------------


def bind_display_socket(host: str, port: int) -> socket.socket:
    """Binds a non-blocking IPv4 UDP socket for receiving OBST snapshots."""
    with ExitStack() as cleanup:
        sock = cleanup.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        sock.bind((host, port))
        sock.setblocking(False)
        cleanup.pop_all()
        return sock


def _is_renderable_snapshot(snapshot: GameSnapshot) -> bool:
    world = snapshot.world
    floor = world.floor
    if not all(
        math.isfinite(val)
        for val in (world.width, world.height, floor.x, floor.y, floor.w, floor.h)
    ):
        return False
    if not (1.0 <= world.width <= MAX_WINDOW_DIMENSION):
        return False
    if not (1.0 <= world.height <= MAX_WINDOW_DIMENSION):
        return False

    for station in snapshot.stations:
        if not all(
            math.isfinite(val)
            for val in (station.x, station.y, station.w, station.h, station.progress)
        ):
            return False

    return all(math.isfinite(player.x) and math.isfinite(player.y) for player in snapshot.players)


def receive_latest_snapshot(
    sock: socket.socket,
    current: GameSnapshot | None,
) -> GameSnapshot | None:
    """Drains all queued UDP datagrams and returns the newest valid OBST snapshot."""
    latest = current
    with suppress(BlockingIOError):
        while True:
            data, _addr = sock.recvfrom(UDP_BUFFER_SIZE)
            with suppress(ProtocolError):
                candidate = parse_obst(data)
                if _is_renderable_snapshot(candidate):
                    latest = candidate
    return latest


# ---------------------------------------------------------------------------
# Pygame Event Loop & Entry Point
# ---------------------------------------------------------------------------


def _target_window_size(
    snapshot: GameSnapshot | None,
    current_size: tuple[int, int],
) -> tuple[int, int]:
    if snapshot is None:
        return current_size
    if not (math.isfinite(snapshot.world.width) and math.isfinite(snapshot.world.height)):
        return current_size
    width = int(snapshot.world.width)
    height = int(snapshot.world.height)
    if not (1 <= width <= MAX_WINDOW_DIMENSION and 1 <= height <= MAX_WINDOW_DIMENSION):
        return current_size
    return (width, height)


def _should_quit(pygame_mod: Any) -> bool:
    for event in pygame_mod.event.get():
        if event.type == pygame_mod.QUIT:
            return True
        if event.type == pygame_mod.KEYDOWN and event.key == pygame_mod.K_ESCAPE:
            return True
    return False


def _resize_window(
    pygame_mod: Any,
    renderer: DisplayRenderer,
    current_size: tuple[int, int],
    desired_size: tuple[int, int],
) -> tuple[int, int]:
    if desired_size == current_size:
        return current_size
    with suppress(pygame_mod.error):
        screen = pygame_mod.display.set_mode(desired_size)
        renderer.set_surface(screen)
        return desired_size
    return current_size


def run_display(config: DisplayConfig, *, max_frames: int | None = None) -> int:
    """Runs the stateless Pygame display loop until closed or max_frames is reached."""
    import pygame

    try:
        sock = bind_display_socket(config.host, config.port)
    except OSError as exc:
        print(
            f"overbug-display: failed to bind {config.host}:{config.port}: {exc}", file=sys.stderr
        )
        return 1

    with ExitStack() as cleanup:
        cleanup.enter_context(sock)
        pygame.init()
        cleanup.callback(pygame.quit)

        window_size = DEFAULT_WINDOW_SIZE
        screen = pygame.display.set_mode(window_size)
        pygame.display.set_caption("Overbug Display")
        clock = pygame.time.Clock()
        renderer = DisplayRenderer(pygame, screen)

        snapshot: GameSnapshot | None = None
        frames = 0

        while not _should_quit(pygame):
            snapshot = receive_latest_snapshot(sock, snapshot)
            desired_size = _target_window_size(snapshot, window_size)
            window_size = _resize_window(pygame, renderer, window_size, desired_size)

            renderer.draw(snapshot)
            pygame.display.flip()
            clock.tick(DEFAULT_FPS)

            frames += 1
            if max_frames is not None and frames >= max_frames:
                break

    return 0


def main(argv: Sequence[str] | None = None) -> int:
    """CLI entry point for overbug-display."""
    config = parse_args(argv)
    try:
        return run_display(config)
    except KeyboardInterrupt:
        return 0
    except OSError as exc:
        print(f"overbug-display: network error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
