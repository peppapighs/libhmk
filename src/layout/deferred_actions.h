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

#pragma once

#include "common.h"
#include "storage/eeconfig_types.h"

//--------------------------------------------------------------------+
// Deferred Actions
//--------------------------------------------------------------------+

#if !defined(MAX_DEFERRED_ACTIONS)
// Maximum number of deferred actions of all the keys
#define MAX_DEFERRED_ACTIONS 32
#endif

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

//--------------------------------------------------------------------+
// Deferred Action API
//--------------------------------------------------------------------+

/**
 * @brief Initialize the deferred action module
 *
 * @return None
 */
void deferred_action_init(void);

/**
 * @brief Push a deferred action to the queue
 *
 * @param type Deferred action type
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return true if the action was pushed, false if the queue is full
 */
bool deferred_action_push(uint8_t type, const advanced_key_t *ak, uint8_t key,
                          uint8_t keycode);

/**
 * @brief Check whether there is a deferred action of a key and keycode
 *
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return true if there is a deferred action, false otherwise
 */
bool deferred_action_is_pending(const advanced_key_t *ak, uint8_t key,
                                uint8_t keycode);

/**
 * @brief Release a keycode after its last deferred action
 *
 * There must be a deferred action of the key and keycode.
 *
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return None
 */
void deferred_action_release(const advanced_key_t *ak, uint8_t key,
                             uint8_t keycode);

/**
 * @brief Release every keycode that will be pressed by an advanced key
 *
 * @param ak Advanced key configuration
 *
 * @return None
 */
void deferred_action_release_all(const advanced_key_t *ak);

/**
 * @brief Process all deferred actions
 *
 * @return None
 */
void deferred_action_process(void);
