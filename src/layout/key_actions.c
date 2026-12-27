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
#include "layout/deferred_actions.h"
#include "layout/layout.h"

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

void key_action_press_now(const advanced_key_t *ak, uint8_t key,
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

void key_action_release_now(const advanced_key_t *ak, uint8_t key,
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

void key_action_press(const advanced_key_t *ak, uint8_t key, uint8_t keycode) {
  if (deferred_action_is_pending(ak, key, keycode))
    deferred_action_push(DEFERRED_ACTION_TYPE_PRESS, ak, key, keycode);
  else
    key_action_press_now(ak, key, keycode);
}

void key_action_release(const advanced_key_t *ak, uint8_t key,
                        uint8_t keycode) {
  if (deferred_action_is_pending(ak, key, keycode))
    deferred_action_release(ak, key, keycode);
  else
    key_action_release_now(ak, key, keycode);
}

void key_action_tap(const advanced_key_t *ak, uint8_t key, uint8_t keycode) {
  if (deferred_action_is_pending(ak, key, keycode))
    deferred_action_push(DEFERRED_ACTION_TYPE_TAP, ak, key, keycode);
  else if (deferred_action_push(DEFERRED_ACTION_TYPE_RELEASE, ak, key, keycode))
    // We only press the keycode if the release action was successfully pushed.
    // Otherwise, the keycode will be stuck in the pressed state.
    key_action_press_now(ak, key, keycode);
}

void key_action_release_key(uint8_t key) {
  // Releasing a keycode moves the last one to its position
  for (uint32_t i = num_held_keycodes; i-- > 0;) {
    if (held_keycodes[i].ak == NULL && held_keycodes[i].key == key)
      key_action_release(NULL, key, held_keycodes[i].keycode);
  }
}

void key_action_release_advanced_key(const advanced_key_t *ak) {
  deferred_action_release_all(ak);
  for (uint32_t i = num_held_keycodes; i-- > 0;) {
    if (held_keycodes[i].ak == ak)
      key_action_release(ak, held_keycodes[i].key, held_keycodes[i].keycode);
  }
}
