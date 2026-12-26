import sys

sys.path.append("scripts")

import argparse
import configparser
import json
import os
from drivers import get_driver


# Get the PlatformIO environment options that are specific to the keyboard.
def get_env_options(keyboard: str):
    path = os.path.join("keyboards", keyboard, "keyboard.json")
    try:
        with open(path, "r", encoding="utf-8") as f:
            driver = get_driver(json.load(f)["hardware"]["driver"])
    except (OSError, ValueError) as e:
        sys.exit(f"{path}: {e}")
    except (KeyError, TypeError):
        sys.exit(f"{path}: `hardware.driver` is required")
    return driver.platformio.get_env_options()


if __name__ == "__main__":
    keyboards = sorted(
        keyboard
        for keyboard in os.listdir("keyboards")
        if os.path.isdir(os.path.join("keyboards", keyboard))
    )

    parser = argparse.ArgumentParser(description="PlatformIO Project Setup")
    parser.add_argument(
        "--keyboard",
        "-k",
        choices=keyboards,
        required=True,
        help="Select the default keyboard. The other keyboards are available through `pio run -e <keyboard>`",
    )
    args = parser.parse_args()

    build_src_flags = [
        "-Werror",
        "-Wall",
        "-Wextra",
        "-Wsign-conversion",
        "-Wswitch-default",
        "-Wswitch",
        "-Wdouble-promotion",
        "-Wstrict-prototypes",
        "-Wno-unused-parameter",
    ]

    pio_config = configparser.ConfigParser()
    pio_config["platformio"] = {"default_envs": args.keyboard}
    pio_config["env"] = {
        "build_src_flags": "\n".join(build_src_flags),
        "extra_scripts": "pre:scripts/build.py",
        "upload_protocol": "dfu",
    }
    for keyboard in keyboards:
        pio_config[f"env:{keyboard}"] = get_env_options(keyboard)

    with open("platformio.ini", "w") as f:
        pio_config.write(f)
