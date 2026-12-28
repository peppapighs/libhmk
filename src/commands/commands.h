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

//---------------------------------------------------------------------+
// Command Configuration
//---------------------------------------------------------------------+

#if !defined(COMMAND_RESTART_DELAY)
// Time in milliseconds to wait before restarting the board, so that the host
// can read the response
#define COMMAND_RESTART_DELAY 100
#endif

//---------------------------------------------------------------------+
// Command API
//---------------------------------------------------------------------+

/**
 * @brief Initialize the command module
 *
 * @return None
 */
void command_init(void);

/**
 * @brief Queue a command buffer received from the raw HID interface
 *
 * Note that only one command can be queued at a time. The queued command will
 * be processed in the next call to `command_task`. The command is rejected if
 * its length is not `RAW_HID_EP_SIZE`, or if the response to a previous command
 * has not been sent yet. The response of a rejected command is
 * `COMMAND_UNKNOWN` with the reason `COMMAND_ERROR_REJECTED`.
 *
 * @param buf Command buffer
 * @param len Buffer length in bytes
 *
 * @return `true` if the command was queued
 */
bool command_enqueue(const uint8_t *buf, uint16_t len);

/**
 * @brief Process queued raw HID commands, send pending responses, and restart
 * the board if a command requested it
 *
 * @return None
 */
void command_task(void);
