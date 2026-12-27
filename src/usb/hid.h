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
// HID Configuration
//--------------------------------------------------------------------+

#if !defined(HID_WAKEUP_TIMEOUT)
// Maximum time in milliseconds to wait for the host to resume after waking it
// up
#define HID_WAKEUP_TIMEOUT 100
#endif

#if !defined(HID_SEND_TIMEOUT)
// Maximum time in milliseconds to wait for the host to read the last report
#define HID_SEND_TIMEOUT 50
#endif

//--------------------------------------------------------------------+
// HID API
//--------------------------------------------------------------------+

/**
 * @brief Initialize the HID module
 *
 * @return None
 */
void hid_init(void);

/**
 * @brief HID task
 *
 * This function sends the reports that `hid_send_reports()` could not send.
 *
 * @return None
 */
void hid_task(void);

/**
 * @brief Add a keycode to the appropriate HID report
 *
 * @param keycode Keycode to add
 *
 * @return None
 */
void hid_keycode_add(uint8_t keycode);

/**
 * @brief Remove a keycode from the appropriate HID report
 *
 * @param keycode Keycode to remove
 *
 * @return None
 */
void hid_keycode_remove(uint8_t keycode);

/**
 * @brief Send all HID reports
 *
 * This function will block until the host has read the last reports, but no
 * longer than `HID_SEND_TIMEOUT`. If the host is suspended, it will try to wake
 * up the host. The reports that could not be sent will be sent by `hid_task()`
 * once the host is ready.
 *
 * @return None
 */
void hid_send_reports(void);

/**
 * @brief USB reset callback
 *
 * The keys that are still held will be reported again.
 *
 * @return None
 */
void hid_usb_reset_cb(void);

/**
 * @brief Report complete callback
 *
 * This function should be called by `tud_hid_report_complete_cb()`.
 *
 * @param instance HID instance
 * @param report Report that the host has read
 *
 * @return None
 */
void hid_report_complete_cb(uint8_t instance, const uint8_t *report);

/**
 * @brief Report failed callback
 *
 * This function should be called by `tud_hid_report_failed_cb()`.
 *
 * @param instance HID instance
 *
 * @return None
 */
void hid_report_failed_cb(uint8_t instance);
