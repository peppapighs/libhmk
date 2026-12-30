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
// ADC Configuration
//--------------------------------------------------------------------+

// Maximum ADC value
#define ADC_MAX_VALUE ((1 << ADC_RESOLUTION) - 1)

#if !defined(ADC_NUM_CHANNELS) || !defined(ADC_CHANNEL_PORTS) ||               \
    !defined(ADC_CHANNEL_PINS)
#error "ADC channels are not defined"
#endif

#if !defined(ADC_MAX_DELAY)
#error "ADC_MAX_DELAY is not defined"
#endif

// Number of ADC channels in each conversion
#if !defined(ADC_NUM_SCAN_INPUTS)
#error "ADC_NUM_SCAN_INPUTS is not defined"
#endif

_Static_assert(0 < ADC_NUM_SCAN_INPUTS &&
                   ADC_NUM_SCAN_INPUTS <= ADC_NUM_CHANNELS,
               "Invalid number of ADC inputs");

//--------------------------------------------------------------------+
// ADC API
//--------------------------------------------------------------------+

/**
 * @brief Initialize the ADC driver
 *
 * This function should initialize the ADC, a timer for the delays, and their
 * interrupts, but not start any conversion.
 *
 * @return None
 */
void adc_driver_init(void);

/**
 * @brief Initialize the input pin of an ADC channel
 *
 * This function should be called before the channel is converted.
 *
 * @param channel ADC channel
 *
 * @return None
 */
void adc_channel_init(uint8_t channel);

/**
 * @brief Set the ADC channels to convert
 *
 * This function should only be called while there is no conversion.
 *
 * @param channels ADC channels in the order of conversion
 *
 * @return None
 */
void adc_set_channels(const uint8_t channels[ADC_NUM_SCAN_INPUTS]);

/**
 * @brief Start the conversion of the ADC channels
 *
 * This function should not wait for the delay or the conversion. When all the
 * channels are converted, the driver should call `adc_conversion_cb()`.
 *
 * @param delay Delay in microseconds before the conversion, or zero to start it
 * immediately. It must be at most `ADC_MAX_DELAY`.
 *
 * @return None
 */
void adc_start(uint32_t delay);

/**
 * @brief ADC conversion callback
 *
 * This function is implemented by the analog module. It should be called by the
 * interrupt handler of the driver.
 *
 * @param values ADC values in the order of conversion
 *
 * @return None
 */
void adc_conversion_cb(const volatile uint16_t *values);
