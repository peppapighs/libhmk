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
 * be processed in the next call to `command_task`. Any subsequent commands
 * while a command is queued will be dropped.
 *
 * @param buf Command buffer
 * @param len Buffer length in bytes
 *
 * @return `true` if the command was queued
 */
bool command_enqueue(const uint8_t *buf, uint16_t len);

/**
 * @brief Process queued raw HID commands and send pending responses
 *
 * @return None
 */
void command_task(void);
