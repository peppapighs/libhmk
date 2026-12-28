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

#include "layout/layout.h"

#include "hardware/hardware.h"
#include "keycodes.h"
#include "layout/advanced_keys.h"
#include "layout/key_actions.h"
#include "layout/layout_internal.h"
#include "lib/bitmap.h"
#include "matrix/matrix.h"
#include "storage/eeconfig.h"
#include "usb/hid.h"
#include "usb/xinput.h"

// Layer mask. Each bit represents whether a layer is active or not.
static uint16_t layer_mask;
static uint8_t default_layer;

/**
 * @brief Get the current layer
 *
 * The current layer is the highest layer that is currently active in the layer
 * mask. If no layers are active, the default layer is returned.
 *
 * @return Current layer
 */
__attribute__((always_inline)) static inline uint8_t
layout_get_current_layer(void) {
  return layer_mask ? 31 - __builtin_clz(layer_mask) : default_layer;
}

__attribute__((always_inline)) static inline void
layout_layer_on(uint8_t layer) {
  layer_mask |= (1 << layer);
}

__attribute__((always_inline)) static inline void
layout_layer_off(uint8_t layer) {
  layer_mask &= ~(1 << layer);
}

/**
 * @brief Lock the current layer
 *
 * This function sets the default layer to the current layer if it is not
 * already set. Otherwise, it sets the default layer to 0.
 *
 * @return None
 */
__attribute__((always_inline)) static inline void layout_layer_lock(void) {
  const uint8_t current_layer = layout_get_current_layer();
  default_layer = current_layer == default_layer ? 0 : current_layer;
}

// Layers that are used to look up the keys.
typedef struct {
  uint16_t layer_mask;
  uint8_t default_layer;
  uint8_t current_layer;
} layout_layers_t;

static layout_layers_t layout_get_layers(void) {
  return (layout_layers_t){
      .layer_mask = layer_mask,
      .default_layer = default_layer,
      .current_layer = layout_get_current_layer(),
  };
}

/**
 * @brief Get the keycode of a key
 *
 * This function returns the keycode of a key in the current layer. If the key
 * is transparent, the function will search for the highest active layer with a
 * non-transparent keycode.
 *
 * @param layers Layers to look up the key in
 * @param key Key index
 *
 * @return Keycode
 */
static uint8_t layout_get_keycode(layout_layers_t layers, uint8_t key) {
  // Find the first active layer with a non-transparent keycode
  for (uint32_t i = (uint32_t)layers.current_layer + 1; i-- > 0;) {
    if (((layers.layer_mask >> i) & 1) == 0)
      // Layer is not active
      continue;

    const uint8_t keycode = CURRENT_PROFILE.keymap[i][key];
    if (keycode != KC_TRANSPARENT)
      return keycode;
  }

  // No keycode found, use the default keycode
  const uint8_t keycode = CURRENT_PROFILE.keymap[layers.default_layer][key];
  return keycode != KC_TRANSPARENT ? keycode : CURRENT_PROFILE.keymap[0][key];
}

// Only send reports if they changed
static bool should_send_reports;
// Whether the key is disabled by `SP_KEY_LOCK`
static bitmap_t key_disabled[] = MAKE_BITMAP(NUM_KEYS);

// Track whether the key is currently pressed. Used to detect key events.
static bitmap_t key_press_states[] = MAKE_BITMAP(NUM_KEYS);

// Store the indices of the advanced keys bind to each key. If no advanced key
// is bind to a key, the index is 0. Otherwise, the index is added by 1.
static uint8_t advanced_key_indices[NUM_LAYERS][NUM_KEYS];
// Store the advanced key indices of the currently pressed keys. The layer may
// change while the keys are pressed, so we need to remember them to release the
// keys correctly.
static uint8_t active_advanced_keys[NUM_KEYS];

void layout_init(void) { layout_load_advanced_keys(); }

void layout_load_advanced_keys(void) {
  advanced_key_reset();

  memset(advanced_key_indices, 0, sizeof(advanced_key_indices));
  memset(active_advanced_keys, 0, sizeof(active_advanced_keys));
  for (uint32_t i = 0; i < NUM_ADVANCED_KEYS; i++) {
    const advanced_key_t *ak = &CURRENT_PROFILE.advanced_keys[i];

    if (ak->type == AK_TYPE_NONE || ak->layer >= NUM_LAYERS ||
        ak->key >= NUM_KEYS)
      continue;

    advanced_key_indices[ak->layer][ak->key] = i + 1;
    if (ak->type == AK_TYPE_NULL_BIND && ak->null_bind.secondary_key < NUM_KEYS)
      // Null Bind advanced keys also have a secondary key
      advanced_key_indices[ak->layer][ak->null_bind.secondary_key] = i + 1;
  }
}

// Keycode and advanced key of a key in the same layers
typedef struct {
  uint8_t keycode;
  // Advanced key index added by 1, or 0 if there is no advanced key
  uint8_t ak_index;
} key_lookup_t;

static key_lookup_t layout_look_up_key(layout_layers_t layers, uint8_t key) {
  return (key_lookup_t){
      .keycode = layout_get_keycode(layers, key),
      .ak_index = advanced_key_indices[layers.current_layer][key],
  };
}

/**
 * @brief Check whether pressing a key triggers hold on other key press of the
 * Tap-Hold keys
 *
 * @param lookup Keycode and advanced key of the key
 *
 * @return true if the key has a keycode and is not a Tap-Hold key
 */
static bool layout_is_non_tap_hold_press(key_lookup_t lookup) {
  if (lookup.ak_index)
    return CURRENT_PROFILE.advanced_keys[lookup.ak_index - 1].type !=
           AK_TYPE_TAP_HOLD;

  return lookup.keycode != KC_NO;
}

// Profile requested by a keycode, or `NUM_PROFILES` if there is no request
static uint8_t requested_profile = NUM_PROFILES;

/**
 * @brief Get the requested profile, or the current one if there is no request
 *
 * @return Profile index
 */
static uint8_t layout_get_requested_profile(void) {
  return requested_profile < NUM_PROFILES ? requested_profile
                                          : eeconfig->current_profile;
}

/**
 * @brief Request a profile change
 *
 * This function also saves the last non-default profile for profile swapping.
 *
 * @param profile Profile index
 *
 * @return None
 */
static void layout_request_profile(uint8_t profile) {
  if (profile >= NUM_PROFILES)
    return;

  requested_profile = profile;
  if (profile != 0)
    EECONFIG_WRITE(last_non_default_profile, &profile);
}

/**
 * @brief Change to the requested profile, if any
 *
 * This function also refreshes the advanced keys. It must not be called while
 * an advanced key is processed.
 *
 * @return None
 */
static void layout_apply_requested_profile(void) {
  if (requested_profile >= NUM_PROFILES)
    return;

  const uint8_t profile = requested_profile;
  requested_profile = NUM_PROFILES;
  EECONFIG_WRITE(current_profile, &profile);
  layout_load_advanced_keys();
}

/**
 * @brief Process the key events
 *
 * @return true if there is a non-Tap-Hold key press, false otherwise
 */
static bool layout_process_keys(void) {
  static advanced_key_event_t ak_event = {0};

  const bool xinput_enabled = eeconfig->options.xinput_enabled;
  layout_layers_t layers = layout_get_layers();
  bool has_non_tap_hold_press = false;

  for (uint32_t i = 0; i < NUM_KEYS; i++) {
    const key_state_t *k = &key_matrix[i];
    const bool last_key_press = bitmap_get(key_press_states, i);

    if (xinput_enabled && layers.current_layer == 0) {
      // XInput key only applies to layer 0. We process it first since the
      // subsequent key processing may be skipped due to the gamepad options.
      if (CURRENT_PROFILE.gamepad_buttons[i] != GP_BUTTON_NONE) {
        xinput_process(i);

        if (CURRENT_PROFILE.gamepad_options.gamepad_override & !last_key_press)
          // If the key is mapped to a gamepad button, and the gamepad override
          // is enabled, we skip the key processing. We still process the keys
          // that are already pressed to release them.
          continue;
      }

      if (!CURRENT_PROFILE.gamepad_options.keyboard_enabled & !last_key_press)
        // If the keyboard is disabled for this profile, we skip the key
        // processing.
        continue;
    }

    if (!k->is_pressed & !last_key_press)
      continue;

    if (!last_key_press) {
      // Key press event
      if ((layers.current_layer == 0) & bitmap_get(key_disabled, i))
        // Only keys in layer 0 can be disabled.
        continue;

      key_lookup_t lookup = layout_look_up_key(layers, i);
      if (layout_is_non_tap_hold_press(lookup) &&
          advanced_key_perform_hold_on_other_key_press()) {
        // The hold action may have changed the layer or the profile.
        layout_apply_requested_profile();
        layers = layout_get_layers();
        lookup = layout_look_up_key(layers, i);
      }

      bitmap_set(key_press_states, i, true);
      has_non_tap_hold_press |= layout_is_non_tap_hold_press(lookup);
      if (lookup.ak_index) {
        active_advanced_keys[i] = lookup.ak_index;
        ak_event = (advanced_key_event_t){
            .type = AK_EVENT_TYPE_PRESS,
            .key = i,
            .keycode = lookup.keycode,
            .ak_index = lookup.ak_index - 1,
        };
        advanced_key_process(&ak_event);
      } else
        key_action_press(NULL, i, lookup.keycode);
    } else if (!k->is_pressed) {
      // Key release event
      const uint8_t ak_index = active_advanced_keys[i];

      bitmap_set(key_press_states, i, false);
      if (ak_index) {
        active_advanced_keys[i] = 0;
        ak_event = (advanced_key_event_t){
            .type = AK_EVENT_TYPE_RELEASE,
            .key = i,
            .ak_index = ak_index - 1,
        };
        advanced_key_process(&ak_event);
      } else
        key_action_release_key(i);
    } else {
      // Key hold event
      const uint8_t ak_index = active_advanced_keys[i];

      if (ak_index) {
        ak_event = (advanced_key_event_t){
            .type = AK_EVENT_TYPE_HOLD,
            .key = i,
            .ak_index = ak_index - 1,
        };
        advanced_key_process(&ak_event);
      }
    }
  }

  return has_non_tap_hold_press;
}

static void layout_tick_advanced_keys(bool has_non_tap_hold_press) {
  static uint32_t last_ak_tick = 0;

  if (has_non_tap_hold_press || timer_elapsed(last_ak_tick) > 0) {
    // We only need to tick the advanced keys every 1ms, or when there is a
    // non-Tap-Hold key press event since these are the only cases that
    // the advanced keys might perform an action.
    advanced_key_tick(has_non_tap_hold_press);
    last_ak_tick = timer_read();
  }
}

static void layout_send_reports(void) {
  if (should_send_reports) {
    hid_send_reports();
    should_send_reports = false;
  }
}

void layout_task(void) {
  const bool has_non_tap_hold_press = layout_process_keys();
  layout_apply_requested_profile();

  layout_tick_advanced_keys(has_non_tap_hold_press);
  layout_apply_requested_profile();

  layout_send_reports();

  // Process deferred actions for the next matrix scan
  key_action_process_deferred();
  // Process the requested profile at the very last step to avoid changing the
  // profile while processing the keys.
  layout_apply_requested_profile();
}

void layout_register(uint8_t key, uint8_t keycode) {
  if (keycode == KC_NO)
    return;

  switch (keycode) {
  case HID_KEYCODE_RANGE:
    hid_keycode_add(keycode);
    should_send_reports = true;
    break;

  case MOMENTARY_LAYER_RANGE:
    if (MO_GET_LAYER(keycode) < NUM_LAYERS)
      layout_layer_on(MO_GET_LAYER(keycode));
    break;

  case PROFILE_RANGE:
    layout_request_profile(PF_GET_PROFILE(keycode));
    break;

  case SP_KEY_LOCK:
    bitmap_toggle(key_disabled, key);
    break;

  case SP_LAYER_LOCK:
    layout_layer_lock();
    break;

  case SP_PROFILE_SWAP:
    layout_request_profile(layout_get_requested_profile()
                               ? 0
                               : eeconfig->last_non_default_profile);
    break;

  case SP_PROFILE_NEXT:
    layout_request_profile((layout_get_requested_profile() + 1) % NUM_PROFILES);
    break;

  case SP_BOOT:
    board_enter_bootloader();
    break;

  default:
    break;
  }
}

void layout_unregister(uint8_t key, uint8_t keycode) {
  if (keycode == KC_NO)
    return;

  switch (keycode) {
  case HID_KEYCODE_RANGE:
    hid_keycode_remove(keycode);
    should_send_reports = true;
    break;

  case MOMENTARY_LAYER_RANGE:
    layout_layer_off(MO_GET_LAYER(keycode));
    break;

  default:
    break;
  }
}
