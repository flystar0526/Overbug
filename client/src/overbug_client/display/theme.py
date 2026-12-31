"""Color palette, typography, and bundled asset loading for the display client."""

from __future__ import annotations

import io
from contextlib import suppress
from dataclasses import dataclass
from importlib import resources
from pathlib import Path
from typing import Any

# ---------------------------------------------------------------------------
# Color & Layout Constants
# ---------------------------------------------------------------------------

Color = tuple[int, int, int]

DEFAULT_WINDOW_SIZE: tuple[int, int] = (1280, 720)
DEFAULT_WELDER_ICON_SIZE: tuple[int, int] = (46, 46)
WELDER_ICON_NAME = "welder_icon.png"

PALETTE: dict[str, Color] = {
    "bg": (238, 243, 249),
    "floor": (225, 235, 244),
    "floor_border": (182, 198, 214),
    "tile": (210, 224, 237),
    "counter": (248, 250, 252),
    "shadow": (181, 195, 208),
    "player_shadow": (120, 132, 145),
    "player_skin": (255, 238, 207),
    "line": (131, 150, 169),
    "ink": (34, 49, 64),
    "muted": (96, 112, 128),
    "white": (255, 255, 255),
    "red": (224, 86, 86),
    "trash_lid": (165, 62, 62),
    "trash_mark": (255, 245, 245),
    "green": (75, 176, 112),
    "board_fill": (77, 176, 105),
    "board_border": (39, 112, 70),
    "board_chip": (42, 56, 66),
    "blue": (72, 134, 220),
    "purple": (139, 103, 206),
    "gold": (246, 193, 84),
    "gold_glow": (252, 224, 136),
    "accent": (38, 166, 154),
    "progress_track": (221, 228, 236),
    "stamina_track": (205, 215, 226),
    "monitor_frame": (50, 72, 96),
    "monitor_screen": (149, 217, 232),
    "order_locked_fill": (232, 248, 234),
}

STATION_FILLS: dict[str, Color] = {
    "material_bin": (233, 247, 243),
    "welder": (255, 247, 224),
    "verifier": (232, 242, 255),
    "shipping": (230, 248, 234),
    "trash": (252, 233, 233),
    "intake": (238, 236, 252),
    "table": PALETTE["counter"],
}

COMPONENT_ORDER: tuple[str, ...] = ("resistor", "capacitor", "inductor")

COMPONENT_TAGS: dict[str, str] = {
    "resistor": "R",
    "capacitor": "C",
    "inductor": "L",
}

COMPONENT_COLORS: dict[str, Color] = {
    "resistor": PALETTE["red"],
    "capacitor": PALETTE["blue"],
    "inductor": PALETTE["purple"],
}

PLAYER_COLORS: tuple[Color, ...] = (
    (230, 89, 82),
    (74, 144, 226),
    (72, 174, 112),
    (143, 105, 210),
)


# ---------------------------------------------------------------------------
# Theme Data Models
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class DisplayFonts:
    regular: Any
    small: Any
    mid: Any
    big: Any


@dataclass(frozen=True)
class DisplayTheme:
    fonts: DisplayFonts
    welder_icon: Any | None


# ---------------------------------------------------------------------------
# Font & Asset Loaders
# ---------------------------------------------------------------------------


def load_fonts(pygame_mod: Any) -> DisplayFonts:
    """Creates the display font set using the active Pygame font backend."""
    return DisplayFonts(
        regular=pygame_mod.font.SysFont("Segoe UI", 20),
        small=pygame_mod.font.SysFont("Segoe UI", 15),
        mid=pygame_mod.font.SysFont("Segoe UI", 26, bold=True),
        big=pygame_mod.font.SysFont("Segoe UI", 42, bold=True),
    )


def _read_welder_icon_bytes(asset_path: Path | None) -> bytes | None:
    if asset_path is not None:
        with suppress(OSError):
            return asset_path.read_bytes()
        return None

    with suppress(ModuleNotFoundError, OSError):
        resource = resources.files("overbug_client.assets").joinpath(WELDER_ICON_NAME)
        return resource.read_bytes()
    return None


def load_welder_icon(
    pygame_mod: Any,
    size: tuple[int, int] = DEFAULT_WELDER_ICON_SIZE,
    *,
    asset_path: Path | None = None,
) -> Any | None:
    """Loads and scales the bundled Welder icon, returning None on failure."""
    raw = _read_welder_icon_bytes(asset_path)
    if raw is None:
        return None

    with suppress(pygame_mod.error):
        image = pygame_mod.image.load(io.BytesIO(raw), WELDER_ICON_NAME)
        if pygame_mod.display.get_surface() is not None:
            image = image.convert_alpha()
        return pygame_mod.transform.smoothscale(image, size)
    return None


def load_theme(pygame_mod: Any) -> DisplayTheme:
    """Builds the full display theme including fonts and the bundled Welder icon."""
    return DisplayTheme(
        fonts=load_fonts(pygame_mod),
        welder_icon=load_welder_icon(pygame_mod),
    )
