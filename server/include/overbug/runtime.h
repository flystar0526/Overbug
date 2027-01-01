#ifndef OVERBUG_SERVER_RUNTIME_H
#define OVERBUG_SERVER_RUNTIME_H

#include <stdint.h>

#include "overbug/config.h"
#include "overbug/input.h"
#include "overbug/types.h"

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

#define OB_MAX_CATCHUP_TICKS 10ULL

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

/*
 * Executes up to min(expirations, OB_MAX_CATCHUP_TICKS) fixed-timestep ticks,
 * syncing inputs and dispatching queued ACTION presses on each tick.
 * Immediately breaks out of remaining catch-up ticks if a Round Restart occurs,
 * clearing stale input state so the new Round starts with full remaining_ms.
 * Returns the number of ticks actually executed.
 */
uint64_t ob_runtime_step_ticks(struct ob_game *game, struct ob_input_state *inputs,
                               uint64_t *tick_id, uint64_t expirations);

int ob_runtime_run(const struct ob_config *cfg);

#endif /* OVERBUG_SERVER_RUNTIME_H */
