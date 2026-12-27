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
  // Whether the key is bottomed out
  bool is_bottomed_out;
  // Whether the key was already bottomed out when it was pressed, and the
  // bottom-out event is not processed yet
  bool is_bottom_out_deferred;
} ak_state_dynamic_keystroke_t;

//--------------------------------------------------------------------+
// Dynamic Keystroke API
//--------------------------------------------------------------------+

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
