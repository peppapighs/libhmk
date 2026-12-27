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

#include "layout/advanced_keys/tap_hold.h"

#include "hardware/hardware.h"
#include "layout/key_actions.h"
#include "matrix/matrix.h"

static void advanced_key_tap_hold_start_hold(const advanced_key_t *ak,
                                             ak_state_tap_hold_t *state) {
  // Update the state first since the keycode may change the profile.
  state->stage = TAP_HOLD_STAGE_HOLD;
  key_action_press(ak, ak->key, ak->tap_hold.hold_keycode);
}

void advanced_key_tap_hold(const advanced_key_t *ak, ak_state_tap_hold_t *state,
                           const advanced_key_event_t *event) {
  const tap_hold_t *tap_hold = &ak->tap_hold;
  const uint8_t stage = state->stage;

  switch (event->type) {
  case AK_EVENT_TYPE_PRESS:
    state->since = timer_read();
    state->stage = TAP_HOLD_STAGE_TAP;
    break;

  case AK_EVENT_TYPE_RELEASE:
    // Update the state first since the keycode may change the profile.
    state->stage = TAP_HOLD_STAGE_NONE;
    if (stage == TAP_HOLD_STAGE_TAP)
      key_action_tap(ak, event->key, tap_hold->tap_keycode);
    else if (stage == TAP_HOLD_STAGE_HOLD)
      key_action_release(ak, event->key, tap_hold->hold_keycode);
    break;

  default:
    break;
  }
}

bool advanced_key_tap_hold_perform_hold_on_other_key_press(
    const advanced_key_t *ak, ak_state_tap_hold_t *state) {
  if (state->stage != TAP_HOLD_STAGE_TAP ||
      !ak->tap_hold.hold_on_other_key_press ||
      // The key is released in this matrix scan, so it is a tap.
      !key_matrix[ak->key].is_pressed)
    return false;

  advanced_key_tap_hold_start_hold(ak, state);

  return true;
}

void advanced_key_tap_hold_tick(const advanced_key_t *ak,
                                ak_state_tap_hold_t *state,
                                bool has_non_tap_hold_press) {
  if (state->stage == TAP_HOLD_STAGE_TAP &&
      // If hold on other key press is enabled, immediately register the
      // hold key when another non-Tap-Hold key is pressed.
      ((has_non_tap_hold_press & ak->tap_hold.hold_on_other_key_press) ||
       // Otherwise, the key must be held for the tapping term.
       timer_elapsed(state->since) >= ak->tap_hold.tapping_term))
    advanced_key_tap_hold_start_hold(ak, state);
}
