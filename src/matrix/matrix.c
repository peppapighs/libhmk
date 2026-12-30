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

#include "matrix/matrix.h"

#include "hardware/hardware.h"
#include "lib/bitmap.h"
#include "lib/macros.h"
#include "matrix/distance.h"
#include "storage/eeconfig.h"

#define FILTER_FRACTION_BITS 12
#define FILTER_ONE (1 << FILTER_FRACTION_BITS)

_Static_assert(0 <= MATRIX_EMA_ALPHA_EXPONENT && MATRIX_EMA_ALPHA_EXPONENT <= 8,
               "Invalid exponent of the alpha parameter");

// Filtered ADC values with fractional bits to reduce rounding errors
static int32_t filter_state[NUM_KEYS];

// Difference between the raw ADC value and the filtered ADC value
__attribute__((always_inline)) static inline int32_t
matrix_filter_diff(uint8_t key, uint16_t value) {
#if defined(MATRIX_INVERT_ADC_VALUES)
  value = ADC_MAX_VALUE - value;
#endif
  return ((int32_t)value << FILTER_FRACTION_BITS) - filter_state[key];
}

// Update the filtered ADC value of the specified key. Return false if there are
// no new raw ADC values.
__attribute__((always_inline)) static inline bool
matrix_filter_update(uint8_t key) {
  uint16_t readings[ADC_NUM_READINGS];
  if (!analog_read(key, readings))
    return false;

  int32_t diff = matrix_filter_diff(key, readings[0]);

  // We use the reading closest to the filtered ADC value assuming that a noise
  // spike cannot affect all readings at once.
  for (uint32_t i = 1; i < ADC_NUM_READINGS; i++) {
    const int32_t new_diff = matrix_filter_diff(key, readings[i]);
    if (M_ABS(new_diff) < M_ABS(diff))
      diff = new_diff;
  }

  const int32_t alpha =
      (FILTER_ONE >> MATRIX_EMA_ALPHA_EXPONENT) + M_ABS(diff) / 8;
  filter_state[key] +=
      alpha >= FILTER_ONE ? diff : (diff * alpha) >> FILTER_FRACTION_BITS;
  key_matrix[key].adc_filtered =
      (uint16_t)((filter_state[key] + FILTER_ONE / 2) >> FILTER_FRACTION_BITS);

  return true;
}

__attribute__((always_inline)) static inline uint16_t
matrix_bottom_out_value(uint8_t key, uint16_t rest_value) {
  return M_MIN(rest_value +
                   M_MAX(eeconfig->calibration.initial_bottom_out_threshold,
                         eeconfig->bottom_out_threshold[key]),
               ADC_MAX_VALUE);
}

key_state_t key_matrix[NUM_KEYS];

// Bitmap for tracking which keys have Rapid Trigger disabled
static bitmap_t rapid_trigger_disabled[] = MAKE_BITMAP(NUM_KEYS);

// Time when the rest values were last updated
static uint32_t last_rest_update;

void matrix_init(void) { matrix_recalibrate(false); }

void matrix_recalibrate(bool reset_bottom_out_threshold) {
  if (reset_bottom_out_threshold) {
    uint16_t bottom_out_threshold[NUM_KEYS] = {0};
    EECONFIG_WRITE(bottom_out_threshold, bottom_out_threshold);
  }

  for (uint32_t i = 0; i < NUM_KEYS; i++) {
    key_matrix[i].adc_filtered = eeconfig->calibration.initial_rest_value;
    filter_state[i] = (int32_t)eeconfig->calibration.initial_rest_value
                      << FILTER_FRACTION_BITS;
    key_matrix[i].adc_rest_value = eeconfig->calibration.initial_rest_value;
    key_matrix[i].adc_bottom_out_value =
        matrix_bottom_out_value(i, eeconfig->calibration.initial_rest_value);
    key_matrix[i].distance = 0;
    key_matrix[i].extremum = 0;
    key_matrix[i].key_dir = KEY_DIR_INACTIVE;
    key_matrix[i].is_pressed = false;
  }

  // We only calibrate the rest value. The bottom-out value will be updated
  // during the scan process.
  const uint32_t calibration_start = timer_read();
  while (timer_elapsed(calibration_start) < MATRIX_CALIBRATION_DURATION) {
    // Run the analog task to possibly update the ADC values
    analog_task();

    for (uint32_t i = 0; i < NUM_KEYS; i++) {
      // Track the smallest value seen during the calibration
      if (matrix_filter_update((uint8_t)i) &&
          key_matrix[i].adc_filtered < key_matrix[i].adc_rest_value)
        key_matrix[i].adc_rest_value = key_matrix[i].adc_filtered;
    }
  }

  for (uint32_t i = 0; i < NUM_KEYS; i++) {
    // Save the rest value just above the noise. Otherwise, the noise of a
    // released key makes the travel distance flicker.
    key_matrix[i].adc_rest_value =
        M_MIN(key_matrix[i].adc_rest_value + MATRIX_CALIBRATION_EPSILON,
              ADC_MAX_VALUE);
    // Update the bottom-out value to be the minimum bottom-out value based on
    // the updated rest value
    key_matrix[i].adc_bottom_out_value =
        matrix_bottom_out_value(i, key_matrix[i].adc_rest_value);
  }

  last_rest_update = timer_read();
}

static void matrix_follow_drift(void) {
  if (timer_elapsed(last_rest_update) < MATRIX_DRIFT_INTERVAL)
    return;

  last_rest_update = timer_read();
  for (uint32_t i = 0; i < NUM_KEYS; i++) {
    key_state_t *k = &key_matrix[i];
    const int32_t diff =
        k->adc_filtered - (k->adc_rest_value - MATRIX_CALIBRATION_EPSILON);

    if (M_ABS(diff) >= MATRIX_DRIFT_MAX_DIFFERENCE)
      continue;

    // The bottom-out value moves too, so that the range of the key is the same.
    if (diff < 0) {
      k->adc_rest_value--;
      k->adc_bottom_out_value--;
    } else if (diff > 0 && k->adc_rest_value < ADC_MAX_VALUE) {
      k->adc_rest_value++;
      k->adc_bottom_out_value =
          M_MIN(k->adc_bottom_out_value + 1, ADC_MAX_VALUE);
    }
  }
}

void matrix_scan(void) {
  for (uint32_t i = 0; i < NUM_KEYS; i++) {
    // The key state only changes when there are new raw ADC values
    if (!matrix_filter_update((uint8_t)i))
      continue;

    key_state_t *k = &key_matrix[i];
    const uint16_t new_adc_filtered = k->adc_filtered;
    const actuation_t *actuation = &CURRENT_PROFILE.actuation_map[i];

    if (new_adc_filtered >=
        k->adc_bottom_out_value + MATRIX_CALIBRATION_EPSILON)
      // Only update the bottom-out value if the new value is larger and the
      // difference is at least the calibration epsilon.
      k->adc_bottom_out_value = new_adc_filtered;

    k->distance = adc_to_distance(new_adc_filtered, k->adc_rest_value,
                                  k->adc_bottom_out_value);

    if (bitmap_get(rapid_trigger_disabled, i) | (actuation->rt_down == 0)) {
      k->key_dir = KEY_DIR_INACTIVE;
      k->is_pressed =
          k->distance > 0 && k->distance >= actuation->actuation_point;
    } else {
      const uint8_t reset_point =
          actuation->continuous ? 0 : actuation->actuation_point;
      const uint8_t rt_up =
          actuation->rt_up == 0 ? actuation->rt_down : actuation->rt_up;

      switch (k->key_dir) {
      case KEY_DIR_INACTIVE:
        if (k->distance > actuation->actuation_point) {
          // Pressed down past actuation point
          k->extremum = k->distance;
          k->key_dir = KEY_DIR_DOWN;
          k->is_pressed = true;
        } else
          // The key may have been pressed with another actuation point,
          // possibly from a different profile.
          k->is_pressed = false;
        break;

      case KEY_DIR_DOWN:
        if (k->distance <= reset_point) {
          // Released past reset point
          k->extremum = k->distance;
          k->key_dir = KEY_DIR_INACTIVE;
          k->is_pressed = false;
        } else if (k->distance + rt_up < k->extremum) {
          // Released by Rapid Trigger
          k->extremum = k->distance;
          k->key_dir = KEY_DIR_UP;
          k->is_pressed = false;
        } else if (k->distance > k->extremum)
          // Pressed down further
          k->extremum = k->distance;
        break;

      case KEY_DIR_UP:
        if (k->distance <= reset_point) {
          // Released past reset point
          k->extremum = k->distance;
          k->key_dir = KEY_DIR_INACTIVE;
          k->is_pressed = false;
        } else if (k->extremum + actuation->rt_down < k->distance) {
          // Pressed by Rapid Trigger
          k->extremum = k->distance;
          k->key_dir = KEY_DIR_DOWN;
          k->is_pressed = true;
        } else if (k->distance < k->extremum)
          // Released further
          k->extremum = k->distance;
        break;

      default:
        break;
      }
    }
  }

  matrix_follow_drift();
}

void matrix_disable_rapid_trigger(uint8_t key, bool disable) {
  bitmap_set(rapid_trigger_disabled, key, disable);
}

void matrix_restore_rapid_trigger(void) {
  memset(rapid_trigger_disabled, 0, sizeof(rapid_trigger_disabled));
}
