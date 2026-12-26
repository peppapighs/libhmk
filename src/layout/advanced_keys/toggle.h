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
// Toggle State
//--------------------------------------------------------------------+

// Toggle stage
typedef enum {
  TOGGLE_STAGE_NONE = 0,
  TOGGLE_STAGE_TOGGLE,
  TOGGLE_STAGE_NORMAL,
} ak_toggle_stage_t;

// Toggle state
typedef struct {
  // Time when the key was pressed
  uint32_t since;
  // Toggle stage
  uint8_t stage;
  // Whether the key is toggled
  bool is_toggled;
} ak_state_toggle_t;

//--------------------------------------------------------------------+
// Toggle API
//--------------------------------------------------------------------+

/**
 * @brief Reset the state of a Toggle key
 *
 * @param state Toggle state
 *
 * @return None
 */
void advanced_key_toggle_reset_state(ak_state_toggle_t *state);

/**
 * @brief Release any keycodes that are registered by a Toggle key
 *
 * @param ak Advanced key configuration
 * @param state Toggle state
 *
 * @return None
 */
void advanced_key_toggle_clear(const advanced_key_t *ak,
                               ak_state_toggle_t *state);

/**
 * @brief Process a Toggle key event
 *
 * @param ak Advanced key configuration
 * @param state Toggle state
 * @param event Advanced key event to process
 *
 * @return None
 */
void advanced_key_toggle(const advanced_key_t *ak, ak_state_toggle_t *state,
                         const advanced_key_event_t *event);

/**
 * @brief Toggle tick
 *
 * @param ak Advanced key configuration
 * @param state Toggle state
 *
 * @return None
 */
void advanced_key_toggle_tick(const advanced_key_t *ak,
                              ak_state_toggle_t *state);
