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

from enum import Enum
from pydantic import BaseModel, Field, NonNegativeInt, PositiveFloat, PositiveInt


class KeyboardUSBPort(str, Enum):
    FULL_SPEED = "fs"
    HIGH_SPEED = "hs"


# USB Configuration
class KeyboardUSB(BaseModel):
    # USB Vendor ID
    vid: str = Field(pattern=r"^0x[0-9A-Fa-f]{4}$")
    # USB Product ID
    pid: str = Field(pattern=r"^0x[0-9A-Fa-f]{4}$")
    port: KeyboardUSBPort


# Keyboard Configuration
class KeyboardKeyboard(BaseModel):
    num_profiles: int = Field(ge=1, le=8)
    num_layers: int = Field(ge=1, le=8)
    num_keys: int = Field(ge=1, le=256)
    num_advanced_keys: int = Field(ge=1, le=64)
    # Maximum number of Dynamic Keystroke bindings per key. Higher values may require higher storage sizes.
    num_dynamic_keystroke_max_bindings: int = Field(ge=4, le=64, default=4)
    num_macro_nodes: int = Field(ge=1, le=255, default=128)


# Hardware Configuration
class KeyboardHardware(BaseModel):
    # High-speed external oscillator value in Hz
    hse_value: PositiveInt
    # Keyboard driver name. See `get_driver` in `scripts/utils.py` for the supported drivers.
    driver: str


# Raw ADC input configuration
class KeyboardAnalogRaw(BaseModel):
    # Array of raw ADC input channels. If a string is provided, it is used as the GPIO pin name
    input: list[NonNegativeInt | str]
    # Array of key index mappings for the raw ADC inputs
    vector: list[NonNegativeInt]


# Analog Multiplexer ADC input configuration
class KeyboardAnalogMux(BaseModel):
    # Array of GPIO pin names for the multiplexer select lines
    select: list[str]
    # Array of ADC input channels for the multiplexers. If a string is provided, it is used as the GPIO pin name
    input: list[NonNegativeInt | str]
    # Mapping from multiplexers to ADC input channels
    matrix: list[list[NonNegativeInt]]


class KeyboardAnalogPowerMode(str, Enum):
    # Keep all the groups powered
    ALWAYS_ON = "always_on"
    # Only power the group being read
    CYCLE = "cycle"


class KeyboardAnalogPowerSuspend(str, Enum):
    # Keep scanning even while the host is suspended
    ON = "on"
    # Power off the sensors while the host is suspended. The keyboard cannot wake up the host.
    OFF = "off"
    # Same as `off`, but power on the sensors every `poll_interval` to scan the keys once. A key press can wake up the host.
    POLL = "poll"


class KeyboardAnalogPowerGroup(BaseModel):
    # GPIO pin name for powering the sensors in this group
    pin: str = Field(pattern=r"^[A-Z][0-9]{1,2}$")
    # Array of ADC input channels in this group, from `raw.input` and `mux.input`. If there is only one group, it can be omitted to include all of them.
    input: list[NonNegativeInt | str] | None = None


# Sensor power configuration
class KeyboardAnalogPower(BaseModel):
    mode: KeyboardAnalogPowerMode = KeyboardAnalogPowerMode.CYCLE
    # Set to true if high means the sensors are powered
    active_high: bool = False
    # Delay in microseconds to allow the sensors to settle after powering them on
    settle_time: int = Field(ge=1, le=10000)
    # Delay in microseconds between powering on each group in `always_on` mode
    stagger_time: int = Field(ge=0, le=10000, default=20)
    suspend: KeyboardAnalogPowerSuspend = KeyboardAnalogPowerSuspend.POLL
    # Interval in milliseconds between scans while the host is suspended. Not related to the USB polling rate.
    poll_interval: int = Field(ge=1, le=60000, default=50)
    groups: list[KeyboardAnalogPowerGroup] = Field(min_length=1)


# Analog Configuration
class KeyboardAnalog(BaseModel):
    # ADC resolution for this keyboard. A higher value means higher accuracy but slower matrix scans. Default to the maximum resolution supported by the MCU if not provided.
    adc_resolution: PositiveInt | None = None
    # Set to true if the ADC value is inversely proportional to the travel distance of the keys
    invert_adc: bool = False
    # Delay in microseconds to allow the multiplexer outputs to settle
    delay: NonNegativeInt | None = None
    raw: KeyboardAnalogRaw | None = None
    mux: KeyboardAnalogMux | None = None
    # `None` if the sensors are always powered
    power: KeyboardAnalogPower | None = None


# Calibration Configuration
class KeyboardCalibration(BaseModel):
    # See `include/lib/eeconfig.h`
    initial_rest_value: NonNegativeInt
    # See `include/lib/eeconfig.h`
    initial_bottom_out_threshold: NonNegativeInt


# Wear leveling Configuration
class KeyboardWearLeveling(BaseModel):
    # Size of the virtual persistent storage in bytes. There must be enough RAM of this size to hold the entire virtual storage.
    virtual_size: int = Field(ge=1, le=16384)
    # Size of the write log in bytes
    write_log_size: int = Field(ge=1, le=65536)


class KeyboardLayoutKey(BaseModel):
    key: NonNegativeInt
    w: PositiveFloat | None = None
    h: PositiveFloat | None = None
    x: float | None = None
    y: float | None = None
    # Option key and value pairs for the corresponding labels
    option: tuple[int, int] | None = None


# Keyboard Layout
class KeyboardLayout(BaseModel):
    # Labels for each layout option. Use a string for a toggle option, or an array for a select option
    labels: list[str | list[str]] | None = None
    # Metadata for how the keyboard should be rendered in the web configurator
    keymap: list[list[KeyboardLayoutKey]]


# Actuation Configuration
class KeyboardActuation(BaseModel):
    # Default actuation point
    actuation_point: int = Field(ge=0, le=255)


# keyboard.json Schema
class Keyboard(BaseModel):
    name: str
    manufacturer: str
    maintainer: str
    usb: KeyboardUSB
    keyboard: KeyboardKeyboard
    hardware: KeyboardHardware
    analog: KeyboardAnalog
    calibration: KeyboardCalibration
    wear_leveling: KeyboardWearLeveling | None = None
    layout: KeyboardLayout
    # Default keymap
    keymap: list[list[str]] | None = None
    # Default keymaps for each profile. If not specified, the default keymap will be used for all profiles.
    keymaps: list[list[list[str]]] | None = None
    actuation: KeyboardActuation | None = None
