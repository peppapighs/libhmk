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

// Macro stage
typedef enum {
  MACRO_STAGE_NONE = 0,
  // The first step will run in the next macro tick
  MACRO_STAGE_START,
  MACRO_STAGE_RUNNING,
} ak_macro_stage_t;

typedef struct {
  // Time since we processed the current node
  uint32_t since;
  // Ticks to wait for an in-progress deferred tap
  uint8_t deferred_tap_ticks;
  // Current macro node
  macro_node_id_t current_node;
  // Macro stage
  uint8_t stage;
} ak_state_macro_t;

//--------------------------------------------------------------------+
// Macro API
//--------------------------------------------------------------------+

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
