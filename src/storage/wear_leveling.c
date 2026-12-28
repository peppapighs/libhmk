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

#include "storage/wear_leveling.h"

#include "hardware/crc32.h"
#include "hardware/hardware.h"
#include "lib/macros.h"

typedef enum {
  WL_STATUS_FAILED = 0,
  WL_STATUS_OK,
  // Same as WL_STATUS_OK, but the backing store was consolidated while
  // performing the operation
  WL_STATUS_CONSOLIDATED,
} wear_leveling_status_t;

// Reserve 4 bytes of CRC32 checksum for the consolidated data
#define WL_CRC_ADDR WL_VIRTUAL_SIZE
#if defined(WL_DUAL_BANK)
// Reserve 4 bytes for the generation of the bank
#define WL_GENERATION_ADDR (WL_CRC_ADDR + 4)
// The write log starts after the generation.
#define WL_LOG_START_ADDR (WL_GENERATION_ADDR + 4)
#else
// The write log starts after the CRC32 checksum.
#define WL_LOG_START_ADDR (WL_CRC_ADDR + 4)
#endif

_Static_assert(WL_LOG_START_ADDR + WL_LOG_ENTRY_SIZE <= WL_BACKING_STORE_SIZE,
               "WL_WRITE_LOG_SIZE must fit at least one entry.");

uint8_t wl_cache[WL_VIRTUAL_SIZE];

// Current bank. Always zero if `WL_DUAL_BANK` is not defined.
static uint32_t current_bank;
// Generation of the current bank. The latest bank has the higher generation.
// Always zero if `WL_DUAL_BANK` is not defined.
static uint32_t current_generation;
static uint32_t base_address;
static uint32_t write_address;
// Number of sectors erased for the next consolidation
static uint32_t num_erased_sectors;
// Set to false if we can only update the cache
static bool backing_store_available;

static void wear_leveling_set_bank(uint32_t bank) {
  current_bank = bank;
  base_address = WL_BASE_ADDRESS + bank * WL_BANK_SIZE;
}

/**
 * @brief Erase the next sector for the next consolidation
 *
 * @return true if the erase was successful, false otherwise
 */
static bool wear_leveling_flash_erase_next(void) {
#if defined(WL_DUAL_BANK)
  const uint32_t bank = current_bank ^ 1;
#else
  const uint32_t bank = current_bank;
#endif

  if (!flash_erase(WL_BASE_SECTOR + bank * WL_BANK_NUM_SECTORS +
                   num_erased_sectors))
    return false;
  num_erased_sectors++;

  return true;
}

__attribute__((always_inline)) static inline bool
wear_leveling_flash_read(uint32_t addr, void *buf, uint32_t len) {
  return flash_read(base_address + addr, buf, len);
}

__attribute__((always_inline)) static inline bool
wear_leveling_flash_write(uint32_t addr, const void *buf, uint32_t len) {
  return flash_write(base_address + addr, buf, len);
}

static void wear_leveling_clear_cache(void) {
  // Fill the cache with flash empty values
  uint32_t *wl_cache32 = (uint32_t *)wl_cache;
  for (uint32_t i = 0; i < WL_VIRTUAL_SIZE / 4; i++)
    wl_cache32[i] = FLASH_EMPTY_VAL;
  // Move to the start of the write log
  write_address = WL_LOG_START_ADDR;
}

/**
 * @brief Update the cache with the consolidated data
 *
 * This function clears the cache if the consolidated data is corrupted.
 *
 * @return Wear leveling status
 */
static wear_leveling_status_t wear_leveling_read_bank(void) {
  wear_leveling_status_t status = WL_STATUS_OK;

  // Read the consolidated data from flash
  if (!wear_leveling_flash_read(0, wl_cache, WL_VIRTUAL_SIZE / 4))
    status = WL_STATUS_FAILED;

  if (status != WL_STATUS_FAILED) {
    // Check the CRC32 checksum
    const uint32_t expected =
        crc32_compute(wl_cache, WL_VIRTUAL_SIZE, current_generation);
    uint32_t actual;

    if (!wear_leveling_flash_read(WL_CRC_ADDR, &actual, 1) ||
        actual != expected)
      status = WL_STATUS_FAILED;
  }

  if (status == WL_STATUS_FAILED)
    // Clear the cache if the consolidated data is corrupted
    wear_leveling_clear_cache();

  return status;
}

/**
 * @brief Update the cache with the latest consolidated data that is valid
 *
 * @return Wear leveling status
 */
static wear_leveling_status_t wear_leveling_read_consolidated(void) {
#if defined(WL_DUAL_BANK)
  uint32_t generations[2];

  for (uint32_t i = 0; i < M_ARRAY_SIZE(generations); i++) {
    wear_leveling_set_bank(i);
    if (!wear_leveling_flash_read(WL_GENERATION_ADDR, &generations[i], 1))
      return WL_STATUS_FAILED;
  }

  // Try the latest bank first. The current bank is the second one here.
  if (generations[0] > generations[1])
    wear_leveling_set_bank(0);
  current_generation = generations[current_bank];
  if (wear_leveling_read_bank() != WL_STATUS_FAILED)
    return WL_STATUS_OK;

  wear_leveling_set_bank(current_bank ^ 1);
  current_generation = generations[current_bank];
#else
  wear_leveling_set_bank(0);
#endif

  return wear_leveling_read_bank();
}

/**
 * @brief Consolidate the cache with the flash memory
 *
 * This function writes the cache to flash and updates the CRC32 checksum. The
 * current bank must be erased before calling this function.
 *
 * @return Wear leveling status
 */
static wear_leveling_status_t wear_leveling_write_consolidated(void) {
  wear_leveling_status_t status = WL_STATUS_CONSOLIDATED;

  // Write the cache to flash
  if (!wear_leveling_flash_write(0, wl_cache, WL_VIRTUAL_SIZE / 4))
    status = WL_STATUS_FAILED;

#if defined(WL_DUAL_BANK)
  if (!wear_leveling_flash_write(WL_GENERATION_ADDR, &current_generation, 1))
    status = WL_STATUS_FAILED;
#endif

  if (status != WL_STATUS_FAILED) {
    // Write the CRC32 checksum. The bank becomes valid after this.
    const uint32_t checksum =
        crc32_compute(wl_cache, WL_VIRTUAL_SIZE, current_generation);

    if (!wear_leveling_flash_write(WL_CRC_ADDR, &checksum, 1))
      status = WL_STATUS_FAILED;
  }

  return status;
}

/**
 * @brief Write the cache to the consolidated data, and clear the write log
 *
 * If `WL_DUAL_BANK` is not defined, the only bank is erased first. The virtual
 * storage may be lost or corrupted if the power is lost before this function
 * returns.
 *
 * @return Wear leveling status
 */
static wear_leveling_status_t wear_leveling_consolidate_force(void) {
  wear_leveling_status_t status = WL_STATUS_FAILED;

  // Erase the remaining sectors
  while (num_erased_sectors < WL_BANK_NUM_SECTORS) {
    if (!wear_leveling_flash_erase_next())
      break;
  }

  if (num_erased_sectors == WL_BANK_NUM_SECTORS) {
#if defined(WL_DUAL_BANK)
    wear_leveling_set_bank(current_bank ^ 1);
    current_generation++;
#endif
    status = wear_leveling_write_consolidated();
  }
  write_address = WL_LOG_START_ADDR;
  num_erased_sectors = 0;
  backing_store_available = status != WL_STATUS_FAILED;

  return status;
}

static wear_leveling_status_t wear_leveling_consolidate_if_needed(void) {
  if (write_address >= WL_BACKING_STORE_SIZE)
    // Consolidate the cache if the write log is full
    return wear_leveling_consolidate_force();

  return WL_STATUS_OK;
}

/**
 * @brief Get the number of words in the write log for a write
 *
 * @param len Length of the data in bytes
 *
 * @return Number of words
 */
static uint32_t wear_leveling_num_words(uint32_t len) {
  // Only the last entry can have less than `WL_MAX_BYTES_PER_ENTRY` bytes.
  const uint32_t last_len = len % WL_MAX_BYTES_PER_ENTRY;

  return len / WL_MAX_BYTES_PER_ENTRY * 2 + (last_len > 0) +
         (last_len > WL_FIRST_WORD_BYTES);
}

/**
 * @brief Check whether the last write was interrupted
 *
 * The first word of a write is written last, so an interrupted write should
 * have an empty word followed by some data.
 *
 * @param addr Address of the first empty word in the write log
 *
 * @return true if the last write was interrupted, false otherwise
 */
static bool wear_leveling_is_write_interrupted(uint32_t addr) {
  // Only the data in the second word of an entry can be an empty word, so it is
  // enough to check up to the end of the second entry.
  for (uint32_t i = 0; i < 3; i++) {
    uint32_t value;

    addr += 4;
    if (addr >= WL_BACKING_STORE_SIZE)
      return false;
    if (!wear_leveling_flash_read(addr, &value, 1) || value != FLASH_EMPTY_VAL)
      return true;
  }

  return false;
}

/**
 * @brief Replay the write log
 *
 * This function replays the write log to update the cache with the latest
 * changes. The cache must be consolidated before calling this function.
 *
 * If we cannot append to the write log anymore, it is treated as full, so that
 * the next write consolidates the cache.
 *
 * @return Wear leveling status
 */
static wear_leveling_status_t wear_leveling_replay_log(void) {
  wear_leveling_status_t status = WL_STATUS_OK;
  uint32_t addr = WL_LOG_START_ADDR;

  while (addr < WL_BACKING_STORE_SIZE) {
    uint32_t value;

    if (!wear_leveling_flash_read(addr, &value, 1)) {
      status = WL_STATUS_FAILED;
      break;
    }
    if (value == FLASH_EMPTY_VAL) {
      // No more entries in the write log
      if (wear_leveling_is_write_interrupted(addr))
        status = WL_STATUS_FAILED;
      break;
    }
    addr += 4;

    wl_log_entry_t entry;
    entry.raw[0] = value;

    if (entry.fields.len == 0 || entry.fields.len > WL_MAX_BYTES_PER_ENTRY ||
        entry.fields.addr + entry.fields.len > WL_VIRTUAL_SIZE) {
      // The entry is invalid
      status = WL_STATUS_FAILED;
      break;
    }

    if (entry.fields.len > WL_FIRST_WORD_BYTES) {
      // More data in the second word
      if (!wear_leveling_flash_read(addr, &entry.raw[1], 1)) {
        status = WL_STATUS_FAILED;
        break;
      }
      addr += 4;
    }

    // Update the cache with the entry
    memcpy(wl_cache + entry.fields.addr, entry.fields.data, entry.fields.len);
  }

  // If the replay failed, we stick with the current cache
  write_address = status == WL_STATUS_FAILED ? WL_BACKING_STORE_SIZE : addr;

  return status;
}

/**
 * @brief Handle a failed flash write to the write log
 *
 * @return Wear leveling status
 */
static wear_leveling_status_t wear_leveling_handle_write_failure(void) {
#if defined(WL_DUAL_BANK)
  // The current bank stays valid until the other bank is consolidated.
  return wear_leveling_consolidate_force();
#else
  // Consolidating the cache would erase the only bank. We keep the settings in
  // it instead, and stop using the flash until the next reboot.
  backing_store_available = false;

  return WL_STATUS_FAILED;
#endif
}

static wear_leveling_status_t
wear_leveling_write_raw(uint32_t addr, const void *buf, uint32_t len) {
  const uint8_t *buf8 = buf;

  if (write_address + wear_leveling_num_words(len) * 4 > WL_BACKING_STORE_SIZE)
    // A write must not be split at the end of the write log. The changes have
    // been applied to the cache so no need to continue the write operation.
    return wear_leveling_consolidate_force();

  const uint32_t first_address = write_address;
  uint32_t first_word = FLASH_EMPTY_VAL;

  while (len > 0) {
    const uint32_t write_len = M_MIN(len, WL_MAX_BYTES_PER_ENTRY);
    wl_log_entry_t entry = {0};

    entry.fields.addr = addr;
    entry.fields.len = write_len;
    memcpy(entry.fields.data, buf8, write_len);

    const uint32_t num_words = wear_leveling_num_words(write_len);
    uint32_t start = 0;

    if (write_address == first_address) {
      // Skip the first word of the write
      first_word = entry.raw[0];
      start = 1;
    }

    // Append the entry to the write log
    if (start < num_words &&
        !wear_leveling_flash_write(write_address + start * 4, &entry.raw[start],
                                   num_words - start))
      return wear_leveling_handle_write_failure();
    write_address += num_words * 4;

    addr += write_len;
    buf8 += write_len;
    len -= write_len;
  }

  // Write the first word at the very last step, so that the entries only become
  // valid after this.
  if (!wear_leveling_flash_write(first_address, &first_word, 1))
    return wear_leveling_handle_write_failure();

  return WL_STATUS_OK;
}

void wear_leveling_init(void) {
  wear_leveling_clear_cache();

  // If any of the operations below fails, the keyboard still works, but the
  // changes are lost after a reboot.
  if (wear_leveling_read_consolidated() != WL_STATUS_FAILED) {
    backing_store_available = true;
    wear_leveling_replay_log();
  } else {
    // If the consolidated data is corrupted, we clear the virtual storage
    wear_leveling_erase();
  }
}

void wear_leveling_task(void) {
#if defined(WL_DUAL_BANK)
  // We only erase the other bank when half of the write log is used, so that we
  // can still use it if the current bank is corrupted.
  if (backing_store_available &&
      write_address >= WL_LOG_START_ADDR + WL_WRITE_LOG_SIZE / 2 &&
      num_erased_sectors < WL_BANK_NUM_SECTORS && !flash_busy())
    wear_leveling_flash_erase_next();
#endif
}

bool wear_leveling_erase(void) {
  wear_leveling_clear_cache();

  return wear_leveling_consolidate_force() != WL_STATUS_FAILED;
}

bool wear_leveling_read(uint32_t addr, void *buf, uint32_t len) {
  if (addr + len > WL_VIRTUAL_SIZE)
    return false;

  memcpy(buf, wl_cache + addr, len);

  return true;
}

bool wear_leveling_write(uint32_t addr, const void *buf, uint32_t len) {
  if (addr + len > WL_VIRTUAL_SIZE)
    return false;

  const uint8_t *buf8 = buf;

  // Trim the start and end of the buffer
  while (len > 0 && *buf8 == wl_cache[addr]) {
    buf8++;
    addr++;
    len--;
  }
  while (len > 0 && buf8[len - 1] == wl_cache[addr + len - 1])
    len--;

  if (len == 0)
    // No need to write anything
    return true;

  // Update the cache first so if the cache is consolidated, we don't need to
  // continue the write operation
  memcpy(wl_cache + addr, buf8, len);

  if (!backing_store_available)
    return false;

  wear_leveling_status_t status = wear_leveling_write_raw(addr, buf8, len);
  if (status == WL_STATUS_OK)
    status = wear_leveling_consolidate_if_needed();

  return status != WL_STATUS_FAILED;
}
