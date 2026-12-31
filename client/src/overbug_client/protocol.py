"""Typed OBIN and OBST protocol codecs shared by Overbug Python clients."""

from __future__ import annotations

import json
from dataclasses import dataclass
from enum import IntFlag
from typing import Any

# ---------------------------------------------------------------------------
# Protocol Constants
# ---------------------------------------------------------------------------

OBIN_MAGIC = b"OBIN"
OBIN_PACKET_SIZE = 6
MAX_PLAYERS = 4

DEFAULT_INPUT_PORT = 17666
DEFAULT_DISPLAY_PORT = 17667
DEFAULT_DISPLAY_HOST = "127.0.0.1"

VALID_COMPONENTS = frozenset({"resistor", "capacitor", "inductor"})
VALID_BOARD_STATES = frozenset({"raw", "soldering", "ready_to_test", "passed", "failed"})
VALID_STATION_TYPES = frozenset(
    {"material_bin", "intake", "table", "welder", "verifier", "shipping", "trash"}
)


# ---------------------------------------------------------------------------
# Errors & Input Bitmasks
# ---------------------------------------------------------------------------


class ProtocolError(ValueError):
    """Raised when encoding or decoding an OBIN/OBST packet fails validation."""


class ButtonMask(IntFlag):
    """Canonical 6-bit controller button bitmask matching include/overbug/buttons.h."""

    NONE = 0x00
    UP = 0x01
    DOWN = 0x02
    LEFT = 0x04
    RIGHT = 0x08
    ACTION = 0x10
    SOLDER = 0x20
    VALID_MASK = 0x3F


# ---------------------------------------------------------------------------
# Snapshot Data Models
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class WorldRect:
    x: float
    y: float
    w: float
    h: float


@dataclass(frozen=True)
class WorldSpec:
    width: float
    height: float
    floor: WorldRect


@dataclass(frozen=True)
class MaterialItem:
    component: str


@dataclass(frozen=True)
class BoardItem:
    board_id: int
    state: str
    counts: tuple[int, int, int]
    locked_order_id: int


ItemState = MaterialItem | BoardItem


@dataclass(frozen=True)
class StationState:
    id: str
    type: str
    x: float
    y: float
    w: float
    h: float
    component: str | None = None
    item: ItemState | None = None
    board: BoardItem | None = None
    pending_material: MaterialItem | None = None
    progress: float = 0.0


@dataclass(frozen=True)
class PlayerState:
    id: int
    x: float
    y: float
    stamina_ms: int
    stamina_max_ms: int
    dashing: bool
    exhausted: bool
    held: ItemState | None


@dataclass(frozen=True)
class OrderState:
    id: int
    req: tuple[int, int, int]
    locked_board_id: int


@dataclass(frozen=True)
class GameSnapshot:
    tick_id: int
    round_id: int
    players_count: int
    remaining_ms: int
    score: int
    completed: int
    recycled: int
    game_over: bool
    world: WorldSpec
    stations: tuple[StationState, ...]
    players: tuple[PlayerState, ...]
    orders: tuple[OrderState, ...]


# ---------------------------------------------------------------------------
# OBIN Packet Encoder
# ---------------------------------------------------------------------------


def pack_obin(player_id: int, buttons: ButtonMask | int) -> bytes:
    """Encodes a single player's 6-bit button mask into a 6-byte OBIN UDP packet."""
    if isinstance(player_id, bool) or not isinstance(player_id, int):
        raise ProtocolError(f"player_id must be an int, got {type(player_id).__name__}")
    if not 1 <= player_id <= MAX_PLAYERS:
        raise ProtocolError(f"player_id out of range (1..{MAX_PLAYERS}): {player_id}")

    if isinstance(buttons, bool) or not isinstance(buttons, int):
        raise ProtocolError(f"buttons must be an int or ButtonMask, got {type(buttons).__name__}")
    mask = int(buttons)
    if mask < 0 or (mask & ~int(ButtonMask.VALID_MASK)) != 0:
        raise ProtocolError(f"button_mask outside valid 6-bit range: {mask:#x}")

    return OBIN_MAGIC + bytes((player_id, mask))


# ---------------------------------------------------------------------------
# JSON Validation Helpers
# ---------------------------------------------------------------------------


def _require_dict(obj: Any, label: str) -> dict[str, Any]:
    if not isinstance(obj, dict):
        raise ProtocolError(f"Expected object for {label}")
    return obj


def _require_list(obj: Any, label: str) -> list[Any]:
    if not isinstance(obj, list):
        raise ProtocolError(f"Expected list for {label}")
    return obj


def _require_int(obj: dict[str, Any], key: str) -> int:
    val = obj.get(key)
    if isinstance(val, bool) or not isinstance(val, int):
        raise ProtocolError(f"Expected integer field '{key}'")
    return val


def _require_float(obj: dict[str, Any], key: str) -> float:
    val = obj.get(key)
    if isinstance(val, bool) or not isinstance(val, (int, float)):
        raise ProtocolError(f"Expected numeric field '{key}'")
    return float(val)


def _require_bool(obj: dict[str, Any], key: str) -> bool:
    val = obj.get(key)
    if not isinstance(val, bool):
        raise ProtocolError(f"Expected boolean field '{key}'")
    return val


def _require_str(obj: dict[str, Any], key: str) -> str:
    val = obj.get(key)
    if not isinstance(val, str):
        raise ProtocolError(f"Expected string field '{key}'")
    return val


def _require_key(obj: dict[str, Any], key: str, label: str) -> Any:
    if key not in obj:
        raise ProtocolError(f"Missing required field '{key}' in {label}")
    return obj[key]


def _parse_int_triple(obj: dict[str, Any], key: str) -> tuple[int, int, int]:
    raw = _require_list(obj.get(key), key)
    if len(raw) != 3 or any(isinstance(v, bool) or not isinstance(v, int) for v in raw):
        raise ProtocolError(f"Expected 3-integer list for '{key}'")
    return (raw[0], raw[1], raw[2])


# ---------------------------------------------------------------------------
# OBST Entity Decoders
# ---------------------------------------------------------------------------


def _parse_item(raw: Any, label: str) -> ItemState | None:
    if raw is None:
        return None
    data = _require_dict(raw, label)
    kind = _require_str(data, "kind")
    if kind == "material":
        component = _require_str(data, "component")
        if component not in VALID_COMPONENTS:
            raise ProtocolError(f"Unknown material component: {component!r}")
        return MaterialItem(component=component)
    if kind == "board":
        state = _require_str(data, "state")
        if state not in VALID_BOARD_STATES:
            raise ProtocolError(f"Unknown board state: {state!r}")
        return BoardItem(
            board_id=_require_int(data, "board_id"),
            state=state,
            counts=_parse_int_triple(data, "counts"),
            locked_order_id=_require_int(data, "locked_order_id"),
        )
    raise ProtocolError(f"Unknown item kind: {kind!r}")


def _parse_world(raw: Any) -> WorldSpec:
    data = _require_dict(raw, "world")
    floor_data = _require_dict(data.get("floor"), "world.floor")
    return WorldSpec(
        width=_require_float(data, "width"),
        height=_require_float(data, "height"),
        floor=WorldRect(
            x=_require_float(floor_data, "x"),
            y=_require_float(floor_data, "y"),
            w=_require_float(floor_data, "w"),
            h=_require_float(floor_data, "h"),
        ),
    )


def _parse_station(raw: Any) -> StationState:
    data = _require_dict(raw, "station")
    station_id = _require_str(data, "id")
    station_type = _require_str(data, "type")
    if station_type not in VALID_STATION_TYPES:
        raise ProtocolError(f"Unknown station type: {station_type!r}")

    component: str | None = None
    item: ItemState | None = None
    board: BoardItem | None = None
    pending_material: MaterialItem | None = None
    progress = 0.0

    if station_type == "material_bin":
        component = _require_str(data, "component")
        if component not in VALID_COMPONENTS:
            raise ProtocolError(f"Unknown material_bin component: {component!r}")
    elif station_type == "table":
        item = _parse_item(
            _require_key(data, "item", f"station[{station_id}]"),
            f"station[{station_id}].item",
        )
    elif station_type == "welder":
        parsed_board = _parse_item(
            _require_key(data, "board", f"station[{station_id}]"),
            f"station[{station_id}].board",
        )
        if parsed_board is not None and not isinstance(parsed_board, BoardItem):
            raise ProtocolError(f"Welder '{station_id}' board must be a board item")
        board = parsed_board

        parsed_mat = _parse_item(
            _require_key(data, "pending_material", f"station[{station_id}]"),
            f"station[{station_id}].pending_material",
        )
        if parsed_mat is not None and not isinstance(parsed_mat, MaterialItem):
            raise ProtocolError(f"Welder '{station_id}' pending_material must be a material item")
        pending_material = parsed_mat
        progress = _require_float(data, "progress")
    elif station_type == "verifier":
        parsed_item = _parse_item(
            _require_key(data, "item", f"station[{station_id}]"),
            f"station[{station_id}].item",
        )
        if parsed_item is not None and not isinstance(parsed_item, BoardItem):
            raise ProtocolError(f"Verifier '{station_id}' item must be a board item")
        item = parsed_item
        progress = _require_float(data, "progress")

    return StationState(
        id=station_id,
        type=station_type,
        x=_require_float(data, "x"),
        y=_require_float(data, "y"),
        w=_require_float(data, "w"),
        h=_require_float(data, "h"),
        component=component,
        item=item,
        board=board,
        pending_material=pending_material,
        progress=progress,
    )


def _parse_player(raw: Any) -> PlayerState:
    data = _require_dict(raw, "player")
    return PlayerState(
        id=_require_int(data, "id"),
        x=_require_float(data, "x"),
        y=_require_float(data, "y"),
        stamina_ms=_require_int(data, "stamina_ms"),
        stamina_max_ms=_require_int(data, "stamina_max_ms"),
        dashing=_require_bool(data, "dashing"),
        exhausted=_require_bool(data, "exhausted"),
        held=_parse_item(_require_key(data, "held", "player"), "player.held"),
    )


def _parse_order(raw: Any) -> OrderState:
    data = _require_dict(raw, "order")
    return OrderState(
        id=_require_int(data, "id"),
        req=_parse_int_triple(data, "req"),
        locked_board_id=_require_int(data, "locked_board_id"),
    )


# ---------------------------------------------------------------------------
# OBST Snapshot Decoder
# ---------------------------------------------------------------------------


def parse_obst(payload: bytes | str) -> GameSnapshot:
    """Decodes and validates an OBST JSON UDP datagram into a typed GameSnapshot."""
    try:
        text = payload.decode("utf-8") if isinstance(payload, bytes) else payload
        raw = json.loads(text)
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ProtocolError(f"Malformed OBST JSON: {exc}") from exc

    data = _require_dict(raw, "OBST")
    if data.get("packet_id") != "OBST":
        raise ProtocolError(f"Invalid packet_id: {data.get('packet_id')!r}")

    stations = tuple(_parse_station(s) for s in _require_list(data.get("stations"), "stations"))
    players = tuple(_parse_player(p) for p in _require_list(data.get("players"), "players"))
    orders = tuple(_parse_order(o) for o in _require_list(data.get("orders"), "orders"))

    players_count = _require_int(data, "players_count")
    if players_count != len(players):
        raise ProtocolError(
            f"players_count ({players_count}) does not match players length ({len(players)})"
        )

    return GameSnapshot(
        tick_id=_require_int(data, "tick_id"),
        round_id=_require_int(data, "round_id"),
        players_count=players_count,
        remaining_ms=_require_int(data, "remaining_ms"),
        score=_require_int(data, "score"),
        completed=_require_int(data, "completed"),
        recycled=_require_int(data, "recycled"),
        game_over=_require_bool(data, "game_over"),
        world=_parse_world(data.get("world")),
        stations=stations,
        players=players,
        orders=orders,
    )
