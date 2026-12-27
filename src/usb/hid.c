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

#include "usb/hid.h"

#include "hardware/hardware.h"
#include "keycodes.h"
#include "tusb.h"
#include "usb/keycode_to_hid.h"
#include "usb/usb_descriptors.h"

// Track how many keys are currently in the 6KRO part of the report
static uint8_t num_6kro_keys;
static hid_nkro_kb_report_t kb_report;

static uint16_t system_report;
static uint16_t consumer_report;
static hid_mouse_report_t mouse_report;

// Last reports sent to the host
static hid_nkro_kb_report_t prev_kb_report;
static uint16_t prev_system_report;
static uint16_t prev_consumer_report;
static hid_mouse_report_t prev_mouse_report;

// Set to true if some reports may not have been sent yet
static bool reports_pending = false;
// Set to true if the host did not read the last report of the interface in time
static bool itf_timed_out[CFG_TUD_HID];

#if !defined(HID_DISABLED)
/**
 * @brief Send the keyboard report
 *
 * This function will send the keyboard report to its exclusive interface.
 *
 * @return None
 */
static void hid_send_keyboard_report(void) {
  if (memcmp(&prev_kb_report, &kb_report, sizeof(prev_kb_report)) == 0)
    // Don't send the report if it hasn't changed
    return;

  if (tud_hid_n_report(USB_ITF_KEYBOARD, 0, &kb_report, sizeof(kb_report)))
    prev_kb_report = kb_report;
}
#endif

/**
 * @brief Find the next available report and send it
 *
 * @param starting_report_id The report ID to start searching from
 *
 * @return None
 */
static void hid_send_hid_report(uint8_t starting_report_id) {
  for (uint8_t report_id = starting_report_id; report_id < REPORT_ID_COUNT;
       report_id++) {
    switch (report_id) {
    case REPORT_ID_SYSTEM_CONTROL:
      if (system_report == prev_system_report)
        // Don't send the report if it hasn't changed
        break;
      if (tud_hid_n_report(USB_ITF_HID, report_id, &system_report,
                           sizeof(system_report)))
        prev_system_report = system_report;
      return;

    case REPORT_ID_CONSUMER_CONTROL:
      if (consumer_report == prev_consumer_report)
        // Don't send the report if it hasn't changed
        break;
      if (tud_hid_n_report(USB_ITF_HID, report_id, &consumer_report,
                           sizeof(consumer_report)))
        prev_consumer_report = consumer_report;
      return;

    case REPORT_ID_MOUSE:
      if (memcmp(&prev_mouse_report, &mouse_report,
                 sizeof(prev_mouse_report)) == 0)
        // Don't send the report if it hasn't changed
        break;
      if (tud_hid_n_report(USB_ITF_HID, report_id, &mouse_report,
                           sizeof(mouse_report)))
        prev_mouse_report = mouse_report;
      return;

    default:
      break;
    }
  }
}

#if !defined(HID_DISABLED)
/**
 * @brief Check whether an interface has a report that was not sent yet
 *
 * @param instance Either `USB_ITF_KEYBOARD` or `USB_ITF_HID`
 *
 * @return `true` if there is a report to send
 */
static bool hid_has_unsent_report(uint8_t instance) {
  if (instance == USB_ITF_KEYBOARD)
    return memcmp(&prev_kb_report, &kb_report, sizeof(prev_kb_report)) != 0;

  return system_report != prev_system_report ||
         consumer_report != prev_consumer_report ||
         memcmp(&prev_mouse_report, &mouse_report, sizeof(prev_mouse_report)) !=
             0;
}

/**
 * @brief Wait until the host has read the last report of an interface, so that
 * the next one can be sent
 *
 * This function does not wait if there is nothing to send, or if the host has
 * already stopped reading the interface.
 *
 * @param instance Either `USB_ITF_KEYBOARD` or `USB_ITF_HID`
 *
 * @return None
 */
static void hid_wait_ready(uint8_t instance) {
  const uint32_t wait_start = timer_read();
  while (hid_has_unsent_report(instance) && !itf_timed_out[instance] &&
         tud_ready() && !tud_hid_n_ready(instance)) {
    itf_timed_out[instance] = timer_elapsed(wait_start) >= HID_SEND_TIMEOUT;
    tud_task();
  }
}

/**
 * @brief Send the reports to the interfaces that are ready
 *
 * @param wait Whether to wait for the interfaces to be ready first
 *
 * @return None
 */
static void hid_try_send_reports(bool wait) {
  if (wait)
    hid_wait_ready(USB_ITF_KEYBOARD);
  if (tud_hid_n_ready(USB_ITF_KEYBOARD))
    hid_send_keyboard_report();

  if (wait)
    hid_wait_ready(USB_ITF_HID);
  if (tud_hid_n_ready(USB_ITF_HID))
    // Start from the first report ID
    hid_send_hid_report(REPORT_ID_SYSTEM_CONTROL);

  reports_pending = hid_has_unsent_report(USB_ITF_KEYBOARD) ||
                    hid_has_unsent_report(USB_ITF_HID);
}

/**
 * @brief Wake up the host if it is suspended and allows it
 *
 * @return None
 */
static void hid_wakeup_host(void) {
  if (!tud_suspended())
    return;

  // The suspend event may still be queued, and it stops the USB PHY clock.
  tud_task();
  if (!tud_suspended())
    return;

  // The wake-up signal needs the USB PHY clock.
  board_usb_resume();
  if (!tud_remote_wakeup()) {
    // The host does not allow it.
    board_usb_suspend();
    return;
  }

  // Give the host some time to resume, so that a quick key tap is not lost
  const uint32_t wakeup_start = timer_read();
  while (tud_suspended() && timer_elapsed(wakeup_start) < HID_WAKEUP_TIMEOUT)
    tud_task();
}
#endif

void hid_init(void) {}

void hid_task(void) {
#if !defined(HID_DISABLED)
  if (reports_pending)
    hid_try_send_reports(false);
#endif
}

void hid_keycode_add(uint8_t keycode) {
  const uint16_t hid_code = keycode_to_hid[keycode];

  if (!hid_code)
    // No HID code for this keycode
    return;

  bool found = false;
  switch (keycode) {
  case KEYBOARD_KEYCODE_RANGE:
    for (uint32_t i = 0; i < num_6kro_keys; i++) {
      if (kb_report.keycodes[i] == hid_code) {
        found = true;
        break;
      }
    }

    if (!found) {
      if (num_6kro_keys == 6) {
        // If the 6KRO report is full, remove the oldest key
        for (uint32_t i = 0; i < 5; i++)
          kb_report.keycodes[i] = kb_report.keycodes[i + 1];
        num_6kro_keys--;
      }
      kb_report.keycodes[num_6kro_keys++] = hid_code;
    }
    kb_report.bitmap[hid_code / 8] |= 1 << (hid_code & 7);
    break;

  case MODIFIER_KEYCODE_RANGE:
    kb_report.modifiers |= hid_code;
    break;

  case SYSTEM_KEYCODE_RANGE:
    system_report = hid_code;
    break;

  case CONSUMER_KEYCODE_RANGE:
    consumer_report = hid_code;
    break;

  case MOUSE_KEYCODE_RANGE:
    mouse_report.buttons |= hid_code;
    break;

  default:
    break;
  }
}

void hid_keycode_remove(uint8_t keycode) {
  const uint16_t hid_code = keycode_to_hid[keycode];

  if (!hid_code)
    // No HID code for this keycode
    return;

  switch (keycode) {
  case KEYBOARD_KEYCODE_RANGE:
    for (uint32_t i = 0; i < num_6kro_keys; i++) {
      if (kb_report.keycodes[i] == hid_code) {
        memmove(kb_report.keycodes + i, kb_report.keycodes + i + 1,
                sizeof(uint8_t) * (num_6kro_keys - i - 1));
        num_6kro_keys--;
        // Clear the unused slot so that the key is released in the 6KRO report
        kb_report.keycodes[num_6kro_keys] = 0;
        break;
      }
    }
    kb_report.bitmap[hid_code / 8] &= ~(1 << (hid_code & 7));
    break;

  case MODIFIER_KEYCODE_RANGE:
    kb_report.modifiers &= ~hid_code;
    break;

  case SYSTEM_KEYCODE_RANGE:
    if (system_report == hid_code)
      // Only remove the system report if it matches the one we're trying to
      system_report = 0;
    break;

  case CONSUMER_KEYCODE_RANGE:
    if (consumer_report == hid_code)
      // Only remove the consumer report if it matches the one we're trying to
      consumer_report = 0;
    break;

  case MOUSE_KEYCODE_RANGE:
    mouse_report.buttons &= ~hid_code;
    break;

  default:
    break;
  }
}

void hid_send_reports(void) {
#if !defined(HID_DISABLED)
  hid_wakeup_host();
  hid_try_send_reports(true);
#endif
}

void hid_usb_reset_cb(void) {
  // After a reset, the host assumes that nothing is pressed.
  memset(&prev_kb_report, 0, sizeof(prev_kb_report));
  prev_system_report = 0;
  prev_consumer_report = 0;
  memset(&prev_mouse_report, 0, sizeof(prev_mouse_report));

  memset(itf_timed_out, 0, sizeof(itf_timed_out));
  reports_pending = true;
}

void hid_report_complete_cb(uint8_t instance, const uint8_t *report) {
  itf_timed_out[instance] = false;
  if (instance == USB_ITF_HID)
    // Start from the next report ID
    hid_send_hid_report(report[0] + 1);
}

void hid_report_failed_cb(uint8_t instance) {
  // Never equal to a report, so that we force every report to be sent again
  if (instance == USB_ITF_KEYBOARD)
    memset(&prev_kb_report, 0xFF, sizeof(prev_kb_report));
  else if (instance == USB_ITF_HID) {
    prev_system_report = 0xFFFF;
    prev_consumer_report = 0xFFFF;
    memset(&prev_mouse_report, 0xFF, sizeof(prev_mouse_report));
  }
  reports_pending = true;
}
