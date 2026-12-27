/*
 * This program is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "layout/advanced_keys/macro.h"

#include "hardware/hardware.h"
#include "keycodes.h"
#include "layout/key_actions.h"
#include "lib/macros.h"
#include "storage/eeconfig.h"

static void advanced_key_macro_stop(const advanced_key_t *ak,
                                    ak_state_macro_t *state) {
  state->stage = MACRO_STAGE_NONE;
  key_action_release_advanced_key(ak);
}

static void advanced_key_macro_run_step(const advanced_key_t *ak,
                                        ak_state_macro_t *state,
                                        macro_node_id_t node_id) {
  if (node_id == MACRO_NODE_NONE || node_id >= NUM_MACRO_NODES) {
    state->stage = MACRO_STAGE_NONE;
    return;
  }

  const macro_node_t *node = &CURRENT_PROFILE.macros[node_id];
  // Update the state first since the keycode may change the profile.
  state->stage = MACRO_STAGE_RUNNING;
  state->current_node = node_id;
  state->since = timer_read();
  state->deferred_tap_ticks = M_MAX(CURRENT_PROFILE.tick_rate, 1);

  switch (node->action) {
  case MACRO_ACTION_PRESS:
  case MACRO_ACTION_TAP:
    key_action_press(ak, ak->key, node->keycode);
    break;

  case MACRO_ACTION_RELEASE:
    key_action_release(ak, ak->key, node->keycode);
    break;

  default:
    break;
  }
}

void advanced_key_macro(const advanced_key_t *ak, ak_state_macro_t *state,
                        const advanced_key_event_t *event) {
  switch (event->type) {
  case AK_EVENT_TYPE_PRESS:
    advanced_key_macro_stop(ak, state);
    // The macro tick also runs in this matrix scan, so it runs the first step.
    // This way, every step is reported before the next one.
    state->stage = MACRO_STAGE_START;
    break;

  case AK_EVENT_TYPE_RELEASE:
    advanced_key_macro_stop(ak, state);
    break;

  default:
    break;
  }
}

void advanced_key_macro_tick(const advanced_key_t *ak,
                             ak_state_macro_t *state) {
  if (state->stage == MACRO_STAGE_START)
    advanced_key_macro_run_step(ak, state, ak->macro.head);
  else if (state->stage == MACRO_STAGE_RUNNING) {
    const macro_node_t *current_node =
        &CURRENT_PROFILE.macros[state->current_node];

    bool delay_elapsed = timer_elapsed(state->since) >= current_node->delay;
    switch (current_node->action) {
    case MACRO_ACTION_TAP:
      // Run the next macro step in a different matrix scan than the one
      // that unregistered the key in the case of consecutive taps of the
      // same keycode.
      if (state->deferred_tap_ticks > 0) {
        state->deferred_tap_ticks--;
        if (state->deferred_tap_ticks == 0)
          key_action_release(ak, ak->key, current_node->keycode);
      } else if (state->deferred_tap_ticks == 0 && delay_elapsed) {
        // Unlike other actions, we wait for both the delay and the
        // deferred tap ticks to elapse before running the next step.
        advanced_key_macro_run_step(ak, state, current_node->next);
      }
      break;

    case MACRO_ACTION_PRESS:
    case MACRO_ACTION_RELEASE:
      if (delay_elapsed)
        advanced_key_macro_run_step(ak, state, current_node->next);
      break;

    default:
      break;
    }
  }
}
