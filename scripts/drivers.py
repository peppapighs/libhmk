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

from dataclasses import dataclass, field
from typing import Callable

# PlatformIO dependency for TinyUSB
TINYUSB_DEPENDENCY = "https://github.com/hathach/tinyusb.git#0.21.0"


@dataclass
class PlatformIO:
    # PlatformIO board identifier
    board: str
    # Linker script used for the board
    ldscript: str
    # PlatformIO framework identifier
    framework: str
    # PlatformIO platform identifier
    platform: str

    # Get the options of the PlatformIO environments that use this driver
    def get_env_options(self):
        return {
            "board": self.board,
            "board_build.ldscript": f"src/hardware/{self.ldscript}",
            "framework": self.framework,
            "lib_deps": TINYUSB_DEPENDENCY,
            "platform": self.platform,
        }


@dataclass
class TinyUSB:
    # TinyUSB MCU identifier
    mcu: str


@dataclass
class Bootloader:
    # Flash address of the bootloader
    address: int
    # Magic value to enter bootloader on firmware startup
    magic: int


@dataclass
class NonUniformSectors:
    # Size of each flash sector
    sizes: list[int]


@dataclass
class UniformSectors:
    # Common sector size
    size: int
    # Number of flash sectors
    num_sectors: int


@dataclass
class FlashBanks:
    # First sector and address of the first bank, relative to the start of the flash
    base_sector: int
    base_address: int
    # Number of sectors in each bank
    num_sectors: int
    # Size of each bank
    size: int


@dataclass
class Flash:
    sector_sizes: NonUniformSectors | UniformSectors
    # Value of an empty word in the flash
    empty_value: int

    # Get the number of flash sectors
    def get_num_sectors(self):
        match self.sector_sizes:
            case NonUniformSectors(sizes):
                return len(sizes)
            case UniformSectors(_, num_sectors):
                return num_sectors

    # Get the total size of the flash
    def get_flash_size(self):
        match self.sector_sizes:
            case NonUniformSectors(sizes):
                return sum(sizes)
            case UniformSectors(size, num_sectors):
                return size * num_sectors

    # Get the size of a flash sector
    def get_sector_size(self, sector: int):
        match self.sector_sizes:
            case NonUniformSectors(sizes):
                assert sector < len(sizes)
                return sizes[sector]
            case UniformSectors(size, num_sectors):
                assert sector < num_sectors
                return size

    # Get the address of a flash sector, relative to the start of the flash
    def get_sector_address(self, sector: int):
        return sum(self.get_sector_size(i) for i in range(sector))

    # Get the first sector of the smallest region at the end of the flash that has at least the required size
    def get_base_sector(self, required_size: int):
        if required_size > self.get_flash_size():
            raise ValueError(f"Expected flash to have at least {required_size} bytes")
        sector = self.get_num_sectors()
        while required_size > 0:
            sector -= 1
            required_size -= self.get_sector_size(sector)
        return sector

    # Get the banks at the end of the flash that each have at least the required size
    def get_banks(self, required_size: int, dual_bank: bool):
        base_sector = self.get_base_sector(required_size)
        num_sectors = self.get_num_sectors() - base_sector
        size = self.get_flash_size() - self.get_sector_address(base_sector)
        if dual_bank:
            sizes = [self.get_sector_size(i) for i in range(self.get_num_sectors())]
            # Both banks must have the same sector sizes.
            if sizes[-2 * num_sectors : -num_sectors] != sizes[-num_sectors:]:
                raise ValueError(
                    "Expected flash to fit two banks of the same sector sizes"
                )
            base_sector -= num_sectors
        return FlashBanks(
            base_sector=base_sector,
            base_address=self.get_sector_address(base_sector),
            num_sectors=num_sectors,
            size=size,
        )


# Sector size of the SPI flash in bytes
SPI_FLASH_SECTOR_SIZE = 4096


# Get the description of an SPI flash from its size
def spi_flash(size: int):
    return Flash(
        sector_sizes=UniformSectors(
            size=SPI_FLASH_SECTOR_SIZE,
            num_sectors=size // SPI_FLASH_SECTOR_SIZE,
        ),
        empty_value=0xFFFFFFFF,
    )


@dataclass
class ADC:
    # ADC resolutions supported by the ADC driver
    resolutions: list[int]
    # ADC input pin names, in the same order as the ADC channels
    input_pins: list[str]
    # Maximum delay in microseconds supported by the timer of the ADC driver
    max_delay: int


@dataclass
class SPI:
    # Mapping from supported GPIO pin names to alternate function numbers for each SPI signal
    sck: dict[str, int]
    miso: dict[str, int]
    mosi: dict[str, int]


@dataclass
class Metadata:
    bootloader: Bootloader
    flash: Flash
    ram_size: int
    adc: ADC
    # High-speed external oscillator values in Hz supported by the board driver. If there is only one, `hse_value` can be omitted in `keyboard.json`.
    hse_values: list[int] | range
    # GPIO ports whose clocks are enabled by the hardware drivers
    gpio_ports: str
    # Convert a list of GPIO pin names to a tuple of (GPIO port names, GPIO pin numbers)
    to_gpio_array: Callable[[list[str]], tuple[list[str], list[str]]]
    # Mapping from SPI peripheral numbers to their pins. Empty if the SPI driver is not implemented.
    spi: dict[int, SPI] = field(default_factory=dict)
    # Mapping from USB ports in `keyboard.json` to the GPIO pins that the board driver configures for them
    usb_pins: dict[str, list[str]] = field(default_factory=dict)

    # Whether the GPIO pin exists, and can be used by the hardware drivers
    def is_gpio_pin(self, pin: str):
        return pin[0] in self.gpio_ports and pin[1:] in map(str, range(16))

    # Get the SPI peripheral number that is connected to the pins, or `None` if there is no such peripheral
    def get_spi_peripheral(self, sck: str, miso: str, mosi: str):
        for number, spi in self.spi.items():
            if sck in spi.sck and miso in spi.miso and mosi in spi.mosi:
                return number
        return None


@dataclass
class Driver:
    family: str
    platformio: PlatformIO
    tinyusb: TinyUSB
    metadata: Metadata


STM32F446XX = Driver(
    family="stm32f446xx",
    platformio=PlatformIO(
        board="genericSTM32F446RE",
        ldscript="stm32f446xx/stm32f446retx.ld",
        framework="stm32cube",
        platform="ststm32",
    ),
    tinyusb=TinyUSB(mcu="stm32f4"),
    metadata=Metadata(
        bootloader=Bootloader(
            address=0x1FFF0000,
            magic=0xDEADBEEF,
        ),
        flash=Flash(
            sector_sizes=NonUniformSectors(
                sizes=[
                    16 * 1024,
                    16 * 1024,
                    16 * 1024,
                    16 * 1024,
                    64 * 1024,
                    128 * 1024,
                    128 * 1024,
                    128 * 1024,
                ]
            ),
            empty_value=0xFFFFFFFF,
        ),
        ram_size=128 * 1024,
        adc=ADC(
            resolutions=[6, 8, 10, 12],
            input_pins=[
                "A0",
                "A1",
                "A2",
                "A3",
                "A4",
                "A5",
                "A6",
                "A7",
                "B0",
                "B1",
                "C0",
                "C1",
                "C2",
                "C3",
                "C4",
                "C5",
            ],
            # 16-bit timer at 2MHz
            max_delay=32767,
        ),
        hse_values=range(4000000, 26000001, 1000000),
        gpio_ports="ABC",
        to_gpio_array=lambda pins: (
            [f"GPIO{pin[0]}" for pin in pins],
            [f"GPIO_PIN_{pin[1:]}" for pin in pins],
        ),
        spi={
            1: SPI(
                sck={"A5": 5, "B3": 5},
                miso={"A6": 5, "B4": 5},
                mosi={"A7": 5, "B5": 5},
            ),
            2: SPI(
                sck={"A9": 5, "B10": 5, "B13": 5, "C7": 5},
                miso={"B14": 5, "C2": 5},
                mosi={"B15": 5, "C1": 7, "C3": 5},
            ),
            3: SPI(
                sck={"B3": 6, "C10": 6},
                miso={"B4": 6, "C11": 6},
                mosi={"B0": 7, "B2": 7, "B5": 6, "C1": 5, "C12": 6},
            ),
        },
        usb_pins={"fs": ["A11", "A12"], "hs": ["B14", "B15"]},
    ),
)


def at32f405xx_driver(board: str, sector_size: int, ram_size: int):
    return Driver(
        family="at32f405xx",
        platformio=PlatformIO(
            board=board,
            ldscript="at32f405xx/at32f405xx.ld",
            framework="at32firmlib",
            platform="https://github.com/ArteryTek/platform-arterytekat32.git",
        ),
        tinyusb=TinyUSB(mcu="at32f402_405"),
        metadata=Metadata(
            bootloader=Bootloader(
                address=0x1FFFA400,
                magic=0xDEADBEEF,
            ),
            flash=Flash(
                sector_sizes=UniformSectors(
                    size=sector_size,
                    num_sectors=128,
                ),
                empty_value=0xFFFFFFFF,
            ),
            ram_size=ram_size,
            adc=ADC(
                resolutions=[12],
                input_pins=[
                    "A0",
                    "A1",
                    "A2",
                    "A3",
                    "A4",
                    "A5",
                    "A6",
                    "A7",
                    "B0",
                    "B1",
                    "C0",
                    "C1",
                    "C2",
                    "C3",
                    "C4",
                    "C5",
                ],
                # 16-bit timer at 2MHz
                max_delay=32767,
            ),
            hse_values=[12000000],
            gpio_ports="ABCDF",
            to_gpio_array=lambda pins: (
                [f"GPIO{pin[0]}" for pin in pins],
                [f"GPIO_PINS_{pin[1:]}" for pin in pins],
            ),
            spi={
                1: SPI(sck={"A5": 5}, miso={"A6": 5}, mosi={"A7": 5}),
                2: SPI(sck={"B13": 5}, miso={"C2": 5}, mosi={"C3": 5}),
                3: SPI(sck={"B3": 6, "C10": 6}, miso={"C11": 6}, mosi={"C12": 6}),
            },
        ),
    )


AT32F405XB = at32f405xx_driver(
    board="genericAT32F405RBT7",
    sector_size=1024,
    ram_size=64 * 1024,
)

AT32F405XC = at32f405xx_driver(
    board="genericAT32F405RCT7",
    sector_size=2048,
    ram_size=102 * 1024,
)

DRIVERS = {
    "stm32f446xx": STM32F446XX,
    "at32f405xb": AT32F405XB,
    "at32f405xc": AT32F405XC,
}


# Get the driver from its name in `keyboard.json`
def get_driver(name: str):
    if name not in DRIVERS:
        raise ValueError(
            f"Unsupported driver: {name}. Expected one of {', '.join(DRIVERS)}"
        )
    return DRIVERS[name]
