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
// Macro State
//--------------------------------------------------------------------+

#if !defined(MAX_MACRO_ACTIVE_KEYCODES)
// Max number of active keycodes each macro can track. This is only used for
// stopping the macro by releasing all active keycodes. The behavior is
// undefined if there are more active keycodes than this value.
#define MAX_MACRO_ACTIVE_KEYCODES 16
#endif

typedef struct {
  // Time since we processed the current node
  uint32_t since;
  // Ticks to wait for an in-progress deferred tap
  uint16_t deferred_tap_ticks;
  // Current macro node
  macro_node_id_t current_node;
  // Number of active keycodes
  uint16_t num_active_keycodes;
  // Active keycodes
  uint8_t active_keycodes[MAX_MACRO_ACTIVE_KEYCODES];
} ak_state_macro_t;

//--------------------------------------------------------------------+
// Macro API
//--------------------------------------------------------------------+

/**
 * @brief Reset the state of a Macro key
 *
 * @param state Macro state
 *
 * @return None
 */
void advanced_key_macro_reset_state(ak_state_macro_t *state);

/**
 * @brief Release any keycodes that are registered by a Macro key
 *
 * @param ak Advanced key configuration
 * @param state Macro state
 *
 * @return None
 */
void advanced_key_macro_clear(const advanced_key_t *ak,
                              ak_state_macro_t *state);

/**
 * @brief Process a Macro key event
 *
 * @param ak Advanced key configuration
 * @param state Macro state
 * @param event Advanced key event to process
 *
 * @return None
 */
void advanced_key_macro(const advanced_key_t *ak, ak_state_macro_t *state,
                        const advanced_key_event_t *event);

/**
 * @brief Macro tick
 *
 * @param ak Advanced key configuration
 * @param state Macro state
 *
 * @return None
 */
void advanced_key_macro_tick(const advanced_key_t *ak, ak_state_macro_t *state);
