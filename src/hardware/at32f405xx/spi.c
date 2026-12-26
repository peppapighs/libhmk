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

// Get the peripheral and its clock from the peripheral number
#define SPI_CONCAT_(a, b, c) a##b##c
#define SPI_CONCAT(a, b, c) SPI_CONCAT_(a, b, c)
#define SPI_PERIPHERAL SPI_CONCAT(SPI, SPI_PERIPHERAL_NUM, )
#define SPI_PERIPHERAL_CLOCK                                                   \
  SPI_CONCAT(CRM_SPI, SPI_PERIPHERAL_NUM, _PERIPH_CLOCK)

// Maximum SPI clock frequency supported by the MCU in Hz
#define SPI_MCU_MAX_FREQUENCY 36000000

// GPIO ports for SCK, MISO, and MOSI
static gpio_type *spi_ports[] = SPI_PORTS;

// GPIO pins for SCK, MISO, and MOSI
static const uint16_t spi_pins[] = SPI_PINS;

// Alternate function numbers for SCK, MISO, and MOSI
static const uint8_t spi_alternate_functions[] = SPI_ALTERNATE_FUNCTIONS;

/**
 * @brief Get the smallest SPI clock divider within the maximum frequency
 *
 * @return SPI clock divider
 */
static spi_mclk_freq_div_type spi_get_clock_div(void) {
  const uint32_t max_freq = M_MIN(SPI_MAX_FREQUENCY, SPI_MCU_MAX_FREQUENCY);
  crm_clocks_freq_type clocks;

  crm_clocks_freq_get(&clocks);
  // SPI1 is on APB2, and the others are on APB1.
  uint32_t freq =
      (SPI_PERIPHERAL_NUM == 1 ? clocks.apb2_freq : clocks.apb1_freq) / 2;
  uint32_t div = SPI_MCLK_DIV_2;

  // Each divider is twice the previous one.
  while (freq > max_freq && div < SPI_MCLK_DIV_1024) {
    freq /= 2;
    div++;
  }

  return (spi_mclk_freq_div_type)div;
}

void spi_driver_init(void) {
  gpio_init_type gpio_init_struct;
  spi_init_type spi_init_struct;

  // Enable peripheral clocks
  crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOC_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOD_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(CRM_GPIOF_PERIPH_CLOCK, TRUE);
  crm_periph_clock_enable(SPI_PERIPHERAL_CLOCK, TRUE);

  // Initialize the chip select pin. We set it high first so that the chip is
  // not selected when the pin becomes an output.
  spi_select(false);
  gpio_default_para_init(&gpio_init_struct);
  gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
  gpio_init_struct.gpio_pins = SPI_CS_PIN;
  gpio_init(SPI_CS_PORT, &gpio_init_struct);

  // Initialize the SPI peripheral in mode 3
  spi_default_para_init(&spi_init_struct);
  spi_init_struct.transmission_mode = SPI_TRANSMIT_FULL_DUPLEX;
  spi_init_struct.master_slave_mode = SPI_MODE_MASTER;
  spi_init_struct.mclk_freq_division = spi_get_clock_div();
  spi_init_struct.first_bit_transmission = SPI_FIRST_BIT_MSB;
  spi_init_struct.frame_bit_num = SPI_FRAME_8BIT;
  spi_init_struct.clock_polarity = SPI_CLOCK_POLARITY_HIGH;
  spi_init_struct.clock_phase = SPI_CLOCK_PHASE_2EDGE;
  spi_init_struct.cs_mode_selection = SPI_CS_SOFTWARE_MODE;
  spi_init(SPI_PERIPHERAL, &spi_init_struct);
  spi_enable(SPI_PERIPHERAL, TRUE);

  // Initialize the SPI pins. MISO is pulled up so that we read 0xFF if there is
  // no chip.
  gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
  gpio_init_struct.gpio_pull = GPIO_PULL_UP;
  gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
  for (uint32_t i = 0; i < M_ARRAY_SIZE(spi_pins); i++) {
    gpio_pin_mux_config(
        spi_ports[i], (gpio_pins_source_type)__builtin_ctz(spi_pins[i]),
        (gpio_mux_sel_type)spi_alternate_functions[i]);
    gpio_init_struct.gpio_pins = spi_pins[i];
    gpio_init(spi_ports[i], &gpio_init_struct);
  }
}

void spi_select(bool selected) {
  gpio_bits_write(SPI_CS_PORT, SPI_CS_PIN, (confirm_state)!selected);
}

void spi_transfer(const uint8_t *tx, uint8_t *rx, uint32_t len) {
  for (uint32_t i = 0; i < len; i++) {
    spi_i2s_data_transmit(SPI_PERIPHERAL, tx != NULL ? tx[i] : 0xFF);
    while (spi_i2s_flag_get(SPI_PERIPHERAL, SPI_I2S_RDBF_FLAG) == RESET)
      ;
    const uint8_t data = (uint8_t)spi_i2s_data_receive(SPI_PERIPHERAL);
    if (rx != NULL)
      rx[i] = data;
  }

  while (spi_i2s_flag_get(SPI_PERIPHERAL, SPI_I2S_BF_FLAG) != RESET)
    ;
}
