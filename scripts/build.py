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

import importlib
import importlib.metadata
import os
import sys

Import("env")


def fail(message):
    print(f"Error: {message}", file=sys.stderr)
    env.Exit(1)


# Check whether the packages in `requirements.txt` are installed in PlatformIO's Python environment.
def has_requirements():
    try:
        from pip._vendor.packaging.requirements import Requirement

        with open("requirements.txt", "r") as f:
            requirements = [Requirement(line) for line in f.read().splitlines()]
        return all(
            x.specifier.contains(importlib.metadata.version(x.name))
            for x in requirements
        )
    except (ImportError, ValueError):
        # The package is not installed, or we cannot parse `requirements.txt`.
        return False


if not has_requirements():
    if env.Execute("$PYTHONEXE -m pip install -r requirements.txt"):
        fail("Unable to install the packages in requirements.txt")
    importlib.invalidate_caches()

import codegen
from drivers import get_driver
from schema.keyboard import load_keyboard

try:
    kb_json = load_keyboard(env["PIOENV"])
except (OSError, ValueError) as e:
    fail(e)
driver = get_driver(kb_json.hardware.driver)

# `platformio.ini` is not updated automatically when the driver changes.
for option, expected in driver.platformio.get_env_options().items():
    value = env.GetProjectOption(option, None)
    if value != expected and value != [expected]:
        fail(
            f"`{option}` in platformio.ini does not match the driver of {env['PIOENV']}. "
            "Run setup.py again to update it"
        )

# Generate the headers. We only write to the files that change.
generated_dir = os.path.join(env.subst("$BUILD_DIR"), "generated")
os.makedirs(generated_dir, exist_ok=True)
for name, content in codegen.generate_headers(kb_json, driver).items():
    path = os.path.join(generated_dir, name)
    if os.path.exists(path):
        with open(path, "r", encoding="utf-8") as f:
            if f.read() == content:
                continue
    with open(path, "w", encoding="utf-8") as f:
        f.write(content)

env.Append(
    BUILD_FLAGS=codegen.get_build_flags(kb_json, driver),
    # We prioritize including generated, driver, and keyboard headers.
    CPPPATH=[
        generated_dir,
        os.path.join("$PROJECT_DIR", "hardware", driver.family),
        os.path.join("$PROJECT_DIR", "keyboards", "$PIOENV"),
        "$PROJECT_INCLUDE_DIR",
    ],
    SRC_FILTER=codegen.get_src_filter(kb_json, driver),
)
