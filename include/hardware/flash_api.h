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
// Flash API
//--------------------------------------------------------------------+

/**
 * @brief Initialize the flash driver
 *
 * @return None
 */
void flash_init(void);

/**
 * @brief Check whether an erase or write operation is in progress
 *
 * @return true if an operation is in progress, false otherwise
 */
bool flash_busy(void);

/**
 * @brief Erase a flash sector
 *
 * This function may return before the operation is complete.
 *
 * @param sector Sector to erase
 *
 * @return true if successful, false otherwise
 */
bool flash_erase(uint32_t sector);

/**
 * @brief Read data from flash
 *
 * @param addr Address to read from
 * @param buffer Buffer to read into
 * @param len Length of the data in words (4 bytes)
 *
 * @return true if successful, false otherwise
 */
bool flash_read(uint32_t addr, void *buf, uint32_t len);

/**
 * @brief Write data to flash
 *
 * @param addr Address to write to
 * @param buf Buffer to write from
 * @param len Length of the data in words (4 bytes)
 *
 * @return true if successful, false otherwise
 */
bool flash_write(uint32_t addr, const void *buf, uint32_t len);
