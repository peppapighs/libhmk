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

#include "matrix/sensor_power.h"

#include "hardware/hardware.h"
#include "matrix/analog.h"
#include "tusb.h"

#if defined(SENSOR_POWER_SUSPEND)

static bool suspended = false;
// Whether the host allows the keyboard to wake it up
static bool remote_wakeup = false;
// Number of completed scans when the host was suspended or when the sensors
// were last powered on
static uint32_t last_scan_count = 0;
// Time when the sensors were last powered off
static uint32_t last_power_off = 0;

void sensor_power_task(void) {
  if (!tud_suspended()) {
    suspended = false;
    analog_power_set(true);
    return;
  }

  if (!suspended)
    return;

  if (analog_power_get()) {
    if (analog_scan_count() != last_scan_count) {
      analog_power_set(false);
      last_power_off = timer_read();
    }
  }
#if defined(SENSOR_POWER_POLL_INTERVAL)
  // We only scan the keys if the keyboard can wake up the host. Otherwise, a
  // key press would have no effect until the host resumes.
  else if (remote_wakeup &&
           timer_elapsed(last_power_off) >= SENSOR_POWER_POLL_INTERVAL) {
    last_scan_count = analog_scan_count();
    analog_power_set(true);
  }
#endif
}

void sensor_power_suspend_cb(bool remote_wakeup_en) {
  suspended = true;
  remote_wakeup = remote_wakeup_en;
  last_scan_count = analog_scan_count();
}

#endif
