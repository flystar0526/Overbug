import json

import pytest

from overbug_client.protocol import (
    BoardItem,
    ButtonMask,
    MaterialItem,
    ProtocolError,
    pack_obin,
    parse_obst,
)

# ---------------------------------------------------------------------------
# Sample Payload Fixtures
# ---------------------------------------------------------------------------


def _sample_obst_dict() -> dict:
    return {
        "packet_id": "OBST",
        "tick_id": 15,
        "round_id": 1,
        "players_count": 1,
        "remaining_ms": 180000,
        "score": 25,
        "completed": 1,
        "recycled": 2,
        "game_over": False,
        "world": {
            "width": 1280.0,
            "height": 720.0,
            "floor": {"x": 70.0, "y": 96.0, "w": 1140.0, "h": 540.0},
        },
        "stations": [
            {
                "id": "bin_resistor",
                "type": "material_bin",
                "x": 92.0,
                "y": 160.0,
                "w": 92.0,
                "h": 62.0,
                "component": "resistor",
            },
            {
                "id": "welder_1",
                "type": "welder",
                "x": 304.0,
                "y": 542.0,
                "w": 132.0,
                "h": 68.0,
                "board": {
                    "kind": "board",
                    "board_id": 3,
                    "state": "soldering",
                    "counts": [1, 0, 0],
                    "locked_order_id": 0,
                },
                "pending_material": {"kind": "material", "component": "capacitor"},
                "progress": 0.5,
            },
            {
                "id": "verifier_1",
                "type": "verifier",
                "x": 786.0,
                "y": 118.0,
                "w": 136.0,
                "h": 68.0,
                "item": None,
                "progress": 0.0,
            },
        ],
        "players": [
            {
                "id": 1,
                "x": 560.0,
                "y": 370.0,
                "stamina_ms": 2000,
                "stamina_max_ms": 2000,
                "dashing": False,
                "exhausted": False,
                "held": {"kind": "material", "component": "inductor"},
            }
        ],
        "orders": [{"id": 1, "req": [1, 1, 0], "locked_board_id": 0}],
    }


# ---------------------------------------------------------------------------
# OBIN Encoding Tests
# ---------------------------------------------------------------------------


def test_pack_obin_encodes_6_byte_packet():
    packet = pack_obin(2, ButtonMask.RIGHT | ButtonMask.SOLDER)
    assert len(packet) == 6
    assert packet == b"OBIN\x02\x28"


@pytest.mark.parametrize(
    ("player_id", "mask"),
    [
        (0, 0),
        (5, 0),
        (1, 0x40),
        (1, -1),
        (True, 0),
    ],
)
def test_pack_obin_rejects_invalid_inputs(player_id, mask):
    with pytest.raises(ProtocolError):
        pack_obin(player_id, mask)


# ---------------------------------------------------------------------------
# OBST Decoding Tests
# ---------------------------------------------------------------------------


def test_parse_obst_parses_typed_snapshot():
    raw = json.dumps(_sample_obst_dict()).encode("utf-8")
    snap = parse_obst(raw)

    assert snap.tick_id == 15
    assert snap.round_id == 1
    assert snap.players_count == 1
    assert snap.world.width == 1280.0
    assert snap.world.floor.w == 1140.0
    assert len(snap.stations) == 3
    assert snap.stations[0].component == "resistor"
    assert isinstance(snap.stations[1].board, BoardItem)
    assert snap.stations[1].board.counts == (1, 0, 0)
    assert isinstance(snap.stations[1].pending_material, MaterialItem)
    assert snap.stations[1].pending_material.component == "capacitor"
    assert snap.stations[2].type == "verifier"
    assert isinstance(snap.players[0].held, MaterialItem)
    assert snap.players[0].held.component == "inductor"
    assert snap.orders[0].req == (1, 1, 0)


@pytest.mark.parametrize(
    "bad_payload",
    [
        b"not json",
        b"[]",
        b'{"packet_id":"OTHER"}',
        json.dumps({**_sample_obst_dict(), "tick_id": True}).encode(),
        json.dumps(
            {
                **_sample_obst_dict(),
                "stations": [
                    {
                        "id": "v1",
                        "type": "verification_computer",
                        "x": 0,
                        "y": 0,
                        "w": 10,
                        "h": 10,
                    }
                ],
            }
        ).encode(),
        json.dumps(
            {
                **_sample_obst_dict(),
                "stations": [
                    {
                        "id": "table_1",
                        "type": "table",
                        "x": 0,
                        "y": 0,
                        "w": 10,
                        "h": 10,
                    }
                ],
            }
        ).encode(),
        json.dumps(
            {
                **_sample_obst_dict(),
                "players": [
                    {
                        "id": 1,
                        "x": 560.0,
                        "y": 370.0,
                        "stamina_ms": 2000,
                        "stamina_max_ms": 2000,
                        "dashing": False,
                        "exhausted": False,
                    }
                ],
            }
        ).encode(),
        json.dumps({**_sample_obst_dict(), "players_count": 2}).encode(),
    ],
)
def test_parse_obst_rejects_malformed_payloads(bad_payload):
    with pytest.raises(ProtocolError):
        parse_obst(bad_payload)
