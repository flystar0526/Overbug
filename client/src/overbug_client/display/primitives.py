"""Procedural vector drawing primitives for Components, Boards, Items, and Stations."""

from __future__ import annotations

import math
from dataclasses import dataclass
from functools import lru_cache
from typing import Any

from overbug_client.display.theme import (
    COMPONENT_COLORS,
    COMPONENT_ORDER,
    COMPONENT_TAGS,
    PALETTE,
    STATION_FILLS,
    Color,
    DisplayFonts,
    DisplayTheme,
)
from overbug_client.protocol import BoardItem, ItemState, MaterialItem, StationState

# ---------------------------------------------------------------------------
# Labels, Badges, & Progress Bars
# ---------------------------------------------------------------------------


def draw_label(
    surface: Any,
    font: Any,
    text: str,
    x: float,
    y: float,
    *,
    color: Color = PALETTE["ink"],
) -> None:
    """Renders centered text onto the target surface."""
    rendered = font.render(text, True, color)
    surface.blit(rendered, rendered.get_rect(center=(int(x), int(y))))


def draw_badge(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    text: str,
    x: float,
    y: float,
) -> None:
    """Draws a compact white pill badge with centered label text."""
    rendered = fonts.small.render(text, True, PALETTE["ink"])
    rect = rendered.get_rect(center=(int(x), int(y)))
    rect.inflate_ip(12, 6)
    pygame_mod.draw.rect(surface, PALETTE["white"], rect, border_radius=6)
    pygame_mod.draw.rect(surface, PALETTE["line"], rect, 1, border_radius=6)
    surface.blit(rendered, rendered.get_rect(center=rect.center))


def draw_progress_bar(
    pygame_mod: Any,
    surface: Any,
    x: float,
    y: float,
    width: float,
    progress: float,
) -> None:
    """Draws a horizontal station progress bar clamped to [0.0, 1.0]."""
    clamped = max(0.0, min(1.0, progress))
    track = pygame_mod.Rect(int(x), int(y), int(width), 8)
    pygame_mod.draw.rect(surface, PALETTE["progress_track"], track, border_radius=4)
    if clamped <= 0.0:
        return
    fill = pygame_mod.Rect(track.x, track.y, int(track.w * clamped), track.h)
    pygame_mod.draw.rect(surface, PALETTE["accent"], fill, border_radius=4)


# ---------------------------------------------------------------------------
# Component Vector Sprites
# ---------------------------------------------------------------------------

_COMPONENT_SUPERSAMPLE = 4
_COMPONENT_CACHE_LIMIT = 64
_INDUCTOR_COIL_STEPS = 20

Point = tuple[float, float]


@dataclass(frozen=True)
class _Stroke:
    points: tuple[Point, ...]
    radius: float


def _build_inductor_strokes() -> tuple[_Stroke, ...]:
    baseline_y = 4.2
    coil_rx = 4.5
    coil_ry = 8.5
    points: list[Point] = [(-19.0, baseline_y), (-13.5, baseline_y)]
    for coil_cx in (-9.0, 0.0, 9.0):
        for step in range(1, _INDUCTOR_COIL_STEPS + 1):
            theta = math.pi * (1.0 - step / _INDUCTOR_COIL_STEPS)
            points.append(
                (
                    coil_cx + coil_rx * math.cos(theta),
                    baseline_y - coil_ry * math.sin(theta),
                )
            )
    points.append((19.0, baseline_y))
    return (_Stroke(tuple(points), radius=1.6),)


_COMPONENT_STROKES: dict[str, tuple[_Stroke, ...]] = {
    "resistor": (
        _Stroke(
            points=(
                (-19.0, 0.0),
                (-13.0, 0.0),
                (-9.75, -8.5),
                (-3.25, 8.5),
                (3.25, -8.5),
                (9.75, 8.5),
                (13.0, 0.0),
                (19.0, 0.0),
            ),
            radius=1.65,
        ),
    ),
    "capacitor": (
        _Stroke(((-17.5, 0.0), (-5.0, 0.0)), radius=1.5),
        _Stroke(((5.0, 0.0), (17.5, 0.0)), radius=1.5),
        _Stroke(((-5.0, -13.0), (-5.0, 13.0)), radius=2.0),
        _Stroke(((5.0, -13.0), (5.0, 13.0)), radius=2.0),
    ),
    "inductor": _build_inductor_strokes(),
}


def _draw_round_polyline(
    pygame_mod: Any,
    surface: Any,
    color: Color,
    points: list[Point],
    radius: float,
) -> None:
    """Draws a uniform-width polyline with geometric round caps and round joins."""
    r = max(1.0, radius)
    r_int = round(r)
    for x, y in points:
        pygame_mod.draw.circle(surface, color, (round(x), round(y)), r_int)

    for (x0, y0), (x1, y1) in zip(points, points[1:], strict=False):
        dx = x1 - x0
        dy = y1 - y0
        length = math.hypot(dx, dy)
        if length < 1e-6:
            continue
        nx = -dy / length * r
        ny = dx / length * r
        quad = [
            (x0 + nx, y0 + ny),
            (x1 + nx, y1 + ny),
            (x1 - nx, y1 - ny),
            (x0 - nx, y0 - ny),
        ]
        pygame_mod.draw.polygon(surface, color, quad)


@lru_cache(maxsize=_COMPONENT_CACHE_LIMIT)
def _render_component_sprite(
    pygame_mod: Any,
    component: str,
    scale_milli: int,
    color: Color,
) -> Any:
    """Renders and caches a supersampled, anti-aliased Component icon surface."""
    scale = scale_milli / 1000.0
    ss = _COMPONENT_SUPERSAMPLE
    half_w = max(8, math.ceil(22 * scale))
    half_h = max(8, math.ceil(18 * scale))
    width, height = half_w * 2, half_h * 2

    hi_res = pygame_mod.Surface((width * ss, height * ss), pygame_mod.SRCALPHA)
    ox = half_w * ss
    oy = half_h * ss
    unit = scale * ss

    for stroke in _COMPONENT_STROKES[component]:
        scaled_points = [(ox + px * unit, oy + py * unit) for px, py in stroke.points]
        stroke_radius = max(1.05, stroke.radius * scale) * ss
        _draw_round_polyline(pygame_mod, hi_res, color, scaled_points, stroke_radius)

    return pygame_mod.transform.smoothscale(hi_res, (width, height))


def draw_component(
    pygame_mod: Any,
    surface: Any,
    component: str,
    x: float,
    y: float,
    scale: float = 1.0,
) -> None:
    """Draws a vector electronic Component schematic symbol."""
    scale_milli = round(scale * 1000)
    if scale_milli <= 0 or component not in _COMPONENT_STROKES:
        return

    color = COMPONENT_COLORS.get(component, PALETTE["muted"])
    sprite = _render_component_sprite(pygame_mod, component, scale_milli, color)
    surface.blit(sprite, sprite.get_rect(center=(int(x), int(y))))


# ---------------------------------------------------------------------------
# Boards & Carryable Items
# ---------------------------------------------------------------------------


def draw_board(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    x: int,
    y: int,
    counts: tuple[int, int, int],
    *,
    failed: bool = False,
    scale: float = 1.0,
) -> None:
    """Draws a Board with its IC chip, failure cross if failed, and soldered Component badge."""
    width = int(48 * scale)
    height = int(34 * scale)
    radius = max(4, int(6 * scale))
    rect = pygame_mod.Rect(x - width // 2, y - height // 2, width, height)

    pygame_mod.draw.rect(surface, PALETTE["board_fill"], rect, border_radius=radius)
    pygame_mod.draw.rect(surface, PALETTE["board_border"], rect, 2, border_radius=radius)
    chip_rect = (
        rect.x + int(16 * scale),
        rect.y + int(9 * scale),
        int(17 * scale),
        int(14 * scale),
    )
    pygame_mod.draw.rect(surface, PALETTE["board_chip"], chip_rect, border_radius=2)

    if failed:
        pygame_mod.draw.line(
            surface, PALETTE["red"], (rect.x + 7, rect.y + 7), (rect.right - 7, rect.bottom - 7), 4
        )
        pygame_mod.draw.line(
            surface, PALETTE["red"], (rect.right - 7, rect.y + 7), (rect.x + 7, rect.bottom - 7), 4
        )

    if sum(counts) > 0:
        summary = " ".join(
            f"{COMPONENT_TAGS[component]}{count}"
            for component, count in zip(COMPONENT_ORDER, counts, strict=True)
            if count
        )
        draw_badge(pygame_mod, surface, fonts, summary, x, y + int(24 * scale))


def draw_item(
    pygame_mod: Any,
    surface: Any,
    fonts: DisplayFonts,
    item: ItemState | None,
    x: float,
    y: float,
    scale: float = 1.0,
) -> None:
    """Draws a Material or Board item anchored near (x, y)."""
    if item is None:
        return
    if isinstance(item, MaterialItem):
        draw_component(
            pygame_mod,
            surface,
            item.component,
            int(x + 22 * scale),
            int(y + 22 * scale),
            scale,
        )
        return
    if isinstance(item, BoardItem):
        draw_board(
            pygame_mod,
            surface,
            fonts,
            int(x + 24 * scale),
            int(y + 20 * scale),
            item.counts,
            failed=(item.state == "failed"),
            scale=scale,
        )


# ---------------------------------------------------------------------------
# Station Fixtures
# ---------------------------------------------------------------------------


def _draw_verifier_monitor(pygame_mod: Any, surface: Any, x: int, y: int) -> None:
    monitor = pygame_mod.Rect(x - 27, y - 20, 54, 34)
    pygame_mod.draw.rect(surface, PALETTE["monitor_frame"], monitor, border_radius=5)
    pygame_mod.draw.rect(
        surface, PALETTE["monitor_screen"], monitor.inflate(-8, -8), border_radius=4
    )
    pygame_mod.draw.line(surface, PALETTE["green"], (x - 10, y - 3), (x - 2, y + 6), 3)
    pygame_mod.draw.line(surface, PALETTE["green"], (x - 2, y + 6), (x + 14, y - 9), 3)
    pygame_mod.draw.rect(
        surface, PALETTE["monitor_frame"], (x - 18, y + 18, 36, 6), border_radius=3
    )


def _draw_shipping_dock(pygame_mod: Any, surface: Any, x: int, y: int) -> None:
    pygame_mod.draw.rect(surface, PALETTE["green"], (x - 28, y - 16, 38, 28), border_radius=6)
    pygame_mod.draw.polygon(
        surface,
        PALETTE["green"],
        [(x + 6, y - 24), (x + 34, y), (x + 6, y + 24)],
    )


def _draw_trash_bin(pygame_mod: Any, surface: Any, x: int, y: int) -> None:
    pygame_mod.draw.rect(surface, PALETTE["red"], (x - 18, y - 14, 36, 34), border_radius=5)
    pygame_mod.draw.rect(surface, PALETTE["trash_lid"], (x - 24, y - 22, 48, 8), border_radius=4)
    pygame_mod.draw.line(surface, PALETTE["trash_mark"], (x - 8, y - 5), (x + 8, y + 11), 3)
    pygame_mod.draw.line(surface, PALETTE["trash_mark"], (x + 8, y - 5), (x - 8, y + 11), 3)


def _draw_welder_station(
    pygame_mod: Any,
    surface: Any,
    rect: Any,
    theme: DisplayTheme,
    station: StationState,
) -> None:
    fonts = theme.fonts
    if theme.welder_icon is not None:
        icon_rect = theme.welder_icon.get_rect(center=(rect.centerx, rect.centery - 8))
        surface.blit(theme.welder_icon, icon_rect)
    else:
        draw_label(surface, fonts.regular, "WELD", rect.centerx, rect.centery - 8)
    draw_progress_bar(
        pygame_mod, surface, rect.x + 10, rect.bottom - 18, rect.w - 20, station.progress
    )
    draw_item(pygame_mod, surface, fonts, station.board, rect.x + 16, rect.y + 4, 0.7)
    draw_item(
        pygame_mod,
        surface,
        fonts,
        station.pending_material,
        rect.right - 42,
        rect.y + 16,
        0.62,
    )
    draw_badge(pygame_mod, surface, fonts, "2s", rect.centerx, rect.bottom + 12)


def _draw_verifier_station(
    pygame_mod: Any,
    surface: Any,
    rect: Any,
    fonts: DisplayFonts,
    station: StationState,
) -> None:
    _draw_verifier_monitor(pygame_mod, surface, rect.centerx, rect.centery - 8)
    draw_progress_bar(
        pygame_mod, surface, rect.x + 10, rect.bottom - 18, rect.w - 20, station.progress
    )
    draw_item(pygame_mod, surface, fonts, station.item, rect.x + 12, rect.y + 12, 0.68)
    draw_badge(pygame_mod, surface, fonts, "4s", rect.centerx, rect.bottom + 12)


def draw_station(
    pygame_mod: Any,
    surface: Any,
    theme: DisplayTheme,
    station: StationState,
) -> None:
    """Draws a single Station strictly from its OBST geometry and dynamic state."""
    rect = pygame_mod.Rect(int(station.x), int(station.y), int(station.w), int(station.h))
    fill = STATION_FILLS.get(station.type, PALETTE["counter"])

    pygame_mod.draw.rect(surface, PALETTE["shadow"], rect.move(0, 5), border_radius=10)
    pygame_mod.draw.rect(surface, fill, rect, border_radius=10)
    pygame_mod.draw.rect(surface, PALETTE["line"], rect, 2, border_radius=10)

    fonts = theme.fonts

    if station.type == "material_bin":
        component = station.component or "resistor"
        tag = COMPONENT_TAGS.get(component, component[:1].upper())
        draw_component(pygame_mod, surface, component, rect.centerx, rect.centery)
        draw_badge(pygame_mod, surface, fonts, tag, rect.centerx, rect.bottom + 12)
        return

    if station.type == "welder":
        _draw_welder_station(pygame_mod, surface, rect, theme, station)
        return

    if station.type == "verifier":
        _draw_verifier_station(pygame_mod, surface, rect, fonts, station)
        return

    if station.type == "intake":
        draw_board(
            pygame_mod,
            surface,
            fonts,
            rect.centerx,
            rect.centery - 4,
            (0, 0, 0),
            failed=True,
            scale=0.85,
        )
        draw_badge(pygame_mod, surface, fonts, "IN", rect.centerx, rect.bottom + 12)
        return

    if station.type == "shipping":
        _draw_shipping_dock(pygame_mod, surface, rect.centerx, rect.centery - 6)
        draw_badge(pygame_mod, surface, fonts, "OUT", rect.centerx, rect.bottom + 12)
        return

    if station.type == "trash":
        _draw_trash_bin(pygame_mod, surface, rect.centerx, rect.centery - 4)
        draw_badge(pygame_mod, surface, fonts, "RECYCLE", rect.centerx, rect.bottom + 12)
        return

    if station.type == "table":
        draw_item(
            pygame_mod, surface, fonts, station.item, rect.centerx - 18, rect.centery - 18, 0.75
        )
