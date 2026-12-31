from types import SimpleNamespace

import pygame
import pytest

from overbug_client.controller.keymap import (
    CONTROL_HINT,
    PLAYER_KEYMAPS,
    WINDOW_TITLE,
    KeyTarget,
    build_key_map,
    format_player_status,
)
from overbug_client.protocol import ButtonMask

# ---------------------------------------------------------------------------
# Test Helpers
# ---------------------------------------------------------------------------


def _fake_keys() -> SimpleNamespace:
    """Builds a deterministic key-code namespace matching pygame key attribute names."""
    attrs: dict[str, int] = {"K_ESCAPE": 27}
    code = 100
    for player_id in sorted(PLAYER_KEYMAPS):
        for binding in PLAYER_KEYMAPS[player_id].bindings:
            attrs[binding.key_attr] = code
            code += 1
    return SimpleNamespace(**attrs)


# ---------------------------------------------------------------------------
# Keymap & Status UI Tests
# ---------------------------------------------------------------------------


def test_player_keymaps_cover_all_players_and_unique_keys():
    assert set(PLAYER_KEYMAPS.keys()) == {1, 2, 3, 4}

    seen_key_attrs: set[str] = set()
    expected_buttons = {
        ButtonMask.UP,
        ButtonMask.DOWN,
        ButtonMask.LEFT,
        ButtonMask.RIGHT,
        ButtonMask.ACTION,
        ButtonMask.SOLDER,
    }
    for keymap in PLAYER_KEYMAPS.values():
        assert {binding.button for binding in keymap.bindings} == expected_buttons
        for binding in keymap.bindings:
            assert binding.key_attr not in seen_key_attrs
            seen_key_attrs.add(binding.key_attr)


def test_build_key_map_maps_only_selected_players():
    keys = _fake_keys()
    key_map = build_key_map((2, 4), keys)

    assert len(key_map) == 12
    assert key_map[keys.K_UP] == KeyTarget(2, ButtonMask.UP)
    assert key_map[keys.K_RSHIFT] == KeyTarget(2, ButtonMask.SOLDER)
    assert key_map[keys.K_8] == KeyTarget(4, ButtonMask.UP)
    assert key_map[keys.K_7] == KeyTarget(4, ButtonMask.SOLDER)
    assert keys.K_w not in key_map
    assert keys.K_i not in key_map


def test_build_key_map_matches_real_pygame_key_constants():
    key_map = build_key_map((1, 2, 3, 4), pygame)

    assert len(key_map) == 24
    assert key_map[pygame.K_w] == KeyTarget(1, ButtonMask.UP)
    assert key_map[pygame.K_SPACE] == KeyTarget(1, ButtonMask.ACTION)
    assert key_map[pygame.K_LSHIFT] == KeyTarget(1, ButtonMask.SOLDER)
    assert key_map[pygame.K_RCTRL] == KeyTarget(2, ButtonMask.ACTION)
    assert key_map[pygame.K_p] == KeyTarget(3, ButtonMask.SOLDER)
    assert key_map[pygame.K_0] == KeyTarget(4, ButtonMask.ACTION)


def test_build_key_map_rejects_invalid_player_id():
    keys = _fake_keys()
    with pytest.raises(ValueError):
        build_key_map((1, 5), keys)


def test_player_status_uses_glossary_terminology_and_formats_mask():
    line = format_player_status(1, ButtonMask.UP | ButtonMask.SOLDER)

    assert line.startswith("P1:")
    assert "W/A/S/D" in line
    assert "Space" in line
    assert "Left Shift" in line
    assert "0x21" in line
    assert "Lab" not in WINDOW_TITLE
    assert "dash" in CONTROL_HINT.lower()
    assert "solder" in CONTROL_HINT.lower()
