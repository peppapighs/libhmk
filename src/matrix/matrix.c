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
#include "matrix/analog.h"
#include "matrix/distance.h"
#include "matrix/filter.h"
#include "storage/eeconfig.h"

__attribute__((always_inline)) static inline uint16_t
matrix_bottom_out_value(uint8_t key, uint16_t rest_value) {
  return M_MIN(rest_value +
                   M_MAX(eeconfig->calibration.initial_bottom_out_threshold,
                         eeconfig->bottom_out_threshold[key]),
               ADC_MAX_VALUE);
}

key_state_t key_matrix[NUM_KEYS];

// Filter state of each key
static filter_state_t filters[NUM_KEYS];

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
    filter_init(&filters[i], eeconfig->calibration.initial_rest_value);
    key_matrix[i].adc_filtered = eeconfig->calibration.initial_rest_value;
    key_matrix[i].adc_rest_value = eeconfig->calibration.initial_rest_value;
    key_matrix[i].adc_bottom_out_value =
        matrix_bottom_out_value(i, eeconfig->calibration.initial_rest_value);
    key_matrix[i].distance = 0;
    key_matrix[i].extremum = 0;
    key_matrix[i].key_dir = KEY_DIR_INACTIVE;
    key_matrix[i].is_pressed = false;
  }

  // Sum and number of the absolute differences between the raw ADC values and
  // the EMA
  uint32_t noise_sum[NUM_KEYS] = {0};
  uint32_t noise_count[NUM_KEYS] = {0};
  // Smallest and largest EMA since the last key movement
  int32_t ema_min[NUM_KEYS] = {0};
  int32_t ema_max[NUM_KEYS] = {0};

  // We only calibrate the rest value and the hysteresis. The bottom-out value
  // will be updated during the scan process.
  const uint32_t calibration_start = timer_read();
  uint32_t elapsed;
  while ((elapsed = timer_elapsed(calibration_start)) <
         MATRIX_CALIBRATION_DURATION) {
    // Run the analog task to possibly update the ADC values
    analog_task();

    for (uint32_t i = 0; i < NUM_KEYS; i++) {
      uint16_t readings[ADC_NUM_READINGS];
      if (!analog_read((uint8_t)i, readings))
        continue;

      const int32_t diff = filter_diff(&filters[i], readings[0]);
      key_matrix[i].adc_filtered = filter_update(&filters[i], readings);

      // We wait for the EMA to settle before measuring the noise. A larger sum
      // is a key movement instead of noise, so we restart the range.
      const int32_t ema = filters[i].ema;
      if (elapsed < MATRIX_CALIBRATION_DURATION / 5 ||
          M_ABS(filters[i].diff_sum) >= MATRIX_MAX_HYSTERESIS * FILTER_ONE) {
        ema_min[i] = ema;
        ema_max[i] = ema;
      } else {
        ema_min[i] = M_MIN(ema_min[i], ema);
        ema_max[i] = M_MAX(ema_max[i], ema);
        noise_sum[i] += (uint32_t)M_ABS(diff);
        noise_count[i]++;
      }

      // Track the smallest value seen during the calibration
      key_matrix[i].adc_rest_value =
          M_MIN(key_matrix[i].adc_rest_value, key_matrix[i].adc_filtered);
    }
  }

  for (uint32_t i = 0; i < NUM_KEYS; i++) {
    const uint32_t noise =
        noise_count[i] > 0 ? noise_sum[i] / noise_count[i] : 0;
    filter_set_hysteresis(&filters[i], (int32_t)noise, ema_max[i] - ema_min[i]);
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
    // We use the EMA since the filtered ADC value can lag behind it by up to
    // the hysteresis.
    const int32_t diff = filter_to_adc(filters[i].ema) - k->adc_rest_value;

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
    uint16_t readings[ADC_NUM_READINGS];
    if (!analog_read((uint8_t)i, readings))
      continue;

    key_state_t *k = &key_matrix[i];
    const actuation_t *actuation = &CURRENT_PROFILE.actuation_map[i];
    const int32_t rest_value = filter_from_adc(k->adc_rest_value);
    const int32_t hysteresis = filters[i].hysteresis;

    filter_update(&filters[i], readings);
    // The output can stay above the EMA of a released key after a light touch.
    // We reset it so that the key stays released even if the EMA is noisy.
    if (filters[i].ema < filters[i].output &&
        filters[i].ema <= rest_value + 3 * hysteresis / 4)
      filter_reset_output(&filters[i]);

    const uint16_t new_adc_filtered = filter_to_adc(filters[i].output);
    k->adc_filtered = new_adc_filtered;

    if (new_adc_filtered >=
        k->adc_bottom_out_value + MATRIX_CALIBRATION_EPSILON)
      // Only update the bottom-out value if the new value is larger and the
      // difference is at least the calibration epsilon.
      k->adc_bottom_out_value = new_adc_filtered;

    // The noise of a released key stays within the hysteresis.
    k->distance = filters[i].output <= rest_value + hysteresis
                      ? 0
                      : adc_to_distance(new_adc_filtered, k->adc_rest_value,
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
