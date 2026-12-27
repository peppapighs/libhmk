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

#include "usb/usb_descriptors.h"

#include "keyboard_metadata.h"
#include "lib/macros.h"
#include "storage/eeconfig.h"
#include "tusb.h"
#include "usb/xinput.h"

// Device descriptor
const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = USB_BCD_VERSION,

    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,

    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor = USB_VENDOR_ID,
    .idProduct = USB_PRODUCT_ID,
    .bcdDevice = 0x0100,

    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,

    .bNumConfigurations = 0x01,
};

// HID report descriptor for keyboard interface
const uint8_t desc_keyboard_report[] = {
    HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP),
    HID_USAGE(HID_USAGE_DESKTOP_KEYBOARD),
    HID_COLLECTION(HID_COLLECTION_APPLICATION),

    // 8 bits for modifiers
    HID_USAGE_PAGE(HID_USAGE_PAGE_KEYBOARD), HID_USAGE_MIN(224),
    HID_USAGE_MAX(231), HID_LOGICAL_MIN(0), HID_LOGICAL_MAX(1),
    HID_REPORT_COUNT(8), HID_REPORT_SIZE(1),
    HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),

    // 8 bits reserved
    HID_REPORT_COUNT(1), HID_REPORT_SIZE(8), HID_INPUT(HID_CONSTANT),

    // 5-bit LED indicator output
    HID_USAGE_PAGE(HID_USAGE_PAGE_LED), HID_USAGE_MIN(1), HID_USAGE_MAX(5),
    HID_REPORT_COUNT(5), HID_REPORT_SIZE(1),
    HID_OUTPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),

    // LED padding
    HID_REPORT_COUNT(1), HID_REPORT_SIZE(3), HID_OUTPUT(HID_CONSTANT),

    // 6-byte padding for compatibility with 6-KRO HID report
    HID_REPORT_COUNT(48), HID_REPORT_SIZE(1), HID_INPUT(HID_CONSTANT),

    // NKRO bitmap
    HID_USAGE_PAGE(HID_USAGE_PAGE_KEYBOARD), HID_USAGE_MIN(0),
    HID_USAGE_MAX(NUM_NKRO_BYTES * 8 - 1), HID_LOGICAL_MIN(0),
    HID_LOGICAL_MAX(1), HID_REPORT_COUNT(NUM_NKRO_BYTES * 8),
    HID_REPORT_SIZE(1), HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),
    HID_COLLECTION_END

};

// HID report descriptor for other HID interfaces
const uint8_t desc_hid_report[] = {
    TUD_HID_REPORT_DESC_SYSTEM_CONTROL(HID_REPORT_ID(REPORT_ID_SYSTEM_CONTROL)),
    TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(REPORT_ID_CONSUMER_CONTROL)),
    TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(REPORT_ID_MOUSE)),
};

// HID report descriptor for the raw HID interface
const uint8_t desc_raw_hid_report[] = {
    HID_USAGE_PAGE_N(RAW_HID_USAGE_PAGE, 2), HID_USAGE(RAW_HID_USAGE),
    HID_COLLECTION(HID_COLLECTION_APPLICATION),

    // Data to host
    HID_USAGE(RAW_HID_USAGE + 1), HID_LOGICAL_MIN(0), HID_LOGICAL_MAX_N(255, 2),
    HID_REPORT_COUNT(RAW_HID_EP_SIZE), HID_REPORT_SIZE(8),
    HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),

    // Data from host
    HID_USAGE(RAW_HID_USAGE + 2), HID_LOGICAL_MIN(0), HID_LOGICAL_MAX_N(255, 2),
    HID_REPORT_COUNT(RAW_HID_EP_SIZE), HID_REPORT_SIZE(8),
    HID_OUTPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE | HID_NON_VOLATILE),
    HID_COLLECTION_END

};

#define CONFIG_TOTAL_LEN                                                       \
  (TUD_CONFIG_DESC_LEN + 2 * TUD_HID_DESC_LEN + TUD_HID_INOUT_DESC_LEN +       \
   XINPUT_DESC_LEN)

// Configuration descriptor
uint8_t desc_configuration[CONFIG_TOTAL_LEN];

#if defined(BOARD_USB_HS)
// Device qualifier descriptor for USB HS
const tusb_desc_device_qualifier_t desc_device_qualifier = {
    .bLength = sizeof(tusb_desc_device_qualifier_t),
    .bDescriptorType = TUSB_DESC_DEVICE_QUALIFIER,
    .bcdUSB = USB_BCD_VERSION,

    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,

    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .bNumConfigurations = 0x01,
    .bReserved = 0x00,
};

// Other speed configuration descriptor for USB HS. Same as the main
// configuration descriptor, except for the polling interval
uint8_t desc_other_speed_config[CONFIG_TOTAL_LEN];
#endif

// String descriptor
const char *const desc_strings[] = {
    // Supported languages (English)
    [STR_ID_LANGID] = (const char[]){U16_TO_U8S_LE(0x0409)},
    // Manufacturer
    [STR_ID_MANUFACTURER] = USB_MANUFACTURER_NAME,
    // Product
    [STR_ID_PRODUCT] = USB_PRODUCT_NAME,
    // Serial number (will be filled by the callback)
    [STR_ID_SERIAL] = NULL,
};

_Static_assert(M_ARRAY_SIZE(desc_strings) == STR_ID_COUNT,
               "Invalid string descriptor size");

#define BOS_TOTAL_LEN (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)

// BOS descriptor
const uint8_t desc_bos[] = {
    // Total length of the BOS descriptor
    TUD_BOS_DESCRIPTOR(BOS_TOTAL_LEN, 1),
    // Microsoft OS 2.0 descriptor
    TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_DESC_LEN, MS_OS_20_VENDOR_CODE),
};

#define BOS_NO_XINPUT_TOTAL_LEN (TUD_BOS_DESC_LEN + 7)

// BOS descriptor without the Microsoft OS 2.0 descriptor, which describes the
// XInput interface. Windows rejects a BOS descriptor without any capability.
const uint8_t desc_bos_no_xinput[] = {
    // Total length of the BOS descriptor
    TUD_BOS_DESCRIPTOR(BOS_NO_XINPUT_TOTAL_LEN, 1),
    // USB 2.0 extension descriptor, without link power management
    7, TUSB_DESC_DEVICE_CAPABILITY, DEVICE_CAPABILITY_USB20_EXTENSION,
    U32_TO_U8S_LE(0)};

_Static_assert(M_ARRAY_SIZE(desc_bos_no_xinput) == BOS_NO_XINPUT_TOTAL_LEN,
               "Invalid BOS descriptor size");

// Microsoft OS 2.0 descriptor
const uint8_t desc_ms_os_20[] = {
    // Set header length
    U16_TO_U8S_LE(0x000A),
    // Set header descriptor type
    U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR),
    // Minimum supported Windows version (Windows 8.1)
    U32_TO_U8S_LE(0x06030000),
    // Total length of MS OS 2.0 descriptor
    U16_TO_U8S_LE(MS_OS_20_DESC_LEN),

    // Subset header length
    U16_TO_U8S_LE(0x0008),
    // Subset header descriptor type
    U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_CONFIGURATION),
    // Configuration index
    0x00,
    // Reserved
    0x00,
    // Total length of subset including header
    U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x000A),

    // Function subset header length
    U16_TO_U8S_LE(0x0008),
    // Function subset header descriptor type
    U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION),
    // First interface
    USB_ITF_XINPUT,
    // Reserved
    0x00,
    // Total length of function subset including header
    U16_TO_U8S_LE(0x00A0),

    // Feature descriptor length
    U16_TO_U8S_LE(0x0014),
    // Feature descriptor type
    U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID),
    // Compatible ID
    'X', 'U', 'S', 'B', '2', '0', 0x00, 0x00,
    // Sub-compatible ID
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    // Registry property descriptor length
    U16_TO_U8S_LE(0x0084),
    // Registry property descriptor type
    U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY),
    // Property data type (REG_MULTI_SZ)
    U16_TO_U8S_LE(0x0007),
    // Property name length
    U16_TO_U8S_LE(0x002A),
    // Property name
    U16_TO_U8S_LE('D'), U16_TO_U8S_LE('e'), U16_TO_U8S_LE('v'),
    U16_TO_U8S_LE('i'), U16_TO_U8S_LE('c'), U16_TO_U8S_LE('e'),
    U16_TO_U8S_LE('I'), U16_TO_U8S_LE('n'), U16_TO_U8S_LE('t'),
    U16_TO_U8S_LE('e'), U16_TO_U8S_LE('r'), U16_TO_U8S_LE('f'),
    U16_TO_U8S_LE('a'), U16_TO_U8S_LE('c'), U16_TO_U8S_LE('e'),
    U16_TO_U8S_LE('G'), U16_TO_U8S_LE('U'), U16_TO_U8S_LE('I'),
    U16_TO_U8S_LE('D'), U16_TO_U8S_LE('s'), U16_TO_U8S_LE('\0'),
    // Property data length
    U16_TO_U8S_LE(0x0050),
    // Property data (random GUID)
    MS_OS_20_GUID

};

_Static_assert(M_ARRAY_SIZE(desc_ms_os_20) == MS_OS_20_DESC_LEN,
               "Invalid Microsoft OS 2.0 descriptor size");

void generate_desc_configuration(uint8_t *dst, tusb_speed_t speed) {
  uint8_t num_interfaces = USB_ITF_COUNT;
  uint16_t total_length = CONFIG_TOTAL_LEN;
  if (!eeconfig->options.xinput_enabled) {
    // If XInput is not enabled, subtract the XInput descriptor length
    // from the total configuration length.
    num_interfaces--;
    total_length -= XINPUT_DESC_LEN;
  }

  uint8_t polling_interval = 1;
  if (speed == TUSB_SPEED_HIGH && !eeconfig->options.high_polling_rate_enabled)
    // If high polling rate is not enabled, use 1kHz polling rate = 2^(4 - 1) =
    // 8 frames for USB HS instead.
    polling_interval = 4;

  const uint8_t src[] = {
      // Configuration descriptor header. Request maximum 500mA for the device
      TUD_CONFIG_DESCRIPTOR(1, num_interfaces, 0, total_length,
                            TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 500),
      // Keyboard interface descriptor
      TUD_HID_DESCRIPTOR(USB_ITF_KEYBOARD, 0, HID_ITF_PROTOCOL_KEYBOARD,
                         sizeof(desc_keyboard_report), EP_IN_ADDR_KEYBOARD,
                         CFG_TUD_HID_EP_BUFSIZE, polling_interval),
      // HID interface descriptor
      TUD_HID_DESCRIPTOR(USB_ITF_HID, 0, HID_ITF_PROTOCOL_NONE,
                         sizeof(desc_hid_report), EP_IN_ADDR_HID,
                         CFG_TUD_HID_EP_BUFSIZE, polling_interval),
      // Raw HID interface descriptor
      TUD_HID_INOUT_DESCRIPTOR(USB_ITF_RAW_HID, 0, HID_ITF_PROTOCOL_NONE,
                               sizeof(desc_raw_hid_report), EP_OUT_ADDR_RAW_HID,
                               EP_IN_ADDR_RAW_HID, RAW_HID_EP_SIZE,
                               polling_interval),
      // XInput interface descriptor
      XINPUT_DESCRIPTOR(USB_ITF_XINPUT, 0, EP_OUT_ADDR_XINPUT,
                        EP_IN_ADDR_XINPUT, polling_interval),
  };

  _Static_assert(sizeof(src) == CONFIG_TOTAL_LEN,
                 "Invalid configuration descriptor size");

  memcpy(dst, src, sizeof(src));
}
