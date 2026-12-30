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

// Get the peripheral and its clock from the peripheral number
#define SPI_CONCAT_(a, b, c) a##b##c
#define SPI_CONCAT(a, b, c) SPI_CONCAT_(a, b, c)
#define SPI_PERIPHERAL SPI_CONCAT(SPI, SPI_PERIPHERAL_NUM, )
#define SPI_PERIPHERAL_CLOCK_ENABLE                                            \
  SPI_CONCAT(__HAL_RCC_SPI, SPI_PERIPHERAL_NUM, _CLK_ENABLE)

// Maximum SPI clock frequency supported by the MCU in Hz
#define SPI_MCU_MAX_FREQUENCY (SPI_PERIPHERAL_NUM == 1 ? 45000000 : 22500000)

// GPIO ports for SCK, MISO, and MOSI
static GPIO_TypeDef *spi_ports[] = SPI_PORTS;

// GPIO pins for SCK, MISO, and MOSI
static const uint16_t spi_pins[] = SPI_PINS;

// Alternate function numbers for SCK, MISO, and MOSI
static const uint8_t spi_alternate_functions[] = SPI_ALTERNATE_FUNCTIONS;

/**
 * @brief Get the smallest SPI clock divider within the maximum frequency
 *
 * @return SPI clock divider
 */
static uint32_t spi_get_clock_div(void) {
  const uint32_t max_freq = M_MIN(SPI_MAX_FREQUENCY, SPI_MCU_MAX_FREQUENCY);
  // SPI1 is on APB2, and the others are on APB1.
  uint32_t freq = (SPI_PERIPHERAL_NUM == 1 ? HAL_RCC_GetPCLK2Freq()
                                           : HAL_RCC_GetPCLK1Freq()) /
                  2;
  uint32_t div = SPI_BAUDRATEPRESCALER_2;

  // Each divider is twice the previous one.
  while (freq > max_freq && div < SPI_BAUDRATEPRESCALER_256) {
    freq /= 2;
    div += SPI_BAUDRATEPRESCALER_4;
  }

  return div;
}

void spi_driver_init(void) {
  GPIO_InitTypeDef gpio_init = {0};
  SPI_HandleTypeDef spi_handle = {0};

  // Enable peripheral clocks
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  SPI_PERIPHERAL_CLOCK_ENABLE();

  // Initialize the chip select pin. We set it high first so that the chip is
  // not selected when the pin becomes an output.
  spi_select(false);
  gpio_init.Pin = SPI_CS_PIN;
  gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
  gpio_init.Pull = GPIO_NOPULL;
  gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(SPI_CS_PORT, &gpio_init);

  // Initialize the SPI peripheral in mode 3
  spi_handle.Instance = SPI_PERIPHERAL;
  spi_handle.Init.Mode = SPI_MODE_MASTER;
  spi_handle.Init.Direction = SPI_DIRECTION_2LINES;
  spi_handle.Init.DataSize = SPI_DATASIZE_8BIT;
  spi_handle.Init.CLKPolarity = SPI_POLARITY_HIGH;
  spi_handle.Init.CLKPhase = SPI_PHASE_2EDGE;
  spi_handle.Init.NSS = SPI_NSS_SOFT;
  spi_handle.Init.BaudRatePrescaler = spi_get_clock_div();
  spi_handle.Init.FirstBit = SPI_FIRSTBIT_MSB;
  spi_handle.Init.TIMode = SPI_TIMODE_DISABLE;
  spi_handle.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  if (HAL_SPI_Init(&spi_handle) != HAL_OK)
    board_error_handler();
  __HAL_SPI_ENABLE(&spi_handle);

  // Initialize the SPI pins. MISO is pulled up so that we read 0xFF if there is
  // no chip.
  gpio_init.Mode = GPIO_MODE_AF_PP;
  gpio_init.Pull = GPIO_PULLUP;
  for (uint32_t i = 0; i < M_ARRAY_SIZE(spi_pins); i++) {
    gpio_init.Pin = spi_pins[i];
    gpio_init.Alternate = spi_alternate_functions[i];
    HAL_GPIO_Init(spi_ports[i], &gpio_init);
  }
}

void spi_select(bool selected) {
  HAL_GPIO_WritePin(SPI_CS_PORT, SPI_CS_PIN,
                    selected ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

void spi_transfer(const uint8_t *tx, uint8_t *rx, uint32_t len) {
  // We do not use `HAL_SPI_Receive()` since it does not send 0xFF.
  for (uint32_t i = 0; i < len; i++) {
    SPI_PERIPHERAL->DR = tx != NULL ? tx[i] : 0xFF;
    while (!(SPI_PERIPHERAL->SR & SPI_SR_RXNE))
      ;
    const uint8_t data = (uint8_t)SPI_PERIPHERAL->DR;
    if (rx != NULL)
      rx[i] = data;
  }

  while (SPI_PERIPHERAL->SR & SPI_SR_BSY)
    ;
}
