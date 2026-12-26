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

#include "commands/commands.h"
#include "hardware/crc32.h"
#include "hardware/hardware.h"
#include "layout/advanced_keys.h"
#include "layout/deferred_actions.h"
#include "layout/layout.h"
#include "matrix/matrix.h"
#include "matrix/sensor_power.h"
#include "storage/eeconfig.h"
#include "storage/wear_leveling.h"
#include "tusb.h"
#include "usb/hid.h"
#include "usb/xinput.h"

int main(void) {
  // Initialize the hardware
  board_init();
  timer_init();
  crc32_init();
  flash_init();

  // Initialize the persistent configuration
  wear_leveling_init();
  eeconfig_init();

  // Initialize the core modules
  analog_init();
  matrix_init();
  hid_init();
  deferred_action_init();
  advanced_key_init();
  xinput_init();
  layout_init();
  command_init();

  const tusb_rhport_init_t rhport_init = {
      .role = TUSB_ROLE_DEVICE,
      .speed = TUD_OPT_HIGH_SPEED ? TUSB_SPEED_HIGH : TUSB_SPEED_FULL,
  };
  tusb_init(BOARD_TUD_RHPORT, &rhport_init);

  while (1) {
    tud_task();
    sensor_power_task();
    hid_task();

    command_task();
    analog_task();
    matrix_scan();
    layout_task();
    xinput_task();
    wear_leveling_task();
  }

  return 0;
}
