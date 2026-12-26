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

#pragma once

#include "common.h"

//--------------------------------------------------------------------+
// Sensor Power API
//--------------------------------------------------------------------+

#if defined(SENSOR_POWER_SUSPEND)
/**
 * @brief Sensor power task
 *
 * @return None
 */
void sensor_power_task(void);

/**
 * @brief USB suspend callback
 *
 * This function should be called by `tud_suspend_cb()`.
 *
 * @param remote_wakeup_en Whether the host allows the keyboard to wake it up
 *
 * @return None
 */
void sensor_power_suspend_cb(bool remote_wakeup_en);
#else
static inline void sensor_power_task(void) {}
static inline void sensor_power_suspend_cb(bool remote_wakeup_en) {}
#endif
