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

// Size of an SPI flash page in bytes
#define SPI_FLASH_PAGE_SIZE 256
// Maximum time in milliseconds to wait for the SPI flash. It must be longer
// than the maximum time to erase a sector.
#define SPI_FLASH_TIMEOUT 500

// SPI flash commands
enum {
  SPI_FLASH_CMD_PAGE_PROGRAM = 0x02,
  SPI_FLASH_CMD_READ = 0x03,
  SPI_FLASH_CMD_READ_STATUS = 0x05,
  SPI_FLASH_CMD_WRITE_ENABLE = 0x06,
  SPI_FLASH_CMD_SECTOR_ERASE = 0x20,
  SPI_FLASH_CMD_READ_JEDEC_ID = 0x9F,
};

// Write in progress bit in the status register
#define SPI_FLASH_STATUS_WIP M_BIT(0)

// JEDEC IDs of the supported SPI flash chips
static const uint32_t spi_flash_jedec_ids[] = SPI_FLASH_JEDEC_IDS;

// Set to false if the SPI flash is not supported or does not respond
static bool spi_flash_available;

static bool spi_flash_check_jedec_id(void) {
  const uint8_t cmd = SPI_FLASH_CMD_READ_JEDEC_ID;
  uint8_t buf[3];

  spi_select(true);
  spi_transfer(&cmd, NULL, 1);
  spi_transfer(NULL, buf, sizeof(buf));
  spi_select(false);

  const uint32_t id =
      ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | buf[2];
  for (uint32_t i = 0; i < M_ARRAY_SIZE(spi_flash_jedec_ids); i++) {
    if (id == spi_flash_jedec_ids[i])
      return true;
  }

  return false;
}

static bool spi_flash_wait(void) {
  const uint32_t start = timer_read();

  while (spi_flash_available && flash_busy()) {
    if (timer_elapsed(start) > SPI_FLASH_TIMEOUT)
      spi_flash_available = false;
  }

  return spi_flash_available;
}

static void spi_flash_write_enable(void) {
  const uint8_t cmd = SPI_FLASH_CMD_WRITE_ENABLE;

  spi_select(true);
  spi_transfer(&cmd, NULL, 1);
  spi_select(false);
}

/**
 * @brief Send a command with an address
 *
 * The chip is still selected after calling this function.
 *
 * @param cmd Command to send
 * @param addr Address to send
 *
 * @return None
 */
static void spi_flash_send_command(uint8_t cmd, uint32_t addr) {
  const uint8_t buf[] = {cmd, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8),
                         (uint8_t)addr};

  spi_select(true);
  spi_transfer(buf, NULL, sizeof(buf));
}

void flash_init(void) {
  spi_driver_init();

  // The SPI flash does not respond if it is not ready after power-on, or if it
  // is still erasing after a reboot.
  const uint32_t start = timer_read();
  do {
    spi_flash_available = spi_flash_check_jedec_id();
  } while (!spi_flash_available && timer_elapsed(start) <= SPI_FLASH_TIMEOUT);
}

bool flash_busy(void) {
  const uint8_t cmd = SPI_FLASH_CMD_READ_STATUS;
  uint8_t status;

  spi_select(true);
  spi_transfer(&cmd, NULL, 1);
  spi_transfer(NULL, &status, 1);
  spi_select(false);

  return status & SPI_FLASH_STATUS_WIP;
}

bool flash_erase(uint32_t sector) {
  if (sector >= FLASH_NUM_SECTORS || !spi_flash_wait())
    return false;

  spi_flash_write_enable();
  spi_flash_send_command(SPI_FLASH_CMD_SECTOR_ERASE,
                         sector * FLASH_SECTOR_SIZE);
  spi_select(false);

  return true;
}

bool flash_read(uint32_t addr, void *buf, uint32_t len) {
  if (addr + len * 4 > FLASH_SIZE || !spi_flash_wait())
    return false;

  spi_flash_send_command(SPI_FLASH_CMD_READ, addr);
  spi_transfer(NULL, buf, len * 4);
  spi_select(false);

  return true;
}

bool flash_write(uint32_t addr, const void *buf, uint32_t len) {
  if (addr + len * 4 > FLASH_SIZE)
    return false;

  const uint8_t *buf8 = buf;
  uint32_t remaining = len * 4;

  while (remaining > 0) {
    // A write must not cross a page boundary
    const uint32_t write_len =
        M_MIN(remaining, SPI_FLASH_PAGE_SIZE - addr % SPI_FLASH_PAGE_SIZE);

    if (!spi_flash_wait())
      return false;

    spi_flash_write_enable();
    spi_flash_send_command(SPI_FLASH_CMD_PAGE_PROGRAM, addr);
    spi_transfer(buf8, NULL, write_len);
    spi_select(false);

    addr += write_len;
    buf8 += write_len;
    remaining -= write_len;
  }

  return true;
}
