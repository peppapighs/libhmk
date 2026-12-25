# This program is free software: you can redistribute it and/or modify it under
# the terms of the GNU General Public License as published by the Free Software
# Foundation, either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT
# ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
# FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with
# this program. If not, see <https://www.gnu.org/licenses/>.

import json
import os
import utils

Import("env")

keyboard = env["PIOENV"]

# Load driver
driver = utils.get_driver(keyboard)

# Load JSON files and validate
kb_json = utils.get_kb_json(keyboard)

# Validate default keymaps
default_keymaps = utils.resolve_default_keymaps(kb_json)
if len(default_keymaps) != kb_json.keyboard.num_profiles:
    raise ValueError(
        f"Expected default keymaps to have {kb_json.keyboard.num_profiles} profiles"
    )
for keymap in default_keymaps:
    if len(keymap) != kb_json.keyboard.num_layers:
        raise ValueError(
            f"Expected default keymaps to have {kb_json.keyboard.num_layers} layers"
        )
    for layer in keymap:
        if len(layer) != kb_json.keyboard.num_keys:
            raise ValueError(
                f"Expected default keymaps to have {kb_json.keyboard.num_keys} keys"
            )

# Validate ADC inputs
analog, adc = kb_json.analog, driver.metadata.adc
keys: list[int] = []
inputs: list[int] = []
pins: list[str] = []
if analog.mux is not None:
    num_mux_channels = 1 << len(analog.mux.select)
    if len(analog.mux.matrix) != len(analog.mux.input):
        raise ValueError("Expected each multiplexer input to have a matrix row")
    for row in analog.mux.matrix:
        if len(row) != num_mux_channels:
            raise ValueError(
                f"Expected multiplexer matrix rows to have {num_mux_channels} keys"
            )
        keys += row
    inputs += adc.to_adc_inputs(analog.mux.input)
    pins += analog.mux.select
if analog.raw is not None:
    if len(analog.raw.vector) != len(analog.raw.input):
        raise ValueError("Expected each raw input to have a key")
    keys += analog.raw.vector
    inputs += adc.to_adc_inputs(analog.raw.input)
if not inputs:
    raise ValueError("Expected at least one ADC input")

# Keys are 1-indexed. If the value is zero, the corresponding key is not connected.
keys = [key for key in keys if key != 0]
if any(key > kb_json.keyboard.num_keys for key in keys):
    raise ValueError(
        f"Expected keys of ADC inputs to be at most {kb_json.keyboard.num_keys}"
    )
if len(set(keys)) != len(keys):
    raise ValueError("Expected each key to be connected to at most one ADC input")

# Validate sensor power groups
if analog.power is not None:
    if not adc.supports_power_groups:
        raise ValueError(f"Sensor power groups are not supported on {driver.family}")

    groups = analog.power.groups
    pins += [group.pin for group in groups]

    group_inputs: list[int] = []
    for group in groups:
        if group.input is None and len(groups) == 1:
            group_inputs += inputs
        elif not group.input:
            raise ValueError(f"Expected power group {group.pin} to have ADC inputs")
        else:
            group_inputs += adc.to_adc_inputs(group.input)
    if sorted(group_inputs) != sorted(inputs):
        raise ValueError("Expected each ADC input to be in exactly one power group")

# Validate storage
if kb_json.storage is not None:
    if not driver.metadata.spi:
        raise ValueError(f"SPI flash is not supported on {driver.family}")

    spi = kb_json.storage.spi
    if spi.peripheral not in driver.metadata.spi:
        raise ValueError(f"SPI{spi.peripheral} is not supported on {driver.family}")

    signals = driver.metadata.spi[spi.peripheral]
    for name in ["sck", "miso", "mosi"]:
        supported_pins = list(getattr(signals, name))
        if getattr(spi, name) not in supported_pins:
            raise ValueError(
                f"Expected SPI{spi.peripheral} {name} pin to be one of {supported_pins}"
            )
    pins += [spi.cs, spi.sck, spi.miso, spi.mosi]

# Validate that the wear leveling banks fit in the flash
utils.get_storage(kb_json, driver)

# Validate that each pin is only used once
pins += [adc.input_pins[channel] for channel in inputs]
if len(set(pins)) != len(pins):
    raise ValueError(
        "Expected ADC input, multiplexer select, power, and SPI pins to be unique"
    )
