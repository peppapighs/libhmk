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
// Null Bind State
//--------------------------------------------------------------------+

// Null Bind state
typedef struct {
  // Whether the primary and secondary keys are registered
  bool is_pressed[2];
  // Active keycodes of the primary and secondary keys
  uint8_t keycodes[2];
} ak_state_null_bind_t;

//--------------------------------------------------------------------+
// Null Bind API
//--------------------------------------------------------------------+

/**
 * @brief Reset the state of a Null Bind key
 *
 * @param state Null Bind state
 *
 * @return None
 */
void advanced_key_null_bind_reset_state(ak_state_null_bind_t *state);

/**
 * @brief Process a Null Bind key event
 *
 * @param ak Advanced key configuration
 * @param state Null Bind state
 * @param event Advanced key event to process
 *
 * @return None
 */
void advanced_key_null_bind(const advanced_key_t *ak,
                            ak_state_null_bind_t *state,
                            const advanced_key_event_t *event);
