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

#include "hardware/hardware.h"

#include "at32f402_405.h"
#include "lib/macros.h"

// GPIO ports for each ADC channel
static gpio_type *channel_ports[] = ADC_CHANNEL_PORTS;

_Static_assert(M_ARRAY_SIZE(channel_ports) == ADC_NUM_CHANNELS,
               "Invalid number of ADC channels");

// GPIO pins for each ADC channel
static const uint16_t channel_pins[] = ADC_CHANNEL_PINS;

_Static_assert(M_ARRAY_SIZE(channel_pins) == ADC_NUM_CHANNELS,
               "Invalid number of ADC channels");

#if ADC_NUM_MUX_SELECT_PINS > 0
// GPIO ports for each multiplexer select pin
static gpio_type *mux_select_ports[] = ADC_MUX_SELECT_PORTS;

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
static gpio_type *power_ports[] = ADC_POWER_PORTS;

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

// Number of timer ticks per microsecond. We use a lower timer frequency than
// `F_CPU` to support a longer settle time.
#define ADC_TIMER_TICKS 2

_Static_assert(ADC_POWER_DELAY *ADC_TIMER_TICKS < 65536,
               "ADC delay exceeds maximum timer period");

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

static adc_base_config_type adc_base_struct;
static dma_init_type dma_init_struct;
static gpio_init_type gpio_init_struct;

// Set to true when `adc_values` is filled for the first time
static volatile bool adc_initialized = false;
// Buffer for DMA transfer
__attribute__((
    aligned(8))) static volatile uint16_t adc_buffer[ADC_NUM_SCAN_INPUTS];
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

#if ADC_NUM_POWER_GROUPS > 0
static void power_write(uint32_t group, bool on) {
  gpio_bits_write(power_ports[group], power_pins[group],
                  (confirm_state)(on == ADC_POWER_ACTIVE_HIGH));
}
#endif

static void mux_select_write(uint8_t channel) {
#if ADC_NUM_MUX_SELECT_PINS > 0
  for (uint32_t i = 0; i < ADC_NUM_MUX_SELECT_PINS; i++)
    gpio_bits_write(mux_select_ports[i], mux_select_pins[i],
                    (confirm_state)((channel >> i) & 1));
#endif
}

static void scan_delay(uint32_t us) {
  if (us == 0) {
    adc_ordinary_software_trigger_enable(ADC1, TRUE);
    return;
  }

  tmr_counter_value_set(TMR6, 0);
  tmr_period_value_set(TMR6, us * ADC_TIMER_TICKS - 1);
  tmr_counter_enable(TMR6, TRUE);
}

static void scan_group_set(uint8_t group) {
  current_scan_group = group;
  for (uint8_t i = 0; i < ADC_NUM_SCAN_INPUTS; i++)
    adc_ordinary_channel_set(ADC1,
                             (adc_channel_select_type)scan_channels[group][i],
                             i + 1, ADC_NUM_SAMPLE_CYCLES);
}

static void scan_start(void) {
  scan_stop = false;
  scan_running = true;

  scan_group_set(0);
  current_mux_channel = 0;
  mux_select_write(0);

#if ADC_NUM_SCAN_GROUPS > 1
  power_write(0, true);
#elif ADC_NUM_POWER_GROUPS > 0
  for (uint32_t i = 0; i < ADC_NUM_POWER_GROUPS; i++) {
    if (i > 0) {
      // Delay between powering on each power group to limit the inrush current
      const uint32_t start = board_cycle_count();
      while (board_cycle_count() - start <
             (F_CPU / 1000000) * ADC_POWER_STAGGER_TIME)
        ;
    }
    power_write(i, true);
  }
#endif

  scan_delay(ADC_POWER_DELAY);
}

static void scan_next(void) {
  current_reading = (current_reading + 1) % ADC_NUM_READINGS;
  if (current_reading != 0) {
    // Read the same multiplexer input channel again without any delay
    scan_delay(0);
    return;
  }

  current_mux_channel = (current_mux_channel + 1) % ADC_NUM_MUX_CHANNELS;
  const bool group_done = (current_mux_channel == 0);

  if (group_done && current_scan_group == ADC_NUM_SCAN_GROUPS - 1) {
    scan_count++;
    // We only initialize all the ADC values when we have gone through all the
    // scan groups.
    adc_initialized = true;
  }

  if (scan_stop) {
    scan_running = false;
    return;
  }

  mux_select_write(current_mux_channel);

#if ADC_NUM_SCAN_GROUPS > 1
  if (group_done) {
    power_write(current_scan_group, false);
    scan_group_set((current_scan_group + 1) % ADC_NUM_SCAN_GROUPS);
    power_write(current_scan_group, true);
    scan_delay(ADC_POWER_DELAY);
    return;
  }
#endif

  scan_delay(ADC_MUX_DELAY);
}

void analog_init(void) {
  // Enable peripheral clocks
  crm_periph_clock_enable(CRM_ADC1_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_DMA1_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOC_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOD_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOF_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_TMR6_PERIPH_CLOCK, TRUE);

#if ADC_NUM_POWER_GROUPS > 0
  // Initialize the power pins
  for (uint32_t i = 0; i < ADC_NUM_POWER_GROUPS; i++) {
    // Keep the sensors powered off once the pin is configured as an output
    power_write(i, false);

    gpio_default_para_init(&gpio_init_struct);
    gpio_init_struct.gpio_pins = power_pins[i];
    gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
    gpio_init(power_ports[i], &gpio_init_struct);
  }
#endif

  // Initialize the ADC peripheral
  adc_reset(ADC1);
  adc_clock_div_set(ADC_DIV_8);
  adc_base_default_para_init(&adc_base_struct);
  adc_base_struct.sequence_mode = TRUE;
  adc_base_struct.repeat_mode = FALSE;
  adc_base_struct.data_align = ADC_RIGHT_ALIGNMENT;
  adc_base_struct.ordinary_channel_length = ADC_NUM_SCAN_INPUTS;
  adc_base_config(ADC1, &adc_base_struct);

  // Initialize the ADC input pins
  for (uint32_t i = 0; i < ADC_NUM_SCAN_GROUPS; i++) {
    for (uint32_t j = 0; j < ADC_NUM_SCAN_INPUTS; j++) {
      const uint8_t channel = scan_channels[i][j];

      gpio_default_para_init(&gpio_init_struct);
      gpio_init_struct.gpio_mode = GPIO_MODE_ANALOG;
      gpio_init_struct.gpio_pins = channel_pins[channel];
      gpio_init(channel_ports[channel], &gpio_init_struct);
    }
  }

#if ADC_NUM_MUX_SELECT_PINS > 0
  // Initialize the multiplexer select pins
  for (uint32_t i = 0; i < ADC_NUM_MUX_SELECT_PINS; i++) {
    gpio_default_para_init(&gpio_init_struct);
    gpio_init_struct.gpio_pins = mux_select_pins[i];
    gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
    gpio_init(mux_select_ports[i], &gpio_init_struct);
  }
#endif

  // Configure the ADC trigger source as software
  adc_ordinary_conversion_trigger_set(ADC1, ADC12_ORDINARY_TRIG_SOFTWARE, TRUE);

  // Initialize the DMA peripheral
  dma_reset(DMA1_CHANNEL1);
  dma_default_para_init(&dma_init_struct);
  dma_init_struct.buffer_size = ADC_NUM_SCAN_INPUTS;
  dma_init_struct.direction = DMA_DIR_PERIPHERAL_TO_MEMORY;
  dma_init_struct.memory_base_addr = (uint32_t)adc_buffer;
  dma_init_struct.memory_data_width = DMA_MEMORY_DATA_WIDTH_HALFWORD;
  dma_init_struct.memory_inc_enable = TRUE;
  dma_init_struct.peripheral_base_addr = (uint32_t)&ADC1->odt;
  dma_init_struct.peripheral_data_width = DMA_PERIPHERAL_DATA_WIDTH_HALFWORD;
  dma_init_struct.peripheral_inc_enable = FALSE;
  dma_init_struct.priority = DMA_PRIORITY_HIGH;
  dma_init_struct.loop_mode_enable = TRUE;
  dma_init(DMA1_CHANNEL1, &dma_init_struct);

  // Configure the DMA multiplexer to use ADC1
  dmamux_enable(DMA1, TRUE);
  dmamux_init(DMA1MUX_CHANNEL1, DMAMUX_DMAREQ_ID_ADC1);
  // Enable DMA transfer complete interrupt
  dma_interrupt_enable(DMA1_CHANNEL1, DMA_FDT_INT, TRUE);

  // Enable ADC DMA mode
  adc_dma_mode_enable(ADC1, TRUE);

  // Initialize the timer peripheral
  tmr_base_init(TMR6, 65535, F_CPU / (1000000 * ADC_TIMER_TICKS) - 1);
  // We clear overflow flag set by `tmr_base_init()` so that it does
  // not start a conversion before the ADC is ready.
  tmr_flag_clear(TMR6, TMR_OVF_FLAG);
  tmr_cnt_dir_set(TMR6, TMR_COUNT_UP);
  tmr_interrupt_enable(TMR6, TMR_OVF_INT, TRUE);

  // Enable interrupts
  nvic_irq_enable(ADC1_IRQn, 0, 0);
  nvic_irq_enable(DMA1_Channel1_IRQn, 0, 0);
  nvic_irq_enable(TMR6_GLOBAL_IRQn, 0, 0);

  // Enable the ADC peripheral
  adc_enable(ADC1, TRUE);

  // Calibrate the ADC
  adc_calibration_init(ADC1);
  while (adc_calibration_init_status_get(ADC1) == SET)
    ;
  adc_calibration_start(ADC1);
  while (adc_calibration_status_get(ADC1) == SET)
    ;

  // Enable DMA after ADC initialization
  dma_channel_enable(DMA1_CHANNEL1, TRUE);
  // Start the scan loop
  scan_start();

  // Wait for the ADC values to be initialized
  while (!adc_initialized)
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

//--------------------------------------------------------------------+
// Interrupt Handlers
//--------------------------------------------------------------------+

void DMA1_Channel1_IRQHandler(void) {
  if (dma_interrupt_flag_get(DMA1_FDT1_FLAG) == SET) {
    // Clear the DMA transfer complete flag
    dma_flag_clear(DMA1_FDT1_FLAG);

    for (uint32_t i = 0; i < ADC_NUM_SCAN_INPUTS; i++) {
      const uint16_t key =
          scan_matrix[current_scan_group][current_mux_channel][i];
      if (key) {
        adc_values[key - 1][current_reading] = adc_buffer[i];
        if (current_reading == ADC_NUM_READINGS - 1)
          adc_updated[key - 1] = true;
      }
    }

    scan_next();
  }
}

void TMR6_GLOBAL_IRQHandler(void) {
  if (tmr_interrupt_flag_get(TMR6, TMR_OVF_INT) == SET) {
    // Clear the timer overflow flag
    tmr_flag_clear(TMR6, TMR_OVF_INT);
    // Disable the timer to stop the delay
    tmr_counter_enable(TMR6, FALSE);
    // Start the next conversion
    adc_ordinary_software_trigger_enable(ADC1, TRUE);
  }
}
