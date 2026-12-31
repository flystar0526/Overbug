"""Scene rendering orchestration driven strictly by typed OBST snapshots."""

from __future__ import annotations

from typing import Any

from overbug_client.display.hud import (
    draw_game_over_overlay,
    draw_hud,
    draw_orders,
    draw_player,
    draw_waiting_overlay,
)
from overbug_client.display.primitives import draw_station
from overbug_client.display.theme import PALETTE, DisplayTheme, load_theme
from overbug_client.protocol import GameSnapshot, WorldRect

# ---------------------------------------------------------------------------
# Floor Grid Constants
# ---------------------------------------------------------------------------

FLOOR_TILE_STEP = 40


# ---------------------------------------------------------------------------
# Scene Renderer
# ---------------------------------------------------------------------------


class DisplayRenderer:
    """Stateless renderer that draws the factory floor, Stations, players, and HUD from OBST."""

    def __init__(
        self,
        pygame_mod: Any,
        surface: Any,
        *,
        theme: DisplayTheme | None = None,
    ) -> None:
        self._pygame = pygame_mod
        self._surface = surface
        self._theme = theme if theme is not None else load_theme(pygame_mod)

    def set_surface(self, surface: Any) -> None:
        """Updates the target Pygame surface (for example after adapting to world dimensions)."""
        self._surface = surface

    def draw(self, snapshot: GameSnapshot | None) -> None:
        """Draws either the waiting screen or the complete scene for the given OBST snapshot."""
        self._surface.fill(PALETTE["bg"])
        if snapshot is None:
            draw_waiting_overlay(self._surface, self._theme.fonts)
            return

        self._draw_floor(snapshot.world.floor)
        for station in snapshot.stations:
            draw_station(self._pygame, self._surface, self._theme, station)
        for player in snapshot.players:
            draw_player(self._pygame, self._surface, self._theme.fonts, player)

        draw_orders(self._pygame, self._surface, self._theme.fonts, snapshot.orders)
        draw_hud(self._pygame, self._surface, self._theme.fonts, snapshot)

        if snapshot.game_over:
            draw_game_over_overlay(self._pygame, self._surface, self._theme.fonts, snapshot)

    def _draw_floor(self, floor: WorldRect) -> None:
        rect = self._pygame.Rect(int(floor.x), int(floor.y), int(floor.w), int(floor.h))
        self._pygame.draw.rect(self._surface, PALETTE["floor"], rect, border_radius=18)
        self._pygame.draw.rect(self._surface, PALETTE["floor_border"], rect, 4, border_radius=18)

        for x in range(rect.x, rect.right, FLOOR_TILE_STEP):
            self._pygame.draw.line(self._surface, PALETTE["tile"], (x, rect.y), (x, rect.bottom), 1)
        for y in range(rect.y, rect.bottom, FLOOR_TILE_STEP):
            self._pygame.draw.line(self._surface, PALETTE["tile"], (rect.x, y), (rect.right, y), 1)
