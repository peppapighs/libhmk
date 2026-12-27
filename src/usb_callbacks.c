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
#include "hardware/hardware.h"
#include "lib/macros.h"
#include "matrix/sensor_power.h"
#include "storage/eeconfig.h"
#include "tusb.h"
#include "usb/hid.h"
#include "usb/usb_descriptors.h"
#include "usb/xinput.h"

//--------------------------------------------------------------------+
// Device Callbacks
//--------------------------------------------------------------------+

void tud_suspend_cb(bool remote_wakeup_en) {
  if (!tud_suspended())
    // The host has already resumed or reset the bus.
    return;

  board_usb_suspend();
  sensor_power_suspend_cb(remote_wakeup_en);
}

void tud_resume_cb(void) { board_usb_resume(); }

//--------------------------------------------------------------------+
// Descriptor Callbacks
//--------------------------------------------------------------------+

const uint8_t *tud_descriptor_device_cb(void) {
  return (const uint8_t *)&desc_device;
}

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance) {
  switch (instance) {
  case USB_ITF_KEYBOARD:
    return desc_keyboard_report;

  case USB_ITF_HID:
    return desc_hid_report;

  case USB_ITF_RAW_HID:
    return desc_raw_hid_report;

  default:
    // Invalid interface, should be unreachable
    return NULL;
  }
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
  // We only have one configuration so we don't need to check the index
  generate_desc_configuration(desc_configuration, tud_speed_get());
  return desc_configuration;
}

#if defined(BOARD_USB_HS)
const uint8_t *tud_descriptor_device_qualifier_cb(void) {
  return (const uint8_t *)&desc_device_qualifier;
}

const uint8_t *tud_descriptor_other_speed_configuration_cb(uint8_t index) {
  generate_desc_configuration(
      desc_other_speed_config,
      tud_speed_get() == TUSB_SPEED_HIGH ? TUSB_SPEED_FULL : TUSB_SPEED_HIGH);
  desc_other_speed_config[1] = TUSB_DESC_OTHER_SPEED_CONFIG;

  return desc_other_speed_config;
}
#endif

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  static uint16_t desc_str[32 + 1];

  uint32_t chr_count;
  switch (index) {
  case STR_ID_LANGID: {
    memcpy(desc_str + 1, desc_strings[STR_ID_LANGID], 2);
    chr_count = 1;
    break;
  }
  case STR_ID_SERIAL: {
    char serial_buf[32];
    chr_count = board_serial(serial_buf);
    // Convert ASCII to UTF-16-LE
    for (uint32_t i = 0; i < chr_count; i++)
      desc_str[i + 1] = serial_buf[i];
    break;
  }
  default: {
    if (index >= STR_ID_COUNT)
      // Unknown string. Note that index 0xEE is reserved for Microsoft OS 1.0
      // descriptor, but we don't use it.
      return NULL;

    const char *str = desc_strings[index];

    // Truncate string if it is too long
    const uint32_t max_len = M_ARRAY_SIZE(desc_str) - 1;
    chr_count = strlen(str);
    if (chr_count > max_len)
      chr_count = max_len;

    // Convert ASCII string into UTF-16-LE
    for (uint32_t i = 0; i < chr_count; i++)
      desc_str[i + 1] = str[i];
    break;
  }
  }

  // First byte is the length of the descriptor, second byte is the type
  desc_str[0] = (2 * chr_count + 2) | ((uint16_t)TUSB_DESC_STRING << 8);

  return desc_str;
}

const uint8_t *tud_descriptor_bos_cb(void) {
  return eeconfig->options.xinput_enabled ? desc_bos : desc_bos_no_xinput;
}

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage,
                                const tusb_control_request_t *request) {
  if (stage != CONTROL_STAGE_SETUP)
    // Nothing to do for other stages
    return true;

  if (request->bmRequestType_bit.type == TUSB_REQ_TYPE_VENDOR &&
      request->bRequest == MS_OS_20_VENDOR_CODE) {
    switch (request->wIndex) {
    case 0x07:
      // Microsoft OS 2.0 descriptor request
      return tud_control_xfer(rhport, request, (void *)desc_ms_os_20,
                              MS_OS_20_DESC_LEN);

    default:
      // Unsupported request
      break;
    }
  }

  return false;
}

//--------------------------------------------------------------------+
// HID Callbacks
//--------------------------------------------------------------------+

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type, uint8_t *buffer,
                               uint16_t reqlen) {
  return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type, const uint8_t *buffer,
                           uint16_t bufsize) {
  if (instance == USB_ITF_RAW_HID && report_id == 0 &&
      report_type == HID_REPORT_TYPE_OUTPUT)
    command_enqueue(buffer, bufsize);
}

void tud_hid_report_complete_cb(uint8_t instance, const uint8_t *report,
                                uint16_t len) {
  hid_report_complete_cb(instance, report);
}

void tud_hid_report_failed_cb(uint8_t instance, hid_report_type_t report_type,
                              const uint8_t *report, uint16_t xferred_bytes) {
  if (report_type == HID_REPORT_TYPE_INPUT)
    hid_report_failed_cb(instance);
}

//--------------------------------------------------------------------+
// Class Driver Callbacks
//--------------------------------------------------------------------+

static void usb_driver_init(void) {}

static void usb_driver_reset(uint8_t rhport) {
  board_usb_resume();
  hid_usb_reset_cb();
  xinput_usb_reset_cb();
  command_init();
}

static const usbd_class_driver_t xinput_driver = {
    .init = usb_driver_init,
    .reset = usb_driver_reset,
    .open = xinput_driver_open,
    .control_xfer_cb = xinput_driver_control_xfer_cb,
    .xfer_cb = xinput_driver_xfer_cb,
    .sof = NULL,
};

const usbd_class_driver_t *usbd_app_driver_get_cb(uint8_t *driver_count) {
  *driver_count = 1;

  return &xinput_driver;
}
