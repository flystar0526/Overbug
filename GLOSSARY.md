# Overbug

A cooperative multiplayer PCB assembly and repair game spanning a Raspberry Pi GPIO keypad driver, a real-time C game server, and Python display and controller clients.

## Language

### World & Equipment

**Station**:
An interactive fixture placed at a fixed rectangle on the factory floor, such as a material bin, intake, table, welder, verifier, shipping dock, or trash bin.
_Avoid_: Facility

**Welder**:
A station that holds one board and one pending material, attaching the material onto the board when a nearby player holds the solder button for the required duration.
_Avoid_: Soldering station, workbench

**Verifier**:
A station that automatically inspects a placed board against open orders and marks it as passed (locking the matching order) or failed.
_Avoid_: Verification computer, tester

### Items & Production

**Component**:
One of the three electronic part types required by orders: resistor, capacitor, or inductor.
_Avoid_: Part type

**Material**:
A carryable or placeable single-component item taken from a material bin and consumed by a welder.
_Avoid_: Raw part, ingredient

**Board**:
A circuit board spawned at intake that accumulates soldered components and progresses through states: `raw`, `soldering`, `ready_to_test`, `passed`, or `failed`.
_Avoid_: PCB, circuit

**Order**:
A customer demand specifying required component counts; when a board passes verification, it locks one matching unlocked order until shipped.
_Avoid_: Ticket, recipe

### Player Actions & Round

**Solder**:
The player action (and corresponding controller button) that advances an adjacent active welder, or triggers a dash when moving away from an active welder.
_Avoid_: Weld button

**Dash**:
A temporary movement speed boost triggered by holding the solder button while moving away from an active welder, consuming stamina.
_Avoid_: Sprint, boost

**Stamina**:
A per-player resource drained during a dash and regenerated otherwise; emptying it causes exhaustion until stamina recovers past a threshold.
_Avoid_: Energy

**Round**:
A timed play session with its own score, shipped/recycled counts, and order stream, restartable after time expires via the restart button combination.
_Avoid_: Match, game session

### Protocol

**OBIN**:
The fixed 6-byte binary UDP input packet sent from a controller to the server carrying one player's 6-bit button state.
_Avoid_: Input frame

**OBST**:
The self-describing JSON UDP state snapshot broadcast from the server to the display client containing the world layout, stations, players, orders, and round status.
_Avoid_: State frame

