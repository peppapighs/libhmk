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
#include "layout/deferred_actions.h"
#include "layout/layout.h"

void advanced_key_tap_hold_reset_state(ak_state_tap_hold_t *state) {
  state->since = 0;
  state->stage = TAP_HOLD_STAGE_NONE;
}

void advanced_key_tap_hold_clear(const advanced_key_t *ak,
                                 ak_state_tap_hold_t *state) {
  if (state->stage == TAP_HOLD_STAGE_HOLD)
    layout_unregister(ak->key, ak->tap_hold.hold_keycode);
}

void advanced_key_tap_hold(const advanced_key_t *ak, ak_state_tap_hold_t *state,
                           const advanced_key_event_t *event) {
  static deferred_action_t deferred_action = {0};

  const tap_hold_t *tap_hold = &ak->tap_hold;

  switch (event->type) {
  case AK_EVENT_TYPE_PRESS:
    state->since = timer_read();
    state->stage = TAP_HOLD_STAGE_TAP;
    break;

  case AK_EVENT_TYPE_RELEASE:
    if (state->stage == TAP_HOLD_STAGE_TAP) {
      deferred_action = (deferred_action_t){
          .type = DEFERRED_ACTION_TYPE_RELEASE,
          .key = event->key,
          .keycode = tap_hold->tap_keycode,
      };
      if (deferred_action_push(&deferred_action))
        // We only perform the tap action if the release action was
        // successfully.
        layout_register(event->key, tap_hold->tap_keycode);
    } else if (state->stage == TAP_HOLD_STAGE_HOLD)
      layout_unregister(event->key, tap_hold->hold_keycode);
    state->stage = TAP_HOLD_STAGE_NONE;
    break;

  default:
    break;
  }
}

void advanced_key_tap_hold_tick(const advanced_key_t *ak,
                                ak_state_tap_hold_t *state,
                                bool has_non_tap_hold_press) {
  if (state->stage == TAP_HOLD_STAGE_TAP &&
      // If hold on other key press is enabled, immediately register the
      // hold key when another non-Tap-Hold key is pressed.
      ((has_non_tap_hold_press & ak->tap_hold.hold_on_other_key_press) ||
       // Otherwise, the key must be held for the tapping term.
       timer_elapsed(state->since) >= ak->tap_hold.tapping_term)) {
    layout_register(ak->key, ak->tap_hold.hold_keycode);
    state->stage = TAP_HOLD_STAGE_HOLD;
  }
}
