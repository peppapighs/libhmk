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
#include "layout/layout.h"
#include "storage/eeconfig.h"

void advanced_key_macro_reset_state(ak_state_macro_t *state) {
  state->since = 0;
  state->deferred_tap_ticks = 0;
  state->current_node = MACRO_NODE_NONE;
  state->num_active_keycodes = 0;
}

static void advanced_key_macro_add_active_keycode(ak_state_macro_t *state,
                                                  uint8_t keycode) {
  if (keycode == KC_NO ||
      state->num_active_keycodes >= MAX_MACRO_ACTIVE_KEYCODES)
    return;

  for (uint32_t i = 0; i < state->num_active_keycodes; i++) {
    if (state->active_keycodes[i] == keycode)
      // Keycode is already active
      return;
  }

  state->active_keycodes[state->num_active_keycodes] = keycode;
  state->num_active_keycodes++;
}

static void advanced_key_macro_remove_active_keycode(ak_state_macro_t *state,
                                                     uint8_t keycode) {
  for (uint32_t i = 0; i < state->num_active_keycodes; i++) {
    if (state->active_keycodes[i] == keycode) {
      memmove(state->active_keycodes + i, state->active_keycodes + i + 1,
              sizeof(uint8_t) * (state->num_active_keycodes - i - 1));
      state->num_active_keycodes--;
      break;
    }
  }
}

static void advanced_key_macro_stop(ak_state_macro_t *state, uint8_t key) {
  for (uint32_t i = 0; i < state->num_active_keycodes; i++)
    layout_unregister(key, state->active_keycodes[i]);

  advanced_key_macro_reset_state(state);
}

static void advanced_key_macro_run_step(ak_state_macro_t *state, uint8_t key,
                                        macro_node_id_t node_id) {
  if (node_id == MACRO_NODE_NONE || node_id >= NUM_MACRO_NODES) {
    state->current_node = MACRO_NODE_NONE;
    return;
  }

  const macro_node_t *node = &CURRENT_PROFILE.macros[node_id];
  state->current_node = node_id;
  state->since = timer_read();

  switch (node->action) {
  case MACRO_ACTION_PRESS:
    layout_register(key, node->keycode);
    advanced_key_macro_add_active_keycode(state, node->keycode);
    break;

  case MACRO_ACTION_TAP:
    layout_register(key, node->keycode);
    advanced_key_macro_add_active_keycode(state, node->keycode);
    state->deferred_tap_ticks = CURRENT_PROFILE.tick_rate;
    break;

  case MACRO_ACTION_RELEASE:
    layout_unregister(key, node->keycode);
    advanced_key_macro_remove_active_keycode(state, node->keycode);
    break;

  default:
    break;
  }
}

void advanced_key_macro_clear(const advanced_key_t *ak,
                              ak_state_macro_t *state) {
  advanced_key_macro_stop(state, ak->key);
}

void advanced_key_macro(const advanced_key_t *ak, ak_state_macro_t *state,
                        const advanced_key_event_t *event) {
  const macro_t *macro = &ak->macro;

  switch (event->type) {
  case AK_EVENT_TYPE_PRESS:
    advanced_key_macro_stop(state, event->key);
    advanced_key_macro_run_step(state, event->key, macro->head);
    break;

  case AK_EVENT_TYPE_RELEASE:
    advanced_key_macro_stop(state, event->key);
    break;

  default:
    break;
  }
}

void advanced_key_macro_tick(const advanced_key_t *ak,
                             ak_state_macro_t *state) {
  if (state->current_node != MACRO_NODE_NONE &&
      state->current_node < NUM_MACRO_NODES) {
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
        if (state->deferred_tap_ticks == 0) {
          layout_unregister(ak->key, current_node->keycode);
          advanced_key_macro_remove_active_keycode(state,
                                                   current_node->keycode);
        }
      } else if (state->deferred_tap_ticks == 0 && delay_elapsed) {
        // Unlike other actions, we wait for both the delay and the
        // deferred tap ticks to elapse before running the next step.
        advanced_key_macro_run_step(state, ak->key, current_node->next);
      }
      break;

    case MACRO_ACTION_PRESS:
    case MACRO_ACTION_RELEASE:
      if (delay_elapsed)
        advanced_key_macro_run_step(state, ak->key, current_node->next);
      break;

    default:
      break;
    }
  }
}
