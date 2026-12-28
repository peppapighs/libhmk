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

#include "commands/command_staged.h"

#include "layout/layout.h"
#include "lib/macros.h"
#include "storage/eeconfig.h"

typedef enum {
  COMMAND_STAGED_NONE = 0,
  COMMAND_STAGED_ADVANCED_KEYS,
  COMMAND_STAGED_MACROS,
} command_staged_id_t;

typedef union {
  advanced_key_t advanced_key;
  macro_node_t macro_node;
} command_staged_buffer_data_t;

typedef struct {
  uint8_t staged_id;
  uint8_t profile;
  uint32_t offset;
  union {
    command_staged_buffer_data_t data;
    uint8_t raw_data[sizeof(command_staged_buffer_data_t)];
  };
} command_staged_buffer_t;

typedef struct {
  uint8_t staged_id;
  command_in_staged_profile_t *p;
  uint32_t field_size;
  uint32_t item_size;
  command_status_t (*write_func)(void);
} command_staged_write_t;

static command_staged_buffer_t staged_buffer;

void command_reset_staged_buffer(void) {
  staged_buffer.staged_id = COMMAND_STAGED_NONE;
  staged_buffer.profile = 0;
  staged_buffer.offset = 0;
}

static bool command_is_valid_macro_node_id(macro_node_id_t node_id) {
  return node_id < NUM_MACRO_NODES || node_id == MACRO_NODE_NONE;
}

static bool command_is_valid_macro_node(const macro_node_t *node) {
  return node->action < MACRO_ACTION_COUNT &&
         command_is_valid_macro_node_id(node->next);
}

static bool command_is_valid_advanced_key(const advanced_key_t *ak) {
  if (ak->type == AK_TYPE_NONE)
    return true;

  if (ak->layer >= NUM_LAYERS || ak->key >= NUM_KEYS)
    return false;

  switch (ak->type) {
  case AK_TYPE_NULL_BIND:
    return ak->null_bind.secondary_key < NUM_KEYS &&
           ak->null_bind.behavior < NB_BEHAVIOR_COUNT;

  case AK_TYPE_TAP_HOLD:
    return ak->tap_hold.hold_on_other_key_press <= 1;

  case AK_TYPE_MACRO:
    return command_is_valid_macro_node_id(ak->macro.head);

  case AK_TYPE_DYNAMIC_KEYSTROKE:
  case AK_TYPE_TOGGLE:
    return true;

  default:
    return false;
  }
}

/**
 * @brief Write the advanced key staged in `staged_buffer`
 *
 * Caller must make sure that the staged advanced key is complete.
 *
 * @return Command status
 */
static command_status_t command_write_staged_advanced_key(void) {
  if (staged_buffer.staged_id != COMMAND_STAGED_ADVANCED_KEYS)
    return COMMAND_ERROR_INVALID;

  const uint8_t profile = staged_buffer.profile;
  const uint8_t key_index = staged_buffer.offset / sizeof(advanced_key_t);

  if (profile >= NUM_PROFILES || key_index >= NUM_ADVANCED_KEYS ||
      !command_is_valid_advanced_key(&staged_buffer.data.advanced_key))
    return COMMAND_ERROR_INVALID;

  const bool success = EECONFIG_WRITE_N(
      profiles[profile].advanced_keys[key_index],
      &staged_buffer.data.advanced_key, sizeof(advanced_key_t));

  if (profile == eeconfig->current_profile)
    layout_load_advanced_keys();

  return success ? COMMAND_OK : COMMAND_ERROR_NOT_SAVED;
}

/**
 * @brief Write the macro node staged in `staged_buffer`
 *
 * Caller must make sure that the staged macro node is complete.
 *
 * @return Command status
 */
static command_status_t command_write_staged_macro(void) {
  if (staged_buffer.staged_id != COMMAND_STAGED_MACROS)
    return COMMAND_ERROR_INVALID;

  const uint8_t profile = staged_buffer.profile;
  const uint8_t node_id = staged_buffer.offset / sizeof(macro_node_t);

  if (profile >= NUM_PROFILES || node_id >= NUM_MACRO_NODES ||
      !command_is_valid_macro_node(&staged_buffer.data.macro_node))
    return COMMAND_ERROR_INVALID;

  const bool success =
      EECONFIG_WRITE_N(profiles[profile].macros[node_id],
                       &staged_buffer.data.macro_node, sizeof(macro_node_t));

  if (profile == eeconfig->current_profile)
    layout_load_advanced_keys();

  return success ? COMMAND_OK : COMMAND_ERROR_NOT_SAVED;
}

/**
 * @brief Stage the staged protocol payload to be written at a later time to
 * prevent partial writes to the persistent configuration
 *
 * @return Command status
 */
__attribute__((always_inline)) static inline command_status_t
command_stage_write(const command_staged_write_t args) {
  command_status_t status = COMMAND_ERROR_INVALID;
  const uint8_t staged_id = args.staged_id;
  const command_in_staged_profile_t *p = args.p;
  const uint32_t field_size = args.field_size;
  const uint32_t item_size = args.item_size;
  command_status_t (*write_func)(void) = args.write_func;

  if (p->offset + p->len > field_size || p->len > M_ARRAY_SIZE(p->data) ||
      p->len == 0)
    goto fail;

  if (p->offset % item_size == 0) {
    // It is always safe to start staging at the beginning of an item.
    staged_buffer.staged_id = staged_id;
    staged_buffer.profile = p->profile;
    staged_buffer.offset = p->offset;
  }

  if (staged_id != staged_buffer.staged_id ||
      p->offset != staged_buffer.offset || p->profile != staged_buffer.profile)
    // Unexpected staged id, write offset, or profile mismatch.
    goto fail;

  for (uint32_t i = 0; i < p->len;) {
    const uint32_t current_item_offset = staged_buffer.offset % item_size;
    const uint32_t write_len =
        M_MIN(p->len - i, item_size - current_item_offset);

    memcpy(staged_buffer.raw_data + current_item_offset, p->data + i,
           write_len);

    if (p->len - i >= item_size - current_item_offset) {
      status = write_func();
      if (status != COMMAND_OK)
        goto fail;
    }

    staged_buffer.offset += write_len;
    i += write_len;
  }

  return COMMAND_OK;

fail:
  command_reset_staged_buffer();
  return status;
}

command_status_t
command_stage_advanced_keys(const command_in_staged_profile_t *p) {
  return command_stage_write((command_staged_write_t){
      .staged_id = COMMAND_STAGED_ADVANCED_KEYS,
      .p = (command_in_staged_profile_t *)p,
      .field_size = sizeof(eeconfig->profiles[p->profile].advanced_keys),
      .item_size = sizeof(advanced_key_t),
      .write_func = command_write_staged_advanced_key,
  });
}

command_status_t command_stage_macros(const command_in_staged_profile_t *p) {
  return command_stage_write((command_staged_write_t){
      .staged_id = COMMAND_STAGED_MACROS,
      .p = (command_in_staged_profile_t *)p,
      .field_size = sizeof(eeconfig->profiles[p->profile].macros),
      .item_size = sizeof(macro_node_t),
      .write_func = command_write_staged_macro,
  });
}
