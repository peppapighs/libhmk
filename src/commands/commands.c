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

#include "commands/commands.h"

#include "commands/command_protocol.h"
#include "commands/command_staged.h"
#include "hardware/hardware.h"
#include "keyboard_metadata.h"
#include "layout/layout.h"
#include "lib/macros.h"
#include "matrix/matrix.h"
#include "storage/eeconfig.h"
#include "tusb.h"
#include "usb/usb_descriptors.h"
#include "version.h"

// Helper macro to verify command parameters
#define COMMAND_VERIFY(cond)                                                   \
  if (!(cond)) {                                                               \
    return COMMAND_ERROR_INVALID;                                              \
  }

static const uint8_t keyboard_metadata[] = {KEYBOARD_METADATA};

// `volatile` to prevent compiler optimizations
static volatile bool command_request_pending;
static volatile bool command_response_pending;
static uint8_t in_buf[RAW_HID_EP_SIZE];
static uint8_t out_buf[RAW_HID_EP_SIZE];

// Number of rejected commands that still need a response
static uint8_t num_rejected_commands;

// Function that restarts the board, or `NULL` if no restart is scheduled
static void (*restart_func)(void);
static uint32_t restart_since;

void command_init(void) {
  command_request_pending = false;
  command_response_pending = false;
  num_rejected_commands = 0;
  restart_func = NULL;
  command_reset_staged_buffer();
}

bool command_enqueue(const uint8_t *buf, uint16_t len) {
  if (len != RAW_HID_EP_SIZE || command_request_pending ||
      command_response_pending || num_rejected_commands > 0) {
    if (num_rejected_commands < UINT8_MAX)
      num_rejected_commands++;
    return false;
  }

  memcpy(in_buf, buf, RAW_HID_EP_SIZE);
  command_request_pending = true;

  return true;
}

//--------------------------------------------------------------------+
// Commands
//--------------------------------------------------------------------+

static command_status_t command_write_status(bool success) {
  return success ? COMMAND_OK : COMMAND_ERROR_NOT_SAVED;
}

static command_status_t command_firmware_version(const command_in_buffer_t *in,
                                                 command_out_buffer_t *out) {
  out->firmware_version = FIRMWARE_VERSION;

  return COMMAND_OK;
}

static void command_schedule_restart(void (*func)(void)) {
  restart_func = func;
  restart_since = timer_read();
}

static command_status_t command_reboot(const command_in_buffer_t *in,
                                       command_out_buffer_t *out) {
  command_schedule_restart(board_reset);

  return COMMAND_OK;
}

static command_status_t command_bootloader(const command_in_buffer_t *in,
                                           command_out_buffer_t *out) {
  command_schedule_restart(board_enter_bootloader);

  return COMMAND_OK;
}

static command_status_t command_factory_reset(const command_in_buffer_t *in,
                                              command_out_buffer_t *out) {
  const bool success = eeconfig_reset();
  layout_load_advanced_keys();

  return command_write_status(success);
}

static command_status_t command_recalibrate(const command_in_buffer_t *in,
                                            command_out_buffer_t *out) {
  matrix_recalibrate(true);

  return COMMAND_OK;
}

static command_status_t command_analog_info(const command_in_buffer_t *in,
                                            command_out_buffer_t *out) {
  const command_in_analog_info_t *p = &in->analog_info;
  command_out_analog_info_t *o = out->analog_info;

  COMMAND_VERIFY(p->offset < NUM_KEYS);

  for (uint32_t i = 0;
       i < M_ARRAY_SIZE(out->analog_info) && i + p->offset < NUM_KEYS; i++) {
    o[i].adc_value = key_matrix[i + p->offset].adc_filtered;
    o[i].distance = key_matrix[i + p->offset].distance;
  }

  return COMMAND_OK;
}

static command_status_t command_get_calibration(const command_in_buffer_t *in,
                                                command_out_buffer_t *out) {
  out->calibration = eeconfig->calibration;

  return COMMAND_OK;
}

static command_status_t command_set_calibration(const command_in_buffer_t *in,
                                                command_out_buffer_t *out) {
  return command_write_status(EECONFIG_WRITE(calibration, &in->calibration));
}

static command_status_t command_get_profile(const command_in_buffer_t *in,
                                            command_out_buffer_t *out) {
  out->current_profile = eeconfig->current_profile;

  return COMMAND_OK;
}

static command_status_t command_get_options(const command_in_buffer_t *in,
                                            command_out_buffer_t *out) {
  out->options = eeconfig->options;

  return COMMAND_OK;
}

static command_status_t command_set_options(const command_in_buffer_t *in,
                                            command_out_buffer_t *out) {
  return command_write_status(EECONFIG_WRITE(options, &in->options));
}

static command_status_t command_reset_profile(const command_in_buffer_t *in,
                                              command_out_buffer_t *out) {
  const command_in_reset_profile_t *p = &in->reset_profile;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);

  const bool success = eeconfig_reset_profile(p->profile);
  if (p->profile == eeconfig->current_profile)
    layout_load_advanced_keys();

  return command_write_status(success);
}

static command_status_t command_duplicate_profile(const command_in_buffer_t *in,
                                                  command_out_buffer_t *out) {
  const command_in_duplicate_profile_t *p = &in->duplicate_profile;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->src_profile < NUM_PROFILES);

  const bool success =
      EECONFIG_WRITE(profiles[p->profile], &eeconfig->profiles[p->src_profile]);
  if (p->profile == eeconfig->current_profile)
    layout_load_advanced_keys();

  return command_write_status(success);
}

static command_status_t command_get_keymap(const command_in_buffer_t *in,
                                           command_out_buffer_t *out) {
  const command_in_keymap_t *p = &in->keymap;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->layer < NUM_LAYERS);
  COMMAND_VERIFY(p->offset < NUM_KEYS);

  memcpy(out->keymap,
         eeconfig->profiles[p->profile].keymap[p->layer] + p->offset,
         M_MIN(M_ARRAY_SIZE(out->keymap), (uint32_t)(NUM_KEYS - p->offset)) *
             sizeof(uint8_t));

  return COMMAND_OK;
}

static command_status_t command_get_metadata(const command_in_buffer_t *in,
                                             command_out_buffer_t *out) {
  const command_in_metadata_t *p = &in->metadata;

  COMMAND_VERIFY(p->offset < sizeof(keyboard_metadata));

  out->metadata.len = sizeof(keyboard_metadata) - p->offset;
  memcpy(out->metadata.metadata, &keyboard_metadata[p->offset],
         M_MIN(sizeof(out->metadata.metadata), out->metadata.len));

  return COMMAND_OK;
}

static command_status_t command_get_serial(const command_in_buffer_t *in,
                                           command_out_buffer_t *out) {
  board_serial(out->serial);

  return COMMAND_OK;
}

static command_status_t
command_save_calibration_threshold(const command_in_buffer_t *in,
                                   command_out_buffer_t *out) {
  uint16_t bottom_out_threshold[NUM_KEYS];

  for (uint32_t i = 0; i < NUM_KEYS; i++) {
    if (key_matrix[i].adc_bottom_out_value < key_matrix[i].adc_rest_value)
      bottom_out_threshold[i] = 0;
    else
      bottom_out_threshold[i] =
          key_matrix[i].adc_bottom_out_value - key_matrix[i].adc_rest_value;
  }

  return command_write_status(
      EECONFIG_WRITE(bottom_out_threshold, bottom_out_threshold));
}

//--------------------------------------------------------------------+
// Per-Profile Commands
//--------------------------------------------------------------------+

static command_status_t command_set_keymap(const command_in_buffer_t *in,
                                           command_out_buffer_t *out) {
  const command_in_keymap_t *p = &in->keymap;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->layer < NUM_LAYERS);
  COMMAND_VERIFY(p->offset < NUM_KEYS);
  COMMAND_VERIFY(p->len <= M_ARRAY_SIZE(p->keymap) &&
                 p->len <= NUM_KEYS - p->offset);

  return command_write_status(
      EECONFIG_WRITE_N(profiles[p->profile].keymap[p->layer][p->offset],
                       p->keymap, sizeof(uint8_t) * p->len));
}

static command_status_t command_get_actuation_map(const command_in_buffer_t *in,
                                                  command_out_buffer_t *out) {
  const command_in_actuation_map_t *p = &in->actuation_map;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->offset < NUM_KEYS);

  memcpy(out->actuation_map,
         eeconfig->profiles[p->profile].actuation_map + p->offset,
         M_MIN(M_ARRAY_SIZE(out->actuation_map),
               (uint32_t)(NUM_KEYS - p->offset)) *
             sizeof(actuation_t));

  return COMMAND_OK;
}

static command_status_t command_set_actuation_map(const command_in_buffer_t *in,
                                                  command_out_buffer_t *out) {
  const command_in_actuation_map_t *p = &in->actuation_map;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->offset < NUM_KEYS);
  COMMAND_VERIFY(p->len <= M_ARRAY_SIZE(p->actuation_map) &&
                 p->len <= NUM_KEYS - p->offset);
  for (uint32_t i = 0; i < p->len; i++)
    COMMAND_VERIFY(p->actuation_map[i].continuous <= 1);

  return command_write_status(
      EECONFIG_WRITE_N(profiles[p->profile].actuation_map[p->offset],
                       p->actuation_map, sizeof(actuation_t) * p->len));
}

static command_status_t command_get_advanced_keys(const command_in_buffer_t *in,
                                                  command_out_buffer_t *out) {
  const command_in_staged_profile_t *p = &in->staged_profile;
  const uint32_t advanced_keys_size =
      sizeof(eeconfig->profiles[p->profile].advanced_keys);

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->offset < advanced_keys_size);

  out->staged_profile.len = M_MIN(M_ARRAY_SIZE(out->staged_profile.data),
                                  advanced_keys_size - p->offset);
  memcpy(out->staged_profile.data,
         (const uint8_t *)eeconfig->profiles[p->profile].advanced_keys +
             p->offset,
         out->staged_profile.len);

  return COMMAND_OK;
}

static command_status_t command_set_advanced_keys(const command_in_buffer_t *in,
                                                  command_out_buffer_t *out) {
  const command_in_staged_profile_t *p = &in->staged_profile;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);

  return command_stage_advanced_keys(p);
}

static command_status_t command_get_macros(const command_in_buffer_t *in,
                                           command_out_buffer_t *out) {
  const command_in_staged_profile_t *p = &in->staged_profile;
  const uint32_t macros_size = sizeof(eeconfig->profiles[p->profile].macros);

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->offset < macros_size);

  out->staged_profile.len =
      M_MIN(M_ARRAY_SIZE(out->staged_profile.data), macros_size - p->offset);
  memcpy(out->staged_profile.data,
         (const uint8_t *)eeconfig->profiles[p->profile].macros + p->offset,
         out->staged_profile.len);

  return COMMAND_OK;
}

static command_status_t command_set_macros(const command_in_buffer_t *in,
                                           command_out_buffer_t *out) {
  const command_in_staged_profile_t *p = &in->staged_profile;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);

  return command_stage_macros(p);
}

static command_status_t command_get_tick_rate(const command_in_buffer_t *in,
                                              command_out_buffer_t *out) {
  const command_in_tick_rate_t *p = &in->tick_rate;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);

  out->tick_rate = eeconfig->profiles[p->profile].tick_rate;

  return COMMAND_OK;
}

static command_status_t command_set_tick_rate(const command_in_buffer_t *in,
                                              command_out_buffer_t *out) {
  const command_in_tick_rate_t *p = &in->tick_rate;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);

  return command_write_status(
      EECONFIG_WRITE(profiles[p->profile].tick_rate, &p->tick_rate));
}

static command_status_t
command_get_gamepad_buttons(const command_in_buffer_t *in,
                            command_out_buffer_t *out) {
  const command_in_gamepad_buttons_t *p = &in->gamepad_buttons;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->offset < NUM_KEYS);

  memcpy(out->gamepad_buttons,
         eeconfig->profiles[p->profile].gamepad_buttons + p->offset,
         M_MIN(M_ARRAY_SIZE(out->gamepad_buttons),
               (uint32_t)(NUM_KEYS - p->offset)) *
             sizeof(uint8_t));

  return COMMAND_OK;
}

static command_status_t
command_set_gamepad_buttons(const command_in_buffer_t *in,
                            command_out_buffer_t *out) {
  const command_in_gamepad_buttons_t *p = &in->gamepad_buttons;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);
  COMMAND_VERIFY(p->offset < NUM_KEYS);
  COMMAND_VERIFY(p->len <= M_ARRAY_SIZE(p->gamepad_buttons) &&
                 p->len <= NUM_KEYS - p->offset);

  return command_write_status(
      EECONFIG_WRITE_N(profiles[p->profile].gamepad_buttons[p->offset],
                       p->gamepad_buttons, sizeof(uint8_t) * p->len));
}

static command_status_t
command_get_gamepad_options(const command_in_buffer_t *in,
                            command_out_buffer_t *out) {
  const command_in_gamepad_options_t *p = &in->gamepad_options;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);

  out->gamepad_options = eeconfig->profiles[p->profile].gamepad_options;

  return COMMAND_OK;
}

static command_status_t
command_set_gamepad_options(const command_in_buffer_t *in,
                            command_out_buffer_t *out) {
  const command_in_gamepad_options_t *p = &in->gamepad_options;

  COMMAND_VERIFY(p->profile < NUM_PROFILES);

  return command_write_status(EECONFIG_WRITE(
      profiles[p->profile].gamepad_options, &p->gamepad_options));
}

// Command handlers
static const struct {
  uint8_t command_id;
  command_status_t (*handler)(const command_in_buffer_t *in,
                              command_out_buffer_t *out);
} commands[] = {
    {COMMAND_FIRMWARE_VERSION, command_firmware_version},
    {COMMAND_REBOOT, command_reboot},
    {COMMAND_BOOTLOADER, command_bootloader},
    {COMMAND_FACTORY_RESET, command_factory_reset},
    {COMMAND_RECALIBRATE, command_recalibrate},
    {COMMAND_ANALOG_INFO, command_analog_info},
    {COMMAND_GET_CALIBRATION, command_get_calibration},
    {COMMAND_SET_CALIBRATION, command_set_calibration},
    {COMMAND_GET_PROFILE, command_get_profile},
    {COMMAND_GET_OPTIONS, command_get_options},
    {COMMAND_SET_OPTIONS, command_set_options},
    {COMMAND_RESET_PROFILE, command_reset_profile},
    {COMMAND_DUPLICATE_PROFILE, command_duplicate_profile},
    {COMMAND_GET_KEYMAP, command_get_keymap},
    {COMMAND_GET_METADATA, command_get_metadata},
    {COMMAND_GET_SERIAL, command_get_serial},
    {COMMAND_SAVE_CALIBRATION_THRESHOLD, command_save_calibration_threshold},
    {COMMAND_SET_KEYMAP, command_set_keymap},
    {COMMAND_GET_ACTUATION_MAP, command_get_actuation_map},
    {COMMAND_SET_ACTUATION_MAP, command_set_actuation_map},
    {COMMAND_GET_ADVANCED_KEYS, command_get_advanced_keys},
    {COMMAND_SET_ADVANCED_KEYS, command_set_advanced_keys},
    {COMMAND_GET_MACROS, command_get_macros},
    {COMMAND_SET_MACROS, command_set_macros},
    {COMMAND_GET_TICK_RATE, command_get_tick_rate},
    {COMMAND_SET_TICK_RATE, command_set_tick_rate},
    {COMMAND_GET_GAMEPAD_BUTTONS, command_get_gamepad_buttons},
    {COMMAND_SET_GAMEPAD_BUTTONS, command_set_gamepad_buttons},
    {COMMAND_GET_GAMEPAD_OPTIONS, command_get_gamepad_options},
    {COMMAND_SET_GAMEPAD_OPTIONS, command_set_gamepad_options},
};

/**
 * @brief Process the queued command and write the response
 *
 * @return None
 */
static void command_process(void) {
  const command_in_buffer_t *in = (const command_in_buffer_t *)in_buf;
  command_out_buffer_t *out = (command_out_buffer_t *)out_buf;

  memset(out_buf, 0, sizeof(out_buf));

  // Unknown commands have no handler
  command_status_t status = COMMAND_ERROR_UNKNOWN_COMMAND;
  for (uint32_t i = 0; i < M_ARRAY_SIZE(commands); i++) {
    if (commands[i].command_id == in->command_id) {
      status = commands[i].handler(in, out);
      break;
    }
  }

  if (status == COMMAND_OK) {
    // Echo the command ID back to the host if successful
    out->command_id = in->command_id;
  } else {
    out->command_id = COMMAND_UNKNOWN;
    out->error = status;
  }
}

void command_task(void) {
  if (command_request_pending) {
    command_process();
    command_request_pending = false;
    command_response_pending = true;
  } else if (!command_response_pending && num_rejected_commands > 0) {
    memset(out_buf, 0, sizeof(out_buf));
    out_buf[0] = COMMAND_UNKNOWN;
    out_buf[1] = COMMAND_ERROR_REJECTED;
    num_rejected_commands--;
    command_response_pending = true;
  }

  if (command_response_pending && tud_hid_n_ready(USB_ITF_RAW_HID) &&
      tud_hid_n_report(USB_ITF_RAW_HID, 0, out_buf, RAW_HID_EP_SIZE))
    // The command response has been sent, so clear the queue.
    command_response_pending = false;

  if (restart_func != NULL &&
      timer_elapsed(restart_since) >= COMMAND_RESTART_DELAY)
    restart_func();
}