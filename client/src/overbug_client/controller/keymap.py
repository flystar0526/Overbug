"""Keyboard bindings and UI hint rendering for the Overbug keyboard controller."""

from __future__ import annotations

from collections.abc import Mapping, Sequence
from dataclasses import dataclass
from types import MappingProxyType
from typing import Any

from overbug_client.protocol import ButtonMask

# ---------------------------------------------------------------------------
# UI Constants & Palette
# ---------------------------------------------------------------------------

WINDOW_TITLE = "Overbug multi-player keyboard controller"
CONTROL_HINT = "SOLDER: advance welder / hold + move to dash  |  ACTION + SOLDER: restart round"
EXIT_HINT = "Esc or close this window to stop all simulated players."

WINDOW_WIDTH = 780
WINDOW_BASE_HEIGHT = 148
ROW_HEIGHT = 48
MARGIN_X = 24
TITLE_Y = 20
FIRST_ROW_Y = 66
FOOTER_OFFSET_Y = 32
FONT_SIZE = 25

COLOR_BG = (27, 37, 48)
COLOR_TEXT = (235, 241, 245)
COLOR_IDLE = (220, 228, 233)
COLOR_ACTIVE = (122, 220, 164)
COLOR_HINT = (246, 206, 118)


# ---------------------------------------------------------------------------
# Keymap Data Models
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class KeyBinding:
    button: ButtonMask
    key_attr: str
    label: str


@dataclass(frozen=True)
class KeyTarget:
    player_id: int
    button: ButtonMask


@dataclass(frozen=True)
class PlayerKeymap:
    up: KeyBinding
    down: KeyBinding
    left: KeyBinding
    right: KeyBinding
    action: KeyBinding
    solder: KeyBinding

    @property
    def bindings(self) -> tuple[KeyBinding, ...]:
        return (self.up, self.down, self.left, self.right, self.action, self.solder)


PLAYER_KEYMAPS: Mapping[int, PlayerKeymap] = MappingProxyType(
    {
        1: PlayerKeymap(
            up=KeyBinding(ButtonMask.UP, "K_w", "W"),
            down=KeyBinding(ButtonMask.DOWN, "K_s", "S"),
            left=KeyBinding(ButtonMask.LEFT, "K_a", "A"),
            right=KeyBinding(ButtonMask.RIGHT, "K_d", "D"),
            action=KeyBinding(ButtonMask.ACTION, "K_SPACE", "Space"),
            solder=KeyBinding(ButtonMask.SOLDER, "K_LSHIFT", "Left Shift"),
        ),
        2: PlayerKeymap(
            up=KeyBinding(ButtonMask.UP, "K_UP", "Up"),
            down=KeyBinding(ButtonMask.DOWN, "K_DOWN", "Down"),
            left=KeyBinding(ButtonMask.LEFT, "K_LEFT", "Left"),
            right=KeyBinding(ButtonMask.RIGHT, "K_RIGHT", "Right"),
            action=KeyBinding(ButtonMask.ACTION, "K_RCTRL", "Right Ctrl"),
            solder=KeyBinding(ButtonMask.SOLDER, "K_RSHIFT", "Right Shift"),
        ),
        3: PlayerKeymap(
            up=KeyBinding(ButtonMask.UP, "K_i", "I"),
            down=KeyBinding(ButtonMask.DOWN, "K_k", "K"),
            left=KeyBinding(ButtonMask.LEFT, "K_j", "J"),
            right=KeyBinding(ButtonMask.RIGHT, "K_l", "L"),
            action=KeyBinding(ButtonMask.ACTION, "K_o", "O"),
            solder=KeyBinding(ButtonMask.SOLDER, "K_p", "P"),
        ),
        4: PlayerKeymap(
            up=KeyBinding(ButtonMask.UP, "K_8", "8"),
            down=KeyBinding(ButtonMask.DOWN, "K_5", "5"),
            left=KeyBinding(ButtonMask.LEFT, "K_4", "4"),
            right=KeyBinding(ButtonMask.RIGHT, "K_6", "6"),
            action=KeyBinding(ButtonMask.ACTION, "K_0", "0"),
            solder=KeyBinding(ButtonMask.SOLDER, "K_7", "7"),
        ),
    }
)


# ---------------------------------------------------------------------------
# Key Resolution
# ---------------------------------------------------------------------------


def build_key_map(
    player_ids: Sequence[int],
    keys: Any,
) -> dict[int, KeyTarget]:
    """Maps key codes from keys to KeyTarget(player_id, button) for managed players."""
    key_map: dict[int, KeyTarget] = {}
    for player_id in player_ids:
        if player_id not in PLAYER_KEYMAPS:
            raise ValueError(f"Unsupported player_id: {player_id}")
        keymap = PLAYER_KEYMAPS[player_id]
        for binding in keymap.bindings:
            key_code = getattr(keys, binding.key_attr)
            key_map[key_code] = KeyTarget(player_id, binding.button)
    return key_map


# ---------------------------------------------------------------------------
# UI Hint Formatting & Rendering
# ---------------------------------------------------------------------------


def window_size(player_count: int) -> tuple[int, int]:
    """Computes the controller status window dimensions for the managed player count."""
    return (WINDOW_WIDTH, WINDOW_BASE_HEIGHT + player_count * ROW_HEIGHT)


def format_player_status(player_id: int, mask: ButtonMask | int) -> str:
    """Formats one managed player's key bindings and current button mask."""
    if player_id not in PLAYER_KEYMAPS:
        raise ValueError(f"Unsupported player_id: {player_id}")
    keymap = PLAYER_KEYMAPS[player_id]
    move_keys = f"{keymap.up.label}/{keymap.left.label}/{keymap.down.label}/{keymap.right.label}"
    return (
        f"P{player_id}: {move_keys} move"
        f" | {keymap.action.label} action"
        f" | {keymap.solder.label} solder"
        f" | mask 0x{int(mask):02X}"
    )


def draw_controller_window(
    screen: Any,
    font: Any,
    player_ids: Sequence[int],
    masks: Mapping[int, ButtonMask | int],
    pygame_mod: Any,
) -> None:
    """Renders managed player keymaps, active button masks, and control hints."""
    screen.fill(COLOR_BG)
    title = font.render(WINDOW_TITLE, True, COLOR_TEXT)
    screen.blit(title, (MARGIN_X, TITLE_Y))

    for row, player_id in enumerate(player_ids):
        mask = masks[player_id]
        color = COLOR_ACTIVE if mask else COLOR_IDLE
        line = font.render(format_player_status(player_id, mask), True, color)
        screen.blit(line, (MARGIN_X, FIRST_ROW_Y + row * ROW_HEIGHT))

    hint_y = FIRST_ROW_Y + len(player_ids) * ROW_HEIGHT
    hint = font.render(CONTROL_HINT, True, COLOR_HINT)
    screen.blit(hint, (MARGIN_X, hint_y))

    footer = font.render(EXIT_HINT, True, COLOR_TEXT)
    screen.blit(footer, (MARGIN_X, hint_y + FOOTER_OFFSET_Y))
    pygame_mod.display.flip()
