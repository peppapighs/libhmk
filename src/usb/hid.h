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
// Maximum time in milliseconds to wait for the host to resume after waking it up
#define HID_WAKEUP_TIMEOUT 100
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
 * This function sends the reports that could not be sent while the host was
 * suspended.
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
 * This function will block until the device is ready to send the reports. If the
 * host is suspended, it will try to wake up the host. If the host does not
 * resume, the reports will be sent by `hid_task()` once it does.
 *
 * @return None
 */
void hid_send_reports(void);

/**
 * @brief Find the next available report and send it
 *
 * @param starting_report_id The report ID to start searching from
 *
 * @return None
 */
void hid_send_hid_report(uint8_t starting_report_id);
