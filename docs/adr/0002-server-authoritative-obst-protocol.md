# Server-authoritative OBST snapshots with static station geometry

Every `OBST` JSON packet includes the world dimensions and all stations' static geometry (`id`, `type`, `x`, `y`, `w`, `h`) alongside their dynamic state, while `OBIN` remains a fixed 6-byte binary UDP packet. This eliminates C/Python geometry duplication and makes the Python display a stateless thin client at the cost of ~1.2 KB per `OBST` packet (~24 KB/s at 20 Hz, well within LAN/localhost UDP limits).

## Considered Options

- **Keep static layout duplicated in C and Python (Lab 5)**: Smallest packets, but any map change or station rename must be hand-synced across two languages.
- **Shared world spec file with build-time codegen**: Avoids extra packet bytes, but adds a code generation step to the build pipeline and still couples client builds to a specific map version.
- **Server-authoritative `OBST` + fixed 6-byte `OBIN`**: Zero client map hardcoding and a clean unidirectional data flow, while keeping the Raspberry Pi `reader` allocation-free and minimal.

## Consequences

- Display clients from earlier course labs that rely on hardcoded station tables and `"verification_computer"` naming are not wire-compatible.
- Adding or relocating stations on the server automatically takes effect on the display without client code changes.
