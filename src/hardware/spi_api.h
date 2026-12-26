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
// SPI API
//--------------------------------------------------------------------+

/**
 * @brief Initialize the SPI driver
 *
 * @return None
 */
void spi_driver_init(void);

/**
 * @brief Select or deselect the chip
 *
 * @param selected true to select the chip, false to deselect it
 *
 * @return None
 */
void spi_select(bool selected);

/**
 * @brief Transfer data over SPI
 *
 * This function returns after the last bit is transferred.
 *
 * @param tx Buffer to send from, or `NULL` to send 0xFF
 * @param rx Buffer to receive into, or `NULL` to discard the received data
 * @param len Length of the data in bytes
 *
 * @return None
 */
void spi_transfer(const uint8_t *tx, uint8_t *rx, uint32_t len);
