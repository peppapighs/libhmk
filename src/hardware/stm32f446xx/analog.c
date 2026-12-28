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

#include "lib/macros.h"
#include "stm32f4xx_hal.h"

#if ADC_NUM_POWER_GROUPS > 0
#error "Sensor power groups are not supported"
#endif

// GPIO ports for each ADC channel
static GPIO_TypeDef *channel_ports[] = ADC_CHANNEL_PORTS;

_Static_assert(M_ARRAY_SIZE(channel_ports) == ADC_NUM_CHANNELS,
               "Invalid number of ADC channels");

// GPIO pins for each ADC channel
static const uint16_t channel_pins[] = ADC_CHANNEL_PINS;

_Static_assert(M_ARRAY_SIZE(channel_pins) == ADC_NUM_CHANNELS,
               "Invalid number of ADC channels");

#if ADC_NUM_MUX_SELECT_PINS > 0
// GPIO ports for each multiplexer select pin
static GPIO_TypeDef *mux_select_ports[] = ADC_MUX_SELECT_PORTS;

_Static_assert(M_ARRAY_SIZE(mux_select_ports) == ADC_NUM_MUX_SELECT_PINS,
               "Invalid number of multiplexer select pins");

// GPIO pins for each multiplexer select pin
static const uint16_t mux_select_pins[] = ADC_MUX_SELECT_PINS;

_Static_assert(M_ARRAY_SIZE(mux_select_pins) == ADC_NUM_MUX_SELECT_PINS,
               "Invalid number of multiplexer select pins");

_Static_assert((F_CPU / 1000000) * ADC_SAMPLE_DELAY < 65536,
               "ADC_SAMPLE_DELAY exceeds maximum timer period");
#endif

// ADC channels in each scan group. There is only one scan group since power
// groups are not supported.
static const uint8_t scan_channels[][ADC_NUM_SCAN_INPUTS] = ADC_SCAN_CHANNELS;

_Static_assert(M_ARRAY_SIZE(scan_channels) == 1,
               "Invalid number of ADC scan groups");

// Matrix containing the key index for each scan group, each multiplexer input
// channel, and each ADC channel in the scan group. If the value is zero, the
// corresponding key is not connected.
static const uint16_t scan_matrix[][ADC_NUM_MUX_CHANNELS][ADC_NUM_SCAN_INPUTS] =
    ADC_SCAN_MATRIX;

_Static_assert(M_ARRAY_SIZE(scan_matrix) == 1,
               "Invalid number of ADC scan groups");

static ADC_HandleTypeDef adc_handle;
static DMA_HandleTypeDef dma_handle;
#if ADC_NUM_MUX_SELECT_PINS > 0
// We only need a timer to delay the multiplexer outputs
static TIM_HandleTypeDef tim_handle;
#endif

// Set to true when `adc_values` is filled for the first time
static volatile bool adc_initialized = false;
// Buffer for DMA transfer
__attribute__((
    aligned(8))) static volatile uint16_t adc_buffer[ADC_NUM_SCAN_INPUTS];
// ADC values for each key and each reading
static volatile uint16_t adc_values[NUM_KEYS][ADC_NUM_READINGS];
// Set to true when all the readings of each key are updated
static volatile bool adc_updated[NUM_KEYS];

// Current multiplexer input channel. Always zero if there are no multiplexers.
static uint8_t current_mux_channel = 0;
// Current reading index of the multiplexer input channel
static uint8_t current_reading = 0;

static void conversion_start(void) {
  HAL_ADC_Start_DMA(&adc_handle, (uint32_t *)adc_buffer, ADC_NUM_SCAN_INPUTS);
}

static void scan_next(void) {
  current_reading = (current_reading + 1) % ADC_NUM_READINGS;
  if (current_reading != 0) {
    // Read the same multiplexer input channel again without any delay
    conversion_start();
    return;
  }

  current_mux_channel = (current_mux_channel + 1) % ADC_NUM_MUX_CHANNELS;
  // We initialize all the ADC values when we have gone through all the
  // multiplexer input channels.
  adc_initialized |= (current_mux_channel == 0);

#if ADC_NUM_MUX_SELECT_PINS > 0
  // Set the multiplexer select pins
  for (uint32_t i = 0; i < ADC_NUM_MUX_SELECT_PINS; i++)
    HAL_GPIO_WritePin(mux_select_ports[i], mux_select_pins[i],
                      (current_mux_channel >> i) & 1);
#endif

#if ADC_NUM_MUX_SELECT_PINS > 0 && ADC_SAMPLE_DELAY > 0
  // Delay to allow the multiplexer outputs to settle
  HAL_TIM_Base_Start_IT(&tim_handle);
#else
  // Immediately start the next conversion
  conversion_start();
#endif
}

void analog_init(void) {
  ADC_ChannelConfTypeDef channel_config = {0};

  // Enable peripheral clocks
  __HAL_RCC_ADC1_CLK_ENABLE();
  __HAL_RCC_DMA2_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
#if ADC_NUM_MUX_SELECT_PINS > 0
  __HAL_RCC_TIM10_CLK_ENABLE();
#endif

  // Initialize the ADC peripheral
  adc_handle.Instance = ADC1;
  adc_handle.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  adc_handle.Init.Resolution = ADC_RESOLUTION_HAL;
  adc_handle.Init.ScanConvMode = ENABLE;
  adc_handle.Init.ContinuousConvMode = DISABLE;
  adc_handle.Init.DiscontinuousConvMode = DISABLE;
  adc_handle.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  adc_handle.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  adc_handle.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  adc_handle.Init.NbrOfConversion = ADC_NUM_SCAN_INPUTS;
  adc_handle.Init.DMAContinuousRequests = DISABLE;
  adc_handle.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  if (HAL_ADC_Init(&adc_handle) != HAL_OK)
    board_error_handler();

  // Initialize the ADC input channels
  for (uint32_t i = 0; i < ADC_NUM_SCAN_INPUTS; i++) {
    GPIO_InitTypeDef gpio_init = {0};
    const uint8_t channel = scan_channels[0][i];

    channel_config.Channel = channel;
    channel_config.Rank = i + 1;
    channel_config.SamplingTime = ADC_NUM_SAMPLE_CYCLES;
    if (HAL_ADC_ConfigChannel(&adc_handle, &channel_config) != HAL_OK)
      board_error_handler();

    gpio_init.Pin = channel_pins[channel];
    gpio_init.Mode = GPIO_MODE_ANALOG;
    gpio_init.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(channel_ports[channel], &gpio_init);
  }

#if ADC_NUM_MUX_SELECT_PINS > 0
  // Initialize multiplexer select pins
  for (uint32_t i = 0; i < ADC_NUM_MUX_SELECT_PINS; i++) {
    GPIO_InitTypeDef gpio_init = {0};

    gpio_init.Pin = mux_select_pins[i];
    gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(mux_select_ports[i], &gpio_init);

    HAL_GPIO_WritePin(mux_select_ports[i], mux_select_pins[i], GPIO_PIN_RESET);
  }
#endif

  // Initialize the DMA peripheral
  dma_handle.Instance = DMA2_Stream0;
  dma_handle.Init.Channel = DMA_CHANNEL_0;
  dma_handle.Init.Direction = DMA_PERIPH_TO_MEMORY;
  dma_handle.Init.PeriphInc = DMA_PINC_DISABLE;
  dma_handle.Init.MemInc = DMA_MINC_ENABLE;
  dma_handle.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
  dma_handle.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
  dma_handle.Init.Mode = DMA_CIRCULAR;
  dma_handle.Init.Priority = DMA_PRIORITY_HIGH;
  dma_handle.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  if (HAL_DMA_Init(&dma_handle) != HAL_OK)
    board_error_handler();

  __HAL_LINKDMA(&adc_handle, DMA_Handle, dma_handle);

#if ADC_NUM_MUX_SELECT_PINS > 0 && ADC_SAMPLE_DELAY > 0
  // Initialize the timer peripheral
  tim_handle.Instance = TIM10;
  tim_handle.Init.Prescaler = 0;
  tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
  tim_handle.Init.Period = (F_CPU / 1000000) * ADC_SAMPLE_DELAY - 1;
  tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  tim_handle.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&tim_handle) != HAL_OK)
    board_error_handler();
#endif

  // Enable interrupts
  HAL_NVIC_EnableIRQ(ADC_IRQn);
  HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);
#if ADC_NUM_MUX_SELECT_PINS > 0
  HAL_NVIC_EnableIRQ(TIM1_UP_TIM10_IRQn);
#endif

  // Start the conversion loop
  conversion_start();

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

//--------------------------------------------------------------------+
// Interrupt Handlers
//--------------------------------------------------------------------+

void ADC_IRQHandler(void) { HAL_ADC_IRQHandler(&adc_handle); }

void DMA2_Stream0_IRQHandler(void) { HAL_DMA_IRQHandler(&dma_handle); }

#if ADC_NUM_MUX_SELECT_PINS > 0
void TIM1_UP_TIM10_IRQHandler(void) { HAL_TIM_IRQHandler(&tim_handle); }
#endif

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc) {
  if (hadc == &adc_handle) {
    for (uint32_t i = 0; i < ADC_NUM_SCAN_INPUTS; i++) {
      const uint16_t key = scan_matrix[0][current_mux_channel][i];
      if (key) {
        adc_values[key - 1][current_reading] = adc_buffer[i];
        if (current_reading == ADC_NUM_READINGS - 1)
          adc_updated[key - 1] = true;
      }
    }

    scan_next();
  }
}

#if ADC_NUM_MUX_SELECT_PINS > 0
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
  if (htim == &tim_handle) {
    // Stop the timer to prevent this callback from being called again while the
    // ADC is still converting
    HAL_TIM_Base_Stop_IT(&tim_handle);
    // Start the next conversion
    conversion_start();
  }
}
#endif
