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
#include "layout/advanced_keys.h"
#include "storage/eeconfig_types.h"

//--------------------------------------------------------------------+
// Dynamic Keystroke State
//--------------------------------------------------------------------+

typedef struct {
  // Whether each key binding is registered
  bool is_pressed[NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS];
  // Whether the key is bottomed out
  bool is_bottomed_out;
} ak_state_dynamic_keystroke_t;

//--------------------------------------------------------------------+
// Dynamic Keystroke API
//--------------------------------------------------------------------+

/**
 * @brief Reset the state of a Dynamic Keystroke key
 *
 * @param state Dynamic Keystroke state
 *
 * @return None
 */
void advanced_key_dynamic_keystroke_reset_state(
    ak_state_dynamic_keystroke_t *state);

/**
 * @brief Process a Dynamic Keystroke key event
 *
 * @param ak Advanced key configuration
 * @param state Dynamic Keystroke state
 * @param event Advanced key event to process
 *
 * @return None
 */
void advanced_key_dynamic_keystroke(const advanced_key_t *ak,
                                    ak_state_dynamic_keystroke_t *state,
                                    const advanced_key_event_t *event);
