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

#include "layout/key_actions.h"

#include "keycodes.h"
#include "layout/layout_internal.h"
#include "lib/macros.h"
#include "storage/eeconfig.h"

// Keycode held by a key
typedef struct {
  // Advanced key that pressed the keycode, or `NULL` if the key is not an
  // advanced key
  const advanced_key_t *ak;
  // Key index
  uint8_t key;
  // Keycode
  uint8_t keycode;
} held_keycode_t;

// Deferred action type
typedef enum {
  DEFERRED_ACTION_TYPE_PRESS = 0,
  DEFERRED_ACTION_TYPE_RELEASE,
  DEFERRED_ACTION_TYPE_TAP,
  DEFERRED_ACTION_TYPE_PRESS_DONE,
  DEFERRED_ACTION_TYPE_RELEASE_DONE,
} deferred_action_type_t;

// Deferred action. The action will be deferred to the next matrix scan. This is
// necessary to implement features like tapping keys and DKS.
typedef struct {
  // Advanced key that performs the action
  const advanced_key_t *ak;
  // Action to perform
  uint8_t type;
  // Key index
  uint8_t key;
  // Keycode associated with the action
  uint8_t keycode;
  // Number of matrix scans to wait before executing the action
  uint8_t ticks;
} deferred_action_t;

static held_keycode_t held_keycodes[MAX_HELD_KEYCODES];
static uint32_t num_held_keycodes;

static held_keycode_t *key_action_find_held(const advanced_key_t *ak,
                                            uint8_t key, uint8_t keycode) {
  for (uint32_t i = 0; i < num_held_keycodes; i++) {
    held_keycode_t *held = &held_keycodes[i];
    if (held->ak == ak && held->key == key && held->keycode == keycode)
      return held;
  }

  return NULL;
}

static void key_action_press_now(const advanced_key_t *ak, uint8_t key,
                                 uint8_t keycode) {
  if (keycode == KC_NO)
    return;

  if (key_action_find_held(ak, key, keycode) == NULL) {
    if (num_held_keycodes == MAX_HELD_KEYCODES)
      // We would not be able to release the keycode.
      return;
    held_keycodes[num_held_keycodes++] =
        (held_keycode_t){.ak = ak, .key = key, .keycode = keycode};
  }

  layout_register(key, keycode);
}

static void key_action_release_now(const advanced_key_t *ak, uint8_t key,
                                   uint8_t keycode) {
  held_keycode_t *held = key_action_find_held(ak, key, keycode);

  if (held == NULL)
    return;

  *held = held_keycodes[--num_held_keycodes];
  for (uint32_t i = 0; i < num_held_keycodes; i++) {
    if (held_keycodes[i].keycode == keycode)
      // Another key still holds the keycode
      return;
  }

  layout_unregister(key, keycode);
}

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

static bool deferred_action_push(uint8_t type, const advanced_key_t *ak,
                                 uint8_t key, uint8_t keycode) {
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

static bool key_action_changes_profile(uint8_t keycode) {
  switch (keycode) {
  case PROFILE_RANGE:
  case SP_PROFILE_SWAP:
  case SP_PROFILE_NEXT:
    return true;

  default:
    return false;
  }
}

static void deferred_action_execute(deferred_action_t *action) {
  switch (action->type) {
  case DEFERRED_ACTION_TYPE_PRESS:
    action->type = DEFERRED_ACTION_TYPE_PRESS_DONE;
    action->ticks = CURRENT_PROFILE.tick_rate;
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

void key_action_press(const advanced_key_t *ak, uint8_t key, uint8_t keycode) {
  if (deferred_action_find(ak, key, keycode, queue_size) != NULL)
    deferred_action_push(DEFERRED_ACTION_TYPE_PRESS, ak, key, keycode);
  else
    key_action_press_now(ak, key, keycode);
}

void key_action_release(const advanced_key_t *ak, uint8_t key,
                        uint8_t keycode) {
  deferred_action_t *action =
      deferred_action_find(ak, key, keycode, queue_size);

  if (action == NULL) {
    key_action_release_now(ak, key, keycode);
    return;
  }

  // Release the keycode after its last deferred action
  switch (action->type) {
  case DEFERRED_ACTION_TYPE_PRESS:
    action->type = DEFERRED_ACTION_TYPE_TAP;
    break;

  case DEFERRED_ACTION_TYPE_PRESS_DONE:
    action->type = DEFERRED_ACTION_TYPE_RELEASE;
    break;

  default:
    // The keycode will be released.
    break;
  }
}

void key_action_tap(const advanced_key_t *ak, uint8_t key, uint8_t keycode) {
  if (deferred_action_find(ak, key, keycode, queue_size) != NULL)
    deferred_action_push(DEFERRED_ACTION_TYPE_TAP, ak, key, keycode);
  else if (deferred_action_push(DEFERRED_ACTION_TYPE_RELEASE, ak, key, keycode))
    // We only press the keycode if the release action was successfully pushed.
    // Otherwise, the keycode will be stuck in the pressed state.
    key_action_press_now(ak, key, keycode);
}

void key_action_press_deferred(const advanced_key_t *ak, uint8_t key,
                               uint8_t keycode) {
  deferred_action_push(DEFERRED_ACTION_TYPE_PRESS, ak, key, keycode);
}

void key_action_tap_deferred(const advanced_key_t *ak, uint8_t key,
                             uint8_t keycode) {
  deferred_action_push(DEFERRED_ACTION_TYPE_TAP, ak, key, keycode);
}

void key_action_release_key(uint8_t key) {
  // Releasing a keycode moves the last one to its position
  for (uint32_t i = num_held_keycodes; i-- > 0;) {
    if (held_keycodes[i].ak == NULL && held_keycodes[i].key == key)
      key_action_release(NULL, key, held_keycodes[i].keycode);
  }
}

void key_action_release_advanced_key(const advanced_key_t *ak) {
  for (uint32_t i = 0; i < queue_size; i++) {
    if (queue[i].ak == ak && queue[i].type == DEFERRED_ACTION_TYPE_PRESS)
      queue[i].type = DEFERRED_ACTION_TYPE_TAP;
  }
  for (uint32_t i = num_held_keycodes; i-- > 0;) {
    if (held_keycodes[i].ak == ak)
      key_action_release(ak, held_keycodes[i].key, held_keycodes[i].keycode);
  }
}

void key_action_release_advanced_keys(void) {
  uint32_t action_count = 0;
  for (uint32_t i = 0; i < queue_size; i++) {
    if (queue[i].ak != NULL && key_action_changes_profile(queue[i].keycode))
      // It must not undo a profile change or a factory reset.
      continue;
    if (queue[i].ak != NULL && queue[i].type == DEFERRED_ACTION_TYPE_PRESS)
      queue[i].type = DEFERRED_ACTION_TYPE_TAP;
    queue[action_count++] = queue[i];
  }
  queue_size = action_count;

  for (uint32_t i = num_held_keycodes; i-- > 0;) {
    const held_keycode_t *held = &held_keycodes[i];
    if (held->ak != NULL)
      key_action_release(held->ak, held->key, held->keycode);
  }
}

void key_action_process_deferred(void) {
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
