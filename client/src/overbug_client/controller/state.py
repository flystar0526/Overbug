"""Pure input state machine for the Overbug multi-player keyboard controller."""

from __future__ import annotations

from collections.abc import Callable, Mapping, Sequence
from types import MappingProxyType

from overbug_client.controller.keymap import KeyTarget
from overbug_client.protocol import MAX_PLAYERS, ButtonMask, pack_obin

# ---------------------------------------------------------------------------
# Validation & Snapshot Helpers
# ---------------------------------------------------------------------------


def _validate_player_ids(player_ids: Sequence[int]) -> tuple[int, ...]:
    """Validates player IDs (1..4) and returns them deduplicated and sorted."""
    if not player_ids:
        raise ValueError("player_ids must contain at least one player ID")
    unique_ids: set[int] = set()
    for player_id in player_ids:
        if isinstance(player_id, bool) or not isinstance(player_id, int):
            raise ValueError(f"player_id must be an int, got {type(player_id).__name__}")
        if not 1 <= player_id <= MAX_PLAYERS:
            raise ValueError(f"player_id out of range (1..{MAX_PLAYERS}): {player_id}")
        unique_ids.add(player_id)
    return tuple(sorted(unique_ids))


def _is_key_pressed(
    pressed_keys: Sequence[bool] | Mapping[int, bool],
    key_code: int,
) -> bool:
    if isinstance(pressed_keys, Mapping):
        return bool(pressed_keys.get(key_code, False))
    return bool(pressed_keys[key_code])


# ---------------------------------------------------------------------------
# Controller State Machine
# ---------------------------------------------------------------------------


class ControllerState:
    """Tracks managed players' button masks and emits 6-byte OBIN packets via callback."""

    def __init__(
        self,
        player_ids: Sequence[int],
        send_packet: Callable[[bytes], None],
        key_map: Mapping[int, KeyTarget],
    ) -> None:
        self._player_ids = _validate_player_ids(player_ids)
        self._send_packet = send_packet
        self._masks: dict[int, ButtonMask] = {
            player_id: ButtonMask.NONE for player_id in self._player_ids
        }
        self._masks_view: Mapping[int, ButtonMask] = MappingProxyType(self._masks)
        self._sent_players: set[int] = set()

        player_bindings: dict[int, list[tuple[int, ButtonMask]]] = {
            player_id: [] for player_id in self._player_ids
        }
        validated_map: dict[int, KeyTarget] = {}
        for key_code, target in key_map.items():
            if target.player_id not in player_bindings:
                raise ValueError(f"key_map references unmanaged player_id: {target.player_id}")
            validated_map[key_code] = target
            player_bindings[target.player_id].append((key_code, target.button))

        self._key_map = validated_map
        self._player_bindings: dict[int, tuple[tuple[int, ButtonMask], ...]] = {
            player_id: tuple(bindings) for player_id, bindings in player_bindings.items()
        }

    @property
    def player_ids(self) -> tuple[int, ...]:
        return self._player_ids

    @property
    def masks(self) -> Mapping[int, ButtonMask]:
        return self._masks_view

    def _emit(self, player_id: int, mask: ButtonMask) -> None:
        self._send_packet(pack_obin(player_id, mask))

    def _set_mask(self, player_id: int, mask: ButtonMask) -> None:
        if mask == self._masks[player_id]:
            return
        self._masks[player_id] = mask
        self._emit(player_id, mask)
        self._sent_players.add(player_id)

    def on_key_down(self, key_code: int) -> None:
        """Applies a key press and immediately emits an OBIN packet if the mask changed."""
        target = self._key_map.get(key_code)
        if target is None:
            return
        self._set_mask(target.player_id, self._masks[target.player_id] | target.button)

    def on_key_up(self, key_code: int) -> None:
        """Applies a key release and immediately emits an OBIN packet if the mask changed."""
        target = self._key_map.get(key_code)
        if target is None:
            return
        self._set_mask(target.player_id, self._masks[target.player_id] & ~target.button)

    def on_focus_lost(self) -> None:
        """Zeroes all held masks when the controller window loses keyboard focus."""
        for player_id in self._player_ids:
            self._set_mask(player_id, ButtonMask.NONE)

    def on_focus_gained(
        self,
        pressed_keys: Sequence[bool] | Mapping[int, bool],
    ) -> None:
        """Resynchronizes managed players from live pressed keys when focus returns."""
        for player_id in self._player_ids:
            mask = ButtonMask.NONE
            for key_code, button in self._player_bindings[player_id]:
                if _is_key_pressed(pressed_keys, key_code):
                    mask |= button
            self._set_mask(player_id, mask)

    def end_frame(self) -> None:
        """Resends OBIN packets once for every managed player whose state did not change."""
        for player_id in self._player_ids:
            if player_id not in self._sent_players:
                self._emit(player_id, self._masks[player_id])
        self._sent_players.clear()

    def release_all(self) -> None:
        """Zeroes all managed players and emits zeroed OBIN packets for clean shutdown."""
        for player_id in self._player_ids:
            self._masks[player_id] = ButtonMask.NONE
            self._emit(player_id, ButtonMask.NONE)
        self._sent_players.clear()
