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

#include "layout/deferred_actions.h"

#include "layout/key_actions.h"
#include "lib/macros.h"
#include "storage/eeconfig.h"

// Deferred action queue
static uint32_t queue_size;
static deferred_action_t queue[MAX_DEFERRED_ACTIONS];

static deferred_action_t *deferred_action_find(const advanced_key_t *ak,
                                               uint8_t key, uint8_t keycode,
                                               uint32_t len) {
  for (uint32_t i = len; i-- > 0;) {
    if (queue[i].ak == ak && queue[i].key == key && queue[i].keycode == keycode)
      return &queue[i];
  }

  return NULL;
}

void deferred_action_init(void) {}

bool deferred_action_push(uint8_t type, const advanced_key_t *ak, uint8_t key,
                          uint8_t keycode) {
  if (queue_size == MAX_DEFERRED_ACTIONS)
    return false;

  queue[queue_size++] = (deferred_action_t){
      .ak = ak,
      .type = type,
      .key = key,
      .keycode = keycode,
      .ticks = CURRENT_PROFILE.tick_rate,
  };

  return true;
}

bool deferred_action_is_pending(const advanced_key_t *ak, uint8_t key,
                                uint8_t keycode) {
  return deferred_action_find(ak, key, keycode, queue_size) != NULL;
}

void deferred_action_release(const advanced_key_t *ak, uint8_t key,
                             uint8_t keycode) {
  deferred_action_t *action =
      deferred_action_find(ak, key, keycode, queue_size);

  switch (action->type) {
  case DEFERRED_ACTION_TYPE_PRESS:
    action->type = DEFERRED_ACTION_TYPE_TAP;
    break;

  case DEFERRED_ACTION_TYPE_PRESS_DONE:
    action->type = DEFERRED_ACTION_TYPE_RELEASE;
    action->ticks = CURRENT_PROFILE.tick_rate;
    break;

  default:
    // The keycode will be released.
    break;
  }
}

void deferred_action_release_all(const advanced_key_t *ak) {
  for (uint32_t i = 0; i < queue_size; i++) {
    if (queue[i].ak == ak && queue[i].type == DEFERRED_ACTION_TYPE_PRESS)
      queue[i].type = DEFERRED_ACTION_TYPE_TAP;
  }
}

static void deferred_action_execute(deferred_action_t *action) {
  // Update the action first since pressing a keycode may change the profile,
  // which also releases the keycodes in the queue.
  switch (action->type) {
  case DEFERRED_ACTION_TYPE_PRESS:
    action->type = DEFERRED_ACTION_TYPE_PRESS_DONE;
    key_action_press_now(action->ak, action->key, action->keycode);
    break;

  case DEFERRED_ACTION_TYPE_RELEASE:
    action->type = DEFERRED_ACTION_TYPE_RELEASE_DONE;
    key_action_release_now(action->ak, action->key, action->keycode);
    break;

  case DEFERRED_ACTION_TYPE_TAP:
    action->type = DEFERRED_ACTION_TYPE_RELEASE;
    action->ticks = CURRENT_PROFILE.tick_rate;
    key_action_press_now(action->ak, action->key, action->keycode);
    break;

  default:
    break;
  }
}

void deferred_action_process(void) {
  // Remove the actions that were performed in the last matrix scan
  uint32_t action_count = 0;
  for (uint32_t i = 0; i < queue_size; i++) {
    if (queue[i].type != DEFERRED_ACTION_TYPE_PRESS_DONE &&
        queue[i].type != DEFERRED_ACTION_TYPE_RELEASE_DONE)
      queue[action_count++] = queue[i];
  }
  queue_size = action_count;

  for (uint32_t i = 0; i < queue_size; i++) {
    deferred_action_t *action = &queue[i];

    // Make sure the ticks are not greater than the tick rate
    action->ticks = M_MIN(action->ticks, CURRENT_PROFILE.tick_rate);
    if (action->ticks > 0)
      action->ticks--;
    else if (deferred_action_find(action->ak, action->key, action->keycode,
                                  i) == NULL)
      // Otherwise, wait for the previous action of the same key and keycode.
      deferred_action_execute(action);
  }
}
