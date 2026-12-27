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

#include "layout/advanced_keys/dynamic_keystroke.h"

#include "keycodes.h"
#include "layout/deferred_actions.h"
#include "layout/key_actions.h"
#include "matrix/matrix.h"

static void advanced_key_dynamic_keystroke_run_actions(const advanced_key_t *ak,
                                                       uint8_t event_type) {
  const dynamic_keystroke_t *dks = &ak->dynamic_keystroke;
  // We arrange the event types so that we can use the event type as an index
  // to the bitmap.
  const uint8_t shift = (event_type - AK_EVENT_TYPE_PRESS) * 2;

  // All actions except for `DKS_ACTION_HOLD` require the keycode to be released
  // first.
  for (uint32_t i = 0; i < NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS; i++) {
    if (((dks->bitmap[i] >> shift) & 3) != DKS_ACTION_HOLD)
      key_action_release(ak, ak->key, dks->keycodes[i]);
  }

  // The report may have been modified in the previous step so we defer the
  // presses to the next matrix scan.
  for (uint32_t i = 0; i < NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS; i++) {
    const uint8_t action = (dks->bitmap[i] >> shift) & 3;

    if (dks->keycodes[i] == KC_NO)
      continue;

    if (action == DKS_ACTION_TAP ||
        // There is no other event to release the keycode.
        (action == DKS_ACTION_PRESS && event_type == AK_EVENT_TYPE_RELEASE))
      deferred_action_push(DEFERRED_ACTION_TYPE_TAP, ak, ak->key,
                           dks->keycodes[i]);
    else if (action == DKS_ACTION_PRESS)
      deferred_action_push(DEFERRED_ACTION_TYPE_PRESS, ak, ak->key,
                           dks->keycodes[i]);
  }
}

void advanced_key_dynamic_keystroke(const advanced_key_t *ak,
                                    ak_state_dynamic_keystroke_t *state,
                                    const advanced_key_event_t *event) {
  bool is_bottomed_out = (key_matrix[event->key].distance >=
                          ak->dynamic_keystroke.bottom_out_point);

  switch (event->type) {
  case AK_EVENT_TYPE_PRESS:
    // Disable Rapid Trigger when the key is bound with Dynamic Keystroke
    matrix_disable_rapid_trigger(event->key, true);
    advanced_key_dynamic_keystroke_run_actions(ak, AK_EVENT_TYPE_PRESS);
    // If the key is already bottomed out, the event is processed in the next
    // matrix scan, so that the actions are performed in order.
    state->is_bottomed_out = false;
    state->is_bottom_out_deferred = is_bottomed_out;
    break;

  case AK_EVENT_TYPE_HOLD:
    is_bottomed_out |= state->is_bottom_out_deferred;
    state->is_bottom_out_deferred = false;
    if (is_bottomed_out == state->is_bottomed_out)
      break;
    state->is_bottomed_out = is_bottomed_out;
    advanced_key_dynamic_keystroke_run_actions(
        ak, is_bottomed_out ? AK_EVENT_TYPE_BOTTOM_OUT
                            : AK_EVENT_TYPE_RELEASE_FROM_BOTTOM_OUT);
    break;

  case AK_EVENT_TYPE_RELEASE:
    // Key release is prioritized over release from bottom out.
    matrix_disable_rapid_trigger(event->key, false);
    if (state->is_bottom_out_deferred)
      // There was no hold event before the release.
      advanced_key_dynamic_keystroke_run_actions(ak, AK_EVENT_TYPE_BOTTOM_OUT);
    key_action_release_advanced_key(ak);
    advanced_key_dynamic_keystroke_run_actions(ak, AK_EVENT_TYPE_RELEASE);
    break;

  default:
    break;
  }
}
