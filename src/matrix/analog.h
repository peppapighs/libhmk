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
#include "hardware/hardware.h"

//--------------------------------------------------------------------+
// Analog Configuration
//--------------------------------------------------------------------+

#if !defined(ADC_NUM_READINGS)
// Number of times each key is read in every scan
#define ADC_NUM_READINGS 2
#endif

_Static_assert(1 <= ADC_NUM_READINGS && ADC_NUM_READINGS <= 255,
               "Invalid number of readings");

#if !defined(ADC_NUM_MUX_SELECT_PINS)
// Number of multiplexer select pins. If zero, there are no multiplexers.
#define ADC_NUM_MUX_SELECT_PINS 0
#endif

// Number of input channels of each multiplexer
#define ADC_NUM_MUX_CHANNELS (1 << ADC_NUM_MUX_SELECT_PINS)

#if ADC_NUM_MUX_SELECT_PINS > 0
#if !defined(ADC_MUX_SELECT_PORTS) || !defined(ADC_MUX_SELECT_PINS)
#error "ADC_MUX_SELECT_PORTS and ADC_MUX_SELECT_PINS are not defined"
#endif

#if !defined(ADC_SAMPLE_DELAY)
// Delay in microseconds to allow the multiplexer outputs to settle
#define ADC_SAMPLE_DELAY 20
#endif
#endif

#if !defined(ADC_NUM_POWER_GROUPS)
// Number of power groups. The sensors in each power group are powered by the
// same GPIO pin. If zero, the sensors are always powered.
#define ADC_NUM_POWER_GROUPS 0
#endif

#if ADC_NUM_POWER_GROUPS > 0
#if !defined(ADC_POWER_PORTS) || !defined(ADC_POWER_PINS) ||                   \
    !defined(ADC_POWER_ACTIVE_HIGH)
#error "ADC_POWER_PORTS, ADC_POWER_PINS, and ADC_POWER_ACTIVE_HIGH are required"
#endif

#if !defined(ADC_POWER_SETTLE_TIME) || !defined(ADC_POWER_STAGGER_TIME)
#error "ADC_POWER_SETTLE_TIME and ADC_POWER_STAGGER_TIME are not defined"
#endif
#endif

// The ADC inputs in each scan group are read together. If there is more than
// one scan group, each scan group corresponds to a power group, and only the
// power group being read is powered. If ADC_POWER_OVERLAP is defined, the next
// power group is also powered so that it settles before we read it. If there is
// only one scan group, all the power groups are powered.
#if !defined(ADC_NUM_SCAN_GROUPS) || !defined(ADC_SCAN_CHANNELS) ||            \
    !defined(ADC_SCAN_MATRIX)
#error "ADC scan groups are not defined"
#endif

_Static_assert(ADC_NUM_SCAN_GROUPS == 1 ||
                   ADC_NUM_SCAN_GROUPS == ADC_NUM_POWER_GROUPS,
               "Invalid number of ADC scan groups");

#if defined(ADC_POWER_OVERLAP)
_Static_assert(ADC_NUM_SCAN_GROUPS >= 3,
               "ADC_POWER_OVERLAP requires at least 3 scan groups");
#endif

//--------------------------------------------------------------------+
// Analog API
//--------------------------------------------------------------------+

/**
 * @brief Initialize the analog module
 *
 * This function initializes the GPIO and ADC drivers, and starts the scan loop.
 * It returns after the first scan is completed.
 *
 * @return None
 */
void analog_init(void);

/**
 * @brief Analog task
 *
 * This function will be called before reading the ADC values.
 *
 * @return None
 */
void analog_task(void);

/**
 * @brief Get the new raw ADC values of the specified key
 *
 * Each ADC value is only returned once. After that, this function returns false
 * until the ADC reads the key again.
 *
 * @param key Key index
 * @param readings Buffer for the raw ADC value of each reading. It is not
 * modified if there are no new ADC values.
 *
 * @return true if there are new ADC values, false otherwise
 */
bool analog_read(uint8_t key, uint16_t readings[ADC_NUM_READINGS]);

#if ADC_NUM_POWER_GROUPS > 0
/**
 * @brief Power on or off all the sensors
 *
 * This function does not wait for the sensors to settle after powering them on.
 * There are no new ADC values while the sensors are powered off.
 *
 * @param on Whether to power on the sensors
 *
 * @return None
 */
void analog_power_set(bool on);

/**
 * @brief Check whether the sensors are powered
 *
 * @return true if the sensors are powered, false otherwise
 */
bool analog_power_get(void);

/**
 * @brief Get the number of completed scans
 *
 * A scan is completed when the ADC values of all the keys have been updated.
 *
 * @return Number of completed scans
 */
uint32_t analog_scan_count(void);
#endif
