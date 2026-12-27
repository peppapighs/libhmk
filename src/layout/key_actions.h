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
// Key Actions
//--------------------------------------------------------------------+

#if !defined(MAX_HELD_KEYCODES)
// Maximum number of keycodes that can be held at the same time by all the keys.
// A key press is ignored if there are more keycodes than this value.
#define MAX_HELD_KEYCODES 64
#endif

#if !defined(MAX_DEFERRED_ACTIONS)
// Maximum number of deferred actions of all the keys
#define MAX_DEFERRED_ACTIONS 32
#endif

//--------------------------------------------------------------------+
// Key Action API
//--------------------------------------------------------------------+

/**
 * @brief Press a keycode
 *
 * If there are deferred actions of the same key and keycode, the keycode will
 * be pressed after them. The press is ignored if there is no space left to
 * store it.
 *
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return None
 */
void key_action_press(const advanced_key_t *ak, uint8_t key, uint8_t keycode);

/**
 * @brief Release a keycode if the key holds it
 *
 * If there are deferred actions of the same key and keycode, the keycode will
 * be released after them.
 *
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return None
 */
void key_action_release(const advanced_key_t *ak, uint8_t key, uint8_t keycode);

/**
 * @brief Press a keycode, and release it after the tick rate
 *
 * If there are deferred actions of the same key and keycode, the keycode will
 * be tapped after them. The tap is ignored if there is no space left to store
 * it.
 *
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return None
 */
void key_action_tap(const advanced_key_t *ak, uint8_t key, uint8_t keycode);

/**
 * @brief Press a keycode after the tick rate
 *
 * The press is ignored if there is no space left to store it.
 *
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return None
 */
void key_action_press_deferred(const advanced_key_t *ak, uint8_t key,
                               uint8_t keycode);

/**
 * @brief Tap a keycode after the tick rate
 *
 * The tap is ignored if there is no space left to store it.
 *
 * @param ak Advanced key configuration
 * @param key Key index
 * @param keycode Keycode
 *
 * @return None
 */
void key_action_tap_deferred(const advanced_key_t *ak, uint8_t key,
                             uint8_t keycode);

/**
 * @brief Release every keycode held by a key that is not processed as an
 * advanced key
 *
 * @param key Key index
 *
 * @return None
 */
void key_action_release_key(uint8_t key);

/**
 * @brief Release every keycode held by an advanced key
 *
 * @param ak Advanced key configuration
 *
 * @return None
 */
void key_action_release_advanced_key(const advanced_key_t *ak);

/**
 * @brief Release every keycode held by all the advanced keys
 *
 * @return None
 */
void key_action_release_advanced_keys(void);

/**
 * @brief Process all deferred actions
 *
 * @return None
 */
void key_action_process_deferred(void);
