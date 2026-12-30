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

#include "hardware/hardware.h"
#include "lib/macros.h"
#include "matrix/analog.h"
#include "matrix/matrix.h"

//--------------------------------------------------------------------+
// ADC Filter Configuration
//--------------------------------------------------------------------+

_Static_assert(0 <= MATRIX_EMA_ALPHA_EXPONENT && MATRIX_EMA_ALPHA_EXPONENT <= 8,
               "Invalid exponent of the alpha parameter");

_Static_assert(0 < MATRIX_MIN_HYSTERESIS &&
                   MATRIX_MIN_HYSTERESIS <= MATRIX_MAX_HYSTERESIS,
               "Invalid hysteresis");

// The filter uses fixed-point ADC values to reduce rounding errors.
#define FILTER_FRACTION_BITS 12
#define FILTER_ONE (1 << FILTER_FRACTION_BITS)

//--------------------------------------------------------------------+
// ADC Filter
//--------------------------------------------------------------------+

// Filter state of a key. All the ADC values are fixed-point. The filter uses
// the following formula, where x_n is the raw ADC value, y_n is the exponential
// moving average (EMA), and s_n is the fading sum of the differences between
// them. The alpha parameter is 1 while the key is moving:
//   d_n = x_n - y_{n-1}
//   s_n = d_n + 3 / 4 * s_{n-1}
//   alpha = |s_n| > 3 / 2 * hysteresis ? 1 : 1 / 2^MATRIX_EMA_ALPHA_EXPONENT
//   y_n = y_{n-1} + alpha * d_n
//
// A small alpha parameter rejects noise, but it also makes the EMA lag behind a
// moving key, so we only use it while the key is not moving. To detect a key
// movement, we use s_n instead of d_n since we assume that the differences
// caused by noise have random signs and mostly cancel out, while those caused
// by a key movement have the same sign and add up to 1 / (1 - 3 / 4) = 4 times
// the difference. The hysteresis is at least 6 times the noise unless it is
// limited by `MATRIX_MAX_HYSTERESIS`, so s_n must exceed 9 times the noise,
// which random noise rarely does in practice.
typedef struct {
  // Exponential moving average (EMA) of the raw ADC values
  int32_t ema;
  // EMA after applying the hysteresis
  int32_t output;
  // Fading sum of the differences between the raw ADC values and the EMA
  int32_t diff_sum;
  // How far the EMA must be behind the output to turn the output around
  int32_t hysteresis;
  // Whether the output is increasing
  bool is_increasing;
} filter_state_t;

/**
 * @brief Convert an ADC value to a fixed-point ADC value
 *
 * @param adc ADC value
 *
 * @return Fixed-point ADC value
 */
__attribute__((always_inline)) static inline int32_t
filter_from_adc(uint16_t adc) {
  return (int32_t)adc << FILTER_FRACTION_BITS;
}

/**
 * @brief Round a fixed-point ADC value to an ADC value
 *
 * @param value Fixed-point ADC value
 *
 * @return ADC value
 */
__attribute__((always_inline)) static inline uint16_t
filter_to_adc(int32_t value) {
  return (uint16_t)((value + FILTER_ONE / 2) >> FILTER_FRACTION_BITS);
}

/**
 * @brief Initialize the filter
 *
 * The hysteresis is the maximum until `filter_set_hysteresis()` is called.
 *
 * @param filter Filter state
 * @param adc Initial ADC value
 *
 * @return None
 */
static inline void filter_init(filter_state_t *filter, uint16_t adc) {
  filter->ema = filter_from_adc(adc);
  filter->output = filter->ema;
  filter->diff_sum = 0;
  filter->hysteresis = MATRIX_MAX_HYSTERESIS * FILTER_ONE;
  filter->is_increasing = false;
}

/**
 * @brief Reset the output to the EMA
 *
 * @param filter Filter state
 *
 * @return None
 */
__attribute__((always_inline)) static inline void
filter_reset_output(filter_state_t *filter) {
  filter->output = filter->ema;
  filter->is_increasing = false;
}

/**
 * @brief Set the hysteresis according to the noise
 *
 * This function also resets the output to the EMA.
 *
 * @param filter Filter state
 * @param noise Mean absolute difference between the raw ADC values and the EMA
 * while the key is not moving
 * @param ema_range Difference between the largest and the smallest EMA while
 * the key is not moving
 *
 * @return None
 */
static inline void filter_set_hysteresis(filter_state_t *filter, int32_t noise,
                                         int32_t ema_range) {
  // The EMA follows slow noise e.g. a wandering supply voltage, so the noise
  // does not include it. We also use the range of the EMA to reject such noise.
  const int32_t hysteresis = M_MAX(6 * noise, 4 * ema_range / 3);
  filter->hysteresis =
      M_MIN(M_MAX(hysteresis, MATRIX_MIN_HYSTERESIS * FILTER_ONE),
            MATRIX_MAX_HYSTERESIS * FILTER_ONE);
  filter_reset_output(filter);
}

/**
 * @brief Get the difference between a raw ADC value and the EMA
 *
 * @param filter Filter state
 * @param reading Raw ADC value
 *
 * @return Fixed-point difference
 */
__attribute__((always_inline)) static inline int32_t
filter_diff(const filter_state_t *filter, uint16_t reading) {
#if defined(MATRIX_INVERT_ADC_VALUES)
  reading = ADC_MAX_VALUE - reading;
#endif
  return filter_from_adc(reading) - filter->ema;
}

/**
 * @brief Update the filter with new raw ADC values
 *
 * @param filter Filter state
 * @param readings Raw ADC value of each reading
 *
 * @return Filtered ADC value
 */
__attribute__((always_inline)) static inline uint16_t
filter_update(filter_state_t *filter,
              const uint16_t readings[ADC_NUM_READINGS]) {
  int32_t diff = filter_diff(filter, readings[0]);

  // We use the reading closest to the EMA assuming that a noise spike cannot
  // affect all readings at once.
  for (uint32_t i = 1; i < ADC_NUM_READINGS; i++) {
    const int32_t new_diff = filter_diff(filter, readings[i]);
    if (M_ABS(new_diff) < M_ABS(diff))
      diff = new_diff;
  }

  // Noise mostly cancels out in the sum, unlike a key movement. The EMA follows
  // a moving key without any smoothing.
  filter->diff_sum = diff + 3 * filter->diff_sum / 4;
  if (M_ABS(filter->diff_sum) <= 3 * filter->hysteresis / 2)
    diff >>= MATRIX_EMA_ALPHA_EXPONENT;
  filter->ema += diff;

  // How far the EMA is behind the output. If it is negative, the EMA is still
  // moving in the same direction as the output.
  const int32_t lag = filter->is_increasing ? filter->output - filter->ema
                                            : filter->ema - filter->output;
  const bool turn_around = lag >= filter->hysteresis;
  if (turn_around)
    filter->is_increasing = !filter->is_increasing;
  if (turn_around || lag < 0)
    filter->output = filter->ema;

  return filter_to_adc(filter->output);
}
