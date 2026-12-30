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
import re
from collections import Counter
from difflib import get_close_matches
from drivers import DRIVERS, SPI_FLASH_SECTOR_SIZE, Driver, get_driver, spi_flash
from enum import Enum
from functools import cache
from typing import Annotated, Iterator, Literal
from pydantic import (
    BaseModel,
    ConfigDict,
    Discriminator,
    Field,
    Tag,
    ValidationError,
)
from pydantic.json_schema import GenerateJsonSchema

ROOT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")

# GPIO pin name. See `scripts/drivers.py` for the supported pins of each driver.
Pin = Annotated[str, Field(pattern=r"^[A-Z][0-9]{1,2}$")]

# Keys are numbered from 1, in the same order as the default keymap.
KeyNumber = Annotated[int, Field(ge=1, le=255)]


class KeyboardModel(BaseModel):
    model_config = ConfigDict(extra="forbid")


class KeyboardUSBPort(str, Enum):
    FULL_SPEED = "fs"
    HIGH_SPEED = "hs"


# USB Configuration
class KeyboardUSB(KeyboardModel):
    vid: str = Field(pattern=r"^0x[0-9A-Fa-f]{4}$", description="USB Vendor ID")
    pid: str = Field(pattern=r"^0x[0-9A-Fa-f]{4}$", description="USB Product ID")
    port: KeyboardUSBPort = Field(
        description="USB port of the MCU. `fs` for full speed, or `hs` for high speed."
    )


# Hardware Configuration
class KeyboardHardware(KeyboardModel):
    driver: Literal[tuple(DRIVERS)] = Field(
        description="Keyboard driver name. See `DRIVERS` in `scripts/drivers.py`."
    )
    hse_value: int | None = Field(
        default=None,
        description="High-speed external oscillator value in Hz. It can be omitted if the driver only supports one value.",
    )


# Analog Multiplexer Configuration
class KeyboardAnalogMux(KeyboardModel):
    select: list[Pin] = Field(
        min_length=1,
        max_length=8,
        description="GPIO pins for the multiplexer select lines, starting from the least significant bit",
    )
    settle_time_us: int | None = Field(
        default=None,
        ge=0,
        description="Delay in microseconds to allow the multiplexer outputs to settle. Default to `ADC_SAMPLE_DELAY` in `src/matrix/analog.h`.",
    )


class KeyboardAnalogPowerMode(str, Enum):
    # Keep all the groups powered
    ALWAYS_ON = "always_on"
    # Only power the group being read
    CYCLE = "cycle"
    # Power the group being read, and the next one to hide the settling time of the next group
    OVERLAP = "overlap"


class KeyboardAnalogPowerSuspend(str, Enum):
    KEEP_ON = "keep_on"
    POWER_OFF = "power_off"
    POLL = "poll"


# Sensor Power Configuration
class KeyboardAnalogPower(KeyboardModel):
    mode: KeyboardAnalogPowerMode = Field(
        default=KeyboardAnalogPowerMode.CYCLE,
        description="`always_on` to keep all the groups powered, `cycle` to only power the group being read, or `overlap` to also power the next group so that it settles while the current one is read. `overlap` is faster than `cycle`, but it needs at least 3 groups.",
    )
    active_high: bool = Field(
        default=False,
        description="Set to true if high means the sensors are powered",
    )
    settle_time_us: int = Field(
        ge=1,
        le=10000,
        description="Delay in microseconds to allow the sensors to settle after powering them on",
    )
    stagger_time_us: int = Field(
        default=20,
        ge=0,
        le=10000,
        description="Delay in microseconds between powering on each group. Only used in `always_on` mode with more than one group, and in `overlap` mode. In `overlap` mode, it is also the minimum delay between powering on the next group and reading the current one, since powering on a group disturbs the supply voltage for about 15 us.",
    )
    suspend: KeyboardAnalogPowerSuspend = Field(
        default=KeyboardAnalogPowerSuspend.POLL,
        description="What to do while the host is suspended. `keep_on` to keep scanning the keys, `power_off` to power off the sensors, or `poll` to power on the sensors every `poll_interval_ms` to scan the keys once. The keyboard cannot wake up the host with `power_off`.",
    )
    poll_interval_ms: int = Field(
        default=50,
        ge=1,
        le=60000,
        description="Interval in milliseconds between scans while the host is suspended. Only used if `suspend` is `poll`. Not related to the USB polling rate.",
    )
    groups: dict[Pin, Annotated[list[Pin], Field(min_length=1)]] = Field(
        min_length=1,
        description="Mapping from GPIO pins that power the sensors to the ADC pins of the sensors that they power",
    )


# Analog Filter Configuration
class KeyboardAnalogFilter(KeyboardModel):
    num_readings: int | None = Field(
        default=None,
        ge=1,
        le=255,
        description="Number of times each key is read in every scan. Higher values reject more noise spikes but result in slower scans. Default to `ADC_NUM_READINGS` in `src/matrix/analog.h`.",
    )
    ema_alpha_exponent: int | None = Field(
        default=None,
        ge=0,
        le=8,
        description="Higher values result in smoother but slower changes in the filtered ADC values. See `MATRIX_EMA_ALPHA_EXPONENT` in `src/matrix/matrix.h`.",
    )


# Analog Configuration
class KeyboardAnalog(KeyboardModel):
    adc_resolution: int | None = Field(
        default=None,
        description="ADC resolution in bits. A higher value means higher accuracy but slower matrix scans. Default to the maximum resolution supported by the driver.",
    )
    invert_adc: bool = Field(
        default=False,
        description="Set to true if the ADC value is inversely proportional to the travel distance of the keys",
    )
    mux: KeyboardAnalogMux | None = Field(
        default=None,
        description="Omit it if every key is connected directly to an ADC pin",
    )
    # The discriminator makes the error messages only refer to the matching type.
    inputs: dict[
        Pin,
        Annotated[
            Annotated[KeyNumber, Tag("key")]
            | Annotated[
                list[Annotated[int, Field(ge=0, le=255)]],
                Tag("keys"),
            ],
            Discriminator(lambda v: "keys" if isinstance(v, list) else "key"),
        ],
    ] = Field(
        min_length=1,
        description="Mapping from ADC pins to the key that is connected directly to the pin, or to the list of keys for each input channel of the multiplexer that is connected to the pin. Keys are numbered from 1. Use 0 for the input channels that are not connected.",
    )
    power: KeyboardAnalogPower | None = Field(
        default=None, description="Omit it if the sensors are always powered"
    )
    filter: KeyboardAnalogFilter = Field(default_factory=KeyboardAnalogFilter)


# Wear Leveling Configuration
class KeyboardWearLeveling(KeyboardModel):
    virtual_size: int = Field(
        default=8192,
        ge=4,
        le=16384,
        multiple_of=4,
        description="Size of the virtual persistent storage in bytes. There must be enough RAM of this size to hold the entire virtual storage.",
    )
    write_log_size: int = Field(
        default=65536,
        ge=4,
        le=65536,
        multiple_of=4,
        description="Size of the write log in bytes",
    )
    dual_bank: bool | None = Field(
        default=None,
        description="Set to true to keep the previous data in another bank, in case the power is lost while writing. It uses twice the flash space. Default to true for the SPI flash, and false for the MCU flash.",
    )


# MCU Flash Configuration
class KeyboardStorageMCUFlash(KeyboardModel):
    type: Literal["mcu_flash"]
    wear_leveling: KeyboardWearLeveling = Field(
        default_factory=KeyboardWearLeveling,
        description="Changing these options may reset the persistent configuration",
    )


class KeyboardStorageSPI(KeyboardModel):
    cs: Pin = Field(description="It can be any GPIO pin")
    sck: Pin = Field(
        description="`sck`, `miso` and `mosi` must belong to the same SPI peripheral. See `scripts/drivers.py` for the supported pins."
    )
    miso: Pin
    mosi: Pin
    max_frequency: int = Field(
        default=27000000,
        ge=1000000,
        description="Maximum SPI clock frequency in Hz supported by the SPI flash",
    )


# SPI Flash Configuration
class KeyboardStorageSPIFlash(KeyboardModel):
    type: Literal["spi_flash"]
    spi: KeyboardStorageSPI
    size: int = Field(
        gt=0,
        le=16777216,
        multiple_of=SPI_FLASH_SECTOR_SIZE,
        description="Size of the SPI flash in bytes. It must have 4KB sectors, 256-byte pages, and 3-byte addresses.",
    )
    jedec_ids: list[Annotated[str, Field(pattern=r"^0x[0-9A-Fa-f]{6}$")]] = Field(
        min_length=1,
        description="JEDEC IDs of the SPI flash chips that can be used with this keyboard. Each chip must have at least `size` bytes.",
    )
    wear_leveling: KeyboardWearLeveling = Field(
        default_factory=KeyboardWearLeveling,
        description="Changing these options may reset the persistent configuration",
    )


class KeyboardLayoutKey(KeyboardModel):
    key: KeyNumber = Field(description="Key number, starting from 1")
    # The web configurator does not support keys that are smaller than 1u.
    w: float | None = Field(default=None, ge=1, description="Width. Default to 1.")
    h: float | None = Field(default=None, ge=1, description="Height. Default to 1.")
    x: float | None = Field(
        default=None, description="Horizontal offset from the previous key"
    )
    y: float | None = Field(default=None, description="Vertical offset from the row")
    # The web configurator only supports one option for each key.
    when: dict[str, bool | str] | None = Field(
        default=None,
        min_length=1,
        max_length=1,
        description='Only show the key when the layout option has this choice, such as `{ "Split Backspace": true }`',
    )


# Keyboard Layout
class KeyboardLayout(KeyboardModel):
    options: dict[
        Annotated[str, Field(min_length=1)],
        Annotated[
            list[bool | Annotated[str, Field(min_length=1)]], Field(min_length=2)
        ],
    ] = Field(
        default={},
        description="Mapping from layout option names to their choices. Use `[false, true]` for a toggle option.",
    )
    rows: list[Annotated[list[KeyboardLayoutKey], Field(min_length=1)]] = Field(
        min_length=1,
        description="How the keyboard should be rendered in the web configurator",
    )


# Calibration Configuration
class KeyboardCalibration(KeyboardModel):
    rest_value: int = Field(
        ge=0,
        description="ADC value when the keys are fully released. See `initial_rest_value` in `src/storage/eeconfig_types.h`.",
    )
    bottom_out_threshold: int = Field(
        ge=0,
        description="Minimum change in ADC values for the keys to be considered bottom-out. See `initial_bottom_out_threshold` in `src/storage/eeconfig_types.h`.",
    )


# Space-separated keycodes for each keyboard row
KeymapLayer = Annotated[list[str], Field(min_length=1)]
Keymap = Annotated[list[KeymapLayer], Field(min_length=1)]


# Default Configuration
class KeyboardDefaults(KeyboardModel):
    calibration: KeyboardCalibration
    actuation_point: int | None = Field(
        default=None,
        ge=0,
        le=255,
        description="Default to `DEFAULT_ACTUATION_POINT` in `src/storage/eeconfig.h`",
    )
    keymap: Keymap | None = Field(
        default=None,
        description="Keymap for all profiles. Each layer is a list of strings, one for each keyboard row, that contain space-separated keycodes. The keycodes are in the order of the key numbers. See `src/keycodes.h` for the keycodes. The layers at the end can be omitted if they are empty.",
    )
    keymaps: list[Keymap] | None = Field(
        default=None,
        description="Keymap for each profile, in the same format as `keymap`. Use either `keymap` or `keymaps`.",
    )


# Configuration Limits. Higher values require a larger `virtual_size`.
class KeyboardLimits(KeyboardModel):
    num_profiles: int = Field(default=4, ge=1, le=8)
    num_layers: int = Field(default=4, ge=1, le=8)
    num_advanced_keys: int = Field(default=32, ge=1, le=64)
    num_dynamic_keystroke_max_bindings: int = Field(
        default=4,
        ge=4,
        le=64,
        description="Maximum number of Dynamic Keystroke bindings per key",
    )
    num_macro_nodes: int = Field(default=128, ge=1, le=255)


# keyboard.json Schema
class Keyboard(KeyboardModel):
    schema_path: str | None = Field(
        default=None,
        alias="$schema",
        description="Path to the JSON Schema, used by the editors",
    )
    name: str = Field(min_length=1)
    manufacturer: str = Field(min_length=1)
    maintainer: str = Field(min_length=1)
    usb: KeyboardUSB
    hardware: KeyboardHardware
    analog: KeyboardAnalog
    storage: Annotated[
        KeyboardStorageMCUFlash | KeyboardStorageSPIFlash, Discriminator("type")
    ] = Field(
        default_factory=lambda: KeyboardStorageMCUFlash(type="mcu_flash"),
        description="Where the persistent configuration is stored. Default to the MCU flash.",
    )
    layout: KeyboardLayout
    defaults: KeyboardDefaults = Field(
        description="Default values that can be changed later without reflashing the firmware"
    )
    limits: KeyboardLimits = Field(
        default_factory=KeyboardLimits,
        description="Higher values require a larger `virtual_size` in `storage.wear_leveling`",
    )

    def get_num_keys(self):
        return max(key.key for row in self.layout.rows for key in row)

    # Get the ADC resolution, or default to the maximum resolution supported by the driver
    def get_adc_resolution(self, driver: Driver):
        return self.analog.adc_resolution or max(driver.metadata.adc.resolutions)

    # Get the high-speed external oscillator value, or default to the only value supported by the driver
    def get_hse_value(self, driver: Driver):
        return self.hardware.hse_value or driver.metadata.hse_values[0]

    # Get the flash that stores the persistent configuration
    def get_flash(self, driver: Driver):
        if isinstance(self.storage, KeyboardStorageMCUFlash):
            return driver.metadata.flash
        return spi_flash(self.storage.size)

    # Whether wear leveling alternates between two banks
    def has_dual_bank(self):
        if self.storage.wear_leveling.dual_bank is not None:
            return self.storage.wear_leveling.dual_bank
        return isinstance(self.storage, KeyboardStorageSPIFlash)

    # Get the wear leveling banks. They are placed at the end of the flash.
    def get_flash_banks(self, driver: Driver):
        wear_leveling = self.storage.wear_leveling
        return self.get_flash(driver).get_banks(
            wear_leveling.virtual_size + wear_leveling.write_log_size,
            self.has_dual_bank(),
        )

    # Get the default keymap of each profile, including the layers that are omitted
    def get_default_keymaps(self) -> list[list[list[str]]]:
        empty_layer = ["_______"] * self.get_num_keys()
        keymaps = self.defaults.keymaps
        if keymaps is None:
            keymaps = [self.defaults.keymap or []] * self.limits.num_profiles
        return [
            [" ".join(layer).split() for layer in keymap]
            + [empty_layer] * (self.limits.num_layers - len(keymap))
            for keymap in keymaps
        ]


# Get the keycodes that can be used in the default keymaps, excluding `MO()` and `PF()`
@cache
def get_keycodes():
    with open(os.path.join(ROOT_DIR, "src", "keycodes.h"), "r", encoding="utf-8") as f:
        keycodes = re.findall(r"^  (\w+) = \w+,", f.read(), re.MULTILINE)
    return [x for x in keycodes if not re.fullmatch(r"SP_(MO|PF)_(MIN|MAX)", x)]


# Format key numbers for the error messages, such as "keys 1-3, 5"
def format_keys(keys: set[int]):
    ranges: list[list[int]] = []
    for key in sorted(keys):
        if ranges and key == ranges[-1][1] + 1:
            ranges[-1][1] = key
        else:
            ranges.append([key, key])
    return ("key " if len(keys) == 1 else "keys ") + ", ".join(
        str(start) if start == end else f"{start}-{end}" for start, end in ranges
    )


# Format the supported values for the error messages, such as "one of 6, 8"
def format_choices(choices: list[int]):
    return ("one of " if len(choices) > 1 else "") + ", ".join(map(str, choices))


# Get a suggestion for a misspelled name for the error messages
def suggest(name: str, names: list[str]):
    matches = get_close_matches(name, names, n=1)
    return f". Did you mean {matches[0]}?" if matches else ""


def validate_hardware(kb_json: Keyboard, driver: Driver) -> Iterator[str]:
    hse_value, hse_values = kb_json.hardware.hse_value, driver.metadata.hse_values
    if hse_value is None and len(hse_values) > 1:
        yield f"hardware.hse_value: Required for {kb_json.hardware.driver}"
    elif hse_value is not None and hse_value not in hse_values:
        expected = (
            f"a multiple of {hse_values.step} between {hse_values[0]} and {hse_values[-1]}"
            if isinstance(hse_values, range)
            else format_choices(hse_values)
        )
        yield f"hardware.hse_value: Expected {expected} for {kb_json.hardware.driver}"


def validate_layout(kb_json: Keyboard) -> Iterator[str]:
    options = kb_json.layout.options
    for name, choices in options.items():
        path = f'layout.options["{name}"]'
        if any(isinstance(x, bool) for x in choices) and choices != [False, True]:
            yield f"{path}: Expected either [false, true] or a list of strings"
        elif len(set(choices)) != len(choices):
            yield f"{path}: Expected the choices to be unique"

    # Mapping from keys to where they are shown
    positions: dict[int, list[tuple[str, dict[str, bool | str]]]] = {}
    used_options: set[str] = set()
    for i, row in enumerate(kb_json.layout.rows):
        for j, key in enumerate(row):
            path = f"layout.rows[{i}][{j}] (key {key.key})"
            positions.setdefault(key.key, []).append((path, key.when or {}))
            for name, choice in (key.when or {}).items():
                used_options.add(name)
                if name not in options:
                    yield f'{path}: Unknown layout option "{name}"{suggest(name, list(options))}'
                elif choice not in options[name]:
                    yield f'{path}: Expected the choice of "{name}" to be one of {json.dumps(options[name])}, but got {json.dumps(choice)}'

    for name in options:
        if name not in used_options:
            yield f'layout.options["{name}"]: Not used by any key'

    # A key can only have more than one position if they are never shown at the same time.
    for others in positions.values():
        for i, (path, when) in enumerate(others):
            for other_path, other_when in others[:i]:
                if when.keys() != other_when.keys() or when == other_when:
                    yield f"{path}: Shown at the same time as {other_path}"

    missing = set(range(1, kb_json.get_num_keys() + 1)) - set(positions)
    if missing:
        yield f"layout.rows: Missing {format_keys(missing)}. Keys are numbered from 1 without gaps"


def validate_analog(kb_json: Keyboard, driver: Driver) -> Iterator[str]:
    analog, adc = kb_json.analog, driver.metadata.adc
    driver_name = kb_json.hardware.driver

    if analog.adc_resolution not in [None, *adc.resolutions]:
        yield f"analog.adc_resolution: Expected {format_choices(adc.resolutions)} for {driver_name}"

    num_mux_channels = 0
    if analog.mux is not None:
        num_mux_channels = 1 << len(analog.mux.select)
        if (analog.mux.settle_time_us or 0) > adc.max_delay:
            yield f"analog.mux.settle_time_us: Expected at most {adc.max_delay} for {driver_name}"
        if not any(isinstance(x, list) for x in analog.inputs.values()):
            yield "analog.mux: Not used by any ADC pin in `analog.inputs`"

    # Mapping from keys to where they are connected
    connections: dict[int, str] = {}
    for pin, value in analog.inputs.items():
        path = f"analog.inputs.{pin}"
        if pin not in adc.input_pins:
            yield f"{path}: Expected the ADC pin to be one of {', '.join(adc.input_pins)}"
        if isinstance(value, list):
            if analog.mux is None:
                yield f"{path}: Expected a single key, since there is no `analog.mux`"
            elif len(value) != num_mux_channels:
                yield f"{path}: Expected {num_mux_channels} keys for {len(analog.mux.select)} multiplexer select pins, but got {len(value)}"
            if not any(value):
                yield f"{path}: Not connected to any key"
        for i, key in enumerate(value if isinstance(value, list) else [value]):
            if key == 0:
                continue
            key_path = f"{path}[{i}]" if isinstance(value, list) else path
            if key in connections:
                yield f"{key_path}: Key {key} is already connected to {connections[key]}"
            connections.setdefault(key, key_path)

    layout_keys = {key.key for row in kb_json.layout.rows for key in row}
    missing = layout_keys - set(connections)
    if missing:
        yield f"analog.inputs: Missing {format_keys(missing)}, which `layout` contains. Keys are numbered from 1, and 0 means not connected"
    for key in sorted(set(connections) - layout_keys):
        yield f"{connections[key]}: Key {key} is not in `layout`"

    power = analog.power
    if power is None:
        return

    if (
        "poll_interval_ms" in power.model_fields_set
        and power.suspend != KeyboardAnalogPowerSuspend.POLL
    ):
        yield "analog.power.poll_interval_ms: Only used if `suspend` is `poll`"
    if "stagger_time_us" in power.model_fields_set and (
        power.mode == KeyboardAnalogPowerMode.CYCLE
        or (power.mode == KeyboardAnalogPowerMode.ALWAYS_ON and len(power.groups) == 1)
    ):
        yield "analog.power.stagger_time_us: Only used in `always_on` mode with more than one group, and in `overlap` mode"
    if power.mode == KeyboardAnalogPowerMode.OVERLAP and len(power.groups) < 3:
        yield f"analog.power.groups: Expected at least 3 groups in `overlap` mode, but got {len(power.groups)}"

    # Mapping from ADC pins to their power group
    groups: dict[str, str] = {}
    for power_pin, pins in power.groups.items():
        path = f"analog.power.groups.{power_pin}"
        for pin in pins:
            if pin not in analog.inputs:
                yield f"{path}: {pin} is not in `analog.inputs`"
            if pin in groups:
                yield f"{path}: {pin} is already powered by {groups[pin]}"
            groups.setdefault(pin, power_pin)
    for pin in analog.inputs:
        if pin not in groups:
            yield f"analog.power.groups: Missing {pin}, which `analog.inputs` contains"


def validate_storage(kb_json: Keyboard, driver: Driver) -> Iterator[str]:
    storage, peripherals = kb_json.storage, driver.metadata.spi
    if isinstance(storage, KeyboardStorageSPIFlash):
        spi = storage.spi
        if not peripherals:
            yield f"storage.type: SPI flash is not supported on {kb_json.hardware.driver}"
        elif driver.metadata.get_spi_peripheral(spi.sck, spi.miso, spi.mosi) is None:
            expected = "; ".join(
                f"SPI{number} (sck {'/'.join(x.sck)}, miso {'/'.join(x.miso)}, mosi {'/'.join(x.mosi)})"
                for number, x in peripherals.items()
            )
            yield f"storage.spi: Expected `sck`, `miso` and `mosi` to belong to one of {expected}"

    try:
        kb_json.get_flash_banks(driver)
    except ValueError as e:
        yield f"storage.wear_leveling: {e}"


# Validate that every pin exists and is only used once
def validate_pins(kb_json: Keyboard, driver: Driver) -> Iterator[str]:
    analog, storage = kb_json.analog, kb_json.storage
    pins = [
        (pin, f"USB {kb_json.usb.port.value}")
        for pin in driver.metadata.usb_pins.get(kb_json.usb.port.value, [])
    ]
    pins += [(pin, f"analog.inputs.{pin}") for pin in analog.inputs]
    if analog.mux is not None:
        pins += [
            (pin, f"analog.mux.select[{i}]") for i, pin in enumerate(analog.mux.select)
        ]
    if analog.power is not None:
        pins += [(pin, f"analog.power.groups.{pin}") for pin in analog.power.groups]
    if isinstance(storage, KeyboardStorageSPIFlash):
        pins += [
            (getattr(storage.spi, name), f"storage.spi.{name}")
            for name in ["cs", "sck", "miso", "mosi"]
        ]

    used_pins: dict[str, str] = {}
    for pin, path in pins:
        # `validate_analog` already reports the pins that are not ADC pins.
        if not driver.metadata.is_gpio_pin(pin) and pin not in analog.inputs:
            yield f"{path}: Pin {pin} is not supported on {kb_json.hardware.driver}"
        if pin in used_pins:
            yield f"{path}: Pin {pin} is already used by {used_pins[pin]}"
        used_pins.setdefault(pin, path)


def validate_keymap(kb_json: Keyboard, path: str, keymap: Keymap) -> Iterator[str]:
    limits, num_keys = kb_json.limits, kb_json.get_num_keys()
    if len(keymap) > limits.num_layers:
        yield f"{path}: Expected at most {limits.num_layers} layers, but got {len(keymap)}"
    for i, layer in enumerate(keymap):
        rows = [row.split() for row in layer]
        num_keycodes = sum(len(row) for row in rows)
        if num_keycodes != num_keys:
            yield f"{path}[{i}]: Expected {num_keys} keycodes, but got {num_keycodes} ({' + '.join(str(len(row)) for row in rows)})"

        key = 0
        for j, row in enumerate(rows):
            for keycode in row:
                key += 1
                key_path = f"{path}[{i}][{j}] (key {key})"
                if match := re.fullmatch(r"(MO|PF)\((\d+)\)", keycode):
                    limit, name = (
                        (limits.num_layers, "layer")
                        if match[1] == "MO"
                        else (limits.num_profiles, "profile")
                    )
                    if int(match[2]) >= limit:
                        yield f"{key_path}: Expected the {name} of {keycode} to be at most {limit - 1}"
                elif keycode not in get_keycodes():
                    yield f"{key_path}: Unknown keycode {keycode}{suggest(keycode, get_keycodes())}"


def validate_defaults(kb_json: Keyboard, driver: Driver) -> Iterator[str]:
    defaults, num_profiles = kb_json.defaults, kb_json.limits.num_profiles
    max_adc_value = (1 << kb_json.get_adc_resolution(driver)) - 1
    for name in ["rest_value", "bottom_out_threshold"]:
        if getattr(defaults.calibration, name) > max_adc_value:
            yield f"defaults.calibration.{name}: Expected at most the maximum ADC value of {max_adc_value}"

    if (defaults.keymap is None) == (defaults.keymaps is None):
        yield "defaults: Expected either `keymap` or `keymaps`"
    if defaults.keymap is not None:
        yield from validate_keymap(kb_json, "defaults.keymap", defaults.keymap)
    if defaults.keymaps is not None:
        if len(defaults.keymaps) != num_profiles:
            yield f"defaults.keymaps: Expected {num_profiles} profiles, but got {len(defaults.keymaps)}"
        for i, keymap in enumerate(defaults.keymaps):
            yield from validate_keymap(kb_json, f"defaults.keymaps[{i}]", keymap)


# Convert a JSON object to a Python dictionary. By default, the last value is used if a name is duplicated.
def to_unique_dict(pairs: list[tuple[str, object]]):
    for name, count in Counter(name for name, _ in pairs).items():
        if count > 1:
            raise ValueError(f'"{name}" is used {count} times in the same object')
    return dict(pairs)


# Format the errors from the models, in the same way as the other error messages
def format_model_errors(value: object, error: ValidationError) -> Iterator[str]:
    for details in error.errors():
        path, current, key = "", value, None
        for i, x in enumerate(details["loc"]):
            if isinstance(current, dict) and x in current:
                key = current.get("key", key)
                current = current[x]
            elif isinstance(current, list) and isinstance(x, int):
                current = current[x]
            elif details["type"] != "missing" or i != len(details["loc"]) - 1:
                # This is not a field, but the name of the type that is being validated.
                continue
            else:
                key = current.get("key", key) if isinstance(current, dict) else key
            if isinstance(x, str) and re.fullmatch(r"[\w$]+", x):
                path += f".{x}" if path else x
            else:
                path += f"[{json.dumps(x)}]"

        message = {
            "extra_forbidden": "Unknown field",
            "missing": "Required",
            "union_tag_not_found": "Expected `type` to be `mcu_flash` or `spi_flash`",
        }.get(details["type"], details["msg"])
        if details["type"] == "extra_forbidden":
            pass
        elif isinstance(details["input"], (bool, int, float, str)):
            message += f", but got {json.dumps(details['input'])}"
        if key is not None:
            path += f" (key {key})"
        yield f"{path}: {message}" if path else message


# Load `keyboard.json` from its content, and validate it. Raises a `ValueError` with all the errors.
def parse_keyboard(content: str):
    value = json.loads(content, object_pairs_hook=to_unique_dict)
    try:
        # In strict mode, strings are not converted to numbers.
        kb_json = Keyboard.model_validate_json(content, strict=True)
    except ValidationError as e:
        raise ValueError("\n".join(format_model_errors(value, e))) from None

    driver = get_driver(kb_json.hardware.driver)
    errors = [
        *validate_hardware(kb_json, driver),
        *validate_layout(kb_json),
        *validate_analog(kb_json, driver),
        *validate_storage(kb_json, driver),
        *validate_pins(kb_json, driver),
        *validate_defaults(kb_json, driver),
    ]
    if errors:
        raise ValueError("\n".join(errors))
    return kb_json


# Load and validate the `keyboard.json` of a keyboard
def load_keyboard(keyboard: str):
    path = os.path.join("keyboards", keyboard, "keyboard.json")
    with open(os.path.join(ROOT_DIR, path), "r", encoding="utf-8") as f:
        content = f.read()
    try:
        return parse_keyboard(content)
    except ValueError as e:
        message = str(e).replace("\n", "\n  ")
        raise ValueError(f"Invalid {path}\n  {message}") from None


class KeyboardJsonSchema(GenerateJsonSchema):
    # Do not add a title to every field.
    def field_title_should_be_set(self, schema):
        return False

    # Optional fields are omitted instead of being set to `null`.
    def nullable_schema(self, schema):
        return self.generate_inner(schema["schema"])

    def default_schema(self, schema):
        if schema.get("default", ...) is None:
            return self.generate_inner(schema["schema"])
        return super().default_schema(schema)

    # Reject the names that do not match the pattern, such as invalid pin names.
    def dict_schema(self, schema):
        json_schema = super().dict_schema(schema)
        if "patternProperties" in json_schema:
            json_schema["additionalProperties"] = False
        return json_schema


# Get the JSON Schema of `keyboard.json`, which is used by the editors
def get_json_schema():
    return {
        "$schema": "https://json-schema.org/draft/2020-12/schema",
        **Keyboard.model_json_schema(schema_generator=KeyboardJsonSchema),
    }
