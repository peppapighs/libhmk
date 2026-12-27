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

#include "layout/advanced_keys/toggle.h"

#include "hardware/hardware.h"
#include "layout/key_actions.h"

void advanced_key_toggle(const advanced_key_t *ak, ak_state_toggle_t *state,
                         const advanced_key_event_t *event) {
  const toggle_t *toggle = &ak->toggle;

  switch (event->type) {
  case AK_EVENT_TYPE_PRESS:
    // Update the state first since the keycode may change the profile.
    state->is_toggled = !state->is_toggled;
    if (state->is_toggled) {
      state->since = timer_read();
      state->stage = TOGGLE_STAGE_TOGGLE;
    } else
      // If the key is toggled off, we use the normal key behavior.
      state->stage = TOGGLE_STAGE_NORMAL;
    key_action_press(ak, event->key, toggle->keycode);
    break;

  case AK_EVENT_TYPE_RELEASE:
    if (!state->is_toggled)
      key_action_release(ak, event->key, toggle->keycode);
    state->stage = TOGGLE_STAGE_NONE;
    break;

  default:
    break;
  }
}

void advanced_key_toggle_tick(const advanced_key_t *ak,
                              ak_state_toggle_t *state) {
  if (state->stage == TOGGLE_STAGE_TOGGLE &&
      timer_elapsed(state->since) >= ak->toggle.tapping_term) {
    // If the key is held for more than the tapping term, switch to the
    // normal key behavior.
    state->stage = TOGGLE_STAGE_NORMAL;
    // Always toggle the key off when in normal behavior
    state->is_toggled = false;
  }
}
