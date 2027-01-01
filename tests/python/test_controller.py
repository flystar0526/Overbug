import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

import pygame
import pytest

from overbug_client.controller.app import (
    ControllerConfig,
    dispatch_pygame_event,
    parse_args,
)
from overbug_client.controller.keymap import (
    CONTROL_HINT,
    PLAYER_KEYMAPS,
    WINDOW_TITLE,
    KeyTarget,
    build_key_map,
    format_player_status,
)
from overbug_client.controller.state import ControllerState
from overbug_client.protocol import DEFAULT_INPUT_PORT, ButtonMask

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


def _make_controller(
    player_ids: tuple[int, ...],
) -> tuple[ControllerState, list[bytes], SimpleNamespace]:
    keys = _fake_keys()
    sent: list[bytes] = []
    state = ControllerState(player_ids, sent.append, build_key_map(player_ids, keys))
    return state, sent, keys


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


# ---------------------------------------------------------------------------
# Controller State Machine Tests
# ---------------------------------------------------------------------------


def test_key_press_and_release_emit_obin_packets_in_arrival_order():
    state, sent, keys = _make_controller((1, 2))

    state.on_key_down(keys.K_w)
    state.on_key_down(keys.K_RIGHT)
    state.on_key_down(keys.K_SPACE)
    state.on_key_up(keys.K_RIGHT)
    state.on_key_up(keys.K_w)

    assert sent == [
        b"OBIN\x01\x01",
        b"OBIN\x02\x08",
        b"OBIN\x01\x11",
        b"OBIN\x02\x00",
        b"OBIN\x01\x10",
    ]
    assert state.masks[1] == ButtonMask.ACTION
    assert state.masks[2] == ButtonMask.NONE


def test_duplicate_key_events_and_unmanaged_keys_emit_nothing():
    state, sent, keys = _make_controller((2, 3))

    state.on_key_down(keys.K_w)  # player 1 is unmanaged
    state.on_key_up(keys.K_w)
    state.on_key_down(keys.K_UP)
    state.on_key_down(keys.K_UP)  # repeat while already held
    state.on_key_up(keys.K_DOWN)  # release when not held

    assert sent == [b"OBIN\x02\x01"]


def test_end_frame_resends_only_unchanged_managed_players():
    state, sent, keys = _make_controller((1, 2, 3))

    state.on_key_down(keys.K_RSHIFT)
    assert sent == [b"OBIN\x02\x20"]

    sent.clear()
    state.end_frame()
    assert sent == [b"OBIN\x01\x00", b"OBIN\x03\x00"]

    sent.clear()
    state.end_frame()
    assert sent == [b"OBIN\x01\x00", b"OBIN\x02\x20", b"OBIN\x03\x00"]


def test_focus_loss_zeroes_held_masks_and_focus_gain_resyncs_pressed_keys():
    state, sent, keys = _make_controller((1, 2))

    state.on_key_down(keys.K_w)
    state.on_key_down(keys.K_LSHIFT)
    sent.clear()

    state.on_focus_lost()
    assert sent == [b"OBIN\x01\x00"]
    assert state.masks[1] == ButtonMask.NONE
    assert state.masks[2] == ButtonMask.NONE

    sent.clear()
    state.on_focus_gained({keys.K_d: True, keys.K_SPACE: True, keys.K_DOWN: True})
    assert sent == [b"OBIN\x01\x18", b"OBIN\x02\x02"]
    assert state.masks[1] == ButtonMask.RIGHT | ButtonMask.ACTION
    assert state.masks[2] == ButtonMask.DOWN

    # Verify sequence-indexed pressed snapshots (matching pygame.key.get_pressed).
    max_code = max(vars(keys).values()) + 1
    pressed_seq = [False] * max_code
    pressed_seq[keys.K_d] = True
    sent.clear()
    state.on_focus_gained(pressed_seq)
    assert sent == [b"OBIN\x01\x08", b"OBIN\x02\x00"]


def test_release_all_emits_zeroed_obin_for_every_managed_player():
    state, sent, keys = _make_controller((2, 4))

    state.on_key_down(keys.K_LEFT)
    sent.clear()

    state.release_all()
    assert sent == [b"OBIN\x02\x00", b"OBIN\x04\x00"]
    assert state.masks[2] == ButtonMask.NONE
    assert state.masks[4] == ButtonMask.NONE


def test_controller_instances_isolate_managed_players():
    state_a, sent_a, keys_a = _make_controller((1,))
    state_b, sent_b, keys_b = _make_controller((3, 4))

    state_a.on_key_down(keys_a.K_w)
    state_b.on_key_down(keys_b.K_i)
    state_a.end_frame()
    state_b.end_frame()

    assert sent_a == [b"OBIN\x01\x01"]
    assert sent_b == [b"OBIN\x03\x01", b"OBIN\x04\x00"]


def test_controller_state_validates_player_ids_and_key_map():
    keys = _fake_keys()
    with pytest.raises(ValueError):
        ControllerState((), lambda _: None, {})
    with pytest.raises(ValueError):
        ControllerState((0,), lambda _: None, {})
    with pytest.raises(ValueError):
        ControllerState((5,), lambda _: None, {})
    with pytest.raises(ValueError):
        ControllerState((1,), lambda _: None, build_key_map((1, 2), keys))


# ---------------------------------------------------------------------------
# CLI Validation & Event Dispatch Tests
# ---------------------------------------------------------------------------


def test_parse_args_defaults_and_custom_values():
    default_cfg = parse_args(["--server", "127.0.0.1"])
    assert default_cfg == ControllerConfig(
        server="127.0.0.1",
        port=DEFAULT_INPUT_PORT,
        hz=60,
        players=(1, 2, 3, 4),
    )

    custom_cfg = parse_args(
        ["--server", " 10.0.0.5 ", "--port", "18000", "--hz", "120", "--players", "4, 2, 2"]
    )
    assert custom_cfg == ControllerConfig(
        server="10.0.0.5",
        port=18000,
        hz=120,
        players=(2, 4),
    )


@pytest.mark.parametrize(
    "argv",
    [
        [],
        ["--server", ""],
        ["--server", "   "],
        ["--server", "127.0.0.1 extra"],
        ["--server", "127.0.0.1", "--port", "0"],
        ["--server", "127.0.0.1", "--port", "-1"],
        ["--server", "127.0.0.1", "--port", "65536"],
        ["--server", "127.0.0.1", "--hz", "0"],
        ["--server", "127.0.0.1", "--hz", "-10"],
        ["--server", "127.0.0.1", "--hz", "1001"],
        ["--server", "127.0.0.1", "--players", ""],
        ["--server", "127.0.0.1", "--players", "0"],
        ["--server", "127.0.0.1", "--players", "5"],
        ["--server", "127.0.0.1", "--players", "1,5"],
        ["--server", "127.0.0.1", "--players", "1,,2"],
        ["--server", "127.0.0.1", "--players", "abc"],
    ],
)
def test_parse_args_rejects_invalid_cli_arguments(argv):
    with pytest.raises(SystemExit):
        parse_args(argv)


def test_dispatch_pygame_event_routes_input_focus_and_exit_events():
    state, sent, keys = _make_controller((1,))
    live_pressed: dict[int, bool] = {keys.K_d: True, keys.K_LSHIFT: True}
    fake_pygame = SimpleNamespace(
        QUIT=1,
        KEYDOWN=2,
        KEYUP=3,
        WINDOWFOCUSLOST=4,
        WINDOWFOCUSGAINED=5,
        K_ESCAPE=keys.K_ESCAPE,
        key=SimpleNamespace(get_pressed=lambda: live_pressed),
    )

    assert dispatch_pygame_event(SimpleNamespace(type=2, key=keys.K_w), state, fake_pygame) is True
    assert dispatch_pygame_event(SimpleNamespace(type=4), state, fake_pygame) is True
    assert dispatch_pygame_event(SimpleNamespace(type=5), state, fake_pygame) is True
    assert dispatch_pygame_event(SimpleNamespace(type=3, key=keys.K_d), state, fake_pygame) is True
    assert (
        dispatch_pygame_event(SimpleNamespace(type=2, key=keys.K_ESCAPE), state, fake_pygame)
        is False
    )
    assert dispatch_pygame_event(SimpleNamespace(type=1), state, fake_pygame) is False

    assert sent == [
        b"OBIN\x01\x01",  # W pressed
        b"OBIN\x01\x00",  # focus lost
        b"OBIN\x01\x28",  # focus gained (D + Left Shift)
        b"OBIN\x01\x20",  # D released
    ]


def test_cli_help_lists_supported_flags():
    script_bin = Path(sys.executable).parent / "overbug-controller"
    cmd = (
        [str(script_bin), "--help"]
        if script_bin.exists()
        else [
            sys.executable,
            "-m",
            "overbug_client.controller.app",
            "--help",
        ]
    )
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=5.0, check=False)
    assert proc.returncode == 0
    assert "--server" in proc.stdout
    assert "--players" in proc.stdout
