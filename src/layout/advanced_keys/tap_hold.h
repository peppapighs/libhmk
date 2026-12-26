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
// Tap-Hold State
//--------------------------------------------------------------------+

// Tap-Hold stage
typedef enum {
  TAP_HOLD_STAGE_NONE = 0,
  TAP_HOLD_STAGE_TAP,
  TAP_HOLD_STAGE_HOLD,
} ak_tap_hold_stage_t;

// Tap-Hold state
typedef struct {
  // Time when the key was pressed
  uint32_t since;
  // Tap-Hold stage
  uint8_t stage;
} ak_state_tap_hold_t;

//--------------------------------------------------------------------+
// Tap-Hold API
//--------------------------------------------------------------------+

/**
 * @brief Reset the state of a Tap-Hold key
 *
 * @param state Tap-Hold state
 *
 * @return None
 */
void advanced_key_tap_hold_reset_state(ak_state_tap_hold_t *state);

/**
 * @brief Release any keycodes that are registered by a Tap-Hold key
 *
 * @param ak Advanced key configuration
 * @param state Tap-Hold state
 *
 * @return None
 */
void advanced_key_tap_hold_clear(const advanced_key_t *ak,
                                 ak_state_tap_hold_t *state);

/**
 * @brief Process a Tap-Hold key event
 *
 * @param ak Advanced key configuration
 * @param state Tap-Hold state
 * @param event Advanced key event to process
 *
 * @return None
 */
void advanced_key_tap_hold(const advanced_key_t *ak, ak_state_tap_hold_t *state,
                           const advanced_key_event_t *event);

/**
 * @brief Tap-Hold tick
 *
 * @param ak Advanced key configuration
 * @param state Tap-Hold state
 * @param has_non_tap_hold_press Whether there is a non-Tap-Hold key press
 *
 * @return None
 */
void advanced_key_tap_hold_tick(const advanced_key_t *ak,
                                ak_state_tap_hold_t *state,
                                bool has_non_tap_hold_press);
