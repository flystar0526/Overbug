# Two-thread game and TX server pipeline with latest-state mailbox

The game server uses two threads—a `game` thread (running `poll()` over UDP `OBIN` input and a 50 ms `timerfd`) and a `tx` thread (serializing and sending `OBST` snapshots)—connected by a single overwriting latest-state mailbox.

## Considered Options

- **Single-threaded loop**: Simpler, but JSON serialization and UDP transmission stall the simulation loop on the same core.
- **Three-thread pipeline (`rx` → `game` → `tx`)**: Adds an `input_mailbox` lock and consumes an extra CPU core even though `rx` measured only ~0.06% CPU usage in Lab 3 benchmarks, increasing key-press latency slightly under contention.
- **Two-thread pipeline (`game` → `tx`)**: Keeps input draining inline at the start of the `game` loop (zero input lock contention) while overlapping simulation and `OBST` serialization/sending across two cores.

## Consequences

- Only the `game` thread mutates live game state; `tx` operates exclusively on its copied snapshot.
- If `tx` falls behind, newer snapshots overwrite undelivered ones in the mailbox so display latency never queues up.
