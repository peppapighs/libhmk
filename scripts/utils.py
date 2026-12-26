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

import os
from drivers import *
from dataclasses import dataclass
from schema.keyboard import (
    SPI_FLASH_SECTOR_SIZE,
    Keyboard,
    KeyboardAnalog,
    KeyboardAnalogPowerMode,
)


class CompilerFlags:
    def __init__(self):
        self.flags = []

    # Get the list of compiler flags
    def get_flags(self):
        return self.flags

    # Add a preprocessor definition to the compiler flags
    def define(self, name: str, value: int | str | None = None):
        match value:
            case None:
                self.flags.append(f"-D{name}")
            case int() | str():
                self.flags.append(f"-D{name}='{value}'")

    # Add a linker definition to the compiler flags
    def linker_defsym(self, name: str, value: int | str | None = None):
        match value:
            case None:
                self.flags.append(f"-Wl,--defsym,{name}")
            case int() | str():
                self.flags.append(f"-Wl,--defsym,{name}={value}")

    # Add an include path to the compiler flags
    def include(self, path: str):
        self.flags.append(f"-I{path}")


# Load and validate the keyboard JSON configuration file
def get_kb_json(keyboard: str):
    with open(os.path.join("keyboards", keyboard, "keyboard.json"), "r") as f:
        return Keyboard.model_validate_json(f.read())


# Load the driver based on the keyboard configuration
def get_driver(keyboard: str):
    kb_json = get_kb_json(keyboard)
    driver = kb_json.hardware.driver
    match driver:
        case "stm32f446xx":
            return STM32F446XX
        case "at32f405xb":
            return AT32F405XB
        case "at32f405xc" | "at32f405xx":
            # `at32f405xx` is kept for backward compatibility.
            return AT32F405XC
        case _:
            raise ValueError(f"Unsupported driver: {driver}")


# Convert a Python list to a C array initializer
def to_c_array(arr: list | bytes):
    return f"{{{', '.join(to_c_array(x) if isinstance(x, list) else str(x) for x in arr)}}}"


# Convert a Python dictionary to a C struct initializer
def to_c_struct(value: dict):
    return f"{{{', '.join(f'.{k} = {v}' for k, v in value.items())}}}"


# Convert a Python list to a C array slice definition
def to_slice_def(name: str, arr: list | bytes):
    return f"#define {name.upper()} {', '.join(str(x) for x in arr)}"


# Get the ADC resolution, or default to the maximum resolution supported by the MCU
def get_adc_resolution(kb_json: Keyboard, driver: Driver):
    return kb_json.analog.adc_resolution or driver.metadata.adc.max_resolution


# Get the ADC channels in each scan group, and the matrix containing the key index for each scan group,
# each multiplexer input channel, and each ADC channel in the scan group
def get_scan_groups(analog: KeyboardAnalog, driver: Driver):
    adc = driver.metadata.adc
    num_mux_channels = 1 << len(analog.mux.select) if analog.mux is not None else 1

    # Mapping from ADC channels to the key index for each multiplexer input channel
    inputs: dict[int, list[int]] = {}
    if analog.mux is not None:
        inputs.update(zip(adc.to_adc_inputs(analog.mux.input), analog.mux.matrix))
    if analog.raw is not None:
        for channel, key in zip(adc.to_adc_inputs(analog.raw.input), analog.raw.vector):
            inputs[channel] = [key] * num_mux_channels

    groups = [list(inputs)]
    if (
        analog.power is not None
        and analog.power.mode == KeyboardAnalogPowerMode.CYCLE
        and len(analog.power.groups) > 1
    ):
        groups = [adc.to_adc_inputs(group.input or []) for group in analog.power.groups]
        # Repeat the last input of the smaller groups, so that every group has the same size.
        size = max(len(group) for group in groups)
        groups = [group + [group[-1]] * (size - len(group)) for group in groups]

    matrix = [
        [[inputs[channel][i] for channel in group] for i in range(num_mux_channels)]
        for group in groups
    ]
    return groups, matrix


@dataclass
class Storage:
    flash: Flash
    # Size of the MCU flash available to the firmware in bytes
    firmware_size: int
    # Source files of the flash driver that is not used
    unused_sources: list[str]
    # Whether wear leveling alternates between two banks
    dual_bank: bool
    base_sector: int
    base_address: int
    bank_num_sectors: int
    bank_size: int


# Get the storage of the persistent configuration. The banks are placed at the end of the flash.
def get_storage(kb_json: Keyboard, driver: Driver):
    wear_leveling = kb_json.wear_leveling
    mcu_flash = driver.metadata.flash

    if kb_json.storage is None:
        flash = mcu_flash
        unused_sources = ["spi_flash.c", f"hardware/{driver.family}/spi.c"]
        dual_bank = False
    else:
        flash = Flash(
            sector_sizes=UniformSectors(
                size=SPI_FLASH_SECTOR_SIZE,
                num_sectors=kb_json.storage.size // SPI_FLASH_SECTOR_SIZE,
            ),
            empty_value=0xFFFFFFFF,
        )
        unused_sources = ["flash.c", f"hardware/{driver.family}/flash.c"]
        dual_bank = True
    if wear_leveling.dual_bank is not None:
        dual_bank = wear_leveling.dual_bank

    num_sectors = flash.get_num_sectors()
    base_sector = flash.get_base_sector(
        wear_leveling.virtual_size + wear_leveling.write_log_size
    )
    bank_num_sectors = num_sectors - base_sector
    bank_size = flash.get_flash_size() - flash.get_sector_address(base_sector)
    if dual_bank:
        sizes = [flash.get_sector_size(i) for i in range(num_sectors)]
        # Both banks must have the same sector sizes.
        if (
            sizes[-2 * bank_num_sectors : -bank_num_sectors]
            != sizes[-bank_num_sectors:]
        ):
            raise ValueError("Expected flash to fit two banks of the same sector sizes")
        base_sector -= bank_num_sectors
    base_address = flash.get_sector_address(base_sector)

    return Storage(
        flash=flash,
        firmware_size=(
            base_address if flash is mcu_flash else mcu_flash.get_flash_size()
        ),
        unused_sources=unused_sources,
        dual_bank=dual_bank,
        base_sector=base_sector,
        base_address=base_address,
        bank_num_sectors=bank_num_sectors,
        bank_size=bank_size,
    )


# Resolve per-profile default keymaps
def resolve_default_keymaps(kb_json: Keyboard) -> list[list[list[str]]]:
    if kb_json.keymaps is not None:
        return kb_json.keymaps
    else:
        # Fallback to default keymap
        if kb_json.keymap is None:
            raise ValueError(
                "Default keymap must be specified when no per-profile default keymaps are specified"
            )
        return [kb_json.keymap] * kb_json.keyboard.num_profiles
