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

//--------------------------------------------------------------------+
// Keyboard Types
//--------------------------------------------------------------------+

// Actuation configuration for a key. If `rt_down` is non-zero, Rapid Trigger is
// enabled. If `rt_up` is non-zero, both `rt_down` and `rt_up` are used to
// configure the Rapid Trigger press and release sensitivity, respectively.
typedef struct __attribute__((packed)) {
  // Actuation point (0-255)
  uint8_t actuation_point;
  // Rapid Trigger press sensitivity (0-255)
  uint8_t rt_down;
  // Rapid Trigger release sensitivity (0-255)
  uint8_t rt_up;
  // Whether Continuous Rapid Trigger is enabled
  uint8_t continuous;
} actuation_t;

// Advanced key types
typedef enum {
  AK_TYPE_NONE = 0,
  AK_TYPE_NULL_BIND,
  AK_TYPE_DYNAMIC_KEYSTROKE,
  AK_TYPE_TAP_HOLD,
  AK_TYPE_TOGGLE,
  AK_TYPE_MACRO,
  AK_TYPE_COUNT,
} ak_type_t;

// Null Bind resolution behavior when both primary and secondary keys are
// pressed at the same time
typedef enum {
  // Prioritize the last pressed key
  NB_BEHAVIOR_LAST = 0,
  // Prioritize the primary key
  NB_BEHAVIOR_PRIMARY,
  // Prioritize the secondary key
  NB_BEHAVIOR_SECONDARY,
  // Release both keys
  NB_BEHAVIOR_NEUTRAL,
  // Prioritize the key that is pressed further
  NB_BEHAVIOR_DISTANCE,
  NB_BEHAVIOR_COUNT,
} nb_behavior_t;

// Null Bind configuration
typedef struct __attribute__((packed)) {
  uint8_t secondary_key;
  uint8_t behavior;
  // Bottom-out point (0-255). If non-zero, both keys will be registered if both
  // of them are pressed past this point, regardless of the behavior.
  uint8_t bottom_out_point;
} null_bind_t;

// Dynamic Keystroke actions for each part of the keystroke
typedef enum {
  DKS_ACTION_HOLD = 0,
  DKS_ACTION_PRESS,
  DKS_ACTION_RELEASE,
  DKS_ACTION_TAP,
} dks_action_t;

// Dynamic Keystroke configuration
typedef struct __attribute__((packed)) {
  // Bind up to `NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS` keycodes
  uint8_t keycodes[NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS];
  // For each keycode, bind up to 4 actions for each part of the keystroke
  // Bit 0-1: Action for key press
  // Bit 2-3: Action for key bottom-out
  // Bit 4-5: Action for key release from bottom-out
  // Bit 6-7: Action for key release
  uint8_t bitmap[NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS];
  // Bottom-out point (0-255)
  uint8_t bottom_out_point;
} dynamic_keystroke_t;

// Tap-Hold configuration
typedef struct __attribute__((packed)) {
  uint8_t tap_keycode;
  uint8_t hold_keycode;
  // Tapping term in milliseconds
  uint16_t tapping_term;
  // Whether to immediately register the hold action if another non-Tap-Hold key
  // is pressed, regardless of the tapping term
  uint8_t hold_on_other_key_press;
} tap_hold_t;

// Toggle configuration
typedef struct __attribute__((packed)) {
  uint8_t keycode;
  // Tapping term in milliseconds
  uint16_t tapping_term;
} toggle_t;

// Macro action
typedef enum {
  MACRO_ACTION_NONE = 0,
  MACRO_ACTION_PRESS,
  MACRO_ACTION_TAP,
  MACRO_ACTION_RELEASE,
  MACRO_ACTION_COUNT,
} macro_action_t;

typedef uint8_t macro_node_id_t;

#define MACRO_NODE_NONE UINT8_MAX

typedef struct __attribute__((packed)) {
  uint8_t keycode;
  uint8_t action : 3;
  // Delay in milliseconds
  uint16_t delay : 13;
  macro_node_id_t next;
} macro_node_t;

_Static_assert(MACRO_ACTION_COUNT < 8,
               "MACRO_ACTION_COUNT must be less than 8");

// Macro configuration
typedef struct __attribute__((packed)) {
  // The first macro node in the linked list
  macro_node_id_t head;
} macro_t;

// Advanced key configuration
typedef struct __attribute__((packed)) {
  uint8_t layer;
  uint8_t key;
  uint8_t type;
  union __attribute__((packed)) {
    null_bind_t null_bind;
    dynamic_keystroke_t dynamic_keystroke;
    tap_hold_t tap_hold;
    toggle_t toggle;
    macro_t macro;
  };
} advanced_key_t;

// Gamepad buttons
typedef enum {
  GP_BUTTON_NONE = 0,

  // Digital buttons
  GP_BUTTON_A,
  GP_BUTTON_B,
  GP_BUTTON_X,
  GP_BUTTON_Y,
  GP_BUTTON_UP,
  GP_BUTTON_DOWN,
  GP_BUTTON_LEFT,
  GP_BUTTON_RIGHT,
  GP_BUTTON_START,
  GP_BUTTON_BACK,
  GP_BUTTON_HOME,
  GP_BUTTON_LS,
  GP_BUTTON_RS,
  GP_BUTTON_LB,
  GP_BUTTON_RB,

  // Analog buttons
  GP_BUTTON_LS_UP,
  GP_BUTTON_LS_DOWN,
  GP_BUTTON_LS_LEFT,
  GP_BUTTON_LS_RIGHT,
  GP_BUTTON_RS_UP,
  GP_BUTTON_RS_DOWN,
  GP_BUTTON_RS_LEFT,
  GP_BUTTON_RS_RIGHT,
  GP_BUTTON_LT,
  GP_BUTTON_RT,
} gamepad_button_t;

// Gamepad options configuration
typedef struct __attribute__((packed)) {
  // 4 points that define the analog curve, representing the relationship
  // between the key position and the gamepad analog value
  uint8_t analog_curve[4][2];
  union __attribute__((packed)) {
    struct __attribute__((packed)) {
      // Whether to enable the layout processing for this profile
      bool keyboard_enabled : 1;
      // Whether the layout module should process the underlying key if the key
      // is mapped to a gamepad button
      bool gamepad_override : 1;
      // Whether the joystick output is square-shaped instead of circular
      bool square_joystick : 1;
      // Whether to use the maximum value of opposite axes for the joystick
      // output instead of combining them
      bool snappy_joystick : 1;
      // Reserved bits for future use
      uint8_t reserved : 4;
    };
    uint8_t options;
  };
} gamepad_options_t;

//--------------------------------------------------------------------+
// Keyboard Persistent Configuration
//--------------------------------------------------------------------+

// Magic number to identify the start of the configuration
#define EECONFIG_MAGIC_START 0x0A42494C
// Magic number to identify the end of the configuration
#define EECONFIG_MAGIC_END 0x0A4B4D48

// Keyboard calibration configuration
typedef struct __attribute__((packed)) {
  // Initial rest value of the key matrix. If the value is smaller than the
  // actual rest value, the key will have a dead zone at the beginning of the
  // keystroke. If the value is larger than the actual rest value, a longer
  // calibration process may be required.
  uint16_t initial_rest_value;
  // Minimum change in ADC values for the key to be considered bottom-out. If
  // the value is larger than the actual bottom-out threshold, the key will have
  // a dead zone at the end of the keystroke. If the value is smaller than the
  // actual bottom-out threshold, the distance calculation may be inaccurate
  // until the first bottom-out event.
  uint16_t initial_bottom_out_threshold;
} eeconfig_calibration_t;

// Keyboard options configuration
typedef union __attribute__((packed)) {
  struct __attribute__((packed)) {
    // Whether the XInput interface is enabled
    bool xinput_enabled : 1;
    bool _unused0 : 1;
    // Whether 8kHz polling rate is enabled. Only applicable if USB HS is
    // enabled. If disabled, the 1kHz polling rate is used instead.
    bool high_polling_rate_enabled : 1;
    // Reserved bits for future use
    uint16_t reserved : 13;
  };
  uint16_t raw;
} eeconfig_options_t;

_Static_assert(sizeof(eeconfig_options_t) == sizeof(uint16_t),
               "Invalid eeconfig_options_t size");

// Keyboard profile configuration
typedef struct __attribute__((packed)) {
  uint8_t keymap[NUM_LAYERS][NUM_KEYS];
  actuation_t actuation_map[NUM_KEYS];
  advanced_key_t advanced_keys[NUM_ADVANCED_KEYS];
  macro_node_t macros[NUM_MACRO_NODES];
  uint8_t gamepad_buttons[NUM_KEYS];
  gamepad_options_t gamepad_options;
  uint8_t tick_rate;
} eeconfig_profile_t;

// Persistent configuration version. The size of the configuration must be
// non-decreasing, so that the migration can assume that the new version is at
// least as large as the previous version.
#define EECONFIG_VERSION 0x0105

// Keyboard configuration
// Whenever there is a change in the configuration, `EECONFIG_VERSION` must be
// bumped. Make sure to update `eeconfig_reset()`, and add a migration function
// in `migration.c`.
typedef struct __attribute__((packed)) {
  // Global configurations
  // Magic number to identify the start of the configuration
  uint32_t magic_start;
  // Version of the configuration
  uint16_t version;

  // Calibration configuration
  eeconfig_calibration_t calibration;
  // Saved bottom-out threshold
  uint16_t bottom_out_threshold[NUM_KEYS];
  // Options configuration
  eeconfig_options_t options;

  // Current profile index
  uint8_t current_profile;
  // Last non-default profile index, used for profile swapping
  uint8_t last_non_default_profile;
  // End of global configurations

  // Profiles
  eeconfig_profile_t profiles[NUM_PROFILES];

  // Magic number to identify the end of the configuration
  uint32_t magic_end;
} eeconfig_t;

_Static_assert(
    sizeof(eeconfig_t) <= WL_VIRTUAL_SIZE,
    "Keyboard configuration size must be at most the virtual storage size.");
