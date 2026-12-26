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

#include "commands/command_protocol.h"
#include "common.h"

//--------------------------------------------------------------------+
// Staged Protocol API
//--------------------------------------------------------------------+

/**
 * @brief Discard the staged protocol payload
 *
 * @return None
 */
void command_reset_staged_buffer(void);

/**
 * @brief Stage the advanced keys to be written to the persistent configuration
 *
 * Caller must make sure that the profile is valid.
 *
 * @param p Staged protocol payload
 *
 * @return `true` if the stage was successful
 */
bool command_stage_advanced_keys(const command_in_staged_profile_t *p);

/**
 * @brief Stage the macros to be written to the persistent configuration
 *
 * Caller must make sure that the profile is valid.
 *
 * @param p Staged protocol payload
 *
 * @return `true` if the stage was successful
 */
bool command_stage_macros(const command_in_staged_profile_t *p);
