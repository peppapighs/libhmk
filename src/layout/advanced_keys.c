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

#include "layout/advanced_keys.h"

#include "layout/advanced_keys/dynamic_keystroke.h"
#include "layout/advanced_keys/macro.h"
#include "layout/advanced_keys/null_bind.h"
#include "layout/advanced_keys/tap_hold.h"
#include "layout/advanced_keys/toggle.h"
#include "layout/key_actions.h"
#include "matrix/matrix.h"
#include "storage/eeconfig.h"

// Advanced key state
typedef union {
  ak_state_null_bind_t null_bind;
  ak_state_dynamic_keystroke_t dynamic_keystroke;
  ak_state_tap_hold_t tap_hold;
  ak_state_toggle_t toggle;
  ak_state_macro_t macro;
} advanced_key_state_t;

static advanced_key_state_t ak_states[NUM_ADVANCED_KEYS];

void advanced_key_init(void) { memset(ak_states, 0, sizeof(ak_states)); }

void advanced_key_clear(void) {
  // Release any keys that are currently pressed
  for (uint32_t i = 0; i < NUM_ADVANCED_KEYS; i++)
    key_action_release_advanced_key(&CURRENT_PROFILE.advanced_keys[i]);
  matrix_restore_rapid_trigger();

  // Clear the advanced key states
  advanced_key_init();
}

void advanced_key_process(const advanced_key_event_t *event) {
  if (event->ak_index >= NUM_ADVANCED_KEYS)
    return;

  const advanced_key_t *ak = &CURRENT_PROFILE.advanced_keys[event->ak_index];
  advanced_key_state_t *state = &ak_states[event->ak_index];

  switch (ak->type) {
  case AK_TYPE_NULL_BIND:
    advanced_key_null_bind(ak, &state->null_bind, event);
    break;

  case AK_TYPE_DYNAMIC_KEYSTROKE:
    advanced_key_dynamic_keystroke(ak, &state->dynamic_keystroke, event);
    break;

  case AK_TYPE_TAP_HOLD:
    advanced_key_tap_hold(ak, &state->tap_hold, event);
    break;

  case AK_TYPE_TOGGLE:
    advanced_key_toggle(ak, &state->toggle, event);
    break;

  case AK_TYPE_MACRO:
    advanced_key_macro(ak, &state->macro, event);
    break;

  default:
    break;
  }
}

bool advanced_key_perform_hold_on_other_key_press(void) {
  bool has_hold = false;
  for (uint32_t i = 0; i < NUM_ADVANCED_KEYS; i++) {
    const advanced_key_t *ak = &CURRENT_PROFILE.advanced_keys[i];

    if (ak->type == AK_TYPE_TAP_HOLD)
      has_hold |= advanced_key_tap_hold_perform_hold_on_other_key_press(
          ak, &ak_states[i].tap_hold);
  }

  return has_hold;
}

void advanced_key_tick(bool has_non_tap_hold_press) {
  for (uint32_t i = 0; i < NUM_ADVANCED_KEYS; i++) {
    const advanced_key_t *ak = &CURRENT_PROFILE.advanced_keys[i];
    advanced_key_state_t *state = &ak_states[i];

    switch (ak->type) {
    case AK_TYPE_TAP_HOLD:
      advanced_key_tap_hold_tick(ak, &state->tap_hold, has_non_tap_hold_press);
      break;

    case AK_TYPE_TOGGLE:
      advanced_key_toggle_tick(ak, &state->toggle);
      break;

    case AK_TYPE_MACRO:
      advanced_key_macro_tick(ak, &state->macro);
      break;

    default:
      break;
    }
  }
}
