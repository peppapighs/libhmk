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

#include "matrix/analog.h"

#include "hardware/gpio_api.h"
#include "hardware/hardware.h"
#include "lib/macros.h"

#if ADC_NUM_MUX_SELECT_PINS > 0
// GPIO ports for each multiplexer select pin
static gpio_port_t *mux_select_ports[] = ADC_MUX_SELECT_PORTS;

_Static_assert(M_ARRAY_SIZE(mux_select_ports) == ADC_NUM_MUX_SELECT_PINS,
               "Invalid number of multiplexer select pins");

// GPIO pins for each multiplexer select pin
static const uint16_t mux_select_pins[] = ADC_MUX_SELECT_PINS;

_Static_assert(M_ARRAY_SIZE(mux_select_pins) == ADC_NUM_MUX_SELECT_PINS,
               "Invalid number of multiplexer select pins");

#define ADC_MUX_DELAY ADC_SAMPLE_DELAY
#else
#define ADC_MUX_DELAY 0
#endif

#if ADC_NUM_POWER_GROUPS > 0
// GPIO ports for each power group
static gpio_port_t *power_ports[] = ADC_POWER_PORTS;

_Static_assert(M_ARRAY_SIZE(power_ports) == ADC_NUM_POWER_GROUPS,
               "Invalid number of power groups");

// GPIO pins for each power group
static const uint16_t power_pins[] = ADC_POWER_PINS;

_Static_assert(M_ARRAY_SIZE(power_pins) == ADC_NUM_POWER_GROUPS,
               "Invalid number of power groups");

// Delay in microseconds to allow both the sensors and the multiplexer outputs
// to settle
#define ADC_POWER_DELAY M_MAX(ADC_POWER_SETTLE_TIME, ADC_MUX_DELAY)
#else
#define ADC_POWER_DELAY ADC_MUX_DELAY
#endif

_Static_assert(ADC_POWER_DELAY <= ADC_MAX_DELAY,
               "ADC delay exceeds the maximum delay of the driver");

#if defined(ADC_POWER_OVERLAP)
// Minimum delay in microseconds between powering on the next scan group and
// reading the current one, since the former disturbs the latter
#define ADC_POWER_OVERLAP_DELAY M_MAX(ADC_POWER_STAGGER_TIME, ADC_MUX_DELAY)

_Static_assert(ADC_POWER_OVERLAP_DELAY <= ADC_MAX_DELAY,
               "ADC delay exceeds the maximum delay of the driver");
#endif

// ADC channels in each scan group
static const uint8_t scan_channels[][ADC_NUM_SCAN_INPUTS] = ADC_SCAN_CHANNELS;

_Static_assert(M_ARRAY_SIZE(scan_channels) == ADC_NUM_SCAN_GROUPS,
               "Invalid number of ADC scan groups");

// Matrix containing the key index for each scan group, each multiplexer input
// channel, and each ADC channel in the scan group. If the value is zero, the
// corresponding key is not connected.
static const uint16_t scan_matrix[][ADC_NUM_MUX_CHANNELS][ADC_NUM_SCAN_INPUTS] =
    ADC_SCAN_MATRIX;

_Static_assert(M_ARRAY_SIZE(scan_matrix) == ADC_NUM_SCAN_GROUPS,
               "Invalid number of ADC scan groups");

// ADC values for each key and each reading
static volatile uint16_t adc_values[NUM_KEYS][ADC_NUM_READINGS];
// Set to true when all the readings of each key are updated
static volatile bool adc_updated[NUM_KEYS];

// Current scan group. Always zero if there is only one scan group.
static uint8_t current_scan_group = 0;
// Current multiplexer input channel. Always zero if there are no multiplexers.
static uint8_t current_mux_channel = 0;
// Current reading index of the multiplexer input channel
static uint8_t current_reading = 0;
// Number of completed scans
static volatile uint32_t scan_count = 0;
// Whether the scan loop is running
static volatile bool scan_running = false;
// Set to true to stop the scan loop
static volatile bool scan_stop = false;

#if defined(ADC_POWER_OVERLAP)
// Cycle count when a power group was last powered on
static uint32_t last_power_on = 0;
#endif

#if ADC_NUM_POWER_GROUPS > 0
static void power_write(uint32_t group, bool on) {
  gpio_pin_write(power_ports[group], power_pins[group],
                 on == ADC_POWER_ACTIVE_HIGH);
}
#endif

static void mux_select_write(uint8_t channel) {
#if ADC_NUM_MUX_SELECT_PINS > 0
  for (uint32_t i = 0; i < ADC_NUM_MUX_SELECT_PINS; i++)
    gpio_pin_write(mux_select_ports[i], mux_select_pins[i], (channel >> i) & 1);
#endif
}

static void scan_group_set(uint8_t group) {
  current_scan_group = group;
  adc_set_channels(scan_channels[group]);
}

static void scan_group_start(void) {
#if defined(ADC_POWER_OVERLAP)
  // We power on the next scan group now so that it has time to settle.
  const uint32_t current_power_on = last_power_on;
  const uint8_t next_group = (current_scan_group + 1) % ADC_NUM_SCAN_GROUPS;
  power_write(next_group, true);
  last_power_on = board_cycle_count();

  // We round the elapsed time down so that the delay is never too short.
  const uint32_t elapsed =
      (last_power_on - current_power_on) / (F_CPU / 1000000);
  const uint32_t settle_delay =
      ADC_POWER_SETTLE_TIME - M_MIN(elapsed, ADC_POWER_SETTLE_TIME);
  adc_start(M_MAX(settle_delay, ADC_POWER_OVERLAP_DELAY));
#else
#if ADC_NUM_SCAN_GROUPS > 1
  power_write(current_scan_group, true);
#endif
  adc_start(ADC_POWER_DELAY);
#endif
}

static void scan_start(void) {
  scan_stop = false;
  scan_running = true;

  scan_group_set(0);
  current_mux_channel = 0;
  mux_select_write(0);

#if defined(ADC_POWER_OVERLAP)
  power_write(0, true);
  last_power_on = board_cycle_count();
  board_delay_us(ADC_POWER_STAGGER_TIME);
#elif ADC_NUM_SCAN_GROUPS == 1 && ADC_NUM_POWER_GROUPS > 0
  for (uint32_t i = 0; i < ADC_NUM_POWER_GROUPS; i++) {
    if (i > 0)
      // Delay between powering on each power group to limit the inrush current
      board_delay_us(ADC_POWER_STAGGER_TIME);
    power_write(i, true);
  }
#endif

  scan_group_start();
}

static void scan_next(void) {
  current_reading = (current_reading + 1) % ADC_NUM_READINGS;
  if (current_reading != 0) {
    // Read the same multiplexer input channel again without any delay
    adc_start(0);
    return;
  }

  current_mux_channel = (current_mux_channel + 1) % ADC_NUM_MUX_CHANNELS;
  const bool group_done = (current_mux_channel == 0);

  if (group_done && current_scan_group == ADC_NUM_SCAN_GROUPS - 1)
    scan_count++;

  if (scan_stop) {
    scan_running = false;
    return;
  }

  mux_select_write(current_mux_channel);

#if ADC_NUM_SCAN_GROUPS > 1
  if (group_done) {
    power_write(current_scan_group, false);
    scan_group_set((current_scan_group + 1) % ADC_NUM_SCAN_GROUPS);
    scan_group_start();
    return;
  }
#endif

  adc_start(ADC_MUX_DELAY);
}

void analog_init(void) {
  gpio_driver_init();

#if ADC_NUM_POWER_GROUPS > 0
  // Initialize the power pins
  for (uint32_t i = 0; i < ADC_NUM_POWER_GROUPS; i++) {
    // Keep the sensors powered off once the pin is configured as an output
    power_write(i, false);
    gpio_pin_init_output(power_ports[i], power_pins[i]);
  }
#endif

#if ADC_NUM_MUX_SELECT_PINS > 0
  // Initialize the multiplexer select pins
  for (uint32_t i = 0; i < ADC_NUM_MUX_SELECT_PINS; i++)
    gpio_pin_init_output(mux_select_ports[i], mux_select_pins[i]);
#endif

  // Initialize the ADC channels
  adc_driver_init();
  for (uint32_t i = 0; i < ADC_NUM_SCAN_GROUPS; i++) {
    for (uint32_t j = 0; j < ADC_NUM_SCAN_INPUTS; j++)
      adc_channel_init(scan_channels[i][j]);
  }

  // Start the scan loop
  scan_start();

  // Wait for the first scan to be completed so that every key has ADC values
  while (scan_count == 0)
    ;
}

void analog_task(void) {}

bool analog_read(uint8_t key, uint16_t readings[ADC_NUM_READINGS]) {
  if (!adc_updated[key])
    return false;

  // Clear the flag before copying the ADC values. Otherwise, we may miss the
  // next update.
  adc_updated[key] = false;
  for (uint32_t i = 0; i < ADC_NUM_READINGS; i++)
    readings[i] = adc_values[key][i];

  return true;
}

#if ADC_NUM_POWER_GROUPS > 0
void analog_power_set(bool on) {
  if (on == scan_running)
    return;

  if (on) {
    scan_start();
    return;
  }

  // Wait for the scan loop to stop
  scan_stop = true;
  while (scan_running)
    ;

  // The multiplexers may be powered off together with the sensors, so we set
  // the select pins low to avoid powering them through those pins.
  mux_select_write(0);
  for (uint32_t i = 0; i < ADC_NUM_POWER_GROUPS; i++)
    power_write(i, false);
}

bool analog_power_get(void) { return scan_running; }

uint32_t analog_scan_count(void) { return scan_count; }
#endif

void adc_conversion_cb(const volatile uint16_t *values) {
  for (uint32_t i = 0; i < ADC_NUM_SCAN_INPUTS; i++) {
    const uint16_t key =
        scan_matrix[current_scan_group][current_mux_channel][i];
    if (key) {
      adc_values[key - 1][current_reading] = values[i];
      if (current_reading == ADC_NUM_READINGS - 1)
        adc_updated[key - 1] = true;
    }
  }

  scan_next();
}
