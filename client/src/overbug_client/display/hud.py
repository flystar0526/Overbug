"""Player overlays, Orders bar, Round HUD, waiting screen, and Game Over panel."""

from __future__ import annotations

from collections.abc import Sequence
from typing import Any

from overbug_client.display.primitives import draw_component, draw_item, draw_label
from overbug_client.display.theme import (
    COMPONENT_ORDER,
    PALETTE,
    PLAYER_COLORS,
    Color,
    DisplayFonts,
)
from overbug_client.protocol import GameSnapshot, OrderState, PlayerState

# ---------------------------------------------------------------------------
# HUD Formatting & Color Helpers
# ---------------------------------------------------------------------------

STAMINA_BAR_WIDTH = 38
STAMINA_BAR_HEIGHT = 6
GAME_OVER_RESTART_HINT = "Hold ACTION + SOLDER to play again"


def stamina_bar_color(dashing: bool, exhausted: bool) -> Color:
    """Returns the Stamina bar fill color across normal, dashing, and exhausted states."""
    if dashing:
        return PALETTE["gold"]
    if exhausted:
        return PALETTE["red"]
    return PALETTE["accent"]


def format_remaining_time(remaining_ms: int) -> str:
    """Formats remaining Round milliseconds into an MM:SS countdown string."""
    total_seconds = max(0, remaining_ms) // 1000
    return f"{total_seconds // 60:02d}:{total_seconds % 60:02d}"


# ---------------------------------------------------------------------------
# Player, Dash Halo, & Stamina Bar
# ---------------------------------------------------------------------------


def draw_dash_halo(pygame_mod: Any, surface: Any, x: int, y: int) -> None:
    """Draws a golden halo around a dashing player."""
    pygame_mod.draw.circle(surface, PALETTE["gold_glow"], (x, y), 24, 3)
    pygame_mod.draw.circle(surface, PALETTE["gold"], (x, y), 21, 2)


def draw_stamina_bar(pygame_mod: Any, surface: Any, player: PlayerState) -> None:
    """Draws a player's three-state Stamina bar below their sprite."""
    x = int(player.x)
    y = int(player.y)
    stamina_max = max(1, player.stamina_max_ms)
    stamina = max(0, min(stamina_max, player.stamina_ms))
    ratio = stamina / stamina_max
    fill_color = stamina_bar_color(dashing=player.dashing, exhausted=player.exhausted)

    bg = pygame_mod.Rect(
        x - STAMINA_BAR_WIDTH // 2,
        y + 24,
        STAMINA_BAR_WIDTH,
        STAMINA_BAR_HEIGHT,
    )
    pygame_mod.draw.rect(surface, PALETTE["stamina_track"], bg, border_radius=3)
    if ratio > 0.0:
        fill_w = min(STAMINA_BAR_WIDTH, max(2, round(STAMINA_BAR_WIDTH * ratio)))
        fg = pygame_mod.Rect(bg.x, bg.y, fill_w, STAMINA_BAR_HEIGHT)
        pygame_mod.draw.rect(surface, fill_color, fg, border_radius=3)
    pygame_mod.draw.rect(surface, PALETTE["line"], bg, 1, border_radius=3)


def draw_player(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    player: PlayerState,
) -> None:
    """Draws a player avatar, Dash halo when active, Stamina bar, and held item."""
    x = int(player.x)
    y = int(player.y)
    body_color = PLAYER_COLORS[(player.id - 1) % len(PLAYER_COLORS)]

    if player.dashing:
        draw_dash_halo(pygame_mod, surface, x, y)

    pygame_mod.draw.circle(surface, PALETTE["player_shadow"], (x, y + 5), 18)
    pygame_mod.draw.circle(surface, body_color, (x, y), 18)
    pygame_mod.draw.circle(surface, PALETTE["player_skin"], (x, y - 8), 9)
    pygame_mod.draw.circle(surface, PALETTE["ink"], (x - 3, y - 10), 2)
    pygame_mod.draw.circle(surface, PALETTE["ink"], (x + 4, y - 10), 2)

    label = fonts.small.render(f"P{player.id}", True, PALETTE["white"])
    surface.blit(label, (x - 9, y + 1))

    draw_stamina_bar(pygame_mod, surface, player)
    draw_item(pygame_mod, surface, fonts, player.held, x - 14, y - 46, 0.75)


# ---------------------------------------------------------------------------
# Orders Bar & Bottom Round HUD
# ---------------------------------------------------------------------------


def draw_orders(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    orders: Sequence[OrderState],
) -> None:
    """Draws the OVERBUG header and active Order cards across the top bar."""
    title = fonts.big.render("OVERBUG", True, PALETTE["ink"])
    surface.blit(title, (28, 22))

    for index, order in enumerate(orders):
        x = 292 + index * 206
        rect = pygame_mod.Rect(x, 18, 184, 64)
        fill = PALETTE["order_locked_fill"] if order.locked_board_id else PALETTE["white"]
        pygame_mod.draw.rect(surface, fill, rect, border_radius=10)
        pygame_mod.draw.rect(surface, PALETTE["line"], rect, 2, border_radius=10)
        draw_label(surface, fonts.small, f"Order {order.id}", x + 48, 34)

        cx = x + 28
        for component, count in zip(COMPONENT_ORDER, order.req, strict=True):
            draw_component(pygame_mod, surface, component, cx, 58, 0.58)
            qty = fonts.small.render(f"x{count}", True, PALETTE["ink"])
            surface.blit(qty, (cx + 16, 48))
            cx += 52


def _draw_hud_box(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    rect: Any,
    text: str,
    pad_x: int | None = None,
) -> None:
    pygame_mod.draw.rect(surface, PALETTE["white"], rect, border_radius=12)
    pygame_mod.draw.rect(surface, PALETTE["line"], rect, 2, border_radius=12)
    rendered = fonts.mid.render(text, True, PALETTE["ink"])
    pos = (
        (rect.x + pad_x, rect.y + 8) if pad_x is not None else rendered.get_rect(center=rect.center)
    )
    surface.blit(rendered, pos)


def draw_hud(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    snapshot: GameSnapshot,
) -> None:
    """Draws bottom Score, Round, and countdown HUD cards relative to the surface."""
    width, height = surface.get_size()
    top = max(0, height - 60)

    _draw_hud_box(
        pygame_mod,
        surface,
        fonts,
        pygame_mod.Rect(24, top, 250, 46),
        f"Score {snapshot.score}",
        pad_x=18,
    )
    _draw_hud_box(
        pygame_mod,
        surface,
        fonts,
        pygame_mod.Rect((width - 170) // 2, top, 170, 46),
        f"Round {snapshot.round_id}",
    )
    _draw_hud_box(
        pygame_mod,
        surface,
        fonts,
        pygame_mod.Rect(max(24, width - 220), top, 190, 46),
        format_remaining_time(snapshot.remaining_ms),
    )


# ---------------------------------------------------------------------------
# Waiting & Game Over Overlays
# ---------------------------------------------------------------------------


def draw_waiting_overlay(surface: Any, fonts: DisplayFonts) -> None:
    """Draws the centered waiting screen shown before the first OBST snapshot arrives."""
    center_x, center_y = surface.get_rect().center
    draw_label(surface, fonts.big, "OVERBUG", center_x, center_y - 36)
    draw_label(
        surface,
        fonts.mid,
        "Waiting for OBST packets on UDP...",
        center_x,
        center_y + 20,
        color=PALETTE["muted"],
    )


def draw_game_over_overlay(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    snapshot: GameSnapshot,
) -> None:
    """Draws the Game Over backdrop, final stats summary, and restart hint."""
    overlay = pygame_mod.Surface(surface.get_size(), pygame_mod.SRCALPHA)
    overlay.fill((24, 34, 44, 150))
    surface.blit(overlay, (0, 0))

    panel = pygame_mod.Rect(0, 0, 620, 320)
    panel.center = surface.get_rect().center
    pygame_mod.draw.rect(surface, PALETTE["white"], panel, border_radius=18)
    pygame_mod.draw.rect(surface, PALETTE["line"], panel, 3, border_radius=18)

    draw_label(surface, fonts.big, "Time!", panel.centerx, panel.y + 52)

    stats = (
        f"Final score: {snapshot.score}",
        f"Boards shipped: {snapshot.completed}",
        f"Recycled items: {snapshot.recycled}",
    )
    for index, line in enumerate(stats):
        draw_label(surface, fonts.mid, line, panel.centerx, panel.y + 106 + index * 38)

    draw_label(
        surface,
        fonts.regular,
        GAME_OVER_RESTART_HINT,
        panel.centerx,
        panel.y + 234,
        color=PALETTE["accent"],
    )
    draw_label(
        surface,
        fonts.regular,
        "Press Esc to quit",
        panel.centerx,
        panel.y + 276,
        color=PALETTE["muted"],
    )
