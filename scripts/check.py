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


import argparse
import json
import os
import sys
from schema.keyboard import ROOT_DIR, get_json_schema, load_keyboard

SCHEMA_PATH = os.path.join(ROOT_DIR, "scripts", "schema", "keyboard.schema.json")


# Whether the JSON Schema matches the definitions in `scripts/schema/keyboard.py`
def is_json_schema_updated():
    try:
        with open(SCHEMA_PATH, "r", encoding="utf-8") as f:
            return json.load(f) == get_json_schema()
    except (OSError, ValueError):
        return False


def update_json_schema():
    with open(SCHEMA_PATH, "w", encoding="utf-8", newline="\n") as f:
        json.dump(get_json_schema(), f, indent=2)
        f.write("\n")


# Check the `keyboard.json` of every keyboard without building the firmware
if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Check keyboard.json")
    parser.add_argument(
        "--update-schema",
        action="store_true",
        help="Update the JSON Schema after changing scripts/schema/keyboard.py",
    )
    args = parser.parse_args()

    failed = False
    if args.update_schema:
        update_json_schema()
    elif not is_json_schema_updated():
        print(
            "keyboard.schema.json does not match scripts/schema/keyboard.py. Run `python scripts/check.py --update-schema`",
            file=sys.stderr,
        )
        failed = True

    keyboards_dir = os.path.join(ROOT_DIR, "keyboards")
    for keyboard in sorted(os.listdir(keyboards_dir)):
        if not os.path.isdir(os.path.join(keyboards_dir, keyboard)):
            continue
        try:
            load_keyboard(keyboard)
            print(f"{keyboard}: OK")
        except (OSError, ValueError) as e:
            print(f"{keyboard}: {e}", file=sys.stderr)
            failed = True
    sys.exit(failed)
