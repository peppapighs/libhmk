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
#include "mcu.h"

//--------------------------------------------------------------------+
// GPIO API
//--------------------------------------------------------------------+

// This header is not included in `hardware/hardware.h` since it includes
// `mcu.h`, which defines the type of the GPIO ports `gpio_port_t`.

/**
 * @brief Initialize the GPIO driver
 *
 * This function should enable the clocks of all the GPIO ports.
 *
 * @return None
 */
void gpio_driver_init(void);

/**
 * @brief Initialize a GPIO pin as a push-pull output
 *
 * @param port GPIO port
 * @param pin GPIO pin
 *
 * @return None
 */
void gpio_pin_init_output(gpio_port_t *port, uint16_t pin);

/**
 * @brief Set the output of a GPIO pin
 *
 * @param port GPIO port
 * @param pin GPIO pin
 * @param high true to set the pin high, false to set it low
 *
 * @return None
 */
void gpio_pin_write(gpio_port_t *port, uint16_t pin, bool high);
