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

import utils
from drivers import *
from schema.keyboard import KeyboardAnalogPowerSuspend, KeyboardUSBPort

Import("env")

keyboard = env["PIOENV"]

# Load JSON files and driver. We assume that they have been validated in `get_deps.py`.
kb_json = utils.get_kb_json(keyboard)
driver = utils.get_driver(keyboard)

# Add source filter for driver source files
env.Append(SRC_FILTER=["-<hardware/>", f"+<hardware/{driver.family}/>"])

# Exclude the flash driver that is not used
storage = utils.get_storage(kb_json, driver)
env.Append(SRC_FILTER=[f"-<{source}>" for source in storage.unused_sources])

# Build Flags
build_flags = utils.CompilerFlags()

# Include headers. We prioritize including driver and keyboard headers.
build_flags.include(f"hardware/{driver.family}")
build_flags.include(f"keyboards/{keyboard}")
build_flags.include("include")

# Bootloader Configuration
build_flags.define("BOOTLOADER_ADDR", driver.metadata.bootloader.address)
build_flags.define("BOOTLOADER_MAGIC", driver.metadata.bootloader.magic)

# Flash Configuration
build_flags.linker_defsym("FLASH_SIZE", driver.metadata.flash.get_flash_size())
build_flags.linker_defsym("WL_BASE_ADDRESS", storage.firmware_size)

# Storage Configuration
build_flags.define("FLASH_SIZE", storage.flash.get_flash_size())
build_flags.define("FLASH_NUM_SECTORS", storage.flash.get_num_sectors())
build_flags.define("FLASH_EMPTY_VAL", storage.flash.empty_value)

match storage.flash.sector_sizes:
    case UniformSectors(size, _):
        build_flags.define("FLASH_SECTOR_SIZE", size)

# SPI Flash Configuration
if kb_json.storage is not None:
    spi = kb_json.storage.spi
    signals = driver.metadata.spi[spi.peripheral]

    build_flags.define(
        "SPI_FLASH_JEDEC_IDS", utils.to_c_array(kb_json.storage.jedec_ids)
    )
    build_flags.define("SPI_PERIPHERAL_NUM", spi.peripheral)
    build_flags.define("SPI_MAX_FREQUENCY", spi.max_frequency)
    ports, pin_nums = driver.metadata.to_gpio_array([spi.cs])
    build_flags.define("SPI_CS_PORT", ports[0])
    build_flags.define("SPI_CS_PIN", pin_nums[0])
    ports, pin_nums = driver.metadata.to_gpio_array([spi.sck, spi.miso, spi.mosi])
    build_flags.define("SPI_PORTS", utils.to_c_array(ports))
    build_flags.define("SPI_PINS", utils.to_c_array(pin_nums))
    build_flags.define(
        "SPI_ALTERNATE_FUNCTIONS",
        utils.to_c_array(
            [signals.sck[spi.sck], signals.miso[spi.miso], signals.mosi[spi.mosi]]
        ),
    )

# RAM Configuration
build_flags.linker_defsym("RAM_SIZE", driver.metadata.ram_size)

# TinyUSB Configuration
build_flags.define("CFG_TUSB_MCU", f"OPT_MCU_{driver.tinyusb.mcu.upper()}")

# Clock Configuration
build_flags.define("BOARD_HSE_VALUE", kb_json.hardware.hse_value)
build_flags.define("HSE_VALUE", kb_json.hardware.hse_value)

# USB Configuration
if kb_json.usb.port == KeyboardUSBPort.FULL_SPEED:
    build_flags.define("BOARD_USB_FS")
else:
    build_flags.define("BOARD_USB_HS")
build_flags.define("USB_MANUFACTURER_NAME", f'"{kb_json.manufacturer}"')
build_flags.define("USB_PRODUCT_NAME", f'"{kb_json.name}"')
build_flags.define("USB_VENDOR_ID", kb_json.usb.vid)
build_flags.define("USB_PRODUCT_ID", kb_json.usb.pid)

# Analog Configuration
build_flags.define("ADC_NUM_CHANNELS", len(driver.metadata.adc.input_pins))
channel_ports, channel_pins = driver.metadata.to_gpio_array(
    driver.metadata.adc.input_pins
)
build_flags.define("ADC_CHANNEL_PORTS", utils.to_c_array(channel_ports))
build_flags.define("ADC_CHANNEL_PINS", utils.to_c_array(channel_pins))
build_flags.define("ADC_RESOLUTION", utils.get_adc_resolution(kb_json, driver))

if kb_json.analog.invert_adc:
    build_flags.define("MATRIX_INVERT_ADC_VALUES")

if kb_json.analog.num_readings is not None:
    build_flags.define("ADC_NUM_READINGS", kb_json.analog.num_readings)

if kb_json.analog.ema_alpha_exponent is not None:
    build_flags.define("MATRIX_EMA_ALPHA_EXPONENT", kb_json.analog.ema_alpha_exponent)

if kb_json.analog.delay is not None:
    build_flags.define("ADC_SAMPLE_DELAY", kb_json.analog.delay)

# Analog Multiplexer Configuration
if kb_json.analog.mux is not None:
    mux = kb_json.analog.mux

    build_flags.define("ADC_NUM_MUX_SELECT_PINS", len(mux.select))
    ports, pin_nums = driver.metadata.to_gpio_array(mux.select)
    build_flags.define("ADC_MUX_SELECT_PORTS", utils.to_c_array(ports))
    build_flags.define("ADC_MUX_SELECT_PINS", utils.to_c_array(pin_nums))

# Sensor Power Configuration
if kb_json.analog.power is not None:
    power = kb_json.analog.power

    build_flags.define("ADC_NUM_POWER_GROUPS", len(power.groups))
    ports, pin_nums = driver.metadata.to_gpio_array([x.pin for x in power.groups])
    build_flags.define("ADC_POWER_PORTS", utils.to_c_array(ports))
    build_flags.define("ADC_POWER_PINS", utils.to_c_array(pin_nums))
    build_flags.define("ADC_POWER_ACTIVE_HIGH", int(power.active_high))
    build_flags.define("ADC_POWER_SETTLE_TIME", power.settle_time)
    build_flags.define("ADC_POWER_STAGGER_TIME", power.stagger_time)

    if power.suspend != KeyboardAnalogPowerSuspend.ON:
        build_flags.define("SENSOR_POWER_SUSPEND")
    if power.suspend == KeyboardAnalogPowerSuspend.POLL:
        build_flags.define("SENSOR_POWER_POLL_INTERVAL", power.poll_interval)

# Scan Group Configuration
scan_channels, scan_matrix = utils.get_scan_groups(kb_json.analog, driver)
build_flags.define("ADC_NUM_SCAN_GROUPS", len(scan_channels))
build_flags.define("ADC_NUM_SCAN_INPUTS", len(scan_channels[0]))
build_flags.define("ADC_SCAN_CHANNELS", utils.to_c_array(scan_channels))
build_flags.define("ADC_SCAN_MATRIX", utils.to_c_array(scan_matrix))

# Calibration Configuration
build_flags.define(
    "DEFAULT_CALIBRATION", utils.to_c_struct(kb_json.calibration.model_dump())
)

# Wear leveling configuration
build_flags.define("WL_VIRTUAL_SIZE", kb_json.wear_leveling.virtual_size)
build_flags.define("WL_WRITE_LOG_SIZE", kb_json.wear_leveling.write_log_size)
build_flags.define("WL_BASE_SECTOR", storage.base_sector)
build_flags.define("WL_BASE_ADDRESS", storage.base_address)
build_flags.define("WL_BANK_NUM_SECTORS", storage.bank_num_sectors)
build_flags.define("WL_BANK_SIZE", storage.bank_size)

if storage.dual_bank:
    build_flags.define("WL_DUAL_BANK")

# Keyboard Configuration
kb = kb_json.keyboard
build_flags.define("NUM_PROFILES", kb.num_profiles)
build_flags.define("NUM_LAYERS", kb.num_layers)
build_flags.define("NUM_KEYS", kb.num_keys)
build_flags.define("NUM_ADVANCED_KEYS", kb.num_advanced_keys)
build_flags.define(
    "NUM_DYNAMIC_KEYSTROKE_MAX_BINDINGS", kb.num_dynamic_keystroke_max_bindings
)
build_flags.define("NUM_MACRO_NODES", kb.num_macro_nodes)

# Default Keymaps (per profile)
default_keymaps = utils.resolve_default_keymaps(kb_json)
build_flags.define("DEFAULT_KEYMAPS", utils.to_c_array(default_keymaps))

# Actuation Configuration
if kb_json.actuation is not None:
    actuation = kb_json.actuation
    if actuation.actuation_point is not None:
        build_flags.define("ACTUATION_POINT", actuation.actuation_point)

# Add source build flags
env.Append(BUILD_FLAGS=build_flags.get_flags())
