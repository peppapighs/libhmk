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

//--------------------------------------------------------------------+
// Common Headers
//--------------------------------------------------------------------+

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "keyboard_config.h"

#if defined(__has_include)
#if __has_include("config.h")
// Include additional configuration if available
#include "config.h"
#endif
#endif

#if defined(__has_include)
#if __has_include("board_def.h")
// Include board-specific definitions if available
#include "board_def.h"
#endif
#endif

//--------------------------------------------------------------------+
// Keyboard Configuration
//--------------------------------------------------------------------+

#if !defined(NUM_PROFILES)
#error "NUM_PROFILES is not defined"
#endif

_Static_assert(1 <= NUM_PROFILES && NUM_PROFILES <= 8,
               "NUM_PROFILES must be between 1 and 16");

#if !defined(NUM_LAYERS)
#error "NUM_LAYERS is not defined"
#endif

_Static_assert(1 <= NUM_LAYERS && NUM_LAYERS <= 8,
               "NUM_LAYERS must be between 1 and 8");

#if !defined(NUM_KEYS)
#error "NUM_KEYS is not defined"
#endif

_Static_assert(1 <= NUM_KEYS && NUM_KEYS <= 256,
               "NUM_KEYS must be between 1 and 256");

#if !defined(NUM_ADVANCED_KEYS)
#error "NUM_ADVANCED_KEYS is not defined"
#endif

_Static_assert(1 <= NUM_ADVANCED_KEYS && NUM_ADVANCED_KEYS <= 64,
               "NUM_ADVANCED_KEYS must be between 1 and 64");

#if !defined(NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS)
#error "NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS is not defined"
#endif

_Static_assert(4 <= NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS &&
                   NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS <= 64,
               "NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS must be between 4 and 64");

#if !defined(NUM_MACRO_NODES)
#error "NUM_MACRO_NODES is not defined"
#endif

_Static_assert(1 <= NUM_MACRO_NODES && NUM_MACRO_NODES <= 255,
               "NUM_MACRO_NODES must be between 1 and 255");
