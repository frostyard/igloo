# test-native-help.py
#
# Copyright 2026 Frostyard contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-or-later

import subprocess
import sys

help_text = subprocess.check_output([sys.argv[1], "--help"], text=True)
lines = [line.strip() for line in help_text.splitlines()]
for example in (
    "-s",
    "--preferences",
    "-x \"bash -c 'sleep 3'\"",
    "-- bash -c 'sleep 3'",
    "--import-palette my.palette",
):
    expected = f"igloo-terminal {example}"
    if expected not in lines:
        sys.exit(f"Help is missing {expected!r}:\n{help_text}")
if not any(line.startswith("igloo-terminal [OPTION") for line in lines):
    sys.exit(f"Usage does not start with igloo-terminal:\n{help_text}")
if any(line.startswith("ptyxis ") for line in lines):
    sys.exit(f"Help advertises the uninstalled ptyxis command:\n{help_text}")
